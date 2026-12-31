// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion on phones, tablets and TVs (include/ctcompanion.h) with a stand-in WebRTC side: this
// test is the page and the app. The same as test/companionhost.cpp, the desktop's: who gets in and is
// known again, what they are told when, and what a press may do.

#include "ctcompanion.h"
#include "ctcompanion_internal.h"
#include "ctjson.h"

#include <coplay/companion.h>

#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using ctjson::Json;

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if(!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

static void Wait(int ms = 60) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static Json Read(const std::string &text)
{
	Json j;
	if(!ctjson::Parser(text.data(), text.size()).Document(j))
		return Json();
	return j;
}

static std::string Text(const Json *j)
{
	std::string out;
	if(j)
		ctjson::Write(out, *j);
	return out;
}

/** What a gateway was told to send, by device. */
struct Air
{
	std::mutex mutex;
	coplay::WebGateway::Callbacks callbacks;
	std::map<uint64_t, std::string> open;
	std::map<uint64_t, std::vector<std::string>> got;
	size_t waiting = 0;
	int started = 0;
};

class Gateway : public coplay::WebGateway
{
	public:
		explicit Gateway(std::shared_ptr<Air> air) : air(std::move(air)) {}
		void Stop() override {}
		std::array<uint8_t, coplay::kWebFingerprintSize> PeerFingerprint(uint64_t) override { return {}; }
		bool Offer(const coplay::WebOffer &) override { return true; }
		coplay::WebAnswers Answers() override { return {}; }
		bool Send(uint64_t peer, const uint8_t *data, size_t size) override
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			std::string &text = air->open[peer];
			if(data[0] & 1)
				text.clear();
			text.append(reinterpret_cast<const char *>(data + 1), size - 1);
			if(data[0] & 2)
				air->got[peer].push_back(text);
			return true;
		}
		size_t Buffered(uint64_t) override
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			return air->waiting;
		}
		void Close(uint64_t) override {}
		std::string PeerAddress(uint64_t) override { return {}; }

	private:
		std::shared_ptr<Air> air;
};

/** The app: what it keeps, what it was told, what it was asked to do. */
struct App
{
	std::shared_ptr<Air> air = std::make_shared<Air>();
	std::mutex mutex;
	std::string kept, seen;
	Json state;
	std::vector<std::string> acted;
	bool answers = true;
	ct_companion *c = nullptr;

	void Start(bool on = true)
	{
		ct_companion_free(c);
		ct_companion_callbacks cb = {};
		cb.user = this;
		cb.http_post = [](void *, void *, const char *, const char *, uint32_t) { return 0; };
		cb.state = [](void *user, const char *json) {
			auto *a = static_cast<App *>(user);
			std::lock_guard<std::mutex> lock(a->mutex);
			a->state = Read(json);
		};
		cb.keep = [](void *user, const char *text) {
			auto *a = static_cast<App *>(user);
			std::lock_guard<std::mutex> lock(a->mutex);
			a->kept = text;
		};
		cb.seen = [](void *user, const char *what) {
			auto *a = static_cast<App *>(user);
			std::lock_guard<std::mutex> lock(a->mutex);
			a->seen = what;
		};
		cb.act = [](void *user, uint64_t press, const char *what, const char *with) {
			auto *a = static_cast<App *>(user);
			{
				std::lock_guard<std::mutex> lock(a->mutex);
				a->acted.push_back(std::string(what) + " " + with);
			}
			if(a->answers)
				ct_companion_done(a->c, press, std::string(what) == "kick" ? "nobody there" : "");
		};
		std::shared_ptr<Air> way = air;
		c = ctcompanion::New(kept.c_str(), on, &cb, [way](const coplay::WebConfig &, const coplay::WebGateway::Callbacks &callbacks) {
			std::lock_guard<std::mutex> lock(way->mutex);
			way->started++;
			way->callbacks = callbacks;
			return std::unique_ptr<coplay::WebGateway>(new Gateway(way));
		});
		ct_companion_network(c, 1, "off", "", "https://play.test/");
		Wait();
	}
	~App() { ct_companion_free(c); }

