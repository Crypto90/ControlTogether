// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "Weak connection" over the game picture, by one rule everywhere: the desktop app (StreamSession's
// weakConnection, StreamView.qml), Android and iOS (mobile/core: "weak" in each stats JSON) and the
// browser page (web/js/weaknote.js is this in JavaScript; test/web/weaknote.test.mjs checks that both
// answer the same to test/web/weaknote-vectors.json).
//
// Shown while, over the last ten seconds, more of the packets got lost on the way (before repairs)
// than the player's "Warn about weak Wi-Fi" share AND the picture lost frames for it, so the repairs
// did not keep up. Loss that the repairs made up for is no news to the player: the picture is fine
// (a guest on an NVIDIA Shield saw the note come and go all the time with a perfect picture,
// 2026-12-07, when each second's loss alone decided). Once shown it stays until that has not been
// so for three seconds, so that it does not blink.

#ifndef COPLAY_WEAKNOTE_H
#define COPLAY_WEAKNOTE_H

#include <cstdint>
#include <deque>

namespace coplay {

class WeakNote
{
	public:
		/** How far back it looks. */
		static constexpr uint64_t kWindowMs = 10000;
		/** How long it stays after the connection is fine again. */
		static constexpr uint64_t kHoldMs = 3000;

		/**
		 * One look at the connection, about once a second (any steady pace works).
		 * `loss_percent`: lost on the way before repairs since the last look (< 0: not known now);
		 * `frames_lost_total`: frames lost after repairs (given up on) since the start; a smaller one
		 * than before (a new connection) counts anew from there. `limit_percent`: the player's
		 * "Warn about weak Wi-Fi". Returns whether the note shows now.
		 */
		bool Sample(uint64_t now_ms, double loss_percent, uint64_t frames_lost_total, double limit_percent)
		{
			uint64_t frames = 0;
			if(have_total && frames_lost_total >= last_total)
				frames = frames_lost_total - last_total;
			have_total = true;
			last_total = frames_lost_total;
			looks.push_back({ now_ms, loss_percent, frames });
			while(!looks.empty() && looks.front().at + kWindowMs <= now_ms)
				looks.pop_front();

			double loss_sum = 0;
			unsigned loss_count = 0;
			uint64_t frames_sum = 0;
			for(const Look &l : looks)
			{
				if(l.loss >= 0)
				{
					loss_sum += l.loss;
					loss_count++;
				}
				frames_sum += l.frames;
			}
			const bool weak = loss_count > 0 && loss_sum / loss_count > limit_percent && frames_sum > 0;
			if(weak)
			{
				shown = true;
				fine_since_set = false;
			}
			else if(shown)
			{
				if(!fine_since_set)
				{
					fine_since = now_ms;
					fine_since_set = true;
				}
				if(now_ms - fine_since >= kHoldMs)
				{
					shown = false;
					fine_since_set = false;
				}
			}
			return shown;
		}

		bool Shown() const { return shown; }

		/** A new connection: nothing of the old one counts. */
		void Reset()
		{
			looks.clear();
			have_total = false;
			last_total = 0;
			shown = false;
			fine_since_set = false;
		}

	private:
		struct Look
		{
			uint64_t at;
			double loss;
			uint64_t frames;
		};
		std::deque<Look> looks;
		bool have_total = false;
		uint64_t last_total = 0;
		bool shown = false;
		bool fine_since_set = false;
		uint64_t fine_since = 0;
};

}

#endif // COPLAY_WEAKNOTE_H
