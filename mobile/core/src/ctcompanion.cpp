// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion on phones, tablets and TVs (include/ctcompanion.h): the desktop's CompanionHost
// (gui/src/companionhost.cpp) without Qt. All of it happens on one thread: the app's calls and what
// coplay::Companion says from its own threads wait in a queue for it, so nothing is called under a lock.

#include "ctcompanion.h"
#include "ctcompanion_internal.h"
#include "ctjson.h"
#include "ctlive.h"
#include "ctroom.h"

#include <coplay/companion.h>
#include <coplay/invite.h>
#include <coplay/stun.h>
#include <coplay/web.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

using namespace coplay;
using namespace ctjson;

namespace {

using Clock = std::chrono::steady_clock;

/** As the desktop's: pictures wait while this much is on its way, so that a press's answer never waits behind them. */
constexpr size_t kPicturesWaitAt = 96 * 1024;
constexpr size_t kPartsWaitAt = 1024 * 1024;
/** How far a clock may be off before it is told anew. */
constexpr double kClockOffMs = 1500;
/** A code is replaced this long before it ends. */
constexpr auto kLinkRenew = std::chrono::milliseconds(kCompanionCodeMs - 30000);
/** So long the room stays open after a last "no", for it to arrive. */
constexpr auto kLastWord = std::chrono::milliseconds(1500);
/** The next question comes where the one before stood: a second press meant for that one is no answer to this one. */
constexpr auto kNext = std::chrono::milliseconds(700);
/** So long after an answer the next question says that it is about another device. */
constexpr auto kAnother = std::chrono::minutes(2);

/** The clocks in a part: how many of its units pass in a second. */
double ClockSpeed(const std::string &key)
{
	return key == "seconds" ? 1 : key == "leftSeconds" ? -1 : key == "roundLeft" ? -1000 : 0;
}

bool ObjectNew(const Json &sent, const Json &now, int64_t ms)
{
	if(sent.o.size() != now.o.size())
		return true;
	const Json *p = now.Get("paused");
	const bool paused = p && p->b;
	for(const auto &kv : now.o)
	{
		const Json *a = sent.Get(kv.first.c_str());
		if(!a)
			return true;
		const Json &b = kv.second;
		if(*a == b)
			continue;
		const double speed = a->type == Json::Number && b.type == Json::Number ? ClockSpeed(kv.first) : 0;
		if(speed != 0 && !paused)
		{
			const double expected = std::max(0.0, a->n + speed * static_cast<double>(ms) / 1000.0);
			if(std::abs(expected - b.n) <= kClockOffMs * std::abs(speed) / 1000.0)
				continue;
			return true;
		}
		if(a->type != Json::Object || b.type != Json::Object || ObjectNew(*a, b, ms))
			return true;
	}
	return false;
}

/** As the desktop's CompanionPartNew(): whether a part is to be sent again. */
bool PartNew(const Json &sent, const Json &now, int64_t ms)
{
	if(sent == now)
		return false;
	return sent.type != Json::Object || now.type != Json::Object || ObjectNew(sent, now, ms);
}

/** A part as somebody with these rights may see it: whoever may not let people in does not get what lets them in. */
Json For(CompanionRights rights, const std::string &name, const Json &value)
{
	Json v = value;
	if(rights != CompanionRights::Everything && name == "room" && v.type == Json::Object)
	{
		v.o.erase(std::remove_if(v.o.begin(), v.o.end(), [](const auto &kv) { return kv.first == "link" || kv.first == "code"; }), v.o.end());
	}
	return v;
}

CompanionRights Needs(const std::string &what)
{
	static const char *const kStream[] = { "scene", "countdown", "place", "live-start", "live-stop", "chat-big", "chat-hide", "chat-send",
		"chat-test", "alert-skip", "alert-pause", "alert-clear", "alert-test", "overlay", "display", "look", "clip", "say", "round-over",
		"queue-on", "queue-set", "queue-keep", "queue-remove" };
	return std::find(std::begin(kStream), std::end(kStream), what) != std::end(kStream) ? CompanionRights::Stream : CompanionRights::Everything;
}

} // namespace

