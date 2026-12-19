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
# The same for Settings, whose sidebar the remote is on as it opens: Left keeps it there (Down would be the next page)
still() { if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_LEFT; else adb shell input tap 2 2; fi; sleep 1; }
open() {
  local wait=$1; shift
  adb shell am force-stop $app
  adb shell am start -n $app/.MainActivity --ez remote_test true --ez as_tv $tv "$@" > /dev/null
  sleep "$wait"
}
open 7; mode; shot 01-start
down; shot 02-start-consoles
down; shot 03-start-end
for page in join add host; do open 6 --es page $page; shot "04-$page"; done
open 10 --es page rooms; shot 05-rooms
# The Join page with rooms as the desktop's pictures have them, and an invite's preview ("Alex invites you to play on a PS5");
# the Host page with consoles (a PS5 resting chosen), then as a public room, and its lower part
open 6 --es page rooms --ez demo_rooms true; mode; shot 05-join-rooms
down; shot 05-join-rooms-2
open 6 --es page join --ez demo_rooms true --es join_text "'https://play.controltogether.com/#AbCdEfGh?n=Alex&c=ps5'"; shot 05-join-invite
open 6 --es page host --ez demo_consoles true; mode; shot 05-host
open 6 --es page host --ez demo_consoles true --ez demo_public true; shot 05-host-public
down; shot 05-host-public-2
down; shot 05-host-public-3
# Nothing set up yet, but a PS5 on the network: it is chosen, and the button sets it up
open 6 --es page host --ez demo_found true; mode; shot 05-host-found
# "Try it with another device" (ui/TryPage.kt), with states made up for it (no room, no network): the code to scan,
# it works, the other device could not get in
for kind in scan works failed; do open 6 --es page try-$kind; mode; shot "05-try-$kind"; done
# Settings as the desktop's (ui/Settings.kt): as it opens (on a phone the list of pages), each page, a long one further
# down, and the search
open 6 --ez settings true; still; shot 06-settings
for page in profile general picture quality sound controllers voice network consoles updates; do
  open 5 --es settings_page $page; still; shot "06-settings-$page"
done
# The pages that are the app's web pages, as pages of Settings (ui/SettingsWeb.kt): going live (two of its six),
# Controller skins, Keyboard & mouse, Friends & chats, Overlays
for page in live alerts skins keyboard friends overlays; do
  open 8 --es settings_page $page; still; shot "06-settings-web-$page"
done
open 5 --es settings_page picture; still; down; shot 06-settings-picture-2
open 7 --es settings_search volume; still; shot 06-settings-search
if [ "$input" = remote ]; then
  # The remote into the page (Right from the sidebar), down to a dropdown, OK opens its list
  open 5 --es settings_page picture; still
  adb shell input keyevent KEYCODE_DPAD_RIGHT; sleep 1
  adb shell input keyevent KEYCODE_DPAD_DOWN; sleep 1; shot 06-settings-remote-in
  adb shell input keyevent KEYCODE_DPAD_CENTER; sleep 1; shot 06-settings-remote-list
  adb shell input keyevent KEYCODE_BACK; sleep 1
  adb shell input keyevent KEYCODE_BACK; sleep 1; shot 06-settings-remote-back
  # Into a web page (Alerts): Right from the sidebar, then Down through its controls; Back to the sidebar
  open 8 --es settings_page alerts; still
  adb shell input keyevent KEYCODE_DPAD_RIGHT; sleep 1
  adb shell input keyevent KEYCODE_DPAD_DOWN; sleep 1; shot 06-settings-web-remote-in
  adb shell input keyevent KEYCODE_BACK; sleep 1; shot 06-settings-web-remote-back
fi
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
# The card after a good session (ui/SupportCard.kt), with people made up for it; the remote Up onto its ways
open 6 --es page support; mode; shot 12-support
if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_UP; sleep 1; shot 12-support-lit; fi
# Your game night's sheet (ui/GameNightSheet.kt): its cards are drawn by the page in a web view without a window
open 14 --es page gamenight; mode; shot 13-gamenight
if [ "$input" = remote ]; then adb shell input keyevent KEYCODE_DPAD_RIGHT; sleep 1; shot 13-gamenight-lit
# By touch: the row of pictures moved on (where it does not fit), to the moments' pictures, each with everybody
else adb shell input swipe $((w * 4 / 5)) $((h / 2)) $((w / 5)) $((h / 2)) 500; sleep 2; shot 13-gamenight-moments; fi
# The desktop's pages over the start page (CtPage): Register (not signed in, signed in, the account knows the console,
# More open for a PS4) with what is further down, the console's PIN, Pair, What it shares
for page in register register-signed register-known register-more; do open 6 --es page $page; mode; shot "13-$page"; down; shot "13-$page-2"; done
for page in pin pair shares; do open 6 --es page $page; mode; shot "13-$page"; done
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
# The card for whoever hosts over the game (ui/FirstFriendCard.kt), with a room made up for it: nobody here yet, a friend
# who could not get in; between the touch controls, and at the right with a controller in use (a TV has words only)
for kind in waiting failed; do
  open 6 --es page friend-$kind; shot "11-friend-$kind"
  [ "$input" = remote ] || { open 6 --es page friend-$kind --ez demo_pad true; shot "11-friend-$kind-pad"; }
done
# The page of this device shared, in the room panel's design (no screen shared: the room only, on this device alone,
# its link and room code made up)
open 8 --ez host_test true; mode; shot 12-sharing
down; shot 12-sharing-2
down; shot 12-sharing-3
adb shell am force-stop $app
adb shell wm size reset
adb shell wm density reset
ls "$out"
