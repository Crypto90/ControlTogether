// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "scenepacks.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace scenepacks {

const QStringList &Roles()
{
	static const QStringList roles = {
		QStringLiteral("ground"), QStringLiteral("groundDeep"), QStringLiteral("groundRaised"), QStringLiteral("panel"),
		QStringLiteral("shade"), QStringLiteral("ink"), QStringLiteral("inkSoft"), QStringLiteral("body"),
		QStringLiteral("lilac"), QStringLiteral("soft"), QStringLiteral("dim"), QStringLiteral("label"),
		QStringLiteral("brandText"), QStringLiteral("accent"), QStringLiteral("accentDeep"), QStringLiteral("accent2"),
		QStringLiteral("gradA"), QStringLiteral("gradB"), QStringLiteral("highlight"), QStringLiteral("highlightText") };
	return roles;
}

const QVariantMap &DefaultColors()
{
	// The app's own look, exactly as the scenes were drawn before looks existed
	static const QVariantMap colors = {
		{ QStringLiteral("ground"), QStringLiteral("#0c0a1d") }, { QStringLiteral("groundDeep"), QStringLiteral("#0a0918") },
		{ QStringLiteral("groundRaised"), QStringLiteral("#0f0c22") }, { QStringLiteral("panel"), QStringLiteral("#15122b") },
		{ QStringLiteral("shade"), QStringLiteral("#080614") }, { QStringLiteral("ink"), QStringLiteral("#f3f1ff") },
		{ QStringLiteral("inkSoft"), QStringLiteral("#e7e4fa") }, { QStringLiteral("body"), QStringLiteral("#cfc9ec") },
		{ QStringLiteral("lilac"), QStringLiteral("#ddd0ff") }, { QStringLiteral("soft"), QStringLiteral("#b9b4d6") },
		{ QStringLiteral("dim"), QStringLiteral("#8f8aad") }, { QStringLiteral("label"), QStringLiteral("#a9b0ff") },
		{ QStringLiteral("brandText"), QStringLiteral("#cdb6ff") }, { QStringLiteral("accent"), QStringLiteral("#8c52ff") },
		{ QStringLiteral("accentDeep"), QStringLiteral("#7a3cf5") }, { QStringLiteral("accent2"), QStringLiteral("#f0469b") },
		{ QStringLiteral("gradA"), QStringLiteral("#a77bff") }, { QStringLiteral("gradB"), QStringLiteral("#f0469b") },
		{ QStringLiteral("highlight"), QStringLiteral("#00f2ff") }, { QStringLiteral("highlightText"), QStringLiteral("#b8f9ff") } };
	return colors;
}

const QStringList &AlertSounds()
{
	static const QStringList sounds = {
		QStringLiteral("follow"), QStringLiteral("subscribe"), QStringLiteral("resub"), QStringLiteral("giftsubs"),
		QStringLiteral("bits"), QStringLiteral("raid"), QStringLiteral("channelpoints"), QStringLiteral("hypetrain"),
		QStringLiteral("poll"), QStringLiteral("prediction"), QStringLiteral("goal"), QStringLiteral("charity"),
		QStringLiteral("shoutout"), QStringLiteral("adbreak"), QStringLiteral("chat") };
	return sounds;
}

const QStringList &AlertEntrances()
{
	static const QStringList entrances = {
		QStringLiteral("slide"), QStringLiteral("pop"), QStringLiteral("drop"), QStringLiteral("rise"), QStringLiteral("zoom"),
		QStringLiteral("swing"), QStringLiteral("flicker"), QStringLiteral("glitch"), QStringLiteral("wipe"), QStringLiteral("typewriter"),
		QStringLiteral("unroll"), QStringLiteral("stamp"), QStringLiteral("flip"), QStringLiteral("assemble"), QStringLiteral("mist") };
	return entrances;
}

const QStringList &AlertParticles()
{
	static const QStringList particles = {
		QStringLiteral("sparkles"), QStringLiteral("stars"), QStringLiteral("snow"), QStringLiteral("petals"),
		QStringLiteral("embers"), QStringLiteral("bubbles"), QStringLiteral("pixels"), QStringLiteral("sparks"),
		QStringLiteral("confetti"), QStringLiteral("notes"), QStringLiteral("leaves"), QStringLiteral("raindrops"),
		QStringLiteral("bats"), QStringLiteral("glints"), QStringLiteral("bolts"), QStringLiteral("none") };
	return particles;
}

const QStringList &AlertKinds()
{
	static const QStringList kinds = {
		QStringLiteral("follow"), QStringLiteral("sub"), QStringLiteral("resub"), QStringLiteral("gift"), QStringLiteral("bits"),
		QStringLiteral("raid"), QStringLiteral("points"), QStringLiteral("hype"), QStringLiteral("poll"), QStringLiteral("prediction"),
		QStringLiteral("goal"), QStringLiteral("charity"), QStringLiteral("shoutout"), QStringLiteral("ad") };
	return kinds;
}

static bool IsColor(const QJsonValue &v)
{
	static const QRegularExpression color_re(QStringLiteral("^#[0-9a-fA-F]{6}$"));
	return v.isString() && color_re.match(v.toString()).hasMatch();
}

const QStringList &SkinLayouts()
{
	static const QStringList layouts = { QStringLiteral("card"), QStringLiteral("banner"), QStringLiteral("plaque"), QStringLiteral("badge"),
		QStringLiteral("screen") };
	return layouts;
}

