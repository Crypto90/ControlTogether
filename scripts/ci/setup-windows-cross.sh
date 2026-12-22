#!/bin/bash
# Installs everything needed to cross-compile the Windows build on Linux.
#
# Runs as root inside a stock debian:trixie container (x86_64 or arm64) and
# fills $PSRPT_WIN_ROOT (default /opt/psrpt-win) with:
#
#   llvm-mingw/   the compiler: clang + lld + mingw-w64 (UCRT), targets x86_64-w64-mingw32
#   qt/           Qt for Windows (the official llvm-mingw build) and the same Qt
#                 version for this machine, whose moc/rcc/qml tools the build runs
#   msys2/        the other libraries, taken prebuilt from MSYS2's CLANG64 repository:
#                 the exact files that scripts/ci/msys2-lock.json names
#   ffmpeg/       FFmpeg built here from source with only the decoders the app uses,
#                 the encoders, muxer and protocols for going live, and the filters
#                 that capture a window or a screen of this computer
#
# scripts/ci/build-windows.sh then builds and packages the app against it.
#
#   scripts/ci/setup-windows-cross.sh --renew-lock
#
# installs nothing: it writes scripts/ci/msys2-lock.json anew, with MSYS2's packages of today
# (docs/releasing.md, "The Windows build's libraries", says when). Needs python3 and zstd.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="${PSRPT_WIN_ROOT:-/opt/psrpt-win}"

LLVM_MINGW_VERSION=20261117
QT_VERSION=6.9.3
AQT_VERSION=3.3.0
# Same FFmpeg and NVIDIA header versions as scripts/build-ffmpeg-windows.sh
FFMPEG_TAG=n9.0.2
NV_CODEC_TAG=n13.1.15.0
# Raised whenever FFmpeg's configure line below changes: an environment built before (a local
# Docker volume) builds FFmpeg again. 2: HEVC and AV1 encoders, the AV1 decoder (1.0.0); 3: WebP, the
# nameplates' pictures (1.3.0)
FFMPEG_BUILD="$FFMPEG_TAG-3"
# The controller driver friends play through (gui/src/virtualpads.cpp): ViGEmBus' own setup as its
# makers released and signed it (BSD-3-Clause; the project is archived, this is its last release).
# It goes into the app's folder; the installer and the app's "Set up controllers" run it.
VIGEMBUS_VERSION=1.22.0
VIGEMBUS_FILE="ViGEmBus_${VIGEMBUS_VERSION}_x64_x86_arm64.exe"
VIGEMBUS_SHA256=89220a7865076b342892f98865f3499fb7c4cfd673159e89d352c360fd014c6a
# Extra Qt modules beyond qtbase, qtdeclarative and qtsvg
QT_MODULES="${PSRPT_QT_MODULES-qtmultimedia}"

# Libraries taken from MSYS2 (names without the mingw-w64-clang-x86_64- prefix)
# amf-headers: AMD's encoder for going live (headers only, the driver brings the rest)
# webview2-loader: Microsoft's own loader and headers for WebView2, which draws the browser sources (BSD-3-Clause)
MSYS2_PACKAGES="libplacebo sdl2-compat opus openssl json-c miniupnpc libevent speexdsp hidapi fftw vulkan-headers vulkan-loader amf-headers webview2-loader"
# The compiler and its runtime come from llvm-mingw
MSYS2_SKIP="clang,llvm,llvm-libs,lld,compiler-rt,crt,headers,winpthreads,python"
# libc++-runtime: libc++'s DLL, a package of its own since libc++ 23.1.6-2 (libc++ itself is
# headers and the import library since)
MSYS2_RUNTIME_ONLY="libc++,libc++-runtime,libunwind,libwinpthread"
# The exact files of all of these and of what they depend on. After a change to the lists above:
# --renew-lock (a build stops until the lock file fits them)
MSYS2_LOCK="$SCRIPT_DIR/msys2-lock.json"