	Json State()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state;
	}
	std::string Of(const char *key) { const Json s = State(); return Text(s.Get(key)); }
	Json Device(size_t i) { const Json s = State(); const Json *d = s.Get("devices"); return d && i < d->a.size() ? d->a[i] : Json(); }
	std::string Id(size_t i) { const Json d = Device(i); return d.Get("id") ? d.Get("id")->s : ""; }
	std::string Code()
	{
		const Json s = State();
		const std::string link = s.Get("link") ? s.Get("link")->s : "";
		const size_t at = link.find("?p=");
		const std::string code = at == std::string::npos ? "" : link.substr(at + 3);
		return code.substr(0, code.find('&'));
	}
	coplay::WebGateway::Callbacks Way()
	{
		std::lock_guard<std::mutex> lock(air->mutex);
		return air->callbacks;
	}
	int Started()
	{
		std::lock_guard<std::mutex> lock(air->mutex);
		return air->started;
	}
	std::string Seen()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return seen;
	}
	void Say(uint64_t peer, const std::string &text)
	{
		const std::string piece = "\x03" + text;
		Way().on_message(peer, reinterpret_cast<const uint8_t *>(piece.data()), piece.size());
	}
	std::string shown; // the number on the last page that said Hello()
	/** The way in, with the first known device's id for a token; the app shows that it is the one before it gets the secret. */
	void Hello(uint64_t peer, const std::string &how, const std::string &with, const std::string &name = "Tablet")
	{
		const bool token = how == "token";
		Way().on_open(peer);
		Say(peer, "hello\n1\n" + how + "\n" + (token ? Id(0) : "") + "\n0123456789abcdef\n" + name + "\ntablet");
		const std::vector<std::string> got = Got(peer);
		if(got == std::vector<std::string> { "app\n" + coplay::CompanionProof(token ? coplay::CompanionTokenMark(with) : with, "0123456789abcdef", {}, {}) })
		{
			shown = coplay::CompanionNumber(got[0].substr(4));
			Say(peer, "secret\n" + with);
		}
		else
		{
			std::lock_guard<std::mutex> lock(air->mutex);
			for(const std::string &text : got)
			{
				if(text.rfind("app\n", 0) != 0) // it knows another secret: a page says no more then
					air->got[peer].push_back(text);
			}
		}
		Wait();
	}
	std::string Asks()
	{
		const Json s = State();
		const Json *a = s.Get("asking"), *peer = a ? a->Get("peer") : nullptr;
		return peer ? peer->s : "";
	}
	/** The answer to the question there is: once it is not taken for a second press on the one before. */
	void Answer(int rights, bool page = false)
	{
		const std::string peer = Asks();
		CHECK(!peer.empty());
		for(int i = 0; i < 100 && Asks() == peer; i++)
		{
			if(page)
				ct_companion_page(c, (R"({"do":"allow","peer":")" + peer + R"(","rights":)" + std::to_string(rights) + "}").c_str());
			else
				ct_companion_allow(c, peer.c_str(), rights);
			Wait();
		}
	}
	std::vector<std::string> Got(uint64_t peer)
	{
		std::lock_guard<std::mutex> lock(air->mutex);
		return std::exchange(air->got[peer], {});
	}
	/** The state's messages since the last call by their part's name, the others in `others`. */
	std::map<std::string, Json> Parts(uint64_t peer, std::vector<Json> *others = nullptr)
	{
		std::map<std::string, Json> out;
		for(const std::string &text : Got(peer))
		{
			const Json m = Read(text);
			const Json *t = m.Get("t"), *value = m.Get("value");
			if(t && t->s == "set")
				out[m.Get("name")->s] = value ? *value : Json();
			else if(others && t)
				others->push_back(m);
		}
		return out;
	}
	/** In, with these rights; its token. */
	std::string Pair(uint64_t peer, int rights)
	{
		ct_companion_pairing(c, 1);
		Wait();
		Hello(peer, "code", Code());
		Answer(rights);
		const std::vector<std::string> got = Got(peer);
		CHECK(got.size() >= 2 && got[0] == "wait" && got[1].rfind("ok\n", 0) == 0);
		ct_companion_pairing(c, 0);
		Wait();
		if(got.size() < 2)
			return "";
		const size_t a = got[1].find('\n', 3), b = got[1].find('\n', a + 1);
		return got[1].substr(a + 1, b - a - 1);
	}
};

