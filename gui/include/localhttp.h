// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LOCALHTTP_H
#define CHIAKI_LOCALHTTP_H

#include <QByteArray>
#include <QHash>
#include <QList>

/**
 * Whom the app's small servers on this computer answer (automation.h, overlayserver.h). Both listen
 * on 127.0.0.1 only; what a browser says about a request tells their own pages from any other.
 */
namespace localhttp
{

/** The header lines of a request's head (all before the empty line), by their names in lower case. */
inline QHash<QByteArray, QByteArray> Headers(const QByteArray &head)
{
	QHash<QByteArray, QByteArray> headers;
	const QList<QByteArray> lines = head.split('\n');
	for(int i = 1; i < lines.size(); i++)
	{
		const int colon = lines[i].indexOf(':');
		if(colon > 0)
			headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
	}
	return headers;
}

/** Only the loopback address, by name or number. */
inline bool OwnHost(const QHash<QByteArray, QByteArray> &headers, quint16 port)
{
	QByteArray host = headers.value("host").toLower();
	const QByteArray number = ":" + QByteArray::number(port);
	if(host.endsWith(number))
		host.chop(number.size());
	return host == "127.0.0.1" || host == "localhost";
}

/** A page of the very server that was asked sent this (with OwnHost()): browsers say so with every POST. */
inline bool OwnOrigin(const QHash<QByteArray, QByteArray> &headers)
{
	return !headers.value("host").isEmpty() && headers.value("origin").toLower() == "http://" + headers.value("host").toLower();
}

} // namespace localhttp

#endif // CHIAKI_LOCALHTTP_H
