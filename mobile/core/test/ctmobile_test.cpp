// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ctmobile against a real co-play host in the same process (loopback): joining with a link,
// the session's state, the picture's parameter sets and frames, the sound decoded, the chat both
// ways, the controller reaching the host, rumble, a room code, leaving.

#include "ctmobile.h"
#include "ctlive.h"
#include "ctqueue_internal.h"
#include "ctsearch.h"

#include <coplay/client.h>
#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <coplay/hostproof.h>
#include <coplay/invite.h>
#include <coplay/crypto.h>
#include <coplay/meet.h>
#include <coplay/ownership.h>
#include <coplay/relay.h>
#include <coplay/roomcode.h>

#include <opus.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <memory>
#include <string>
#include <map>
#include <set>
#include <thread>
#include <vector>

#if defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#endif

using namespace coplay;

static int failures = 0;
#define CHECK(x) do { if(!(x)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

static bool WaitFor(const std::function<bool()> &f, int ms)
{
	for(int i = 0; i < ms / 10; i++)
	{
		if(f())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return f();
}

static std::vector<uint8_t> Nal(uint8_t header, size_t size, uint8_t fill)
{
	std::vector<uint8_t> out = { 0, 0, 0, 1, header };
	for(size_t i = 0; i < size; i++)
		out.push_back(static_cast<uint8_t>(fill + i * 7) | 1); // never two zero bytes in a row
	return out;
}

struct Seen
{
	std::mutex mutex;
	std::string state, chat;
	std::vector<uint8_t> config;
	int config_codec = -1;
	std::atomic<int> frames{0}, keys{0}, audio_frames{0}, music_frames{0}, voice_frames{0}, chats{0}, rumbles{0}, ended{-1};
	std::atomic<int> rumble_left{0};
	std::atomic<int> blobs{0};
	std::atomic<int> cams{0};
	std::string blob_hash, marks, music, inputs;
	std::atomic<int> channels{0}, rate{0};
	// The DualSense's haptics and the console's effects (console events)
	std::atomic<int> haptics{0}, haptics_frames{0}, haptics_rate{0}, haptics_sample{0};
	std::string effects;
};

/** A number after "key": in a JSON text (-1 when it is not there). */
static long JsonNumber(const std::string &json, const std::string &key)
{
	const size_t at = json.find("\"" + key + "\":");
	return at == std::string::npos ? -1 : std::atol(json.c_str() + at + key.size() + 3);
}

/**
 * Decodes "files" for a music player as an app does: a tone at 44.1 kHz, stereo, as long as the
 * player takes it; each open starts anew.
 */
struct Feeder
{
	ct_music *music = nullptr;
	std::atomic<uint32_t> gen{0};
	std::atomic<int> opens{0};
	std::atomic<bool> quit{false};
	std::thread thread;

	void Start()
	{
		thread = std::thread([this] {
			std::vector<int16_t> pcm(441 * 2);
			uint32_t fed_gen = 0;
			size_t at = 0;
			while(!quit)
			{
				const uint32_t g = gen;
				if(!g || !music)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(5));
					continue;
				}
				if(g != fed_gen)
				{
					fed_gen = g;
					at = 0;
				}
				for(size_t i = 0; i < 441; i++, at++)
					pcm[i * 2] = pcm[i * 2 + 1] = static_cast<int16_t>(8000.0 * std::sin(static_cast<double>(at) * 2 * 3.14159265 * 440 / 44100));
				const int r = ct_music_feed(music, g, pcm.data(), 441, 2, 44100);
				if(r == 0)
				{
					uint32_t expected = g;
					gen.compare_exchange_strong(expected, 0);
				}
				else if(r == 2)
				{
					// Enough waits: ask again in a moment, as an app does
					while(!quit && gen == g && ct_music_feed(music, g, nullptr, 0, 2, 44100) == 2)
						std::this_thread::sleep_for(std::chrono::milliseconds(20));
				}
			}
		});
	}

	void Stop()
	{
		quit = true;
		if(thread.joinable())
			thread.join();
	}
};

struct MusicSeen
{
	std::mutex mutex;
	std::string state, blob;
	std::atomic<int> audio{0}, blob_size{0};
	Feeder *feeder = nullptr;

	bool Says(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state.find(part) != std::string::npos;
	}
};

static ct_music_callbacks MusicCallbacks(MusicSeen &seen)
{
	ct_music_callbacks mc{};
	mc.user = &seen;
	mc.open = [](void *u, const char *, uint32_t, uint32_t gen) {
		auto *s = static_cast<MusicSeen *>(u);
		s->feeder->opens++;
		s->feeder->gen = gen;
	};
	mc.state = [](void *u, const char *json) {
		auto *s = static_cast<MusicSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	mc.audio = [](void *u, const int16_t *, size_t frames) {
		if(frames >= 960)
			static_cast<MusicSeen *>(u)->audio++;
	};
	mc.blob = [](void *u, const char *hash, const uint8_t *, size_t size) {
		auto *s = static_cast<MusicSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->blob = hash;
		s->blob_size = static_cast<int>(size);
	};
	return mc;
}

/** What a guest of the room's extras test sees. */
struct RoomSeen
{
	std::mutex mutex;
	std::string state, music, chat;
	std::atomic<int> music_frames{0};
	std::map<size_t, std::string> blobs; // by size: the test's pictures have sizes of their own

	bool Has(const std::string &what, const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		const std::string &s = what == "state" ? state : what == "music" ? music : chat;
		return s.find(part) != std::string::npos;
	}

	std::string Blob(size_t size)
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = blobs.find(size);
		return it == blobs.end() ? std::string() : it->second;
	}
};

static ct_callbacks RoomCallbacks(RoomSeen &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<RoomSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.music = [](void *u, const char *json) {
		auto *s = static_cast<RoomSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->music = json;
	};
	cb.chat = [](void *u, const char *json) {
		auto *s = static_cast<RoomSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->chat += json;
		s->chat += "\n";
	};
	cb.audio = [](void *u, int stream, const int16_t *, size_t, int channels, int) {
		if(stream == CT_STREAM_MUSIC && channels == 2)
			static_cast<RoomSeen *>(u)->music_frames++;
	};
	cb.blob = [](void *u, const char *hash, const uint8_t *, size_t size) {
		auto *s = static_cast<RoomSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->blobs[size] = hash;
	};
	return cb;
}

/** A JPEG's bytes of a size of its own, with a start that says 64 x 64 pixels: the core passes on nothing else. */
static std::vector<uint8_t> Picture(size_t size, uint8_t fill)
{
	std::vector<uint8_t> p = { 0xff, 0xd8, 0xff, 0xc0, 0, 11, 8, 0, 64, 0, 64, 1, 1, 0x11, 0 };
	p.resize(size, fill);
	p[size - 2] = 0xff;
	p[size - 1] = 0xd9;
	return p;
}

/**
 * The room's extras (ctroom.h): the chat's emoji and link previews read from a page, the statistics'
 * line, and in a room shared from this device with two friends: the host's own music reaching them,
 * a friend pressing its controls, a friend's music reaching the host and the other friend (with its
 * cover), the host taking over, and chat messages with a preview and its picture both ways.
 */
static void RoomExtras()
{
	char out[4096];
	// Emoji as the desktop's and the page's chat make them
	ct_chat_emoji(":Smile: well done :) at 10:30 :fire:", out, sizeof(out));
	CHECK(std::string(out) == "\xF0\x9F\x98\x84 well done \xF0\x9F\x99\x82 at 10:30 \xF0\x9F\x94\xA5");
	ct_chat_shortcodes("that was :th", out, sizeof(out));
	CHECK(std::string(out).find("\"query\":\":th\"") != std::string::npos);
	CHECK(std::string(out).find("\":thumbsup:\"") != std::string::npos);
	CHECK(std::string(out).find("\":thinking:\"") != std::string::npos);
	ct_chat_shortcodes("10:3", out, sizeof(out));
	CHECK(std::string(out).find("\"codes\":[]") != std::string::npos);
	ct_chat_first_link("look (https://example.org/a?b=1).", out, sizeof(out));
	CHECK(std::string(out) == "https://example.org/a?b=1");
	CHECK(ct_link_preview_fetch("https://youtu.be/abc", out, sizeof(out)) == 1);
	CHECK(std::string(out).rfind("https://www.youtube.com/oembed?url=https%3A%2F%2Fyoutu.be%2Fabc", 0) == 0);
	const std::string page = "<html><head><title>Fallback</title><meta property=\"og:title\" content=\"Big &amp; Bold\">"
		"<meta name=\"description\" content=\"A page about things\"><meta property=\"og:image\" content=\"/img/card.jpg\">"
		"</head></html>";
	CHECK(ct_link_preview_read("https://example.org/news/one", "text/html; charset=utf-8",
		reinterpret_cast<const uint8_t *>(page.data()), page.size(), out, sizeof(out)) == 1);
	CHECK(std::string(out).find("\"title\":\"Big & Bold\"") != std::string::npos);
	CHECK(std::string(out).find("\"site\":\"example.org\"") != std::string::npos);
	CHECK(std::string(out).find("\"image\":\"https://example.org/img/card.jpg\"") != std::string::npos);
	const std::string empty = "<html><body>nothing</body></html>";
	CHECK(ct_link_preview_read("https://example.org/", "text/html", reinterpret_cast<const uint8_t *>(empty.data()), empty.size(),
		out, sizeof(out)) == 0);

	// The statistics' line, as the desktop's: the chosen items that apply, in a fixed order
	ct_stats_values v{ 59.6, 60.2, 3.24, 18.4, 0.21, 2, 0, -1, -1 };
	ct_stats_line(&v, CT_STATS_DEFAULT, out, sizeof(out));
	CHECK(std::string(out) == "60 fps \xC2\xB7 3.2 ms \xC2\xB7 18 Mbps \xC2\xB7 0.2 % loss");
	ct_stats_line(&v, CT_STATS_ARRIVING_FPS | CT_STATS_FRAMES | CT_STATS_DECODE, out, sizeof(out));
	CHECK(std::string(out) == "60 fps in \xC2\xB7 2 lost");
	ct_stats_items(CT_STATS_ENCODER, out, sizeof(out));
	CHECK(std::string(out).find("\"Shown frame rate\"") != std::string::npos && std::string(out).find("Encoder") == std::string::npos);

	// A room shared from this device, two friends in it
	RoomSeen hseen, ava, ben;
	ct_callbacks hcb = RoomCallbacks(hseen);
	char why[256] = "";
	ct_host *hs = ct_host_new("Pocket", nullptr, 0, 4, 0, &hcb, why, sizeof(why));
	CHECK(hs != nullptr);
	char inv[1024] = "";
	CHECK(hs && ct_host_start(hs, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	if(!hs || !inv[0])
		return;
	ct_callbacks acb = RoomCallbacks(ava), bcb = RoomCallbacks(ben);
	ct_session *a = ct_session_new(inv, "Ava", 91, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	ct_session *b = ct_session_new(inv, "Ben", 92, CT_CONTROLLER_XBOX, &bcb, why, sizeof(why));
	CHECK(a && b);
	if(!a || !b)
		return;
	CHECK(ct_session_connect(a, why, sizeof(why)) == 1);
	ct_session_start(a);
	CHECK(ct_session_connect(b, why, sizeof(why)) == 1);
	ct_session_start(b);
	CHECK(WaitFor([&] { return hseen.Has("state", "\"Ava\"") && hseen.Has("state", "\"Ben\""); }, 5000));
	CHECK(WaitFor([&] { return JsonNumber(ava.state, "you") > 0; }, 3000));
	const long ava_slot = JsonNumber(ava.state, "you");

	// The host's own music: Ben hears it and sees what plays; the host hears it too
	Feeder hfeed, afeed;
	MusicSeen hm_seen, am_seen;
	hm_seen.feeder = &hfeed;
	am_seen.feeder = &afeed;
	const ct_music_callbacks hmc = MusicCallbacks(hm_seen), amc = MusicCallbacks(am_seen);
	ct_music *hm = ct_music_new_host(hs, &hmc);
	ct_music *am = ct_music_new_guest(a, &amc);
	CHECK(hm && am);
	hfeed.music = hm;
	afeed.music = am;
	hfeed.Start();
	afeed.Start();
	CHECK(ct_music_add(hm, "file:///music/one.flac", "Morning Run", "Mika", "Laps", 20000) == 0);
	CHECK(ct_music_add(hm, "file:///music/two.flac", "Second Wind", "Mika", "Laps", 20000) == 1);
	CHECK(WaitFor([&] { return hm_seen.Says("\"Second Wind\""); }, 2000));
	ct_music_play(hm, 0);
	CHECK(WaitFor([&] { return hfeed.opens > 0; }, 2000));
	CHECK(WaitFor([&] { return ben.Has("music", "\"Morning Run\"") && ben.music_frames > 10; }, 5000));
	CHECK(WaitFor([&] { return hm_seen.audio > 10; }, 3000));
	CHECK(hm_seen.Says("\"on\":true") && hm_seen.Says("\"playing\":true"));

	// Friends may control it, and play their own: Ben skips to the next song
	ct_music_set_guests(hm, 1, 1);
	CHECK(WaitFor([&] { return ben.Has("music", "\"guestsControl\":true") && ben.Has("music", "\"guestsPlay\":true"); }, 3000));
	long track = -1;
	{
		std::lock_guard<std::mutex> lock(ben.mutex);
		track = JsonNumber(ben.music, "track");
	}
	CHECK(track > 0);
	ct_session_music(b, 3, static_cast<uint32_t>(track), 0);
	CHECK(WaitFor([&] { return hm_seen.Says("\"current\":1,") && ben.Has("music", "\"Second Wind\""); }, 4000));

	// Ava's own music to the room: the host's stops, Ben and the host hear Ava's, with its cover
	CHECK(WaitFor([&] { return am_seen.Says("\"may\":true"); }, 4000));
	const std::vector<uint8_t> cover = Picture(1500, 0x51);
	CHECK(ct_music_add(am, "content://ava/song", "song.mp3", "", "", 0) == 0);
	ct_music_tags(am, "content://ava/song", "Ava's Song", "Ava", "Home", 15000, cover.data(), cover.size());
	ct_music_play(am, 0);
	CHECK(WaitFor([&] { return afeed.opens > 0 && am_seen.audio > 5; }, 3000));
	CHECK(WaitFor([&] { return hm_seen.Says("\"djName\":\"Ava\"") && hm_seen.Says("\"on\":false"); }, 4000));
	CHECK(WaitFor([&] { return ben.Has("music", "\"Ava's Song\"") && ben.Has("music", "\"dj\":" + std::to_string(ava_slot) + ","); }, 4000));
	const int ben_before = ben.music_frames;
	CHECK(WaitFor([&] { return ben.music_frames > ben_before + 10; }, 4000));
	const int host_before = hm_seen.audio;
	CHECK(WaitFor([&] { return hm_seen.audio > host_before + 10; }, 4000)); // the host hears Ava's too
	CHECK(WaitFor([&] { return hm_seen.blob_size == 1500 && hm_seen.Says(hm_seen.blob); }, 5000));
	CHECK(WaitFor([&] { return !ben.Blob(1500).empty(); }, 5000));
	CHECK(am_seen.Says("\"on\":true"));

	// The host takes over: Ava's stops and says why
	ct_music_play(hm, 0);
	CHECK(WaitFor([&] { return ben.Has("music", "\"Morning Run\"") && ben.Has("music", "\"dj\":0,"); }, 4000));
	CHECK(WaitFor([&] { return am_seen.Says("\"on\":false") && am_seen.Says("Somebody else plays music to the room now."); }, 4000));
	// Switched off for guests: Ava may no longer
	ct_music_set_guests(hm, 0, 0);
	CHECK(WaitFor([&] { return am_seen.Says("\"may\":false"); }, 4000));

	// A message with a link's preview and its picture, from Ava: the host and Ben get both, Ava her own picture
	const std::vector<uint8_t> shot = Picture(2100, 0x62);
	CHECK(ct_session_chat_embed(a, "Look :fire: https://example.org/x", 0, "https://example.org/x", "Example", "A page", "About it",
		shot.data(), shot.size()) != 0);
	CHECK(WaitFor([&] { return hseen.Has("chat", "Look \xF0\x9F\x94\xA5") && hseen.Has("chat", "\"title\":\"A page\""); }, 4000));
	CHECK(WaitFor([&] { return !hseen.Blob(2100).empty() && hseen.Has("chat", "\"image\":\"" + hseen.Blob(2100) + "\""); }, 5000));
	CHECK(WaitFor([&] { return !ben.Blob(2100).empty() && ben.Has("chat", "\"site\":\"Example\""); }, 5000));
	CHECK(WaitFor([&] { return ava.Blob(2100) == hseen.Blob(2100); }, 3000));
	// And from the host
	const std::vector<uint8_t> card = Picture(2300, 0x73);
	CHECK(ct_host_chat_embed(hs, "Mine :+1:", 0, "https://example.com/y", "", "Another", "", card.data(), card.size()) != 0);
	CHECK(hseen.Has("chat", "Mine \xF0\x9F\x91\x8D") && !hseen.Blob(2300).empty());
	CHECK(WaitFor([&] { return ava.Has("chat", "\"Another\"") && ava.Has("chat", "\"site\":\"example.com\"") && !ava.Blob(2300).empty(); }, 5000));
	CHECK(ava.Blob(2300) == hseen.Blob(2300));

	// A friend who comes later, while nothing of a friend's plays, still hears that friends may play theirs
	ct_music_stop(hm);
	ct_music_set_guests(hm, 0, 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(7000));
	RoomSeen cleo;
	ct_callbacks ccb = RoomCallbacks(cleo);
	ct_session *c = ct_session_new(inv, "Cleo", 93, CT_CONTROLLER_XBOX, &ccb, why, sizeof(why));
	CHECK(c != nullptr);
	if(c)
	{
		CHECK(ct_session_connect(c, why, sizeof(why)) == 1);
		ct_session_start(c);
		CHECK(WaitFor([&] { return cleo.Has("music", "\"guestsPlay\":true"); }, 4000));
		ct_session_free(c);
	}

	// Another app's sound as the room's music: Ben hears it and its name, the list's song stops
	ct_music_play(hm, 0);
	CHECK(WaitFor([&] { return ben.Has("music", "\"Morning Run\""); }, 4000));
	ct_music_program(hm, "Radio App", "Morning Show");
	CHECK(WaitFor([&] { return hm_seen.Says("\"program\":\"Radio App\""); }, 2000));
	std::atomic<bool> radio_on{true};
	std::thread radio([&] {
		std::vector<int16_t> pcm(441 * 2, 1200);
		while(radio_on)
		{
			ct_music_program_feed(hm, pcm.data(), 441, 2, 44100);
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	});
	CHECK(WaitFor([&] { return ben.Has("music", "\"kind\":1") && ben.Has("music", "\"Radio App\""); }, 4000));
	const int radio_before = ben.music_frames;
	CHECK(WaitFor([&] { return ben.music_frames > radio_before + 10; }, 4000));
	// The Jam: Ben gets the link; what is no Jam's link is refused
	CHECK(ct_host_set_jam(hs, "https://example.org/jam") == 0);
	CHECK(ct_host_set_jam(hs, "https://open.spotify.com/socialsession/abc123") == 1);
	CHECK(WaitFor([&] { return ben.Has("music", "\"jam\":\"https://open.spotify.com/socialsession/abc123\""); }, 4000));
	// With the controller only, Dan gets no music, while Ben does
	RoomSeen dan;
	ct_callbacks dcb = RoomCallbacks(dan);
	ct_session *d = ct_session_new(inv, "Dan", 94, CT_CONTROLLER_DUALSENSE, &dcb, why, sizeof(why));
	CHECK(d != nullptr);
	if(d)
	{
		ct_session_set_controller_only(d, 1);
		CHECK(ct_session_connect(d, why, sizeof(why)) == 1);
		ct_session_start(d);
		CHECK(WaitFor([&] { return hseen.Has("state", "\"Dan\""); }, 4000));
		const int ben_now = ben.music_frames;
		CHECK(WaitFor([&] { return ben.music_frames > ben_now + 25; }, 4000));
		CHECK(dan.music_frames == 0);
		ct_session_free(d);
	}
	ct_music_stop(hm);
	CHECK(WaitFor([&] { return hm_seen.Says("\"program\":\"\"") && hm_seen.Says("\"on\":false"); }, 2000));
	radio_on = false;
	radio.join();

	// Who feeds the music ends first: it must not touch what is freed
	hfeed.Stop();
	afeed.Stop();
	ct_music_free(am);
	ct_music_free(hm);
	ct_session_free(a);
	ct_session_free(b);
	ct_host_free(hs);
}

static std::vector<uint8_t> FromHex(const char *hex)
{
	std::vector<uint8_t> out;
	for(size_t i = 0; hex[i] && hex[i + 1]; i += 2)
		out.push_back(static_cast<uint8_t>(std::stoi(std::string(hex + i, 2), nullptr, 16)));
	return out;
}

/** Parameter sets as video_config hands them: each NAL unit after a start code. */
static std::vector<uint8_t> AnnexB(std::initializer_list<const char *> units)
{
	std::vector<uint8_t> out;
	for(const char *u : units)
	{
		const std::vector<uint8_t> b = FromHex(u);
		out.insert(out.end(), { 0, 0, 0, 1 });
		out.insert(out.end(), b.begin(), b.end());
	}
	return out;
}

/** The picture's colours from real encoders' parameter sets (x265, x264, VideoToolbox). */
static void TestVideoColour()
{
	ct_video_color c{};
	// H.265 Main 10, BT.2020 with PQ (HDR10), as a PS5 sends HDR
	const std::vector<uint8_t> pq = AnnexB({ "40010c01ffff02200000030090000003000003007b959809",
		"42010102200000030090000003000003007ba003c08010e4d96566924caf016a12201208000003000800000301e040", "4401c172b46240" });
	CHECK(ct_video_color_read(CT_CODEC_H265_HDR, pq.data(), pq.size(), &c) == 1);
	CHECK(c.primaries == 9 && c.transfer == 16 && c.matrix == 9 && c.full_range == 0 && c.bit_depth == 10 && c.hdr == 1);
	// H.265 Main 10, HLG in full range, with scaling lists on
	const std::vector<uint8_t> hlg = AnnexB({ "40010c01ffff02200000030090000003000003007b959809",
		"42010102200000030090000003000003007ba003c08010e4d96566924e5780b709120904000003000400000300f020", "4401c172b46240" });
	CHECK(ct_video_color_read(CT_CODEC_H265, hlg.data(), hlg.size(), &c) == 1);
	CHECK(c.primaries == 9 && c.transfer == 18 && c.matrix == 9 && c.full_range == 1 && c.bit_depth == 10 && c.hdr == 1);
	// H.265 Main without a colour description: SDR, nothing said
	const std::vector<uint8_t> sdr = AnnexB({ "40010c01ffff016000000300900000030000030078959809",
		"420101016000000300900000030000030078a00280802d165959a4932bc05a020000030002000003007810", "4401c172b46240" });
	CHECK(ct_video_color_read(CT_CODEC_H265, sdr.data(), sdr.size(), &c) == 1);
	CHECK(c.primaries == 2 && c.transfer == 2 && c.matrix == 2 && c.bit_depth == 8 && c.hdr == 0);
	// H.265 from Apple's encoder: BT.2020 matrix, no transfer said: not HDR
	const std::vector<uint8_t> vt = AnnexB({ "40010c01ffff016000000300b00000030000030096170240",
		"420101016000000300b00000030000030096a00280802d16205ee45914bff2e7f13fac05a810104804", "4401c072f05324" });
	CHECK(ct_video_color_read(CT_CODEC_H265, vt.data(), vt.size(), &c) == 1);
	CHECK(c.matrix == 9 && c.transfer == 2 && c.bit_depth == 8 && c.hdr == 0);
	// H.264 High (x264): BT.709 matrix
	const std::vector<uint8_t> avc = AnnexB({ "67640020acd9405005bb016a04040280000003008000003c078c18cb", "68ebe3cb22c0" });
	CHECK(ct_video_color_read(CT_CODEC_H264, avc.data(), avc.size(), &c) == 1);
	CHECK(c.matrix == 1 && c.primaries == 2 && c.bit_depth == 8 && c.hdr == 0);
	// No SPS, or a cut one
	const std::vector<uint8_t> pps_only = AnnexB({ "4401c172b46240" });
	CHECK(ct_video_color_read(CT_CODEC_H265, pps_only.data(), pps_only.size(), &c) == 0);
	CHECK(ct_video_color_read(CT_CODEC_H265, pq.data(), 40, &c) == 0);
	// None of those are fields
	CHECK(ct_video_color_read(CT_CODEC_H265, pq.data(), pq.size(), &c) == 1 && c.interlaced == 0);
	CHECK(ct_video_color_read(CT_CODEC_H264, avc.data(), avc.size(), &c) == 1 && c.interlaced == 0);
	// H.264 Baseline 640x368 coded as fields (frame_mbs_only_flag 0): the renderer's deinterlacing is for these
	std::vector<uint8_t> bits;
	auto put = [&](uint32_t v, int n) { for(int i = n - 1; i >= 0; i--) bits.push_back(static_cast<uint8_t>((v >> i) & 1)); };
	auto ue = [&](uint32_t v) { const uint32_t x = v + 1; int n = 0; while((x >> n) > 1) n++; put(0, n); put(x, n + 1); };
	put(66, 8); put(0, 8); put(30, 8); // profile, constraints, level
	ue(0); ue(0); ue(2); ue(1); put(0, 1); // sps id, log2_max_frame_num - 4, poc type 2, refs, gaps
	ue(39); ue(22); put(0, 1); put(0, 1); put(1, 1); put(0, 1); put(0, 1); // size, frame_mbs_only 0, mbaff, 8x8, crop, vui
	put(1, 1);
	while(bits.size() % 8)
		bits.push_back(0);
	std::vector<uint8_t> fields = { 0, 0, 0, 1, 0x67 };
	for(size_t i = 0; i < bits.size(); i += 8)
	{
		uint8_t b = 0;
		for(int j = 0; j < 8; j++)
			b = static_cast<uint8_t>((b << 1) | bits[i + j]);
		fields.push_back(b);
	}
	CHECK(ct_video_color_read(CT_CODEC_H264, fields.data(), fields.size(), &c) == 1 && c.interlaced == 1 && c.bit_depth == 8);
}

// ------------------------------------------------------------------ the renderer (ctrender.h)

static std::string render_log;
static void RenderLog(const char *line)
{
	render_log += line;
	render_log += '\n';
	if(std::strstr(line, "(libplacebo")) // its warnings, as they come
		std::printf("  %s\n", line);
}

static bool Says(const ct_render *r, const char *part) { return std::string(ct_render_describe(r)).find(part) != std::string::npos; }

#if defined(__linux__) && !defined(__ANDROID__)
/**
 * A screen without a screen for the renderer's test: Mesa's EGL on no window system (surfaceless), a
 * pbuffer as the window and OpenGL ES 3 drawn by the processor (llvmpipe), as Android's GLES would.
 */
struct TestScreen
{
	void *lib = nullptr;
	void *display = nullptr, *surface = nullptr, *context = nullptr;
	int width = 0, height = 0;
	void *(*get_proc)(const char *) = nullptr;
	unsigned (*swap)(void *, void *) = nullptr;
	unsigned (*make_current)(void *, void *, void *, void *) = nullptr;
	unsigned (*terminate)(void *) = nullptr;
};

template<typename F> static bool Sym(void *lib, const char *name, F &f)
{
	f = reinterpret_cast<F>(dlsym(lib, name));
	return f != nullptr;
}

static bool OpenScreen(TestScreen &s, int width, int height)
{
	setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0); // the processor draws: the same pixels on every machine
	s.lib = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
	if(!s.lib)
		return false;
	void *(*get_display)(unsigned, void *, const intptr_t *) = nullptr;
	unsigned (*initialize)(void *, int32_t *, int32_t *) = nullptr;
	unsigned (*bind_api)(unsigned) = nullptr;
	unsigned (*choose)(void *, const int32_t *, void **, int32_t, int32_t *) = nullptr;
	void *(*pbuffer)(void *, void *, const int32_t *) = nullptr;
	void *(*create_context)(void *, void *, void *, const int32_t *) = nullptr;
	if(!Sym(s.lib, "eglGetProcAddress", s.get_proc) || !Sym(s.lib, "eglGetPlatformDisplay", get_display)
		|| !Sym(s.lib, "eglInitialize", initialize) || !Sym(s.lib, "eglBindAPI", bind_api) || !Sym(s.lib, "eglChooseConfig", choose)
		|| !Sym(s.lib, "eglCreatePbufferSurface", pbuffer) || !Sym(s.lib, "eglCreateContext", create_context)
		|| !Sym(s.lib, "eglMakeCurrent", s.make_current) || !Sym(s.lib, "eglSwapBuffers", s.swap) || !Sym(s.lib, "eglTerminate", s.terminate))
		return false;
	s.display = get_display(0x31DD /* EGL_PLATFORM_SURFACELESS_MESA */, nullptr, nullptr);
	int32_t major = 0, minor = 0;
	if(!s.display || !initialize(s.display, &major, &minor) || !bind_api(0x30A0 /* EGL_OPENGL_ES_API */))
		return false;
	// EGL_SURFACE_TYPE pbuffer, EGL_RENDERABLE_TYPE ES 3, 8 bits for red, green, blue and alpha
	const int32_t config_attribs[] = { 0x3033, 0x0001, 0x3040, 0x0040, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3038 };
	void *config = nullptr;
	int32_t configs = 0;
	if(!choose(s.display, config_attribs, &config, 1, &configs) || configs < 1)
		return false;
	const int32_t surface_attribs[] = { 0x3057 /* EGL_WIDTH */, width, 0x3056 /* EGL_HEIGHT */, height, 0x3038 };
	s.surface = pbuffer(s.display, config, surface_attribs);
	const int32_t context_attribs[] = { 0x3098 /* EGL_CONTEXT_MAJOR_VERSION */, 3, 0x3038 };
	s.context = create_context(s.display, config, nullptr, context_attribs);
	if(!s.surface || !s.context || !s.make_current(s.display, s.surface, s.surface, s.context))
		return false;
	s.width = width;
	s.height = height;
	return true;
}

static void CloseScreen(TestScreen &s)
{
	if(s.display)
	{
		s.make_current(s.display, nullptr, nullptr, nullptr);
		s.terminate(s.display);
	}
	if(s.lib)
		dlclose(s.lib);
	s = TestScreen();
}

static void ScreenSwap(void *opaque)
{
	auto *s = static_cast<TestScreen *>(opaque);
	s->swap(s->display, s->surface);
}

/** What the screen shows: RGBA, bottom row first. */
static std::vector<uint8_t> ScreenRead(TestScreen &s)
{
	auto bind_fb = reinterpret_cast<void (*)(unsigned, unsigned)>(s.get_proc("glBindFramebuffer"));
	auto bind_buffer = reinterpret_cast<void (*)(unsigned, unsigned)>(s.get_proc("glBindBuffer"));
	auto store = reinterpret_cast<void (*)(unsigned, int)>(s.get_proc("glPixelStorei"));
	auto read = reinterpret_cast<void (*)(int, int, int, int, unsigned, unsigned, void *)>(s.get_proc("glReadPixels"));
	std::vector<uint8_t> px(static_cast<size_t>(s.width) * s.height * 4, 0);
	if(!bind_fb || !bind_buffer || !store || !read)
		return px;
	bind_fb(0x8D40 /* GL_FRAMEBUFFER */, 0);
	bind_buffer(0x88EB /* GL_PIXEL_PACK_BUFFER */, 0);
	store(0x0D02 /* GL_PACK_ROW_LENGTH */, 0);
	store(0x0D05 /* GL_PACK_ALIGNMENT */, 4);
	read(0, 0, s.width, s.height, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, px.data());
	return px;
}

/**
 * Android's way in: an RGBA picture (top row first) as a GL_TEXTURE_EXTERNAL_OES texture, the kind a
 * SurfaceTexture latches, made through an EGLImage of an ordinary texture. 0 where Mesa has no way.
 */
static unsigned MakeExternal(TestScreen &s, const std::vector<uint8_t> &rgba, int width, int height)
{
	auto gen = reinterpret_cast<void (*)(int, unsigned *)>(s.get_proc("glGenTextures"));
	auto bind = reinterpret_cast<void (*)(unsigned, unsigned)>(s.get_proc("glBindTexture"));
	auto param = reinterpret_cast<void (*)(unsigned, unsigned, int)>(s.get_proc("glTexParameteri"));
	auto image = reinterpret_cast<void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *)>(s.get_proc("glTexImage2D"));
	auto store = reinterpret_cast<void (*)(unsigned, int)>(s.get_proc("glPixelStorei"));
	auto create = reinterpret_cast<void *(*)(void *, void *, unsigned, void *, const int32_t *)>(s.get_proc("eglCreateImageKHR"));
	auto target = reinterpret_cast<void (*)(unsigned, void *)>(s.get_proc("glEGLImageTargetTexture2DOES"));
	if(!gen || !bind || !param || !image || !store || !create || !target)
		return 0;
	unsigned plain = 0, external = 0;
	gen(1, &plain);
	bind(0x0DE1 /* GL_TEXTURE_2D */, plain);
	param(0x0DE1, 0x2801 /* GL_TEXTURE_MIN_FILTER */, 0x2601 /* GL_LINEAR */);
	store(0x0CF5 /* GL_UNPACK_ALIGNMENT */, 4);
	store(0x0CF2 /* GL_UNPACK_ROW_LENGTH */, 0);
	image(0x0DE1, 0, 0x8058 /* GL_RGBA8 */, width, height, 0, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, rgba.data());
	const int32_t attribs[] = { 0x3038 };
	void *egl_image = create(s.display, s.context, 0x30B1 /* EGL_GL_TEXTURE_2D_KHR */, reinterpret_cast<void *>(static_cast<uintptr_t>(plain)), attribs);
	if(!egl_image)
		return 0;
	gen(1, &external);
	bind(0x8D65 /* GL_TEXTURE_EXTERNAL_OES */, external);
	target(0x8D65, egl_image);
	bind(0x8D65, 0);
	return external;
}

/** The colour at a spot of the screen, from the top left (x and y 0 to 1). */
static std::array<int, 3> ScreenAt(const TestScreen &s, const std::vector<uint8_t> &px, double x, double y)
{
	const int col = std::min(s.width - 1, static_cast<int>(x * s.width));
	const int row = std::min(s.height - 1, static_cast<int>((1.0 - y) * s.height)); // read bottom row first
	const uint8_t *p = &px[(static_cast<size_t>(row) * s.width + col) * 4];
	return { p[0], p[1], p[2] };
}

static bool Near(const std::array<int, 3> &a, int r, int g, int b, int within = 40)
{
	const bool near = std::abs(a[0] - r) <= within && std::abs(a[1] - g) <= within && std::abs(a[2] - b) <= within;
	if(!near)
		std::printf("  %d %d %d where %d %d %d was due\n", a[0], a[1], a[2], r, g, b);
	return near;
}

/** Brightness (the mean of red, green and blue, 0 to 255). */
static double Brightness(const std::vector<uint8_t> &px)
{
	double sum = 0.0;
	for(size_t i = 0; i + 3 < px.size(); i += 4)
		sum += px[i] + px[i + 1] + px[i + 2];
	return px.empty() ? 0.0 : sum / (px.size() / 4 * 3);
}

/** How colourful (the mean of each pixel's largest minus smallest channel). */
static double Colourful(const std::vector<uint8_t> &px)
{
	double sum = 0.0;
	for(size_t i = 0; i + 3 < px.size(); i += 4)
		sum += std::max({ px[i], px[i + 1], px[i + 2] }) - std::min({ px[i], px[i + 1], px[i + 2] });
	return px.empty() ? 0.0 : sum / (px.size() / 4);
}

/** How far two pictures are apart (the mean difference of each channel, 0 to 255). */
static double Apart(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b)
{
	if(a.size() != b.size() || a.empty())
		return 0.0;
	double sum = 0.0;
	for(size_t i = 0; i + 3 < a.size(); i += 4)
		for(int c = 0; c < 3; c++)
			sum += std::abs(a[i + c] - b[i + c]);
	return sum / (a.size() / 4 * 3);
}

/** A changed setting really changes the picture: `apart` over `least`, said either way for the log. */
static bool Changes(const char *what, double apart, double least)
{
	std::printf("  %-44s %7.2f (at least %.2f)\n", what, apart, least);
	return apart >= least;
}
#endif

/**
 * The game in the live stream's pictures (ctlive.h ct_live_gl_*), drawn on Mesa's OpenGL ES as Android draws it: the
 * desktop's test (test/uprightpicture.cpp) with its numbers, the wide picture, a still, and an HDR game.
 */
static void TestLiveGame()
{
#if defined(__linux__) && !defined(__ANDROID__)
	const int W = 540, H = 960, gw = 640, gh = 360;
	TestScreen screen;
	if(!OpenScreen(screen, W, H))
	{
		CloseScreen(screen);
		std::printf("The live stream's game: no OpenGL ES here (Mesa's EGL), its drawing is not tested\n");
		CHECK(std::getenv("CTMOBILE_TEST_GL") == nullptr);
		return;
	}
	// The game: red says how far right, green how far down, blue 128
	std::vector<uint8_t> pixels(static_cast<size_t>(gw) * gh * 4);
	for(int y = 0; y < gh; y++)
		for(int x = 0; x < gw; x++)
		{
			uint8_t *p = &pixels[(static_cast<size_t>(y) * gw + x) * 4];
			p[0] = static_cast<uint8_t>(x * 255 / (gw - 1));
			p[1] = static_cast<uint8_t>(y * 255 / (gh - 1));
			p[2] = 128;
			p[3] = 255;
		}
	const unsigned texture = MakeExternal(screen, pixels, gw, gh);
	// As a SurfaceTexture's: from the bottom left to a picture whose top row is first
	const float tm[16] = { 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 1, 0, 1 };
	ct_live_gl *gl = ct_live_gl_new(screen.get_proc);
	CHECK(texture && gl);
	if(texture && gl)
	{
		auto draw = [&](const ct_live_game &g, int transfer = 1) {
			CHECK(ct_live_gl_draw(gl, texture, tm, gw, gh, transfer, &g, W, H) == 1);
			return ScreenRead(screen);
		};
		ct_live_game g;
		ct_live_game_behind(&g);
		auto d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.5, 0.5), 128, 128, 128, 4));
		CHECK(Near(ScreenAt(screen, d, 0.01, 0.01), 88, 3, 128, 4) && Near(ScreenAt(screen, d, 0.99, 0.99), 167, 252, 128, 4));
		g.fx = 0;
		d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.01, 0.5), 2, 128, 128, 4) && Near(ScreenAt(screen, d, 0.99, 0.5), 80, 128, 128, 4));
		g.fx = g.fy = 1;
		g.zoom = 2;
		d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.99, 0.99), 254, 254, 128, 4) && Near(ScreenAt(screen, d, 0.01, 0.01), 215, 129, 128, 4));
		// Below the webcams, black above
		ct_live_game_behind(&g);
		g.y = 0.4f;
		g.h = 0.6f;
		d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.5, 0.1), 0, 0, 0, 0) && Near(ScreenAt(screen, d, 0.5, 0.38), 0, 0, 0, 0));
		CHECK(Near(ScreenAt(screen, d, 0.01, 0.41), 62, 5, 128, 4) && Near(ScreenAt(screen, d, 0.99, 0.99), 194, 252, 128, 4));
		// All of it, a blurred and darker copy around
		g.h = 0.35f;
		g.whole = 1;
		g.blurred = 1;
		d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.01, 0.575), 3, 128, 128, 4) && Near(ScreenAt(screen, d, 0.99, 0.575), 252, 128, 128, 4));
		const auto above = ScreenAt(screen, d, 0.5, 0.1), under = ScreenAt(screen, d, 0.5, 0.95);
		CHECK(Near(above, 54, 11, 54, 5) && Near(under, 54, 102, 54, 5)); // 42 % of 128 and of 10 % and 95 % of 255
		int most = 0;
		for(int row = 10; row < 300; row++)
			most = std::max(most, std::abs(ScreenAt(screen, d, 0.5, (row + 0.5) / H)[1] - ScreenAt(screen, d, 0.5, (row + 1.5) / H)[1]));
		CHECK(most <= 2);
		// The wide picture's, here in an upright window: whole, black around
		ct_live_game_wide(&g);
		d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.01, 0.5), 3, 128, 128, 4) && Near(ScreenAt(screen, d, 0.5, 0.3), 0, 0, 0, 0));
		// The scenes' still: the top row first
		std::vector<uint8_t> still(640 * 360 * 4);
		CHECK(ct_live_gl_still(gl, texture, tm, gw, gh, 1, still.data(), 640, 360) == 1);
		CHECK(still[0] <= 2 && still[1] <= 2 && std::abs(still[2] - 128) <= 2 && still[(640 * 359 + 639) * 4] >= 253 && still[(640 * 359 + 639) * 4 + 1] >= 253);
		// HDR: its white (203 nits: 58 % in PQ, 75 % in HLG) is nearly the stream's, its black stays black, nothing is over
		for(const int transfer : { 16, 18 })
		{
			const int white = transfer == 16 ? 148 : 191;
			std::vector<uint8_t> hdr(static_cast<size_t>(gw) * gh * 4, 255);
			for(int y = 0; y < gh; y++)
				for(int x = 0; x < gw; x++)
					for(int c = 0; c < 3; c++)
						hdr[(static_cast<size_t>(y) * gw + x) * 4 + c] = static_cast<uint8_t>(x < gw / 3 ? 0 : x < gw * 2 / 3 ? white : 255);
			const unsigned t = MakeExternal(screen, hdr, gw, gh);
			CHECK(t && ct_live_gl_draw(gl, t, tm, gw, gh, transfer, &g, W, H) == 1);
			d = ScreenRead(screen);
			CHECK(Near(ScreenAt(screen, d, 0.1, 0.5), 0, 0, 0, 2) && Near(ScreenAt(screen, d, 0.5, 0.5), 242, 242, 242, 8)
				&& Near(ScreenAt(screen, d, 0.9, 0.5), 255, 255, 255, 3));
		}
		d = draw(g);
		CHECK(Near(ScreenAt(screen, d, 0.5, 0.5), 128, 128, 128, 4)); // and an ordinary one again
	}
	if(gl)
		ct_live_gl_free(gl);
	CloseScreen(screen);
	std::printf("The live stream's game: drawn on OpenGL ES, wide and upright, blurred behind, a still, HDR: done\n");
