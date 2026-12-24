// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer's PIN in Steam's Game Mode (pinoverlay.h): a translucent window over the whole
// screen with a card in the app's look, which gamescope draws above the game.

#include "pinoverlay.h"

#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRasterWindow>
#include <QScreen>
#include <QSvgRenderer>
#include <QTimer>

#include <algorithm>
#include <cstdlib>
#include <cstring>

// Only where Qt has its X11 platform (Linux): Game Mode's windows are X11 windows
#if defined(__linux__) && QT_CONFIG(xcb)
#define PSRPT_PIN_GAMESCOPE 1
#include <dlfcn.h>
#endif

namespace {

struct PinText
{
	QString pin;
	QString who;
	int seconds = 300;
	/** Wrong PINs typed lately; 0: nothing to say. */
	int wrong = 0;
};

QString Grouped(const QString &pin)
{
	return pin.size() == 8 ? pin.left(4) + QStringLiteral("  ") + pin.mid(4) : pin;
}

/** The card, in the middle of a screen of `size` (Game Mode draws at the Deck's 1280 x 800 and up). */
void Draw(QPainter &p, const QSize &size, const PinText &t, const QString &family)
{
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.fillRect(QRect(QPoint(0, 0), size), Qt::transparent);
	p.setCompositionMode(QPainter::CompositionMode_SourceOver);
	// The game stays visible behind it, a little darker
	p.fillRect(QRect(QPoint(0, 0), size), QColor(8, 6, 20, 120));

	const qreal s = std::min(size.width() / 1280.0, size.height() / 800.0);
	const QSizeF card_size(680 * s, (t.wrong > 0 ? 428 : 372) * s);
	const QRectF card(QPointF((size.width() - card_size.width()) / 2, (size.height() - card_size.height()) / 2), card_size);

	// A soft purple light behind the card, as behind the consoles on the start page
	QRadialGradient glow(card.center(), card.width() * 0.62);
	glow.setColorAt(0, QColor(140, 82, 255, 80));
	glow.setColorAt(0.6, QColor(140, 82, 255, 28));
	glow.setColorAt(1, QColor(140, 82, 255, 0));
	p.fillRect(QRect(QPoint(0, 0), size), glow);
	p.setPen(Qt::NoPen);

	p.setBrush(QColor(21, 18, 43, 245));
	p.setPen(QPen(QColor(140, 82, 255, 160), 2 * s));
	p.drawRoundedRect(card, 28 * s, 28 * s);

	const qreal pad = 36 * s;
	qreal y = card.top() + pad;

	// The app's icon and name
	QSvgRenderer icon(QStringLiteral(":/icons/ui/app-icon.svg"));
	const qreal icon_size = 40 * s;
	if(icon.isValid())
		icon.render(&p, QRectF(card.left() + pad, y, icon_size, icon_size));
	QFont small(family);
	small.setPixelSize(qRound(17 * s));
	small.setWeight(QFont::Bold);
	p.setFont(small);
	p.setPen(QColor(185, 180, 214));
	p.drawText(QRectF(card.left() + pad + icon_size + 14 * s, y, card.width(), icon_size), Qt::AlignVCenter | Qt::AlignLeft,
		QStringLiteral("ControlTogether"));
	y += icon_size + 22 * s;

	QFont title(family);
	title.setPixelSize(qRound(24 * s));
	title.setWeight(QFont::ExtraBold);
	p.setFont(title);
	p.setPen(QColor(243, 241, 255));
	p.drawText(QRectF(card.left() + pad, y, card.width() - 2 * pad, 32 * s), Qt::AlignLeft | Qt::AlignVCenter,
		QStringLiteral("PIN for pairing"));
	y += 36 * s;

	// The PIN, large, in the app's gradient
	QFont big(family);
	big.setPixelSize(qRound(96 * s));
	big.setWeight(QFont::ExtraBold);
	big.setLetterSpacing(QFont::AbsoluteSpacing, 4 * s);
	QPainterPath digits;
	const QFontMetricsF m(big);
	digits.addText(QPointF(card.left() + pad, y + m.ascent()), big, Grouped(t.pin));
	// A glyph's outlines may overlap (the font's 4, 5, 8): filled as one, without notches where they cross
	digits.setFillRule(Qt::WindingFill);
	QLinearGradient brand(digits.boundingRect().topLeft(), digits.boundingRect().topRight());
	brand.setColorAt(0, QColor(140, 82, 255));
	brand.setColorAt(1, QColor(240, 70, 155));
	p.setPen(Qt::NoPen);
	p.setBrush(brand);
	p.drawPath(digits);
	y += m.height() + 14 * s;

	QFont body(family);
	body.setPixelSize(qRound(19 * s));
	body.setWeight(QFont::DemiBold);
	p.setFont(body);
	p.setPen(QColor(220, 216, 240));
	const QString who = t.who.isEmpty() ? QStringLiteral("An app") : QStringLiteral("“%1”").arg(t.who);
	const QRectF body_rect(card.left() + pad, y, card.width() - 2 * pad, 56 * s);
	p.drawText(body_rect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
		QStringLiteral("%1 wants to play on this computer. Type this PIN in the app.").arg(who));
	y += 58 * s;

	if(t.wrong > 0)
	{
		QFont warn(family);
		warn.setPixelSize(qRound(16 * s));
		warn.setWeight(QFont::DemiBold);
		p.setFont(warn);
		p.setPen(QColor(255, 176, 92));
		p.drawText(QRectF(card.left() + pad, y, card.width() - 2 * pad, 50 * s), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
			QStringLiteral("%1 wrong PINs were typed here lately. If that was not you, somebody keeps guessing.").arg(t.wrong));
		y += 56 * s;
	}

	QFont foot(family);
	foot.setPixelSize(qRound(15 * s));
	foot.setWeight(QFont::Medium);
	p.setFont(foot);
	p.setPen(QColor(143, 138, 173));
	const int minutes = std::max(1, (t.seconds + 59) / 60);
	p.drawText(QRectF(card.left() + pad, y, card.width() - 2 * pad, 24 * s), Qt::AlignLeft | Qt::AlignVCenter,
		QStringLiteral("Works for %1 minute%2 · goes away by itself once it is used").arg(minutes).arg(minutes == 1 ? "" : "s"));
}

class PinWindow : public QRasterWindow
{
	public:
		PinWindow(const PinText &t, const QString &family) : text(t), family(family) {}

