// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "cliprender.h"

#include "h264encoder.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QLoggingCategory>
#include <QPainter>
#include <QPainterPath>
#include <QSemaphore>
#include <QSvgRenderer>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
}

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

namespace {

QString Words(const char *text)
{
	return QCoreApplication::translate("ClipRender", text);
}

/** The rows of a picture, shared among the processor's cores. */
void Rows(int count, const std::function<void(int, int)> &work)
{
	static QThreadPool pool;
	const int parts = std::clamp(QThread::idealThreadCount(), 1, 8);
	if(parts == 1 || count < 64)
	{
		work(0, count);
		return;
	}
	QSemaphore done;
	for(int i = 1; i < parts; i++)
	{
		const int from = count * i / parts, to = count * (i + 1) / parts;
		pool.start([&work, &done, from, to]() {
			work(from, to);
			done.release();
		});
	}
	work(0, count / parts);
	done.acquire(parts - 1);
}

/**
 * HDR10 to what a video anywhere shows: PQ to light, the bright parts rolled off, BT.2020 to BT.709. Tables,
 * as every picture of the clip goes through it.
 */
struct Hdr
{
	float light[1024]; // of a PQ code value, 1 for the white of paper (203 nits)
	uint8_t out[4096]; // sRGB-like code value of a light from 0 to 1

	Hdr()
	{
		const double m1 = 2610.0 / 16384, m2 = 2523.0 / 4096 * 128, c1 = 3424.0 / 4096, c2 = 2413.0 / 4096 * 32, c3 = 2392.0 / 4096 * 32;
		for(int i = 0; i < 1024; i++)
		{
			const double e = std::pow(i / 1023.0, 1 / m2);
			light[i] = static_cast<float>(std::pow(std::max(e - c1, 0.0) / (c2 - c3 * e), 1 / m1) * 10000 / 203);
		}
		for(int i = 0; i < 4096; i++)
			out[i] = static_cast<uint8_t>(std::lround(std::pow(i / 4095.0, 1 / 2.2) * 255));
	}
	static const Hdr &Get()
	{
		static const Hdr tables;
		return tables;
	}
	QRgb Map(int r, int g, int b) const
	{
		const float lr = light[r], lg = light[g], lb = light[b];
		float red = 1.6605f * lr - 0.5876f * lg - 0.0728f * lb;
		float green = -0.1246f * lr + 1.1329f * lg - 0.0083f * lb;
		float blue = -0.0182f * lr - 0.1006f * lg + 1.1187f * lb;
		// Up to 60 % as it is, what is brighter ever less so, up to 1000 nits (its peak is kept in colour)
		const float peak = std::max({ red, green, blue, 1e-6f });
		if(peak > 0.6f)
		{
			const float over = peak - 0.6f;
			const float to = 0.6f + 0.4f * over / (over + 0.4f);
			red *= to / peak;
			green *= to / peak;
			blue *= to / peak;
		}
		const auto code = [this](float v) { return out[static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 4095)]; };
		return qRgb(code(red), code(green), code(blue));
	}
};

/** How far each pixel of a side reaches into the source: the first sample and how many are averaged. */
struct Reach
{
	std::vector<int> at;
	int count = 1;

	Reach(double from, double length, int pixels, int limit)
	{
		const double step = length / pixels;
		count = std::clamp(static_cast<int>(std::lround(step)), 1, 4);
		at.resize(static_cast<size_t>(pixels));
		for(int i = 0; i < pixels; i++)
		{
			const int first = static_cast<int>(std::floor(from + (i + 0.5) * step - (count - 1) / 2.0));
			at[static_cast<size_t>(i)] = std::clamp(first, 0, std::max(0, limit - count));
		}
	}
};

/** Between two samples where a picture is made larger: where, and how much of the second in 256. */
struct Between
{
	std::vector<int> at;
	std::vector<int> part;

	Between(double from, double length, int pixels, int limit)
	{
		const double step = length / pixels;
		at.resize(static_cast<size_t>(pixels));
		part.resize(static_cast<size_t>(pixels));
		for(int i = 0; i < pixels; i++)
		{
			const double v = std::clamp(from + (i + 0.5) * step - 0.5, 0.0, static_cast<double>(limit - 1));
			const int a = std::min(static_cast<int>(v), std::max(0, limit - 2));
			at[static_cast<size_t>(i)] = a;
			part[static_cast<size_t>(i)] = std::clamp(static_cast<int>((v - a) * 256), 0, 256);
		}
	}
};

} // namespace

