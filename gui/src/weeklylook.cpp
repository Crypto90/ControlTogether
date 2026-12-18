// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "weeklylook.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QTimeZone>

#include <algorithm>
#include <limits>

namespace weeklylook
{

QDate Day(const QString &text)
{
	static const QRegularExpression day_re(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
	return day_re.match(text).hasMatch() ? QDate::fromString(text, Qt::ISODate) : QDate();
}

qint64 MsToNextRelease(const QDateTime &now, qint64 spread_ms)
{
	const QDateTime utc = now.toUTC();
	const QDateTime midnight(utc.date().addDays(1), QTime(0, 0), QTimeZone::UTC);
	return std::max<qint64>(0, utc.msecsTo(midnight)) + std::clamp<qint64>(spread_ms, 0, kReleaseSpreadMs);
}

bool ListedBeforeToday(qint64 listed_ms, const QDateTime &now)
{
	if(listed_ms <= 0)
		return true;
	return QDateTime::fromMSecsSinceEpoch(listed_ms, QTimeZone::UTC).date() < now.toUTC().date();
}

bool IsNew(const QDate &from, const QDate &today_utc)
{
	return from.isValid() && today_utc.isValid() && from <= today_utc && from.daysTo(today_utc) < kNewDays;
}

void SortNewestFirst(QVariantList &looks)
{
	auto key = [](const QVariant &look) {
		const QDate day = Day(look.toMap().value(QStringLiteral("from")).toString());
		return day.isValid() ? day.toJulianDay() : std::numeric_limits<qint64>::min();
	};
	std::stable_sort(looks.begin(), looks.end(), [&key](const QVariant &a, const QVariant &b) { return key(a) > key(b); });
}

Countdown Until(const QDate &from, const QDateTime &now)
{
	Countdown c;
	const QDateTime release(from, QTime(0, 0), QTimeZone::utc());
	if(!from.isValid() || now >= release)
		return c;
	// The calendar day that moment falls on where it is read
	c.days = static_cast<int>(std::max<qint64>(0, now.date().daysTo(release.toTimeZone(now.timeRepresentation()).date())));
	c.when = c.days == 0 ? When::Today : c.days == 1 ? When::Tomorrow : When::Days;
	return c;
}

/** The locale's long date without its year, and without what joins the year to the rest. */
static QString WithoutYear(const QLocale &locale)
{
	// " yyyy", ", yyyy", "yyyy年", " 'de' yyyy", "yyyy. ", " yyyy 'г'."
	static const QRegularExpression year(QStringLiteral("(\\s*'[^']*')?[\\s,./-]*y+[\\s.年년]*('[^']*'\\.?)?"),
		QRegularExpression::UseUnicodePropertiesOption);
	QString format = locale.dateFormat(QLocale::LongFormat);
	format.remove(year);
	return format;
}

static QString Trimmed(QString format)
{
	static const QRegularExpression ends(QStringLiteral("^[\\s,./-]+|[\\s,/-]+$"), QRegularExpression::UseUnicodePropertiesOption);
	return format.remove(ends);
}

QString ShortDay(const QDate &day, const QLocale &locale)
{
	static const QRegularExpression weekday(QStringLiteral("[\\s,]*d{4}[\\s,]*"), QRegularExpression::UseUnicodePropertiesOption);
	QString format = WithoutYear(locale);
	format.replace(weekday, QStringLiteral(" "));
	format.replace(QStringLiteral("MMMM"), QStringLiteral("MMM"));
	format = Trimmed(format);
	return locale.toString(day, format.isEmpty() ? QStringLiteral("d MMM") : format);
}

QString LongDay(const QDate &day, const QLocale &locale)
{
	QString format = Trimmed(WithoutYear(locale));
	// A long format of the system's own may leave the weekday out
	if(!format.contains(QStringLiteral("dddd")))
		format = format.isEmpty() ? QStringLiteral("dddd, d MMMM") : QStringLiteral("dddd, ") + format;
	return locale.toString(day, format);
}

QLocale Locale()
{
	return QLocale(QLocale::English, QLocale::system().territory());
}

QString Hint(const QString &text)
{
	// One line: line breaks and other control characters are spaces
	QString line;
	line.reserve(text.size());
	for(const QChar c : text)
		line.append(c.category() == QChar::Other_Control || c == QChar::LineSeparator || c == QChar::ParagraphSeparator ? QChar(u' ') : c);
	line = line.simplified();
	const QList<uint> chars = line.toUcs4();
	if(chars.size() <= kMaxHint)
		return line;
	return QString::fromUcs4(reinterpret_cast<const char32_t *>(chars.constData()), kMaxHint - 1).trimmed() + QChar(0x2026);
}

QImage Tease(const QByteArray &png)
{
	if(png.isEmpty() || png.size() > kMaxTeaseBytes || !png.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)))
		return QImage();
	QImage image;
	if(!image.loadFromData(png, "PNG") || image.width() < 1 || image.height() < 1
		|| image.width() > kTeaseWidth || image.height() > kTeaseHeight)
		return QImage();
	return image;
}

