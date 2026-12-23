// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The players as a stream may show them, and who the last scene names (gui/src/streampeople.cpp). The phones'
// half of the second part is in test/web/live.test.mjs.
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

static void Same(const char *what, const QStringList &got, const QStringList &want)
{
	Check(what, got == want, got.join(QStringLiteral(", ")));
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

	// ---- who was there
	streampeople::Seen seen;
	seen.Update({ Player(0, "Leo", false, true) }, {});
	seen.Update({ Player(0, "Nova"), Player(1, "Leo", false, true), Player(2, "Mia") }, {});
	Same("each once, oneself also with another place", seen.Names(), { "Leo", "Nova", "Mia" });
	seen.Update({ Player(0, "Nova"), Player(1, "Leo", false, true), Player(2, "Mia", true) }, {});
	Same("asked to be left out later: only the number", seen.Names(), { "Leo", "Nova", "Player 3" });
	seen.Update({ Player(0, "Nova B"), Player(1, "Leo", false, true) }, {});
	Same("another name, and somebody has left", seen.Names(), { "Leo", "Nova B", "Player 3" });

	// Left by their name, back in another place, and by then they want none shown
	seen.Clear();
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Mia") }, {});
	seen.Update({ Player(0, "Nova", false, true) }, {});
	seen.Update({ Player(0, "Nova", false, true), Player(3, "Mia", true) }, {});
	Same("back and left out", seen.Names(), { "Nova", "Player 4" });

	// The connection they lost is still in the list when they are back
	seen.Clear();
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Mia") }, {});
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Mia"), Player(2, "Mia", true) }, {});
	seen.Update({ Player(0, "Nova", false, true), Player(2, "Mia", true) }, {});
	Same("back before the lost connection is gone", seen.Names(), { "Nova", "Player 3" });

	// Removed by the host; somebody of that name who is let in again is there again
	seen.Clear();
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Rude"), Player(2, "Leo") }, {});
	seen.Update({ Player(0, "Nova", false, true), Player(2, "Leo") }, { "Rude" });
	Same("removed: not listed", seen.Names(), { "Nova", "Leo" });
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Rude"), Player(2, "Leo") }, { "Rude" });
	Same("let in again: listed", seen.Names(), { "Nova", "Leo", "Rude" });
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Other", true) }, { "Rude", "Other" });
	seen.Update({ Player(0, "Nova", false, true) }, { "Rude", "Other" });
	Same("removed while left out: no number either", seen.Names(), { "Nova", "Leo" });

	// The session goes on in another one (the console came back): the places are given anew
	seen.Clear();
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Mia"), Player(2, "Leo") }, {});
	seen.NewPlaces();
	seen.Update({ Player(0, "Nova", false, true), Player(1, "Leo") }, {});
	Same("the same people in other places", seen.Names(), { "Nova", "Mia", "Leo" });

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
