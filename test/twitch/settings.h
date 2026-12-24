// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/twitch.cpp: the settings as twitch.cpp uses them, in memory. The real ones are the player's.
#pragma once
#include <QString>
#include <QVariantMap>

class Settings
{
	public:
		QVariant GetValue(const QString &key, const QVariant &otherwise = QVariant()) const { return values.value(key, otherwise); }
		void SetValue(const QString &key, const QVariant &value) { values.insert(key, value); }

		QVariantMap values;
};
