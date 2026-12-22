// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's parts about the room and the viewer queue (docs/companion.md), made of the state the
// core gives the app (cthost.cpp SendState, ctmobile.cpp StateJson), so that both phone apps say them in
// the desktop's words (gui/src/appcompanion.cpp RoomPart, QueuePart, Can).

#include "ctcompanion_internal.h"

#include <coplay/protocol.h>

#include <algorithm>
#include <cstdlib>

using namespace ctjson;

namespace {

/** coplay::kMedia* */
constexpr int kVoice = coplay::kMediaVoice, kMuted = coplay::kMediaMuted, kCamera = coplay::kMediaCamera;

double NumOf(const Json &j, const char *key, double unset = 0)
{
	const Json *v = j.Get(key);
	return v && v->type == Json::Number ? v->n : unset;
}

bool BoolOf(const Json &j, const char *key)
{
	const Json *v = j.Get(key);
	return v && v->type == Json::Bool && v->b;
}

Json Copy(const Json &from, std::initializer_list<const char *> keys)
{
	Json out = Obj({});
	for(const char *key : keys)
	{
		if(const Json *v = from.Get(key))
			out.o.emplace_back(key, *v);
	}
	return out;
}

const char *Word(const std::string &raw, std::initializer_list<std::pair<const char *, const char *>> words)
{
	for(const auto &w : words)
	{
		if(raw == w.first)
			return w.second;
	}
	return words.begin()->second;
}

Json Slot(double n) { return n < 0 ? Json() : Num(n); }

Json Room(const Json &look, const Json &state, bool host)
{
	const double age = NumOf(look, "age");
	Json r = Obj({ { "mode", Str(Word(TextOf(state, "mode"), { { "together", "together" }, { "turns", "one-at-a-time" }, { "host", "only-me" }, { "each", "each-their-own" } })) },
		{ "me", Num(NumOf(state, "you")) } });
	if(host)
	{
		const int policy = static_cast<int>(NumOf(state, "policy"));
		r.o.emplace_back("joinPolicy", Str(policy == 0 ? "open" : policy == 1 ? "watch-first" : "ask"));
		r.o.emplace_back("locked", Bool(BoolOf(state, "locked")));
		r.o.emplace_back("maxGuests", Num(NumOf(state, "maxGuests")));
		r.o.emplace_back("code", Str(TextOf(state, "code")));
		r.o.emplace_back("link", Str(TextOf(look, "link")));
		r.o.emplace_back("eachTheirOwn", Bool(BoolOf(look, "eachTheirOwn")));
	}
	const Json none = Obj({});
	const Json &c = state.Get("control") ? *state.Get("control") : none;
	const double turn = NumOf(c, "turnMs");
	const bool paused = BoolOf(c, "paused");
	const double left = std::max(0.0, NumOf(c, "leftMs") - (paused ? 0 : age));
	r.o.emplace_back("control", Obj({ { "policy", Str(Word(TextOf(c, "policy"), { { "pickup", "pick-up" }, { "host", "host-decides" }, { "turns", "turns" } })) },
		{ "holder", Slot(NumOf(c, "holder", -1)) }, { "next", Slot(NumOf(c, "next", -1)) }, { "turnSeconds", Num(static_cast<long long>(turn / 1000)) },
		{ "leftSeconds", turn > 0 ? Num(static_cast<long long>((left + 999) / 1000)) : Json() }, { "paused", Bool(paused) } }));

	std::vector<double> muted;
	if(const Json *list = look.Get("mutedHere"))
	{
		for(const Json &m : list->a)
			muted.push_back(m.n);
	}
	std::vector<Json> players;
	if(const Json *list = state.Get("players"))
	{
		for(const Json &p : list->a)
		{
			const double slot = NumOf(p, "slot");
			const int media = static_cast<int>(NumOf(p, "media"));
			std::string name = TextOf(p, "name");
			if(name.find_first_not_of(' ') == std::string::npos)
				name = slot == NumOf(state, "you") ? "You" : "Player " + std::to_string(static_cast<int>(slot) + 1);
			Json o = Obj({ { "slot", Num(slot) }, { "name", Str(name) }, { "host", Bool(BoolOf(p, "host")) },
				{ "canPlay", Bool(BoolOf(p, "canControl")) }, { "inControl", Bool(BoolOf(p, "inControl")) }, { "web", Bool(BoolOf(p, "web")) },
				{ "voice", Bool((media & kVoice) && !(media & kMuted)) }, { "camera", Bool((media & kCamera) != 0) }, { "silenced", Bool(BoolOf(p, "silenced")) },
				{ "camBlocked", Bool(BoolOf(p, "camBlocked")) }, { "mutedHere", Bool(std::find(muted.begin(), muted.end(), slot) != muted.end()) } });
			// In steps: it moves with every packet, and nobody reads it that closely
			const int rtt = static_cast<int>(NumOf(p, "rtt"));
			if(rtt > 0)
				o.o.emplace_back("rttMs", Num(std::max(5, (rtt + 5) / 10 * 10)));
			players.push_back(std::move(o));
		}
	}
	r.o.emplace_back("players", Arr(std::move(players)));
	std::vector<Json> waiting;
	if(const Json *list = state.Get("pending"))
	{
		for(const Json &p : list->a)
			waiting.push_back(Copy(p, { "id", "name", "web" }));
	}
	r.o.emplace_back("waiting", Arr(std::move(waiting)));
	return r;
}

/** A guest has it only where the host gave it to them ("remote"). */
Json Queue(const Json &look, const Json &state, bool host)
{
	const Json *q = state.Get("queue");
	if(!q || (!host && !BoolOf(*q, "remote")))
		return Json();
	Json o = Copy(*q, { "on", "why", "error", "link", "seats", "seatsMost", "turnMinutes", "subscribersFirst", "skipAbsent", "twitchOnly", "open", "round" });
	o.o.emplace_back("allowed", Bool(!host || BoolOf(*q, "allowed")));
	const double left = NumOf(*q, "roundLeft");
	o.o.emplace_back("roundLeft", Num(left > 0 ? std::max(1.0, left - NumOf(look, "age")) : 0));
	for(const char *list : { "playing", "line" })
	{
		std::vector<Json> out;
		if(const Json *all = q->Get(list))
		{
			for(const Json &e : all->a)
				out.push_back(Copy(e, { "id", "name", "place", "sub", "ready", "away", "from" }));
		}
		o.o.emplace_back(list, Arr(std::move(out)));
	}
	return o;
}

void Put(Json &o, const char *key, Json value)
{
	if(Json *had = o.Get(key))
		*had = std::move(value);
	else
		o.o.emplace_back(key, std::move(value));
}

} // namespace

