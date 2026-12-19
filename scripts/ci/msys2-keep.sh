#!/bin/bash
# Puts the MSYS2 packages that scripts/ci/msys2-lock.json names into the project's own copy,
# so that the Windows build does not depend on MSYS2, which deletes a package file 1.75 years
# after a newer one took its place.
#
#   scripts/ci/msys2-keep.sh             adds the files that the copy does not have yet
#   scripts/ci/msys2-keep.sh --dry-run   only says which ones those are
#
# The copy is the pre-release "windows-build-packages" of this repository: never its latest
# release, so no app takes it for a new version. Files stay in it for good: the source of an
# older version still finds the ones its own lock file names. Run it on your own machine after
# a renewal (docs/releasing.md, "The Windows build's libraries"); it needs gh signed in to the
# project's account, python3, and some 60 MB free while it runs.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

REPOSITORY="${PSRPT_REPOSITORY:-Crypto90/ControlTogether}"
TAG=windows-build-packages
LOCK=scripts/ci/msys2-lock.json
DRY_RUN=
case "${1:-}" in
	"") ;;
	--dry-run) DRY_RUN=1 ;;
	*) echo "usage: $0 [--dry-run]" >&2; exit 1 ;;
esac

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# What the copy has: "<sha256> <name>" a line. No release of that name is an empty copy, any
# other answer than that (no network, not signed in) ends here
if gh api --paginate "repos/$REPOSITORY/releases/tags/$TAG" \
		--jq '.assets[] | (.digest // "" | ltrimstr("sha256:")) + " " + .name' > "$WORK/there" 2> "$WORK/problem"; then
	EXISTS=1
elif grep -q "HTTP 404" "$WORK/problem"; then
	EXISTS=
	: > "$WORK/there"
else
	cat "$WORK/problem" >&2
	echo "error: cannot see whether $REPOSITORY has the release $TAG" >&2
	exit 1
fi

python3 scripts/ci/msys2-fetch.py download --lock "$LOCK" --to "$WORK/files"

NEW=()
for file in "$WORK"/files/*; do
	name="$(basename "$file")"
	sum="$(python3 -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' "$file")"
	if grep -qxF "$sum $name" "$WORK/there"; then
		continue
	elif grep -qF " $name" "$WORK/there"; then
		echo "error: the copy has another file called $name: look at it before anything replaces it, older lock files may name it" >&2
		exit 1
	fi
	NEW+=("$file")
	echo "  new: $name ($(($(wc -c < "$file") / 1024)) KB)"
done

if [ "${#NEW[@]}" -eq 0 ]; then
	echo "The copy has every package of $LOCK already"
	exit 0
fi
if [ -n "$DRY_RUN" ]; then
	echo "${#NEW[@]} files to add to https://github.com/$REPOSITORY/releases/tag/$TAG (nothing uploaded)"
	exit 0
fi

if [ -z "$EXISTS" ]; then
	gh release create "$TAG" -R "$REPOSITORY" --prerelease --latest=false \
		--title "Libraries for building the Windows app" \
		--notes "Not a version of ControlTogether: nothing here is for installing. These are the packages of [MSYS2](https://packages.msys2.org/) that the Windows build uses, unchanged, kept so that it can always be made again. \`scripts/ci/msys2-lock.json\` names them with their SHA-256; each has its licence inside (\`clang64/share/licenses\`), and its sources are at MSYS2."
fi
gh release upload "$TAG" -R "$REPOSITORY" "${NEW[@]}"
echo "${#NEW[@]} files added to https://github.com/$REPOSITORY/releases/tag/$TAG"
