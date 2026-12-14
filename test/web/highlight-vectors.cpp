// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Runs coplay's highlights of a game night (coplay/include/coplay/highlights.h) through a few made-up
// evenings and writes them and what it chose, as JSON. The browser page has the same rule in
// JavaScript (web/js/highlights.js); test/web/highlights.test.mjs expects the same answers. Made
// again after a change to either side (header only, no coplay build needed):
//
//   c++ -std=c++17 -Icoplay/include test/web/highlight-vectors.cpp -o /tmp/highlight-vectors
//   /tmp/highlight-vectors > test/web/highlight-vectors.json
//
// (On macOS with the Command Line Tools, add the build's own flags if <deque> is not found:
// -nostdinc++ -isystem /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1.)
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/highlights.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using coplay::Highlights;

/**
 * A small, steady stream of numbers, the same in every run and in highlights.test.mjs (which makes the
 * same evenings): no randomness of the system, only whole-number steps and exact divisions.
 */
struct Dice
{
	uint32_t s;
	double Next()
	{
		s = s * 1664525u + 1013904223u;
		return static_cast<double>(s >> 8) / 16777216.0;
	}
};

struct Step
{
	uint64_t at;
	std::vector<Highlights::Player> players;
	std::vector<Highlights::Emote> emotes;
};

static std::string Num(double v)
{
	char b[32];
	snprintf(b, sizeof(b), "%.4f", v);
	return b;
}

/**
 * An evening of `minutes` with `ids` playing: quiet talk and a calm pace, with the things given at
 * their seconds: "laugh" (everybody loud for 3 s), "shout:<id>" (one loud), "rush" (everybody
 * pressing fast for 20 s), "gg"/"wow"/"heart" (two emotes), "join:<id>" (from then on), "quiet"
 * (30 s silence before).
 */
static std::vector<Step> Evening(uint32_t seed, int minutes, std::vector<uint32_t> ids, std::vector<std::pair<int, std::string>> events)
{
	Dice d{ seed };
	std::vector<Step> out;
	std::vector<uint32_t> present = ids;
	std::vector<uint32_t> later;
	for(const auto &e : events)
	{
		if(e.second.rfind("join:", 0) == 0)
		{
			const uint32_t id = static_cast<uint32_t>(std::stoul(e.second.substr(5)));
			later.push_back(id);
			present.erase(std::remove(present.begin(), present.end(), id), present.end());
		}
	}
	for(uint64_t at = 0; at < static_cast<uint64_t>(minutes) * 60000; at += Highlights::kStepMs)
	{
		const int sec = static_cast<int>(at / 1000);
		Step st{ at, {}, {} };
		for(const auto &e : events)
		{
			if(e.second.rfind("join:", 0) == 0 && sec == e.first && at % 1000 == 0)
				present.push_back(static_cast<uint32_t>(std::stoul(e.second.substr(5))));
		}
		for(uint32_t id : present)
		{
			Highlights::Player p;
			p.id = id;
			p.controller = id != 4;
			p.voice = d.Next() < 0.3 ? 0.04 + 0.08 * d.Next() : 0.01 * d.Next();
			p.presses = d.Next() < 0.25 ? 1 : 0;
			for(const auto &e : events)
			{
				const int t = e.first;
				if(e.second == "laugh" && sec >= t && sec < t + 3)
					p.voice = 0.4 + 0.3 * d.Next();
				if(e.second == "shout:" + std::to_string(id) && sec >= t && sec < t + 2)
					p.voice = 0.6 + 0.2 * d.Next();
				if(e.second == "rush" && sec >= t && sec < t + 20 && p.controller)
					p.presses = 2 + static_cast<uint32_t>(3 * d.Next());
				if(e.second == "quiet" && sec >= t - 30 && sec < t)
					p.voice = 0;
				if(e.second == "quiet" && sec >= t && sec < t + 2)
					p.voice = 0.3 + 0.2 * d.Next();
			}
			st.players.push_back(p);
		}
		for(const auto &e : events)
		{
			if((e.second == "gg" || e.second == "wow" || e.second == "heart") && sec == e.first && at % 1000 == 0 && present.size() >= 2)
			{
				st.emotes.push_back({ present[0], e.second });
				st.emotes.push_back({ present[1], e.second });
			}
		}
		out.push_back(st);
	}
	return out;
}