case "${1:-}" in
	"") ;;
	--renew-lock)
		# shellcheck disable=SC2086
		exec python3 "$SCRIPT_DIR/msys2-fetch.py" lock --lock "$MSYS2_LOCK" \
			--skip "$MSYS2_SKIP" --runtime-only "$MSYS2_RUNTIME_ONLY" $MSYS2_PACKAGES
		;;
	*) echo "usage: $0 [--renew-lock]" >&2; exit 1 ;;
esac

HOST_ARCH="$(uname -m)"
echo "== Setting up the Windows cross-build on linux-$HOST_ARCH in $ROOT"
mkdir -p "$ROOT"

if command -v apt-get >/dev/null; then
	export DEBIAN_FRONTEND=noninteractive
	apt-get update -qq
	apt-get install -y -qq --no-install-recommends \
		ca-certificates curl git xz-utils zstd unzip zip file patch perl make nsis \
		cmake ninja-build pkgconf nasm gcc libc6-dev \
		python3 python3-venv python3-protobuf protobuf-compiler \
		libglib2.0-0t64 libdbus-1-3 >/dev/null
fi

download() { # url dest sha256: exactly that file, or the build stops and says why
	local sum
	if ! curl --fail --location --silent --show-error --retry 5 --retry-delay 3 --retry-all-errors -o "$2" "$1"; then
		echo "error: cannot download $1: the line above says whether the file is gone or the server does not answer" >&2
		exit 1
	fi
	sum="$(sha256sum "$2" | cut -d' ' -f1)"
	if [ "$sum" != "$3" ]; then
		echo "error: $1 is not the file this build expects: its SHA-256 is $sum, not $3" >&2
		exit 1
	fi
}

### llvm-mingw ###############################################################
if [ ! -x "$ROOT/llvm-mingw/bin/x86_64-w64-mingw32-clang" ]; then
	case "$HOST_ARCH" in
		x86_64)
			LLVM_MINGW_FILE="llvm-mingw-${LLVM_MINGW_VERSION}-ucrt-ubuntu-22.04-x86_64.tar.xz"
			LLVM_MINGW_SHA256="e7a15a49a2ea95e9f3d8a9d0cfabe5052a4b10fb4777cc54de5a8c27b64bb701"
			;;
		aarch64)
			LLVM_MINGW_FILE="llvm-mingw-${LLVM_MINGW_VERSION}-ucrt-ubuntu-22.04-aarch64.tar.xz"
			LLVM_MINGW_SHA256="6d9442ead9ace3b3e4c3389bfef69f93f873305e0705e6cc60978ac895320872"
			;;
		*) echo "error: no llvm-mingw build for $HOST_ARCH" >&2; exit 1 ;;
	esac
	echo "== llvm-mingw $LLVM_MINGW_VERSION"
	download "https://github.com/mstorsjo/llvm-mingw/releases/download/${LLVM_MINGW_VERSION}/${LLVM_MINGW_FILE}" \
		"/tmp/${LLVM_MINGW_FILE}" "$LLVM_MINGW_SHA256"
	rm -rf "$ROOT/llvm-mingw" && mkdir -p "$ROOT/llvm-mingw"
	tar -xJf "/tmp/${LLVM_MINGW_FILE}" -C "$ROOT/llvm-mingw" --strip-components=1
	rm -f "/tmp/${LLVM_MINGW_FILE}"
	# Only the x86_64 target is used
	rm -rf "$ROOT"/llvm-mingw/{aarch64,armv7,i686,arm64ec}-w64-mingw32
fi
export PATH="$ROOT/llvm-mingw/bin:$PATH"
x86_64-w64-mingw32-clang --version | head -1

### Qt #######################################################################
QT_ROOT="$ROOT/qt"
case "$HOST_ARCH" in
	x86_64) QT_HOST_OS=linux; QT_HOST_KIT=linux_gcc_64; QT_HOST_DIR=gcc_64 ;;
	aarch64) QT_HOST_OS=linux_arm64; QT_HOST_KIT=linux_gcc_arm64; QT_HOST_DIR=gcc_arm64 ;;
