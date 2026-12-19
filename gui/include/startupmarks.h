// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_STARTUPMARKS_H
#define CHIAKI_STARTUPMARKS_H

#include <QDebug>
#include <QElapsedTimer>

/**
 * How long the start took to each of its steps, in the log ("Start: <step> after N ms"): the app, the lists of
 * looks, skins, emote packs and entrances, the window's pages, the first picture. A slow start on somebody's
 * computer shows in the log they send (Updates & logs) where it went. Counted from the first call (real_main).
 */
namespace startupmarks
{

inline QElapsedTimer &Clock()
{
	static QElapsedTimer clock;
	if(!clock.isValid())
		clock.start();
	return clock;
}

inline void Mark(const char *step)
{
	qInfo().noquote() << QStringLiteral("Start: %1 after %2 ms").arg(QLatin1String(step)).arg(Clock().elapsed());
}

} // namespace startupmarks

#endif // CHIAKI_STARTUPMARKS_H
