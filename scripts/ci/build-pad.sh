#!/bin/bash
# CI entry point: builds controltogether-pad (docs/pad-helper.md), the program that CryptoPad
# starts to play on a PS5, a PS4 or a ControlTogether game computer with the controller only, as
# one file that needs nothing next to it, and packs it with its licences.
#
#   scripts/ci/build-pad.sh linux     inside docker.io/library/alpine (x86_64): a static
#                                     binary for any Linux
#   scripts/ci/build-pad.sh macos     on a Mac with Homebrew (openssl@3, protobuf@29): OpenSSL
#                                     linked in, the rest comes with every Mac
#   scripts/ci/build-pad.sh windows   after scripts/ci/setup-windows-cross.sh (debian:trixie):
#                                     cross-compiled, OpenSSL and the C runtime linked in
#
# To run the Linux one locally (bash comes first, Alpine has none):
#
#   docker run --rm -v "$PWD:/work" -w /work docker.io/library/alpine:3.22 \
#       sh -c 'apk add --no-cache bash && scripts/ci/build-pad.sh linux'
#
# Needs the submodules third-party/nanopb, third-party/jerasure, third-party/gf-complete and
# test/munit, and curl's headers (the submodule third-party/curl, or the system's).
#
# Result: dist-pad/controltogether-pad-<linux|macos|windows>.zip with its .sha256: the program,
# LICENSE.txt, THIRD-PARTY.txt and README.txt. Where the build machine can run what was built,
# its tests (test/pad.c, and test/pad_gc.cpp with a game computer of co-play's own on 127.0.0.1)
# run on the way, and the program is tried against this machine itself (127.0.0.1), never a
# console or a game computer.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

SYSTEM="${1:-}"
VERSION="$(scripts/ci/version.sh)"
BUILD_DIR="${PSRPT_PAD_BUILD_DIR:-build_pad_$SYSTEM}"
OUT_DIR=dist-pad
CMAKE_ARGS=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DPAD_STATIC=ON -DOPENSSL_USE_STATIC_LIBS=TRUE
	"-DPSRPT_PAD_VERSION=$VERSION")
COMMIT="${GITHUB_SHA:-$(git rev-parse HEAD 2>/dev/null || echo unknown)}"
mkdir -p "$OUT_DIR"

# Tries the program against 127.0.0.1, where no console and no game computer answers: what it
# prints and how it ends.
#   smoke [RUNNER...] EXE     (RUNNER: wine for the Windows one)
# Only lines that start with "{" count: a runner may print its own on stdout. SMOKE_HOLD_S is how
# long stdin stays open, longer than the start of the program and its one try. The game
# computers' port is 1, where nothing listens (an app open on this machine answers on 9413).
smoke() {
	local out code keys hold="${SMOKE_HOLD_S:-3}"
	echo "== Trying controltogether-pad against 127.0.0.1"
	out="$("$@" --version 2>/dev/null | grep '^{' || true)"
	echo "$out" | grep -q '"targets":\["ps5","ps4","gc"\]' || { echo "error: --version printed: $out" >&2; exit 1; }
	out="$("$@" discover --host 127.0.0.1 --port 1 --timeout-ms 300 2>/dev/null | grep '^{' || true)"
	# Nothing answered: on a Mac first why that may be (its question about the local network)
	if [ "$SYSTEM" = macos ]; then
		[ "$(echo "$out" | head -1 | cut -c1-49)" = '{"event":"warning","code":"local_network","messag' ] \
			&& [ "$(echo "$out" | sed -n 2p)" = '{"event":"done"}' ] && [ "$(echo "$out" | wc -l | tr -d ' ')" = 2 ] \
			|| { echo "error: discover printed: $out" >&2; exit 1; }
	else
		[ "$out" = '{"event":"done"}' ] || { echo "error: discover printed: $out" >&2; exit 1; }
	fi
	code=0
	out="$("$@" play --host 127.0.0.1 2>/dev/null)" || code=$?
	[ "$code" = 2 ] && echo "$out" | grep -q '"code":"bad_arguments"' \
		|| { echo "error: play without --target: exit $code, $out" >&2; exit 1; }
	keys='{"regist_key":"61316232633364340000000000000000","rp_key":"00112233445566778899aabbccddeeff"}'
	# The warning about the bad line and the end of the one try come from two threads, and once in a while the try is
	# the quicker one: up to three goes
	local go
	for go in 1 2 3; do
		code=0
		out="$({ printf '%s\r\n{"buttons":1}\nnot json\n' "$keys"; sleep "$hold"; } \
			| "$@" play --host 127.0.0.1 --target ps5 --retry-seconds 0 2>/dev/null)" || code=$?
		out="$(echo "$out" | grep '^{' || true)"
		echo "$out" | sed 's/^/   /'
		[ "$code" = 1 ] && [ "$(echo "$out" | head -1)" = '{"event":"connecting"}' ] \
			&& echo "$out" | grep -q '^{"event":"quit","reason":"[a-z_]*"' \
			&& [ "$(echo "$out" | tail -1 | cut -c1-17)" = '{"event":"error",' ] \
			|| { echo "error: play against 127.0.0.1 ended with $code and the lines above" >&2; exit 1; }
		echo "$out" | grep -q '^{"event":"warning","code":"bad_input"' && break
		[ "$go" != 3 ] || { echo "error: play said nothing about the bad line on stdin, three times" >&2; exit 1; }
	done

	# A game computer: it tries for 4 seconds, then nobody answered
	keys='{"app_id":"00112233445566778899aabbccddeeff","pair_key":"00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"}'
	code=0
	out="$({ printf '%s\r\n{"buttons":1}\nnot json\n' "$keys"; sleep "$((hold + 5))"; } \
		| "$@" play --host 127.0.0.1 --target gc --port 1 --retry-seconds 0 2>/dev/null)" || code=$?
	out="$(echo "$out" | grep '^{' || true)"
	echo "$out" | sed 's/^/   /'
	[ "$code" = 1 ] && [ "$(echo "$out" | head -1)" = '{"event":"connecting"}' ] \
		&& echo "$out" | grep -q '^{"event":"warning","code":"bad_input"' \
		&& echo "$out" | grep -q '^{"event":"quit","reason":"no_answer"' \
		&& echo "$out" | tail -1 | grep -q '^{"event":"error","code":"no_answer"' \
		|| { echo "error: play --target gc against 127.0.0.1 ended with $code and the lines above" >&2; exit 1; }
	code=0
	out="$("$@" pair --host 127.0.0.1 --port 1 </dev/null 2>/dev/null)" || code=$?
	[ "$code" = 1 ] && echo "$out" | grep '^{' | tail -1 | grep -q '^{"event":"error","code":"no_answer"' \
		|| { echo "error: pair against 127.0.0.1 ended with $code: $out" >&2; exit 1; }
	out="$("$@" wake --host 127.0.0.1 --target gc --mac aa:bb:cc:dd:ee:ff 2>/dev/null | grep '^{' || true)"
	echo "$out" | grep -q '^{"event":"woken","packets":[1-9]' || { echo "error: wake --target gc printed: $out" >&2; exit 1; }
}

