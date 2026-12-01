#!/bin/bash
# Apps before 0.9.0, when the project was called PSRemotePlayTogether, update themselves only from a
# release's files named PSRemotePlayTogether-<version>-… (gui/src/appupdate.cpp of then), and only from the
# repository under that name. So scripts/bridge-release.sh publishes a copy of each ControlTogether-… file
# there under that name, made here (the same bytes, its .sha256 naming the copy). Until 0.9.7 the release
# job put the copies into ControlTogether's own releases too; nothing from 0.9.0 on looks for them there.
#
# The same for the game computer, which was called psrpt-host before 0.9.0: its own AppImage of
# 0.8.x updates itself only from psrpt-host-<version>-linux-<cpu>.AppImage (with its .sha256), and
# the install command people knew then fetches install-psrpt-host.sh. So each
# controltogether-host-… file gets a copy as psrpt-host-…, and install-controltogether-host.sh one as
# install-psrpt-host.sh (it names no file by its own name, so it works the same under either).
#
# The relay's files (controltogether-relay-…, psrpt-relay-… before 0.9.0) get no copies: a relay
# does not update itself, whoever runs it downloads the new file by hand (docs/relay.md).
#
#   scripts/ci/old-name-copies.sh DIR
set -euo pipefail
DIR="${1:?usage: $0 DIR}"
shopt -s nullglob

# copy FILE NEW_PREFIX OLD_PREFIX: FILE (named NEW_PREFIX…) as OLD_PREFIX…, a .sha256 naming the copy
copy() {
	local file="$1" new="$2" was="$3" name old
	name="$(basename "$file")"
	old="$was${name#"$new"}"
	case "$name" in
		*.sha256) sed "s/$new/$was/" "$file" > "$DIR/$old" ;;
		*) cp "$file" "$DIR/$old" ;;
	esac
	echo "$old"
}

for file in "$DIR"/ControlTogether-*; do
	copy "$file" ControlTogether- PSRemotePlayTogether-
done
for file in "$DIR"/controltogether-host-*; do
	copy "$file" controltogether-host- psrpt-host-
done
for file in "$DIR"/install-controltogether-host.sh "$DIR"/install-controltogether-host.sh.sha256; do
	[ -f "$file" ] || continue
	copy "$file" install-controltogether-host. install-psrpt-host.
done
