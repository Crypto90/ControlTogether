// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The highlights of a game night (docs/supporters.md "Your game night"), by one rule everywhere: the
// desktop app (StreamSession), Android and iOS (mobile/core) and the browser page (web/js/highlights.js
// is this in JavaScript; test/web/highlights.test.mjs checks that both choose the same moments from
// test/web/highlight-vectors.json).
//
// Every half second the session tells what it hears and sees of each player: how loud their voice is,
// how many buttons they pressed, which emotes they sent; and who is there. From that each moment gets
// a score (0 to 100) for what it is: everybody laughing, one player losing it, the calm before the
// storm, the wildest minute, all hands on deck, GG all round, everybody cheering, nobody seeing it
// coming; and the quieter ones a calm evening still has: the whole crew there, somebody joining, the
// last round. A player's loudness and pace count against their own usual (a loud player shouting is
// no news; a quiet one is). Nothing of it leaves the device: it only says when to keep a picture of
// the game (Step() returns the moment's id, the caller keeps a frame from LeadMs() before) and in which
// order to offer them in the end (Best()): the three strongest first, at least three minutes apart,
// each kind once where the evening has others; the rest of the kept ones after them ("More moments").
// It also counts the evening in numbers (GetNumbers()): how lively each minute was, how long each
// player talked and how many buttons they pressed, their loudest moment and their emotes, how often
// everybody laughed, the longest quiet; for the card "The evening in numbers".

#ifndef COPLAY_HIGHLIGHTS_H
#define COPLAY_HIGHLIGHTS_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace coplay {

class Highlights
{
	public:
		/** How often Step() is called. */
		static constexpr uint64_t kStepMs = 500;
		/** Kept moments are at least this far apart: one moment of each stretch of the evening. */
		static constexpr uint64_t kApartMs = 180000;
		/** At most this many moments (and pictures) are kept while the evening goes on. */
		static constexpr size_t kKept = 10;

		/** What a moment is (its words on the card: web/js/recap.js HIGHLIGHT_WORDS). */
		enum class Kind : uint8_t { Laugh, Loud, LostIt, Calm, Rush, AllHands, BigMoment, GG, Cheer, Surprise, Crew, Joined, Last };

		static const char *KindName(Kind k)
		{
			switch(k)
			{
				case Kind::Laugh: return "laugh";
				case Kind::Loud: return "loud";
				case Kind::LostIt: return "lostIt";
				case Kind::Calm: return "calm";
				case Kind::Rush: return "rush";
				case Kind::AllHands: return "allHands";
				case Kind::BigMoment: return "bigMoment";
				case Kind::GG: return "gg";
				case Kind::Cheer: return "cheer";
				case Kind::Surprise: return "surprise";
				case Kind::Crew: return "crew";
				case Kind::Joined: return "joined";
				case Kind::Last: return "last";
			}
			return "loud";
		}

		/** How long before the moment the picture is taken: a laugh comes after what was funny. */
		static uint32_t LeadMs(Kind k)
		{
			switch(k)
			{
				case Kind::Laugh: return 1500;
				case Kind::Loud: return 1000;
				case Kind::LostIt: return 1000;
				case Kind::Calm: return 500;
				case Kind::GG: return 2000;
				case Kind::Cheer: return 2000;
				case Kind::Surprise: return 1500;
				default: return 0;
			}
		}

		/** One player in this half second. */
		struct Player
		{
			/** Who (the session's player id; not 0). */
			uint32_t id = 0;
			/**
			 * How loud their voice was: the RMS of its samples (-1 to 1) over the half second, times three,
			 * at most 1; 0 for silence, a muted microphone, or a player not heard here.
			 */
			double voice = 0;
			/** Buttons pressed (each press once). */
			uint32_t presses = 0;
			/** Whether they play with a controller (watchers and talkers do not count for "all hands"). */
			bool controller = false;
		};

