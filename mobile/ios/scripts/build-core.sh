#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The shared core (mobile/core: the co-play guest, Opus, one's own console with the console library,
# OpenSSL) for iOS and iPadOS,
# as CTCore.xcframework: one static library for devices (arm64) and one for the simulator (arm64),
# with ctmobile.h and a module map, so that Swift says `import CTCore`. macOS with Xcode.
#
#   mobile/ios/scripts/build-core.sh [out dir, default: mobile/ios/build]

set -euo pipefail

OPENSSL_VERSION=3.5.10
OPENSSL_SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
# FFmpeg's libavcodec with only its H.264 and H.265 decoders: the decoder on the processor (ctpicture.cpp)
FFMPEG_VERSION=7.1.1
FFMPEG_SHA256=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
MIN_IOS=16.0

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="${1:-$ROOT/mobile/ios/build}"
mkdir -p "$OUT"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

# ---- OpenSSL's libcrypto, for each platform
openssl() { # platform (iphoneos|iphonesimulator)
	local p="$1" dest="$OUT/openssl-$1"
	[ -f "$dest/lib/libcrypto.a" ] && return
	local work
	work="$(mktemp -d)"
	curl -fsSL -o "$work/o.tar.gz" "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VERSION/openssl-$OPENSSL_VERSION.tar.gz"
	echo "$OPENSSL_SHA256  $work/o.tar.gz" | shasum -a 256 -c - > /dev/null
	tar xzf "$work/o.tar.gz" -C "$work" --strip-components=1
	(
		cd "$work"
		local target extra=""
		if [ "$p" = iphoneos ]; then
			target=ios64-xcrun
		elif grep -q '"iossimulator-arm64-xcrun"' Configurations/15-ios.conf; then
			target=iossimulator-arm64-xcrun
		else
			target=iossimulator-xcrun
			extra="-arch arm64"
		fi
		# The simulator's objects must say so: with -mios-version-min they would count as a device's
		local min="-mios-version-min=$MIN_IOS"
		[ "$p" = iphonesimulator ] && min="-mios-simulator-version-min=$MIN_IOS"
		./Configure "$target" $extra $min --prefix="$dest" --libdir=lib \
			no-shared no-tests no-apps no-docs no-engine no-dso no-ui-console > /dev/null
		make -j"$JOBS" build_libs > /dev/null
		make install_dev > /dev/null
	)
	rm -rf "$work"
}

# ---- The decoder on the processor (Settings › Picture › Hardware decoder › Off: the processor), for
# each platform: libavcodec and libavutil with the H.264 and H.265 decoders and parsers only
ffmpeg() { # platform (iphoneos|iphonesimulator)
	local p="$1" dest="$OUT/ffmpeg-$1"
	[ -f "$dest/lib/libavcodec.a" ] && return
	local work
	work="$(mktemp -d)"
	curl -fsSL -o "$work/f.tar.xz" "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VERSION.tar.xz"
	echo "$FFMPEG_SHA256  $work/f.tar.xz" | shasum -a 256 -c - > /dev/null
	tar xJf "$work/f.tar.xz" -C "$work" --strip-components=1
	(
		cd "$work"
		local min="-mios-version-min=$MIN_IOS"
		[ "$p" = iphonesimulator ] && min="-mios-simulator-version-min=$MIN_IOS"
		./configure --prefix="$dest" --enable-cross-compile --target-os=darwin --arch=aarch64 \
			--cc="xcrun -sdk $p clang" --sysroot="$(xcrun -sdk "$p" --show-sdk-path)" \
			--extra-cflags="-arch arm64 $min" --extra-ldflags="-arch arm64 $min" \
			--disable-everything --disable-programs --disable-doc --disable-avdevice --disable-avformat \
			--disable-swscale --disable-swresample --disable-avfilter --disable-network --disable-autodetect \
			--disable-debug --enable-decoder=h264,hevc --enable-parser=h264,hevc \
			--enable-static --disable-shared --enable-pic > configure.log 2>&1 || { tail -40 configure.log; exit 1; }
		make -j"$JOBS" > make.log 2>&1 || { tail -40 make.log; exit 1; }
		make install > /dev/null
	)
	rm -rf "$work"
	ls -la "$dest/lib"
}

