// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_PINOVERLAY_H
#define PSRPT_PINOVERLAY_H

// A game computer's PIN for pairing on its screen in Steam's Game Mode (docs/game-computer.md),
// which shows no desktop notifications: a window that gamescope draws above the game, as it
// draws MangoHud's (the X11 property GAMESCOPE_EXTERNAL_OVERLAY). controltogether-host has no window of
// its own; it starts the app's program for this:
//
//   ControlTogether --gamescope-pin PIN "who asks" SECONDS [WRONG]
//
// WRONG: how many wrong PINs were typed lately, said on the card (none, or 0: nothing is said).
// It closes by itself after SECONDS, and controltogether-host ends it once the PIN is used.
// PSRPT_PIN_OVERLAY_PNG=<file> draws it into that picture instead (for checking its look).

/** The first argument that asks for it. */
constexpr const char *kPinOverlayArgument = "--gamescope-pin";

/** Runs the overlay; the program's exit code. */
int RunPinOverlay(int argc, char *argv[]);

#endif // PSRPT_PINOVERLAY_H