#endif
}

/**
 * Settings › Picture › Rendering and Your screen: when the picture goes to the screen directly, what
 * the settings add in delay, and the desktop's renderer drawing on OpenGL ES (Mesa's, on the
 * processor): each preset, the spatial shaders, the custom renderer settings, Your screen, the
 * colours, an HDR picture with its colour mapping, deinterlacing, the queue's blending and the
 * pictures in between, each shown to change the pixels as it should.
 */
static void TestRender()
{
	// Direct only while nothing asks for the renderer; the desktop's default (High quality) does
	CHECK(ct_render_direct("preset=fast\n") == 1);
	CHECK(ct_render_direct("") == 0);
	CHECK(ct_render_direct("preset=default\n") == 0);
	CHECK(ct_render_direct("preset=fast\nvsync=yes\n") == 0);
	CHECK(ct_render_direct("preset=fast\nframe_queue=yes\n") == 0);
	CHECK(ct_render_direct("preset=fast\nsmooth_motion=1\n") == 0);
	CHECK(ct_render_direct("preset=fast\ntarget_trc=3\n") == 0);
	CHECK(ct_render_direct("preset=fast\ntarget_contrast=-1\n") == 0);
	CHECK(ct_render_direct("preset=fast\ncolours=yes\nsaturation=1.6\n") == 0);
	CHECK(ct_render_direct("preset=fast\ncolours=yes\nsaturation=1\n") == 1);
	CHECK(ct_render_direct("preset=fast\ncolours=no\nsaturation=1.6\n") == 1);
	CHECK(ct_render_direct("preset=fast\nplacebo.deband=yes\nsomething_new=1\n") == 1); // Custom's own only count with Custom
	// The delay: the queue a refresh, pictures in between one more picture, vertical sync half a refresh
	CHECK(ct_render_added_delay_ms("preset=fast\n", 60, 60) == 0.0);
	CHECK(std::fabs(ct_render_added_delay_ms("frame_queue=yes\n", 60, 60) - 1000.0 / 60) < 0.01);
	CHECK(std::fabs(ct_render_added_delay_ms("smooth_motion=1\n", 30, 120) - 1000.0 / 120) < 0.01);
	CHECK(std::fabs(ct_render_added_delay_ms("smooth_motion=2\n", 30, 60) - (1000.0 / 60 + 1000.0 / 30)) < 0.01);
	CHECK(std::fabs(ct_render_added_delay_ms("vsync=yes\n", 60, 60) - 1000.0 / 120) < 0.01);
	// Where the picture goes: Fit, Stretch and Zoom (the page's zoomScale), a 16:9 picture in a square view
	{
		double b[4];
		auto is = [&](double x, double y, double w, double h) {
			const bool same = std::fabs(b[0] - x) < 0.01 && std::fabs(b[1] - y) < 0.01 && std::fabs(b[2] - w) < 0.01 && std::fabs(b[3] - h) < 0.01;
			if(!same)
				std::printf("  box %.2f %.2f %.2f %.2f where %.2f %.2f %.2f %.2f was due\n", b[0], b[1], b[2], b[3], x, y, w, h);
			return same;
		};
		ct_render_box(CT_RENDER_FIT, 0.0, 1000, 1000, 1600, 900, b);
		CHECK(is(0, 218.75, 1000, 562.5));
		ct_render_box(CT_RENDER_STRETCH, 2.0, 1000, 1000, 1600, 900, b);
		CHECK(is(0, 0, 1000, 1000));
		ct_render_box(CT_RENDER_ZOOM, 0.0, 1000, 1000, 1600, 900, b);
		CHECK(is(0, 218.75, 1000, 562.5)); // Zoom 0 is Fit
		ct_render_box(CT_RENDER_ZOOM, 1.0, 1000, 1000, 1600, 900, b);
		CHECK(is(-500, -62.5, 2000, 1125)); // twice as large, cut
		ct_render_box(CT_RENDER_ZOOM, -1.0, 1000, 1000, 1600, 900, b);
		CHECK(is(-1000.0 * 7 / 18, 0, 1000.0 * 16 / 9, 1000)); // covers the view: no black bars
		ct_render_box(CT_RENDER_ZOOM, -0.5, 1000, 1000, 1600, 900, b);
		CHECK(std::fabs(b[3] - (562.5 + 1000) / 2) < 0.01); // halfway
		ct_render_box(CT_RENDER_ZOOM, 9.0, 1000, 1000, 1600, 900, b);
		CHECK(is(-2000, -906.25, 5000, 2812.5)); // at most 5 times
		ct_render_box(CT_RENDER_FIT, 0.0, 1000, 1000, 0, 0, b);
		CHECK(is(0, 0, 1000, 1000)); // no picture yet: the whole view
	}
	// The custom renderer settings' pages for the apps: the desktop's, OpenGL ES's own note where it draws
	const std::string pages_gles = ct_render_options(1), pages_vulkan = ct_render_options(0);
	CHECK(pages_gles.find("\"key\":\"deband_threshold\"") != std::string::npos);
	CHECK(pages_gles.find("\"id\":\"colour_mapping\"") != std::string::npos && pages_gles.find("{\"seed\":{\"upscaler\":\"ewa_lanczos\"") == 0);
	CHECK(pages_gles.find("compute shaders") != std::string::npos && pages_vulkan.find("compute shaders") == std::string::npos);
	if(ct_render_available())
	{
		// Every value on them, as libplacebo takes it
		char why[600] = {};
		CHECK(ct_render_options_verify(why, sizeof(why)) > 100);
		std::printf("The renderer's pages: %s\n", why);
	}
	if(!ct_render_available())
	{
		std::printf("The renderer is not in this build (CTMOBILE_PLACEBO): its drawing is not tested\n");
		return;
	}
#if defined(__linux__) && !defined(__ANDROID__)
	const int W = 480, H = 270, SW = 320, SH = 180;
	TestScreen screen;
	if(!OpenScreen(screen, W, H))
	{
		CloseScreen(screen);
		std::printf("The renderer: no OpenGL ES here (Mesa's EGL), its drawing is not tested\n");
		CHECK(std::getenv("CTMOBILE_TEST_GL") == nullptr); // where the test is asked to draw, it must
		return;
	}
	ct_render_set_logger(RenderLog);
	ct_render *r = ct_render_new_gl(screen.get_proc, ScreenSwap, &screen);
	CHECK(r != nullptr);
	if(!r)
	{
		std::printf("The renderer: log\n%s\n", render_log.c_str());
		ct_render_set_logger(nullptr);
		CloseScreen(screen);
		return;
	}
	ct_render_screen(r, W, H, 60.0, 0, 0.0f);

	// A test picture: a smooth ramp on the left, fine lines on the right, colours all over
	std::vector<uint8_t> y(SW * SH), uv(SW * SH / 2);
	for(int row = 0; row < SH; row++)
		for(int x = 0; x < SW; x++)
			y[row * SW + x] = static_cast<uint8_t>(x < SW / 2 ? 16 + x * 219 / (SW / 2) : (x + row) % 4 < 2 ? 40 : 200);
	for(int row = 0; row < SH / 2; row++)
		for(int x = 0; x < SW / 2; x++)
		{
			uv[row * SW + x * 2] = static_cast<uint8_t>(68 + (x * 120) / (SW / 2));
			uv[row * SW + x * 2 + 1] = static_cast<uint8_t>(row < SH / 4 ? 188 : 72);
		}
	double at = 0.0;
	auto push = [&](double when) { return ct_render_push_nv12(r, y.data(), SW, uv.data(), SW, SW, SH, 8, 0, when); };
	auto shot = [&](const char *settings) {
		ct_render_set(r, settings);
		at += 0.05;
		CHECK(push(at) == 1);
		CHECK(ct_render_draw(r, at + 0.001) == 1);
		return ScreenRead(screen);
	};
	std::printf("The renderer: how far each setting moves the pixels (0 to 255)\n");

	// The presets: High quality (the desktop's default) 320x180 to 480x270 with ewa_lanczossharp, each picture as it comes
	const auto hq = shot("preset=high_quality\n");
	CHECK(ct_render_paced(r) == 0 && ct_render_vsync(r) == 0);
	CHECK(Says(r, "High quality, 320x180 to 480x270 (ewa_lanczossharp), direct, smoother motion off, vertical sync off"));
	CHECK(Brightness(hq) > 40.0 && Colourful(hq) > 20.0);
	CHECK(ScreenAt(screen, hq, 0.25, 0.2)[0] > ScreenAt(screen, hq, 0.25, 0.8)[0] + 40); // the right way up: the red top
	CHECK(ct_render_draw(r, at + 0.002) == 0); // nothing new
	CHECK(Apart(hq, shot("preset=high_quality\n")) < 0.5); // the same settings, the same picture
	const auto fast = shot("preset=fast\n");
	CHECK(Says(r, "Fast") && Says(r, "(bilinear)"));
	CHECK(Changes("Quality preset: Fast to High quality", Apart(fast, hq), 0.5));
	const auto standard = shot("preset=default\n");
	CHECK(Says(r, "Default") || Says(r, "(lanczos)"));
	CHECK(Changes("Quality preset: Default to High quality", Apart(standard, hq), 0.2));
	// The spatial presets: FSRCNNX from 1.2 times larger, FSR below
	const auto spatial = shot("preset=high_quality_spatial\n");
	CHECK(Says(r, "HQ + spatial") && Says(r, "(FSRCNNX x2 8-0-4-1)"));
	CHECK(Changes("Quality preset: HQ + spatial (FSRCNNX 8)", Apart(spatial, hq), 0.2));
	const auto advanced = shot("preset=high_quality_advanced_spatial\n");
	CHECK(Says(r, "(FSRCNNX x2 16-0-4-1)"));
	CHECK(Changes("Quality preset: advanced spatial (FSRCNNX 16)", Apart(advanced, spatial), 0.05));
	ct_render_screen(r, 352, 198, 60.0, 0, 0.0f);
	shot("preset=high_quality_spatial\n");
	CHECK(Says(r, "(FSR)"));
	ct_render_screen(r, W, H, 60.0, 0, 0.0f);

	// Custom: the desktop's names over the default preset, the shaders by name, what libplacebo refuses said
	const auto nearest = shot("preset=custom\nplacebo.upscaler=nearest\nplacebo.deband=no\nplacebo.sigmoid=no\n");
	CHECK(Says(r, "Custom") && Says(r, "(nearest)"));
	const auto lanczos = shot("preset=custom\nplacebo.upscaler=lanczos\nplacebo.deband=no\nplacebo.sigmoid=no\n");
	CHECK(Changes("Scaling: nearest to lanczos", Apart(nearest, lanczos), 0.5));
	CHECK(Changes("Sigmoidization on",
		Apart(lanczos, shot("preset=custom\nplacebo.upscaler=lanczos\nplacebo.deband=no\nplacebo.sigmoid=yes\n")), 0.02));
	CHECK(Changes("Debanding on",
		Apart(lanczos, shot("preset=custom\nplacebo.upscaler=lanczos\nplacebo.deband=yes\nplacebo.sigmoid=no\n")), 0.02));
	shot("preset=custom\nplacebo.upscaler=fsrcnnx_x2_16_0_4_1\nplacebo.plane_upscaler=fsr\n");
	CHECK(Says(r, "(FSRCNNX x2 16-0-4-1)"));
	render_log.clear();
	ct_render_set(r, "preset=custom\nplacebo.upscaler=sharpest_ever\n");
	CHECK(render_log.find("upscaler=sharpest_ever was not taken") != std::string::npos);
	ct_render_set(r, "preset=custom\nplacebo.tone_mapping=bt2390\nplacebo.gamut_mapping=softclip\nplacebo.deband_preset=default"
		"\nplacebo.peak_detect_preset=high_quality\nplacebo.color_map_preset=high_quality\nplacebo.deinterlace=yes\nplacebo.antiringing_strength=0.5\n");
	CHECK(render_log.find("custom settings taken (7)") != std::string::npos);
	shot("preset=custom\nplacebo.antiringing_strength=0.5\n");
	CHECK(Says(r, "(lanczos)")); // the default preset's upscaler

	// Your screen, by hand
	const auto linear = shot("preset=fast\ntarget_trc=3\n");
	CHECK(Says(r, "your screen set by hand"));
	CHECK(Changes("Brightness curve: linear (darker)", Brightness(fast) - Brightness(linear), 10.0));
	CHECK(Changes("Colour space: BT.2020 (less colourful)", Colourful(fast) - Colourful(shot("preset=fast\ntarget_prim=6\n")), 3.0));
	CHECK(Changes("Contrast: 100:1", Apart(fast, shot("preset=fast\ntarget_contrast=100\n")), 0.2));
	CHECK(Changes("Contrast: infinite", Apart(fast, shot("preset=fast\ntarget_contrast=-1\n")), 0.05));
	// The colours (Settings › Picture › Colours) on top
	const auto colours = shot("preset=fast\ncolours=yes\nsaturation=1.6\ntemperature=-0.4\n");
	CHECK(Says(r, "colours adjusted"));
	CHECK(Changes("Colours: saturation 1.6 (more colourful)", Colourful(colours) - Colourful(fast), 3.0));

	// Android's way in: the SurfaceTexture's picture (RGB, sampled from the decoder's YCbCr by the
	// graphics chip), made luma and chroma again so the renderer works on them as on the desktop's.
	// Red, green, blue and white quarters must come out where they were, the right way up.
	{
		std::vector<uint8_t> quarters(SW * SH * 4);
		for(int row = 0; row < SH; row++)
			for(int x = 0; x < SW; x++)
			{
				const bool top = row < SH / 2, left = x < SW / 2;
				uint8_t *p = &quarters[(static_cast<size_t>(row) * SW + x) * 4];
				p[0] = top ? (left ? 255 : 0) : (left ? 0 : 255);
				p[1] = top ? (left ? 0 : 255) : (left ? 0 : 255);
				p[2] = top ? 0 : 255;
				p[3] = 255;
			}
		const unsigned oes = MakeExternal(screen, quarters, SW, SH);
		CHECK(oes != 0);
		// A decoder's SurfaceTexture: its rows top first, so the matrix turns them over
		const float flip[16] = { 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 1, 0, 1 };
		ct_render_set(r, "preset=fast\n");
		at += 0.05;
		CHECK(ct_render_push_oes(r, oes, flip, SW, SH, at) == 1);
		CHECK(ct_render_draw(r, at + 0.001) == 1);
		const auto px = ScreenRead(screen);
		CHECK(Near(ScreenAt(screen, px, 0.25, 0.25), 255, 0, 0));
		CHECK(Near(ScreenAt(screen, px, 0.75, 0.25), 0, 255, 0));
		CHECK(Near(ScreenAt(screen, px, 0.25, 0.75), 0, 0, 255));
		CHECK(Near(ScreenAt(screen, px, 0.75, 0.75), 255, 255, 255));
		// The same through High quality, its scaler working on the luma and the chroma apart
		ct_render_set(r, "preset=high_quality\n");
		at += 0.05;
		CHECK(ct_render_push_oes(r, oes, flip, SW, SH, at) == 1);
		CHECK(ct_render_draw(r, at + 0.001) == 1);
		const auto hq_px = ScreenRead(screen);
		CHECK(Near(ScreenAt(screen, hq_px, 0.25, 0.25), 255, 0, 0) && Near(ScreenAt(screen, hq_px, 0.75, 0.75), 255, 255, 255));
		std::printf("  %-44s %d %d %d / %d %d %d\n", "SurfaceTexture: red, white quarters", ScreenAt(screen, px, 0.25, 0.25)[0],
			ScreenAt(screen, px, 0.25, 0.25)[1], ScreenAt(screen, px, 0.25, 0.25)[2], ScreenAt(screen, px, 0.75, 0.75)[0],
			ScreenAt(screen, px, 0.75, 0.75)[1], ScreenAt(screen, px, 0.75, 0.75)[2]);
	}

	// Deinterlacing: a picture of two fields, dark lines and bright ones; woven they stay, from one field they go
	std::vector<uint8_t> fields(SW * SH);
	for(int row = 0; row < SH; row++)
		std::memset(&fields[row * SW], row % 2 ? 200 : 40, SW);
	ct_video_color interlaced{};
	interlaced.primaries = 1;
	interlaced.transfer = 1;
	interlaced.matrix = 1;
	interlaced.bit_depth = 8;
	interlaced.interlaced = 1;
	ct_render_colour(r, &interlaced);
	y.swap(fields);
	const auto woven = shot("preset=custom\nplacebo.upscaler=nearest\nplacebo.deinterlace=no\n");
	CHECK(Changes("Deinterlacing on (a field's lines filled in)",
		Apart(woven, shot("preset=custom\nplacebo.upscaler=nearest\nplacebo.deinterlace=yes\n")), 5.0));
	y.swap(fields);

	// An HDR picture (PS5 HDR10, P010) on this SDR screen: tone mapped, peak detection and all
	ct_video_color hdr{};
	hdr.primaries = 9;
	hdr.transfer = 16;
	hdr.matrix = 9;
	hdr.bit_depth = 10;
	hdr.hdr = 1;
	ct_render_colour(r, &hdr);
	std::vector<uint16_t> y10(SW * SH), uv10(SW * SH / 2);
	for(size_t i = 0; i < y10.size(); i++) // up to about 1000 nits
		y10[i] = static_cast<uint16_t>((64 + (y[i] - 16) * 640 / 219) << 6);
	for(size_t i = 0; i < uv10.size(); i++)
		uv10[i] = static_cast<uint16_t>((512 + (uv[i] - 128) * 3) << 6);
	auto shot10 = [&](const char *settings, int times) {
		ct_render_set(r, settings);
		for(int i = 0; i < times; i++)
		{
			at += 0.05;
			CHECK(ct_render_push_nv12(r, y10.data(), SW * 2, uv10.data(), SW * 2, SW, SH, 10, 0, at) == 1);
			CHECK(ct_render_draw(r, at + 0.001) == 1);
		}
		return ScreenRead(screen);
	};
	const auto hdr_hq = shot10("preset=high_quality\n", 1);
	CHECK(Brightness(hdr_hq) > 30.0);
	CHECK(ct_render_output_hdr(r) == 0); // an SDR surface: fitted to SDR
	// A surface that takes HDR (PQ in BT.2020, as the app makes it): the picture goes out as HDR
	ct_render_screen(r, W, H, 60.0, 1, 1000.0f);
	const auto hdr_out = shot10("preset=high_quality\n", 1);
	CHECK(ct_render_output_hdr(r) == 1);
	CHECK(Changes("An HDR surface: PQ instead of SDR", Apart(hdr_hq, hdr_out), 2.0));
	ct_render_screen(r, W, H, 60.0, 0, 0.0f);
	shot10("preset=high_quality\n", 1);
	CHECK(ct_render_output_hdr(r) == 0);
	CHECK(Changes("Peak brightness: 1000 nits", Apart(hdr_hq, shot10("preset=high_quality\ntarget_peak=1000\n", 1)), 0.5));
	const auto clip = shot10("preset=custom\nplacebo.tone_mapping=clip\nplacebo.peak_detect=no\n", 1);
	CHECK(Changes("Colour mapping: tone mapping clip to bt2390",
		Apart(clip, shot10("preset=custom\nplacebo.tone_mapping=bt2390\nplacebo.peak_detect=no\n", 1)), 0.5));
	CHECK(Changes("Colour mapping: gamut clip to perceptual",
		Apart(shot10("preset=custom\nplacebo.gamut_mapping=clip\nplacebo.peak_detect=no\n", 1),
			shot10("preset=custom\nplacebo.gamut_mapping=perceptual\nplacebo.peak_detect=no\n", 1)), 0.05));
	// Peak detection measures with compute shaders, which libplacebo uses on desktop OpenGL and Vulkan
	// (iOS) but not on OpenGL ES (Android): there it is left out, the picture drawn all the same
	const auto measured = shot10("preset=custom\nplacebo.peak_detect=yes\n", 6);
	std::printf("  %-44s %7.2f (OpenGL ES: none, no compute shaders)\n", "Peak detection on",
		Apart(measured, shot10("preset=custom\nplacebo.peak_detect=no\n", 1)));
	ct_render_colour(r, nullptr);

	// Smoother motion › Blend pictures: black and white pictures 60 a second, 120 refreshes: some in between.
	// The frame queue alone shows each as it is.
	std::vector<uint8_t> black(SW * SH, 16), white(SW * SH, 235), grey(SW * SH / 2, 128);
	auto motion = [&](const char *settings, double from, int &drawn) {
		ct_render_screen(r, W, H, 120.0, 0, 0.0f);
		ct_render_set(r, settings);
		CHECK(ct_render_paced(r) == 1);
		int between = 0;
		drawn = 0;
		for(int i = 0; i < 24; i++)
		{
			const std::vector<uint8_t> &picture = i % 2 ? white : black;
			CHECK(ct_render_push_nv12(r, picture.data(), SW, grey.data(), SW, SW, SH, 8, 0, from + i / 60.0) == 1);
			for(int k = 0; k < 2; k++)
			{
				if(ct_render_draw(r, from + i / 60.0 + k / 120.0 + 1.0 / 240.0) != 1)
					continue;
				drawn++;
				const double b = Brightness(ScreenRead(screen));
				between += i > 4 && b > 50.0 && b < 200.0;
			}
		}
		return between;
	};
	int drawn = 0;
	const int blended = motion("preset=fast\nsmooth_motion=1\nframe_mixer=linear\n", 20.0, drawn);
	CHECK(Says(r, "frame queue, smoother motion blend pictures with linear"));
	std::printf("  %-44s %4d of %d drawn\n", "Blend pictures (linear): in between", blended, drawn);
	CHECK(blended >= 8 && drawn >= 36);
	const int queued = motion("preset=fast\nframe_queue=yes\n", 30.0, drawn);
	CHECK(Says(r, "frame queue, smoother motion off"));
	std::printf("  %-44s %4d of %d drawn\n", "Frame queue: in between", queued, drawn);
	CHECK(queued == 0 && drawn >= 18 && drawn <= 26);
	ct_render_set(r, "preset=fast\nvsync=yes\n");
	CHECK(ct_render_vsync(r) == 1 && ct_render_paced(r) == 0);

	// Smoother motion › Generate pictures: 30 pictures a second on 120 refreshes, the desktop's FrameGen in between
	render_log.clear();
	ct_render_set(r, "preset=high_quality\nsmooth_motion=2\n");
	CHECK(ct_render_paced(r) == 1);
	at = 40.0;
	int generated = 0;
	for(int i = 0; i < 30; i++)
	{
		// A ramp moving right, 4 pixels a picture
		std::vector<uint8_t> moving(SW * SH);
		for(int row = 0; row < SH; row++)
			for(int x = 0; x < SW; x++)
				moving[row * SW + x] = static_cast<uint8_t>(16 + ((x + SW * 4 - i * 4) % 64) * 3);
		CHECK(ct_render_push_nv12(r, moving.data(), SW, grey.data(), SW, SW, SH, 8, 0, at + i / 30.0) == 1);
		for(int k = 0; k < 4; k++)
			generated += ct_render_draw(r, at + i / 30.0 + k / 120.0) == 1;
	}
	std::printf("  %-44s %4d drawn for 30 pictures\n", "Generate pictures", generated);
	CHECK(render_log.find("making pictures in between") != std::string::npos);
	CHECK(render_log.find("the first picture in between drawn") != std::string::npos);
	CHECK(Says(r, "smoother motion generate pictures"));
	CHECK(generated >= 60);

	// Where the picture goes (ct_render_place): a 4:3 picture, a bright frame around a darker middle, on the 16:9 screen
	{
		const int PW = 240, PH = 180;
		std::vector<uint8_t> framed(PW * PH), neutral(PW * PH / 2, 128);
		for(int row = 0; row < PH; row++)
			for(int x = 0; x < PW; x++)
				framed[row * PW + x] = static_cast<uint8_t>(x < 20 || x >= PW - 20 || row < 20 || row >= PH - 20 ? 200 : 100);
		at = 50.0;
		auto placed = [&](int fit, double zoom) {
			ct_render_place(r, fit, zoom);
			ct_render_set(r, "preset=fast\n");
			at += 0.05;
			CHECK(ct_render_push_nv12(r, framed.data(), PW, neutral.data(), PW, PW, PH, 8, 0, at) == 1);
			CHECK(ct_render_draw(r, at + 0.001) == 1);
			return ScreenRead(screen);
		};
		auto dark = [](const std::array<int, 3> &c) { return c[0] < 30 && c[1] < 30 && c[2] < 30; };
		auto bright = [](const std::array<int, 3> &c) { return c[0] > 170 && c[1] > 170 && c[2] > 170; };
		auto middle = [](const std::array<int, 3> &c) { return c[0] > 50 && c[0] < 150 && c[1] > 50 && c[1] < 150 && c[2] > 50 && c[2] < 150; };
		const auto fit = placed(CT_RENDER_FIT, 0.0);
		CHECK(Says(r, "240x180 to 360x270"));
		CHECK(dark(ScreenAt(screen, fit, 0.05, 0.5)) && bright(ScreenAt(screen, fit, 0.15, 0.5)) && middle(ScreenAt(screen, fit, 0.5, 0.5)));
		const auto stretch = placed(CT_RENDER_STRETCH, 0.0);
		CHECK(Says(r, "240x180 to 480x270"));
		CHECK(bright(ScreenAt(screen, stretch, 0.05, 0.5)) && bright(ScreenAt(screen, stretch, 0.5, 0.02)));
		CHECK(Changes("Fit to Stretch", Apart(fit, stretch), 5.0));
		// Zoom at -1 covers the screen (the top and bottom cut), at 1 twice as large (the frame cut away)
		const auto cover = placed(CT_RENDER_ZOOM, -1.0);
		CHECK(Says(r, "240x180 to 480x360"));
		CHECK(bright(ScreenAt(screen, cover, 0.05, 0.5)) && middle(ScreenAt(screen, cover, 0.5, 0.02)));
		const auto twice = placed(CT_RENDER_ZOOM, 1.0);
		CHECK(Says(r, "240x180 to 720x540"));
		CHECK(middle(ScreenAt(screen, twice, 0.02, 0.5)) && middle(ScreenAt(screen, twice, 0.5, 0.02)));
		CHECK(Changes("Zoom: -1 to 1", Apart(cover, twice), 5.0));
		CHECK(Apart(fit, placed(CT_RENDER_ZOOM, 0.0)) < 0.5); // Zoom 0 is Fit
		// A new place is drawn at once, without waiting for the next picture
		ct_render_place(r, CT_RENDER_STRETCH, 0.0);
		CHECK(ct_render_draw(r, at + 0.002) == 1);
		CHECK(bright(ScreenAt(screen, ScreenRead(screen), 0.05, 0.5)));
		ct_render_place(r, CT_RENDER_FIT, 0.0);
	}

	// Nothing to take
	CHECK(ct_render_push_nv12(r, nullptr, 0, nullptr, 0, 0, 0, 8, 0, 99.0) == -1);
	ct_render_free(r);
	ct_render_set_logger(nullptr);
	CloseScreen(screen);
	if(failures == 0)
		std::printf("The renderer: as the desktop's\n");
	else
		std::printf("The renderer: log\n%s\n", render_log.c_str());
#else
	std::printf("The renderer's drawing is tested on Linux (Mesa's EGL)\n");
#endif
}

/** What a guest's own choices and extras do (ctguest.h), at the host. */
struct ExtrasSeen
{
	std::mutex mutex;
	std::string state, events;
	std::atomic<int> ended{-1};
	std::atomic<int> voice{0}, music{0};
	std::atomic<int> music_peak{0};
};

static ct_callbacks ExtrasCallbacks(ExtrasSeen &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<ExtrasSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.console = [](void *u, const char *json) {
		auto *s = static_cast<ExtrasSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->events += json;
		s->events += '\n';
	};
	cb.ended = [](void *u, int reason) { static_cast<ExtrasSeen *>(u)->ended = reason; };
	cb.audio = [](void *u, int stream, const int16_t *pcm, size_t frames, int channels, int) {
		auto *s = static_cast<ExtrasSeen *>(u);
		if(stream >= CT_STREAM_VOICE)
			s->voice++;
		else if(stream == CT_STREAM_MUSIC)
		{
			int peak = 0;
			for(size_t i = 0; i < frames * static_cast<size_t>(channels); i++)
				peak = std::max(peak, std::abs(static_cast<int>(pcm[i])));
			s->music_peak = peak;
			s->music++;
		}
	};
	return cb;
}

