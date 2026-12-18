// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_WEEKLYLOOK_H
#define CHIAKI_WEEKLYLOOK_H

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QImage>
#include <QJsonObject>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

/**
 * The look of the week (docs/stream-scenes.md, "The look of the week"): what the app makes of the
 * project's list of looks (server/looks/psrpt_looks.php) without the network, the settings or QML,
 * so that it can be tested on its own (test/scenepacks.cpp). LiveScenes uses it.
 *
 * Days are as looks.json writes them, UTC: a look is out from 00:00 UTC of its `from`.
 */
namespace weeklylook
{

/** How many days a look counts as new: the day it comes out and the six after it. */
constexpr int kNewDays = 7;
/** A hint is one line of at most this many characters. */
constexpr int kMaxHint = 80;
/** A tease is a PNG of at most this many bytes, kTeaseWidth x kTeaseHeight pixels or smaller. */
constexpr int kMaxTeaseBytes = 2048;
constexpr int kTeaseWidth = 12;
constexpr int kTeaseHeight = 7;

/** A day as "YYYY-MM-DD"; an invalid date for anything else, "" too. */
QDate Day(const QString &text);

/** Released within the last kNewDays days, counted by UTC date as the server does: from <= today < from + 7. */
bool IsNew(const QDate &from, const QDate &today_utc);

/** Newest first by `from` ("YYYY-MM-DD"; none or a broken one counts as the oldest); looks of the same day keep their order. */
void SortNewestFirst(QVariantList &looks);

/** How the time until a look comes out is said. */
enum class When { Today, Tomorrow, Days };

struct Countdown
{
	When when = When::Today;
	/** Days left: 0 today, 1 tomorrow, from 2 on "in N days". */
	int days = 0;
};

/**
 * The time until a look with this `from` comes out, at 00:00 UTC of that day, seen at `now`: counted
 * in calendar days of `now`'s own time zone (the user's in the app), so that "today" and "tomorrow"
 * are right where they are read. A moment already past is Today.
 */
Countdown Until(const QDate &from, const QDateTime &now);

/**
 * How the days are written: in the language of the app's texts (English), the way the user's
 * country writes it ("7 Dec" in Britain or Germany, "Dec 7" in the US), so that a weekday or a
 * month never stands in another language in the middle of an English sentence.
 */
QLocale Locale();
/** A day short, day and month only, in the locale's order: "7 Dec", "Dec 7", "7. Dez.". */
QString ShortDay(const QDate &day, const QLocale &locale);
/** A day long, with its weekday (always) and without the year: "Friday, 11 December". */
QString LongDay(const QDate &day, const QLocale &locale);

/** A hint as the app shows it: one line, spaces made single, at most kMaxHint characters (cut with "…"); "" for none. */
QString Hint(const QString &text);

/** The tease as the server sends it (a PNG, kMaxTeaseBytes, kTeaseWidth x kTeaseHeight at most); a null image for anything else. */
QImage Tease(const QByteArray &png);

/** The tease made ready to be shown large: smoothly enlarged, as a PNG; empty for a null image. */
QByteArray TeasePicture(const QImage &tease);

/**
 * The list answer of the server ({"ok":true,"looks":[...],"next":{...}}), checked: `looks` the
 * well-formed looks (id, name, version, size, preview, kofi, from: "YYYY-MM-DD" or "", accent:
 * "#rrggbb" from their `colors` where the list gives them, or "") newest first; `next` empty, or
 * {from, hint, tease (the PNG, or empty), skinTease (the PNG of the skin made for it, its
 * "skin"."tease", or empty)} for a look after `today_utc` with a hint.
 */
struct Answer
{
	QVariantList looks;
	QVariantMap next;
};
Answer Parse(const QJsonObject &answer, const QDate &today_utc);

/**
 * The look a notice is due for: of `looks` (newest first, as Parse() gives them), the newest one that
 * is new, has had no notice yet (`noticed`) and was never chosen here (`tried`); "" for none.
 */
QString NoticeFor(const QVariantList &looks, const QDate &today_utc, const QStringList &noticed, const QStringList &tried);

/**
 * The looks to install by themselves for a supporter, in this order: of `looks` (as Parse() gives
 * them, with `installed` and `update` set), the new ones that are not installed and never came by
 * themselves before (`came`: so that a look removed stays removed), then the installed ones with an
 * update.
 */
QStringList ToInstall(const QVariantList &looks, const QDate &today_utc, const QStringList &came);

/**
 * Milliseconds from `now` until the lists are worth asking for again because a look may have come out: a
 * look (and its skin, nameplate, emote pack and entrance) is out from 00:00 UTC of its day, so the next UTC
 * midnight, plus `spread_ms` (0 .. kReleaseSpreadMs) so that every app does not ask in the same second.
 */
qint64 MsToNextRelease(const QDateTime &now, qint64 spread_ms);
/** At most this much later than midnight UTC (MsToNextRelease()). */
constexpr qint64 kReleaseSpreadMs = 3 * 60 * 1000;

/** Whether a list taken at `listed_ms` (ms since 1970, 0: never) is from before the UTC day of `now`. */
bool ListedBeforeToday(qint64 listed_ms, const QDateTime &now);

} // namespace weeklylook

#endif // CHIAKI_WEEKLYLOOK_H
