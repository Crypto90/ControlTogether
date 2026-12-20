// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "clipcanvas.h"

#include <QConicalGradient>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QJSEngine>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

static constexpr double kDegrees = 180.0 / 3.14159265358979323846;

// ------------------------------------------------------------------ colours, paths, gradients

QColor ClipContext::ColourOf(const QString &text)
{
	// The same few hundred of them again and again, sixty times a second
	thread_local QHash<QString, QColor> known;
	const auto it = known.constFind(text);
	if(it != known.constEnd())
		return *it;
	const QString t = text.trimmed();
	QColor c;
	if(t.startsWith(QLatin1String("rgb")))
	{
		const qsizetype from = t.indexOf(QLatin1Char('(')), to = t.indexOf(QLatin1Char(')'));
		const QStringList parts = t.mid(from + 1, to - from - 1).split(QLatin1Char(','));
		if(from > 0 && parts.size() >= 3)
		{
			const auto part = [&parts](int i) { return std::clamp(static_cast<int>(std::lround(parts.at(i).trimmed().toDouble())), 0, 255); };
			c = QColor(part(0), part(1), part(2));
			if(parts.size() > 3)
				c.setAlphaF(static_cast<float>(std::clamp(parts.at(3).trimmed().toDouble(), 0.0, 1.0)));
		}
	}
	else
		c = QColor::fromString(t);
	if(!c.isValid())
		c = Qt::black;
	if(known.size() > 4000)
		known.clear();
	known.insert(text, c);
	return c;
}

/** An SVG arc ("A"), as pieces of a circle in its own flattened, turned space. */
static void SvgArc(QPainterPath &path, double rx, double ry, double turn, bool large, bool sweep, const QPointF &to)
{
	const QPointF from = path.currentPosition();
	rx = std::abs(rx);
	ry = std::abs(ry);
	if(rx < 1e-9 || ry < 1e-9 || from == to)
	{
		path.lineTo(to);
		return;
	}
	const double phi = turn / kDegrees, cosp = std::cos(phi), sinp = std::sin(phi);
	const double dx = (from.x() - to.x()) / 2, dy = (from.y() - to.y()) / 2;
	const double x1 = cosp * dx + sinp * dy, y1 = -sinp * dx + cosp * dy;
	const double lambda = x1 * x1 / (rx * rx) + y1 * y1 / (ry * ry);
	if(lambda > 1)
	{
		rx *= std::sqrt(lambda);
		ry *= std::sqrt(lambda);
	}
	const double under = rx * rx * y1 * y1 + ry * ry * x1 * x1;
	const double k = (large == sweep ? -1 : 1) * std::sqrt(std::max(0.0, (rx * rx * ry * ry - under) / under));
	const double cx = k * rx * y1 / ry, cy = -k * ry * x1 / rx;
	const QPointF centre(cosp * cx - sinp * cy + (from.x() + to.x()) / 2, sinp * cx + cosp * cy + (from.y() + to.y()) / 2);
	const double a0 = std::atan2((y1 - cy) / ry, (x1 - cx) / rx);
	double by = std::atan2((-y1 - cy) / ry, (-x1 - cx) / rx) - a0;
	const double round = 2 * 3.14159265358979323846;
	if(sweep && by < 0)
		by += round;
	if(!sweep && by > 0)
		by -= round;
	// Each quarter as a curve
	const int n = std::max(1, static_cast<int>(std::ceil(std::abs(by) / (round / 4) - 1e-9)));
	const double step = by / n, t = 4.0 / 3 * std::tan(step / 4);
	const auto at = [&](double x, double y) { return QPointF(centre.x() + cosp * rx * x - sinp * ry * y, centre.y() + sinp * rx * x + cosp * ry * y); };
	for(int i = 0; i < n; i++)
	{
		const double a = a0 + i * step, b = a + step;
		path.cubicTo(at(std::cos(a) - t * std::sin(a), std::sin(a) + t * std::cos(a)), at(std::cos(b) + t * std::sin(b), std::sin(b) - t * std::cos(b)),
			i + 1 == n ? to : at(std::cos(b), std::sin(b)));
	}
}