struct ct_companion
{
	struct Peer
	{
		std::string id;
		CompanionRights rights = CompanionRights::Look;
		std::vector<std::string> see;
		std::map<std::string, Json> sent;
		std::map<std::string, Clock::time_point> sent_at;
		std::map<std::string, Json> lines;
		bool chat_sent = false;
	};
	struct Asking
	{
		uint64_t peer = 0;
		std::string name, kind, number;
		bool another = false; // the question before was about another device, a moment ago
	};
	struct Press
	{
		uint64_t peer = 0;
		Json id;
	};
	struct Picture
	{
		std::string see;
		Json value;
	};

	ct_companion_callbacks cb{};
	WebGatewayFactory web_factory;

	// ---- for every thread
	std::mutex mutex;
	std::condition_variable wake;
	std::deque<std::function<void()>> jobs;
	bool ending = false;
	std::thread thread;

	// ---- the thread's own
	bool on = true, is_pairing = false;
	Secret secret{};
	/** Keeps the room at the meeting point this app's own (MeetConfig::host_key): the devices know the room, too. */
	Secret own{};
	std::vector<CompanionDevice> known;
	MeetConfig meet;
	std::string page, invite_meet, invite_stun;
	std::string link;
	Clock::time_point link_at;
	Clock::time_point end_at {}; // kLastWord runs until then
	std::vector<Asking> waiting;
	Clock::time_point asked_at {}; // the last question ended, by its answer or by itself
	std::map<uint64_t, Peer> peers;
	/** Counts up with every start: words from a companion that was stopped are not for the next one. */
	uint64_t run = 0;
	uint64_t last_press = 0;
	std::map<uint64_t, Press> presses;
	std::string seen_now;
	std::string drawn_of, drawn;
	std::string state_now;
	std::string kept_now;
	Json look;
	std::map<std::string, Picture> pictures;
	std::unique_ptr<Companion> companion;