	protected:
		void paintEvent(QPaintEvent *) override
		{
			QPainter p(this);
			Draw(p, size(), text, family);
		}

	private:
		PinText text;
		QString family;
};

#if PSRPT_PIN_GAMESCOPE
/*
 * gamescope's mark for a window it draws above everything, MangoHud's way: the X11 property
 * GAMESCOPE_EXTERNAL_OVERLAY = 1. Through libxcb, opened when needed, as Qt's own xcb platform
 * already loaded it; its few calls are declared here as libxcb has them.
 */
struct XcbCookie { unsigned int sequence; };
struct XcbAtomReply
{
	uint8_t response_type;
	uint8_t pad0;
	uint16_t sequence;
	uint32_t length;
	uint32_t atom;
};

bool MarkGamescopeOverlay(QWindow &window)
{
	auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
	if(!x11 || !x11->connection())
		return false;
	void *xcb = dlopen("libxcb.so.1", RTLD_LAZY | RTLD_NOLOAD);
	if(!xcb)
		xcb = dlopen("libxcb.so.1", RTLD_LAZY);
	if(!xcb)
		return false;
	using InternAtom = XcbCookie (*)(void *, uint8_t, uint16_t, const char *);
	using InternAtomReply = XcbAtomReply *(*)(void *, XcbCookie, void **);
	using ChangeProperty = XcbCookie (*)(void *, uint8_t, uint32_t, uint32_t, uint32_t, uint8_t, uint32_t, const void *);
	using Flush = int (*)(void *);
	auto intern = reinterpret_cast<InternAtom>(dlsym(xcb, "xcb_intern_atom"));
	auto reply_of = reinterpret_cast<InternAtomReply>(dlsym(xcb, "xcb_intern_atom_reply"));
	auto change = reinterpret_cast<ChangeProperty>(dlsym(xcb, "xcb_change_property"));
	auto flush = reinterpret_cast<Flush>(dlsym(xcb, "xcb_flush"));
	if(!intern || !reply_of || !change || !flush)
		return false;
	void *connection = x11->connection();
	static const char kName[] = "GAMESCOPE_EXTERNAL_OVERLAY";
	XcbAtomReply *reply = reply_of(connection, intern(connection, 0, static_cast<uint16_t>(std::strlen(kName)), kName), nullptr);
	if(!reply)
		return false;
	const uint32_t atom = reply->atom;
	std::free(reply);
	const uint32_t on = 1;
	// XCB_PROP_MODE_REPLACE, XCB_ATOM_CARDINAL (6), 32 bits
	change(connection, 0, static_cast<uint32_t>(window.winId()), atom, 6, 32, 1, &on);
	flush(connection);
	return true;
}
#endif

} // namespace

