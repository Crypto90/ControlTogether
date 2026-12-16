#!/bin/bash

export SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" >/dev/null 2>&1 && pwd )"
cd $(dirname "${BASH_SOURCE[0]}")/..
cd "./$1"
shift
ROOT="`pwd`"

TAG=n9.0.2
NV_CODEC_TAG=n13.1.15.0

if [ ! -d "nv-codec-headers" ]; then
    git clone https://github.com/FFmpeg/nv-codec-headers.git || exit 1
fi
cd nv-codec-headers || exit 1
git checkout $NV_CODEC_TAG || exit 1
make PREFIX=/mingw64 install || exit 1
cd .. || exit 1

git clone https://github.com/FFmpeg/FFmpeg.git ffmpeg --depth 1 -b $TAG && cd ffmpeg || exit 1
git apply ${SCRIPT_DIR}/flatpak/0001-vulkan-ignore-frames-without-hw-context.patch || exit 1
git apply ${SCRIPT_DIR}/ffmpeg-patches/0001-scale_d3d11-single-textures.patch || exit 1
./configure --disable-all --enable-shared --enable-ffmpeg --enable-avformat --enable-avcodec --enable-decoder=h264 --enable-decoder=hevc --enable-decoder=av1 --enable-decoder=h264_cuvid --enable-decoder=hevc_cuvid --enable-hwaccel=h264_vulkan --enable-hwaccel=hevc_vulkan --enable-hwaccel=av1_vulkan --enable-hwaccel=h264_d3d11va --enable-hwaccel=hevc_d3d11va --enable-hwaccel=av1_d3d11va --enable-hwaccel=h264_d3d11va2 --enable-hwaccel=hevc_d3d11va2 --enable-hwaccel=av1_d3d11va2 --enable-hwaccel=h264_nvdec --enable-hwaccel=hevc_nvdec --enable-hwaccel=av1_nvdec --enable-cuvid --enable-nvdec --enable-ffnvcodec \
    --enable-encoder=aac --enable-nvenc --enable-encoder=h264_nvenc,hevc_nvenc,av1_nvenc --enable-amf --enable-encoder=h264_amf,hevc_amf,av1_amf \
    --enable-mediafoundation --enable-encoder=h264_mf,hevc_mf,av1_mf --enable-muxer=flv --enable-schannel \
    --enable-protocol=rtmp --enable-protocol=rtmps --enable-protocol=tcp --enable-protocol=tls --enable-protocol=file \
    --enable-decoder=flac,mp3float,mp3,vorbis,opus,aac,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_u8 --enable-decoder=webp --enable-demuxer=flac,mp3,ogg,wav,mov,aac --enable-parser=flac,mpegaudio,opus,vorbis,aac \
    --enable-avfilter --enable-filter=buffer,buffersink,gfxcapture,ddagrab,scale_d3d11,hwdownload,format \
    --prefix=/mingw64 "$@" || exit 1
make -j4 || exit 1
make install || exit 1