/** Consoles and game computers looked for address by address (ctsearch.h), as on iOS. */
static void SearchAddressByAddress()
{
	using namespace ctinternal;
	const auto n = [](const char *text) { return AddressNumber(text); };
	CHECK(n("192.168.1.5") == 0xc0a80105 && AddressText(0xc0a80105) == "192.168.1.5" && n("deck.local") == 0);
	const std::vector<uint32_t> home = AddressesAround(n("192.168.1.5"), 0xffffff00);
	CHECK(home.size() == 253 && home.front() == n("192.168.1.1") && home.back() == n("192.168.1.254"));
	CHECK(std::find(home.begin(), home.end(), n("192.168.1.5")) == home.end());
	// A larger network: only those near us; a small one: only its own
	const std::vector<uint32_t> large = AddressesAround(n("10.4.7.9"), 0xff000000);
	CHECK(large.size() == 255 && large.front() == n("10.4.7.0") && large.back() == n("10.4.7.255"));
	CHECK(AddressesAround(n("172.31.0.1"), 0xfffffffc) == std::vector<uint32_t>{ n("172.31.0.2") });
	// Nobody at home has these
	CHECK(AddressesAround(n("198.51.100.7"), 0xffffff00).empty() && AddressesAround(n("172.32.0.1"), 0xffffff00).empty());
	CHECK(AddressesAround(n("192.168.1.5"), 0xffffffff).empty());

	std::vector<std::pair<uint64_t, uint32_t>> asked;
	int answer = 0;
	uint64_t t = 1000;
	const uint32_t known = n("192.168.1.77");
	SearchEach search({ known }, [&] { return home; }, [&](uint32_t a) { asked.emplace_back(t, a); return answer; });
	const auto run = [&](uint64_t ms) { for(const uint64_t end = t + ms; t < end;) t += std::max<uint32_t>(search.Tick(t), 1); };
	const auto times = [&](uint32_t a) { return std::count_if(asked.begin(), asked.end(), [&](const std::pair<uint64_t, uint32_t> &x) { return x.second == a; }); };
	run(5000);
	// Who is known first and every second, everybody else once, never many at a time
	CHECK(asked.front().second == known && times(known) == 6 && times(n("192.168.1.1")) == 1 && times(n("192.168.1.254")) == 1);
	std::map<uint64_t, int> at_once;
	for(const auto &a : asked)
		at_once[a.first]++;
	CHECK(std::all_of(at_once.begin(), at_once.end(), [](const std::pair<const uint64_t, int> &x) { return x.second <= 2; }));
	CHECK(asked.back().first >= 5000 && !search.Blocked());
	// Whoever answered is asked every second too; the network again after 20 seconds
	search.Answered(n("192.168.1.20"));
	asked.clear();
	run(10000);
	CHECK(times(n("192.168.1.20")) == 10 && times(n("192.168.1.1")) == 0);
	run(10000);
	CHECK(times(n("192.168.1.1")) == 1);

	// The system lets nothing out: said soon, not the whole network tried, and one address tries on
	answer = EHOSTUNREACH;
	SearchEach closed({}, [&] { return home; }, [&](uint32_t a) { asked.emplace_back(t, a); return answer; });
	const auto run_closed = [&](uint64_t ms) { for(const uint64_t end = t + ms; t < end;) t += std::max<uint32_t>(closed.Tick(t), 1); };
	asked.clear();
	run_closed(3000);
	CHECK(closed.Blocked() && asked.size() < 15);
	// Allowed now: the whole network at once
	answer = 0;
	asked.clear();
	run_closed(4000);
	CHECK(!closed.Blocked() && times(home.front()) >= 1 && times(home.back()) == 1);
	// Addresses where nobody is say the same, but not all of them do
	SearchEach some({}, [&] { return home; }, [&](uint32_t a) { return a == home.front() ? 0 : EHOSTUNREACH; });
	for(uint64_t end = t + 60000; t < end;)
	{
		t += std::max<uint32_t>(some.Tick(t), 1);
		CHECK(!some.Blocked());
	}

	// A game computer among addresses where nobody is, asked one after the other
	GameComputerServerConfig gc;
	gc.port = 0;
	gc.info.id = RandomGameComputerId();
	gc.info.name = "Deck";
	GameComputerServer server(gc);
	std::string error;
	CHECK(server.Start(&error));
	std::vector<Address> to;
	Address a;
	for(const char *host : { "127.0.0.9", "127.0.0.8", "127.0.0.1" })
	{
		CHECK(ParseAddress(host, server.Port(), a));
		to.push_back(a);
	}
	const auto from = std::chrono::steady_clock::now();
	const std::vector<GameComputerInfo> found = FindGameComputers(to, 200, 60);
	const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count();
	CHECK(found.size() == 1 && found[0].name == "Deck" && found[0].address == "127.0.0.1" && took >= 380);
	char list[2048] = "";
	CHECK(ct_gc_find_each(("127.0.0.1:" + std::to_string(server.Port())).c_str(), 0, 300, list, sizeof(list)) == 1);
	CHECK(std::string(list).find("\"Deck\"") != std::string::npos);
	server.Stop();
}

static void PadExtras()
{
	// The stream menu's buttons, held together: once, and the D-pad as the touchpad
	ct_padfx *fx = ct_padfx_new();
	const uint32_t menu = ct_button_from_index(9) | ct_button_from_index(10) | ct_button_from_index(11) | ct_button_from_index(12);
	CHECK(menu == (CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_L3 | CT_BUTTON_R3));
	CHECK(ct_button_from_index(0) == 0 && ct_button_from_index(17) == 0);
	ct_padfx_set_menu_buttons(fx, menu);
	ct_pad in{}, out{};
	ct_touch t{};
	in.buttons = CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_L3;
	CHECK(ct_padfx_apply(fx, &in, 0, &out, &t) == 0);
	in.buttons |= CT_BUTTON_R3;
	CHECK((ct_padfx_apply(fx, &in, 10, &out, &t) & CT_PADFX_MENU) != 0);
	CHECK((ct_padfx_apply(fx, &in, 20, &out, &t) & CT_PADFX_MENU) == 0); // held on: not again
	in.buttons = 0;
	ct_padfx_apply(fx, &in, 30, &out, &t);
	// Swipe with the D-pad: L1 + R1 + D-pad up switches, then left touches the left edge and right swipes across
	ct_padfx_set_dpad_touch(fx, 30, CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_DPAD_UP);
	in.buttons = CT_BUTTON_DPAD_LEFT;
	ct_padfx_apply(fx, &in, 40, &out, &t);
	CHECK(out.buttons == CT_BUTTON_DPAD_LEFT && t.id < 0); // the D-pad as it is, at first
	in.buttons = CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_DPAD_UP;
	ct_padfx_apply(fx, &in, 50, &out, &t);
	in.buttons = 0;
	ct_padfx_apply(fx, &in, 60, &out, &t);
	ct_padfx_apply(fx, &in, 700, &out, &t); // the switch's own D-pad up touched; lifted after half a second
	CHECK(t.id < 0);
	in.buttons = CT_BUTTON_DPAD_LEFT;
	CHECK((ct_padfx_apply(fx, &in, 1000, &out, &t) & CT_PADFX_AGAIN) != 0);
	CHECK(out.buttons == 0 && t.id >= 0 && t.x == 0 && t.y == 539);
	const int finger = t.id;
	in.buttons = CT_BUTTON_DPAD_RIGHT;
	ct_padfx_apply(fx, &in, 1100, &out, &t); // ten steps of 30
	CHECK(t.id == finger && t.x == 300);
	in.buttons = 0;
	CHECK((ct_padfx_apply(fx, &in, 1200, &out, &t) & CT_PADFX_AGAIN) != 0 && t.id == finger); // stays a moment
	// Pressed again within half a second: the same finger goes on from where it is
	in.buttons = CT_BUTTON_DPAD_DOWN | CT_BUTTON_CROSS;
	ct_padfx_apply(fx, &in, 1400, &out, &t);
	ct_padfx_apply(fx, &in, 1450, &out, &t);
	CHECK(t.id == finger && t.x == 300 && t.y == 539 + 150);
	CHECK(out.buttons == CT_BUTTON_CROSS); // no D-pad for the game meanwhile, the rest as it is
	// Far down: it stops at the edge
	ct_padfx_apply(fx, &in, 9000, &out, &t);
	CHECK(t.id == finger && t.y == 1079);
	in.buttons = 0;
	ct_padfx_apply(fx, &in, 9010, &out, &t);
	ct_padfx_apply(fx, &in, 9600, &out, &t);
	CHECK(t.id < 0);
	// After the lift a new finger, at the edge of the direction pressed
	in.buttons = CT_BUTTON_DPAD_UP;
	ct_padfx_apply(fx, &in, 9700, &out, &t);
	CHECK(t.id >= 0 && t.id != finger && t.x == 959 && t.y == 0);
	// The switch again: the D-pad is the D-pad, the switch's buttons reach the game
	in.buttons = CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_DPAD_UP;
	ct_padfx_apply(fx, &in, 9800, &out, &t);
	in.buttons = CT_BUTTON_DPAD_LEFT;
	ct_padfx_apply(fx, &in, 10500, &out, &t);
	CHECK(out.buttons == CT_BUTTON_DPAD_LEFT && t.id < 0);
	// Off in the settings: nothing changes, whatever is held
	ct_padfx_set_dpad_touch(fx, 0, CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_DPAD_UP);
	in.buttons = CT_BUTTON_L1 | CT_BUTTON_R1 | CT_BUTTON_DPAD_UP;
	ct_padfx_apply(fx, &in, 10600, &out, &t);
	in.buttons = CT_BUTTON_DPAD_LEFT;
	ct_padfx_apply(fx, &in, 10700, &out, &t);
	CHECK(out.buttons == CT_BUTTON_DPAD_LEFT && t.id < 0);
	ct_padfx_free(fx);

	// The sounds: recordings by name (web/sounds/<name>.flac), the desktop's speaker test and its parts
	CHECK(std::string(ct_sound_file(CT_SOUND_SPEAKER_TEST)) == "chime");
	CHECK(std::string(ct_sound_file(CT_SOUND_TURN_SOON)) == "turn-soon");
	CHECK(std::string(ct_sound_file(CT_SOUND_TURN_NOW)) == "turn-now");
	CHECK(ct_sound_file(99) == nullptr);
	int steps[4];
	ct_sound_speaker_steps(steps);
	CHECK(steps[0] == 0 && steps[1] == 850 && steps[2] == 1700 && steps[3] == 3200);

	// The microphone's level, on the desktop's scale, and its mark
	CHECK(ct_voice_gate() == 23);
	std::vector<int16_t> quiet(960, 0), loud(960, 8000);
	CHECK(ct_voice_level(quiet.data(), quiet.size()) == 0);
	CHECK(ct_voice_level(loud.data(), loud.size()) == 79); // -12 dBFS

	// Keyboard and mouse as set in the settings: Cross on A instead of Space, the aim's options
	ct_keypad *k = ct_keypad_new();
	ct_keypad_unbind_all(k);
	ct_keypad_bind(k, 0, 0x04);
	CHECK(ct_keypad_press(k, 0x2C, 1) == CT_KEYPAD_NOTHING);
	CHECK(ct_keypad_press(k, 0x04, 1) == CT_KEYPAD_BOUND);
	ct_pad kp{};
	ct_keypad_state(k, 0, &kp);
	CHECK(kp.buttons == CT_BUTTON_CROSS);
	const double curve[4] = { 0.1, 0.2, 0.5, 0.9 };
	ct_keypad_options(k, 1, 2.0, 2.0, curve, 0.1, 30, 0.5, 0, 1, 0.4);
	ct_keypad_bind(k, 27, 0x41);
	CHECK(ct_keypad_press(k, 0x41, 1) == CT_KEYPAD_CATCH);
	ct_keypad_free(k);
}

static void GuestExtras()
{
	HostConfig hc;
	hc.port = 0;
	hc.secret = GenerateSecret();
	hc.name = "Juno";
	std::atomic<int> sleep_asked{0};
	HostCallbacks hcb;
	hcb.on_sleep_requested = [&](uint8_t, const std::string &) { sleep_asked++; };
	auto host = std::make_unique<Host>(hc, hcb);
	std::string error;
	CHECK(host->Start(&error));
	StreamInfo info;
	info.codec = VideoCodec::H264;
	info.width = 1280;
	info.height = 720;
	info.fps = 60;
	host->SetStreamInfo(info);
	const uint16_t port = host->Port();
	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = port;
	invite.secret = hc.secret;
	const std::string link = EncodeInvite(invite);

	ExtrasSeen seen;
	ct_callbacks cb = ExtrasCallbacks(seen);
	char err[256] = "";
	ct_session *s = ct_session_new(link.c_str(), "Vale", 0x77, CT_CONTROLLER_DUALSENSE, &cb, err, sizeof(err));
	CHECK(s != nullptr);
	if(!s)
		return;
	CHECK(ct_session_set_network(s, 0, "") == 1);
	// Before joining: with the controller only, left out of streams
	ct_session_set_picture_and_sound(s, 0);
	ct_session_set_no_streams(s, 1);
	CHECK(ct_session_connect(s, err, sizeof(err)) == 1);
	ct_session_start(s);
	auto guest = [&](GuestInfo &out) {
		for(const GuestInfo &g : host->Guests())
			if(g.name == "Vale")
			{
				out = g;
				return true;
			}
		return false;
	};
	GuestInfo g;
	CHECK(WaitFor([&] { return guest(g) && (g.media & kMediaNoStreams); }, 3000));
	CHECK(!(g.want & kWantVideo) && !(g.want & kWantAudio) && !(g.want & kWantMusic));
	CHECK((g.want & kWantVoice) && (g.want & kWantCams));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.state.find("\"noStreams\":true") != std::string::npos;
	}, 3000));
	// Picture and sound again; the voice chat left, the webcams of the others off
	ct_session_set_picture_and_sound(s, 1);
	ct_session_set_voice(s, 0);
	ct_session_set_cams(s, 0);
	CHECK(WaitFor([&] { return guest(g) && (g.want & kWantVideo) && (g.want & kWantMusic) && !(g.want & kWantVoice) && !(g.want & kWantCams); }, 3000));
	ct_session_set_voice(s, 1);
	ct_session_set_music_on(s, 0);
	CHECK(WaitFor([&] { return guest(g) && (g.want & kWantVoice) && !(g.want & kWantMusic); }, 3000));
	ct_session_set_music_on(s, 1);

	// The picture's numbers as the app sees them reach the host's statistics of its guests
	CHECK(WaitFor([&] {
		ct_session_set_shown_stats(s, 30.0, 4.5, 2);
		for(const GuestStatsInfo &st : host->GuestStats())
			if(st.name == "Vale" && st.have_report)
				return st.report.shown_fps_x10 == 300 && st.report.decode_x10 == 45 && st.report.frames_dropped == 2;
		return false;
	}, 5000));

	// The touchpad and the motion reach the host
	ct_pad pad{};
	pad.buttons = CT_BUTTON_TOUCHPAD;
	ct_session_set_pad(s, &pad);
	ct_touch fingers[2] = { { 5, 960, 540 }, { -1, 0, 0 } };
	ct_session_set_touches(s, fingers);
	CHECK(WaitFor([&] {
		const PadState m = host->MixedInput();
		return (m.buttons & CT_BUTTON_TOUCHPAD) && m.touches[0].id >= 0 && m.touches[0].x == 960 && m.touches[0].y == 540;
	}, 3000));
	const int8_t first_touch = host->MixedInput().touches[0].id;
	fingers[0] = { 6, 100, 100 }; // another finger: another touch
	ct_session_set_touches(s, fingers);
	CHECK(WaitFor([&] { const PadState m = host->MixedInput(); return m.touches[0].x == 100 && m.touches[0].id != first_touch; }, 3000));
	for(int i = 0; i < 40; i++)
	{
		ct_motion m{ 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, static_cast<uint64_t>(i) * 5000 };
		ct_session_set_motion(s, &m);
	}
	CHECK(WaitFor([&] {
		const PadState m = host->MixedInput();
		return std::fabs(m.gyro[0] - 0.5f) < 0.001f && std::fabs(m.accel[1] - 1.0f) < 0.001f && std::fabs(m.orient[3] - 1.0f) > 0.01f;
	}, 3000));
	ct_session_set_motion(s, nullptr);
	CHECK(WaitFor([&] { return !host->MixedInput().HasMotion(); }, 3000));

	// Disconnect controller: nothing reaches the game, nobody sees a controller of ours
	pad.buttons = CT_BUTTON_CROSS;
	ct_session_set_pad(s, &pad);
	CHECK(WaitFor([&] { return (host->MixedInput().buttons & CT_BUTTON_CROSS) != 0; }, 3000));
	ct_session_set_controller_off(s, 1);
	CHECK(WaitFor([&] { return host->MixedInput().buttons == 0 && guest(g) && g.controller == ControllerKind::None; }, 3000));
	ct_session_set_pad(s, &pad);
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	CHECK(host->MixedInput().buttons == 0);
	ct_session_set_controller_off(s, 0);
	CHECK(WaitFor([&] { return (host->MixedInput().buttons & CT_BUTTON_CROSS) && guest(g) && g.controller == ControllerKind::DualSense; }, 3000));

	// The room's music goes down while someone talks, and voices muted for us are not handed on
	int oerr = 0;
	OpusEncoder *menc = opus_encoder_create(48000, 2, OPUS_APPLICATION_AUDIO, &oerr);
	OpusEncoder *venc = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &oerr);
	std::vector<int16_t> tone(960 * 2), speech(960);
	for(size_t i = 0; i < 960; i++)
	{
		tone[2 * i] = tone[2 * i + 1] = static_cast<int16_t>(12000.0 * std::sin(i * 2 * 3.14159265 * 400 / 48000));
		speech[i] = static_cast<int16_t>(9000.0 * std::sin(i * 2 * 3.14159265 * 220 / 48000));
	}
	host->SetLocalMedia(kMediaVoice | kMediaMusic);
	auto push = [&](int frames, bool talk) {
		for(int i = 0; i < frames; i++)
		{
			uint8_t packet[1500];
			int n = opus_encode(menc, tone.data(), 960, packet, sizeof(packet));
			host->PushMusic(packet, static_cast<size_t>(n));
			if(talk)
			{
				n = opus_encode(venc, speech.data(), 960, packet, sizeof(packet));
				host->PushVoice(packet, static_cast<size_t>(n));
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
	};
	push(25, false);
	CHECK(WaitFor([&] { return seen.music > 10; }, 3000));
	const int loud_music = seen.music_peak;
	CHECK(loud_music > 6000);
	push(40, true);
	CHECK(seen.voice > 10);
	CHECK(seen.music_peak < loud_music / 2);
	ct_session_mute_player(s, 0, 1);
	push(10, true);
	const int voices = seen.voice;
	push(30, true);
	CHECK(seen.voice == voices); // muted for us
	CHECK(seen.music_peak > loud_music * 3 / 4); // and no longer lowering the music
	ct_session_mute_player(s, 0, 0);
	opus_encoder_destroy(menc);
	opus_encoder_destroy(venc);

	// The host makes a new invite: handed to us, and joining again below goes by it
	hc.secret = GenerateSecret();
	host->SetSecret(hc.secret, NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.events.find("{\"event\":\"invite\",\"invite\":\"controltogether://127.0.0.1:" + std::to_string(port) + "/"
			+ SecretToString(hc.secret) + "\"}") != std::string::npos;
	}, 5000));

	// The host gets its console back: joined again by itself, the same player, the choices kept
	ct_session_set_no_streams(s, 1);
	host->StopForReconnect();
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.events.find("{\"event\":\"rejoin\",\"state\":\"host\"}") != std::string::npos;
	}, 8000));
	CHECK(ct_session_rejoining(s) == 1);
	host.reset();
	hc.port = port;
	host = std::make_unique<Host>(hc, hcb);
	CHECK(host->Start(&error));
	host->SetStreamInfo(info);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.events.find("{\"event\":\"rejoin\",\"state\":\"back\"}") != std::string::npos;
	}, 15000));
	CHECK(seen.ended == -1);
	CHECK(ct_session_rejoining(s) == 0);
	CHECK(WaitFor([&] { return guest(g) && (g.media & kMediaNoStreams) && g.controller == ControllerKind::DualSense; }, 3000));
	// What was held goes to the new connection too
	CHECK(WaitFor([&] { return (host->MixedInput().buttons & CT_BUTTON_CROSS) != 0; }, 3000));
	char buf[512];
	CHECK(ct_session_stats_json(s, buf, sizeof(buf)) < sizeof(buf));

	// The last one out may put the console to rest; leaving with it asks the host
	host->SetGuestsMaySleep(true);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		const size_t at = seen.state.find("\"Vale\"");
		return at != std::string::npos && seen.state.find("\"maySleep\":true", at) != std::string::npos;
	}, 3000));
	ct_session_set_leave_rest(s, 1);
	ct_session_free(s);
	CHECK(WaitFor([&] { return sleep_asked > 0; }, 3000));
	host->Stop();

	// Joining again can be switched off: a host getting its console back ends the session
	auto host2 = std::make_unique<Host>(hc, hcb);
	CHECK(host2->Start(&error));
	host2->SetStreamInfo(info);
	ExtrasSeen seen2;
	ct_callbacks cb2 = ExtrasCallbacks(seen2);
	invite.secret = hc.secret;
	ct_session *s2 = ct_session_new(EncodeInvite(invite).c_str(), "Vale", 0x78, CT_CONTROLLER_NONE, &cb2, err, sizeof(err));
	CHECK(s2 && ct_session_set_network(s2, 0, "") == 1);
	ct_session_set_rejoin(s2, 0);
	CHECK(ct_session_connect(s2, err, sizeof(err)) == 1);
	ct_session_start(s2);
	CHECK(WaitFor([&] { return !host2->Guests().empty(); }, 3000));
	host2->StopForReconnect();
	CHECK(WaitFor([&] { return seen2.ended == CT_END_HOST_RECONNECTING; }, 8000));
	ct_session_free(s2);
	host2->Stop();
}

// ------------------------------------------------------------------ room controls (ctmobile.h "room controls")

/** What a host of the room controls' test hears: its state, its events, what it sent the list. */
struct ControlSeen
{
	std::mutex mutex;
	std::string state, events;
	std::vector<std::string> bodies;

	bool Says(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state.find(part) != std::string::npos;
	}
	bool Heard(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return events.find(part) != std::string::npos;
	}
	bool Sent(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		for(const std::string &b : bodies)
			if(b.find(part) != std::string::npos)
				return true;
		return false;
	}
	/** The text of "key":"…" in the state, "" without. */
	std::string Text(const std::string &key)
	{
		std::lock_guard<std::mutex> lock(mutex);
		const size_t at = state.find("\"" + key + "\":\"");
		if(at == std::string::npos)
			return std::string();
		const size_t from = at + key.size() + 4;
		return state.substr(from, state.find('"', from) - from);
	}
	/** The value of `key` in the last announcement sent to the list, its form encoding undone; "" without. */
	std::string Announced(const std::string &key)
	{
		std::lock_guard<std::mutex> lock(mutex);
		for(auto it = bodies.rbegin(); it != bodies.rend(); ++it)
		{
			if(it->find("action=announce") == std::string::npos)
				continue;
			const std::string b = "&" + *it;
			const size_t at = b.find("&" + key + "=");
			if(at == std::string::npos)
				return std::string();
			const size_t from = at + key.size() + 2;
			const std::string raw = b.substr(from, b.find('&', from) == std::string::npos ? std::string::npos : b.find('&', from) - from);
			std::string out;
			for(size_t i = 0; i < raw.size(); i++)
			{
				if(raw[i] == '%' && i + 2 < raw.size())
				{
					out += static_cast<char>(std::stoi(raw.substr(i + 1, 2), nullptr, 16));
					i += 2;
				}
				else
					out += raw[i] == '+' ? ' ' : raw[i];
			}
			return out;
		}
		return std::string();
	}
	/** How many room codes (aliases) were sent to the list. */
	size_t Codes()
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::set<std::string> aliases;
		for(const std::string &b : bodies)
		{
			if(b.find("action=code") == std::string::npos)
				continue;
			const size_t at = b.find("alias=");
			if(at != std::string::npos)
				aliases.insert(b.substr(at + 6, 64));
		}
		return aliases.size();
	}
};

/** A meeting point that takes every note: a room is listed only once it has the host's. */
static int MeetAnswers(void *answer, const std::string &url)
{
	if(url.find("psrpt_meet.php") == std::string::npos)
		return 0;
	const char *took = "psrpt-meet 1\npoll 3000\n";
	ct_http_answer(answer, 200, took, std::strlen(took));
	return 1;
}

static ct_callbacks ControlCallbacks(ControlSeen &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<ControlSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.host_event = [](void *u, const char *json) {
		auto *s = static_cast<ControlSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->events += json;
		s->events += "\n";
	};
	// A list of public rooms of our own, and a meeting point
	cb.http_post = [](void *u, void *answer, const char *url, const char *body, uint32_t) -> int {
		auto *s = static_cast<ControlSeen *>(u);
		if(std::string(url).find("psrpt_rooms.php") == std::string::npos)
			return MeetAnswers(answer, url);
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			s->bodies.push_back(body);
		}
		const char *ok = "{\"ok\":true,\"poll\":5000,\"refresh\":15000,\"preview\":20000}";
		ct_http_answer(answer, 200, ok, std::strlen(ok));
		return 1;
	};
	return cb;
}

/** A guest of the room controls' test: its state, the inputs, how it ended. */
struct GuestSeen
{
	std::mutex mutex;
	std::string state, inputs;
	std::atomic<int> ended{-1};

	bool Says(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state.find(part) != std::string::npos;
	}
	/** The buttons everybody's controllers make together, as the console gets them; -1 not yet. */
	long Combined()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return JsonNumber(inputs, "buttons");
	}
};

static ct_callbacks GuestCallbacks(GuestSeen &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<GuestSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.inputs = [](void *u, const char *json) {
		auto *s = static_cast<GuestSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->inputs = json;
	};
	cb.ended = [](void *u, int reason) { static_cast<GuestSeen *>(u)->ended = reason; };
	return cb;
}

/**
 * The desktop's player menu and room panel, from this device: let play and only watch, PS and Share,
 * Mute for everybody, Room size, Remove and block, New invite and End for everyone (the room code
 * follows), the console asleep and a friend asking to wake it, a knock, the live picture in the list,
 * the separate invites; and a friend's mouse and keyboard (and the desktop) reaching a game computer.
 */