# The zip: the program, its licence, what is linked into it, and where its source is
pack() {
	local exe="$1" name="$2" openssl stage zip dest
	openssl="OpenSSL $(cat "$BUILD_DIR/openssl-version.txt")"
	stage="$BUILD_DIR/stage"
	zip="controltogether-pad-$SYSTEM.zip"
	dest="$PWD/$OUT_DIR/$zip"
	rm -rf "$stage" && mkdir -p "$stage"
	cp "$exe" "$stage/$name"
	cp LICENSES/AGPL-3.0-only-OpenSSL.txt "$stage/LICENSE.txt"
	{
		echo "controltogether-pad links these in, each under its own licence."
		echo
		echo "== $openssl (libcrypto): Apache License 2.0, https://www.openssl.org/source/"
		echo
		cat pad/licenses/OpenSSL-LICENSE.txt
		echo
		echo "== nanopb: zlib licence"
		echo
		cat third-party/nanopb/LICENSE.txt
		echo
		echo "== Jerasure: BSD 3-clause"
		echo
		cat third-party/jerasure/License.txt
		echo
		echo "== GF-Complete: BSD 3-clause"
		echo
		cat third-party/gf-complete/License.txt
	} > "$stage/THIRD-PARTY.txt"
	cat > "$stage/README.txt" <<EOF
controltogether-pad $VERSION

Plays on a PS5 or PS4 over Remote Play, or on a ControlTogether game computer (a Steam Deck,
Steam Machine or PC running controltogether-host), with the controller only: a program such as
CryptoPad starts it, passes a controller of this computer through and gets rumble and trigger
effects back. JSON lines on stdin and stdout; the interface:
https://github.com/Crypto90/ControlTogether/blob/$COMMIT/docs/pad-helper.md

Part of ControlTogether, built on chiaki-ng. Licence: GNU AGPL 3.0 with the additional
permission for OpenSSL (LICENSE.txt). Its source, exactly as built here:
https://github.com/Crypto90/ControlTogether/tree/$COMMIT (pad/, lib/ and coplay/)
and $openssl, linked in: https://www.openssl.org/source/
EOF
	if [ "$SYSTEM" = windows ]; then
		sed -i 's/$/\r/' "$stage/README.txt" "$stage/LICENSE.txt" "$stage/THIRD-PARTY.txt"
	fi
	rm -f "$dest"
	( cd "$stage" && zip -q -X "$dest" "$name" README.txt LICENSE.txt THIRD-PARTY.txt )
	( cd "$OUT_DIR" && { sha256sum "$zip" 2>/dev/null || shasum -a 256 "$zip"; } > "$zip.sha256" )
	ls -l "$OUT_DIR/$zip"
}

