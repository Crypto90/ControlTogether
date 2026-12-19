#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Join and Host as the desktop's (JoinPage.swift, HostPage.swift) on a started simulator with the app: the rooms, an
# invite's preview, consoles, a public room. For mobile.yml's iPhone and iPad jobs; pictures: dist/<prefix>-<page>.png.
#
#   mobile/ios/scripts/join-host-pictures.sh <device id> <prefix>
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p ../../dist
for shot in "join-rooms:--rooms --demo-rooms" \
		"join-invite:--join --demo-rooms --join-text https://play.controltogether.com/#AbCdEfGh?n=Alex&c=ps5" \
		"host:--host --demo-consoles" "host-public:--host --demo-consoles --demo-public"; do
	xcrun simctl terminate "$1" net.gamernova.controltogether || true
	xcrun simctl launch "$1" net.gamernova.controltogether --start ${shot#*:}
	sleep 6
	xcrun simctl io "$1" screenshot "../../dist/$2-${shot%%:*}.png"
done
xcrun simctl terminate "$1" net.gamernova.controltogether || true
