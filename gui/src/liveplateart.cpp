// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "liveplateart.h"
#include "supporterlinks.h"

#include <coplay/nameplateart.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>

#include <cstring>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

#ifndef PSRPT_SKIN_PUBKEY
#define PSRPT_SKIN_PUBKEY ""
#endif

namespace {

bool IsId(const QString &id)
{
	static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9-]{0,31}$"));
	return re.match(id).hasMatch();
}

/** The decoded pictures, for the image provider (which the QML engine may ask from another thread). */
QMutex store_mutex;
QHash<QString, QImage> store;

/** The largest picture a file may hold, a side. */
constexpr int kMaxSide = 8192;

// libwebp's own conversion (src/dsp/yuv.h), so that the app's pictures are the browsers' to the bit
int MultHi(int v, int coeff) { return (v * coeff) >> 8; }
int Clip8(int v) { return (v & ~16383) == 0 ? (v >> 6) : (v < 0 ? 0 : 255); }
int YuvToR(int y, int v) { return Clip8(MultHi(y, 19077) + MultHi(v, 26149) - 14234); }
int YuvToG(int y, int u, int v) { return Clip8(MultHi(y, 19077) - MultHi(u, 6419) - MultHi(v, 13320) + 8708); }
int YuvToB(int y, int u) { return Clip8(MultHi(y, 19077) + MultHi(u, 33050) - 17685); }

struct CodecDel { void operator()(AVCodecContext *c) const { avcodec_free_context(&c); } };
struct PacketDel { void operator()(AVPacket *p) const { av_packet_free(&p); } };
struct FrameDel { void operator()(AVFrame *f) const { av_frame_free(&f); } };

/** A sheet's numbers, checked (as web/js/platesart.js checks them). */
bool SheetFine(const QJsonObject &s, bool still)
{
	auto whole = [&s](const char *name, int most) {
		const QJsonValue v = s.value(QLatin1String(name));
		return v.isDouble() && v.toDouble() == double(v.toInt()) && v.toInt() > 0 && v.toInt() <= most;
	};
	if(!s.value(QStringLiteral("webp")).isString() || s.value(QStringLiteral("webp")).toString().isEmpty())
		return false;
	if(still)
		return whole("r", 2000);
	const double loop = s.value(QStringLiteral("loop")).toDouble();
	return whole("r", 1000) && whole("cell", 5000) && whole("cols", 64) && whole("frames", 1024) && whole("fps", 60)
		&& loop > 0 && loop <= 60;
}

} // namespace

LivePlateArt::LivePlateArt(QObject *parent, const QString &content_key)
	: QObject(parent), key(content_key.isEmpty() ? QStringLiteral(PSRPT_SKIN_PUBKEY) : content_key), net(new QNetworkAccessManager(this))
{
}

LivePlateArt::~LivePlateArt() = default;

QString LivePlateArt::Folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/plates");
}

QString LivePlateArt::FilePath(const QString &id, int version, const QString &part)
{
	return Folder() + QStringLiteral("/%1-v%2%3.psrptplate").arg(id).arg(version).arg(part == QStringLiteral("large") ? QStringLiteral(".large") : QString());
}

QJsonObject LivePlateArt::ReadFile(const QByteArray &file, const QString &content_key, QString *why)
{
	const std::vector<uint8_t> bytes(file.begin(), file.end());
	const coplay::PlateArtCheck check = coplay::CheckPlateArtFile(bytes, content_key.toStdString());
	if(check != coplay::PlateArtCheck::Valid)
	{
		*why = QString::fromUtf8(coplay::PlateArtCheckText(check));
		return {};
	}
	const std::vector<uint8_t> body = coplay::PlateArtFileBody(bytes);
	const QByteArray json = qUncompress(reinterpret_cast<const uchar *>(body.data()), int(body.size()));
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	const QString part = o.value(QStringLiteral("part")).toString();
	const bool base = part == QStringLiteral("base");
	if(o.value(QStringLiteral("format")).toInt() != 1 || !IsId(o.value(QStringLiteral("id")).toString())
		|| o.value(QStringLiteral("version")).toInt() < 1 || (!base && part != QStringLiteral("large"))
		|| !SheetFine(o.value(QStringLiteral("sheet")).toObject(), false)
		|| (base && !SheetFine(o.value(QStringLiteral("still")).toObject(), true)))
	{
		*why = QStringLiteral("this nameplate picture is damaged");
		return {};
	}
	return o;
}