namespace {

const QStringList kIconMotions = { "none", "spin", "bob", "pulse", "swing", "flicker" };
const QStringList kDecorMotions = { "none", "spin", "sway", "bob", "flicker", "pulse", "flash", "drift", "swing" };
const QStringList kAnchors = { "top-left", "top", "top-right", "left", "right", "bottom-left", "bottom", "bottom-right", "center", "behind" };
const QStringList kBars = { "line", "thick", "dots", "segments", "none" };
const QStringList kBackdrops = { "none", "vignette", "rays", "flash", "fog", "scanlines", "spotlight", "glow" };

/** A skin's colour: "#rrggbb", or one of the look's roles by name; anything else "" (the layout's own). */
QString SkinColor(const QJsonValue &v, const QString &def = QString())
{
	if(IsColor(v))
		return v.toString().toLower();
	if(v.isString() && Roles().contains(v.toString()))
		return v.toString();
	return def;
}

double Number(const QJsonObject &o, const char *key, double def, double low, double high)
{
	const QJsonValue v = o.value(QLatin1String(key));
	return v.isDouble() ? std::clamp(v.toDouble(), low, high) : def;
}

QString Choice(const QJsonObject &o, const char *key, const QStringList &known, const QString &def)
{
	const QString v = o.value(QLatin1String(key)).toString();
	return known.contains(v) ? v : def;
}

/** Four insets [top, right, bottom, left]: four numbers, or one for all; else `def` all round. */
QVariantList Insets(const QJsonValue &v, int def, int high)
{
	QList<int> four = { def, def, def, def };
	if(v.isDouble())
		four = { v.toInt(), v.toInt(), v.toInt(), v.toInt() };
	else if(v.isArray() && v.toArray().size() == 4)
	{
		const QJsonArray a = v.toArray();
		bool numbers = true;
		for(const QJsonValue &x : a)
			numbers = numbers && x.isDouble();
		if(numbers)
			four = { a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt() };
	}
	QVariantList out;
	for(int x : four)
		out.append(std::clamp(x, 0, high));
	return out;
}

/** Only the kinds of alerts there are. */
QVariantList KindList(const QJsonValue &v)
{
	QVariantList out;
	for(const QJsonValue &k : v.toArray())
	{
		if(AlertKinds().contains(k.toString()) && !out.contains(k.toString()))
			out.append(k.toString());
	}
	return out;
}

/** One line of a viewer-free text: no control characters, at most `most`. */
QString Line(const QJsonValue &v, int most)
{
	QString out;
	for(const QChar c : v.toString())
		out += (c.category() == QChar::Other_Control || c.category() == QChar::Other_Format) ? QChar(QLatin1Char(' ')) : c;
	return out.simplified().left(most);
}

/** How a text of the card is set: label, name or message; each with its own defaults. */
QVariantMap TextStyle(const QJsonValue &v, const QString &def_case, int def_tracking, int def_weight, bool gradient)
{
	const QJsonObject o = v.toObject();
	QVariantMap t;
	t["case"] = Choice(o, "case", { "upper", "lower", "none" }, def_case);
	t["tracking"] = Number(o, "tracking", def_tracking, -2, 12);
	t["weight"] = qRound(Number(o, "weight", def_weight, 100, 900));
	t["size"] = Number(o, "size", 1.0, 0.7, 1.6);
	t["italic"] = o.value("italic").toBool(false);
	t["color"] = SkinColor(o.value("color"));
	const QJsonObject outline = o.value("outline").toObject();
	t["outline"] = QVariantMap { { "color", SkinColor(outline.value("color"), "#000000") }, { "width", Number(outline, "width", 0, 0, 6) } };
	const QJsonObject shadow = o.value("shadow").toObject();
	t["shadow"] = QVariantMap { { "color", SkinColor(shadow.value("color"), "#000000") }, { "alpha", Number(shadow, "alpha", 0, 0, 1) },
		{ "x", Number(shadow, "x", 0, -20, 20) }, { "y", Number(shadow, "y", 2, -20, 20) }, { "blur", Number(shadow, "blur", 4, 0, 24) } };
	const QJsonObject glow = o.value("glow").toObject();
	t["glow"] = QVariantMap { { "color", SkinColor(glow.value("color"), "accent") }, { "blur", Number(glow, "blur", 0, 0, 32) } };
	if(gradient)
	{
		const QJsonArray g = o.value("gradient").toArray();
		const QString a = g.size() == 2 ? SkinColor(g[0]) : QString(), b = g.size() == 2 ? SkinColor(g[1]) : QString();
		t["gradient"] = !a.isEmpty() && !b.isEmpty() ? QVariantList { a, b } : QVariantList();
	}
	return t;
}

} // namespace

QVariantMap TypefaceStyle(const QJsonValue &typeface)
{
	const QJsonObject o = typeface.toObject();
	QVariantMap t;
	t["given"] = typeface.isObject() && o.value("given").toBool(true);
	t["scenes"] = o.value("scenes").toBool(false);
	t["case"] = Choice(o, "case", { "upper", "lower", "none" }, "none");
	t["tracking"] = Number(o, "tracking", 0, -2, 12);
	t["size"] = Number(o, "size", 1.0, 0.8, 1.25);
	t["weight"] = qRound(Number(o, "weight", 700, 100, 900));
	return t;
}

QVariantMap UprightSpot(const QJsonValue &upright)
{
	const QJsonObject o = upright.toObject();
	if(!o.value("x").isDouble())
		return {};
	return { { "x", Number(o, "x", 0.73, 0, 1) }, { "top", o.value("top").toBool(false) } };
}

