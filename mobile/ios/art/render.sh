#!/bin/sh
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
# The iOS app icon (1024 x 1024, full bleed: iOS rounds the corners itself) and the logo on the
# start screen, from the project's own icon (gui/res/ui/app-icon.svg). macOS, Chrome.
set -e
cd "$(dirname "$0")/../../.."
A=mobile/ios/ControlTogether/Assets.xcassets
TMP="$(mktemp -d)"
CHROME="${CHROME:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}"
# Full bleed: the background without its rounded corners and its edge line
sed -e 's/ rx="204" ry="204"//' -e '/stroke="url(#edge)"/d' gui/res/ui/app-icon.svg > "$TMP/full.svg"
"$CHROME" --headless=new --disable-gpu --hide-scrollbars --virtual-time-budget=2000 --window-size=1024,1024 \
	--screenshot="$TMP/icon.png" "file://$TMP/full.svg" 2>/dev/null
sips -s format png "$TMP/icon.png" --out "$A/AppIcon.appiconset/icon-1024.png" >/dev/null
"$CHROME" --headless=new --disable-gpu --hide-scrollbars --virtual-time-budget=2000 --default-background-color=00000000 \
	--window-size=1024,1024 --screenshot="$TMP/logo.png" "file://$PWD/gui/res/ui/app-icon.svg" 2>/dev/null
sips -z 384 384 "$TMP/logo.png" --out "$A/Logo.imageset/logo.png" >/dev/null
rm -rf "$TMP"
