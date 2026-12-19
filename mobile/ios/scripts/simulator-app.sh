#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# For mobile.yml's two simulator jobs (an iPhone, an iPad): builds the app for the simulator, starts the first
# device whose name fits, installs the app on it and prints the device's id. After build-core.sh and
# `xcodegen generate`. What is not the id goes to stderr.
#
#   device=$(mobile/ios/scripts/simulator-app.sh "iPhone 1[0-9]")
set -euo pipefail
cd "$(dirname "$0")/.."
# The version as the IPA has it: the pictures' footers said the project file's 1.0.1 while the app was 1.1.0
v=$(sed -nE 's/^set\(PSRPT_VERSION_(MAJOR|MINOR|PATCH) ([0-9]+)\)/\2/p' ../../CMakeLists.txt | paste -sd. -)
build=$(echo "$v" | awk -F. '{ print $1 * 10000 + $2 * 100 + $3 }')
xcodebuild -project ControlTogether.xcodeproj -target ControlTogether -configuration Debug -sdk iphonesimulator \
	ARCHS=arm64 MARKETING_VERSION="$v" CURRENT_PROJECT_VERSION="$build" CODE_SIGNING_ALLOWED=NO build > build/sim.log 2>&1 \
	|| { grep -E "error:" build/sim.log | head -60 >&2; tail -20 build/sim.log >&2; exit 1; }
list=$(xcrun simctl list devices available)
device=$(grep -m1 -E "$1" <<< "$list" | sed -E 's/.*\(([0-9A-F-]{36})\).*/\1/') || true
[ -n "$device" ] || { echo "simulator-app.sh: no simulator named like \"$1\" here:" >&2; echo "$list" >&2; exit 1; }
xcrun simctl boot "$device" >&2
xcrun simctl bootstatus "$device" -b > /dev/null
xcrun simctl install "$device" build/Debug-iphonesimulator/ControlTogether.app >&2
echo "$device"
