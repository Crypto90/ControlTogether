#ifndef CHIAKI_FFMPEG_DECODER_H
#define CHIAKI_FFMPEG_DECODER_H

#include <chiaki/config.h>
#include <chiaki/log.h>
#include <chiaki/thread.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include <libavcodec/avcodec.h>
#include <libavutil/rational.h>

typedef struct chiaki_ffmpeg_decoder_t ChiakiFfmpegDecoder;

typedef struct chiaki_ffmpeg_frame_t ChiakiFfmpegFrame;

typedef void (*ChiakiFfmpegFrameAvailable)(ChiakiFfmpegDecoder *decover, void *user);

struct chiaki_ffmpeg_frame_t
{
	AVFrame *frame;
	double pts;
	double duration;
	bool recovered;
};

struct chiaki_ffmpeg_decoder_t
{
	ChiakiLog *log;
	ChiakiMutex mutex;
	const AVCodec *av_codec;
	AVCodecContext *codec_context;
	enum AVPixelFormat hw_pix_fmt;
	AVBufferRef *hw_device_ctx;
	bool hdr_enabled;
	ChiakiMutex cb_mutex;
	ChiakiFfmpegFrameAvailable frame_available_cb;
	void *frame_available_cb_user;
	int32_t frames_lost;
	bool frame_recovered;
	int32_t session_bitrate_kbps;
	int64_t synthetic_packet_pts;
	AVRational synthetic_time_base;
	AVRational synthetic_framerate;
	double synthetic_frame_duration_us;
	double synthetic_candidate_duration_us;
	uint64_t synthetic_last_sample_time_us;
	uint8_t synthetic_candidate_count;
	/**
	 * Codecs (1 << ChiakiCodec) decoded in software although the hardware device has a decoder for them:
	 * the card refuses it when it starts (chiaki_ffmpeg_decoder_set_software()).
	 */
	uint32_t software_codecs;
	/** When the last packets went in (their pts and the time), for a picture's time in the decoder. */
	int64_t decode_in_pts[16];
	uint64_t decode_in_us[16];
	unsigned decode_in_next;
	/** A picture's time in the decoder lately (µs, averaged; 0: not known yet). */
	double decode_us;
};

CHIAKI_EXPORT ChiakiErrorCode chiaki_ffmpeg_decoder_init(ChiakiFfmpegDecoder *decoder, ChiakiLog *log,
		ChiakiCodec codec, unsigned int max_fps, const char *hw_decoder_name, AVBufferRef *hw_device_ctx,
		ChiakiFfmpegFrameAvailable frame_available_cb, void *frame_available_cb_user);
CHIAKI_EXPORT void chiaki_ffmpeg_decoder_fini(ChiakiFfmpegDecoder *decoder);
/**
 * Decodes another codec from now on (a host that switches a guest between its pictures, which
 * may be H.265 and H.264): on the same hardware device where it can decode that codec, else in
 * software. What was not decoded yet is dropped; the next packet has to be a key frame.
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_ffmpeg_decoder_set_codec(ChiakiFfmpegDecoder *decoder, ChiakiCodec codec);
/**
 * Decodes `codec` (with its HDR form) in software from the next chiaki_ffmpeg_decoder_set_codec() on,
 * without trying the hardware device: where the card has a decoder for it in FFmpeg but refuses it when
 * it starts, FFmpeg tries again (and says so) at every key frame and decodes in software anyway.
 */
CHIAKI_EXPORT void chiaki_ffmpeg_decoder_set_software(ChiakiFfmpegDecoder *decoder, ChiakiCodec codec, bool software);
/** A picture's time from going into the decoder to coming out of it lately (µs, averaged); 0 while not known. */
CHIAKI_EXPORT double chiaki_ffmpeg_decoder_decode_us(ChiakiFfmpegDecoder *decoder);
CHIAKI_EXPORT bool chiaki_ffmpeg_decoder_video_sample_cb(uint8_t *buf, size_t buf_size, int32_t frames_lost, bool frame_recovered, void *user);
CHIAKI_EXPORT ChiakiFfmpegFrame chiaki_ffmpeg_decoder_pull_frame(ChiakiFfmpegDecoder *decoder, int32_t *frames_lost);
CHIAKI_EXPORT enum AVPixelFormat chiaki_ffmpeg_decoder_get_pixel_format(ChiakiFfmpegDecoder *decoder);

/**
 * Compute the wall-clock pts (seconds) and frame duration (seconds) from raw
 * AVFrame timestamp fields and codec context timing metadata.  Exposed for
 * unit testing; normally called internally by chiaki_ffmpeg_decoder_pull_frame.
 *
 * Fallback chain for time_base: pkt_timebase → ctx_timebase → {1,1000000}.
 * Fallback chain for pts:       best_effort_timestamp → pts → 0.
 * Fallback for fps:             framerate or 60.0.
 */
CHIAKI_EXPORT void chiaki_ffmpeg_frame_get_timing(
	AVFrame *frame,
	AVRational pkt_timebase,
	AVRational ctx_timebase,
	AVRational framerate,
	double *out_pts,
	double *out_duration);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_FFMPEG_DECODER_H
