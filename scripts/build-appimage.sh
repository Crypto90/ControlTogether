#!/bin/bash

set -xe

if [ "$(uname -m)" = "aarch64" ]
then
    export GCC_STRING="gcc_arm64"
else
    export GCC_STRING="gcc_64"
fi

export QT_DIR="$(find ${QT_PATH} -maxdepth 1 -type d -name "${QT_VERSION}")"
export PATH="${QT_DIR}/${GCC_STRING}/bin:$PATH"
if [ -f "${HOME}/chiaki-venv/bin/activate" ]
then
   source "${HOME}/chiaki-venv/bin/activate"
fi

# sometimes there are errors in linuxdeploy in docker/podman when the appdir is on a mount
appdir=${1:-`pwd`/appimage/appdir}

rm -rf appimage && mkdir -p appimage

scripts/fetch-protoc.sh appimage
export PATH="`pwd`/appimage/protoc/bin:$PATH"
scripts/build-openssl.sh appimage
scripts/build-ffmpeg.sh appimage
scripts/build-sdl2-compat.sh appimage
scripts/build-libplacebo.sh appimage
scripts/build-hidapi.sh appimage

rm -rf build_appimage && mkdir -p build_appimage
cd build_appimage 
qt-cmake \
	-GNinja \
	-DCMAKE_BUILD_TYPE=Release \
	-DCHIAKI_ENABLE_TESTS=ON \
	-DCHIAKI_ENABLE_GUI=ON \
	-DCHIAKI_GUI_ENABLE_SDL_GAMECONTROLLER=ON \
	-DCMAKE_INSTALL_PREFIX=/usr \
	..
cd ..

# purge leftover proto/nanopb_pb2.py which may have been created with another protobuf version
rm -fv third-party/nanopb/generator/proto/nanopb_pb2.py

# NINJA_JOBS: fewer jobs at once on a machine with little memory (unset: ninja's own, as CI)
ninja -C build_appimage ${NINJA_JOBS:+-j"$NINJA_JOBS"}
build_appimage/test/chiaki-unit
# The app's own lists in its own scripts (test/qmllists.cpp): the nameplates, emote packs and entrances 1.3.0 lost
if [ -x build_appimage/test/qmllists-unit ]; then build_appimage/test/qmllists-unit "$PWD" "$PWD/test/fixtures/qmllists"; fi

DESTDIR="${appdir}" ninja -C build_appimage install

# OpenH264 is linked in where scripts/build-ffmpeg.sh built it: its licence goes along, beside those of the libraries
# linuxdeploy takes in
if [ -f /usr/share/doc/openh264/copyright ]; then
    install -D -m 644 /usr/share/doc/openh264/copyright "${appdir}/usr/share/doc/openh264/copyright"
fi
# The same for OpenSSL, where scripts/build-openssl.sh built it
if [ -f /usr/share/doc/openssl3/copyright ]; then
    install -D -m 644 /usr/share/doc/openssl3/copyright "${appdir}/usr/share/doc/openssl3/copyright"
fi

# linuxdeploy does not reliably pick up libSDL3 when it is only required through
# the packaged sdl2-compat shim. Stage both SDL runtimes explicitly so the
# resulting AppImage can load the controller backend without host SDL3.
mkdir -p "${appdir}/usr/lib"
shopt -s nullglob
SDL_LIB_DIRS=(
    "$(pwd)"/appimage/SDL3-*/build
    "$(pwd)"/appimage/sdl2-compat-*/build
)
shopt -u nullglob
if [ "${#SDL_LIB_DIRS[@]}" -eq 0 ]; then
    echo "Failed to locate SDL build directories for AppImage staging" >&2
    exit 1
fi
while IFS= read -r -d '' sdl_lib; do
    cp -a "${sdl_lib}" "${appdir}/usr/lib/"
done < <(find "${SDL_LIB_DIRS[@]}" \
    -type f,l \
    \( -name 'libSDL2*.so*' -o -name 'libSDL3*.so*' \) \
    -print0 2>/dev/null)

# libva stays the system's (--exclude-library below); a system without any gets this copy
scripts/appimage-libva-fallback.sh "${appdir}"

cd appimage

export ARCH="$(uname -m)"
# What packs the AppImages, and the runtime that starts each of them (the first part of its file): fixed releases with
# their SHA-256. Another version: its own sums here, and a look at what ends up in the AppImage
if [ "${ARCH}" = "aarch64" ]
then
    LINUXDEPLOY_SHA256=620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff
    LINUXDEPLOY_QT_SHA256=bf1c24aff6d749b5cf423afad6f15abd4440f81dec1aab95706b25f6667cdcf1
    RUNTIME_SHA256=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444
