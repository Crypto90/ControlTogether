#!/bin/sh
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
# The app's launcher icons and TV banner, from the project's own icon (web/img/icon-512.png and
# icon-maskable-512.png) and art/banner.html, rendered by Chrome without a window. macOS (sips, Chrome).
set -e
cd "$(dirname "$0")/../../.."
R=mobile/android/app/src/main/res
TMP="$(mktemp -d)"
CHROME="${CHROME:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}"
"$CHROME" --headless=new --disable-gpu --hide-scrollbars --allow-file-access-from-files --virtual-time-budget=3000 \
	--window-size=640,360 --screenshot="$TMP/banner.png" "file://$PWD/mobile/android/art/banner.html" 2>/dev/null
for d in xhdpi:320x180 xxhdpi:480x270 xxxhdpi:640x360; do n=${d%%:*}; s=${d#*:}; sips -z ${s#*x} ${s%x*} "$TMP/banner.png" --out $R/drawable-$n/tv_banner.png >/dev/null; done
for d in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do n=${d%%:*}; p=${d#*:}; sips -z $p $p web/img/icon-512.png --out $R/mipmap-$n/ic_launcher.png >/dev/null; cp $R/mipmap-$n/ic_launcher.png $R/mipmap-$n/ic_launcher_round.png; done
for d in mdpi:108 hdpi:162 xhdpi:216 xxhdpi:324 xxxhdpi:432; do n=${d%%:*}; p=${d#*:}; sips -z $p $p web/img/icon-maskable-512.png --out $R/mipmap-$n/ic_launcher_foreground.png >/dev/null; done
sips -z 256 256 web/img/icon-512.png --out $R/drawable-nodpi/logo.png >/dev/null
rm -rf "$TMP"
