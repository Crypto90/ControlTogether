#!/bin/bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# VA-API's libva in an AppImage, only for systems that have none.
#
#   scripts/appimage-libva-fallback.sh APPDIR
#
# The AppImages leave libva out on purpose (linuxdeploy --exclude-library='libva*'): the
# system's libva has to match the system's graphics drivers, which a copy from the build
# system would not find, and hardware decoding would be lost. But a system without any libva
# then could not start the programs at all ("error while loading shared libraries:
# libva-drm.so.2"), as the AppImage catalogue's test showed (AppImage/appimage.github.io#12739).
#
# So the build system's libva goes into APPDIR/usr/optional/libva, where nothing loads it by
# itself, with use.sh beside it: the AppImage's launcher sources it (ct_appdir set to the
# AppImage's folder), and it puts the copy in front of the library search only when the system
# has no libva-drm.so.2 of this machine's architecture. Then the programs start, and decode in
# software. CT_LIBVA=bundled takes the copy anyway, for trying it out.
set -euo pipefail

APPDIR="${1:?usage: $0 APPDIR}"
DEST="$APPDIR/usr/optional/libva"
mkdir -p "$DEST"

case "$(uname -m)" in
	x86_64) ABI='x86-64' ;;
	aarch64) ABI='AArch64' ;;
	*) ABI='' ;;
esac

# The build system's copies, the files themselves (not their links), under their sonames
for name in libva.so.2 libva-drm.so.2 libva-x11.so.2 libva-wayland.so.2; do
	path="$(ldconfig -p | grep -E "^[[:space:]]*${name//./\\.} \(.*${ABI}" | sed 's/.*=> //' | head -1 || true)"
	if [ -n "$path" ] && [ -e "$path" ]; then
		cp -L "$path" "$DEST/$name"
		echo "libva fallback: $name from $path"
	elif [ "$name" = libva.so.2 ] || [ "$name" = libva-drm.so.2 ]; then
		echo "libva fallback: $name is not on the build system" >&2
		exit 1
	fi
done

cat > "$DEST/use.sh" <<'USE'
# ControlTogether (scripts/appimage-libva-fallback.sh): libva is the system's, so that it matches
# the system's graphics drivers. A system without it gets the copy next to this file, so that the
# programs start (and decode in software). CT_LIBVA=bundled takes the copy anyway. Sourced by the
# AppImage's launcher with ct_appdir set to the AppImage's folder; POSIX sh.
ct_libva_abi=''
case "$(uname -m)" in
	x86_64) ct_libva_abi='x86-64' ;;
	aarch64) ct_libva_abi='AArch64' ;;
esac
ct_libva_found=''
for ct_ldconfig in ldconfig /sbin/ldconfig /usr/sbin/ldconfig; do
	if command -v "$ct_ldconfig" >/dev/null 2>&1; then
		# The cache may name a file that is gone: only one that is there counts
		for ct_path in $("$ct_ldconfig" -p 2>/dev/null | grep "libva-drm\.so\.2 (.*$ct_libva_abi" | sed 's/.*=> //'); do
			[ -e "$ct_path" ] && ct_libva_found=1
		done
		break
	fi
done
if [ -z "$ct_libva_found" ]; then
	for ct_dir in /usr/lib/x86_64-linux-gnu /usr/lib/aarch64-linux-gnu /usr/lib64 /lib/x86_64-linux-gnu /lib/aarch64-linux-gnu /lib64; do
		[ -e "$ct_dir/libva-drm.so.2" ] && ct_libva_found=1
	done
fi
if [ -d "$ct_appdir/usr/optional/libva" ] && { [ "${CT_LIBVA:-}" = bundled ] || [ -z "$ct_libva_found" ]; }; then
	LD_LIBRARY_PATH="$ct_appdir/usr/optional/libva${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
	export LD_LIBRARY_PATH
fi
unset ct_libva_abi ct_libva_found ct_ldconfig ct_path ct_dir
USE

# The app's AppImage: linuxdeploy's launcher sources every script in apprun-hooks/ before it starts
# the program (the controltogether-host AppImage's own launcher sources use.sh itself)
mkdir -p "$APPDIR/apprun-hooks"
cat > "$APPDIR/apprun-hooks/controltogether-libva.sh" <<'HOOK'
# libva only for a system that has none (scripts/appimage-libva-fallback.sh)
ct_appdir="${APPDIR:-$(dirname "$(readlink -f "$0")")}"
. "$ct_appdir/usr/optional/libva/use.sh"
unset ct_appdir
HOOK
ls -l "$DEST"
