#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Going live from the emulator with a browser source (.github/workflows/mobile.yml, docs/live-streaming.md): live-check.sh
# with mobile/scripts/source-page.html from this machine on both pictures. In what FFmpeg got of each, the page's colours
# must be where the page lies, and its tone as high and as loud as the page makes it. The stream's own pages over and
# under it (the display and scenes, the alerts) must be exactly as large as their picture, also the one of 1280 x 720.
#
#   bash mobile/android/scripts/sources-check.sh [seconds]    as live-check.sh; adds to its report
set -u
app=net.gamernova.controltogether
report=dist/android-live-check.txt
python3 -m http.server 19400 --bind 127.0.0.1 --directory mobile/scripts > /dev/null 2>&1 &
server=$!
trap 'kill $server' EXIT
# The tests' way in, once live-check.sh has opened it: the page is there until the app quits
adb shell setprop debug.controltogether.tests 0
(
  for _ in $(seq 1 180); do
    [ "$(adb shell getprop debug.controltogether.tests | tr -d '\r')" = 1 ] && break
    sleep 1
  done
  adb shell am start -n $app/.MainActivity --es live_source http://10.0.2.2:19400/source-page.html > /dev/null
) &
after_door=12 bash mobile/android/scripts/live-check.sh "$@"
bad=$?
python3 - "${1:-15}" <<'EOF' | tee -a "$report"
import array, math, re, subprocess, sys
at = float(sys.argv[1]) * 2 / 3
bad = False

def say(ok, words):
    global bad
    bad = bad or not ok
    print(("" if ok else "FAILED: ") + "the browser source: " + words)

def ffmpeg(*args):
    return subprocess.run(["ffmpeg", "-v", "error", *args], capture_output=True).stdout

for name, width, height, unit, x, y, across in (("wide", 1280, 720, 1280 / 1920, 960, 540, 640), ("upright", 1080, 1920, 1, 140, 1000, 800)):
    file = f"dist/android-live-{name}.flv"
    frame = ffmpeg("-ss", str(at), "-i", file, "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-")
    if len(frame) != width * height * 3:
        say(False, f"no {name} picture")
        continue

    def colour(px, py):
        i = (int((y + py * across / 800) * unit) * width + int((x + px * across / 800) * unit)) * 3
        return tuple(frame[i:i + 3])

    # Points of the page (800 x 400): red, green, its white corner, and where it is clear
    red, green, white, clear = colour(200, 250), colour(600, 250), colour(750, 350), colour(400, 50)
    near = lambda a, b: all(abs(p - q) < 80 for p, q in zip(a, b))
    say(near(red, (255, 0, 0)) and near(green, (0, 255, 0)) and near(white, (255, 255, 255)) and not near(clear, (255, 0, 0)) and not near(clear, (0, 255, 0)),
        f"in the {name} picture {red} {green} {white}, clear {clear}")

    # In tenths of a second: an emulator without a graphics card may still have a gap here and there
    pcm = array.array("h", ffmpeg("-ss", str(at - 3), "-i", file, "-t", "6", "-vn", "-ac", "1", "-ar", "48000", "-f", "s16le", "-"))

    def level(part, hz):
        c = sum(v * math.cos(2 * math.pi * hz * i / 48000) for i, v in enumerate(part))
        s = sum(v * math.sin(2 * math.pi * hz * i / 48000) for i, v in enumerate(part))
        return 2 * math.hypot(c, s) / len(part) / 32768

    parts = [pcm[i:i + 4800] for i in range(0, len(pcm) - 4799, 4800)]
    right = [p for p in parts if 0.2 < level(p, 1000) < 0.3 and max(level(p, 970), level(p, 1030)) < 0.05]
    say(len(right) * 2 > len(parts) > 0, f"in the {name} one its tone of 1000 Hz as loud as it should be in {len(right)} of {len(parts)} tenths of a second")

# What the app measured before the end (LiveStream.kt, measure()): two pages on each picture
stages = re.findall(r"its stage is (\d+ x \d+) in (\d+ x \d+)", open("dist/android-live-check.txt").read())
say(len(stages) == 4 and all(stage == picture for stage, picture in stages),
    "the stages of the stream's own pages: " + ", ".join(f"{stage} in {picture}" for stage, picture in stages))
sys.exit(bad)
EOF
[ "${PIPESTATUS[0]}" = 0 ] || bad=1
exit $bad
