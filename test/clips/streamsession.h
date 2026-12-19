// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/clips.cpp: what clips.cpp needs of a session.
#pragma once
#include <QObject>

class StreamSession : public QObject
{
	Q_OBJECT
	public:
		void ClipBegin() { begun++; }
		void ClipTell(int seconds) { told = seconds; }
		int begun = 0;
		int told = 0;
	signals:
		void clipComboPressed();
};