int RunPinOverlay(int argc, char *argv[])
{
	PinText text;
	text.pin = argc > 2 ? QString::fromUtf8(argv[2]) : QString();
	text.who = argc > 3 ? QString::fromUtf8(argv[3]) : QString();
	text.seconds = argc > 4 ? std::clamp(std::atoi(argv[4]), 1, 3600) : 300;
	text.wrong = argc > 5 ? std::clamp(std::atoi(argv[5]), 0, 999) : 0;
	const QByteArray png = qgetenv("PSRPT_PIN_OVERLAY_PNG");
#if defined(__linux__)
	// Game Mode's windows are X11 windows on gamescope's Xwayland
	if(png.isEmpty() && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
		qputenv("QT_QPA_PLATFORM", "xcb");
#endif
	if(!png.isEmpty())
		qputenv("QT_QPA_PLATFORM", "offscreen");
	QGuiApplication app(argc, argv);
	QString family = QStringLiteral("Sans Serif");
	const int font = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/PlusJakartaSans.ttf"));
	if(font >= 0 && !QFontDatabase::applicationFontFamilies(font).isEmpty())
		family = QFontDatabase::applicationFontFamilies(font).first();

	if(!png.isEmpty())
	{
		QImage image(1280, 800, QImage::Format_ARGB32_Premultiplied);
		// A stand-in for the game behind it
		image.fill(QColor(40, 70, 90));
		{
			QImage overlay(image.size(), QImage::Format_ARGB32_Premultiplied);
			QPainter op(&overlay);
			Draw(op, overlay.size(), text, family);
			op.end();
			QPainter p(&image);
			p.drawImage(0, 0, overlay);
		}
		return image.save(QString::fromLocal8Bit(png)) ? 0 : 1;
	}

	PinWindow window(text, family);
	QSurfaceFormat format = window.format();
	format.setAlphaBufferSize(8);
	window.setFormat(format);
	window.setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput
		| Qt::WindowDoesNotAcceptFocus | Qt::Tool);
	window.setTitle(QStringLiteral("ControlTogether PIN"));
	if(QScreen *screen = QGuiApplication::primaryScreen())
		window.setGeometry(screen->geometry());
	else
		window.resize(1280, 800);
	window.create();
#if PSRPT_PIN_GAMESCOPE
	if(!MarkGamescopeOverlay(window))
		qWarning("gamescope's overlay mark could not be set: the PIN may stay behind the game");
#endif
	window.show();
	QTimer::singleShot(text.seconds * 1000, &app, &QGuiApplication::quit);
	return app.exec();
}