QVariantMap SkinStyle(const QJsonValue &skin)
{
	const QJsonObject o = skin.toObject();
	QVariantMap s;
	// Cleaning a cleaned one again keeps what it was (pack.json holds it cleaned)
	s["given"] = skin.isObject() && o.value("given").toBool(true);
	// Every alert is a tall card unless the skin asks for another shape: without a layout, or with one
	// not known, the plaque (AlertMotion.js, skinLayout())
	s["layout"] = Choice(o, "layout", SkinLayouts(), QStringLiteral("plaque"));
	const QJsonObject frame = o.value("frame").toObject();
	s["frame"] = QVariantMap { { "slice", Insets(frame.value("slice"), 48, kMaxSkinFrameSide / 2) }, { "pad", Insets(frame.value("pad"), 36, 240) },
		{ "scale", Number(frame, "scale", 0.5, 0.25, 1.0) }, { "edges", Choice(frame, "edges", { "stretch", "round" }, "stretch") } };
	// The texture's scale: 0 is the frame's own (or 0.5 without a frame), and stays 0 when a cleaned
	// style is cleaned again; a scale given is held in 0.25 … 1
	const QJsonObject texture = o.value("texture").toObject();
	const double texture_scale = Number(texture, "scale", 0, 0, 1.0);
	s["texture"] = QVariantMap { { "opacity", Number(texture, "opacity", 0.35, 0, 1) },
		{ "scale", texture_scale > 0 ? std::max(texture_scale, 0.25) : 0.0 } };
	// The face's advance widths for U+0020 … U+00FF in 1/1000 em (0 where it has no glyph), so the
	// renderers know where its texts wrap; without all 224 of them they guess (AlertMotion.js)
	const QJsonObject font = o.value("font").toObject();
	QVariantList advances;
	const QJsonArray given = font.value("advances").toArray();
	if(given.size() == kFaceAdvances)
		for(const QJsonValue &v : given)
			advances.append(std::clamp(v.toDouble(), 0.0, 3000.0));
	s["font"] = QVariantMap { { "label", font.value("label").toBool(true) }, { "name", font.value("name").toBool(true) },
		{ "message", font.value("message").toBool(false) }, { "advances", advances } };
	s["label"] = TextStyle(o.value("label"), "upper", 4, 800, false);
	s["name"] = TextStyle(o.value("name"), "none", -1, 800, true);
	s["message"] = TextStyle(o.value("message"), "none", 0, 600, false);
	const QJsonObject icon = o.value("icon").toObject();
	s["icon"] = QVariantMap { { "size", Number(icon, "size", 1.0, 0.5, 1.6) }, { "motion", Choice(icon, "motion", kIconMotions, "none") },
		{ "period", Number(icon, "period", 2.0, 0.3, 20) } };
	const QJsonObject bar = o.value("bar").toObject();
	s["bar"] = QVariantMap { { "style", Choice(bar, "style", kBars, "line") }, { "radius", Number(bar, "radius", 99, 0, 99) } };
	QVariantList decor;
	static const QRegularExpression decor_re(QStringLiteral("^skin-decor-[1-8]$"));
	for(const QJsonValue &v : o.value("decor").toArray())
	{
		const QJsonObject d = v.toObject();
		QString file = d.value("file").toString();
		if(file.endsWith(QLatin1String(".png")))
			file.chop(4);
		if(!decor_re.match(file).hasMatch() || decor.size() >= 8)
			continue;
		decor.append(QVariantMap { { "file", file }, { "anchor", Choice(d, "anchor", kAnchors, "top-left") },
			{ "x", Number(d, "x", 0, -1000, 1000) }, { "y", Number(d, "y", 0, -1000, 1000) }, { "w", Number(d, "w", 120, 4, 1600) },
			{ "rotate", Number(d, "rotate", 0, -360, 360) }, { "layer", Choice(d, "layer", { "front", "back" }, "front") },
			{ "motion", Choice(d, "motion", kDecorMotions, "none") }, { "period", Number(d, "period", 4, 0.3, 20) },
			{ "phase", Number(d, "phase", 0, 0, 1) }, { "kinds", KindList(d.value("kinds")) },
			{ "reverse", d.value("reverse").toBool(false) } });
	}
	s["decor"] = decor;
	QVariantMap titles;
	const QJsonObject own_titles = o.value("titles").toObject();
	for(auto it = own_titles.constBegin(); it != own_titles.constEnd(); ++it)
	{
		const QString t = Line(it.value(), 32);
		if(AlertKinds().contains(it.key()) && !t.isEmpty())
			titles[it.key()] = t;
	}
	s["titles"] = titles;
	const QJsonObject backdrop = o.value("backdrop").toObject();
	s["backdrop"] = QVariantMap { { "type", Choice(backdrop, "type", kBackdrops, "none") }, { "color", SkinColor(backdrop.value("color"), "accent") },
		{ "strength", Number(backdrop, "strength", 0.6, 0, 1) }, { "kinds", KindList(backdrop.value("kinds")) } };
	const QJsonObject big = o.value("big").toObject();
	s["big"] = QVariantMap { { "kinds", KindList(big.value("kinds")) }, { "scale", Number(big, "scale", 1.15, 1.0, 1.5) } };
	// The count chip (gift ×N, months, a hype train's level): its ground and its text
	const QJsonObject chip = o.value("chip").toObject();
	s["chip"] = QVariantMap { { "color", SkinColor(chip.value("color")) }, { "text", SkinColor(chip.value("text")) } };
	// Room above the card for what stands on it (a crown, a lamp), in drawn px
	s["margin"] = QVariantMap { { "top", Number(o.value("margin").toObject(), "top", 0, 0, 200) } };
	// A screen's scanlines: "auto" is on without a frame of the skin's own, off with one
	const QJsonValue scanlines = o.value("screen").toObject().value("scanlines");
	s["screen"] = QVariantMap { { "scanlines", scanlines.isBool() ? QVariant(scanlines.toBool()) : QVariant(QStringLiteral("auto")) } };
	return s;
}

QVariantMap AlertStyle(const QJsonValue &alerts)
{
	// What a look leaves out, or sets to something this app does not know, stays the app's own
	const QJsonObject o = alerts.toObject();
	QVariantMap style;
	const QString entrance = o.value(QStringLiteral("entrance")).toString();
	style[QStringLiteral("entrance")] = AlertEntrances().contains(entrance) ? entrance : AlertEntrances().first();
	const QString particles = o.value(QStringLiteral("particles")).toString();
	style[QStringLiteral("particles")] = AlertParticles().contains(particles) ? particles : AlertParticles().first();
	QVariantList colors;
	for(const QJsonValue &c : o.value(QStringLiteral("particleColors")).toArray())
	{
		if(IsColor(c) && colors.size() < 4)
			colors.append(c.toString().toLower());
	}
	style[QStringLiteral("particleColors")] = colors;
	auto number = [&o](const char *key, double def, double low, double high) {
		const QJsonValue v = o.value(QLatin1String(key));
		return v.isDouble() ? std::clamp(v.toDouble(), low, high) : def;
	};
	style[QStringLiteral("glow")] = number("glow", 0.5, 0.0, 1.0);
	style[QStringLiteral("speed")] = number("speed", 1.0, 0.6, 1.6);
	style[QStringLiteral("shake")] = o.value(QStringLiteral("shake")).toBool(false);
	QVariantMap kinds;
	const QJsonObject own = o.value(QStringLiteral("kinds")).toObject();
	for(auto it = own.constBegin(); it != own.constEnd(); ++it)
	{
		const QJsonArray three = it.value().toArray();
		if(!AlertKinds().contains(it.key()) || three.size() != 3 || !IsColor(three[0]) || !IsColor(three[1]) || !IsColor(three[2]))
			continue;
		kinds[it.key()] = QVariantList { three[0].toString().toLower(), three[1].toString().toLower(), three[2].toString().toLower() };
	}
	style[QStringLiteral("kinds")] = kinds;
	style[QStringLiteral("skin")] = SkinStyle(o.value(QStringLiteral("skin")));
	return style;
}

