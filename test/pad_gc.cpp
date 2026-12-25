// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad with a game computer (pad/src/padgc.cpp, docs/pad-helper.md): what a
// session sends, what discover prints, and the commands themselves against co-play's own game
// computer side (GameComputerServer, as controltogether-host runs it) on 127.0.0.1 in this
// process: found, paired with the PIN it shows, played on with the controller, rumble back,
// busy and taken over, stopped and ended. stdin and stdout are lists here (PadIo).
// Built by pad/CMakeLists.txt as pad-gc-tests (scripts/ci/build-pad.sh runs it).

#include <munit.h>

#include "padgc.h"

#include <coplay/gamecomputer.h>

#include <chiaki/controller.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace coplay;

// munit's string assertion keeps the pointers it is given: these strings live through it
#define ASSERT_STR(a, b) do { \
	const std::string a_ = (a); \
	const std::string b_ = (b); \
	munit_assert_string_equal(a_.c_str(), b_.c_str()); \
} while(0)

namespace {

bool WaitFor(const std::function<bool()> &done, int ms)
{
	const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
	while(std::chrono::steady_clock::now() < until)
	{
		if(done())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return done();
}

/** stdin as a list the test fills, stdout as a list it reads */
struct FakeIo
{
	std::mutex mutex;
	std::condition_variable cond;
	std::deque<std::string> in;
	bool closed = false;
	std::vector<std::string> out;
	PadIo io;

	FakeIo()
	{
		io.emit = [](PadOut *o, void *user) {
			auto *self = static_cast<FakeIo *>(user);
			const std::string line = pad_out_end(o);
			std::lock_guard<std::mutex> lock(self->mutex);
			self->out.push_back(line);
		};
		io.read_line = [](char *buf, size_t size, void *user) -> long {
			auto *self = static_cast<FakeIo *>(user);
			std::unique_lock<std::mutex> lock(self->mutex);
			self->cond.wait(lock, [&]() { return self->closed || !self->in.empty(); });
			if(self->in.empty())
				return PAD_LINE_EOF;
			const std::string line = self->in.front();
			self->in.pop_front();
			if(line.size() + 1 > size)
				return PAD_LINE_TOO_LONG;
			std::memcpy(buf, line.c_str(), line.size() + 1);
			return static_cast<long>(line.size());
		};
		io.log = [](char, const char *, void *) {};
		io.user = this;
	}

	void Push(const std::string &line)
	{
		std::lock_guard<std::mutex> lock(mutex);
		in.push_back(line);
		cond.notify_all();
	}

	void Close()
	{
		std::lock_guard<std::mutex> lock(mutex);
		closed = true;
		cond.notify_all();
	}

	std::vector<std::string> Lines()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return out;
	}

	/** The first line printed with this event (and this text in it), or "" */
	std::string Event(const std::string &event, const std::string &also = std::string())
	{
		const std::string start = "{\"event\":\"" + event + "\"";
		for(const std::string &l : Lines())
		{
			if(l.rfind(start, 0) == 0 && l.find(also) != std::string::npos)
				return l;
		}
		return std::string();
	}

	bool WaitEvent(const std::string &event, int ms, const std::string &also = std::string())
	{
		return WaitFor([&]() { return !Event(event, also).empty(); }, ms);
	}
};

/**
 * A FakeIo for a command run on a thread of its own. The reader of a session may still wait in
 * read_line when the command has returned: it is closed then, and never freed (munit runs each
 * test in a process of its own).
 */
FakeIo *NewIo()
{
	return new FakeIo();
}

/** A string member of an output line */
std::string Str(const std::string &line, const char *key)
{
	PadJsonDoc doc;
	const char *why = nullptr;
	if(!pad_json_parse(&doc, line.c_str(), line.size(), &why))
		return "<not json>";
	const PadJsonNode *n = pad_json_member(&doc, pad_json_root(&doc), key);
	if(!n)
		return "<none>";
	if(n->type == PAD_JSON_NUMBER)
		return std::to_string(static_cast<long long>(n->num));
	if(n->type == PAD_JSON_BOOL)
		return n->boolean ? "true" : "false";
	if(n->type != PAD_JSON_STRING)
		return "<other>";
	return std::string(n->str, n->str_len);
}

/** controltogether-host's game computer side, without a capture: as coplay/test/tests.cpp's GcRig */
struct Rig
{
	GameComputerServerConfig config;
	std::unique_ptr<GameComputerServer> server;
	std::mutex mutex;
	std::map<GameComputerId, GcPairedApp> apps;
	std::string pin;
	/** Above 0: too many wrong PINs, the next one opens in so many seconds. */
	std::atomic<uint32_t> pin_wait{0};
	int tries = 0;
	std::vector<std::vector<PadState>> pads;
	std::vector<GcHello> requests;
	std::vector<std::string> ended;
	/** What it says it can do (GcStatus::features): 0 as before 1.0.0, kGcFeaturePadsOnly as from it. */
	uint32_t features = 0;
	/** Pictures it started, as the service starts its capture (none for the controllers only). */
	std::atomic<int> captures{0};

