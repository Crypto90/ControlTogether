// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_GCDESKTOP_H
#define PSRPT_GCDESKTOP_H

// The host's own Control the game computer (docs/remote-desktop.md), on or off by the game
// computer's mode (from 1.0.0): on by default on a desktop (SteamOS's Desktop Mode, and a game
// computer without modes: Windows, macOS, a Linux desktop), off in Steam's Game Mode. Once the
// host switches it, that choice is kept for that game computer and that mode, in its entry of
// Settings::GetGameComputers(): "desktop" for its desktop (as before 1.0.0, when "desktop": true
// meant on), "desktop_game" for Game Mode; none: by the mode.

#include <QString>
#include <QVariantMap>

#include <coplay/gamecomputer.h>

namespace GcDesktop {

/** What the host chose for a mode: nothing (by the mode), off, on. */
enum Choice : int
{
	kAutomatic = -1,
	kOff = 0,
	kOn = 1,
};

/** The key of the choice for a mode (a coplay::GcMode) in the game computer's entry. */
inline QString KeyFor(int mode)
{
	return mode == coplay::kGcModeGame ? QStringLiteral("desktop_game") : QStringLiteral("desktop");
}

/** The choice kept in an entry under that key. */
inline Choice FromEntry(const QVariantMap &entry, const QString &key)
{
	const QVariant v = entry.value(key);
	if(!v.isValid() || v.isNull())
		return kAutomatic;
	return v.toBool() ? kOn : kOff;
}

/** The choice for a mode, of the two kept: Game Mode's, else the desktop's. */
inline Choice ForMode(int mode, Choice desktop, Choice game)
{
	return mode == coplay::kGcModeGame ? game : desktop;
}

/** Whether it is on in a mode: the choice kept for it, else on everywhere but in Game Mode. */
inline bool On(int mode, Choice desktop, Choice game)
{
	const Choice c = ForMode(mode, desktop, game);
	if(c != kAutomatic)
		return c == kOn;
	return mode != coplay::kGcModeGame;
}

} // namespace GcDesktop

#endif // PSRPT_GCDESKTOP_H
