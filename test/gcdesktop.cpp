// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The host's own Control the game computer by the game computer's mode (gui/include/gcdesktop.h,
// from 1.0.0, docs/remote-desktop.md): on by default on its desktop and on a game computer without
// modes, off in Steam's Game Mode; what the host switches is kept for that mode alone, and an entry
// from before 1.0.0 ("desktop": true) counts as the desktop's choice.
//
//   build/gui/gcdesktop-test

#include "gcdesktop.h"

#include <cstdio>

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

using namespace GcDesktop;

static void ByTheMode()
{
	// Nothing chosen: on on a desktop, on without modes (Windows, macOS, a Linux desktop), off in Game Mode
	CHECK(On(coplay::kGcModeDesktop, kAutomatic, kAutomatic));
	CHECK(On(coplay::kGcModeNone, kAutomatic, kAutomatic));
	CHECK(!On(coplay::kGcModeGame, kAutomatic, kAutomatic));
}

static void ChoicesPerMode()
{
	// Switched off on the desktop: off there, Game Mode still by its own default (off)
	CHECK(!On(coplay::kGcModeDesktop, kOff, kAutomatic));
	CHECK(!On(coplay::kGcModeNone, kOff, kAutomatic));
	CHECK(!On(coplay::kGcModeGame, kOff, kAutomatic));
	// Switched on in Game Mode: on there, the desktop by its own (on)
	CHECK(On(coplay::kGcModeGame, kAutomatic, kOn));
	CHECK(On(coplay::kGcModeDesktop, kAutomatic, kOn));
	// Off in Game Mode chosen does not turn the desktop off
	CHECK(On(coplay::kGcModeDesktop, kAutomatic, kOff));
	// Both chosen
	CHECK(!On(coplay::kGcModeDesktop, kOff, kOn));
	CHECK(On(coplay::kGcModeGame, kOff, kOn));
	CHECK(ForMode(coplay::kGcModeGame, kOff, kOn) == kOn);
	CHECK(ForMode(coplay::kGcModeDesktop, kOff, kOn) == kOff);
	CHECK(ForMode(coplay::kGcModeNone, kAutomatic, kOn) == kAutomatic);
}

static void Entries()
{
	CHECK(KeyFor(coplay::kGcModeDesktop) == QLatin1String("desktop"));
	CHECK(KeyFor(coplay::kGcModeNone) == QLatin1String("desktop"));
	CHECK(KeyFor(coplay::kGcModeGame) == QLatin1String("desktop_game"));
	QVariantMap entry;
	entry[QStringLiteral("id")] = QStringLiteral("0123456789abcdef0123456789abcdef");
	// Nothing kept: by the mode
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeDesktop)) == kAutomatic);
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeGame)) == kAutomatic);
	// From before 1.0.0: "desktop": true was on, now the desktop's choice
	entry[QStringLiteral("desktop")] = true;
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeDesktop)) == kOn);
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeGame)) == kAutomatic);
	CHECK(!On(coplay::kGcModeGame, FromEntry(entry, QStringLiteral("desktop")), FromEntry(entry, QStringLiteral("desktop_game"))));
	// Off kept as off, not as nothing
	entry[QStringLiteral("desktop")] = false;
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeDesktop)) == kOff);
	entry[QStringLiteral("desktop_game")] = true;
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeGame)) == kOn);
	// A null value counts as nothing kept
	entry[QStringLiteral("desktop_game")] = QVariant();
	CHECK(FromEntry(entry, KeyFor(coplay::kGcModeGame)) == kAutomatic);
}

int main()
{
	ByTheMode();
	ChoicesPerMode();
	Entries();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
