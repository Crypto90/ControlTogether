/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */

/*
 * What the desktop's settings do to a session, for the phone, tablet and TV apps (included by
 * ctmobile.h): the D-pad as a finger on the touchpad, the microphone's level and the voice chat's
 * mark, the speaker test's chime, and leaving a friend's room with its console put to rest.
 */

#ifndef CTPLAY_H
#define CTPLAY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ Touchpad from the D-pad */

/*
 * The desktop's Settings › Controllers › Touchpad from the D-pad, for controllers without a
 * touchpad: holding the switch buttons together (CT_BUTTON_* bits, 0: never) turns the D-pad into
 * a finger on the touchpad and back. Swiping, a D-pad direction puts the finger down at that edge
 * (left, right, top, bottom) and moves it `step` touchpad points (of 1920 x 1080) every 10 ms while
 * held; half a second after the D-pad is let go the finger lifts (pressed again before, it goes on
 * from where it is). The D-pad's own buttons do not reach the console meanwhile.
 */
typedef struct ct_dpad_touch ct_dpad_touch;
ct_dpad_touch *ct_dpad_touch_new(void);
void ct_dpad_touch_free(ct_dpad_touch *t);
/* `on` 0: nothing changes (and swiping ends). `step` 1..1079 (the desktop's default 30). */
void ct_dpad_touch_setup(ct_dpad_touch *t, int on, int step, uint32_t switch_buttons);
/*
 * The controller as held (`pad`, changed in place into what goes to the console: its touch slot 0
 * is the D-pad's finger), at `now_ms` of any steady clock. 1 while it changes by itself: call it
 * again in about 10 ms with the same controller.
 */
int ct_dpad_touch_apply(ct_dpad_touch *t, ct_pad *pad, uint64_t now_ms);
/* Whether the D-pad swipes now. */
int ct_dpad_touch_swiping(const ct_dpad_touch *t);
/* Back to the D-pad, the finger lifted (a new session). */
void ct_dpad_touch_reset(ct_dpad_touch *t);

/* ------------------------------------------------------------------ Voice: the tests */

/*
 * How loud a microphone hears, as the desktop's Microphone test shows it: 0..100 over -60..0 dBFS
 * of the samples' RMS (mono 16-bit). From ct_mic_gate() on, the voice chat sends (quieter is left
 * out, and 450 ms after the last loud moment too, so that words are not cut off).
 */
int ct_mic_level(const int16_t *pcm, size_t frames);
int ct_mic_gate(void);

/*
 * The Speaker test's chime, as the desktop's: 48 kHz stereo, interleaved, into `out` (room for
 * `frames` frames); how many frames it wrote, or with `out` null how many it has (3.2 s: 153600).
 * A chime on the left from 0 ms, then on the right from CT_CHIME_RIGHT_MS, then on both from
 * CT_CHIME_BOTH_MS.
 */
enum
{
	CT_CHIME_RIGHT_MS = 850,
	CT_CHIME_BOTH_MS = 1700,
	CT_CHIME_MS = 3200
};
size_t ct_test_chime(int16_t *out, size_t frames);

/* ------------------------------------------------------------------ leaving a friend's room */

/*
 * As ct_session_free(), and asks the host to put its console to rest, where the host lets this
 * guest (its player's "maySleep" in the state: the last friend in, with the host's Last one out
 * may rest it). 1 when it asked.
 */
int ct_session_free_resting(ct_session *session);

#ifdef __cplusplus
}
#endif

#endif /* CTPLAY_H */