# ---- ctmobile with coplay and Opus, for each platform, in one static library
core() { # platform
	local p="$1" b="$OUT/core-$1" ssl="$OUT/openssl-$1"
	cmake -S "$ROOT/mobile/core" -B "$b" -G Xcode \
		-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT="$p" -DCMAKE_OSX_ARCHITECTURES=arm64 \
		-DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN_IOS -DCMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH=NO \
		-DOPENSSL_ROOT_DIR="$ssl" -DOPENSSL_INCLUDE_DIR="$ssl/include" \
		-DOPENSSL_CRYPTO_LIBRARY="$ssl/lib/libcrypto.a" -DOPENSSL_SSL_LIBRARY="$ssl/lib/libssl.a" \
		-DOPENSSL_USE_STATIC_LIBS=TRUE -DCTMOBILE_FFMPEG="$OUT/ffmpeg-$p" > /dev/null
	cmake --build "$b" --config Release -j "$JOBS" -- -sdk "$p" -quiet > "$b.log" 2>&1 || { tail -40 "$b.log"; exit 1; }
	local libs
	# The core, co-play, Opus, the WebRTC side for friends in a web browser (libdatachannel, libjuice,
	# usrsctp), and one's own console: the console library and what it needs
	libs="$(find "$b" -name '*.a' -path '*Release*' | grep -E 'libctmobile|libcoplay|libopus|libchiaki|libcurl|libjson-c|libminiupnpc|nanopb|libjerasure|libgf_complete|libdatachannel-static|libjuice-static|libusrsctp')"
	libtool -static -o "$OUT/libctcore-$p.a" $libs "$ssl/lib/libssl.a" "$ssl/lib/libcrypto.a" \
		"$OUT/ffmpeg-$p/lib/libavcodec.a" "$OUT/ffmpeg-$p/lib/libavutil.a"
}

for p in iphoneos iphonesimulator; do
	openssl "$p"
	ffmpeg "$p"
	core "$p"
done

# ---- The page's parts in the app: Friends, the display on the game picture, Controller skins, Keyboard & mouse (project.yml: build/web)
rm -rf "$OUT/web"
mkdir -p "$OUT/web"
(cd "$ROOT/web" && cp -R friends.html hud.html looks.html keys.html css js fonts img pad "$OUT/web/")
# Going live (web/js/live/bridge.js): its pages, the desktop's own OBS pages for the scenes, the alerts
# and the Twitch elements with their icons, and the alerts' sounds and the scenes' music
(cd "$ROOT/web" && cp live.html livesettings.html livescene.html livealerts.html livetwitch.html looknotice.html "$OUT/web/")
mkdir -p "$OUT/web/live/obs/twitch" "$OUT/web/live/sounds"
for f in scene alerts twitch; do
	cp "$ROOT/gui/res/overlay/$f.js" "$ROOT/gui/res/overlay/$f.css" "$OUT/web/live/obs/"
done
cp "$ROOT/gui/src/qml/scenes/AlertMotion.js" "$OUT/web/live/obs/alertmotion.js"
cp "$ROOT"/gui/res/twitch/*.svg "$OUT/web/live/obs/twitch/"
for f in "$ROOT"/gui/res/sounds/*.flac; do
	[ "$(basename "$f")" = intro.flac ] || cp "$f" "$OUT/web/live/sounds/"
done

# ---- The certificates PSN's servers are checked against, away from home (PsnAway.swift, project.yml):
# the console library's curl with OpenSSL finds none on iOS, so a copy of the building Mac's own list
mkdir -p "$OUT/certs"
cp /etc/ssl/cert.pem "$OUT/certs/psn-certificates.pem"

# ---- The xcframework
H="$OUT/headers"
rm -rf "$H" "$OUT/CTCore.xcframework"
mkdir -p "$H"
# ctmobile.h and the extras it includes (ctroom.h: one's own music, the chat's emoji and previews, the stats' line;
# ctguest.h: a guest's choices, joining again, the touchpad and motion, the sounds;
# ctown.h: one's own console and game computer's quality, microphone, waking and Steam);
# going live (ctlive.h) and the stream scenes' looks (ctlooks.h, where there is one)
cp "$ROOT/mobile/core/include/ctmobile.h" "$ROOT/mobile/core/include/ctroom.h" "$ROOT/mobile/core/include/ctguest.h" "$ROOT/mobile/core/include/ctown.h" \
	"$ROOT/mobile/core/include/ctlive.h" "$H/"
LOOKS_HEADER=""
if [ -f "$ROOT/mobile/core/include/ctlooks.h" ]; then
	cp "$ROOT/mobile/core/include/ctlooks.h" "$H/"
	LOOKS_HEADER='    header "ctlooks.h"'
fi
cat > "$H/module.modulemap" <<MAP
module CTCore {
    header "ctmobile.h"
    header "ctroom.h"
    header "ctguest.h"
    header "ctown.h"
    header "ctlive.h"
$LOOKS_HEADER
    export *
}
MAP
xcodebuild -create-xcframework \
	-library "$OUT/libctcore-iphoneos.a" -headers "$H" \
	-library "$OUT/libctcore-iphonesimulator.a" -headers "$H" \
	-output "$OUT/CTCore.xcframework" > /dev/null
echo "Built $OUT/CTCore.xcframework"