QImage ClipFrameImage(const AVFrame *frame, const coplay::ClipRect &part, const QSize &size)
{
	const AVPixelFormat format = static_cast<AVPixelFormat>(frame->format);
	const bool semi = format == AV_PIX_FMT_NV12 || format == AV_PIX_FMT_P010LE;
	const bool planar = format == AV_PIX_FMT_YUV420P || format == AV_PIX_FMT_YUVJ420P || format == AV_PIX_FMT_YUV420P10LE;
	if((!semi && !planar) || frame->width < 16 || frame->height < 16 || size.isEmpty())
		return QImage();
	const bool wide = format == AV_PIX_FMT_P010LE || format == AV_PIX_FMT_YUV420P10LE;
	// Ten bits: at the top of 16 in P010, at the bottom in YUV420P10
	const int down = format == AV_PIX_FMT_P010LE ? 6 : 0;
	const bool hdr = wide && (frame->color_trc == AVCOL_TRC_SMPTE2084 || frame->colorspace == AVCOL_SPC_BT2020_NCL);
	const bool full = frame->color_range == AVCOL_RANGE_JPEG || format == AV_PIX_FMT_YUVJ420P;
	const bool bt601 = frame->colorspace == AVCOL_SPC_BT470BG || frame->colorspace == AVCOL_SPC_SMPTE170M;
	const double kr = hdr ? 0.2627 : bt601 ? 0.299 : 0.2126, kb = hdr ? 0.0593 : bt601 ? 0.114 : 0.0722, kg = 1 - kr - kb;
	// To 0 .. 1023 (HDR) or 0 .. 255, times 4096
	const int top = hdr ? 1023 : 255;
	const double depth = wide ? 4.0 : 1.0;
	const double y_scale = full ? top / (wide ? 1023.0 : 255.0) : top / (219.0 * depth);
	const double c_scale = full ? top / (wide ? 1023.0 : 255.0) : top / (224.0 * depth);
	const int y_low = full ? 0 : static_cast<int>(16 * depth), c_mid = static_cast<int>(128 * depth);
	const int ky = static_cast<int>(std::lround(y_scale * 4096));
	const int krv = static_cast<int>(std::lround(2 * (1 - kr) * c_scale * 4096)), kbu = static_cast<int>(std::lround(2 * (1 - kb) * c_scale * 4096));
	const int kgv = static_cast<int>(std::lround(2 * (1 - kr) * kr / kg * c_scale * 4096)), kgu = static_cast<int>(std::lround(2 * (1 - kb) * kb / kg * c_scale * 4096));

	QImage image(size, QImage::Format_RGB32);
	if(image.isNull())
		return image;
	const double left = part.x * frame->width, upper = part.y * frame->height;
	const double across = std::max(1.0, static_cast<double>(part.w) * frame->width), along = std::max(1.0, static_cast<double>(part.h) * frame->height);
	const int cw = (frame->width + 1) / 2, ch = (frame->height + 1) / 2;
	const bool smaller = across >= size.width() * 1.5;
	// Smaller: the average of what a pixel covers; larger or alike: between its neighbours
	const Reach rx(left, across, size.width(), frame->width), ry(upper, along, size.height(), frame->height);
	const Between bx(left, across, size.width(), frame->width), by(upper, along, size.height(), frame->height);
	const Between cx(left / 2, across / 2, size.width(), cw), cy(upper / 2, along / 2, size.height(), ch);
	const Hdr *map = hdr ? &Hdr::Get() : nullptr;
	const auto at = [wide, down](const uint8_t *row, int x) -> int {
		return wide ? reinterpret_cast<const uint16_t *>(row)[x] >> down : row[x];
	};
	uchar *bits = image.bits();
	const qsizetype stride = image.bytesPerLine();
	Rows(size.height(), [&](int from, int to) {
		for(int y = from; y < to; y++)
		{
			QRgb *out = reinterpret_cast<QRgb *>(bits + stride * y);
			const size_t row = static_cast<size_t>(y);
			const uint8_t *luma[4];
			const int lines = smaller ? ry.count : 2;
			for(int i = 0; i < lines; i++)
				luma[i] = frame->data[0] + static_cast<ptrdiff_t>(frame->linesize[0]) * std::min((smaller ? ry.at[row] : by.at[row]) + i, frame->height - 1);
			const int wy = by.part[row], wcy = cy.part[row];
			const int c0 = cy.at[row], c1 = std::min(c0 + 1, ch - 1);
			const uint8_t *u0 = frame->data[1] + static_cast<ptrdiff_t>(frame->linesize[1]) * c0, *u1 = frame->data[1] + static_cast<ptrdiff_t>(frame->linesize[1]) * c1;
			const uint8_t *v0 = semi ? u0 : frame->data[2] + static_cast<ptrdiff_t>(frame->linesize[2]) * c0;
			const uint8_t *v1 = semi ? u1 : frame->data[2] + static_cast<ptrdiff_t>(frame->linesize[2]) * c1;
			for(int x = 0; x < size.width(); x++)
			{
				const size_t column = static_cast<size_t>(x);
				int luminance;
				if(smaller)
				{
					int sum = 0;
					for(int i = 0; i < lines; i++)
					{
						for(int j = 0; j < rx.count; j++)
							sum += at(luma[i], rx.at[column] + j);
					}
					luminance = sum / (lines * rx.count);
				}
				else
				{
					const int x0 = bx.at[column], x1 = std::min(x0 + 1, frame->width - 1), w = bx.part[column];
					const int a = at(luma[0], x0) * (256 - w) + at(luma[0], x1) * w;
					const int b = at(luma[1], x0) * (256 - w) + at(luma[1], x1) * w;
					luminance = (a * (256 - wy) + b * wy + 32768) >> 16;
				}
				const int cx0 = cx.at[column], cx1 = std::min(cx0 + 1, cw - 1), wcx = cx.part[column];
				const auto chroma = [&](const uint8_t *r0, const uint8_t *r1, int step, int offset) {
					const int a = at(r0, cx0 * step + offset) * (256 - wcx) + at(r0, cx1 * step + offset) * wcx;
					const int b = at(r1, cx0 * step + offset) * (256 - wcx) + at(r1, cx1 * step + offset) * wcx;
					return ((a * (256 - wcy) + b * wcy + 32768) >> 16) - c_mid;
				};
				const int u = chroma(u0, u1, semi ? 2 : 1, 0), v = chroma(v0, v1, semi ? 2 : 1, semi ? 1 : 0);
				const int l = (luminance - y_low) * ky + 2048;
				const int r = std::clamp((l + v * krv) >> 12, 0, top);
				const int g = std::clamp((l - u * kgu - v * kgv) >> 12, 0, top);
				const int b = std::clamp((l + u * kbu) >> 12, 0, top);
				out[x] = map ? map->Map(r, g, b) : qRgb(r, g, b);
			}
		}
	});
	return image;
}

