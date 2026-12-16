// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: your game night (ct_night_*, ctmobile.h). A session (a friend's, ctmobile.cpp, or
// sharing from here, cthost.cpp) notes what it hears and sees between two steps in its Ears: each
// voice's loudness as it plays, the own one while the microphone is open, the buttons each player
// pressed. A step turns that into coplay's highlights (coplay/highlights.h), the same rule as the
// desktop's and the page's (web/js/gamenight.js).

#ifndef CTNIGHT_INTERNAL_H
#define CTNIGHT_INTERNAL_H

#include "ctmobile.h"

#include <coplay/highlights.h>

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace ctnight {

/** What a session heard and saw since the last step. Filled from any thread (its own mutex). */
class Ears
{
	public:
		/** A piece of a player's voice as it plays (only voices heard here). */
		void Voice(uint8_t slot, const int16_t *pcm, size_t n);
		/** A piece of the own microphone, while it is open and not muted. */
		void Self(const int16_t *pcm, size_t n);
		/** A player's buttons now: each newly pressed one counts once. */
		void Buttons(uint8_t slot, uint32_t buttons);
		/** An emote somebody sent, ours too: its id ("fire", coplay::EmoteName). */
		void Emote(uint8_t slot, const std::string &name);
		/** The emotes sent since the last time, as coplay/highlights.h takes them (by player id). Starts over. */
		std::vector<coplay::Highlights::Emote> TakeEmotes();
		/**
		 * Since the last time: each voice's loudness (the RMS times three, at most 1, as coplay/highlights.h
		 * takes it; the own one at `self_slot`) and each player's presses. Starts over.
		 */
		void Take(uint8_t self_slot, std::map<uint8_t, double> &levels, std::map<uint8_t, uint32_t> &presses);

	private:
		std::mutex mutex;
		std::map<uint8_t, std::pair<double, uint64_t>> voices;
		double self_sum = 0;
		uint64_t self_count = 0;
		std::map<uint8_t, uint32_t> pressed;
		std::map<uint8_t, uint32_t> held;
		std::vector<coplay::Highlights::Emote> emotes;
};

/** One player in the session now. */
struct Who
{
	uint8_t slot = 0;
	std::string name;
	bool controller = false;
};

/** The words of a moment, with the name it is about (web/js/gamenight.js momentWords()). */
std::string Words(coplay::Highlights::Kind kind, const std::string &name);

} // namespace ctnight

struct ct_night
{
	std::mutex mutex;
	coplay::Highlights highlights;
	bool started = false;
	uint64_t start_ms = 0;
	uint64_t last_ms = 0;
	/** Who each player id (slot + 1) is, as last seen: the words name them. */
	std::map<uint32_t, std::string> names;
	/** The end's JSON once it was asked for: asked again (its size first, then it), the same. */
	std::string ended;

	/**
	 * One half second: who is there and what was heard and seen; the id of a moment to keep a picture of,
	 * or 0. `now_ms`: the steady clock's (0: now; the test gives its own).
	 */
	uint32_t Step(const std::vector<ctnight::Who> &who, uint8_t self_slot, ctnight::Ears &ears, uint32_t *lead_ms, uint64_t now_ms = 0);
};

#endif // CTNIGHT_INTERNAL_H
