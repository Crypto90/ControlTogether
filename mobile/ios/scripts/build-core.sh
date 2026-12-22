#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The shared core (mobile/core: the co-play guest, Opus, one's own console with the console library,
# OpenSSL, the desktop's renderer for Settings › Picture: libplacebo on Vulkan through MoltenVK) for
# iOS and iPadOS,
# as CTCore.xcframework: one static library for devices (arm64) and one for the simulator (arm64),
# with ctmobile.h and a module map, so that Swift says `import CTCore`. macOS with Xcode.
#
#   mobile/ios/scripts/build-core.sh [out dir, default: mobile/ios/build]
#
# Ninja builds the core (brew install ninja), with ccache where it is installed: a file that did not change is
# not compiled again (kept in <out dir>/ccache). CT_SOURCES: mobile/scripts/fetch-sources.sh's folder.
# CT_PLATFORMS=iphonesimulator builds the simulator's half alone (default: both).

set -euo pipefail

OPENSSL_VERSION=3.5.10
OPENSSL_SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
# FFmpeg's libavcodec with only its H.264 and H.265 decoders: the decoder on the processor (ctpicture.cpp)
FFMPEG_VERSION=7.1.1
FFMPEG_SHA256=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
# Settings › Picture's renderer (mobile/core/src/ctrender.cpp): libplacebo, the desktop's version
# (scripts/build-libplacebo.sh), on Vulkan; glslang makes its shaders, MoltenVK runs Vulkan on Metal
PLACEBO_TAG=v7.387.0
GLSLANG_TAG=16.7.0
MOLTENVK_VERSION=v1.4.2
MOLTENVK_SHA256=562a15a29bc358446a56a4091c5f7e08f604184187c1d34f712148b61ef17276
MIN_IOS=16.0
read -r -a PLATFORMS <<< "${CT_PLATFORMS:-iphoneos iphonesimulator}"

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="${1:-$ROOT/mobile/ios/build}"
mkdir -p "$OUT"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
CCACHE=()
if command -v ccache > /dev/null; then
	# By the compiler's and the files' contents: another Xcode or another source is another entry
	export CCACHE_DIR="${CCACHE_DIR:-$OUT/ccache}" CCACHE_MAXSIZE=500M CCACHE_COMPILERCHECK=content
	CCACHE=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
	ccache --zero-stats > /dev/null
fi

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

# ---- glslang, for libplacebo's Vulkan shaders, for each platform
glslang() { # platform
	local p="$1" dest="$OUT/glslang-$1"
	[ -f "$dest/lib/libglslang.a" ] && return
	local work
	work="$(mktemp -d)"
	git clone --quiet --depth 1 --branch "$GLSLANG_TAG" https://github.com/KhronosGroup/glslang.git "$work/src" 2> /dev/null
	cmake -S "$work/src" -B "$work/build" -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT="$p" -DCMAKE_OSX_ARCHITECTURES=arm64 \
		-DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN_IOS -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$dest" \
		-DBUILD_SHARED_LIBS=OFF -DENABLE_OPT=OFF -DENABLE_HLSL=OFF -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_SPVREMAPPER=OFF \
		-DGLSLANG_TESTS=OFF -DENABLE_CTEST=OFF -DGLSLANG_ENABLE_INSTALL=ON > "$work/cmake.log" 2>&1 || { tail -40 "$work/cmake.log"; exit 1; }
	cmake --build "$work/build" --config Release -j "$JOBS" > "$work/build.log" 2>&1 || { tail -40 "$work/build.log"; exit 1; }
	cmake --install "$work/build" --config Release > /dev/null
	rm -rf "$work"
}