	explicit Rig(uint32_t status_features = 0) : features(status_features)
	{
		config.port = 0;
		config.info.id = RandomGameComputerId();
		config.info.name = "steamdeck";
		config.info.kind = "steamdeck";
		config.info.system = "linux";
		config.info.version = "0.9.9";
		config.find_app = [this](const GameComputerId &id, GcPairedApp &out) {
			std::lock_guard<std::mutex> lock(mutex);
			auto it = apps.find(id);
			if(it == apps.end())
				return false;
			out = it->second;
			return true;
		};
		config.pin_wait = [this]() { return pin_wait.load(); };
		config.open_pin = [this](const std::string &, bool &shown, uint32_t &seconds) {
			std::lock_guard<std::mutex> lock(mutex);
			if(pin_wait > 0)
				return;
			if(pin.empty())
			{
				pin = RandomGameComputerPin();
				tries = 3;
			}
			shown = true;
			seconds = 300;
		};
		config.take_pin_try = [this](const Address &, std::string &out, bool &no_tries) {
			std::lock_guard<std::mutex> lock(mutex);
			if(pin.empty())
				return false;
			if(tries <= 0)
			{
				no_tries = true;
				return false;
			}
			tries--;
			out = pin;
			return true;
		};
		config.on_paired = [this](const GcPairedApp &app) {
			std::lock_guard<std::mutex> lock(mutex);
			apps[app.id] = app;
			pin.clear();
		};
		config.on_session_request = [this](const GcPairedApp &, const GcHello &hello) {
			{
				std::lock_guard<std::mutex> lock(mutex);
				requests.push_back(hello);
			}
			// Like the service: the picture starts elsewhere (not for the controllers only), the answer
			// comes a moment later
			const bool pads_only = GcPadsOnly(hello, features);
			if(!pads_only)
				captures++;
			std::thread([this, pads_only]() {
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
				GcStatus s;
				s.title = "Whole screen";
				s.game = "Celeste";
				s.pads = 1;
				s.features = features;
				AudioHeader a;
				if(!pads_only)
				{
					s.width = 640;
					s.height = 360;
					s.fps = 15;
					s.encoder = "h264_test";
					a.valid = true;
					a.channels = 2;
					a.bits = 16;
					a.rate = 48000;
					a.frame_size = 480;
				}
				server->AcceptSession(s, a);
			}).detach();
		};
		config.on_pads = [this](const std::vector<PadState> &p) {
			std::lock_guard<std::mutex> lock(mutex);
			pads.push_back(p);
		};
		config.on_session_end = [this](const std::string &why) {
			std::lock_guard<std::mutex> lock(mutex);
			ended.push_back(why);
		};
		server = std::make_unique<GameComputerServer>(config);
		std::string error;
		munit_assert_true(server->Start(&error));
		server->SetWake({ "AA-BB-CC-DD-EE-01", "02:11:22:33:44:55" });
	}

	~Rig()
	{
		server->Stop();
	}

	uint16_t Port() const { return server->Port(); }

	std::string Pin()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return pin;
	}

	/** Another app, paired the way the app pairs */
	GcPairOutcome PairApp(const GameComputerId &app, const std::string &name)
	{
		Address where;
		ParseAddress("127.0.0.1", Port(), where);
		AskGameComputerForPin(where, app, name, 2000);
		return PairWithGameComputer(where, app, name, config.info.id, Pin(), 2000);
	}
};

PadArgs Args(PadCommand cmd, uint16_t port)
{
	PadArgs a;
	std::memset(&a, 0, sizeof(a));
	a.cmd = cmd;
	a.host = "127.0.0.1";
	a.target_set = true;
	a.gc = true;
	a.port = port;
	a.port_set = true;
	a.retry_seconds = 0;
	return a;
}

/** Runs a command on a thread of its own: its exit code once it is back */
struct Running
{
	std::atomic<int> code{-1};
	std::thread thread;

	explicit Running(std::function<int()> run)
	{
		thread = std::thread([this, run]() { code = run(); });
	}
	bool Wait(int ms)
	{
		const bool done = WaitFor([this]() { return code.load() >= 0; }, ms);
		if(done)
			thread.join();
		return done;
	}
	~Running()
	{
		if(thread.joinable())
			thread.detach();
	}
};

struct Paired
{
	std::string app_id, pair_key, id;
};

