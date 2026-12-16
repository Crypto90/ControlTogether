// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your game night (ct_night_*, ctmobile.h; ctnight_internal.h): the evening's moments by coplay's
// rule, kept across the sessions of one evening (Join again goes on with the same night).

#include "ctnight_internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

using coplay::Highlights;

namespace {

uint64_t NowMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string Quote(const std::string &s)
{
	std::string o = "\"";
	for(unsigned char c : s)
	{
		if(c == '"' || c == '\\')
		{
			o += '\\';
			o += static_cast<char>(c);
		}
		else if(c < 0x20)
		{
			char b[8];
			snprintf(b, sizeof(b), "\\u%04x", c);
			o += b;
		}
		else
			o += static_cast<char>(c);
	}
	return o + "\"";
}

size_t Out(const std::string &json, char *out, size_t size)
{
	if(out && size)
	{
		const size_t n = std::min(json.size(), size - 1);
		memcpy(out, json.data(), n);
		out[n] = 0;
	}
	return json.size();
}

double Level(double sum, uint64_t count)
{
	if(!count)
		return 0;
	// Samples of -32768..32767 as -1..1
	return std::min(1.0, std::sqrt(sum / static_cast<double>(count)) / 32768.0 * 3.0);
}

} // namespace

namespace ctnight {

void Ears::Voice(uint8_t slot, const int16_t *pcm, size_t n)
{
	if(!pcm || !n)
		return;
	double sum = 0;
	for(size_t i = 0; i < n; i++)
		sum += static_cast<double>(pcm[i]) * static_cast<double>(pcm[i]);
	std::lock_guard<std::mutex> lock(mutex);
	auto &v = voices[slot];
	v.first += sum;
	v.second += n;
}

void Ears::Self(const int16_t *pcm, size_t n)
{
	if(!pcm || !n)
		return;
	double sum = 0;
	for(size_t i = 0; i < n; i++)
		sum += static_cast<double>(pcm[i]) * static_cast<double>(pcm[i]);
	std::lock_guard<std::mutex> lock(mutex);
	self_sum += sum;
	self_count += n;
}

void Ears::Buttons(uint8_t slot, uint32_t buttons)
{
	std::lock_guard<std::mutex> lock(mutex);
	uint32_t down = buttons & ~held[slot];
	uint32_t n = 0;
	for(; down; down &= down - 1)
		n++;
	if(n)
		pressed[slot] += n;
	held[slot] = buttons;
}

void Ears::Take(uint8_t self_slot, std::map<uint8_t, double> &levels, std::map<uint8_t, uint32_t> &presses)
{
	std::lock_guard<std::mutex> lock(mutex);
	for(auto &v : voices)
	{
		if(v.second.second)
			levels[v.first] = Level(v.second.first, v.second.second);
		v.second = { 0, 0 };
	}
	if(self_count)
		levels[self_slot] = Level(self_sum, self_count);
	self_sum = 0;
	self_count = 0;
	presses = pressed;
	pressed.clear();
}

void Ears::Emote(uint8_t slot, const std::string &name)
{
	if(name.empty())
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(emotes.size() >= 64)
		return;
	Highlights::Emote e;
	e.id = static_cast<uint32_t>(slot) + 1;
	e.name = name;
	emotes.push_back(e);
}

std::vector<Highlights::Emote> Ears::TakeEmotes()
{
	std::lock_guard<std::mutex> lock(mutex);
	std::vector<Highlights::Emote> out;
	out.swap(emotes);
	return out;
}

std::string Words(Highlights::Kind kind, const std::string &name)
{
	const std::string who = name.empty() ? "Somebody" : name;
	switch(kind)
	{
		case Highlights::Kind::Laugh: return "Everybody laughed";
		case Highlights::Kind::Loud: return "It got loud";
		case Highlights::Kind::LostIt: return who + " lost it";
		case Highlights::Kind::Calm: return "The calm before the storm";
		case Highlights::Kind::Rush: return "The wildest minute";
		case Highlights::Kind::AllHands: return "All hands on deck";
		case Highlights::Kind::BigMoment: return who + "'s big moment";
		case Highlights::Kind::GG: return "GG all round";
		case Highlights::Kind::Cheer: return "Everybody cheered";
		case Highlights::Kind::Surprise: return "Nobody saw that coming";
		case Highlights::Kind::Crew: return "The whole crew";
		case Highlights::Kind::Joined: return who + " joined the party";
		case Highlights::Kind::Last: return "The last round";
	}
	return "It got loud";
}

} // namespace ctnight

