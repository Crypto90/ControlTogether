// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A guest's extras that are not the session itself (ctguest.h): the touchpad and the motion of a
// controller, also for one's own console and game computer; the controller's extras of the
// desktop's settings (the stream menu's buttons, the D-pad as the touchpad); the sounds the apps
// play; the microphone's level.

#include "ctguest_internal.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <vector>

using coplay::PadState;
using coplay::PadTouch;

namespace ctguest {

// ------------------------------------------------------------------ the voice's level

double Rms(const int16_t *pcm, size_t count)
{
	if(!pcm || !count)
		return 0.0;
	double sum = 0.0;
	for(size_t i = 0; i < count; i++)
		sum += static_cast<double>(pcm[i]) * pcm[i];
	return std::sqrt(sum / static_cast<double>(count));
}

int LevelOf(const int16_t *pcm, size_t count)
{
	const double rms = Rms(pcm, count);
	if(rms < 1.0)
		return 0;
	const double db = 20.0 * std::log10(rms / 32768.0);
	return static_cast<int>(std::clamp((db + 60.0) / 60.0 * 100.0, 0.0, 100.0));
}

// ------------------------------------------------------------------ the touchpad

void Touches::Set(const ct_touch touches[2])
{
	for(int i = 0; i < 2; i++)
	{
		const ct_touch none{ -1, 0, 0 };
		const ct_touch &t = touches ? touches[i] : none;
		if(t.id < 0)
		{
			app_id[i] = -1;
			touch[i] = PadTouch();
			continue;
		}
		// A new finger is a new touch for the console: its own number, counting on (7 bits, as the console library's)
		if(app_id[i] != t.id || touch[i].id < 0)
		{
			app_id[i] = t.id;
			touch[i].id = static_cast<int8_t>(next);
			next = static_cast<uint8_t>((next + 1) & 0x7f);
		}
		touch[i].x = static_cast<uint16_t>(std::clamp(t.x, 0, CT_TOUCHPAD_WIDTH - 1));
		touch[i].y = static_cast<uint16_t>(std::clamp(t.y, 0, CT_TOUCHPAD_HEIGHT - 1));
	}
}

void Touches::Apply(PadState &pad) const
{
	pad.touches[0] = touch[0];
	pad.touches[1] = touch[1];
	pad.touch_id_next = next;
}

// ------------------------------------------------------------------ the motion

namespace {

constexpr float kSin45 = 0.7071067811865475f;
constexpr int kWarmupSamples = 30;
constexpr float kBetaWarmup = 20.0f;
constexpr float kBetaDefault = 0.05f;
constexpr float kOrientFuzz = 0.0007f;

/** The kernel's input fuzz filter, as the console library's orientation tracker has it. */
void Fuzz(float cur, float &prev)
{
	if(cur < prev + kOrientFuzz / 2 && cur > prev - kOrientFuzz / 2)
		return;
	if(cur < prev + kOrientFuzz && cur > prev - kOrientFuzz)
	{
		prev = 0.75f * prev + 0.25f * cur;
		return;
	}
	if(cur < prev + kOrientFuzz * 2 && cur > prev - kOrientFuzz * 2)
	{
		prev = 0.6f * prev + 0.4f * cur;
		return;
	}
	prev = cur;
}

} // namespace

void Motion::Reset()
{
	// As the console library starts it: turned 90 degrees around x
	q[0] = kSin45;
	q[1] = 0.0f;
	q[2] = 0.0f;
	q[3] = kSin45;
	samples = 0;
	last_us = 0;
}

void Motion::Set(const ct_motion *m)
{
	if(!m)
	{
		have = false;
		Reset();
		return;
	}
	have = true;
	gyro[0] = m->gyro_x;
	gyro[1] = m->gyro_y;
	gyro[2] = m->gyro_z;
	accel[0] = m->accel_x;
	accel[1] = m->accel_y;
	accel[2] = m->accel_z;
	samples++;
	if(samples <= 1 || m->time_us <= last_us)
	{
		last_us = m->time_us;
		return;
	}
	const float dt = static_cast<float>(m->time_us - last_us) / 1000000.0f;
	last_us = m->time_us;
	if(dt > 0.5f)
		return; // a pause (the app was away): no jump
	const float beta = samples < kWarmupSamples ? kBetaWarmup : kBetaDefault;

	// Madgwick's IMU filter, as chiaki_orientation_update()
	float q0 = q[3], q1 = q[0], q2 = q[1], q3 = q[2];
	const float gx = gyro[0], gy = gyro[1], gz = gyro[2];
	float ax = accel[0], ay = accel[1], az = accel[2];
	float d1 = 0.5f * (-q1 * gx - q2 * gy - q3 * gz);
	float d2 = 0.5f * (q0 * gx + q2 * gz - q3 * gy);
	float d3 = 0.5f * (q0 * gy - q1 * gz + q3 * gx);
	float d4 = 0.5f * (q0 * gz + q1 * gy - q2 * gx);
	if(!(ax == 0.0f && ay == 0.0f && az == 0.0f))
	{
		float n = 1.0f / std::sqrt(ax * ax + ay * ay + az * az);
		ax *= n;
		ay *= n;
		az *= n;
		const float _2q0 = 2 * q0, _2q1 = 2 * q1, _2q2 = 2 * q2, _2q3 = 2 * q3;
		const float _4q0 = 4 * q0, _4q1 = 4 * q1, _4q2 = 4 * q2, _8q1 = 8 * q1, _8q2 = 8 * q2;
		const float q0q0 = q0 * q0, q1q1 = q1 * q1, q2q2 = q2 * q2, q3q3 = q3 * q3;
		float s0 = _4q0 * q2q2 + _2q2 * ax + _4q0 * q1q1 - _2q1 * ay;
		float s1 = _4q1 * q3q3 - _2q3 * ax + 4.0f * q0q0 * q1 - _2q0 * ay - _4q1 + _8q1 * q1q1 + _8q1 * q2q2 + _4q1 * az;
		float s2 = 4.0f * q0q0 * q2 + _2q0 * ax + _4q2 * q3q3 - _2q3 * ay - _4q2 + _8q2 * q1q1 + _8q2 * q2q2 + _4q2 * az;
		float s3 = 4.0f * q1q1 * q3 - _2q1 * ax + 4.0f * q2q2 * q3 - _2q2 * ay;
		n = s0 * s0 + s1 * s1 + s2 * s2 + s3 * s3;
		if(n > 0.000001f)
		{
			n = 1.0f / std::sqrt(n);
			d1 -= beta * s0 * n;
			d2 -= beta * s1 * n;
			d3 -= beta * s2 * n;
			d4 -= beta * s3 * n;
		}
	}
	q0 += d1 * dt;
	q1 += d2 * dt;
	q2 += d3 * dt;
	q3 += d4 * dt;
	const float n = 1.0f / std::sqrt(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
	Fuzz(q0 * n, q[3]);
	Fuzz(q1 * n, q[0]);
	Fuzz(q2 * n, q[1]);
	Fuzz(q3 * n, q[2]);
}

void Motion::Apply(PadState &pad) const
{
	if(!have)
		return; // no sensors: as a controller lying still
	for(int i = 0; i < 3; i++)
	{
		pad.gyro[i] = gyro[i];
		pad.accel[i] = accel[i];
	}
	for(int i = 0; i < 4; i++)
		pad.orient[i] = q[i];
}

// ------------------------------------------------------------------ one's own console and game computer

namespace {

struct Own
{
	ct_pad pad{};
	int kind = 0;
	/** Several controllers (ct_gc_set_pads), the first as `pad`; empty with one. */
	std::vector<ct_pad> pads;
	std::vector<int> kinds;
	Touches touches;
	Motion motion;
};

std::mutex own_mutex;
std::map<const void *, Own> own;

} // namespace

void Remember(const void *owner, const ct_pad &pad, int kind)
{
	std::lock_guard<std::mutex> lock(own_mutex);
	Own &o = own[owner];
	o.pad = pad;
	if(kind >= 0)
		o.kind = kind;
	o.pads.clear();
	o.kinds.clear();
}

void RememberAll(const void *owner, const ct_pad *pads, const int *kinds, size_t count)
{
	if(!pads || !count)
		return;
	std::lock_guard<std::mutex> lock(own_mutex);
	Own &o = own[owner];
	o.pad = pads[0];
	o.kind = kinds ? kinds[0] : CT_CONTROLLER_XBOX;
	o.pads.assign(pads, pads + count);
	o.kinds.clear();
	for(size_t i = 0; i < count; i++)
		o.kinds.push_back(kinds ? kinds[i] : CT_CONTROLLER_XBOX);
}

bool Extras(const void *owner, PadState &pad)
{
	std::lock_guard<std::mutex> lock(own_mutex);
	auto it = own.find(owner);
	if(it == own.end())
		return false;
	it->second.touches.Apply(pad);
	it->second.motion.Apply(pad);
	return it->second.motion.Have();
}

void Forget(const void *owner)
{
	std::lock_guard<std::mutex> lock(own_mutex);
	own.erase(owner);
}

/** The pad last set, after its touches or motion changed: it goes again with them (`all`: the controllers of ct_gc_set_pads). */
static int LastPad(const void *owner, const ct_touch *touches, bool set_touches, const ct_motion *motion, bool set_motion, ct_pad &out,
	std::vector<ct_pad> *all = nullptr, std::vector<int> *all_kinds = nullptr)
{
	std::lock_guard<std::mutex> lock(own_mutex);
	Own &o = own[owner];
	if(set_touches)
		o.touches.Set(touches);
	if(set_motion)
		o.motion.Set(motion);
	out = o.pad;
	if(all && all_kinds)
	{
		*all = o.pads;
		*all_kinds = o.kinds;
	}
	return o.kind;
}

} // namespace ctguest

// ------------------------------------------------------------------ the controller's extras

struct ct_padfx
{
	uint32_t menu = 0;
	bool menu_held = false;
	int step = 0;
	uint32_t dpad_switch = 0;
	bool switch_held = false;
	/** The D-pad is the D-pad (true), or swipes on the touchpad. */
	bool dpad_regular = true;
	/** The D-pad's finger: down, where, since the last step, released when. */
	bool touching = false;
	int x = 0, y = 0;
	uint64_t moved_ms = 0;
	bool released = false;
	uint64_t released_ms = 0;
	int serial = 0;
};

namespace {

constexpr uint32_t kDpad = CT_BUTTON_DPAD_LEFT | CT_BUTTON_DPAD_RIGHT | CT_BUTTON_DPAD_UP | CT_BUTTON_DPAD_DOWN;
/** As the desktop's: the finger moves on every 10 ms while the D-pad is held, and is lifted 500 ms after it was let go. */
constexpr uint64_t kSwipeTickMs = 10;
constexpr uint64_t kLiftMs = 500;
constexpr int kMaxX = CT_TOUCHPAD_WIDTH - 1;
constexpr int kMaxY = CT_TOUCHPAD_HEIGHT - 1;

/** All of `combo` held (and it is not empty). */
bool Held(uint32_t buttons, uint32_t combo) { return combo && (buttons & combo) == combo; }

} // namespace

// ------------------------------------------------------------------ sounds

namespace {

constexpr int kSoundRate = 48000;
constexpr double kPi = 3.14159265358979323846;

/** One soft mallet note (a marimba's partials, the high ones dying first), as the desktop's test chime. */
void AddNote(std::vector<float> &left, std::vector<float> &right, int start_ms, double freq, double gain, double pan)
{
	struct Partial { double ratio, amp, decay; };
	static const Partial partials[] = {
		{ 1.0, 1.0, 1.9 },
		{ 3.93, 0.16, 7.5 },
		{ 9.24, 0.05, 16.0 },
	};
	const size_t start = static_cast<size_t>(start_ms) * kSoundRate / 1000;
	const size_t length = static_cast<size_t>(kSoundRate * 1.6);
	const double attack = 0.006 * kSoundRate;
	const double gain_l = gain * std::cos(pan * kPi / 2.0);
	const double gain_r = gain * std::sin(pan * kPi / 2.0);
	for(size_t i = 0; i < length && start + i < left.size(); i++)
	{
		const double t = static_cast<double>(i) / kSoundRate;
		double v = 0.0;
		for(const Partial &p : partials)
		{
			if(freq * p.ratio >= kSoundRate / 2.0 - 2000.0)
				continue;
			v += p.amp * std::exp(-p.decay * t) * std::sin(2.0 * kPi * freq * p.ratio * t);
		}
		if(i < attack)
			v *= 0.5 - 0.5 * std::cos(kPi * i / attack);
		left[start + i] += static_cast<float>(v * gain_l);
		right[start + i] += static_cast<float>(v * gain_r);
	}
}

/** At about -9 dBFS at its loudest, its last 60 ms fading out so that the end never clicks. */
std::vector<int16_t> Finish(const std::vector<float> &left, const std::vector<float> &right)
{
	float peak = 0.0f;
	for(size_t i = 0; i < left.size(); i++)
		peak = std::max({ peak, std::abs(left[i]), std::abs(right[i]) });
	const float scale = peak > 0.0f ? 0.35f / peak : 0.0f;
	std::vector<int16_t> out(left.size() * 2);
	const size_t fade = kSoundRate * 60 / 1000;
	for(size_t i = 0; i < left.size(); i++)
	{
		const size_t left_over = left.size() - i;
		const float f = left_over < fade ? static_cast<float>(left_over) / fade : 1.0f;
		out[2 * i] = static_cast<int16_t>(std::clamp(left[i] * scale * f, -1.0f, 1.0f) * 32767.0f);
		out[2 * i + 1] = static_cast<int16_t>(std::clamp(right[i] * scale * f, -1.0f, 1.0f) * 32767.0f);
	}
	return out;
}

std::vector<int16_t> Make(int kind)
{
	int total_ms = 0;
	struct Note { int at; double freq, gain, pan; };
	std::vector<Note> notes;
	switch(kind)
	{
		case CT_SOUND_SPEAKER_TEST:
			// The desktop's (devicecheck::Chime): left G4 then C5, right E5 then G5, both a C major chord a little apart
			total_ms = 3200;
			notes = { { 0, 392.00, 0.30, 0.0 }, { 240, 523.25, 0.30, 0.0 }, { 850, 659.25, 0.30, 1.0 }, { 1090, 783.99, 0.30, 1.0 },
				{ 1700, 523.25, 0.16, 0.25 }, { 1740, 659.25, 0.14, 0.75 }, { 1780, 783.99, 0.13, 0.4 }, { 1820, 1046.50, 0.11, 0.6 } };
			break;
		case CT_SOUND_TURN_SOON:
			// "Get ready": a calm rising fifth, D5 to A5, and the A once more, softer, as a reminder
			total_ms = 2200;
			notes = { { 0, 587.33, 0.28, 0.45 }, { 170, 880.00, 0.30, 0.55 }, { 560, 880.00, 0.11, 0.5 }, { 575, 1174.66, 0.05, 0.5 } };
			break;
		case CT_SOUND_TURN_NOW:
			// "Your turn": a quick bright arpeggio up to the octave, which rings on
			total_ms = 2100;
			notes = { { 0, 523.25, 0.22, 0.4 }, { 85, 659.25, 0.24, 0.47 }, { 170, 783.99, 0.26, 0.53 }, { 255, 1046.50, 0.32, 0.5 },
				{ 262, 523.25, 0.10, 0.5 } };
			break;
		default:
			return {};
	}
	std::vector<float> left(static_cast<size_t>(total_ms) * kSoundRate / 1000), right(left.size());
	for(const Note &n : notes)
		AddNote(left, right, n.at, n.freq, n.gain, n.pan);
	return Finish(left, right);
}

} // namespace

extern "C" {

// ------------------------------------------------------------------ one's own console and game computer

void ct_console_set_touches(ct_console *c, const ct_touch touches[2])
{
	if(!c)
		return;
	ct_pad p{};
	ctguest::LastPad(c, touches, true, nullptr, false, p);
	ct_console_set_pad(c, &p);
}

void ct_console_set_motion(ct_console *c, const ct_motion *motion)
{
	if(!c)
		return;
	ct_pad p{};
	ctguest::LastPad(c, nullptr, false, motion, true, p);
	ct_console_set_pad(c, &p);
}

/** The game computer's controllers again, after the first's touches or motion changed: one, or all of ct_gc_set_pads(). */
static void GcAgain(ct_gc *gc, const ct_pad &p, int kind, const std::vector<ct_pad> &all, const std::vector<int> &kinds)
{
	if(all.size() > 1)
		ct_gc_set_pads(gc, all.data(), kinds.data(), all.size());
	else
		ct_gc_set_pad(gc, &p, kind);
}

void ct_gc_set_touches(ct_gc *gc, const ct_touch touches[2])
{
	if(!gc)
		return;
	ct_pad p{};
	std::vector<ct_pad> all;
	std::vector<int> kinds;
	const int kind = ctguest::LastPad(gc, touches, true, nullptr, false, p, &all, &kinds);
	GcAgain(gc, p, kind, all, kinds);
}

void ct_gc_set_motion(ct_gc *gc, const ct_motion *motion)
{
	if(!gc)
		return;
	ct_pad p{};
	std::vector<ct_pad> all;
	std::vector<int> kinds;
	const int kind = ctguest::LastPad(gc, nullptr, false, motion, true, p, &all, &kinds);
	GcAgain(gc, p, kind, all, kinds);
}

// ------------------------------------------------------------------ the controller's extras

ct_padfx *ct_padfx_new(void)
{
	return new ct_padfx;
}

void ct_padfx_free(ct_padfx *fx)
{
	delete fx;
}

void ct_padfx_set_menu_buttons(ct_padfx *fx, uint32_t buttons)
{
	if(fx)
		fx->menu = buttons;
}

void ct_padfx_set_dpad_touch(ct_padfx *fx, int step, uint32_t switch_buttons)
{
	if(!fx)
		return;
	fx->step = std::clamp(step, 0, kMaxY);
	fx->dpad_switch = switch_buttons;
	if(!fx->step)
	{
		fx->dpad_regular = true;
		fx->touching = false;
	}
}

int ct_padfx_apply(ct_padfx *fx, const ct_pad *in, uint64_t now_ms, ct_pad *out, ct_touch *touch)
{
	if(!in || !out)
		return 0;
	*out = *in;
	if(touch)
		*touch = ct_touch{ -1, 0, 0 };
	if(!fx)
		return 0;
	int flags = 0;
	// The stream menu's buttons, held together: once each time
	if(Held(in->buttons, fx->menu))
	{
		if(!fx->menu_held)
			flags |= CT_PADFX_MENU;
		fx->menu_held = true;
	}
	else
		fx->menu_held = false;
	if(!fx->step)
		return flags;
	// The switch between the D-pad and swiping, held together
	if(Held(in->buttons, fx->dpad_switch))
	{
		if(!fx->switch_held)
			fx->dpad_regular = !fx->dpad_regular;
		fx->switch_held = true;
	}
	else
		fx->switch_held = false;
	const uint32_t dpad = in->buttons & kDpad;
	if(!fx->dpad_regular && dpad)
	{
		out->buttons &= ~kDpad;
		// Pressed again before the finger lifted: it goes on from where it is, from now on
		const bool again = fx->released;
		fx->released = false;
		if(!fx->touching)
		{
			// A new touch starts at the edge the D-pad points to, as the desktop's: the opposite
			// direction then swipes across
			fx->touching = true;
			fx->serial++;
			fx->moved_ms = now_ms;
			if(dpad & CT_BUTTON_DPAD_LEFT)
			{
				fx->x = 0;
				fx->y = kMaxY / 2;
			}
			else if(dpad & CT_BUTTON_DPAD_RIGHT)
			{
				fx->x = kMaxX;
				fx->y = kMaxY / 2;
			}
			else if(dpad & CT_BUTTON_DPAD_DOWN)
			{
				fx->x = kMaxX / 2;
				fx->y = kMaxY;
			}
			else
			{
				fx->x = kMaxX / 2;
				fx->y = 0;
			}
		}
		else if(again)
			fx->moved_ms = now_ms;
		else
		{
			const int ticks = static_cast<int>((now_ms - fx->moved_ms) / kSwipeTickMs);
			if(ticks > 0)
			{
				fx->moved_ms += static_cast<uint64_t>(ticks) * kSwipeTickMs;
				const int by = ticks * fx->step;
				if(dpad & CT_BUTTON_DPAD_LEFT)
					fx->x = std::max(0, fx->x - by);
				else if(dpad & CT_BUTTON_DPAD_RIGHT)
					fx->x = std::min(kMaxX, fx->x + by);
				else if(dpad & CT_BUTTON_DPAD_DOWN)
					fx->y = std::min(kMaxY, fx->y + by);
				else if(dpad & CT_BUTTON_DPAD_UP)
					fx->y = std::max(0, fx->y - by);
			}
		}
		flags |= CT_PADFX_AGAIN;
	}
	else if(fx->touching)
	{
		// Let go: the finger stays a moment, so that the next press goes on with the same swipe
		if(!fx->released)
		{
			fx->released = true;
			fx->released_ms = now_ms;
		}
		if(now_ms - fx->released_ms >= kLiftMs)
			fx->touching = false;
		else
			flags |= CT_PADFX_AGAIN;
	}
	if(fx->touching && touch)
		*touch = ct_touch{ 0x7000 + (fx->serial & 0xff), fx->x, fx->y };
	return flags;
}

uint32_t ct_button_from_index(int index)
{
	return index >= 1 && index <= 16 ? (1u << (index - 1)) : 0u;
}

// ------------------------------------------------------------------ sounds and the microphone

size_t ct_sound(int kind, int16_t *out, size_t frames)
{
	static std::mutex made_mutex;
	static std::map<int, std::vector<int16_t>> made;
	std::lock_guard<std::mutex> lock(made_mutex);
	auto it = made.find(kind);
	if(it == made.end())
		it = made.emplace(kind, Make(kind)).first;
	const std::vector<int16_t> &pcm = it->second;
	const size_t have = pcm.size() / 2;
	if(out && frames)
		std::copy(pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(std::min(have, frames) * 2), out);
	return have;
}

void ct_sound_speaker_steps(int steps_ms[4])
{
	if(!steps_ms)
		return;
	steps_ms[0] = 0;
	steps_ms[1] = 850;
	steps_ms[2] = 1700;
	steps_ms[3] = 3200;
}

int ct_voice_level(const int16_t *pcm, size_t frames)
{
	return ctguest::LevelOf(pcm, frames);
}

int ct_voice_gate(void)
{
	const double db = 20.0 * std::log10(ctguest::kGateRms / 32768.0);
	return static_cast<int>(std::lround((db + 60.0) / 60.0 * 100.0));
}

} // extern "C"
