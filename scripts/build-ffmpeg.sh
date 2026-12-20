#!/bin/bash

export SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" >/dev/null 2>&1 && pwd )"
cd $(dirname "${BASH_SOURCE[0]}")/..
cd "./$1"
shift
ROOT="`pwd`"

TAG=n9.0.2
NV_CODEC_TAG=n13.1.15.0

FFMPEG_NV_CODEC_FLAGS=()
if [ "$(uname -s)" = "Linux" ] && [ "$(uname -m)" = "x86_64" ]
then
    if [ ! -d "nv-codec-headers" ]; then
        git clone https://github.com/FFmpeg/nv-codec-headers.git || exit 1
    fi
    cd nv-codec-headers || exit 1
    git checkout $NV_CODEC_TAG || exit 1
    make PREFIX=/usr install || exit 1
    cd .. || exit 1

    FFMPEG_NV_CODEC_FLAGS=(
        --enable-decoder=h264_cuvid
        --enable-decoder=hevc_cuvid
        --enable-hwaccel=h264_nvdec
        --enable-hwaccel=hevc_nvdec
        --enable-hwaccel=av1_nvdec
        --enable-cuvid
        --enable-nvdec
        --enable-ffnvcodec
        # Going live: NVIDIA's encoder; a game computer's picture also in HEVC and AV1
        # (gui/src/pcsource.cpp's kHevcEncoders, kAv1Encoders)
        --enable-nvenc
        --enable-encoder=h264_nvenc
        --enable-encoder=hevc_nvenc
        --enable-encoder=av1_nvenc
    )
fi

# A game computer's picture (docs/game-computer.md, "Its picture"): HEVC and AV1 from Intel's and
# AMD's graphics cards (VAAPI; HEVC Main10 is the same encoder), and the app decodes AV1 on the
# graphics card (FFmpeg's own av1 decoder has no software path: VAAPI, Vulkan, NVDEC above)
FFMPEG_GC_FLAGS=(
    --enable-encoder=hevc_vaapi
    --enable-encoder=av1_vaapi
    --enable-decoder=av1
    --enable-hwaccel=av1_vaapi
    --enable-hwaccel=av1_vulkan
)

# Going live (gui/src/livestream.cpp): H.264 in hardware (VAAPI here, NVENC above), AAC,
# FLV over RTMP or RTMPS (TLS through OpenSSL 3, which FFmpeg takes as LGPL v3)
FFMPEG_LIVE_FLAGS=(
    --enable-version3
    --enable-openssl
    --enable-encoder=aac
    --enable-encoder=h264_vaapi
    --enable-muxer=flv
    --enable-protocol=rtmp
    --enable-protocol=rtmps
    --enable-protocol=tcp
    --enable-protocol=tls
    --enable-protocol=file
)
# Sounds (gui/src/sounddecoder.cpp): the app's own alert sounds and scene music are FLAC;
# players may pick their own music as MP3, Ogg (Vorbis, Opus), FLAC, WAV or AAC/M4A (scene music,
# the room's music player)
FFMPEG_LIVE_FLAGS+=(
    --enable-decoder=flac,mp3float,mp3,vorbis,opus,aac,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_u8
    # The nameplates' pictures (gui/src/platesart.cpp): WebP, which Qt has no plugin for in these builds
    --enable-decoder=webp
    --enable-demuxer=flac,mp3,ogg,wav,mov,aac
    --enable-parser=flac,mpegaudio,opus,vorbis,aac
)
# FFmpeg's VP8 (the WebP decoder takes it: the nameplates' pictures, gui/src/liveplateart.cpp) needs NASM
# 2.15 or newer; an older system's (the AppImage image's Ubuntu 20.04 has 2.14) is replaced by 2.16.03
# built here from its source, its SHA-256 the one Homebrew's formula has for it too
# (Their servers are away for a moment now and then: tried again for about two minutes)
AGAIN=(--retry 8 --retry-connrefused --retry-delay 15 --connect-timeout 20)
NASM_VERSION=2.16.03
NASM_SHA256=1412a1c760bbd05db026b6c0d1657affd6631cd0a63cddb6f73cc6d4aa616148
nasm_new_enough() {
    command -v nasm >/dev/null && [ "$(printf '%s\n' 2.15 "$(nasm -v | awk '{print $3}')" | sort -V | head -1)" = 2.15 ]
}
if [ "$(uname -m)" = "x86_64" ] && ! nasm_new_enough
then
    echo "== NASM $NASM_VERSION (the system's is too old for FFmpeg's VP8)"
    (
        curl -fsSL "${AGAIN[@]}" -o nasm.tar.xz "https://www.nasm.us/pub/nasm/releasebuilds/$NASM_VERSION/nasm-$NASM_VERSION.tar.xz" \
            && echo "$NASM_SHA256  nasm.tar.xz" | sha256sum -c - \
            && tar xf nasm.tar.xz && cd "nasm-$NASM_VERSION" \
            && ./configure --prefix="$ROOT/nasm" >/dev/null && make -j"$(nproc)" >/dev/null && make install >/dev/null
    ) || exit 1
    export PATH="$ROOT/nasm/bin:$PATH"
    nasm_new_enough || { echo "error: NASM $NASM_VERSION did not build" >&2; exit 1; }
