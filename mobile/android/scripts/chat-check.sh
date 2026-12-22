#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The viewers' chat beside the game (docs/live-streaming.md, "One chat for every platform") in the emulator: goes live
# as live-check.sh does, opens the chat with its test messages, and lets the voice read a line. Pictures of the device
# lying and upright into dist/ (android-chat-wide.png, -upright.png), a frame of both streams beside them, to look at;
# what the voice came to is in dist/android-live-check.txt.
# Not in the emulator job, as thor-pictures.sh: it is for looking (on the Steam Machine: test.sh 'from=chat-check.sh').
#
#   bash mobile/android/scripts/chat-check.sh [seconds]    90 without it
set -u
seconds=${1:-90}
app=net.gamernova.controltogether
mkdir -p dist
adb shell setprop debug.controltogether.tests 0
# A phone's screen; the emulator's own is a stamp
adb shell wm size 2280x1080
adb shell wm density 420
(
  for _ in $(seq 1 180); do
    [ "$(adb shell getprop debug.controltogether.tests | tr -d '\r')" = 1 ] && break
    sleep 1
  done
  sleep 2
  adb shell am start -n $app/.MainActivity --es live_chat 1 > /dev/null
  for _ in $(seq 1 60); do
    adb logcat -d -s ControlTogether:* | grep -q "live: the test's chat is open" && break
    sleep 1
  done
  # Without a graphics card the pages are slow to be drawn
  sleep 15
  adb exec-out screencap -p > dist/android-chat-wide.png
  adb shell wm size 1080x2280
  sleep 10
  adb exec-out screencap -p > dist/android-chat-upright.png
) &
looking=$!
bash mobile/android/scripts/live-check.sh "$seconds"
bad=$?
wait $looking
adb shell wm size reset
adb shell wm density reset
adb logcat -d -s ControlTogether:* | grep "the test's" | sed 's/^.*live: //' | tee -a dist/android-live-check.txt
for shape in wide upright; do
  ffmpeg -v error -y -sseof -14 -i dist/android-live-$shape.flv -frames:v 1 "dist/android-chat-stream-$shape.png" < /dev/null
done
exit $bad
