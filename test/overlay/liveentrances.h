// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp, see livescenes.h here.
#pragma once
#include <QByteArray>
#include <QString>

class LiveEntrances
{
	public:
		QByteArray DataListJson() const { return "[]"; }
		QByteArray Font(const QString &) const { return QByteArray(); }
		QByteArray Picture(const QString &, const QString &) const { return QByteArray(); }
};
