// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp, see livescenes.h here. One sound for every kind of alert.
#pragma once
#include <QByteArray>
#include <QFile>
#include <QObject>
#include <QString>

class LiveAlerts : public QObject
{
	public:
		QByteArray PageJson() const { return page; }
		QByteArray SkinFile(const QString &, QByteArray *) const { return QByteArray(); }
		QByteArray SoundFile(const QString &, QByteArray *type) const
		{
			QFile f(QStringLiteral(":/sounds/follow.flac"));
			*type = "audio/flac";
			return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
		}

		QByteArray page = "{}";
};
