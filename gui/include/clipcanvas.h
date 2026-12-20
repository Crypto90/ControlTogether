// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CLIPCANVAS_H
#define CHIAKI_CLIPCANVAS_H

#include <QColor>
#include <QGradient>
#include <QHash>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QPainter>
#include <QPainterPath>
#include <QVariantMap>
#include <QVector>

#include <deque>
#include <functional>
#include <limits>
#include <memory>

class QJSEngine;

/**
 * A browser's canvas for the app's own JavaScript engine, as far as the page's drawing code that clips are
 * drawn with uses it (web/js/clip/scene.js and what it takes in): the same file draws the same picture here
 * and in a browser. On QPainter, so on any thread; each belongs to the engine's.
 */

/** A picture for drawImage(), with the smaller ones of it that a picture drawn much smaller is drawn from. */
class ClipPicture : public QObject
{
	Q_OBJECT
	Q_PROPERTY(int width READ width CONSTANT)
	Q_PROPERTY(int height READ height CONSTANT)

	public:
		explicit ClipPicture(const QImage &image) : levels{ image } {}
		int width() const { return levels.first().width(); }
		int height() const { return levels.first().height(); }
		/** The one to draw this many times smaller from. */
		const QImage &For(double smaller);

	private:
		QVector<QImage> levels;
};

/** Path2D of an SVG path (M L H V C Q A Z, large and small). */
class ClipPath : public QObject
{
	Q_OBJECT

	public:
		Q_INVOKABLE explicit ClipPath(const QString &svg = QString());

		QPainterPath path;
};

class ClipGradient : public QObject
{
	Q_OBJECT

	public:
		ClipGradient(const QGradient &gradient, bool round) : gradient(gradient), round(round) {}
		Q_INVOKABLE void addColorStop(double at, const QString &colour);

		QGradient gradient;
		/** A conic one: Qt goes round the other way. */
		const bool round;
};

class ClipContext : public QObject
{
	Q_OBJECT
	Q_PROPERTY(QJSValue fillStyle READ fillStyle WRITE setFillStyle)
	Q_PROPERTY(QJSValue strokeStyle READ strokeStyle WRITE setStrokeStyle)
	Q_PROPERTY(double lineWidth READ lineWidth WRITE setLineWidth)
	Q_PROPERTY(QString lineCap READ lineCap WRITE setLineCap)
	Q_PROPERTY(QString lineJoin READ lineJoin WRITE setLineJoin)
	Q_PROPERTY(double globalAlpha READ globalAlpha WRITE setGlobalAlpha)
	Q_PROPERTY(QString globalCompositeOperation READ globalCompositeOperation WRITE setGlobalCompositeOperation)
	Q_PROPERTY(bool imageSmoothingEnabled READ imageSmoothingEnabled WRITE setImageSmoothingEnabled)
	Q_PROPERTY(QString font READ font WRITE setFont)
	Q_PROPERTY(QString textAlign READ textAlign WRITE setTextAlign)
	Q_PROPERTY(QString textBaseline READ textBaseline WRITE setTextBaseline)
	Q_PROPERTY(QString shadowColor READ shadowColor WRITE setShadowColor)
	Q_PROPERTY(double shadowBlur READ shadowBlur WRITE setShadowBlur)
	Q_PROPERTY(double shadowOffsetX READ shadowOffsetX WRITE setShadowOffsetX)
	Q_PROPERTY(double shadowOffsetY READ shadowOffsetY WRITE setShadowOffsetY)

	public:
		ClipContext(QJSEngine *engine, QPaintDevice *device);
		~ClipContext() override;

		/** Draws on another picture from here on (null: on none), everything as it is at first. */
		void Begin(QPaintDevice *device);

		QJSValue fillStyle() const { return s.fill; }
		void setFillStyle(const QJSValue &v) { s.fill = v; s.fill_brush = BrushOf(v); }
		QJSValue strokeStyle() const { return s.stroke; }
		void setStrokeStyle(const QJSValue &v) { s.stroke = v; s.stroke_brush = BrushOf(v); }
		double lineWidth() const { return s.line_width; }
		void setLineWidth(double v) { if(v > 0) s.line_width = v; }
		QString lineCap() const { return s.cap == Qt::RoundCap ? QStringLiteral("round") : s.cap == Qt::SquareCap ? QStringLiteral("square") : QStringLiteral("butt"); }
		void setLineCap(const QString &v) { s.cap = v == QLatin1String("round") ? Qt::RoundCap : v == QLatin1String("square") ? Qt::SquareCap : Qt::FlatCap; }
		QString lineJoin() const { return s.join == Qt::RoundJoin ? QStringLiteral("round") : s.join == Qt::BevelJoin ? QStringLiteral("bevel") : QStringLiteral("miter"); }
		void setLineJoin(const QString &v) { s.join = v == QLatin1String("round") ? Qt::RoundJoin : v == QLatin1String("bevel") ? Qt::BevelJoin : Qt::SvgMiterJoin; }
		double globalAlpha() const { return s.alpha; }
		void setGlobalAlpha(double v) { if(v >= 0 && v <= 1) s.alpha = v; }
		QString globalCompositeOperation() const { return s.mode; }
		void setGlobalCompositeOperation(const QString &v) { s.mode = v; }
		bool imageSmoothingEnabled() const { return s.smooth; }
		void setImageSmoothingEnabled(bool v) { s.smooth = v; }
		QString font() const { return s.font; }
		void setFont(const QString &v);
		QString textAlign() const { return s.align; }
		void setTextAlign(const QString &v) { s.align = v; }
		QString textBaseline() const { return s.baseline; }
		void setTextBaseline(const QString &v) { s.baseline = v; }
		QString shadowColor() const { return s.shadow_text; }
		void setShadowColor(const QString &v) { s.shadow_text = v; s.shadow = ColourOf(v); }
		double shadowBlur() const { return s.blur; }
		void setShadowBlur(double v) { if(v >= 0) s.blur = v; }
		double shadowOffsetX() const { return s.offset.x(); }
		void setShadowOffsetX(double v) { s.offset.setX(v); }
		double shadowOffsetY() const { return s.offset.y(); }
		void setShadowOffsetY(double v) { s.offset.setY(v); }