		/** An emote sent in this half second: by whom and which (its name in the pack, e.g. "gg"). */
		struct Emote
		{
			uint32_t id = 0;
			std::string name;
		};

		struct Moment
		{
			/** The caller's handle for the picture it keeps; never 0. */
			uint32_t id = 0;
			Kind kind = Kind::Loud;
			uint64_t at_ms = 0;
			double score = 0;
			/** The player it is about ("Nova lost it"), 0 for everybody. */
			uint32_t who = 0;
		};

		/** One player's evening in numbers. */
		struct Tally
		{
			uint32_t id = 0;
			/** Half seconds with their voice at 0.1 or more, in milliseconds. */
			uint64_t talk_ms = 0;
			uint32_t presses = 0;
			uint32_t emotes = 0;
			/** Their loudest two seconds (the voice as Player has it). */
			double loudest = 0;
		};

		/** The evening in numbers. */
		struct Numbers
		{
			/** From the first half second to the last (or End()). */
			uint64_t length_ms = 0;
			/** How lively each minute was, 0 to 100: halfway between its average and its peak. */
			std::vector<int> curve;
			/** How often everybody laughed (each laugh once, however long). */
			uint32_t laughs = 0;
			uint64_t longest_quiet_ms = 0;
			/** Everybody who was there, in the order they came. */
			std::vector<Tally> players;
		};