# ---- libplacebo on Vulkan, for each platform (meson and ninja: brew install meson)
placebo() { # platform
	local p="$1" dest="$OUT/placebo-$1" gl="$OUT/glslang-$1"
	[ -f "$dest/lib/libplacebo.a" ] && return
	[ -d "$OUT/placebo-src" ] || git clone --quiet --depth 1 --branch "$PLACEBO_TAG" --recurse-submodules --shallow-submodules \
		https://github.com/haasn/libplacebo.git "$OUT/placebo-src" 2> /dev/null
	local sdk min work
	sdk="$(xcrun -sdk "$p" --show-sdk-path)"
	min="-mios-version-min=$MIN_IOS"
	[ "$p" = iphonesimulator ] && min="-mios-simulator-version-min=$MIN_IOS"
	work="$(mktemp -d)"
	cat > "$work/cross.ini" <<EOF
[binaries]
c = ['xcrun', '-sdk', '$p', 'clang']
cpp = ['xcrun', '-sdk', '$p', 'clang++']
objc = ['xcrun', '-sdk', '$p', 'clang']
ar = ['xcrun', '-sdk', '$p', 'ar']
strip = ['xcrun', '-sdk', '$p', 'strip']

[built-in options]
c_args = ['-arch', 'arm64', '$min', '-isysroot', '$sdk', '-I$gl/include']
cpp_args = ['-arch', 'arm64', '$min', '-isysroot', '$sdk', '-I$gl/include']
c_link_args = ['-arch', 'arm64', '$min', '-isysroot', '$sdk']
cpp_link_args = ['-arch', 'arm64', '$min', '-isysroot', '$sdk']

[host_machine]
system = 'darwin'
cpu_family = 'aarch64'
cpu = 'arm64'
endian = 'little'
EOF
	# Vulkan's functions come from MoltenVK, linked into the app: none loaded here
	meson setup "$work/build" "$OUT/placebo-src" --cross-file "$work/cross.ini" --prefix "$dest" --libdir lib \
		--buildtype release -Ddefault_library=static -Dprefer_static=true \
		-Dvulkan=enabled -Dvk-proc-addr=disabled -Dvulkan-sdk="$gl" -Dglslang=enabled -Dshaderc=disabled \
		-Dopengl=disabled -Dd3d11=disabled -Dlcms=disabled -Ddovi=disabled -Dlibdovi=disabled \
		-Ddemos=false -Dtests=false -Dbench=false -Dfuzz=false -Dunwind=disabled -Dxxhash=disabled \
		> "$work/setup.log" 2>&1 || { tail -60 "$work/setup.log"; exit 1; }
	grep -E "glslang|vulkan" "$work/setup.log" | grep -iE "YES|NO|found" | head -8 || true
	ninja -C "$work/build" install > "$work/ninja.log" 2>&1 || { tail -60 "$work/ninja.log"; exit 1; }
	# Vulkan's headers beside libplacebo's, which includes them: the same as it was built with
	cp -R "$OUT/placebo-src/3rdparty/Vulkan-Headers/include/." "$dest/include/"
	rm -rf "$work"
}

# ---- MoltenVK (Vulkan on Metal), its static library for devices and for the simulator (arm64)
#      (MoltenVK-ios.tar has only the devices' slice: the simulator's is in MoltenVK-all.tar)
moltenvk() {
	[ -f "$OUT/moltenvk/libMoltenVK-iphonesimulator.a" ] && return
	local work x=MoltenVK/MoltenVK/static/MoltenVK.xcframework
	work="$(mktemp -d)"
	curl -fsSL -o "$work/m.tar" "https://github.com/KhronosGroup/MoltenVK/releases/download/$MOLTENVK_VERSION/MoltenVK-all.tar"
	echo "$MOLTENVK_SHA256  $work/m.tar" | shasum -a 256 -c - > /dev/null
	tar xf "$work/m.tar" -C "$work" "$x/ios-arm64/libMoltenVK.a" "$x/ios-arm64_x86_64-simulator/libMoltenVK.a"
	rm -f "$work/m.tar"
	mkdir -p "$OUT/moltenvk"
	cp "$work/$x/ios-arm64/libMoltenVK.a" "$OUT/moltenvk/libMoltenVK-iphoneos.a"
	lipo "$work/$x/ios-arm64_x86_64-simulator/libMoltenVK.a" -thin arm64 -output "$OUT/moltenvk/libMoltenVK-iphonesimulator.a"
	rm -rf "$work"
	ls -la "$OUT/moltenvk"
}

# ---- ctmobile with coplay and Opus, for each platform, in one static library
core() { # platform
	local p="$1" b="$OUT/core-$1" ssl="$OUT/openssl-$1"
	cmake -S "$ROOT/mobile/core" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release ${CCACHE[@]+"${CCACHE[@]}"} \
		${CT_SOURCES:+"-DCTMOBILE_SOURCES=$CT_SOURCES"} \
		-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT="$p" -DCMAKE_OSX_ARCHITECTURES=arm64 \
		-DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN_IOS \
		-DOPENSSL_ROOT_DIR="$ssl" -DOPENSSL_INCLUDE_DIR="$ssl/include" \
		-DOPENSSL_CRYPTO_LIBRARY="$ssl/lib/libcrypto.a" -DOPENSSL_SSL_LIBRARY="$ssl/lib/libssl.a" \
		-DOPENSSL_USE_STATIC_LIBS=TRUE -DCTMOBILE_FFMPEG="$OUT/ffmpeg-$p" \
		-DCTMOBILE_PLACEBO="$OUT/placebo-$p" -DCTMOBILE_PLACEBO_BACKEND=vulkan > /dev/null
	cmake --build "$b" -j "$JOBS" > "$b.log" 2>&1 || { tail -40 "$b.log"; exit 1; }
	local libs
	# The core, co-play, Opus, the WebRTC side for friends in a web browser (libdatachannel, libjuice,
	# usrsctp), and one's own console: the console library and what it needs
	libs="$(find "$b" -name '*.a' | grep -E 'libctmobile|libcoplay|libopus|libchiaki|libcurl|libjson-c|libminiupnpc|nanopb|libjerasure|libgf_complete|libdatachannel-static|libjuice-static|libusrsctp')"
	# The renderer: libplacebo, glslang and MoltenVK
	libtool -static -o "$OUT/libctcore-$p.a" $libs "$ssl/lib/libssl.a" "$ssl/lib/libcrypto.a" \
		"$OUT/ffmpeg-$p/lib/libavcodec.a" "$OUT/ffmpeg-$p/lib/libavutil.a" \
		"$OUT/placebo-$p/lib/libplacebo.a" $(find "$OUT/glslang-$p/lib" -name '*.a') "$OUT/moltenvk/libMoltenVK-$p.a"
}

