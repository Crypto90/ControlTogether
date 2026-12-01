// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer's picture in each codec its graphics card encodes (docs/game-computer.md): the
// test picture through PcCapture in H.264, HEVC and AV1, and HEVC and AV1 in HDR10 (the test
// picture as from an HDR screen, PSRPT_PC_TEST_HDR). What comes out is decoded again with FFmpeg,
// as the app does: every access unit decodes, a key frame decodes on its own (a guest or an app
// that starts there), and HDR10 is 10 bits in BT.2020 with PQ.
//
//   build/gui/pcsource-codec-test
//
// Exit code 0: every codec this computer encodes passed; those it has no encoder for are said and skipped.

#include "pcsource.h"

#include <coplay/protocol.h>
#include <coplay/video.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
}

#include <QByteArray>
#include <QCoreApplication>

#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Outcome
{
	bool started = false;
	bool skipped = false;
	std::string encoder;
	PcCapture::Config::Codec codec = PcCapture::Config::Codec::H264;
	bool hdr = false;
	int units = 0;
	int keys = 0;
	int decoded = 0;
	int decoded_from_key = 0;
	std::string format;
	int trc = 0;
	int primaries = 0;
};

coplay::VideoCodec WireCodec(PcCapture::Config::Codec codec, bool hdr)
{
	switch(codec)
	{
		case PcCapture::Config::Codec::Hevc:
			return hdr ? coplay::VideoCodec::H265Hdr : coplay::VideoCodec::H265;
		case PcCapture::Config::Codec::Av1:
			return hdr ? coplay::VideoCodec::Av1Hdr : coplay::VideoCodec::Av1;
		default:
			return coplay::VideoCodec::H264;
	}
}

/** Decodes the access units in order from `first` on; how many pictures came out, and the last one's format. */
int Decode(const std::vector<std::vector<uint8_t>> &units, size_t first, PcCapture::Config::Codec codec, Outcome *o)
{
	const AVCodecID id = codec == PcCapture::Config::Codec::Hevc ? AV_CODEC_ID_HEVC
		: codec == PcCapture::Config::Codec::Av1 ? AV_CODEC_ID_AV1 : AV_CODEC_ID_H264;
	const AVCodec *decoder = avcodec_find_decoder(id);
	if(!decoder)
		return -1;
	AVCodecContext *ctx = avcodec_alloc_context3(decoder);
	if(avcodec_open2(ctx, decoder, nullptr) < 0)
	{
		avcodec_free_context(&ctx);
		return -1;
	}
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	int count = 0;
	auto drain = [&]() {
		while(avcodec_receive_frame(ctx, frame) >= 0)
		{
			count++;
			const char *name = av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame->format));
			o->format = name ? name : "?";
			o->trc = frame->color_trc;
			o->primaries = frame->color_primaries;
			av_frame_unref(frame);
		}
	};
	for(size_t i = first; i < units.size(); i++)
	{
		av_new_packet(packet, static_cast<int>(units[i].size()));
		memcpy(packet->data, units[i].data(), units[i].size());
		avcodec_send_packet(ctx, packet);
		av_packet_unref(packet);
		drain();
	}
	avcodec_send_packet(ctx, nullptr);
	drain();
	av_frame_free(&frame);
	av_packet_free(&packet);
	avcodec_free_context(&ctx);
	return count;
}

