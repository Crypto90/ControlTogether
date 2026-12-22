// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp, see livescenes.h here.
#pragma once
#include <QByteArray>
#include <QString>

class LiveEmotes
{
	public:
		QByteArray DataListJson() const { return "[]"; }
		QByteArray Picture(const QString &, const QString &) const { return QByteArray(); }
};