moltenvk
for p in "${PLATFORMS[@]}"; do
	openssl "$p"
	ffmpeg "$p"
	glslang "$p"
	placebo "$p"
	core "$p"
done
[ ${#CCACHE[@]} = 0 ] || ccache --show-stats

# ---- The page's parts in the app: Friends, the display on the game picture, Controller skins, Keyboard & mouse (project.yml: build/web)
rm -rf "$OUT/web"
mkdir -p "$OUT/web"
(cd "$ROOT/web" && cp -R friends.html hud.html looks.html keys.html clip.html companionsettings.html padpicture.html css js fonts img pad "$OUT/web/")
# The emotes' sounds (the display plays them, web/js/emotes.js), the app's own small sounds (CtSound) and the
# controller presses' (web/js/presssounds.js)
mkdir -p "$OUT/web/sounds/presses" && cp -R "$ROOT/web/sounds/emotes" "$ROOT/web/sounds/entrances" "$OUT/web/sounds/" && cp "$ROOT"/web/sounds/*.flac "$OUT/web/sounds/"
cp "$ROOT/web/sounds/presses/presses.mp3" "$ROOT/web/sounds/presses/presses.json" "$OUT/web/sounds/presses/"
# Going live (web/js/live/bridge.js): its pages, the desktop's own OBS pages for the scenes, the alerts
# and the Twitch elements with their icons, and the alerts' sounds and the scenes' music
(cd "$ROOT/web" && cp live.html livesettings.html livescene.html livealerts.html livealertslayer.html livetwitch.html livechat.html looknotice.html "$OUT/web/")
mkdir -p "$OUT/web/live/obs/twitch" "$OUT/web/live/sounds"
# ... the pictures of its settings' previews
mkdir -p "$OUT/web/live/preview" && cp "$ROOT"/gui/src/qml/scenes/preview/*.jpg "$OUT/web/live/preview/"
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
# ctown.h: one's own console and game computer's quality, microphone, waking and Steam), the renderer (ctrender.h:
# Settings › Picture); going live (ctlive.h), the companion beside this device (ctcompanion.h) and the stream scenes' looks
# (ctlooks.h, where there is one)
cp "$ROOT/mobile/core/include/ctmobile.h" "$ROOT/mobile/core/include/ctroom.h" "$ROOT/mobile/core/include/ctguest.h" "$ROOT/mobile/core/include/ctown.h" \
	"$ROOT/mobile/core/include/ctrender.h" "$ROOT/mobile/core/include/ctlive.h" "$ROOT/mobile/core/include/ctclip.h" "$ROOT/mobile/core/include/ctcompanion.h" "$H/"
LOOKS_HEADER=""
if [ -f "$ROOT/mobile/core/include/ctlooks.h" ]; then
	cp "$ROOT/mobile/core/include/ctlooks.h" "$H/"
	LOOKS_HEADER='    header "ctlooks.h"'
fi
cat > "$H/module.modulemap" <<MAP
module CTCore {
    header "ctmobile.h"
    header "ctroom.h"
    header "ctrender.h"
    header "ctguest.h"
    header "ctown.h"
    header "ctlive.h"
    header "ctclip.h"
    header "ctcompanion.h"
$LOOKS_HEADER
    export *
}
MAP
LIBRARIES=()
for p in "${PLATFORMS[@]}"; do LIBRARIES+=(-library "$OUT/libctcore-$p.a" -headers "$H"); done
xcodebuild -create-xcframework "${LIBRARIES[@]}" \
	-output "$OUT/CTCore.xcframework" > /dev/null
echo "Built $OUT/CTCore.xcframework"
