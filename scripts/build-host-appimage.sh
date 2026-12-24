#!/bin/bash
# controltogether-host's own AppImage (docs/game-computer.md): the game computer alone, for a
# Steam Deck, a Steam Machine or any Linux computer, without the app (no Qt Quick, no WebEngine,
# no FFmpeg libraries of the app's own). What is in it:
#
#   usr/bin/psrpt-host          the service and its commands (Qt Core, D-Bus, Network): the
#                               program file keeps its name of before 0.9.0 (gui/CMakeLists.txt)
#   usr/bin/psrpt-pin-overlay   the PIN over Steam's Game Mode (Qt Gui with the xcb platform),
#                               which the app's AppImage draws with the app's own program
#   usr/bin/controltogether-capture
#                               KDE Plasma's own screen sharing without a question on the screen
#                               (gui/include/pckwin.h); the service copies it to a fixed place
#   AppRun                      every argument goes to the service's program: "… install",
#                               "… pair"; "… controltogether-host install" works too, as with
#                               the app's AppImage, and so does "… psrpt-host install"
#
# Run by scripts/ci/build-linux.sh after scripts/build-appimage.sh, which built both programs
# (build_appimage/gui) and fetched linuxdeploy, its Qt plugin and the runtime (appimage/). Result:
# appimage/psrpt-host.AppImage (build-linux.sh names the release's file).
#
#   scripts/build-host-appimage.sh [APPDIR]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
ROOT="$PWD"

appdir="${1:-$ROOT/appimage/host-appdir}"
ARCH="$(uname -m)"
if [ "$ARCH" = "aarch64" ]; then
	GCC_STRING="gcc_arm64"
else
	GCC_STRING="gcc_64"
fi
# The Qt the programs were built against, as build-appimage.sh finds it
QT_DIR="$(find "${QT_PATH:?}" -maxdepth 1 -type d -name "${QT_VERSION:?}")"
export PATH="$QT_DIR/$GCC_STRING/bin:$PATH"
export LD_LIBRARY_PATH="$QT_DIR/$GCC_STRING/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

for program in psrpt-host psrpt-pin-overlay; do
	if [ ! -x "build_appimage/gui/$program" ]; then
		echo "build_appimage/gui/$program is missing: run scripts/build-appimage.sh first" >&2
		exit 1
	fi
done
for tool in linuxdeploy linuxdeploy-plugin-qt; do
	if [ ! -x "appimage/$tool-$ARCH.AppImage" ]; then
		echo "appimage/$tool-$ARCH.AppImage is missing: run scripts/build-appimage.sh first" >&2
		exit 1
	fi
done

export LDAI_RUNTIME_FILE="$ROOT/appimage/runtime-$ARCH"
[ -f "$LDAI_RUNTIME_FILE" ] || { echo "$LDAI_RUNTIME_FILE is missing: run scripts/build-appimage.sh first" >&2; exit 1; }

rm -rf "$appdir"
mkdir -p "$appdir/usr/bin" "$appdir/usr/share/applications"
install -m 755 build_appimage/gui/psrpt-host build_appimage/gui/psrpt-pin-overlay "$appdir/usr/bin/"
# OpenH264's licence, where it is linked in (scripts/build-ffmpeg.sh)
if [ -f /usr/share/doc/openh264/copyright ]; then
	install -D -m 644 /usr/share/doc/openh264/copyright "$appdir/usr/share/doc/openh264/copyright"
fi
# The same for OpenSSL (scripts/build-openssl.sh)
if [ -f /usr/share/doc/openssl3/copyright ]; then
	install -D -m 644 /usr/share/doc/openssl3/copyright "$appdir/usr/share/doc/openssl3/copyright"
fi
# Where the build had libwayland-dev (scripts/ci/build-linux.sh): without it KDE's desktop asks on its screen
if [ -x build_appimage/gui/controltogether-capture ]; then
	install -m 755 build_appimage/gui/controltogether-capture "$appdir/usr/bin/"
else
	echo "note: build_appimage/gui/controltogether-capture is missing: KDE Plasma's desktop will ask on its screen what to share" >&2
fi

# AppImages need a desktop entry and an icon; it is no app to start from a menu
cat > "$appdir/usr/share/applications/psrpt-host.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=controltogether-host
Comment=This computer as a game computer for ControlTogether
Exec=psrpt-host
Icon=psrpt-host
Terminal=true
NoDisplay=true
Categories=Game;
DESKTOP
cp gui/res/ui/app-icon.svg appimage/psrpt-host.svg

cat > appimage/psrpt-host-AppRun <<'APPRUN'
#!/bin/sh
# controltogether-host's own AppImage (docs/game-computer.md): every argument goes to the
# service's program (usr/bin/psrpt-host, its name before 0.9.0)
here="${APPDIR:-$(dirname "$(readlink -f "$0")")}"
# libva only for a system that has none (scripts/appimage-libva-fallback.sh)
if [ -f "$here/usr/optional/libva/use.sh" ]; then
	ct_appdir="$here"
	. "$here/usr/optional/libva/use.sh"
	unset ct_appdir
fi
case "${1:-}" in
	# The app's AppImage takes "controltogether-host COMMAND" (and "psrpt-host COMMAND", as
	# before 0.9.0): the same here, for whoever is used to it
	controltogether-host | psrpt-host) shift ;;
	# The PIN over Steam's Game Mode, which the service starts (pinoverlay.h)
	--gamescope-pin) exec "$here/usr/bin/psrpt-pin-overlay" "$@" ;;
esac
exec "$here/usr/bin/psrpt-host" "$@"
APPRUN
chmod 755 appimage/psrpt-host-AppRun
# libva stays the system's (--exclude-library below); a system without any gets this copy
scripts/appimage-libva-fallback.sh "$appdir"
# The Qt plugin's start script goes nowhere, as in scripts/build-appimage.sh: AppRun stays the one above
mkdir -p "$appdir/apprun-hooks"
ln -sf /dev/null "$appdir/apprun-hooks/linuxdeploy-plugin-qt-hook.sh"

cd appimage
# Only what the two programs need: the xcb platform for the PIN's window, and the offscreen one,
# with which the build checks that the PIN's card draws with the libraries in the AppImage
export EXTRA_PLATFORM_PLUGINS="libqoffscreen.so"
unset EXTRA_QT_MODULES QML_SOURCES_PATHS
# Both of OpenSSL's libraries, as in the app's AppImage: Qt's TLS opens libssl.so.3 by its name
OPENSSL_LIB_DIR="$(pkg-config --variable=libdir openssl)"
LDAI_OUTPUT="psrpt-host-$ARCH.AppImage" ./linuxdeploy-"$ARCH".AppImage \
	--appdir="$appdir" \
	-e "$appdir/usr/bin/psrpt-host" \
	-e "$appdir/usr/bin/psrpt-pin-overlay" \
	-d "$appdir/usr/share/applications/psrpt-host.desktop" \
	-i psrpt-host.svg \
	--custom-apprun=psrpt-host-AppRun \
	--library="$OPENSSL_LIB_DIR/libssl.so.3" \
	--library="$OPENSSL_LIB_DIR/libcrypto.so.3" \
	--plugin qt \
	--exclude-library='libva*' \
	--exclude-library='libvulkan*' \
	--output appimage
mv "psrpt-host-$ARCH.AppImage" psrpt-host.AppImage
ls -l psrpt-host.AppImage