static void RoomControls()
{
	char why[256] = "";
	ControlSeen hs;
	ct_callbacks hcb = ControlCallbacks(hs);
	ct_host *h = ct_host_new("Pocket", nullptr, 0, 7, 0, &hcb, why, sizeof(why));
	CHECK(h != nullptr);
	if(!h)
		return;
	// The Network page's settings, before sharing
	CHECK(ct_host_set_ports(h, 70000, 0) == 0);
	CHECK(ct_host_set_ports(h, 0, 0) == 1);
	ct_host_set_public_address(h, " myhome.example.org ");
	ct_host_set_upnp(h, 0);
	CHECK(ct_host_set_max_guests(h, 20) == 7); // eight with the host, without a relay
	ct_host_set_guests_may_wake(h, 1);
	ct_host_set_room(h, "{\"public\":true,\"title\":\"Controls\",\"game\":\"Puzzle\",\"lang\":\"en\",\"console\":\"ps5\"}");
	char inv[1024] = "";
	CHECK(ct_host_start(h, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	if(!inv[0])
	{
		ct_host_free(h);
		return;
	}
	CHECK(WaitFor([&] { return hs.Says("\"maxGuests\":7") && hs.Says("\"maxGuestsLimit\":7"); }, 3000));
	// The invites one by one: the address written down for friends elsewhere, this device's for the same network
	CHECK(WaitFor([&] { return hs.Text("lan").find("://127.0.0.1:") != std::string::npos; }, 3000));
	CHECK(hs.Text("internet").find("://myhome.example.org:") != std::string::npos);
	CHECK(hs.Text("ipv6").empty() || hs.Text("ipv6").find("://[") != std::string::npos);
	CHECK(std::string(inv).find("myhome.example.org") != std::string::npos); // the main invite leads there too
	// Friends here join with the one for the same network (the name written down leads nowhere in this test)
	std::snprintf(inv, sizeof(inv), "%s", hs.Text("lan").c_str());
	CHECK(hs.Says("\"guestsMayWake\":true") && hs.Says("\"systemButtons\":true") && hs.Says("\"upnp\":{\"state\":0}"));
	CHECK(WaitFor([&] { return hs.Sent("action=announce") && hs.Codes() == 1; }, 8000));
	CHECK(hs.Sent("max=8"));
	// The live picture in the list: off, the app is asked for none
	CHECK(WaitFor([&] { return hs.Says("\"previewMs\":20000"); }, 5000));
	ct_host_set_room_preview(h, 0);
	CHECK(WaitFor([&] { return hs.Says("\"previewMs\":0") && hs.Says("\"preview\":false"); }, 3000));
	ct_host_set_room_preview(h, 1);
	CHECK(WaitFor([&] { return hs.Says("\"previewMs\":20000"); }, 3000));

	// Ava plays along; what everybody presses together reaches the console with PS, until PS and Share are the host's
	GuestSeen ava, ben;
	ct_callbacks acb = GuestCallbacks(ava), bcb = GuestCallbacks(ben);
	ct_session *a = ct_session_new(inv, "Ava", 401, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	CHECK(a != nullptr);
	if(!a)
	{
		ct_host_free(h);
		return;
	}
	CHECK(ct_session_connect(a, why, sizeof(why)) == 1);
	ct_session_start(a);
	ct_session_want_inputs(a, 1);
	CHECK(WaitFor([&] { return hs.Says("\"Ava\""); }, 3000));
	// What the host wears that everybody sees: its nameplate and its entrance, each changed on its own;
	// Pop in is never worn (docs/entrances.md)
	ct_host_set_plate(h, "royal");
	ct_host_set_entrance(h, "warp");
	CHECK(WaitFor([&] { return ava.Says("\"plate\":\"royal\"") && ava.Says("\"entrance\":\"warp\""); }, 3000));
	CHECK(WaitFor([&] { return hs.Says("\"entrance\":\"warp\""); }, 3000));
	ct_host_set_plate(h, "");
	CHECK(WaitFor([&] { return !ava.Says("\"plate\":\"royal\"") && ava.Says("\"entrance\":\"warp\""); }, 3000));
	ct_host_set_entrance(h, "hello");
	CHECK(WaitFor([&] { return !ava.Says("\"entrance\":\"warp\"") && ava.Says("\"entrance\":\"\""); }, 3000));
	CHECK(!ava.Says("\"entrance\":\"hello\""));
	ct_pad pad{};
	pad.buttons = CT_BUTTON_CROSS | CT_BUTTON_PS;
	CHECK(WaitFor([&] {
		ct_session_set_pad(a, &pad);
		const long b = ava.Combined();
		return b >= 0 && (b & CT_BUTTON_CROSS) && (b & CT_BUTTON_PS);
	}, 4000));
	ct_host_set_system_buttons(h, 0);
	CHECK(WaitFor([&] { return hs.Says("\"systemButtons\":false"); }, 2000));
	CHECK(WaitFor([&] {
		ct_session_set_pad(a, &pad);
		const long b = ava.Combined();
		return b >= 0 && (b & CT_BUTTON_CROSS) && !(b & CT_BUTTON_PS);
	}, 4000));
	// Only let them watch: nothing of Ava's reaches the console; Let them play: again
	ct_host_set_can_control(h, 1, 0);
	CHECK(WaitFor([&] { return ava.Says("\"canControl\":false"); }, 3000));
	CHECK(WaitFor([&] {
		ct_session_set_pad(a, &pad);
		const long b = ava.Combined();
		return b == 0;
	}, 4000));
	ct_host_set_can_control(h, 1, 1);
	CHECK(WaitFor([&] {
		ct_session_set_pad(a, &pad);
		const long b = ava.Combined();
		return b > 0 && (b & CT_BUTTON_CROSS);
	}, 4000));
	// Mute for everybody, and mouse and keyboard: the lists say so
	ct_host_set_silenced(h, 1, 1);
	CHECK(WaitFor([&] { return hs.Says("\"silenced\":true"); }, 3000));
	ct_host_set_silenced(h, 1, 0);
	CHECK(WaitFor([&] { return hs.Says("\"silenced\":false"); }, 3000));
	ct_host_set_key_mouse_newcomers(h, 1);
	ct_host_set_key_mouse(h, 1, 1);
	CHECK(WaitFor([&] { return hs.Says("\"keyMouse\":true") && ava.Says("\"keyMouse\":true"); }, 3000));
	ct_host_set_key_mouse(h, 1, 0);

	// The console sleeps, the room stays; Ava may wake it, and asks
	ct_host_set_console_asleep(h, 1);
	CHECK(WaitFor([&] { return ava.Says("\"asleep\":true") && hs.Says("\"asleep\":true"); }, 3000));
	CHECK(WaitFor([&] { return ava.Says("\"mayWake\":true"); }, 3000));
	ct_session_wake(a);
	CHECK(WaitFor([&] { return hs.Heard("\"event\":\"wake\"") && hs.Heard("\"name\":\"Ava\""); }, 3000));
	ct_host_set_console_asleep(h, 0);
	CHECK(WaitFor([&] { return ava.Says("\"asleep\":false"); }, 3000));

	// Room size: the host and one friend; Ben is turned away until there is room
	CHECK(ct_host_set_max_guests(h, 1) == 1);
	CHECK(WaitFor([&] { return hs.Says("\"maxGuests\":1"); }, 2000));
	CHECK(WaitFor([&] { return hs.Sent("max=2"); }, 6000));
	ct_session *b = ct_session_new(inv, "Ben", 402, CT_CONTROLLER_XBOX, &bcb, why, sizeof(why));
	CHECK(b != nullptr);
	if(b)
	{
		CHECK(ct_session_connect(b, why, sizeof(why)) == 0);
		ct_session_free(b);
	}
	CHECK(ct_host_set_max_guests(h, 3) == 3);
	b = ct_session_new(inv, "Ben", 402, CT_CONTROLLER_XBOX, &bcb, why, sizeof(why));
	CHECK(b && ct_session_connect(b, why, sizeof(why)) == 1);
	if(b)
		ct_session_start(b);
	CHECK(WaitFor([&] { return hs.Says("\"Ben\""); }, 3000));
	// Remove and block: Ben is out, and stays out
	ct_host_block(h, 2);
	CHECK(WaitFor([&] { return ben.ended == CT_END_REMOVED; }, 4000));
	if(b)
		ct_session_free(b);
	CHECK(WaitFor([&] { return !hs.Says("\"name\":\"Ben\""); }, 3000));
	CHECK(hs.Says("\"removed\":[\"Ben\"]")); // the stream's last scene does not name him
	GuestSeen ben2;
	ct_callbacks b2cb = GuestCallbacks(ben2);
	ct_session *b2 = ct_session_new(inv, "Ben", 402, CT_CONTROLLER_XBOX, &b2cb, why, sizeof(why));
	CHECK(b2 && ct_session_connect(b2, why, sizeof(why)) == 0);
	if(b2)
		ct_session_free(b2);

	// New invite: Ava stays, the old invite leads nowhere, the new one works, a new room code replaces the old
	const std::string old_invite = inv;
	ct_host_new_invite(h);
	CHECK(WaitFor([&] { return !hs.Text("lan").empty() && hs.Text("lan") != old_invite; }, 3000));
	const std::string fresh = hs.Text("lan");
	CHECK(hs.Text("invite").find("myhome.example.org") != std::string::npos);
	CHECK(WaitFor([&] { return hs.Sent("action=uncode") && hs.Codes() == 2; }, 8000));
	CHECK(ava.ended < 0 && hs.Says("\"Ava\""));
	GuestSeen cleo;
	ct_callbacks ccb = GuestCallbacks(cleo);
	ct_session *c = ct_session_new(old_invite.c_str(), "Cleo", 403, CT_CONTROLLER_XBOX, &ccb, why, sizeof(why));
	CHECK(c && ct_session_connect(c, why, sizeof(why)) == 0);
	if(c)
		ct_session_free(c);
	c = ct_session_new(fresh.c_str(), "Cleo", 403, CT_CONTROLLER_XBOX, &ccb, why, sizeof(why));
	CHECK(c && ct_session_connect(c, why, sizeof(why)) == 1);
	if(c)
		ct_session_start(c);
	CHECK(WaitFor([&] { return hs.Says("\"Cleo\""); }, 3000));

	// End for everyone, new invite: both leave, the next group comes with the newest one
	ct_host_start_over(h);
	CHECK(WaitFor([&] { return ava.ended == CT_END_HOST_ENDED && cleo.ended == CT_END_HOST_ENDED; }, 5000));
	CHECK(WaitFor([&] { return !hs.Says("\"Ava\"") && !hs.Says("\"Cleo\""); }, 3000));
	CHECK(WaitFor([&] { return hs.Text("lan") != fresh; }, 3000));
	ct_session_free(a);
	if(c)
		ct_session_free(c);
	ct_host_free(h);
	CHECK(hs.Sent("action=remove"));

	// Ask to join: somebody knocks, the app hears it, and lets them in
	{
		ControlSeen ks;
		ct_callbacks kcb = ControlCallbacks(ks);
		kcb.http_post = nullptr;
		ct_host *k = ct_host_new("Door", nullptr, 0, 4, 2, &kcb, why, sizeof(why));
		char kinv[1024] = "";
		CHECK(k && ct_host_start(k, "127.0.0.1", kinv, sizeof(kinv), why, sizeof(why)) == 1);
		if(k && kinv[0])
		{
			GuestSeen dee;
			ct_callbacks dcb = GuestCallbacks(dee);
			ct_session *d = ct_session_new(kinv, "Dee", 404, CT_CONTROLLER_DUALSENSE, &dcb, why, sizeof(why));
			CHECK(d != nullptr);
			std::atomic<int> in{-1};
			std::thread t([&] {
				char w[256] = "";
				in = d ? ct_session_connect(d, w, sizeof(w)) : 0;
			});
			CHECK(WaitFor([&] { return ks.Heard("\"event\":\"knock\"") && ks.Heard("\"name\":\"Dee\""); }, 5000));
			CHECK(ks.Heard("\"more\":0"));
			std::string id;
			{
				std::lock_guard<std::mutex> lock(ks.mutex);
				const size_t at = ks.events.find("\"id\":\"");
				if(at != std::string::npos)
					id = ks.events.substr(at + 6, ks.events.find('"', at + 6) - at - 6);
			}
			ct_host_admit(k, id.c_str(), 1);
			t.join();
			CHECK(in == 1);
			if(d)
				ct_session_free(d);
			// Who gets in, changed while sharing: Join and play, nobody knocks any more
			CHECK(ks.Says("\"policy\":2"));
			ct_host_set_join_policy(k, 0);
			CHECK(WaitFor([&] { return ks.Says("\"policy\":0"); }, 2000));
			GuestSeen fay;
			ct_callbacks fcb2 = GuestCallbacks(fay);
			ct_session *f = ct_session_new(kinv, "Fay", 406, CT_CONTROLLER_DUALSENSE, &fcb2, why, sizeof(why));
			CHECK(f && ct_session_connect(f, why, sizeof(why)) == 1);
			if(f)
				ct_session_free(f);
		}
		ct_host_free(k);
	}

	// A game computer shared from here: a friend's mouse and keyboard, and the desktop, reach it
	{
		std::mutex gm;
		std::string gpin;
		std::map<GameComputerId, GcPairedApp> apps;
		std::vector<KeyMouseState> desk;
		GameComputerServer *srv = nullptr;
		GameComputerServerConfig gcfg;
		gcfg.port = 0;
		gcfg.info.id = RandomGameComputerId();
		gcfg.info.name = "den";
		gcfg.info.kind = "steammachine";
		gcfg.info.system = "linux";
		gcfg.find_app = [&](const GameComputerId &id, GcPairedApp &out) {
			std::lock_guard<std::mutex> lock(gm);
			auto it = apps.find(id);
			if(it == apps.end())
				return false;
			out = it->second;
			return true;
		};
		gcfg.open_pin = [&](const std::string &, bool &shown, uint32_t &left) {
			std::lock_guard<std::mutex> lock(gm);
			gpin = RandomGameComputerPin();
			shown = true;
			left = 300;
		};
		gcfg.take_pin_try = [&](const Address &, std::string &out, bool &) {
			std::lock_guard<std::mutex> lock(gm);
			if(gpin.empty())
				return false;
			out = gpin;
			return true;
		};
		gcfg.on_paired = [&](const GcPairedApp &app) {
			std::lock_guard<std::mutex> lock(gm);
			apps[app.id] = app;
			gpin.clear();
		};
		gcfg.on_session_request = [&](const GcPairedApp &, const GcHello &) {
			std::thread([&] {
				GcStatus st;
				st.width = 1280;
				st.height = 720;
				st.fps = 60;
				st.pads = 4;
				AudioHeader au;
				au.valid = true;
				au.channels = 2;
				au.bits = 16;
				au.rate = 48000;
				au.frame_size = 480;
				srv->AcceptSession(st, au, VideoCodec::H264);
			}).detach();
		};
		gcfg.on_desktop = [&](const KeyMouseState &state, int, int, bool gone) {
			std::lock_guard<std::mutex> lock(gm);
			if(!gone)
				desk.push_back(state);
		};
		GameComputerServer server(gcfg);
		srv = &server;
		std::string gerr;
		CHECK(server.Start(&gerr));
		const std::string where = "127.0.0.1:" + std::to_string(server.Port());
		char app_id[64] = "", pairing[512] = "";
		ct_gc_new_app_id(app_id, sizeof(app_id));
		CHECK(ct_gc_ask_pin(where.c_str(), app_id, "Phone", why, sizeof(why)) == 1);
		std::string shown;
		{
			std::lock_guard<std::mutex> lock(gm);
			shown = gpin;
		}
		CHECK(ct_gc_pair(where.c_str(), app_id, "Phone", GameComputerIdToString(gcfg.info.id).c_str(), shown.c_str(), pairing,
			sizeof(pairing), why, sizeof(why)) == 1);
		ct_gc *gc = ct_gc_new(where.c_str(), app_id, "Phone", pairing, 720, 60, nullptr, why, sizeof(why));
		CHECK(gc && ct_gc_connect(gc, why, sizeof(why)) == 1);
		ControlSeen gs;
		ct_callbacks gscb = ControlCallbacks(gs);
		gscb.http_post = nullptr;
		ct_host *g = ct_host_new("Den", nullptr, 0, 4, 0, &gscb, why, sizeof(why));
		char ginv[1024] = "";
		CHECK(g && ct_host_start(g, "127.0.0.1", ginv, sizeof(ginv), why, sizeof(why)) == 1);
		if(g && gc && ginv[0])
		{
			ct_host_share_gc(g, gc);
			ct_host_set_key_mouse_newcomers(g, 1);
			CHECK(WaitFor([&] { return gs.Says("\"keyMouseNewcomers\":true"); }, 2000));
			GuestSeen eve;
			ct_callbacks ecb = GuestCallbacks(eve);
			ct_session *e = ct_session_new(ginv, "Eve", 405, CT_CONTROLLER_XBOX, &ecb, why, sizeof(why));
			CHECK(e && ct_session_connect(e, why, sizeof(why)) == 1);
			if(e)
			{
				ct_session_start(e);
				// Nobody has them by coming in: the host lets Eve
				CHECK(WaitFor([&] { return eve.Says("\"keyMouse\":false"); }, 3000));
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
				CHECK(!eve.Says("\"keyMouse\":true"));
				ct_host_set_key_mouse(g, 1, 1);
				CHECK(WaitFor([&] { return eve.Says("\"keyMouse\":true"); }, 3000));
				// W held, the left button, the mouse moved: the game computer gets the keys and the pointer
				const uint8_t w = 0x1A;
				int moved = 0; // the movement's running total: the first only says where it starts
				CHECK(WaitFor([&] {
					moved += 100;
					ct_session_key_mouse(e, 1, moved, 0, 0, 0, &w, 1, 0, 0, 0);
					std::lock_guard<std::mutex> lock(gm);
					for(const KeyMouseState &s : desk)
						if(!s.keys.empty() && s.keys[0] == w && (s.buttons & 1) && s.x > 32768)
							return true;
					return false;
				}, 5000));
				ct_session_key_mouse(e, 0, moved, 0, 0, 0, nullptr, 0, 0, 0, 0);
				// Let them control the game computer: the pointer where it points over the picture
				ct_host_set_key_mouse(g, 1, 0);
				ct_host_set_desktop(g, 1, 1);
				CHECK(WaitFor([&] { return eve.Says("\"desktop\":true"); }, 3000));
				std::this_thread::sleep_for(std::chrono::milliseconds(600)); // the pointer rested: anybody's
				CHECK(WaitFor([&] {
					ct_session_key_mouse(e, 0, 0, 0, 0, 0, nullptr, 0, 1, 12345, 54321);
					std::lock_guard<std::mutex> lock(gm);
					for(const KeyMouseState &s : desk)
						if(s.x == 12345 && s.y == 54321)
							return true;
					return false;
				}, 5000));
				ct_session_free(e);
			}
		}
		ct_host_free(g);
		ct_gc_free(gc);
		server.Stop();
	}
}

/**
 * Closing the stream as a guest: the host's Last one out may rest it lets the last friend in ask
 * for rest ("maySleep" on their player); leaving that way, the host's app hears "sleep". Without
 * it, nothing is asked.
 */
static void GuestRests()
{
	char why[256] = "";
	ControlSeen hs;
	ct_callbacks hcb = ControlCallbacks(hs);
	ct_host *h = ct_host_new("Rest", nullptr, 0, 7, 0, &hcb, why, sizeof(why));
	CHECK(h != nullptr);
	if(!h)
		return;
	ct_host_set_network(h, 0, "off");
	char inv[1024] = "";
	CHECK(ct_host_start(h, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	GuestSeen ava, ben;
	ct_callbacks acb = GuestCallbacks(ava), bcb = GuestCallbacks(ben);
	// Not allowed: an ordinary goodbye
	ct_session *b = ct_session_new(inv, "Ben", 502, CT_CONTROLLER_XBOX, &bcb, why, sizeof(why));
	CHECK(b != nullptr);
	if(b)
	{
		CHECK(ct_session_connect(b, why, sizeof(why)) == 1);
		ct_session_start(b);
		CHECK(WaitFor([&] { return ben.Says("\"maySleep\":false"); }, 3000));
		ct_session_set_leave_rest(b, 1);
		ct_session_free(b);
		CHECK(WaitFor([&] { return !hs.Says("\"Ben\""); }, 3000));
		CHECK(!hs.Heard("\"event\":\"sleep\""));
	}
	// Allowed, and the last one in
	ct_host_set_guests_may_sleep(h, 1);
	ct_session *a = ct_session_new(inv, "Ava", 501, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	CHECK(a != nullptr);
	if(a)
	{
		CHECK(ct_session_connect(a, why, sizeof(why)) == 1);
		ct_session_start(a);
		// Her own player's maySleep (the host's own entry has one too)
		CHECK(WaitFor([&] {
			std::lock_guard<std::mutex> lock(ava.mutex);
			const size_t at = ava.state.find("\"name\":\"Ava\"");
			return at != std::string::npos && ava.state.find("\"maySleep\":true", at) == ava.state.find("\"maySleep\":", at);
		}, 3000));
		ct_session_set_leave_rest(a, 1);
		ct_session_free(a);
		CHECK(WaitFor([&] { return hs.Heard("\"event\":\"sleep\"") && hs.Heard("\"name\":\"Ava\""); }, 3000));
	}
	ct_host_free(h);
}

/** Voices heard in the Just talk test: by the host, and by the friend. */
static std::atomic<int> g_talk_host_heard{0};
static std::atomic<int> g_talk_guest_heard{0};

/**
 * Just talk, as the desktop's Host page has it: no game shared, the players talk, write and see each
 * other. A friend's state says talkOnly (what an app before it reads as a computer that sends no
 * picture yet), the host's says the source; the room goes on the list without a console, and the
 * voices go both ways.
 */
static void JustTalk()
{
	char why[256] = "";
	ControlSeen hs;
	ct_callbacks hcb = ControlCallbacks(hs);
	hcb.audio = [](void *, int stream, const int16_t *, size_t, int, int) {
		if(stream >= CT_STREAM_VOICE)
			g_talk_host_heard++;
	};
	ct_host *h = ct_host_new("Lounge", nullptr, 0, 4, 0, &hcb, why, sizeof(why));
	CHECK(h != nullptr);
	if(!h)
		return;
	ct_host_set_room(h, "{\"public\":true,\"title\":\"Before the raid\",\"game\":\"\",\"lang\":\"en\",\"console\":\"\"}");
	char inv[1024] = "";
	CHECK(ct_host_start(h, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	ct_host_share_talk(h);
	CHECK(WaitFor([&] { return hs.Says("\"source\":\"talk\""); }, 3000));
	// On the list as the desktop's: no console, no game
	CHECK(WaitFor([&] { return hs.Sent("action=announce"); }, 8000));
	CHECK(hs.Sent("title=Before%20the%20raid"));
	CHECK(!hs.Sent("console=ps") && !hs.Sent("console=pc") && !hs.Sent("gc=1"));
	CHECK(!hs.Sent("pad="));
	// The host's controller in front of the cover (docs/public-rooms.md): a free colour as it is, the
	// Xbox's own only on its shape; a bought skin with its proof and this installation's signature over
	// this room and this skin, as the list checks them (server/rooms/psrpt_rooms.php)
	ct_host_set_pad(h, 1, "PS5 (cosmic red)", "Xbox (white)", "xb", nullptr, nullptr);
	CHECK(WaitFor([&] { return hs.Announced("pad") == "{\"kind\":\"colour\",\"colour\":\"PS5 (cosmic red)\",\"own\":\"Xbox (white)\",\"shape\":\"xb\"}"; }, 8000));
	ct_host_set_pad(h, 1, "PS5", "Xbox (white)", "ds", nullptr, nullptr);
	CHECK(WaitFor([&] { return hs.Announced("pad") == "{\"kind\":\"colour\",\"colour\":\"PS5\",\"shape\":\"ds\"}"; }, 8000));
	uint8_t seed[32];
	char inst[64] = "";
	CHECK(ct_installation_new(seed, inst, sizeof(inst)) == 1);
	ct_host_set_pad(h, 2, "night-drive", "", "ds4", "psrpt-o1.payload.signature", seed);
	CHECK(WaitFor([&] { return hs.Announced("pad") == "{\"kind\":\"skin\",\"id\":\"night-drive\",\"shape\":\"ds4\"}"; }, 8000));
	CHECK(hs.Announced("pad_proof") == "psrpt-o1.payload.signature");
	{
		const std::string id = hs.Announced("id");
		std::vector<uint8_t> raw;
		CHECK(id.size() == 16 && coplay::Base64UrlDecode(hs.Announced("pad_sig"), raw) && raw.size() == 64);
		coplay::InstallationSignature sig{};
		if(raw.size() == sig.size())
			std::memcpy(sig.data(), raw.data(), sig.size());
		const std::string words = "psrpt-own1 skin in this room" + id + "night-drive";
		CHECK(coplay::CheckInstallationSignature(inst, std::vector<uint8_t>(words.begin(), words.end()), sig));
		const std::string other = "psrpt-own1 skin in this room" + id + "arcade-candy";
		CHECK(!coplay::CheckInstallationSignature(inst, std::vector<uint8_t>(other.begin(), other.end()), sig));
	}
	// A skin without a proof (a supporter's): the skin alone, the list takes it for a supporter's room
	ct_host_set_pad(h, 2, "night-drive", "", "ds", "", nullptr);
	CHECK(WaitFor([&] { return hs.Announced("pad") == "{\"kind\":\"skin\",\"id\":\"night-drive\",\"shape\":\"ds\"}"; }, 8000));
	CHECK(hs.Announced("pad_proof").empty() && hs.Announced("pad_sig").empty());
	// Not an id, none
	ct_host_set_pad(h, 2, "../x", "", "ds", "", nullptr);
	CHECK(WaitFor([&] { return hs.Announced("pad").empty() && hs.Sent("action=announce"); }, 8000));
	// There is no console to sleep
	ct_host_set_console_asleep(h, 1);
	CHECK(WaitFor([&] { return hs.Says("\"source\":\"talk\"") && hs.Says("\"asleep\":false"); }, 2000));

	GuestSeen ava;
	ct_callbacks acb = GuestCallbacks(ava);
	acb.audio = [](void *, int stream, const int16_t *, size_t, int, int) {
		if(stream >= CT_STREAM_VOICE)
			g_talk_guest_heard++;
	};
	ct_session *a = ct_session_new(inv, "Ava", 601, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	CHECK(a != nullptr);
	if(a)
	{
		CHECK(ct_session_connect(a, why, sizeof(why)) == 1);
		ct_session_start(a);
		CHECK(WaitFor([&] { return ava.Says("\"talkOnly\":true"); }, 3000));
		CHECK(WaitFor([&] { return hs.Says("\"Ava\""); }, 3000));
		// Talking both ways
		ct_session_set_mic(a, 1, 0);
		ct_host_set_mic(h, 1, 0);
		std::vector<int16_t> voice(960);
		for(size_t i = 0; i < voice.size(); i++)
			voice[i] = static_cast<int16_t>((i % 40) * 600 - 12000);
		CHECK(WaitFor([&] {
			ct_session_mic(a, voice.data(), voice.size(), 48000);
			return g_talk_host_heard > 0;
		}, 5000));
		CHECK(WaitFor([&] {
			ct_host_mic(h, voice.data(), voice.size(), 48000);
			return g_talk_guest_heard > 0;
		}, 5000));
		CHECK(ct_session_chat(a, "Hi all") != 0);
		CHECK(ct_host_chat(h, "Welcome") != 0);

		// Another source while the room stays (the room panel's Change…): this device's screen, then nothing
		// again; Ava stays in, and who controlled comes back after This device (which is Only me)
		ct_host_set_mode(h, 1);
		CHECK(WaitFor([&] { return hs.Says("\"mode\":\"turns\""); }, 2000));
		ct_host_share_device(h, 1280, 720, 30);
		CHECK(WaitFor([&] { return hs.Says("\"source\":\"device\"") && hs.Says("\"mode\":\"host\""); }, 3000));
		CHECK(WaitFor([&] { return ava.Says("\"talkOnly\":false"); }, 3000));
		ct_host_share_talk(h);
		CHECK(WaitFor([&] { return hs.Says("\"source\":\"talk\"") && ava.Says("\"talkOnly\":true"); }, 3000));
		CHECK(WaitFor([&] { return hs.Says("\"Ava\""); }, 2000));
		ct_session_free(a);
	}
	ct_host_free(h);
}

// ------------------------------------------------------------------ hosting: turns, each their own, chat

/** What a player of the turns test sees: the state, the chat and its marks, rumble. */
struct TurnSeen
{
	std::mutex mutex;
	std::string state, chat, marks;
	std::atomic<int> rumble_left{0};

	bool Has(const std::string &what, const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		const std::string &s = what == "state" ? state : what == "marks" ? marks : chat;
		return s.find(part) != std::string::npos;
	}

	std::string Get(const std::string &what)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return what == "state" ? state : what == "marks" ? marks : chat;
	}
};

static ct_callbacks TurnCallbacks(TurnSeen &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<TurnSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.chat = [](void *u, const char *json) {
		auto *s = static_cast<TurnSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->chat += json;
		s->chat += "\n";
	};
	cb.marks = [](void *u, const char *json) {
		auto *s = static_cast<TurnSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->marks = json;
	};
	cb.rumble = [](void *u, int left, int) { static_cast<TurnSeen *>(u)->rumble_left = left; };
	return cb;
}

/** The "control" object of a state. */
static std::string ControlOf(const std::string &state)
{
	const size_t at = state.find("\"control\":{");
	return at == std::string::npos ? std::string() : state.substr(at, state.find('}', at) - at + 1);
}

/** The number after "seq": in the newest chat line that has `part`. */
static long SeqOf(const std::string &chat, const std::string &part)
{
	long seq = -1;
	size_t start = 0;
	while(start < chat.size())
	{
		size_t end = chat.find('\n', start);
		if(end == std::string::npos)
			end = chat.size();
		const std::string line = chat.substr(start, end - start);
		if(line.find(part) != std::string::npos)
			seq = JsonNumber(line, "seq");
		start = end + 1;
	}
	return seq;
}

/**
 * Hosting from this device as the desktop's host: one at a time (You decide, taking turns with its
 * clock, order, pausing, more time, the host in the rotation), the chat's answers, reactions, read
 * marks and deleting both ways, the statistics of each guest, the room link's name in a text; and
 * with a game computer stand-in: each their own controller (players 2 and 3, swapping, each one's
 * motors), Steam's menus held for the host, and a friend switching its mode where the host lets them.
 */
static void HostTurnsEachChat()
{
	char out[8192];
	char why[256] = "";

	// The room link's name, as the page and the desktop read one
	CHECK(ct_room_link_name("https://play.controltogether.com/r/Nico", out, sizeof(out)) > 0 && std::string(out) == "nico");
	ct_room_link_name("r/nova-7/", out, sizeof(out));
	CHECK(std::string(out) == "nova-7");
	ct_room_link_name("https://play.gamernova.net/#r=Lena", out, sizeof(out));
	CHECK(std::string(out) == "lena");
	ct_room_link_name("https://play.controltogether.com/#abc/r/xyz", out, sizeof(out));
	CHECK(std::string(out).empty()); // a path after "#" is an invite's, not a room link
	ct_room_link_name("controltogether://203.0.113.7:9410/abc", out, sizeof(out));
	CHECK(std::string(out).empty());
	ct_room_link_name("r/a--b", out, sizeof(out));
	CHECK(std::string(out).empty());
	CHECK(ct_room_link_valid("nico") == 1 && ct_room_link_valid("-ab") == 0 && ct_room_link_valid("ab") == 0);
	ct_room_link_url("nico", out, sizeof(out));
	CHECK(std::string(out).find("/r/nico") != std::string::npos && std::string(out).rfind("https://", 0) == 0);
	ct_room_links_server(out, sizeof(out));
	CHECK(std::string(out).find("psrpt_links.php") != std::string::npos);
	ct_guest_stats_items(out, sizeof(out));
	CHECK(std::string(out).find("\"Arriving frame rate\"") != std::string::npos && std::string(out).find("\"bit\":512") != std::string::npos);

	// A room with two friends
	TurnSeen hseen, ava, ben;
	ct_callbacks hcb = TurnCallbacks(hseen);
	ct_host *hs = ct_host_new("Pocket", nullptr, 0, 4, 0, &hcb, why, sizeof(why));
	CHECK(hs != nullptr);
	char inv[1024] = "";
	CHECK(hs && ct_host_start(hs, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	if(!hs || !inv[0])
		return;
	ct_callbacks acb = TurnCallbacks(ava), bcb = TurnCallbacks(ben);
	ct_session *a = ct_session_new(inv, "Ava", 191, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	ct_session *b = ct_session_new(inv, "Ben", 192, CT_CONTROLLER_XBOX, &bcb, why, sizeof(why));
	CHECK(a && b);
	if(!a || !b)
		return;
	CHECK(ct_session_connect(a, why, sizeof(why)) == 1);
	ct_session_start(a);
	CHECK(ct_session_connect(b, why, sizeof(why)) == 1);
	ct_session_start(b);
	CHECK(WaitFor([&] { return hseen.Has("state", "\"Ava\"") && hseen.Has("state", "\"Ben\""); }, 5000));
	CHECK(WaitFor([&] { return JsonNumber(ava.Get("state"), "you") > 0 && JsonNumber(ben.Get("state"), "you") > 0; }, 3000));
	const long as = JsonNumber(ava.Get("state"), "you"), bs = JsonNumber(ben.Get("state"), "you");
	CHECK(hseen.Has("state", "\"control\":{\"policy\":\"pickup\""));
	CHECK(hseen.Has("state", "\"playable\":[0,"));
	CHECK(hseen.Has("state", "\"eachOwn\":false")); // nothing that takes several controllers

	// One at a time, You decide: the host gives Ben the controller, everybody sees it
	ct_host_set_mode(hs, 1);
	ct_host_set_turn_policy(hs, 1);
	CHECK(WaitFor([&] { return hseen.Has("state", "\"policy\":\"host\""); }, 3000));
	ct_host_give_control(hs, static_cast<int>(bs));
	CHECK(WaitFor([&] { return JsonNumber(ControlOf(hseen.Get("state")), "holder") == bs; }, 3000));
	CHECK(WaitFor([&] { return JsonNumber(ControlOf(ava.Get("state")), "holder") == bs; }, 3000));
	ct_host_set_may_pass(hs, 1);
	CHECK(WaitFor([&] { return ControlOf(ben.Get("state")).find("\"mayPass\":true") != std::string::npos; }, 3000));
	// Ben hands it to Ava
	ct_session_pass_control(b, static_cast<int>(as));
	CHECK(WaitFor([&] { return JsonNumber(ControlOf(hseen.Get("state")), "holder") == as; }, 3000));

	// Taking turns: ten minutes each, the order, the next player, a pause, five more minutes
	ct_host_set_turn_policy(hs, 2);
	ct_host_set_turn_minutes(hs, 10);
	CHECK(WaitFor([&] {
		const std::string c = ControlOf(hseen.Get("state"));
		return c.find("\"policy\":\"turns\"") != std::string::npos && JsonNumber(c, "turnMs") == 600000;
	}, 3000));
	const long holder = JsonNumber(ControlOf(hseen.Get("state")), "holder");
	const long next = JsonNumber(ControlOf(hseen.Get("state")), "next");
	CHECK(next >= 0 && next != holder);
	ct_host_next_turn(hs);
	CHECK(WaitFor([&] { return JsonNumber(ControlOf(hseen.Get("state")), "holder") == next; }, 3000));
	ct_host_pause_turns(hs, 1);
	CHECK(WaitFor([&] { return ControlOf(hseen.Get("state")).find("\"paused\":true") != std::string::npos; }, 3000));
	const long left = JsonNumber(ControlOf(hseen.Get("state")), "leftMs");
	ct_host_extend_turn(hs, 5);
	CHECK(WaitFor([&] { return JsonNumber(ControlOf(hseen.Get("state")), "leftMs") > left + 200000; }, 3000));
	ct_host_pause_turns(hs, 0);
	ct_host_set_skip_absent(hs, 1);
	CHECK(WaitFor([&] { return ControlOf(hseen.Get("state")).find("\"skipAbsent\":true") != std::string::npos; }, 3000));
	ct_host_set_host_takes_turns(hs, 0);
	CHECK(WaitFor([&] { return ControlOf(hseen.Get("state")).find("\"hostTakesTurns\":false") != std::string::npos; }, 3000));
	// The order: Ben one place earlier
	const auto order = [&] {
		const std::string c = ControlOf(hseen.Get("state"));
		const size_t at = c.find("\"order\":[");
		return at == std::string::npos ? std::string() : c.substr(at + 9, c.find(']', at) - at - 9);
	};
	const std::string before = order();
	ct_host_move_in_turns(hs, static_cast<int>(bs), -1);
	ct_host_move_in_turns(hs, static_cast<int>(bs), -1);
	CHECK(WaitFor([&] { return order() != before && order().rfind(std::to_string(bs), 0) == 0; }, 3000));
	// The host gives it to whoever it likes ("Now")
	ct_host_give_control(hs, static_cast<int>(as));
	CHECK(WaitFor([&] { return JsonNumber(ControlOf(ben.Get("state")), "holder") == as; }, 3000));
	ct_host_set_mode(hs, 0);

	// The chat both ways: an answer, reactions, read marks, deleting one's own
	CHECK(ct_session_chat(a, "Ready?") != 0);
	CHECK(WaitFor([&] { return hseen.Has("chat", "\"Ready?\""); }, 3000));
	const long ask = SeqOf(hseen.Get("chat"), "\"Ready?\"");
	CHECK(ask > 0);
	CHECK(ct_host_chat_embed(hs, "Go!", static_cast<uint32_t>(ask), "", "", "", "", nullptr, 0) != 0);
	CHECK(WaitFor([&] { return ava.Has("chat", "\"reply\":" + std::to_string(ask)) && ava.Has("chat", "\"Go!\""); }, 3000));
	const long go = SeqOf(hseen.Get("chat"), "\"Go!\"");
	ct_host_react(hs, static_cast<uint32_t>(ask), "\xF0\x9F\x91\x8D", 1);
	CHECK(WaitFor([&] { return ava.Has("marks", "\"" + std::to_string(ask) + "\":{\"\xF0\x9F\x91\x8D\":[0]"); }, 3000));
	CHECK(WaitFor([&] { return hseen.Has("marks", "\xF0\x9F\x91\x8D"); }, 3000)); // the host's own, as everybody's
	ct_session_react(b, static_cast<uint32_t>(go), "\xF0\x9F\x8E\x89", 1);
	CHECK(WaitFor([&] { return hseen.Has("marks", "\"" + std::to_string(go) + "\":{\"\xF0\x9F\x8E\x89\":[" + std::to_string(bs) + "]"); }, 3000));
	ct_host_chat_read(hs, static_cast<uint32_t>(go));
	CHECK(WaitFor([&] { return ben.Has("marks", "\"0\":" + std::to_string(go)); }, 3000));
	ct_session_chat_read(a, static_cast<uint32_t>(go));
	CHECK(WaitFor([&] { return hseen.Has("marks", "\"" + std::to_string(as) + "\":" + std::to_string(go)); }, 3000));
	ct_session_chat_delete(a, static_cast<uint32_t>(ask));
	CHECK(WaitFor([&] { return hseen.Has("marks", "\"deleted\":[" + std::to_string(ask)); }, 3000));
	ct_host_chat_delete(hs, static_cast<uint32_t>(go));
	const std::string both = "\"deleted\":[" + std::to_string(ask) + "," + std::to_string(go) + "]";
	CHECK(WaitFor([&] { return ben.Has("marks", both) && hseen.Has("marks", both); }, 3000));
	// A message of somebody else's is not the host's to delete
	CHECK(ct_session_chat(b, "Mine") != 0);
	CHECK(WaitFor([&] { return hseen.Has("chat", "\"Mine\""); }, 3000));
	const long mine = SeqOf(hseen.Get("chat"), "\"Mine\"");
	ct_host_chat_delete(hs, static_cast<uint32_t>(mine));
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(hseen.Has("marks", both));

	// Each guest's statistics: both there, how they come, their round trip once they have pinged
	CHECK(WaitFor([&] {
		ct_host_guest_stats_json(hs, CT_GUEST_DEFAULT, out, sizeof(out));
		const std::string s = out;
		return s.find("\"name\":\"Ava\"") != std::string::npos && s.find("\"name\":\"Ben\"") != std::string::npos
			&& s.find("\"routeWord\":\"direct\"") != std::string::npos && s.find("\"line\":\"direct \xC2\xB7 ") != std::string::npos;
	}, 8000));
	const size_t need = ct_host_guest_stats_json(hs, CT_GUEST_DEFAULT, nullptr, 0);
	CHECK(need > 20);
	ct_host_guest_stats_json(hs, CT_GUEST_DEFAULT, out, sizeof(out));
	CHECK(std::strlen(out) + 1 == need);
	CHECK(std::string(out).find("\"health\":") != std::string::npos && std::string(out).find("\"frameTimes\":[") != std::string::npos);

	ct_session_free(a);
	ct_session_free(b);
	ct_host_free(hs);

	// A game computer stand-in that takes four controllers and switches modes
	std::mutex gm;
	std::string gpin;
	std::map<GameComputerId, GcPairedApp> apps;
	std::vector<PadState> last_pads;
	std::atomic<int> pads_seen{0};
	std::atomic<int> mode_asked{0};
	GameComputerServer *srv = nullptr;
	GameComputerServerConfig gcfg;
	gcfg.port = 0;
	gcfg.info.id = RandomGameComputerId();
	gcfg.info.name = "steamdeck";
	gcfg.info.kind = "steamdeck";
	gcfg.info.system = "linux";
	gcfg.find_app = [&](const GameComputerId &id, GcPairedApp &o) {
		std::lock_guard<std::mutex> lock(gm);
		auto it = apps.find(id);
		if(it == apps.end())
			return false;
		o = it->second;
		return true;
	};
	gcfg.open_pin = [&](const std::string &, bool &shown, uint32_t &left_s) {
		std::lock_guard<std::mutex> lock(gm);
		gpin = RandomGameComputerPin();
		shown = true;
		left_s = 300;
	};
	gcfg.take_pin_try = [&](const Address &, std::string &o, bool &) {
		std::lock_guard<std::mutex> lock(gm);
		if(gpin.empty())
			return false;
		o = gpin;
		return true;
	};
	gcfg.on_paired = [&](const GcPairedApp &app) {
		std::lock_guard<std::mutex> lock(gm);
		apps[app.id] = app;
		gpin.clear();
	};
	GcStatus status;
	status.width = 1280;
	status.height = 800;
	status.fps = 60;
	status.title = "Whole screen";
	status.game = "Steam";
	status.pads = 4;
	status.mode = kGcModeGame;
	gcfg.on_session_request = [&](const GcPairedApp &, const GcHello &) {
		std::thread([&] {
			AudioHeader au;
			au.valid = true;
			au.channels = 2;
			au.bits = 16;
			au.rate = 48000;
			au.frame_size = 480;
			srv->AcceptSession(status, au, VideoCodec::H264);
		}).detach();
	};
	gcfg.on_pads = [&](const std::vector<PadState> &p) {
		std::lock_guard<std::mutex> lock(gm);
		last_pads = p;
		pads_seen++;
	};
	gcfg.on_mode_switch = [&](uint8_t mode) { mode_asked = mode; };
	GameComputerServer server(gcfg);
	srv = &server;
	std::string gerr;
	CHECK(server.Start(&gerr));
	const std::string where = "127.0.0.1:" + std::to_string(server.Port());
	char app_id[64] = "";
	ct_gc_new_app_id(app_id, sizeof(app_id));
	CHECK(ct_gc_ask_pin(where.c_str(), app_id, "Phone", why, sizeof(why)) == 1);
	std::string shown;
	{
		std::lock_guard<std::mutex> lock(gm);
		shown = gpin;
	}
	char pairing[512] = "";
	CHECK(ct_gc_pair(where.c_str(), app_id, "Phone", GameComputerIdToString(gcfg.info.id).c_str(), shown.c_str(), pairing, sizeof(pairing),
		why, sizeof(why)) == 1);
	ct_callbacks gcb{};
	ct_gc *gc = ct_gc_new(where.c_str(), app_id, "Phone", pairing, 720, 60, &gcb, why, sizeof(why));
	CHECK(gc != nullptr);
	if(!gc)
	{
		server.Stop();
		return;
	}
	CHECK(ct_gc_connect(gc, why, sizeof(why)) == 1);
	// The pads the game computer has now, and whether player `i` presses Cross
	const auto pads_now = [&] {
		std::lock_guard<std::mutex> lock(gm);
		return last_pads;
	};
	const auto cross = [&](size_t i) {
		const std::vector<PadState> p = pads_now();
		return i < p.size() && (p[i].buttons & CT_BUTTON_CROSS) != 0;
	};

	TurnSeen gh, cleo, dan;
	ct_callbacks ghcb = TurnCallbacks(gh);
	ct_host *ghs = ct_host_new("Phone", nullptr, 0, 4, 0, &ghcb, why, sizeof(why));
	CHECK(ghs != nullptr);
	char ginv[1024] = "";
	CHECK(ghs && ct_host_start(ghs, "127.0.0.1", ginv, sizeof(ginv), why, sizeof(why)) == 1);
	if(ghs && ginv[0])
	{
		ct_host_share_gc(ghs, gc);
		CHECK(WaitFor([&] { return gh.Has("state", "\"eachOwn\":true") && gh.Has("state", "\"gc\":{\"mode\":1,"); }, 3000));
		ct_callbacks ccb = TurnCallbacks(cleo), dcb = TurnCallbacks(dan);
		ct_session *c = ct_session_new(ginv, "Cleo", 193, CT_CONTROLLER_DUALSENSE, &ccb, why, sizeof(why));
		ct_session *d = ct_session_new(ginv, "Dan", 194, CT_CONTROLLER_XBOX, &dcb, why, sizeof(why));
		CHECK(c && d);
		if(c && d)
		{
			CHECK(ct_session_connect(c, why, sizeof(why)) == 1);
			ct_session_start(c);
			CHECK(WaitFor([&] { return gh.Has("state", "\"Cleo\""); }, 3000));
			CHECK(ct_session_connect(d, why, sizeof(why)) == 1);
			ct_session_start(d);
			CHECK(WaitFor([&] { return gh.Has("state", "\"Dan\""); }, 3000));
			CHECK(WaitFor([&] { return JsonNumber(cleo.Get("state"), "you") > 0 && JsonNumber(dan.Get("state"), "you") > 0; }, 3000));
			const long cs = JsonNumber(cleo.Get("state"), "you"), ds = JsonNumber(dan.Get("state"), "you");

			// Each their own controller: Cleo is player 2, Dan player 3; the game computer gets three controllers
			ct_host_set_mode(ghs, 3);
			CHECK(WaitFor([&] {
				return gh.Has("state", "\"playerNumbers\":{\"" + std::to_string(cs) + "\":2,\"" + std::to_string(ds) + "\":3}");
			}, 3000));
			ct_pad press{};
			press.buttons = CT_BUTTON_CROSS;
			CHECK(WaitFor([&] {
				ct_session_set_pad(d, &press);
				return cross(2) && !cross(0) && !cross(1);
			}, 4000));
			CHECK(pads_now().size() == 3);
			// Dan becomes player 2, Cleo player 3
			ct_host_set_player_number(ghs, static_cast<int>(ds), 2);
			CHECK(WaitFor([&] { return gh.Has("state", "\"" + std::to_string(ds) + "\":2"); }, 3000));
			CHECK(WaitFor([&] {
				ct_session_set_pad(d, &press);
				return cross(1) && !cross(2);
			}, 4000));
			ct_pad none{};
			ct_session_set_pad(d, &none);
			// Player 2's motors are Dan's alone
			server.SetRumble(1, 200, 100);
			CHECK(WaitFor([&] { return dan.rumble_left == 200; }, 4000));
			CHECK(cleo.rumble_left == 0);
			server.SetRumble(1, 0, 0);

			// Together again, and Steam's own menus have the input: only the host's controller reaches it
			ct_host_set_mode(ghs, 0);
			status.steam_menu = 1;
			server.SetStatus(status);
			CHECK(WaitFor([&] { return gh.Has("state", "\"steamMenu\":true"); }, 3000));
			std::this_thread::sleep_for(std::chrono::milliseconds(200));
			for(int i = 0; i < 20; i++)
			{
				ct_session_set_pad(c, &press);
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
			CHECK(!cross(0));
			// The host's own does
			CHECK(WaitFor([&] {
				ct_gc_set_pad(gc, &press, CT_CONTROLLER_DUALSENSE);
				return cross(0);
			}, 3000));
			ct_gc_set_pad(gc, &none, CT_CONTROLLER_DUALSENSE);
			CHECK(WaitFor([&] { return !cross(0); }, 3000));

			// Mode switch for guests: the friends' controllers reach Steam's menus too, and Cleo switches it to Desktop Mode
			CHECK(cleo.Has("state", "\"gcModeForGuests\":0"));
			ct_host_set_guests_switch_modes(ghs, 1);
			CHECK(WaitFor([&] { return gh.Has("state", "\"guestsSwitchModes\":true") && cleo.Has("state", "\"gcModeForGuests\":1"); }, 3000));
			CHECK(WaitFor([&] {
				ct_session_set_pad(c, &press);
				return cross(0);
			}, 3000));
			ct_session_set_pad(c, &none);
			ct_session_switch_mode(c, 2);
			CHECK(WaitFor([&] { return mode_asked == 2; }, 4000));
			CHECK(WaitFor([&] { return gh.Has("state", "Cleo switches the game computer to Desktop Mode."); }, 3000));
			// It switches: the friends see it
			status.steam_menu = 0;
			status.switching = kGcSwitchingToDesktop;
			server.SetStatus(status);
			CHECK(WaitFor([&] { return cleo.Has("state", "\"gcSwitching\":1"); }, 3000));
			ct_session_free(c);
			ct_session_free(d);
		}
		ct_host_free(ghs);
	}
	ct_gc_free(gc);
	server.Stop();
}


// ------------------------------------------------------------------ a streamer's viewer queue (docs/viewer-queue.md)

/** The queue server, the room links and the list in this process: what the host sends, and its answers. */
struct QueueRoomSeen
{
	std::mutex mutex;
	std::string state, events;
	std::vector<std::string> bodies;
	/** The line the queue server answers with (its "entries" array). */
	std::string entries = "[]";
	/** There is a meeting point, too, which nobody else asks; or where another host has the room. */
	bool meet = false;
	bool taken = false;

	bool Says(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state.find(part) != std::string::npos;
	}
	std::string State()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state;
	}
	bool Heard(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return events.find(part) != std::string::npos;
	}
	size_t Count(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return static_cast<size_t>(std::count_if(bodies.begin(), bodies.end(), [&](const std::string &b) { return b.find(part) != std::string::npos; }));
	}
	/** A field of the last body with `part` in it, its form encoding undone; "" without. */
	std::string Field(const std::string &part, const std::string &key)
	{
		std::lock_guard<std::mutex> lock(mutex);
		for(auto it = bodies.rbegin(); it != bodies.rend(); ++it)
		{
			if(it->find(part) == std::string::npos)
				continue;
			const std::string b = "&" + *it;
			const size_t at = b.find("&" + key + "=");
			if(at == std::string::npos)
				return std::string();
			const size_t from = at + key.size() + 2;
			const size_t end = b.find('&', from);
			const std::string raw = b.substr(from, end == std::string::npos ? std::string::npos : end - from);
			std::string out;
			for(size_t i = 0; i < raw.size(); i++)
			{
				if(raw[i] == '%' && i + 2 < raw.size())
				{
					out += static_cast<char>(std::stoi(raw.substr(i + 1, 2), nullptr, 16));
					i += 2;
				}
				else
					out += raw[i] == '+' ? ' ' : raw[i];
			}
			return out;
		}
		return std::string();
	}
};

static ct_callbacks QueueCallbacks(QueueRoomSeen &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<QueueRoomSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.host_event = [](void *u, const char *json) {
		auto *s = static_cast<QueueRoomSeen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->events += json;
		s->events += "\n";
	};
	cb.http_post = [](void *u, void *answer, const char *url, const char *body, uint32_t) -> int {
		auto *s = static_cast<QueueRoomSeen *>(u);
		const std::string where = url;
		std::string reply;
		{
			std::lock_guard<std::mutex> lock(s->mutex);
			if(where.find("psrpt_queue.php") != std::string::npos)
				reply = std::strstr(body, "action=close") ? "{\"ok\":true}" : "{\"ok\":true,\"poll\":1000,\"entries\":" + s->entries + "}";
			else if(where.find("psrpt_links.php") != std::string::npos)
				reply = "{\"ok\":true,\"name\":\"nova\",\"refresh\":60000}";
			else if(where.find("psrpt_rooms.php") != std::string::npos)
				reply = "{\"ok\":true,\"poll\":15000,\"refresh\":60000}";
			else if(s->meet && where.find("psrpt_meet.php") != std::string::npos)
				reply = std::string("psrpt-meet 1\npoll 1000\n") + (s->taken ? "taken 1\n" : "");
			else
				return 0; // no meeting point here
			s->bodies.push_back(body);
		}
		ct_http_answer(answer, 200, reply.data(), reply.size());
		return 1;
	};
	return cb;
}

/** A viewer's (or friend's) session of the queue's test: its state, whether it waited to be let in, how it ended. */
struct QueueGuest
{
	std::mutex mutex;
	std::string state, events;
	std::atomic<int> ended{-1};
	std::atomic<bool> waited{false};

	bool Says(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state.find(part) != std::string::npos;
	}
	/** What the console callback said (the events, one a line). */
	bool Heard(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return events.find(part) != std::string::npos;
	}
	std::string State()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return state;
	}
};

static ct_callbacks QueueGuestCallbacks(QueueGuest &seen)
{
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<QueueGuest *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.console = [](void *u, const char *json) {
		auto *s = static_cast<QueueGuest *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->events += json;
		s->events += "\n";
	};
	cb.waiting = [](void *u) { static_cast<QueueGuest *>(u)->waited = true; };
	cb.ended = [](void *u, int reason) { static_cast<QueueGuest *>(u)->ended = reason; };
	return cb;
}

/** Joins in a thread of its own, given up after `ms` (a guest that has to wait to be let in): 1 in, 0 not. */
static int JoinWithin(ct_session *s, int ms)
{
	std::atomic<int> result{-1};
	std::thread t([&] {
		char why[256] = "";
		result = ct_session_connect(s, why, sizeof(why));
	});
	if(!WaitFor([&] { return result.load() >= 0; }, ms))
		ct_session_cancel(s);
	t.join();
	return result.load();
}

/** The object of `key` ("{…}") in a JSON text, from its first "key":{; "" without. */
static std::string ObjectOf(const std::string &json, const std::string &key, size_t from = 0)
{
	const size_t at = json.find("\"" + key + "\":{", from);
	if(at == std::string::npos)
		return std::string();
	const size_t open = json.find('{', at);
	int depth = 0;
	bool text = false;
	for(size_t i = open; i < json.size(); i++)
	{
		const char c = json[i];
		if(text)
		{
			if(c == '\\')
				i++;
			else if(c == '"')
				text = false;
			continue;
		}
		if(c == '"')
			text = true;
		else if(c == '{')
			depth++;
		else if(c == '}' && --depth == 0)
			return json.substr(open, i - open + 1);
	}
	return std::string();
}

/** A string after "key":" in a JSON text, "" without. */
static std::string TextOf(const std::string &json, const std::string &key)
{
	const size_t at = json.find("\"" + key + "\":\"");
	if(at == std::string::npos)
		return std::string();
	const size_t from = at + key.size() + 4;
	return json.substr(from, json.find('"', from) - from);
}

/** The player object of `slot` in a host's state. */
static std::string PlayerOf(const std::string &state, long slot)
{
	const size_t at = state.find("{\"slot\":" + std::to_string(slot) + ",");
	return at == std::string::npos ? std::string() : state.substr(at, state.find('}', state.find("\"look\":{", at) + 8) - at + 1);
}

/**
 * The viewer queue on a phone that hosts: the server's line read with the scanner, the state's keys
 * off and on, the player menu's webcam and chat, a viewer called with a ticket that lets it in past
 * Ask to join (one without knocks, a wrong one is refused), its rights, Round over ending its turn,
 * the room link leading to the queue, and the server forgetting it.
 */
static void ViewerQueueHosting()
{
	// The scanner: flat entries in any order of keys, escapes, other keys and nested values passed over
	const std::vector<coplay::QueueSeen> none = ctqueue::ScanEntries("");
	CHECK(none.empty());
	CHECK(ctqueue::ScanEntries("{\"ok\":true,\"entries\":5}").empty());
	CHECK(ctqueue::ScanEntries("{\"ok\":true,\"entries\":[{\"id\":\"a\"").empty());
	const std::vector<coplay::QueueSeen> line = ctqueue::ScanEntries(
		"{\"ok\":true, \"poll\":2000, \"x\":{\"entries\":[]}, \"entries\": [ {\"id\":\"0123456789abcdef\",\"code\":\"K7P2\","
		"\"name\":\"Ann \\\"A\\\" \\u00e9 }{\",\"kind\":\"phone\",\"ready\":true,\"joined\":12,\"age\":0},"
		"{\"name\":\"Bo\",\"extra\":{\"a\":[1,{\"b\":\"]\"}]},\"ready\":false,\"kind\":\"app\",\"code\":\"Q8RT\",\"id\":\"fedcba9876543210\"},"
		"{\"code\":\"NOID\"} ] }");
	CHECK(line.size() == 2);
	if(line.size() == 2)
	{
		CHECK(line[0].id == "0123456789abcdef" && line[0].code == "K7P2" && line[0].kind == "phone" && line[0].ready);
		CHECK(line[0].name == "Ann \"A\" \xC3\xA9 }{");
		CHECK(line[1].id == "fedcba9876543210" && line[1].name == "Bo" && line[1].code == "Q8RT" && !line[1].ready && line[1].kind == "app");
	}
	CHECK(ctqueue::ServerUrl().find("psrpt_queue.php") != std::string::npos);

	char why[256] = "";
	QueueRoomSeen hs;
	ct_callbacks hcb = QueueCallbacks(hs);
	ct_host *h = ct_host_new("Nova", nullptr, 0, 7, 0, &hcb, why, sizeof(why));
	CHECK(h != nullptr);
	if(!h)
		return;
	// How it works, given before it is on (the app keeps it)
	ct_host_queue_set(h, "{\"seats\":2,\"turnMinutes\":0,\"skipAbsent\":true,\"mic\":false,\"camera\":false,\"chat\":true}");
	ct_host_set_supporter(h, "a-supporter-key");
	ct_host_set_room(h, "{\"public\":false,\"title\":\"Racing night\",\"game\":\"Kart\"}");
	char inv[1024] = "";
	CHECK(ct_host_start(h, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	if(!inv[0])
	{
		ct_host_free(h);
		return;
	}
	// Off: every key, and why it cannot be on (no relay here)
	CHECK(WaitFor([&] { return hs.Says("\"queue\":{\"on\":false"); }, 3000));
	{
		const std::string q = ObjectOf(hs.State(), "queue");
		for(const char *key : { "on", "id", "link", "roomLink", "error", "reached", "seats", "turnMinutes", "subscribersFirst", "skipAbsent",
				"twitchOnly", "open", "mic", "camera", "chat", "round", "roundStartedAgo", "roundLeft", "playing", "line", "allowed", "why", "seatsMost" })
			CHECK(q.find(std::string("\"") + key + "\":") != std::string::npos);
		CHECK(q.find("\"seats\":2,") != std::string::npos && q.find("\"allowed\":false") != std::string::npos);
		CHECK(q.find("\"seatsMost\":7,") != std::string::npos && q.find("needs a relay") != std::string::npos);
		CHECK(q.find("\"managerSlot\":0,\"managerName\":\"\",\"chatOf\":\"\",\"chatRead\":false}") != std::string::npos);
		CHECK(q.find("\"chat\":true") != std::string::npos && q.find("\"camera\":false") != std::string::npos);
	}
	ct_host_queue_on(h, 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	CHECK(hs.Says("\"queue\":{\"on\":false") && hs.Count("psrpt_queue.php") == 0 && hs.Count("action=open") == 0);

	// A friend in the room: the player menu's webcam and chat (in every room), told to the friend
	QueueGuest ava;
	ct_callbacks acb = QueueGuestCallbacks(ava);
	ct_session *a = ct_session_new(inv, "Ava", 701, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	CHECK(a && ct_session_connect(a, why, sizeof(why)) == 1);
	if(!a)
	{
		ct_host_free(h);
		return;
	}
	ct_session_start(a);
	CHECK(WaitFor([&] { return JsonNumber(ava.State(), "you") > 0; }, 3000));
	const long as = JsonNumber(ava.State(), "you");
	CHECK(WaitFor([&] { return PlayerOf(hs.State(), as).find("\"camBlocked\":false,\"chatBlocked\":false,\"fromQueue\":false") != std::string::npos; }, 3000));
	CHECK(ava.Says("\"rights\":{\"camera\":true,\"chat\":true,\"queue\":false}"));
	ct_host_set_cam_blocked(h, static_cast<int>(as), 1);
	CHECK(WaitFor([&] { return ava.Says("\"rights\":{\"camera\":false,\"chat\":true,\"queue\":false}"); }, 3000));
	CHECK(WaitFor([&] { return PlayerOf(hs.State(), as).find("\"camBlocked\":true,\"chatBlocked\":false") != std::string::npos; }, 3000));
	ct_host_set_chat_blocked(h, static_cast<int>(as), 1);
	CHECK(WaitFor([&] { return ava.Says("\"rights\":{\"camera\":false,\"chat\":false,\"queue\":false}"); }, 3000));
	ct_host_set_cam_blocked(h, static_cast<int>(as), 0);
	ct_host_set_chat_blocked(h, static_cast<int>(as), 0);
	CHECK(WaitFor([&] { return ava.Says("\"rights\":{\"camera\":true,\"chat\":true,\"queue\":false}"); }, 3000));
	CHECK(WaitFor([&] { return PlayerOf(hs.State(), as).find("\"camBlocked\":false,\"chatBlocked\":false") != std::string::npos; }, 3000));

	// The room link leads here, with the room's invite
	ct_host_set_room_link(h, "nova", "Nova");
	CHECK(WaitFor([&] { return hs.Count("psrpt_links.php") > 0 || hs.Count("action=set&name=nova") > 0; }, 5000));
	CHECK(WaitFor([&] { return !hs.Field("action=set&name=nova", "invite").empty(); }, 5000));
	CHECK(hs.Field("action=set&name=nova", "queue").empty());

	// On (this test has no relay: allowed as with one), people in line, with Ask to join
	ct_host_set_join_policy(h, 2);
	ctqueue::AllowWithoutRelay(ctinternal::HostQueue(h));
	{
		std::lock_guard<std::mutex> lock(hs.mutex);
		hs.entries = "[{\"id\":\"e1e1e1e1e1e1e1e1\",\"code\":\"K7P2\",\"name\":\"Bea\",\"kind\":\"phone\",\"ready\":true,\"joined\":1,\"age\":0},"
			"{\"id\":\"e2e2e2e2e2e2e2e2\",\"code\":\"Q8RT\",\"name\":\"Cy\",\"kind\":\"app\",\"ready\":false,\"joined\":2,\"age\":0},"
			"{\"id\":\"e3e3e3e3e3e3e3e3\",\"code\":\"M4XZ\",\"name\":\"Di\",\"kind\":\"browser\",\"ready\":true,\"joined\":3,\"age\":0}]";
	}
	ct_host_queue_on(h, 1);
	CHECK(WaitFor([&] { return hs.Says("\"queue\":{\"on\":true"); }, 3000));
	const std::string qid = TextOf(ObjectOf(hs.State(), "queue"), "id");
	CHECK(qid.size() == 16);
	CHECK(WaitFor([&] { return hs.Count("action=open") == 1 && hs.Field("action=open", "queue") == qid; }, 5000));
	CHECK(hs.Field("action=open", "token").size() == 32);
	// The room link leads to the queue now: no invite, the queue's id
	CHECK(WaitFor([&] { return hs.Field("action=set&name=nova", "queue") == qid; }, 5000));
	CHECK(hs.Field("action=set&name=nova", "invite").empty() && hs.Field("action=set&name=nova", "web").empty());
	CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"link\":\"https://play.controltogether.com/r/nova\",\"roomLink\":true") != std::string::npos; }, 5000));
	// Two at once: the first two are called with a ticket and the invite, the third waits as next... in line
	std::string word;
	CHECK(WaitFor([&] {
		word = hs.Field("action=sync", "state");
		return word.find("\"e1e1e1e1e1e1e1e1\":{\"p\":0,\"s\":\"called\"") != std::string::npos
			&& word.find("\"e2e2e2e2e2e2e2e2\":{\"p\":0,\"s\":\"called\"") != std::string::npos;
	}, 6000));
	CHECK(word.find("\"chat\":false") != std::string::npos); // phones read no Twitch chat: the pages show no code
	CHECK(word.find("\"title\":\"Kart\"") != std::string::npos && word.find("\"host\":\"Nova\"") != std::string::npos);
	CHECK(word.find("\"seats\":2") != std::string::npos && word.find("\"count\":1") != std::string::npos);
	CHECK(word.find("\"e3e3e3e3e3e3e3e3\":{\"p\":1,\"s\":\"next\"") != std::string::npos);
	const std::string bea = ObjectOf(word, "e1e1e1e1e1e1e1e1");
	const std::string ticket = TextOf(bea, "t");
	CHECK(ticket.size() == 32 && !TextOf(bea, "i").empty() && TextOf(bea, "r") == "--h");
	CHECK(WaitFor([&] {
		const std::string q = ObjectOf(hs.State(), "queue");
		return q.find("\"playing\":[{\"id\":\"e1e1e1e1e1e1e1e1\",\"name\":\"Bea\",\"code\":\"K7P2\",\"kind\":\"phone\"") != std::string::npos
			&& q.find("\"line\":[{\"id\":\"e3e3e3e3e3e3e3e3\"") != std::string::npos;
	}, 3000));

	// Somebody without a ticket knocks (Ask to join); a ticket this host does not hold is refused
	QueueGuest cleo, dan;
	ct_callbacks ccb = QueueGuestCallbacks(cleo), dcb = QueueGuestCallbacks(dan);
	ct_session *c = ct_session_new(inv, "Cleo", 703, CT_CONTROLLER_DUALSENSE, &ccb, why, sizeof(why));
	ct_session *d = ct_session_new(inv, "Dan", 704, CT_CONTROLLER_DUALSENSE, &dcb, why, sizeof(why));
	CHECK(c && d);
	if(c && d)
	{
		ct_session_set_ticket(d, "0000000000000000ffffffffffffffff");
		CHECK(JoinWithin(c, 2500) == 0);
		CHECK(cleo.waited && hs.Heard("\"name\":\"Cleo\""));
		CHECK(JoinWithin(d, 6000) == 0);
		CHECK(!dan.waited);
	}
	if(c)
		ct_session_free(c);
	if(d)
		ct_session_free(d);

	// Bea comes in with her ticket, past Ask to join, with what everybody from the queue gets
	QueueGuest beaSeen;
	ct_callbacks bcb = QueueGuestCallbacks(beaSeen);
	ct_session *b = ct_session_new(inv, "Bea", 702, CT_CONTROLLER_DUALSENSE, &bcb, why, sizeof(why));
	CHECK(b != nullptr);
	if(b)
	{
		ct_session_set_ticket(b, ticket.c_str());
		CHECK(JoinWithin(b, 6000) == 1);
		CHECK(!beaSeen.waited);
		ct_session_start(b);
		CHECK(WaitFor([&] { return beaSeen.Says("\"rights\":{\"camera\":false,\"chat\":true,\"queue\":true}"); }, 3000));
		CHECK(WaitFor([&] { return JsonNumber(beaSeen.State(), "you") > 0; }, 3000));
		const long bs = JsonNumber(beaSeen.State(), "you");
		CHECK(WaitFor([&] {
			const std::string p = PlayerOf(hs.State(), bs);
			return p.find("\"silenced\":true") != std::string::npos && p.find("\"camBlocked\":true,\"chatBlocked\":false,\"fromQueue\":true") != std::string::npos;
		}, 3000));
		CHECK(WaitFor([&] {
			const std::string q = ObjectOf(hs.State(), "queue");
			return q.find("\"state\":\"playing\",\"place\":0,\"slot\":" + std::to_string(bs) + ",\"away\":false") != std::string::npos;
		}, 4000));
		CHECK(WaitFor([&] { return hs.Field("action=sync", "state").find("\"e1e1e1e1e1e1e1e1\":{\"p\":0,\"s\":\"playing\"") != std::string::npos; }, 5000));
		// Her webcam, changed for her alone
		ct_host_queue_own(h, "e1e1e1e1e1e1e1e1", 1, 1);
		CHECK(WaitFor([&] { return beaSeen.Says("\"rights\":{\"camera\":true,\"chat\":true,\"queue\":true}"); }, 3000));
		CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"camera\":true,\"chat\":true,\"ownMic\":false,\"ownCamera\":true") != std::string::npos; }, 3000));
		// For everybody from the queue: the chat off replaces nothing of hers but the chat
		ct_host_queue_set(h, "{\"chat\":false}");
		CHECK(WaitFor([&] { return beaSeen.Says("\"rights\":{\"camera\":true,\"chat\":false,\"queue\":true}"); }, 3000));
		CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"chat\":false,\"round\":1") != std::string::npos; }, 3000));
		ct_host_queue_set(h, "{\"chat\":true}");
		// Round over: her turn is over (never joined again by itself), the next ones are called
		ct_host_queue_round_over(h);
		CHECK(WaitFor([&] { return beaSeen.ended == CT_END_TURN_OVER; }, 4000));
		CHECK(WaitFor([&] {
			const std::string w = hs.Field("action=sync", "state");
			return w.find("\"e1e1e1e1e1e1e1e1\":{\"p\":0,\"s\":\"done\"") != std::string::npos
				&& w.find("\"e3e3e3e3e3e3e3e3\":{\"p\":0,\"s\":\"called\"") != std::string::npos && w.find("\"round\":2") != std::string::npos;
		}, 5000));
		CHECK(WaitFor([&] { return PlayerOf(hs.State(), bs).empty(); }, 3000));
		ct_session_free(b);
	}
	// A viewer taken out of the line
	ct_host_queue_remove(h, "e3e3e3e3e3e3e3e3");
	CHECK(WaitFor([&] { return hs.Field("action=sync", "state").find("\"e3e3e3e3e3e3e3e3\":{\"p\":0,\"s\":\"removed\"") != std::string::npos; }, 5000));

	// Off: the server forgets it, the room link leads to the room again
	ct_host_set_join_policy(h, 0);
	ct_host_queue_on(h, 0);
	CHECK(WaitFor([&] { return hs.Count("action=close") == 1 && hs.Field("action=close", "queue") == qid; }, 5000));
	CHECK(WaitFor([&] { return hs.Says("\"queue\":{\"on\":false,\"id\":\"\""); }, 3000));
	CHECK(WaitFor([&] { return !hs.Field("action=set&name=nova", "invite").empty() && hs.Field("action=set&name=nova", "queue").empty(); }, 5000));
	// The room has a new invite: who is in is handed it, the one the viewers had leads in no more, however open the door
	CHECK(WaitFor([&] { return hs.Says("The viewer queue is off, so there is a new invite") && hs.Says("your room link leads to your room again"); }, 3000));
	const std::string fresh = TextOf(hs.State(), "invite");
	CHECK(!fresh.empty() && fresh != inv);
	const std::string fresh_key = fresh.substr(fresh.rfind('/') + 1, 22);
	CHECK(WaitFor([&] { return hs.Field("action=set&name=nova", "invite").find(fresh_key) != std::string::npos; }, 5000));
	CHECK(WaitFor([&] { return ava.Heard("{\"event\":\"invite\",\"invite\":"); }, 5000));
	for(const bool with_new : { false, true })
	{
		QueueGuest late;
		ct_callbacks lcb = QueueGuestCallbacks(late);
		ct_session *l = ct_session_new(with_new ? fresh.c_str() : inv, "Late", 705, CT_CONTROLLER_DUALSENSE, &lcb, why, sizeof(why));
		CHECK(l && JoinWithin(l, 2500) == (with_new ? 1 : 0));
		CHECK(!late.waited);
		if(l)
			ct_session_free(l);
	}
	// On again, and the host stops: the queue is closed before the room goes
	ct_host_queue_on(h, 1);
	CHECK(WaitFor([&] { return hs.Count("action=open") == 2; }, 5000));
	const std::string qid2 = TextOf(ObjectOf(hs.State(), "queue"), "id");
	CHECK(qid2.size() == 16 && qid2 != qid);
	ct_session_free(a);
	ct_host_free(h);
	CHECK(hs.Count("action=close") == 2 && hs.Field("action=close", "queue") == qid2);
}

/** Whether the player of `slot` in a state (a host's or a guest's) runs the viewer queue: 1, 0, or -1 without it. */
static int RunsQueue(const std::string &state, long slot)
{
	const size_t at = state.find("{\"slot\":" + std::to_string(slot) + ",");
	if(at == std::string::npos)
		return -1;
	const size_t r = state.find("\"runsQueue\":", at);
	if(r == std::string::npos)
		return -1;
	return state.compare(r + 12, 4, "true") == 0 ? 1 : 0;
}

/**
 * A guest runs the viewer queue (ctroom.h ct_host_queue_manager, docs/viewer-queue.md "A guest runs the queue"):
 * the guest's side of the host's state (RemoteJson: QueueNow's on and allowed, the clocks counted on) and a press
 * of Settings (SettingsControl); then a phone that hosts hands its queue to a phone guest, who hears it, sees the
 * queue as its window shows it and whose presses act as the host's own, while another guest's do not (nor a
 * raw client's); a desktop app in that place says whose Twitch chat it reads and proves "!join"; a viewer from
 * the queue cannot run it; the host takes it back, and the guest that runs it leaving gives it back, the line kept.
 */
static void ViewerQueueManager()
{
	// The guest's side: on and allowed as QueueNow says, the clocks counted on where they run, the rest as it was
	{
		const std::string state = "{\"on\":false,\"id\":\"ab\",\"round\":2,\"roundStartedAgo\":4000,\"roundLeft\":10000,\"timed\":true,\"allowed\":false,"
			"\"why\":\"x \\\"y\\\" \\u00e9\",\"playing\":[{\"id\":\"e1\",\"name\":\"A,\\\"since\\\":1\",\"state\":\"playing\",\"since\":2500,\"mic\":true},"
			"{\"id\":\"e4\",\"state\":\"called\",\"since\":0}],"
			"\"lineCount\":2,\"line\":[{\"id\":\"e2\",\"state\":\"next\",\"since\":0},{\"id\":\"e3\",\"since\":0}],\"chatOf\":\"\"}";
		const std::string r = ctqueue::RemoteJson(state, true, true, 1500, "Nova \"N\"");
		CHECK(r.find("{\"on\":true,\"allowed\":true,\"id\":\"ab\",\"round\":2,\"roundStartedAgo\":5500,\"roundLeft\":8500,\"timed\":true,") == 0);
		CHECK(r.find("\"why\":\"x \\\"y\\\" \\u00e9\"") != std::string::npos); // as written
		CHECK(r.find("\"name\":\"A,\\\"since\\\":1\",\"state\":\"playing\",\"since\":4000,\"mic\":true}") != std::string::npos);
		// Called the moment the state was made: its clock runs from 0
		CHECK(r.find("{\"id\":\"e4\",\"state\":\"called\",\"since\":1500}") != std::string::npos);
		CHECK(r.find("\"line\":[{\"id\":\"e2\",\"state\":\"next\",\"since\":0},{\"id\":\"e3\",\"since\":0}]") != std::string::npos);
		CHECK(r.find("\"remote\":true,\"hostName\":\"Nova \\\"N\\\"\"}") != std::string::npos);
		CHECK(r.find("\"on\":false") == std::string::npos && r.find("\"allowed\":false") == std::string::npos);
		// The round's end passed: 0, never below; a round that began the moment the state was made runs from 0
		CHECK(ctqueue::RemoteJson("{\"round\":1,\"roundStartedAgo\":0,\"roundLeft\":1000,\"timed\":true}", true, false, 5000, "N")
			.find("\"roundStartedAgo\":5000,\"roundLeft\":0,") != std::string::npos);
		// Off, or no round yet: nothing runs
		CHECK(ctqueue::RemoteJson("{\"round\":0,\"roundStartedAgo\":0,\"roundLeft\":0,\"timed\":false}", true, false, 5000, "N")
			.find("\"roundStartedAgo\":0,\"roundLeft\":0,") != std::string::npos);
		// Without a state yet: still an object the window reads
		CHECK(ctqueue::RemoteJson("", false, true, 0, "N") == "{\"on\":false,\"allowed\":true,\"remote\":true,\"hostName\":\"N\"}");
		// Settings: every one at once, as chosen, else as shown, else as a new queue has it
		const QueueControl c = ctqueue::SettingsControl("{\"seats\":3,\"turnMinutes\":15,\"subscribersFirst\":false,\"skipAbsent\":false,"
			"\"twitchOnly\":true,\"open\":false,\"mic\":true,\"camera\":false,\"chat\":false}", "{\"seats\":99,\"chat\":true}");
		CHECK(c.action == QueueAction::Settings && c.seats == kRoomGuests && c.turn_minutes == 15 && !c.subscribers_first && !c.skip_absent);
		CHECK(c.twitch_only && !c.open && c.microphone && !c.camera && c.chat);
		const QueueControl d = ctqueue::SettingsControl("", "{\"turnMinutes\":999}");
		CHECK(d.seats == 1 && d.turn_minutes == 240 && d.subscribers_first && d.skip_absent && !d.twitch_only && d.open && !d.microphone && d.chat);
		CHECK(ctqueue::SettingsJson(c) == "{\"seats\":15,\"turnMinutes\":15,\"subscribersFirst\":false,\"skipAbsent\":false,\"twitchOnly\":true,"
			"\"open\":false,\"mic\":true,\"camera\":false,\"chat\":true}");
		// A press written into the state the window shows (the next press starts from it), the rest as it was
		const std::string kept = ctqueue::WithSettings("{\"on\":true,\"seats\":1,\"chat\":false,\"line\":[{\"id\":\"e1\",\"chat\":false}],\"why\":\"\"}", c);
		CHECK(kept == "{\"on\":true,\"seats\":15,\"chat\":true,\"line\":[{\"id\":\"e1\",\"chat\":false}],\"why\":\"\",\"turnMinutes\":15,"
			"\"subscribersFirst\":false,\"skipAbsent\":false,\"twitchOnly\":true,\"open\":false,\"mic\":true,\"camera\":false}");
		const QueueControl again = ctqueue::SettingsControl(kept, "{\"mic\":false}");
		CHECK(again.seats == kRoomGuests && again.turn_minutes == 15 && !again.microphone && again.chat && !again.open);
		CHECK(ctqueue::WithSettings("", d).find("{\"seats\":1,\"turnMinutes\":240,") == 0);
	}

	char why[256] = "";
	QueueRoomSeen hs;
	ct_callbacks hcb = QueueCallbacks(hs);
	ct_host *h = ct_host_new("Nova", nullptr, 0, 7, 0, &hcb, why, sizeof(why));
	CHECK(h != nullptr);
	if(!h)
		return;
	ct_host_queue_set(h, "{\"seats\":1,\"turnMinutes\":0,\"skipAbsent\":true,\"mic\":false,\"camera\":false,\"chat\":true}");
	ct_host_set_room(h, "{\"public\":false,\"title\":\"Racing night\",\"game\":\"Kart\"}");
	char inv[1024] = "";
	CHECK(ct_host_start(h, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	if(!inv[0])
	{
		ct_host_free(h);
		return;
	}

	// Two friends with the app: Mika streams the game on her channel, Bo plays along
	QueueGuest mika, bo;
	ct_callbacks mcb = QueueGuestCallbacks(mika), bcb = QueueGuestCallbacks(bo);
	ct_session *m = ct_session_new(inv, "Mika", 801, CT_CONTROLLER_DUALSENSE, &mcb, why, sizeof(why));
	ct_session *b = ct_session_new(inv, "Bo", 802, CT_CONTROLLER_DUALSENSE, &bcb, why, sizeof(why));
	CHECK(m && b && ct_session_connect(m, why, sizeof(why)) == 1 && ct_session_connect(b, why, sizeof(why)) == 1);
	if(!m || !b)
	{
		if(m)
			ct_session_free(m);
		if(b)
			ct_session_free(b);
		ct_host_free(h);
		return;
	}
	ct_session_start(m);
	ct_session_start(b);
	CHECK(WaitFor([&] { return JsonNumber(mika.State(), "you") > 0 && JsonNumber(bo.State(), "you") > 0; }, 3000));
	const long ms = JsonNumber(mika.State(), "you"), bs = JsonNumber(bo.State(), "you");
	CHECK(WaitFor([&] { return RunsQueue(hs.State(), ms) == 0 && RunsQueue(hs.State(), bs) == 0; }, 3000));
	CHECK(mika.Says("\"queueManager\":0") && RunsQueue(mika.State(), ms) == 0 && !mika.Says("\"queue\":{"));
	// Nobody who is not here; Bo's presses go nowhere while he does not run it
	ct_host_queue_manager(h, 99);
	ct_session_queue_set(b, "{\"seats\":3}");
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(hs.Says("\"managerSlot\":0,") && hs.Says("\"seats\":1,"));

	// Handed to Mika: everybody hears it, the host is told, Mika too, and her state has the queue as its window shows it
	ct_host_queue_manager(h, static_cast<int>(ms));
	CHECK(WaitFor([&] { return hs.Says("\"managerSlot\":" + std::to_string(ms) + ",\"managerName\":\"Mika\",\"chatOf\":\"\",\"chatRead\":false}"); }, 3000));
	CHECK(WaitFor([&] { return RunsQueue(hs.State(), ms) == 1 && RunsQueue(hs.State(), bs) == 0; }, 3000));
	CHECK(hs.Says("\"notice\":\"Mika runs the viewer queue now: their app shows it and their stream gets its card. Viewers still come in through your relay.\""));
	CHECK(WaitFor([&] { return mika.Says("\"queueManager\":" + std::to_string(ms)) && bo.Says("\"queueManager\":" + std::to_string(ms)); }, 3000));
	CHECK(RunsQueue(bo.State(), ms) == 1 && RunsQueue(bo.State(), bs) == 0 && !bo.Says("\"queue\":{"));
	CHECK(WaitFor([&] { return mika.Heard("{\"event\":\"notice\",\"text\":\"Nova lets you run the viewer queue: open it in the room panel. Your stream gets its card.\"}"); }, 3000));
	CHECK(WaitFor([&] {
		const std::string q = ObjectOf(mika.State(), "queue");
		return q.find("{\"on\":false,\"allowed\":false,") == 0 && q.find("\"seats\":1,") != std::string::npos
			&& q.find("\"why\":\"The queue needs a relay in Nova's room, so that nobody in it learns their address: the project's relay with a membership, or one of their own.\"") != std::string::npos
			&& q.find("\"seatsMost\":7,") != std::string::npos && q.find("\"remote\":true,\"hostName\":\"Nova\"}") != std::string::npos;
	}, 4000));

	// Her presses act as the host's own: how it works (every setting at once), the others' do not
	ct_session_queue_set(m, "{\"seats\":2,\"camera\":true}");
	CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"seats\":2,") != std::string::npos; }, 3000));
	CHECK(ObjectOf(hs.State(), "queue").find("\"mic\":false,\"camera\":true,\"chat\":true") != std::string::npos);
	CHECK(WaitFor([&] { return ObjectOf(mika.State(), "queue").find("\"seats\":2,") != std::string::npos; }, 3000));
	// Two presses in a row, before the host answers: shown at once, the second starts from the first, both arrive
	ct_session_queue_set(m, "{\"seats\":3}");
	CHECK(ObjectOf(mika.State(), "queue").find("\"seats\":3,") != std::string::npos);
	ct_session_queue_set(m, "{\"camera\":false}");
	CHECK(ObjectOf(mika.State(), "queue").find("\"seats\":3,") != std::string::npos);
	CHECK(WaitFor([&] {
		const std::string q = ObjectOf(hs.State(), "queue");
		return q.find("\"seats\":3,") != std::string::npos && q.find("\"mic\":false,\"camera\":false,\"chat\":true,\"round\"") != std::string::npos;
	}, 3000));
	ct_session_queue_set(m, "{\"seats\":2,\"camera\":true}");
	CHECK(WaitFor([&] {
		const std::string q = ObjectOf(hs.State(), "queue");
		return q.find("\"seats\":2,") != std::string::npos && q.find("\"mic\":false,\"camera\":true,\"chat\":true,\"round\"") != std::string::npos;
	}, 3000));
	CHECK(WaitFor([&] { return ObjectOf(mika.State(), "queue").find("\"seats\":2,") != std::string::npos; }, 3000));
	ct_session_queue_set(b, "{\"seats\":4}");
	ct_session_queue_on(b, 1);
	// A client that sends a press while not running it: the host does nothing with it
	ClientConfig rc;
	CHECK(DecodeInvite(inv, rc.invite, nullptr));
	rc.name = "Dex";
	rc.player_id = 803;
	rc.controller = ControllerKind::DualSense;
	Client raw(rc);
	std::string error;
	const bool raw_in = raw.Connect(&error);
	CHECK(raw_in);
	if(raw_in)
		raw.Start(ClientCallbacks());
	CHECK(WaitFor([&] { return raw_in && RunsQueue(hs.State(), raw.Welcome().slot) == 0; }, 3000));
	{
		QueueControl c;
		c.action = QueueAction::Settings;
		c.seats = 5;
		raw.SendQueueControl(c);
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(400));
	CHECK(ObjectOf(hs.State(), "queue").find("{\"on\":false") == 0 && ObjectOf(hs.State(), "queue").find("\"seats\":2,") != std::string::npos);

	// On, by Mika (this test has no relay: allowed as with one), with people in line
	ctqueue::AllowWithoutRelay(ctinternal::HostQueue(h));
	{
		std::lock_guard<std::mutex> lock(hs.mutex);
		hs.entries = "[{\"id\":\"e1e1e1e1e1e1e1e1\",\"code\":\"K7P2\",\"name\":\"Bea\",\"kind\":\"phone\",\"ready\":true,\"joined\":1,\"age\":0},"
			"{\"id\":\"e2e2e2e2e2e2e2e2\",\"code\":\"Q8RT\",\"name\":\"Cy\",\"kind\":\"app\",\"ready\":false,\"joined\":2,\"age\":0},"
			"{\"id\":\"e3e3e3e3e3e3e3e3\",\"code\":\"M4XZ\",\"name\":\"Di\",\"kind\":\"browser\",\"ready\":true,\"joined\":3,\"age\":0}]";
	}
	ct_session_queue_on(m, 1);
	CHECK(WaitFor([&] { return hs.Says("\"queue\":{\"on\":true"); }, 3000));
	// The word names Mika (a phone reads no Twitch chat: no code on the pages)
	std::string word;
	CHECK(WaitFor([&] {
		word = hs.Field("action=sync", "state");
		return word.find("\"e1e1e1e1e1e1e1e1\":{\"p\":0,\"s\":\"called\"") != std::string::npos
			&& word.find("\"e2e2e2e2e2e2e2e2\":{\"p\":0,\"s\":\"called\"") != std::string::npos;
	}, 6000));
	CHECK(word.find("\"host\":\"Mika\",\"twitch\":\"\"") != std::string::npos && word.find("\"chat\":false") != std::string::npos);
	CHECK(word.find("\"seats\":2") != std::string::npos);
	// Mika sees who plays and who waits, the link, the line's count; the clocks go on
	CHECK(WaitFor([&] {
		const std::string q = ObjectOf(mika.State(), "queue");
		return q.find("{\"on\":true,\"allowed\":true,") == 0 && q.find("\"playing\":[{\"id\":\"e1e1e1e1e1e1e1e1\",\"name\":\"Bea\"") != std::string::npos
			&& q.find("\"lineCount\":1,\"line\":[{\"id\":\"e3e3e3e3e3e3e3e3\"") != std::string::npos && q.find("\"link\":\"https://") != std::string::npos
			&& q.find("\"timed\":false") != std::string::npos;
	}, 5000));
	// Counted on to now between the host's news (QueueNow's age, then the time since it came)
	CHECK(WaitFor([&] {
		std::vector<char> out(256 * 1024);
		ct_session_state_json(m, out.data(), out.size());
		return JsonNumber(ObjectOf(out.data(), "queue"), "roundStartedAgo") >= 1500;
	}, 5000));

	// A viewer from the queue cannot run it: Bea comes in with her ticket, and is refused
	const std::string ticket = TextOf(ObjectOf(word, "e1e1e1e1e1e1e1e1"), "t");
	QueueGuest beaSeen;
	ct_callbacks beacb = QueueGuestCallbacks(beaSeen);
	ct_session *bea = ct_session_new(inv, "Bea", 804, CT_CONTROLLER_DUALSENSE, &beacb, why, sizeof(why));
	CHECK(bea != nullptr && ticket.size() == 32);
	long beas = 0;
	if(bea)
	{
		ct_session_set_ticket(bea, ticket.c_str());
		CHECK(JoinWithin(bea, 6000) == 1);
		ct_session_start(bea);
		CHECK(WaitFor([&] { return JsonNumber(beaSeen.State(), "you") > 0; }, 3000));
		beas = JsonNumber(beaSeen.State(), "you");
		ct_host_queue_manager(h, static_cast<int>(beas));
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		CHECK(hs.Says("\"managerSlot\":" + std::to_string(ms) + ",") && RunsQueue(hs.State(), beas) == 0);
	}

	// Mika's presses: one's own rights, out of the line, keep them a round, round over
	ct_session_queue_own(m, "e1e1e1e1e1e1e1e1", 0, 1);
	CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"mic\":true,\"camera\":true,\"chat\":true,\"ownMic\":true") != std::string::npos; }, 3000));
	if(bea)
		CHECK(WaitFor([&] { return PlayerOf(hs.State(), beas).find("\"silenced\":false") != std::string::npos; }, 3000));
	ct_session_queue_remove(m, "e3e3e3e3e3e3e3e3");
	CHECK(WaitFor([&] { return hs.Field("action=sync", "state").find("\"e3e3e3e3e3e3e3e3\":{\"p\":0,\"s\":\"removed\"") != std::string::npos; }, 5000));
	ct_session_queue_keep_round(m);
	ct_session_queue_round_over(m);
	CHECK(WaitFor([&] { return hs.Field("action=sync", "state").find("\"e1e1e1e1e1e1e1e1\":{\"p\":0,\"s\":\"done\"") != std::string::npos; }, 5000));
	if(bea)
	{
		CHECK(WaitFor([&] { return beaSeen.ended == CT_END_TURN_OVER; }, 4000));
		ct_session_free(bea);
	}

	// Taken back: the host runs it again, everybody hears it, Mika is told and her state has no queue any more
	ct_host_queue_manager(h, 0);
	CHECK(WaitFor([&] { return hs.Says("\"managerSlot\":0,\"managerName\":\"\",\"chatOf\":\"\",\"chatRead\":false}") && RunsQueue(hs.State(), ms) == 0; }, 3000));
	CHECK(hs.Says("\"notice\":\"You run the viewer queue again.\""));
	CHECK(WaitFor([&] { return mika.Says("\"queueManager\":0") && !mika.Says("\"queue\":{"); }, 3000));
	CHECK(WaitFor([&] { return mika.Heard("\"text\":\"Nova runs the viewer queue again.\""); }, 3000));
	// Her presses do nothing now
	ct_session_queue_on(m, 0);
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(hs.Says("\"queue\":{\"on\":true"));

	// New viewers in line (the ones before are done or out); Mika runs it again later and leaves
	{
		std::lock_guard<std::mutex> lock(hs.mutex);
		hs.entries = "[{\"id\":\"e4e4e4e4e4e4e4e4\",\"code\":\"P3LK\",\"name\":\"Ed\",\"kind\":\"app\",\"ready\":false,\"joined\":4,\"age\":0},"
			"{\"id\":\"e5e5e5e5e5e5e5e5\",\"code\":\"W2QA\",\"name\":\"Flo\",\"kind\":\"app\",\"ready\":false,\"joined\":5,\"age\":0},"
			"{\"id\":\"e6e6e6e6e6e6e6e6\",\"code\":\"Z9TT\",\"name\":\"Gus\",\"kind\":\"app\",\"ready\":false,\"joined\":6,\"age\":0},"
			"{\"id\":\"e7e7e7e7e7e7e7e7\",\"code\":\"H4NN\",\"name\":\"Hal\",\"kind\":\"app\",\"ready\":false,\"joined\":7,\"age\":0},"
			"{\"id\":\"e8e8e8e8e8e8e8e8\",\"code\":\"J5PP\",\"name\":\"Ida\",\"kind\":\"app\",\"ready\":false,\"joined\":8,\"age\":0}]";
	}
	CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"line\":[{\"id\":\"e6e6e6e6e6e6e6e6\"") != std::string::npos; }, 5000));
	// A desktop app runs it (the raw client in Mika's place): whose Twitch chat it reads, and "!join" proven there
	if(raw_in)
	{
		ct_host_queue_manager(h, raw.Welcome().slot);
		CHECK(WaitFor([&] { return hs.Says("\"managerName\":\"Dex\",\"chatOf\":\"\",\"chatRead\":false}"); }, 3000));
		QueueControl chat;
		chat.action = QueueAction::Chat;
		chat.on = true;
		chat.entry = "dexlive";
		raw.SendQueueControl(chat);
		CHECK(WaitFor([&] {
			const std::string w = hs.Field("action=sync", "state");
			return w.find("\"host\":\"Dex\",\"twitch\":\"dexlive\"") != std::string::npos && w.find("\"chat\":true") != std::string::npos;
		}, 6000));
		CHECK(WaitFor([&] { return hs.Says("\"managerName\":\"Dex\",\"chatOf\":\"dexlive\",\"chatRead\":true}"); }, 3000));
		QueueControl proof;
		proof.action = QueueAction::Proven;
		proof.entry = "Z9TT";
		proof.twitch_id = "12345";
		proof.login = "cyplays";
		proof.name = "CyPlays";
		proof.badges = kBadgeSubscriber;
		raw.SendQueueControl(proof);
		CHECK(WaitFor([&] {
			const std::string e = ObjectOf(hs.Field("action=sync", "state"), "e6e6e6e6e6e6e6e6");
			return e.find("\"tw\":true,\"c\":\"Z9TT\"") != std::string::npos;
		}, 6000));
		CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"twitch\":true,\"sub\":true") != std::string::npos; }, 3000));
		ct_host_queue_manager(h, 0);
		CHECK(WaitFor([&] { return hs.Field("action=sync", "state").find("\"chat\":false") != std::string::npos; }, 6000));
	}

	// A phone's own chats, as the host: "!join" typed in one of them counts, and the pages show the code
	const auto proven = [&](const char *id) {
		const std::string e = ObjectOf(hs.Field("action=sync", "state"), id);
		return e.find("\"tw\":true") != std::string::npos;
	};
	ct_host_queue_chat(h, "ava_tv", 1);
	CHECK(WaitFor([&] { return hs.Says("\"managerSlot\":0,\"managerName\":\"\",\"chatOf\":\"\",\"chatRead\":true}"); }, 3000));
	CHECK(WaitFor([&] {
		const std::string w = hs.Field("action=sync", "state");
		return w.find("\"twitch\":\"ava_tv\"") != std::string::npos && w.find("\"chat\":true") != std::string::npos;
	}, 6000));
	ct_host_queue_join(h, "no json");
	ct_host_queue_join(h, "{\"code\":\"H4NN\",\"account\":\"\",\"name\":\"Nobody\"}");
	ct_host_queue_join(h, "{\"type\":\"queue-join\",\"from\":\"youtube\",\"code\":\"H4NN\",\"account\":\"UCabcdefghijklmnopqrstuv\",\"login\":\"\","
		"\"name\":\"Hal \\\"\\u00e9\\\"\",\"badges\":[\"vip\",\"sub\"]}");
	CHECK(WaitFor([&] { return proven("e7e7e7e7e7e7e7e7"); }, 6000));
	CHECK(WaitFor([&] { return ObjectOf(hs.State(), "queue").find("\"name\":\"Hal \\\"\xC3\xA9\\\"\"") != std::string::npos; }, 3000));
	CHECK(!proven("e8e8e8e8e8e8e8e8"));
	// Mika runs it again: now the pages name that guest's channel, and what is typed in that guest's chat counts
	ct_session_queue_chat(m, "", 1);
	ct_host_queue_manager(h, static_cast<int>(ms));
	CHECK(WaitFor([&] { return hs.Says("\"managerName\":\"Mika\",\"chatOf\":\"\",\"chatRead\":true}"); }, 3000));
	ct_session_queue_chat(m, "mika_tv", 1);
	CHECK(WaitFor([&] {
		const std::string w = hs.Field("action=sync", "state");
		return w.find("\"host\":\"Mika\",\"twitch\":\"mika_tv\"") != std::string::npos && w.find("\"chat\":true") != std::string::npos;
	}, 6000));
	CHECK(WaitFor([&] { return ObjectOf(mika.State(), "queue").find("\"chatRead\":true") != std::string::npos; }, 3000));
	ct_session_queue_join(m, "{\"code\":\"J5PP\",\"account\":\"t7123456789012345678\",\"login\":\"ida\",\"name\":\"Ida\",\"badges\":[]}");
	CHECK(WaitFor([&] { return proven("e8e8e8e8e8e8e8e8"); }, 6000));

	// Mika leaves: the host runs it again, is told, and everybody in line keeps their place
	CHECK(WaitFor([&] { return mika.Says("\"queueManager\":" + std::to_string(ms)) && ObjectOf(mika.State(), "queue").find("{\"on\":true") == 0; }, 3000));
	ct_session_free(m);
	m = nullptr;
	CHECK(WaitFor([&] { return hs.Says("\"managerSlot\":0,"); }, 4000));
	CHECK(WaitFor([&] { return hs.Says("\"notice\":\"The guest who ran the viewer queue left: you run it again. Everybody in line keeps their place.\""); }, 3000));
	CHECK(hs.Says("\"queue\":{\"on\":true") && ObjectOf(hs.State(), "queue").find("\"line\":[{\"id\":\"e6e6e6e6e6e6e6e6\"") != std::string::npos);
	CHECK(RunsQueue(bo.State(), bs) == 0 && bo.Says("\"queueManager\":0"));

	if(raw_in)
		raw.Stop();
	ct_session_free(b);
	ct_host_free(h);
}

