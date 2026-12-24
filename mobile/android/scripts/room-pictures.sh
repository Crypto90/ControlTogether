#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# A friend's session on a phone (upright), a tablet and a TV, with what others bring in: the host's webcam
# (the overlay's default preset, "Players and webcams"), then four players with everybody's controller on the
# game picture (Settings › Overlays › Everybody's controller, switched on as a person does it, and three more players from
# coplay-sim guest, each pressing Cross once a second). The host streams a game picture (build/promo-game.png
# when there is one) and has a webcam (build/promo-cam.jpg, else a test picture). For the AYN Thor:
# thor-pictures.sh. Not in the emulator job (several minutes): add the line
#   bash mobile/android/scripts/room-pictures.sh
# after its ui-pictures.sh lines, where coplay-sim is built. Pictures into dist/ui-room/: <size>-cam, <size>-pads.
set -u
app=net.gamernova.controltogether
out=dist/ui-room
name=${ROOM_NAME:-Alex}
mkdir -p "$out"
log() { echo "$*" | tee -a "$out/log.txt"; }
shot() { adb exec-out screencap -p > "$out/$1.png"; }
start() {
  adb shell am force-stop $app
  adb shell am start "$@" > /dev/null
}
tapon() {
  adb shell uiautomator dump /sdcard/ui.xml > /dev/null
  adb pull /sdcard/ui.xml "$out/ui.xml" > /dev/null
  local b
  # As the dump may write it: & and ' as entities, or as they are
  local t=${1//&/&amp;}
  t=${t//\'/&apos;}
  cp "$out/ui.xml" "$out/ui-xml-$(date +%s).png" 2> /dev/null # kept for a look (the job keeps .png files)
  b=$(grep -o "<node [^>]*>" "$out/ui.xml" | grep -F -e "text=\"$t\"" -e "text=\"$1\"" -e "content-desc=\"$t\"" -e "content-desc=\"$1\"" | head -1 | grep -o 'bounds="[^"]*"')
  log "tap on \"$1\": $b"
  [ -n "$b" ] || return 1
  set -- $(echo "$b" | sed 's/[^0-9]/ /g')
  adb shell input tap $(( ($1 + $3) / 2 )) $(( ($2 + $4) / 2 ))
}

# Everybody's controller and the console's, as a keyboard sets them on Settings › Overlays (a web page, which the
# screen dump does not see into): a tap on the page just under Settings' heading, then Tab to each switch
# (the preset list, New, Rename, Delete, Defaults, Players, Webcams, Only the webcam of who is talking,
# Everybody's controller; two more to the console's) and Space
padswitches() {
  adb shell uiautomator dump /sdcard/ui.xml > /dev/null
  adb pull /sdcard/ui.xml "$out/ui.xml" > /dev/null
  local b
  b=$(grep -o "<node [^>]*>" "$out/ui.xml" | grep -F -e 'text="What sits on top of the game for you' | head -1 | grep -o 'bounds="[^"]*"')
  [ -n "$b" ] || b=$(grep -o "<node [^>]*>" "$out/ui.xml" | grep -F 'text="Overlays"' | grep -o 'bounds="[^"]*"' | sort -t, -k1.10n | tail -1)
  log "under: $b"
  [ -n "$b" ] || return 1
  set -- $(echo "$b" | sed 's/[^0-9]/ /g')
  adb shell input tap $(( $1 + 14 )) $(( $4 + 34 ))
  sleep 1
  adb shell input keyevent KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB KEYCODE_TAB
  adb shell input keyevent KEYCODE_SPACE
  sleep 1
  adb shell input keyevent KEYCODE_TAB KEYCODE_TAB KEYCODE_SPACE
  sleep 1
}
# The game and the webcam
[ -f build/promo-cam.jpg ] || ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=640x480 -frames:v 1 build/promo-cam.jpg
game=build/test.h264
if [ -f build/promo-game.png ]; then
  [ -f build/promo-game.h264 ] || ffmpeg -loglevel error -y -loop 1 -i build/promo-game.png -t 20 -r 60 -vf scale=1280:720,format=yuv420p \
    -c:v libx264 -preset ultrafast -tune zerolatency -g 60 -bf 0 -bsf:v h264_mp4toannexb build/promo-game.h264
  game=build/promo-game.h264
fi
invite=""
hoststart=$(date +%s)
at() { while [ $(( $(date +%s) - hoststart )) -lt "$1" ]; do sleep 1; done; }
host() {
  pkill -f "coplay-sim guest" 2> /dev/null || true
  pkill -f "port 9298" 2> /dev/null || true
  hoststart=$(date +%s)
  nohup build/coplay/coplay-sim host "$game" --address 10.0.2.2 --port 9298 --name Mika --chat --seconds 600 \
    --cam build/promo-cam.jpg > build/host-room.log 2>&1 &
  for i in $(seq 1 30); do grep -q "Invite:" build/host-room.log && break; sleep 1; done
  invite=$(grep -oE '(psrpt|controltogether)://[^ ]+' build/host-room.log | head -1 | sed 's#^psrpt://#controltogether://#')
  log "invite: $invite"
}
guests() {
  for n in Nova Leo Mia; do
    # From beside the emulator the host is here, not at the emulator's 10.0.2.2
    nohup build/coplay/coplay-sim guest "${invite/10.0.2.2/127.0.0.1}" --name "$n" --press --no-video --seconds 120 > "build/guest-$n.log" 2>&1 &
  done
}
size() { adb shell wm size "$1"; adb shell wm density "$2"; }
adb shell pm grant $app android.permission.RECORD_AUDIO
adb shell pm grant $app android.permission.POST_NOTIFICATIONS
# The invite is opened from outside the app: no question first
adb shell setprop debug.controltogether.join 1
adb shell settings put secure immersive_mode_confirmations confirmed

# The player's name, in Settings › Your profile
size 1080x1920 420
start -n $app/.MainActivity --ez remote_test true --es settings_page profile
sleep 7
model=$(adb shell getprop ro.product.model | tr -d '\r')
if tapon "$model"; then
  sleep 1
  adb shell input keyevent KEYCODE_MOVE_END
  adb shell input keyevent $(for i in $(seq 1 40); do printf 'KEYCODE_DEL '; done)
  for c in $(echo "$name" | fold -w1); do adb shell input text "$c"; sleep 0.4; done
  sleep 1
  adb shell input keyevent KEYCODE_BACK
fi

# Each size: the session with the host's webcam (the overlay as it comes)
session() { # name size density tv
  size "$2" "$3"
  host
  start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv "$4"
}
for s in "phone 1080x1920 420 false" "tablet 2560x1600 320 false" "tv 1920x1080 320 true"; do
  set -- $s
  session "$@"
  at 31
  shot "$1-cam"
done

# Everybody's controller: Settings › Overlays, its two switches
size 2560x1600 320
start -n $app/.MainActivity --ez remote_test true --es settings_page overlays
sleep 8
padswitches
sleep 2
shot overlays-everything

# Each size: four players, their controllers on the game picture
for s in "phone 1080x1920 420 false" "tablet 2560x1600 320 false" "tv 1920x1080 320 true"; do
  set -- $s
  session "$@"
  sleep 6
  guests
  at 36
  shot "$1-pads"
  # Arranging, as on the desktop (the stream menu › Overlays › Arrange): each piece dragged into place, and
  # made smaller or larger with its − and +
  if [ "$1" = phone ]; then
    adb shell input keyevent KEYCODE_BACK
    sleep 4
    shot phone-menu
    # How soon the display stepped back (the app's "menu opens", the page's "away true")
    adb logcat -d -s ControlTogether:I | grep -E "back in the session|display: away true" | tail -4 > dist/room-menu-log.txt
    tapon "Overlays" && sleep 2 && tapon "Arrange"
    sleep 3
    shot phone-arrange
  fi
done

adb shell am force-stop $app
pkill -f "coplay-sim guest" 2> /dev/null || true
pkill -f "port 9298" 2> /dev/null || true
adb shell wm size reset
adb shell wm density reset
ls "$out"