static const QStringList &FileNames()
{
	static const QStringList names = [] {
		QStringList n = {
			QStringLiteral("background.jpg"), QStringLiteral("background.png"), QStringLiteral("preview.jpg"), QStringLiteral("preview.png"),
			QStringLiteral("music-starting.ogg"), QStringLiteral("music-starting.flac"), QStringLiteral("music-starting.mp3"),
			QStringLiteral("music-brb.ogg"), QStringLiteral("music-brb.flac"), QStringLiteral("music-brb.mp3"),
			QStringLiteral("music-ending.ogg"), QStringLiteral("music-ending.flac"), QStringLiteral("music-ending.mp3") };
		for(const QString &sound : AlertSounds())
		{
			for(const char *ext : { "ogg", "flac", "mp3" })
				n.append(QStringLiteral("alert-%1.%2").arg(sound, QLatin1String(ext)));
		}
		// The alerts' skin
		n << QStringLiteral("skin-frame.png") << QStringLiteral("skin-medal.png") << QStringLiteral("skin-texture.png") << QStringLiteral("skin-texture.jpg")
		  << QStringLiteral("skin-font.ttf") << QStringLiteral("skin-font.otf") << QStringLiteral("skin-font-licence.txt");
		for(const QString &kind : AlertKinds())
			n.append(QStringLiteral("skin-icon-%1.png").arg(kind));
		for(int i = 1; i <= 8; i++)
			n.append(QStringLiteral("skin-decor-%1.png").arg(i));
		return n;
	}();
	return names;
}

/** The id of a supporter key (16 lowercase hex), or "o-" and 16 lowercase hex for an order's code; else nothing. */
static QString Licensee(const QJsonValue &v)
{
	static const QRegularExpression key_re(QStringLiteral("^(o-)?[0-9a-f]{16}$"));
	return v.isString() && key_re.match(v.toString()).hasMatch() ? v.toString() : QString();
}

/** Terms as plain text: no control characters but line breaks, at most kMaxLicence characters. */
static QString Licence(const QJsonValue &v)
{
	QString out;
	for(const QChar c : v.toString())
	{
		if(c == QLatin1Char('\n') || !(c.category() == QChar::Other_Control || c.category() == QChar::Other_Format))
			out += c;
	}
	return out.trimmed().left(kMaxLicence);
}

/**
 * A file of the alerts' skin: within its size, of its kind (a PNG or JPEG that opens, within its
 * largest side; a TrueType or OpenType font; UTF-8 text). Why not, or "".
 */
static QString SkinFileProblem(const QString &name, const QByteArray &data)
{
	qint64 most = kMaxSkinDecor;
	int side = kMaxSkinDecorSide;
	if(name == QLatin1String("skin-frame.png")) { most = kMaxSkinFrame; side = kMaxSkinFrameSide; }
	else if(name == QLatin1String("skin-medal.png")) { most = kMaxSkinMedal; side = kMaxSkinMedalSide; }
	else if(name.startsWith(QLatin1String("skin-texture."))) { most = kMaxSkinTexture; side = kMaxSkinTextureSide; }
	else if(name.startsWith(QLatin1String("skin-icon-"))) { most = kMaxSkinIcon; side = kMaxSkinIconSide; }
	else if(name.startsWith(QLatin1String("skin-font."))) most = kMaxSkinFont;
	else if(name == QLatin1String("skin-font-licence.txt")) most = kMaxSkinFontLicence;
	if(data.size() > most)
		return QObject::tr("The pack's file %1 is too large.").arg(name);
	if(name.endsWith(QLatin1String(".ttf")))
		return data.startsWith(QByteArray("\x00\x01\x00\x00", 4)) || data.startsWith("true") ? QString()
			: QObject::tr("The pack's font %1 is not a font.").arg(name);
	if(name.endsWith(QLatin1String(".otf")))
		return data.startsWith("OTTO") ? QString() : QObject::tr("The pack's font %1 is not a font.").arg(name);
	if(name.endsWith(QLatin1String(".txt")))
	{
		QStringDecoder utf8(QStringDecoder::Utf8);
		const QString text = utf8.decode(data);
		return utf8.hasError() ? QObject::tr("The pack's file %1 is not text.").arg(name) : QString();
	}
	const bool png = name.endsWith(QLatin1String(".png"));
	if(png ? !data.startsWith("\x89PNG\r\n\x1a\n") : !data.startsWith("\xff\xd8\xff"))
		return QObject::tr("The pack's picture %1 is not what its name says.").arg(name);
	QImage image;
	if(!image.loadFromData(data, png ? "PNG" : "JPG") || image.width() > side || image.height() > side)
		return QObject::tr("The pack's picture %1 cannot be shown, or is larger than %2 × %2.").arg(name).arg(side);
	return QString();
}

/** The bytes start like a file of that kind: Ogg, FLAC, or MP3 (an ID3 tag or an MPEG frame). */
static bool SoundLooksLike(const QString &name, const QByteArray &data)
{
	if(name.endsWith(QLatin1String(".ogg")))
		return data.startsWith("OggS");
	if(name.endsWith(QLatin1String(".flac")))
		return data.startsWith("fLaC");
	if(name.endsWith(QLatin1String(".mp3")))
		return data.startsWith("ID3") || (data.size() >= 2 && static_cast<quint8>(data[0]) == 0xff && (static_cast<quint8>(data[1]) & 0xe0) == 0xe0);
	return false;
}

