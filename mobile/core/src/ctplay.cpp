// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the desktop's settings do to a session, for the phone, tablet and TV apps (ctplay.h): the
// D-pad as a finger on the touchpad (gui/src/streamsession.cpp, HandleDpadTouchEvent), the
// microphone's level and the voice chat's mark (gui/src/voicechat.cpp), the speaker test's chime
// (gui/src/devicecheck.cpp).

#include "ctmobile.h"
#include "ctplay_internal.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ctplay {

double Rms(const int16_t *pcm, size_t frames)
{
	if(!pcm || !frames)
		return 0.0;
	double sum = 0.0;
	for(size_t i = 0; i < frames; i++)
		sum += static_cast<double>(pcm[i]) * pcm[i];
	return std::sqrt(sum / static_cast<double>(frames));
}

} // namespace ctplay

namespace {

constexpr uint32_t kDpad = CT_BUTTON_DPAD_LEFT | CT_BUTTON_DPAD_RIGHT | CT_BUTTON_DPAD_UP | CT_BUTTON_DPAD_DOWN;
constexpr int kMaxX = 1920; // the desktop's PS_TOUCHPAD_MAXX
constexpr int kMaxY = 1079;
constexpr uint64_t kStepMs = 10;      // DPAD_TOUCH_UPDATE_INTERVAL_MS
constexpr uint64_t kLiftMs = 500;     // NEW_DPAD_TOUCH_INTERVAL_MS

int LevelOfRms(double rms)
{
	if(rms < 1.0)
		return 0;
	// -60 dBFS .. 0 dBFS onto 0 .. 100
	const double db = 20.0 * std::log10(rms / 32768.0);
	return static_cast<int>(std::clamp((db + 60.0) / 60.0 * 100.0, 0.0, 100.0));
}

constexpr int kRate = 48000;
constexpr double kPi = 3.14159265358979323846;

/** One soft mallet note (a marimba's partials, the high ones dying first), as the desktop's. */
void AddNote(std::vector<float> &left, std::vector<float> &right, int start_ms, double freq, double gain, double pan)
{
	struct Partial { double ratio, amp, decay; };
	static const Partial partials[] = {
		{ 1.0, 1.0, 1.9 },
		{ 3.93, 0.16, 7.5 },
		{ 9.24, 0.05, 16.0 },
	};
	const size_t start = static_cast<size_t>(start_ms) * kRate / 1000;
	const size_t length = static_cast<size_t>(kRate * 1.6);
	const double attack = 0.006 * kRate;
	// Constant power across the sides
	const double gain_l = gain * std::cos(pan * kPi / 2.0);
	const double gain_r = gain * std::sin(pan * kPi / 2.0);
	for(size_t i = 0; i < length && start + i < left.size(); i++)
	{
		const double t = static_cast<double>(i) / kRate;
		double v = 0.0;
		for(const Partial &p : partials)
		{
			if(freq * p.ratio >= kRate / 2.0 - 2000.0)
				continue;
			v += p.amp * std::exp(-p.decay * t) * std::sin(2.0 * kPi * freq * p.ratio * t);
		}
		if(static_cast<double>(i) < attack)
			v *= 0.5 - 0.5 * std::cos(kPi * static_cast<double>(i) / attack);
		left[start + i] += static_cast<float>(v * gain_l);
		right[start + i] += static_cast<float>(v * gain_r);
	}
}

} // namespace

struct ct_dpad_touch
{
	bool on = false;
	int step = 30;
	uint32_t combo = 0;
	bool swiping = false;
	bool combo_held = false;
	// The finger: its id (-1 none), where it is, when it last moved; held, or let go at released_at
	int id = -1;
	uint8_t next_id = 0;
	int x = 0, y = 0;
	uint64_t moved_at = 0;
	bool held = false;
	uint64_t released_at = 0;

	void Lift()
	{
		id = -1;
		held = false;
	}
};

