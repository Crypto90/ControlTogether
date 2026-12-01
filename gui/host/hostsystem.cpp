// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "hostsystem.h"
#include "hoststore.h"
#include "hostwake.h"

#include "appupdate.h"

#include <coplay/gamecomputer.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QNetworkInterface>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
#include <thread>
#elif defined(__APPLE__)
#include <csignal>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>
#else
#include <csignal>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#endif

#if defined(__APPLE__)
#include <IOKit/pwr_mgt/IOPMLib.h>
#endif

#if defined(__linux__) && PSRPT_PC_PIPEWIRE
#include "pcsource_p.h"
#endif

#if PSRPT_HOST_DBUS
#include "systemdinhibit.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QVariantMap>
#endif

namespace {

/** Runs a program and waits for it; its output in `output`. */
bool Run(const QString &program, const QStringList &args, QString *output = nullptr, int timeout_ms = 15000)
{
	QProcess p;
	p.setProcessChannelMode(QProcess::MergedChannels);
	p.start(program, args);
	if(!p.waitForFinished(timeout_ms))
	{
		p.kill();
		p.waitForFinished(1000);
		if(output)
			*output = QStringLiteral("%1 did not finish").arg(program);
		return false;
	}
	if(output)
		*output = QString::fromLocal8Bit(p.readAll()).trimmed();
	return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

#if !defined(_WIN32)
QString ReadLine(const QString &path)
{
	QFile f(path);
	if(!f.open(QIODevice::ReadOnly))
		return QString();
	return QString::fromUtf8(f.readLine()).trimmed();
}
#endif

#if defined(__APPLE__)
// The LaunchAgent, its log and the systemd unit keep their names of before 0.9.0, when the program
// was called psrpt-host: game computers of then have them, and the app's update looks for them
const char *kServiceLabel = "net.gamernova.psrpt-host";
#endif

} // namespace

QString HostSystem::SystemName()
{
#if defined(_WIN32)
	return QStringLiteral("windows");
#elif defined(__APPLE__)
	return QStringLiteral("macos");
#else
	return QStringLiteral("linux");
#endif
}

QString HostSystem::ComputerName()
{
#if defined(__APPLE__)
	// The name people gave it ("Nico's Mac mini"), not the network's
	QString name;
	if(Run(QStringLiteral("/usr/sbin/scutil"), { QStringLiteral("--get"), QStringLiteral("ComputerName") }, &name, 3000)
		&& !name.isEmpty())
		return name;
#endif
	QString host = QSysInfo::machineHostName();
	if(host.endsWith(QLatin1String(".local")))
		host.chop(6);
#if !defined(_WIN32) && !defined(__APPLE__)
	if(host.isEmpty() || host == QLatin1String("localhost"))
		host = ReadLine(QStringLiteral("/etc/hostname"));
	// SteamOS names every computer it is installed on "steamdeck", a Steam Machine too: then the
	// name says what it is (a name of its own, set with `set name`, comes before all of this)
	if(host == QLatin1String("steamdeck"))
		return DetectKind() == QLatin1String("steammachine") ? QStringLiteral("Steam Machine") : QStringLiteral("Steam Deck");
#endif
	return host.isEmpty() ? QStringLiteral("Game computer") : host;
}

QStringList HostSystem::Kinds()
{
	return { QStringLiteral("steamdeck"), QStringLiteral("steammachine"), QStringLiteral("tower"), QStringLiteral("minipc"),
		QStringLiteral("laptop"), QStringLiteral("macmini"), QStringLiteral("macbook") };
}

QString HostSystem::DetectKind()
{
#if defined(_WIN32)
	// SteamOS' hardware with Windows on it, by what its firmware says
	QSettings bios(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\BIOS"), QSettings::NativeFormat);
	const QString vendor = bios.value(QStringLiteral("SystemManufacturer")).toString();
	const QString product = bios.value(QStringLiteral("SystemProductName")).toString();
	if(vendor.contains(QLatin1String("Valve"), Qt::CaseInsensitive))
	{
		if(product.contains(QLatin1String("Jupiter"), Qt::CaseInsensitive) || product.contains(QLatin1String("Galileo"), Qt::CaseInsensitive))
			return QStringLiteral("steamdeck");
		return QStringLiteral("steammachine");
	}
	// With a battery: a laptop
	SYSTEM_POWER_STATUS power{};
	if(GetSystemPowerStatus(&power) && power.BatteryFlag != 128 && power.BatteryFlag != 255)
		return QStringLiteral("laptop");
	return QStringLiteral("tower");
#elif defined(__APPLE__)
	char model[128] = {};
	size_t size = sizeof(model) - 1;
	QString hw;
	if(sysctlbyname("hw.model", model, &size, nullptr, 0) == 0)
		hw = QString::fromLatin1(model);
	if(hw.startsWith(QLatin1String("MacBook")))
		return QStringLiteral("macbook");
	if(hw.startsWith(QLatin1String("Macmini")))
		return QStringLiteral("macmini");
	// Newer ones are all "MacNN,N": the model's name says what it is
	QString profile;
	Run(QStringLiteral("/usr/sbin/system_profiler"), { QStringLiteral("SPHardwareDataType") }, &profile, 8000);
	if(profile.contains(QLatin1String("Model Name: MacBook")))
		return QStringLiteral("macbook");
	if(profile.contains(QLatin1String("Model Name: Mac Pro")))
		return QStringLiteral("tower");
	// Mac mini, Mac Studio, iMac: a desktop Mac
	return QStringLiteral("macmini");
#else
	const QString vendor = ReadLine(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
	const QString product = ReadLine(QStringLiteral("/sys/class/dmi/id/product_name"));
	if(vendor.contains(QLatin1String("Valve"), Qt::CaseInsensitive))
	{
		if(product == QLatin1String("Jupiter") || product == QLatin1String("Galileo"))
			return QStringLiteral("steamdeck");
		return QStringLiteral("steammachine");
	}
	// SMBIOS' chassis types
	const int chassis = ReadLine(QStringLiteral("/sys/class/dmi/id/chassis_type")).toInt();
	switch(chassis)
	{
		case 8: case 9: case 10: case 14: case 30: case 31: case 32:
			return QStringLiteral("laptop");
		case 35: case 36:
			return QStringLiteral("minipc");
		default:
			break;
	}
	// A battery is the other sign of a laptop
	if(QDir(QStringLiteral("/sys/class/power_supply")).entryList({ QStringLiteral("BAT*") }, QDir::AllEntries).size() > 0)
		return QStringLiteral("laptop");
	return QStringLiteral("tower");
#endif
}

// ------------------------------------------------------------------ the PIN on the screen

#if PSRPT_HOST_DBUS
static uint g_notification = 0;
#endif
#if defined(_WIN32)
static const wchar_t kPinTitle[] = L"ControlTogether: PIN for pairing";
#endif

#if defined(__linux__)
/**
 * The program that draws the PIN over Steam's Game Mode (pinoverlay.h): psrpt-pin-overlay in
 * controltogether-host's own AppImage, the app's program in the app's.
 */
static QString OverlayProgram()
{
	const QString own = QCoreApplication::applicationDirPath() + QStringLiteral("/psrpt-pin-overlay");
	if(QFileInfo(own).isExecutable())
		return own;
	return QCoreApplication::applicationDirPath() + QStringLiteral("/PSRemotePlayTogether");
}

/** Steam's Game Mode runs (gamescope), and the app's program is there to draw over it. */
static bool GameModeOverlay()
{
#if PSRPT_PC_PIPEWIRE
	return PcLinux::GamescopeRunning() && QFileInfo(OverlayProgram()).isExecutable();
#else
	return false;
#endif
}

/**
 * Where gamescope's X11 windows are: the display Steam itself runs on, read from Steam's
 * environment (this service, started by systemd, may have none or another).
 */
static QProcessEnvironment GameModeEnvironment()
{
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	const uid_t me = getuid();
	for(const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
	{
		if(ReadLine(QStringLiteral("/proc/%1/comm").arg(pid)) != QLatin1String("steam")
			|| QFileInfo(QStringLiteral("/proc/%1").arg(pid)).ownerId() != me)
			continue;
		QFile environ(QStringLiteral("/proc/%1/environ").arg(pid));
		if(!environ.open(QIODevice::ReadOnly))
			continue;
		for(const QByteArray &entry : environ.readAll().split('\0'))
		{
			for(const char *key : { "DISPLAY", "XAUTHORITY" })
			{
				const QByteArray prefix = QByteArray(key) + '=';
				if(entry.startsWith(prefix))
					env.insert(QString::fromLatin1(key), QString::fromLocal8Bit(entry.mid(prefix.size())));
			}
		}
		break;
	}
	if(!env.contains(QStringLiteral("DISPLAY")))
		env.insert(QStringLiteral("DISPLAY"), QStringLiteral(":0"));
	env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
	return env;
}

static QProcess *g_overlay = nullptr;
#endif

QList<HostSystem::WakeAdapter> HostSystem::WakeAdapters()
{
	QList<WakeAdapter> list;
#if defined(__linux__)
	// The connections NetworkManager has up, by device: to read and to change their wake setting
	QHash<QString, QString> connection_of;
	QString active;
	if(Run(QStringLiteral("nmcli"), { QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("UUID,DEVICE"),
			QStringLiteral("connection"), QStringLiteral("show"), QStringLiteral("--active") }, &active, 3000))
	{
		for(const QString &line : active.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
		{
			const int colon = line.indexOf(QLatin1Char(':'));
			if(colon > 0)
				connection_of[line.mid(colon + 1)] = line.left(colon);
		}
	}
	const QStringList names = QDir(QStringLiteral("/sys/class/net")).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System);
	for(const QString &name : names)
	{
		const QString base = QStringLiteral("/sys/class/net/") + name;
		// Real adapters only: a device of their own (no lo, bridges, tunnels, VPNs)
		if(!QFileInfo::exists(base + QStringLiteral("/device")))
			continue;
		WakeAdapter a;
		a.name = name;
		a.mac = ReadLine(base + QStringLiteral("/address"));
		a.up = ReadLine(base + QStringLiteral("/operstate")) == QLatin1String("up");
		a.connection = connection_of.value(name);
		const QString phy = ReadLine(base + QStringLiteral("/phy80211/name"));
		a.wifi = !phy.isEmpty();
		if(a.wifi)
		{
			// Wi-Fi: WoWLAN on, with the magic packet among what wakes it
			QString shown;
			Run(QStringLiteral("iw"), { QStringLiteral("phy"), phy, QStringLiteral("wowlan"), QStringLiteral("show") }, &shown, 3000);
			a.wakes = shown.contains(QLatin1String("WoWLAN is enabled")) && shown.contains(QLatin1String("magic packet"));
		}
		else if(!a.connection.isEmpty())
		{
			// Wired: what NetworkManager sets on it (reading the adapter itself needs root)
			QString wol;
			Run(QStringLiteral("nmcli"), { QStringLiteral("-g"), QStringLiteral("802-3-ethernet.wake-on-lan"),
				QStringLiteral("connection"), QStringLiteral("show"), a.connection }, &wol, 3000);
			a.wakes = wol.contains(QLatin1String("magic"));
		}
		list.append(a);
	}
#elif defined(_WIN32)
	// Each physical adapter, and whether a magic packet wakes the computer through it: its own "Wake
	// on Magic Packet" (Get-NetAdapterPowerManagement), and Windows letting it wake the computer
	// (powercfg's wake_armed, "Allow this device to wake the computer" in the Device Manager)
	QString adapters;
	Run(QStringLiteral("powershell.exe"), { QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-Command"),
		QStringLiteral("$ErrorActionPreference='SilentlyContinue'; Get-NetAdapter -Physical | ForEach-Object { "
			"$p = Get-NetAdapterPowerManagement -Name $_.Name; "
			"'{0}|{1}|{2}|{3}|{4}|{5}' -f $_.Name, $_.MacAddress, $_.Status, $_.PhysicalMediaType, $p.WakeOnMagicPacket, $_.InterfaceDescription }") },
		&adapters, 15000);
	QString armed_text;
	const bool armed_known = Run(QStringLiteral("powercfg.exe"), { QStringLiteral("/devicequery"), QStringLiteral("wake_armed") }, &armed_text, 10000);
	const QStringList armed = HostWake::ParseWakeArmed(armed_text);
	for(const HostWake::WindowsAdapter &w : HostWake::ParseWindowsAdapters(adapters))
	{
		WakeAdapter a;
		a.name = w.name;
		a.mac = w.mac;
		a.wifi = w.wifi;
		a.up = w.up;
		a.wakes = HostWake::WindowsAdapterWakes(w, armed, armed_known);
		a.connection = w.description;
		list.append(a);
	}
#elif defined(__APPLE__)
	// "Wake for network access" (pmset's womp, in System Settings under Energy or Battery): the Mac
	// wakes for a magic packet through its adapters; Ethernet surely, Wi-Fi where the Mac can
	QString pmset;
	Run(QStringLiteral("pmset"), { QStringLiteral("-g") }, &pmset, 5000);
	const bool womp = HostWake::PmsetWakesForNetwork(pmset);
	QString ports;
	Run(QStringLiteral("networksetup"), { QStringLiteral("-listallhardwareports") }, &ports, 5000);
	for(const HostWake::HardwarePort &port : HostWake::ParseHardwarePorts(ports))
	{
		if(!HostWake::WakeablePort(port))
			continue;
		WakeAdapter a;
		a.name = port.device;
		a.mac = port.mac;
		a.wifi = port.port.contains(QLatin1String("Wi-Fi")) || port.port.contains(QLatin1String("AirPort"));
		// Connected: up, running, and with an address of its own
		const QNetworkInterface nic = QNetworkInterface::interfaceFromName(port.device);
		if(nic.isValid() && (nic.flags() & QNetworkInterface::IsUp) && (nic.flags() & QNetworkInterface::IsRunning))
		{
			for(const QNetworkAddressEntry &e : nic.addressEntries())
				a.up = a.up || e.ip().protocol() == QAbstractSocket::IPv4Protocol;
		}
		a.wakes = womp;
		a.connection = port.port;
		list.append(a);
	}
#endif
	return list;
}

QStringList HostSystem::WakeMacs()
{
	// Trying the app's waking without changing the system (PSRPT_TEST_WAKE=aa:bb:cc:dd:ee:ff,...)
	const QString test = qEnvironmentVariable("PSRPT_TEST_WAKE");
	if(!test.isEmpty())
		return test.split(QLatin1Char(','), Qt::SkipEmptyParts);
	QStringList macs;
	for(const WakeAdapter &a : WakeAdapters())
	{
		if(a.up && a.wakes && !a.mac.isEmpty())
			macs.append(a.mac);
	}
	return macs;
}

bool HostSystem::SetWake(bool on, QString *message)
{
#if defined(__linux__)
	QStringList done, failed;
	for(const WakeAdapter &a : WakeAdapters())
	{
		if(!a.up || a.connection.isEmpty())
			continue;
		const QString setting = a.wifi ? QStringLiteral("802-11-wireless.wake-on-wlan") : QStringLiteral("802-3-ethernet.wake-on-lan");
		QString said;
		if(!Run(QStringLiteral("nmcli"), { QStringLiteral("connection"), QStringLiteral("modify"), a.connection, setting,
				on ? QStringLiteral("magic") : QStringLiteral("default") }, &said, 60000))
		{
			failed.append(QStringLiteral("%1: %2").arg(a.name, said.isEmpty() ? QStringLiteral("NetworkManager said no") : said));
			continue;
		}
		// Taken over when the connection comes up: once more now (Wi-Fi drops for a few seconds)
		Run(QStringLiteral("nmcli"), { QStringLiteral("connection"), QStringLiteral("up"), a.connection }, &said, 60000);
		done.append(a.name);
	}
	if(!failed.isEmpty())
	{
		*message = QStringLiteral("Not switched %1: %2").arg(on ? QStringLiteral("on") : QStringLiteral("off"), failed.join(QStringLiteral("; ")));
		return false;
	}
	if(done.isEmpty())
	{
		*message = QStringLiteral("No connected network adapter that NetworkManager looks after.");
		return false;
	}
	*message = on ? QStringLiteral("Waking from afar switched on for %1.").arg(done.join(QStringLiteral(", ")))
		: QStringLiteral("Waking from afar back as the system had it for %1.").arg(done.join(QStringLiteral(", ")));
	return true;
#elif defined(_WIN32)
	// As an administrator (Windows asks): for each connected physical adapter its own Wake on Magic
	// Packet, and Windows letting it wake the computer. The script travels encoded: names with quotes
	const QString script = QStringLiteral("$ErrorActionPreference='Stop'; Get-NetAdapter -Physical | Where-Object Status -eq 'Up' | "
		"ForEach-Object { Set-NetAdapterPowerManagement -Name $_.Name -WakeOnMagicPacket %1; powercfg.exe %2 $_.InterfaceDescription }")
		.arg(on ? QStringLiteral("Enabled") : QStringLiteral("Disabled"), on ? QStringLiteral("/deviceenablewake") : QStringLiteral("/devicedisablewake"));
	const QByteArray utf16(reinterpret_cast<const char *>(script.utf16()), script.size() * 2);
	const QString encoded = QString::fromLatin1(utf16.toBase64());
	QString said;
	const bool ran = Run(QStringLiteral("powershell.exe"), { QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-Command"),
		QStringLiteral("Start-Process powershell.exe -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-EncodedCommand','%1'").arg(encoded) },
		&said, 120000);
	QStringList now;
	for(const WakeAdapter &a : WakeAdapters())
	{
		if(a.up && a.wakes == on)
			now.append(a.name);
	}
	if(!ran || now.isEmpty())
	{
		*message = QStringLiteral("Not switched %1%2. In the Device Manager, the network adapter's Power Management: \"Allow this device to wake the computer\", and under Advanced: \"Wake on Magic Packet\".")
			.arg(on ? QStringLiteral("on") : QStringLiteral("off"), said.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(said.section(QLatin1Char('\n'), 0, 0)));
		return false;
	}
	*message = on ? QStringLiteral("Waking from afar switched on for %1.").arg(now.join(QStringLiteral(", ")))
		: QStringLiteral("Waking from afar switched off for %1.").arg(now.join(QStringLiteral(", ")));
	return true;
#elif defined(__APPLE__)
	// "Wake for network access": pmset as an administrator (macOS asks for the password on the screen)
	const QString command = QStringLiteral("/usr/bin/pmset -a womp %1").arg(on ? 1 : 0);
	QString said;
	if(!Run(QStringLiteral("osascript"), { QStringLiteral("-e"),
			QStringLiteral("do shell script \"%1\" with administrator privileges").arg(command) }, &said, 180000))
	{
		*message = QStringLiteral("Not switched %1%2. In a terminal: sudo pmset -a womp %3 (or System Settings, Energy: Wake for network access).")
			.arg(on ? QStringLiteral("on") : QStringLiteral("off"), said.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(said), on ? QStringLiteral("1") : QStringLiteral("0"));
		return false;
	}
	*message = on ? QStringLiteral("Wake for network access switched on (pmset womp 1).")
		: QStringLiteral("Wake for network access switched off (pmset womp 0).");
	return true;
#else
	(void)on;
	*message = QStringLiteral("On this system, Wake-on-LAN is switched on in its network settings.");
	return false;
#endif
}

QProcess *HostSystem::WatchSteamMenu(QObject *parent)
{
#if PSRPT_PC_PIPEWIRE
	if(!PcLinux::GamescopeRunning())
		return nullptr;
	const QString xprop = QStandardPaths::findExecutable(QStringLiteral("xprop"));
	if(xprop.isEmpty())
		return nullptr;
	auto *watch = new QProcess(parent);
	// Gamescope's X display, as Steam has it; -spy prints the property again at each change
	watch->setProcessEnvironment(GameModeEnvironment());
	watch->setProcessChannelMode(QProcess::MergedChannels);
	watch->start(xprop, { QStringLiteral("-root"), QStringLiteral("-spy"), QStringLiteral("GAMESCOPE_FOCUSED_APP") });
	return watch;
#else
	(void)parent;
	return nullptr;
#endif
}

int HostSystem::SteamMenuLine(const QByteArray &line)
{
	// "GAMESCOPE_FOCUSED_APP(CARDINAL) = 769", or "GAMESCOPE_FOCUSED_APP:  not found." when nothing has it
	const QByteArray text = line.trimmed();
	if(!text.startsWith("GAMESCOPE_FOCUSED_APP"))
		return -1;
	const qsizetype equals = text.indexOf('=');
	if(equals < 0)
		return 0;
	bool ok = false;
	const uint value = text.mid(equals + 1).split(',').value(0).trimmed().toUInt(&ok);
	// Steam's own windows (its client, its menus and overlay) are app 769 to gamescope
	return ok && value == 769 ? 1 : 0;
}

uint8_t HostSystem::SwitchableMode()
{
#if PSRPT_PC_PIPEWIRE
	if(ModeSwitchCommands(coplay::kGcModeGame).isEmpty())
		return coplay::kGcModeNone;
	return PcLinux::GamescopeRunning() ? coplay::kGcModeGame : coplay::kGcModeDesktop;
#else
	return coplay::kGcModeNone;
#endif
}

QList<QStringList> HostSystem::ModeSwitchCommands(uint8_t mode)
{
	QList<QStringList> commands;
#if defined(__linux__)
	const bool desktop = mode == coplay::kGcModeDesktop;
	// SteamOS 3.7 and later: steamosctl, as the Steam client switches (the desktop it starts
	// with is the system's default one, e.g. Plasma on Wayland)
	const QString ctl = QStandardPaths::findExecutable(QStringLiteral("steamosctl"));
	if(!ctl.isEmpty())
		commands.append({ ctl, desktop ? QStringLiteral("switch-to-desktop-mode") : QStringLiteral("switch-to-game-mode") });
	// Older SteamOS, and the systems that copy it (Bazzite, ChimeraOS): the older command
	const QString select = QStandardPaths::findExecutable(QStringLiteral("steamos-session-select"));
	if(!select.isEmpty())
		commands.append({ select, desktop ? QStringLiteral("plasma") : QStringLiteral("gamescope") });
#else
	(void)mode;
#endif
	return commands;
}


bool HostSystem::CanNotify()
{
#if defined(__linux__)
	// Game Mode shows no notifications: the PIN is drawn over the game instead
	if(GameModeOverlay())
		return true;
#endif
#if PSRPT_HOST_DBUS
	QDBusConnection bus = QDBusConnection::sessionBus();
	return bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.Notifications"));
#elif defined(__APPLE__) || defined(_WIN32)
	return true;
#else
	return false;
#endif
}

static QString PinGrouped(const QString &pin)
{
	return pin.size() == 8 ? pin.left(4) + QLatin1Char(' ') + pin.mid(4) : pin;
}

void HostSystem::ShowPin(const QString &pin, const QString &app_name, int seconds)
{
#if defined(__linux__)
	if(GameModeOverlay())
	{
		HidePin();
		g_overlay = new QProcess();
		g_overlay->setProcessEnvironment(GameModeEnvironment());
		g_overlay->setProcessChannelMode(QProcess::ForwardedChannels);
		g_overlay->start(OverlayProgram(), { QStringLiteral("--gamescope-pin"), pin, app_name, QString::number(seconds) });
		return;
	}
#endif
	const QString title = QStringLiteral("PIN for pairing: %1").arg(PinGrouped(pin));
	const QString body = QStringLiteral("\"%1\" wants to play on this game computer. Type this PIN in the app. It works for %2 minutes.")
		.arg(app_name.isEmpty() ? QStringLiteral("An app") : app_name).arg(qMax(1, (seconds + 59) / 60));
#if PSRPT_HOST_DBUS
	QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
		QStringLiteral("/org/freedesktop/Notifications"), QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
	QVariantMap hints;
	// Critical: it stays until it is used or taken away
	hints[QStringLiteral("urgency")] = QVariant::fromValue<uchar>(2);
	m << QStringLiteral("ControlTogether") << g_notification << QStringLiteral("input-gaming") << title << body
		<< QStringList() << hints << seconds * 1000;
	QDBusReply<uint> reply = QDBusConnection::sessionBus().call(m, QDBus::Block, 3000);
	if(reply.isValid())
		g_notification = reply.value();
#elif defined(__APPLE__)
	auto quoted = [](QString s) { return QLatin1Char('"') + s.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\"")) + QLatin1Char('"'); };
	QProcess::startDetached(QStringLiteral("/usr/bin/osascript"), { QStringLiteral("-e"),
		QStringLiteral("display notification %1 with title %2 sound name \"Glass\"").arg(quoted(body), quoted(title)) });
#elif defined(_WIN32)
	HidePin();
	const std::wstring text = (title + QStringLiteral("\n\n") + body).toStdWString();
	// A window of its own that stays in front, on a thread of its own: the service goes on
	std::thread([text]() {
		MessageBoxW(nullptr, text.c_str(), kPinTitle, MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
	}).detach();
#else
	Q_UNUSED(title);
	Q_UNUSED(body);
#endif
}

void HostSystem::HidePin()
{
#if defined(__linux__)
	if(g_overlay)
	{
		g_overlay->terminate();
		if(!g_overlay->waitForFinished(2000))
			g_overlay->kill();
		g_overlay->waitForFinished(1000);
		delete g_overlay;
		g_overlay = nullptr;
	}
#endif
#if PSRPT_HOST_DBUS
	if(g_notification)
	{
		QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
			QStringLiteral("/org/freedesktop/Notifications"), QStringLiteral("org.freedesktop.Notifications"),
			QStringLiteral("CloseNotification"));
		m << g_notification;
		QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
		g_notification = 0;
	}
#elif defined(_WIN32)
	if(HWND w = FindWindowW(nullptr, kPinTitle))
		PostMessageW(w, WM_CLOSE, 0, 0);
#endif
}

// ------------------------------------------------------------------ starting with the session

QStringList HostSystem::ServiceCommand()
{
	// Inside an AppImage this program sits in a folder that is gone once it ends: the AppImage
	// itself is what starts it again (the app's hands "controltogether-host ..." to this program)
	const QString appimage = qEnvironmentVariable("APPIMAGE");
	if(!appimage.isEmpty())
	{
		// Its own download, from where it stays (install puts it there): nothing in front of the command
		if(!CameWithApp() && !OwnDownloadPath().isEmpty())
			return { OwnDownloadPath(), QStringLiteral("run") };
		return { appimage, QStringLiteral("controltogether-host"), QStringLiteral("run") };
	}
	return { QCoreApplication::applicationFilePath(), QStringLiteral("run") };
}

QString HostSystem::OwnProgram()
{
	const QString appimage = qEnvironmentVariable("APPIMAGE");
	return appimage.isEmpty() ? QCoreApplication::applicationFilePath() : appimage;
}

bool HostSystem::CameWithApp()
{
#if defined(_WIN32)
	return QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/PSRemotePlayTogether.exe"));
#else
	return QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/PSRemotePlayTogether"));
#endif
}

QString HostSystem::OwnDownloadPath()
{
	// Linux and SteamOS have it. (On a Mac nothing sets APPIMAGE, so it only counts there when
	// tried out by hand with a made-up AppImage.)
#if !defined(_WIN32)
	return QString::fromStdString(appupdate::HostAppImagePath(qEnvironmentVariable("XDG_DATA_HOME").toStdString(),
		QDir::homePath().toStdString()));
#else
	return QString();
#endif
}

bool HostSystem::OwnDownload()
{
	return !qEnvironmentVariable("APPIMAGE").isEmpty() && !CameWithApp();
}

QString HostSystem::FileIdentity(const QString &path)
{
#if defined(_WIN32)
	const QFileInfo info(path);
	if(!info.exists())
		return QString();
	return QStringLiteral("%1 %2 %3").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch())
		.arg(info.birthTime().toMSecsSinceEpoch());
#else
	struct stat st{};
	if(::stat(QFile::encodeName(path).constData(), &st) != 0)
		return QString();
#if defined(__APPLE__)
	const qint64 changed = static_cast<qint64>(st.st_mtimespec.tv_sec) * 1000000000 + st.st_mtimespec.tv_nsec;
#else
	const qint64 changed = static_cast<qint64>(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec;
#endif
	return QStringLiteral("%1:%2 %3 %4").arg(static_cast<qulonglong>(st.st_dev)).arg(static_cast<qulonglong>(st.st_ino))
		.arg(static_cast<qint64>(st.st_size)).arg(changed);
#endif
}

QString HostSystem::InstalledProgram()
{
#if defined(_WIN32)
	return QString();
#elif defined(__APPLE__)
	if(!QFileInfo::exists(ServiceFile()))
		return QString();
	const QStringList args = QSettings(ServiceFile(), QSettings::NativeFormat).value(QStringLiteral("ProgramArguments")).toStringList();
	return args.isEmpty() ? QString() : args.first();
#else
	QFile unit(ServiceFile());
	if(!unit.open(QIODevice::ReadOnly))
		return QString();
	return QString::fromStdString(appupdate::UnitProgram(unit.read(64 * 1024).toStdString()));
#endif
}

bool HostSystem::StartedAsService()
{
#if defined(_WIN32)
	return false;
#elif defined(__APPLE__)
	// launchd names the job a program belongs to in its environment
	return qEnvironmentVariable("XPC_SERVICE_NAME") == QLatin1String(kServiceLabel);
#else
	// systemd puts a service's processes in a control group of the service's name
	QFile cgroup(QStringLiteral("/proc/self/cgroup"));
	return cgroup.open(QIODevice::ReadOnly) && cgroup.readAll().contains("/psrpt-host.service");
#endif
}

void HostSystem::ReloadServiceDefinition()
{
#if !defined(_WIN32) && !defined(__APPLE__)
	Run(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("daemon-reload") });
#endif
}

#if !defined(_WIN32)
/**
 * Whether an app plays on the running service now: asked the way an app asks (its search answer
 * says busy), so that a service of any version answers. A session is never cut by `install`.
 */
static bool PlaysNow()
{
	HostStore store;
	if(!store.RunningPid())
		return false;
	coplay::Address here;
	if(!coplay::ParseAddress("127.0.0.1", store.LoadSettings().port, here))
		return false;
	const std::vector<coplay::GameComputerInfo> found = coplay::FindGameComputers({ here }, 700);
	return !found.empty() && found.front().busy;
}
#endif

#if defined(__linux__)
/** Its own download into the place where it stays: written next to it, then put in place in one step. */
static bool PlaceOwnDownload(const QString &from, const QString &place, QString *error)
{
	if(QFileInfo(from).canonicalFilePath() == QFileInfo(place).canonicalFilePath())
		return true;
	if(!QDir().mkpath(QFileInfo(place).absolutePath()))
	{
		*error = QStringLiteral("Could not make the folder %1.").arg(QFileInfo(place).absolutePath());
		return false;
	}
	const QString part = place + QStringLiteral(".part-%1").arg(QCoreApplication::applicationPid());
	QFile::remove(part);
	if(!QFile::copy(from, part))
	{
		*error = QStringLiteral("Could not copy %1 to %2.").arg(from, place);
		return false;
	}
	QFile::setPermissions(part, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
		| QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
	// Over one that runs, too: it goes on running from the old file until it starts anew
	if(std::rename(QFile::encodeName(part).constData(), QFile::encodeName(place).constData()) != 0)
	{
		QFile::remove(part);
		*error = QStringLiteral("Could not put it in place at %1.").arg(place);
		return false;
	}
	return true;
}
#endif

QString HostSystem::ServiceFile()
{
#if defined(_WIN32)
	return QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run, \"PSRemotePlayTogether game computer\"");
#elif defined(__APPLE__)
	return QDir::homePath() + QStringLiteral("/Library/LaunchAgents/%1.plist").arg(QLatin1String(kServiceLabel));
#else
	QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
	if(base.isEmpty())
		base = QDir::homePath() + QStringLiteral("/.config");
	// Named as before 0.9.0 (appupdate::HostUnitPath)
	return base + QStringLiteral("/systemd/user/psrpt-host.service");
#endif
}

#if defined(_WIN32)
static const char kRunKey[] = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const char kRunValue[] = "PSRemotePlayTogether game computer";

static QString QuotedCommand(const QStringList &command)
{
	QStringList parts;
	for(const QString &c : command)
		parts.append(c.contains(QLatin1Char(' ')) ? QLatin1Char('"') + QDir::toNativeSeparators(c) + QLatin1Char('"') : QDir::toNativeSeparators(c));
	return parts.join(QLatin1Char(' '));
}
#endif

bool HostSystem::ServiceInstalled()
{
#if defined(_WIN32)
	QSettings run(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
	return run.contains(QString::fromLatin1(kRunValue));
#else
	return QFileInfo::exists(ServiceFile());
#endif
}

QString HostSystem::ServiceDefinition()
{
	const QStringList command = ServiceCommand();
#if defined(_WIN32)
	return QuotedCommand(command);
#elif defined(__APPLE__)
	QString args;
	for(const QString &c : command)
		args += QStringLiteral("\t\t<string>%1</string>\n").arg(c.toHtmlEscaped());
	const QString log = QDir::homePath() + QStringLiteral("/Library/Logs/psrpt-host.log");
	return QStringLiteral(
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\">\n<dict>\n"
		"\t<key>Label</key>\n\t<string>%1</string>\n"
		"\t<key>ProgramArguments</key>\n\t<array>\n%2\t</array>\n"
		"\t<key>RunAtLoad</key>\n\t<true/>\n"
		"\t<key>KeepAlive</key>\n\t<dict>\n\t\t<key>SuccessfulExit</key>\n\t\t<false/>\n\t</dict>\n"
		"\t<key>ProcessType</key>\n\t<string>Interactive</string>\n"
		"\t<key>StandardOutPath</key>\n\t<string>%3</string>\n"
		"\t<key>StandardErrorPath</key>\n\t<string>%3</string>\n"
		"</dict>\n</plist>\n").arg(QLatin1String(kServiceLabel), args, log.toHtmlEscaped());
#else
	QStringList quoted;
	for(QString c : command)
	{
		// systemd's specifiers begin with a %
		c.replace(QLatin1Char('%'), QStringLiteral("%%"));
		quoted.append(c.contains(QLatin1Char(' ')) ? QLatin1Char('"') + c + QLatin1Char('"') : c);
	}
	// KillMode=mixed: a stop asks the program alone to end. Asked together with it, the AppImage's
	// own mount (its other process) ends first, and the program's last steps crash (SIGBUS).
	return QStringLiteral(
		"[Unit]\n"
		"Description=ControlTogether game computer (controltogether-host)\n"
		"Documentation=https://github.com/Crypto90/ControlTogether/blob/main/docs/game-computer.md\n"
		"After=graphical-session.target pipewire.service\n"
		"Wants=pipewire.service\n"
		"\n"
		"[Service]\n"
		"ExecStart=%1\n"
		"Restart=always\n"
		"RestartSec=5\n"
		"KillMode=mixed\n"
		"\n"
		"[Install]\n"
		"WantedBy=default.target\n").arg(quoted.join(QLatin1Char(' ')));
#endif
}

bool HostSystem::InstallService(QString *message)
{
#if defined(_WIN32)
	const QStringList command = ServiceCommand();
	{
		QSettings run(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
		run.setValue(QString::fromLatin1(kRunValue), ServiceDefinition());
		run.sync();
		if(run.status() != QSettings::NoError)
		{
			*message = QStringLiteral("Windows did not take the entry for starting with your login.");
			return false;
		}
	}
	if(HostStore().RunningPid())
	{
		*message = QStringLiteral("It starts with your Windows login from now on, and it already runs.");
		return true;
	}
	const bool started = QProcess::startDetached(command.first(), command.mid(1));
	*message = started ? QStringLiteral("It starts with your Windows login from now on, and runs now.")
		: QStringLiteral("It starts with your Windows login from now on, but could not be started now.");
	return true;
#elif defined(__APPLE__)
	const QString path = ServiceFile();
	QDir().mkpath(QFileInfo(path).absolutePath());
	const QString plist = ServiceDefinition();
	QSaveFile f(path);
	if(!f.open(QIODevice::WriteOnly) || f.write(plist.toUtf8()) < 0 || !f.commit())
	{
		*message = QStringLiteral("Could not write %1.").arg(path);
		return false;
	}
	const QString domain = QStringLiteral("gui/%1").arg(getuid());
	if(PlaysNow())
	{
		// Not now: the session goes on, and the service starts anew once nobody plays on it
		*message = QStringLiteral("It starts with your login from now on (%1). An app plays on it right now, so the running one "
			"goes on; it changes to this version once nobody plays on it, at the latest with your next login.").arg(path);
		return true;
	}
	// Loaded again if it was: the new file counts
	Run(QStringLiteral("/bin/launchctl"), { QStringLiteral("bootout"), domain + QLatin1Char('/') + QLatin1String(kServiceLabel) });
	QString out;
	if(!Run(QStringLiteral("/bin/launchctl"), { QStringLiteral("bootstrap"), domain, path }, &out))
	{
		*message = QStringLiteral("Written to %1, but launchctl did not start it: %2").arg(path, out);
		return false;
	}
	*message = QStringLiteral("It starts with your login from now on (%1), and runs now. Its log: %2")
		.arg(path, QDir::homePath() + QStringLiteral("/Library/Logs/psrpt-host.log"));
	return true;
#else
	// Its own download, wherever it was downloaded to: a copy where it stays, and that copy is
	// what the service starts (the downloaded file can go)
	QString placed;
	if(OwnDownload() && !OwnDownloadPath().isEmpty())
	{
		QString error;
		if(!PlaceOwnDownload(qEnvironmentVariable("APPIMAGE"), OwnDownloadPath(), &error))
		{
			*message = error;
			return false;
		}
		if(QFileInfo(qEnvironmentVariable("APPIMAGE")).canonicalFilePath() != QFileInfo(OwnDownloadPath()).canonicalFilePath())
			placed = QStringLiteral(" It is kept at %1 now (the file you started can go); its commands: %1 COMMAND.").arg(OwnDownloadPath());
	}
	const QString path = ServiceFile();
	QDir().mkpath(QFileInfo(path).absolutePath());
	const QString unit = ServiceDefinition();
	QSaveFile f(path);
	if(!f.open(QIODevice::WriteOnly) || f.write(unit.toUtf8()) < 0 || !f.commit())
	{
		*message = QStringLiteral("Could not write %1.").arg(path);
		return false;
	}
	QString out;
	Run(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("daemon-reload") }, &out);
	if(!Run(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("enable"), QStringLiteral("--now"),
			QStringLiteral("psrpt-host.service") }, &out))
	{
		*message = QStringLiteral("Written to %1, but systemd did not start it: %2").arg(path, out);
		return false;
	}
	if(PlaysNow())
	{
		// Not now: the session goes on, and the service starts anew once nobody plays on it
		*message = QStringLiteral("It starts with your login from now on (%1).%2 An app plays on it right now, so the running one "
			"goes on; it changes to this version once nobody plays on it, at the latest with your next login. "
			"Its log: journalctl --user -u psrpt-host").arg(path, placed);
		return true;
	}
	// A running one is started anew, with this program
	Run(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("psrpt-host.service") });
	*message = QStringLiteral("It starts with your login from now on (%1), and runs now.%2 Its log: journalctl --user -u psrpt-host")
		.arg(path, placed);
	return true;
#endif
}

