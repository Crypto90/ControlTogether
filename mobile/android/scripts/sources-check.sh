#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Going live from the emulator with a browser source (.github/workflows/mobile.yml, docs/live-streaming.md): live-check.sh
# with mobile/scripts/source-page.html from this machine on both pictures. In what FFmpeg got of each, the page's colours
# must be where the page lies, and its tone as high and as loud as the page makes it.
#
#   bash mobile/android/scripts/sources-check.sh [seconds]    as live-check.sh; adds to its report
set -u
app=net.gamernova.controltogether
report=dist/android-live-check.txt
python3 -m http.server 19400 --bind 127.0.0.1 --directory mobile/scripts > /dev/null 2>&1 &
server=$!
trap 'kill $server' EXIT
# The tests' way in, once live-check.sh has started the app anew: the page is there until the app quits
(
  old=$(adb shell pidof $app)
  for _ in $(seq 1 150); do
    now=$(adb shell pidof $app)
    [ -n "$now" ] && [ "$now" != "$old" ] && break
    sleep 1
  done
  sleep 10
  adb shell am start -n $app/.MainActivity --es live_source http://10.0.2.2:19400/source-page.html > /dev/null
) &
bash mobile/android/scripts/live-check.sh "$@"
bad=$?
python3 - "${1:-15}" <<'EOF' | tee -a "$report"
import array, math, subprocess, sys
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

    pcm = array.array("h", ffmpeg("-ss", str(at), "-i", file, "-t", "0.5", "-vn", "-ac", "1", "-ar", "48000", "-f", "s16le", "-"))
    def level(hz):
        n = max(1, len(pcm))
        c = sum(v * math.cos(2 * math.pi * hz * i / 48000) for i, v in enumerate(pcm))
        s = sum(v * math.sin(2 * math.pi * hz * i / 48000) for i, v in enumerate(pcm))
        return 2 * math.hypot(c, s) / n / 32768
    tone, beside = level(1000), max(level(970), level(1030))
    say(0.2 < tone < 0.3 and beside < tone / 5, f"in the {name} one its tone of 1000 Hz at {tone:.2f}, beside it {beside:.2f}")
sys.exit(bad)
EOF
[ "${PIPESTATUS[0]}" = 0 ] || bad=1
exit $bad
