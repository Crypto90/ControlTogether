// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "skins.h"

#include <coplay/blob.h>
#include <coplay/skin.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QSvgRenderer>

#include <cmath>

#ifndef PSRPT_SKIN_PUBKEY
#define PSRPT_SKIN_PUBKEY ""
#endif

namespace skins {

namespace {

const QStringList &Shapes()
{
	static const QStringList shapes = { QStringLiteral("ds"), QStringLiteral("ds4"), QStringLiteral("xb") };
	return shapes;
}

const QStringList &Pressable()
{
	static const QStringList names = { QStringLiteral("l2"), QStringLiteral("r2"), QStringLiteral("l1"), QStringLiteral("r1"),
		QStringLiteral("touchpad"), QStringLiteral("share"), QStringLiteral("options"), QStringLiteral("up"), QStringLiteral("down"),
		QStringLiteral("left"), QStringLiteral("right"), QStringLiteral("cross"), QStringLiteral("circle"), QStringLiteral("square"),
		QStringLiteral("triangle"), QStringLiteral("home") };
	return names;
}

const QSet<QString> &Elements()
{
	static const QSet<QString> set = { QStringLiteral("path"), QStringLiteral("rect"), QStringLiteral("circle"), QStringLiteral("ellipse"),
		QStringLiteral("line"), QStringLiteral("polyline"), QStringLiteral("polygon"), QStringLiteral("g"), QStringLiteral("linearGradient"),
		QStringLiteral("radialGradient"), QStringLiteral("stop"), QStringLiteral("pattern") };
	return set;
}

const QSet<QString> &Attributes()
{
	static const QSet<QString> set = { QStringLiteral("id"), QStringLiteral("d"), QStringLiteral("x"), QStringLiteral("y"),
		QStringLiteral("x1"), QStringLiteral("y1"), QStringLiteral("x2"), QStringLiteral("y2"), QStringLiteral("cx"), QStringLiteral("cy"),
		QStringLiteral("r"), QStringLiteral("rx"), QStringLiteral("ry"), QStringLiteral("fx"), QStringLiteral("fy"), QStringLiteral("width"),
		QStringLiteral("height"), QStringLiteral("points"), QStringLiteral("fill"), QStringLiteral("fill-opacity"), QStringLiteral("fill-rule"),
		QStringLiteral("stroke"), QStringLiteral("stroke-width"), QStringLiteral("stroke-opacity"), QStringLiteral("stroke-linecap"),
		QStringLiteral("stroke-linejoin"), QStringLiteral("stroke-dasharray"), QStringLiteral("stroke-dashoffset"),
		QStringLiteral("stroke-miterlimit"), QStringLiteral("opacity"), QStringLiteral("transform"), QStringLiteral("offset"),
		QStringLiteral("stop-color"), QStringLiteral("stop-opacity"), QStringLiteral("gradientUnits"), QStringLiteral("gradientTransform"),
		QStringLiteral("spreadMethod"), QStringLiteral("patternUnits"), QStringLiteral("patternContentUnits"),
		QStringLiteral("patternTransform"), QStringLiteral("shape-rendering") };
	return set;
}

const QRegularExpression &Ref()
{
	static const QRegularExpression re(QStringLiteral("url\\(#([A-Za-z0-9_]+)\\)"));
	return re;
}

const QRegularExpression &Def()
{
	static const QRegularExpression re(QStringLiteral("^<(linearGradient|radialGradient|pattern) id=\"([A-Za-z0-9_]+)\""));
	return re;
}

bool Finite(const QJsonValue &v)
{
	return v.isDouble() && std::isfinite(v.toDouble());
}

/** A number as JavaScript's String() writes it, for the numbers a view box has. */
QString Num(double v)
{
	if(v == std::floor(v) && std::fabs(v) < 1e15)
		return QString::number(static_cast<qint64>(v));
	return QString::number(v, 'g', QLocale::FloatingPointShortest);
}

QString SpriteBody(const QJsonObject &sh, const QString &name)
{
	QJsonValue body;
	if(name == QLatin1String("back") || name == QLatin1String("front") || name == QLatin1String("top"))
		body = sh.value(name);
	else if(name.startsWith(QLatin1String("press.")))
		body = sh.value(QStringLiteral("press")).toObject().value(name.mid(6));
	else if(name == QLatin1String("cap0") || name == QLatin1String("cap1"))
		body = sh.value(QStringLiteral("caps")).toArray().at(name.at(3).digitValue());
	else if(name == QLatin1String("cap0on") || name == QLatin1String("cap1on"))
		body = sh.value(QStringLiteral("capsOn")).toArray().at(name.at(3).digitValue());
	return body.isString() ? body.toString() : QString();
}

} // namespace

QString PublicKey()
{
	return QStringLiteral(PSRPT_SKIN_PUBKEY);
}

QString CheckFragment(const QString &text)
{
	static const QRegularExpression close(QStringLiteral("</([A-Za-z]+)>"));
	static const QRegularExpression open_tag(QStringLiteral("<([A-Za-z]+)"));
	static const QRegularExpression attr(QStringLiteral("([A-Za-z][A-Za-z0-9-]*)=\"([^\"<>&]*)\""));
	static const QRegularExpression value_ok(QStringLiteral("^[A-Za-z0-9 #().,%-]*$"));
	const auto anchored = QRegularExpression::AnchorAtOffsetMatchOption;
	QStringList open;
	qsizetype i = 0;
	const qsizetype n = text.size();
	while(i < n)
	{
		const QChar c = text.at(i);
		if(c == QLatin1Char(' ') || c == QLatin1Char('\n') || c == QLatin1Char('\t') || c == QLatin1Char('\r'))
		{
			i++;
			continue;
		}
		if(c != QLatin1Char('<'))
			return QStringLiteral("text in the drawing");
		QRegularExpressionMatch m = close.match(text, i, QRegularExpression::NormalMatch, anchored);
		if(m.hasMatch())
		{
			if(open.isEmpty() || open.takeLast() != m.captured(1))
				return QStringLiteral("a tag closed out of order");
			i += m.capturedLength(0);
			continue;
		}
		QRegularExpressionMatch tag = open_tag.match(text, i, QRegularExpression::NormalMatch, anchored);
		if(!tag.hasMatch() || !Elements().contains(tag.captured(1)))
			return QStringLiteral("an element skins may not have: ") + (tag.hasMatch() ? tag.captured(1) : text.mid(i, 10));
		i += tag.capturedLength(0);
		for(;;)
		{
			while(i < n && text.at(i) == QLatin1Char(' '))
				i++;
			if(QStringView(text).mid(i).startsWith(QLatin1String("/>")))
			{
				i += 2;
				break;
			}
			if(i < n && text.at(i) == QLatin1Char('>'))
			{
				open.append(tag.captured(1));
				i++;
				break;
			}
			QRegularExpressionMatch a = attr.match(text, i, QRegularExpression::NormalMatch, anchored);
			if(!a.hasMatch())
				return QStringLiteral("a broken attribute in ") + tag.captured(1);
			if(!Attributes().contains(a.captured(1)))
				return QStringLiteral("an attribute skins may not have: ") + a.captured(1);
			const QString value = a.captured(2);
			QString without = value;
			without.remove(Ref());
			if(!value_ok.match(value).hasMatch() || without.contains(QLatin1String("url(")))
				return QStringLiteral("a value skins may not have in ") + a.captured(1);
			i += a.capturedLength(0);
		}
	}
	return open.isEmpty() ? QString() : QStringLiteral("a tag left open");
}

QString CheckSkin(const QJsonObject &skin)
{
	static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,38}[a-z0-9]$"));
	static const QRegularExpression colour_re(QStringLiteral("^#[0-9a-fA-F]{6}$"));
	if(skin.isEmpty())
		return QStringLiteral("not a skin");
	const QJsonValue format = skin.value(QStringLiteral("format"));
	if(!format.isDouble() || format.toDouble() != 1)
		return QStringLiteral("a skin of another format");
	const QJsonValue id = skin.value(QStringLiteral("id"));
	if(!id.isString() || !id_re.match(id.toString()).hasMatch())
		return QStringLiteral("no id");
	const QJsonValue name = skin.value(QStringLiteral("name"));
	if(!name.isString() || name.toString().isEmpty() || name.toString().size() > 40)
		return QStringLiteral("no name");
	const QJsonValue version = skin.value(QStringLiteral("version"));
	if(!Finite(version) || version.toDouble() != std::floor(version.toDouble()) || version.toDouble() < 1)
		return QStringLiteral("no version");
	const QJsonValue press = skin.value(QStringLiteral("press"));
	if(!press.isString() || !colour_re.match(press.toString()).hasMatch())
		return QStringLiteral("no press colour");
	if(!skin.value(QStringLiteral("shapes")).isObject())
		return QStringLiteral("no shapes");
	const QJsonObject shapes = skin.value(QStringLiteral("shapes")).toObject();
	for(const QString &sid : Shapes())
	{
		if(!shapes.value(sid).isObject())
			return QStringLiteral("no ") + sid + QStringLiteral(" shape");
		const QJsonObject sh = shapes.value(sid).toObject();
		const QJsonArray vb = sh.value(QStringLiteral("vb")).toArray();
		if(!sh.value(QStringLiteral("vb")).isArray() || vb.size() != 4 || !Finite(vb[0]) || !Finite(vb[1]) || !Finite(vb[2]) || !Finite(vb[3])
			|| vb[2].toDouble() <= 0 || vb[3].toDouble() <= 0)
			return sid + QStringLiteral(": no view box");
		if(!sh.value(QStringLiteral("defs")).isArray())
			return sid + QStringLiteral(": no defs");
		const QJsonArray defs = sh.value(QStringLiteral("defs")).toArray();
		for(const QJsonValue &def : defs)
		{
			if(!def.isString() || !Def().match(def.toString()).hasMatch())
				return sid + QStringLiteral(": a def without an id");
		}
		const QJsonArray caps = sh.value(QStringLiteral("caps")).toArray(), caps_on = sh.value(QStringLiteral("capsOn")).toArray();
		if(!sh.value(QStringLiteral("caps")).isArray() || caps.size() != 2 || !sh.value(QStringLiteral("capsOn")).isArray() || caps_on.size() != 2)
			return sid + QStringLiteral(": no stick caps");
		const QJsonArray sticks = sh.value(QStringLiteral("sticks")).toArray();
		bool sticks_ok = sh.value(QStringLiteral("sticks")).isArray() && sticks.size() == 2;
		for(const QJsonValue &p : sticks)
			sticks_ok = sticks_ok && p.isArray() && p.toArray().size() == 2 && Finite(p.toArray()[0]) && Finite(p.toArray()[1]);
		if(!sticks_ok)
			return sid + QStringLiteral(": no sticks");
		const QJsonValue travel = sh.value(QStringLiteral("travel"));
		if(!Finite(travel) || travel.toDouble() < 0 || travel.toDouble() > 100)
			return sid + QStringLiteral(": no travel");
		if(!sh.value(QStringLiteral("press")).isObject())
			return sid + QStringLiteral(": no presses");
		const QJsonObject presses = sh.value(QStringLiteral("press")).toObject();
		for(auto it = presses.constBegin(); it != presses.constEnd(); ++it)
		{
			if(!Pressable().contains(it.key()))
				return sid + QStringLiteral(": a press of nothing: ") + it.key();
		}
		QList<QJsonValue> pieces = { sh.value(QStringLiteral("back")), sh.value(QStringLiteral("front")),
			sh.contains(QStringLiteral("top")) ? sh.value(QStringLiteral("top")) : QJsonValue(QString()) };
		for(const QJsonValue &v : defs)
			pieces.append(v);
		for(const QJsonValue &v : caps)
			pieces.append(v);
		for(const QJsonValue &v : caps_on)
			pieces.append(v);
		for(auto it = presses.constBegin(); it != presses.constEnd(); ++it)
			pieces.append(it.value());
		for(const QJsonValue &piece : pieces)
		{
			if(!piece.isString())
				return sid + QStringLiteral(": not text");
			const QString why = CheckFragment(piece.toString());
			if(!why.isEmpty())
				return sid + QStringLiteral(": ") + why;
		}
	}
	return QString();
}