ClipRender::ClipRender() = default;

ClipRender::~ClipRender()
{
	CloseDecoder();
}

void ClipRender::CloseDecoder()
{
	for(AVFrame *f : ready)
		av_frame_free(&f);
	ready.clear();
	av_frame_free(&shown);
	avcodec_free_context(&decoder);
	av_buffer_unref(&device);
	hw_format = -1;
	next = 0;
	ended = false;
}

bool ClipRender::OpenDecoder(coplay::VideoCodec codec)
{
	CloseDecoder();
	const AVCodecID id = coplay::IsAv1(codec) ? AV_CODEC_ID_AV1 : codec == coplay::VideoCodec::H264 ? AV_CODEC_ID_H264 : AV_CODEC_ID_HEVC;
	const AVCodec *c = avcodec_find_decoder(id);
	if(!c)
		return false;
	decoder = avcodec_alloc_context3(c);
	if(!decoder)
		return false;
	decoder->thread_count = std::clamp(QThread::idealThreadCount(), 1, 8);
	decoder->pkt_timebase = AVRational{ 1, 1000 };
	if(id == AV_CODEC_ID_AV1 && std::strcmp(c->name, "av1") == 0)
	{
		// FFmpeg's own AV1 decoder has nothing but the graphics card's
		for(int i = 0;; i++)
		{
			const AVCodecHWConfig *config = avcodec_get_hw_config(c, i);
			if(!config)
				break;
			if(!(config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) || av_hwdevice_ctx_create(&device, config->device_type, nullptr, nullptr, 0) < 0)
				continue;
			hw_format = config->pix_fmt;
			decoder->hw_device_ctx = av_buffer_ref(device);
			decoder->opaque = this;
			decoder->get_format = [](AVCodecContext *context, const AVPixelFormat *formats) {
				const int wanted = static_cast<ClipRender *>(context->opaque)->hw_format;
				for(const AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; f++)
				{
					if(*f == wanted)
						return *f;
				}
				return formats[0];
			};
			decoder->thread_count = 1;
			break;
		}
	}
	if(avcodec_open2(decoder, c, nullptr) < 0)
	{
		CloseDecoder();
		return false;
	}
	return true;
}

void ClipRender::Receive()
{
	for(;;)
	{
		AVFrame *f = av_frame_alloc();
		if(!f || avcodec_receive_frame(decoder, f) < 0)
		{
			av_frame_free(&f);
			return;
		}
		if(f->hw_frames_ctx)
		{
			AVFrame *here = av_frame_alloc();
			if(here && av_hwframe_transfer_data(here, f, 0) >= 0)
			{
				av_frame_copy_props(here, f);
				std::swap(f, here);
			}
			av_frame_free(&here);
		}
		ready.push_back(f);
	}
}