	void Do(std::function<void()> job)
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(ending)
				return;
			jobs.push_back(std::move(job));
		}
		wake.notify_one();
	}

	void Run()
	{
		std::unique_lock<std::mutex> lock(mutex);
		while(!ending)
		{
			if(jobs.empty())
			{
				const bool ends = end_at != Clock::time_point {};
				if(link.empty() && !ends)
				{
					wake.wait(lock);
					continue;
				}
				const auto until = !ends ? link_at + kLinkRenew : link.empty() ? end_at : std::min(end_at, link_at + kLinkRenew);
				if(wake.wait_until(lock, until) == std::cv_status::timeout)
				{
					lock.unlock();
					if(ends && until == end_at)
						Apply();
					else
						NewLink();
					Tell();
					lock.lock();
				}
				continue;
			}
			auto job = std::move(jobs.front());
			jobs.pop_front();
			lock.unlock();
			job();
			Tell();
			lock.lock();
		}
	}

	const char *Problem() const
	{
		return !web_factory && !WebGuestsSupported() ? "build" : !meet.Enabled() ? "meet" : page.empty() ? "page" : "";
	}

	/** The QR code of the link as SVG, "" while there is none. */
	const std::string &Drawn()
	{
		if(link != drawn_of)
		{
			drawn_of = link;
			std::string svg(link.empty() ? 0 : 128 * 1024, '\0');
			svg.resize(link.empty() ? 0 : ct_qr_svg(link.c_str(), &svg[0], svg.size()));
			drawn = std::move(svg);
		}
		return drawn;
	}

	void Tell()
	{
		std::vector<Json> devices;
		for(const CompanionDevice &d : known)
		{
			const bool in = std::any_of(peers.begin(), peers.end(), [&](const auto &p) { return p.second.id == d.id; });
			devices.push_back(Obj({ { "id", Str(d.id) }, { "name", Str(d.name) }, { "kind", Str(d.kind) },
				{ "rights", Num(static_cast<int>(d.rights)) }, { "here", Bool(in) } }));
		}
		const std::string now = Text(Obj({ { "on", Bool(on) }, { "problem", Str(Problem()) }, { "link", Str(link) }, { "qr", Str(Drawn()) },
			{ "asking", waiting.empty() ? Json() : Obj({ { "peer", Str(std::to_string(waiting.front().peer)) },
				{ "name", Str(waiting.front().name) }, { "kind", Str(waiting.front().kind) },
				{ "number", Str(waiting.front().number) }, { "another", Bool(waiting.front().another) } }) },
			{ "here", Num(static_cast<double>(peers.size())) }, { "devices", Arr(std::move(devices)) } }));
		if(now == state_now)
			return;
		state_now = now;
		if(cb.state)
			cb.state(cb.user, now.c_str());
	}

	void Keep()
	{
		std::vector<Json> devices;
		for(const CompanionDevice &d : known)
		{
			devices.push_back(Obj({ { "id", Str(d.id) }, { "mark", Str(d.mark) }, { "name", Str(d.name) }, { "kind", Str(d.kind) },
				{ "rights", Num(static_cast<int>(d.rights)) } }));
		}
		const std::string now = Text(Obj({ { "room", Str(SecretToString(secret)) }, { "own", Str(SecretToString(own)) }, { "devices", Arr(std::move(devices)) } }));
		if(now == kept_now)
			return;
		kept_now = now;
		if(cb.keep)
			cb.keep(cb.user, now.c_str());
	}

	void ReadKept(const std::string &text)
	{
		Json kept;
		Read(text, kept);
		const std::string room = TextOf(kept, "room");
		if(room.empty() || !SecretFromString(room, secret))
			secret = GenerateSecret();
		const std::string kept_own = TextOf(kept, "own");
		if(kept_own.empty() || !SecretFromString(kept_own, own))
			own = GenerateSecret();
		if(const Json *list = kept.Get("devices"))
		{
			for(const Json &j : list->a)
			{
				CompanionDevice d;
				d.id = TextOf(j, "id");
				d.mark = TextOf(j, "mark");
				d.name = TextOf(j, "name");
				d.kind = TextOf(j, "kind");
				const Json *r = j.Get("rights");
				d.rights = static_cast<CompanionRights>(std::clamp(r ? static_cast<int>(r->n) : 1, 1, 3));
				if(!d.id.empty() && !d.mark.empty())
					known.push_back(d);
			}
		}
	}

	bool Wanted() const
	{
		return !*Problem() && (is_pairing || (on && (!known.empty() || !waiting.empty())));
	}

	/** Somebody was told no, maybe the last one: the room ends in a moment, so that it still arrives. */
	void ApplySoon()
	{
		if(companion && !Wanted())
			end_at = Clock::now() + kLastWord;
		else
			Apply();
	}

	/** Starts it, stops it or starts it anew, as the switch, the devices and the network want it. */
	void Apply()
	{
		end_at = {};
		if(!Wanted())
		{
			Stop();
			return;
		}
		if(!companion)
		{
			const uint64_t mine = ++run;
			CompanionConfig config;
			config.secret = secret;
			config.meet = meet;
			config.meet.host_key = own;
			// It asks as long as the app is open, not only while a game is shared: at half a host's pace
			config.meet.host_poll_ms *= 2;
			config.web.enabled = true;
			config.web.stun_servers = meet.stun_servers;
			config.web_factory = web_factory;
			config.devices = known;
			auto here = [this, mine](std::function<void()> what) {
				Do([this, mine, what = std::move(what)] {
					if(mine == run && companion)
						what();
				});
			};
			CompanionCallbacks callbacks;
			callbacks.on_ask = [this, here](uint64_t peer, const std::string &name, const std::string &kind, const std::string &number) {
				here([this, peer, name, kind, number] {
					waiting.push_back({ peer, name, kind, number, asked_at != Clock::time_point {} && Clock::now() < asked_at + kAnother });
					// The code was used: a fresh one for the next device
					if(is_pairing)
						NewLink();
				});
			};
			callbacks.on_open = [this, here](uint64_t peer, const CompanionDevice &) {
				here([this, peer] {
					// As it is by now: it may have gone, been forgotten or got other rights on the way here
					CompanionDevice d;
					if(!companion->Who(peer, d))
						return;
					Peer p;
					p.id = d.id;
					p.rights = d.rights;
					peers[peer] = std::move(p);
					Send(peer);
				});
			};
			callbacks.on_message = [this, here](uint64_t peer, const std::string &text) { here([this, peer, text] { OnMessage(peer, text); }); };
			callbacks.on_closed = [this, here](uint64_t peer) { here([this, peer] { OnClosed(peer); }); };
			callbacks.on_devices = [this, here] {
				here([this] {
					known = companion->Devices();
					Keep();
				});
			};
			callbacks.on_log = [this](const std::string &text) {
				if(cb.log)
					cb.log(cb.user, text.c_str());
			};
			companion = std::make_unique<Companion>(config, callbacks);
		}
		if(is_pairing && link.empty())
			NewLink();
	}

	void Stop()
	{
		run++;
		companion.reset(); // its threads end here; what they still said is of an older run
		peers.clear();
		waiting.clear();
		presses.clear();
		pictures.clear();
		link.clear();
		TellSeen();
	}

	void NewLink()
	{
		if(!companion || !is_pairing)
			return;
		link = companion->Link(page, companion->NewCode(), invite_meet, invite_stun);
		link_at = Clock::now();
	}

	void Pairing(bool now)
	{
		if(now == is_pairing)
			return;
		is_pairing = now;
		if(now)
			on = true; // whoever shows the code wants it
		else
		{
			if(companion)
				companion->EndCode();
			link.clear();
		}
		Apply(); // who still waits for a word gets one: it stays open until then
	}

	/** A question ended: the next one is about another device. */
	void NextQuestion()
	{
		asked_at = Clock::now();
		if(!waiting.empty())
			waiting.front().another = true;
	}

	void Allow(const std::string &peer, int rights)
	{
		if(waiting.empty() || !companion || std::to_string(waiting.front().peer) != peer
			|| (asked_at != Clock::time_point {} && Clock::now() < asked_at + kNext))
			return;
		const Asking a = waiting.front();
		waiting.erase(waiting.begin());
		NextQuestion();
		if(rights > 0)
			companion->Allow(a.peer, static_cast<CompanionRights>(std::min(rights, 3)));
		else
		{
			companion->Deny(a.peer);
			ApplySoon();
		}
	}

	void SetRights(const std::string &id, int rights)
	{
		const auto r = static_cast<CompanionRights>(std::clamp(rights, 1, 3));
		for(CompanionDevice &d : known)
		{
			if(d.id == id)
				d.rights = r;
		}
		if(companion)
			companion->SetRights(id, r);
		// At once, also for one that is in
		for(auto &p : peers)
		{
			if(p.second.id != id)
				continue;
			p.second.rights = r;
			p.second.sent.clear();
			Send(p.first);
		}
		Keep();
	}

	void Rename(const std::string &id, const std::string &name)
	{
		const size_t from = name.find_first_not_of(" \t\n");
		if(from == std::string::npos)
			return;
		const std::string clean = TruncateUtf8(name.substr(from, name.find_last_not_of(" \t\n") - from + 1), kCompanionMaxName);
		for(CompanionDevice &d : known)
		{
			if(d.id == id)
				d.name = clean;
		}
		if(companion)
			companion->Rename(id, clean);
		Keep();
	}

	void Forget(const std::string &id)
	{
		known.erase(std::remove_if(known.begin(), known.end(), [&](const CompanionDevice &d) { return d.id == id; }), known.end());
		if(companion)
			companion->Forget(id);
		Keep();
		ApplySoon();
	}

	void OnClosed(uint64_t peer)
	{
		const auto asks = std::find_if(waiting.begin(), waiting.end(), [&](const Asking &a) { return a.peer == peer; });
		if(asks != waiting.end())
		{
			const bool first = asks == waiting.begin();
			waiting.erase(asks);
			if(first)
				NextQuestion();
			if(!is_pairing)
				Apply();
			return;
		}
		peers.erase(peer);
		TellSeen();
	}

	void OnMessage(uint64_t peer, const std::string &text)
	{
		const auto it = peers.find(peer);
		Json m;
		if(it == peers.end() || !Read(text, m))
			return;
		const std::string t = TextOf(m, "t");
		if(t == "see")
		{
			it->second.see.clear();
			if(const Json *parts = m.Get("parts"))
			{
				for(const Json &j : parts->a)
				{
					// One word each: they go to the app with spaces in between
					if(it->second.see.size() < 16 && !j.s.empty() && j.s.size() <= 40 && j.s.find(' ') == std::string::npos)
						it->second.see.push_back(j.s);
				}
			}
			TellSeen();
			Send(peer);
			return;
		}
		if(t != "do")
			return;
		const Json *id = m.Get("id");
		const std::string what = TextOf(m, "what");
		const Json *can = look.Get("can");
		if(!can || std::none_of(can->a.begin(), can->a.end(), [&](const Json &j) { return j.s == what; }))
			return Answer(peer, id ? *id : Json(), "That is not possible right now.");
		if(it->second.rights < Needs(what))
			return Answer(peer, id ? *id : Json(), "This device may not do that. The app under Settings, Companion changes it.");
		if(presses.size() > 200)
			presses.erase(presses.begin()); // the app never answered it
		presses[++last_press] = { peer, id ? *id : Json() };
		const Json *with = m.Get("with");
		if(cb.act)
			cb.act(cb.user, last_press, what.c_str(), with && with->type == Json::Object ? Text(*with).c_str() : "{}");
	}

	void Answer(uint64_t peer, const Json &id, const std::string &error)
	{
		if(companion)
			companion->Send(peer, Text(Obj({ { "t", Str("done") }, { "id", id }, { "error", Str(error) } })));
	}

	void Done(uint64_t press, const std::string &error)
	{
		const auto it = presses.find(press);
		if(it == presses.end())
			return;
		const Press p = it->second;
		presses.erase(it);
		if(peers.count(p.peer))
			Answer(p.peer, p.id, error);
	}

	void TellSeen()
	{
		std::vector<std::string> all;
		for(const auto &p : peers)
			all.insert(all.end(), p.second.see.begin(), p.second.see.end());
		std::sort(all.begin(), all.end());
		all.erase(std::unique(all.begin(), all.end()), all.end());
		std::string now;
		for(const std::string &s : all)
			now += (now.empty() ? "" : " ") + s;
		for(auto it = pictures.begin(); it != pictures.end();)
			it = std::binary_search(all.begin(), all.end(), it->second.see) ? std::next(it) : pictures.erase(it);
		if(now == seen_now)
			return;
		seen_now = now;
		if(cb.seen)
			cb.seen(cb.user, now.c_str());
	}

	void Send(uint64_t peer)
	{
		const auto at = peers.find(peer);
		if(at == peers.end() || !companion || look.type != Json::Object || companion->Waiting(peer) > kPartsWaitAt)
			return; // a slow way gets the newest once there is room
		Peer &p = at->second;
		const auto now = Clock::now();
		auto send = [&](const std::string &name, const Json &value) {
			const auto had = p.sent.find(name);
			if(had == p.sent.end() ? value.type == Json::Null && !p.sent_at.count(name)
					: !PartNew(had->second, value, std::chrono::duration_cast<std::chrono::milliseconds>(now - p.sent_at[name]).count()))
				return;
			companion->Send(peer, Text(Obj({ { "t", Str("set") }, { "name", Str(name) }, { "value", value } })));
			p.sent[name] = value;
			p.sent_at[name] = now;
		};
		Json app = look.Get("app") ? *look.Get("app") : Obj({});
		std::vector<Json> can;
		if(const Json *all = look.Get("can"))
		{
			for(const Json &what : all->a)
			{
				if(p.rights >= Needs(what.s))
					can.push_back(what);
			}
		}
		app.o.erase(std::remove_if(app.o.begin(), app.o.end(), [](const auto &kv) { return kv.first == "can" || kv.first == "rights"; }), app.o.end());
		app.o.emplace_back("can", Arr(std::move(can)));
		app.o.emplace_back("rights", Num(static_cast<int>(p.rights)));
		send("app", app);
		if(const Json *parts = look.Get("parts"))
		{
			for(const auto &kv : parts->o)
				send(kv.first, For(p.rights, kv.first, kv.second));
		}
		SendChat(peer, p);
		for(const auto &kv : pictures)
		{
			if(std::find(p.see.begin(), p.see.end(), kv.second.see) == p.see.end())
				continue;
			if(companion->Waiting(peer) > kPicturesWaitAt)
				return;
			send(kv.first, kv.second.value);
		}
	}

	void SendChat(uint64_t peer, Peer &p)
	{
		std::map<std::string, Json> have;
		std::vector<Json> add, drop;
		if(const Json *chat = look.Get("chat"))
		{
			for(const Json &line : chat->a)
			{
				const std::string key = TextOf(line, "key");
				const auto had = p.lines.find(key);
				if(had == p.lines.end() || had->second != line)
					add.push_back(line);
				have[key] = line;
			}
		}
		for(const auto &kv : p.lines)
		{
			if(!have.count(kv.first))
				drop.push_back(Str(kv.first));
		}
		const bool all = !p.chat_sent;
		if(add.empty() && drop.empty() && !all)
			return;
		p.lines = std::move(have);
		p.chat_sent = true;
		companion->Send(peer, Text(Obj({ { "t", Str("chat") }, { "add", Arr(std::move(add)) }, { "drop", Arr(std::move(drop)) }, { "all", Bool(all) } })));
	}

	void SendAll()
	{
		for(const auto &p : peers)
			Send(p.first);
	}
};

