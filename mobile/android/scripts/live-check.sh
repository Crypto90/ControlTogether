#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Going live to two places at once from a session in the emulator (.github/workflows/mobile.yml), one taking the wide
# picture and one the upright one (docs/live-streaming.md): FFmpeg on this machine is both servers and keeps what it
# gets. Each must have a picture of its shape and sound, times that only go up, and nothing the decoder complains about;
# a picture of each is left to look at.
#
#   bash mobile/android/scripts/live-check.sh [seconds]    needs build/invite.txt; leaves dist/android-live-*.
#   after_door=N in the environment: so many seconds between the way in opening and going live (sources-check.sh)
set -u
app=net.gamernova.controltogether
seconds=${1:-15}
report=dist/android-live-check.txt
mkdir -p dist
: > "$report"
say() { echo "$*" | tee -a "$report"; }
adb shell am force-stop $app
# Over the emulator's mobile network: its Wi-Fi can stop letting anything through for good once much is sent at a time
# (2026-12-22: the app sent both streams with nothing left out, FFmpeg got 22 KB of one and nothing of the other)
over() { adb shell ip route get 10.0.2.2 2> /dev/null | sed -nE 's/.* dev ([^ ]+).*/\1/p'; }
answers() { adb shell ping -c 1 -W 1 10.0.2.2 > /dev/null; }
back() {
  adb shell svc wifi enable
  for _ in $(seq 1 30); do [[ "$(over)" == wlan* ]] && answers && break; sleep 1; done
}
# The tests' way in opens only for a computer connected to the device (LiveStream.kt, testsMay()): closed again at the end
door() { adb shell setprop debug.controltogether.tests "$1"; }
trap 'back; door 0' EXIT
door 0
adb shell svc data enable
adb shell svc wifi disable
network=
for _ in $(seq 1 30); do
  network=$(over)
  [ -n "$network" ] && [[ "$network" != wlan* ]] && answers && break
  network=
  sleep 1
done
if [ -n "$network" ]; then
  say "over $network"
else
  say "the emulator's mobile network does not answer: over its Wi-Fi"
  back
fi
adb logcat -c
# The invite is opened from outside the app: no question first
adb shell setprop debug.controltogether.join 1
adb shell am start -a android.intent.action.VIEW -d "$(cat build/invite.txt)" $app > /dev/null
sleep 20
# A slow machine's encoder can need more than five seconds for its first upright picture, and without the time to look
# for it FFmpeg keeps the sound alone, although every picture reaches it
listen() { (timeout $((seconds + 135)) ffmpeg -v error -y -analyzeduration 60M -probesize 100M -listen 1 -i "rtmp://0.0.0.0:$2/app/ctkey" -c copy "dist/android-live-$1.flv" > "dist/android-live-$1-ffmpeg.txt" 2>&1 &); }
listen wide 19351
listen upright 19352
sleep 2
shut=1
# Any app on the device can open this one: without the door its address must not be taken
adb shell am start -n $app/.MainActivity --es live_test rtmp://10.0.2.2:19351/app/ctkey --ei live_seconds "$seconds" > /dev/null
sleep 6
adb logcat -d -s ControlTogether:* | grep -q "live: the tests' way in is closed" || shut=0
adb logcat -d -s ControlTogether:* | grep -q "live: the test goes live" && shut=0
door 1
sleep "${after_door:-0}"
# The tests' way in: no key is kept
adb shell am start -n $app/.MainActivity --es live_test rtmp://10.0.2.2:19351/app/ctkey --es live_test_upright rtmp://10.0.2.2:19352/app/ctkey \
  --ei live_seconds "$seconds" > /dev/null
sleep 12
adb exec-out screencap -p > dist/android-live-both.png
for _ in $(seq 1 $((seconds + 40))); do adb logcat -d -s ControlTogether:* | grep -q "live: the test ends" && break; sleep 1; done
sleep 4
adb logcat -d -s ControlTogether:* | grep -E "live" | tee -a "$report" || true
for _ in $(seq 1 30); do pgrep -f "listen 1 -i rtmp://0.0.0.0:1935[12]" > /dev/null || break; sleep 1; done
bad=0
wrong() { say "FAILED: $*"; bad=1; }
[ "$shut" = 1 ] || wrong "another app on the device could go live"
stream() {
  local name=$1 width=$2 height=$3 file=dist/android-live-$1.flv probe pictures
  [ -s "$file" ] || { wrong "$name: nothing arrived ($(cat "dist/android-live-$name-ffmpeg.txt"))"; return; }
  probe=$(ffprobe -v error -show_entries stream=codec_name,width,height,sample_rate,channels -show_entries format=duration -of default=nw=1 "$file" | tr '\n' ' ')
  say "$name: $probe"
  for want in codec_name=h264 codec_name=aac "width=$width " "height=$height " sample_rate=48000; do
    [[ "$probe " == *"$want"* ]] || wrong "$name: no $want"
  done
  awk -v d="$(sed -nE 's/.*duration=([0-9.]+).*/\1/p' <<< "$probe")" -v s="$seconds" 'BEGIN { exit !(d > s / 2) }' || wrong "$name: too short"
  # Each picture later than the one before; the emulator's software encoder makes few, two of them at once fewer still
  pictures=$(ffprobe -v error -select_streams v -show_entries packet=dts -of csv=p=0 "$file" | awk 'NR > 1 && $1 + 0 <= last + 0 { bad = 1 } { last = $1 } END { print NR; exit bad }') \
    || wrong "$name: a picture not later than the one before"
  say "$name: $pictures pictures"
  [ "$pictures" -ge 10 ] || wrong "$name: too few pictures"
  ffmpeg -v error -i "$file" -enc_time_base 1:1000 -f null - 2> "dist/android-live-$name-decode.txt" || true
  [ ! -s "dist/android-live-$name-decode.txt" ] || { wrong "$name: the decoder complains"; head -5 "dist/android-live-$name-decode.txt" | tee -a "$report"; }
  ffmpeg -v error -y -ss $((seconds / 2)) -i "$file" -frames:v 1 "dist/android-live-$name-frame.png" || true
  # Not black: the game or the page is in it
  local light
  light=$(ffmpeg -v error -ss $((seconds / 2)) -i "$file" -frames:v 1 -vf scale=1:1 -f rawvideo -pix_fmt gray - 2> /dev/null | od -An -tu1 | tr -d ' ')
  say "$name: its light in the middle of the stream: ${light:-none}"
  [ "${light:-0}" -ge 20 ] || wrong "$name: a black picture"
}
stream wide 1280 720
stream upright 1080 1920
[ $bad = 0 ] && say PASSED
exit $bad
