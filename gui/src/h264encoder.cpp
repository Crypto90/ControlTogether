// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "h264encoder.h"

#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
}

namespace {

struct EncoderChoice
{
	const char *name;
	/** What it gets the picture in. */
	AVPixelFormat input;
	/** A hardware device the picture is uploaded to first, or none. */
	AVHWDeviceType device;
	/** Extra options: "key=value:key=value". */
	const char *options;
};

// Hardware first, then what the system or FFmpeg has in software.
const EncoderChoice kEncoders[] = {
#if defined(__APPLE__)
	{ "h264_videotoolbox", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_NONE, "realtime=1:allow_sw=1" },
#elif defined(_WIN32)
	{ "h264_nvenc", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_NONE, "preset=p5:tune=hq:rc=cbr" },
	// "lowlatency": with "transcoding" older cards make three B-pictures in a row, whatever else is asked (R9 M395X)
	{ "h264_amf", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_NONE, "usage=lowlatency:rc=cbr:quality=balanced:max_b_frames=0" },
	{ "h264_mf", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_NONE, "hw_encoding=1:rate_control=cbr:scenario=live_streaming" },
	// Windows' own encoder in software
	{ "h264_mf", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_NONE, "rate_control=cbr:scenario=live_streaming" },
#else
	{ "h264_nvenc", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_NONE, "preset=p5:tune=hq:rc=cbr" },
	{ "h264_vaapi", AV_PIX_FMT_NV12, AV_HWDEVICE_TYPE_VAAPI, "rc_mode=CBR" },
#endif
	{ "libx264", AV_PIX_FMT_YUV420P, AV_HWDEVICE_TYPE_NONE, "preset=veryfast:x264-params=nal-hrd=cbr" },
	{ "libopenh264", AV_PIX_FMT_YUV420P, AV_HWDEVICE_TYPE_NONE, "rc_mode=bitrate:allow_skip_frames=0" },
};

} // namespace

bool H264Encoder::Open(int width, int height, int fps, int kbps, int key_every, const std::string &only, std::string *tried)
{
	Close();
	for(const EncoderChoice &choice : kEncoders)
	{
		if(!only.empty() && only != choice.name)
			continue;
		const AVCodec *codec = avcodec_find_encoder_by_name(choice.name);
		if(!codec)
			continue;
		AVCodecContext *ctx = avcodec_alloc_context3(codec);
		if(!ctx)
			continue;
		ctx->width = width;
		ctx->height = height;
		ctx->time_base = AVRational{1, fps};
		ctx->framerate = AVRational{fps, 1};
		ctx->sample_aspect_ratio = AVRational{1, 1};
		// No B-frames make it simpler for everybody
		ctx->gop_size = key_every;
		ctx->max_b_frames = 0;
		ctx->bit_rate = static_cast<int64_t>(kbps) * 1000;
		ctx->rc_max_rate = ctx->bit_rate;
		ctx->rc_buffer_size = static_cast<int>(ctx->bit_rate);
		ctx->profile = AV_PROFILE_H264_HIGH;
		ctx->color_range = AVCOL_RANGE_MPEG;
		ctx->colorspace = AVCOL_SPC_BT709;
		ctx->color_primaries = AVCOL_PRI_BT709;
		ctx->color_trc = AVCOL_TRC_BT709;
		ctx->pix_fmt = choice.input;
		ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER; // the parameter sets beside the pictures, for the file's or stream's head
		if(strcmp(choice.name, "libopenh264") == 0)
			ctx->profile = AV_PROFILE_H264_CONSTRAINED_BASELINE;

		AVBufferRef *card = nullptr;
		if(choice.device != AV_HWDEVICE_TYPE_NONE)
		{
			if(av_hwdevice_ctx_create(&card, choice.device, nullptr, nullptr, 0) < 0)
			{
				avcodec_free_context(&ctx);
				continue;
			}
			AVBufferRef *frames = av_hwframe_ctx_alloc(card);
			if(!frames)
			{
				av_buffer_unref(&card);
				avcodec_free_context(&ctx);
				continue;
			}
			auto fc = reinterpret_cast<AVHWFramesContext *>(frames->data);
			fc->format = choice.device == AV_HWDEVICE_TYPE_VAAPI ? AV_PIX_FMT_VAAPI : AV_PIX_FMT_NONE;
			fc->sw_format = choice.input;
			fc->width = width;
			fc->height = height;
			fc->initial_pool_size = 8;
			if(fc->format == AV_PIX_FMT_NONE || av_hwframe_ctx_init(frames) < 0)
			{
				av_buffer_unref(&frames);
				av_buffer_unref(&card);
				avcodec_free_context(&ctx);
				continue;
			}
			ctx->pix_fmt = fc->format;
			ctx->hw_frames_ctx = frames;
		}

		AVDictionary *opts = nullptr;
		av_dict_parse_string(&opts, choice.options, "=", ":", 0);
		// A picture asked for as a full one (key_next) is one to start from, where the encoder makes a difference
		av_opt_set(ctx->priv_data, "forced-idr", "1", 0);
		av_opt_set(ctx->priv_data, "forced_idr", "1", 0);
		int err = avcodec_open2(ctx, codec, &opts);
		av_dict_free(&opts);
		if(err < 0)
		{
			if(tried)
			{
				char why[AV_ERROR_MAX_STRING_SIZE] = {};
				av_strerror(err, why, sizeof(why));
				*tried += std::string(tried->empty() ? "" : ", ") + choice.name + " (" + why + ")";
			}
			av_buffer_unref(&card);
			avcodec_free_context(&ctx);
			continue;
		}
		context = ctx;
		device = card;
		planar = choice.input == AV_PIX_FMT_YUV420P;
		name = choice.name;

		frame = av_frame_alloc();
		frame->format = choice.input;
		frame->width = width;
		frame->height = height;
		frame->color_range = AVCOL_RANGE_MPEG;
		frame->colorspace = AVCOL_SPC_BT709;
		frame->color_primaries = AVCOL_PRI_BT709;
		frame->color_trc = AVCOL_TRC_BT709;
		if(av_frame_get_buffer(frame, 0) < 0)
		{
			Close();
			return false;
		}
		return true;
	}
	return false;
}

int H264Encoder::Send(int64_t pts)
{
	frame->pts = pts;
	frame->pict_type = key_next ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
	key_next = false;
	if(!device)
		return avcodec_send_frame(context, frame);
	AVFrame *hw = av_frame_alloc();
	if(!hw || av_hwframe_get_buffer(context->hw_frames_ctx, hw, 0) < 0 || av_hwframe_transfer_data(hw, frame, 0) < 0)
	{
		av_frame_free(&hw);
		return AVERROR(ENOBUFS);
	}
	hw->pts = pts;
	hw->pict_type = frame->pict_type;
	const int err = avcodec_send_frame(context, hw);
	av_frame_free(&hw);
	return err;
}

void H264Encoder::Close()
{
	av_frame_free(&frame);
	avcodec_free_context(&context);
	av_buffer_unref(&device);
	planar = false;
	name.clear();
}
