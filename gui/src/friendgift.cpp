// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "friendgift.h"

#include <algorithm>

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

namespace friendgift {

namespace {

const QRegularExpression &WhatRe()
{
	// A look's full set (set:<look>) and a look's single pieces: its nameplate, emote pack and entrance;
	// a set of matching skins (match:<set>); a membership for so many months (member:<tier>-<months>, since 1.3.9)
	static const QRegularExpression re(QStringLiteral("^(?:(?:skin|look|lookskin|set|plate|emotes|entrance|match):[a-z0-9][a-z0-9-]{0,39}"
		"|member:(?:supporter|streamer|venue)-(?:[1-9]|1[0-9]|2[0-4])|four|year)$"));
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

QString MemberTier(const QString &what)
{
	if(what == QLatin1String("year"))
		return QStringLiteral("supporter");
	return KindOf(what) == QLatin1String("member") ? IdOf(what).section('-', 0, 0) : QString();
}

QString MonthsWords(int months)
{
	return months == 12 ? QStringLiteral("1 year") : months == 1 ? QStringLiteral("1 month") : QStringLiteral("%1 months").arg(months);
}

/** What a code's membership is as a gift, from the server's peek (no days: an older server's year). */
static QString MemberWhat(const QJsonObject &peek)
{
	const QString member = peek.value("member").toString();
	if(member.isEmpty())
		return QString();
	static const QRegularExpression other(QStringLiteral("[^a-z0-9]"));
	QString tier = member.toLower().remove(other);
	const int days = peek.value("member_days").isDouble() ? peek.value("member_days").toInt() : 0;
	if(days < 1)
		return QStringLiteral("year");
	// The days the shop gives for so many months (PSRPT_KOFI_MEMBER_ITEMS on the website)
	static const QHash<int, int> known{{31, 1}, {93, 3}, {186, 6}, {365, 12}};
	const int months = known.value(days, qBound(1, qRound(days / 30.4), 24));
	if(tier != QLatin1String("streamer") && tier != QLatin1String("venue"))
		tier = QStringLiteral("supporter");
	return tier == QLatin1String("supporter") && months == 12 ? QStringLiteral("year") : QStringLiteral("member:%1-%2").arg(tier).arg(months);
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
	if(kind == QLatin1String("member"))
	{
		const QString tier = MemberTier(what);
		return tier == QLatin1String("streamer") ? QStringLiteral("Everything in Supporter, and a look made just for them")
			: tier == QLatin1String("venue") ? QStringLiteral("Everything in Supporter, for up to 4 consoles")
			: QStringLiteral("Every look and every skin while it runs, new ones too");
	}
	if(kind == QLatin1String("set"))
		return QStringLiteral("The whole set: look, controller skin, nameplate, emotes and entrance");
	if(kind == QLatin1String("plate"))
		return QStringLiteral("A nameplate round their picture and name");
	if(kind == QLatin1String("emotes"))
		return QStringLiteral("8 emotes to send in every session");
	if(kind == QLatin1String("entrance"))
		return QStringLiteral("An entrance as they join a session");
	return QString();
}

QString PriceOf(const QString &what, int of)
{
	QString kind = KindOf(what);
	if(kind == QLatin1String("match"))
		return of == 4 ? QStringLiteral("9 €") : QStringLiteral("5 €");
	if(kind == QLatin1String("lookskin"))
		return QStringLiteral("5 €");
	if(kind == QLatin1String("four") || kind == QLatin1String("set"))
		return QStringLiteral("9 €");
	if(kind == QLatin1String("plate") || kind == QLatin1String("emotes") || kind == QLatin1String("entrance"))
		return QStringLiteral("2 €");
	if(kind == QLatin1String("year"))
		return QStringLiteral("40 €");
	if(kind == QLatin1String("member"))
		return QString(); // the server's list has it
	return kind.isEmpty() ? QString() : QStringLiteral("3 €");
}

QVariantList Catalogue(const QVariantList &looks, const QVariantList &skins, const QVariantList &pieces, const QVariantList &memberships)
{
	auto entry = [](const QString &what, const QString &name, const QString &kofi) {
		return QVariantMap{{"what", what}, {"name", name}, {"line", LineOf(what)}, {"price", PriceOf(what)}, {"kofi", kofi}};
	};
	QVariantList out{entry(QStringLiteral("year"), QStringLiteral("A year as a supporter"), KofiYear),
		entry(QStringLiteral("four"), QStringLiteral("Any 4 controller skins"), KofiFour)};
	// Each tier of membership for each of its lengths, with the server's prices; Supporter for twelve months is the year
	QSet<QString> lengths;
	for(const QVariant &v : memberships)
	{
		const QVariantMap m = v.toMap();
		const QString tier = m.value("tier").toString(), kofi = m.value("kofi").toString();
		for(const QVariant &w : m.value("lengths").toList())
		{
			const QVariantMap l = w.toMap();
			const int months = l.value("months").toInt();
			const QString what = QStringLiteral("member:%1-%2").arg(tier).arg(months), price = l.value("price").toString();
			if(kofi.isEmpty() || price.isEmpty() || !WhatRe().match(what).hasMatch() || what == QLatin1String("member:supporter-12") || lengths.contains(what))
				continue;
			lengths.insert(what);
			out.append(QVariantMap{{"what", what}, {"name", tier.left(1).toUpper() + tier.mid(1) + QStringLiteral(", ") + MonthsWords(months)},
				{"line", LineOf(what)}, {"price", price}, {"kofi", kofi}, {"option", MonthsWords(months)}});
		}
	}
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
	QHash<QString, QVariantMap> skinById;
	for(const QVariant &v : skins)
	{
		QVariantMap s = v.toMap();
		skinById.insert(s.value("id").toString(), s);
		if(!s.value("look").toString().isEmpty())
			skinOfLook.insert(s.value("look").toString(), s);
	}
	// A look made for a skin that is not its own (out before it, or a matching one) names it: its item sells them together
	for(const QVariant &v : looks)
	{
		const QVariantMap l = v.toMap();
		const QString skin = l.value("skin").toString();
		if(!skin.isEmpty() && skinById.contains(skin) && !skinOfLook.contains(l.value("id").toString()))
			skinOfLook.insert(l.value("id").toString(), skinById.value(skin));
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
			both.insert("option", QStringLiteral("With its controller skin"));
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
		// A look's own skin names its look: as new as the look on the shop's shelf (skins have no day of their own)
		const QString look = s.value("look").toString();
		if(!look.isEmpty() && WhatRe().match(QStringLiteral("look:") + look).hasMatch())
			e.insert("look", look);
		out.append(e);
	}
	// A look's own pieces as the app knows them ({kind: plate | emotes | entrance, id, name, look, kofi, earned}): each
	// a gift of its own (on its own item, else its look's), and a look whose emote pack is out has its whole set too
	static const QHash<QString, QString> words{{QStringLiteral("plate"), QStringLiteral("nameplate")},
		{QStringLiteral("emotes"), QStringLiteral("emotes")}, {QStringLiteral("entrance"), QStringLiteral("entrance")}};
	// The option of the look's Ko-fi item a piece is bought as (PSRPT_KOFI_SET_OPTIONS on the website)
	static const QHash<QString, QString> options{{QStringLiteral("plate"), QStringLiteral("Nameplate")},
		{QStringLiteral("emotes"), QStringLiteral("Emote pack")}, {QStringLiteral("entrance"), QStringLiteral("Entrance")}};
	QHash<QString, QVariantMap> lookOf;
	QStringList lookOrder;
	for(const QVariant &v : looks)
	{
		QVariantMap l = v.toMap();
		QString id = l.value("id").toString();
		if(WhatRe().match(QStringLiteral("look:") + id).hasMatch() && !l.value("name").toString().isEmpty()
			&& !l.value("kofi").toString().isEmpty() && !l.value("earned").toBool())
		{
			lookOf.insert(id, l);
			lookOrder.append(id);
		}
	}
	QList<QVariantMap> own;
	for(const QVariant &v : pieces)
	{
		QVariantMap p = v.toMap();
		QString kind = p.value("kind").toString(), id = p.value("id").toString();
		if(words.contains(kind) && WhatRe().match(kind + ':' + id).hasMatch() && id != QLatin1String("kindred")
			&& !p.value("earned").toBool() && !p.value("name").toString().isEmpty())
			own.append(p);
	}
	for(const QString &id : lookOrder)
	{
		bool pack = std::any_of(own.cbegin(), own.cend(),
			[&](const QVariantMap &p) { return p.value("kind").toString() == QLatin1String("emotes") && p.value("look").toString() == id; });
		if(!pack)
			continue;
		const QVariantMap &l = lookOf[id];
		QVariantMap e = entry(QStringLiteral("set:") + id, l.value("name").toString() + QStringLiteral(", the whole set"), l.value("kofi").toString());
		e.insert("look", id);
		auto s = skinOfLook.constFind(id);
		e.insert("skin", s != skinOfLook.constEnd() && WhatRe().match(QStringLiteral("skin:") + s->value("id").toString()).hasMatch()
			? s->value("id").toString() : QString());
		e.insert("option", QStringLiteral("Full set"));
		out.append(e);
	}
	for(const QVariantMap &p : own)
	{
		QString kind = p.value("kind").toString(), look = p.value("look").toString();
		// The looks server names a look's emote pack and entrance with their look's item: still that item's option
		const QString of_look = lookOf.contains(look) ? lookOf[look].value("kofi").toString() : QString();
		const QString listed = p.value("kofi").toString();
		const QString its_own = !listed.isEmpty() && listed != of_look ? listed : QString();
		const QString kofi = its_own.isEmpty() ? of_look : its_own;
		if(kofi.isEmpty())
			continue;
		QVariantMap e = entry(kind + ':' + p.value("id").toString(), p.value("name").toString() + ' ' + words[kind], kofi);
		e.insert("look", look);
		e.insert("option", its_own.isEmpty() ? options[kind] : QString());
		out.append(e);
	}
	return out;
}

QString Fits(const QString &what, const QJsonObject &peek)
{
	if(peek.value("ok") != QJsonValue(true))
		return QString();
	QStringList looks = Strings(peek.value("looks")), skins = Strings(peek.value("skins"));
	QStringList plates = Strings(peek.value("plates")), emotes = Strings(peek.value("emotes")), entrances = Strings(peek.value("entrances"));
	int credits = qMax(0, Int(peek.value("skin_credits")));
	QString kind = KindOf(what), id = IdOf(what);
	// Kindred is earned with friends, never given
	for(const QStringList *l : {&looks, &skins, &plates, &emotes, &entrances})
	{
		if(l->contains(QStringLiteral("kindred")))
			return QStringLiteral("other");
	}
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
	else if(kind == QLatin1String("year") || kind == QLatin1String("member"))
		holds = MemberWhat(peek) == what;
	else if(kind == QLatin1String("set"))
		holds = looks.contains(id) && plates.size() + emotes.size() + entrances.size() > 0; // more of the look than its skin
	else if(kind == QLatin1String("plate"))
		holds = plates.contains(id);
	else if(kind == QLatin1String("emotes"))
		holds = emotes.contains(id);
	else if(kind == QLatin1String("entrance"))
		holds = entrances.contains(id);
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
	QStringList plates = Strings(peek.value("plates")), emotes = Strings(peek.value("emotes")), entrances = Strings(peek.value("entrances"));
	int credits = qMax(0, Int(peek.value("skin_credits")));
	const int pieces = plates.size() + emotes.size() + entrances.size();
	// Kindred is earned with friends, never given
	for(const QStringList *l : {&looks, &skins, &plates, &emotes, &entrances})
	{
		if(l->contains(QStringLiteral("kindred")))
			return QString();
	}
	if(peek.value("member").isString() && !peek.value("member").toString().isEmpty())
		return MemberWhat(peek);
	if(peek.value("set").isString() && WhatRe().match(QStringLiteral("match:") + peek.value("set").toString()).hasMatch() && looks.isEmpty() && !credits)
		return QStringLiteral("match:") + peek.value("set").toString();
	if(looks.size() == 1 && skins.size() <= 1 && !credits)
		return (pieces ? QStringLiteral("set:") : skins.isEmpty() ? QStringLiteral("look:") : QStringLiteral("lookskin:")) + looks.first();
	if(looks.isEmpty() && skins.isEmpty() && !credits && pieces == 1)
		return !plates.isEmpty() ? QStringLiteral("plate:") + plates.first()
			: !emotes.isEmpty() ? QStringLiteral("emotes:") + emotes.first() : QStringLiteral("entrance:") + entrances.first();
	if(pieces)
		return QString();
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
