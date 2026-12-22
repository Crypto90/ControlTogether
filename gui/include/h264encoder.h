// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_H264ENCODER_H
#define CHIAKI_H264ENCODER_H

#include <cstdint>
#include <string>

extern "C" {
struct AVBufferRef;
struct AVCodecContext;
struct AVFrame;
}

/**
 * This computer's H.264 encoder for pictures of our own, the first that opens: hardware, then what the
 * system or FFmpeg has in software. For going live (livestream.h) and for clips (cliprender.h). Pictures go
 * in as NV12 or YUV420P (`planar`), BT.709 in the limited range; there are no B-frames, and its parameter
 * sets are in the context's extradata.
 */
struct H264Encoder
{
	AVCodecContext *context = nullptr;
	/** A picture to fill: Send() passes it on. */
	AVFrame *frame = nullptr;
	AVBufferRef *device = nullptr;
	bool planar = false;
	std::string name;
	/** The next picture is a full one (a place that just connected starts with it), then false again. */
	bool key_next = false;

	/**
	 * Opens the first that works; `only` names one to use, empty for any. False if there is none: `tried`
	 * then says which were there and why they would not open.
	 */
	bool Open(int width, int height, int fps, int kbps, int key_every, const std::string &only, std::string *tried);
	/** Hands `frame` over with this number; an AVERROR, or 0. */
	int Send(int64_t pts);
	void Close();
	~H264Encoder() { Close(); }
	H264Encoder() = default;
	H264Encoder(const H264Encoder &) = delete;
	H264Encoder &operator=(const H264Encoder &) = delete;
};

#endif // CHIAKI_H264ENCODER_H
