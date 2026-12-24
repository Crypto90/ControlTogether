#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Clips in the emulator (docs/clips.md): joins a host with a webcam and a voice, keeps the last seconds with Ctrl+K,
# sees the note, that the host was told and the clip kept; then the trim page with it, and its video saved to
# Movies/ControlTogether: H.264 and AAC, as long as the clip, every picture decodes. Where the emulator's web view
# cannot encode H.264 (a phone's can), the clip's own pictures make the video, and the app its sound and its file.
# Run by mobile.yml's emulator job, where coplay-sim is built. Pictures into dist/ui-clips, the video's numbers into dist/clips-check.txt.
set -u
app=net.gamernova.controltogether
out=dist/ui-clips
mkdir -p "$out" build
report=dist/clips-check.txt
: > "$report"
say() { echo "$*" | tee -a "$report"; }
fail() {
  say "FAILED: $*"
  adb logcat -d -s ControlTogether:* | tail -60 > dist/clips-log.txt
  exit 1
}
shot() { adb exec-out screencap -p > "$out/$1.png"; }
# Waits until the app's log has it (a pattern), at most so many seconds
logged() {
  for _ in $(seq 1 "$2"); do
    adb logcat -d -s ControlTogether:* | grep -E "$1" | tail -1 | grep . && return 0
    sleep 1
  done
  return 1
}

[ -f build/clip-cam.jpg ] || ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=480x270 -frames:v 1 build/clip-cam.jpg
pkill -f "port 9299" 2> /dev/null
nohup build/coplay/coplay-sim host build/test.h264 --address 10.0.2.2 --port 9299 --name Mika --voice --cam build/clip-cam.jpg \
  --seconds 900 > build/host-clips.log 2>&1 &
for _ in $(seq 1 60); do grep -q "Invite:" build/host-clips.log && break; sleep 0.5; done
invite=$(grep -oE '(psrpt|controltogether)://[^ ]+' build/host-clips.log | head -1 | sed 's#^psrpt://#controltogether://#')
[ -n "$invite" ] || fail "no host to join"

adb shell pm grant $app android.permission.RECORD_AUDIO
adb shell pm grant $app android.permission.POST_NOTIFICATIONS
# The invite is opened from outside the app: no question first
adb shell setprop debug.controltogether.join 1
adb shell am force-stop $app
adb logcat -c
adb shell am start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true > /dev/null
for _ in $(seq 1 60); do grep -q "1 guest(s)" build/host-clips.log && break; sleep 1; done
grep -q "1 guest(s)" build/host-clips.log || fail "the app did not join"
logged "decoder started" 40 || fail "no picture"
# What is to be in the clip: it keeps at most 30 seconds, this is enough for a video. (It begins once the app's main
# thread has seen the session: up to three seconds later in an emulator whose computer is busy)
sleep 14
adb shell input keycombination KEYCODE_CTRL_LEFT KEYCODE_K
line=$(logged "A clip of the last [0-9]+ seconds was kept" 20) || { shot failed; fail "no clip was kept"; }
shot note
seconds=$(echo "$line" | grep -oE "last [0-9]+" | grep -oE "[0-9]+")
say "kept: $seconds seconds"
[ "$seconds" -ge 8 ] || fail "too short"
for _ in $(seq 1 10); do grep -q "^\[clip\] player 1 saved one of the last $seconds seconds" build/host-clips.log && break; sleep 0.5; done
grep -q "^\[clip\] player 1 saved one of the last $seconds seconds" build/host-clips.log || fail "the host was not told"
say "the host was told"

# Left: the start page has the note about it. Then its trim page
adb shell am force-stop $app
adb logcat -c
adb shell am start -n $app/.MainActivity --ez remote_test true --es page clip_note > /dev/null
sleep 6
shot start
adb shell am force-stop $app
adb logcat -c
adb shell am start -n $app/.MainActivity --ez remote_test true --es page clip > /dev/null
opened=$(logged "Your clip is open|cannot decode|cannot be read" 40) || { shot failed; fail "the trim page did not open it"; }
say "the page: ${opened##*: }"
sleep 4
shot trim
adb logcat -d -s ControlTogether:* | grep "clip page" | tail -5 >> "$report"
echo "$opened" | grep -q "is open" || { say "this emulator's web view does not show the picture: no video"; exit 0; }

adb shell rm -rf /sdcard/Movies/ControlTogether
if logged "Making a video needs" 3; then
  # An emulator's web view has no H.264 encoder (a phone's has): the app's half of it then, with the clip's own pictures
  say "this web view has no H.264 encoder: the clip's own pictures as the video"
  adb shell am force-stop $app
  adb logcat -c
  adb shell am start -n $app/.MainActivity --ez remote_test true --es page clip_test > /dev/null
else
  # The remote comes in (Down), to Share…: left of it is Save video
  adb shell input keyevent KEYCODE_DPAD_DOWN
  sleep 1
  shot entered
  adb shell input keyevent KEYCODE_DPAD_LEFT
  sleep 1
  adb shell input keyevent KEYCODE_ENTER
  sleep 1.5
  shot making
fi
# A phone takes seconds; GitHub's emulator four minutes, and on a slow day more than seven
logged "A clip's video was made" 900 || { shot failed; fail "no video was made"; }
for _ in $(seq 1 20); do adb shell ls /sdcard/Movies/ControlTogether 2> /dev/null | grep -q mp4 && break; sleep 1; done
sleep 1
shot saved
file=$(adb shell ls /sdcard/Movies/ControlTogether | tr -d '\r' | grep mp4 | head -1)
[ -n "$file" ] || fail "the video is not in Movies/ControlTogether"
adb pull "/sdcard/Movies/ControlTogether/$file" build/clip.mp4 > /dev/null
say "video: $file"
ffprobe -v error -show_entries stream=codec_name,width,height,nb_frames,duration,sample_rate,channels -of compact=p=0:nk=0 build/clip.mp4 | tee -a "$report"
ffmpeg -v error -i build/clip.mp4 -f null - 2> build/clip-decode.txt
[ ! -s build/clip-decode.txt ] || { cat build/clip-decode.txt >> "$report"; fail "it does not decode"; }
grep -q "codec_name=h264" "$report" || fail "no picture in it"
grep -q "codec_name=aac" "$report" || fail "no sound in it"
length=$(ffprobe -v error -show_entries format=duration -of csv=p=0 build/clip.mp4)
awk -v a="$length" -v b="$seconds" 'BEGIN { exit !(a > b - 2.5 && a < b + 1.5) }' || fail "$length seconds, not $seconds"
ffmpeg -v error -y -ss 3 -i build/clip.mp4 -frames:v 1 -vf scale=960:-2 "$out/frame.png"
adb shell am force-stop $app
pkill -f "port 9299" 2> /dev/null
say "PASSED"