namespace ctcompanion {

ct_companion *New(const char *kept, bool on, const ct_companion_callbacks *callbacks, WebGatewayFactory factory)
{
	auto *c = new ct_companion;
	if(callbacks)
		c->cb = *callbacks;
	c->web_factory = std::move(factory);
	c->on = on;
	c->ReadKept(kept ? kept : "");
	c->kept_now = kept ? kept : "";
	c->thread = std::thread([c] {
		c->Keep(); // a room of its own at the first start
		c->Tell();
		c->Run();
	});
	return c;
}

} // namespace ctcompanion

extern "C" {

ct_companion *ct_companion_new(const char *kept, int on, const ct_companion_callbacks *callbacks)
{
	return ctcompanion::New(kept, on != 0, callbacks, nullptr);
}

void ct_companion_free(ct_companion *c)
{
	if(!c)
		return;
	{
		std::lock_guard<std::mutex> lock(c->mutex);
		c->ending = true;
		c->jobs.clear();
	}
	c->wake.notify_all();
	c->thread.join();
	c->run++;
	c->companion.reset();
	delete c;
}

void ct_companion_network(ct_companion *c, int use_meet, const char *stun, const char *meet, const char *page)
{
	if(!c)
		return;
	const std::string stun_text = stun ? stun : "", meet_text = meet ? meet : "", page_text = page ? page : "";
	c->Do([c, use_meet, stun_text, meet_text, page_text] {
		char url[512];
		MeetConfig m;
		std::string invite_meet, web_page;
		if(use_meet && c->cb.http_post)
		{
			m.url = MeetUrlFromInvite("");
			if(!meet_text.empty() && ct_server_url(CT_SERVER_MEET, meet_text.c_str(), url, sizeof(url)) && url[0])
				m.url = url;
			const ct_companion_callbacks cb = c->cb;
			m.post = [cb](const HttpRequest &request, HttpResponse &response, std::string *err) {
				const int got = cb.http_post(cb.user, &response, request.url.c_str(), request.body.c_str(), request.timeout_ms);
				if(!got && err)
					*err = "The meeting point did not answer.";
				return got != 0;
			};
			invite_meet = MeetUrlToInvite(m.url);
			StunServer server;
			if(stun_text.empty())
				m.stun_servers = DefaultStunServers();
			else if(stun_text != "off" && ParseStunServer(stun_text, server) && !server.host.empty())
				m.stun_servers = { server };
		}
		if(ct_server_url(CT_SERVER_PAGE, page_text.c_str(), url, sizeof(url)))
			web_page = url;
		const std::string invite_stun = WebStunForLink(stun_text);
		const bool same = m.url == c->meet.url && web_page == c->page && invite_stun == c->invite_stun;
		c->meet = m;
		c->page = web_page;
		c->invite_meet = invite_meet;
		c->invite_stun = invite_stun;
		if(!same)
			c->Stop();
		c->Apply();
	});
}

void ct_companion_set_on(ct_companion *c, int on)
{
	if(c)
		c->Do([c, on] { c->on = on != 0; c->Apply(); });
}

void ct_companion_pairing(ct_companion *c, int on)
{
	if(c)
		c->Do([c, on] { c->Pairing(on != 0); });
}

void ct_companion_allow(ct_companion *c, const char *peer, int rights)
{
	if(c && peer)
		c->Do([c, peer = std::string(peer), rights] { c->Allow(peer, rights); });
}

void ct_companion_set_rights(ct_companion *c, const char *id, int rights)
{
	if(c && id)
		c->Do([c, id = std::string(id), rights] { c->SetRights(id, rights); });
}

void ct_companion_rename(ct_companion *c, const char *id, const char *name)
{
	if(c && id && name)
		c->Do([c, id = std::string(id), name = std::string(name)] { c->Rename(id, name); });
}

void ct_companion_forget(ct_companion *c, const char *id)
{
	if(c && id)
		c->Do([c, id = std::string(id)] { c->Forget(id); });
}

void ct_companion_page(ct_companion *c, const char *json)
{
	Json m;
	if(!c || !json || !Read(json, m) || m.type != Json::Object)
		return;
	const std::string what = TextOf(m, "do"), id = TextOf(m, "id");
	const Json *on = m.Get("on"), *rights = m.Get("rights");
	const bool is_on = on && on->type == Json::Bool && on->b;
	const int may = rights && rights->type == Json::Number ? static_cast<int>(rights->n) : 0;
	if(what == "on")
		ct_companion_set_on(c, is_on);
	else if(what == "pairing")
		ct_companion_pairing(c, is_on);
	else if(what == "allow")
		ct_companion_allow(c, TextOf(m, "peer").c_str(), may);
	else if(what == "rights")
		ct_companion_set_rights(c, id.c_str(), may);
	else if(what == "rename")
		ct_companion_rename(c, id.c_str(), TextOf(m, "name").c_str());
	else if(what == "forget")
		ct_companion_forget(c, id.c_str());
}

void ct_companion_look(ct_companion *c, const char *json)
{
	if(!c || !json)
		return;
	c->Do([c, text = std::string(json)] {
		Json now;
		if(!Read(text, now) || now.type != Json::Object)
			return;
		ctcompanion::FromState(now);
		c->look = std::move(now);
		c->SendAll();
	});
}

void ct_companion_picture(ct_companion *c, const char *see, const char *name, const char *data_url)
{
	if(!c || !see || !name)
		return;
	c->Do([c, see = std::string(see), name = std::string(name), url = std::string(data_url ? data_url : "")] {
		c->pictures[name] = { see, url.empty() ? Json() : Str(url) };
		c->SendAll();
	});
}

void ct_companion_done(ct_companion *c, uint64_t press, const char *error)
{
	if(c)
		c->Do([c, press, error = std::string(error ? error : "")] { c->Done(press, error); });
}

int ct_companion_needs(const char *what)
{
	return static_cast<int>(Needs(what ? what : ""));
}

} // extern "C"
