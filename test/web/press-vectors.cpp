// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Runs the controller press sounds' rules (gui/include/pressrules.h, the desktop's) through a few sessions and
// writes what they play, as JSON. The page, the phone and TV apps' display and the OBS overlay have the same rules
// in JavaScript (web/js/presssounds.js); test/web/presssounds.test.mjs expects the same answers. Made again after a
// change to either side (header only, no build needed):
//
//   c++ -std=c++17 -Igui/include test/web/press-vectors.cpp -o /tmp/press-vectors
//   /tmp/press-vectors > test/web/press-vectors.json
//
// (On macOS with the Command Line Tools, add -nostdinc++ -isystem
// /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1 if <map> is not found.)
// Not part of the build: the JSON it writes is in the repository.

#include <pressrules.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace press;

static constexpr uint32_t kSeed = 0x5eed1234u;
static constexpr double kLook = 1.0 / 30.0; // the desktop's display looks every 33 ms

/** One look: everybody's controller then. */
struct Frame
{
	double t;
	std::vector<Seen> seen;
};

static std::string Num(double v)
{
	char buf[40];
	std::snprintf(buf, sizeof(buf), "%.17g", v);
	return buf;
}

static void Case(bool first, const char *name, int own, const std::vector<Frame> &frames, Counts counts)
{
	Rules rules(kSeed);
	rules.SetCounts(counts);
	std::string looks, sounds;
	for(size_t i = 0; i < frames.size(); i++)
	{
		const Frame &f = frames[i];
		looks += std::string(i ? ",\n      " : "") + "{\"t\": " + Num(f.t) + ", \"seen\": [";
		for(size_t j = 0; j < f.seen.size(); j++)
		{
			const Seen &s = f.seen[j];
			looks += std::string(j ? ", " : "") + "{\"slot\": " + std::to_string(s.slot) + ", \"b\": " + std::to_string(s.pad.buttons)
				+ ", \"l2\": " + std::to_string(s.pad.l2) + ", \"r2\": " + std::to_string(s.pad.r2) + ", \"set\": " + std::to_string(s.set)
				+ ", \"place\": " + Num(s.place) + "}";
		}
		looks += "]}";
		for(const Sound &s : rules.Look(f.t, f.seen, own))
		{
			sounds += std::string(sounds.empty() ? "" : ",\n      ") + "[" + std::to_string(i) + ", " + std::to_string(s.slot) + ", "
				+ std::to_string(s.set) + ", " + std::to_string(s.kind) + ", " + std::to_string(s.edge) + ", " + std::to_string(s.pick)
				+ ", " + Num(s.gain) + ", " + Num(s.pitch) + ", " + Num(s.pan) + ", " + Num(s.delay) + "]";
		}
	}
	std::string c;
	for(int set = 0; set < SetCount; set++)
	{
		c += set ? ", [" : "[";
		for(int k = 0; k < KindCount; k++)
			c += std::string(k ? ", " : "") + "[" + std::to_string(counts[set][k][0]) + ", " + std::to_string(counts[set][k][1]) + "]";
		c += "]";
	}
	std::printf("%s\n  {\"name\": \"%s\", \"own\": %d, \"counts\": [%s],\n    \"looks\": [%s],\n    \"sounds\": [%s]}",
		first ? "" : ",", name, own, c.c_str(), looks.c_str(), sounds.c_str());
}

/** Everybody's controller at each look from t0 to t1, as functions of the time. */
static std::vector<Frame> Looks(double t0, double t1, const std::function<std::vector<Seen>(double)> &at)
{
	std::vector<Frame> v;
	for(int i = 0; t0 + i * kLook < t1 + 1e-9; i++)
	{
		// Whole microseconds: the page reads the same time from the JSON
		const double t = std::round((t0 + i * kLook) * 1e6) / 1e6;
		v.push_back({ t, at(t) });
	}
	return v;
}

static Seen Player(int slot, uint32_t buttons, Set set = PlayStation, double place = 0.0, int l2 = 0, int r2 = 0)
{
	Seen s;
	s.slot = slot;
	s.pad.buttons = buttons;
	s.pad.l2 = l2;
	s.pad.r2 = r2;
	s.set = set;
	s.place = place;
	return s;
}

static bool Held(double t, double from, double to) { return t >= from && t < to; }