Outcome Run(PcCapture::Config::Codec codec, bool hdr)
{
	Outcome o;
	PcCapture::Config config;
	config.target.kind = QStringLiteral("test");
	config.target.title = QStringLiteral("test picture");
	config.width = 1280;
	config.height = 720;
	config.fps = 60;
	config.video_kbps = 8000;
	config.sound = false;
	config.codec = codec;
	config.hdr = hdr;
	config.h264_fallback = false;
	std::mutex mutex;
	std::vector<std::vector<uint8_t>> units;
	PcCapture::Callbacks callbacks;
	callbacks.on_video = [&](const uint8_t *data, size_t size) {
		std::lock_guard<std::mutex> lock(mutex);
		units.emplace_back(data, data + size);
	};
	callbacks.on_log = [](const std::string &line) { std::printf("    log: %s\n", line.c_str()); };
	callbacks.on_error = [](const std::string &why) { std::printf("    error: %s\n", why.c_str()); };
	PcCapture capture(config, callbacks);
	std::string error;
	if(!capture.Start(&error))
	{
		std::printf("    not here: %s\n", error.c_str());
		o.skipped = true;
		return o;
	}
	o.started = true;
	o.encoder = capture.Encoder();
	o.codec = capture.CodecInUse();
	o.hdr = capture.Hdr();
	std::this_thread::sleep_for(std::chrono::milliseconds(1500));
	// A key frame in the middle, as when a guest or the app starts decoding there
	capture.RequestKeyframe();
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));
	capture.Stop();
	const coplay::VideoCodec wire = WireCodec(o.codec, o.hdr);
	size_t second_key = 0;
	for(size_t i = 0; i < units.size(); i++)
	{
		const coplay::FrameKind kind = coplay::ClassifyFrame(wire, units[i].data(), units[i].size());
		if(kind == coplay::FrameKind::Key)
		{
			// The second one: what the key frame asked for gives
			if(++o.keys == 2)
				second_key = i;
		}
	}
	o.units = static_cast<int>(units.size());
	o.decoded = Decode(units, 0, o.codec, &o);
	if(second_key)
	{
		Outcome from_key;
		o.decoded_from_key = Decode(units, second_key, o.codec, &from_key);
	}
	return o;
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	qputenv("PSRPT_PC_TEST_HDR", "1");
	const PcSource::Encoders encoders = PcSource::HardwareEncoders();
	std::printf("graphics card: HEVC %s%s, AV1 %s%s; HDR capture %s\n",
		encoders.hevc.empty() ? "none" : encoders.hevc.c_str(), encoders.hevc_10bit ? " (10 bits)" : "",
		encoders.av1.empty() ? "none" : encoders.av1.c_str(), encoders.av1_10bit ? " (10 bits)" : "",
		PcSource::CanCaptureHdr() ? "yes" : "no");
	struct Case
	{
		const char *name;
		PcCapture::Config::Codec codec;
		bool hdr;
	};
	const Case cases[] = {
		{ "H.264", PcCapture::Config::Codec::H264, false },
		{ "HEVC", PcCapture::Config::Codec::Hevc, false },
		{ "HEVC HDR10", PcCapture::Config::Codec::Hevc, true },
		{ "AV1", PcCapture::Config::Codec::Av1, false },
		{ "AV1 HDR10", PcCapture::Config::Codec::Av1, true },
	};
	int failed = 0;
	for(const Case &c : cases)
	{
		std::printf("%s:\n", c.name);
		const Outcome o = Run(c.codec, c.hdr);
		if(o.skipped)
			continue;
		const bool ten_bits = o.format.find("10") != std::string::npos;
		bool ok = o.codec == c.codec && o.units > 30 && o.keys >= 2 && o.decoded >= o.units - 2 && o.decoded_from_key > 0;
		if(c.hdr)
			ok = ok && o.hdr && ten_bits && o.trc == AVCOL_TRC_SMPTE2084 && o.primaries == AVCOL_PRI_BT2020;
		else
			ok = ok && !o.hdr && !ten_bits;
		std::printf("    %s with %s: %d access units, %d key frames, %d decoded (%d from the second key frame), %s, trc %d, primaries %d\n",
			ok ? "OK" : "FAILED", o.encoder.c_str(), o.units, o.keys, o.decoded, o.decoded_from_key, o.format.c_str(), o.trc, o.primaries);
		if(!ok)
			failed++;
	}
	return failed ? 1 : 0;
}
