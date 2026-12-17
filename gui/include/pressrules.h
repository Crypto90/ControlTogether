// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_PRESSRULES_H
#define CHIAKI_PRESSRULES_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

/**
 * Controller press sounds: when a session shows the players' controllers, everybody hears the others' presses,
 * as if they sat next to each other (web/sounds/presses/, cut from real recordings). These are the rules of when
 * and how, the same everywhere: here for the desktop (presssounds.h plays them), web/js/presssounds.js for the
 * page, the phone and TV apps' display and the OBS overlay. test/web/press-vectors.cpp writes this header's
 * answers to a few looks into press-vectors.json, and test/web/presssounds.test.mjs expects the same from the page.
 *
 * - Only the others' presses: one's own controller already clicks, and a copy would echo late.
 * - The edges of each player's controller as the display draws it: a button going down is a press, going up its
 *   release (7 dB softer). L2 and R2 by their travel: pressed from 64 of 255, released under 32.
 * - Each kind its own recordings (face buttons, d-pad, L1/R1, L2/R2, stick clicks, touchpad, Options/Create/PS),
 *   PlayStation and Xbox controllers each their own set. Never the same recording twice in a row for a kind, and
 *   each time a little pitch (+-0.6 semitone) and loudness (+-1.5 dB) of its own.
 * - Mashing is a rattle, not a machine gun: up to 4 presses a second at full level, then quieter the faster, down
 *   to half (-6 dB) from 14 a second; at most 3 sounds of a player at once and 8 in all (Voices: the oldest gives
 *   way); at most 2 new sounds of a player in one look (edges that came together are spread over a few ms).
 * - Each player from where their controller is drawn: their place, -1 (left edge) to 1 (right edge), times 1.5,
 *   at most 0.8 to either side.
 * - The first look at a player, and after Forget(), makes no sound: what is held then was pressed before.
 */
namespace press {

enum Kind { Face, Dpad, Shoulder, Trigger, Stick, Touchpad, System, KindCount };
enum Edge { Down, Up };
enum Set { PlayStation, Xbox, SetCount };

constexpr int kTriggerOn = 64;
constexpr int kTriggerOff = 32;
constexpr double kReleaseDb = -7.0;
constexpr double kRateWindow = 0.5;
constexpr double kRateFull = 4.0;
constexpr double kRateHalf = 14.0;
constexpr int kVoicesPlayer = 3;
constexpr int kVoicesAll = 8;
constexpr int kNewPerLook = 2;
constexpr double kSpread = 0.008;
constexpr double kPitchSemitones = 0.6;
constexpr double kGainDb = 1.5;
constexpr double kPanWidth = 1.5;
constexpr double kPanMax = 0.8;
/** The setting's level when nobody chose one: quiet, under the game. */
constexpr int kDefaultVolume = 50;

/** The kind of a button of the controller state (chiaki/controller.h: Cross is bit 0, PS bit 15). */
inline Kind KindOfBit(int bit)
{
	if(bit <= 3)
		return Face;
	if(bit <= 7)
		return Dpad;
	if(bit <= 9)
		return Shoulder;
	if(bit <= 11)
		return Stick;
	if(bit == 14)
		return Touchpad;
	return System;
}

/** The setting's level 0..100 as a factor, as the app's other sounds: half way is about -12 dB. */
inline double LevelGain(int volume)
{
	const double v = std::clamp(volume, 0, 100) / 100.0;
	return v * v;
}

/** Quieter the faster: full up to kRateFull presses a second, half from kRateHalf. */
inline double RateGain(double rate)
{
	if(rate <= kRateFull)
		return 1.0;
	return std::max(0.5, 1.0 - 0.5 * (rate - kRateFull) / (kRateHalf - kRateFull));
}

inline double PanOf(double place)
{
	return std::clamp(kPanWidth * place, -kPanMax, kPanMax);
}

/** xorshift32: the same numbers here and in the page's copy, for the same answers in the tests. */
struct Random
{
	uint32_t s;
	explicit Random(uint32_t seed) : s(seed ? seed : 1u) {}
	uint32_t Next()
	{
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return s;
	}
	/** 0 <= x < 1 */
	double Unit() { return Next() / 4294967296.0; }
	int Below(int n) { return static_cast<int>(Next() % static_cast<uint32_t>(n)); }
};

struct Pad
{
	uint32_t buttons = 0;
	int l2 = 0;
	int r2 = 0;
};

/** A player's controller as drawn now. */
struct Seen
{
	int slot = 0;
	Pad pad;
	Set set = PlayStation;
	/** Where it is drawn: -1 the left edge of the picture, 0 the middle, 1 the right edge. */
	double place = 0.0;
};

/** One sound to play: the `pick`th recording of its set, kind and edge. */
struct Sound
{
	int slot = 0;
	Set set = PlayStation;
	Kind kind = Face;
	Edge edge = Down;
	int pick = 0;
	double gain = 1.0;
	double pitch = 1.0;
	double pan = 0.0;
	/** Seconds after the look. */
	double delay = 0.0;
};

/** How many recordings there are of each set, kind and edge (web/sounds/presses/presses.json). */
using Counts = std::array<std::array<std::array<int, 2>, KindCount>, SetCount>;

class Rules
{
	public:
		explicit Rules(uint32_t seed = 0x5eed1234u) : rng(seed) {}

		void SetCounts(const Counts &c) { counts = c; }