/** pad_gc_pair against the rig, with the PIN it shows */
Paired PairPad(Rig &rig, const PadArgs &args)
{
	FakeIo *io = NewIo();
	Running pair([&]() { return pad_gc_pair(&args, &io->io); });
	munit_assert_true(io->WaitEvent("pin_shown", 5000));
	const std::string shown = io->Event("pin_shown");
	ASSERT_STR(Str(shown, "name"), "Steam Deck"); // SteamOS's "steamdeck", named by its kind (coplay ShownName)
	ASSERT_STR(Str(shown, "on_screen"), "true");
	ASSERT_STR(Str(shown, "seconds"), "300");
	// As a person types it: with a space in the middle
	const std::string pin = rig.Pin();
	munit_assert_size(pin.size(), ==, 8);
	io->Push("{\"pin\":\"" + pin.substr(0, 4) + " " + pin.substr(4) + "\"}");
	munit_assert_true(pair.Wait(10000));
	munit_assert_int(pair.code.load(), ==, 0);
	const std::string paired = io->Event("paired");
	munit_assert_false(paired.empty());
	io->Close();
	Paired p;
	p.app_id = Str(paired, "app_id");
	p.pair_key = Str(paired, "pair_key");
	p.id = Str(paired, "id");
	ASSERT_STR(p.id, GameComputerIdToString(rig.config.info.id));
	ASSERT_STR(Str(paired, "name"), "Steam Deck");
	ASSERT_STR(Str(paired, "kind"), "steamdeck");
	ASSERT_STR(Str(paired, "host"), "127.0.0.1");
	ASSERT_STR(Str(paired, "port"), std::to_string(rig.Port()));
	munit_assert_size(p.app_id.size(), ==, 32);
	munit_assert_size(p.pair_key.size(), ==, 64);
	return p;
}

std::string KeysLine(const Paired &p)
{
	return "{\"id\":\"" + p.id + "\",\"app_id\":\"" + p.app_id + "\",\"pair_key\":\"" + p.pair_key + "\"}";
}

GameComputerId IdOf(const std::string &hex)
{
	GameComputerId id{};
	munit_assert_true(GameComputerIdFromString(hex, id));
	return id;
}

} // namespace

// ---- Without a game computer ---------------------------------------------------------------

static MunitResult test_pad_state(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	// A line as CryptoPad sends it, through the pad's own reading, to what the game computer gets
	PadInputState input;
	pad_input_init(&input, true);
	PadLineResult res;
	PadError err;
	const char line[] = "{\"buttons\":33281,\"l2\":12,\"r2\":255,\"lx\":-32768,\"ly\":-200,\"rx\":32767,\"ry\":77,"
		"\"touch\":[{\"id\":4,\"x\":100,\"y\":200}]}";
	munit_assert_true(pad_input_apply_line(&input, line, sizeof(line) - 1, &res, &err));
	const PadState p = PadGcPadState(input.state);
	munit_assert_uint32(p.buttons, ==, kButtonCross | kButtonR1 | kButtonPs);
	munit_assert_uint8(p.l2, ==, 12);
	munit_assert_uint8(p.r2, ==, 255);
	munit_assert_int16(p.left_x, ==, -32768);
	munit_assert_int16(p.left_y, ==, -200);
	munit_assert_int16(p.right_x, ==, 32767);
	munit_assert_int16(p.right_y, ==, 77);
	munit_assert_int(p.touches[0].id, >=, 0);
	munit_assert_uint16(p.touches[0].x, ==, 100);
	munit_assert_uint16(p.touches[0].y, ==, 200);
	munit_assert_int(p.touches[1].id, ==, -1);
	munit_assert_uint8(p.touch_id_next, ==, input.state.touch_id_next);
	// At rest, as the app's controller at rest: no motion it did not have
	munit_assert_false(p.HasMotion());

	// The same bits as the app's: every button of the table in docs/pad-helper.md
	const uint32_t bits[] = { kButtonCross, kButtonCircle, kButtonSquare, kButtonTriangle, kButtonDpadLeft, kButtonDpadRight,
		kButtonDpadUp, kButtonDpadDown, kButtonL1, kButtonR1, kButtonL3, kButtonR3, kButtonOptions, kButtonShare,
		kButtonTouchpad, kButtonPs };
	for(size_t i = 0; i < sizeof(bits) / sizeof(bits[0]); i++)
	{
		munit_assert_uint32(bits[i], ==, 1u << i);
		ChiakiControllerState s;
		chiaki_controller_state_set_idle(&s);
		s.buttons = 1u << i;
		munit_assert_uint32(PadGcPadState(s).buttons, ==, bits[i]);
	}

	// And it crosses the wire whole
	std::vector<uint8_t> wire;
	ByteWriter w(wire);
	WritePadState(w, p);
	ByteReader r(wire.data(), wire.size());
	PadState back;
	munit_assert_true(ReadPadState(r, back));
	munit_assert_true(back == p);
	return MUNIT_OK;
}