bool HostSystem::UninstallService(QString *message)
{
#if defined(_WIN32)
	{
		QSettings run(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
		run.remove(QString::fromLatin1(kRunValue));
	}
	HostStore store;
	if(const qint64 pid = store.RunningPid())
	{
		StopProcess(pid);
		store.ClearPid();
	}
	*message = QStringLiteral("It no longer starts with your Windows login, and it has stopped.");
	return true;
#elif defined(__APPLE__)
	const QString domain = QStringLiteral("gui/%1").arg(getuid());
	Run(QStringLiteral("/bin/launchctl"), { QStringLiteral("bootout"), domain + QLatin1Char('/') + QLatin1String(kServiceLabel) });
	const QString path = ServiceFile();
	if(QFileInfo::exists(path) && !QFile::remove(path))
	{
		*message = QStringLiteral("Stopped, but %1 could not be removed.").arg(path);
		return false;
	}
	*message = QStringLiteral("Stopped, and it no longer starts with your login.");
	return true;
#else
	Run(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("disable"), QStringLiteral("--now"),
		QStringLiteral("psrpt-host.service") });
	const QString path = ServiceFile();
	if(QFileInfo::exists(path) && !QFile::remove(path))
	{
		*message = QStringLiteral("Stopped, but %1 could not be removed.").arg(path);
		return false;
	}
	Run(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("daemon-reload") });
	*message = QStringLiteral("Stopped, and it no longer starts with your login.");
	return true;