static bool Text(const QJsonObject &o, const char *key, int most, bool needed, QString &out, QString *error)
{
	const QJsonValue v = o.value(QLatin1String(key));
	if(v.isUndefined() && !needed)
		return true;
	const QString s = v.toString().simplified();
	if(!v.isString() || s.size() > most || (needed && s.isEmpty()))
	{
		if(error)
			*error = QObject::tr("The pack's \"%1\" is missing or too long.").arg(QLatin1String(key));
		return false;
	}
	out = s;
	return true;
}

bool Read(const QByteArray &bytes, Pack &out, QString *error)
{
	auto fail = [error](const QString &why) {
		if(error)
			*error = why;
		return false;
	};
	if(bytes.size() > kMaxPackFile)
		return fail(QObject::tr("This file is too large to be a pack."));
	QJsonParseError parse;
	const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parse);
	const QJsonObject o = doc.object();
	if(parse.error != QJsonParseError::NoError || !doc.isObject() || !o.contains(QStringLiteral("psrptpack")))
		return fail(QObject::tr("This is not a ControlTogether pack (.psrptpack)."));
	if(o.value(QStringLiteral("psrptpack")).toInt() != 1)
		return fail(QObject::tr("This pack is for a newer version of the app."));
	Pack p;
	static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,30}[a-z0-9]$"));
	p.id = o.value(QStringLiteral("id")).toString();
	if(!id_re.match(p.id).hasMatch() || p.id.contains(QStringLiteral("--")))
		return fail(QObject::tr("The pack has no valid id."));
	if(!Text(o, "name", 40, true, p.name, error) || !Text(o, "author", 60, false, p.author, error)
		|| !Text(o, "version", 16, false, p.version, error) || !Text(o, "description", 300, false, p.description, error))
		return false;

	const QJsonObject colors = o.value(QStringLiteral("colors")).toObject();
	for(auto it = colors.constBegin(); it != colors.constEnd(); ++it)
	{
		if(!Roles().contains(it.key()))
			continue; // a role of a later version
		if(!IsColor(it.value()))
			return fail(QObject::tr("The pack's colour \"%1\" is not #rrggbb.").arg(it.key()));
		p.colors.insert(it.key(), it.value().toString().toLower());
	}

	// The alerts' look: never a reason to refuse a pack, what is not known is the app's own
	if(o.value(QStringLiteral("alerts")).isObject())
		p.alerts = AlertStyle(o.value(QStringLiteral("alerts")));

	// Who it was handed to and on what terms: kept as they are when they are what they should be
	p.licensee = Licensee(o.value(QStringLiteral("licensee")));
	p.licence = Licence(o.value(QStringLiteral("licence")));
	// The face on the scenes' headings: likewise never a reason to refuse a pack
	if(o.value(QStringLiteral("typeface")).isObject())
		p.typeface = TypefaceStyle(o.value(QStringLiteral("typeface")));
	p.upright = UprightSpot(o.value(QStringLiteral("upright")));

	const QJsonObject files = o.value(QStringLiteral("files")).toObject();
	for(auto it = files.constBegin(); it != files.constEnd(); ++it)
	{
		const QString name = it.key();
		if(!FileNames().contains(name))
			return fail(QObject::tr("The pack has a file it may not have: %1").arg(name.left(40)));
		const QByteArray encoded = it.value().toString().toLatin1();
		const auto decoded = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
		if(!it.value().isString() || !decoded || decoded.decoded.isEmpty())
			return fail(QObject::tr("The pack's file %1 is damaged.").arg(name));
		const QByteArray data = decoded.decoded;
		const bool picture = name.startsWith(QLatin1String("background.")) || name.startsWith(QLatin1String("preview."));
		const bool alert_sound = name.startsWith(QLatin1String("alert-"));
		const qint64 most = name.startsWith(QLatin1String("background.")) ? kMaxBackground
			: name.startsWith(QLatin1String("preview.")) ? kMaxPreview : alert_sound ? kMaxAlertSound : kMaxMusic;
		if(data.size() > most)
			return fail(QObject::tr("The pack's file %1 is too large.").arg(name));
		if(alert_sound && !SoundLooksLike(name, data))
			return fail(QObject::tr("The pack's sound %1 is not that kind of file.").arg(name));
		if(name.startsWith(QLatin1String("skin-")))
		{
			const QString problem = SkinFileProblem(name, data);
			if(!problem.isEmpty())
				return fail(problem);
		}
		if(picture)
		{
			QImage image;
			if(!image.loadFromData(data, name.endsWith(QLatin1String(".png")) ? "PNG" : "JPG") || image.width() < 320 || image.height() < 180
				|| image.width() > 3840 || image.height() > 2160)
				return fail(QObject::tr("The pack's picture %1 cannot be shown.").arg(name));
		}
		// One background, one preview, one track per scene, one sound per alert sound
		const QString base = name.section(QLatin1Char('.'), 0, 0);
		for(const QString &other : p.files.keys())
		{
			if(other.section(QLatin1Char('.'), 0, 0) == base)
				return fail(QObject::tr("The pack has %1 twice.").arg(base));
		}
		p.files.insert(name, data);
	}
	// A skin's font only together with its licence text: else neither is taken
	const bool font = p.files.contains(QStringLiteral("skin-font.ttf")) || p.files.contains(QStringLiteral("skin-font.otf"));
	if(!font || !p.files.contains(QStringLiteral("skin-font-licence.txt")))
	{
		p.files.remove(QStringLiteral("skin-font.ttf"));
		p.files.remove(QStringLiteral("skin-font.otf"));
		p.files.remove(QStringLiteral("skin-font-licence.txt"));
	}
	out = p;
	return true;
}

QString Folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/scene-packs");
}