static MunitResult test_info_line(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	GameComputerInfo info;
	munit_assert_true(GameComputerIdFromString("00112233445566778899aabbccddeeff", info.id));
	info.name = "steamdeck";
	info.kind = "steammachine";
	info.system = "linux";
	info.port = 9413;
	info.version = "0.9.9";
	info.address = "192.168.1.30";
	info.wake = { "AA-BB-CC-DD-EE-FF", "not a mac", "11:22:33:44:55:66" };
	PadOut out;
	PadGcInfoLine(info, &out);
	munit_assert_string_equal(pad_out_end(&out),
		"{\"event\":\"game_computer\",\"host\":\"192.168.1.30\",\"port\":9413,\"name\":\"steamdeck\",\"kind\":\"steammachine\","
		"\"system\":\"linux\",\"id\":\"00112233445566778899aabbccddeeff\",\"version\":\"0.9.9\",\"state\":\"ready\","
		"\"wake\":[\"aa:bb:cc:dd:ee:ff\",\"11:22:33:44:55:66\"]}");

	info.busy = true;
	info.busy_with = "Alex on \"MacBook\"";
	info.game = "Celeste";
	info.wake.clear();
	info.kind.clear();
	PadGcInfoLine(info, &out);
	const std::string busy = pad_out_end(&out);
	ASSERT_STR(Str(busy, "state"), "busy");
	ASSERT_STR(Str(busy, "busy_with"), "Alex on \"MacBook\"");
	ASSERT_STR(Str(busy, "game"), "Celeste");
	ASSERT_STR(Str(busy, "kind"), "pc");
	munit_assert_not_null(strstr(busy.c_str(), "\"wake\":[]"));

	// The app open on a computer that is no game computer
	info.open_app = true;
	PadGcInfoLine(info, &out);
	const std::string app = pad_out_end(&out);
	ASSERT_STR(Str(app, "state"), "app_only");
	ASSERT_STR(Str(app, "busy_with"), "<none>");
	return MUNIT_OK;
}

static MunitResult test_end_words(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	for(int e = static_cast<int>(PadGcEnd::Stopped); e <= static_cast<int>(PadGcEnd::ConnectFailed); e++)
	{
		const char *code = PadGcEndCode(static_cast<PadGcEnd>(e));
		munit_assert_size(strlen(code), >, 0);
		for(const char *c = code; *c; c++)
			munit_assert_true((*c >= 'a' && *c <= 'z') || *c == '_');
		munit_assert_size(strlen(PadGcEndText(static_cast<PadGcEnd>(e))), >, 10);
	}
	munit_assert_false(PadGcEndIsError(PadGcEnd::Stopped));
	munit_assert_false(PadGcEndIsError(PadGcEnd::GcStopped));
	munit_assert_true(PadGcEndIsError(PadGcEnd::TakenOver));
	munit_assert_true(PadGcEndIsError(PadGcEnd::NotPaired));
	munit_assert_true(PadGcEndOfBye(GcByeReason::Stopped) == PadGcEnd::GcStopped);
	munit_assert_true(PadGcEndOfBye(GcByeReason::Unpaired) == PadGcEnd::NotPaired);
	munit_assert_true(PadGcEndOfBye(GcByeReason::TakenOver) == PadGcEnd::TakenOver);
	munit_assert_true(PadGcEndOfBye(GcByeReason::SharingEnded) == PadGcEnd::SharingEnded);
	munit_assert_true(PadGcEndOfBye(GcByeReason::Quit) == PadGcEnd::GcEnded);
	// Codes a console's session has too mean the same
	munit_assert_string_equal(PadGcEndCode(PadGcEnd::Stopped), "stopped");
	munit_assert_string_equal(PadGcEndCode(PadGcEnd::ConnectionLost), "connection_lost");
	munit_assert_string_equal(PadGcEndCode(PadGcEnd::VersionMismatch), "version_mismatch");

	char name[64];
	pad_gc_app_name(name, sizeof(name));
	munit_assert_int(strncmp(name, "CryptoPad", 9), ==, 0);
	munit_assert_size(strlen(name), <=, kMaxNameLength);
	return MUNIT_OK;
}

// ---- With co-play's game computer side on 127.0.0.1 ----------------------------------------

static MunitResult test_discover(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	Rig rig;
	FakeIo *io = NewIo();
	std::atomic<int> answers{0};
	PadGcSearch *search = pad_gc_search_start("127.0.0.1", rig.Port(), &io->io,
		[](void *u) { (*static_cast<std::atomic<int> *>(u))++; }, &answers);
	munit_assert_not_null(search);
	munit_assert_true(io->WaitEvent("game_computer", 3000));
	// Asked again every half second, printed once
	std::this_thread::sleep_for(std::chrono::milliseconds(1200));
	pad_gc_search_stop(search);
	munit_assert_size(io->Lines().size(), ==, 1);
	munit_assert_int(answers.load(), ==, 1);
	const std::string line = io->Event("game_computer");
	ASSERT_STR(Str(line, "host"), "127.0.0.1");
	ASSERT_STR(Str(line, "port"), std::to_string(rig.Port()));
	ASSERT_STR(Str(line, "name"), "Steam Deck");
	ASSERT_STR(Str(line, "kind"), "steamdeck");
	ASSERT_STR(Str(line, "system"), "linux");
	ASSERT_STR(Str(line, "version"), "0.9.9");
	ASSERT_STR(Str(line, "state"), "ready");
	ASSERT_STR(Str(line, "id"), GameComputerIdToString(rig.config.info.id));
	munit_assert_not_null(strstr(line.c_str(), "\"wake\":[\"aa:bb:cc:dd:ee:01\",\"02:11:22:33:44:55\"]"));

	// Nothing there: no line, and no error
	FakeIo *none = NewIo();
	UdpSocket quiet;
	std::string error;
	munit_assert_true(quiet.Bind(0, &error));
	search = pad_gc_search_start("127.0.0.1", quiet.LocalPort(), &none->io, nullptr, nullptr);
	munit_assert_not_null(search);
	std::this_thread::sleep_for(std::chrono::milliseconds(700));
	pad_gc_search_stop(search);
	munit_assert_size(none->Lines().size(), ==, 0);
	return MUNIT_OK;
}