namespace ctcompanion {

void FromState(Json &look)
{
	const Json *host = look.Get("host"), *guest = look.Get("guest");
	const Json *state = host && host->type == Json::Object ? host : guest && guest->type == Json::Object ? guest : nullptr;
	Json *parts = look.Get("parts");
	if(!parts || parts->type != Json::Object)
	{
		Put(look, "parts", Obj({}));
		return FromState(look);
	}
	if(!state)
	{
		for(const char *part : { "room", "queue" })
		{
			if(!parts->Get(part))
				Put(*parts, part, Json());
		}
		return;
	}
	const bool hosting = state == host;
	const Json room = Room(look, *state, hosting), queue = Queue(look, *state, hosting);
	std::vector<const char *> can { "say", "mic", "hear", "emote" };
	if(queue.type == Json::Object && BoolOf(queue, "allowed"))
		can.insert(can.end(), { "round-over", "queue-on", "queue-set", "queue-keep", "queue-remove" });
	if(hosting)
		can.insert(can.end(), { "lock", "join-policy", "mode", "control", "give", "next-turn", "pause-turns", "extend-turn", "can-play", "kick", "admit", "silence", "cam-block" });
	else if(const Json *c = state->Get("control"))
	{
		// Whoever has the controller may hand it on, where the host lets them
		if(BoolOf(*c, "mayPass") && NumOf(*c, "holder", -1) == NumOf(*state, "you", -2))
			can.insert(can.end(), { "give", "next-turn" });
	}
	Json list = look.Get("can") ? *look.Get("can") : Arr();
	for(const char *what : can)
		list.a.push_back(Str(what));
	Put(*parts, "room", room);
	Put(*parts, "queue", queue);
	Put(look, "can", list);
}

} // namespace ctcompanion
