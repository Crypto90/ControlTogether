// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// A few seconds of a session made up for tests of clips: the game painted and encoded by this computer's own
// encoder, as a session's threads would put it into the buffer.
#pragma once

#include "h264encoder.h"

#include <coplay/clip.h>

#include <QBuffer>
#include <QByteArray>
#include <QImage>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
}

inline QByteArray JpegOf(const QImage &image, int quality = 90)
{
	QByteArray out;
	QBuffer buffer(&out);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, "JPG", quality);
	return out;
}

/** Pictures of `paint` from `from_ms` on, `length_ms` long. False where this computer has no H.264 encoder. */
inline bool FeedPaintedGame(coplay::ClipBuffer &buffer, QSize size, int fps, int key_every, uint64_t from_ms, uint32_t length_ms,
	const std::function<void(QImage &, uint32_t)> &paint)
{
	H264Encoder encoder;
	std::string tried;
	if(!encoder.Open(size.width(), size.height(), fps, 12000, key_every, "", &tried))
		return false;
	const uint8_t *extra = encoder.context->extradata;
	const bool lengths = encoder.context->extradata_size > 8 && extra[0] == 1;
	std::vector<uint8_t> config;
	if(!lengths)
		config.assign(extra, extra + encoder.context->extradata_size);
	for(size_t at = 6, i = 0; lengths && i < 2; i++)
	{
		const size_t n = static_cast<size_t>(extra[at] << 8 | extra[at + 1]);
		config.insert(config.end(), { 0, 0, 0, 1 });
		config.insert(config.end(), extra + at + 2, extra + at + 2 + n);
		at += 2 + n + (i == 0 ? 1 : 0);
	}
	buffer.Config(coplay::VideoCodec::H264, 0, 0, config.data(), config.size(), from_ms);
	AVPacket *packet = av_packet_alloc();
	const auto take = [&]() {
		while(avcodec_receive_packet(encoder.context, packet) >= 0)
		{
			std::vector<uint8_t> picture;
			for(int at = 0; lengths && at + 4 <= packet->size;)
			{
				const int n = packet->data[at] << 24 | packet->data[at + 1] << 16 | packet->data[at + 2] << 8 | packet->data[at + 3];
				picture.insert(picture.end(), { 0, 0, 0, 1 });
				picture.insert(picture.end(), packet->data + at + 4, packet->data + at + 4 + n);
				at += 4 + n;
			}
			if(!lengths)
				picture.assign(packet->data, packet->data + packet->size);
			buffer.Video(coplay::VideoCodec::H264, (packet->flags & AV_PKT_FLAG_KEY) != 0, picture.data(), picture.size(),
				from_ms + static_cast<uint64_t>(packet->pts * 1000 / fps));
			av_packet_unref(packet);
		}
	};
	QImage image(size, QImage::Format_RGB32);
	for(int i = 0; i < static_cast<int>(length_ms) * fps / 1000; i++)
	{
		paint(image, static_cast<uint32_t>(i * 1000 / fps));
		av_frame_make_writable(encoder.frame);
		AVFrame *f = encoder.frame;
		for(int y = 0; y < size.height(); y++)
		{
			const QRgb *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
			for(int x = 0; x < size.width(); x++)
			{
				const int r = qRed(row[x]), g = qGreen(row[x]), b = qBlue(row[x]);
				f->data[0][y * f->linesize[0] + x] = static_cast<uint8_t>(16 + ((11966 * r + 40254 * g + 4064 * b + 32768) >> 16));
				if(y % 2 || x % 2)
					continue;
				const uint8_t u = static_cast<uint8_t>(128 + ((-6596 * r - 22189 * g + 28784 * b + 32768) >> 16));
				const uint8_t v = static_cast<uint8_t>(128 + ((28784 * r - 26145 * g - 2639 * b + 32768) >> 16));
				f->data[1][y / 2 * f->linesize[1] + (encoder.planar ? x / 2 : x)] = u;
				(encoder.planar ? f->data[2][y / 2 * f->linesize[2] + x / 2] : f->data[1][y / 2 * f->linesize[1] + x + 1]) = v;
			}
		}
		encoder.Send(i);
		take();
	}
	avcodec_send_frame(encoder.context, nullptr);
	take();
	av_packet_free(&packet);
	return true;
}
