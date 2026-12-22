// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The players as a stream may show them (gui/src/streampeople.cpp).
//
//   build/gui/streampeople-test

#include "streampeople.h"

#include <cstdio>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good, const QString &detail = QString())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
	if(!detail.isEmpty())
		std::printf("  got: %s\n", qPrintable(detail));
}

static QVariantMap Player(int slot, const QString &name, bool left_out = false, bool you = false)
{
	return { { "slot", slot }, { "name", name }, { "noStreams", left_out }, { "you", you } };
}

int main()
{
	// ---- one player
	QVariantMap mia = Player(2, "Mia", true);
	mia["host"] = false;
	mia["camera"] = true;
	mia["controller"] = 1;
	mia["battery"] = 80;
	mia["voice"] = true;
	for(const char *key : { "avatar", "avatarUrl", "plate", "entrance", "look", "lookColour", "lookColourDs4", "lookColourXb", "skin", "twitch" })
		mia[QLatin1String(key)] = QStringLiteral("hers");
	const QVariantMap shown = streampeople::Shown(mia);
	Check("left out: a number for a name", shown.value("name") == QLatin1String("Player 3"), shown.value("name").toString());
	Check("left out: no webcam", !shown.value("camera").toBool());
	bool any = false;
	for(auto it = shown.begin(); it != shown.end(); ++it)
		any = any || it.value().toString() == QLatin1String("hers") || it.value().toString().contains(QLatin1String("Mia"));
	Check("left out: no picture and nothing worn", !any);
	Check("left out: the controller itself stays", shown.value("controller").toInt() == 1 && shown.value("battery").toInt() == 80);

	mia["noStreams"] = false;
	Check("everybody else is shown as they are", streampeople::Shown(mia) == mia);
	mia["noStreams"] = true;
	mia["you"] = true;
	Check("the streamer is in their own stream", streampeople::Shown(mia) == mia && !streampeople::LeftOut(mia));

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
