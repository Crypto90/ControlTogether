#!/bin/bash
# CI entry point: builds the Linux AppImage.
#
# Meant to run inside docker.io/streetpea/chiaki-ng-builder:qt6.9.3 (the image
# upstream chiaki-ng builds its AppImage in; the workflow names it by its digest). To run
# the same thing locally:
#
#   docker run --rm -v "$PWD:/work" -w /work \
#       docker.io/streetpea/chiaki-ng-builder:qt6.9.3 scripts/ci/build-linux.sh
#
# Result: dist/ControlTogether-<version>-linux-<arch>.AppImage, and the game computer
# alone (docs/game-computer.md): dist/controltogether-host-<version>-linux-<arch>.AppImage
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

VERSION="$(scripts/ci/version.sh)"

# What Linux software centres and the AppImage catalog show (the AppStream metadata) lists the
# app's version as its newest release: a release adds its <release> there (docs/releasing.md)
APPSTREAM=gui/net.gamernova.controltogether.appdata.xml
APP_VERSION="$(awk '/^set\(PSRPT_VERSION_(MAJOR|MINOR|PATCH) / { sub(/\).*/, "", $2); printf "%s%s", (n++ ? "." : ""), $2 }' CMakeLists.txt)"
NEWEST_RELEASE="$(sed -n 's/.*<release version="\([^"]*\)".*/\1/p' "$APPSTREAM" | head -n 1)"
if [ "$NEWEST_RELEASE" != "$APP_VERSION" ]; then
	echo "error: the newest <release> in $APPSTREAM is ${NEWEST_RELEASE:-none}, but the app is version $APP_VERSION." >&2
	echo "Add <release version=\"$APP_VERSION\" date=\"YYYY-MM-DD\"> on top of its <releases> (docs/releasing.md)." >&2
	exit 1
fi

# The dependency builds install into /usr and the builder image runs as an
# unprivileged user with passwordless sudo, so carry on as root. HOME is kept
# so build-appimage.sh still finds the image's Python environment.
if [ "$(id -u)" != 0 ]; then
	exec sudo -E PSRPT_VERSION="$VERSION" "$0" "$@"
fi

ARCH="$(uname -m)"
echo "== Building ControlTogether $VERSION for linux-$ARCH"

# Going live and clips without a hardware encoder: Cisco's OpenH264, where the image's distribution
# has it; elsewhere scripts/build-ffmpeg.sh builds it
if command -v apt-get >/dev/null; then
	DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libopenh264-dev >/dev/null 2>&1 \
		|| { apt-get update -qq >/dev/null 2>&1 && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libopenh264-dev >/dev/null 2>&1; } \
		|| true
fi

# Sharing a game on this computer: PipeWire's headers (the library itself is the system's,
# opened when needed, so the AppImage does not bundle it)
if command -v apt-get >/dev/null && ! pkg-config --exists libpipewire-0.3; then
	DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libpipewire-0.3-dev >/dev/null 2>&1 \
		|| { apt-get update -qq >/dev/null 2>&1 && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libpipewire-0.3-dev >/dev/null 2>&1; } \
		|| echo "note: libpipewire-0.3-dev is not available, sharing a game on this computer will be off"
fi

# KDE Plasma's own screen sharing (controltogether-capture, gui/include/pckwin.h): libwayland-client's
# headers and wayland-scanner; the library itself is the system's
if command -v apt-get >/dev/null && ! command -v wayland-scanner >/dev/null; then
	DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libwayland-dev >/dev/null 2>&1 \
		|| { apt-get update -qq >/dev/null 2>&1 && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libwayland-dev >/dev/null 2>&1; } \
		|| echo "note: libwayland-dev is not available, KDE Plasma's desktop will ask on its screen what to share"
fi

# No FUSE in a CI container: let linuxdeploy and its plugins unpack themselves instead
export APPIMAGE_EXTRACT_AND_RUN=1
# build-appimage.sh expects this file name whatever the desktop file calls the app
export LDAI_OUTPUT="chiaki-ng-${ARCH}.AppImage"

# Bundles Qt WebEngine's QML module (used for the PSN login page)
cp scripts/qtwebengine_import.qml gui/src/qml/

# linuxdeploy is unreliable when the AppDir sits on a mounted volume, so keep it in the container
APPDIR_ROOT="${PSRPT_APPDIR:-/tmp/psrpt-appdir}"
rm -rf "$APPDIR_ROOT"
# Update information in the app's AppImage (since 1.3.7, the AppImage catalog's suggestion): AppImage
# tools (AppImageUpdate, Gear Lever, software centres) find the newest release's .zsync with it and
# fetch only what changed. The app's own update (Updates & logs) does not use it. Not in
# controltogether-host's own AppImage: the game computer updates itself (docs/game-computer.md)
UPDATE_INFORMATION="gh-releases-zsync|${PSRPT_RELEASES:-Crypto90|ControlTogether}|latest|ControlTogether-*-linux-${ARCH}.AppImage.zsync"
LDAI_UPDATE_INFORMATION="$UPDATE_INFORMATION" scripts/build-appimage.sh "$APPDIR_ROOT"

echo "== Co-play tests"
# A second try, as on macOS and for the relay: the tests over a long, lossy way depend on timing,
# which a busy CI runner sometimes misses (the tag builds of 0.9.6 and 0.9.7 stopped on it)
TEST_LOG="build_appimage/coplay-tests.log"
if ! build_appimage/coplay/coplay-tests > "$TEST_LOG" 2>&1; then
	awk '/^[a-z_0-9]+$/ { name = $0 } /FAILED/ { print name ": " $0 }' "$TEST_LOG" >&2
	tail -1 "$TEST_LOG" >&2
	echo "note: running the co-play tests once more" >&2
	if ! build_appimage/coplay/coplay-tests > "$TEST_LOG" 2>&1; then
		awk '/^[a-z_0-9]+$/ { name = $0 } /FAILED/ { print name ": " $0 }' "$TEST_LOG" >&2
		tail -1 "$TEST_LOG" >&2
		exit 1
	fi
fi
tail -1 "$TEST_LOG"
echo "== Local automation tests"
build_appimage/gui/automation-test
build_appimage/gui/globalhotkey-test
echo "== The OBS overlay's server"
build_appimage/gui/overlayserver-test
echo "== The Twitch login and its events"
build_appimage/gui/twitch-test
echo "== The players as a stream may show them"
build_appimage/gui/streampeople-test
echo "== Look pack tests"
build_appimage/gui/scenepacks-test
echo "== What a game computer keeps"
build_appimage/gui/hoststore-test
echo "== A game computer's screen matched to the picture (the parts that change no screen)"
build_appimage/gui/hostdisplay-test
echo "== KDE Plasma's own screen sharing (what it lists, the desktop file)"
build_appimage/gui/pckwin-test
echo "== Control the game computer by its mode"
build_appimage/gui/gcdesktop-test
echo "== The lists QML reads element by element, built once per change"
build_appimage/gui/listcache-test
echo "== The looks server's requests a few at a time, the turned-away ones asked again"
build_appimage/gui/looksfetch-test
echo "== The mouse pointer drawn into a shared picture"
build_appimage/gui/pccursor-test
echo "== HEVC and AV1 on the graphics card (the key frames it tries)"
build_appimage/gui/gcdecodeprobe-test
echo "== The stream statistics' compact line"
build_appimage/gui/streamstats-test
echo "== Opening the ports on the router (the parts without a router)"
build_appimage/gui/coplayupnp-test
echo "== Room codes"
build_appimage/gui/roomcode-test
echo "== Pictures from other people"
QT_QPA_PLATFORM=offscreen build_appimage/gui/safeimage-test
echo "== The players' webcam pictures, decoded beside the interface"
QT_QPA_PLATFORM=offscreen build_appimage/gui/camdecoder-test
echo "== The room's music player"
QT_QPA_PLATFORM=offscreen build_appimage/gui/musicfiles-test
echo "== The controller press sounds"
build_appimage/gui/presssounds-test

echo "== Clips: cut, drawn and made a video without a graphics card"
# No graphics card in a build container: this is OpenH264's. "skipped" would mean there is no encoder at all
for t in cliprender-test clips-test; do
	QT_QPA_PLATFORM=offscreen build_appimage/gui/$t > "build_appimage/$t.log" 2>&1 || { cat "build_appimage/$t.log"; exit 1; }
	grep -E " with lib|checks, 0 failed" "build_appimage/$t.log" || { cat "build_appimage/$t.log"; echo "error: $t had no encoder" >&2; exit 1; }
done

echo "== Going live to several places at once"
build_appimage/gui/livestream-test > build_appimage/livestream-test.log 2>&1 || { cat build_appimage/livestream-test.log; exit 1; }
grep -E "checks, 0 failed" build_appimage/livestream-test.log
echo "== The previews' pictures, and web pages in the stream"
for t in livepreview-test websources-test streamchat-test companionhost-test; do
	QT_QPA_PLATFORM=offscreen build_appimage/gui/$t > "build_appimage/$t.log" 2>&1 || { cat "build_appimage/$t.log"; exit 1; }
	grep -E "checks, 0 failed" "build_appimage/$t.log"
done
echo "== The upright picture of a live stream (skipped without a graphics card, as in a container)"
build_appimage/gui/uprightpicture-test

echo "== Checking the QML: names and titles of others are never read as markup"
scripts/qmlcheck/plaintext.py --test
scripts/qmlcheck/plaintext.py

echo "== Checking the QML with Qt ${QT_VERSION:-} (docs/releasing.md, \"Checking the QML\")"
# The Windows build uses this Qt too, and neither build starts the app's window: QML that only a
# newer Qt understands (a Mac's) builds everywhere and then does not load (0.4.0 to 0.4.2 shipped so)
if [ "$ARCH" = aarch64 ]; then QT_KIT="gcc_arm64"; else QT_KIT="gcc_64"; fi
QT_KIT="$(find "${QT_PATH:?}" -maxdepth 1 -type d -name "${QT_VERSION:?}")/$QT_KIT"
QML_CHECK="build_appimage/qmlcheck"
"$QT_KIT/bin/qt-cmake" -S scripts/qmlcheck -B "$QML_CHECK" -GNinja -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$QML_CHECK" >/dev/null
"$QT_KIT/libexec/rcc" -binary gui/src/qml/qml.qrc -o "$QML_CHECK/qml.rcc"
(cd gui/res && "$QT_KIT/libexec/rcc" -binary resources.qrc -o "../../$QML_CHECK/resources.rcc")
"$QT_KIT/libexec/rcc" -binary gui/src/clipjs.qrc -o "$QML_CHECK/clipjs.rcc"
QT_QPA_PLATFORM=offscreen QT_PLUGIN_PATH="$QT_KIT/plugins" QML_IMPORT_PATH="$QT_KIT/qml" \
	LD_LIBRARY_PATH="$QT_KIT/lib:${LD_LIBRARY_PATH:-}" "$QML_CHECK/qmlcheck" "$QML_CHECK/qml.rcc" "$QML_CHECK/resources.rcc" "$QML_CHECK/clipjs.rcc"

mkdir -p dist
OUT="dist/ControlTogether-${VERSION}-linux-${ARCH}.AppImage"
mv appimage/chiaki-ng.AppImage "$OUT"
chmod +x "$OUT"

echo "== Update information and its .zsync"
# appimagetool made the .zsync for the name it packed under: the release has it under $OUT's name.
# Its header names the file twice (Filename, URL); the sums after it stay true for the same bytes
python3 - "appimage/chiaki-ng-${ARCH}.AppImage.zsync" "$OUT.zsync" "$(basename "$OUT")" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read()
head, sep, sums = data.partition(b'\n\n')
if not sep:
	sys.exit('the .zsync has no header')
lines = []
for line in head.split(b'\n'):
	if line.startswith((b'Filename: ', b'URL: ')):
		line = line.split(b': ', 1)[0] + b': ' + sys.argv[3].encode()
	lines.append(line)
open(sys.argv[2], 'wb').write(b'\n'.join(lines) + sep + sums)
PY
rm -f "appimage/chiaki-ng-${ARCH}.AppImage.zsync"
# Read from the runtime's .upd_info section: asking the AppImage (--appimage-updateinformation) would start
# the app under APPIMAGE_EXTRACT_AND_RUN
embedded="$(readelf -p .upd_info "$OUT" 2>/dev/null | sed -n 's/^ *\[ *[0-9a-f]*\] *//p' | head -n 1)"
if [ "$embedded" != "$UPDATE_INFORMATION" ]; then
	echo "The AppImage's update information is \"$embedded\", not \"$UPDATE_INFORMATION\"" >&2
	exit 1
fi
grep -aqx "URL: $(basename "$OUT")" "$OUT.zsync" || { echo "$OUT.zsync does not point to $(basename "$OUT")" >&2; exit 1; }
grep -aqx "Length: $(stat -c %s "$OUT")" "$OUT.zsync" || { echo "$OUT.zsync is not for this AppImage (its length)" >&2; exit 1; }

echo "== Checking that the AppImage starts"
# "list" prints the registered consoles and exits; it loads every bundled library on the way
SMOKE_HOME="$(mktemp -d)"
OUT_PATH="$PWD/$OUT"
# No sound device and no PipeWire service in a CI container: SDL's PipeWire output would try to
# connect to libraries that are there (the headers' package brings them) without a service
mkdir -m 700 -p "$SMOKE_HOME/run"
export XDG_RUNTIME_DIR="$SMOKE_HOME/run" SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy
set +e
HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" QT_QPA_PLATFORM=offscreen \
	"$OUT_PATH" --appimage-extract-and-run list
status=$?
set -e
if [ "$status" -ne 0 ]; then
	# Say why: a library that is missing, or what the program itself says
	echo "The AppImage exited with $status" >&2
	(
		cd "$SMOKE_HOME"
		"$OUT_PATH" --appimage-extract >/dev/null 2>&1 || echo "it cannot even be unpacked" >&2
		if [ -d squashfs-root ]; then
			ls -l squashfs-root/AppRun >&2 || true
			ldd squashfs-root/usr/bin/PSRemotePlayTogether 2>&1 | grep -iE 'not found|not a dynamic' >&2 || echo "no library missing" >&2
			HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" QT_QPA_PLATFORM=offscreen QT_DEBUG_PLUGINS=1 \
				squashfs-root/AppRun list
			echo "AppRun exited with $?" >&2
			# Where it crashes
			if command -v apt-get >/dev/null && ! command -v gdb >/dev/null; then
				DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends gdb >/dev/null 2>&1 || true
			fi
			if command -v gdb >/dev/null; then
				HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" QT_QPA_PLATFORM=offscreen \
					gdb -q -batch -ex run -ex bt --args squashfs-root/usr/bin/PSRemotePlayTogether list 2>&1 | grep -v '^\[New Thread\|^\[Thread ' | tail -60 >&2
			fi
		fi
	) || true
	exit "$status"
fi
# A game computer's service (docs/game-computer.md), started the way its user unit starts it:
# with the word of since 0.9.0, and with the one of before, which the units of 0.8.x and the
# update step of an app of 0.8.x say
for word in controltogether-host psrpt-host; do
	HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" PSRPT_HOST_DIR="$SMOKE_HOME/psrpt-host" \
		"$OUT_PATH" --appimage-extract-and-run "$word" --version
done
# What its install would write: the unit starts this AppImage, with the word of since 0.9.0
HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" PSRPT_HOST_DIR="$SMOKE_HOME/psrpt-host" APPIMAGE="$OUT_PATH" \
	"$OUT_PATH" --appimage-extract-and-run controltogether-host install --print | tee "$SMOKE_HOME/install.txt"
grep -qxF "ExecStart=$OUT_PATH controltogether-host run" "$SMOKE_HOME/install.txt" \
	|| { echo "install --print from the app's AppImage does not start it with \"controltogether-host run\"" >&2; exit 1; }
rm -rf "$SMOKE_HOME"

( cd dist && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256" )

echo "== The game computer alone: controltogether-host's own AppImage"
scripts/build-host-appimage.sh "${PSRPT_HOST_APPDIR:-/tmp/psrpt-host-appdir}"
HOST_OUT="dist/controltogether-host-${VERSION}-linux-${ARCH}.AppImage"
mv appimage/psrpt-host.AppImage "$HOST_OUT"
chmod +x "$HOST_OUT"

echo "== Checking that controltogether-host's own AppImage starts"
SMOKE_HOME="$(mktemp -d)"
HOST_PATH="$PWD/$HOST_OUT"
mkdir -p "$SMOKE_HOME/run" && chmod 700 "$SMOKE_HOME/run"
# (APPIMAGE as the AppImage's runtime sets it when it mounts itself, which a container cannot)
smoke() {
	HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" XDG_DATA_HOME="$SMOKE_HOME/.local/share" \
		XDG_RUNTIME_DIR="$SMOKE_HOME/run" PSRPT_HOST_DIR="$SMOKE_HOME/psrpt-host" APPIMAGE="$HOST_PATH" \
		"$HOST_PATH" --appimage-extract-and-run "$@"
}
# Every argument goes to the service's program, with or without the app's "controltogether-host"
# (or "psrpt-host", as before 0.9.0) in front
smoke --version | tee "$SMOKE_HOME/version.txt"
case "$VERSION" in
	[0-9]*) expected="controltogether-host $VERSION" ;;
	# A build that is no release says the version of CMakeLists.txt
	*) expected="controltogether-host $(awk '/^set\(PSRPT_VERSION_(MAJOR|MINOR|PATCH) / { sub(/\).*/, "", $2); printf "%s%s", (n++ ? "." : ""), $2 }' CMakeLists.txt)" ;;
esac
grep -qx "$expected" "$SMOKE_HOME/version.txt" || { echo "controltogether-host's own AppImage does not say \"$expected\"" >&2; exit 1; }
smoke controltogether-host --version
smoke psrpt-host --version
# What install would write: the unit starts the copy without a version in its name
smoke install --print | tee "$SMOKE_HOME/install.txt"
grep -q "^ExecStart=$SMOKE_HOME/.local/share/psrpt-host/psrpt-host.AppImage run$" "$SMOKE_HOME/install.txt" \
	|| { echo "install --print does not start psrpt-host.AppImage from its place" >&2; exit 1; }
# The PIN over Game Mode draws with the libraries in the AppImage (into a picture: no X server here)
PSRPT_PIN_OVERLAY_PNG="$SMOKE_HOME/pin.png" smoke --gamescope-pin 12345678 "CI" 60
[ -s "$SMOKE_HOME/pin.png" ] || { echo "the PIN overlay drew nothing" >&2; exit 1; }
# Nothing it needs is left out: every program and Qt plugin in it finds its libraries, and the
# TLS plugin is there for its own update over https
(
	cd "$SMOKE_HOME"
	"$HOST_PATH" --appimage-extract >/dev/null
	missing="$(find squashfs-root/usr/bin squashfs-root/usr/plugins -type f \( -name 'psrpt-*' -o -name '*.so' \) -print0 \
		| xargs -0 -n1 ldd 2>/dev/null | grep 'not found' | sort -u || true)"
	if [ -n "$missing" ]; then
		echo "Libraries missing in controltogether-host's own AppImage:" >&2
		echo "$missing" >&2
		exit 1
	fi
	[ -n "$(find squashfs-root/usr/plugins/tls -name '*openssl*' 2>/dev/null)" ] \
		|| { echo "no OpenSSL TLS plugin: controltogether-host could not update itself" >&2; exit 1; }
	[ -n "$(find squashfs-root/usr/plugins/platforms -name '*xcb*' 2>/dev/null)" ] \
		|| { echo "no xcb platform plugin: no PIN over Game Mode" >&2; exit 1; }
	echo "Size: $(du -h "$HOST_PATH" | cut -f1) (unpacked $(du -sh squashfs-root | cut -f1))"
)
rm -rf "$SMOKE_HOME"
( cd dist && sha256sum "$(basename "$HOST_OUT")" > "$(basename "$HOST_OUT").sha256" )

# The install command's script for SteamOS and Linux, filled in with this build's sum (the
# release's own is written by the release job with both): it has to be valid sh
scripts/ci/host-installer.sh "$VERSION" dist /tmp/psrpt-install-check.sh --only "$ARCH"
sh -n /tmp/psrpt-install-check.sh
bash -n /tmp/psrpt-install-check.sh
rm -f /tmp/psrpt-install-check.sh

echo "== Checking that both AppImages start on a system without libva"
# They take libva from the system, so that it matches its graphics drivers, and bring a copy only
# for a system that has none (scripts/appimage-libva-fallback.sh); the AppImage catalogue tests on
# such a system. Here the container's libva is set aside for the check, then put back.
LIBVA_ASIDE="$(mktemp -d)"
: > "$LIBVA_ASIDE/places"
for lib in $(ldconfig -p | grep -E '^[[:space:]]*libva(-[a-z]+)?\.so\.2 ' | sed 's/.*=> //'); do
	if [ -e "$lib" ]; then
		echo "$lib" >> "$LIBVA_ASIDE/places"
		mv "$lib" "$LIBVA_ASIDE/$(basename "$lib")"
	fi
done
put_libva_back() {
	# (they are links to the files beside them, which point nowhere while they are set aside: -L)
	while read -r lib; do
		aside="$LIBVA_ASIDE/$(basename "$lib")"
		if [ -e "$aside" ] || [ -L "$aside" ]; then
			mv "$aside" "$lib"
		fi
	done < "$LIBVA_ASIDE/places"
}
trap put_libva_back EXIT
echo "set aside: $(tr '\n' ' ' < "$LIBVA_ASIDE/places")"
set +e
HOME="$SMOKE_HOME" XDG_CONFIG_HOME="$SMOKE_HOME/.config" QT_QPA_PLATFORM=offscreen \
	"$OUT_PATH" --appimage-extract-and-run list
status=$?
smoke --version
host_status=$?
set -e
put_libva_back
trap - EXIT
if [ "$status" -ne 0 ] || [ "$host_status" -ne 0 ]; then
	echo "Without the system's libva the app's AppImage exited with $status, controltogether-host's with $host_status" >&2
	exit 1
fi
# The copy is only used through the launcher's hooks: the app's AppRun has to source them
( cd "$SMOKE_HOME" && rm -rf squashfs-root && "$OUT_PATH" --appimage-extract >/dev/null )
grep -q 'apprun-hooks' "$SMOKE_HOME/squashfs-root/AppRun" \
	|| { echo "the app's AppRun does not source apprun-hooks: the libva copy would never be used" >&2; exit 1; }
ls "$SMOKE_HOME/squashfs-root/apprun-hooks/"

# The checkout belongs to the user the job runs as
if [ -n "${SUDO_UID:-}" ]; then
	chown -R "$SUDO_UID:${SUDO_GID:-$SUDO_UID}" dist
fi

ls -l dist
