// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your game night in the phone core (ct_night_*, ctnight_internal.h): what a session hears and sees
// (Ears: voices, the own one, buttons) becomes coplay's moments (coplay/highlights.h, whose rule the
// page's tests check against the desktop's), and the end says them in words with the names, and the
// evening in numbers.

#include "ctmobile.h"
#include "ctnight_internal.h"

#include <coplay/protocol.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int failures = 0;

static void Check(bool ok, const char *what)
{
	if(!ok)
	{
		fprintf(stderr, "FAILED: %s\n", what);
		failures++;
	}
}

static std::string End(ct_night *n)
{
	char out[8192];
	ct_night_end(n, out, sizeof(out));
	return out;
}

int main()
{
	// Nothing yet: an evening of none
	ct_night *empty = ct_night_new();
	const std::string none = End(empty);
	Check(none.find("\"minutes\":0") != std::string::npos && none.find("\"last\":0") != std::string::npos
		&& none.find("\"moments\":[]") != std::string::npos, "an evening without steps has no moments");
	ct_night_free(empty);
	Check(ct_night_step_session(nullptr, nullptr, nullptr) == 0 && ct_night_step_host(nullptr, nullptr, nullptr) == 0,
		"no night, no session: nothing");

	// Ears: each newly pressed button once, a voice's loudness, the own one at its slot
	ctnight::Ears ears;
	ears.Buttons(1, 0x1);
	ears.Buttons(1, 0x1);
	ears.Buttons(1, 0x3);
	ears.Buttons(1, 0x0);
	ears.Buttons(1, 0x4);
	std::vector<int16_t> loud(4800, 12000), soft(4800, 300);
	ears.Voice(2, loud.data(), loud.size());
	ears.Self(soft.data(), soft.size());
	std::map<uint8_t, double> levels;
	std::map<uint8_t, uint32_t> presses;
	ears.Take(0, levels, presses);
	Check(presses[1] == 3, "three buttons newly pressed (one held, one released)");
	Check(levels[2] > 1.0 - 1e-9, "a loud voice is at most 1 (RMS times three)");
	Check(levels[0] > 0.02 && levels[0] < 0.04, "the own soft voice: its RMS times three");
	ears.Take(0, levels, presses);
	Check(presses.empty(), "taken: starts over");

	// Emotes by their id: the free pack's in the core's table, every other's once its file told them; by whom
	// (slot + 1); given once
	Check(coplay::SetEmotePackData("night-pack", { "a", "b", "c", "d", "e", "f", "g", "h" }, { "", "", "", "", "", "", "", "cheer" }),
		"a pack that came as data is taken");
	Check(coplay::EmoteName("free", 2) == "fire" && coplay::EmoteName("night-pack", 7) == "h"
		&& coplay::EmoteNightName("night-pack", 7) == "cheer" && coplay::EmoteName("nope", 0).empty()
		&& coplay::EmoteName("free", 8).empty(), "an emote's id from its pack and place");
	ears.Emote(1, coplay::EmoteName("free", 2));
	ears.Emote(2, "");
	const std::vector<coplay::Highlights::Emote> sent = ears.TakeEmotes();
	Check(sent.size() == 1 && sent[0].id == 2 && sent[0].name == "fire", "an emote by its sender's id, none without a name");
	Check(ears.TakeEmotes().empty(), "emotes taken: start over");

	// An evening: two minutes of talk, then everybody laughs; then one of them shouts, later (talk, not
	// silence, before: after a long silence the burst is the calm before the storm instead)
	ct_night *night = ct_night_new();
	const std::vector<ctnight::Who> who = { { 0, "Mika", true }, { 1, "Nova", true }, { 2, "Leo", true } };
	std::vector<int16_t> quiet(24000, 1000), laugh(24000, 9000);
	uint64_t t = 1000;
	uint32_t laugh_id = 0, lead = 0;
	for(int i = 0; i < 240; i++, t += 500)
	{
		// Early on two of them cheer in the same half second: their emotes counted in the evening's numbers
		if(i == 20)
		{
			ears.Emote(1, "fire");
			ears.Emote(2, "clap");
		}
		for(uint8_t s = 1; s <= 2; s++)
			ears.Voice(s, quiet.data(), quiet.size());
		ears.Self(quiet.data(), quiet.size());
		night->Step(who, 0, ears, &lead, t);
	}
	for(int i = 0; i < 6; i++, t += 500)
	{
		for(uint8_t s = 1; s <= 2; s++)
			ears.Voice(s, laugh.data(), laugh.size());
		ears.Self(laugh.data(), laugh.size());
		uint32_t l = 0;
		const uint32_t id = night->Step(who, 0, ears, &l, t);
		// A better half second of the same laugh takes its place (a new id): the last one counts
		if(id)
		{
			laugh_id = id;
			lead = l;
		}
	}
	Check(laugh_id != 0, "everybody laughing is a moment to keep a picture of");
	Check(lead == 1500, "a laugh's picture from a second and a half before");
	for(int i = 0; i < 480; i++, t += 500)
	{
		for(uint8_t s = 1; s <= 2; s++)
			ears.Voice(s, (i >= 400 && i < 404 && s == 1) ? laugh.data() : quiet.data(), quiet.size());
		ears.Self(quiet.data(), quiet.size());
		night->Step(who, 0, ears, nullptr, t);
	}
	char kept[256];
	ct_night_kept(night, kept, sizeof(kept));
	Check(std::string(kept).find(std::to_string(laugh_id)) != std::string::npos, "the laugh is kept");
	const size_t size = ct_night_end(night, nullptr, 0);
	const std::string end = End(night);
	Check(size == end.size() && End(night) == end, "ended once: asked again, the same");
	Check(end.find("\"Everybody laughed\"") != std::string::npos, "the end says it in words");
	Check(end.find("\"Nova lost it\"") != std::string::npos, "a shout of one is named");
	Check(end.find("\"numbers\":{\"lengthMs\":") != std::string::npos && end.find("\"laughs\":1") != std::string::npos,
		"the evening in numbers: one laugh");
	Check(end.find("\"name\":\"Nova\"") != std::string::npos && end.find("\"name\":\"Mika\"") != std::string::npos,
		"each player in the numbers with their name");
	Check(end.find("\"minutes\":6") != std::string::npos, "about six minutes long");
	Check(end.find("\"emotes\":1") != std::string::npos, "the emotes sent are in the numbers");
	ct_night_free(night);

	if(failures)
	{
		fprintf(stderr, "%d failed\n", failures);
		return 1;
	}
	printf("ctnight-test: all passed\n");
	return 0;
}