static MunitResult test_pair(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	Rig rig;
	const PadArgs args = Args(PAD_CMD_PAIR, rig.Port());
	const Paired p = PairPad(rig, args);
	char name[64];
	pad_gc_app_name(name, sizeof(name));
	{
		// The game computer keeps the same key, under the name this program gives itself
		std::lock_guard<std::mutex> lock(rig.mutex);
		munit_assert_size(rig.apps.size(), ==, 1);
		const GcPairedApp &app = rig.apps.begin()->second;
		ASSERT_STR(GameComputerIdToString(app.id), p.app_id);
		char key[2 * kKeySize + 1];
		pad_hex_encode(app.key.data(), app.key.size(), key);
		ASSERT_STR(key, p.pair_key);
		ASSERT_STR(app.name, name);
	}

	// Again under the same app id (--app-id): the same entry there, a new key
	PadArgs again = args;
	again.app_id_set = true;
	const GameComputerId app_id = IdOf(p.app_id);
	std::copy(app_id.begin(), app_id.end(), again.app_id);
	const Paired q = PairPad(rig, again);
	ASSERT_STR(q.app_id, p.app_id);
	munit_assert_string_not_equal(q.pair_key.c_str(), p.pair_key.c_str());
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		munit_assert_size(rig.apps.size(), ==, 1);
	}

	// A wrong PIN: an error, nothing paired
	FakeIo *io = NewIo();
	Running wrong([&]() { return pad_gc_pair(&args, &io->io); });
	munit_assert_true(io->WaitEvent("pin_shown", 5000));
	std::string pin = rig.Pin();
	pin[0] = pin[0] == '9' ? '0' : static_cast<char>(pin[0] + 1);
	io->Push("{\"pin\":\"" + pin + "\"}");
	munit_assert_true(wrong.Wait(10000));
	munit_assert_int(wrong.code.load(), ==, PAD_EXIT_FAILED);
	ASSERT_STR(Str(io->Lines().back(), "code"), "wrong_pin");
	io->Close();

	// Stopped before the PIN: cancelled
	io = NewIo();
	Running cancelled([&]() { return pad_gc_pair(&args, &io->io); });
	munit_assert_true(io->WaitEvent("pin_shown", 5000));
	io->Close();
	munit_assert_true(cancelled.Wait(5000));
	munit_assert_int(cancelled.code.load(), ==, PAD_EXIT_FAILED);
	ASSERT_STR(Str(io->Lines().back(), "code"), "cancelled");

	// A PIN that is no PIN: the line was wrong
	io = NewIo();
	Running bad([&]() { return pad_gc_pair(&args, &io->io); });
	munit_assert_true(io->WaitEvent("pin_shown", 5000));
	io->Push("{\"pin\":\"1234\"}");
	munit_assert_true(bad.Wait(5000));
	munit_assert_int(bad.code.load(), ==, PAD_EXIT_USAGE);
	ASSERT_STR(Str(io->Lines().back(), "code"), "bad_input");
	io->Close();

	// Too many wrong PINs: it says how long the next one waits
	rig.pin_wait = 290;
	io = NewIo();
	munit_assert_int(pad_gc_pair(&args, &io->io), ==, PAD_EXIT_FAILED);
	ASSERT_STR(Str(io->Lines().back(), "code"), "too_many_tries");
	munit_assert_true(Str(io->Lines().back(), "message").find("It shows a new PIN in 5 minutes.") != std::string::npos);
	munit_assert_true(io->Event("pin_shown").empty());
	io->Close();
	rig.pin_wait = 0;

	// Nothing answers there
	UdpSocket quiet;
	std::string error;
	munit_assert_true(quiet.Bind(0, &error));
	io = NewIo();
	const PadArgs nobody = Args(PAD_CMD_PAIR, quiet.LocalPort());
	munit_assert_int(pad_gc_pair(&nobody, &io->io), ==, PAD_EXIT_FAILED);
	ASSERT_STR(Str(io->Lines().back(), "code"), "no_answer");
	// On a Mac, first why that may be
	munit_assert_size(io->Lines().size(), ==, pad_warns_local_network() ? 2 : 1);
	if(pad_warns_local_network())
		ASSERT_STR(Str(io->Lines().front(), "code"), "local_network");
	io->Close();
	return MUNIT_OK;
}