		/**
		 * One half second: everybody who is there now and the emotes sent. Returns the id of a moment to
		 * keep a picture of (from LeadMs() of its kind before now), or 0. A moment kept before may have
		 * been dropped for it: Kept() holds those that still count.
		 */
		uint32_t Step(uint64_t now_ms, const std::vector<Player> &players, const std::vector<Emote> &emotes)
		{
			if(!started)
			{
				started = true;
				start_ms = now_ms;
			}
			Candidate best;
			// Who is new, who is the most there have been
			size_t present = players.size();
			for(const Player &p : players)
			{
				if(seen.count(p.id))
					continue;
				seen[p.id] = State();
				TallyOf(p.id);
				if(now_ms >= start_ms + 300000)
					Offer(best, Kind::Joined, 36, p.id);
			}
			if(present > most_present)
			{
				most_present = present;
				if(present >= 3 && now_ms >= start_ms + 120000)
					Offer(best, Kind::Crew, 35, 0);
			}

			// Voices: each against their own usual, over the last two seconds
			double total = 0;
			size_t excited = 0;
			double ratio_sum = 0;
			uint32_t loudest = 0;
			double loudest_ratio = 0;
			for(const Player &p : players)
			{
				State &s = seen[p.id];
				s.voices.push_back(Clamp(p.voice));
				while(s.voices.size() > 4)
					s.voices.pop_front();
				double avg = 0;
				for(double v : s.voices)
					avg += v;
				avg /= static_cast<double>(s.voices.size());
				total += avg;
				const double ratio = avg / std::max(s.voice_base, 0.05);
				if(avg >= 0.15 && ratio >= 2.2)
				{
					excited++;
					ratio_sum += ratio;
				}
				if(avg >= 0.35 && ratio >= 4.0 && ratio > loudest_ratio)
				{
					loudest = p.id;
					loudest_ratio = ratio;
				}
				Tally &t = TallyOf(p.id);
				if(Clamp(p.voice) >= 0.1)
					t.talk_ms += kStepMs;
				t.presses += p.presses;
				if(avg > t.loudest)
					t.loudest = avg;
			}
			const bool laugh = excited >= 3 || (excited >= 2 && present <= 3);
			if(laugh && !laughing)
				laughs++;
			laughing = laugh;
			if(laugh)
				Offer(best, Kind::Laugh, std::min(100.0, 60.0 + 8.0 * static_cast<double>(excited - 2)
					+ 20.0 * std::min(1.0, (ratio_sum / static_cast<double>(excited) - 2.2) / 4.0)), 0);
			else if(loudest != 0 && excited == 1)
				Offer(best, Kind::LostIt, 50.0 + 10.0 * std::min(2.0, (loudest_ratio - 4.0) / 2.0), loudest);
			if(!laugh && total >= 0.6)
				Offer(best, Kind::Loud, std::min(90.0, 40.0 + 40.0 * (total - 0.6)), 0);
			// After a long quiet (just now, or ended in the last three seconds: the voices count over two
			// seconds), the burst is the calm before the storm rather than one more laugh
			const bool after_quiet = quiet_ms >= 20000 || (quiet_was_ms >= 20000 && now_ms <= quiet_end_ms + 3000);
			if(after_quiet && total >= 0.45)
				Offer(best, Kind::Calm, 82.0 + 10.0 * std::min(1.0, total - 0.45), 0);

			// Buttons: the pace of the last ten seconds against everybody's usual
			double room_rate = 0;
			double room_base = 0;
			size_t with_controller = 0;
			size_t busy = 0;
			uint32_t fastest = 0;
			double fastest_ratio = 0;
			for(const Player &p : players)
			{
				State &s = seen[p.id];
				s.presses.push_back(p.presses);
				while(s.presses.size() > 20)
					s.presses.pop_front();
				uint32_t sum = 0;
				for(uint32_t n : s.presses)
					sum += n;
				const double rate = static_cast<double>(sum) / 10.0;
				room_rate += rate;
				room_base += s.press_base;
				if(p.controller)
				{
					// Busy: at least two presses a second over the last two seconds, three times their usual
					with_controller++;
					uint32_t recent = 0;
					for(size_t i = s.presses.size() >= 4 ? s.presses.size() - 4 : 0; i < s.presses.size(); i++)
						recent += s.presses[i];
					if(recent >= 4 && static_cast<double>(recent) >= 6.0 * s.press_base)
						busy++;
				}
				const double ratio = rate / std::max(s.press_base, 0.5);
				if(rate >= 4.0 && ratio >= 3.0 && ratio > fastest_ratio)
				{
					fastest = p.id;
					fastest_ratio = ratio;
				}
			}
			const double room_ratio = room_rate / std::max(room_base, 0.5);
			const bool rush = room_rate >= 3.0 && room_ratio >= 2.5;
			if(rush)
				Offer(best, Kind::Rush, 50.0 + std::min(35.0, 10.0 * (room_ratio - 2.5)), 0);
			else if(fastest != 0)
				Offer(best, Kind::BigMoment, 52.0 + std::min(20.0, 5.0 * (fastest_ratio - 3.0)), fastest);
			if(with_controller >= 2 && busy == with_controller && (busy >= 3 || players.size() == busy))
				Offer(best, Kind::AllHands, std::min(85.0, 58.0 + 6.0 * static_cast<double>(busy - 2)), 0);

			// Emotes: two or more players sending the same feeling within ten seconds
			for(const Emote &e : emotes)
			{
				sent.push_back({ now_ms, e.id, Feeling(e.name) });
				if(seen.count(e.id))
					TallyOf(e.id).emotes++;
			}
			while(!sent.empty() && sent.front().at + 10000 <= now_ms)
				sent.pop_front();
			const Kind feelings[] = { Kind::GG, Kind::Laugh, Kind::Cheer, Kind::Surprise };
			const double bases[] = { 75.0, 72.0, 70.0, 72.0 };
			for(size_t f = 0; f < 4; f++)
			{
				std::vector<uint32_t> who;
				for(const Sent &s : sent)
				{
					if(s.feeling == feelings[f] && std::find(who.begin(), who.end(), s.id) == who.end())
						who.push_back(s.id);
				}
				if(who.size() < 2)
					continue;
				Offer(best, feelings[f], std::min(95.0, bases[f] + 5.0 * static_cast<double>(who.size() - 2)), 0);
				// Once for the burst
				sent.erase(std::remove_if(sent.begin(), sent.end(), [&](const Sent &s) { return s.feeling == feelings[f]; }), sent.end());
			}

			// What is usual now: each player's voice over about a minute and a half, their pace over
			// about three minutes; the room's quiet
			for(const Player &p : players)
			{
				State &s = seen[p.id];
				s.voice_base += (Clamp(p.voice) - s.voice_base) / 180.0;
				s.press_base += (static_cast<double>(p.presses) * 2.0 - s.press_base) / 360.0;
			}
			// The minute's liveliness: the voices, the pace, and the moment the step found
			const double level = std::min(100.0, 70.0 * total + 6.0 * room_rate + 0.3 * best.score);
			const size_t minute = static_cast<size_t>((now_ms - start_ms) / 60000);
			if(minutes.size() <= minute)
				minutes.resize(minute + 1, Minute());
			minutes[minute].sum += level;
			minutes[minute].count++;
			if(level > minutes[minute].peak)
				minutes[minute].peak = level;
			last_ms = now_ms;

			if(total < 0.08)
			{
				quiet_ms += kStepMs;
				if(quiet_ms > longest_quiet_ms)
					longest_quiet_ms = quiet_ms;
			}
			else if(quiet_ms > 0)
			{
				quiet_was_ms = quiet_ms;
				quiet_end_ms = now_ms;
				quiet_ms = 0;
			}

			return best.score > 0 ? Keep(now_ms, best) : 0;
		}