/** A relay in this process that takes hosts with `key`, until it takes none. */
struct OwnRelay
{
	std::string key = MakeRelayAccessKey();
	std::unique_ptr<Relay> relay;

	OwnRelay()
	{
		RelayConfig config;
		config.port = 0;
		Key identity{};
		CHECK(MakeRelayKeyPair(config.identity, identity));
		config.open = false;
		config.version = "test";
		RelayAccessKey k;
		k.hash = RelayAccessKeyHash(key);
		k.name = "Nova";
		config.access_keys = { k };
		relay = std::make_unique<Relay>(config, RelayCallbacks());
		std::string error;
		CHECK(relay->Start(&error));
	}
	~OwnRelay() { relay->Stop(); }

	std::string Link(const std::string &access) const
	{
		RelayLink link;
		link.host = "127.0.0.1";
		link.port = relay->Port();
		link.identity = relay->Identity();
		link.access = access;
		return EncodeRelayLink(link);
	}
};

/** A host behind that relay as behind the project's, which the session may go on without; no STUN server is asked. */
static ct_host *HostBehind(QueueRoomSeen &hs, const std::string &link, const char *room, char *inv, size_t inv_size)
{
	ct_callbacks cb = QueueCallbacks(hs);
	hs.meet = true;
	char why[256] = "";
	ct_host *h = ct_host_new("Nova", nullptr, 0, 15, 0, &cb, why, sizeof(why));
	CHECK(h != nullptr);
	CHECK(ct_host_set_network(h, 1, "off") == 1);
	CHECK(ct_host_set_relay(h, 2, link.c_str(), why, sizeof(why)) == 1);
	ctinternal::HostRelayAsProjects(h);
	ct_host_set_supporter(h, "a-supporter-key");
	ct_host_set_room(h, room);
	CHECK(ct_host_start(h, "127.0.0.1", inv, inv_size, why, sizeof(why)) == 1);
	ct_host_set_room_link(h, "nova", "Nova");
	return h;
}

