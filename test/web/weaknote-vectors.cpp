// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Runs coplay's "Weak connection" rule (coplay/include/coplay/weaknote.h) through a few connections
// and writes when the note shows, as JSON. The browser page has the same rule in JavaScript
// (web/js/weaknote.js); test/web/weaknote.test.mjs expects the same answers. Made again after a
// change to either side (header only, no coplay build needed):
//
//   c++ -std=c++17 -Icoplay/include test/web/weaknote-vectors.cpp -o /tmp/weaknote-vectors
//   /tmp/weaknote-vectors > test/web/weaknote-vectors.json
//
// (On macOS with the Command Line Tools, add the build's own flags if <deque> is not found:
// -nostdinc++ -isystem /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1.)
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/weaknote.h>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

struct Look
{
	uint64_t at;
	double loss;
	uint64_t total;
};

static void Case(bool first, const char *name, double limit, const std::vector<Look> &looks)
{
	coplay::WeakNote note;
	std::string looks_json, shown_json;
	for(size_t i = 0; i < looks.size(); i++)
	{
		const Look &l = looks[i];
		const bool shown = note.Sample(l.at, l.loss, l.total, limit);
		char buf[96];
		std::snprintf(buf, sizeof(buf), "%s[%llu, %g, %llu]", i ? ", " : "", static_cast<unsigned long long>(l.at), l.loss,
			static_cast<unsigned long long>(l.total));
		looks_json += buf;
		shown_json += std::string(i ? ", " : "") + (shown ? "true" : "false");
	}
	std::printf("%s\n    {\"name\": \"%s\", \"limit\": %g,\n     \"looks\": [%s],\n     \"shown\": [%s]}", first ? "" : ",", name, limit,
		looks_json.c_str(), shown_json.c_str());
}

/** One look a second for `seconds`, from `start` ms: the loss and the total of lost frames as functions of the second. */
static std::vector<Look> Seconds(int seconds, const std::function<double(int)> &loss, const std::function<uint64_t(int)> &total,
	uint64_t start = 1000)
{
	std::vector<Look> v;
	for(int s = 0; s < seconds; s++)
		v.push_back({ start + static_cast<uint64_t>(s) * 1000, loss(s), total(s) });
	return v;
}

int main()
{
	std::printf("{\"window_ms\": %llu, \"hold_ms\": %llu, \"cases\": [", static_cast<unsigned long long>(coplay::WeakNote::kWindowMs),
		static_cast<unsigned long long>(coplay::WeakNote::kHoldMs));
	// The Shield's guest: lots lost on the way, all of it repaired, a perfect picture: never
	Case(true, "repaired loss only", 3, Seconds(20, [](int s) { return s % 3 ? 6.0 : 12.0; }, [](int) { return 0; }));
	// Over the share, and a frame lost at second 5: from then until the frame is ten seconds old, and three more
	Case(false, "loss and a lost frame", 3, Seconds(22, [](int) { return 6.0; }, [](int s) { return s >= 5 ? 1 : 0; }));
	// Frames lost, but less lost on the way than the share: not the Wi-Fi's doing as far as the note goes
	Case(false, "lost frames under the share", 3, Seconds(15, [](int) { return 1.0; }, [](int s) { return static_cast<uint64_t>(s); }));
	// A single bad second among ten good ones: the average over ten seconds stays under the share
	Case(false, "one bad second", 3, Seconds(20, [](int s) { return s == 12 ? 20.0 : 0.5; }, [](int s) { return s >= 12 ? 2 : 0; }));
	// Around the share, frames lost now and then: shown once and kept, not blinking
	Case(false, "around the share", 3,
		Seconds(30, [](int s) { return s % 2 ? 4.5 : 2.0; }, [](int s) { return static_cast<uint64_t>(s / 4); }));
	// The loss not known for a while (no picture coming): those seconds do not count
	Case(false, "loss not known", 3,
		Seconds(16, [](int s) { return s < 6 ? -1.0 : 8.0; }, [](int s) { return s >= 8 ? 3 : 0; }));
	// A new connection counts its lost frames from 0 again: no jump from the old total
	Case(false, "new connection", 3,
		Seconds(14, [](int) { return 5.0; }, [](int s) { return s < 6 ? 40 : 0; }));
	// The share at 0: any loss with a lost frame; at 100: never
	Case(false, "share 0", 0, Seconds(8, [](int s) { return s == 2 ? 0.4 : 0.0; }, [](int s) { return s >= 2 ? 1 : 0; }));
	Case(false, "share 100", 100, Seconds(8, [](int) { return 60.0; }, [](int s) { return static_cast<uint64_t>(s * 5); }));
	// Looks five times a second (the desktop's console timer): the same ten seconds, the same three
	{
		std::vector<Look> v;
		for(int i = 0; i < 110; i++)
			v.push_back({ 1000 + static_cast<uint64_t>(i) * 200, 7.0, static_cast<uint64_t>(i >= 10 && i < 30 ? i - 9 : (i >= 30 ? 21 : 0)) });
		Case(false, "five looks a second", 3, v);
	}
	std::printf("\n]}\n");
	return 0;
}
