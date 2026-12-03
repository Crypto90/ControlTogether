#!/bin/bash
# The release of the repository under the project's old name, Crypto90/PSRemotePlayTogether (docs/releasing.md,
# "The repository under the old name"). Apps before 0.9.0 and game computers of 0.8.x ask only that repository,
# and take only files named PSRemotePlayTogether-<version>-… and psrpt-host-<version>-…; the install command of
# then fetches install-psrpt-host.sh from it. ControlTogether's own releases carry the new names alone (from
# 0.9.8 on), so this fetches the new files of a published release, names copies of them the old way
# (scripts/ci/old-name-copies.sh: the same bytes, each .sha256 naming its copy), checks each copy against its
# .sha256, and publishes the copies as a release of the same tag there.
#
# Run once "Publish the release" is done, with gh signed in to an account that may write to both repositories:
#   scripts/bridge-release.sh 0.9.8
# It needs room for one release's files (about 2.6 GB) while it runs, in $TMPDIR, and removes them afterwards.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
VERSION="${1:?usage: $0 VERSION}"
case "$VERSION" in
	*[!0-9.]* | "") echo "a plain version such as 0.9.8, not $VERSION" >&2; exit 2 ;;
esac
NEW=Crypto90/ControlTogether
OLD=Crypto90/PSRemotePlayTogether
DIR="$(mktemp -d)"
trap 'rm -rf "$DIR"' EXIT

gh release download "v$VERSION" -R "$NEW" -D "$DIR" \
	-p "ControlTogether-$VERSION-*" -p "controltogether-host-$VERSION-*" -p "install-controltogether-host.sh*"
# The apps for phones and tablets came after the rename: nothing there looks for them under the old name
rm -f "$DIR/ControlTogether-$VERSION-android.apk" "$DIR/ControlTogether-$VERSION-android.apk.sha256" \
	"$DIR/ControlTogether-$VERSION-ios-unsigned.ipa" "$DIR/ControlTogether-$VERSION-ios-unsigned.ipa.sha256"
scripts/ci/old-name-copies.sh "$DIR" >/dev/null

# Only the copies go there
mkdir "$DIR/old"
mv "$DIR"/PSRemotePlayTogether-"$VERSION"-* "$DIR"/psrpt-host-"$VERSION"-* "$DIR"/install-psrpt-host.sh "$DIR"/install-psrpt-host.sh.sha256 "$DIR/old/"
if command -v sha256sum >/dev/null; then SUM=(sha256sum -c); else SUM=(shasum -a 256 -c); fi
(cd "$DIR/old" && for sums in *.sha256; do "${SUM[@]}" "$sums"; done)
ls -la "$DIR/old"

NOTES="PSRemotePlayTogether is now **ControlTogether**: https://github.com/Crypto90/ControlTogether

This release only carries the update for apps from before the rename (0.5.2 to 0.8.3) and for game computers: they find it here under the old names, install it, and follow ControlTogether from then on. To download the app, go to https://controltogether.com"
gh release create "v$VERSION" -R "$OLD" --title "PSRemotePlayTogether is now ControlTogether ($VERSION)" \
	--notes "$NOTES" --target main "$DIR"/old/*