else
    LINUXDEPLOY_SHA256=c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
    LINUXDEPLOY_QT_SHA256=15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724
    RUNTIME_SHA256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
fi
fetch_tool() { # <address> <SHA-256>
    curl -fsSL --retry 8 --retry-connrefused --retry-delay 15 --connect-timeout 20 -O "$1"
    echo "$2  ${1##*/}" | sha256sum -c -
    chmod +x "${1##*/}"
}
fetch_tool https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-${ARCH}.AppImage ${LINUXDEPLOY_SHA256}

export LD_LIBRARY_PATH="${QT_DIR}/${GCC_STRING}/lib:$(pwd)/../build_appimage/third-party/cpp-steam-tools:$LD_LIBRARY_PATH"
export QML_SOURCES_PATHS="$(pwd)/../gui/src/qml"
export EXTRA_QT_MODULES="waylandclient;waylandcompositor"
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so;libqeglfs.so;libqminimal.so;libqminimalegl.so;libqvkkhrdisplay.so;libqvnc.so;libqoffscreen.so;libqlinuxfb.so"
fetch_tool https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-${ARCH}.AppImage ${LINUXDEPLOY_QT_SHA256}
fetch_tool https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-${ARCH} ${RUNTIME_SHA256}
export LDAI_RUNTIME_FILE="$(pwd)/runtime-${ARCH}"
# This Qt plugin also writes a start script that sets a GTK theme, for whatever is started from the app too (newer ones
# leave it out for Qt 6). It goes nowhere: linuxdeploy takes only regular files for start scripts
mkdir -p "${appdir}/apprun-hooks"
ln -sf /dev/null "${appdir}/apprun-hooks/linuxdeploy-plugin-qt-hook.sh"

# Qt WebEngine's bundled NSS loads its crypto modules at runtime. Without them the
# host's modules are loaded instead, NSS fails to initialize and the PSN login crashes.
NSS_LIB_DIR="/usr/lib/$(gcc -print-multiarch)"
NSS_MODULE_ARGS=()
for nss_module in libsoftokn3.so libfreebl3.so libfreeblpriv3.so libnssckbi.so; do
    # Ubuntu 20.04 keeps the modules in an nss subdirectory
    if [ -f "${NSS_LIB_DIR}/nss/${nss_module}" ]; then
        NSS_MODULE_ARGS+=(--library="${NSS_LIB_DIR}/nss/${nss_module}")
    else
        NSS_MODULE_ARGS+=(--library="${NSS_LIB_DIR}/${nss_module}")
    fi
done

# Both of OpenSSL's libraries, also where a program is linked with only one of them: Qt's TLS opens libssl.so.3 by its
# name, and the system's would not go with the libcrypto.so.3 in here
OPENSSL_LIB_DIR="$(pkg-config --variable=libdir openssl)"

./linuxdeploy-${ARCH}.AppImage \
    --appdir="${appdir}" \
    -e "${appdir}/usr/bin/PSRemotePlayTogether" \
    -e "${appdir}/usr/bin/psrpt-host" \
    -d "${appdir}/usr/share/applications/net.gamernova.controltogether.desktop" \
    "${NSS_MODULE_ARGS[@]}" \
    --library="${OPENSSL_LIB_DIR}/libssl.so.3" \
    --library="${OPENSSL_LIB_DIR}/libcrypto.so.3" \
    --plugin qt \
    --exclude-library='libva*' \
    --exclude-library='libvulkan*' \
    --output appimage

# sdl2-compat must find the bundled SDL3 before any copy on the host
for sdl2_lib in "${appdir}"/usr/lib/libSDL2-2.0.so.0*; do
    sdl2_rpath="$(readelf -d "${sdl2_lib}" | grep -E 'R(UN)?PATH' || true)"
    if [[ "${sdl2_rpath}" != *'$ORIGIN'* || "${sdl2_rpath}" == *'/usr/'* ]]; then
        echo "${sdl2_lib} doesn't search its own directory first for SDL3: ${sdl2_rpath}" >&2
        exit 1
    fi
done

# NSS must load its modules from the AppImage, not from the host
for nss_module in libsoftokn3.so libfreebl3.so libfreeblpriv3.so libnssckbi.so; do
    if [ ! -f "${appdir}/usr/lib/${nss_module}" ]; then
        echo "${nss_module} isn't bundled next to libnss3.so" >&2
        exit 1
    fi
done
mv chiaki-ng-${ARCH}.AppImage chiaki-ng.AppImage
