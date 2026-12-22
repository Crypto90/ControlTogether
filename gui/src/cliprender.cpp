// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "cliprender.h"

#include "clipcanvas.h"
#include "h264encoder.h"
#include "safeimage.h"
#include "skins.h"
#include "sounddecoder.h"

#include <QCoreApplication>
#include <QFile>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPainter>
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

QImage ClipFrameImage(const AVFrame *frame, const ClipPart &part, const QSize &size)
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

// ------------------------------------------------------------------ what is drawn over the game

/** What scene.js draws with (its `art`): pictures from the clip and from ClipArt, each made once in the size needed. */
class ClipArtView : public QObject
{
	Q_OBJECT

	public:
		ClipArtView(QJSEngine *engine) : engine(engine) {}
		~ClipArtView() override { qDeleteAll(pictures); }

		Q_INVOKABLE QJSValue face(int slot) { return Once(QStringLiteral("face/%1").arg(slot), [&] { return faces.value(slot); }); }
		Q_INVOKABLE QJSValue icon()
		{
			return Once(QStringLiteral("icon"), [] { return Svg(Resource(QStringLiteral(":/icons/ui/app-icon.svg")), 128); });
		}
		Q_INVOKABLE QJSValue cam(int slot)
		{
			const auto it = cams.constFind(slot);
			if(it == cams.constEnd())
				return QJSValue::NullValue;
			const auto after = std::upper_bound(it->begin(), it->end(), now, [](uint32_t v, const coplay::ClipPiece *p) { return v < p->ms; });
			const coplay::ClipPiece *piece = after == it->begin() ? nullptr : *std::prev(after);
			if(!piece || !piece->data || piece->data->empty())
				return QJSValue::NullValue;
			Cam &cache = cam_cache[slot];
			if(cache.piece != piece)
			{
				cache.piece = piece;
				const QImage image = safeimage::Read(QByteArray::fromRawData(reinterpret_cast<const char *>(piece->data->data()),
					static_cast<qsizetype>(piece->data->size())), QSize(), coplay::kMaxCamSide);
				cache.picture.reset(image.isNull() ? nullptr : new ClipPicture(image));
			}
			return cache.picture ? Js(cache.picture.get()) : QJSValue(QJSValue::NullValue);
		}
		Q_INVOKABLE QJSValue sprite(const QJSValue &pad, const QString &name, double width)
		{
			const int w = Width(width);
			const QString id = pad.property(QStringLiteral("id")).toString(), shape = pad.property(QStringLiteral("shape")).toString();
			const double ratio = pad.property(QStringLiteral("ratio")).toNumber();
			return Once(QStringLiteral("%1/%2/%3/%4").arg(id, shape, name).arg(w),
				[&] { return skins::Render(skins::Store::Instance().Sprite(id, shape, name), QSize(w, static_cast<int>(std::lround(w * ratio)))); });
		}
		Q_INVOKABLE QJSValue padFile(const QJSValue &pad, const QString &folder, const QString &file, double width)
		{
			const double k = Width(width) / pad.property(QStringLiteral("natural")).toNumber();
			const QString key = QStringLiteral("pad/%1/%2/%3").arg(folder, file).arg(k);
			const auto known = files.constFind(key);
			if(known != files.constEnd())
				return *known;
			const QString path = QStringLiteral(":/overlay/cryptopad/static/images/%1/%2").arg(folder, file);
			QImage image;
			if(file.endsWith(QLatin1String(".svg")))
				image = Svg(Resource(path), 0, k);
			else
			{
				const QImage whole(path);
				if(!whole.isNull())
					image = whole.convertToFormat(QImage::Format_ARGB32_Premultiplied).scaled(std::max(1, static_cast<int>(std::lround(whole.width() * k))),
						std::max(1, static_cast<int>(std::lround(whole.height() * k))), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			}
			QJSValue out = QJSValue::NullValue;
			if(!image.isNull())
			{
				out = engine->newObject();
				out.setProperty(QStringLiteral("img"), Once(key, [&] { return image; }));
				out.setProperty(QStringLiteral("k"), k);
			}
			files.insert(key, out);
			return out;
		}
		Q_INVOKABLE QJSValue plate(const QString &id)
		{
			const auto known = plates.constFind(id);
			if(known != plates.constEnd())
				return *known;
			QJSValue out = QJSValue::NullValue;
			if(art && art->plate_numbers.contains(id))
			{
				out = engine->toScriptValue(art->plate_numbers.value(id));
				for(const QString &part : { QStringLiteral("still"), QStringLiteral("small") })
				{
					QJSValue of = out.property(part);
					of.setProperty(QStringLiteral("img"), Once(QStringLiteral("plate/%1/%2").arg(id, part), [&] { return art->plate_pictures.value(id + QLatin1Char('/') + part); }));
				}
			}
			plates.insert(id, out);
			return out;
		}
		Q_INVOKABLE QJSValue emote(const QString &pack, const QString &id)
		{
			return Once(QStringLiteral("emote/%1/%2").arg(pack, id), [&] {
				const QString key = pack + QLatin1Char('/') + id;
				return Svg(pack == QLatin1String("free") ? Resource(QStringLiteral(":/emotes/free/%1.svg").arg(id)) : art ? art->emotes.value(key) : QByteArray(), 384);
			});
		}
		Q_INVOKABLE QJSValue entrance(const QString &id, const QString &piece)
		{
			return Once(QStringLiteral("entrance/%1/%2").arg(id, piece), [&] {
				const QString key = id + QLatin1Char('/') + piece;
				return Svg(id == QLatin1String("hello") ? Resource(QStringLiteral(":/entrances/hello/%1.svg").arg(piece)) : art ? art->pieces.value(key) : QByteArray(), 1024);
			});
		}
		Q_INVOKABLE QString entranceFont(const QString &id) const { return art ? art->fonts.value(id) : QString(); }

		/** Everything of ClipArt is asked for anew. */
		void SetArt(std::shared_ptr<const ClipArt> to)
		{
			art = std::move(to);
			plates.clear();
			for(auto it = pictures.begin(); it != pictures.end();)
			{
				if(it.key().startsWith(QLatin1String("plate/")) || it.key().startsWith(QLatin1String("emote/")) || it.key().startsWith(QLatin1String("entrance/")))
				{
					delete it.value();
					it = pictures.erase(it);
				}
				else
					++it;
			}
		}

		static QByteArray Resource(const QString &path)
		{
			QFile file(path);
			return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
		}

		QHash<int, QImage> faces;
		QHash<int, std::vector<const coplay::ClipPiece *>> cams;
		std::shared_ptr<const ClipArt> art;
		/** The moment that is drawn, and how many pixels the scene's one is. */
		uint32_t now = 0;
		double scale = 1;

	private:
		struct Cam
		{
			const coplay::ClipPiece *piece = nullptr;
			std::shared_ptr<ClipPicture> picture;
		};

		/** A drawing whose longer side has this many pixels, or `k` times its own size. */
		static QImage Svg(const QByteArray &svg, int longest, double k = 1)
		{
			QSvgRenderer renderer(svg);
			if(svg.isEmpty() || !renderer.isValid())
				return QImage();
			QSizeF size = renderer.defaultSize();
			if(size.isEmpty())
				size = QSizeF(100, 100);
			size *= longest ? longest / std::max(size.width(), size.height()) : k;
			QImage image(std::max(1, static_cast<int>(std::lround(size.width()))), std::max(1, static_cast<int>(std::lround(size.height()))), QImage::Format_ARGB32_Premultiplied);
			image.fill(Qt::transparent);
			QPainter p(&image);
			p.setRenderHint(QPainter::Antialiasing);
			renderer.render(&p, QRectF(QPointF(0, 0), size));
			return image;
		}
		/** A few widths only, a little larger than drawn: a size that is tried out makes few pictures. */
		int Width(double of) const
		{
			for(const int w : { 72, 96, 128, 168, 220, 290, 380, 500 })
			{
				if(w >= of * scale)
					return w;
			}
			return 660;
		}
		QJSValue Js(ClipPicture *picture)
		{
			QJSEngine::setObjectOwnership(picture, QJSEngine::CppOwnership);
			return engine->newQObject(picture);
		}
		QJSValue Once(const QString &key, const std::function<QImage()> &make)
		{
			auto it = pictures.find(key);
			if(it == pictures.end())
			{
				const QImage image = make();
				it = pictures.insert(key, image.isNull() ? nullptr : new ClipPicture(image));
			}
			return *it ? Js(*it) : QJSValue(QJSValue::NullValue);
		}

		QJSEngine *engine;
		QHash<QString, ClipPicture *> pictures;
		QHash<QString, QJSValue> files;
		QHash<QString, QJSValue> plates;
		QHash<int, Cam> cam_cache;
};

/** The page's scene.js at work for one clip, in an engine of its own. */
class ClipScript
{
	public:
		ClipScript(const coplay::Clip &clip, const QSize &game, std::shared_ptr<const ClipArt> art);

