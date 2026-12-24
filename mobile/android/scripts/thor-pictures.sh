#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The AYN Thor's two screens, each by itself, as pictures (for the README, the website and posts). A screenshot
# takes the main display only (an overlay display is a window drawn over it; the emulator's multi-display is a
# virtual display, which screencap cannot name), so it goes twice: first the main display is the top screen
# (1920 x 1080) and the emulator's second display the lower one (1240 x 1080); then the other way round. The
# app plays a game on the larger screen and its companion on the other, so the second pass has the companion
# on the main display; with nothing playing, the app is started on the second display for that. A host streams
# a game picture (build/promo-game.png, when there is one, else the test picture), and the player's name is set
# in Settings › Your profile, as a person sets it. Pictures into dist/ui-thor2/: session-, home- and cards- with
# -top and -lower (home- and cards-lower show the launcher: a companion only goes onto a presentation display).
# Not in the emulator job (four minutes more each run): for pictures, add the line
#   bash mobile/android/scripts/thor-pictures.sh
# after its ui-pictures.sh lines, where coplay-sim is built (on the Steam Machine: test.sh 'from=thor-pictures.sh').
set -u
app=net.gamernova.controltogether
out=dist/ui-thor2
name=${THOR_NAME:-Alex}
mkdir -p "$out"
log() { echo "$*" | tee -a "$out/log.txt"; }

# The game to play: a still of a made-up game, streamed as H.264 by a host of its own (started after the name is set)
invite=""
hoststart=$(date +%s)
# Its chat: a line 4 s after it starts, then one each 12 s (coplay-sim --chat); at 31 s three are there, the
# fourth (a link) is not yet
at() { while [ $(( $(date +%s) - hoststart )) -lt "$1" ]; do sleep 1; done; }
host() {
if [ -f build/promo-game.png ]; then
  ffmpeg -loglevel error -y -loop 1 -i build/promo-game.png -t 20 -r 60 -vf scale=1280:720,format=yuv420p \
    -c:v libx264 -preset ultrafast -tune zerolatency -g 60 -bf 0 -bsf:v h264_mp4toannexb build/promo-game.h264
  pkill -f "port 9299" 2> /dev/null || true
  hoststart=$(date +%s)
  nohup build/coplay/coplay-sim host build/promo-game.h264 --address 10.0.2.2 --port 9299 --name Mika --chat --seconds 900 "$@" \
    > build/host-promo.log 2>&1 &
  for i in $(seq 1 30); do grep -q "Invite:" build/host-promo.log && break; sleep 1; done
  invite=$(grep -oE '(psrpt|controltogether)://[^ ]+' build/host-promo.log | head -1 | sed 's#^psrpt://#controltogether://#')
fi
[ -n "$invite" ] || invite=$(cat build/invite.txt)
log "invite: $invite"
}

# The player's name, as somebody sets it: Settings › Your profile, its name field (the default is the device's
# model). On a phone's screen, where the field is in sight as the page opens
adb shell wm size 1080x1920
adb shell wm density 420
adb shell pm grant $app android.permission.RECORD_AUDIO
adb shell pm grant $app android.permission.POST_NOTIFICATIONS
# The invite is opened from outside the app: no question first
adb shell setprop debug.controltogether.join 1
adb shell settings put secure immersive_mode_confirmations confirmed
adb shell am force-stop $app
adb shell am start -n $app/.MainActivity --ez remote_test true --es settings_page profile > /dev/null
sleep 7
adb shell uiautomator dump /sdcard/ui.xml > /dev/null
adb pull /sdcard/ui.xml "$out/profile.xml" > /dev/null
model=$(adb shell getprop ro.product.model | tr -d '\r')
b=$(grep -o "<node [^>]*>" "$out/profile.xml" | grep "text=\"$model\"" | tail -1 | grep -o 'bounds="[^"]*"')
log "name field ($model): $b"
if [ -n "$b" ]; then
  set -- $(echo "$b" | sed 's/[^0-9]/ /g')
  adb shell input tap $(( ($1 + $3) / 2 )) $(( ($2 + $4) / 2 ))
  sleep 1
  # What is there goes: to its end, then a Delete for each letter
  adb shell input keyevent KEYCODE_MOVE_END
  adb shell input keyevent $(for i in $(seq 1 40); do printf 'KEYCODE_DEL '; done)
  # A key at a time, as somebody types (all at once, the field keeps only the first)
  for c in $(echo "$name" | fold -w1); do adb shell input text "$c"; sleep 0.4; done
  sleep 1
  adb shell input keyevent KEYCODE_BACK
  sleep 1