		/** The evening is over: the last round, as a moment of its own; returns its id (a picture of now) or 0. */
		uint32_t End(uint64_t now_ms)
		{
			if(started && now_ms > last_ms)
				last_ms = now_ms;
			Candidate last;
			Offer(last, Kind::Last, 25, 0);
			return Keep(now_ms, last);
		}

		/** The evening in numbers, so far. */
		Numbers GetNumbers() const
		{
			Numbers n;
			n.length_ms = started ? last_ms - start_ms : 0;
			for(const Minute &m : minutes)
			{
				const double mean = m.count ? m.sum / static_cast<double>(m.count) : 0.0;
				n.curve.push_back(static_cast<int>(std::floor((mean + m.peak) / 2.0 + 0.5)));
			}
			n.laughs = laughs;
			n.longest_quiet_ms = longest_quiet_ms;
			n.players = tallies;
			return n;
		}

		/** The moments kept now (their pictures are the ones to keep). */
		const std::vector<Moment> &Kept() const { return kept; }

		/**
		 * The best `n` of the evening, best first: by score, a kind already chosen counting 40 % less
		 * each time, so that a lively evening shows three different moments.
		 */
		std::vector<Moment> Best(size_t n = 3) const
		{
			std::vector<Moment> left = kept;
			std::vector<Moment> out;
			std::map<Kind, int> chosen;
			while(out.size() < n && !left.empty())
			{
				size_t pick = 0;
				double pick_score = -1;
				for(size_t i = 0; i < left.size(); i++)
				{
					double s = left[i].score;
					for(int k = 0; k < chosen[left[i].kind]; k++)
						s *= 0.6;
					if(s > pick_score || (s == pick_score && left[i].at_ms < left[pick].at_ms))
					{
						pick = i;
						pick_score = s;
					}
				}
				chosen[left[pick].kind]++;
				out.push_back(left[pick]);
				left.erase(left.begin() + static_cast<long>(pick));
			}
			return out;
		}

