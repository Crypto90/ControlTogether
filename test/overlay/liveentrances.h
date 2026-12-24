// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp, see livescenes.h here. Pop in's drawing as the app has it.
#pragma once
#include <QByteArray>
#include <QFile>
#include <QString>

class LiveEntrances
{
	public:
		QByteArray DataListJson() const { return "[]"; }
		QByteArray Font(const QString &) const { return QByteArray(); }
		QByteArray Picture(const QString &entrance, const QString &piece) const
		{
			QFile f(QStringLiteral(":/entrances/%1/%2.svg").arg(entrance, piece));
			return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
		}
};
