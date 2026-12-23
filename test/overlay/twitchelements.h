// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/overlayserver.cpp, see livescenes.h here.
#pragma once
#include <QByteArray>
#include <QObject>

class TwitchElements : public QObject
{
	public:
		QByteArray PageJson() const { return "{}"; }
};
