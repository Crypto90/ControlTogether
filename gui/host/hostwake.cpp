// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "hostwake.h"

#include <QRegularExpression>

namespace HostWake {

QString NormalMac(const QString &mac)
{
	static const QRegularExpression form(QStringLiteral("^([0-9a-fA-F]{2})[:-]([0-9a-fA-F]{2})[:-]([0-9a-fA-F]{2})[:-]"
		"([0-9a-fA-F]{2})[:-]([0-9a-fA-F]{2})[:-]([0-9a-fA-F]{2})$"));
	const QRegularExpressionMatch m = form.match(mac.trimmed());
	if(!m.hasMatch())
		return QString();
	QStringList parts;
	for(int i = 1; i <= 6; i++)
		parts.append(m.captured(i).toLower());
	const QString normal = parts.join(QLatin1Char(':'));
	// No address at all
	return normal == QLatin1String("00:00:00:00:00:00") ? QString() : normal;
}

bool PmsetWakesForNetwork(const QString &pmset)
{
	// " womp                 1"
	for(const QString &line : pmset.split(QLatin1Char('\n')))
	{
		const QStringList words = line.simplified().split(QLatin1Char(' '));
		if(words.size() >= 2 && words.at(0) == QLatin1String("womp"))
			return words.at(1) == QLatin1String("1");
	}
	return false;
}

QList<HardwarePort> ParseHardwarePorts(const QString &text)
{
	QList<HardwarePort> ports;
	HardwarePort current;
	bool open = false;
	for(const QString &raw : text.split(QLatin1Char('\n')))
	{
		const QString line = raw.trimmed();
		if(line.startsWith(QLatin1String("Hardware Port:")))
		{
			if(open)
				ports.append(current);
			current = HardwarePort();
			current.port = line.mid(14).trimmed();
			open = true;
		}
		else if(open && line.startsWith(QLatin1String("Device:")))
			current.device = line.mid(7).trimmed();
		else if(open && line.startsWith(QLatin1String("Ethernet Address:")))
			current.mac = NormalMac(line.mid(17));
		else if(line.startsWith(QLatin1String("VLAN Configurations")))
			break;
	}
	if(open)
		ports.append(current);
	return ports;
}

bool WakeablePort(const HardwarePort &port)
{
	if(port.mac.isEmpty() || port.device.isEmpty())
		return false;
	// Thunderbolt's own networking and its bridge, VPNs and the like: no magic packet arrives there
	if(port.port.startsWith(QLatin1String("Thunderbolt")) && !port.port.contains(QLatin1String("Ethernet")))
		return false;
	if(port.device.startsWith(QLatin1String("bridge")))
		return false;
	return port.device.startsWith(QLatin1String("en"));
}

QList<WindowsAdapter> ParseWindowsAdapters(const QString &text)
{
	QList<WindowsAdapter> list;
	for(const QString &raw : text.split(QLatin1Char('\n')))
	{
		const QStringList f = raw.trimmed().split(QLatin1Char('|'));
		if(f.size() < 6)
			continue;
		WindowsAdapter a;
		a.name = f.at(0).trimmed();
		a.mac = NormalMac(f.at(1));
		a.up = f.at(2).trimmed().compare(QLatin1String("Up"), Qt::CaseInsensitive) == 0;
		// "Native 802.11", "Wireless LAN", "802.3"
		const QString media = f.at(3);
		a.wifi = media.contains(QLatin1String("802.11")) || media.contains(QLatin1String("Wireless"), Qt::CaseInsensitive);
		a.magic = f.at(4).trimmed().compare(QLatin1String("Enabled"), Qt::CaseInsensitive) == 0;
		// The description may hold a "|" of its own
		a.description = f.mid(5).join(QLatin1Char('|')).trimmed();
		if(a.name.isEmpty() || a.mac.isEmpty())
			continue;
		list.append(a);
	}
	return list;
}

QStringList ParseWakeArmed(const QString &text)
{
	QStringList names;
	for(const QString &raw : text.split(QLatin1Char('\n')))
	{
		const QString line = raw.trimmed();
		// "NONE" when nothing may wake it
		if(!line.isEmpty() && line != QLatin1String("NONE"))
			names.append(line);
	}
	return names;
}

bool WindowsAdapterWakes(const WindowsAdapter &adapter, const QStringList &armed, bool armed_known)
{
	if(!adapter.magic)
		return false;
	if(!armed_known)
		return true;
	return armed.contains(adapter.description, Qt::CaseInsensitive) || armed.contains(adapter.name, Qt::CaseInsensitive);
}

} // namespace HostWake