ClipPath::ClipPath(const QString &svg)
{
	path.setFillRule(Qt::WindingFill);
	static const QRegularExpression piece(QStringLiteral("([A-Za-z])|([-+]?(?:[0-9]*\\.[0-9]+|[0-9]+\\.?)(?:[eE][-+]?[0-9]+)?)"));
	QChar command;
	QList<double> n;
	const auto run = [&]() {
		const char c = command.toUpper().toLatin1();
		const bool by = command.isLower();
		const int need = c == 'M' || c == 'L' ? 2 : c == 'H' || c == 'V' ? 1 : c == 'C' ? 6 : c == 'Q' ? 4 : c == 'A' ? 7 : 0;
		if(c == 'Z')
			path.closeSubpath();
		for(int i = 0; need && i + need <= n.size(); i += need)
		{
			const QPointF o = by ? path.currentPosition() : QPointF();
			const auto at = [&](int k) { return o + QPointF(n.at(i + k), n.at(i + k + 1)); };
			switch(c)
			{
				case 'M':
					// More pairs after the first are lines
					i ? path.lineTo(at(0)) : path.moveTo(at(0));
					break;
				case 'L':
					path.lineTo(at(0));
					break;
				case 'H':
					path.lineTo(o.x() + n.at(i), path.currentPosition().y());
					break;
				case 'V':
					path.lineTo(path.currentPosition().x(), o.y() + n.at(i));
					break;
				case 'C':
					path.cubicTo(at(0), at(2), at(4));
					break;
				case 'Q':
					path.quadTo(at(0), at(2));
					break;
				case 'A':
					SvgArc(path, n.at(i), n.at(i + 1), n.at(i + 2), n.at(i + 3) != 0, n.at(i + 4) != 0, at(5));
					break;
			}
		}
		n.clear();
	};
	for(auto it = piece.globalMatch(svg); it.hasNext();)
	{
		const QRegularExpressionMatch m = it.next();
		if(m.capturedLength(1))
		{
			run();
			command = m.captured(1).at(0);
		}
		else
			n << m.captured(2).toDouble();
	}
	run();
}