const AVFrame *ClipRender::FrameAt(int index)
{
	if(index < 0 || pictures.empty())
		return nullptr;
	index = std::min(index, static_cast<int>(pictures.size()) - 1);
	const auto codec_of = [this](int i) { return static_cast<coplay::VideoCodec>(pictures[static_cast<size_t>(i)].piece->track); };
	int key = index;
	while(key > 0 && !(pictures[static_cast<size_t>(key)].piece->flags & coplay::kClipKey))
		key--;
	// Back, or so far on that a key frame in between is the shorter way: from that one
	const bool back = shown && shown->pts > index;
	if(!decoder || back || (!shown && next > index) || key > next + 1)
	{
		if(!decoder)
		{
			if(!OpenDecoder(codec_of(key)))
				return nullptr;
		}
		else
		{
			avcodec_flush_buffers(decoder);
			for(AVFrame *f : ready)
				av_frame_free(&f);
			ready.clear();
			av_frame_free(&shown);
			ended = false;
		}
		next = key;
	}
	AVPacket *packet = av_packet_alloc();
	for(;;)
	{
		while(!ready.empty() && ready.front()->pts <= index)
		{
			av_frame_free(&shown);
			shown = ready.front();
			ready.pop_front();
		}
		// The one wanted is here, or a later one is: the one before it stays
		if((shown && shown->pts >= index) || !ready.empty() || ended)
			break;
		if(next >= static_cast<int>(pictures.size()))
		{
			avcodec_send_packet(decoder, nullptr);
			ended = true;
			Receive();
			continue;
		}
		const Picture &p = pictures[static_cast<size_t>(next)];
		const bool whole = (p.piece->flags & coplay::kClipKey) != 0;
		// The parameter sets in front of a whole picture
		const std::vector<uint8_t> *head = whole && p.config ? p.config->data.get() : nullptr;
		const size_t size = p.piece->data->size() + (head ? head->size() : 0);
		if(av_new_packet(packet, static_cast<int>(size)) < 0)
			break;
		if(head)
			std::memcpy(packet->data, head->data(), head->size());
		std::memcpy(packet->data + (head ? head->size() : 0), p.piece->data->data(), p.piece->data->size());
		packet->pts = packet->dts = next;
		if(whole)
			packet->flags |= AV_PKT_FLAG_KEY;
		int err = avcodec_send_packet(decoder, packet);
		if(err == AVERROR(EAGAIN))
		{
			Receive();
			err = avcodec_send_packet(decoder, packet);
		}
		av_packet_unref(packet);
		next++;
		Receive();
	}
	av_packet_free(&packet);
	return shown;
}

bool ClipRender::Open(std::shared_ptr<const coplay::Clip> of, QString *error)
{
	CloseDecoder();
	pictures.clear();
	cams.clear();
	faces.clear();
	talk.clear();
	cam_cache.clear();
	everybody.clear();
	clip = std::move(of);
	game_size = QSize();
	const coplay::ClipPiece *config = nullptr;
	int in_clip = 0;
	for(const coplay::ClipPiece &p : clip->pieces)
	{
		const bool has = p.data && !p.data->empty();
		switch(p.kind)
		{
			case coplay::ClipPieceKind::Config:
				config = has ? &p : nullptr;
				break;
			case coplay::ClipPieceKind::Video:
				if(!has || (pictures.empty() && !(p.flags & coplay::kClipKey)))
					break;
				pictures.push_back({ config, &p });
				if(p.ms >= clip->start_ms && p.ms <= clip->end_ms)
					in_clip++;
				break;
			case coplay::ClipPieceKind::Cam:
				cams[p.track].push_back({ static_cast<uint32_t>(p.ms), has ? &p : nullptr });
				break;
			case coplay::ClipPieceKind::Talk:
				if(has && p.data->size() >= 4)
					talk.emplace_back(static_cast<uint32_t>(p.ms), static_cast<uint32_t>((*p.data)[0]) << 24 | (*p.data)[1] << 16 | (*p.data)[2] << 8 | (*p.data)[3]);
				break;
			case coplay::ClipPieceKind::Face:
				if(has)
					faces[p.track] = QImage::fromData(p.data->data(), static_cast<int>(p.data->size()));
				break;
			default:
				break;
		}
	}
	people.clear();
	for(const coplay::ClipPerson &p : clip->People())
	{
		if(p.left_out)
			continue;
		people.push_back(p);
		everybody.push_back(p.slot);
	}
	cam_slots = clip->Cams();
	fps = clip->Length() && in_clip * 1000.0 / clip->Length() > 45 ? 60 : 30;
	const AVFrame *first = FrameAt(0);
	if(!first || first->width < 16)
	{
		if(error)
			*error = pictures.empty() ? Words("There is no picture in this clip.") : Words("This computer cannot decode the picture of this clip.");
		return false;
	}
	game_size = QSize(first->width, first->height);
	if(icon.isNull())
	{
		icon = QImage(128, 128, QImage::Format_ARGB32_Premultiplied);
		icon.fill(Qt::transparent);
		QPainter p(&icon);
		QSvgRenderer svg(QStringLiteral(":/icons/ui/app-icon.svg"));
		svg.render(&p);
	}
	return true;
}

coplay::ClipScene ClipRender::Scene(const ClipLook &look) const
{
	return coplay::LayOutClip(look.choice, static_cast<uint32_t>(game_size.width()), static_cast<uint32_t>(game_size.height()), cam_slots, everybody);
}