uint32_t ct_night::Step(const std::vector<ctnight::Who> &who, uint8_t self_slot, ctnight::Ears &ears, uint32_t *lead_ms, uint64_t now_ms)
{
	std::map<uint8_t, double> levels;
	std::map<uint8_t, uint32_t> presses;
	ears.Take(self_slot, levels, presses);
	const std::vector<Highlights::Emote> emotes = ears.TakeEmotes();
	std::lock_guard<std::mutex> lock(mutex);
	const uint64_t now = now_ms ? now_ms : NowMs();
	if(!started)
	{
		started = true;
		start_ms = now;
	}
	last_ms = now;
	std::vector<Highlights::Player> players;
	for(const ctnight::Who &w : who)
	{
		Highlights::Player p;
		p.id = static_cast<uint32_t>(w.slot) + 1;
		auto l = levels.find(w.slot);
		p.voice = l != levels.end() ? l->second : 0;
		auto n = presses.find(w.slot);
		p.presses = n != presses.end() ? n->second : 0;
		p.controller = w.controller;
		players.push_back(p);
		if(!w.name.empty())
			names[p.id] = w.name;
	}
	const uint32_t id = highlights.Step(now - start_ms, players, emotes);
	if(lead_ms)
	{
		*lead_ms = 0;
		for(const auto &m : highlights.Kept())
			if(m.id == id)
				*lead_ms = Highlights::LeadMs(m.kind);
	}
	return id;
}

ct_night *ct_night_new(void)
{
	return new ct_night();
}

size_t ct_night_kept(ct_night *n, char *out, size_t size)
{
	std::string j = "[";
	if(n)
	{
		std::lock_guard<std::mutex> lock(n->mutex);
		for(size_t i = 0; i < n->highlights.Kept().size(); i++)
			j += (i ? "," : "") + std::to_string(n->highlights.Kept()[i].id);
	}
	return Out(j + "]", out, size);
}

size_t ct_night_end(ct_night *n, char *out, size_t size)
{
	if(!n)
		return Out("{\"minutes\":0,\"last\":0,\"moments\":[]}", out, size);
	std::lock_guard<std::mutex> lock(n->mutex);
	if(!n->ended.empty())
		return Out(n->ended, out, size);
	const uint64_t at = n->started ? n->last_ms - n->start_ms + Highlights::kStepMs : 0;
	const uint32_t last = n->started ? n->highlights.End(at) : 0;
	std::string j = "{\"minutes\":" + std::to_string(at / 60000) + ",\"last\":" + std::to_string(last) + ",\"moments\":[";
	// The best three first, then every other moment kept ("More moments")
	const auto all = n->highlights.Best(Highlights::kKept);
	for(size_t i = 0; i < all.size(); i++)
	{
		const auto &m = all[i];
		auto name = n->names.find(m.who);
		j += std::string(i ? "," : "") + "{\"id\":" + std::to_string(m.id) + ",\"kind\":\"" + Highlights::KindName(m.kind)
			+ "\",\"minute\":" + std::to_string(static_cast<unsigned>((m.at_ms + 30000) / 60000)) + ",\"who\":" + std::to_string(m.who)
			+ ",\"words\":" + Quote(ctnight::Words(m.kind, name != n->names.end() ? name->second : std::string())) + "}";
	}
	// The evening in numbers (the card "In numbers"), each player with the name they had, as the page's
	// highlights.js numbers() names them
	const Highlights::Numbers num = n->highlights.GetNumbers();
	j += "],\"numbers\":{\"lengthMs\":" + std::to_string(num.length_ms) + ",\"curve\":[";
	for(size_t i = 0; i < num.curve.size(); i++)
		j += (i ? "," : "") + std::to_string(num.curve[i]);
	j += "],\"laughs\":" + std::to_string(num.laughs) + ",\"longestQuietMs\":" + std::to_string(num.longest_quiet_ms) + ",\"players\":[";
	for(size_t i = 0; i < num.players.size(); i++)
	{
		const auto &t = num.players[i];
		auto name = n->names.find(t.id);
		char loud[32];
		snprintf(loud, sizeof(loud), "%.4f", t.loudest);
		j += std::string(i ? "," : "") + "{\"id\":" + std::to_string(t.id) + ",\"name\":"
			+ Quote(name != n->names.end() ? name->second : std::string()) + ",\"talkMs\":" + std::to_string(t.talk_ms)
			+ ",\"presses\":" + std::to_string(t.presses) + ",\"emotes\":" + std::to_string(t.emotes) + ",\"loudest\":" + loud + "}";
	}
	n->ended = j + "]}}";
	return Out(n->ended, out, size);
}

void ct_night_free(ct_night *n)
{
	delete n;
}
