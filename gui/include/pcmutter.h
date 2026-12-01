// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PCMUTTER_H
#define PSRPT_PCMUTTER_H

// GNOME's own screen sharing, without a question on the computer's screen (docs/game-computer.md,
// "What it shares on Linux"): Mutter's org.gnome.Mutter.ScreenCast and DisplayConfig on the session
// bus, which every program of the session may use (the system's screen sharing is built on them and
// asks first; GNOME shows its sharing mark in the top bar). Its screens only: GNOME gives its list
// of windows (org.gnome.Shell.Introspect) to its own screen sharing alone.

#include <QList>
#include <QString>

#include <memory>
#include <string>

#include "pcsource.h"

namespace PcMutter {

/** What a screen's token starts with: Mutter's, not KWin's (PcKwin). */
constexpr const char *kTokenPrefix = "mutter:";

#if defined(__linux__)
/**
 * GNOME's screens as targets (kind "screen", the primary one first, token kTokenPrefix + connector);
 * empty where GNOME's screen sharing is not there. Any thread.
 */
QList<PcSource::Target> Targets();

/** One of Mutter's streams of a screen, for as long as this object lives. */
class Stream
{
	public:
		Stream();
		~Stream();
		Stream(const Stream &) = delete;
		Stream &operator=(const Stream &) = delete;

		/** The screen of a target from Targets(); waits for Mutter's PipeWire node. */
		bool Start(const PcSource::Target &target, std::string *error);
		quint32 Node() const;

	private:
		struct Private;
		std::unique_ptr<Private> d;
};
#endif

} // namespace PcMutter

#endif // PSRPT_PCMUTTER_H