static MunitResult test_play(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	Rig rig;
	const Paired p = PairPad(rig, Args(PAD_CMD_PAIR, rig.Port()));

	FakeIo *io = NewIo();
	const PadArgs args = Args(PAD_CMD_PLAY, rig.Port());
	io->Push(KeysLine(p));
	// A state before the session is up: sent as soon as it is
	io->Push("{\"buttons\":2,\"lx\":1000}");
	Running play([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("connected", 8000));
	ASSERT_STR(io->Lines().front(), "{\"event\":\"connecting\"}");
	const std::string connected = io->Event("connected");
	ASSERT_STR(Str(connected, "name"), "Steam Deck");
	ASSERT_STR(Str(connected, "kind"), "steamdeck");
	ASSERT_STR(Str(connected, "pads"), "1");
	ASSERT_STR(Str(connected, "game"), "Celeste");
	munit_assert_true(io->WaitEvent("waiting", 100, "\"for\":\"picture\""));

	// What it asked for: the smallest picture, one controller, under its name
	char name[64];
	pad_gc_app_name(name, sizeof(name));
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		munit_assert_size(rig.requests.size(), ==, 1);
		const GcHello &h = rig.requests[0];
		munit_assert_uint16(h.height, ==, 360);
		munit_assert_uint8(h.fps, ==, 15);
		munit_assert_uint32(h.kbps, ==, 1000);
		munit_assert_uint8(h.pads, ==, 1);
		// The controllers only; this game computer (as before 1.0.0) does not know it and starts its picture
		munit_assert_uint32(h.features & kGcFeaturePadsOnly, ==, kGcFeaturePadsOnly);
		munit_assert_int(rig.captures.load(), ==, 1);
		munit_assert_false(h.take_over);
		ASSERT_STR(h.app_name, name);
		ASSERT_STR(h.app_version, "1.2.3");
		ASSERT_STR(h.target.kind, "");
	}
	ASSERT_STR(rig.server->SessionAppName(), name);
	auto seen = [&](uint32_t buttons, int16_t lx, uint8_t r2) {
		return WaitFor([&]() {
			std::lock_guard<std::mutex> lock(rig.mutex);
			for(const auto &v : rig.pads)
			{
				if(v.size() == 1 && v[0].buttons == buttons && v[0].left_x == lx && v[0].r2 == r2)
					return true;
			}
			return false;
		}, 3000);
	};
	munit_assert_true(seen(2, 1000, 0));
	// A line on stdin arrives as player 1's controller there
	io->Push("{\"buttons\":513,\"r2\":255,\"lx\":-32768}");
	munit_assert_true(seen(513, -32768, 255));
	// Only what changes is a new state; a broken line is a warning, and the session goes on
	io->Push("not json");
	io->Push("{\"cmd\":\"standby\"}");
	munit_assert_true(io->WaitEvent("warning", 2000, "\"code\":\"bad_input\""));
	io->Push("{\"buttons\":0}");
	munit_assert_true(seen(0, -32768, 255));

	// The game rumbles player 1's controller
	rig.server->SetRumble(0, 200, 30);
	munit_assert_true(io->WaitEvent("rumble", 3000, "\"left\":200,\"right\":30"));
	rig.server->SetRumble(1, 9, 9); // another player's: not this program's
	rig.server->SetRumble(0, 0, 0);
	munit_assert_true(io->WaitEvent("rumble", 3000, "\"left\":0,\"right\":0"));
	munit_assert_true(io->Event("rumble", "\"left\":9").empty());

	// Stopped from stdin: quit, exit 0, and the game computer hears that it is over
	io->Push("{\"cmd\":\"stop\"}");
	munit_assert_true(play.Wait(5000));
	munit_assert_int(play.code.load(), ==, 0);
	ASSERT_STR(io->Lines().back(), "{\"event\":\"quit\",\"reason\":\"stopped\",\"text\":\"The session was stopped.\"}");
	munit_assert_true(WaitFor([&]() { return !rig.server->InSession(); }, 3000));
	io->Close();

	// stdin ends: the same
	io = NewIo();
	io->Push(KeysLine(p));
	Running eof([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("connected", 8000));
	io->Close();
	munit_assert_true(eof.Wait(5000));
	munit_assert_int(eof.code.load(), ==, 0);
	ASSERT_STR(Str(io->Lines().back(), "reason"), "stopped");
	munit_assert_true(WaitFor([&]() { return !rig.server->InSession(); }, 3000));

	// The game computer stops (its service ends, it goes to sleep): quit, exit 0
	io = NewIo();
	io->Push(KeysLine(p));
	Running stopped([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("connected", 8000));
	rig.server->EndSession(GcByeReason::Stopped, "The game computer goes to sleep");
	munit_assert_true(stopped.Wait(5000));
	munit_assert_int(stopped.code.load(), ==, 0);
	ASSERT_STR(Str(io->Lines().back(), "reason"), "gc_stopped");
	ASSERT_STR(Str(io->Lines().back(), "detail"), "The game computer goes to sleep");
	io->Close();

	// Removed from its paired apps while playing: an error, pair again
	io = NewIo();
	io->Push(KeysLine(p));
	Running removed([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("connected", 8000));
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		rig.apps.clear();
	}
	rig.server->Unpaired(IdOf(p.app_id));
	munit_assert_true(removed.Wait(5000));
	munit_assert_int(removed.code.load(), ==, PAD_EXIT_FAILED);
	munit_assert_false(io->Event("quit", "\"reason\":\"not_paired\"").empty());
	ASSERT_STR(Str(io->Lines().back(), "code"), "not_paired");
	io->Close();

	// Not paired (any more) from the start: the same, before connected
	io = NewIo();
	io->Push(KeysLine(p));
	munit_assert_int(pad_gc_play(&args, &io->io, "1.2.3"), ==, PAD_EXIT_FAILED);
	munit_assert_true(io->Event("connected").empty());
	ASSERT_STR(Str(io->Lines().back(), "code"), "not_paired");
	io->Close();

	// Keys that are no keys: the first line was wrong
	io = NewIo();
	io->Push("{\"app_id\":\"00\",\"pair_key\":\"11\"}");
	munit_assert_int(pad_gc_play(&args, &io->io, "1.2.3"), ==, PAD_EXIT_USAGE);
	ASSERT_STR(Str(io->Lines().back(), "code"), "bad_input");
	io->Close();
	return MUNIT_OK;
}

static MunitResult test_pads_only(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	// A game computer of 1.0.0: the controllers only, and it starts no picture
	Rig rig(kGcFeaturePadsOnly);
	const Paired p = PairPad(rig, Args(PAD_CMD_PAIR, rig.Port()));
	FakeIo *io = NewIo();
	const PadArgs args = Args(PAD_CMD_PLAY, rig.Port());
	io->Push(KeysLine(p));
	io->Push("{\"buttons\":2,\"lx\":1000}");
	Running play([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("connected", 8000));
	ASSERT_STR(Str(io->Event("connected"), "pads"), "1");
	ASSERT_STR(Str(io->Event("connected"), "game"), "Celeste");
	munit_assert_int(rig.captures.load(), ==, 0);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		munit_assert_size(rig.requests.size(), ==, 1);
		munit_assert_true(GcPadsOnly(rig.requests[0], kGcFeaturePadsOnly));
	}
	// The controller arrives, the rumble comes back
	munit_assert_true(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return std::any_of(rig.pads.begin(), rig.pads.end(), [](const std::vector<PadState> &v) {
			return v.size() == 1 && v[0].buttons == 2 && v[0].left_x == 1000;
		});
	}, 3000));
	rig.server->SetRumble(0, 100, 50);
	munit_assert_true(io->WaitEvent("rumble", 3000, "\"left\":100,\"right\":50"));
	// A picture pushed all the same goes nowhere; nobody asks for one
	const uint8_t idr[] = { 0, 0, 0, 1, 0x65, 0x88, 0x84 };
	rig.server->PushVideo(idr, sizeof(idr));
	std::this_thread::sleep_for(std::chrono::milliseconds(1500));
	const GameComputerServer::Stats st = rig.server->GetStats();
	munit_assert_uint64(st.video_frames, ==, 0);
	munit_assert_uint64(st.keyframe_requests, ==, 0);
	munit_assert_uint64(st.stats_packets, ==, 0);
	munit_assert_true(io->Event("quit").empty());
	io->Push("{\"cmd\":\"stop\"}");
	munit_assert_true(play.Wait(5000));
	munit_assert_int(play.code.load(), ==, 0);
	munit_assert_true(WaitFor([&]() { return !rig.server->InSession(); }, 3000));
	io->Close();
	return MUNIT_OK;
}