QByteArray TeasePicture(const QImage &tease)
{
	if(tease.isNull())
		return QByteArray();
	// Eight times as large, smoothly: the card blurs it further
	const QImage large = tease.convertToFormat(QImage::Format_ARGB32).scaled(tease.width() * 8, tease.height() * 8,
		Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	large.save(&buffer, "PNG");
	return bytes;
}

Answer Parse(const QJsonObject &answer, const QDate &today_utc)
{
	static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{0,39}$"));
	static const QRegularExpression kofi_re(QStringLiteral("^[a-z0-9]{1,40}$"));
	static const QRegularExpression colour_re(QStringLiteral("^#[0-9a-fA-F]{6}$"));
	Answer out;
	for(const QJsonValue &v : answer.value(QStringLiteral("looks")).toArray())
	{
		const QJsonObject look = v.toObject();
		const QString id = look.value(QStringLiteral("id")).toString();
		if(!id_re.match(id).hasMatch())
			continue;
		// Its item in the Ko-fi shop, for whoever has neither a key nor a code for it
		const QString kofi = look.value(QStringLiteral("kofi")).toString();
		const QString from = look.value(QStringLiteral("from")).toString();
		const QString accent = look.value(QStringLiteral("colors")).toObject().value(QStringLiteral("accent")).toString();
		// What more of it the shop can show (the server's "shows"): only names it knows, each once
		static const QStringList known { QStringLiteral("lobby"), QStringLiteral("brb"), QStringLiteral("play"), QStringLiteral("difficulties"),
			QStringLiteral("ending"), QStringLiteral("ground"), QStringLiteral("alerts"), QStringLiteral("music") };
		QStringList shows;
		for(const QJsonValue &s : look.value(QStringLiteral("shows")).toArray())
		{
			if(known.contains(s.toString()) && !shows.contains(s.toString()))
				shows.append(s.toString());
		}
		out.looks.append(QVariantMap {
			{ QStringLiteral("id"), id },
			{ QStringLiteral("name"), look.value(QStringLiteral("name")).toString().left(60) },
			{ QStringLiteral("version"), look.value(QStringLiteral("version")).toInt(1) },
			{ QStringLiteral("size"), look.value(QStringLiteral("size")).toDouble() },
			{ QStringLiteral("preview"), look.value(QStringLiteral("preview")).toBool() },
			{ QStringLiteral("kofi"), kofi_re.match(kofi).hasMatch() ? kofi : QString() },
			{ QStringLiteral("from"), Day(from).isValid() ? from : QString() },
			{ QStringLiteral("accent"), colour_re.match(accent).hasMatch() ? accent.toLower() : QString() },
			// Earned with friends, never sold (Kindred): no Ko-fi, no supporter key, no weekly notice
			{ QStringLiteral("earned"), look.value(QStringLiteral("earned")).toBool() },
			{ QStringLiteral("shows"), shows },
			// The skin it was made for, where that skin is not its own (a skin out before it, or a matching one)
			{ QStringLiteral("skin"), id_re.match(look.value(QStringLiteral("skin")).toString()).hasMatch() ? look.value(QStringLiteral("skin")).toString() : QString() },
		});
	}
	SortNewestFirst(out.looks);

	// The next look: its day (after today: one that is out is in the list), its hint, its tease
	const QJsonObject next = answer.value(QStringLiteral("next")).toObject();
	const QString from = next.value(QStringLiteral("from")).toString();
	const QDate day = Day(from);
	const QString hint = Hint(next.value(QStringLiteral("hint")).toString());
	if(day.isValid() && day > today_utc && !hint.isEmpty())
	{
		// A tease as base64, checked; empty for none or anything else
		const auto tease_of = [](const QJsonValue &value) {
			const QString tease = value.toString();
			if(tease.isEmpty() || tease.size() > 4 * kMaxTeaseBytes)
				return QByteArray();
			const auto decoded = QByteArray::fromBase64Encoding(tease.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
			return decoded && !Tease(decoded.decoded).isNull() ? decoded.decoded : QByteArray();
		};
		out.next = QVariantMap {
			{ QStringLiteral("from"), from },
			{ QStringLiteral("hint"), hint },
			{ QStringLiteral("tease"), tease_of(next.value(QStringLiteral("tease"))) },
			// The skin made for it, by its tease alone (server/looks/README.md)
			{ QStringLiteral("skinTease"), tease_of(next.value(QStringLiteral("skin")).toObject().value(QStringLiteral("tease"))) },
		};
	}
	return out;
}

QString NoticeFor(const QVariantList &looks, const QDate &today_utc, const QStringList &noticed, const QStringList &tried)
{
	for(const QVariant &v : looks)
	{
		const QVariantMap look = v.toMap();
		const QString id = look.value(QStringLiteral("id")).toString();
		if(!look.value(QStringLiteral("earned")).toBool() && IsNew(Day(look.value(QStringLiteral("from")).toString()), today_utc)
			&& !noticed.contains(id) && !tried.contains(id))
			return id;
	}
	return QString();
}

QStringList ToInstall(const QVariantList &looks, const QDate &today_utc, const QStringList &came)
{
	QStringList fresh, updates;
	for(const QVariant &v : looks)
	{
		const QVariantMap look = v.toMap();
		const QString id = look.value(QStringLiteral("id")).toString();
		if(look.value(QStringLiteral("installed")).toBool())
		{
			if(look.value(QStringLiteral("update")).toBool())
				updates.append(id);
		}
		else if(!look.value(QStringLiteral("earned")).toBool() && IsNew(Day(look.value(QStringLiteral("from")).toString()), today_utc)
			&& !came.contains(id))
			fresh.append(id);
	}
	return fresh + updates;
}

} // namespace weeklylook
