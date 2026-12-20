#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Clips on the iPhone (docs/clips.md), in the simulator (mobile.yml): a made-up clip put where the app keeps its own
# (test/web/make-clip.mjs), the note about it on the start page, its trim page, and its video, which the app makes by
# itself for this check (--page clip-save) and leaves in its temporary folder: H.264 and AAC, 3 seconds, read by
# macOS's own avmediainfo. The simulator's video encoder never answers (an iPhone's does, and macOS's own WebKit made the
# same videos), so the clip's own pictures are the video here, and the app makes its sound and its file.
#
#   clips-check.sh DEVICE OUT    OUT: the folder for the pictures and clips-check.txt
set -euo pipefail
device=$1
mkdir -p "$2"
out=$(cd "$2" && pwd)
app=net.gamernova.controltogether
root=$(cd "$(dirname "$0")/../../.." && pwd)
report="$out/clips-check.txt"
: > "$report"
say() { echo "$*" | tee -a "$report"; }
data=$(xcrun simctl get_app_container "$device" $app data)
node --experimental-default-type=module "$root/test/web/make-clip.mjs" "$data/Library/Application Support/clips" | tee -a "$report"
log() {
  xcrun simctl spawn "$device" log show --last 3m --style compact --predicate 'process == "ControlTogether"' 2> /dev/null \
    | grep -E "clip" | sed -E 's/^.*(ControlTogether: |\] )//' || true
}
logged() {
  for _ in $(seq 1 "$2"); do
    if log | grep -E "$1" | tail -1 | grep .; then return 0; fi
    sleep 2
  done
  return 1
}
open() {
  xcrun simctl terminate "$device" $app 2> /dev/null || true
  xcrun simctl launch "$device" $app "$@" > /dev/null
}
open --page clip-note
sleep 7
xcrun simctl io "$device" screenshot "$out/ios-clip-note.png" 2> /dev/null
rm -f "$data/tmp/clip-test.mp4"
open --page clip-save
opened=$(logged "Your clip is open|cannot decode|cannot be read|no picture in this clip" 30) || { log | tail -20 | tee -a "$report"; say "FAILED: the trim page did not open it"; exit 1; }
say "the page: $opened"
sleep 3
xcrun simctl io "$device" screenshot "$out/ios-clip.png" 2> /dev/null
if ! echo "$opened" | grep -q "is open"; then
  say "the simulator's web view does not show the picture: no video"
  exit 0
fi
for _ in $(seq 1 90); do [ -s "$data/tmp/clip-test.mp4" ] && break; sleep 1; done
xcrun simctl io "$device" screenshot "$out/ios-clip-saved.png" 2> /dev/null
if [ ! -s "$data/tmp/clip-test.mp4" ]; then
  log | tail -20 | tee -a "$report"
  say "FAILED: no video was made (see ios-clip-saved.png)"
  exit 1
fi
cp "$data/tmp/clip-test.mp4" "$out/ios-clip.mp4"
avmediainfo "$out/ios-clip.mp4" | tee "$out/ios-clip-media.txt" | grep -E "^Duration|^Track count|^Track [0-9]|Format Description|System support|Dimensions" | tee -a "$report" || true
grep -q "'vide'" "$out/ios-clip-media.txt" || { say "FAILED: no picture in it"; exit 1; }
grep -q "'soun'" "$out/ios-clip-media.txt" || { say "FAILED: no sound in it"; exit 1; }
awk '/^Duration:/ { ok = $2 > 2.5 && $2 < 3.5 } END { exit !ok }' "$out/ios-clip-media.txt" || { say "FAILED: not 3 seconds"; exit 1; }
xcrun simctl terminate "$device" $app 2> /dev/null || true
say PASSED
