#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Going live from the emulator with a browser source (.github/workflows/mobile.yml, docs/live-streaming.md): live-check.sh
# with mobile/scripts/source-page.html from this machine on both pictures. In what FFmpeg got of each, the page's colours
# must be where the page lies, and its tone as high and as loud as the page makes it, for as long as the emulator made
# it: without a graphics card it may have no time for some of its sound. The stream's own pages over and under it (the
# display and scenes, the alerts) must be exactly as large as their picture, also the one of 1280 x 720.
# Six web pages, a second decoder and two encoders start as the stream does: on GitHub's machine the pages were in the
# picture twelve seconds later (2026-12-22). So it goes on for 45 seconds, and its last 15 are looked at.
# The page comes from the emulator's own localhost (adb reverse), so that its sound is taken beside its scripts as an
# https:// page's is; from another machine's http:// a browser allows that to none (web/js/live/pagesound.js, byScript()).
#
#   bash mobile/android/scripts/sources-check.sh [seconds]    as live-check.sh, 45 without it; adds to its report
set -u
seconds=${1:-45}
app=net.gamernova.controltogether
report=dist/android-live-check.txt
mkdir -p dist
page=dist/android-live-page.txt
python3 -m http.server 19400 --bind 127.0.0.1 --directory mobile/scripts > "$page" 2>&1 &
server=$!
adb reverse tcp:19400 tcp:19400 > /dev/null
trap 'kill $server; adb reverse --remove tcp:19400' EXIT
# The tests' way in, once live-check.sh has opened it: the page is there until the app quits
adb shell setprop debug.controltogether.tests 0
(
  for _ in $(seq 1 180); do
    [ "$(adb shell getprop debug.controltogether.tests | tr -d '\r')" = 1 ] && break
    sleep 1
  done
  adb shell am start -n $app/.MainActivity --es live_source http://localhost:19400/source-page.html > /dev/null
) &
after_door=12 bash mobile/android/scripts/live-check.sh "$seconds"
bad=$?
python3 - <<'EOF' | tee -a "$report"
import array, math, re, subprocess, sys
last = 15  # Looked at: so many seconds before the stream's end
bad = False

def say(ok, words):
    global bad
    bad = bad or not ok
    print(("" if ok else "FAILED: ") + "the browser source: " + words)

def ffmpeg(*args):
    return subprocess.run(["ffmpeg", "-v", "error", *args], capture_output=True).stdout

# How much of the time looked at the emulator made the page's sound (source-page.html says it twice a second)
clock = lambda words: [int(h) * 3600 + int(m) * 60 + float(s) for h, m, s in re.findall(r" (\d+):(\d+):(\d+\.\d+) .*" + words, open("dist/android-live-check.txt").read())]
live = clock("live: the test started")[-1:] + clock("live: the test ends")[-1:]
said = [(float(at), float(sound)) for sound, at in re.findall(r"GET /made\?sound=([\d.]+)&clock=([\d.]+) ", open("dist/android-live-page.txt").read())]
said = [s for s in said if len(live) == 2 and max(live[0], live[1] - last) <= s[0] <= live[1]]
made = (said[-1][1] - said[0][1]) / (said[-1][0] - said[0][0]) if len(said) > 1 else 0
say(made > 0.1, f"the emulator made its sound for {100 * made:.0f} % of the time ({len(said)} times said)")

for name, width, height, unit, x, y, across in (("wide", 1280, 720, 1280 / 1920, 960, 540, 640), ("upright", 1080, 1920, 1, 140, 1000, 800)):
    file = f"dist/android-live-{name}.flv"
    pcm = array.array("h", ffmpeg("-i", file, "-vn", "-ac", "1", "-ar", "48000", "-f", "s16le", "-"))
    # Three pictures, a second apart
    size = width * height * 3
    frames = ffmpeg("-ss", str(max(0, len(pcm) / 48000 - 4)), "-i", file, "-vf", "fps=1", "-frames:v", "3", "-f", "rawvideo", "-pix_fmt", "rgb24", "-")
    if len(frames) != 3 * size:
        say(False, f"{len(frames) // size} of 3 {name} pictures")
        continue

    def colour(frame, px, py):
        i = frame * size + (int((y + py * across / 800) * unit) * width + int((x + px * across / 800) * unit)) * 3
        return tuple(frames[i:i + 3])

    # Points of the page (800 x 400): red, green, its white corner, and where it is clear. What shows through there is the
    # game, FFmpeg's testsrc2, whose stripe is red or green itself while it passes: that may happen in one of the three
    near = lambda a, b: all(abs(p - q) < 80 for p, q in zip(a, b))
    looks = [[colour(frame, *at) for at in ((200, 250), (600, 250), (750, 350), (400, 50))] for frame in range(3)]
    drawn = all(near(red, (255, 0, 0)) and near(green, (0, 255, 0)) and near(white, (255, 255, 255)) for red, green, white, _ in looks)
    through = sum(not near(clear, (255, 0, 0)) and not near(clear, (0, 255, 0)) for _, _, _, clear in looks)
    say(drawn and through >= 2, f"in the {name} picture, three times: " + "; ".join(f"{red} {green} {white}, clear {clear}" for red, green, white, clear in looks))

    # In hundredths of a second
    begins = max(0, len(pcm) // 480 - 100 * last)

    def level(start, length, hz):
        c = sum(pcm[start + i] * math.cos(2 * math.pi * hz * i / 48000) for i in range(length))
        s = sum(pcm[start + i] * math.sin(2 * math.pi * hz * i / 48000) for i in range(length))
        return 2 * math.hypot(c, s) / length / 32768

    levels = [level(i, 480, 1000) for i in range(begins * 480, len(pcm) - 479, 480)]
    right = [0.2 < l < 0.3 for l in levels]
    share = sum(right) / max(1, len(right))
    # Not all of what was made arrives in time: in GitHub's emulator it was 68 to 98 % of it, run by run, with nothing
    # wrong in the app (December 2026). This is to find sound that is missing or mostly lost
    say(sum(right) >= 100 and share > 0.6 * made, f"in the {name} one its tone for {100 * share:.0f} % of the last {len(right) / 100:.1f} seconds, the emulator made it for {100 * made:.0f} % of them")
    say(sum(l >= 0.3 for l in levels) <= 0.02 * len(levels), f"in the {name} one never louder than it is: {sum(l >= 0.3 for l in levels) / 100} seconds")
    # Whole tenths of it: 1000 Hz, neither lower nor higher
    whole = [(begins + i) * 480 for i in range(0, len(right) - 9, 10) if all(right[i:i + 10])]
    pure = [at for at in whole if level(at, 4800, 1000) > 0.2 and max(level(at, 4800, 970), level(at, 4800, 1030)) < 0.05]
    say(len(pure) > 0.8 * len(whole) > 0, f"in the {name} one of 1000 Hz in {len(pure)} of {len(whole)} whole tenths of a second")

# What the app measured before the end (LiveStream.kt, measure()): two pages on each picture
stages = re.findall(r"its stage is (\d+ x \d+) in (\d+ x \d+)", open("dist/android-live-check.txt").read())
say(len(stages) == 4 and all(stage == picture for stage, picture in stages),
    "the stages of the stream's own pages: " + ", ".join(f"{stage} in {picture}" for stage, picture in stages))
sys.exit(bad)
EOF
[ "${PIPESTATUS[0]}" = 0 ] || bad=1
exit $bad