case "$SYSTEM" in
	linux)
		[ "$(uname -m)" = x86_64 ] || echo "note: building on $(uname -m), the zip is named for linux all the same" >&2
		echo "== Building controltogether-pad $VERSION for linux-$(uname -m)"
		if command -v apk >/dev/null; then
			apk add --no-cache build-base cmake ninja git linux-headers openssl-dev openssl-libs-static \
				protoc py3-protobuf python3 curl-dev zip >/dev/null
		fi
		cmake -S pad -B "$BUILD_DIR" "${CMAKE_ARGS[@]}"
		cmake --build "$BUILD_DIR"
		echo "== The tests"
		"$BUILD_DIR/pad-tests"
		"$BUILD_DIR/pad-gc-tests"
		EXE="$BUILD_DIR/controltogether-pad"
		strip "$EXE"
		"$EXE" --version
		# One file: nothing it loads at start
		if readelf -d "$EXE" | grep -q NEEDED; then
			echo "error: $EXE is not static:" >&2
			readelf -d "$EXE" | grep NEEDED >&2
			exit 1
		fi
		smoke "$EXE"
		pack "$EXE" controltogether-pad
		;;
	macos)
		echo "== Building controltogether-pad $VERSION for macos-$(uname -m)"
		BP="$(brew --prefix)"
		# nanopb's generator needs the protobuf python module (as release-macos.sh)
		if [ ! -x "$BUILD_DIR/.venv/bin/python" ]; then
			python3 -m venv "$BUILD_DIR/.venv"
			"$BUILD_DIR/.venv/bin/pip" install --quiet 'protobuf>=5,<6'
		fi
		cmake -S pad -B "$BUILD_DIR" "${CMAKE_ARGS[@]}" -DOPENSSL_ROOT_DIR="$BP/opt/openssl@3" \
			-DPYTHON_EXECUTABLE="$PWD/$BUILD_DIR/.venv/bin/python" \
			-DCMAKE_PREFIX_PATH="$BP/opt/protobuf@29;$BP"
		cmake --build "$BUILD_DIR"
		echo "== The tests"
		"$BUILD_DIR/pad-tests"
		"$BUILD_DIR/pad-gc-tests"
		EXE="$BUILD_DIR/controltogether-pad"
		strip "$EXE"
		# Signed again after strip, ad hoc: Apple silicon runs nothing unsigned
		codesign --force -s - "$EXE"
		"$EXE" --version
		# Only what every Mac has
		if otool -L "$EXE" | tail -n +2 | grep -v -e '^\s*/usr/lib/' -e '^\s*/System/'; then
			echo "error: $EXE needs libraries a Mac does not have (above)" >&2
			exit 1
		fi
		smoke "$EXE"
		pack "$EXE" controltogether-pad
		;;
	windows)
		echo "== Building controltogether-pad $VERSION for windows-x64"
		export PSRPT_WIN_ROOT="${PSRPT_WIN_ROOT:-/opt/psrpt-win}"
		[ -x "$PSRPT_WIN_ROOT/llvm-mingw/bin/x86_64-w64-mingw32-clang" ] || scripts/ci/setup-windows-cross.sh
		# The build machine's Python runs nanopb's generator (as for the app's Windows build)
		cmake -S pad -B "$BUILD_DIR" "${CMAKE_ARGS[@]}" \
			-DCMAKE_TOOLCHAIN_FILE="$PWD/scripts/ci/windows-toolchain.cmake" \
			-DPYTHON_EXECUTABLE="$(command -v python3)"
		cmake --build "$BUILD_DIR"
		EXE="$BUILD_DIR/controltogether-pad.exe"
		"$PSRPT_WIN_ROOT/llvm-mingw/bin/llvm-strip" "$EXE"
		# Only DLLs that come with Windows: no OpenSSL, no C runtime next to it
		DLLS="$("$PSRPT_WIN_ROOT/llvm-mingw/bin/llvm-objdump" -p "$EXE" | sed -n 's/^\s*DLL Name: //p' | sort -u)"
		echo "$DLLS" | sed 's/^/   imports /'
		if echo "$DLLS" | grep -i -v -E '^(kernel32|user32|advapi32|ws2_32|wsock32|crypt32|bcrypt|iphlpapi|shell32|ole32|secur32|ntdll|api-ms-win-.*)\.dll$'; then
			echo "error: $EXE needs DLLs that do not come with Windows (above)" >&2
			exit 1
		fi
		if command -v wine >/dev/null; then
			export WINEPREFIX="${WINEPREFIX:-$(mktemp -d)/wine}"
			export WINEDEBUG="${WINEDEBUG:-fixme-all}"
			echo "== The tests (Wine)"
			wine "$BUILD_DIR/pad-tests.exe"
			wine "$BUILD_DIR/pad-gc-tests.exe"
			wine "$EXE" --version
			# Wine takes a while to start a program
			SMOKE_HOLD_S=15 smoke wine "$EXE"
		else
			echo "note: wine is not installed, the tests did not run"
		fi
		pack "$EXE" controltogether-pad.exe
		;;
	*)
		echo "usage: $0 linux|macos|windows" >&2
		exit 2
		;;
esac
