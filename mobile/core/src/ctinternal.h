// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: what lets one's own console or game computer feed a host on this device
// (cthost.cpp), as the desktop app shares a console: its picture and sound to the guests as
// they come, everybody's controllers mixed back to it.

#ifndef CTINTERNAL_H
#define CTINTERNAL_H

#include "ctmobile.h"

#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <coplay/weaknote.h>

#include <functional>
#include <string>
#include <vector>

namespace ctemotes { struct Combo; }

namespace ctinternal {

/** The host's controller emote wheel and its callbacks (cthost.cpp), for ct_emote_pad. */
ctemotes::Combo *HostEmoteCombo(ct_host *host);
/** The sharing host's emote wheel on the host's own pad (ct_console_set_pad, ct_gc_set_pad), when there is one. */
void HostEmotePad(ct_pad &pad);
const ct_callbacks &HostCallbacks(ct_host *host);

/** ct_set_weak_warning's share (per cent), for the "Weak connection" note of every stats JSON. */
double WeakWarningPercent();
/** One look for the note (coplay/weaknote.h) now: whether it shows. */
bool WeakLook(coplay::WeakNote &note, double loss_percent, uint64_t frames_lost_total);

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

// ---- a game computer shared with several players (cthost.cpp: each their own, Steam's menus, its modes)

/** Every player's controller for the game computer, the host's first, with what each holds (a GcPadKind). */
void GcPads(ct_gc *gc, const std::vector<coplay::PadState> &pads, const std::vector<uint8_t> &kinds);
/** The host's own controller alone (ct_gc_set_pad), and its GcPadKind. */
coplay::PadState GcOwnPad(ct_gc *gc, uint8_t *kind);
/** What the game computer said last of itself: its mode, whether it switches, Steam's menus, its motors. */
coplay::GcStatus GcLastStatus(ct_gc *gc);
/**
 * Hears every status it sends from now on, on its network thread (null: no longer), and `own_pad`
 * whenever the host's own controller changes (ct_gc_set_pad); rumble for the guests is the hook's then.
 */
void GcOnStatus(ct_gc *gc, std::function<void(const coplay::GcStatus &)> hook, std::function<void()> own_pad = {});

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
