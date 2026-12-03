// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Shared by the core's parts (ctplay.cpp): the voice chat's mark, as the desktop's VoiceChat has
// it, and the touchpad's fingers of a ct_pad for the co-play library.

#ifndef CTPLAY_INTERNAL_H
#define CTPLAY_INTERNAL_H

#include "ctmobile.h"

#include <coplay/protocol.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ctplay {

/** Below this the microphone counts as silent (about -46 dBFS): the desktop's kGateRms. */
constexpr double kGateRms = 160.0;
/** Sending goes on this long after the last loud frame, so that word endings are not cut off. */
constexpr uint64_t kHangoverSamples = 48000 * 450 / 1000;

double Rms(const int16_t *pcm, size_t frames);

/**
 * The voice chat's mark, in the microphone's own time (samples at 48 kHz): whether a 20 ms frame
 * is sent. Quiet frames are left out, except for a moment after a loud one.
 */
struct VoiceGate
{
	uint64_t at = 0; // samples seen
	uint64_t loud_until = 0;

	bool Pass(const int16_t *frame, size_t frames)
	{
		at += frames;
		if(Rms(frame, frames) >= kGateRms)
			loud_until = at + kHangoverSamples;
		return at <= loud_until;
	}
};

/** The touchpad's fingers of a ct_pad into the co-play library's (ids 0..127, -1 none). */
inline void Touches(const ct_pad &p, coplay::PadState &s)
{
	for(int i = 0; i < 2; i++)
	{
		if(p.touch_id[i])
		{
			s.touches[i].id = static_cast<int8_t>((p.touch_id[i] - 1) & 0x7f);
			s.touches[i].x = p.touch_x[i] > 1920 ? 1920 : p.touch_x[i];
			s.touches[i].y = p.touch_y[i] > 1079 ? 1079 : p.touch_y[i];
		}
		else
			s.touches[i] = coplay::PadTouch();
	}
}

/** A ct_pad as the co-play library's controller state. */
inline coplay::PadState Pad(const ct_pad &p)
{
	coplay::PadState s;
	s.buttons = p.buttons;
	s.l2 = p.l2;
	s.r2 = p.r2;
	s.left_x = p.left_x;
	s.left_y = p.left_y;
	s.right_x = p.right_x;
	s.right_y = p.right_y;
	Touches(p, s);
	return s;
}

} // namespace ctplay

#endif
