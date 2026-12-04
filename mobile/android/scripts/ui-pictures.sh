#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The app's screens at one screen size, for comparing them with the desktop's (mobile/UI-COMPARISON.md),
# in the emulator (.github/workflows/mobile.yml): the start page and the pages over it, Settings, Friends,
# the intro and, with an invite, a session with its menu and chat. Pictures into dist/ui-<name>/.
#
#   bash mobile/android/scripts/ui-pictures.sh tv 1920x1080 320 remote [invite]
#   bash mobile/android/scripts/ui-pictures.sh tablet 2560x1600 320 touch [invite]
set -u
name=$1 size=$2 density=$3 input=$4 invite=${5:-}
app=net.gamernova.controltogether
out=dist/ui-$name
mkdir -p "$out"
w=${size%x*}
h=${size#*x}
adb shell wm size "$size"
adb shell wm density "$density"
# The session's voice chat asks for the microphone, and full screen explains itself once: not in the pictures
adb shell pm grant $app android.permission.RECORD_AUDIO
adb shell settings put secure immersive_mode_confirmations confirmed
tv=false
[ "$input" = remote ] && tv=true
shot() { adb exec-out screencap -p > "$out/$1.png"; }
down() { adb shell input swipe $((w / 2)) $((h * 4 / 5)) $((w / 2)) $((h / 6)) 600; sleep 1; }
# The way it is used: the remote (a key puts it in keyboard mode, the focus shows) or a finger
mode() { if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_DOWN; else adb shell input tap 2 2; fi; sleep 1; }
open() {
  local wait=$1; shift
  adb shell am force-stop $app
  adb shell am start -n $app/.MainActivity --ez remote_test true --ez as_tv $tv "$@" > /dev/null
  sleep "$wait"
}
open 7; mode; shot 01-start
down; shot 02-start-consoles
down; shot 03-start-end
for page in join you add host; do open 6 --es page $page; shot "04-$page"; done
open 10 --es page rooms; shot 05-rooms
open 6 --ez settings true; mode; shot 06-settings
down; shot 06-settings-2
down; shot 06-settings-3
down; shot 06-settings-4
open 12 --ez friends true; shot 07-friends
open 4 --es page intro; shot 08-intro
if [ -n "$invite" ]; then
  adb shell am force-stop $app
  adb shell am start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv $tv > /dev/null
  sleep 20
  shot 09-playing
  # The stream menu (Back opens it), then further down its room panel: the remote steps in, a finger scrolls it.
  # A keyboard left up by the remote check before (the emulator's IME) takes a Back first: then once more
  backs() { adb logcat -d -s ControlTogether:I | grep -c "back in the session" || true; }
  before=$(backs)
  adb shell input keyevent KEYCODE_BACK; sleep 4
  if [ "$(backs)" = "$before" ]; then adb shell input keyevent KEYCODE_BACK; sleep 4; fi
  shot 10-menu
  if [ "$input" = remote ]; then
    for i in 1 2 3 4 5 6 7 8; do adb shell input keyevent KEYCODE_DPAD_DOWN; sleep 0.3; done
  else
    adb shell input swipe $((w * 9 / 10)) $((h * 4 / 5)) $((w * 9 / 10)) $((h / 5)) 600
  fi
  sleep 1; shot 10-menu-2
  adb shell input keyevent KEYCODE_BACK; sleep 1
  adb shell input keycombination KEYCODE_CTRL_LEFT KEYCODE_T; sleep 5; shot 11-chat
  adb shell input keyevent KEYCODE_BACK; sleep 1
fi
# The page of this device shared, in the room panel's design (no screen shared: the room only)
open 8 --ez host_test true; mode; shot 12-sharing
down; shot 12-sharing-2
adb shell am force-stop $app
adb shell wm size reset
adb shell wm density reset
ls "$out"