		void SetArt(std::shared_ptr<const ClipArt> art);
		const QString &Info() const { return info_text; }
		/** The look's JSON as scene.js takes it. */
		QJSValue Look(const QString &json);
		QJSValue LayOut(const QString &look) { return Call(over, "layOut", { Look(look) }); }
		void Draw(QImage &on, uint32_t ms, const QString &look, double scale, uint32_t from);
		coplay::ClipSound Sound(const QString &look);

	private:
		QJSValue Call(QJSValue on, const char *what, const QJSValueList &arguments);
		QJSValue Json(const QByteArray &json) { return parse.call({ QString::fromUtf8(json) }); }
		QJSValue Module(const char *name);

		const coplay::Clip &clip;
		// In this order: what the engine has handed out goes before it does
		QJSEngine engine;
		ClipArtView view { &engine };
		ClipCanvas probe { &engine };
		std::unique_ptr<ClipContext> context;
		std::vector<std::unique_ptr<ClipCanvas>> canvases;
		QJSValue parse, over, scene, look;
		QString look_text, info_text;
		QHash<QString, std::shared_ptr<const std::vector<int16_t>>> sounds;

		friend class ClipCanvasMaker;
};

/** document.createElement("canvas") for entrancedraw.js. */
class ClipCanvasMaker : public QObject
{
	Q_OBJECT