QStringList SpriteNames(const QJsonObject &skin, const QString &shape)
{
	const QJsonObject sh = skin.value(QStringLiteral("shapes")).toObject().value(shape).toObject();
	QStringList order = { QStringLiteral("back"), QStringLiteral("press.l2"), QStringLiteral("press.r2"), QStringLiteral("press.l1"),
		QStringLiteral("press.r1"), QStringLiteral("front"), QStringLiteral("press.touchpad"), QStringLiteral("press.share"),
		QStringLiteral("press.options"), QStringLiteral("press.up"), QStringLiteral("press.down"), QStringLiteral("press.left"),
		QStringLiteral("press.right"), QStringLiteral("press.cross"), QStringLiteral("press.circle"), QStringLiteral("press.square"),
		QStringLiteral("press.triangle"), QStringLiteral("press.home"), QStringLiteral("cap0"), QStringLiteral("cap0on"),
		QStringLiteral("cap1"), QStringLiteral("cap1on"), QStringLiteral("top") };
	QStringList out;
	for(const QString &name : order)
	{
		if(!SpriteBody(sh, name).isEmpty())
			out.append(name);
	}
	return out;
}

QString SpriteSvg(const QJsonObject &skin, const QString &shape, const QString &name)
{
	const QJsonObject shapes = skin.value(QStringLiteral("shapes")).toObject();
	if(!shapes.value(shape).isObject())
		return QString();
	const QJsonObject sh = shapes.value(shape).toObject();
	const QString body = SpriteBody(sh, name);
	if(body.isEmpty())
		return QString();
	QSet<QString> want;
	for(const QRegularExpressionMatch &m : Ref().globalMatch(body))
		want.insert(m.captured(1));
	const QJsonArray defs = sh.value(QStringLiteral("defs")).toArray();
	QStringList ids;
	for(const QJsonValue &def : defs)
		ids.append(Def().match(def.toString()).captured(2));
	// Defs use defs: follow them until nothing more is added
	for(bool changed = true; changed;)
	{
		changed = false;
		for(qsizetype k = 0; k < defs.size(); k++)
		{
			if(!want.contains(ids[k]))
				continue;
			for(const QRegularExpressionMatch &m : Ref().globalMatch(defs[k].toString()))
			{
				if(!want.contains(m.captured(1)))
				{
					want.insert(m.captured(1));
					changed = true;
				}
			}
		}
	}
	QString out = QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"");
	const QJsonArray vb = sh.value(QStringLiteral("vb")).toArray();
	for(qsizetype k = 0; k < vb.size(); k++)
		out += (k ? QStringLiteral(" ") : QString()) + Num(vb[k].toDouble());
	out += QStringLiteral("\"><defs>");
	for(qsizetype k = 0; k < defs.size(); k++)
	{
		if(want.contains(ids[k]))
			out += defs[k].toString();
	}
	return out + QStringLiteral("</defs>") + body + QStringLiteral("</svg>");
}

