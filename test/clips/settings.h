// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/clips.cpp: what clips.cpp reads of the app's settings, in memory. The real ones are the player's.
#pragma once
#include <QString>
#include <QVariantMap>

class Settings
{
	public:
		bool GetClipsWanted() const { return wanted; }
		void SetClipsWanted(bool on) { wanted = on; }
		QVariantMap GetClipLook() const { return look; }
		void SetClipLook(const QVariantMap &l) { look = l; }
		QString GetSupporterKey() const { return supporter_key; }
		QString GetAudioOutDevice() const { return QString(); }

		bool wanted = true;
		QVariantMap look;
		QString supporter_key;
};
