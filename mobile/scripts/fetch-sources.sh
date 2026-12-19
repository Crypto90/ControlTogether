#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# The libraries the shared core otherwise downloads each time it is configured, once for every platform
# and processor type: libdatachannel (with the three parts of it that are built), Opus, json-c and
# miniupnpc. Here they come once, into one folder that mobile.yml caches, and a download that breaks off
# is tried again: on 2026-12-18 a single "SSL connection timeout" failed whole runs.
#
#   mobile/scripts/fetch-sources.sh <dir>      then CMake with -DCTMOBILE_SOURCES=<dir>
#
# Addresses, versions and Opus' checksum are read from the CMake files, the one place that has them.
# Each library is made in a new temporary folder and moved into <dir> when it is complete: what is in
# <dir> is whole, and nothing there is ever deleted (for other versions, give another folder).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
mkdir -p "${1:?usage: fetch-sources.sh <dir>}"
DIR="$(cd "$1" && pwd)"

# The word after KEY in a CMake file: exactly one, or this script no longer reads it right
value() { # file key
	local v
	v="$(sed -nE "s/^[[:space:]]*$2[[:space:]]+([^[:space:])]+).*/\1/p" "$ROOT/$1")"
	[ -n "$v" ] && [ "$(wc -l <<< "$v")" -eq 1 ] || { echo "fetch-sources.sh: no single $2 in $1" >&2; exit 1; }
	echo "$v"
}
again() { # the command, up to five times, waiting longer each time
	local n
	for n in 1 2 3 4 5; do
		"$@" && return 0
		[ "$n" = 5 ] || { echo "fetch-sources.sh: try $n failed: $*" >&2; sleep $((n * 10)); }
	done
	return 1
}
sha256() { if command -v sha256sum > /dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

archive() { # name url [sha256]
	local work
	[ ! -d "$DIR/$1" ] || return 0
	work="$(mktemp -d)"
	again curl -fsSL --connect-timeout 20 --max-time 300 -o "$work/archive.tar.gz" "$2"
	[ -z "${3:-}" ] || [ "$(sha256 "$work/archive.tar.gz")" = "$3" ] || { echo "fetch-sources.sh: $2 is not the pinned file" >&2; exit 1; }
	mkdir "$work/$1"
	# (as root, in a container, tar would give the files to the archive's own users)
	tar xzf "$work/archive.tar.gz" -C "$work/$1" --strip-components=1 --no-same-owner
	mv "$work/$1" "$DIR/$1"
}
checkout() { # name repository commit submodule...
	local work commit="$3"
	[ ! -d "$DIR/$1" ] || return 0
	work="$(mktemp -d)/$1"
	git init -q "$work"
	git -C "$work" remote add origin "$2"
	again git -C "$work" fetch -q --depth 1 origin "$commit"
	git -C "$work" -c advice.detachedHead=false checkout -q FETCH_HEAD
	[ "$(git -C "$work" rev-parse HEAD)" = "$commit" ] || { echo "fetch-sources.sh: $2 gave another commit" >&2; exit 1; }
	again git -C "$work" submodule update -q --init --depth 1 -- "${@:4}"
	mv "$work" "$DIR/$1"
}

opus_hash="$(value mobile/core/CMakeLists.txt URL_HASH)"
read -r -a parts <<< "$(sed -nE 's/^[[:space:]]*GIT_SUBMODULES[[:space:]]+(.*)$/\1/p' "$ROOT/coplay/CMakeLists.txt")"
[ "${#parts[@]}" -gt 0 ] || { echo "fetch-sources.sh: no GIT_SUBMODULES in coplay/CMakeLists.txt" >&2; exit 1; }
checkout libdatachannel "$(value coplay/CMakeLists.txt GIT_REPOSITORY)" "$(value coplay/CMakeLists.txt GIT_TAG)" "${parts[@]}"
archive opus "$(value mobile/core/CMakeLists.txt URL)" "${opus_hash#SHA256=}"
archive json-c "$(value cmake/JsoncExternalProject.cmake URL)"
archive miniupnpc "$(value cmake/MiniupnpcExternalProject.cmake URL)"
echo "The core's libraries are in $DIR: $(cd "$DIR" && ls -d */ | tr -d / | tr '\n' ' ')"