QString ReadSkinFile(const QByteArray &file, const QString &public_key, QJsonObject *out)
{
	if(public_key.isEmpty())
		return QStringLiteral("this build knows no controller skins");
	const std::vector<uint8_t> bytes(file.constBegin(), file.constEnd());
	const coplay::SkinCheck check = coplay::CheckSkinFile(bytes, public_key.toStdString());
	if(check != coplay::SkinCheck::Valid)
		return QString::fromLatin1(coplay::SkinCheckText(check));
	const QByteArray body = file.mid(static_cast<qsizetype>(coplay::kSkinHeaderSize));
	const uint32_t length = (static_cast<uint32_t>(static_cast<uint8_t>(body[0])) << 24) | (static_cast<uint32_t>(static_cast<uint8_t>(body[1])) << 16)
		| (static_cast<uint32_t>(static_cast<uint8_t>(body[2])) << 8) | static_cast<uint8_t>(body[3]);
	const QByteArray json = qUncompress(body);
	if(json.isEmpty() || static_cast<uint32_t>(json.size()) != length)
		return QStringLiteral("this skin is damaged");
	QJsonParseError error;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
	if(error.error != QJsonParseError::NoError || !doc.isObject())
		return QStringLiteral("this skin is damaged");
	const QString why = CheckSkin(doc.object());
	if(!why.isEmpty())
		return QStringLiteral("this skin is damaged: ") + why;
	if(out)
		*out = doc.object();
	return QString();
}

