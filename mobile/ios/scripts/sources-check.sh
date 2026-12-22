#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# A browser source in the simulator (.github/workflows/mobile.yml, docs/live-streaming.md): the app shows
# mobile/scripts/source-page.html from this Mac on the wide and the upright picture of a stream that goes nowhere, and
# leaves in a file whether it is where it belongs in both and how high its tone is (LiveSourcesTest.swift).
#
#   sources-check.sh DEVICE OUT    DEVICE: a running simulator with the app; OUT: a folder for the two pictures
set -euo pipefail
device=$1 out=$2 app=net.gamernova.controltogether
mkdir -p "$out"
python3 -m http.server 19400 --bind 127.0.0.1 --directory "$(dirname "$0")/../../scripts" > /dev/null 2>&1 &
trap 'kill %1' EXIT
xcrun simctl terminate "$device" $app 2> /dev/null || true
xcrun simctl launch "$device" $app --sources http://127.0.0.1:19400/source-page.html
said() { cat "$(xcrun simctl get_app_container "$device" $app data)/Documents/sources-test.txt" 2> /dev/null || true; }
# Up to 5 minutes: the app itself can take one to start here, and gives the page 100 s
for _ in $(seq 1 100); do said | grep -x "the end" > /dev/null && break; sleep 3; done
xcrun simctl io "$device" screenshot "$out/ios-sources.png"
cp "$(xcrun simctl get_app_container "$device" $app data)"/Documents/sources-*.png "$out/" || true
xcrun simctl terminate "$device" $app || true
lines=$(said)
echo "$lines"
# A machine without any sound device gives a page no sound to send on
! grep -q "no sound came" <<< "$lines" || echo "::warning::The browser source's page made no sound on this machine: its tone was not checked"
grep -q "the end" <<< "$lines" && ! grep -q FAILED <<< "$lines"
