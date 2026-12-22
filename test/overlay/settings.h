// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp: what overlayserver.cpp reads of the app's settings, as they come. The real ones are the player's.
#pragma once
#include <QString>
#include <QVariant>

class Settings
{
	public:
		bool GetOverlayEnabled() const { return true; }
		int GetOverlayPort() const { return port; }
		bool GetOverlayPlayers() const { return true; }
		bool GetOverlayPads() const { return true; }
		bool GetOverlayCombined() const { return true; }
		QString GetOverlaySkin() const { return "auto"; }
		int GetOverlayScale() const { return 30; }
		QString GetOverlayLayout() const { return "row"; }
		bool GetOverlayWebcams() const { return true; }
		bool GetOverlayVoice() const { return true; }
		bool GetOverlayOwnVoice() const { return false; }
		bool GetCoPlayPressSounds() const { return true; }
		int GetCoPlayPressVolume() const { return 50; }
		QVariant GetValue(const QString &, const QVariant &otherwise) const { return otherwise; }

		int port = 0;
};