/** Whether a note this host left at the meeting point under `secret` names `port` (its own). */
static bool NoteNames(QueueRoomSeen &hs, const Secret &secret, int port)
{
	std::lock_guard<std::mutex> lock(hs.mutex);
	for(const std::string &b : hs.bodies)
	{
		const size_t at = b.find("&note=");
		if(at == std::string::npos || b.find("role=h") == std::string::npos)
			continue;
		const std::string text = b.substr(at + 6, b.find('&', at + 6) - at - 6);
		MeetNote note;
		if(!OpenMeetNote(secret, text, note))
			continue;
		for(const MeetCandidate &c : note.candidates)
		{
			if(c.address.Port() == port)
				return true;
		}
	}
	return false;
}

/** The project's relay turns the session away in the middle of a stream (ct_host::RelayGone, the desktop's CoPlayCheckRelayGone). */
static void RelayTurnsAway()
{
	OwnRelay relay;
	QueueRoomSeen hs;
	char inv[1024] = "";
	ct_host *h = HostBehind(hs, relay.Link(relay.key), "{\"public\":true,\"title\":\"Racing night\",\"game\":\"Kart\"}", inv, sizeof(inv));
	Invite before;
	CHECK(DecodeInvite(inv, before, nullptr) && before.port == relay.relay->Port());
	const std::string old_key = SecretToString(before.secret);
	const int port = static_cast<int>(JsonNumber(hs.State(), "port"));
	CHECK(port > 0 && port != before.port);
	// Everything that brings strangers: the list, the room link, a called viewer
	CHECK(WaitFor([&] { return hs.Says("\"relay\":2"); }, 5000));
	CHECK(WaitFor([&] { return hs.Field("action=announce", "invite").find(old_key) != std::string::npos; }, 6000));
	CHECK(WaitFor([&] { return hs.Field("action=set&name=nova", "invite").find(old_key) != std::string::npos; }, 6000));
	{
		std::lock_guard<std::mutex> lock(hs.mutex);
		hs.entries = "[{\"id\":\"e1e1e1e1e1e1e1e1\",\"code\":\"K7P2\",\"name\":\"Bea\",\"kind\":\"phone\",\"ready\":true,\"joined\":1,\"age\":0}]";
	}
	ct_host_queue_on(h, 1);
	CHECK(WaitFor([&] { return hs.Field("action=sync", "state").find("\"s\":\"called\"") != std::string::npos; }, 6000));
	const std::string bea = ObjectOf(hs.Field("action=sync", "state"), "e1e1e1e1e1e1e1e1");
	CHECK(bea.find(old_key) != std::string::npos);
	QueueGuest seen;
	ct_callbacks bcb = QueueGuestCallbacks(seen);
	char why[256] = "";
	ct_session *b = ct_session_new(inv, "Bea", 902, CT_CONTROLLER_DUALSENSE, &bcb, why, sizeof(why));
	ct_session_set_ticket(b, TextOf(bea, "t").c_str());
	CHECK(ct_session_connect(b, why, sizeof(why)) == 1);
	ct_session_start(b);
	CHECK(WaitFor([&] { return hs.Says("\"playing\":[{\"id\":\"e1e1e1e1e1e1e1e1\""); }, 4000));

	// The relay takes the key no more
	relay.relay->SetAccess(false, {});
	CHECK(WaitFor([&] { return hs.Says("\"relayFallback\":true") && hs.Says("\"madePrivate\":true"); }, 6000));
	CHECK(WaitFor([&] { return hs.Says("\"queue\":{\"on\":false"); }, 6000));
	// The notice comes last, once all of it is done
	CHECK(WaitFor([&] { return hs.Says("so the viewer queue has ended, your room is private now, your room link is off and there is a new invite. "
		"Everybody who was in is out, and the old invites no longer work: send your friends the new one. "
		"Whoever joins with it connects to this device and learns its internet address.\""); }, 3000));
	CHECK(WaitFor([&] { return hs.Count("action=close") == 1 && hs.Count("action=remove") == 1 && hs.Count("action=clear&name=nova") == 1; }, 8000));
	Invite now;
	CHECK(DecodeInvite(TextOf(hs.State(), "invite"), now, nullptr));
	CHECK(now.secret != before.secret && now.port == port && now.host == "127.0.0.1");
	CHECK(WaitFor([&] { return NoteNames(hs, now.secret, port); }, 6000));
	CHECK(!NoteNames(hs, before.secret, port));

	// The app says what it knows of the room again (another game), the queue is asked for once more: nobody is told the new key
	ct_host_set_room(h, "{\"public\":true,\"title\":\"Racing night\",\"game\":\"Golf\"}");
	ct_host_queue_on(h, 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(1200));
	CHECK(hs.Says("\"listed\":false") && hs.Says("\"queue\":{\"on\":false") && hs.Says("\"roomLink\":\"\""));
	CHECK(hs.Count(SecretToString(now.secret)) == 0);

	// A friend who is sent it joins this device; the viewer's invite is worth nothing any more
	QueueGuest ann, again;
	ct_callbacks acb = QueueGuestCallbacks(ann), xcb = QueueGuestCallbacks(again);
	ct_session *a = ct_session_new(TextOf(hs.State(), "invite").c_str(), "Ann", 903, CT_CONTROLLER_DUALSENSE, &acb, why, sizeof(why));
	CHECK(ct_session_connect(a, why, sizeof(why)) == 1);
	Invite stale = before;
	stale.host = "127.0.0.1";
	stale.port = static_cast<uint16_t>(port);
	ct_session *x = ct_session_new(EncodeInvite(stale).c_str(), "Bea", 902, CT_CONTROLLER_DUALSENSE, &xcb, why, sizeof(why));
	CHECK(JoinWithin(x, 1500) == 0);
	ct_session_free(x);
	ct_session_free(a);
	ct_session_free(b);
	ct_host_free(h);

	// A private room among friends, turned away from the start: it goes on with its invite, and the notice names the address.
	// The room link never led here, and does not from now on
	QueueRoomSeen ps;
	ct_host *p = HostBehind(ps, relay.Link(relay.key), "{\"public\":false}", inv, sizeof(inv));
	CHECK(WaitFor([&] { return ps.Says("\"relayFallback\":true"); }, 6000));
	CHECK(DecodeInvite(inv, before, nullptr) && DecodeInvite(TextOf(ps.State(), "invite"), now, nullptr) && now.secret == before.secret);
	CHECK(WaitFor([&] { return ps.Says("Friends join this device directly and so learn its internet address; your invites and room work as before"); }, 3000));
	CHECK(ps.Says("\"madePrivate\":false"));
	CHECK(WaitFor([&] { return NoteNames(ps, now.secret, static_cast<int>(JsonNumber(ps.State(), "port"))); }, 6000));
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	CHECK(ps.Count("action=set&name=nova") == 0);
	ct_host_free(p);
}

/** A public room is on the list only while its invite's room at the meeting point is this host's (coplay::ListedRoom). */
static void PublicRoomAndItsPlace()
{
	QueueRoomSeen hs;
	ct_callbacks cb = QueueCallbacks(hs);
	hs.meet = true;
	auto point = [&](bool there, bool taken) {
		std::lock_guard<std::mutex> lock(hs.mutex);
		hs.meet = there;
		hs.taken = taken;
	};
	char why[256] = "", inv[1024] = "";
	ct_host *h = ct_host_new("Nova", nullptr, 0, 4, 0, &cb, why, sizeof(why));
	CHECK(h != nullptr && ct_host_set_network(h, 1, "off") == 1);
	ct_host_set_room(h, "{\"public\":true,\"title\":\"Racing night\",\"game\":\"Kart\"}");
	CHECK(ct_host_start(h, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
	auto key = [&] {
		Invite now;
		CHECK(DecodeInvite(TextOf(hs.State(), "invite"), now, nullptr));
		return SecretToString(now.secret);
	};
	auto listed_with = [&](const std::string &k) { return hs.Field("action=announce", "invite").find(k) != std::string::npos; };
	CHECK(WaitFor([&] { return hs.Says("\"listed\":true") && listed_with(key()); }, 6000));

	// The meeting point does not answer for a moment: the room stays
	point(false, false);
	CHECK(WaitFor([&] { return hs.Says("\"meet\":3"); }, 6000));
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));
	CHECK(hs.Count("action=remove") == 0 && hs.Says("\"listed\":true") && hs.Says("\"listProblem\":\"\""));

	// It answers again, and another host has the room: off the list, and the host is told once
	point(true, true);
	CHECK(WaitFor([&] { return hs.Count("action=remove") == 1; }, 12000));
	CHECK(WaitFor([&] { return hs.Says("\"listed\":false") && hs.Says("\"listProblem\":\"Another session already uses this room's invite"); }, 3000));
	CHECK(WaitFor([&] { return TextOf(hs.State(), "notice").find("Make a new invite") != std::string::npos; }, 3000));
	const long told = JsonNumber(hs.State(), "noticeSeq");
	const size_t announced = hs.Count("action=announce");
	ct_host_set_room(h, "{\"public\":true,\"title\":\"Racing night\",\"game\":\"Golf\"}");
	std::this_thread::sleep_for(std::chrono::milliseconds(1500));
	CHECK(hs.Count("action=announce") == announced && hs.Count("action=remove") == 1);

	// This host's again: back on the list by itself
	point(true, false);
	CHECK(WaitFor([&] { return hs.Count("action=announce") > announced && hs.Says("\"listed\":true"); }, 6000));
	CHECK(hs.Says("\"listProblem\":\"\"") && JsonNumber(hs.State(), "noticeSeq") == told);

	// A new invite: the list gets it only once the meeting point has answered for its room
	const std::string first = key();
	point(false, false);
	CHECK(WaitFor([&] { return hs.Says("\"meet\":3"); }, 6000));
	ct_host_new_invite(h);
	CHECK(WaitFor([&] { return hs.Count("action=remove") == 2 && key() != first; }, 6000));
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));
	CHECK(!listed_with(key()) && hs.Says("\"listed\":false"));
	point(true, false);
	CHECK(WaitFor([&] { return hs.Says("\"listed\":true") && listed_with(key()); }, 15000));
	// And soon, while the meeting point answers
	ct_host_new_invite(h);
	CHECK(WaitFor([&] { return hs.Says("\"listed\":true") && listed_with(key()); }, 6000));
	CHECK(JsonNumber(hs.State(), "noticeSeq") == told);
	ct_host_free(h);
}

/**
 * An invite that names its host (docs/host-proof.md): the session says that the host was checked, and
 * somebody else who has the invite is passed by: no "waiting to be let in", the host is still looked for.
 */
static void HostIsChecked()
{
	InviteKey named;
	CHECK(InviteKey::Make(named));
	struct Seen
	{
		std::mutex mutex;
		std::string state;
		std::atomic<int> waiting{0}, looking{0};
	};
	const auto join = [&](const HostConfig &config, int ms, Seen &seen, const char *says) {
		Host host(config, HostCallbacks());
		std::string error;
		CHECK(host.Start(&error));
		Invite invite;
		invite.host = "127.0.0.1";
		invite.port = host.Port();
		invite.secret = config.secret;
		ct_callbacks cb{};
		cb.user = &seen;
		cb.state = [](void *u, const char *json) {
			auto *s = static_cast<Seen *>(u);
			std::lock_guard<std::mutex> lock(s->mutex);
			s->state = json;
		};
		cb.waiting = [](void *u) { static_cast<Seen *>(u)->waiting++; };
		cb.looking = [](void *u) { static_cast<Seen *>(u)->looking++; };
		char why[256] = "";
		ct_session *s = ct_session_new(EncodeInvite(invite).c_str(), "Ava", 0x51, 0, &cb, why, sizeof(why));
		CHECK(s);
		if(!s)
			return;
		const int in = JoinWithin(s, ms);
		CHECK((in == 1) == (says != nullptr));
		ct_session_start(s);
		if(says)
			CHECK(WaitFor([&] {
				std::lock_guard<std::mutex> lock(seen.mutex);
				return seen.state.find(std::string("\"hostCheck\":\"") + says) != std::string::npos;
			}, 3000));
		ct_session_free(s);
	};
	HostConfig hc;
	hc.port = 0;
	hc.name = "Mika";
	hc.named_invite = named;
	hc.secret = named.Invite();
	Seen checked, old, other;
	join(hc, 3000, checked, "Host checked: ");
	HostConfig plain;
	plain.port = 0;
	plain.secret = GenerateSecret();
	join(plain, 3000, old, "Host not checked: ");
	HostConfig theirs;
	theirs.port = 0;
	theirs.secret = named.Invite();
	theirs.join_policy = JoinPolicy::Ask;
	join(theirs, 1500, other, nullptr);
	CHECK(other.looking == 1 && other.waiting == 0);
}

/** Who finds their way back to a host that lets guests in by hand is shown as coming back, never as somebody who joins. */
static void ComingBackIsNotJoining()
{
	struct Seen
	{
		std::atomic<int> waiting{0}, lost{0};
	} seen;
	HostConfig hc;
	hc.port = 0;
	hc.secret = GenerateSecret();
	auto host = std::make_unique<Host>(hc, HostCallbacks());
	std::string error;
	CHECK(host->Start(&error));
	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = hc.port = host->Port();
	invite.secret = hc.secret;
	ct_callbacks cb{};
	cb.user = &seen;
	cb.waiting = [](void *u) { static_cast<Seen *>(u)->waiting++; };
	cb.console = [](void *u, const char *json) {
		if(std::strstr(json, "\"rejoin\""))
			static_cast<Seen *>(u)->lost++;
	};
	char why[256] = "";
	ct_session *s = ct_session_new(EncodeInvite(invite).c_str(), "Ava", 0x52, 0, &cb, why, sizeof(why));
	CHECK(s && JoinWithin(s, 3000) == 1);
	ct_session_start(s);
	CHECK(WaitFor([&] { return host->Guests().size() == 1; }, 3000));
	host->StopForReconnect();
	host.reset();
	std::atomic<int> knocks{0};
	HostCallbacks hcb;
	hcb.on_pending_changed = [&] { knocks++; };
	hc.join_policy = JoinPolicy::Ask;
	host = std::make_unique<Host>(hc, hcb);
	CHECK(host->Start(&error));
	CHECK(WaitFor([&] { return seen.lost > 0 && knocks > 0; }, 20000));
	std::this_thread::sleep_for(std::chrono::milliseconds(500));
	CHECK(seen.waiting == 0);
	ct_session_free(s);
}

