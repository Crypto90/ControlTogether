#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# OpenSSL's libcrypto for the Android app, built from its source with the NDK, one static library
# for each ABI the app ships: arm64-v8a (phones, the Shield, newer Fire TV), armeabi-v7a (older
# Fire TV sticks, 32-bit TVs), x86_64 (the emulator).
#
#   ANDROID_NDK_ROOT=… scripts/build-openssl.sh [out dir, default: build/openssl-android]
#
# Result: <out>/<abi>/include, <out>/<abi>/lib/libcrypto.a, libssl.a

set -euo pipefail

VERSION=3.5.10
SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
API=24

HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$HERE/build/openssl-android}"
NDK="${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-}}}"
[ -n "$NDK" ] && [ -d "$NDK" ] || { echo "Set ANDROID_NDK_ROOT to the NDK."; exit 1; }
export ANDROID_NDK_ROOT="$NDK"

case "$(uname -s)" in
	Darwin) HOST_TAG=darwin-x86_64 ;;
	*) HOST_TAG=linux-x86_64 ;;
esac
export PATH="$NDK/toolchains/llvm/prebuilt/$HOST_TAG/bin:$PATH"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
curl -fsSL -o "$WORK/openssl.tar.gz" "https://github.com/openssl/openssl/releases/download/openssl-$VERSION/openssl-$VERSION.tar.gz"
echo "$SHA256  $WORK/openssl.tar.gz" | sha256sum -c - 2>/dev/null || echo "$SHA256  $WORK/openssl.tar.gz" | shasum -a 256 -c -

for pair in arm64-v8a:android-arm64 armeabi-v7a:android-arm x86_64:android-x86_64; do
	ABI="${pair%%:*}"
	TARGET="${pair##*:}"
	if [ -f "$OUT/$ABI/lib/libcrypto.a" ]; then
		echo "$ABI: already built"
		continue
	fi
	rm -rf "$WORK/src"
	mkdir -p "$WORK/src"
	tar xzf "$WORK/openssl.tar.gz" -C "$WORK/src" --strip-components=1
	(
		cd "$WORK/src"
		./Configure "$TARGET" -D__ANDROID_API__=$API --prefix="$OUT/$ABI" --libdir=lib \
			no-shared no-tests no-apps no-docs no-engine no-dso no-ui-console > /dev/null
		make -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" build_libs > /dev/null
		make install_dev > /dev/null
	)
	echo "$ABI: $(du -sh "$OUT/$ABI/lib/libcrypto.a" | cut -f1)"
done
