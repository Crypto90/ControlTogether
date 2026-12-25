// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// psrpt-pin-overlay: a game computer's PIN over Steam's Game Mode for controltogether-host's own AppImage
// (docs/game-computer.md), which has no app to draw it. The same card the app draws
// (pinoverlay.h), started the same way: psrpt-pin-overlay --gamescope-pin PIN "who asks" SECONDS [WRONG]

#include "pinoverlay.h"

int main(int argc, char *argv[])
{
	return RunPinOverlay(argc, argv);
}
