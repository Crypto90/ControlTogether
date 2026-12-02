// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ctmobile against a real co-play host in the same process (loopback): joining with a link,
// the session's state, the picture's parameter sets and frames, the sound decoded, the chat both
// ways, the controller reaching the host, rumble, a room code, leaving.

#include "ctmobile.h"

#include <coplay/host.h>
#include <coplay/invite.h>
#include <coplay/roomcode.h>

#include <opus.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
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
	std::atomic<int> channels{0}, rate{0};
};

int main()
{
	// A host, as the desktop app runs it while sharing its console
	HostConfig hc;
	hc.port = 0;
	hc.secret = GenerateSecret();
	hc.name = "Mika";
	std::atomic<int> input_changes{0};
	std::atomic<int> key_requests{0};
	std::atomic<int> host_voice{0};
	std::vector<ChatMessage> host_chats;
	std::mutex host_mutex;
	HostCallbacks hcb;
	hcb.on_input_changed = [&] { input_changes++; };
	hcb.on_keyframe_needed = [&] { key_requests++; };
	hcb.on_voice = [&](uint8_t, const uint8_t *, size_t) { host_voice++; };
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

	char err[256] = "";
	CHECK(ct_session_new("not a link", "Nova", 1, CT_CONTROLLER_XBOX, &cb, err, sizeof(err)) == nullptr);
	CHECK(err[0] != '\0');

	ct_session *s = ct_session_new(link.c_str(), "Nova", 0x1234, CT_CONTROLLER_XBOX, &cb, err, sizeof(err));
	CHECK(s != nullptr);
	if(!s)
		return 1;
	CHECK(ct_session_connect(s, err, sizeof(err)) == 1);
	ct_session_start(s);

	// The state: the host and us, the picture's size
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(seen.mutex);
		return seen.state.find("\"Nova\"") != std::string::npos && seen.state.find("\"Mika\"") != std::string::npos;
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(seen.mutex);
		CHECK(seen.state.find("\"width\":1280") != std::string::npos);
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
	const int asked_before = key_requests;
	ct_session_request_keyframe(s);
	CHECK(WaitFor([&] { return key_requests > asked_before; }, 3000));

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

	// Rumble from the console reaches our controller
	host.SetRumble(200, 50);
	CHECK(WaitFor([&] { return seen.rumbles > 0; }, 3000));
	CHECK(seen.rumble_left == 200);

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

	std::printf("ctmobile %s: %s\n", ct_version(), failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