	public:
		explicit ClipCanvasMaker(ClipScript *of) : of(of) {}
		Q_INVOKABLE ClipCanvas *make()
		{
			of->canvases.push_back(std::make_unique<ClipCanvas>(&of->engine));
			QJSEngine::setObjectOwnership(of->canvases.back().get(), QJSEngine::CppOwnership);
			return of->canvases.back().get();
		}

	private:
		ClipScript *of;
};

QJSValue ClipScript::Module(const char *name)
{
	const QJSValue m = engine.importModule(QStringLiteral(":/clip/js/") + QLatin1String(name));
	if(m.isError())
		qCWarning(chiakiGui).noquote() << "Clips:" << name << "line" << m.property(QStringLiteral("lineNumber")).toInt() << m.toString();
	return m;
}

QJSValue ClipScript::Call(QJSValue on, const char *what, const QJSValueList &arguments)
{
	const QJSValue done = on.property(QLatin1String(what)).callWithInstance(on, arguments);
	if(done.isError())
		qCWarning(chiakiGui).noquote() << "Clips:" << what << done.property(QStringLiteral("fileName")).toString() << "line"
			<< done.property(QStringLiteral("lineNumber")).toInt() << done.toString();
	return done;
}

ClipScript::ClipScript(const coplay::Clip &clip, const QSize &game, std::shared_ptr<const ClipArt> art) : clip(clip)
{
	QJSEngine::setObjectOwnership(&view, QJSEngine::CppOwnership);
	engine.globalObject().setProperty(QStringLiteral("Path2D"), engine.newQMetaObject(&ClipPath::staticMetaObject));
	parse = engine.globalObject().property(QStringLiteral("JSON")).property(QStringLiteral("parse"));
	scene = Module("clip/scene.mjs");
	ClipCanvasMaker *maker = new ClipCanvasMaker(this);
	maker->setParent(&view);
	QJSValue make = engine.evaluate(QStringLiteral("(function(maker) { return function() { return maker.make(); }; })")).call({ engine.newQObject(maker) });
	Call(Module("entrancedraw.js"), "setCanvasMaker", { make });
	SetArt(std::move(art));

	// ClipOver's `info`
	QJSValue info = engine.newObject();
	info.setProperty(QStringLiteral("gameWidth"), game.width());
	info.setProperty(QStringLiteral("gameHeight"), game.height());
	info.setProperty(QStringLiteral("startMs"), static_cast<double>(clip.start_ms));
	const auto list = [this, &info](const char *name) {
		QJSValue a = engine.newArray();
		info.setProperty(QLatin1String(name), a);
		return a;
	};
	const auto push = [](QJSValue &a, const QJSValue &v) { a.setProperty(static_cast<quint32>(a.property(QStringLiteral("length")).toUInt()), v); };
	QJSValue cams = list("cams"), people = list("people"), talk = list("talk"), emotes = list("emotes"), entrances = list("entrances");
	QJSValue presses = engine.newObject();
	info.setProperty(QStringLiteral("presses"), presses);
	for(const uint8_t slot : clip.Cams())
		push(cams, slot);
	QHash<int, QJsonObject> styles;
	QHash<int, QString> skin_of;
	QHash<int, QPair<QJSValue, quint32>> pressed;
	quint32 talks = 0;
	for(const coplay::ClipPiece &p : clip.pieces)
	{
		const bool has = p.data && !p.data->empty();
		const QByteArray bytes = has ? QByteArray::fromRawData(reinterpret_cast<const char *>(p.data->data()), static_cast<qsizetype>(p.data->size())) : QByteArray();
		const double ms = static_cast<double>(p.ms);
		switch(p.kind)
		{
			case coplay::ClipPieceKind::Cam:
				view.cams[p.track].push_back(&p);
				break;
			case coplay::ClipPieceKind::Talk:
				if(has && bytes.size() >= 4)
				{
					const uint8_t *b = p.data->data();
					talk.setProperty(talks++, ms);
					talk.setProperty(talks++, static_cast<double>(static_cast<uint32_t>(b[0]) << 24 | b[1] << 16 | b[2] << 8 | b[3]));
				}
				break;
			case coplay::ClipPieceKind::Face:
				if(has)
					view.faces[p.track] = safeimage::Read(bytes);
				break;
			case coplay::ClipPieceKind::Style:
				styles[p.track] = QJsonDocument::fromJson(bytes).object();
				break;
			case coplay::ClipPieceKind::Skin:
				// Checked again: the kept clip lay on the disk
				if(has)
					skin_of[p.track] = skins::Store::Instance().Add(QByteArray(bytes.constData(), bytes.size()));
				break;
			case coplay::ClipPieceKind::Pad:
			{
				if(bytes.size() < static_cast<qsizetype>(coplay::kClipPadSize))
					break;
				const uint8_t *b = p.data->data();
				auto it = pressed.find(p.track);
				if(it == pressed.end())
				{
					it = pressed.insert(p.track, { engine.newArray(), 0 });
					presses.setProperty(static_cast<quint32>(p.track), it->first);
				}
				it->first.setProperty(it->second++, ms);
				it->first.setProperty(it->second++, static_cast<double>(static_cast<uint32_t>(b[0]) << 24 | b[1] << 16 | b[2] << 8 | b[3]));
				it->first.setProperty(it->second++, b[4]);
				it->first.setProperty(it->second++, b[5]);
				for(int i = 6; i < 10; i++)
					it->first.setProperty(it->second++, static_cast<int8_t>(b[i]));
				break;
			}
			case coplay::ClipPieceKind::Emote:
			case coplay::ClipPieceKind::Entrance:
			{
				const bool emote = p.kind == coplay::ClipPieceKind::Emote;
				QJsonObject o = QJsonDocument::fromJson(bytes).object();
				if(o.value(emote ? QStringLiteral("pack") : QStringLiteral("entrance")).toString().isEmpty())
					break;
				o[QStringLiteral("ms")] = ms;
				o[QStringLiteral("slot")] = p.track;
				push(emote ? emotes : entrances, engine.toScriptValue(o));
				break;
			}
			default:
				break;
		}
	}
	for(const coplay::ClipPerson &person : clip.People())
	{
		if(person.left_out)
			continue;
		const QJsonObject style = styles.value(person.slot);
		const QString shape = style.value(QStringLiteral("shape")).toString(), skin = skin_of.value(person.slot);
		QVariantMap pad;
		if(!shape.isEmpty() && !skin.isEmpty())
		{
			const QVariantMap shapes = skins::Store::Instance().Describe(skin).value(QStringLiteral("shapes")).toMap();
			const QString as = shapes.value(shape).toMap().value(QStringLiteral("sprites")).toStringList().isEmpty() ? QStringLiteral("ds") : shape;
			const QVariantMap of = shapes.value(as).toMap();
			const QVariantList box = of.value(QStringLiteral("vb")).toList();
			if(box.size() == 4 && box.at(2).toDouble() > 0)
				pad = { { QStringLiteral("kind"), QStringLiteral("skin") }, { QStringLiteral("id"), skin }, { QStringLiteral("shape"), as },
					{ QStringLiteral("names"), of.value(QStringLiteral("sprites")) }, { QStringLiteral("vb"), box }, { QStringLiteral("travel"), of.value(QStringLiteral("travel")) },
					{ QStringLiteral("ratio"), box.at(3).toDouble() / box.at(2).toDouble() } };
		}
		if(!shape.isEmpty() && pad.isEmpty())
			pad = { { QStringLiteral("kind"), QStringLiteral("colour") }, { QStringLiteral("shape"), shape }, { QStringLiteral("colour"), style.value(QStringLiteral("colour")).toString() },
				{ QStringLiteral("own"), style.value(QStringLiteral("own")).toString() },
				{ QStringLiteral("natural"), shape == QLatin1String("ds4") ? 806 : shape == QLatin1String("xb") ? 750 : 807 } };
		QVariantMap who = { { QStringLiteral("slot"), person.slot }, { QStringLiteral("name"), QString::fromStdString(person.name) }, { QStringLiteral("self"), person.self },
			{ QStringLiteral("plate"), style.value(QStringLiteral("plate")).toString() } };
		QJSValue js = engine.toScriptValue(who);
		js.setProperty(QStringLiteral("pad"), pad.isEmpty() ? QJSValue(QJSValue::NullValue) : engine.toScriptValue(pad));
		push(people, js);
	}
	info_text = engine.evaluate(QStringLiteral("(function(i) { return JSON.stringify(Object.assign({}, i, { presses: {}, talk: [], "
		"people: i.people.map(function(p) { return { slot: p.slot, name: p.name, self: p.self, plate: p.plate, pad: p.pad ? { kind: p.pad.kind } : null }; }) })); })"))
		.call({ info }).toString();
	over = scene.property(QStringLiteral("ClipOver")).callAsConstructor({ info });
	if(over.isError())
		qCWarning(chiakiGui).noquote() << "Clips: scene.js" << over.toString();
}

void ClipScript::SetArt(std::shared_ptr<const ClipArt> art)
{
	if(art)
	{
		Call(Module("nameplates.js"), "addPlates", { Json(art->plates.isEmpty() ? QByteArray("[]") : art->plates) });
		for(const QByteArray &pack : art->packs)
			Call(Module("emotemotion.js"), "addPackData", { Json(pack) });
		for(const QByteArray &entrance : art->entrances)
			Call(Module("entrancemotion.js"), "addEntranceData", { Json(entrance) });
	}
	view.SetArt(std::move(art));
}

QJSValue ClipScript::Look(const QString &json)
{
	if(look.isUndefined() || json != look_text)
	{
		look_text = json;
		look = Call(scene, "wholeLook", { json });
	}
	return look;
}

void ClipScript::Draw(QImage &on, uint32_t ms, const QString &json, double scale, uint32_t from)
{
	if(!context)
	{
		context = std::make_unique<ClipContext>(&engine, nullptr);
		QJSEngine::setObjectOwnership(context.get(), QJSEngine::CppOwnership);
	}
	view.now = ms;
	view.scale = scale;
	context->Begin(&on);
	context->scale(scale, scale);
	Call(over, "draw", { engine.newQObject(context.get()), static_cast<double>(ms), Look(json), scale, engine.newQObject(&view), static_cast<double>(from) });
	context->Begin(nullptr);
}

coplay::ClipSound ClipScript::Sound(const QString &json)
{
	const QJSValue of = Look(json);
	const auto number = [&of](const char *name) { return of.property(QLatin1String(name)).toInt(); };
	coplay::ClipSound out;
	out.game = number("game");
	out.voice = of.property(QStringLiteral("voices")).toBool() ? number("voice") : 0;
	const QJSValue silent = of.property(QStringLiteral("noVoice"));
	for(quint32 i = 0; i < silent.property(QStringLiteral("length")).toUInt(); i++)
		out.silent.push_back(static_cast<uint8_t>(silent.property(i).toInt()));
	const int extra = number("extra");
	const QJSValue list = extra > 0 ? Call(over, "sounds", { of }) : QJSValue();
	for(quint32 i = 0; i < list.property(QStringLiteral("length")).toUInt(); i++)
	{
		const QJSValue e = list.property(i);
		const QString pack = e.property(QStringLiteral("pack")).toString(), id = e.property(QStringLiteral("id")).toString(), entrance = e.property(QStringLiteral("entrance")).toString();
		const QString key = entrance.isEmpty() ? pack + QLatin1Char('/') + id : entrance;
		auto it = sounds.find(key);
		if(it == sounds.end())
		{
			QByteArray mp3 = view.art ? view.art->sounds.value(key) : QByteArray();
			if(mp3.isEmpty() && pack == QLatin1String("free"))
				mp3 = ClipArtView::Resource(QStringLiteral(":/sounds/emotes/free/%1.mp3").arg(id));
			// An entrance that is not here is Pop in (scene.js draws it so too)
			if(mp3.isEmpty() && !entrance.isEmpty())
				mp3 = ClipArtView::Resource(QStringLiteral(":/sounds/entrances/hello.mp3"));
			auto pcm = std::make_shared<sound::Pcm>();
			QString error;
			if(!mp3.isEmpty() && !sound::DecodeAll(mp3, pcm.get(), &error))
				qCWarning(chiakiGui).noquote() << "Clips: the sound of" << key << "could not be decoded:" << error;
			it = sounds.insert(key, pcm);
		}
		// As loud as in the session: the page's EmoteSounds and EntranceLayer, web/js/clip/art.js
		if(!(*it)->empty())
			out.extra.push_back({ static_cast<uint32_t>(std::max(0.0, e.property(QStringLiteral("ms")).toNumber())), extra * (entrance.isEmpty() ? 55 : 80) / 100, *it });
	}
	return out;
}

// ------------------------------------------------------------------ the pictures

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

bool ClipRender::Open(std::shared_ptr<const coplay::Clip> of, QString *error, std::shared_ptr<const ClipArt> art)
{
	script.reset();
	CloseDecoder();
	pictures.clear();
	clip = std::move(of);
	game_size = QSize();
	const coplay::ClipPiece *config = nullptr;
	int in_clip = 0;
	for(const coplay::ClipPiece &p : clip->pieces)
	{
		const bool has = p.data && !p.data->empty();
		if(p.kind == coplay::ClipPieceKind::Config)
			config = has ? &p : nullptr;
		else if(p.kind == coplay::ClipPieceKind::Video && has && (!pictures.empty() || (p.flags & coplay::kClipKey)))
		{
			pictures.push_back({ config, &p });
			if(p.ms >= clip->start_ms && p.ms <= clip->end_ms)
				in_clip++;
		}
	}
	fps = clip->Length() && in_clip * 1000.0 / clip->Length() > 45 ? 60 : 30;
	const AVFrame *first = FrameAt(0);
	if(!first || first->width < 16)
	{
		if(error)
			*error = pictures.empty() ? Words("There is no picture in this clip.") : Words("This computer cannot decode the picture of this clip.");
		return false;
	}
	game_size = QSize(first->width, first->height);
	script = std::make_unique<ClipScript>(*clip, game_size, std::move(art));
	return true;
}

void ClipRender::SetArt(std::shared_ptr<const ClipArt> art)
{
	if(script)
		script->SetArt(std::move(art));
}

QVariantMap ClipRender::Scene(const QString &look)
{
	return script->LayOut(look).toVariant().toMap();
}

QString ClipRender::Info() const
{
	return script ? script->Info() : QString();
}

ClipNeeds ClipNeeds::Of(const coplay::Clip &clip, const QString &look)
{
	ClipNeeds out;
	const auto add = [](QSet<QString> &to, const QJsonValue &id, const char *free) {
		if(!id.toString().isEmpty() && id.toString() != QLatin1String(free))
			to.insert(id.toString());
	};
	for(const coplay::ClipPiece &p : clip.pieces)
	{
		if(!p.data || (p.kind != coplay::ClipPieceKind::Style && p.kind != coplay::ClipPieceKind::Emote && p.kind != coplay::ClipPieceKind::Entrance))
			continue;
		const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromRawData(reinterpret_cast<const char *>(p.data->data()), static_cast<qsizetype>(p.data->size()))).object();
		add(out.plates, o.value(QStringLiteral("plate")), "");
		add(out.packs, o.value(QStringLiteral("pack")), "free");
		add(out.entrances, o.value(QStringLiteral("entrance")), "hello");
	}
	const QJsonArray added = QJsonDocument::fromJson(look.toUtf8()).object().value(QStringLiteral("added")).toArray();
	for(const QJsonValue &e : added)
		add(out.packs, e.toObject().value(QStringLiteral("pack")), "free");
	return out;
}

