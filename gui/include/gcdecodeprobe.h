// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_GCDECODEPROBE_H
#define PSRPT_GCDECODEPROBE_H

// Whether this computer decodes HEVC or AV1 on its graphics card, as the stream would (from 1.0.0):
// a game computer's picture comes in HEVC or AV1 only where it does, else in H.264. FFmpeg says a
// card "can" (a hardware configuration for the codec), yet the card may still refuse it when it
// starts (an AMD Radeon R9 M395X with d3d11va: "Failed setup for format d3d11: hwaccel
// initialisation returned error", at every key frame, while it decodes in software). So it is
// tried: one tiny key frame, decoded with the same kind of device the stream's decoder uses.

#include <cstdint>
#include <string>

// FFmpeg's older headers (the aarch64 build's) want the C limits macros in C++
#ifndef __STDC_CONSTANT_MACROS
#define __STDC_CONSTANT_MACROS
#endif
extern "C" {
#include <libavcodec/codec_id.h>
}

struct AVBufferRef;

namespace GcDecodeProbe {

/**
 * Whether `codec` (AV_CODEC_ID_HEVC or AV_CODEC_ID_AV1) decodes on the device of `hw_device_ctx`
 * (the stream's decoder's); false without a device. Tried once for each kind of device and codec,
 * then remembered while the app runs. `why` says what it found.
 */
bool InHardware(AVCodecID codec, AVBufferRef *hw_device_ctx, std::string *why = nullptr);

/**
 * The pixel format one tiny key frame of `codec` decodes to with that device (null: in software),
 * AV_PIX_FMT_NONE (-1) where nothing came out. For InHardware() and its test.
 */
int DecodeKeyFrame(AVCodecID codec, AVBufferRef *hw_device_ctx, std::string *why = nullptr);

} // namespace GcDecodeProbe

#endif // PSRPT_GCDECODEPROBE_H
