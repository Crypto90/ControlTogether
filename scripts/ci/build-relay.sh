#!/bin/bash
# CI entry point: builds controltogether-relay, the relay a host can run on a server of its own
# (docs/relay.md), as one file that needs nothing next to it.
#
#   scripts/ci/build-relay.sh linux     inside docker.io/library/alpine (x86_64 or aarch64):
#                                       a static binary for any Linux of that processor type
#   scripts/ci/build-relay.sh macos     on a Mac with Homebrew: OpenSSL linked in
#   scripts/ci/build-relay.sh windows   after scripts/ci/setup-windows-cross.sh (debian:trixie):
#                                       cross-compiled, OpenSSL and the C++ runtime linked in
#
# To run the Linux one locally (bash comes first, Alpine has none):
#
#   docker run --rm -v "$PWD:/work" -w /work docker.io/library/alpine:3.22 \
#       sh -c 'apk add --no-cache bash && scripts/ci/build-relay.sh linux'
#
# Result: dist/controltogether-relay-<version>-<system>-<arch>[.exe] with its .sha256. Where the
# build machine can run what was built, the relay's tests run on the way.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

SYSTEM="${1:-}"
VERSION="$(scripts/ci/version.sh)"
BUILD_DIR="${PSRPT_RELAY_BUILD_DIR:-build_relay_$SYSTEM}"
# What the relay says it is: the version of the release, or of the build between releases
CMAKE_ARGS=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCOPLAY_ENABLE_SIM=OFF -DCOPLAY_ENABLE_RELAY=ON
	-DCOPLAY_RELAY_STATIC=ON -DOPENSSL_USE_STATIC_LIBS=TRUE "-DPSRPT_RELAY_VERSION=$VERSION")
# A libdatachannel source tree to use instead of downloading one (a build without network)
if [ -n "${COPLAY_LIBDATACHANNEL_DIR:-}" ]; then
	CMAKE_ARGS+=("-DCOPLAY_LIBDATACHANNEL_DIR=$COPLAY_LIBDATACHANNEL_DIR")
fi
mkdir -p dist

# Runs the relay's tests twice at most: the network tests run against real timers, and on a
# loaded build machine one of them can miss its deadline
run_tests() {
	local log="$BUILD_DIR/relay-tests.log"
	if ! "$@" relay > "$log" 2>&1; then
		awk '/^[a-z_0-9]+$/ { name = $0 } /FAILED/ { print name ": " $0 }' "$log" >&2
		echo "note: running the relay's tests once more" >&2
		if ! "$@" relay > "$log" 2>&1; then
			awk '/^[a-z_0-9]+$/ { name = $0 } /FAILED/ { print name ": " $0 }' "$log" >&2
			tail -1 "$log" >&2
			exit 1
		fi
	fi
	tail -1 "$log"
}

case "$SYSTEM" in
	linux)
		ARCH="$(uname -m)"
		[ "$ARCH" = aarch64 ] && ARCH=arm64
		OUT="dist/controltogether-relay-$VERSION-linux-$ARCH"
		echo "== Building controltogether-relay $VERSION for linux-$ARCH"
		if command -v apk >/dev/null; then
			apk add --no-cache build-base cmake ninja git linux-headers openssl-dev openssl-libs-static >/dev/null
		fi
		cmake -S coplay -B "$BUILD_DIR" "${CMAKE_ARGS[@]}"
		cmake --build "$BUILD_DIR" --target controltogether-relay coplay-tests
		echo "== The relay's tests"
		run_tests "$BUILD_DIR/coplay-tests"
		cp "$BUILD_DIR/controltogether-relay" "$OUT"
		strip "$OUT"
		"./$OUT" --version
		# One file: nothing it loads at start
		if readelf -d "$OUT" | grep -q NEEDED; then
			echo "error: $OUT is not static:" >&2
			readelf -d "$OUT" | grep NEEDED >&2
			exit 1
		fi
		;;
	macos)
		ARCH="$(uname -m)"
		OUT="dist/controltogether-relay-$VERSION-macos-$ARCH"
		echo "== Building controltogether-relay $VERSION for macos-$ARCH"
		BP="$(brew --prefix)"
		cmake -S coplay -B "$BUILD_DIR" "${CMAKE_ARGS[@]}" -DOPENSSL_ROOT_DIR="$BP/opt/openssl@3"
		cmake --build "$BUILD_DIR" --target controltogether-relay coplay-tests
		echo "== The relay's tests"
		run_tests "$BUILD_DIR/coplay-tests"
		cp "$BUILD_DIR/controltogether-relay" "$OUT"
		strip "$OUT"
		# Signed again after strip, ad hoc: Apple silicon runs nothing unsigned
		codesign --force -s - "$OUT"
		"./$OUT" --version
		# Only what every Mac has
		if otool -L "$OUT" | tail -n +2 | grep -v -e '^\s*/usr/lib/' -e '^\s*/System/'; then
			echo "error: $OUT needs libraries a Mac does not have (above)" >&2
			exit 1
		fi
		;;
	windows)
		OUT="dist/controltogether-relay-$VERSION-windows-x64.exe"
		echo "== Building controltogether-relay $VERSION for windows-x64"
		export PSRPT_WIN_ROOT="${PSRPT_WIN_ROOT:-/opt/psrpt-win}"
		[ -x "$PSRPT_WIN_ROOT/llvm-mingw/bin/x86_64-w64-mingw32-clang" ] || scripts/ci/setup-windows-cross.sh
		cmake -S coplay -B "$BUILD_DIR" "${CMAKE_ARGS[@]}" -DCOPLAY_ENABLE_TESTS=OFF \
			-DCMAKE_TOOLCHAIN_FILE="$PWD/scripts/ci/windows-toolchain.cmake"
		cmake --build "$BUILD_DIR" --target controltogether-relay
		cp "$BUILD_DIR/controltogether-relay.exe" "$OUT"
		"$PSRPT_WIN_ROOT/llvm-mingw/bin/llvm-strip" "$OUT"
		# Only DLLs that come with Windows: no OpenSSL, no C++ runtime next to it
		DLLS="$("$PSRPT_WIN_ROOT/llvm-mingw/bin/llvm-objdump" -p "$OUT" | sed -n 's/^\s*DLL Name: //p' | sort -u)"
		echo "$DLLS" | sed 's/^/   imports /'
		if echo "$DLLS" | grep -i -v -E '^(kernel32|user32|advapi32|ws2_32|crypt32|bcrypt|iphlpapi|shell32|ole32|secur32|ntdll|api-ms-win-.*)\.dll$'; then
			echo "error: $OUT needs DLLs that do not come with Windows (above)" >&2
			exit 1
		fi
		if command -v wine >/dev/null; then
			export WINEPREFIX="${WINEPREFIX:-$(mktemp -d)/wine}"
			export WINEDEBUG="${WINEDEBUG:-fixme-all}"
			wine "$OUT" --version
		else
			echo "note: wine is not installed, the relay was not run"
		fi
		;;
	*)
		echo "usage: $0 linux|macos|windows" >&2
		exit 2
		;;
esac

( cd dist && { sha256sum "$(basename "$OUT")" 2>/dev/null || shasum -a 256 "$(basename "$OUT")"; } > "$(basename "$OUT").sha256" )
ls -l "$OUT"
