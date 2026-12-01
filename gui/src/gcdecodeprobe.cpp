// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Whether HEVC and AV1 decode on this computer's graphics card (gcdecodeprobe.h).

#include "gcdecodeprobe.h"

#include <cstring>
#include <map>
#include <mutex>
#include <utility>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
}

namespace {

/**
 * One key frame of 256 x 144 flat grey, HEVC Main (libx265: VPS, SPS, PPS, one IDR slice), Annex B.
 * Large enough for the cards' smallest size, small enough to be decoded in a moment.
 */
const uint8_t kHevcKeyFrame[] = {
	0x00, 0x00, 0x00, 0x01, 0x40, 0x01, 0x0c, 0x01, 0xff, 0xff, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00,
	0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x3c, 0x95, 0x98, 0x09, 0x00, 0x00, 0x00, 0x01,
	0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03,
	0x00, 0x3c, 0xa0, 0x08, 0x08, 0x09, 0x16, 0x59, 0x59, 0xa4, 0x93, 0x2b, 0xc0, 0x5a, 0x02, 0x00,
	0x00, 0x03, 0x00, 0x02, 0x00, 0x00, 0x03, 0x00, 0x3c, 0x10, 0x00, 0x00, 0x00, 0x01, 0x44, 0x01,
	0xc1, 0x72, 0xb4, 0x62, 0x40, 0x00, 0x00, 0x01, 0x28, 0x01, 0xaf, 0x08, 0x59, 0x31, 0xe0, 0xf9,
	0x29, 0xe3, 0x9b, 0x2a, 0xff, 0xa1, 0xa9, 0xac, 0x23, 0x20, 0xa9, 0x80, 0xa9, 0x0d, 0xc8, 0x06,
	0xe8, 0xe7, 0x87, 0x80, 0x93, 0x16, 0xe7, 0x10, 0x0b, 0x18,
};

/** The same picture in AV1 Main (SVT-AV1: temporal delimiter, sequence header, one key frame), as OBUs. */
const uint8_t kAv1KeyFrame[] = {
	0x12, 0x00, 0x0a, 0x0b, 0x02, 0x00, 0x00, 0x05, 0x5d, 0xff, 0xe3, 0xc6, 0xaf, 0x98, 0x04, 0x32,
	0x14, 0x10, 0x00, 0x8e, 0x80, 0x82, 0x08, 0x10, 0x40, 0x40, 0x00, 0x02, 0x00, 0x83, 0xbd, 0xe9,
	0xd2, 0x1c, 0x64, 0x76, 0x60,
};

struct Wanted
{
	AVPixelFormat hw = AV_PIX_FMT_NONE;
	bool offered = false;
};

AVPixelFormat ChooseFormat(AVCodecContext *context, const AVPixelFormat *formats)
{
	auto *wanted = static_cast<Wanted *>(context->opaque);
	for(const AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; f++)
	{
		if(*f == wanted->hw)
		{
			wanted->offered = true;
			return *f;
		}
	}
	// The card's setup failed (FFmpeg asks again without it), or it was never offered: in software
	for(const AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; f++)
	{
		const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(*f);
		if(d && !(d->flags & AV_PIX_FMT_FLAG_HWACCEL))
			return *f;
	}
	return formats[0];
}

} // namespace

