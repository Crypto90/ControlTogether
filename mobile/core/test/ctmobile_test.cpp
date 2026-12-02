// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ctmobile against a real co-play host in the same process (loopback): joining with a link,
// the session's state, the picture's parameter sets and frames, the sound decoded, the chat both
// ways, the controller reaching the host, rumble, a room code, leaving.

#include "ctmobile.h"

#include <coplay/gamecomputer.h>
#include <coplay/host.h>
#include <coplay/invite.h>
#include <coplay/roomcode.h>

#include <opus.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <map>
#include <thread>
#include <vector>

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
}

int main()
{
	TestVideoColour();

	// A host, as the desktop app runs it while sharing its console
	HostConfig hc;
	hc.port = 0;
	hc.secret = GenerateSecret();
	hc.name = "Mika";
	hc.avatar = std::vector<uint8_t>(600, 0x42); // a picture: the guest gets it by its hash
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
	std::vector<uint8_t> mine(700, 0x17);
	ct_session_set_avatar(s, mine.data(), mine.size()); // our picture, in the Hello

	// Network & invites: what a settings page may type, and no meeting point (the invite's address only)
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
	}
	std::vector<uint8_t> not_a_skin(200, 0x50);
	CHECK(ct_skin_check(not_a_skin.data(), not_a_skin.size()) == 0);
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
	(void)heard;

	// The controller: what we press reaches the host
	ct_pad pad{};
	pad.buttons = CT_BUTTON_CROSS;
	pad.left_x = 20000;
	ct_session_set_pad(s, &pad);
	CHECK(WaitFor([&] { return input_changes > 0; }, 3000));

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
	std::vector<uint8_t> cam(900, 0x33);
	for(int i = 0; i < 5; i++)
	{
		host.PushCamFrame(cam.data(), cam.size());
		std::this_thread::sleep_for(std::chrono::milliseconds(30));
	}
	CHECK(WaitFor([&] { return seen.cams > 0; }, 3000));
	ct_session_set_camera(s, 1);
	std::vector<uint8_t> mine_cam(800, 0x44);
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
	CHECK(ct_room_code_open(alias, text.c_str(), opened, sizeof(opened)) == 1);
	CHECK(link == opened);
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
		gcfg.open_pin = [&](const std::string &, bool &shown, uint32_t &left) {
			std::lock_guard<std::mutex> lock(gm);
			gpin = RandomGameComputerPin();
			shown = true;
			left = 300;
		};
		gcfg.take_pin_try = [&](std::string &out, bool &) {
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
				st.title = "Whole screen";
				st.game = "Celeste";
				st.pads = 4;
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
		};
		GameComputerServer server(gcfg);
		srv = &server;
		std::string gerr;
		CHECK(server.Start(&gerr));
		const std::string where = "127.0.0.1:" + std::to_string(server.Port());
		char list[2048] = "";
		CHECK(ct_gc_find(where.c_str(), 600, list, sizeof(list)) >= 1);
		CHECK(std::string(list).find("\"steammachine\"") != std::string::npos);
		// Its id, as finding it told: pairing proves it is that one
		std::string host_id;
		{
			const std::string l = list;
			const size_t at = l.find("\"id\":\"");
			if(at != std::string::npos)
				host_id = l.substr(at + 6, 32);
		}
		CHECK(host_id == GameComputerIdToString(gcfg.info.id));
		char app_id[64] = "";
		ct_gc_new_app_id(app_id, sizeof(app_id));
		CHECK(std::strlen(app_id) == 32);
		CHECK(ct_gc_ask_pin(where.c_str(), app_id, "Phone") == 1);
		std::string shown;
		{
			std::lock_guard<std::mutex> lock(gm);
			shown = gpin;
		}
		char pairing[512] = "", why[256] = "";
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
		} gseen;
		ct_callbacks gcb{};
		gcb.user = &gseen;
		gcb.video_config = [](void *u, int, int, int, const uint8_t *, size_t) { static_cast<GcSeen *>(u)->configs++; };
		gcb.video_frame = [](void *u, const uint8_t *, size_t, int, uint32_t) { static_cast<GcSeen *>(u)->frames++; };
		gcb.console = [](void *u, const char *json) {
			if(std::strstr(json, "\"connected\""))
				static_cast<GcSeen *>(u)->connected++;
		};
		ct_gc *gc = ct_gc_new(where.c_str(), app_id, "Phone", pairing, 720, 60, &gcb, why, sizeof(why));
		CHECK(gc != nullptr);
		if(gc)
		{
			CHECK(ct_gc_connect(gc, why, sizeof(why)) == 1);
			CHECK(gseen.connected == 1);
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
			CHECK(gstats[0] == '{');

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
			CHECK(ct_console_start(console) == 1);
			CHECK(WaitFor([&] { return ended.reason >= 0; }, 15000));
			char stats[200];
			ct_console_stats_json(console, stats, sizeof(stats));
			CHECK(stats[0] == '{');
			ct_console_free(console);
		}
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
			std::atomic<int> keyframes{0}, voices{0}, taps{0};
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
				return 0; // the meeting point: none here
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
			std::atomic<int> configs{0}, frames{0}, game{0}, voices{0};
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

	std::printf("ctmobile %s: %s\n", ct_version(), failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