static bool Write(const QString &path, const QByteArray &data)
{
	QSaveFile f(path);
	return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

bool Install(const QString &folder, const Pack &pack, QString *error)
{
	const QString dir = folder + QLatin1Char('/') + pack.id;
	QDir(dir).removeRecursively();
	if(!QDir().mkpath(dir))
	{
		if(error)
			*error = QObject::tr("The pack could not be saved.");
		return false;
	}
	QJsonObject meta;
	meta[QStringLiteral("psrptpack")] = 1;
	meta[QStringLiteral("id")] = pack.id;
	meta[QStringLiteral("name")] = pack.name;
	meta[QStringLiteral("author")] = pack.author;
	meta[QStringLiteral("version")] = pack.version;
	meta[QStringLiteral("description")] = pack.description;
	meta[QStringLiteral("colors")] = QJsonObject::fromVariantMap(pack.colors);
	if(!pack.alerts.isEmpty())
		meta[QStringLiteral("alerts")] = QJsonObject::fromVariantMap(pack.alerts);
	if(!pack.licensee.isEmpty())
		meta[QStringLiteral("licensee")] = pack.licensee;
	if(!pack.licence.isEmpty())
		meta[QStringLiteral("licence")] = pack.licence;
	if(!pack.typeface.isEmpty())
		meta[QStringLiteral("typeface")] = QJsonObject::fromVariantMap(pack.typeface);
	if(!pack.upright.isEmpty())
		meta[QStringLiteral("upright")] = QJsonObject::fromVariantMap(pack.upright);
	bool ok = Write(dir + QStringLiteral("/pack.json"), QJsonDocument(meta).toJson(QJsonDocument::Compact));
	for(auto it = pack.files.constBegin(); ok && it != pack.files.constEnd(); ++it)
		ok = FileNames().contains(it.key()) && Write(dir + QLatin1Char('/') + it.key(), it.value());
	if(!ok)
	{
		QDir(dir).removeRecursively();
		if(error)
			*error = QObject::tr("The pack could not be saved.");
	}
	return ok;
}

bool Remove(const QString &folder, const QString &id)
{
	static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,30}[a-z0-9]$"));
	if(!id_re.match(id).hasMatch())
		return false;
	return QDir(folder + QLatin1Char('/') + id).removeRecursively();
}

static QVariantMap Entry(const QString &dir)
{
	QFile f(dir + QStringLiteral("/pack.json"));
	if(!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024)
		return QVariantMap();
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	const QString id = o.value(QStringLiteral("id")).toString();
	if(id.isEmpty() || id != QFileInfo(dir).fileName())
		return QVariantMap();
	QVariantMap m;
	m[QStringLiteral("id")] = id;
	m[QStringLiteral("name")] = o.value(QStringLiteral("name")).toString();
	m[QStringLiteral("author")] = o.value(QStringLiteral("author")).toString();
	m[QStringLiteral("version")] = o.value(QStringLiteral("version")).toString();
	m[QStringLiteral("description")] = o.value(QStringLiteral("description")).toString();
	QVariantMap colors = DefaultColors();
	const QVariantMap own = o.value(QStringLiteral("colors")).toObject().toVariantMap();
	for(auto it = own.constBegin(); it != own.constEnd(); ++it)
	{
		if(Roles().contains(it.key()))
			colors[it.key()] = it.value();
	}
	m[QStringLiteral("colors")] = colors;
	auto first = [&dir](const QStringList &names) {
		for(const QString &n : names)
		{
			if(QFileInfo::exists(dir + QLatin1Char('/') + n))
				return dir + QLatin1Char('/') + n;
		}
		return QString();
	};
	m[QStringLiteral("background")] = first({ QStringLiteral("background.jpg"), QStringLiteral("background.png") });
	m[QStringLiteral("preview")] = first({ QStringLiteral("preview.jpg"), QStringLiteral("preview.png"), QStringLiteral("background.jpg"), QStringLiteral("background.png") });
	m[QStringLiteral("previewUrl")] = m.value(QStringLiteral("preview")).toString().isEmpty() ? QString()
		: QUrl::fromLocalFile(m.value(QStringLiteral("preview")).toString()).toString();
	QVariantMap music;
	for(const QString scene : { QStringLiteral("starting"), QStringLiteral("brb"), QStringLiteral("ending") })
	{
		const QString path = first({ QStringLiteral("music-%1.ogg").arg(scene), QStringLiteral("music-%1.flac").arg(scene), QStringLiteral("music-%1.mp3").arg(scene) });
		if(!path.isEmpty())
			music[scene] = path;
	}
	m[QStringLiteral("music")] = music;
	// The alerts: cleaned again, pack.json is only a file in a folder
	m[QStringLiteral("alerts")] = AlertStyle(o.value(QStringLiteral("alerts")));
	QVariantMap sounds;
	for(const QString &sound : AlertSounds())
	{
		const QString path = first({ QStringLiteral("alert-%1.ogg").arg(sound), QStringLiteral("alert-%1.flac").arg(sound), QStringLiteral("alert-%1.mp3").arg(sound) });
		if(!path.isEmpty())
			sounds[sound] = path;
	}
	m[QStringLiteral("alertSounds")] = sounds;
	m[QStringLiteral("licence")] = Licence(o.value(QStringLiteral("licence")));
	// Whom it was handed to, for FromMembership(); never shown
	m[QStringLiteral("licensee")] = Licensee(o.value(QStringLiteral("licensee")));
	m[QStringLiteral("typeface")] = TypefaceStyle(o.value(QStringLiteral("typeface")));
	m[QStringLiteral("upright")] = UprightSpot(o.value(QStringLiteral("upright")));
	// The alerts' skin: its files where they are, and the size of the pictures that need it
	QVariantMap skin;
	auto put = [&skin, &dir](const char *key, const QString &name) {
		if(QFileInfo::exists(dir + QLatin1Char('/') + name))
			skin[QLatin1String(key)] = dir + QLatin1Char('/') + name;
	};
	put("frame", QStringLiteral("skin-frame.png"));
	put("medal", QStringLiteral("skin-medal.png"));
	put("texture", QStringLiteral("skin-texture.png"));
	put("texture", QStringLiteral("skin-texture.jpg"));
	put("font", QStringLiteral("skin-font.ttf"));
	put("font", QStringLiteral("skin-font.otf"));
	put("fontLicence", QStringLiteral("skin-font-licence.txt"));
	if(!skin.contains(QStringLiteral("fontLicence")))
		skin.remove(QStringLiteral("font"));
	if(skin.contains(QStringLiteral("texture")))
	{
		const QSize size = QImageReader(skin.value(QStringLiteral("texture")).toString()).size();
		skin[QStringLiteral("textureSize")] = QVariantList { size.width(), size.height() };
	}
	QVariantMap icons;
	for(const QString &kind : AlertKinds())
	{
		const QString path = dir + QStringLiteral("/skin-icon-%1.png").arg(kind);
		if(QFileInfo::exists(path))
			icons[kind] = path;
	}
	skin[QStringLiteral("icons")] = icons;
	QVariantMap decor;
	for(int i = 1; i <= 8; i++)
	{
		const QString path = dir + QStringLiteral("/skin-decor-%1.png").arg(i);
		if(!QFileInfo::exists(path))
			continue;
		const QSize size = QImageReader(path).size();
		if(size.isValid())
			decor[QStringLiteral("skin-decor-%1").arg(i)] = QVariantMap { { "path", path }, { "w", size.width() }, { "h", size.height() } };
	}
	skin[QStringLiteral("decor")] = decor;
	m[QStringLiteral("skinFiles")] = skin;
	return m;
}

