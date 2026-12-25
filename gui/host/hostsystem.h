// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTSYSTEM_H
#define PSRPT_HOSTSYSTEM_H

// What controltogether-host needs of the system it runs on (docs/game-computer.md): its name and kind,
// the PIN as a notification, and starting it with the user's session (a systemd user unit, a
// LaunchAgent, or Windows' Run key).

#include <coplay/gamecomputer.h>

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <vector>

class QObject;
class QProcess;

namespace HostSystem {

/** "linux", "windows" or "macos". */
QString SystemName();
/** The computer's own name ("steamdeck", "DESKTOP-4K2", "Nico's Mac mini"). */
QString ComputerName();
/**
 * What kind of computer this is, for its picture in the app: "steamdeck", "steammachine",
 * "tower", "minipc", "laptop", "macmini", "macbook".
 */
QString DetectKind();
/** The kinds there are pictures of, for `controltogether-host set kind`. */
QStringList Kinds();

/** Whether a PIN can be shown on this computer's screen (a desktop's notifications). */
bool CanNotify();
/**
 * Shows the PIN on the screen, saying which app asks, and how many wrong ones were typed lately
 * (0: nothing to say); replaces one shown before.
 */
void ShowPin(const QString &pin, const QString &app_name, int seconds, int wrong);
/** Takes it away again (paired, or it ran out). */
void HidePin();

/** The command that starts the service: this program, or the AppImage it came in. */
QStringList ServiceCommand();
/** The file the service starts from: the AppImage it came in ($APPIMAGE), else this program. */
QString OwnProgram();
/** It came with the app (the app's program is next to this one), not as a download of its own. */
bool CameWithApp();
/**
 * Linux: where its own download (controltogether-host-<version>-linux-<cpu>.AppImage) goes and stays, so
 * that the service always starts the same file: ~/.local/share/psrpt-host/psrpt-host.AppImage
 * (appupdate::HostAppImagePath()). "" on Windows.
 */
QString OwnDownloadPath();
/** It runs from its own download (an AppImage without the app), wherever that file is. */
bool OwnDownload();
/** What tells one file at `path` from another put there later (device, inode, size, time); "" if nothing is there. */
QString FileIdentity(const QString &path);
/** The program the installed service starts (the unit's ExecStart, the LaunchAgent's first argument); "" if none, and on Windows. */
QString InstalledProgram();
/**
 * This process is the installed service, started by systemd or launchd, which start it again
 * when it ends with kRestartCode. Not on Windows, and not for `controltogether-host run` in a terminal.
 */
bool StartedAsService();
/** systemd reads the unit again before the service starts anew (it may name another program now). */
void ReloadServiceDefinition();
/** The exit code with which the service asks to be started anew (launchd only restarts it after a failure). */
constexpr int kRestartCode = 75;
/** What `install` writes there: the LaunchAgent's plist, the systemd unit, or the Run entry. */
QString ServiceDefinition();
/** Where the user service is written, for the docs and `status`. */
QString ServiceFile();
bool ServiceInstalled();
/** Starts with the user's session from now on, and now. `message` says what was done or why not. */
bool InstallService(QString *message);
/** Stops it and takes it out again. */
bool UninstallService(QString *message);

/**
 * Keeps the computer and its screen awake while an app plays on it (on), or lets them sleep
 * again (off): a logind inhibitor on Linux and SteamOS, an assertion on a Mac, the execution
 * state on Windows. Call it on the main thread.
 */
void KeepAwake(bool on);

/** Asks a running controltogether-host to end (SIGTERM; on Windows it is ended). */
void StopProcess(qint64 pid);

/**
 * SteamOS and systems like it: the mode it is in where it can switch to the other one, a
 * coplay::GcMode (Game Mode while gamescope runs, else Desktop Mode). kGcModeNone where there
 * is no switch command (steamosctl, steamos-session-select) or no gamescope at all.
 */
uint8_t SwitchableMode();

/**
 * Linux, Game Mode: a program that says whether Steam's own screens have the input (its home and
 * library, or its menu, Quick Access or power menu over a game): `xprop -spy` of gamescope's
 * GAMESCOPE_FOCUSED_APP on the display Steam runs on, one line per change (SteamMenuLine). Started;
 * null where there is none (another system, no Game Mode, no xprop).
 */
QProcess *WatchSteamMenu(QObject *parent);
/** A line of WatchSteamMenu()'s program: 1 Steam's own screens (app 769), 0 a game or nothing, -1 another line. */
int SteamMenuLine(const QByteArray &line);
/** The commands that switch to `mode` (a coplay::GcMode), to try in turn: SteamOS's own first. */
QList<QStringList> ModeSwitchCommands(uint8_t mode);

/**
 * A network adapter, as far as waking from afar goes: Linux (NetworkManager, iw), from 1.0.0 also
 * Windows (Get-NetAdapterPowerManagement's Wake on Magic Packet and powercfg's wake_armed) and macOS
 * (pmset's womp, "Wake for network access", for its Wi-Fi and Ethernet ports).
 */
struct WakeAdapter
{
	QString name;      // "wlan0", "enp5s0"; "Ethernet"; "en0"
	QString mac;       // "aa:bb:cc:dd:ee:ff"
	bool wifi = false;
	bool up = false;   // connected now
	bool wakes = false; // a magic packet wakes the computer through it
	/** NetworkManager's connection on it (its UUID), for switching it on; Windows: its description; macOS: its port. */
	QString connection;
};
QList<WakeAdapter> WakeAdapters();
/** The adapters that are up and wake the computer: what the search answers say (GameComputerInfo::wake). */
QStringList WakeMacs();
/**
 * Switches waking by magic packet on (or back to the system's default) for every connected
 * adapter: through NetworkManager (the system may ask for permission), on Windows as an administrator
 * (Windows asks), on a Mac with pmset (macOS asks for the password). The words for the user.
 */
bool SetWake(bool on, QString *message);

/**
 * Whether this computer may sleep, restart or shut down (a coplay::GcPowerAction) at a paired
 * app's ask now: Linux asks logind (it may want a password from a program, or another user is
 * logged in), Windows whether it can sleep at all. `why` says it in words if not.
 */
bool CanPower(uint8_t action, QString *why);
/**
 * Whether the session ends before Power() runs, as sleeping or shutting down takes the network
 * with it; false where only doing it tells whether the system lets it (a Mac's restart and shut
 * down, which macOS may ask about on its screen): then the session ends once it said yes.
 */
bool PowerEndsSessionFirst(uint8_t action);
/** Sleeps, restarts or shuts down now (programs open here are closed); false and why if the system said no. */
bool Power(uint8_t action, QString *why);
/** The words for an action: "go to sleep", "restart", "shut down". */
QString PowerWords(uint8_t action);

/** Steam's installed games here (its libraries' app manifests), by name; `problem` says why there are none. */
std::vector<coplay::GcGame> SteamGames(QString *problem);
/** Hands a steam:// address to Steam here, starting Steam where it does not run; false and why if it cannot. */
bool OpenSteam(const QString &url, QString *why);

/** Windows: the commands' output to where it was sent (a file, a pipe), else to the console they
 *  were started from. */
void AttachConsole();

} // namespace HostSystem

#endif // PSRPT_HOSTSYSTEM_H