QString ShapeForController(int kind)
{
	// coplay's ControllerKind (protocol.h): 1 DualSense, 2 Xbox, 3 another, 4 DualShock 4
	return kind == 4 ? QStringLiteral("ds4") : kind == 2 ? QStringLiteral("xb") : QStringLiteral("ds");
}

QImage Render(const QString &svg, const QSize &size)
{
	QImage image(size.isValid() && !size.isEmpty() ? size : QSize(160, 130), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	QSvgRenderer renderer(svg.toUtf8());
	if(!renderer.isValid())
		return image;
	const QRectF box = renderer.viewBoxF();
	QRectF target(QPointF(0, 0), QSizeF(image.size()));
	if(box.width() > 0 && box.height() > 0)
	{
		const double scale = std::min(target.width() / box.width(), target.height() / box.height());
		const QSizeF drawn(box.width() * scale, box.height() * scale);
		target = QRectF(QPointF((target.width() - drawn.width()) / 2, (target.height() - drawn.height()) / 2), drawn);
	}
	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing);
	renderer.render(&painter, target);
	return image;
}

Store &Store::Instance()
{
	static Store store;
	return store;
}

QString Store::IdOf(const QByteArray &file)
{
	const std::vector<uint8_t> bytes(file.constBegin(), file.constEnd());
	const coplay::BlobRef ref = coplay::MakeBlobRef(bytes);
	if(!ref.Valid())
		return QString();
	return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(ref.hash.data()), static_cast<qsizetype>(ref.hash.size())).toHex());
}