static void Case(bool first, const char *name, uint32_t seed, int minutes, std::vector<uint32_t> ids,
	std::vector<std::pair<int, std::string>> events)
{
	// The evening itself is not written: highlights.test.mjs makes the same one from these (Evening())
	printf("%s\n  {\"name\": \"%s\", \"seed\": %u, \"minutes\": %d, \"ids\": [", first ? "" : ",", name, seed, minutes);
	for(size_t i = 0; i < ids.size(); i++)
		printf("%s%u", i ? ", " : "", ids[i]);
	printf("], \"events\": [");
	for(size_t i = 0; i < events.size(); i++)
		printf("%s[%d, \"%s\"]", i ? ", " : "", events[i].first, events[i].second.c_str());
	printf("],");
	const std::vector<Step> steps = Evening(seed, minutes, ids, events);
	Highlights h;
	std::string kept;
	for(size_t i = 0; i < steps.size(); i++)
	{
		const uint32_t id = h.Step(steps[i].at, steps[i].players, steps[i].emotes);
		if(id)
			kept += (kept.empty() ? "" : ", ") + std::string("[") + std::to_string(i) + ", " + std::to_string(id) + "]";
	}
	const uint64_t end = steps.empty() ? 0 : steps.back().at + Highlights::kStepMs;
	const uint32_t last = h.End(end);
	printf("\n   \"keep\": [%s], \"last\": %u, \"best\": [", kept.c_str(), last);
	const auto best = h.Best(3);
	for(size_t i = 0; i < best.size(); i++)
	{
		const auto &m = best[i];
		printf("%s{\"id\": %u, \"kind\": \"%s\", \"at\": %llu, \"score\": %s, \"who\": %u}", i ? ", " : "", m.id, Highlights::KindName(m.kind),
			static_cast<unsigned long long>(m.at_ms), Num(m.score).c_str(), m.who);
	}
	// The evening in numbers
	const auto n = h.GetNumbers();
	printf("], \"numbers\": {\"length\": %llu, \"laughs\": %u, \"quiet\": %llu, \"curve\": [", static_cast<unsigned long long>(n.length_ms), n.laughs,
		static_cast<unsigned long long>(n.longest_quiet_ms));
	for(size_t i = 0; i < n.curve.size(); i++)
		printf("%s%d", i ? ", " : "", n.curve[i]);
	printf("], \"players\": [");
	for(size_t i = 0; i < n.players.size(); i++)
	{
		const auto &t = n.players[i];
		printf("%s{\"id\": %u, \"talk\": %llu, \"presses\": %u, \"emotes\": %u, \"loudest\": %s}", i ? ", " : "", t.id,
			static_cast<unsigned long long>(t.talk_ms), t.presses, t.emotes, Num(t.loudest).c_str());
	}
	printf("]}");
	// All kept ones in the order they are offered ("More moments" after the first three)
	printf(", \"all\": [");
	const auto all = h.Best(Highlights::kKept);
	for(size_t i = 0; i < all.size(); i++)
		printf("%s%u", i ? ", " : "", all[i].id);
	printf("]}");
}

int main()
{
	printf("[");
	Case(true, "a lively evening of four", 7, 16, { 1, 2, 3, 4 },
		{ { 150, "laugh" }, { 330, "rush" }, { 560, "gg" }, { 700, "shout:2" }, { 860, "laugh" } });
	Case(false, "two players, a laugh, a shout, the calm before a storm", 11, 12, { 1, 2 },
		{ { 90, "laugh" }, { 300, "shout:1" }, { 560, "quiet" } });
	Case(false, "a calm evening: somebody joins, the crew is complete", 3, 14, { 1, 2 },
		{ { 200, "join:3" }, { 420, "join:5" } });
	Case(false, "emotes: wow and hearts", 5, 10, { 1, 2, 3 },
		{ { 120, "wow" }, { 400, "heart" }, { 405, "heart" } });
	Case(false, "everybody presses at once", 9, 8, { 1, 2, 3 },
		{ { 200, "rush" } });
	printf("\n]\n");
	return 0;
}