QImage ClipRender::TilePicture(uint8_t slot, uint32_t ms)
{
	const auto it = cams.constFind(slot);
	if(it == cams.constEnd())
		return QImage();
	const auto after = std::upper_bound(it->begin(), it->end(), ms, [](uint32_t v, const Shown &s) { return v < s.ms; });
	if(after == it->begin())
		return QImage();
	const coplay::ClipPiece *piece = std::prev(after)->piece;
	if(!piece)
		return QImage();
	CamCache &cache = cam_cache[slot];
	if(cache.piece != piece)
	{
		cache.piece = piece;
		cache.image = QImage::fromData(piece->data->data(), static_cast<int>(piece->data->size()), "JPEG");
	}
	return cache.image;
}

QImage ClipRender::Draw(uint32_t ms, const ClipLook &look, const QSize &size)
{
	const coplay::ClipScene scene = Scene(look);
	QImage out(size, QImage::Format_RGB32);
	out.fill(QColor(8, 6, 26));
	const double scale = static_cast<double>(size.width()) / scene.width;
	const auto at = [scale](const coplay::ClipRect &r) {
		const int x0 = static_cast<int>(std::lround(r.x * scale)), y0 = static_cast<int>(std::lround(r.y * scale));
		return QRect(x0, y0, static_cast<int>(std::lround((r.x + r.w) * scale)) - x0, static_cast<int>(std::lround((r.y + r.h) * scale)) - y0);
	};

	// The last picture at or before this moment
	const auto after = std::upper_bound(pictures.begin(), pictures.end(), ms, [](uint32_t v, const Picture &p) { return v < p.piece->ms; });
	const AVFrame *frame = FrameAt(std::max(0, static_cast<int>(after - pictures.begin()) - 1));

	QPainter p(&out);
	p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
	if(frame)
	{
		if(scene.backdrop)
		{
			// The game once more behind everything: made small and large again it is soft, then darker
			coplay::ClipRect part;
			const double shape = static_cast<double>(scene.width) / scene.height * frame->height / frame->width;
			part.w = static_cast<float>(std::min(1.0, shape));
			part.h = static_cast<float>(std::min(1.0, 1 / shape));
			part.x = (1 - part.w) / 2;
			part.y = (1 - part.h) / 2;
			const QImage tiny = ClipFrameImage(frame, part, QSize(36, 36 * static_cast<int>(scene.height) / static_cast<int>(scene.width)));
			const QImage soft = tiny.scaled(tiny.size() * 4, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			p.drawImage(out.rect(), soft);
			p.fillRect(out.rect(), QColor(8, 6, 26, 130));
		}
		const QRect box = at(scene.game);
		if(scene.backdrop)
		{
			// A soft edge of shadow above and below it
			const int edge = std::max(2, static_cast<int>(std::lround(26 * scale)));
			for(int i = 0; i < edge; i++)
			{
				const QColor dark(0, 0, 0, 90 * (edge - i) * (edge - i) / (edge * edge));
				p.fillRect(QRect(box.left(), box.top() - 1 - i, box.width(), 1), dark);
				p.fillRect(QRect(box.left(), box.bottom() + 1 + i, box.width(), 1), dark);
			}
		}
		p.drawImage(box.topLeft(), ClipFrameImage(frame, scene.game_part, box.size()));
	}

	const auto who = [this](uint8_t slot) -> const coplay::ClipPerson * {
		for(const coplay::ClipPerson &person : people)
		{
			if(person.slot == slot)
				return &person;
		}
		return nullptr;
	};
	uint32_t talking = 0;
	for(const auto &t : talk)
	{
		if(t.first <= ms)
			talking = t.second;
	}
	const auto bold = [](double pixels) {
		QFont font = QGuiApplication::font();
		font.setPixelSize(std::max(1, static_cast<int>(std::lround(pixels))));
		font.setWeight(QFont::ExtraBold);
		return font;
	};
	const QColor speaking(52, 211, 153), plate(8, 6, 22, 184);

	for(const coplay::ClipTile &tile : scene.tiles)
	{
		const QRect box = at(tile.at);
		const double radius = tile.radius * scale;
		QPainterPath shape;
		shape.addRoundedRect(box, radius, radius);
		const coplay::ClipPerson *person = who(tile.slot);
		const bool talks = tile.slot < 32 && (talking >> tile.slot & 1);
		p.save();
		p.setClipPath(shape);
		const QImage cam = look.choice.cams ? TilePicture(tile.slot, ms) : QImage();
		if(!cam.isNull())
		{
			// The whole tile full, the middle of the webcam's picture
			const double want = static_cast<double>(box.width()) / box.height(), have = static_cast<double>(cam.width()) / cam.height();
			QRectF from(0, 0, cam.width(), cam.height());
			if(want < have)
				from = QRectF((cam.width() - cam.height() * want) / 2, 0, cam.height() * want, cam.height());
			else
				from = QRectF(0, (cam.height() - cam.width() / want) / 2, cam.width(), cam.width() / want);
			p.drawImage(box, cam, from);
		}
		else
		{
			// No webcam at this moment: the player's own picture, or the name's first letter
			QLinearGradient ground(box.topLeft(), box.bottomRight());
			ground.setColorAt(0, QColor(43, 33, 92));
			ground.setColorAt(1, QColor(24, 18, 52));
			p.fillRect(box, ground);
			const int side = static_cast<int>(std::min(box.width(), box.height()) * 0.46);
			const QRect circle(box.center().x() - side / 2, box.center().y() - side / 2, side, side);
			const QImage face = faces.value(tile.slot);
			QPainterPath round;
			round.addEllipse(circle);
			p.setClipPath(round, Qt::IntersectClip);
			if(!face.isNull())
				p.drawImage(circle, face);
			else
			{
				p.fillRect(circle, QColor(122, 60, 245));
				p.setPen(Qt::white);
				p.setFont(bold(side * 0.46));
				p.drawText(circle, Qt::AlignCenter, person && !person->name.empty() ? QString::fromStdString(person->name).left(1).toUpper() : QStringLiteral("?"));
			}
		}
		p.restore();
		if(talks)
		{
			const double line = std::max(2.0, tile.at.w * scale * 0.012);
			p.setPen(QPen(speaking, line));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(QRectF(box).adjusted(line / 2, line / 2, -line / 2, -line / 2), radius, radius);
		}
		if(tile.text > 0 && person && !person->name.empty())
		{
			const QFont font = bold(tile.text * scale);
			const QFontMetricsF metrics(font);
			const double in = tile.text * scale * 0.5, gap = tile.text * scale * 0.55;
			const QString name = metrics.elidedText(QString::fromStdString(person->name), Qt::ElideRight, box.width() - 2 * gap - 2 * in);
			const QRectF under(box.left() + gap, box.bottom() + 1 - gap - metrics.height() - in * 0.5, metrics.horizontalAdvance(name) + 2 * in, metrics.height() + in * 0.5);
			p.setPen(Qt::NoPen);
			p.setBrush(plate);
			p.drawRoundedRect(under, tile.text * scale * 0.45, tile.text * scale * 0.45);
			p.setPen(talks ? QColor(127, 240, 195) : QColor(Qt::white));
			p.setFont(font);
			p.drawText(under, Qt::AlignCenter, name);
		}
	}

	if(scene.names.h > 0)
	{
		// Who played, in a row: their small pictures and names
		double x = scene.names.x * scale;
		const double y = scene.names.y * scale, h = scene.names.h * scale, end = (scene.names.x + scene.names.w) * scale;
		const QFont font = bold(h * 0.42);
		const QFontMetricsF metrics(font);
		for(const coplay::ClipPerson &person : people)
		{
			const QString name = QString::fromStdString(person.name);
			const double w = h + metrics.horizontalAdvance(name) + h * 0.42;
			if(name.isEmpty())
				continue;
			if(x + w > end)
				break;
			const bool talks = person.slot < 32 && (talking >> person.slot & 1);
			p.setPen(Qt::NoPen);
			p.setBrush(plate);
			p.drawRoundedRect(QRectF(x, y, w, h), h / 2, h / 2);
			const QRectF circle(x + h * 0.1, y + h * 0.1, h * 0.8, h * 0.8);
			const QImage face = faces.value(person.slot);
			p.save();
			QPainterPath round;
			round.addEllipse(circle);
			p.setClipPath(round);
			if(!face.isNull())
				p.drawImage(circle, face);
			else
				p.fillRect(circle, QColor(122, 60, 245));
			p.restore();
			if(talks)
			{
				p.setPen(QPen(speaking, std::max(1.5, h * 0.05)));
				p.setBrush(Qt::NoBrush);
				p.drawEllipse(circle);
			}
			p.setPen(talks ? QColor(127, 240, 195) : QColor(Qt::white));
			p.setFont(font);
			p.drawText(QRectF(x + h * 0.98, y, w - h, h), Qt::AlignVCenter | Qt::AlignLeft, name);
			x += w + h * 0.22;
		}
	}

	if(look.mark && scene.mark.h > 0)
	{
		const double h = scene.mark.h * scale, x = scene.mark.x * scale, y = scene.mark.y * scale;
		p.drawImage(QRectF(x, y, h, h), icon);
		const QFont font = bold(h * 0.58);
		const QString words = QStringLiteral("controltogether.com");
		const QRectF line(x + h * 1.28, y, size.width() - x - h * 1.28, h);
		p.setFont(font);
		p.setPen(QColor(0, 0, 0, 130));
		p.drawText(line.translated(0, std::max(1.0, h * 0.035)), Qt::AlignVCenter | Qt::AlignLeft, words);
		p.setPen(QColor(255, 255, 255, 240));
		p.drawText(line, Qt::AlignVCenter | Qt::AlignLeft, words);
	}
	return out;
}

// ------------------------------------------------------------------ the video

/** A drawn picture into the encoder's: BT.709, limited range. */
static void FillEncoderFrame(const QImage &image, AVFrame *frame, bool planar)
{
	const int w = frame->width, h = frame->height;
	Rows(h / 2, [&](int from, int to) {
		for(int row = from; row < to; row++)
		{
			const QRgb *a = reinterpret_cast<const QRgb *>(image.constScanLine(row * 2));
			const QRgb *b = reinterpret_cast<const QRgb *>(image.constScanLine(row * 2 + 1));
			uint8_t *ya = frame->data[0] + static_cast<ptrdiff_t>(frame->linesize[0]) * row * 2;
			uint8_t *yb = ya + frame->linesize[0];
			uint8_t *u = frame->data[1] + static_cast<ptrdiff_t>(frame->linesize[1]) * row;
			uint8_t *v = planar ? frame->data[2] + static_cast<ptrdiff_t>(frame->linesize[2]) * row : u + 1;
			const auto luma = [](QRgb c) { return static_cast<uint8_t>(16 + ((11966 * qRed(c) + 40254 * qGreen(c) + 4064 * qBlue(c) + 32768) >> 16)); };
			for(int x = 0; x < w; x += 2)
			{
				ya[x] = luma(a[x]);
				ya[x + 1] = luma(a[x + 1]);
				yb[x] = luma(b[x]);
				yb[x + 1] = luma(b[x + 1]);
				const int r = qRed(a[x]) + qRed(a[x + 1]) + qRed(b[x]) + qRed(b[x + 1]);
				const int g = qGreen(a[x]) + qGreen(a[x + 1]) + qGreen(b[x]) + qGreen(b[x + 1]);
				const int bl = qBlue(a[x]) + qBlue(a[x + 1]) + qBlue(b[x]) + qBlue(b[x + 1]);
				const int at = planar ? x / 2 : x;
				u[at] = static_cast<uint8_t>(std::clamp(128 + ((-6596 * r - 22189 * g + 28784 * bl + 131072) >> 18), 16, 240));
				v[at] = static_cast<uint8_t>(std::clamp(128 + ((28784 * r - 26145 * g - 2639 * bl + 131072) >> 18), 16, 240));
			}
		}
	});
}

/** What an encoder gives, in Annex B: some (VideoToolbox) put lengths in front of the NAL units instead. */
static std::vector<uint8_t> AnnexB(const uint8_t *data, size_t size, int length_size)
{
	if(!length_size)
		return std::vector<uint8_t>(data, data + size);
	std::vector<uint8_t> out;
	out.reserve(size + 16);
	for(size_t at = 0; at + static_cast<size_t>(length_size) <= size;)
	{
		size_t n = 0;
		for(int i = 0; i < length_size; i++)
			n = n << 8 | data[at + static_cast<size_t>(i)];
		at += static_cast<size_t>(length_size);
		if(n > size - at)
			break;
		out.insert(out.end(), { 0, 0, 0, 1 });
		out.insert(out.end(), data + at, data + at + n);
		at += n;
	}
	return out;
}

std::vector<uint8_t> MakeClipVideo(std::shared_ptr<const coplay::Clip> clip, const ClipVideo &video,
	const std::function<void(double)> &progress, const std::atomic<bool> &stop, QString *error)
{
	const auto fail = [error](const QString &why) {
		if(error)
			*error = why;
		return std::vector<uint8_t>();
	};
	ClipRender render;
	QString why;
	if(!render.Open(clip, &why))
		return fail(why);
	const uint32_t from = std::max(video.from_ms, clip->start_ms), to = std::min(video.to_ms, clip->end_ms);
	if(to < from + 200)
		return fail(Words("There is nothing left of this clip."));
	const coplay::ClipScene scene = render.Scene(video.look);
	const QSize size(static_cast<int>(scene.width), static_cast<int>(scene.height));
	const int fps = render.Fps();

	H264Encoder encoder;
	std::string tried;
	if(!encoder.Open(size.width(), size.height(), fps, fps > 30 ? 16000 : 10000, fps * 2, video.encoder, &tried))
	{
		qCWarning(chiakiGui).noquote() << "Clips: no H.264 encoder would open:" << QString::fromStdString(tried);
		return fail(Words("This computer has no H.264 encoder the app can use."));
	}
	coplay::Mp4Writer file;
	int length_size = 0;
	{
		// The parameter sets: in the form of an MP4 (VideoToolbox) or with start codes
		const uint8_t *extra = encoder.context->extradata;
		const size_t extra_size = static_cast<size_t>(std::max(0, encoder.context->extradata_size));
		std::vector<uint8_t> sps, pps;
		if(extra_size > 8 && extra[0] == 1)
		{
			length_size = (extra[4] & 3) + 1;
			size_t at = 6;
			const auto take = [&](std::vector<uint8_t> &into) {
				if(at + 2 > extra_size)
					return;
				const size_t n = static_cast<size_t>(extra[at] << 8 | extra[at + 1]);
				at += 2;
				if(at + n <= extra_size)
					into.assign(extra + at, extra + at + n);
				at += n;
			};
			if(extra[5] & 31)
				take(sps);
			at++; // how many picture parameter sets: one
			take(pps);
		}
		else
		{
			for(const auto &unit : coplay::NalUnits(extra, extra_size))
			{
				const uint8_t type = extra[unit.first] & 31;
				if(type == 7 && sps.empty())
					sps.assign(extra + unit.first, extra + unit.first + unit.second);
				if(type == 8 && pps.empty())
					pps.assign(extra + unit.first, extra + unit.first + unit.second);
			}
		}
		file.SetVideo(scene.width, scene.height, sps, pps);
	}

	AVPacket *packet = av_packet_alloc();
	const auto drain = [&]() {
		while(avcodec_receive_packet(encoder.context, packet) >= 0)
		{
			const std::vector<uint8_t> picture = AnnexB(packet->data, static_cast<size_t>(packet->size), length_size);
			file.AddVideo(picture.data(), picture.size(), packet->pts * 1000000 / fps, packet->dts == AV_NOPTS_VALUE ? packet->pts * 1000000 / fps : packet->dts * 1000000 / fps,
				(packet->flags & AV_PKT_FLAG_KEY) != 0);
			av_packet_unref(packet);
		}
	};
	const int count = std::max(1, static_cast<int>(static_cast<int64_t>(to - from) * fps / 1000));
	bool broken = false;
	for(int i = 0; i < count && !stop && !broken; i++)
	{
		const QImage image = render.Draw(from + static_cast<uint32_t>(static_cast<int64_t>(i) * 1000 / fps), video.look, size);
		if(av_frame_make_writable(encoder.frame) < 0)
		{
			broken = true;
			break;
		}
		FillEncoderFrame(image, encoder.frame, encoder.planar);
		int err = encoder.Send(i);
		if(err == AVERROR(EAGAIN))
		{
			drain();
			err = encoder.Send(i);
		}
		broken = err < 0;
		drain();
		if(progress)
			progress(0.97 * (i + 1) / count);
	}
	if(!broken && !stop)
	{
		avcodec_send_frame(encoder.context, nullptr);
		drain();
	}
	av_packet_free(&packet);
	if(stop)
		return {};
	if(broken || !file.Pictures())
		return fail(Words("The video could not be encoded."));

	// The sound: AAC, its run-up skipped by the file's edit list
	const AVCodec *aac = avcodec_find_encoder_by_name("aac");
	AVCodecContext *sound = aac ? avcodec_alloc_context3(aac) : nullptr;
	if(sound)
	{
		sound->sample_fmt = AV_SAMPLE_FMT_FLTP;
		sound->sample_rate = static_cast<int>(coplay::kClipRate);
		sound->time_base = AVRational{ 1, static_cast<int>(coplay::kClipRate) };
		const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
		av_channel_layout_copy(&sound->ch_layout, &stereo);
		sound->bit_rate = 192000;
		sound->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		if(avcodec_open2(sound, aac, nullptr) < 0)
			avcodec_free_context(&sound);
	}
	if(sound && sound->extradata_size > 0)
	{
		const std::vector<int16_t> samples = coplay::MixClip(*clip, from, to, video.sound);
		file.SetAudio(coplay::kClipRate, 2, std::vector<uint8_t>(sound->extradata, sound->extradata + sound->extradata_size),
			static_cast<uint32_t>(std::max(0, sound->initial_padding)));
		AVPacket *out = av_packet_alloc();
		AVFrame *frame = av_frame_alloc();
		const auto take = [&]() {
			while(avcodec_receive_packet(sound, out) >= 0)
			{
				file.AddAudio(out->data, static_cast<size_t>(out->size));
				av_packet_unref(out);
			}
		};
		const size_t frames = samples.size() / 2;
		for(size_t at = 0; at < frames; at += 1024)
		{
			frame->format = AV_SAMPLE_FMT_FLTP;
			frame->sample_rate = sound->sample_rate;
			frame->nb_samples = 1024;
			av_channel_layout_copy(&frame->ch_layout, &sound->ch_layout);
			if(av_frame_get_buffer(frame, 0) < 0)
				break;
			for(size_t i = 0; i < 1024; i++)
			{
				for(int c = 0; c < 2; c++)
					reinterpret_cast<float *>(frame->data[c])[i] = at + i < frames ? samples[(at + i) * 2 + static_cast<size_t>(c)] / 32768.0f : 0.0f;
			}
			frame->pts = static_cast<int64_t>(at);
			avcodec_send_frame(sound, frame);
			av_frame_unref(frame);
			take();
		}
		avcodec_send_frame(sound, nullptr);
		take();
		av_frame_free(&frame);
		av_packet_free(&out);
	}
	else
		qCWarning(chiakiGui) << "Clips: no AAC encoder, the video has no sound";
	avcodec_free_context(&sound);
	std::vector<uint8_t> done = file.Finish(static_cast<int64_t>(count) * 1000000 / fps);
	if(progress)
		progress(1);
	if(done.empty())
		return fail(Words("The video could not be encoded."));
	return done;
}
