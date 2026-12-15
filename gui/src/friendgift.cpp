// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "friendgift.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

namespace friendgift {

namespace {

const QRegularExpression &WhatRe()
{
	static const QRegularExpression re(QStringLiteral("^(?:(?:skin|look|lookskin|match):[a-z0-9][a-z0-9-]{0,39}|four|year)$"));
	return re;
}

const QRegularExpression &CodeRe()
{
	static const QRegularExpression re(QStringLiteral("^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$"));
	return re;
}

/** At most max bytes of UTF-8, never inside a character. */
QString Cut(const QString &text, int max)
{
	QByteArray data = text.toUtf8();
	if(data.size() <= max)
		return text;
	int end = max;
	while(end > 0 && (static_cast<unsigned char>(data[end]) & 0xc0) == 0x80)
		end--;
	return QString::fromUtf8(data.left(end));
}

/** Runs of control characters (but line breaks, when kept) as one space, trimmed. */
QString Plain(const QString &text, bool keepLines)
{
	static const QRegularExpression all(QStringLiteral("[\\x{0000}-\\x{001f}\\x{007f}]+"));
	static const QRegularExpression lines(QStringLiteral("[\\x{0000}-\\x{0009}\\x{000b}-\\x{001f}\\x{007f}]+"));
	QString out = text;
	out.replace(keepLines ? lines : all, QStringLiteral(" "));
	return out.trimmed();
}

QStringList Strings(const QJsonValue &v)
{
	QStringList out;
	for(const QJsonValue &x : v.toArray())
		if(x.isString())
			out.append(x.toString());
	return out;
}

/** An integer of JSON, or -1 for anything else (a fraction, a string, nothing). */
int Int(const QJsonValue &v)
{
	if(!v.isDouble())
		return -1;
	double d = v.toDouble();
	return d == static_cast<double>(static_cast<long long>(d)) && d >= 0 && d < 1e9 ? static_cast<int>(d) : -1;
}

}

QString NormalCode(const QString &text)
{
	static const QRegularExpression gaps(QStringLiteral("[\\s-]+"));
	static const QRegularExpression plainRe(QStringLiteral("^[2-9A-HJ-NP-Z]{16}$"));
	QString plain = text.left(64);
	plain.remove(gaps);
	plain = plain.toUpper();
	if(!plainRe.match(plain).hasMatch())
		return QString();
	return plain.mid(0, 4) + '-' + plain.mid(4, 4) + '-' + plain.mid(8, 4) + '-' + plain.mid(12, 4);
}

QString CodeIn(const QString &text)
{
	static const QRegularExpression re(QStringLiteral(
		"(?:^|[^0-9A-Z])([2-9A-HJ-NP-Z]{4}[\\s-]?[2-9A-HJ-NP-Z]{4}[\\s-]?[2-9A-HJ-NP-Z]{4}[\\s-]?[2-9A-HJ-NP-Z]{4})(?![0-9A-Z])"));
	auto m = re.match(text.left(20000).toUpper());
	return m.hasMatch() ? NormalCode(m.captured(1)) : QString();
}

QString KindOf(const QString &what)
{
	return WhatRe().match(what).hasMatch() ? what.section(':', 0, 0) : QString();
}

QString IdOf(const QString &what)
{
	return WhatRe().match(what).hasMatch() && what.contains(':') ? what.section(':', 1) : QString();
}

QString KofiUrl(const QString &what, const QString &kofi)
{
	static const QRegularExpression item(QStringLiteral("^[0-9a-fA-F]{6,20}$"));
	QString kind = KindOf(what);
	if(kind == QLatin1String("four"))
		return QStringLiteral("https://ko-fi.com/s/") + KofiFour;
	if(kind == QLatin1String("year"))
		return QStringLiteral("https://ko-fi.com/s/") + KofiYear;
	return item.match(kofi).hasMatch() ? QStringLiteral("https://ko-fi.com/s/") + kofi : KofiShop;
}

QString LineOf(const QString &what)
{
	QString kind = KindOf(what);
	if(kind == QLatin1String("skin"))
		return QStringLiteral("A controller skin, theirs for good");
	if(kind == QLatin1String("look"))
		return QStringLiteral("A look for their stream");
	if(kind == QLatin1String("lookskin"))
		return QStringLiteral("A look with its controller skin");
	if(kind == QLatin1String("match"))
		return QStringLiteral("Matching controller skins, to match with you");
	if(kind == QLatin1String("four"))
		return QStringLiteral("Any 4 controller skins of their choice");
	if(kind == QLatin1String("year"))
		return QStringLiteral("Every look and every skin for a year, new ones too");
	return QString();
}

QString PriceOf(const QString &what, int of)
{
	QString kind = KindOf(what);
	if(kind == QLatin1String("match"))
		return of == 4 ? QStringLiteral("9 €") : QStringLiteral("5 €");
	if(kind == QLatin1String("lookskin"))
		return QStringLiteral("5 €");
	if(kind == QLatin1String("four"))
		return QStringLiteral("9 €");
	if(kind == QLatin1String("year"))
		return QStringLiteral("40 €");
	return kind.isEmpty() ? QString() : QStringLiteral("3 €");
}

QVariantList Catalogue(const QVariantList &looks, const QVariantList &skins)
{
	auto entry = [](const QString &what, const QString &name, const QString &kofi) {
		return QVariantMap{{"what", what}, {"name", name}, {"line", LineOf(what)}, {"price", PriceOf(what)}, {"kofi", kofi}};
	};
	QVariantList out{entry(QStringLiteral("year"), QStringLiteral("A year as a supporter"), KofiYear),
		entry(QStringLiteral("four"), QStringLiteral("Any 4 controller skins"), KofiFour)};
	// A set: its item brings a code for each friend; one of them goes as the gift
	QSet<QString> sets;
	for(const QVariant &v : skins)
	{
		QVariantMap s = v.toMap();
		QString set = s.value("set").toString(), kofi = s.value("setKofi").toString();
		int of = s.value("setOf").toInt();
		if(set.isEmpty() || sets.contains(set) || !WhatRe().match(QStringLiteral("match:") + set).hasMatch() || kofi.isEmpty() || (of != 2 && of != 4))
			continue;
		sets.insert(set);
		QString name = s.value("setName").toString();
		QVariantMap e{{"what", QStringLiteral("match:") + set}, {"name", name.isEmpty() ? set : name},
			{"line", of == 4 ? QStringLiteral("Matching skins for your group of four") : QStringLiteral("Matching skins for the two of you")},
			{"price", PriceOf(QStringLiteral("match:") + set, of)}, {"kofi", kofi}, {"of", of}};
		out.append(e);
	}
	QHash<QString, QVariantMap> skinOfLook;
	for(const QVariant &v : skins)
	{
		QVariantMap s = v.toMap();
		if(!s.value("look").toString().isEmpty())
			skinOfLook.insert(s.value("look").toString(), s);
	}
	for(const QVariant &v : looks)
	{
		QVariantMap l = v.toMap();
		QString id = l.value("id").toString(), name = l.value("name").toString(), kofi = l.value("kofi").toString();
		if(!WhatRe().match(QStringLiteral("look:") + id).hasMatch() || name.isEmpty() || kofi.isEmpty())
			continue;
		QVariantMap e = entry(QStringLiteral("look:") + id, name, kofi);
		e.insert("look", id);
		out.append(e);
		auto s = skinOfLook.constFind(id);
		if(s != skinOfLook.constEnd() && WhatRe().match(QStringLiteral("skin:") + s->value("id").toString()).hasMatch())
		{
			// One name for a look's whole set (its skin is called as the look): the name once, then the two types
			QVariantMap both = entry(QStringLiteral("lookskin:") + id, name + QStringLiteral(" look with controller skin"), kofi);
			both.insert("look", id);
			both.insert("skin", s->value("id"));
			out.append(both);
		}
	}
	for(const QVariant &v : skins)
	{
		QVariantMap s = v.toMap();
		QString id = s.value("id").toString(), name = s.value("name").toString(), kofi = s.value("kofi").toString();
		if(!WhatRe().match(QStringLiteral("skin:") + id).hasMatch() || name.isEmpty() || kofi.isEmpty())
			continue;
		QVariantMap e = entry(QStringLiteral("skin:") + id, name, kofi);
		e.insert("skin", id);
		out.append(e);
	}
	return out;
}

QString Fits(const QString &what, const QJsonObject &peek)
{
	if(peek.value("ok") != QJsonValue(true))
		return QString();
	QStringList looks = Strings(peek.value("looks")), skins = Strings(peek.value("skins"));
	int credits = qMax(0, Int(peek.value("skin_credits")));
	QString kind = KindOf(what), id = IdOf(what);
	bool holds = false;
	if(kind == QLatin1String("skin"))
		holds = skins.contains(id);
	else if(kind == QLatin1String("look"))
		holds = looks.contains(id);
	else if(kind == QLatin1String("lookskin"))
		holds = looks.contains(id) && !skins.isEmpty(); // offered only once its skin is out, so a 5 € code names it
	else if(kind == QLatin1String("match"))
		holds = peek.value("set") == QJsonValue(id) && !skins.isEmpty(); // one of a set's codes: the server names its set
	else if(kind == QLatin1String("four"))
		holds = credits + skins.size() >= 4 && looks.isEmpty();
	else if(kind == QLatin1String("year"))
		holds = peek.value("member").isString() && !peek.value("member").toString().isEmpty();
	else
		return QString();
	if(!holds)
		return QStringLiteral("other");
	return Int(peek.value("used")) > 0 ? QStringLiteral("used") : QStringLiteral("ok");
}

QString WhatOfPeek(const QJsonObject &peek)
{
	if(peek.value("ok") != QJsonValue(true))
		return QString();
	QStringList looks = Strings(peek.value("looks")), skins = Strings(peek.value("skins"));
	int credits = qMax(0, Int(peek.value("skin_credits")));
	if(peek.value("member").isString() && !peek.value("member").toString().isEmpty())
		return QStringLiteral("year");
	if(peek.value("set").isString() && WhatRe().match(QStringLiteral("match:") + peek.value("set").toString()).hasMatch() && looks.isEmpty() && !credits)
		return QStringLiteral("match:") + peek.value("set").toString();
	if(looks.size() == 1 && skins.size() <= 1 && !credits)
		return (skins.isEmpty() ? QStringLiteral("look:") : QStringLiteral("lookskin:")) + looks.first();
	if(looks.isEmpty() && skins.size() == 1 && !credits)
		return QStringLiteral("skin:") + skins.first();
	if(looks.isEmpty() && credits + skins.size() == 4)
		return QStringLiteral("four");
	return QString();
}

QJsonObject CleanGift(const QJsonValue &value)
{
	if(!value.isObject())
		return {};
	QJsonObject g = value.toObject();
	if(Int(g.value("v")) != 1 || !g.value("code").isString() || !g.value("what").isString())
		return {};
	QString code = g.value("code").toString(), what = g.value("what").toString();
	if(!CodeRe().match(code).hasMatch() || !WhatRe().match(what).hasMatch())
		return {};
	QString design = g.value("design").toString();
	if(design != QLatin1String("winter") && design != QLatin1String("ginger") && design != QLatin1String("neon"))
		design = QStringLiteral("winter");
	return QJsonObject{{"v", 1}, {"code", code}, {"what", what},
		{"name", g.value("name").isString() ? Cut(Plain(g.value("name").toString(), false), NameBytes) : QString()},
		{"design", design},
		{"note", g.value("note").isString() ? Cut(Plain(g.value("note").toString(), true), NoteBytes) : QString()}};
}

QString GiftText(const QJsonObject &gift)
{
	QString name = gift.value("name").toString();
	if(name.isEmpty())
		name = LineOf(gift.value("what").toString());
	QStringList lines{QStringLiteral("🎁 A gift for you: ") + name, QStringLiteral("Your code: ") + gift.value("code").toString(),
		QStringLiteral("Redeem it in ControlTogether: Settings › Controller skins › Bought on Ko-fi.")};
	if(!gift.value("note").toString().isEmpty())
		lines << QString() << gift.value("note").toString();
	return lines.join('\n');
}

QString CleanOpened(const QJsonValue &v)
{
	QString s = v.toString();
	return v.isString() && !s.isEmpty() && s.size() <= 64 ? s : QString();
}

}