const QImage &ClipPicture::For(double smaller)
{
	int level = 0;
	for(; smaller >= 2 && level < 6; smaller /= 2)
	{
		const QImage &from = levels.at(level);
		if(from.width() < 4 || from.height() < 4)
			break;
		level++;
		if(levels.size() <= level)
			levels << from.scaled(from.size() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	return levels.at(level);
}

void ClipGradient::addColorStop(double at, const QString &colour)
{
	at = std::clamp(at, 0.0, 1.0);
	gradient.setColorAt(round ? 1 - at : at, ClipContext::ColourOf(colour));
}

// ------------------------------------------------------------------ the shadow

QImage ClipShadow(const QImage &picture, double blur, const QColor &colour)
{
	const QImage from = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	const int w = from.width(), h = from.height();
	std::vector<uint8_t> a(static_cast<size_t>(w) * h), b(a.size());
	for(int y = 0; y < h; y++)
	{
		const QRgb *line = reinterpret_cast<const QRgb *>(from.constScanLine(y));
		for(int x = 0; x < w; x++)
			a[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(qAlpha(line[x]));
	}
	// Three boxes one after the other are near enough a Gauss of half the blur (as browsers do it)
	const double sigma = blur / 2;
	const int size = std::max(1, static_cast<int>(std::floor(sigma * 3 * std::sqrt(2 * 3.14159265358979323846) / 4 + 0.5)));
	const auto box = [](const uint8_t *in, uint8_t *out, int count, int step, int before, int after) {
		int sum = 0;
		const int n = before + after + 1;
		for(int i = 0; i <= after && i < count; i++)
			sum += in[static_cast<ptrdiff_t>(i) * step];
		for(int i = 0; i < count; i++)
		{
			out[static_cast<ptrdiff_t>(i) * step] = static_cast<uint8_t>((sum + n / 2) / n);
			if(i + after + 1 < count)
				sum += in[static_cast<ptrdiff_t>(i + after + 1) * step];
			if(i - before >= 0)
				sum -= in[static_cast<ptrdiff_t>(i - before) * step];
		}
	};
	if(size > 1)
	{
		for(int round = 0; round < 3; round++)
		{
			const int before = round == 0 ? size / 2 : (size - 1) / 2, after = size - 1 - before;
			for(int y = 0; y < h; y++)
				box(a.data() + static_cast<ptrdiff_t>(y) * w, b.data() + static_cast<ptrdiff_t>(y) * w, w, 1, before, after);
			for(int x = 0; x < w; x++)
				box(b.data() + x, a.data() + x, h, w, before, after);
		}
	}
	QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
	const int red = colour.red(), green = colour.green(), blue = colour.blue(), most = colour.alpha();
	for(int y = 0; y < h; y++)
	{
		QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
		for(int x = 0; x < w; x++)
			line[x] = qPremultiply(qRgba(red, green, blue, a[static_cast<size_t>(y) * w + x] * most / 255));
	}
	return out;
}

// ------------------------------------------------------------------ the context

ClipContext::ClipContext(QJSEngine *engine, QPaintDevice *device) : engine(engine)
{
	Begin(device);
}

ClipContext::~ClipContext()
{
	Begin(nullptr);
}

void ClipContext::Begin(QPaintDevice *to)
{
	if(painter.isActive())
		painter.end();
	states.clear();
	s = State();
	setFont(s.font);
	path = QPainterPath();
	path_in = QTransform();
	device = to;
	if(device)
	{
		painter.begin(device);
		painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	}
}

QBrush ClipContext::BrushOf(const QJSValue &v) const
{
	if(const ClipGradient *g = qobject_cast<ClipGradient *>(v.toQObject()))
		return QBrush(g->gradient);
	return QBrush(ColourOf(v.toString()));
}

QJSValue ClipContext::Own(ClipGradient *gradient)
{
	QJSEngine::setObjectOwnership(gradient, QJSEngine::CppOwnership);
	gradients.emplace_back(gradient);
	if(gradients.size() > 64)
		gradients.pop_front();
	return engine->newQObject(gradient);
}

void ClipContext::save()
{
	states.push_back(s);
	painter.save();
}

void ClipContext::restore()
{
	if(states.isEmpty())
		return;
	s = states.takeLast();
	painter.restore();
}

void ClipContext::translate(double x, double y) { painter.translate(x, y); }
void ClipContext::rotate(double angle) { painter.rotate(angle * kDegrees); }
void ClipContext::scale(double x, double y) { painter.scale(x, y); }
void ClipContext::setTransform(double a, double b, double c, double d, double e, double f) { painter.setWorldTransform(QTransform(a, b, c, d, e, f)); }

void ClipContext::beginPath()
{
	path = QPainterPath();
	path.setFillRule(Qt::WindingFill);
	begun = false;
	path_in = painter.worldTransform();
}

void ClipContext::Add(const std::function<void(QPainterPath &)> &what)
{
	const QTransform now = painter.worldTransform();
	if(now != path_in)
	{
		path = (path_in * now.inverted()).map(path);
		path.setFillRule(Qt::WindingFill);
		path_in = now;
	}
	what(path);
	begun = true;
}

QPainterPath ClipContext::PathNow() const
{
	const QTransform now = painter.worldTransform();
	if(now == path_in)
		return path;
	QPainterPath out = (path_in * now.inverted()).map(path);
	out.setFillRule(Qt::WindingFill);
	return out;
}

void ClipContext::moveTo(double x, double y)
{
	Add([=](QPainterPath &p) { p.moveTo(x, y); });
}

void ClipContext::lineTo(double x, double y)
{
	Add([=](QPainterPath &p) { begun ? p.lineTo(x, y) : p.moveTo(x, y); });
}

void ClipContext::closePath()
{
	Add([](QPainterPath &p) { p.closeSubpath(); });
}

void ClipContext::rect(double x, double y, double w, double h)
{
	Add([=](QPainterPath &p) { p.addRect(x, y, w, h); });
}

void ClipContext::roundRect(double x, double y, double w, double h, double r)
{
	r = std::clamp(r, 0.0, std::min(std::abs(w), std::abs(h)) / 2);
	Add([=](QPainterPath &p) { p.addRoundedRect(QRectF(x, y, w, h), r, r); });
}

void ClipContext::arc(double x, double y, double r, double from, double to, bool back)
{
	if(r < 0)
		return;
	double by = to - from;
	const double round = 2 * 3.14159265358979323846;
	if(!back)
		by = by >= round ? round : std::fmod(std::fmod(by, round) + round, round);
	else
		by = -by >= round ? -round : -std::fmod(std::fmod(-by, round) + round, round);
	const QRectF box(x - r, y - r, 2 * r, 2 * r);
	Add([&](QPainterPath &p) {
		// Qt counts its degrees the other way round
		if(!begun)
			p.arcMoveTo(box, -from * kDegrees);
		p.arcTo(box, -from * kDegrees, -by * kDegrees);
	});
}

void ClipContext::clip()
{
	painter.setClipPath(PathNow(), Qt::IntersectClip);
}

void ClipContext::Prepare()
{
	painter.setOpacity(s.alpha);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, s.smooth);
	static const QHash<QString, QPainter::CompositionMode> modes = {
		{ QStringLiteral("source-over"), QPainter::CompositionMode_SourceOver }, { QStringLiteral("source-atop"), QPainter::CompositionMode_SourceAtop },
		{ QStringLiteral("source-in"), QPainter::CompositionMode_SourceIn }, { QStringLiteral("destination-in"), QPainter::CompositionMode_DestinationIn },
		{ QStringLiteral("destination-out"), QPainter::CompositionMode_DestinationOut }, { QStringLiteral("lighter"), QPainter::CompositionMode_Plus },
	};
	painter.setCompositionMode(modes.value(s.mode, QPainter::CompositionMode_SourceOver));
}

void ClipContext::Draw(const QRectF &bounds, const std::function<void(QPainter &)> &what)
{
	if(!device || s.alpha <= 0)
		return;
	Prepare();
	if(s.shadow.alpha() > 0 && (s.blur > 0 || !s.offset.isNull()))
	{
		// In the canvas's own pixels: a shadow's blur and offset know no transform
		const QTransform now = painter.worldTransform();
		const double reach = s.blur * 1.5 + 2;
		const QRectF all(0, 0, device->width(), device->height());
		const QRect cast = (now.mapRect(bounds).translated(s.offset).adjusted(-reach, -reach, reach, reach) & all.adjusted(-reach, -reach, reach, reach)).toAlignedRect();
		if(!cast.isEmpty())
		{
			QImage layer(cast.size(), QImage::Format_ARGB32_Premultiplied);
			layer.fill(Qt::transparent);
			QPainter p(&layer);
			p.setRenderHints(painter.renderHints());
			p.setWorldTransform(now * QTransform::fromTranslate(s.offset.x() - cast.x(), s.offset.y() - cast.y()));
			what(p);
			p.end();
			painter.save();
			painter.resetTransform();
			painter.drawImage(cast.topLeft(), ClipShadow(layer, s.blur, s.shadow));
			painter.restore();
			Prepare();
		}
	}
	what(painter);
}

void ClipContext::fill(const QJSValue &of)
{
	const ClipPath *own = qobject_cast<ClipPath *>(of.toQObject());
	const QPainterPath p = own ? own->path : PathNow();
	Draw(p.controlPointRect(), [&](QPainter &q) { q.fillPath(p, s.fill_brush); });
}

void ClipContext::stroke(const QJSValue &of)
{
	const ClipPath *own = qobject_cast<ClipPath *>(of.toQObject());
	const QPainterPath p = own ? own->path : PathNow();
	const QPen pen(s.stroke_brush, s.line_width, Qt::SolidLine, s.cap, s.join);
	const double half = s.line_width;
	Draw(p.controlPointRect().adjusted(-half, -half, half, half), [&](QPainter &q) { q.strokePath(p, pen); });
}

void ClipContext::fillRect(double x, double y, double w, double h)
{
	const QRectF r(x, y, w, h);
	Draw(r, [&](QPainter &q) { q.fillRect(r, s.fill_brush); });
}

void ClipContext::clearRect(double x, double y, double w, double h)
{
	if(!device)
		return;
	painter.save();
	painter.setOpacity(1);
	painter.setCompositionMode(QPainter::CompositionMode_Clear);
	painter.fillRect(QRectF(x, y, w, h), Qt::transparent);
	painter.restore();
}

void ClipContext::drawImage(const QJSValue &picture, double a, double b, double c, double d, double e, double f, double g, double h)
{
	QObject *object = picture.toQObject();
	ClipPicture *own = qobject_cast<ClipPicture *>(object);
	const ClipCanvas *canvas = own ? nullptr : qobject_cast<ClipCanvas *>(object);
	const QSize whole = own ? QSize(own->width(), own->height()) : canvas ? QSize(canvas->width(), canvas->height()) : QSize();
	if(whole.isEmpty())
		return;
	QRectF from(QPointF(0, 0), QSizeF(whole)), to(QPointF(a, b), QSizeF(whole));
	if(h != kNone)
	{
		from = QRectF(a, b, c, d);
		to = QRectF(e, f, g, h);
	}
	else if(d != kNone)
		to = QRectF(a, b, c, d);
	if(from.isEmpty() || to.width() == 0 || to.height() == 0)
		return;
	QImage image;
	if(own)
	{
		const QTransform t = painter.worldTransform();
		const double x = std::hypot(t.m11(), t.m12()) * std::abs(to.width()), y = std::hypot(t.m21(), t.m22()) * std::abs(to.height());
		image = own->For(s.smooth && x > 0 && y > 0 ? std::min(from.width() / x, from.height() / y) : 1);
		const double kx = static_cast<double>(image.width()) / whole.width(), ky = static_cast<double>(image.height()) / whole.height();
		from = QRectF(from.x() * kx, from.y() * ky, from.width() * kx, from.height() * ky);
	}
	else
		image = canvas->Image();
	Draw(to, [&](QPainter &q) { q.drawImage(to, image, from); });
}

// ------------------------------------------------------------------ text

void ClipContext::setFont(const QString &v)
{
	s.font = v;
	thread_local QHash<QString, QPair<QFont, double>> known;
	auto it = known.constFind(v);
	if(it == known.constEnd())
	{
		static const QRegularExpression form(QStringLiteral("^\\s*(?:(\\d+|bold|normal)\\s+)?([0-9.]+)px\\s+(.*)$"));
		const QRegularExpressionMatch m = form.match(v);
		const double pixels = std::max(1.0, m.hasMatch() ? m.captured(2).toDouble() : 10.0);
		QFont font = QGuiApplication::font();
		// A look's own typeface comes first and in quotes; any other list of a browser's fonts is the app's own
		const QString first = m.captured(3).section(QLatin1Char(','), 0, 0).trimmed();
		if(first.startsWith(QLatin1Char('"')))
			font.setFamily(first.mid(1, first.size() - 2));
		const int whole = std::max(1, static_cast<int>(std::lround(pixels)));
		font.setPixelSize(whole);
		const QString weight = m.captured(1);
		font.setWeight(static_cast<QFont::Weight>(weight == QLatin1String("bold") ? 700 : weight.isEmpty() || weight == QLatin1String("normal") ? 400 : std::clamp(weight.toInt(), 1, 1000)));
		if(known.size() > 500)
			known.clear();
		it = known.insert(v, { font, pixels / whole });
	}
	s.typeface = it->first;
	s.font_scale = it->second;
}

double ClipContext::TextWidth(const QString &text) const
{
	return QFontMetricsF(s.typeface).horizontalAdvance(text) * s.font_scale;
}

QVariantMap ClipContext::measureText(const QString &text)
{
	return { { QStringLiteral("width"), TextWidth(text) } };
}

/** Where the text's first letter stands on its line. */
QPointF ClipContext::TextAt(const QString &text, double x, double y) const
{
	if(s.align == QLatin1String("center"))
		x -= TextWidth(text) / 2;
	else if(s.align == QLatin1String("right") || s.align == QLatin1String("end"))
		x -= TextWidth(text);
	const QFontMetricsF m(s.typeface);
	if(s.baseline == QLatin1String("middle"))
		y += (m.ascent() - m.descent()) / 2 * s.font_scale;
	else if(s.baseline == QLatin1String("top"))
		y += m.ascent() * s.font_scale;
	else if(s.baseline == QLatin1String("bottom"))
		y -= m.descent() * s.font_scale;
	return QPointF(x, y);
}

void ClipContext::fillText(const QString &text, double x, double y)
{
	if(text.isEmpty())
		return;
	const QPointF at = TextAt(text, x, y);
	const QFontMetricsF m(s.typeface);
	const QRectF bounds(at.x() - m.ascent() * 0.3, at.y() - m.ascent() * 1.3 * s.font_scale, TextWidth(text) + m.ascent() * 0.6, m.height() * 1.6 * s.font_scale);
	Draw(bounds, [&](QPainter &q) {
		q.save();
		q.setFont(s.typeface);
		if(s.fill_brush.gradient())
		{
			// Colours through the letters: their outlines filled
			QPainterPath letters;
			letters.addText(0, 0, s.typeface, text);
			letters = (QTransform::fromScale(s.font_scale, s.font_scale) * QTransform::fromTranslate(at.x(), at.y())).map(letters);
			letters.setFillRule(Qt::WindingFill);
			q.fillPath(letters, s.fill_brush);
		}
		else
		{
			q.setPen(s.fill_brush.color());
			q.translate(at);
			q.scale(s.font_scale, s.font_scale);
			q.drawText(QPointF(0, 0), text);
		}
		q.restore();
	});
}

void ClipContext::strokeText(const QString &text, double x, double y)
{
	if(text.isEmpty())
		return;
	const QPointF at = TextAt(text, x, y);
	QPainterPath letters;
	letters.addText(0, 0, s.typeface, text);
	letters = (QTransform::fromScale(s.font_scale, s.font_scale) * QTransform::fromTranslate(at.x(), at.y())).map(letters);
	const QPen pen(s.stroke_brush, s.line_width, Qt::SolidLine, s.cap, s.join);
	const double half = s.line_width;
	Draw(letters.controlPointRect().adjusted(-half, -half, half, half), [&](QPainter &q) { q.strokePath(letters, pen); });
}

// ------------------------------------------------------------------ gradients

QJSValue ClipContext::createLinearGradient(double x0, double y0, double x1, double y1)
{
	return Own(new ClipGradient(QLinearGradient(x0, y0, x1, y1), false));
}

QJSValue ClipContext::createRadialGradient(double x0, double y0, double r0, double x1, double y1, double r1)
{
	return Own(new ClipGradient(QRadialGradient(QPointF(x1, y1), r1, QPointF(x0, y0), r0), false));
}

QJSValue ClipContext::createConicGradient(double from, double x, double y)
{
	return Own(new ClipGradient(QConicalGradient(x, y, -from * kDegrees), true));
}

// ------------------------------------------------------------------ <canvas>

ClipCanvas::~ClipCanvas()
{
	// Its painter ends before its picture goes
	delete context;
}

void ClipCanvas::Make()
{
	image = QImage(size.expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	if(context)
		context->Begin(&image);
}

void ClipCanvas::Resize(const QSize &to)
{
	if(context)
		context->Begin(nullptr);
	size = to;
	Make();
}

ClipContext *ClipCanvas::getContext(const QString &)
{
	if(!context)
	{
		if(image.isNull())
			Make();
		context = new ClipContext(engine, &image);
		// This canvas's, not the engine's to throw away
		QJSEngine::setObjectOwnership(context, QJSEngine::CppOwnership);
	}
	return context;
}
