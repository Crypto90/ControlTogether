// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PCKWIN_H
#define PSRPT_PCKWIN_H

// KDE Plasma's own screen sharing, without a question on the computer's screen (docs/game-computer.md,
// "What it shares on Linux"): KWin's zkde_screencast_unstable_v1 and its window list, through the
// small program controltogether-capture (gui/capture/). A game computer has nobody at its screen,
// so what it shares is chosen in the app; the system's screen sharing (PcPortal) is left for the
// desktops that have nothing like it.
//
// KWin before Plasma 6.8 lets a program use these only when a desktop file names its program file
// (X-KDE-Wayland-Interfaces): the service and the app run from an AppImage mounted under a new
// /tmp/.mount_* path each time, so the program is copied to ~/.local/share/controltogether/bin/
// and named in ~/.local/share/applications/com.controltogether.capture.desktop (Helper()). From
// Plasma 6.8 KWin lets every program outside a Flatpak or Snap use them.

#include <QByteArray>
#include <QList>
#include <QString>

#include <cstdint>
#include <memory>
#include <string>

#include "pcsource.h"

namespace PcKwin {

/** The desktop file's id, also the app id the system's screen sharing is told (PcPortal). */
constexpr const char *kDesktopId = "com.controltogether.capture";

struct Screen
{
	/** wl_output's name ("HDMI-A-1"). */
	QString name;
	/** Its maker and model, as KWin says them ("Bose Corporation HDMI-A-1-Bose LS"). */
	QString description;
	int width = 0;
	int height = 0;
	int x = 0;
	int y = 0;
	/** The main screen (KDE's first in kde_output_order_v1, else the one in the top left corner). */
	bool main = false;
};

struct Window
{
	/** KWin's own id for it. */
	QString uuid;
	quint32 pid = 0;
	int width = 0;
	int height = 0;
	/** org_kde_plasma_window_management's state flags. */
	quint32 state = 0;
	QString app_id;
	QString title;
};

/** What controltogether-capture list said. */
struct Listing
{
	/**
	 * Empty: KWin lets it share. Else why not: "untrusted" (KWin hides its screen sharing from it),
	 * "no-screencast" (a Wayland desktop without it: not KDE), "no-wayland", "no-helper" (no
	 * controltogether-capture), "failed" (it did not answer as it should).
	 */
	QString refused;
	int screencast_version = 0;
	int window_list_version = 0;
	QList<Screen> screens;
	QList<Window> windows;
};

/** The state flags of org_kde_plasma_window_management that matter here. */
constexpr quint32 kStateMinimized = 0x2;
constexpr quint32 kStateSkipTaskbar = 0x1000;

/** Reads the lines of controltogether-capture list. */
Listing ParseList(const QByteArray &text);

/**
 * The screens (the main one first) and the windows a person would choose from (not this program's,
 * nor the ones the task bar leaves out), as targets: kind "screen" with the screen's name as token,
 * "window" with its uuid; each with a handle that stays the same for the same screen or window.
 */
QList<PcSource::Target> TargetsOf(const Listing &listing, quint32 own_pid);

/** A number for a name that stays the same (FNV-1a), never 0: a target's handle. */
quint64 Handle(const QString &key);

/** The desktop file that names the program for KWin (and the system's screen sharing). */
QByteArray DesktopFile(const QString &helper_path);

#if defined(__linux__)
/**
 * controltogether-capture at its fixed place, copied there (again where it changed) from next to
 * this program, and named in the desktop file; empty if there is none next to this program. Any
 * thread.
 */
QString Helper();

/**
 * The desktop file is there (with Helper(), else naming this program): the system's screen sharing
 * then calls this app ControlTogether where it still asks (PcPortal). Any thread.
 */
bool DesktopFileReady();

/** Takes the copied program and the desktop file away again (controltogether-host uninstall). */
void RemoveFiles();

/** What KWin offers to share; refused says why not. Any thread; waits at most timeout_ms. */
Listing List(int timeout_ms = 3000);

/** One stream of KWin's for as long as this object lives. */
class Stream
{
	public:
		Stream();
		~Stream();
		Stream(const Stream &) = delete;
		Stream &operator=(const Stream &) = delete;

		/**
		 * A screen (its name as token; none: the main one), a window (its uuid as token) or a screen
		 * of its own ("virtual", width x height pixels). Waits for KWin's PipeWire node.
		 */
		bool Start(const PcSource::Target &target, int width, int height, std::string *error);
		/** The PipeWire node of the stream, once started. */
		quint32 Node() const;

	private:
		struct Private;
		std::unique_ptr<Private> d;
};
#endif

} // namespace PcKwin

#endif // PSRPT_PCKWIN_H
