// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What Windows and macOS say about waking a game computer from afar (gui/host/hostwake.cpp, from
// 0.9.10, docs/game-computer.md "Waking it from the app"), read from their commands as they print
// it: pmset's "Wake for network access", networksetup's ports, PowerShell's adapters with their Wake
// on Magic Packet, powercfg's devices that may wake the computer. The addresses are made up.
//
//   build/gui/hostwake-test

#include "hostwake.h"

#include <cstdio>

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

using namespace HostWake;

static void Addresses()
{
	CHECK(NormalMac(QStringLiteral("0A-1B-2C-3D-4E-5F")) == QLatin1String("0a:1b:2c:3d:4e:5f"));
	CHECK(NormalMac(QStringLiteral(" 0a:1b:2c:3d:4e:5f ")) == QLatin1String("0a:1b:2c:3d:4e:5f"));
	CHECK(NormalMac(QStringLiteral("00-00-00-00-00-00")).isEmpty());
	CHECK(NormalMac(QStringLiteral("0a:1b:2c:3d:4e")).isEmpty());
	CHECK(NormalMac(QStringLiteral("N/A")).isEmpty());
}

static void Mac()
{
	// pmset -g as a desktop Mac prints it, Wake for network access on
	const QString on = QStringLiteral(
		"System-wide power settings:\n"
		"Currently in use:\n"
		" standby              1\n"
		" powernap             1\n"
		" networkoversleep     0\n"
		" sleep                1 (sleep prevented by coreaudiod)\n"
		" displaysleep         10\n"
		" womp                 1\n");
	CHECK(PmsetWakesForNetwork(on));
	QString off = on;
	off.replace(QStringLiteral(" womp                 1"), QStringLiteral(" womp                 0"));
	CHECK(!PmsetWakesForNetwork(off));
	// A Mac without the setting (on battery, a laptop that cannot)
	CHECK(!PmsetWakesForNetwork(QStringLiteral("Currently in use:\n standby 1\n")));
	// "networkoversleep" is not "womp"
	CHECK(!PmsetWakesForNetwork(QStringLiteral(" networkoversleep     1\n")));

	const QString ports = QStringLiteral(
		"\n"
		"Hardware Port: Ethernet Adapter (en3)\n"
		"Device: en3\n"
		"Ethernet Address: c2:00:00:00:00:03\n"
		"\n"
		"Hardware Port: Thunderbolt Bridge\n"
		"Device: bridge0\n"
		"Ethernet Address: 36:00:00:00:00:40\n"
		"\n"
		"Hardware Port: Wi-Fi\n"
		"Device: en0\n"
		"Ethernet Address: 50:00:00:00:00:6E\n"
		"\n"
		"Hardware Port: Thunderbolt 1\n"
		"Device: en1\n"
		"Ethernet Address: 36:00:00:00:00:41\n"
		"\n"
		"Hardware Port: Ethernet\n"
		"Device: en5\n"
		"Ethernet Address: 3c:00:00:00:00:05\n"
		"\n"
		"Hardware Port: iPhone USB\n"
		"Device: en7\n"
		"Ethernet Address: N/A\n"
		"\n"
		"VLAN Configurations\n"
		"===================\n");
	const QList<HardwarePort> list = ParseHardwarePorts(ports);
	CHECK(list.size() == 6);
	QStringList wakeable;
	for(const HardwarePort &p : list)
	{
		if(WakeablePort(p))
			wakeable.append(p.device + QLatin1Char('=') + p.mac);
	}
	// The Wi-Fi and the Ethernet ports; not Thunderbolt's own networking, its bridge, or a phone without an address
	CHECK(wakeable == QStringList({ QStringLiteral("en3=c2:00:00:00:00:03"), QStringLiteral("en0=50:00:00:00:00:6e"),
		QStringLiteral("en5=3c:00:00:00:00:05") }));
	CHECK(list.size() == 6 && list[2].port == QLatin1String("Wi-Fi") && list[2].device == QLatin1String("en0"));
}

static void Windows()
{
	// The PowerShell line of HostSystem::WakeAdapters(): name|MAC|status|media|WakeOnMagicPacket|description
	const QString adapters = QStringLiteral(
		"Ethernet|0A-00-00-00-00-01|Up|802.3|Enabled|Intel(R) Ethernet Connection (7) I219-V\r\n"
		"Wi-Fi|0A-00-00-00-00-02|Up|Native 802.11|Enabled|Intel(R) Wi-Fi 6 AX201 160MHz\r\n"
		"Ethernet 2|0A-00-00-00-00-03|Disconnected|802.3|Disabled|Realtek PCIe 2.5GbE Family Controller\r\n"
		"Bluetooth Network Connection|0A-00-00-00-00-04|Disconnected|BlueTooth||Bluetooth Device (Personal Area Network)\r\n"
		"Broken line\r\n");
	const QList<WindowsAdapter> list = ParseWindowsAdapters(adapters);
	CHECK(list.size() == 4);
	if(list.size() == 4)
	{
		CHECK(list[0].name == QLatin1String("Ethernet") && list[0].mac == QLatin1String("0a:00:00:00:00:01") && list[0].up
			&& !list[0].wifi && list[0].magic && list[0].description == QLatin1String("Intel(R) Ethernet Connection (7) I219-V"));
		CHECK(list[1].wifi && list[1].up && list[1].magic);
		CHECK(!list[2].up && !list[2].magic);
		CHECK(!list[3].magic && !list[3].wifi);
	}
	// powercfg /devicequery wake_armed: the wired adapter may wake it, the Wi-Fi may not
	const QString armed_text = QStringLiteral("HID Keyboard Device\r\nIntel(R) Ethernet Connection (7) I219-V\r\nHID-compliant mouse\r\n");
	const QStringList armed = ParseWakeArmed(armed_text);
	CHECK(armed.size() == 3);
	CHECK(ParseWakeArmed(QStringLiteral("NONE\r\n")).isEmpty());
	if(list.size() == 4)
	{
		CHECK(WindowsAdapterWakes(list[0], armed, true));
		CHECK(!WindowsAdapterWakes(list[1], armed, true));
		CHECK(!WindowsAdapterWakes(list[2], armed, true));
		// powercfg could not be asked: the adapter's own setting
		CHECK(WindowsAdapterWakes(list[1], QStringList(), false));
		CHECK(!WindowsAdapterWakes(list[2], QStringList(), false));
	}
}

int main()
{
	Addresses();
	Mac();
	Windows();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