extern "C" {

ct_dpad_touch *ct_dpad_touch_new(void)
{
	return new ct_dpad_touch;
}

void ct_dpad_touch_free(ct_dpad_touch *t)
{
	delete t;
}

void ct_dpad_touch_setup(ct_dpad_touch *t, int on, int step, uint32_t switch_buttons)
{
	if(!t)
		return;
	t->on = on != 0;
	t->step = std::clamp(step, 1, 1079);
	t->combo = switch_buttons;
	if(!t->on)
	{
		t->swiping = false;
		t->Lift();
	}
}

int ct_dpad_touch_swiping(const ct_dpad_touch *t)
{
	return t && t->on && t->swiping ? 1 : 0;
}

void ct_dpad_touch_reset(ct_dpad_touch *t)
{
	if(!t)
		return;
	t->swiping = false;
	t->combo_held = false;
	t->Lift();
}

int ct_dpad_touch_apply(ct_dpad_touch *t, ct_pad *pad, uint64_t now_ms)
{
	if(!t || !pad || !t->on)
		return 0;
	// The switch: every button of it held together turns swiping on or off, once per holding
	if(t->combo && (pad->buttons & t->combo) == t->combo)
	{
		if(!t->combo_held)
		{
			t->combo_held = true;
			t->swiping = !t->swiping;
			if(!t->swiping)
				t->Lift();
		}
	}
	else
		t->combo_held = false;
	if(!t->swiping)
		return 0;

	bool busy = false;
	const uint32_t d = pad->buttons & kDpad;
	pad->buttons &= ~kDpad;
	if(d)
	{
		// One direction at a time, in the desktop's order
		int dx = 0, dy = 0;
		if(d & CT_BUTTON_DPAD_LEFT)
			dx = -1;
		else if(d & CT_BUTTON_DPAD_RIGHT)
			dx = 1;
		else if(d & CT_BUTTON_DPAD_DOWN)
			dy = 1;
		else
			dy = -1;
		if(t->id < 0)
		{
			// A new finger at that edge
			t->x = dx < 0 ? 0 : dx > 0 ? kMaxX : kMaxX / 2;
			t->y = dy < 0 ? 0 : dy > 0 ? kMaxY : kMaxY / 2;
			t->id = t->next_id;
			t->next_id = static_cast<uint8_t>((t->next_id + 1) & 0x7f);
			t->moved_at = now_ms;
		}
		else if(!t->held)
			t->moved_at = now_ms; // pressed again before it lifted: on from where it is
		else if(now_ms > t->moved_at)
		{
			const uint64_t steps = (now_ms - t->moved_at) / kStepMs;
			const int64_t by = static_cast<int64_t>(steps) * t->step;
			t->x = static_cast<int>(std::clamp<int64_t>(t->x + dx * by, 0, kMaxX));
			t->y = static_cast<int>(std::clamp<int64_t>(t->y + dy * by, 0, kMaxY));
			t->moved_at += steps * kStepMs;
		}
		t->held = true;
		busy = true;
	}
	else if(t->id >= 0)
	{
		if(t->held)
		{
			t->held = false;
			t->released_at = now_ms;
		}
		if(now_ms >= t->released_at + kLiftMs)
			t->Lift();
		else
			busy = true; // it lifts by itself
	}
	if(t->id >= 0)
	{
		const int slot = pad->touch_id[0] ? 1 : 0;
		pad->touch_id[slot] = static_cast<uint8_t>(t->id + 1);
		pad->touch_x[slot] = static_cast<uint16_t>(t->x);
		pad->touch_y[slot] = static_cast<uint16_t>(t->y);
	}
	return busy ? 1 : 0;
}

int ct_mic_level(const int16_t *pcm, size_t frames)
{
	return LevelOfRms(ctplay::Rms(pcm, frames));
}

int ct_mic_gate(void)
{
	return LevelOfRms(ctplay::kGateRms);
}

size_t ct_test_chime(int16_t *out, size_t frames)
{
	const size_t total = static_cast<size_t>(CT_CHIME_MS) * kRate / 1000;
	if(!out)
		return total;
	std::vector<float> left(total), right(total);
	// Left: G4 then C5. Right: E5 then G5. Both: C major, softer, a little apart
	AddNote(left, right, 0, 392.00, 0.30, 0.0);
	AddNote(left, right, 240, 523.25, 0.30, 0.0);
	AddNote(left, right, CT_CHIME_RIGHT_MS, 659.25, 0.30, 1.0);
	AddNote(left, right, CT_CHIME_RIGHT_MS + 240, 783.99, 0.30, 1.0);
	AddNote(left, right, CT_CHIME_BOTH_MS, 523.25, 0.16, 0.25);
	AddNote(left, right, CT_CHIME_BOTH_MS + 40, 659.25, 0.14, 0.75);
	AddNote(left, right, CT_CHIME_BOTH_MS + 80, 783.99, 0.13, 0.4);
	AddNote(left, right, CT_CHIME_BOTH_MS + 120, 1046.50, 0.11, 0.6);
	float peak = 0.0f;
	for(size_t i = 0; i < total; i++)
		peak = std::max({ peak, std::abs(left[i]), std::abs(right[i]) });
	// About -9 dBFS at its loudest: clear, never harsh
	const float scale = peak > 0.0f ? 0.35f / peak : 0.0f;
	const size_t fade_len = static_cast<size_t>(kRate) * 60 / 1000;
	const size_t n = std::min(frames, total);
	for(size_t i = 0; i < n; i++)
	{
		// The last 60 ms fade out, so that the end never clicks
		const size_t left_over = total - i;
		const float fade = left_over < fade_len ? static_cast<float>(left_over) / static_cast<float>(fade_len) : 1.0f;
		out[2 * i] = static_cast<int16_t>(std::clamp(left[i] * scale * fade, -1.0f, 1.0f) * 32767.0f);
		out[2 * i + 1] = static_cast<int16_t>(std::clamp(right[i] * scale * fade, -1.0f, 1.0f) * 32767.0f);
	}
	return n;
}

} // extern "C"