static void Pairs()
{
	App a;
	a.Start();
	// Nobody is asked for while no device is known; the room's key is there to keep
	CHECK(a.Started() == 0 && a.Of("problem") == "\"\"" && a.Of("link") == "\"\"" && a.Of("devices") == "[]" && !a.kept.empty());
	const std::string room = Text(Read(a.kept).Get("room"));
	ct_companion_pairing(a.c, 1);
	Wait();
	CHECK(a.Started() == 1 && a.Of("link").rfind("\"https://play.test/companion/#", 0) == 0 && a.Of("link").find("&stun=off") != std::string::npos);
	CHECK(a.Of("qr").rfind("\"<svg ", 0) == 0 && a.Of("qr").find("</svg>\"") != std::string::npos);
	const std::string first = a.Code();
	a.Hello(1, "code", first, "Mika's tablet");
	CHECK(a.shown.size() == 2 && a.Of("asking") == R"({"peer":"1","name":"Mika's tablet","kind":"tablet","number":")" + a.shown + R"(","another":false})");
	// The picture on the screen has a fresh code at once: the first one is used up
	CHECK(!a.Code().empty() && a.Code() != first);
	a.Answer(0);
	CHECK(a.Of("asking") == "null" && a.Got(1) == (std::vector<std::string> { "wait", "no\ndenied" }));
	a.Hello(2, "code", first);
	CHECK(a.Got(2).empty() && a.Of("asking") == "null"); // the app has another code by now: it cannot show that it knows this one

	const std::string token = a.Pair(3, CT_COMPANION_STREAM);
	CHECK(a.Of("here") == "1" && Text(a.Device(0).Get("rights")) == "2" && Text(a.Device(0).Get("here")) == "true");
	// What is kept lets nobody in
	CHECK(a.kept.find("\"mark\"") != std::string::npos && !token.empty() && a.kept.find(token) == std::string::npos);
	CHECK(Text(Read(a.kept).Get("room")) == room);

	// The app starts again: the device comes by itself, and what it is called and may do stayed
	ct_companion_rename(a.c, a.Id(0).c_str(), "  Beside the couch \n");
	Wait();
	const int before = a.Started();
	a.Start();
	CHECK(a.Started() == before + 1);
	a.Hello(4, "token", token);
	CHECK(a.Of("here") == "1" && Text(a.Device(0).Get("name")) == "\"Beside the couch\"");
	a.Hello(5, "token", "wrong");
	CHECK(a.Of("here") == "1");

	// Switched off nobody is in and nobody is asked for; on again they are
	ct_companion_set_on(a.c, 0);
	Wait();
	CHECK(a.Of("here") == "0" && a.Of("on") == "false");
	const int off = a.Started();
	a.Start(false);
	CHECK(a.Started() == off);
	ct_companion_set_on(a.c, 1);
	Wait();
	CHECK(a.Started() == off + 1);
	a.Hello(6, "token", token);
	CHECK(a.Of("here") == "1");
	ct_companion_forget(a.c, a.Id(0).c_str());
	Wait();
	CHECK(a.Of("here") == "0" && a.Of("devices") == "[]");

	// The settings page's words do the same
	auto page = [&a](const std::string &json) { ct_companion_page(a.c, json.c_str()); Wait(); };
	page(R"({"do":"on","on":false})");
	CHECK(a.Of("on") == "false");
	page(R"({"do":"pairing","on":true})");
	CHECK(a.Of("on") == "true" && a.Of("link") != "\"\"");
	a.Hello(7, "code", a.Code());
	a.Answer(1, true);
	CHECK(a.Of("here") == "1" && Text(a.Device(0).Get("rights")) == "1");
	page(R"({"do":"rights","id":")" + a.Id(0) + R"(","rights":3})");
	page(R"({"do":"rename","id":")" + a.Id(0) + R"(","name":"Couch"})");
	CHECK(Text(a.Device(0).Get("rights")) == "3" && Text(a.Device(0).Get("name")) == "\"Couch\"");
	page("nonsense");
	page(R"({"do":"forget","id":")" + a.Id(0) + R"("})");
	page(R"({"do":"pairing","on":false})");
	CHECK(a.Of("devices") == "[]" && a.Of("link") == "\"\"" && a.Of("qr") == "\"\"");

	// The code left the screen while somebody waits for a word: they still get one, and it arrives before the room ends
	page(R"({"do":"pairing","on":true})");
	const int run = a.Started();
	a.Hello(8, "code", a.Code());
	page(R"({"do":"pairing","on":false})");
	CHECK(a.Of("asking") != "null");
	a.Answer(2, true);
	CHECK(a.Of("here") == "1" && a.Started() == run && a.Got(8)[1].rfind("ok\n", 0) == 0);
	page(R"({"do":"forget","id":")" + a.Id(0) + R"("})");
	CHECK(a.Got(8).back() == "no\ntoken");
	page(R"({"do":"pairing","on":true})");
	CHECK(a.Started() == run); // it was still open
	a.Hello(9, "code", a.Code());
	page(R"({"do":"pairing","on":false})");
	a.Answer(0, true);
	CHECK(a.Got(9) == (std::vector<std::string> { "wait", "no\ndenied" }));
	std::this_thread::sleep_for(std::chrono::milliseconds(1700));
	page(R"({"do":"pairing","on":true})");
	CHECK(a.Started() == run + 1); // it had ended
	page(R"({"do":"pairing","on":false})");

	// Without a meeting point it says so
	ct_companion_network(a.c, 0, "", "", "");
	ct_companion_pairing(a.c, 1);
	Wait();
	CHECK(a.Of("problem") == "\"meet\"" && a.Of("link") == "\"\"");
}

static void Questions()
{
	App a;
	a.Start();
	ct_companion_pairing(a.c, 1);
	Wait();
	a.Hello(1, "code", a.Code(), "iPhone");
	a.Hello(2, "code", a.Code(), "iPhone"); // somebody else who saw the code
	CHECK(a.Asks() == "1");
	ct_companion_allow(a.c, "2", 3); // not the one who is asked about
	Wait();
	CHECK(a.Asks() == "1" && a.Of("here") == "0");
	// A double press: the second one stands on the button that is about the next one by then
	ct_companion_allow(a.c, "1", 3);
	ct_companion_allow(a.c, "1", 3);
	ct_companion_allow(a.c, "2", 3);
	Wait();
	CHECK(a.Of("here") == "1" && a.Of("asking") == R"({"peer":"2","name":"iPhone","kind":"tablet","number":")" + a.shown + R"(","another":true})");
	a.Answer(0);
	CHECK(a.Of("here") == "1" && a.Of("asking") == "null");
	// It goes away while it is asked about
	a.Hello(3, "code", a.Code());
	CHECK(a.Asks() == "3");
	a.Way().on_closed(3);
	Wait();
	CHECK(a.Of("asking") == "null");
}

static void Tells()
{
	App a;
	a.Start();
	const std::string start = R"({"app":{"name":"Mika's phone"},"can":["scene","kick","say"],"chat":[{"key":"a","text":"hello"}],)";
	const std::string room = R"("room":{"code":"K7QF","link":"https://x","mode":"together"})";
	ct_companion_look(a.c, (start + "\"parts\":{\"live\":null," + room + "}}").c_str());
	a.Pair(1, CT_COMPANION_EVERYTHING);
	a.Pair(2, CT_COMPANION_STREAM);
	a.Got(1);
	a.Got(2);
	ct_companion_set_rights(a.c, a.Id(0).c_str(), CT_COMPANION_EVERYTHING);
	ct_companion_set_rights(a.c, a.Id(1).c_str(), CT_COMPANION_STREAM);
	Wait();
	std::map<std::string, Json> one = a.Parts(1), two = a.Parts(2);
	CHECK(Text(one["room"].Get("code")) == "\"K7QF\"" && Text(one["app"].Get("can")) == R"(["scene","kick","say"])");
	CHECK(!one.count("live") || one["live"].type == Json::Null);
	// Who may only work the stream gets neither the invite nor what is not theirs to press
	CHECK(two["room"].Get("mode") && !two["room"].Get("code") && !two["room"].Get("link") && Text(two["app"].Get("can")) == R"(["scene","say"])");
	CHECK(Text(one["app"].Get("rights")) == "3" && Text(two["app"].Get("rights")) == "2");

	// Only once, until something is another; and clocks go on by themselves
	const std::string live = start + R"("parts":{"live":{"on":true,"seconds":10},"room":null}})";
	ct_companion_look(a.c, live.c_str());
	Wait();
	one = a.Parts(1);
	CHECK(one.size() == 2 && Text(one["live"].Get("seconds")) == "10" && one.count("room") && one["room"].type == Json::Null);
	ct_companion_look(a.c, live.c_str());
	ct_companion_look(a.c, (start + R"("parts":{"live":{"on":true,"seconds":11},"room":null}})").c_str());
	Wait();
	CHECK(a.Parts(1).empty());
	ct_companion_look(a.c, (start + R"("parts":{"live":{"on":true,"seconds":90},"room":null}})").c_str());
	Wait();
	CHECK(Text(a.Parts(1)["live"].Get("seconds")) == "90");

	// The chat: what is new, other or gone
	a.Got(1);
	ct_companion_look(a.c, R"({"app":{},"can":[],"parts":{},"chat":[{"key":"b","text":"hi"}]})");
	Wait();
	std::vector<Json> others;
	a.Parts(1, &others);
	CHECK(others.size() == 1 && Text(&others[0]) == R"({"t":"chat","add":[{"key":"b","text":"hi"}],"drop":["a"],"all":false})");

	// Pictures only for who looks, and not while the way is full
	ct_companion_picture(a.c, "shots", "shot.wide", "data:0");
	Wait();
	CHECK(!a.Parts(1).count("shot.wide") && a.Seen().empty());
	a.Say(1, R"({"t":"see","parts":["shots","no such"]})");
	Wait();
	CHECK(a.Seen() == "shots" && Text(&(one = a.Parts(1))["shot.wide"]) == "\"data:0\"");
	CHECK(!a.Parts(2).count("shot.wide"));
	{
		std::lock_guard<std::mutex> lock(a.air->mutex);
		a.air->waiting = 200 * 1024;
	}
	ct_companion_picture(a.c, "shots", "shot.wide", "data:1");
	ct_companion_picture(a.c, "shots", "shot.wide", "data:2");
	Wait();
	CHECK(a.Parts(1).empty());
	{
		std::lock_guard<std::mutex> lock(a.air->mutex);
		a.air->waiting = 0;
	}
	ct_companion_look(a.c, R"({"app":{},"can":[],"parts":{},"chat":[{"key":"b","text":"hi"}]})");
	Wait();
	CHECK(Text(&(one = a.Parts(1))["shot.wide"]) == "\"data:2\"");
	a.Way().on_closed(1);
	Wait();
	CHECK(a.Seen().empty() && a.Of("here") == "1");
}

static void Presses()
{
	App a;
	a.Start();
	ct_companion_look(a.c, R"({"app":{},"can":["scene","kick","say"],"parts":{},"chat":[]})");
	a.Pair(1, CT_COMPANION_STREAM);
	auto press = [&](const char *text) {
		a.Got(1);
		a.Say(1, text);
		Wait();
		std::vector<Json> others;
		a.Parts(1, &others);
		return others.size() == 1 && others[0].Get("t")->s == "done" ? others[0] : Json();
	};
	Json done = press(R"({"t":"do","id":7,"what":"scene","with":{"id":"brb"}})");
	CHECK(Text(&done) == R"({"t":"done","id":7,"error":""})" && a.acted == std::vector<std::string> { R"(scene {"id":"brb"})" });
	// Not theirs, and not possible now: the app never hears of it
	done = press(R"({"t":"do","id":8,"what":"kick","with":{"slot":1}})");
	CHECK(done.Get("error") && done.Get("error")->s.find("may not do that") != std::string::npos);
	done = press(R"({"t":"do","id":9,"what":"clip"})");
	CHECK(done.Get("error") && done.Get("error")->s.find("not possible") != std::string::npos && a.acted.size() == 1);
	ct_companion_set_rights(a.c, a.Id(0).c_str(), CT_COMPANION_EVERYTHING);
	Wait();
	done = press(R"({"t":"do","id":10,"what":"kick","with":{"slot":1}})");
	CHECK(done.Get("error") && done.Get("error")->s == "nobody there");
	// Nonsense is no press
	press("{");
	press(R"([1,2])");
	press(R"({"t":"do"})");
	CHECK(a.acted.size() == 2);
	// An answer nobody waits for any more
	ct_companion_done(a.c, 4711, "");
	Wait();
	CHECK(a.Got(1).empty());
	CHECK(ct_companion_needs("look") == CT_COMPANION_STREAM && ct_companion_needs("end") == CT_COMPANION_EVERYTHING
		&& ct_companion_needs("never heard of") == CT_COMPANION_EVERYTHING);
}

/** The parts made of the state the core gives the app. */
static void States()
{
	auto from = [](const std::string &text) {
		Json j = Read(text);
		CHECK(j.type == Json::Object);
		ctcompanion::FromState(j);
		return j;
	};
	auto part = [](const Json &j, const char *name) { return *j.Get("parts")->Get(name); };
	// Nobody plays together
	Json j = from(R"({"can":["volume"],"parts":{"sound":[]}})");
	CHECK(part(j, "room").type == Json::Null && part(j, "queue").type == Json::Null && Text(j.Get("can")) == R"(["volume"])");

	j = from(R"({"can":["clip"],"parts":{},"age":500,"mutedHere":[2],"link":"https://x/#k","eachTheirOwn":true,"host":{"you":0,"mode":"turns","locked":true,"policy":1,
		"maxGuests":7,"code":"1234 5678 9012","control":{"policy":"turns","holder":2,"next":-1,"turnMs":60000,"leftMs":30000,"paused":false},
		"players":[{"slot":0,"name":"Mika","host":true,"canControl":true,"inControl":false,"media":5},
			{"slot":2,"name":" ","host":false,"canControl":true,"inControl":true,"web":true,"media":3,"rtt":43,"silenced":true,"camBlocked":true}],
		"pending":[{"id":"77","name":"Leo","web":false}],
		"queue":{"on":true,"allowed":true,"link":"https://q","seats":2,"roundLeft":9000,"round":3,"playing":[],
			"line":[{"id":"a","name":"Ava","code":"SECRET","place":1,"sub":true,"ready":true,"away":false,"ownMic":true}]}}})");
	const Json room = part(j, "room");
	CHECK(Text(room.Get("mode")) == "\"one-at-a-time\"" && Text(room.Get("joinPolicy")) == "\"watch-first\"" && Text(room.Get("locked")) == "true");
	CHECK(Text(room.Get("code")) == "\"1234 5678 9012\"" && Text(room.Get("link")) == "\"https://x/#k\"" && Text(room.Get("eachTheirOwn")) == "true");
	CHECK(Text(room.Get("control")) == R"({"policy":"turns","holder":2,"next":null,"turnSeconds":60,"leftSeconds":30,"paused":false})");
	CHECK(room.Get("players")->a.size() == 2 && Text(room.Get("players")->a[0].Get("voice")) == "true" && Text(room.Get("players")->a[0].Get("camera")) == "true");
	const Json &leo = room.Get("players")->a[1];
	CHECK(Text(leo.Get("name")) == "\"Player 3\"" && Text(leo.Get("voice")) == "false" && Text(leo.Get("rttMs")) == "40" && Text(leo.Get("mutedHere")) == "true"
		&& Text(leo.Get("silenced")) == "true" && Text(leo.Get("camBlocked")) == "true");
	CHECK(Text(room.Get("waiting")) == R"([{"id":"77","name":"Leo","web":false}])");
	const Json queue = part(j, "queue");
	CHECK(Text(queue.Get("roundLeft")) == "8500" && Text(queue.Get("line")) == R"([{"id":"a","name":"Ava","place":1,"sub":true,"ready":true,"away":false}])");
	const std::string can = Text(j.Get("can"));
	CHECK(can.find("\"kick\"") != std::string::npos && can.find("\"round-over\"") != std::string::npos && can.find("\"clip\"") != std::string::npos);

	// A guest: no invite, the queue only where it is theirs to run, the controller only while they have it
	const char *guest = R"({"can":[],"parts":{},"guest":{"you":2,"mode":"together","control":{"policy":"pickup","holder":%d,"next":-1,"turnMs":0,"leftMs":0,"mayPass":true,"paused":false},
		"players":[{"slot":0,"name":"Mika","host":true,"media":0},{"slot":2,"name":"Nova","media":1}],"queue":{"on":true,"remote":%s,"line":[],"playing":[]}}})";
	char text[800];
	snprintf(text, sizeof(text), guest, 2, "false");
	j = from(text);
	CHECK(!part(j, "room").Get("code") && !part(j, "room").Get("link") && Text(part(j, "room").Get("me")) == "2" && part(j, "queue").type == Json::Null);
	CHECK(Text(part(j, "room").Get("control")->Get("leftSeconds")) == "null" && Text(j.Get("can")) == R"(["say","mic","hear","emote","give","next-turn"])");
	snprintf(text, sizeof(text), guest, 0, "true");
	j = from(text);
	CHECK(Text(part(j, "queue").Get("allowed")) == "true" && Text(j.Get("can")).find("next-turn") == std::string::npos && Text(j.Get("can")).find("queue-set") != std::string::npos);
}

int main()
{
	Pairs();
	Questions();
	Tells();
	Presses();
	States();
	printf("ctcompanion: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