QVariantList Installed(const QString &folder)
{
	QVariantList out;
	const QStringList dirs = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	for(const QString &d : dirs)
	{
		const QVariantMap m = Entry(folder + QLatin1Char('/') + d);
		if(!m.isEmpty())
			out.append(m);
	}
	std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
		return a.toMap().value(QStringLiteral("name")).toString().localeAwareCompare(b.toMap().value(QStringLiteral("name")).toString()) < 0;
	});
	return out;
}

/** WCAG's contrast of two colours, 1..21. */
static double Contrast(const QString &a, const QString &b)
{
	auto luminance = [](const QColor &c) {
		auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
		return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
	};
	const double x = luminance(QColor(a)), y = luminance(QColor(b));
	return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

/** Text that reads on `ground`: white or the dark ink, whichever has more contrast, at least 4.5:1 (else black or white). */
static QString Readable(const QString &ground, const QString &dark)
{
	const double white = Contrast(ground, QStringLiteral("#ffffff")), ink = Contrast(ground, dark);
	if(std::max(white, ink) >= 4.5)
		return white >= ink ? QStringLiteral("#ffffff") : dark;
	return Contrast(ground, QStringLiteral("#000000")) > white ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
}

/** Between two colours "#rrggbb": t = 0 the first, 1 the second. */
static QString Mix(const QString &a, const QString &b, double t)
{
	const QColor x(a), y(b);
	return QColor::fromRgbF(static_cast<float>(x.redF() + (y.redF() - x.redF()) * t), static_cast<float>(x.greenF() + (y.greenF() - x.greenF()) * t),
		static_cast<float>(x.blueF() + (y.blueF() - x.blueF()) * t)).name();
}

QVariantMap ResolvedAlertStyle(const QVariantMap &look)
{
	const bool on = !look.isEmpty();
	// What the look sets (AlertStyle(), cleaned), the app's own for the rest
	QVariantMap style = AlertStyle(on ? QJsonValue::fromVariant(look.value(QStringLiteral("alerts"))) : QJsonValue());
	style[QStringLiteral("look")] = on;

	// The card's colours by what they colour: with a look its panel, texts and accents; without
	// one exactly the app's own, as the cards were drawn before looks
	const QVariantMap r = on ? look.value(QStringLiteral("colors")).toMap() : DefaultColors();
	auto role = [&r](const char *name) { return r.value(QLatin1String(name)).toString(); };
	QVariantMap card;
	if(on)
	{
		const QString panel = role("panel");
		card["panel"] = panel;
		card["bubble"] = Mix(panel, role("accent"), 0.2);
		card["bubbleTint"] = Mix(panel, QStringLiteral("#f5b942"), 0.14);
		card["faceA"] = Mix(panel, role("accent"), 0.36);
		card["faceB"] = Mix(panel, role("accent"), 0.04);
		card["emblemA"] = Mix(panel, role("ink"), 0.05);
		card["ink"] = role("ink");
		card["letter"] = role("inkSoft");
		card["body"] = role("body");
		card["soft"] = role("soft");
		card["moreInk"] = role("inkSoft");
		card["shade"] = role("shade");
		card["frame"] = QVariantList { role("highlight"), role("accent"), role("accent2"), role("gradA") };
		card["timebar"] = QVariantList { role("highlight"), role("accent"), role("accent2") };
		card["grad"] = QVariantList { role("gradA"), role("gradB") };
		card["times"] = role("accent2");
		card["ring"] = role("gradA");
		// The count chip's text reads on its ground, whatever the look's accent2 is
		card["timesInk"] = Readable(role("accent2"), role("shade"));
	}
	else
	{
		card["panel"] = QStringLiteral("#120f27");
		card["bubble"] = QStringLiteral("#2a2350");
		card["bubbleTint"] = QStringLiteral("#3a2f2a");
		card["faceA"] = QStringLiteral("#3a2a7a");
		card["faceB"] = QStringLiteral("#1a1436");
		card["emblemA"] = QStringLiteral("#1d1838");
		card["ink"] = QStringLiteral("#f3f1ff");
		card["letter"] = QStringLiteral("#efe7ff");
		card["body"] = QStringLiteral("#cfc9ec");
		card["soft"] = QStringLiteral("#b9b4d6");
		card["moreInk"] = QStringLiteral("#e7e4fa");
		card["shade"] = QStringLiteral("#080614");
		card["frame"] = QVariantList { QStringLiteral("#00f2ff"), QStringLiteral("#8c52ff"), QStringLiteral("#f0469b"), QStringLiteral("#f5b942") };
		card["timebar"] = QVariantList { QStringLiteral("#00f2ff"), QStringLiteral("#8c52ff"), QStringLiteral("#f0469b") };
		card["grad"] = QVariantList { QStringLiteral("#a77bff"), QStringLiteral("#f0469b") };
		card["times"] = QStringLiteral("#f0469b");
		card["ring"] = QStringLiteral("#a77bff");
		card["timesInk"] = QStringLiteral("#ffffff");
	}
	style[QStringLiteral("card")] = card;
	// What flies around the cards: the look's own colours, else its accents, else the app's sparkles
	if(style.value(QStringLiteral("particleColors")).toList().isEmpty())
	{
		style[QStringLiteral("particleColors")] = on
			? QVariantList { role("accent"), role("accent2"), role("highlight"), role("gradA") }
			: QVariantList { QStringLiteral("#ffd6e8"), QStringLiteral("#b8f9ff"), QStringLiteral("#efe7ff"), QStringLiteral("#fde4a8") };
	}

	// The skin: its colours as "#rrggbb" ("" stays the layout's own), and the files it has
	QVariantMap skin = style.value(QStringLiteral("skin")).toMap();
	auto color = [&r](const QVariant &v) {
		const QString c = v.toString();
		return Roles().contains(c) ? r.value(c).toString() : c;
	};
	for(const char *key : { "label", "name", "message" })
	{
		QVariantMap t = skin.value(QLatin1String(key)).toMap();
		t["color"] = color(t.value("color"));
		for(const char *part : { "outline", "shadow", "glow" })
		{
			QVariantMap m = t.value(QLatin1String(part)).toMap();
			m["color"] = color(m.value("color"));
			t[QLatin1String(part)] = m;
		}
		QVariantList gradient;
		for(const QVariant &g : t.value("gradient").toList())
			gradient.append(color(g));
		if(t.contains("gradient"))
			t["gradient"] = gradient;
		skin[QLatin1String(key)] = t;
	}
	QVariantMap backdrop = skin.value(QStringLiteral("backdrop")).toMap();
	backdrop["color"] = color(backdrop.value("color"));
	skin[QStringLiteral("backdrop")] = backdrop;
	// The chip: the skin's ground or the card's, the skin's text or one that reads on that ground
	QVariantMap chip = skin.value(QStringLiteral("chip")).toMap();
	const QString chip_ground = chip.value("color").toString().isEmpty() ? card.value("times").toString() : color(chip.value("color"));
	chip["color"] = chip_ground;
	chip["text"] = chip.value("text").toString().isEmpty() ? (on ? Readable(chip_ground, role("shade")) : QStringLiteral("#ffffff"))
		: color(chip.value("text"));
	skin[QStringLiteral("chip")] = chip;

	const QVariantMap files = look.value(QStringLiteral("skinFiles")).toMap();
	const QVariantMap decor_files = files.value(QStringLiteral("decor")).toMap();
	QVariantList decor;
	for(const QVariant &v : skin.value(QStringLiteral("decor")).toList())
	{
		QVariantMap d = v.toMap();
		const QVariantMap file = decor_files.value(d.value("file").toString()).toMap();
		if(file.isEmpty())
			continue; // a decoration whose picture the pack does not have
		d["ratio"] = file.value("w").toDouble() > 0 ? file.value("h").toDouble() / file.value("w").toDouble() : 1.0;
		decor.append(d);
	}
	skin[QStringLiteral("decor")] = decor;
	QVariantMap has;
	has["frame"] = files.contains(QStringLiteral("frame"));
	has["medal"] = files.contains(QStringLiteral("medal"));
	if(files.contains(QStringLiteral("texture")))
	{
		const QVariantList size = files.value(QStringLiteral("textureSize")).toList();
		has["texture"] = QVariantMap { { "name", QFileInfo(files.value(QStringLiteral("texture")).toString()).fileName() },
			{ "w", size.value(0).toInt() }, { "h", size.value(1).toInt() } };
	}
	QVariantList icon_kinds;
	for(const QString &kind : files.value(QStringLiteral("icons")).toMap().keys())
		icon_kinds.append(kind);
	has["icons"] = icon_kinds;
	QVariantMap decor_sizes;
	for(auto it = decor_files.constBegin(); it != decor_files.constEnd(); ++it)
		decor_sizes[it.key()] = QVariantMap { { "w", it.value().toMap().value("w") }, { "h", it.value().toMap().value("h") } };
	has["decor"] = decor_sizes;
	has["font"] = files.contains(QStringLiteral("font"));
	skin[QStringLiteral("files")] = has;
	const bool any_file = has.value("frame").toBool() || has.value("medal").toBool() || has.contains("texture") || !has.value("icons").toList().isEmpty() || !decor_sizes.isEmpty()
		|| has.value("font").toBool();
	skin[QStringLiteral("on")] = on && (skin.value(QStringLiteral("given")).toBool() || any_file);
	// Pictures and the font anew when the look is another or newer
	skin[QStringLiteral("v")] = on ? look.value(QStringLiteral("id")).toString() + QLatin1Char('-') + look.value(QStringLiteral("version")).toString() : QString();
	style[QStringLiteral("skin")] = skin;
	return style;
}

QVariantMap Look(const QString &folder, const QString &id)
{
	if(id.isEmpty() || id.contains(QLatin1Char('/')) || id.contains(QLatin1Char('.')))
		return QVariantMap();
	return Entry(folder + QLatin1Char('/') + id);
}

bool FromMembership(const QVariantMap &look, const QStringList &redeemed)
{
	// A supporter key's id, cleaned as when it was installed: "o-..." (bought) and nothing (a file) are not
	static const QRegularExpression key_re(QStringLiteral("^[0-9a-f]{16}$"));
	const QString id = look.value(QStringLiteral("id")).toString();
	return !id.isEmpty() && key_re.match(look.value(QStringLiteral("licensee")).toString()).hasMatch() && !redeemed.contains(id);
}

bool Usable(const QVariantMap &look, const QStringList &redeemed, bool supporter)
{
	return supporter || !FromMembership(look, redeemed);
}

bool Usable(const QVariantMap &look, const QStringList &redeemed, bool supporter, const QStringList &proven, bool proofs_needed)
{
	if(supporter)
		return true;
	const QString id = look.value(QStringLiteral("id")).toString();
	if(id.isEmpty() || look.value(QStringLiteral("licensee")).toString().isEmpty() || proven.contains(id))
		return true;
	return !proofs_needed && !FromMembership(look, redeemed);
}

} // namespace scenepacks