		/**
		 * Which feeling an emote is, by its id in its pack (coplay::kEmotePacks): GG, a laugh, cheering,
		 * surprise; the rest none (Loud stands for none). web/js/highlights.js feeling() has the same lists. A look's
		 * pack (data) names its emotes' feelings itself: EmoteNightName() hands that word ("cheer") instead of the id.
		 */
		static Kind Feeling(const std::string &name)
		{
			if(name == "gg" || name == "trophy" || name == "crown")
				return Kind::GG;
			if(name == "laugh" || name == "lol" || name == "cat")
				return Kind::Laugh;
			if(name == "fire" || name == "heart" || name == "thumbs" || name == "clap" || name == "bolt" || name == "party" ||
				name == "star" || name == "yes" || name == "nice" || name == "pow" || name == "boom" || name == "penguin" ||
				name == "bunny" || name == "rocket" || name == "shooting" || name == "cake" || name == "pizza" || name == "nat20" ||
				name == "levelup" || name == "highfive" || name == "squad" || name == "cheers" || name == "hug" || name == "bff" ||
				name == "match" || name == "backup" || name == "cheer")
				return Kind::Cheer;
			if(name == "wow" || name == "shock" || name == "omg" || name == "popcorn" || name == "frog" || name == "ufo" ||
				name == "meteor" || name == "ghost" || name == "dragon" || name == "nooo" || name == "surprise")
				return Kind::Surprise;
			return Kind::Loud;
		}

	private:
		struct State
		{
			std::deque<double> voices;
			std::deque<uint32_t> presses;
			double voice_base = 0.06;
			double press_base = 0.5;
		};
		struct Sent
		{
			uint64_t at;
			uint32_t id;
			Kind feeling;
		};
		struct Minute
		{
			double sum = 0;
			int count = 0;
			double peak = 0;
		};
		struct Candidate
		{
			Kind kind = Kind::Loud;
			double score = 0;
			uint32_t who = 0;
		};

		static double Clamp(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

		Tally &TallyOf(uint32_t id)
		{
			for(Tally &t : tallies)
			{
				if(t.id == id)
					return t;
			}
			Tally t;
			t.id = id;
			tallies.push_back(t);
			return tallies.back();
		}

		static void Offer(Candidate &best, Kind kind, double score, uint32_t who)
		{
			if(score > best.score)
				best = { kind, score, who };
		}

		/** A moment kept if it is the best of its stretch and of the evening's kept ones; its id, or 0. */
		uint32_t Keep(uint64_t now_ms, const Candidate &c)
		{
			for(Moment &m : kept)
			{
				const uint64_t apart = m.at_ms > now_ms ? m.at_ms - now_ms : now_ms - m.at_ms;
				if(apart >= kApartMs)
					continue;
				if(c.score <= m.score)
					return 0;
				m = { ++last_id, c.kind, now_ms, c.score, c.who };
				// Another kept one may now be close too: the better one of them stays
				Tidy();
				return last_id;
			}
			if(kept.size() >= kKept)
			{
				auto low = std::min_element(kept.begin(), kept.end(), [](const Moment &a, const Moment &b) { return a.score < b.score; });
				if(c.score <= low->score)
					return 0;
				kept.erase(low);
			}
			kept.push_back({ ++last_id, c.kind, now_ms, c.score, c.who });
			return last_id;
		}

		void Tidy()
		{
			for(size_t i = 0; i < kept.size(); i++)
			{
				for(size_t j = i + 1; j < kept.size(); j++)
				{
					const uint64_t a = kept[i].at_ms, b = kept[j].at_ms;
					if((a > b ? a - b : b - a) >= kApartMs)
						continue;
					kept.erase(kept.begin() + static_cast<long>(kept[i].score >= kept[j].score ? j : i));
					Tidy();
					return;
				}
			}
		}

		bool started = false;
		uint64_t start_ms = 0;
		size_t most_present = 0;
		uint64_t quiet_ms = 0;
		uint64_t quiet_was_ms = 0;
		uint64_t quiet_end_ms = 0;
		uint32_t last_id = 0;
		std::map<uint32_t, State> seen;
		std::deque<Sent> sent;
		std::vector<Moment> kept;
		std::vector<Tally> tallies;
		std::vector<Minute> minutes;
		uint64_t last_ms = 0;
		uint64_t longest_quiet_ms = 0;
		uint32_t laughs = 0;
		bool laughing = false;
};

} // namespace coplay

#endif // COPLAY_HIGHLIGHTS_H