#endif
}

void HostSystem::KeepAwake(bool on)
{
#if PSRPT_HOST_DBUS
	// The app's own inhibitor, held as long as somebody plays: no suspend, no idle action
	static SystemdInhibit *inhibit = nullptr;
	if(!inhibit)
		inhibit = new SystemdInhibit(QStringLiteral("controltogether-host"), QStringLiteral("An app plays on this game computer"),
			QStringLiteral("sleep:idle"), QStringLiteral("block"), QCoreApplication::instance());
	if(on)
	{
		inhibit->release();
		inhibit->inhibit();
	}
	else
		inhibit->release();
#elif defined(__APPLE__)
	static IOPMAssertionID display = kIOPMNullAssertionID;
	if(on && display == kIOPMNullAssertionID)
		IOPMAssertionCreateWithName(kIOPMAssertPreventUserIdleDisplaySleep, kIOPMAssertionLevelOn,
			CFSTR("An app plays on this game computer"), &display);
	else if(!on && display != kIOPMNullAssertionID)
	{
		IOPMAssertionRelease(display);
		display = kIOPMNullAssertionID;
	}
#elif defined(_WIN32)
	// For the calling thread: the main one, which lives as long as the service
	SetThreadExecutionState(on ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED) : ES_CONTINUOUS);