		Q_INVOKABLE void save();
		Q_INVOKABLE void restore();
		Q_INVOKABLE void translate(double x, double y);
		Q_INVOKABLE void rotate(double angle);
		Q_INVOKABLE void scale(double x, double y);
		Q_INVOKABLE void setTransform(double a, double b, double c, double d, double e, double f);

		Q_INVOKABLE void beginPath();
		Q_INVOKABLE void moveTo(double x, double y);
		Q_INVOKABLE void lineTo(double x, double y);
		Q_INVOKABLE void closePath();
		Q_INVOKABLE void rect(double x, double y, double w, double h);
		Q_INVOKABLE void roundRect(double x, double y, double w, double h, double r = 0);
		Q_INVOKABLE void arc(double x, double y, double r, double from, double to, bool back = false);
		Q_INVOKABLE void clip();
		Q_INVOKABLE void fill(const QJSValue &path = QJSValue());
		Q_INVOKABLE void stroke(const QJSValue &path = QJSValue());

		Q_INVOKABLE void fillRect(double x, double y, double w, double h);
		Q_INVOKABLE void clearRect(double x, double y, double w, double h);
		/** (picture, x, y), (picture, x, y, w, h) or (picture, its part's x, y, w, h, x, y, w, h). */
		Q_INVOKABLE void drawImage(const QJSValue &picture, double a, double b, double c = kNone, double d = kNone,
			double e = kNone, double f = kNone, double g = kNone, double h = kNone);

		Q_INVOKABLE QVariantMap measureText(const QString &text);
		Q_INVOKABLE void fillText(const QString &text, double x, double y);
		Q_INVOKABLE void strokeText(const QString &text, double x, double y);

		Q_INVOKABLE QJSValue createLinearGradient(double x0, double y0, double x1, double y1);
		Q_INVOKABLE QJSValue createRadialGradient(double x0, double y0, double r0, double x1, double y1, double r1);
		Q_INVOKABLE QJSValue createConicGradient(double from, double x, double y);

		/** "#rgb", "#rrggbb", "rgb()", "rgba()" or a name. */
		static QColor ColourOf(const QString &text);

	private:
		static constexpr double kNone = std::numeric_limits<double>::infinity();

		struct State
		{
			QJSValue fill, stroke;
			QBrush fill_brush { Qt::black }, stroke_brush { Qt::black };
			double line_width = 1;
			Qt::PenCapStyle cap = Qt::FlatCap;
			Qt::PenJoinStyle join = Qt::SvgMiterJoin;
			double alpha = 1;
			QString mode = QStringLiteral("source-over");
			bool smooth = true;
			QString font = QStringLiteral("10px sans-serif");
			QFont typeface;
			/** The font's pixels are whole: what is drawn is scaled to the size asked for. */
			double font_scale = 1;
			QString align = QStringLiteral("start"), baseline = QStringLiteral("alphabetic");
			QString shadow_text;
			QColor shadow { 0, 0, 0, 0 };
			double blur = 0;
			QPointF offset;
		};

		QBrush BrushOf(const QJSValue &v) const;
		/** A gradient for the script: kept here for a while, as there is no event loop to throw it away. */
		QJSValue Own(ClipGradient *gradient);
		/** The path under the transform of now. */
		QPainterPath PathNow() const;
		/** What was added to the path so far stays where it was drawn when the transform changes. */
		void Add(const std::function<void(QPainterPath &)> &what);
		void Prepare();
		/** Draws something with its shadow under it; `bounds` in the units of now. */
		void Draw(const QRectF &bounds, const std::function<void(QPainter &)> &what);
		QPointF TextAt(const QString &text, double x, double y) const;
		double TextWidth(const QString &text) const;

		QJSEngine *engine;
		std::deque<std::unique_ptr<ClipGradient>> gradients;
		QPainter painter;
		QPaintDevice *device = nullptr;
		State s;
		QVector<State> states;
		QPainterPath path;
		/** Something was added since beginPath(): Qt's own empty path may have a first point, which a canvas's has not. */
		bool begun = false;
		/** The transform `path` is in. */
		QTransform path_in;
};

/** An element <canvas>: what drawEntrance() puts its layers together in. */
class ClipCanvas : public QObject
{
	Q_OBJECT
	Q_PROPERTY(int width READ width WRITE setWidth)
	Q_PROPERTY(int height READ height WRITE setHeight)

	public:
		explicit ClipCanvas(QJSEngine *engine) : engine(engine) {}
		~ClipCanvas() override;
		int width() const { return size.width(); }
		int height() const { return size.height(); }
		void setWidth(int w) { Resize(QSize(w, size.height())); }
		void setHeight(int h) { Resize(QSize(size.width(), h)); }
		Q_INVOKABLE ClipContext *getContext(const QString &kind);
		QImage Image() const { return image; }

	private:
		void Resize(const QSize &to);
		void Make();

		QJSEngine *engine;
		QSize size { 300, 150 };
		QImage image;
		ClipContext *context = nullptr;
};

/** Blurs a picture's alpha as a browser's shadow does, `blur` its shadowBlur, and gives it one colour. */
QImage ClipShadow(const QImage &picture, double blur, const QColor &colour);

#endif // CHIAKI_CLIPCANVAS_H