coplay::ClipSound ClipRender::Sound(const QString &look)
{
	return script->Sound(look);
}

QImage ClipRender::Draw(uint32_t ms, const QString &look, const QSize &size, uint32_t from_ms)
{
	const QJSValue scene = script->LayOut(look);
	const int width = scene.property(QStringLiteral("width")).toInt(), height = scene.property(QStringLiteral("height")).toInt();
	QImage out(size, QImage::Format_RGB32);
	out.fill(QColor(8, 6, 26));
	if(width <= 0)
		return out;
	const double scale = static_cast<double>(size.width()) / width;
	const auto four = [](const QJSValue &r) {
		return ClipPart { r.property(QStringLiteral("x")).toNumber(), r.property(QStringLiteral("y")).toNumber(), r.property(QStringLiteral("w")).toNumber(), r.property(QStringLiteral("h")).toNumber() };
	};

	// The last picture at or before this moment
	const auto after = std::upper_bound(pictures.begin(), pictures.end(), ms, [](uint32_t v, const Picture &p) { return v < p.piece->ms; });
	const AVFrame *frame = FrameAt(std::max(0, static_cast<int>(after - pictures.begin()) - 1));
	if(frame)
	{
		QPainter p(&out);
		p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
		const bool backdrop = scene.property(QStringLiteral("backdrop")).toBool();
		if(backdrop)
		{
			// The game once more behind everything: made small and large again it is soft, then darker
			ClipPart part;
			const double shape = static_cast<double>(width) / height * frame->height / frame->width;
			part.w = std::min(1.0, shape);
			part.h = std::min(1.0, 1 / shape);
			part.x = (1 - part.w) / 2;
			part.y = (1 - part.h) / 2;
			const QImage tiny = ClipFrameImage(frame, part, QSize(36, 36 * height / width));
			const QImage soft = tiny.scaled(tiny.size() * 4, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			p.drawImage(out.rect(), soft);
			p.fillRect(out.rect(), QColor(8, 6, 26, 130));
		}
		const ClipPart game = four(scene.property(QStringLiteral("game")));
		const int x0 = static_cast<int>(std::lround(game.x * scale)), y0 = static_cast<int>(std::lround(game.y * scale));
		const QRect box(x0, y0, static_cast<int>(std::lround((game.x + game.w) * scale)) - x0, static_cast<int>(std::lround((game.y + game.h) * scale)) - y0);
		if(backdrop)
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
		p.drawImage(box.topLeft(), ClipFrameImage(frame, four(scene.property(QStringLiteral("part"))), box.size()));
	}
	script->Draw(out, ms, look, scale, from_ms ? from_ms : clip->start_ms);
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
	if(!render.Open(clip, &why, video.art))
		return fail(why);
	const uint32_t from = std::max(video.from_ms, clip->start_ms), to = std::min(video.to_ms, clip->end_ms);
	if(to < from + 200)
		return fail(Words("There is nothing left of this clip."));
	const QVariantMap scene = render.Scene(video.look);
	const QSize size(scene.value(QStringLiteral("width")).toInt(), scene.value(QStringLiteral("height")).toInt());
	if(size.isEmpty())
		return fail(Words("The video could not be encoded."));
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
		file.SetVideo(static_cast<uint32_t>(size.width()), static_cast<uint32_t>(size.height()), sps, pps);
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
		const QImage image = render.Draw(from + static_cast<uint32_t>(static_cast<int64_t>(i) * 1000 / fps), video.look, size, from);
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
		const std::vector<int16_t> samples = coplay::MixClip(*clip, from, to, render.Sound(video.look));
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

#include "cliprender.moc"
