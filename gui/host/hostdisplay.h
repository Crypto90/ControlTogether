// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTDISPLAY_H
#define PSRPT_HOSTDISPLAY_H

// A game computer's screen set to the picture the app asks for (docs/game-computer.md, "Match its
// screen to this one"): its height and frame rate, in the screen's own shape, and back afterwards.
// The game then draws as many lines as the app shows, and nothing is scaled down on the way.
//
//   Windows: ChangeDisplaySettingsEx on the screen that is shared (only until the program ends).
//   macOS: CGDisplaySetDisplayMode's configuration for this program only (back when it ends).
//   Linux: KDE Plasma (SteamOS's Desktop Mode) with kscreen-doctor, wlroots with wlr-randr, X11
//   with xrandr. Not in Steam's Game Mode: Steam sets gamescope's screen itself.
//
// Before a change, what it was is written down (a marker next to the paired apps); the service puts
// it back at the end of the session, and at its next start if it ended without (a crash, a power
// cut) - unless somebody has set another mode since.

#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>

#include "pcsource.h"

namespace HostDisplay {

struct Mode
{
	int width = 0;
	int height = 0;
	double refresh = 0;
	/** The system's own name for it, where it has one (KDE's mode id). */
	QString id;

	bool Valid() const { return width > 0 && height > 0; }
	/** The same size, and a frame rate within half a frame. */
	bool Same(const Mode &o) const;
	QString Text() const;
	QJsonObject ToJson() const;
	static Mode FromJson(const QJsonObject &o);
};

/**
 * The mode for a picture `height` lines high at `fps`: the fewest lines that are at least that
 * many (else the most there are), in the shape closest to the screen's now, at the frame rate
 * closest to `fps` (the higher one of two as close). -1 if there are none.
 */
int ChooseMode(const QList<Mode> &modes, const Mode &current, int height, int fps);

/** One output of a system's list of screens. */
struct Output
{
	QString name;
	bool enabled = false;
	/** The main one (KDE's priority 1, X11's primary). */
	bool primary = false;
	Mode current;
	QList<Mode> modes;
};

/** `kscreen-doctor --json`'s outputs. */
QList<Output> ParseKscreen(const QByteArray &json);
/** `wlr-randr --json`'s outputs. */
QList<Output> ParseWlrRandr(const QByteArray &json);
/** `xrandr --query`'s connected outputs. */
QList<Output> ParseXrandr(const QByteArray &text);
/** The output to match: the main one that is on, else the first that is on; -1 if none. */
int MainOutput(const QList<Output> &outputs);

/**
 * Whether a computer's screens are on, as far as it can tell: only said where it is sure, to
 * explain why its picture could not start (HostService: "its screen is off" instead of the
 * screen sharing's own words).
 */
enum class Screens
{
	/** It cannot tell (no tool, an answer it does not know). */
	Unknown,
	On,
	/** None plugged in, or every one switched off (a TV in standby that let go of HDMI). */
	Off,
};

/**
 * `kscreen-doctor --json`: Off when it lists no screen that is connected and on. KWin keeps an
 * output of its own when there is none (a placeholder), which kscreen-doctor does not list.
 */
Screens KscreenScreens(const QByteArray &json);
/** `wlr-randr --json`: Off when no output is on. */
Screens WlrRandrScreens(const QByteArray &json);
/** `xrandr --listmonitors`: Off for "Monitors: 0". */
Screens XrandrMonitors(const QByteArray &text);
/**
 * The kernel's display connectors (Linux, /sys/class/drm/card*-*), each its name ("card0-HDMI-A-1")
 * and its `status` ("connected", "disconnected", "unknown"): Off when there are some and every one
 * is disconnected (writeback connectors left out). gamescope, KWin and every desktop sit on them.
 */
Screens DrmConnectors(const QList<QPair<QString, QString>> &connectors);
/**
 * This computer's screens now. Linux: the kernel's connectors, then the desktop's own list
 * (kscreen-doctor, wlr-randr, xrandr); Windows: a display attached to the desktop; macOS: a display
 * that is active and awake. Runs programs (a few seconds at most): only when a picture failed.
 * `how` says what told it.
 */
Screens ScreensNow(QString *how = nullptr);
/** What the app is told when the picture cannot start because the screen of `name` is off. */
QString ScreenOffText(const QString &name);

/** What was changed, to be put back. */
struct Change
{
	/** "windows", "macos", "kscreen", "wlr-randr", "xrandr". */
	QString system;
	/** The screen: Windows' device name, a Mac's display id, Linux's output name. */
	QString output;
	Mode before;
	Mode now;

	bool Valid() const { return !system.isEmpty() && !output.isEmpty() && before.Valid() && now.Valid(); }
	QJsonObject ToJson() const;
	static Change FromJson(const QJsonObject &o);
};

/**
 * Whether a change is put back: only while the screen still shows what it was set to; one that
 * somebody has set to another mode since keeps that one.
 */
bool ShouldRestore(const Change &change, const Mode &current);

class Matcher
{
	public:
		/** `marker`: the file that keeps a change until it is put back. */
		explicit Matcher(const QString &marker);

		/** Whether this computer can set its screen's mode now, and why not. */
		static bool Possible(QString *why);

		/**
		 * Sets the screen that `target` is on to `height` lines at `fps`, where it has such a mode.
		 * True if it changed it (*what says to what); false if it did not need to or could not (*what why).
		 */
		bool Match(const PcSource::Target &target, int height, int fps, QString *what);
		/**
		 * Puts back what this or an earlier run changed (the marker). True if there is nothing more
		 * to put back; false where it could not now (it tries again on the next call).
		 */
		bool Restore(QString *what);
		/** Whether a change waits to be put back. */
		bool Changed() const;

	private:
		QString marker;
};

} // namespace HostDisplay

#endif // PSRPT_HOSTDISPLAY_H