fi
adb exec-out screencap -p > "$out/profile.png"

# The second display, by the emulator (logical display id: the one that is not 0)
second() {
  adb emu multidisplay add 1 "$1" "$2" 480 0 > /dev/null
  sleep 6
  adb shell dumpsys display | tr -d '\r' | sed -n 's/^  Display \([0-9]*\):.*/\1/p' | grep -v '^0$' | tail -1
}
shot() { adb exec-out screencap -p > "$out/$1.png"; }
# A tap on what says exactly this (as uiautomator sees the screen, web pages too)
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
# Three more players, each with a controller that presses Cross once a second (coplay-sim guest)
guests() {
  pkill -f "coplay-sim guest" 2> /dev/null || true
  for n in Nova Leo Mia; do
    # From beside the emulator the host is here, not at the emulator's 10.0.2.2
    nohup build/coplay/coplay-sim guest "${invite/10.0.2.2/127.0.0.1}" --name "$n" --press --no-video --seconds 120 > "build/guest-$n.log" 2>&1 &
  done
}
start() {
  adb shell am force-stop $app
  adb shell am start "$@" > /dev/null
}

# 1. The top screen on the main display, the lower one beside it
adb shell wm size 1920x1080
adb shell wm density 480
d=$(second 1240 1080)
log "pass 1: second display $d"
# A friend's session: the game alone (the Thor's own controls play it, so no controls on the screen: started as
# on a TV, which the lower screen never is)
host
start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv true
at 31
shot session-top
# The same with the host's webcam on (coplay-sim --cam: build/promo-cam.jpg if there is one, else a test picture)
[ -f build/promo-cam.jpg ] || ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=640x480 -frames:v 1 build/promo-cam.jpg
host --cam build/promo-cam.jpg
start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv true
at 31
shot cam-top
# Everybody's controller on the game picture: Settings › Overlays, its two switches, as a person sets them
start -n $app/.MainActivity --ez remote_test true --es settings_page overlays
sleep 8
padswitches
sleep 2
shot overlays-everything
host --cam build/promo-cam.jpg
start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true --ez as_tv true
sleep 6
guests
at 36
shot pads-top
start -n $app/.MainActivity --ez remote_test true
sleep 8
adb shell input tap 2 2
sleep 2
shot home-top
start -n $app/.MainActivity --ez remote_test true --es page cards
sleep 8
adb shell input tap 2 2
sleep 2
shot cards-top

# 2. The lower screen on the main display: the second display is now the larger, the top screen
adb shell wm size 1240x1080
adb shell wm density 480
d=$(second 1920 1080)
log "pass 2: second display $d"
host
start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true
at 31
shot session-lower
host --cam build/promo-cam.jpg
start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true
at 31
shot cam-lower
host --cam build/promo-cam.jpg
start -n $app/.MainActivity -a android.intent.action.VIEW -d "$invite" --ez remote_test true
sleep 6
guests
at 36
shot pads-lower
pkill -f "coplay-sim guest" 2> /dev/null || true
start --display "$d" -n $app/.MainActivity --ez remote_test true
sleep 10
shot home-lower
start --display "$d" -n $app/.MainActivity --ez remote_test true --es page cards
sleep 10
shot cards-lower

adb shell am force-stop $app
adb emu multidisplay del 1 > /dev/null 2>&1
adb shell wm size reset
adb shell wm density reset
pkill -f "port 9299" 2> /dev/null || true
ls "$out"