void Store::SetPublicKey(const QString &key)
{
	QMutexLocker locker(&mutex);
	public_key = key;
	key_set = true;
}

QString Store::Add(const QByteArray &file, QString *error)
{
	const QString id = IdOf(file);
	{
		QMutexLocker locker(&mutex);
		if(!id.isEmpty() && parsed.contains(id))
			return id;
	}
	QString key;
	{
		QMutexLocker locker(&mutex);
		key = key_set ? public_key : PublicKey();
	}
	QJsonObject skin;
	const QString why = id.isEmpty() ? QStringLiteral("this is not a controller skin") : ReadSkinFile(file, key, &skin);
	if(!why.isEmpty())
	{
		if(error)
			*error = why;
		return QString();
	}
	QMutexLocker locker(&mutex);
	files.insert(id, file);
	parsed.insert(id, skin);
	return id;
}

bool Store::Has(const QString &id)
{
	QMutexLocker locker(&mutex);
	return parsed.contains(id);
}

QByteArray Store::File(const QString &id)
{
	QMutexLocker locker(&mutex);
	return files.value(id);
}

QJsonObject Store::Skin(const QString &id)
{
	QMutexLocker locker(&mutex);
	return parsed.value(id);
}

QString Store::Sprite(const QString &id, const QString &shape, const QString &name)
{
	const QString key = id + QLatin1Char('/') + shape + QLatin1Char('/') + name;
	QJsonObject skin;
	{
		QMutexLocker locker(&mutex);
		auto it = sprites.constFind(key);
		if(it != sprites.constEnd())
			return it.value();
		skin = parsed.value(id);
	}
	if(skin.isEmpty())
		return QString();
	const QString svg = SpriteSvg(skin, shape, name);
	QMutexLocker locker(&mutex);
	sprites.insert(key, svg);
	return svg;
}

QVariantMap Store::Describe(const QString &id)
{
	const QJsonObject skin = Skin(id);
	QVariantMap out;
	if(skin.isEmpty())
		return out;
	out[QStringLiteral("id")] = id;
	out[QStringLiteral("skin")] = skin.value(QStringLiteral("id")).toString();
	out[QStringLiteral("name")] = skin.value(QStringLiteral("name")).toString();
	out[QStringLiteral("press")] = skin.value(QStringLiteral("press")).toString();
	QVariantMap shapes;
	const QJsonObject all = skin.value(QStringLiteral("shapes")).toObject();
	for(const QString &sid : Shapes())
	{
		const QJsonObject sh = all.value(sid).toObject();
		QVariantMap m;
		m[QStringLiteral("sprites")] = SpriteNames(skin, sid);
		m[QStringLiteral("vb")] = sh.value(QStringLiteral("vb")).toArray().toVariantList();
		m[QStringLiteral("sticks")] = sh.value(QStringLiteral("sticks")).toArray().toVariantList();
		m[QStringLiteral("travel")] = sh.value(QStringLiteral("travel")).toDouble();
		shapes[sid] = m;
	}
	out[QStringLiteral("shapes")] = shapes;
	return out;
}

} // namespace skins