fi

# Cisco's OpenH264 (BSD 2-clause), the encoder for computers without a usable graphics card: going live and clips'
# videos have no other one there. Where the system has none (Ubuntu 20.04, the x86_64 AppImage's image: every release up
# to 1.3.9 went without), it is built here from its source, its SHA-256 the one Homebrew's formula has for it too.
# Its x86 code needs the NASM above
OPENH264_VERSION=2.7.0
OPENH264_SHA256=5178775c8b440073e70920e97d195efff721c0e56d0a78cc82c919e95d54924d
if [ "$(uname -s)" = "Linux" ] && ! pkg-config --exists openh264
then
    echo "== OpenH264 $OPENH264_VERSION (the system has none)"
    (
        curl -fsSL "${AGAIN[@]}" -o openh264.tar.gz "https://github.com/cisco/openh264/archive/refs/tags/v$OPENH264_VERSION.tar.gz" \
            && echo "$OPENH264_SHA256  openh264.tar.gz" | sha256sum -c - \
            && tar xf openh264.tar.gz && cd "openh264-$OPENH264_VERSION" \
            && make -j"$(nproc)" PREFIX=/usr BUILDTYPE=Release install-static >openh264.log 2>&1 \
            && install -D -m 644 LICENSE /usr/share/doc/openh264/copyright \
            || { tail -20 openh264.log 2>/dev/null; exit 1; }
    ) || exit 1
    pkg-config --exists openh264 || { echo "error: OpenH264 $OPENH264_VERSION did not build" >&2; exit 1; }
fi
if pkg-config --exists openh264
then
    FFMPEG_LIVE_FLAGS+=(--enable-libopenh264 --enable-encoder=libopenh264)
else
    echo "note: openh264 not found, live streaming needs a hardware encoder" >&2
fi

git clone https://github.com/FFmpeg/FFmpeg.git ffmpeg --depth 1 -b $TAG && cd ffmpeg || exit 1
git apply ${SCRIPT_DIR}/flatpak/0001-vulkan-ignore-frames-without-hw-context.patch || exit 1
./configure --disable-all --enable-static --enable-avformat --enable-vulkan --enable-libdrm --enable-avcodec --enable-decoder=h264 --enable-decoder=hevc --enable-hwaccel=h264_vaapi --enable-hwaccel=hevc_vaapi --enable-hwaccel=h264_vulkan --enable-hwaccel=hevc_vulkan "${FFMPEG_NV_CODEC_FLAGS[@]}" "${FFMPEG_GC_FLAGS[@]}" "${FFMPEG_LIVE_FLAGS[@]}" --prefix=/usr "$@" || exit 1
# What a game computer and the app got of HEVC and AV1 (configure leaves out what the system's
# headers cannot do, an old libva's AV1, without a word): said in the log, the essential ones checked
echo "== FFmpeg for game computers:"
for c in HEVC_VAAPI_ENCODER AV1_VAAPI_ENCODER HEVC_NVENC_ENCODER AV1_NVENC_ENCODER AV1_DECODER AV1_VAAPI_HWACCEL AV1_VULKAN_HWACCEL AV1_NVDEC_HWACCEL
do
    grep -E "^#define CONFIG_${c} " config_components.h || true
done
for c in HEVC_VAAPI_ENCODER AV1_DECODER
do
    grep -qE "^#define CONFIG_${c} 1" config_components.h || { echo "error: FFmpeg was configured without ${c}" >&2; exit 1; }
done
if [ "$(uname -s)" = "Linux" ]
then
    grep -qE "^#define CONFIG_LIBOPENH264_ENCODER 1" config_components.h || { echo "error: FFmpeg was configured without OpenH264" >&2; exit 1; }
fi
if [ "${#FFMPEG_NV_CODEC_FLAGS[@]}" -gt 0 ]
then
    grep -qE "^#define CONFIG_HEVC_NVENC_ENCODER 1" config_components.h || { echo "error: FFmpeg was configured without HEVC_NVENC_ENCODER" >&2; exit 1; }
fi
make -j4 || exit 1
make install || exit 1
