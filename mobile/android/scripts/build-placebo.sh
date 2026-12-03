#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# libplacebo for the Android app: the desktop's renderer, the same version (scripts/build-libplacebo.sh),
# for Settings › Picture's Rendering and Your screen (mobile/core/src/ctrender.cpp). OpenGL ES only
# (the app hands it the screen's EGL context), one static library for each ABI the app ships.
# Needs meson, ninja and Python 3.
#
#   ANDROID_NDK_ROOT=… scripts/build-placebo.sh [out dir, default: build/placebo-android]
#
# Result: <out>/<abi>/include, <out>/<abi>/lib/libplacebo.a

set -euo pipefail

TAG=v7.387.0
API=24

HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$HERE/build/placebo-android}"
NDK="${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-}}}"
[ -n "$NDK" ] && [ -d "$NDK" ] || { echo "Set ANDROID_NDK_ROOT to the NDK."; exit 1; }

case "$(uname -s)" in
	Darwin) HOST_TAG=darwin-x86_64 ;;
	*) HOST_TAG=linux-x86_64 ;;
esac
TC="$NDK/toolchains/llvm/prebuilt/$HOST_TAG/bin"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
git clone --quiet --depth 1 --branch "$TAG" --recurse-submodules --shallow-submodules \
	https://github.com/haasn/libplacebo.git "$WORK/src" 2> /dev/null

for spec in arm64-v8a:aarch64-linux-android:aarch64:aarch64 armeabi-v7a:armv7a-linux-androideabi:arm:armv7 \
	x86_64:x86_64-linux-android:x86_64:x86_64; do
	IFS=: read -r ABI TRIPLE FAMILY CPU <<< "$spec"
	if [ -f "$OUT/$ABI/lib/libplacebo.a" ]; then
		echo "$ABI: already built"
		continue
	fi
	cat > "$WORK/$ABI.ini" <<EOF
[binaries]
c = '$TC/$TRIPLE$API-clang'
cpp = '$TC/$TRIPLE$API-clang++'
ar = '$TC/llvm-ar'
strip = '$TC/llvm-strip'

[host_machine]
system = 'android'
cpu_family = '$FAMILY'
cpu = '$CPU'
endian = 'little'
EOF
	# The app links the C++ library statically (ANDROID_STL=c++_static), as for the rest of it
	meson setup "$WORK/build-$ABI" "$WORK/src" --cross-file "$WORK/$ABI.ini" --prefix "$OUT/$ABI" --libdir lib \
		--buildtype release -Db_staticpic=true -Ddefault_library=static \
		-Dvulkan=disabled -Dopengl=enabled -Dgl-proc-addr=disabled -Dd3d11=disabled \
		-Dglslang=disabled -Dshaderc=disabled -Dlcms=disabled -Ddovi=disabled -Dlibdovi=disabled \
		-Ddemos=false -Dtests=false -Dbench=false -Dfuzz=false -Dunwind=disabled -Dxxhash=disabled \
		> "$WORK/setup-$ABI.log" 2>&1 || { tail -40 "$WORK/setup-$ABI.log"; exit 1; }
	ninja -C "$WORK/build-$ABI" install > "$WORK/ninja-$ABI.log" 2>&1 || { tail -40 "$WORK/ninja-$ABI.log"; exit 1; }
	echo "$ABI: $(du -sh "$OUT/$ABI/lib/libplacebo.a" | cut -f1)"
done
