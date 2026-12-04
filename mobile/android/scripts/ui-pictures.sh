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
# The remote in Friends' page: its arrows move from button to button with the app's focus ring (friendsapp.js)
if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_DOWN; sleep 1; adb shell input keyevent KEYCODE_DPAD_DOWN; sleep 1; shot 07-friends-remote; fi
open 4 --es page intro; shot 08-intro
# The intro paused (OK on the film with the remote, a tap with a finger): its chapters, Pause and the sound, as the desktop's player
open 9 --es page intro
if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_CENTER; else adb shell input tap $((w / 2)) $((h / 2)); fi
sleep 1; shot 08-intro-paused
# Your consoles as the desktop's cards, with consoles made up for them (a PS5 at rest, a PS4 playing, a Steam Deck):
# the remote on the first card lights it up as a whole
open 7 --es page cards; mode; down; shot 15-cards
if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_DOWN; adb shell input keyevent KEYCODE_DPAD_DOWN; adb shell input keyevent KEYCODE_DPAD_DOWN; sleep 1; shot 15-cards-lit; fi
# The desktop's dialog (ui/Dialogs.kt) over the start page: a question, and help with steps and a command
open 6 --es page forget; mode; shot 12-question
open 6 --es page howto; mode; shot 12-howto
# The desktop's pages over the start page (CtPage): Register, the console's PIN, Pair, What it shares
for page in register pin pair shares; do open 6 --es page $page; mode; shot "13-$page"; done
# The AYN Thor's lower screen (413 x 360, as an overlay display of its size on this one): what it shows beside the start page
if [ "$name" = thor ]; then
  adb shell settings put global overlay_display_devices 1240x1080/480
  sleep 3
  open 8; shot 14-second-home
  # A friend's session: the game on the larger screen, who plays and the chat on the lower one
  if [ -n "$invite" ]; then
    adb shell am force-stop $app
    adb shell am start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv $tv > /dev/null
    sleep 20
    shot 14-second-session
  fi
  adb shell settings put global overlay_display_devices null
  sleep 2
fi
if [ -n "$invite" ]; then
  adb shell am force-stop $app
  adb shell am start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv $tv > /dev/null
  sleep 20
  shot 09-playing
  adb shell input keyevent KEYCODE_BACK; sleep 2; shot 10-menu
  adb shell input keyevent KEYCODE_BACK; sleep 1
  adb shell input keycombination KEYCODE_CTRL_LEFT KEYCODE_T; sleep 2; shot 11-chat
fi
adb shell am force-stop $app
adb shell wm size reset
adb shell wm density reset
ls "$out"
