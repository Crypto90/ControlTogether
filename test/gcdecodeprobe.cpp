// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Whether HEVC and AV1 decode on this computer's graphics card (gui/include/gcdecodeprobe.h, from
// 1.0.0): the tiny key frames it tries are real ones (they decode in software to 256 x 144), no
// device is "no", and on a computer with a decoding device (VideoToolbox on a Mac, VAAPI where one
// opens) the answer comes with the card's own format and is remembered.
//
//   build/gui/gcdecodeprobe-test

#include "gcdecodeprobe.h"

#include <cstdio>
#include <string>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
}

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

int main()
{
	// In software: the key frames are good ones
	std::string why;
	const int hevc = GcDecodeProbe::DecodeKeyFrame(AV_CODEC_ID_HEVC, nullptr, &why);
	std::printf("HEVC in software: %s\n", why.c_str());
	CHECK(hevc == AV_PIX_FMT_YUV420P);
	if(avcodec_find_decoder_by_name("libdav1d"))
	{
		const int av1 = GcDecodeProbe::DecodeKeyFrame(AV_CODEC_ID_AV1, nullptr, &why);
		std::printf("AV1 in software: %s\n", why.c_str());
		CHECK(av1 == AV_PIX_FMT_YUV420P);
	}
	else
		std::printf("AV1 in software: no libdav1d in this FFmpeg, not tried\n");
	// No device: never "on the card"
	CHECK(!GcDecodeProbe::InHardware(AV_CODEC_ID_HEVC, nullptr, &why));
	CHECK(!why.empty());
	// A device where one opens here: whatever it says, a second ask says the same without trying again
	for(const AVHWDeviceType type : { AV_HWDEVICE_TYPE_VIDEOTOOLBOX, AV_HWDEVICE_TYPE_VAAPI, AV_HWDEVICE_TYPE_D3D11VA })
	{
		AVBufferRef *device = nullptr;
		if(av_hwdevice_ctx_create(&device, type, nullptr, nullptr, 0) < 0)
			continue;
		std::string first, again;
		const bool card = GcDecodeProbe::InHardware(AV_CODEC_ID_HEVC, device, &first);
		std::printf("HEVC on %s: %s (%s)\n", av_hwdevice_get_type_name(type), card ? "yes" : "no", first.c_str());
		CHECK(GcDecodeProbe::InHardware(AV_CODEC_ID_HEVC, device, &again) == card);
		CHECK(first == again);
#if defined(__APPLE__)
		// Every Mac this app runs on decodes HEVC with VideoToolbox
		if(type == AV_HWDEVICE_TYPE_VIDEOTOOLBOX)
			CHECK(card);
#endif
		av_buffer_unref(&device);
	}
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