esac
if [ ! -d "$QT_ROOT/$QT_VERSION/llvm-mingw_64/lib/cmake/Qt6" ] || [ ! -x "$QT_ROOT/$QT_VERSION/$QT_HOST_DIR/libexec/moc" ]; then
	echo "== Qt $QT_VERSION (Windows libraries + $QT_HOST_KIT tools)"
	python3 -m venv "$ROOT/aqt-venv"
	"$ROOT/aqt-venv/bin/pip" install --quiet "aqtinstall==$AQT_VERSION"
	QT_MODULE_ARGS=()
	if [ -n "$QT_MODULES" ]; then
		# shellcheck disable=SC2206
		QT_MODULE_ARGS=(-m $QT_MODULES)
	fi
	"$ROOT/aqt-venv/bin/aqt" install-qt -O "$QT_ROOT" windows desktop "$QT_VERSION" win64_llvm_mingw \
		--archives qtbase qtdeclarative qtsvg "${QT_MODULE_ARGS[@]}"
	"$ROOT/aqt-venv/bin/aqt" install-qt -O "$QT_ROOT" "$QT_HOST_OS" desktop "$QT_VERSION" "$QT_HOST_KIT" \
		--archives qtbase qtdeclarative icu "${QT_MODULE_ARGS[@]}"
	rm -rf "$ROOT/aqt-venv" aqtinstall.log
	# Static libraries of Qt's own developer tools: over 1.5 GB that nothing here links
	rm -f "$QT_ROOT/$QT_VERSION"/*/lib/libQt6QmlLS.a "$QT_ROOT/$QT_VERSION"/*/lib/libQt6QmlDom.a \
		"$QT_ROOT/$QT_VERSION/$QT_HOST_DIR"/lib/libQt6*.a
fi
ln -sfn "$QT_VERSION/llvm-mingw_64" "$QT_ROOT/target"
ln -sfn "$QT_VERSION/$QT_HOST_DIR" "$QT_ROOT/host"
"$QT_ROOT/host/libexec/moc" -v

### Libraries from MSYS2 #####################################################
# (an environment with the packages of another lock file takes them anew, and FFmpeg, which is
# built with their headers, is built again)
if ! cmp -s "$MSYS2_LOCK" "$ROOT/msys2/lock.json"; then
	echo "== Libraries from MSYS2 (msys2-lock.json)"
	rm -rf "$ROOT/msys2" "$ROOT/ffmpeg"
	# shellcheck disable=SC2086
	PYTHONUNBUFFERED=1 python3 "$SCRIPT_DIR/msys2-fetch.py" unpack --lock "$MSYS2_LOCK" --prefix "$ROOT/msys2" \
		--skip "$MSYS2_SKIP" --runtime-only "$MSYS2_RUNTIME_ONLY" $MSYS2_PACKAGES
	rm -rf "$ROOT/msys2/.cache"
	# The build looks SDL up as sdl2; sdl2-compat provides exactly that interface on top of SDL3
	if [ ! -f "$ROOT/msys2/clang64/lib/pkgconfig/sdl2.pc" ]; then
		cp "$ROOT/msys2/clang64/lib/pkgconfig/sdl2-compat.pc" "$ROOT/msys2/clang64/lib/pkgconfig/sdl2.pc"
	fi
	# They carry MSYS2's dates: a build folder kept from before has to see that they are new
	find "$ROOT/msys2/clang64/include" "$ROOT/msys2/clang64/lib" -type f -exec touch {} +
	# Last: it says that all of them are there
	cp "$MSYS2_LOCK" "$ROOT/msys2/lock.json"
fi