int main()
{
	Counts counts{};
	for(int set = 0; set < SetCount; set++)
		for(int k = 0; k < KindCount; k++)
			counts[set][k] = { 6, 4 };
	Counts few = counts;
	few[PlayStation][Face] = { 1, 0 };

	std::printf("{\"seed\": %u, \"look\": %s, \"cases\": [", kSeed, Num(kLook).c_str());

	// Mia (slot 2, right) presses Cross once; Ava (slot 1) is us
	Case(true, "a press and its release", 1, Looks(0, 0.5, [](double t) {
		return std::vector<Seen>{ Player(1, 0, PlayStation, 0.0), Player(2, Held(t, 0.1, 0.22) ? 1u : 0u, PlayStation, 0.32) };
	}), counts);

	// Our own presses never sound, whatever we press
	Case(false, "our own presses are silent", 1, Looks(0, 0.6, [](double t) {
		return std::vector<Seen>{ Player(1, Held(t, 0.1, 0.2) ? 1u : Held(t, 0.3, 0.45) ? 0x0300u : 0u, PlayStation, 0.0, Held(t, 0.2, 0.5) ? 255 : 0),
			Player(2, 0, PlayStation, 0.3) };
	}), counts);

	// What is held at the first look was pressed before: only its release is heard
	Case(false, "the first look is silent", 1, Looks(0, 0.4, [](double t) {
		return std::vector<Seen>{ Player(2, Held(t, 0, 0.2) ? 0x0010u : 0u, Xbox, -0.4) };
	}), counts);

	// Leo (slot 0, left, Xbox) mashes Square and Cross, about 14 a second: quieter and quieter
	Case(false, "mashing gets quieter", 1, Looks(0, 1.6, [](double t) {
		const double phase = std::fmod(t, 1.0 / 7.0);
		const bool square = std::fmod(t, 2.0 / 7.0) < 1.0 / 7.0;
		const uint32_t b = phase < 0.045 ? (square ? 4u : 1u) : 0u;
		return std::vector<Seen>{ Player(0, b, Xbox, -0.33), Player(1, 0) };
	}), counts);

	// L2 by its travel: pressed from 64, held down to 32, released under it
	Case(false, "a trigger by its travel", 1, Looks(0, 0.6, [](double t) {
		int l2 = 0;
		if(t >= 0.1 && t < 0.2) l2 = 40;
		else if(t >= 0.2 && t < 0.3) l2 = 120;
		else if(t >= 0.3 && t < 0.4) l2 = 50;
		else if(t >= 0.4 && t < 0.5) l2 = 20;
		return std::vector<Seen>{ Player(2, 0, PlayStation, 0.5, l2, 0) };
	}), counts);

	// Four buttons in one look: two sounds, the second a few milliseconds later
	Case(false, "four at once: two sounds", 1, Looks(0, 0.3, [](double t) {
		return std::vector<Seen>{ Player(2, Held(t, 0.1, 0.2) ? 0x000fu : 0u, PlayStation, 0.1) };
	}), counts);

	// Every kind once, by both sets, at both edges of the picture
	Case(false, "every kind, both sets", 1, Looks(0, 1.2, [](double t) {
		static const uint32_t bits[] = { 1u << 0, 1u << 4, 1u << 8, 1u << 10, 1u << 14, 1u << 12, 1u << 13, 1u << 15 };
		const int i = static_cast<int>(t / 0.14);
		const uint32_t b = i < 8 && std::fmod(t, 0.14) < 0.07 ? bits[i] : 0u;
		return std::vector<Seen>{ Player(0, b, Xbox, -1.0), Player(3, b, PlayStation, 1.0, 0, i == 3 && std::fmod(t, 0.14) < 0.07 ? 200 : 0) };
	}), counts);

	// A player gone from the picture and back: the first look again
	Case(false, "gone and back", 1, Looks(0, 0.5, [](double t) {
		std::vector<Seen> v{ Player(1, 0) };
		if(!Held(t, 0.15, 0.25))
			v.push_back(Player(2, Held(t, 0.1, 0.4) ? 2u : 0u, PlayStation, 0.2));
		return v;
	}), counts);

	// One recording of a kind: always that one; none: silent
	Case(false, "one recording or none", 1, Looks(0, 0.6, [](double t) {
		return std::vector<Seen>{ Player(2, Held(t, 0.1, 0.15) || Held(t, 0.3, 0.35) ? 1u : 0u, PlayStation, 0.0) };
	}), few);

	// Voices: three of a player at once, eight in all, the oldest gives way
	std::printf("],\n \"voices\": {\"admits\": [");
	Voices voices;
	std::string gone, ids;
	const double admits[][3] = { { 0, 0.00, 0.10 }, { 0, 0.02, 0.10 }, { 0, 0.04, 0.10 }, { 0, 0.06, 0.10 }, { 1, 0.07, 0.30 },
		{ 2, 0.07, 0.30 }, { 3, 0.07, 0.30 }, { 4, 0.08, 0.30 }, { 5, 0.08, 0.30 }, { 6, 0.08, 0.30 }, { 7, 0.09, 0.30 },
		{ 0, 0.20, 0.05 }, { 2, 0.50, 0.10 } };
	for(size_t i = 0; i < sizeof(admits) / sizeof(admits[0]); i++)
	{
		int id = 0;
		const std::vector<int> g = voices.Admit(static_cast<int>(admits[i][0]), admits[i][1], admits[i][2], &id);
		std::printf("%s[%d, %s, %s]", i ? ", " : "", static_cast<int>(admits[i][0]), Num(admits[i][1]).c_str(), Num(admits[i][2]).c_str());
		gone += std::string(i ? ", " : "") + "[";
		for(size_t j = 0; j < g.size(); j++)
			gone += std::string(j ? ", " : "") + std::to_string(g[j]);
		gone += "]";
		ids += std::string(i ? ", " : "") + std::to_string(id);
	}
	std::printf("],\n  \"gone\": [%s],\n  \"ids\": [%s]}}\n", gone.c_str(), ids.c_str());
	return 0;
}
