// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: the controller's touchpad and motion as a session, one's own console and a game
// computer put them into what they send (ctguest.cpp), and the voice chat's gate.

#ifndef CTGUEST_INTERNAL_H
#define CTGUEST_INTERNAL_H

#include "ctmobile.h"

#include <coplay/protocol.h>

#include <cstddef>
#include <cstdint>

/** The console library's controller state (chiaki/controller.h). */
struct chiaki_controller_state_t;

namespace ctguest {

/** The voice chat's gate, as the desktop's (voicechat.cpp): a 20 ms frame this loud (RMS) is a voice, and so is a moment after it. */
constexpr double kGateRms = 160.0;
constexpr uint64_t kGateHangoverMs = 450;

double Rms(const int16_t *pcm, size_t count);
/** -60..0 dBFS onto 0..100, as the desktop's voice chat measures a level. */
int LevelOf(const int16_t *pcm, size_t count);

/**
 * The voice chat's gate on what the microphone hears, in its own time (48 kHz samples): whether a
 * 20 ms frame is sent. Quiet frames are left out, except for a moment after a loud one, so that
 * word endings are not cut off.
 */
struct VoiceGate
{
	uint64_t at = 0; // samples seen
	uint64_t loud_until = 0;

	bool Pass(const int16_t *frame, size_t frames)
	{
		at += frames;
		if(Rms(frame, frames) >= kGateRms)
			loud_until = at + 48000 * kGateHangoverMs / 1000;
		return at <= loud_until;
	}
};

/** The fingers on the touchpad as the app gives them, with the console's own numbers for each touch. */
class Touches
{
	public:
		void Set(const ct_touch touches[2]);
		/** Into a controller's state (its touches and the number for the next one). */
		void Apply(coplay::PadState &pad) const;

	private:
		int app_id[2] = { -1, -1 };
		coplay::PadTouch touch[2];
		uint8_t next = 0;
};

/**
 * The motion sensors, and how the controller is held worked out from them (Madgwick's filter, as
 * the console library's orientation tracker, chiaki/orientation.h, which the desktop app uses).
 */
class Motion
{
	public:
		Motion() { Reset(); }
		/** Null: no sensors, the controller lies still. */
		void Set(const ct_motion *motion);
		/** The game asked for it to start anew. */
		void Reset();
		void Apply(coplay::PadState &pad) const;
		bool Have() const { return have; }

	private:
		bool have = false;
		float gyro[3] = { 0, 0, 0 };
		float accel[3] = { 0, 1, 0 };
		float q[4] = { 0, 0, 0, 1 }; // x, y, z, w
		uint64_t last_us = 0;
		uint64_t samples = 0;
};

/**
 * One's own console and a game computer of one's own: their controller as last set, and its
 * touchpad and motion (ct_console_set_touches() and the rest), by the console's or game computer's
 * address. Remember() at each ct_*_set_pad(), Extras() into what is sent, Forget() when it is freed.
 */
void Remember(const void *owner, const ct_pad &pad, int kind = -1);
/** Several controllers at once (ct_gc_set_pads): the first gets the extras, and all go again with them. */
void RememberAll(const void *owner, const ct_pad *pads, const int *kinds, size_t count);
/** Its touches, and its motion where it has any; false without motion. */
bool Extras(const void *owner, coplay::PadState &pad);
/** The same into the console library's state (ctguest_console.cpp, with the console library only). */
void ExtrasInto(const void *owner, ::chiaki_controller_state_t &state);
/** A controller state's touches, and its motion where `moves`, into the console library's (everybody's, mixed). */
void TouchAndMotionInto(const coplay::PadState &pad, bool moves, ::chiaki_controller_state_t &state);
void Forget(const void *owner);

} // namespace ctguest

#endif
