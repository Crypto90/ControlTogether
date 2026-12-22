// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp, see livescenes.h here.
#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>

class LiveAlerts : public QObject
{
	public:
		QByteArray PageJson() const { return "{}"; }
		QByteArray SkinFile(const QString &, QByteArray *) const { return QByteArray(); }
		QByteArray SoundFile(const QString &, QByteArray *) const { return QByteArray(); }
};
