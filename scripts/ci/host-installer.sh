#!/bin/bash
# Writes the install command's script for a release (docs/game-computer.md):
#
#   curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash
#
# from scripts/install-controltogether-host.sh.in, with the release's version and the SHA-256
# sums of controltogether-host's own AppImages baked in (from the .sha256 files next to them), so
# that it installs exactly those files and nothing else. (The repository under the old name gets a copy
# named install-psrpt-host.sh, its name before 0.9.0: scripts/bridge-release.sh.)
#
#   scripts/ci/host-installer.sh VERSION DIR [OUT] [--only ARCH]
#
# DIR holds controltogether-host-VERSION-linux-x86_64.AppImage.sha256 and ...-aarch64....sha256.
# OUT is DIR/install-controltogether-host.sh unless given; a .sha256 is written next to it, like
# every file of a release has. --only ARCH takes the sum of that processor only (the build job's
# check of itself): the other one is left out, and the script says it has none for it.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

VERSION="${1:?usage: $0 VERSION DIR [OUT] [--only ARCH]}"
DIR="${2:?usage: $0 VERSION DIR [OUT] [--only ARCH]}"
shift 2
OUT="$DIR/install-controltogether-host.sh"
ONLY=""
while [ "$#" -gt 0 ]; do
	case "$1" in
		--only) ONLY="${2:?--only x86_64 or aarch64}"; shift 2 ;;
		*) OUT="$1"; shift ;;
	esac
done

sum_of() {
	local arch="$1" file="$DIR/controltogether-host-$VERSION-linux-$1.AppImage.sha256" sum
	if [ -n "$ONLY" ] && [ "$ONLY" != "$arch" ]; then
		echo none
		return
	fi
	if [ ! -f "$file" ]; then
		echo "error: $file is missing: the install command would have nothing to install for $arch." >&2
		exit 1
	fi
	sum="$(cut -d ' ' -f 1 "$file" | head -n 1)"
	if ! [[ "$sum" =~ ^[0-9a-f]{64}$ ]]; then
		echo "error: $file holds no SHA-256 sum." >&2
		exit 1
	fi
	echo "$sum"
}

X86_64="$(sum_of x86_64)"
AARCH64="$(sum_of aarch64)"
# The version goes into a URL and a file name: nothing else than a tag's characters
if ! [[ "$VERSION" =~ ^[0-9A-Za-z._-]+$ ]]; then
	echo "error: \"$VERSION\" is no version." >&2
	exit 1
fi

sed -e "s/@VERSION@/$VERSION/g" -e "s/@SHA256_X86_64@/$X86_64/g" -e "s/@SHA256_AARCH64@/$AARCH64/g" \
	scripts/install-controltogether-host.sh.in > "$OUT"
if grep -q '@[A-Z0-9_]*@' "$OUT"; then
	echo "error: $OUT still has a placeholder:" >&2
	grep -n '@[A-Z0-9_]*@' "$OUT" >&2
	exit 1
fi
chmod 755 "$OUT"
if [ -z "$ONLY" ]; then
	( cd "$(dirname "$OUT")" && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256" )
fi
echo "Wrote $OUT (controltogether-host $VERSION; x86_64 ${X86_64:0:12}..., aarch64 ${AARCH64:0:12}...)"
