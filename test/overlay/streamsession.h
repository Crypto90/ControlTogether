// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp: what overlayserver.cpp asks of a session. Slot 1 has a webcam, whose player can ask
// to be left out of streams.
#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QVariantMap>

class StreamSession : public QObject
{
	Q_OBJECT
	public:
		QJsonObject OverlayState() { return state; }
		QJsonArray OverlayChat() const { return QJsonArray(); }
		bool CoPlayLeftOut(int slot) const { return left_out.contains(slot); }
		QByteArray CoPlayCamJpeg(int slot, quint64 *serial = nullptr)
		{
			if(serial)
				*serial = 1;
			return cams.value(slot);
		}
		QByteArray CoPlayAvatarData(const QString &) { return QByteArray(); }
		void CoPlaySetOverlayAudio(bool, bool) {}
		QByteArray CoPlayReadOverlayAudio() { return QByteArray(); }

		QJsonObject state;
		QSet<int> left_out;
		QHash<int, QByteArray> cams;
	signals:
		void coplayEmote(const QVariantMap &emote);
};