QImage LivePlateArt::DecodeWebp(const QByteArray &webp)
{
	if(webp.size() < 16 || !webp.startsWith("RIFF") || webp.mid(8, 4) != "WEBP")
		return {};
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_WEBP);
	if(!codec)
		return {};
	std::unique_ptr<AVCodecContext, CodecDel> ctx(avcodec_alloc_context3(codec));
	std::unique_ptr<AVPacket, PacketDel> pkt(av_packet_alloc());
	std::unique_ptr<AVFrame, FrameDel> frame(av_frame_alloc());
	if(!ctx || !pkt || !frame || avcodec_open2(ctx.get(), codec, nullptr) < 0 || av_new_packet(pkt.get(), int(webp.size())) < 0)
		return {};
	std::memcpy(pkt->data, webp.constData(), size_t(webp.size()));
	if(avcodec_send_packet(ctx.get(), pkt.get()) < 0 || avcodec_receive_frame(ctx.get(), frame.get()) < 0)
		return {};
	const int w = frame->width;
	const int h = frame->height;
	if(w <= 0 || h <= 0 || w > kMaxSide || h > kMaxSide)
		return {};
	QImage out(w, h, QImage::Format_ARGB32);
	if(out.isNull())
		return {};
	const auto fmt = AVPixelFormat(frame->format);
	if(fmt == AV_PIX_FMT_YUVA420P || fmt == AV_PIX_FMT_YUV420P)
	{
		// Lossy WebP: Y, U and V (half the size each way) and, with it, A
		const bool alpha = fmt == AV_PIX_FMT_YUVA420P;
		for(int y = 0; y < h; y++)
		{
			const uint8_t *py = frame->data[0] + qptrdiff(y) * frame->linesize[0];
			const uint8_t *pu = frame->data[1] + qptrdiff(y / 2) * frame->linesize[1];
			const uint8_t *pv = frame->data[2] + qptrdiff(y / 2) * frame->linesize[2];
			const uint8_t *pa = alpha ? frame->data[3] + qptrdiff(y) * frame->linesize[3] : nullptr;
			QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
			for(int x = 0; x < w; x++)
			{
				const int yy = py[x];
				const int u = pu[x / 2];
				const int v = pv[x / 2];
				line[x] = qRgba(YuvToR(yy, v), YuvToG(yy, u, v), YuvToB(yy, u), pa ? pa[x] : 255);
			}
		}
	}
	else if(fmt == AV_PIX_FMT_ARGB || fmt == AV_PIX_FMT_RGBA || fmt == AV_PIX_FMT_BGRA || fmt == AV_PIX_FMT_ABGR)
	{
		// Lossless WebP: four bytes a pixel, in FFmpeg's order
		for(int y = 0; y < h; y++)
		{
			const uint8_t *p = frame->data[0] + qptrdiff(y) * frame->linesize[0];
			QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
			for(int x = 0; x < w; x++, p += 4)
			{
				if(fmt == AV_PIX_FMT_ARGB)
					line[x] = qRgba(p[1], p[2], p[3], p[0]);
				else if(fmt == AV_PIX_FMT_RGBA)
					line[x] = qRgba(p[0], p[1], p[2], p[3]);
				else if(fmt == AV_PIX_FMT_BGRA)
					line[x] = qRgba(p[2], p[1], p[0], p[3]);
				else
					line[x] = qRgba(p[3], p[2], p[1], p[0]);
			}
		}
	}
	else
	{
		return {};
	}
	return out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QImage LivePlateArt::Picture(const QString &key)
{
	QMutexLocker lock(&store_mutex);
	return store.value(key);
}

bool LivePlateArt::Take(const QJsonObject &o, const QString &id, int version)
{
	if(o.value(QStringLiteral("id")).toString() != id || o.value(QStringLiteral("version")).toInt() != version)
		return false;
	const QString part = o.value(QStringLiteral("part")).toString();
	QHash<QString, QImage> decoded;
	QHash<QString, QVariantMap> numbers;
	auto take = [&](const QString &name, const QJsonObject &s) {
		const QImage image = DecodeWebp(QByteArray::fromBase64(s.value(QStringLiteral("webp")).toString().toLatin1()));
		if(image.isNull())
			return false;
		const QString k = QStringLiteral("%1/%2/%3").arg(id).arg(version).arg(name);
		decoded.insert(k, image);
		QVariantMap m;
		for(const char *n : { "r", "cell", "cols", "frames", "fps" })
		{
			if(s.contains(QLatin1String(n)))
				m.insert(QLatin1String(n), s.value(QLatin1String(n)).toInt());
		}
		if(s.contains(QStringLiteral("loop")))
			m.insert(QStringLiteral("loop"), s.value(QStringLiteral("loop")).toDouble());
		m.insert(QStringLiteral("img"), QStringLiteral("image://plateart/") + k);
		numbers.insert(k, m);
		return true;
	};
	const bool ok = part == QStringLiteral("base")
		? take(QStringLiteral("still"), o.value(QStringLiteral("still")).toObject()) && take(QStringLiteral("small"), o.value(QStringLiteral("sheet")).toObject())
		: take(QStringLiteral("large"), o.value(QStringLiteral("sheet")).toObject());
	if(!ok)
		return false;
	{
		QMutexLocker lock(&store_mutex);
		for(auto it = decoded.constBegin(); it != decoded.constEnd(); ++it)
			store.insert(it.key(), it.value());
	}
	for(auto it = numbers.constBegin(); it != numbers.constEnd(); ++it)
		parts.insert(it.key(), it.value());
	rev++;
	emit changed();
	return true;
}