		/** What to play for a look at everybody's controller at `now` (seconds); own_slot's never sound. */
		std::vector<Sound> Look(double now, const std::vector<Seen> &seen, int own_slot)
		{
			std::vector<Sound> out;
			std::map<int, Player> next;
			for(const Seen &s : seen)
			{
				auto known = players.find(s.slot);
				Player p = known != players.end() ? known->second : Player();
				const bool l2 = p.l2 ? s.pad.l2 >= kTriggerOff : s.pad.l2 >= kTriggerOn;
				const bool r2 = p.r2 ? s.pad.r2 >= kTriggerOff : s.pad.r2 >= kTriggerOn;
				if(known == players.end() || s.slot == own_slot)
				{
					// The first look, and our own: what is held now makes no sound
					p.buttons = s.pad.buttons;
					p.l2 = l2;
					p.r2 = r2;
					next[s.slot] = p;
					continue;
				}
				struct Change { Kind kind; Edge edge; };
				std::vector<Change> changes;
				const uint32_t down = s.pad.buttons & ~p.buttons;
				const uint32_t up = p.buttons & ~s.pad.buttons;
				for(int bit = 0; bit < 16; bit++)
					if(down >> bit & 1u)
						changes.push_back({ KindOfBit(bit), Down });
				if(l2 && !p.l2)
					changes.push_back({ Trigger, Down });
				if(r2 && !p.r2)
					changes.push_back({ Trigger, Down });
				for(int bit = 0; bit < 16; bit++)
					if(up >> bit & 1u)
						changes.push_back({ KindOfBit(bit), Up });
				if(!l2 && p.l2)
					changes.push_back({ Trigger, Up });
				if(!r2 && p.r2)
					changes.push_back({ Trigger, Up });
				p.buttons = s.pad.buttons;
				p.l2 = l2;
				p.r2 = r2;

				const size_t take = std::min<size_t>(changes.size(), kNewPerLook);
				for(size_t i = 0; i < take; i++)
				{
					const Change &c = changes[i];
					const double delay = i == 0 ? 0.0 : kSpread * (0.5 + rng.Unit());
					const double at = now + delay;
					if(c.edge == Down)
						p.presses.push_back(at);
					p.presses.erase(std::remove_if(p.presses.begin(), p.presses.end(),
						[at](double t) { return at - t >= kRateWindow; }), p.presses.end());
					const double rate = p.presses.size() / kRateWindow;
					const int n = counts[s.set][c.kind][c.edge];
					if(n <= 0)
						continue;
					int pick = rng.Below(n);
					int &last = p.last[c.kind][c.edge];
					if(n > 1 && pick == last)
						pick = (pick + 1 + rng.Below(n - 1)) % n;
					last = pick;
					const double db = (rng.Unit() * 2.0 - 1.0) * kGainDb + (c.edge == Up ? kReleaseDb : 0.0);
					const double pitch = std::pow(2.0, (rng.Unit() * 2.0 - 1.0) * kPitchSemitones / 12.0);
					Sound sound;
					sound.slot = s.slot;
					sound.set = s.set;
					sound.kind = c.kind;
					sound.edge = c.edge;
					sound.pick = pick;
					sound.gain = std::pow(10.0, db / 20.0) * RateGain(rate);
					sound.pitch = pitch;
					sound.pan = PanOf(s.place);
					sound.delay = delay;
					out.push_back(sound);
				}
				next[s.slot] = p;
			}
			// Whoever is not drawn now starts afresh when they are again
			players.swap(next);
			return out;
		}

		/** The next look starts afresh (the controllers shown again, another session). */
		void Forget() { players.clear(); }

	private:
		struct Player
		{
			uint32_t buttons = 0;
			bool l2 = false;
			bool r2 = false;
			std::vector<double> presses;
			std::array<std::array<int, 2>, KindCount> last;
			Player() { for(auto &k : last) k = { -1, -1 }; }
		};

		Random rng;
		Counts counts{};
		std::map<int, Player> players;
};

/** At most kVoicesPlayer sounds of a player at once and kVoicesAll in all: the oldest gives way. */
class Voices
{
	public:
		/**
		 * A sound of `slot` from `start` for `length` seconds: the ids of the sounds that give way for it (faded out
		 * then), the oldest first. Its own id is *id.
		 */
		std::vector<int> Admit(int slot, double start, double length, int *id)
		{
			std::vector<int> gone;
			playing.erase(std::remove_if(playing.begin(), playing.end(), [start](const V &v) { return v.end <= start; }),
				playing.end());
			const auto oldest = [this, &gone](bool only_slot, int slot) {
				auto it = playing.end();
				for(auto i = playing.begin(); i != playing.end(); ++i)
					if((!only_slot || i->slot == slot) && (it == playing.end() || i->start < it->start))
						it = i;
				if(it != playing.end())
				{
					gone.push_back(it->id);
					playing.erase(it);
				}
			};
			while(std::count_if(playing.begin(), playing.end(), [slot](const V &v) { return v.slot == slot; }) >= kVoicesPlayer)
				oldest(true, slot);
			while(static_cast<int>(playing.size()) >= kVoicesAll)
				oldest(false, slot);
			const int mine = ++last_id;
			playing.push_back({ slot, start, start + length, mine });
			if(id)
				*id = mine;
			return gone;
		}

		void Clear() { playing.clear(); }

	private:
		struct V
		{
			int slot;
			double start;
			double end;
			int id;
		};
		std::vector<V> playing;
		int last_id = 0;
};

} // namespace press

#endif // CHIAKI_PRESSRULES_H