int GcDecodeProbe::DecodeKeyFrame(AVCodecID codec, AVBufferRef *hw_device_ctx, std::string *why)
{
	const uint8_t *data = codec == AV_CODEC_ID_HEVC ? kHevcKeyFrame : codec == AV_CODEC_ID_AV1 ? kAv1KeyFrame : nullptr;
	const size_t size = codec == AV_CODEC_ID_HEVC ? sizeof(kHevcKeyFrame) : sizeof(kAv1KeyFrame);
	if(!data)
	{
		if(why)
			*why = "no key frame of that codec to try";
		return AV_PIX_FMT_NONE;
	}
	// AV1 on a card is FFmpeg's own decoder ("av1"); in software libdav1d where it is there
	const AVCodec *decoder = codec == AV_CODEC_ID_AV1
		? (hw_device_ctx ? avcodec_find_decoder_by_name("av1") : (avcodec_find_decoder_by_name("libdav1d") ? avcodec_find_decoder_by_name("libdav1d") : avcodec_find_decoder_by_name("av1")))
		: avcodec_find_decoder(codec);
	if(!decoder)
	{
		if(why)
			*why = "this FFmpeg has no decoder for it";
		return AV_PIX_FMT_NONE;
	}
	Wanted wanted;
	if(hw_device_ctx)
	{
		const AVHWDeviceType type = reinterpret_cast<AVHWDeviceContext *>(hw_device_ctx->data)->type;
		for(int i = 0;; i++)
		{
			const AVCodecHWConfig *config = avcodec_get_hw_config(decoder, i);
			if(!config)
				break;
			if((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && config->device_type == type)
			{
				wanted.hw = config->pix_fmt;
				break;
			}
		}
		if(wanted.hw == AV_PIX_FMT_NONE)
		{
			if(why)
				*why = std::string("FFmpeg's ") + decoder->name + " has nothing for " + av_hwdevice_get_type_name(type);
			return AV_PIX_FMT_NONE;
		}
	}
	AVCodecContext *context = avcodec_alloc_context3(decoder);
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	int result = AV_PIX_FMT_NONE;
	if(context && packet && frame && av_new_packet(packet, static_cast<int>(size)) == 0)
	{
		memcpy(packet->data, data, size);
		packet->flags |= AV_PKT_FLAG_KEY;
		context->opaque = &wanted;
		context->get_format = ChooseFormat;
		if(hw_device_ctx)
			context->hw_device_ctx = av_buffer_ref(hw_device_ctx);
		if(avcodec_open2(context, decoder, nullptr) < 0)
		{
			if(why)
				*why = "the decoder did not open";
		}
		else
		{
			avcodec_send_packet(context, packet);
			avcodec_send_packet(context, nullptr);
			if(avcodec_receive_frame(context, frame) >= 0)
			{
				result = frame->format;
				if(why)
					*why = std::string("decoded to ") + (av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame->format))
						? av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame->format)) : "?");
			}
			else if(why)
				*why = wanted.offered ? "the card's decoder gave no picture" : "no picture came out";
		}
	}
	av_frame_free(&frame);
	av_packet_free(&packet);
	avcodec_free_context(&context);
	return result;
}

bool GcDecodeProbe::InHardware(AVCodecID codec, AVBufferRef *hw_device_ctx, std::string *why)
{
	if(!hw_device_ctx)
	{
		if(why)
			*why = "the stream decodes in software (no graphics card's decoder chosen)";
		return false;
	}
	const AVHWDeviceType type = reinterpret_cast<AVHWDeviceContext *>(hw_device_ctx->data)->type;
	static std::mutex mutex;
	static std::map<std::pair<int, int>, std::pair<bool, std::string>> known;
	std::lock_guard<std::mutex> lock(mutex);
	const auto key = std::make_pair(static_cast<int>(codec), static_cast<int>(type));
	auto found = known.find(key);
	if(found == known.end())
	{
		std::string said;
		const int format = DecodeKeyFrame(codec, hw_device_ctx, &said);
		// The card's own format came out, not a picture in memory decoded in software
		const AVPixFmtDescriptor *d = format >= 0 ? av_pix_fmt_desc_get(static_cast<AVPixelFormat>(format)) : nullptr;
		const bool ok = d && (d->flags & AV_PIX_FMT_FLAG_HWACCEL);
		found = known.emplace(key, std::make_pair(ok, std::string(av_hwdevice_get_type_name(type)) + ": " + said)).first;
	}
	if(why)
		*why = found->second.second;
	return found->second.first;
}
