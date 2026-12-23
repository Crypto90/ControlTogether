// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp: there are no scenes, alerts, looks and Twitch elements.
#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>

class LiveScenes : public QObject
{
	public:
		void SetPageClients(int) {}
		QByteArray PageJson() const { return "{}"; }
		QByteArray MusicFile(const QString &, const QString &, QByteArray *) const { return QByteArray(); }
		static QByteArray DemoQrSvg() { return QByteArray(); }
		QByteArray QrSvg() const { return QByteArray(); }
		QByteArray LookFont(QByteArray *) const { return QByteArray(); }
		QByteArray LookBackground(QByteArray *) const { return QByteArray(); }
		QByteArray GamePicture() const { return QByteArray(); }
};
