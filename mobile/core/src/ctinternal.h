// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: what lets one's own console or game computer feed a host on this device
// (cthost.cpp), as the desktop app shares a console: its picture and sound to the guests as
// they come, everybody's controllers mixed back to it.

#ifndef CTINTERNAL_H
#define CTINTERNAL_H

#include "ctmobile.h"

#include <coplay/host.h>

#include <string>
#include <vector>

namespace ctinternal {

/** The source gives everything to `host` too, and takes its controller from it (null: not shared). */
void ConsoleShare(ct_console *console, coplay::Host *host);
void GcShare(ct_gc *gc, coplay::Host *host);
/** The mixed controller of everybody, for the source. */
void ConsoleMixed(ct_console *console, const coplay::PadState &pad);
void GcMixed(ct_gc *gc, const coplay::PadState &pad);
void ConsoleKeyframe(ct_console *console);
void GcKeyframe(ct_gc *gc);
/** What the picture is now, for the host's guests. */
coplay::StreamInfo ConsoleStream(ct_console *console);
coplay::StreamInfo GcStream(ct_gc *gc);

// ---- ctfeedback.cpp: the DualSense's effects and haptics, for a guest as for one's own console

/** The haptics' sample rate: a PS5 sends them at 3 kHz. */
constexpr int kHapticsRate = 3000;
std::string TriggersJson(uint8_t type_left, uint8_t type_right, const uint8_t left[10], const uint8_t right[10]);
std::string IntensityJson(bool haptics, int value);
/** What changed since `applied` (strengths, light bar, player lights, triggers) as console events; `applied` takes `now`. */
std::vector<std::string> FeedbackEvents(const coplay::Feedback &now, coplay::Feedback &applied);
/** One frame of haptics as the console sends it (16-bit little-endian stereo) to ct_callbacks.haptics. */
void HapticsOut(const ct_callbacks &cb, const uint8_t *data, size_t size);

} // namespace ctinternal

#endif
