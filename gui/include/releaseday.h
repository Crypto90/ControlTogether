// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// When a look comes out, for the lists that name it and its pieces (docs/emotes.md, "How the packs travel"): a look,
// its skin, nameplate, emote pack and entrance are out from 00:00 UTC of its day (the looks server's `from`), while
// the app runs for days. Header only, with QtCore alone: the emote packs' and entrances' tests build without QtGui.

#ifndef CHIAKI_RELEASEDAY_H
#define CHIAKI_RELEASEDAY_H

#include <QDate>
#include <QDateTime>
#include <QTime>
#include <QTimeZone>

#include <algorithm>

namespace releaseday
{

/** At most this much later than midnight UTC (MsToNextRelease()), so that every app does not ask in the same second. */
constexpr qint64 kSpreadMs = 3 * 60 * 1000;

/** Milliseconds from `now` until the next 00:00 UTC, plus `spread_ms` (0 .. kSpreadMs). */
inline qint64 MsToNextRelease(const QDateTime &now, qint64 spread_ms)
{
	const QDateTime utc = now.toUTC();
	const QDateTime midnight(utc.date().addDays(1), QTime(0, 0), QTimeZone::UTC);
	return std::max<qint64>(0, utc.msecsTo(midnight)) + std::clamp<qint64>(spread_ms, 0, kSpreadMs);
}

/** Whether a list taken at `listed_ms` (ms since 1970, 0: never) is from before the UTC day of `now`. */
inline bool ListedBeforeToday(qint64 listed_ms, const QDateTime &now)
{
	if(listed_ms <= 0)
		return true;
	return QDateTime::fromMSecsSinceEpoch(listed_ms, QTimeZone::UTC).date() < now.toUTC().date();
}

} // namespace releaseday

#endif // CHIAKI_RELEASEDAY_H