static MunitResult test_busy_and_take_over(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	Rig rig;
	const Paired p = PairPad(rig, Args(PAD_CMD_PAIR, rig.Port()));

	// The app of somebody else plays there now
	const GameComputerId other = RandomGameComputerId();
	const GcPairOutcome other_pair = rig.PairApp(other, "Living room");
	munit_assert_true(other_pair.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	ParseAddress("127.0.0.1", rig.Port(), c.address);
	c.app_id = other;
	c.pair_key = other_pair.key;
	c.hello.app_name = "Living room";
	GameComputerClient living_room(c);
	std::string error;
	munit_assert_true(living_room.Connect(&error));
	std::atomic<int> bye{-1};
	GameComputerClientCallbacks cb;
	cb.on_end = [&](GcEnd end, GcByeReason why, const std::string &) { bye = end == GcEnd::Bye ? static_cast<int>(why) : 100; };
	living_room.Start(cb);

	// discover says so
	FakeIo *found = NewIo();
	PadGcSearch *search = pad_gc_search_start("127.0.0.1", rig.Port(), &found->io, nullptr, nullptr);
	munit_assert_true(found->WaitEvent("game_computer", 3000));
	pad_gc_search_stop(search);
	ASSERT_STR(Str(found->Event("game_computer"), "state"), "busy");
	ASSERT_STR(Str(found->Event("game_computer"), "busy_with"), "Living room");

	// play says who, and waits; {"cmd":"take_over"} takes over
	FakeIo *io = NewIo();
	const PadArgs args = Args(PAD_CMD_PLAY, rig.Port());
	io->Push(KeysLine(p));
	Running play([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("busy", 8000));
	ASSERT_STR(io->Event("busy"), "{\"event\":\"busy\",\"busy_with\":\"Living room\"}");
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	munit_assert_true(io->Event("connected").empty());
	io->Push("{\"cmd\":\"take_over\"}");
	munit_assert_true(io->WaitEvent("connected", 8000));
	munit_assert_true(WaitFor([&]() { return bye.load() >= 0; }, 3000));
	munit_assert_int(bye.load(), ==, static_cast<int>(GcByeReason::TakenOver));
	char name[64];
	pad_gc_app_name(name, sizeof(name));
	ASSERT_STR(rig.server->SessionAppName(), name);
	living_room.Stop();

	// Now the other takes it back: this one hears so, an error
	GameComputerClientConfig back = c;
	back.hello.take_over = true;
	GameComputerClient again(back);
	munit_assert_true(again.Connect(&error));
	munit_assert_true(play.Wait(5000));
	munit_assert_int(play.code.load(), ==, PAD_EXIT_FAILED);
	munit_assert_false(io->Event("quit", "\"reason\":\"taken_over\"").empty());
	ASSERT_STR(Str(io->Lines().back(), "code"), "taken_over");
	io->Close();

	// Busy, and stopped while it waits: stopped, exit 0
	io = NewIo();
	io->Push(KeysLine(p));
	Running waiting([&]() { return pad_gc_play(&args, &io->io, "1.2.3"); });
	munit_assert_true(io->WaitEvent("busy", 8000));
	io->Push("{\"cmd\":\"stop\"}");
	munit_assert_true(waiting.Wait(5000));
	munit_assert_int(waiting.code.load(), ==, 0);
	ASSERT_STR(Str(io->Lines().back(), "reason"), "stopped");
	io->Close();
	again.Stop();
	return MUNIT_OK;
}

static MunitResult test_no_answer_and_wake(const MunitParameter params[], void *user)
{
	(void)params; (void)user;
	// Nothing at that port: tried once (--retry-seconds 0), then no_answer
	UdpSocket quiet;
	std::string error;
	munit_assert_true(quiet.Bind(0, &error));
	FakeIo *io = NewIo();
	const PadArgs args = Args(PAD_CMD_PLAY, quiet.LocalPort());
	io->Push("{\"app_id\":\"00112233445566778899aabbccddeeff\",\"pair_key\":\""
		"00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff\"}");
	const auto started = std::chrono::steady_clock::now();
	munit_assert_int(pad_gc_play(&args, &io->io, "1.2.3"), ==, PAD_EXIT_FAILED);
	munit_assert_int(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count(), <, 10);
	std::vector<std::string> lines = io->Lines();
	ASSERT_STR(lines[0], "{\"event\":\"connecting\"}");
	// On a Mac first why that may be: its question about the local network
	if(pad_warns_local_network())
	{
		munit_assert_size(lines.size(), ==, 4);
		ASSERT_STR(Str(lines[1], "code"), "local_network");
		ASSERT_STR(Str(lines[1], "event"), "warning");
		lines.erase(lines.begin() + 1);
	}
	munit_assert_size(lines.size(), ==, 3);
	ASSERT_STR(Str(lines[1], "reason"), "no_answer");
	ASSERT_STR(Str(lines[2], "code"), "no_answer");
	io->Close();

	// The magic packets: sent (to this computer itself here, port 9)
	PadArgs wake = Args(PAD_CMD_WAKE, 0);
	const char *macs[] = { "aa:bb:cc:dd:ee:ff", "11-22-33-44-55-66" };
	wake.macs[0] = macs[0];
	wake.macs[1] = macs[1];
	wake.mac_count = 2;
	io = NewIo();
	munit_assert_int(pad_gc_wake(&wake, &io->io), ==, 0);
	munit_assert_size(io->Lines().size(), ==, 1);
	ASSERT_STR(Str(io->Lines()[0], "event"), "woken");
	munit_assert_int(std::stoi(Str(io->Lines()[0], "packets")), >=, 2);
	io->Close();
	return MUNIT_OK;
}

static MunitTest tests[] = {
	{ (char *)"/pad_state", test_pad_state, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/info_line", test_info_line, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/end_words", test_end_words, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/discover", test_discover, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/pair", test_pair, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/play", test_play, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/pads_only", test_pads_only, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/busy_and_take_over", test_busy_and_take_over, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ (char *)"/no_answer_and_wake", test_no_answer_and_wake, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL },
	{ NULL, NULL, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL }
};

static const MunitSuite suite = { (char *)"/pad-gc", tests, NULL, 1, MUNIT_SUITE_OPTION_NONE };

int main(int argc, char *argv[])
{
	return munit_suite_main(&suite, NULL, argc, argv);
}