void LivePlateArt::Fetch(const QString &id, int version, const QString &part)
{
	const QString k = QStringLiteral("%1/%2/%3").arg(id).arg(version).arg(part);
	if(fetching.contains(k) || failed.contains(k))
		return;
	fetching.insert(k);
	// Kept from before: read from the data folder (a moment later, so that drawing is not held up)
	const QString path = FilePath(id, version, part);
	if(QFile::exists(path))
	{
		QTimer::singleShot(0, this, [this, k, path, id, version, part]() {
			fetching.remove(k);
			QFile f(path);
			QString why;
			const QJsonObject o = f.open(QIODevice::ReadOnly) ? ReadFile(f.read(qint64(coplay::kMaxPlateArtSize) + 1), key, &why) : QJsonObject();
			if(o.isEmpty() || o.value(QStringLiteral("part")).toString() != part || !Take(o, id, version))
			{
				qWarning("Nameplate pictures %s not taken from %s: %s", qPrintable(k), qPrintable(path), qPrintable(why));
				QFile::remove(path);
				Fetch(id, version, part);
			}
		});
		return;
	}
	QUrl url(supporter::LooksUrl());
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	q.addQueryItem(QStringLiteral("plate"), id);
	q.addQueryItem(QStringLiteral("part"), part);
	q.addQueryItem(QStringLiteral("version"), QString::number(version));
	url.setQuery(q);
	QNetworkRequest request(url);
	request.setTransferTimeout(30000);
	QNetworkReply *reply = net->get(request);
	connect(reply, &QNetworkReply::finished, this, [this, reply, k, id, version, part] {
		reply->deleteLater();
		fetching.remove(k);
		const QByteArray file = reply->read(qint64(coplay::kMaxPlateArtSize) + 1);
		QString why;
		const QJsonObject o = reply->error() == QNetworkReply::NoError ? ReadFile(file, key, &why) : QJsonObject();
		if(o.isEmpty() || o.value(QStringLiteral("part")).toString() != part || !Take(o, id, version))
		{
			qWarning("Nameplate pictures %s not fetched: %s", qPrintable(k), qPrintable(why.isEmpty() ? reply->errorString() : why));
			failed.insert(k);
			return;
		}
		// Kept for the next start; an older version of the same part goes
		QDir().mkpath(Folder());
		const QString suffix = part == QStringLiteral("large") ? QStringLiteral(".large.psrptplate") : QStringLiteral(".psrptplate");
		for(const QString &old : QDir(Folder()).entryList({ id + QStringLiteral("-v*") + suffix }, QDir::Files))
		{
			if(part == QStringLiteral("large") || !old.endsWith(QStringLiteral(".large.psrptplate")))
				QFile::remove(Folder() + QStringLiteral("/") + old);
		}
		QSaveFile f(FilePath(id, version, part));
		if(f.open(QIODevice::WriteOnly))
		{
			f.write(file);
			f.commit();
		}
	});
}

QVariantMap LivePlateArt::art(const QString &id, int version, bool large)
{
	if(!IsId(id) || version < 1)
		return {};
	const QString prefix = QStringLiteral("%1/%2/").arg(id).arg(version);
	if(!parts.contains(prefix + QStringLiteral("still")) || !parts.contains(prefix + QStringLiteral("small")))
	{
		Fetch(id, version, QStringLiteral("base"));
		return {};
	}
	QVariantMap out{ { QStringLiteral("still"), parts.value(prefix + QStringLiteral("still")) },
		{ QStringLiteral("small"), parts.value(prefix + QStringLiteral("small")) } };
	if(parts.contains(prefix + QStringLiteral("large")))
		out.insert(QStringLiteral("large"), parts.value(prefix + QStringLiteral("large")));
	else if(large)
		Fetch(id, version, QStringLiteral("large"));
	return out;
}

PlateArtImageProvider::PlateArtImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage PlateArtImageProvider::requestImage(const QString &id, QSize *size, const QSize &requested_size)
{
	Q_UNUSED(requested_size)
	QImage image = LivePlateArt::Picture(id);
	if(image.isNull())
	{
		image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
		image.fill(Qt::transparent);
	}
	if(size)
		*size = image.size();
	return image;
}