#else
	Q_UNUSED(on);
#endif
}

void HostSystem::StopProcess(qint64 pid)
{
#if defined(_WIN32)
	if(HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(pid)))
	{
		TerminateProcess(h, 0);
		CloseHandle(h);
	}
#else
	kill(static_cast<pid_t>(pid), SIGTERM);
#endif
}

#if defined(_WIN32)
/** Whether this standard handle was given a place of its own: a file (`> status.txt`) or a pipe
 *  (SSH, the app's QProcess). A console's handle is no such place for a windowed program. */
static bool SentSomewhere(DWORD which)
{
	const HANDLE handle = GetStdHandle(which);
	if(handle == nullptr || handle == INVALID_HANDLE_VALUE)
		return false;
	const DWORD type = GetFileType(handle);
	return type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE;
}
#endif

void HostSystem::AttachConsole()
{
#if defined(_WIN32)
	// A program without a console of its own: what it prints goes where it was sent, and what was
	// sent nowhere to the window it was started from. (Before 0.9.3 everything went to that window,
	// so `status > file` and the commands over SSH printed nothing.)
	const bool out = SentSomewhere(STD_OUTPUT_HANDLE);
	const bool err = SentSomewhere(STD_ERROR_HANDLE);
	const bool in = SentSomewhere(STD_INPUT_HANDLE);
	if(out && err && in)
		return;
	if(::AttachConsole(ATTACH_PARENT_PROCESS))
	{
		if(!out)
			std::freopen("CONOUT$", "w", stdout);
		if(!err)
			std::freopen("CONOUT$", "w", stderr);
		if(!in)
			std::freopen("CONIN$", "r", stdin);
		// Below the prompt the command was typed at, which the console shows again at once
		if(!out)
			std::fputs("\n", stdout);
	}
#endif
}
