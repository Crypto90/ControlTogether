// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_HOSTWAKE_H
#define PSRPT_HOSTWAKE_H

// What Windows and macOS say about waking from afar (HostSystem::WakeAdapters(), from 0.9.10), read
// from their commands' words: on its own, so that test/hostwake.cpp can check it with their output.

#include <QList>
#include <QString>
#include <QStringList>

namespace HostWake {

/** "AA-BB-CC-DD-EE-FF" or "aa:bb:…" as "aa:bb:cc:dd:ee:ff"; empty for anything that is no address. */
QString NormalMac(const QString &mac);

/**
 * macOS, `pmset -g`: whether "Wake for network access" is on (its line "womp 1"); the settings of
 * the power source in use.
 */
bool PmsetWakesForNetwork(const QString &pmset);

/** macOS, `networksetup -listallhardwareports`: one hardware port each. */
struct HardwarePort
{
	QString port;   // "Wi-Fi", "Ethernet", "Thunderbolt Bridge"
	QString device; // "en0"
	QString mac;    // "aa:bb:cc:dd:ee:ff", empty if it has none
};
QList<HardwarePort> ParseHardwarePorts(const QString &text);
/** A port a magic packet can reach: Wi-Fi, Ethernet, USB or Thunderbolt Ethernet, not a bridge or Thunderbolt's own networking. */
bool WakeablePort(const HardwarePort &port);

/**
 * Windows: what the PowerShell line of HostSystem::WakeAdapters() prints for each physical adapter,
 * "name|MAC|status|physical media type|WakeOnMagicPacket|interface description".
 */
struct WindowsAdapter
{
	QString name;
	QString mac;
	QString description;
	bool up = false;
	bool wifi = false;
	/** Its own "Wake on Magic Packet" is on. */
	bool magic = false;
};
QList<WindowsAdapter> ParseWindowsAdapters(const QString &text);
/** Windows, `powercfg /devicequery wake_armed`: the devices allowed to wake the computer, by name. */
QStringList ParseWakeArmed(const QString &text);
/**
 * Whether a magic packet wakes a Windows computer through this adapter: its own setting, and Windows
 * letting it wake the computer (when `armed` could be read: `armed_known`).
 */
bool WindowsAdapterWakes(const WindowsAdapter &adapter, const QStringList &armed, bool armed_known);

} // namespace HostWake

#endif // PSRPT_HOSTWAKE_H