### FFmpeg ###################################################################
# (an environment built with another configure line, FFMPEG_BUILD, is built again)
if [ ! -f "$ROOT/ffmpeg/lib/pkgconfig/libavfilter.pc" ] || [ "$(cat "$ROOT/ffmpeg/psrpt-build.txt" 2>/dev/null)" != "$FFMPEG_BUILD" ]; then
	echo "== FFmpeg $FFMPEG_TAG ($FFMPEG_BUILD)"
	rm -rf "$ROOT/ffmpeg"
	WORK="$(mktemp -d)"
	git -c advice.detachedHead=false clone --quiet --depth 1 -b "$NV_CODEC_TAG" https://github.com/FFmpeg/nv-codec-headers.git "$WORK/nv-codec-headers"
	make -C "$WORK/nv-codec-headers" PREFIX="$ROOT/ffmpeg" install >/dev/null
	git -c advice.detachedHead=false clone --quiet --depth 1 -b "$FFMPEG_TAG" https://github.com/FFmpeg/FFmpeg.git "$WORK/ffmpeg"
	(
		cd "$WORK/ffmpeg"
		patch -p1 < "$SCRIPT_DIR/../flatpak/0001-vulkan-ignore-frames-without-hw-context.patch"
		# Sharing this computer: scale_d3d11's output as single textures (some drivers refuse
		# its array of NV12 render targets, and it wrote every picture into the array's first slice)
		patch -p1 < "$SCRIPT_DIR/../ffmpeg-patches/0001-scale_d3d11-single-textures.patch"
		# Vulkan headers from 1.4.370 on have no name for VK_KHR_portability_subset any more
		patch -p1 < "$SCRIPT_DIR/../ffmpeg-patches/0002-vulkan-portability-subset-name.patch"
		# The decoder and encoder lists are the ones of scripts/build-ffmpeg-windows.sh.
		# Going live: H.264 from NVIDIA, AMD or Windows' own encoder (Media Foundation, which
		# also uses Intel's), AAC, FLV over RTMP or RTMPS (TLS through Windows' Schannel).
		# A game computer's picture (gui/src/pcsource.cpp's kHevcEncoders, kAv1Encoders): HEVC and
		# AV1 from the same three; the app decodes AV1 on the graphics card (FFmpeg's own av1
		# decoder has no software path: Direct3D 11, Vulkan, NVDEC).
		# Sharing a game on this computer: a window or a screen through Windows Graphics
		# Capture (gfxcapture) or Desktop Duplication (ddagrab), made NV12 on the graphics card
		PKG_CONFIG_LIBDIR="$ROOT/ffmpeg/lib/pkgconfig:$ROOT/msys2/clang64/lib/pkgconfig:$ROOT/msys2/clang64/share/pkgconfig" \
		./configure \
			--prefix="$ROOT/ffmpeg" \
			--arch=x86_64 --target-os=mingw32 --cross-prefix=x86_64-w64-mingw32- \
			--cc=x86_64-w64-mingw32-clang --cxx=x86_64-w64-mingw32-clang++ \
			--host-cc=gcc --pkg-config=pkg-config \
			--extra-cflags="-I$ROOT/msys2/clang64/include" \
			--disable-all --disable-doc --disable-debug --enable-shared --disable-static \
			--enable-avformat --enable-avcodec \
			--enable-decoder=h264 --enable-decoder=hevc --enable-decoder=av1 \
			--enable-decoder=h264_cuvid --enable-decoder=hevc_cuvid \
			--enable-hwaccel=h264_vulkan --enable-hwaccel=hevc_vulkan --enable-hwaccel=av1_vulkan \
			--enable-hwaccel=h264_d3d11va --enable-hwaccel=hevc_d3d11va --enable-hwaccel=av1_d3d11va \
			--enable-hwaccel=h264_d3d11va2 --enable-hwaccel=hevc_d3d11va2 --enable-hwaccel=av1_d3d11va2 \
			--enable-hwaccel=h264_nvdec --enable-hwaccel=hevc_nvdec --enable-hwaccel=av1_nvdec \
			--enable-cuvid --enable-nvdec --enable-ffnvcodec \
			--enable-encoder=aac \
			--enable-nvenc --enable-encoder=h264_nvenc,hevc_nvenc,av1_nvenc \
			--enable-amf --enable-encoder=h264_amf,hevc_amf,av1_amf \
			--enable-mediafoundation --enable-encoder=h264_mf,hevc_mf,av1_mf \
			--enable-muxer=flv --enable-schannel \
			--enable-protocol=rtmp --enable-protocol=rtmps --enable-protocol=tcp \
			--enable-protocol=tls --enable-protocol=file \
			--enable-decoder=flac,mp3float,mp3,vorbis,opus,aac,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_u8 \
			--enable-demuxer=flac,mp3,ogg,wav,mov,aac --enable-parser=flac,mpegaudio,opus,vorbis,aac \
			--enable-decoder=webp \
			--enable-avfilter --enable-filter=buffer,buffersink,gfxcapture,ddagrab,scale_d3d11,hwdownload,format
		grep -qE '^#define CONFIG_GFXCAPTURE_FILTER 1' config_components.h \
			|| { echo "error: FFmpeg was configured without the gfxcapture filter" >&2; exit 1; }
		# The nameplates' pictures (gui/src/platesart.cpp): WebP, which Qt has no plugin for in these builds
		grep -qE '^#define CONFIG_WEBP_DECODER 1' config_components.h \
			|| { echo "error: FFmpeg was configured without the WebP decoder" >&2; exit 1; }
		# The app asks FFmpeg for Direct3D 11 through a device context: that is the d3d11va2 hwaccel
		# (the older d3d11va one has none), without it "d3d11va" decoding fails on every Windows PC
		for h in H264_D3D11VA2 HEVC_D3D11VA2 AV1_D3D11VA2; do
			grep -qE "^#define CONFIG_${h}_HWACCEL 1" config_components.h \
				|| { echo "error: FFmpeg was configured without the ${h} hwaccel" >&2; exit 1; }
		done
		# A game computer's HEVC and AV1, and the app's AV1: said in the log; all but Vulkan's
		# (which the headers decide) checked
		echo "== FFmpeg for game computers:"
		for c in HEVC_NVENC_ENCODER AV1_NVENC_ENCODER HEVC_AMF_ENCODER AV1_AMF_ENCODER HEVC_MF_ENCODER AV1_MF_ENCODER \
			AV1_DECODER AV1_NVDEC_HWACCEL AV1_VULKAN_HWACCEL; do
			grep -E "^#define CONFIG_${c} " config_components.h || true
			[ "$c" = AV1_VULKAN_HWACCEL ] || grep -qE "^#define CONFIG_${c} 1" config_components.h \
				|| { echo "error: FFmpeg was configured without ${c}" >&2; exit 1; }
		done
		make -j"$(nproc)" >/dev/null
		make install >/dev/null
	)
	echo "$FFMPEG_BUILD" > "$ROOT/ffmpeg/psrpt-build.txt"
	rm -rf "$WORK"
fi

### The controller driver's setup ###########################################
if [ ! -f "$ROOT/drivers/$VIGEMBUS_FILE" ]; then
	echo "== ViGEmBus $VIGEMBUS_VERSION (its setup)"
	mkdir -p "$ROOT/drivers"
	download "https://github.com/nefarius/ViGEmBus/releases/download/v${VIGEMBUS_VERSION}/${VIGEMBUS_FILE}" \
		"/tmp/${VIGEMBUS_FILE}" "$VIGEMBUS_SHA256"
	mv "/tmp/${VIGEMBUS_FILE}" "$ROOT/drivers/${VIGEMBUS_FILE}"
fi
# Every time, the cached one too: what goes to people is exactly the file of that release
echo "${VIGEMBUS_SHA256}  $ROOT/drivers/${VIGEMBUS_FILE}" | sha256sum -c - \
	|| { rm -f "$ROOT/drivers/${VIGEMBUS_FILE}"; echo "error: the controller driver's setup is not the one of ViGEmBus ${VIGEMBUS_VERSION}" >&2; exit 1; }

du -sh "$ROOT"/* 2>/dev/null || true
echo "== Windows cross-build environment ready in $ROOT"