int main(int argc, char **argv)
{
	// "ctmobile-test host": who the host is, alone
	if(argc > 1 && std::string(argv[1]) == "host")
	{
		HostIsChecked();
		ComingBackIsNotJoining();
		std::printf("ctmobile %s (host): %s\n", ct_version(), failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	// "ctmobile-test list": the public room's place on the list alone
	if(argc > 1 && std::string(argv[1]) == "list")
	{
		PublicRoomAndItsPlace();
		std::printf("ctmobile %s (list): %s\n", ct_version(), failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	// "ctmobile-test relay": the relay turning the session away alone
	if(argc > 1 && std::string(argv[1]) == "relay")
	{
		RelayTurnsAway();
		std::printf("ctmobile %s (relay): %s\n", ct_version(), failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	// "ctmobile-test queue": the viewer queue's part alone
	if(argc > 1 && std::string(argv[1]) == "queue")
	{
		ViewerQueueHosting();
		ViewerQueueManager();
		std::printf("ctmobile %s (queue): %s\n", ct_version(), failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	// "ctmobile-test search": looking for consoles and game computers address by address alone
	if(argc > 1 && std::string(argv[1]) == "search")
	{
		SearchAddressByAddress();
		std::printf("ctmobile %s (search): %s\n", ct_version(), failures ? "FAILED" : "all passed");
		return failures ? 1 : 0;
	}
	SearchAddressByAddress();
	TestVideoColour();
	TestLiveGame();
	TestRender();
	PadExtras();
	GuestExtras();
	RelayTurnsAway();
	HostIsChecked();
	ComingBackIsNotJoining();
	PublicRoomAndItsPlace();

	// A host, as the desktop app runs it while sharing its console
	HostConfig hc;
	hc.port = 0;
	hc.secret = GenerateSecret();
	hc.name = "Mika";
	hc.avatar = Picture(600, 0x42); // a picture: the guest gets it by its hash
	std::atomic<int> input_changes{0};
	std::atomic<int> key_requests{0};
	std::atomic<int> host_voice{0};
	std::vector<ChatMessage> host_chats;
	std::mutex host_mutex;
	HostCallbacks hcb;
	hcb.on_input_changed = [&] { input_changes++; };
	hcb.on_keyframe_needed = [&] { key_requests++; };
	hcb.on_voice = [&](uint8_t, const uint8_t *, size_t) { host_voice++; };
	std::atomic<uint32_t> host_reply{0};
	std::atomic<int> host_cams{0};
	std::atomic<int> host_music_actions{0};
	hcb.on_cam_frame = [&](uint8_t, const std::vector<uint8_t> &) { host_cams++; };
	hcb.on_music_control = [&](uint8_t, const std::string &, const MusicControl &c) { if(c.action == kMusicNext) host_music_actions++; };
	hcb.on_chat = [&](const ChatMessage &m) { if(m.reply) host_reply = m.reply; };
	Host host(hc, hcb);
	std::string error;
	CHECK(host.Start(&error));
	StreamInfo info;
	info.codec = VideoCodec::H264;
	info.width = 1280;
	info.height = 720;
	info.fps = 60;
	host.SetStreamInfo(info);
	AudioHeader audio;
	audio.valid = true;
	audio.channels = 2;
	audio.bits = 16;
	audio.rate = 48000;
	audio.frame_size = 480;
	host.SetAudioHeader(audio);

	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = host.Port();
	invite.secret = hc.secret;
	const std::string link = EncodeInvite(invite);

	char name[64], console[16];
	CHECK(ct_invite_read(link.c_str(), name, sizeof(name), console, sizeof(console)) == 1);
	CHECK(ct_invite_read("hello", name, sizeof(name), console, sizeof(console)) == 0);

	Seen seen;
	ct_callbacks cb{};
	cb.user = &seen;
	cb.state = [](void *u, const char *json) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->state = json;
	};
	cb.video_config = [](void *u, int codec, int, int, const uint8_t *d, size_t n) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->config.assign(d, d + n);
		s->config_codec = codec;
	};
	cb.video_frame = [](void *u, const uint8_t *, size_t, int key, uint32_t) {
		auto *s = static_cast<Seen *>(u);
		s->frames++;
		if(key)
			s->keys++;
	};
	cb.audio = [](void *u, int stream, const int16_t *, size_t frames, int channels, int rate) {
		auto *s = static_cast<Seen *>(u);
		if(stream == CT_STREAM_GAME)
		{
			if(frames == 480)
				s->audio_frames++;
			s->channels = channels;
			s->rate = rate;
		}
		else if(stream == CT_STREAM_MUSIC && channels == 2)
			s->music_frames++;
		else if(stream == CT_STREAM_VOICE && channels == 1) // the host's voice: slot 0
			s->voice_frames++;
	};
	cb.chat = [](void *u, const char *json) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->chat = json;
		s->chats++;
	};
	cb.rumble = [](void *u, int left, int) {
		auto *s = static_cast<Seen *>(u);
		s->rumble_left = left;
		s->rumbles++;
	};
	cb.ended = [](void *u, int reason) { static_cast<Seen *>(u)->ended = reason; };
	cb.blob = [](void *u, const char *hash, const uint8_t *, size_t size) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		if(size == 600)
			s->blob_hash = hash;
		s->blobs++;
	};
	cb.cam = [](void *u, int slot, const uint8_t *, size_t size) {
		if(slot == 0 && size == 900)
			static_cast<Seen *>(u)->cams++;
	};
	cb.music = [](void *u, const char *json) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->music = json;
	};
	cb.inputs = [](void *u, const char *json) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->inputs = json;
	};
	cb.marks = [](void *u, const char *json) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->marks = json;
	};
	cb.haptics = [](void *u, const int16_t *pcm, size_t frames, int rate) {
		auto *s = static_cast<Seen *>(u);
		s->haptics_frames = static_cast<int>(frames);
		s->haptics_rate = rate;
		s->haptics_sample = frames >= 4 ? pcm[3] : 0; // the right hand's second sample
		s->haptics++;
	};
	cb.console = [](void *u, const char *json) {
		auto *s = static_cast<Seen *>(u);
		std::lock_guard<std::mutex> lock(s->mutex);
		s->effects += json;
		s->effects += '\n';
	};

	char err[256] = "";
	CHECK(ct_session_new("not a link", "Nova", 1, CT_CONTROLLER_XBOX, &cb, err, sizeof(err)) == nullptr);
	CHECK(err[0] != '\0');

	ct_session *s = ct_session_new(link.c_str(), "Nova", 0x1234, CT_CONTROLLER_XBOX, &cb, err, sizeof(err));
	CHECK(s != nullptr);
	if(!s)
		return 1;
	const std::vector<uint8_t> mine = Picture(700, 0x17);
	ct_session_set_avatar(s, mine.data(), mine.size()); // our picture, in the Hello

	// Network & invites: what a settings page may type, and no meeting point (the invite's address only)
	// The servers the settings name, as the desktop reads them
	{
		char url[512];
		CHECK(ct_server_url(CT_SERVER_MEET, "", url, sizeof(url)) == 1 && std::string(url).find("psrpt_meet.php") != std::string::npos);
		CHECK(ct_server_url(CT_SERVER_MEET, "off", url, sizeof(url)) == 1 && url[0] == 0);
		CHECK(ct_server_url(CT_SERVER_MEET, "meet.example.org/m.php", url, sizeof(url)) == 1
			&& std::string(url) == "https://meet.example.org/m.php");
		CHECK(ct_server_url(CT_SERVER_MEET, "ftp://x", url, sizeof(url)) == 0);
		CHECK(ct_server_url(CT_SERVER_ROOMS, "", url, sizeof(url)) == 1 && std::string(url).find("psrpt_rooms.php") != std::string::npos);
		CHECK(ct_server_url(CT_SERVER_ROOMS, " OFF ", url, sizeof(url)) == 1 && url[0] == 0);
		CHECK(ct_server_url(CT_SERVER_ROOMS, "rooms.example.org/list.php", url, sizeof(url)) == 1
			&& std::string(url) == "https://rooms.example.org/list.php");
		CHECK(ct_server_url(CT_SERVER_ROOMS, "http://rooms.example.org/list.php", url, sizeof(url)) == 0);
		CHECK(ct_server_url(CT_SERVER_ROOMS, "http://127.0.0.1:8080/list.php", url, sizeof(url)) == 1);
		CHECK(ct_server_url(CT_SERVER_ROOMS, "https:///x", url, sizeof(url)) == 0);
		CHECK(ct_server_url(CT_SERVER_PAGE, "", url, sizeof(url)) == 1 && std::string(url).rfind("https://", 0) == 0);
		CHECK(ct_server_url(CT_SERVER_PAGE, "example.org/play/", url, sizeof(url)) == 1 && std::string(url) == "https://example.org/play/");
		CHECK(ct_server_url(CT_SERVER_PAGE, "example.org/#x", url, sizeof(url)) == 0);
		CHECK(ct_protocol_version() > 0);
		CHECK(ct_jam_check("https://open.spotify.com/socialsession/abc") == 1);
		CHECK(ct_jam_check(" https://spotify.link/abc ") == 1);
		CHECK(ct_jam_check("https://open.spotify.com/") == 0);
		CHECK(ct_jam_check("https://evil.example/open.spotify.com/x") == 0);
		CHECK(ct_jam_check("http://open.spotify.com/x") == 0);
		// Recent sessions: no meeting point to ask, or no invite: unknown
		ct_callbacks none{};
		CHECK(ct_recent_look("controltogether://nothing", &none) == 0);
		CHECK(ct_recent_look("not an invite", &none) == 0);
	}

	// Hosting with one's own servers: the meeting point and the list asked are one's own, the invite
	// names the meeting point; Recent sessions' quiet look finds the host there (a meeting point in
	// this process keeps the notes), and no longer once it has gone
	{
		struct OwnMeet
		{
			std::mutex mutex;
			std::vector<std::string> urls;
			std::map<std::string, std::string> host_notes; // room -> the host's note
			bool Asked(const std::string &part)
			{
				std::lock_guard<std::mutex> lock(mutex);
				for(const std::string &u : urls)
					if(u.find(part) != std::string::npos)
						return true;
				return false;
			}
		} om;
		auto field = [](const std::string &body, const std::string &key) {
			const size_t at = body.find(key + "=");
			if(at == std::string::npos)
				return std::string();
			const size_t from = at + key.size() + 1;
			return body.substr(from, body.find('&', from) - from);
		};
		static std::function<std::string(const std::string &, const std::string &)> take;
		take = field;
		ct_callbacks mcb{};
		mcb.user = &om;
		mcb.http_post = [](void *u, void *answer, const char *url, const char *body, uint32_t) -> int {
			auto *m = static_cast<OwnMeet *>(u);
			std::lock_guard<std::mutex> lock(m->mutex);
			m->urls.push_back(url);
			std::string reply;
			if(std::string(url).find("own-meet") != std::string::npos)
			{
				const std::string room = take(body, "room"), role = take(body, "role"), note = take(body, "note");
				if(role == "h")
				{
					if(note.empty())
						m->host_notes.erase(room);
					else
						m->host_notes[room] = note;
					reply = "psrpt-meet 1\npoll 1000\n";
				}
				else
				{
					reply = "psrpt-meet 1\n";
					auto it = m->host_notes.find(room);
					if(it != m->host_notes.end())
						reply += "note " + it->second + "\n";
				}
			}
			else
				reply = "{\"ok\":true,\"poll\":5000}";
			ct_http_answer(answer, 200, reply.data(), reply.size());
			return 1;
		};
		char why[256] = "";
		ct_host *hs = ct_host_new("Own", nullptr, 0, 4, 0, &mcb, why, sizeof(why));
		CHECK(hs != nullptr);
		if(hs)
		{
			CHECK(ct_host_set_network(hs, 1, "off") == 1);
			CHECK(ct_host_set_servers(hs, "own-meet.example.org/meet.php", "https://own-rooms.example.org/rooms.php", "") == 1);
			CHECK(ct_host_set_servers(hs, "own-meet.example.org/meet.php", "http://own-rooms.example.org/rooms.php", "") == 0);
			CHECK(ct_host_set_servers(hs, "own-meet.example.org/meet.php", "https://own-rooms.example.org/rooms.php", "") == 1);
			ct_host_set_room(hs, "{\"public\":true,\"title\":\"Own\",\"game\":\"\",\"lang\":\"\",\"console\":\"\",\"cover\":\"\"}");
			char inv[1024] = "";
			CHECK(ct_host_start(hs, nullptr, inv, sizeof(inv), why, sizeof(why)) == 1);
			CHECK(std::string(inv).find("own-meet.example.org") != std::string::npos);
			CHECK(WaitFor([&] { return om.Asked("https://own-meet.example.org/meet.php") && om.Asked("https://own-rooms.example.org/rooms.php"); }, 8000));
			CHECK(!om.Asked("psrpt_rooms.php"));
			CHECK(WaitFor([&] { std::lock_guard<std::mutex> lock(om.mutex); return !om.host_notes.empty(); }, 8000));
			CHECK(ct_recent_look(inv, &mcb) == 1);
			ct_host_free(hs);
			{
				std::lock_guard<std::mutex> lock(om.mutex);
				om.host_notes.clear(); // the meeting point forgets a host that has gone
			}
			CHECK(ct_recent_look(inv, &mcb) == 2);
		}
	}

	CHECK(ct_stun_check("") == 1);
	CHECK(ct_stun_check("off") == 1);
	CHECK(ct_stun_check("stun.example.org:3478") == 1);
	CHECK(ct_stun_check("[::1]:3478") == 1);
	CHECK(ct_stun_check("[::1") == 0);
	CHECK(ct_stun_check(":3478") == 0);
	CHECK(ct_session_set_network(s, 1, "[::1") == 0);
	CHECK(ct_session_set_network(s, 0, "") == 1);
	// Our controller's look: a free colour, as everybody sees it
	CHECK(ct_session_set_look(s, CT_LOOK_COLOUR, "", "", "", nullptr, 0) == 0);
	// Supporter keys, this installation's key and proofs: what the looks page and the Hello use
	{
		int64_t until = -1;
		char why[128] = "";
		CHECK(ct_supporter_check("psrpt-s1.nonsense.nonsense", &until, why, sizeof(why)) == 0);
		CHECK(why[0] != '\0');
		uint8_t seed[32] = {};
		char pub[64] = "", again[64] = "", proof[512] = "";
		CHECK(ct_installation_new(seed, pub, sizeof(pub)) == 1);
		CHECK(std::strlen(pub) == 43);
		CHECK(ct_installation_public(seed, again, sizeof(again)) == 1);
		CHECK(std::string(pub) == again);
		CHECK(ct_proof_pick("psrpt-o1.not.one\n", seed, "night-drive", proof, sizeof(proof)) == 0);
		// No supporter's proof among them: no heart, and nothing of a key in the Hello
		CHECK(ct_session_set_supporter_proof(s, "psrpt-o1.not.one\n", seed) == 0);
		CHECK(ct_session_set_supporter_proof(s, nullptr, seed) == 0);
		// Nameplates: the ids in their order; none owned without a proof, and none sent without one
		// (no supporter's proof either)
		const std::string ids = ct_nameplate_ids();
		CHECK(ids.rfind("aurora,laurel,", 0) == 0 && ids.size() > 100 && ids.back() != ',');
		CHECK(ct_plate_owned("aurora", "psrpt-o1.not.one\n", seed) == 0);
		CHECK(ct_plate_owned("not-a-plate", nullptr, seed) == 0);
		CHECK(ct_session_set_plate(s, "aurora", "psrpt-o1.not.one\n", seed) == 0);
		CHECK(ct_session_set_plate(s, "nope", "", seed) == 0);
		CHECK(ct_session_set_plate(s, "", "", seed) == 0);
		// Entrances: none owned without a proof, none sent without one; Pop in is never worn
		CHECK(ct_entrance_owned("royal", "psrpt-o1.not.one\n", seed) == 0);
		CHECK(ct_entrance_owned("hello", nullptr, seed) == 0);
		CHECK(ct_entrance_owned("Not-One", nullptr, seed) == 0);
		CHECK(ct_session_set_entrance(s, "royal", "psrpt-o1.not.one\n", seed) == 0);
		CHECK(ct_session_set_entrance(s, "hello", "", seed) == 0);
		CHECK(ct_session_set_entrance(s, "", "", seed) == 0);
		CHECK(ct_session_set_entrance(nullptr, "royal", "", seed) == 0);
		// Bring your friends: an invite code signed, nothing else
		char vinst[64] = "", vsig[128] = "";
		CHECK(ct_vouch_sign(seed, "k7m2p9x4qa", vinst, sizeof(vinst), vsig, sizeof(vsig)) == 1);
		CHECK(std::string(vinst) == pub && std::strlen(vsig) == 86);
		CHECK(ct_vouch_sign(seed, "psrpt-own1", vinst, sizeof(vinst), vsig, sizeof(vsig)) == 0);
		CHECK(ct_vouch_sign(seed, "K7M2P9X4QA", vinst, sizeof(vinst), vsig, sizeof(vsig)) == 0);
		// Kept proofs: the fresh ones as they came, nothing broken added back
		char merged[1024] = "";
		CHECK(ct_proofs_merge("psrpt-o1.old.one", "psrpt-o1.a.b\npsrpt-o1.c.d\n", merged, sizeof(merged)) == 1);
		CHECK(std::string(merged) == "psrpt-o1.a.b\npsrpt-o1.c.d");
		char tiny[4] = "";
		CHECK(ct_proofs_merge("", "psrpt-o1.a.b", tiny, sizeof(tiny)) == 0);
	}
	// Emotes: the free pack always; a pack only with its proof, every one with a supporter's proof
	// (this build's proof key; none here without one); the controller's wheel on a pad
	{
		uint8_t seed[32] = {};
		char pub[64] = "", packs[128] = "";
		CHECK(ct_installation_new(seed, pub, sizeof(pub)) == 1);
		CHECK(ct_emote_packs(nullptr, seed, packs, sizeof(packs)) == 8);
		CHECK(std::string(packs) == "[\"free\"]");
		CHECK(ct_emote_packs("psrpt-o1.not.one\n", seed, packs, sizeof(packs)) > 0 && std::string(packs) == "[\"free\"]");
		char tiny[4] = "";
		CHECK(ct_emote_packs(nullptr, seed, tiny, sizeof(tiny)) == 8 && std::strlen(tiny) < sizeof(tiny));
		// A look's pack, its data handed over by the app: one of the packs, its names for the game night
		CHECK(ct_emote_pack_data("ct-look", "a,b,c,d,e,f,g,h", "gg,laugh,cheer,,surprise,,,cheer") == 1);
		CHECK(ct_emote_pack_data("ct-look-short", "a,b", ",") == 0);
		CHECK(ct_emote_pack_data("free", "a,b,c,d,e,f,g,h", ",,,,,,,") == 0);
		CHECK(coplay::EmoteNightName("ct-look", 1) == "laugh" && coplay::EmoteName("ct-look", 1) == "b");
		ct_session_set_emote_proofs(s, "psrpt-o1.not.one\n", seed);
		// Not connected: nothing goes
		CHECK(ct_session_emote(s, "free", 0) == 0);
		CHECK(ct_host_emote(nullptr, "free", 0) == 0);
		// Create held: it and what goes down with it stay out of the game; let go with nothing sent (none went:
		// not connected, but a press was made), no Create for the game
		const uint32_t share = 1u << 13, up = 1u << 6, cross = 1u << 0, r1 = 1u << 9;
		char chosen[32] = "x";
		ct_pad pad{};
		pad.buttons = cross;
		ct_emote_pad(s, nullptr, &pad, 1, "free,neon", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == cross && chosen[0] == '\0');
		pad.buttons = cross | share;
		ct_emote_pad(s, nullptr, &pad, 1, "free,neon", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == cross);
		pad.buttons = cross | share | up;
		ct_emote_pad(s, nullptr, &pad, 1, "free,neon", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == cross);
		pad.buttons = cross | share | r1;
		ct_emote_pad(s, nullptr, &pad, 1, "free,neon", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == cross && std::string(chosen) == "neon");
		pad.buttons = cross;
		ct_emote_pad(s, nullptr, &pad, 1, "free,neon", "neon", chosen, sizeof(chosen));
		CHECK(pad.buttons == cross);
		// A press of Create alone: the game gets it when let go, for a moment
		pad.buttons = share;
		ct_emote_pad(s, nullptr, &pad, 1, "free", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == 0);
		pad.buttons = 0;
		ct_emote_pad(s, nullptr, &pad, 1, "free", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == share);
		std::this_thread::sleep_for(std::chrono::milliseconds(120));
		pad.buttons = 0;
		ct_emote_pad(s, nullptr, &pad, 1, "free", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == 0);
		// Not in a session with others (or switched off): Create is the game's
		pad.buttons = share | up;
		ct_emote_pad(s, nullptr, &pad, 0, "free", "free", chosen, sizeof(chosen));
		CHECK(pad.buttons == (share | up));
	}
	std::vector<uint8_t> not_a_skin(200, 0x50);
	CHECK(ct_skin_check(not_a_skin.data(), not_a_skin.size()) == 0);
	// An emote pack is checked the same way (coplay/emotepack.h): nothing that is not the project's passes
	std::vector<uint8_t> not_a_pack(4000, 0x5a);
	std::memcpy(not_a_pack.data(), "PSEM\x01", 5);
	CHECK(ct_emote_pack_check(not_a_pack.data(), not_a_pack.size()) == 0);
	CHECK(ct_emote_pack_check(not_a_skin.data(), not_a_skin.size()) == 0);
	CHECK(ct_emote_pack_check(nullptr, 10) == 0);
	// And a nameplate's pictures (coplay/nameplateart.h)
	std::vector<uint8_t> not_a_plate(4000, 0x3c);
	std::memcpy(not_a_plate.data(), "PSPL\x01", 5);
	CHECK(ct_plate_art_check(not_a_plate.data(), not_a_plate.size()) == 0);
	CHECK(ct_plate_art_check(not_a_pack.data(), not_a_pack.size()) == 0);
	CHECK(ct_plate_art_check(nullptr, 10) == 0);
	// An entrance too (coplay/emotepack.h "PSEN"), and a pack is never an entrance
	std::vector<uint8_t> not_an_entrance(4000, 0x3c);
	std::memcpy(not_an_entrance.data(), "PSEN\x01", 5);
	CHECK(ct_entrance_check(not_an_entrance.data(), not_an_entrance.size()) == 0);
	CHECK(ct_entrance_check(not_a_pack.data(), not_a_pack.size()) == 0);
	CHECK(ct_entrance_check(nullptr, 10) == 0);
	CHECK(ct_session_set_look(s, CT_LOOK_COLOUR, "PS5 (cosmic red)", "", "", nullptr, 0) == 1);
	CHECK(ct_session_connect(s, err, sizeof(err)) == 1);
	CHECK(ct_session_set_network(s, 1, "") == 0); // too late once connected
	ct_session_start(s);

	// The state: the host and us, the picture's size
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.state.find("\"Nova\"") != std::string::npos && seen.state.find("\"Mika\"") != std::string::npos;
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(seen.mutex);
		CHECK(seen.state.find("\"width\":1280") != std::string::npos);
		CHECK(seen.state.find("\"desktop\":false") != std::string::npos);
		CHECK(seen.state.find("\"controller\":2") != std::string::npos);
	}
	char buf[2048];
	CHECK(ct_session_state_json(s, buf, sizeof(buf)) < sizeof(buf) && std::strstr(buf, "\"players\":[") != nullptr);

	// The picture: parameter sets first, then key and delta frames
	std::vector<uint8_t> config = Nal(0x67, 20, 1);
	std::vector<uint8_t> pps = Nal(0x68, 6, 2);
	config.insert(config.end(), pps.begin(), pps.end());
	host.PushVideo(config.data(), config.size(), 0, false);
	for(int i = 0; i < 30; i++)
	{
		std::vector<uint8_t> frame = Nal(i % 10 == 0 ? 0x65 : 0x41, 3000 + i * 100, static_cast<uint8_t>(i));
		host.PushVideo(frame.data(), frame.size(), 0, false);
		std::this_thread::sleep_for(std::chrono::milliseconds(16));
	}
	CHECK(WaitFor([&] { return seen.frames >= 30; }, 3000));
	CHECK(seen.keys >= 3);
	{
		std::lock_guard<std::mutex> lock(seen.mutex);
		CHECK(seen.config_codec == CT_CODEC_H264);
		CHECK(seen.config == config);
	}

	// A decoder that starts anew asks for a key frame
	// (the host lets one through while none is on its way from the console: asked until it is)
	const int asked_before = key_requests;
	int polls = 0;
	CHECK(WaitFor([&] {
		if(polls++ % 50 == 0)
			ct_session_request_keyframe(s);
		return key_requests > asked_before;
	}, 8000));

	// The sound: real Opus frames come out as 10 ms of stereo at 48 kHz
	int oerr = 0;
	OpusEncoder *enc = opus_encoder_create(48000, 2, OPUS_APPLICATION_AUDIO, &oerr);
	CHECK(enc != nullptr);
	std::vector<int16_t> pcm(480 * 2);
	for(size_t i = 0; i < pcm.size(); i++)
		pcm[i] = static_cast<int16_t>((i % 96) * 300);
	for(int i = 0; i < 20; i++)
	{
		uint8_t packet[1500];
		const int n = opus_encode(enc, pcm.data(), 480, packet, sizeof(packet));
		CHECK(n > 0);
		host.PushAudio(packet, static_cast<size_t>(n));
	}
	CHECK(WaitFor([&] { return seen.audio_frames >= 20; }, 3000));
	CHECK(seen.channels == 2 && seen.rate == 48000);

	// The room's music (stereo) and the host's voice (mono) come as streams of their own
	for(int i = 0; i < 10; i++)
	{
		uint8_t packet[1500];
		const int n = opus_encode(enc, pcm.data(), 480, packet, sizeof(packet));
		host.PushMusic(packet, static_cast<size_t>(n));
	}
	opus_encoder_destroy(enc);
	OpusEncoder *venc = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &oerr);
	std::vector<int16_t> mono(960, 1000);
	host.SetLocalMedia(kMediaVoice);
	for(int i = 0; i < 10; i++)
	{
		uint8_t packet[1500];
		const int n = opus_encode(venc, mono.data(), 960, packet, sizeof(packet));
		host.PushVoice(packet, static_cast<size_t>(n));
	}
	opus_encoder_destroy(venc);
	CHECK(WaitFor([&] { return seen.music_frames >= 5; }, 3000));
	CHECK(WaitFor([&] { return seen.voice_frames >= 5; }, 3000));

	// Our microphone: the host hears our voice
	std::atomic<int> heard{0};
	ct_session_set_mic(s, 1, 0);
	std::vector<int16_t> speech(441 * 4, 2000); // 40 ms at 44.1 kHz: resampled to two 20 ms frames
	ct_session_mic(s, speech.data(), speech.size(), 44100);
	CHECK(WaitFor([&] { return host_voice > 0; }, 3000));
	{
		// Half a second after the last loud moment (450 ms), quiet frames are left out
		std::vector<int16_t> hush(960 * 30, 0);
		ct_session_mic(s, hush.data(), hush.size(), 48000);
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		const int before = host_voice;
		ct_session_mic(s, hush.data(), hush.size(), 48000);
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		CHECK(host_voice == before);
		// A murmur under the mark too
		std::vector<int16_t> murmur(960 * 10, 100);
		ct_session_mic(s, murmur.data(), murmur.size(), 48000);
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		CHECK(host_voice == before);
		// Loud again: heard
		ct_session_mic(s, speech.data(), speech.size(), 44100);
		CHECK(WaitFor([&] { return host_voice > before; }, 3000));
	}
	(void)heard;

	// The controller: what we press reaches the host
	ct_pad pad{};
	pad.buttons = CT_BUTTON_CROSS;
	pad.left_x = 20000;
	ct_session_set_pad(s, &pad);
	CHECK(WaitFor([&] { return input_changes > 0; }, 3000));
	// The touchpad's fingers too (ct_session_set_touches: Touchpad from the D-pad, the controller's own)
	ct_touch fingers[2] = { { 5, 1900, 540 }, { -1, 0, 0 } };
	ct_session_set_touches(s, fingers);
	CHECK(WaitFor([&] {
		const PadState m = host.MixedInput();
		return m.touches[0].id >= 0 && m.touches[0].x == 1900 && m.touches[0].y == 540 && m.touches[1].id == -1;
	}, 3000));
	fingers[0].id = -1;
	ct_session_set_touches(s, fingers);
	CHECK(WaitFor([&] { return host.MixedInput().touches[0].id == -1; }, 3000));

	// Everybody's inputs, for the display on the game picture: ours among them; and our look
	ct_session_want_inputs(s, 1);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.inputs.find("\"buttons\":1,") != std::string::npos && seen.inputs.find("\"lx\":20000") != std::string::npos;
	}, 3000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.state.find("\"colour\":\"PS5 (cosmic red)\"") != std::string::npos;
	}, 3000));

	// Rumble from the console reaches our controller
	host.SetRumble(200, 50);
	CHECK(WaitFor([&] { return seen.rumbles > 0; }, 3000));
	CHECK(seen.rumble_left == 200);

	// The DualSense's haptics from the host's console reach the haptics callback: 10 ms of 16-bit
	// stereo at 3 kHz a packet, as a PS5 sends them (little-endian on the wire)
	std::vector<uint8_t> haptic(120);
	for(size_t i = 0; i < 60; i++)
	{
		const int16_t v = static_cast<int16_t>((i % 2 ? -250 : 250) * static_cast<int>(i));
		haptic[2 * i] = static_cast<uint8_t>(static_cast<uint16_t>(v) & 0xff);
		haptic[2 * i + 1] = static_cast<uint8_t>(static_cast<uint16_t>(v) >> 8);
	}
	for(int i = 0; i < 5; i++)
	{
		host.PushHaptics(haptic.data(), haptic.size());
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	CHECK(WaitFor([&] { return seen.haptics >= 3; }, 3000));
	CHECK(seen.haptics_frames == 30 && seen.haptics_rate == 3000);
	CHECK(seen.haptics_sample == -750);

	// The console's adaptive triggers, light bar and strength come as console events
	const uint8_t left[10] = { 0xff, 0x03, 0x05, 0, 0, 0, 0, 0, 0, 0 }, right[10] = { 2, 9, 7, 0, 0, 0, 0, 0, 40, 0 };
	host.SetHapticIntensity(2);
	host.SetTriggerIntensity(3);
	host.SetTriggerEffects(0x21, 0x26, left, right);
	const uint8_t rgb[3] = { 0, 0, 255 };
	host.SetLed(rgb);
	host.SetPlayerIndex(2);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.effects.find("\"typeLeft\":33,\"typeRight\":38,\"left\":[255,3,5,0,0,0,0,0,0,0],\"right\":[2,9,7,0,0,0,0,0,40,0]")
				!= std::string::npos
			&& seen.effects.find("{\"event\":\"intensity\",\"kind\":\"haptics\",\"value\":2}") != std::string::npos
			&& seen.effects.find("{\"event\":\"intensity\",\"kind\":\"triggers\",\"value\":3}") != std::string::npos
			&& seen.effects.find("{\"event\":\"led\",\"rgb\":[0,0,255]}") != std::string::npos
			&& seen.effects.find("{\"event\":\"player\",\"index\":2}") != std::string::npos;
	}, 3000));
	{
		// Each once: the state comes again and again, the events only when something changed
		std::lock_guard<std::mutex> lock(seen.mutex);
		const size_t first = seen.effects.find("\"typeLeft\":33");
		CHECK(first != std::string::npos && seen.effects.find("\"typeLeft\":33", first + 1) == std::string::npos);
	}

	// The chat, ours coming back from the host, and the host's
	CHECK(ct_session_chat(s, "Hi from the couch") != 0);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.chat.find("Hi from the couch") != std::string::npos && seen.chat.find("\"own\":true") != std::string::npos;
	}, 3000));
	host.SendChat("Welcome, Nova", ChatEmbed{}, {});
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.chat.find("Welcome, Nova") != std::string::npos && seen.chat.find("\"own\":false") != std::string::npos;
	}, 3000));

	CHECK(ct_session_stats_json(s, buf, sizeof(buf)) < sizeof(buf) && std::strstr(buf, "\"rtt\":") != nullptr);

	// Pictures: the host's arrives by its hash, which the state names; ours is in the state too
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return !seen.blob_hash.empty() && seen.state.find(seen.blob_hash) != std::string::npos;
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(seen.mutex);
		// two players with a picture: the host's and ours
		size_t n = 0;
		for(size_t at = seen.state.find("\"avatar\":\""); at != std::string::npos; at = seen.state.find("\"avatar\":\"", at + 1))
			if(seen.state[at + 10] != '"')
				n++;
		CHECK(n == 2);
	}

	// A reaction to the host's message, and an answer to it
	uint32_t welcome_seq = 0;
	{
		std::lock_guard<std::mutex> lock(seen.mutex);
		const size_t at = seen.chat.find("\"seq\":");
		if(at != std::string::npos)
			welcome_seq = static_cast<uint32_t>(std::atoi(seen.chat.c_str() + at + 6));
	}
	CHECK(welcome_seq != 0);
	ct_session_react(s, welcome_seq, "\xF0\x9F\x91\x8D", 1); // thumbs up
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.marks.find("\xF0\x9F\x91\x8D") != std::string::npos;
	}, 3000));
	CHECK(ct_session_chat_reply(s, "Thanks!", welcome_seq) != 0);
	CHECK(WaitFor([&] { return host_reply == welcome_seq; }, 3000));

	// Taking turns: the state says so
	host.SetMixMode(MixMode::LastActive);
	host.SetTurnPolicy(TurnPolicy::Turns);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.state.find("\"policy\":\"turns\"") != std::string::npos;
	}, 3000));
	ct_session_set_picture(s, 2); // the smaller picture: a host that offers none goes on as before
	ct_session_end_turn(s);

	// Webcams: the host's reaches us, ours reaches the host
	host.SetLocalMedia(kMediaVoice | kMediaCamera);
	const std::vector<uint8_t> cam = Picture(900, 0x33);
	for(int i = 0; i < 5; i++)
	{
		host.PushCamFrame(cam.data(), cam.size());
		std::this_thread::sleep_for(std::chrono::milliseconds(30));
	}
	CHECK(WaitFor([&] { return seen.cams > 0; }, 3000));
	ct_session_set_camera(s, 1);
	const std::vector<uint8_t> mine_cam = Picture(800, 0x44);
	CHECK(WaitFor([&] {
		ct_session_cam(s, mine_cam.data(), mine_cam.size());
		return host_cams > 0;
	}, 3000));

	// The room's music: what plays, and a control where the host lets guests
	MusicNow now;
	now.kind = kMusicFiles;
	now.playing = true;
	now.track = 7;
	now.title = "Calm Arpeggio";
	now.artist = "Mika";
	now.duration_ms = 180000;
	now.guests_control = true;
	host.SetMusicNow(now, {});
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.music.find("Calm Arpeggio") != std::string::npos && seen.music.find("\"guestsControl\":true") != std::string::npos;
	}, 3000));
	ct_session_music(s, 3, 7, 0); // next
	CHECK(WaitFor([&] { return host_music_actions > 0; }, 3000));

	// A room code: the alias for the list, and what the list keeps opened again
	const std::string code = RoomCode(hc.secret);
	uint8_t alias[64];
	char id[80];
	CHECK(ct_room_code_alias(code.c_str(), id, sizeof(id), alias) == 1);
	CHECK(std::strlen(id) == 64);
	friends::CodeAlias a;
	std::memcpy(a.id.data(), alias, 32);
	std::memcpy(a.key.data(), alias + 32, 32);
	friends::Bytes sealed;
	CHECK(SealRoomCode(a, link, "", sealed));
	static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	std::string text;
	for(size_t i = 0; i < sealed.size(); i += 3)
	{
		uint32_t v = sealed[i] << 16 | (i + 1 < sealed.size() ? sealed[i + 1] << 8 : 0) | (i + 2 < sealed.size() ? sealed[i + 2] : 0);
		text += b64[(v >> 18) & 63];
		text += b64[(v >> 12) & 63];
		if(i + 1 < sealed.size())
			text += b64[(v >> 6) & 63];
		if(i + 2 < sealed.size())
			text += b64[v & 63];
	}
	char opened[1024];
	CHECK(ct_room_code_open(code.c_str(), alias, text.c_str(), opened, sizeof(opened)) == 1);
	CHECK(link == opened);
	// As somebody types it, with spaces; another code's invite, or half of one, is handed to nobody
	CHECK(ct_room_code_open(friends::FormatFriendCode(code).c_str(), alias, text.c_str(), opened, sizeof(opened)) == 1);
	opened[0] = '\0';
	CHECK(ct_room_code_open("123456789012", alias, text.c_str(), opened, sizeof(opened)) == CT_ROOM_CODE_OTHER && !opened[0]);
	CHECK(ct_room_code_open(code.c_str(), alias, text.c_str(), opened, link.size()) == CT_ROOM_CODE_OTHER && !opened[0]);
	CHECK(ct_room_code_open(code.c_str(), alias, "AAAA", opened, sizeof(opened)) == 0);
	CHECK(ct_room_code_alias("12345", id, sizeof(id), alias) == 0);

	// The host ends: we hear it
	host.Stop();
	CHECK(WaitFor([&] { return seen.ended >= 0; }, 8000));
	ct_session_free(s);

	// A game computer of one's own: found at its address, paired with the PIN it shows, played
	{
		std::mutex gm;
		std::string gpin;
		std::map<GameComputerId, GcPairedApp> apps;
		std::atomic<int> gpads{0};
		GameComputerServer *srv = nullptr;
		GameComputerServerConfig gcfg;
		gcfg.port = 0;
		gcfg.info.id = RandomGameComputerId();
		gcfg.info.name = "steammachine";
		gcfg.info.kind = "steammachine";
		gcfg.info.system = "linux";
		gcfg.find_app = [&](const GameComputerId &id, GcPairedApp &out) {
			std::lock_guard<std::mutex> lock(gm);
			auto it = apps.find(id);
			if(it == apps.end())
				return false;
			out = it->second;
			return true;
		};
		// How long the next PIN waits after too many wrong ones, and whether it shows on its screen
		std::atomic<uint32_t> pin_waits{0};
		std::atomic<bool> pin_shows{true};
		gcfg.pin_wait = [&]() { return pin_waits.load(); };
		gcfg.open_pin = [&](const std::string &, bool &shown, uint32_t &left) {
			std::lock_guard<std::mutex> lock(gm);
			if(pin_waits > 0)
				return;
			gpin = RandomGameComputerPin();
			shown = pin_shows;
			left = 300;
		};
		gcfg.take_pin_try = [&](const Address &, std::string &out, bool &no_tries) {
			std::lock_guard<std::mutex> lock(gm);
			no_tries = pin_waits > 0;
			if(gpin.empty() || no_tries)
				return false;
			out = gpin;
			return true;
		};
		gcfg.on_paired = [&](const GcPairedApp &app) {
			std::lock_guard<std::mutex> lock(gm);
			apps[app.id] = app;
			gpin.clear();
		};
		// One's own (ctown.h): what the app asks in its Hello, and the rest of the controls
		std::mutex om;
		GcHello ohello;
		int ohellos = 0;
		std::vector<std::vector<PadState>> opads;
		std::vector<uint8_t> okinds;
		std::atomic<int> opower{0}, omode{0}, olaunch_op{0}, omic{0}, oupdates{0};
		gcfg.info.updates = true;
		gcfg.info.wake = { "02:00:00:00:00:01" };
		gcfg.on_pad_kinds = [&](const std::vector<uint8_t> &kinds) {
			std::lock_guard<std::mutex> lock(om);
			okinds = kinds;
		};
		gcfg.on_power = [&](uint32_t request, uint8_t action) {
			opower = action;
			std::thread([&, request, action] { srv->AnswerPower(request, action, false, "Not while a game saves."); }).detach();
		};
		gcfg.on_launch = [&](uint32_t request, uint8_t op, uint32_t) {
			olaunch_op = op;
			std::thread([&, request, op] {
				if(op == kGcLaunchList)
					srv->SendGames(request, { { 570, "Dota 2" }, { 1145360, "Hades \"II\"" } }, "");
				else
					srv->AnswerLaunch(request, op, true, "");
			}).detach();
		};
		gcfg.on_mode_switch = [&](uint8_t mode) { omode = mode; };
		gcfg.on_mic = [&](const uint8_t *, size_t) { omic++; };
		gcfg.list_targets = [] {
			GameComputerTarget t;
			t.kind = "window";
			t.handle = 7;
			t.title = "Steam \"Big\" Picture";
			t.app = "steam";
			t.width = 1920;
			t.height = 1080;
			t.game = true;
			return std::vector<GameComputerTarget>{ t };
		};
		gcfg.on_update_request = [&](const GcPairedApp &, std::string &text) {
			oupdates++;
			text = "Once nobody plays.";
			return GcUpdateAnswer::WillUpdate;
		};
		gcfg.on_session_request = [&](const GcPairedApp &, const GcHello &hello) {
			{
				std::lock_guard<std::mutex> lock(om);
				ohello = hello;
				ohellos++;
			}
			std::thread([&] {
				GcStatus st;
				st.width = 1280;
				st.height = 720;
				st.fps = 60;
				st.title = "Whole screen";
				st.game = "Celeste";
				st.pads = 4;
				st.mode = kGcModeGame;
				st.features = kGcFeaturePower | kGcFeatureLaunch | kGcFeatureMic | kGcFeatureDisplayMatch | kGcFeatureHevc | kGcFeaturePadPlayStation;
				AudioHeader a;
				a.valid = true;
				a.channels = 2;
				a.bits = 16;
				a.rate = 48000;
				a.frame_size = 480;
				srv->AcceptSession(st, a, VideoCodec::H264);
			}).detach();
		};
		gcfg.on_pads = [&](const std::vector<PadState> &p) {
			if(!p.empty() && (p[0].buttons & CT_BUTTON_CROSS))
				gpads++;
			std::lock_guard<std::mutex> lock(om);
			opads.push_back(p);
		};
		GameComputerServer server(gcfg);
		srv = &server;
		std::string gerr;
		CHECK(server.Start(&gerr));
		const std::string where = "127.0.0.1:" + std::to_string(server.Port());
		char list[2048] = "";
		CHECK(ct_gc_find(where.c_str(), 600, list, sizeof(list)) >= 1);
		CHECK(std::string(list).find("\"steammachine\"") != std::string::npos);
		// What wakes it and whether it updates itself, for its card (ctown.h)
		CHECK(std::string(list).find("\"wake\":[\"02:00:00:00:00:01\"]") != std::string::npos);
		CHECK(std::string(list).find("\"updates\":true") != std::string::npos);
		// Its id, as finding it told: pairing proves it is that one
		std::string host_id;
		{
			const std::string l = list;
			const size_t at = l.find("\"id\":\"");
			if(at != std::string::npos)
				host_id = l.substr(at + 6, 32);
		}
		CHECK(host_id == GameComputerIdToString(gcfg.info.id));
		char app_id[64] = "", pairing[512] = "", why[512] = "";
		ct_gc_new_app_id(app_id, sizeof(app_id));
		CHECK(std::strlen(app_id) == 32);
		CHECK(ct_gc_ask_pin(where.c_str(), app_id, "Phone", why, sizeof(why)) == 1);
		std::string shown;
		{
			std::lock_guard<std::mutex> lock(gm);
			shown = gpin;
		}
		CHECK(std::string(why).empty());
		// Too many wrong PINs there: how long the next one waits, asked for one and with one typed; and one
		// that only its own programs show
		pin_waits = 3000;
		CHECK(ct_gc_ask_pin(where.c_str(), app_id, "Phone", why, sizeof(why)) == 0);
		CHECK(std::string(why).find("It shows a new PIN in 50 minutes.") != std::string::npos);
		CHECK(std::string(why).find("or controltogether-host pair.") != std::string::npos);
		why[0] = '\0';
		CHECK(ct_gc_pair(where.c_str(), app_id, "Phone", host_id.c_str(), shown.c_str(), pairing, sizeof(pairing), why, sizeof(why)) == 0);
		CHECK(std::string(why).find("It shows a new PIN in 50 minutes.") != std::string::npos);
		pin_waits = 0;
		pin_shows = false;
		CHECK(ct_gc_ask_pin(where.c_str(), app_id, "Phone", why, sizeof(why)) == 0);
		CHECK(std::string(why).find("It shows no PIN on its screen.") == 0);
		{
			std::lock_guard<std::mutex> lock(gm);
			shown = gpin;
		}
		CHECK(ct_gc_pair(where.c_str(), app_id, "Phone", host_id.c_str(), "00000000", pairing, sizeof(pairing), why, sizeof(why)) == 0);
		{
			std::lock_guard<std::mutex> lock(gm);
			gpin = shown; // a wrong try took no PIN away here, but be sure it is up
		}
		CHECK(ct_gc_pair(where.c_str(), app_id, "Phone", host_id.c_str(), shown.c_str(), pairing, sizeof(pairing), why, sizeof(why)) == 1);
		CHECK(std::string(pairing).find("\"key\":\"") != std::string::npos);

		struct GcSeen
		{
			std::atomic<int> configs{0}, frames{0}, connected{0};
			std::mutex mutex;
			std::string events;
			bool Has(const char *text)
			{
				std::lock_guard<std::mutex> lock(mutex);
				return events.find(text) != std::string::npos;
			}
		} gseen;
		ct_callbacks gcb{};
		gcb.user = &gseen;
		gcb.video_config = [](void *u, int, int, int, const uint8_t *, size_t) { static_cast<GcSeen *>(u)->configs++; };
		gcb.video_frame = [](void *u, const uint8_t *, size_t, int, uint32_t) { static_cast<GcSeen *>(u)->frames++; };
		gcb.console = [](void *u, const char *json) {
			auto *g = static_cast<GcSeen *>(u);
			if(std::strstr(json, "\"connected\""))
				g->connected++;
			std::lock_guard<std::mutex> lock(g->mutex);
			g->events += json;
			g->events += "\n";
		};
		// What it shares, as it lists it (ctown.h)
		char targets[2048] = "";
		CHECK(ct_gc_targets(where.c_str(), app_id, pairing, 2000, targets, sizeof(targets), why, sizeof(why)) == 1);
		CHECK(std::string(targets).find("\"kind\":\"window\",\"handle\":\"7\"") != std::string::npos);
		CHECK(std::string(targets).find("Steam \\\"Big\\\" Picture") != std::string::npos);
		// Its update, asked from its card
		char words[256] = "";
		CHECK(ct_gc_update(where.c_str(), app_id, pairing, words, sizeof(words)) == 1);
		CHECK(std::string(words) == "Once nobody plays.");
		CHECK(oupdates == 1);
		ct_gc *gc = ct_gc_new(where.c_str(), app_id, "Phone", pairing, 720, 60, &gcb, why, sizeof(why));
		CHECK(gc != nullptr);
		if(gc)
		{
			// Its quality, what it shares and two players, as the Hello says them
			ct_gc_set_quality(gc, 0, CT_GC_FEATURE_HEVC, 1, 1);
			ct_gc_set_target(gc, "{\"kind\":\"window\",\"handle\":\"12345678901\",\"title\":\"Celeste \\\"Deluxe\\\"\",\"app\":\"celeste\",\"pid\":42}");
			ct_gc_set_players(gc, 2);
			CHECK(ct_gc_connect(gc, why, sizeof(why)) == 1);
			CHECK(gseen.connected == 1);
			{
				std::lock_guard<std::mutex> lock(om);
				CHECK(ohellos == 1);
				CHECK((ohello.features & kGcFeatureHevc) && (ohello.features & kGcFeatureHdr) && (ohello.features & kGcFeatureDisplayMatch));
				CHECK((ohello.features & kGcFeatureMic) && (ohello.features & kGcFeaturePower) && (ohello.features & kGcFeatureLaunch));
				CHECK(!(ohello.features & kGcFeatureAv1));
				// Auto at 720p60: where the desktop's Auto starts (about 7.8 Mbit/s)
				CHECK(ohello.kbps > 7000 && ohello.kbps < 9000);
				CHECK(ohello.pads == 2);
				CHECK(ohello.target.kind == "window" && ohello.target.handle == 12345678901ull && ohello.target.pid == 42);
				CHECK(ohello.target.title == "Celeste \"Deluxe\"" && ohello.target.app == "celeste");
			}
			const uint32_t features = ct_gc_features(gc);
			CHECK((features & CT_GC_FEATURE_POWER) && (features & CT_GC_FEATURE_LAUNCH) && (features & CT_GC_FEATURE_MIC));
			CHECK(ct_gc_takes_mic(gc) == 1);
			std::vector<uint8_t> sps = Nal(0x67, 20, 1), pps = Nal(0x68, 6, 2);
			std::vector<uint8_t> params = sps;
			params.insert(params.end(), pps.begin(), pps.end());
			const std::vector<uint8_t> idr = Nal(0x65, 900, 3);
			CHECK(WaitFor([&] {
				server.PushVideo(params.data(), params.size());
				server.PushVideo(idr.data(), idr.size());
				return gseen.configs > 0 && gseen.frames > 0;
			}, 4000));
			ct_pad gp{};
			gp.buttons = CT_BUTTON_CROSS;
			CHECK(WaitFor([&] {
				ct_gc_set_pad(gc, &gp, CT_CONTROLLER_DUALSENSE);
				return gpads > 0;
			}, 3000));
			char gstats[256];
			ct_gc_stats_json(gc, gstats, sizeof(gstats));
			CHECK(gstats[0] == '{' && std::strstr(gstats, "\"loss\":") != nullptr);

			// Two controllers in hand, each its own player, each plugged in as what it is
			{
				ct_pad two[2] = {};
				two[0].buttons = CT_BUTTON_CROSS;
				two[1].buttons = CT_BUTTON_CIRCLE;
				const int kinds[2] = { CT_CONTROLLER_DUALSENSE, CT_CONTROLLER_XBOX };
				CHECK(WaitFor([&] {
					ct_gc_set_pads(gc, two, kinds, 2);
					std::lock_guard<std::mutex> lock(om);
					return !opads.empty() && opads.back().size() == 2 && (opads.back()[1].buttons & CT_BUTTON_CIRCLE)
						&& okinds.size() == 2 && okinds[0] == kGcPadDualSense && okinds[1] == kGcPadXbox360;
				}, 3000));
			}
			// Its mode: Desktop Mode asked for, and the status that says it is there
			ct_gc_switch_mode(gc, 2);
			CHECK(WaitFor([&] { return omode == 2; }, 3000));
			{
				GcStatus st;
				st.width = 1280;
				st.height = 720;
				st.fps = 60;
				st.mode = kGcModeDesktop;
				st.switching = kGcSwitchingToDesktop;
				st.features = kGcFeaturePower | kGcFeatureLaunch | kGcFeatureMic | kGcFeaturePadPlayStation;
				server.SetStatus(st);
			}
			CHECK(WaitFor([&] { return gseen.Has("\"event\":\"modes\",\"mode\":2,\"switching\":1"); }, 3000));
			{
				GcStatus st;
				st.width = 1280;
				st.height = 720;
				st.fps = 60;
				st.mode = kGcModeDesktop;
				st.features = kGcFeaturePower | kGcFeatureLaunch | kGcFeatureMic | kGcFeaturePadPlayStation;
				server.SetStatus(st); // switched
			}
			CHECK(WaitFor([&] { return gseen.Has("\"event\":\"modes\",\"mode\":2,\"switching\":0"); }, 3000));
			// Restart: asked, and its answer that it cannot now
			CHECK(ct_gc_power(gc, 2) == 1);
			CHECK(WaitFor([&] { return opower == 2; }, 3000));
			CHECK(WaitFor([&] { return gseen.Has("\"event\":\"power\",\"action\":2,\"doing\":false,\"text\":\"Not while a game saves.\""); }, 3000));
			// Steam's games, and Big Picture started
			CHECK(ct_gc_list_games(gc) == 1);
			CHECK(WaitFor([&] { return gseen.Has("{\"appid\":1145360,\"name\":\"Hades \\\"II\\\"\"}"); }, 3000));
			CHECK(ct_gc_launch(gc, 0) == 1);
			CHECK(WaitFor([&] { return olaunch_op == kGcLaunchBigPicture && gseen.Has("\"event\":\"launch\",\"op\":2,\"ok\":true"); }, 3000));
			// Its microphone: a tenth of a second at 44.1 kHz comes out as 20 ms Opus frames there
			ct_gc_set_mic(gc, 1, 0);
			{
				std::vector<int16_t> tone(4410);
				for(size_t i = 0; i < tone.size(); i++)
					tone[i] = static_cast<int16_t>(8000 * std::sin(static_cast<double>(i) * 0.06));
				CHECK(WaitFor([&] {
					ct_gc_mic(gc, tone.data(), tone.size(), 44100);
					return omic >= 4;
				}, 3000));
				ct_gc_set_mic(gc, 1, 1); // muted: nothing more (once what was on its way came)
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
				const int before = omic;
				for(int i = 0; i < 5; i++)
					ct_gc_mic(gc, tone.data(), tone.size(), 44100);
				std::this_thread::sleep_for(std::chrono::milliseconds(200));
				CHECK(omic == before);
			}

			// Hosting from this device: the game computer shared with a friend who joins with the
			// invite, sees its picture, and plays on it
			struct HostSeen
			{
				std::mutex mutex;
				std::string state;
			} hseen;
			ct_callbacks hcb{};
			hcb.user = &hseen;
			hcb.state = [](void *u, const char *json) {
				auto *h = static_cast<HostSeen *>(u);
				std::lock_guard<std::mutex> lock(h->mutex);
				h->state = json;
			};
			ct_host *hs = ct_host_new("Phone", nullptr, 0, 4, 0, &hcb, why, sizeof(why));
			CHECK(hs != nullptr);
			char inv[1024] = "";
			CHECK(ct_host_start(hs, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
			ct_host_share_gc(hs, gc);
			struct FriendSeen
			{
				std::atomic<int> configs{0}, frames{0};
			} fseen;
			ct_callbacks fcb{};
			fcb.user = &fseen;
			fcb.video_config = [](void *u, int, int, int, const uint8_t *, size_t) { static_cast<FriendSeen *>(u)->configs++; };
			fcb.video_frame = [](void *u, const uint8_t *, size_t, int, uint32_t) { static_cast<FriendSeen *>(u)->frames++; };
			ct_session *fr = ct_session_new(inv, "Friend", 77, CT_CONTROLLER_XBOX, &fcb, why, sizeof(why));
			CHECK(fr != nullptr);
			if(fr)
			{
				CHECK(ct_session_connect(fr, why, sizeof(why)) == 1);
				ct_session_start(fr);
				CHECK(WaitFor([&] {
					std::lock_guard<std::mutex> lock(hseen.mutex);
					return hseen.state.find("\"Friend\"") != std::string::npos;
				}, 3000));
				CHECK(WaitFor([&] {
					server.PushVideo(params.data(), params.size());
					server.PushVideo(idr.data(), idr.size());
					return fseen.configs > 0 && fseen.frames > 0;
				}, 5000));
				ct_pad none{};
				ct_gc_set_pad(gc, &none, CT_CONTROLLER_DUALSENSE); // the host's own lets go
				const int before = gpads;
				ct_pad fp{};
				fp.buttons = CT_BUTTON_CROSS;
				CHECK(WaitFor([&] {
					ct_session_set_pad(fr, &fp);
					return gpads > before;
				}, 3000));
				ct_session_free(fr);
			}
			ct_host_free(hs);
			ct_gc_free(gc);
		}
		// Asleep (ctown.h): woken over the network first, told to the app; Cancel ends the waking at once
		{
			struct Asleep
			{
				std::atomic<int> waking{0};
			} aseen;
			ct_callbacks acb{};
			acb.user = &aseen;
			acb.console = [](void *u, const char *json) {
				if(std::strstr(json, "\"waking\""))
					static_cast<Asleep *>(u)->waking++;
			};
			ct_gc *asleep = ct_gc_new("127.0.0.1:9", app_id, "Phone", pairing, 720, 60, &acb, why, sizeof(why));
			CHECK(asleep != nullptr);
			if(asleep)
			{
				ct_gc_set_wake(asleep, "02:00:00:00:00:01,not-a-mac");
				std::thread canceller([&] {
					std::this_thread::sleep_for(std::chrono::milliseconds(1500));
					ct_gc_cancel(asleep);
				});
				const auto t0 = std::chrono::steady_clock::now();
				CHECK(ct_gc_connect(asleep, why, sizeof(why)) == 0);
				const auto took = std::chrono::steady_clock::now() - t0;
				canceller.join();
				CHECK(aseen.waking == 1);
				CHECK(took < std::chrono::seconds(8));
				ct_gc_free(asleep);
			}
		}
		server.Stop();
	}

	// The keyboard and the mouse as a controller: W pushes the left stick up, Space is Cross,
	// the mouse's left button R2, moving it the right stick; a key of nobody's is not taken
	{
		ct_keypad *kp = ct_keypad_new();
		CHECK(ct_keypad_press(kp, 0x1A, 1) == CT_KEYPAD_BOUND);
		CHECK(ct_keypad_press(kp, 0x2C, 1) == CT_KEYPAD_BOUND);
		CHECK(ct_keypad_press(kp, CT_KEYPAD_MOUSE + 1, 1) == CT_KEYPAD_BOUND);
		CHECK(ct_keypad_press(kp, 0x41, 1) == CT_KEYPAD_CATCH);
		CHECK(ct_keypad_press(kp, 0x41, 0) == CT_KEYPAD_BOUND);
		CHECK(ct_keypad_press(kp, 0x1D, 1) == CT_KEYPAD_NOTHING); // Z
		for(int i = 0; i < 6; i++)
			ct_keypad_move(kp, 20, 0, 1000 + static_cast<uint64_t>(i) * 4);
		ct_pad kpad{};
		ct_keypad_state(kp, 1024, &kpad);
		CHECK(kpad.left_y < -20000);
		CHECK(kpad.buttons & CT_BUTTON_CROSS);
		CHECK(kpad.r2 > 200);
		CHECK(kpad.right_x > 1000);
		ct_keypad_release_all(kp);
		ct_keypad_state(kp, 2000, &kpad);
		CHECK(kpad.left_y == 0 && kpad.buttons == 0);
		ct_keypad_free(kp);
	}

	// One's own console: looking finds nobody here, registering and playing where no console is
	// fail by themselves and say why
	{
		ct_finder *finder = ct_finder_new("127.0.0.1", [](void *, const char *) {}, nullptr);
		CHECK(finder != nullptr);
		ct_finder_free(finder);
		// Address by address: a stand-in for a PS5 at a known address, first awake, then in rest mode
		const int ps5 = socket(AF_INET, SOCK_DGRAM, 0);
		sockaddr_in here = {};
		here.sin_family = AF_INET;
		here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		here.sin_port = htons(9302);
		const timeval soon = { 0, 50000 };
		setsockopt(ps5, SOL_SOCKET, SO_RCVTIMEO, &soon, sizeof(soon));
		if(bind(ps5, reinterpret_cast<sockaddr *>(&here), sizeof(here)) == 0)
		{
			std::atomic<bool> quit{false}, rests{false};
			std::thread console([&] {
				char buf[512];
				while(!quit)
				{
					sockaddr_in from = {};
					socklen_t size = sizeof(from);
					if(recvfrom(ps5, buf, sizeof(buf), 0, reinterpret_cast<sockaddr *>(&from), &size) <= 0 || std::strncmp(buf, "SRCH", 4) != 0)
						continue;
					const std::string answer = std::string(rests ? "HTTP/1.1 620 Server Standby\n" : "HTTP/1.1 200 Ok\n")
						+ "host-id:0011223344AA\nhost-type:PS5\nhost-name:PS5-7\nhost-request-port:9295\ndevice-discovery-protocol-version:00030010\nsystem-version:07000000\n";
					sendto(ps5, answer.data(), answer.size(), 0, reinterpret_cast<sockaddr *>(&from), size);
				}
			});
			setenv("CTMOBILE_SEARCH_KNOWN_ONLY", "1", 1);
			struct Told { std::mutex mutex; std::string last; } told;
			if(ct_finder *each = ct_finder_new_each("localhost,", [](void *user, const char *json) {
					auto *t = static_cast<Told *>(user);
					std::lock_guard<std::mutex> lock(t->mutex);
					t->last = json;
				}, &told))
			{
				const auto says = [&](const char *what) { std::lock_guard<std::mutex> lock(told.mutex); return told.last.find(what) != std::string::npos; };
				CHECK(WaitFor([&] { return says("\"state\":\"ready\""); }, 5000));
				CHECK(says("\"host\":\"127.0.0.1\"") && says("\"id\":\"0011223344AA\""));
				rests = true;
				CHECK(WaitFor([&] { return says("\"state\":\"standby\""); }, 5000));
				CHECK(ct_finder_blocked(each) == 0);
				ct_finder_free(each);
			}
			quit = true;
			console.join();
		}
		close(ps5);
		char out[512] = "", why[256] = "";
		CHECK(ct_console_register("127.0.0.1", 1, 0, "AAAAAAAAAAA=", "1234", out, sizeof(out), why, sizeof(why)) == 0);
		CHECK(why[0] != '\0'); // the PIN has eight digits
		CHECK(ct_console_wake("127.0.0.1", 1, "not hex") == 0);
		CHECK(ct_console_new("127.0.0.1", 1, "{}", 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why)) == nullptr);
		struct Ended
		{
			std::atomic<int> reason{-1};
		} ended;
		ct_callbacks ccb{};
		ccb.user = &ended;
		ccb.ended = [](void *u, int reason) { static_cast<Ended *>(u)->reason = reason; };
		const char *reg = "{\"key\":\"61626364000000000000000000000000\",\"morning\":\"00112233445566778899aabbccddeeff\"}";
		ct_console *console = ct_console_new("127.0.0.1", 1, reg, 720, 60, CT_CODEC_H264, &ccb, why, sizeof(why));
		CHECK(console != nullptr);
		if(console)
		{
			// Its quality and microphone before it is up (ctown.h): kept, nothing sent yet
			ct_console_set_bitrate(console, 25000);
			ct_console_set_link(console, 5, 1);
			ct_console_set_mic(console, 1, 0);
			const int16_t hush[480] = {};
			ct_console_mic(console, hush, 480, 48000);
			CHECK(ct_console_start(console) == 1);
			CHECK(WaitFor([&] { return ended.reason >= 0; }, 15000));
			char stats[200];
			ct_console_stats_json(console, stats, sizeof(stats));
			CHECK(stats[0] == '{' && std::strstr(stats, "\"loss\":") != nullptr);
			ct_console_set_bitrate(console, 5000); // started: no longer taken
			ct_console_free(console);
		}
		// Wake up & play where nothing wakes: it waits for the console, says so, and Cancel ends the waiting at once
		{
			struct Waking
			{
				std::atomic<int> waking{0};
			} wseen;
			ct_callbacks wcb{};
			wcb.user = &wseen;
			wcb.console = [](void *u, const char *json) {
				if(std::strstr(json, "\"waking\""))
					static_cast<Waking *>(u)->waking++;
			};
			ct_console *resting = ct_console_new("127.0.0.1", 1, reg, 720, 60, CT_CODEC_H264, &wcb, why, sizeof(why));
			CHECK(resting != nullptr);
			if(resting)
			{
				ct_console_wake_first(resting);
				std::thread canceller([&] {
					std::this_thread::sleep_for(std::chrono::milliseconds(1500));
					ct_console_cancel(resting);
				});
				const auto t0 = std::chrono::steady_clock::now();
				CHECK(ct_console_connect(resting, why, sizeof(why)) == 0);
				CHECK(std::strcmp(why, "Cancelled.") == 0);
				CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5));
				canceller.join();
				CHECK(wseen.waking == 1);
				ct_console_free(resting);
			}
		}
		// Registering through PSN, without the PIN: not signed in, it says why at once
		why[0] = '\0';
		CHECK(ct_console_register_psn("", "AAAAAAAAAAA=", "", 0, "PS4-123", out, sizeof(out), why, sizeof(why)) == 0);
		CHECK(std::strstr(why, "Sign in") != nullptr);
	}

	// Away from home through PSN: without a token, an account id or the console's id it says why at
	// once; a console through PSN is made and freed without connecting (nothing goes on the network)
	{
		char out[4096] = "", why[256] = "", duid[64] = "";
		ct_psn_client_duid(duid, sizeof(duid));
		CHECK(std::strlen(duid) == 48 && std::strncmp(duid, "0000000700410080", 16) == 0);
		char duid2[64] = "";
		ct_psn_client_duid(duid2, sizeof(duid2));
		CHECK(std::strcmp(duid, duid2) != 0);
		CHECK(ct_psn_consoles("", out, sizeof(out), why, sizeof(why)) == 0);
		CHECK(std::strcmp(out, "[]") == 0 && std::strstr(why, "Sign in") != nullptr);
		CHECK(ct_psn_consoles(nullptr, out, sizeof(out), why, sizeof(why)) == 0);
		const char *ps5 = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
		const char *account = "AAAAAAAAAAA=";
		why[0] = '\0';
		CHECK(ct_console_new_psn("", account, ps5, 1, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why)) == nullptr);
		CHECK(std::strstr(why, "Sign in") != nullptr);
		why[0] = '\0';
		CHECK(ct_console_new_psn("token", "not an id", ps5, 1, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why)) == nullptr);
		CHECK(why[0] != '\0');
		why[0] = '\0';
		CHECK(ct_console_new_psn("token", account, "abc", 1, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why)) == nullptr);
		CHECK(why[0] != '\0');
		CHECK(ct_console_new_psn("token", account, "", 1, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why)) == nullptr);
		CHECK(ct_console_connect(nullptr, why, sizeof(why)) == 0 && why[0] != '\0');
		// The account's main PS4 needs no id of its own; a PS5 is made with its id; both freed unstarted
		ct_console *ps4c = ct_console_new_psn("token", account, "", 0, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why));
		CHECK(ps4c != nullptr);
		ct_console_free(ps4c);
		ct_console *psn = ct_console_new_psn("token", account, ps5, 1, 1080, 60, CT_CODEC_H265, nullptr, why, sizeof(why));
		CHECK(psn != nullptr);
		if(psn)
		{
			ct_pad idle{};
			ct_console_set_pad(psn, &idle); // not started: nothing goes anywhere
			ct_console_login_pin(psn, "1234");
			ct_console_request_keyframe(psn);
			ct_console_sleep(psn);
			char stats[200];
			ct_console_stats_json(psn, stats, sizeof(stats));
			CHECK(stats[0] == '{');
			ct_console_free(psn);
		}
		// Given up before it began (the app left while it was being made): it does not begin, at once,
		// and says so; not again either
		ct_console *gone = ct_console_new_psn("token", account, ps5, 1, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why));
		CHECK(gone != nullptr);
		if(gone)
		{
			ct_console_cancel(gone);
			const auto t0 = std::chrono::steady_clock::now();
			why[0] = '\0';
			CHECK(ct_console_connect(gone, why, sizeof(why)) == 0);
			CHECK(std::strcmp(why, "Cancelled.") == 0);
			CHECK(ct_console_start(gone) == 0);
			CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500));
			ct_console_free(gone);
		}
		ct_console_cancel(nullptr);
	}

	// Through PSN without a network (CTMOBILE_TEST_PSN_OFFLINE=1, in a container with none): connecting
	// fails by itself and says why, and giving up while it connects ends it soon
	if(const char *offline = std::getenv("CTMOBILE_TEST_PSN_OFFLINE"); offline && *offline == '1')
	{
		const char *ps5 = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
		struct Steps
		{
			std::mutex mutex;
			std::string seen;
		} steps;
		ct_callbacks pcb{};
		pcb.user = &steps;
		pcb.console = [](void *u, const char *json) {
			auto *st = static_cast<Steps *>(u);
			std::lock_guard<std::mutex> lock(st->mutex);
			st->seen += json;
		};
		char why[256] = "";
		ct_console *a = ct_console_new_psn("not-a-token", "AAAAAAAAAAA=", ps5, 1, 720, 60, CT_CODEC_H264, &pcb, why, sizeof(why));
		CHECK(a != nullptr);
		if(a)
		{
			const auto t0 = std::chrono::steady_clock::now();
			CHECK(ct_console_connect(a, why, sizeof(why)) == 0);
			std::printf("through PSN without a network: %s (%lld ms)\n", why, static_cast<long long>(
				std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()));
			CHECK(std::strstr(why, "PSN") != nullptr);
			{
				std::lock_guard<std::mutex> lock(steps.mutex);
				CHECK(steps.seen.find("\"step\":\"psn\"") != std::string::npos);
			}
			CHECK(ct_console_connect(a, why, sizeof(why)) == 0); // once
			ct_console_free(a);
		}
		// Given up while it connects (from another thread, as the apps' Leave): the connect ends soon and
		// says so, then it is freed
		ct_console *b = ct_console_new_psn("not-a-token", "AAAAAAAAAAA=", ps5, 1, 720, 60, CT_CODEC_H264, nullptr, why, sizeof(why));
		CHECK(b != nullptr);
		if(b)
		{
			std::atomic<int> result{-1};
			char bwhy[256] = "";
			std::thread t([&] { result = ct_console_connect(b, bwhy, sizeof(bwhy)); });
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			const auto t0 = std::chrono::steady_clock::now();
			ct_console_cancel(b);
			t.join();
			const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
			std::printf("through PSN, given up while connecting: %d, %s (%lld ms)\n", result.load(), bwhy, static_cast<long long>(ms));
			CHECK(result == 0 && bwhy[0] != '\0');
			CHECK(ms < 30000);
			ct_console_free(b);
		}
	}

	// Sharing this device: its screen and sound to a friend who joins with the invite (and watches),
	// the voice chat both ways, the room on the list of public rooms and its room code (a list of
	// our own in this process, which keeps what it is sent), friends in a web browser, the relay's settings
	{
		struct ListSeen
		{
			std::mutex mutex;
			std::vector<std::string> bodies;
			std::string state;
			std::atomic<int> keyframes{0}, voices{0}, taps{0}, cams{0};
			std::atomic<int> tap_x{0};
			bool Sent(const std::string &part)
			{
				std::lock_guard<std::mutex> lock(mutex);
				for(const std::string &b : bodies)
					if(b.find(part) != std::string::npos)
						return true;
				return false;
			}
			bool Says(const std::string &part)
			{
				std::lock_guard<std::mutex> lock(mutex);
				return state.find(part) != std::string::npos;
			}
		} ls;
		ct_callbacks hcb{};
		hcb.user = &ls;
		hcb.http_post = [](void *u, void *answer, const char *url, const char *body, uint32_t) -> int {
			auto *l = static_cast<ListSeen *>(u);
			if(std::string(url).find("psrpt_rooms.php") == std::string::npos)
				return MeetAnswers(answer, url);
			{
				std::lock_guard<std::mutex> lock(l->mutex);
				l->bodies.push_back(body);
			}
			const char *ok = "{\"ok\":true,\"poll\":5000,\"refresh\":15000,\"preview\":20000}";
			ct_http_answer(answer, 200, ok, std::strlen(ok));
			return 1;
		};
		hcb.state = [](void *u, const char *json) {
			auto *l = static_cast<ListSeen *>(u);
			std::lock_guard<std::mutex> lock(l->mutex);
			l->state = json;
		};
		hcb.keyframe = [](void *u) { static_cast<ListSeen *>(u)->keyframes++; };
		hcb.cam = [](void *u, int slot, const uint8_t *, size_t size) {
			if(slot > 0 && size > 0)
				static_cast<ListSeen *>(u)->cams++;
		};
		hcb.pointer = [](void *u, int, int buttons, int x, int, int, int gone) {
			auto *l = static_cast<ListSeen *>(u);
			if(!gone && (buttons & 1))
			{
				l->tap_x = x;
				l->taps++;
			}
		};
		hcb.audio = [](void *u, int stream, const int16_t *, size_t, int, int) {
			if(stream >= CT_STREAM_VOICE)
				static_cast<ListSeen *>(u)->voices++;
		};
		char why[256] = "";
		ct_host *hs = ct_host_new("Pocket", nullptr, 0, 4, 0, &hcb, why, sizeof(why));
		CHECK(hs != nullptr);
		CHECK(ct_relay_offered() == 1);
		why[0] = '\0';
		CHECK(ct_host_set_relay(hs, 2, "not a link", why, sizeof(why)) == 0);
		CHECK(why[0] != '\0');
		CHECK(ct_host_set_relay(hs, 1, "", why, sizeof(why)) == 0);
		CHECK(ct_host_set_relay(hs, 1, "aaaaaaaaaaaaaaaaaaaaaa", why, sizeof(why)) == 1); // an access key of the project's
		CHECK(ct_host_set_relay(hs, 0, nullptr, why, sizeof(why)) == 1);
		const int web = ct_host_set_web(hs, 1);
		std::printf("friends in a web browser: %s\n", web ? "this build can" : "not in this build");
		ct_host_set_room(hs, "{\"public\":true,\"title\":\"Phone & friends\",\"game\":\"Puzzle\",\"lang\":\"en\",\"console\":\"\","
			"\"cover\":\"https://image.api.playstation.com/vulcan/img/cover.png\"}");
		char inv[1024] = "";
		CHECK(ct_host_start(hs, "127.0.0.1", inv, sizeof(inv), why, sizeof(why)) == 1);
		ct_host_share_device(hs, 1280, 576, 30);
		CHECK(WaitFor([&] { return ls.Sent("action=announce") && ls.Sent("action=code"); }, 8000));
		CHECK(ls.Sent("title=Phone%20%26%20friends"));
		CHECK(ls.Sent("policy=open"));
		CHECK(ls.Sent("control=host"));
		CHECK(ls.Sent("players=1"));
		CHECK(ls.Sent("max=5"));
		CHECK(ls.Sent("invite=controltogether") || ls.Sent("invite=psrpt"));
		CHECK(WaitFor([&] { return ls.Says("\"listed\":true") && !ls.Says("\"code\":\"\""); }, 5000));
		CHECK(ls.Says("\"source\":\"device\""));
		CHECK(ls.Sent("cover=https%3A%2F%2Fimage.api.playstation.com%2Fvulcan%2Fimg%2Fcover.png"));
		// The list takes pictures: the game's, and the players'
		CHECK(WaitFor([&] { return ls.Says("\"previewMs\":20000"); }, 5000));
		const uint8_t jpeg[] = { 0xff, 0xd8, 0xff, 0xe0, 1, 2, 3, 4, 0xff, 0xd9 };
		ct_host_room_picture(hs, jpeg, sizeof(jpeg));
		const uint8_t *faces[] = { jpeg };
		const size_t face_sizes[] = { sizeof(jpeg) };
		ct_host_room_faces(hs, faces, face_sizes, 1);
		CHECK(WaitFor([&] { return ls.Sent("action=preview") && ls.Sent("action=faces"); }, 5000));
		CHECK(ls.Sent("image=_9j_4AECAwT_2Q"));
		if(web)
			CHECK(ls.Says("\"web\":\"https://"));

		struct FriendSeen
		{
			std::atomic<int> configs{0}, frames{0}, game{0}, voices{0}, hostCams{0};
		} fs;
		ct_callbacks fcb{};
		fcb.user = &fs;
		fcb.video_config = [](void *u, int, int, int, const uint8_t *, size_t) { static_cast<FriendSeen *>(u)->configs++; };
		fcb.video_frame = [](void *u, const uint8_t *, size_t, int, uint32_t) { static_cast<FriendSeen *>(u)->frames++; };
		fcb.audio = [](void *u, int stream, const int16_t *, size_t, int, int) {
			auto *f = static_cast<FriendSeen *>(u);
			if(stream == CT_STREAM_GAME)
				f->game++;
			else if(stream >= CT_STREAM_VOICE)
				f->voices++;
		};
		fcb.cam = [](void *u, int slot, const uint8_t *, size_t size) {
			if(slot == 0 && size > 0)
				static_cast<FriendSeen *>(u)->hostCams++;
		};
		ct_session *fr = ct_session_new(inv, "Viewer", 78, CT_CONTROLLER_DUALSENSE, &fcb, why, sizeof(why));
		CHECK(fr != nullptr);
		if(fr)
		{
			CHECK(ct_session_connect(fr, why, sizeof(why)) == 1);
			ct_session_start(fr);
			CHECK(WaitFor([&] { return ls.Says("\"Viewer\""); }, 3000));
			CHECK(ls.Says("\"mode\":\"host\"")); // only the host plays on a phone
			// The screen, as the device's encoder gives it: the parameter sets, then frames
			std::vector<uint8_t> params = Nal(0x67, 12, 0x42);
			const std::vector<uint8_t> pps = Nal(0x68, 4, 0x11);
			params.insert(params.end(), pps.begin(), pps.end());
			const std::vector<uint8_t> idr = Nal(0x65, 300, 0x23);
			CHECK(WaitFor([&] {
				ct_host_device_video(hs, params.data(), params.size());
				ct_host_device_video(hs, idr.data(), idr.size());
				return fs.configs > 0 && fs.frames > 0;
			}, 5000));
			CHECK(WaitFor([&] { return ls.keyframes > 0; }, 3000));
			// Its sound at 44.1 kHz, stereo
			std::vector<int16_t> tone(441 * 2);
			for(size_t i = 0; i < 441; i++)
				tone[i * 2] = tone[i * 2 + 1] = static_cast<int16_t>((i % 50) * 400 - 10000);
			CHECK(WaitFor([&] {
				ct_host_device_audio(hs, tone.data(), 441, 2, 44100);
				return fs.game > 3;
			}, 5000));
			// Talking both ways
			ct_session_set_mic(fr, 1, 0);
			ct_host_set_mic(hs, 1, 0);
			std::vector<int16_t> voice(960);
			for(size_t i = 0; i < voice.size(); i++)
				voice[i] = static_cast<int16_t>((i % 40) * 600 - 12000);
			CHECK(WaitFor([&] {
				ct_session_mic(fr, voice.data(), voice.size(), 48000);
				return ls.voices > 0;
			}, 5000));
			CHECK(WaitFor([&] {
				ct_host_mic(hs, voice.data(), voice.size(), 48000);
				return fs.voices > 0;
			}, 5000));
			// Webcams both ways: the friend's reaches the host's app, the host's the friend
			const std::vector<uint8_t> camJpeg = Picture(40, 9);
			ct_session_set_camera(fr, 1);
			CHECK(WaitFor([&] {
				ct_session_cam(fr, camJpeg.data(), camJpeg.size());
				return ls.cams > 0;
			}, 5000));
			ct_host_set_camera(hs, 1);
			CHECK(WaitFor([&] {
				ct_host_cam(hs, camJpeg.data(), camJpeg.size());
				return fs.hostCams > 0;
			}, 5000));
			ct_host_set_camera(hs, 0);
			// The list hears of the second player
			CHECK(WaitFor([&] { return ls.Sent("players=2"); }, 5000));
			// A friend the host lets touch the screen: their pointer reaches the app
			ct_host_set_desktop(hs, 1, 1);
			CHECK(WaitFor([&] { return ls.Says("\"desktop\":true"); }, 3000));
			CHECK(WaitFor([&] {
				ct_session_key_mouse(fr, 1, 0, 0, 0, 0, nullptr, 0, 1, 32768, 16000);
				return ls.taps > 0;
			}, 5000));
			CHECK(ls.tap_x == 32768);
			ct_session_free(fr);
		}
		ct_host_free(hs);
		// Off the list, and the code leads nowhere
		CHECK(ls.Sent("action=remove"));
		CHECK(ls.Sent("action=uncode"));
	}

	RoomExtras();
	RoomControls();
	GuestRests();
	JustTalk();
	HostTurnsEachChat();
	ViewerQueueHosting();
	ViewerQueueManager();

	std::printf("ctmobile %s: %s\n", ct_version(), failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
