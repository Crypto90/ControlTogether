#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Join and Host as the desktop's (JoinPage.swift, HostPage.swift) on a started simulator with the app: the rooms, an
# invite's preview, consoles, a public room, a console only found so far; "Try it with another device" (TryPage.swift);
# the card for the first friend over a made-up game, with the controller on the screen and with one in hand (-pad,
# FirstFriend.swift); the Register page's steps (Consoles.swift). All made up, without a network.
# For mobile.yml's iPhone and iPad jobs; pictures: dist/<prefix>-<page>.png.
#
#   mobile/ios/scripts/join-host-pictures.sh <device id> <prefix>
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p ../../dist
for shot in "join-rooms:--rooms --demo-rooms" \
		"join-invite:--join --demo-rooms --join-text https://play.controltogether.com/#AbCdEfGh?n=Alex&c=ps5" \
		"host:--host --demo-consoles" "host-public:--host --demo-consoles --demo-public" "host-found:--host --demo-found" \
		"try:--page try" "try-works:--page try-works" "try-failed:--page try-failed" \
		"friend-waiting:--page friend-waiting" "friend-failed:--page friend-failed" \
		"friend-waiting-pad:--page friend-waiting-pad" "friend-failed-pad:--page friend-failed-pad" \
		"register-ready:--page register-ready" "register-known:--page register-known"; do
	xcrun simctl terminate "$1" net.gamernova.controltogether || true
	xcrun simctl launch "$1" net.gamernova.controltogether --start ${shot#*:}
	sleep 6
	xcrun simctl io "$1" screenshot "../../dist/$2-${shot%%:*}.png"
done
xcrun simctl terminate "$1" net.gamernova.controltogether || true
