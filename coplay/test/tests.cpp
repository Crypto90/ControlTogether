// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Tests for the co-play library. The network tests run a real host and real
// clients against each other over UDP on the loopback interface.

#include <ctime>

#include <coplay/blob.h>
#include <coplay/client.h>
#include <coplay/clip.h>
#include <coplay/desktop.h>
#include <coplay/friends_crypto.h>
#include <coplay/gamecomputer.h>
#include <coplay/gamecomputer_pads.h>
#include <coplay/gamecomputer_steam.h>
#include <coplay/highlights.h>
#include <coplay/host.h>
#include <coplay/hostproof.h>
#include <coplay/imagecheck.h>
#include <coplay/invite.h>
#include <coplay/media.h>
#include <coplay/meet.h>
#include <coplay/mixer.h>
#include <coplay/picture.h>
#include <coplay/reachhelp.h>
#include <coplay/relay.h>
#include <coplay/roomcode.h>
#include <coplay/skin.h>
#include <coplay/emotepack.h>
#include <coplay/nameplateart.h>
#include <coplay/entrances.h>
#include <coplay/socket.h>
#include <coplay/stun.h>
#include <coplay/supporter.h>
#include <coplay/ownership.h>
#include <coplay/video.h>
#include <coplay/web.h>
#include <coplay/companion.h>
#include <coplay/viewerqueue.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <set>
#include <vector>

#include <openssl/bn.h>
// Some builds of OpenSSL define U64(C) as C##ULL, which takes the name of ByteWriter's U64
#ifdef U64
#undef U64
#endif

using namespace coplay;

static int g_checks = 0;
static int g_failed = 0;

#define CHECK(cond) \
	do \
	{ \
		g_checks++; \
		if(!(cond)) \
		{ \
			g_failed++; \
			std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			std::fflush(stdout); \
		} \
	} while(0)

struct TestCase
{
	const char *name;
	void (*fn)();
};

static std::vector<TestCase> &Registry()
{
	static std::vector<TestCase> tests;
	return tests;
}

struct Registrar
{
	Registrar(const char *name, void (*fn)()) { Registry().push_back({ name, fn }); }
};

#define TEST(name) \
	static void name(); \
	static Registrar registrar_##name(#name, name); \
	static void name()

static bool WaitFor(const std::function<bool()> &pred, int timeout_ms)
{
	auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
	while(std::chrono::steady_clock::now() < deadline)
	{
		if(pred())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return pred();
}

static void SleepMs(int ms)
{
	std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

// ---------------------------------------------------------------- bytes / protocol

TEST(bytes_round_trip)
{
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	w.U8(0xab);
	w.U16(0x1234);
	w.U32(0xdeadbeef);
	w.U64(0x0123456789abcdefull);
	w.I16(-12345);
	w.I8(-1);
	w.F32(3.5f);
	w.Str8("hello");
	CHECK(buf[1] == 0x12 && buf[2] == 0x34); // big endian

	ByteReader r(buf.data(), buf.size());
	CHECK(r.U8() == 0xab);
	CHECK(r.U16() == 0x1234);
	CHECK(r.U32() == 0xdeadbeef);
	CHECK(r.U64() == 0x0123456789abcdefull);
	CHECK(r.I16() == -12345);
	CHECK(r.I8() == -1);
	CHECK(r.F32() == 3.5f);
	CHECK(r.Str8() == "hello");
	CHECK(r.ok());
	CHECK(r.remaining() == 0);
	CHECK(r.U8() == 0);
	CHECK(!r.ok());
}

TEST(bytes_reader_never_reads_past_end)
{
	uint8_t data[3] = { 1, 2, 3 };
	ByteReader r(data, sizeof(data));
	CHECK(r.U32() == 0);
	CHECK(!r.ok());
	CHECK(r.U8() == 0); // stays failed
	// a string whose length byte promises more than there is
	uint8_t text[3] = { 5, 'a', 'b' };
	ByteReader s(text, sizeof(text));
	CHECK(s.Str8().empty());
	CHECK(!s.ok());
}

TEST(pad_state_round_trip)
{
	PadState a;
	a.buttons = kButtonCross | kButtonR1 | kButtonPs;
	a.l2 = 200;
	a.r2 = 3;
	a.left_x = -32768;
	a.left_y = 32767;
	a.right_x = 1234;
	a.right_y = -4321;
	a.touch_id_next = 5;
	a.touches[0] = { 1000, 500, 4 };
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WritePadState(w, a);
	size_t without_motion = buf.size();
	PadState b;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadPadState(r, b));
	CHECK(a == b);
	CHECK(!b.HasMotion());

	a.gyro[0] = 0.25f;
	a.accel[1] = 0.9f;
	a.orient[3] = 0.7f;
	buf.clear();
	ByteWriter w2(buf);
	WritePadState(w2, a);
	CHECK(buf.size() == without_motion + 40);
	ByteReader r2(buf.data(), buf.size());
	CHECK(ReadPadState(r2, b));
	CHECK(a == b);
	CHECK(b.HasMotion());

	// truncated
	ByteReader r3(buf.data(), buf.size() - 1);
	CHECK(!ReadPadState(r3, b));
}

TEST(pad_state_rejects_non_finite_motion)
{
	// A local controller never produces NaN, so craft the bytes a hostile peer would send
	PadState a;
	a.gyro[0] = 1.0f;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WritePadState(w, a);
	PadState b;
	ByteReader ok(buf.data(), buf.size());
	CHECK(ReadPadState(ok, b));
	const size_t gyro1_offset = 1 + 4 + 2 + 8 + 1 + 10 + 4;
	CHECK(buf.size() == gyro1_offset - 4 + 40);
	const uint8_t nan_bits[4] = { 0x7f, 0xc0, 0x00, 0x00 };
	std::memcpy(buf.data() + gyro1_offset, nan_bits, 4);
	ByteReader r(buf.data(), buf.size());
	CHECK(!ReadPadState(r, b));
	const uint8_t inf_bits[4] = { 0x7f, 0x80, 0x00, 0x00 };
	std::memcpy(buf.data() + gyro1_offset, inf_bits, 4);
	ByteReader r2(buf.data(), buf.size());
	CHECK(!ReadPadState(r2, b));
}

TEST(session_state_round_trip)
{
	SessionState s;
	s.state_seq = 77;
	s.stream.codec = VideoCodec::H265Hdr;
	s.stream.width = 1920;
	s.stream.height = 1080;
	s.stream.fps = 60;
	s.stream.dualsense = true;
	s.audio.valid = true;
	s.audio.channels = 2;
	s.audio.bits = 16;
	s.audio.rate = 48000;
	s.audio.frame_size = 480;
	s.video_config_id = 3;
	s.feedback.rumble_seq = 9;
	s.feedback.rumble_left = 255;
	s.feedback.trigger_seq = 2;
	s.feedback.trigger_type_right = 0x21;
	s.feedback.trigger_right[9] = 42;
	s.feedback.led = { 1, 2, 3 };
	s.feedback.motion_reset_seq = 4;
	s.mix_mode = MixMode::LastActive;
	s.your_slot = 2;
	s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nico" });
	s.participants.push_back({ 2, kParticipantCanControl | kParticipantInControl, "Friend" });
	s.participants[1].media = kMediaVoice | kMediaCamera;

	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	CHECK(buf.size() <= kMaxPayload);

	SessionState t;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, t));
	CHECK(t.state_seq == 77);
	CHECK(t.stream == s.stream);
	CHECK(t.audio == s.audio);
	CHECK(t.video_config_id == 3);
	CHECK(t.feedback.rumble_seq == 9 && t.feedback.rumble_left == 255);
	CHECK(t.feedback.trigger_type_right == 0x21 && t.feedback.trigger_right[9] == 42);
	CHECK(t.feedback.led[2] == 3 && t.feedback.motion_reset_seq == 4);
	CHECK(t.mix_mode == MixMode::LastActive);
	CHECK(t.your_slot == 2);
	CHECK(t.participants.size() == 2 && t.participants[1].name == "Friend");
	CHECK(t.participants[1].flags == (kParticipantCanControl | kParticipantInControl));
	CHECK(t.participants[0].media == 0 && t.participants[1].media == (kMediaVoice | kMediaCamera));

	for(size_t cut = 0; cut < buf.size(); cut++)
	{
		ByteReader rc(buf.data(), cut);
		CHECK(!ReadSessionState(rc, t));
	}
}

TEST(session_state_carries_the_game_source_and_each_own_mode)
{
	SessionState s;
	s.stream.source = GameSource::XboxApp;
	s.mix_mode = MixMode::EachOwn;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	SessionState t;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, t));
	CHECK(t.stream.source == GameSource::XboxApp && t.stream == s.stream);
	CHECK(t.mix_mode == MixMode::EachOwn);
	s.stream.source = GameSource::Computer;
	buf.clear();
	ByteWriter w2(buf);
	WriteSessionState(w2, s);
	ByteReader r2(buf.data(), buf.size());
	CHECK(ReadSessionState(r2, t) && t.stream.source == GameSource::Computer);
}

TEST(session_state_says_just_talk_in_words_older_apps_read)
{
	// No game: this computer as the source with no picture size, which an app that does not
	// know "Just talk" reads as a session from a computer that sends no picture yet
	SessionState s;
	s.stream = StreamInfo();
	s.stream.source = GameSource::Computer;
	CHECK(s.stream.TalkOnly());
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	SessionState t;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, t) && t.stream.TalkOnly());
	// A game on a computer, a console, or a console's picture size alone are not
	StreamInfo game;
	game.source = GameSource::Computer;
	game.width = 1920;
	game.height = 1080;
	CHECK(!game.TalkOnly());
	StreamInfo console;
	console.source = GameSource::Console;
	CHECK(!console.TalkOnly());
}

TEST(session_state_says_who_plays_in_words_older_apps_skip)
{
	SessionState s;
	s.state_seq = 5;
	s.mix_mode = MixMode::LastActive;
	s.your_slot = 1;
	s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nico" });
	s.participants.push_back({ 1, kParticipantCanControl | kParticipantInControl, "Friend" });
	s.has_control = true;
	s.control.policy = TurnPolicy::Turns;
	s.control.flags = kControlPaused | kControlNoSystemButtons | kControlSkipAbsent;
	s.control.holder = 1;
	s.control.next = 0;
	s.control.turn_ms = 600000;
	s.control.left_ms = 123456;
	s.control.order = { 1, 0 };

	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	SessionState t;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, t));
	CHECK(t.has_control && t.control == s.control);
	CHECK(t.participants.size() == 2 && t.participants[1].name == "Friend");

	// What older versions read: the same state, ending after the players
	SessionState plain = s;
	plain.has_control = false;
	std::vector<uint8_t> old;
	ByteWriter wo(old);
	WriteSessionState(wo, plain);
	CHECK(old.size() < buf.size() && std::equal(old.begin(), old.end(), buf.begin()));
	ByteReader ro(old.data(), old.size());
	CHECK(ReadSessionState(ro, t));
	CHECK(!t.has_control && t.control.policy == TurnPolicy::PickUp && t.control.holder == kNoSlot);
	// Cut inside the part about who plays: broken, not "whoever picks up"
	for(size_t cut = old.size() + 1; cut < buf.size(); cut++)
	{
		ByteReader rc(buf.data(), cut);
		CHECK(!ReadSessionState(rc, t));
	}
	// A way of choosing that comes later reads as "whoever picks up"
	std::vector<uint8_t> later = buf;
	later[old.size()] = 9;
	ByteReader rl(later.data(), later.size());
	CHECK(ReadSessionState(rl, t));
	CHECK(t.has_control && t.control.policy == TurnPolicy::PickUp && t.control.holder == kNoSlot && t.control.next == kNoSlot);
	// More that a later version adds behind it is skipped
	std::vector<uint8_t> more = buf;
	more.push_back(1);
	more.push_back(2);
	ByteReader rm(more.data(), more.size());
	CHECK(ReadSessionState(rm, t));
	CHECK(t.control == s.control);
	// An order longer than the room is broken
	std::vector<uint8_t> long_order = old;
	ByteWriter wl(long_order);
	wl.U8(2);
	wl.U8(0);
	wl.U8(0);
	wl.U8(kNoSlot);
	wl.U32(0);
	wl.U32(0);
	wl.U8(static_cast<uint8_t>(kMaxGuests + 2));
	for(size_t i = 0; i < kMaxGuests + 2; i++)
		wl.U8(static_cast<uint8_t>(i));
	ByteReader rlo(long_order.data(), long_order.size());
	CHECK(!ReadSessionState(rlo, t));
}

TEST(control_request_round_trip)
{
	ControlRequest c;
	c.seq = 0xfffe;
	c.action = ControlAction::PassTo;
	c.slot = 3;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteControlRequest(w, c);
	ControlRequest d;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadControlRequest(r, d));
	CHECK(d.seq == 0xfffe && d.action == ControlAction::PassTo && d.slot == 3);
	buf[2] = 0;
	ByteReader r0(buf.data(), buf.size());
	CHECK(!ReadControlRequest(r0, d));
	buf[2] = 3;
	ByteReader r3(buf.data(), buf.size());
	CHECK(!ReadControlRequest(r3, d));
	ByteReader rs(buf.data(), 3);
	CHECK(!ReadControlRequest(rs, d));
}

TEST(largest_session_state_fits_one_packet)
{
	SessionState s;
	for(uint8_t i = 0; i <= kMaxGuests; i++)
		s.participants.push_back({ i, 0xff, std::string(kMaxNameLength, 'x') });
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	CHECK(buf.size() <= kMaxPayload);
}

TEST(stats_report_round_trip)
{
	StatsReport a;
	a.fps_x10 = 598;
	a.shown_fps_x10 = 600;
	a.kbps = 18250;
	a.loss_permille = 3;
	a.frame_time_x10 = 167;
	a.jitter_x10 = 21;
	a.decode_x10 = 32;
	a.frames_lost = 2;
	a.frames_dropped = kStatUnknown32;
	for(int i = 0; i < 60; i++)
		a.frame_times.push_back(static_cast<uint8_t>(33 + i % 3));
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteStatsReport(w, a);
	CHECK(buf.size() <= kMaxPayload);
	CHECK(buf[0] == kStatsReportVersion);
	StatsReport b;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadStatsReport(r, b));
	CHECK(b.fps_x10 == 598 && b.shown_fps_x10 == 600 && b.kbps == 18250 && b.loss_permille == 3);
	CHECK(b.frame_time_x10 == 167 && b.jitter_x10 == 21 && b.decode_x10 == 32);
	CHECK(b.frames_lost == 2 && b.frames_dropped == kStatUnknown32);
	CHECK(b.frame_times == a.frame_times);

	// A newer version adds at the end: what this one knows is read, the rest skipped
	std::vector<uint8_t> newer = buf;
	newer[0] = kStatsReportVersion + 1;
	newer.push_back(7);
	newer.push_back(8);
	StatsReport c;
	ByteReader rn(newer.data(), newer.size());
	CHECK(ReadStatsReport(rn, c) && c.fps_x10 == 598 && c.frame_times == a.frame_times);

	// No version 0, nothing cut short, no more frame times than one report carries
	std::vector<uint8_t> zero = buf;
	zero[0] = 0;
	ByteReader rz(zero.data(), zero.size());
	CHECK(!ReadStatsReport(rz, c));
	ByteReader rs(buf.data(), buf.size() - 1);
	CHECK(!ReadStatsReport(rs, c));
	std::vector<uint8_t> many = buf;
	many.resize(buf.size() - a.frame_times.size() - 1);
	many.push_back(static_cast<uint8_t>(kMaxReportFrameTimes + 1));
	many.resize(many.size() + kMaxReportFrameTimes + 1, 33);
	ByteReader rm(many.data(), many.size());
	CHECK(!ReadStatsReport(rm, c));

	// The writer keeps the newest ones where there are more; a loss beyond everything is none
	StatsReport d;
	d.loss_permille = 1500;
	for(size_t i = 0; i < kMaxReportFrameTimes + 10; i++)
		d.frame_times.push_back(static_cast<uint8_t>(i % 200));
	buf.clear();
	ByteWriter w2(buf);
	WriteStatsReport(w2, d);
	CHECK(buf.size() <= kMaxPayload);
	ByteReader r2(buf.data(), buf.size());
	CHECK(ReadStatsReport(r2, c));
	CHECK(c.frame_times.size() == kMaxReportFrameTimes && c.frame_times.front() == 10);
	CHECK(c.loss_permille == kStatUnknown16);

	// Frame times in halves of a millisecond, 127.5 ms and longer the last step
	CHECK(FrameTimeStep(16667) == 33);
	CHECK(FrameTimeStep(8333) == 17);
	CHECK(FrameTimeStep(0) == 0);
	CHECK(FrameTimeStep(127500) == 255 && FrameTimeStep(900000) == 255);
}

TEST(nack_round_trip_and_split)
{
	std::vector<NackEntry> entries;
	entries.push_back({ 10, { 1, 2, 3 } });
	entries.push_back({ 11, {} });
	NackEntry big;
	big.frame_seq = 12;
	for(uint16_t i = 0; i < 500; i++)
		big.fragments.push_back(i);
	entries.push_back(big);
	entries.push_back(big);

	std::vector<NackEntry> all;
	size_t first = 0;
	int packets = 0;
	while(first < entries.size())
	{
		std::vector<uint8_t> buf;
		ByteWriter w(buf);
		size_t n = WriteNack(w, entries, first, kMaxPayload);
		CHECK(n > 0);
		if(!n)
			break;
		CHECK(buf.size() <= kMaxPayload);
		std::vector<NackEntry> got;
		ByteReader r(buf.data(), buf.size());
		CHECK(ReadNack(r, got));
		all.insert(all.end(), got.begin(), got.end());
		first += n;
		packets++;
	}
	CHECK(packets == 2);
	CHECK(all.size() == 4);
	CHECK(all[0].frame_seq == 10 && all[0].fragments.size() == 3 && all[0].fragments[2] == 3);
	CHECK(all[1].frame_seq == 11 && all[1].fragments.empty());
	CHECK(all[3].fragments.size() == 500 && all[3].fragments[499] == 499);
}

// ---------------------------------------------------------------- crypto

TEST(hkdf_matches_rfc5869_test_vector_1)
{
	uint8_t ikm[22];
	std::memset(ikm, 0x0b, sizeof(ikm));
	uint8_t salt[13];
	for(uint8_t i = 0; i < 13; i++)
		salt[i] = i;
	std::string info;
	for(int i = 0xf0; i <= 0xf9; i++)
		info.push_back(static_cast<char>(i));
	Key okm = HkdfSha256(ikm, sizeof(ikm), salt, sizeof(salt), info);
	static const uint8_t expected[32] = {
		0x3c, 0xb2, 0x5f, 0x25, 0xfa, 0xac, 0xd5, 0x7a, 0x90, 0x43, 0x4f, 0x64, 0xd0, 0x36, 0x2f, 0x2a,
		0x2d, 0x2d, 0x0a, 0x90, 0xcf, 0x1a, 0x5a, 0x4c, 0x5d, 0xb0, 0x2d, 0x56, 0xec, 0xc4, 0xc5, 0xbf
	};
	CHECK(std::memcmp(okm.data(), expected, 32) == 0);
}

TEST(session_keys_differ_per_direction_and_nonce)
{
	Secret secret = GenerateSecret();
	HandshakeNonce a{}, b{};
	a[0] = 1;
	b[0] = 2;
	SessionKeys k1 = DeriveSessionKeys(secret, a, b);
	SessionKeys k2 = DeriveSessionKeys(secret, b, a);
	CHECK(k1.guest_to_host != k1.host_to_guest);
	CHECK(k1.guest_to_host != k2.guest_to_host);
	CHECK(DeriveHelloKey(secret) != DeriveWelcomeKey(secret));
	Secret other = secret;
	other[5] ^= 1;
	CHECK(DeriveSessionKeys(other, a, b).guest_to_host != k1.guest_to_host);
}

TEST(seal_open_round_trip_and_tamper_detection)
{
	Key key = HkdfSha256(reinterpret_cast<const uint8_t *>("k"), 1, nullptr, 0, "test");
	std::vector<uint8_t> payload(300);
	for(size_t i = 0; i < payload.size(); i++)
		payload[i] = static_cast<uint8_t>(i * 7);
	std::vector<uint8_t> packet;
	CHECK(SealPacket(key, PacketType::Input, 0x11223344, 99, payload.data(), payload.size(), packet));
	CHECK(packet.size() == kHeaderSize + payload.size() + kTagSize);
	// the payload is not visible in the packet
	CHECK(std::memcmp(packet.data() + kHeaderSize, payload.data(), 32) != 0);

	PacketHeader h;
	CHECK(ParseHeader(packet.data(), packet.size(), h));
	CHECK(h.type == PacketType::Input && h.version == kProtocolVersion && h.conn_id == 0x11223344 && h.counter == 99);

	std::vector<uint8_t> out;
	CHECK(OpenPacket(key, packet.data(), packet.size(), out));
	CHECK(out == payload);

	// any modified byte, header included, is rejected
	for(size_t i = 0; i < packet.size(); i += 7)
	{
		std::vector<uint8_t> bad = packet;
		bad[i] ^= 0x01;
		CHECK(!OpenPacket(key, bad.data(), bad.size(), out));
	}
	// truncated
	CHECK(!OpenPacket(key, packet.data(), packet.size() - 1, out));

	Key wrong = key;
	wrong[0] ^= 1;
	CHECK(!OpenPacket(wrong, packet.data(), packet.size(), out));

	// empty payload
	CHECK(SealPacket(key, PacketType::KeyframeRequest, 1, 1, nullptr, 0, packet));
	CHECK(OpenPacket(key, packet.data(), packet.size(), out));
	CHECK(out.empty());

	// too large
	std::vector<uint8_t> big(kMaxPayload + 1);
	CHECK(!SealPacket(key, PacketType::Video, 1, 2, big.data(), big.size(), packet));
	big.resize(kMaxPayload);
	CHECK(SealPacket(key, PacketType::Video, 1, 2, big.data(), big.size(), packet));
	CHECK(packet.size() == kMaxDatagram);
}

TEST(replay_window)
{
	ReplayWindow w;
	CHECK(!w.Accept(0));
	CHECK(w.Accept(1));
	CHECK(!w.Accept(1));
	CHECK(w.Accept(2));
	CHECK(w.Accept(5));
	CHECK(w.Accept(3)); // out of order but new
	CHECK(!w.Accept(3));
	CHECK(w.Accept(4));
	CHECK(!w.Accept(5));

	// jump ahead by less than the window: old ones still tracked
	CHECK(w.Accept(1000));
	CHECK(!w.Accept(4));
	CHECK(w.Accept(999));
	CHECK(w.Accept(6));
	CHECK(!w.Accept(6));

	// jump far ahead: everything older than the window is refused
	// (not named "far": the Windows headers define that as a macro)
	uint64_t ahead =1000 + ReplayWindow::kWindow * 3;
	CHECK(w.Accept(ahead));
	CHECK(!w.Accept(7));
	CHECK(!w.Accept(ahead - ReplayWindow::kWindow));
	CHECK(w.Accept(ahead - ReplayWindow::kWindow + 1));
	CHECK(!w.Accept(ahead - ReplayWindow::kWindow + 1));
	CHECK(w.Accept(ahead - 1));

	// a slot reused by a newer counter must not look "seen"
	ReplayWindow v;
	for(uint64_t c = 1; c <= ReplayWindow::kWindow * 2 + 10; c++)
		CHECK(v.Accept(c));
	CHECK(!v.Accept(ReplayWindow::kWindow * 2 + 10));
}

TEST(base64url)
{
	uint8_t data[] = { 0xfb, 0xff, 0x00, 0x10, 0x83 };
	for(size_t n = 0; n <= sizeof(data); n++)
	{
		std::string text = Base64UrlEncode(data, n);
		CHECK(text.find('+') == std::string::npos && text.find('/') == std::string::npos && text.find('=') == std::string::npos);
		std::vector<uint8_t> out;
		CHECK(Base64UrlDecode(text, out));
		CHECK(out.size() == n && std::memcmp(out.data(), data, n) == 0);
	}
	std::vector<uint8_t> out;
	CHECK(!Base64UrlDecode("ab*d", out));
	CHECK(!Base64UrlDecode("a", out));
}

TEST(invite_round_trip)
{
	Invite a;
	a.host = "203.0.113.7";
	a.port = 9410;
	a.secret = GenerateSecret();
	std::string text = EncodeInvite(a);
	CHECK(text.rfind("psrpt://203.0.113.7:9410/", 0) == 0);
	Invite b;
	std::string error;
	CHECK(DecodeInvite("  " + text + "\n", b, &error));
	CHECK(b.host == a.host && b.port == a.port && b.secret == a.secret);

	a.host = "2001:db8::1";
	a.port = 12345;
	text = EncodeInvite(a);
	CHECK(text.rfind("psrpt://[2001:db8::1]:12345/", 0) == 0);
	CHECK(DecodeInvite(text, b, &error));
	CHECK(b.host == "2001:db8::1" && b.port == 12345 && b.secret == a.secret);

	a.host = "my-home.example.org";
	CHECK(DecodeInvite(EncodeInvite(a), b, &error));
	CHECK(b.host == "my-home.example.org");

	// default port
	CHECK(DecodeInvite("psrpt://host.example/" + SecretToString(a.secret), b, &error));
	CHECK(b.port == kDefaultPort);

	// "controltogether://", the project's scheme since 0.9.0, reads as the "psrpt://" it stands for
	CHECK(DecodeInvite("controltogether://host.example:12345/" + SecretToString(a.secret), b, &error));
	CHECK(b.host == "host.example" && b.port == 12345 && b.secret == a.secret);
	CHECK(DecodeInvite("  controltogether://-/" + SecretToString(a.secret) + "  ", b, &error) && b.secret == a.secret);
	CHECK(WithOldScheme("controltogether://a/b") == "psrpt://a/b");
	CHECK(WithOldScheme("see \"controltogether://a/b\" and (controltogether-relay://r:1/x)") == "see \"psrpt://a/b\" and (psrpt-relay://r:1/x)");
	CHECK(WithOldScheme("abcontroltogether://a/b") == "abcontroltogether://a/b");
	CHECK(WithOldScheme("psrpt://controltogether://") == "psrpt://controltogether://");
	CHECK(WithOldScheme("https://e.org/#controltogether://-/k") == "https://e.org/#psrpt://-/k");
	// And back, for what people see: the same places, the same rules
	CHECK(WithNewScheme("psrpt://a/b") == "controltogether://a/b");
	CHECK(WithNewScheme("see \"psrpt://a/b\" and (psrpt-relay://r:1/x)") == "see \"controltogether://a/b\" and (controltogether-relay://r:1/x)");
	CHECK(WithNewScheme("abpsrpt://a/b") == "abpsrpt://a/b");
	CHECK(WithNewScheme("controltogether://psrpt://") == "controltogether://psrpt://");
	CHECK(WithNewScheme("https://e.org/#psrpt://-/k") == "https://e.org/#controltogether://-/k");
	CHECK(WithOldScheme(WithNewScheme("psrpt://friend/a.b?at=x")) == "psrpt://friend/a.b?at=x");
	CHECK(DecodeInvite(WithNewScheme(EncodeInvite(a)), b, &error) && b.secret == a.secret);

	CHECK(!DecodeInvite("", b, &error));
	CHECK(!error.empty());
	CHECK(!DecodeInvite("http://host:1/" + SecretToString(a.secret), b, &error));
	CHECK(!DecodeInvite("psrpt://host:1/short", b, &error));
	CHECK(!DecodeInvite("psrpt://host:99999/" + SecretToString(a.secret), b, &error));
	CHECK(!DecodeInvite("psrpt://host:12x/" + SecretToString(a.secret), b, &error));
	CHECK(!DecodeInvite("psrpt://:9410/" + SecretToString(a.secret), b, &error));
	CHECK(!DecodeInvite("psrpt://[::1:9410/" + SecretToString(a.secret), b, &error));

	// The page for web browsers' link, as the page itself reads it: no address, the meeting point finds the host
	const std::string key = SecretToString(a.secret);
	CHECK(DecodeInvite("https://play.controltogether.com/#" + key, b, &error));
	CHECK(b.host.empty() && b.secret == a.secret && b.meet.empty());
	// The page's address from 0.7.0 to 0.9.0, which links of those versions carry
	CHECK(DecodeInvite("https://play.gamernova.net/#" + key, b, &error));
	CHECK(b.host.empty() && b.secret == a.secret && b.meet.empty());
	CHECK(DecodeInvite(" https://example.org/web/#" + key + "?meet=meet.example.org/psrpt_meet.php&stun=off\n", b, &error));
	CHECK(b.host.empty() && b.secret == a.secret && b.meet == "meet.example.org/psrpt_meet.php");
	CHECK(DecodeInvite("https://example.org/#" + key + "%3Fmeet%3Dhttps%3A%2F%2Fmeet.example.org%2Fm.php", b, &error));
	CHECK(b.meet == "meet.example.org/m.php");
	// The key alone, and an invite of the app behind a "#"
	CHECK(DecodeInvite(key, b, &error));
	CHECK(b.host.empty() && b.secret == a.secret);
	CHECK(DecodeInvite("https://example.org/#psrpt://203.0.113.7:9410/" + key, b, &error));
	CHECK(b.host == "203.0.113.7" && b.secret == a.secret);
	CHECK(DecodeInvite("Join me: psrpt://-/" + key, b, &error));
	CHECK(b.host.empty() && b.secret == a.secret);
	// A friend link, a room link, a page without a key and a short key are no invites
	CHECK(!DecodeInvite("https://play.gamernova.net/#f=" + key, b, &error));
	CHECK(error.find("not a link or invite") != std::string::npos);
	CHECK(!DecodeInvite("https://play.gamernova.net/#r=nico", b, &error));
	CHECK(!DecodeInvite("https://play.gamernova.net/r/nico", b, &error));
	CHECK(!DecodeInvite("https://play.gamernova.net/r/the-longest-room-name-24", b, &error));
	CHECK(!DecodeInvite("https://play.gamernova.net/", b, &error));
	CHECK(!DecodeInvite("https://play.gamernova.net/#short", b, &error));
	CHECK(!DecodeInvite("https://play.controltogether.com/r/nico", b, &error));
	CHECK(!DecodeInvite("https://play.controltogether.com/", b, &error));
	CHECK(!DecodeInvite("https://example.org/#" + key + "?meet=bad%20address", b, &error));

	// Who invites, as the page's link says it after the key: read, and nothing else changes
	CHECK(DecodeInvite("https://play.controltogether.com/#" + key + "?n=Crypto90&c=ps5", b, &error));
	CHECK(b.host.empty() && b.secret == a.secret && b.meet.empty() && b.host_name == "Crypto90" && b.console == "ps5");
	// also after a "&" right behind the key, and with the meeting point and STUN server around it
	CHECK(DecodeInvite("https://play.gamernova.net/#" + key + "&n=Crypto90&c=ps4", b, &error));
	CHECK(b.secret == a.secret && b.host_name == "Crypto90" && b.console == "ps4");
	CHECK(DecodeInvite("https://e.org/#" + key + "?meet=meet.example.org/m.php&n=Lea%20M%C3%BCller&stun=off&c=pc", b, &error));
	CHECK(b.meet == "meet.example.org/m.php" && b.host_name == "Lea M\xc3\xbcller" && b.console == "pc");
	CHECK(DecodeInvite("https://e.org/#" + key + "?n=Lea&meet=meet.example.org/m.php", b, &error));
	CHECK(b.meet == "meet.example.org/m.php" && b.host_name == "Lea");
	// a name's encoded "&", "?" and "=" stay in the name and do not become additions
	CHECK(DecodeInvite("https://e.org/#" + key + "?n=A%26meet%3Devil.example%3Fx&c=xbox", b, &error));
	CHECK(b.meet.empty() && b.host_name == "A&meet=evil.example?x" && b.console == "xbox");
	// untrusted words: no control characters or direction marks, spaces run together, 32 characters at most
	CHECK(DecodeInvite("https://e.org/#" + key + "?n=%20%20Bad%0A%1B%5B31mName%E2%80%AE%20%20x%09&c=ps6", b, &error));
	CHECK(b.host_name == "Bad [31mName x" && b.console.empty());
	CHECK(DecodeInvite("https://e.org/#" + key + "?n=" + std::string(40, 'a'), b, &error));
	CHECK(b.host_name == std::string(32, 'a'));
	CHECK(DecodeInvite("https://e.org/#" + key + "?n=%FF%FEok%C3", b, &error));
	CHECK(b.host_name == "ok");
	// a link without them says nothing, and they never make a link of what is none
	CHECK(DecodeInvite("https://play.gamernova.net/#" + key, b, &error));
	CHECK(b.host_name.empty() && b.console.empty());
	CHECK(!DecodeInvite("https://play.gamernova.net/#n=Crypto90&c=ps5", b, &error));
	CHECK(!DecodeInvite("https://play.gamernova.net/#r=nico&n=Crypto90", b, &error));

	CHECK(CleanInviteName("  Nico \t  Sp ") == "Nico Sp");
	CHECK(CleanInviteName("\xe2\x80\x8f\xe2\x81\xa6x") == "x");
	// 32 characters, not bytes
	std::string umlauts;
	for(int i = 0; i < 40; i++)
		umlauts += "\xc3\xa4";
	CHECK(CleanInviteName(umlauts).size() == 64);
	CHECK(CleanInviteConsole("ps5") == "ps5" && CleanInviteConsole("PS5").empty() && CleanInviteConsole("gc").empty());

	// two generated secrets differ
	CHECK(GenerateSecret() != GenerateSecret());
}

// ---------------------------------------------------------------- mixer

static PadState Pad(uint32_t buttons, int16_t lx = 0, int16_t ly = 0, uint8_t l2 = 0, uint8_t r2 = 0)
{
	PadState s;
	s.buttons = buttons;
	s.left_x = lx;
	s.left_y = ly;
	s.l2 = l2;
	s.r2 = r2;
	return s;
}

TEST(merge_pad_states)
{
	PadState a = Pad(kButtonCross, 10000, 0, 50, 0);
	PadState b = Pad(kButtonSquare, 0, -30000, 20, 200);
	b.right_x = 500;
	PadState m = MergePadStates(a, b);
	CHECK(m.buttons == (kButtonCross | kButtonSquare));
	CHECK(m.l2 == 50 && m.r2 == 200);
	// the stick that is pushed further wins as a whole, axes are not mixed
	CHECK(m.left_x == 0 && m.left_y == -30000);
	CHECK(m.right_x == 500);

	// touches: first one that has a finger down
	a.touches[0] = { 10, 20, 1 };
	b.touches[0] = { 30, 40, 2 };
	b.touches[1] = { 50, 60, 3 };
	m = MergePadStates(a, b);
	CHECK(m.touches[0].id == 1 && m.touches[1].id == 3);

	// motion is taken from one controller, never blended
	a.gyro[0] = 1.0f;
	b.gyro[0] = 5.0f;
	b.accel[2] = 0.5f;
	m = MergePadStates(a, b);
	CHECK(m.gyro[0] == 1.0f && m.accel[2] == 0.0f);
	PadState no_motion = Pad(0);
	m = MergePadStates(no_motion, b);
	CHECK(m.gyro[0] == 5.0f && m.accel[2] == 0.5f);
}

TEST(mixer_together)
{
	InputMixer mixer;
	mixer.SetSource(0, Pad(kButtonCross), 1000);
	mixer.SetSource(1, Pad(kButtonCircle, 20000, 0), 1000);
	mixer.SetSource(2, Pad(0, 0, 0, 0, 255), 1000);
	PadState m = mixer.Mix(1010);
	CHECK(m.buttons == (kButtonCross | kButtonCircle));
	CHECK(m.left_x == 20000 && m.r2 == 255);
	CHECK(mixer.InControl(0) && mixer.InControl(1) && mixer.InControl(2));
	CHECK(!mixer.InControl(3));

	mixer.RemoveSource(1);
	m = mixer.Mix(1020);
	CHECK(m.buttons == kButtonCross && m.left_x == 0);
}

TEST(mixer_guest_that_went_silent_lets_go)
{
	InputMixer::Config config;
	config.stale_ms = 500;
	InputMixer mixer(config);
	mixer.SetSource(0, Pad(kButtonCross), 1000);
	mixer.SetSource(1, Pad(kButtonR1, 32767, 0, 0, 255), 1000);
	CHECK(mixer.Mix(1400).buttons == (kButtonCross | kButtonR1));
	// the guest's last packet is now older than stale_ms: its buttons are released
	PadState m = mixer.Mix(1501);
	CHECK(m.buttons == kButtonCross);
	CHECK(m.left_x == 0 && m.r2 == 0);
	// the host's own state never goes stale
	CHECK(mixer.Mix(100000).buttons == kButtonCross);
	// and the guest is back as soon as it sends again
	mixer.SetSource(1, Pad(kButtonR1), 2000);
	CHECK(mixer.Mix(2001).buttons == (kButtonCross | kButtonR1));
}

TEST(mixer_masks)
{
	InputMixer mixer;
	PadState full = Pad(kButtonCross | kButtonTouchpad, 30000, 30000, 100, 100);
	full.right_x = 30000;
	full.touches[0] = { 1, 1, 0 };
	full.gyro[0] = 1.0f;
	mixer.SetSource(1, full, 0);

	mixer.SetMask(1, InputMask::None());
	CHECK(mixer.Mix(1) == PadState());

	InputMask driver = InputMask::None();
	driver.left_stick = true;
	driver.l2 = driver.r2 = true;
	mixer.SetMask(1, driver);
	PadState m = mixer.Mix(1);
	CHECK(m.buttons == 0 && m.left_x == 30000 && m.right_x == 0 && m.l2 == 100 && m.r2 == 100);
	CHECK(m.touches[0].id == -1 && !m.HasMotion());

	mixer.SetMask(1, InputMask::All());
	CHECK(mixer.Mix(1) == full);
}

TEST(mixer_host_only)
{
	InputMixer mixer;
	mixer.SetMode(MixMode::HostOnly);
	mixer.SetSource(0, Pad(kButtonCross), 0);
	mixer.SetSource(1, Pad(kButtonCircle), 0);
	CHECK(mixer.Mix(1).buttons == kButtonCross);
	CHECK(mixer.InControl(0) && !mixer.InControl(1));
}

TEST(mixer_each_own_controller)
{
	InputMixer::Config config;
	config.stale_ms = 100;
	InputMixer mixer(config);
	mixer.SetMode(MixMode::EachOwn);
	mixer.SetSource(0, Pad(kButtonCross), 0);
	mixer.SetSource(1, Pad(kButtonCircle, 20000, 0), 0);
	mixer.SetSource(2, Pad(kButtonSquare), 0);
	// Player 1 is the host alone; nobody else's buttons reach it
	CHECK(mixer.Mix(1).buttons == kButtonCross);
	// every guest gets what they press on their own controller
	CHECK(mixer.Player(1, 1).buttons == kButtonCircle && mixer.Player(1, 1).left_x == 20000);
	CHECK(mixer.Player(2, 1).buttons == kButtonSquare);
	CHECK(mixer.InControl(0) && mixer.InControl(1) && mixer.InControl(2));
	// a guest who may not play presses nothing
	mixer.SetMask(2, InputMask::None());
	CHECK(mixer.Player(2, 1) == PadState());
	// a guest who went quiet lets go
	CHECK(mixer.Player(1, 200) == PadState());
	CHECK(mixer.Player(7, 1) == PadState());
}

TEST(mixer_without_the_hosts_own_input)
{
	InputMixer::Config config;
	config.stale_ms = 100000;
	InputMixer mixer(config);
	mixer.SetSource(0, Pad(kButtonCross), 0);
	mixer.SetSource(1, Pad(kButtonCircle), 0);
	mixer.SetSource(2, Pad(kButtonSquare), 0);
	mixer.Mix(1);
	CHECK(mixer.MixWithout(0, 1).buttons == (kButtonCircle | kButtonSquare));
	mixer.SetMode(MixMode::LastActive);
	mixer.SetSource(1, Pad(0), 2);
	mixer.SetSource(2, Pad(0), 2);
	// the host plays: the guests' controller rests
	CHECK(mixer.Mix(3).buttons == kButtonCross && mixer.MixWithout(0, 3) == PadState());
	mixer.SetSource(0, Pad(0), 4);
	mixer.SetSource(2, Pad(kButtonTriangle), 1000);
	CHECK(mixer.Mix(1000).buttons == kButtonTriangle);
	CHECK(mixer.MixWithout(0, 1000).buttons == kButtonTriangle);
	mixer.SetMode(MixMode::HostOnly);
	mixer.Mix(1001);
	CHECK(mixer.MixWithout(0, 1001) == PadState());
}

TEST(mixer_last_active_passes_control)
{
	InputMixer::Config config;
	config.handoff_ms = 300;
	config.stale_ms = 100000;
	InputMixer mixer(config);
	mixer.SetMode(MixMode::LastActive);
	mixer.SetSource(0, Pad(0), 0);
	mixer.SetSource(1, Pad(0), 0);
	CHECK(mixer.Mix(10) == PadState());
	CHECK(!mixer.InControl(0) && !mixer.InControl(1));

	// guest starts playing: takes control
	mixer.SetSource(1, Pad(kButtonCross, 20000, 0), 20);
	CHECK(mixer.Mix(20).buttons == kButtonCross);
	CHECK(mixer.InControl(1) && !mixer.InControl(0));

	// host presses while the guest is still playing: ignored
	mixer.SetSource(0, Pad(kButtonCircle), 30);
	PadState m = mixer.Mix(30);
	CHECK(m.buttons == kButtonCross && m.left_x == 20000);

	// guest lets go; host has to wait for the hand-off time
	mixer.SetSource(1, Pad(0), 100);
	CHECK(mixer.Mix(100).buttons == 0);
	CHECK(mixer.Mix(250).buttons == 0);
	CHECK(mixer.InControl(1));
	// last activity of the guest was at t=30, so from t=330 the host can take over
	CHECK(mixer.Mix(331).buttons == kButtonCircle);
	CHECK(mixer.InControl(0) && !mixer.InControl(1));

	// a stick resting slightly off centre is not "playing"
	mixer.SetSource(0, Pad(0, 3000, -2000), 400);
	mixer.SetSource(1, Pad(kButtonSquare), 800);
	CHECK(mixer.Mix(800).buttons == kButtonSquare);
	CHECK(mixer.InControl(1));

	// the player in control leaves: the other one can take over at once
	mixer.SetSource(0, Pad(kButtonTriangle), 810);
	CHECK(mixer.Mix(810).buttons == kButtonSquare);
	mixer.RemoveSource(1);
	CHECK(mixer.Mix(811).buttons == kButtonTriangle);
}

TEST(mixer_fixed_holder_plays_whoever_else_presses)
{
	InputMixer::Config config;
	config.handoff_ms = 300;
	config.stale_ms = 100000;
	InputMixer mixer(config);
	mixer.SetMode(MixMode::LastActive);
	mixer.SetSource(0, Pad(0), 0);
	mixer.SetSource(1, Pad(0), 0);
	mixer.SetSource(2, Pad(0), 0);
	mixer.FixHolder(2);
	CHECK(mixer.HolderFixed());
	CHECK(mixer.InControl(2) && !mixer.InControl(0) && !mixer.InControl(1));

	// The others press, nothing of it reaches the console, but it is seen
	mixer.SetSource(1, Pad(kButtonCross), 10);
	mixer.SetSource(0, Pad(kButtonCircle), 10);
	CHECK(mixer.Mix(10) == PadState());
	CHECK(mixer.LastActiveMs(1) == 10 && mixer.LastActiveMs(0) == 10 && mixer.LastActiveMs(2) == 0);
	mixer.SetSource(2, Pad(kButtonSquare), 20);
	CHECK(mixer.Mix(20).buttons == kButtonSquare);
	CHECK(mixer.LastActiveMs(2) == 20);
	// The game on the host's computer gets the player in control, also without the host
	CHECK(mixer.MixWithout(0, 20).buttons == kButtonSquare);
	CHECK(mixer.MixWithout(2, 20) == PadState());

	// Another player: at once, however busy the one before was
	mixer.FixHolder(1);
	CHECK(mixer.Mix(21).buttons == kButtonCross);
	CHECK(mixer.InControl(1) && !mixer.InControl(2));

	// Gone: nobody plays until somebody else is given control
	mixer.RemoveSource(1);
	CHECK(mixer.Mix(22) == PadState());
	CHECK(!mixer.InControl(1) && !mixer.InControl(0) && !mixer.InControl(2));
	CHECK(mixer.MixWithout(0, 22) == PadState());

	// Whoever picks up again: who played keeps it until they rest
	mixer.FixHolder(2);
	mixer.Mix(30);
	mixer.UnfixHolder();
	CHECK(!mixer.HolderFixed() && mixer.InControl(2));
	CHECK(mixer.Mix(40).buttons == kButtonSquare);
	mixer.SetSource(2, Pad(0), 50);
	CHECK(mixer.Mix(100) == PadState() && mixer.InControl(2));
	CHECK(mixer.Mix(400).buttons == kButtonCircle && mixer.InControl(0));

	// In other modes a fixed holder changes nothing
	mixer.FixHolder(2);
	mixer.SetMode(MixMode::Together);
	CHECK(mixer.Mix(500).buttons == kButtonCircle);
	CHECK(mixer.InControl(0) && mixer.InControl(2));
}

// ---------------------------------------------------------------- video

static std::vector<uint8_t> MakeNal(std::initializer_list<uint8_t> header, size_t payload, uint32_t seed)
{
	std::vector<uint8_t> out = { 0, 0, 0, 1 };
	out.insert(out.end(), header.begin(), header.end());
	std::mt19937 rng(seed);
	for(size_t i = 0; i < payload; i++)
		out.push_back(static_cast<uint8_t>(rng()));
	return out;
}

static std::vector<uint8_t> H264Config()
{
	std::vector<uint8_t> out = MakeNal({ 0x67 }, 20, 1);
	std::vector<uint8_t> pps = MakeNal({ 0x68 }, 6, 2);
	out.insert(out.end(), pps.begin(), pps.end());
	return out;
}

static std::vector<uint8_t> H264Key(size_t size, uint32_t seed)
{
	return MakeNal({ 0x65 }, size, seed);
}

/** Payload size that makes a frame of exactly this many full fragments. */
static size_t FragmentsPayload(size_t fragments)
{
	return kVideoFragmentSize * fragments - 5; // 4 bytes start code + 1 byte NAL header
}

static std::vector<uint8_t> H264Delta(size_t size, uint32_t seed)
{
	return MakeNal({ 0x41 }, size, seed);
}

TEST(classify_frames)
{
	CHECK(ClassifyFrame(VideoCodec::H264, H264Config().data(), H264Config().size()) == FrameKind::Config);
	auto key = H264Key(100, 1);
	CHECK(ClassifyFrame(VideoCodec::H264, key.data(), key.size()) == FrameKind::Key);
	auto delta = H264Delta(100, 1);
	CHECK(ClassifyFrame(VideoCodec::H264, delta.data(), delta.size()) == FrameKind::Delta);

	// parameter sets in front of an IDR slice (as some encoders send them) still make a key frame
	auto both = H264Config();
	both.insert(both.end(), key.begin(), key.end());
	CHECK(ClassifyFrame(VideoCodec::H264, both.data(), both.size()) == FrameKind::Key);

	// 3 byte start codes
	std::vector<uint8_t> short_sc = { 0, 0, 1, 0x65, 0x88 };
	CHECK(ClassifyFrame(VideoCodec::H264, short_sc.data(), short_sc.size()) == FrameKind::Key);

	// HEVC: VPS(32) SPS(33) PPS(34) -> config, IDR_N_LP(20) -> key, TRAIL_R(1) -> delta
	auto vps = MakeNal({ 32 << 1, 1 }, 10, 3);
	auto sps = MakeNal({ 33 << 1, 1 }, 10, 4);
	vps.insert(vps.end(), sps.begin(), sps.end());
	CHECK(ClassifyFrame(VideoCodec::H265, vps.data(), vps.size()) == FrameKind::Config);
	auto idr = MakeNal({ 20 << 1, 1 }, 50, 5);
	CHECK(ClassifyFrame(VideoCodec::H265Hdr, idr.data(), idr.size()) == FrameKind::Key);
	auto trail = MakeNal({ 1 << 1, 1 }, 50, 6);
	CHECK(ClassifyFrame(VideoCodec::H265, trail.data(), trail.size()) == FrameKind::Delta);

	// garbage is passed through as a delta frame, never mistaken for config
	std::vector<uint8_t> junk(64, 0xaa);
	CHECK(ClassifyFrame(VideoCodec::H264, junk.data(), junk.size()) == FrameKind::Delta);
	CHECK(ClassifyFrame(VideoCodec::H264, nullptr, 0) == FrameKind::Delta);
}

TEST(frame_cache)
{
	FrameCache cache(4, 1000);
	for(uint32_t seq = 1; seq <= 6; seq++)
	{
		FrameCache::Entry e;
		e.frame_seq = seq;
		e.data = std::make_shared<const std::vector<uint8_t>>(100, static_cast<uint8_t>(seq));
		cache.Put(e);
	}
	CHECK(!cache.Find(1) && !cache.Find(2));
	CHECK(cache.Find(3) && cache.Find(6));
	CHECK(cache.Find(5)->data->at(0) == 5);
	CHECK(!cache.Find(7));

	// byte limit
	FrameCache::Entry big;
	big.frame_seq = 7;
	big.data = std::make_shared<const std::vector<uint8_t>>(950, 7);
	cache.Put(big);
	CHECK(cache.Find(7));
	CHECK(!cache.Find(6)); // evicted to stay under 1000 bytes

	// a gap in the numbering starts over
	FrameCache::Entry jump;
	jump.frame_seq = 20;
	jump.data = std::make_shared<const std::vector<uint8_t>>(10, 1);
	cache.Put(jump);
	CHECK(cache.Find(20) && !cache.Find(7));
}

struct Fragmented
{
	std::vector<VideoFragmentHeader> headers;
	std::vector<std::vector<uint8_t>> data;
};

static Fragmented Fragment(uint32_t seq, const std::vector<uint8_t> &frame, bool key, uint32_t capture_ms = 0)
{
	FrameCache::Entry e;
	e.frame_seq = seq;
	e.flags = key ? kVideoKey : 0;
	e.capture_ms = capture_ms;
	e.data = std::make_shared<const std::vector<uint8_t>>(frame);
	Fragmented out;
	uint32_t count = VideoFragmentCount(frame.size());
	for(uint32_t i = 0; i < count; i++)
	{
		std::vector<uint8_t> payload;
		BuildVideoFragment(e, i, false, payload);
		ByteReader r(payload.data(), payload.size());
		VideoFragmentHeader h;
		ReadVideoFragmentHeader(r, h);
		out.headers.push_back(h);
		out.data.emplace_back(r.cursor(), r.cursor() + r.remaining());
	}
	return out;
}

static void Feed(FrameAssembler &a, const Fragmented &f, size_t index, uint64_t now)
{
	CHECK(a.OnFragment(f.headers[index], f.data[index].data(), f.data[index].size(), now));
}

TEST(fragment_sizes)
{
	CHECK(VideoFragmentCount(0) == 0);
	CHECK(VideoFragmentCount(1) == 1);
	CHECK(VideoFragmentCount(kVideoFragmentSize) == 1);
	CHECK(VideoFragmentCount(kVideoFragmentSize + 1) == 2);
	CHECK(kVideoFragmentHeaderSize + kVideoFragmentSize <= kMaxPayload);
	CHECK(VideoFragmentCount(kMaxVideoFrameSize) <= 0xffff);

	auto frame = H264Key(kVideoFragmentSize * 2 + 10, 9);
	Fragmented f = Fragment(1, frame, true);
	CHECK(f.headers.size() == 3);
	CHECK(f.data[0].size() == kVideoFragmentSize && f.data[2].size() == frame.size() - 2 * kVideoFragmentSize);
	CHECK(f.headers[2].frag_index == 2 && f.headers[2].frag_count == 3 && f.headers[2].total_size == frame.size());
}

TEST(assembler_in_order_and_reordered)
{
	FrameAssembler a;
	auto k = H264Key(5000, 1);
	auto d1 = H264Delta(3000, 2);
	auto d2 = H264Delta(100, 3);
	Fragmented fk = Fragment(10, k, true), f1 = Fragment(11, d1, false), f2 = Fragment(12, d2, false);

	AssembledFrame out;
	CHECK(a.WaitingForKey());
	// a delta before any key frame is held back
	Feed(a, f2, 0, 0);
	CHECK(!a.PopReady(out));

	// fragments of the key frame out of order
	for(size_t i = fk.headers.size(); i-- > 0;)
		Feed(a, fk, i, 1);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 10 && out.key && out.data == k && out.frames_lost == 0 && !out.recovered);
	CHECK(!a.WaitingForKey());
	// frame 12 is complete but 11 is not: nothing yet
	CHECK(!a.PopReady(out));

	for(size_t i = 0; i < f1.headers.size(); i++)
		Feed(a, f1, i, 2);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 11 && !out.key && out.data == d1);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 12 && out.data == d2);
	CHECK(!a.PopReady(out));

	// duplicates and late fragments are ignored
	Feed(a, f1, 0, 3);
	CHECK(!a.PopReady(out));
	CHECK(a.GetStats().frames_delivered == 3);
	CHECK(a.GetStats().duplicate_fragments == 1);
}

TEST(assembler_rejects_malformed_fragments)
{
	FrameAssembler a;
	auto k = H264Key(3000, 1);
	Fragmented f = Fragment(1, k, true);
	VideoFragmentHeader h = f.headers[0];

	VideoFragmentHeader bad = h;
	bad.frag_index = bad.frag_count;
	CHECK(!a.OnFragment(bad, f.data[0].data(), f.data[0].size(), 0));
	bad = h;
	bad.frag_count++;
	CHECK(!a.OnFragment(bad, f.data[0].data(), f.data[0].size(), 0));
	bad = h;
	bad.total_size = static_cast<uint32_t>(kMaxVideoFrameSize + 1);
	bad.frag_count = static_cast<uint16_t>(VideoFragmentCount(bad.total_size));
	CHECK(!a.OnFragment(bad, f.data[0].data(), f.data[0].size(), 0));
	bad = h;
	bad.total_size = 0;
	bad.frag_count = 0;
	CHECK(!a.OnFragment(bad, f.data[0].data(), 0, 0));
	// wrong fragment length
	CHECK(!a.OnFragment(h, f.data[0].data(), f.data[0].size() - 1, 0));
	// a second fragment that disagrees about the frame's size
	CHECK(a.OnFragment(h, f.data[0].data(), f.data[0].size(), 0));
	auto other = H264Key(3000 + kVideoFragmentSize, 1);
	Fragmented g = Fragment(1, other, true);
	CHECK(!a.OnFragment(g.headers[1], g.data[1].data(), g.data[1].size(), 0));
}

TEST(assembler_asks_for_lost_fragments)
{
	FrameAssembler::Config config;
	config.nack_delay_ms = 5;
	config.nack_interval_ms = 40;
	config.max_wait_ms = 150;
	FrameAssembler a(config);
	auto k = H264Key(FragmentsPayload(4), 1);
	auto d1 = H264Delta(FragmentsPayload(3), 2);
	auto d2 = H264Delta(500, 3);
	Fragmented fk = Fragment(1, k, true), f1 = Fragment(2, d1, false), f2 = Fragment(3, d2, false);
	for(size_t i = 0; i < fk.headers.size(); i++)
		Feed(a, fk, i, 100);
	AssembledFrame out;
	CHECK(a.PopReady(out));

	// fragment 1 of frame 2 is lost, frame 3 arrives completely
	Feed(a, f1, 0, 110);
	Feed(a, f1, 2, 110);
	Feed(a, f2, 0, 112);
	CHECK(!a.PopReady(out));

	std::vector<NackEntry> nacks;
	bool key = false;
	a.Poll(112, nacks, key); // too early: the fragment may just be late
	CHECK(nacks.empty() && !key);
	a.Poll(116, nacks, key);
	CHECK(nacks.size() == 1 && !key);
	CHECK(nacks[0].frame_seq == 2 && nacks[0].fragments.size() == 1 && nacks[0].fragments[0] == 1);
	a.Poll(120, nacks, key); // not again right away
	CHECK(nacks.empty());
	a.Poll(160, nacks, key); // but again after the interval
	CHECK(nacks.size() == 1);

	// the retransmission arrives: both frames come out, in order
	Feed(a, f1, 1, 170);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 2 && out.data == d1);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 3 && out.data == d2);
	a.Poll(175, nacks, key);
	CHECK(nacks.empty() && !key);
}

TEST(assembler_asks_for_frames_that_vanished_completely)
{
	FrameAssembler a;
	auto k = H264Key(300, 1);
	auto d2 = H264Delta(300, 3);
	Fragmented fk = Fragment(1, k, true), f2 = Fragment(3, d2, false);
	Feed(a, fk, 0, 100);
	AssembledFrame out;
	CHECK(a.PopReady(out));
	// frame 2 never shows up, frame 3 does
	Feed(a, f2, 0, 110);
	std::vector<NackEntry> nacks;
	bool key = false;
	a.Poll(120, nacks, key);
	CHECK(nacks.size() == 1 && nacks[0].frame_seq == 2 && nacks[0].fragments.empty());
	CHECK(!key);

	auto d1 = H264Delta(700, 2);
	Fragmented f1 = Fragment(2, d1, false);
	Feed(a, f1, 0, 130);
	CHECK(a.PopReady(out) && out.frame_seq == 2);
	CHECK(a.PopReady(out) && out.frame_seq == 3);
}

TEST(assembler_tail_loss_is_noticed_without_a_later_frame)
{
	FrameAssembler a;
	auto k = H264Key(FragmentsPayload(3), 1);
	Fragmented fk = Fragment(1, k, true);
	CHECK(fk.headers.size() == 3);
	Feed(a, fk, 0, 100);
	// the last two fragments are lost and nothing else follows
	std::vector<NackEntry> nacks;
	bool key = false;
	a.Poll(101, nacks, key);
	CHECK(key); // nothing decodable yet: ask for a key frame once
	a.Poll(110, nacks, key);
	CHECK(!key);
	CHECK(nacks.size() == 1 && nacks[0].fragments.size() == 2 && nacks[0].fragments[0] == 1 && nacks[0].fragments[1] == 2);
}

/** The VideoParity packets of a frame split into `groups`, as the host sends them. */
struct ParityPackets
{
	std::vector<VideoFragmentHeader> headers;
	std::vector<uint16_t> groups;
	std::vector<std::vector<uint8_t>> parity;
};

static ParityPackets Parity(uint32_t seq, const std::vector<uint8_t> &frame, bool key, uint32_t groups)
{
	FrameCache::Entry e;
	e.frame_seq = seq;
	e.flags = key ? kVideoKey : 0;
	e.data = std::make_shared<const std::vector<uint8_t>>(frame);
	ParityPackets out;
	for(uint32_t g = 0; g < groups; g++)
	{
		std::vector<uint8_t> payload;
		CHECK(BuildVideoParity(e, g, groups, payload));
		ByteReader r(payload.data(), payload.size());
		VideoFragmentHeader h;
		CHECK(ReadVideoFragmentHeader(r, h));
		const uint16_t n = r.U16();
		out.headers.push_back(h);
		out.groups.push_back(n);
		out.parity.emplace_back(r.cursor(), r.cursor() + r.remaining());
	}
	return out;
}

TEST(assembler_makes_a_lost_fragment_from_parity)
{
	// Ten fragments, the last one short, in three interleaved groups: 0 3 6 9 / 1 4 7 / 2 5 8
	auto k = H264Key(FragmentsPayload(10) - 300, 7);
	Fragmented f = Fragment(1, k, true);
	CHECK(f.headers.size() == 10);
	CHECK(VideoParityGroups(10, 4) == 3);
	ParityPackets p = Parity(1, k, true, 3);
	CHECK(p.parity.size() == 3 && p.parity[0].size() == kVideoFragmentSize);

	// Fragment 9 (the short last one) and fragment 4 are lost, each alone in its group
	FrameAssembler a;
	for(size_t i = 0; i < 10; i++)
	{
		if(i != 9 && i != 4)
			Feed(a, f, i, 100);
	}
	AssembledFrame out;
	CHECK(!a.PopReady(out));
	for(size_t g = 0; g < 3; g++)
		CHECK(a.OnParity(p.headers[g], p.groups[g], p.parity[g].data(), p.parity[g].size(), 101));
	CHECK(a.PopReady(out));
	CHECK(out.data == k && out.key);
	CHECK(a.GetStats().parity_recovered == 2);
	// Nothing to ask for
	std::vector<NackEntry> nacks;
	bool key = false;
	a.Poll(200, nacks, key);
	CHECK(nacks.empty() && !key);

	// Parity first, then the fragments: the same
	FrameAssembler b;
	for(size_t g = 0; g < 3; g++)
		CHECK(b.OnParity(p.headers[g], p.groups[g], p.parity[g].data(), p.parity[g].size(), 100));
	for(size_t i = 0; i < 10; i++)
	{
		if(i != 0)
			Feed(b, f, i, 101);
	}
	CHECK(b.PopReady(out));
	CHECK(out.data == k);

	// Two lost in one group: parity cannot help, the gap is asked for as before
	FrameAssembler c;
	for(size_t i = 0; i < 10; i++)
	{
		if(i != 1 && i != 7)
			Feed(c, f, i, 100);
	}
	for(size_t g = 0; g < 3; g++)
		CHECK(c.OnParity(p.headers[g], p.groups[g], p.parity[g].data(), p.parity[g].size(), 100));
	CHECK(!c.PopReady(out));
	CHECK(c.GetStats().parity_recovered == 0);
	c.Poll(120, nacks, key);
	CHECK(nacks.size() == 1 && nacks[0].fragments.size() == 2);
	// One of them is sent again: the parity makes the other one
	Feed(c, f, 1, 130);
	CHECK(c.PopReady(out));
	CHECK(out.data == k);
	CHECK(c.GetStats().parity_recovered == 1);

	// Malformed parity is refused
	std::vector<uint8_t> short_parity(kVideoFragmentSize - 1, 0);
	CHECK(!c.OnParity(p.headers[0], p.groups[0], short_parity.data(), short_parity.size(), 140));
	CHECK(!c.OnParity(p.headers[0], 0, p.parity[0].data(), p.parity[0].size(), 140));
	CHECK(!c.OnParity(p.headers[0], 11, p.parity[0].data(), p.parity[0].size(), 140));
}

TEST(assembler_measures_how_much_of_the_picture_gets_lost)
{
	FrameAssembler a;
	std::mt19937 rng(3);
	uint64_t now = 0;
	std::vector<NackEntry> nacks;
	bool key = false;
	// A tenth of the fragments lost, and every tenth frame lost as a whole
	for(uint32_t seq = 1; seq <= 200; seq++)
	{
		auto frame = seq == 1 ? H264Key(FragmentsPayload(20), seq) : H264Delta(FragmentsPayload(20), seq);
		Fragmented f = Fragment(seq, frame, seq == 1);
		const bool whole = seq % 10 == 5;
		for(size_t i = 0; i < f.headers.size(); i++)
		{
			if(!whole && rng() % 10 != 0)
				Feed(a, f, i, now);
		}
		now += 16;
		a.Poll(now, nacks, key);
	}
	// 10 % of the fragments of 9 frames in 10, and all of every tenth frame: 19 %
	const uint16_t loss = a.LossPermille();
	CHECK(loss >= 150 && loss <= 230);
	// The window still open at the end is measured two seconds on
	now += 2000;
	a.Poll(now, nacks, key);
	const uint32_t measured = a.LossMeasurements();
	const uint16_t settled = a.LossPermille();
	CHECK(measured >= 2);
	// A still picture: too little to tell, the measurement stays and is not counted again
	for(int i = 0; i < 10; i++)
	{
		now += 1000;
		a.Poll(now, nacks, key);
	}
	CHECK(a.LossMeasurements() == measured && a.LossPermille() == settled);

	// Nothing lost: it goes down again (a quarter of the way every two seconds)
	for(uint32_t seq = 201; seq <= 1400; seq++)
	{
		Fragmented f = Fragment(seq, H264Delta(FragmentsPayload(20), seq), false);
		for(size_t i = 0; i < f.headers.size(); i++)
			Feed(a, f, i, now);
		now += 16;
		a.Poll(now, nacks, key);
	}
	CHECK(a.LossPermille() < 20);
}

TEST(assembler_counts_what_is_still_coming_as_not_lost)
{
	// The network thread looks at the assembler whenever it has emptied its socket, which can be
	// between two fragments of one frame: when a window ends there, the rest of that frame is
	// still on its way, not lost. Nothing is lost here, so no loss may be measured, also not in
	// the first window (nothing came in before it to make up for it).
	FrameAssembler a;
	uint64_t now = 1000;
	std::vector<NackEntry> nacks;
	bool key = false;
	uint32_t largest = 0;
	for(uint32_t seq = 1; seq <= 700; seq++)
	{
		// 12 to 30 fragments: a frame of 1080p at 15 Mbit/s is about 28
		const size_t fragments = 12 + seq % 19;
		Fragmented f = Fragment(seq, seq == 1 ? H264Key(FragmentsPayload(fragments), seq) : H264Delta(FragmentsPayload(fragments), seq), seq == 1);
		Feed(a, f, 0, now);
		a.Poll(now, nacks, key);
		if(seq > 1)
			CHECK(nacks.empty() && !key); // not asked for: it is still coming
		for(size_t i = 1; i < f.headers.size(); i++)
			Feed(a, f, i, now);
		a.Poll(now, nacks, key);
		largest = std::max<uint32_t>(largest, a.LossPermille());
		now += 17; // not a divisor of the window: every window ends in the middle of a frame
	}
	CHECK(a.LossMeasurements() >= 5);
	CHECK(largest == 0);
	CHECK(a.LossPermille() == 0);

	// What really is lost is still counted: the rest of a frame that never comes
	FrameAssembler b;
	now = 1000;
	for(uint32_t seq = 1; seq <= 300; seq++)
	{
		const size_t fragments = 20;
		Fragmented f = Fragment(seq, seq == 1 ? H264Key(FragmentsPayload(fragments), seq) : H264Delta(FragmentsPayload(fragments), seq), seq == 1);
		Feed(b, f, 0, now);
		b.Poll(now, nacks, key);
		// One frame in ten loses its last two fragments
		for(size_t i = 1; i < f.headers.size() - (seq % 10 == 3 ? 2 : 0); i++)
			Feed(b, f, i, now);
		b.Poll(now, nacks, key);
		now += 17;
	}
	b.Poll(now + 3000, nacks, key);
	// 2 of 200 fragments: 10 per thousand, more or less as the windows fall
	CHECK(b.LossMeasurements() >= 2);
	CHECK(b.LossPermille() >= 7 && b.LossPermille() <= 13);
}

TEST(assembler_gives_up_and_waits_for_key_frame)
{
	FrameAssembler::Config config;
	config.max_wait_ms = 150;
	config.keyframe_interval_ms = 500;
	FrameAssembler a(config);
	auto k = H264Key(300, 1);
	Fragmented fk = Fragment(1, k, true);
	Feed(a, fk, 0, 0);
	AssembledFrame out;
	CHECK(a.PopReady(out));

	std::vector<NackEntry> nacks;
	bool key = false;
	// frame 2 is lost for good; 3, 4, 5 arrive
	for(uint32_t seq = 3; seq <= 5; seq++)
	{
		Fragmented f = Fragment(seq, H264Delta(200, seq), false);
		Feed(a, f, 0, 100 + seq);
	}
	a.Poll(120, nacks, key);
	CHECK(!key && !nacks.empty());
	a.Poll(260, nacks, key);
	CHECK(key);
	CHECK(a.WaitingForKey());
	CHECK(!a.PopReady(out)); // 3..5 depend on 2 and must never be shown

	a.Poll(300, nacks, key);
	CHECK(!key); // not again before the interval
	a.Poll(770, nacks, key);
	CHECK(key);

	// more deltas: still nothing
	Fragmented f6 = Fragment(6, H264Delta(200, 6), false);
	Feed(a, f6, 0, 800);
	CHECK(!a.PopReady(out));

	// the new key frame and what follows it are delivered
	auto k7 = H264Key(400, 7);
	Fragmented f7 = Fragment(7, k7, true), f8 = Fragment(8, H264Delta(200, 8), false);
	Feed(a, f8, 0, 810);
	Feed(a, f7, 0, 811);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 7 && out.key && out.data == k7 && out.recovered);
	CHECK(out.frames_lost > 0);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 8 && !out.recovered && out.frames_lost == 0);
	CHECK(!a.WaitingForKey());
}

TEST(assembler_skips_ahead_to_a_complete_key_frame)
{
	FrameAssembler a;
	Fragmented fk = Fragment(1, H264Key(300, 1), true);
	Feed(a, fk, 0, 0);
	AssembledFrame out;
	CHECK(a.PopReady(out));
	// 2 and 3 are missing, 4 is a key frame: no reason to wait for 2 and 3
	auto k4 = H264Key(300, 4);
	Fragmented f4 = Fragment(4, k4, true);
	Feed(a, f4, 0, 10);
	CHECK(a.PopReady(out));
	CHECK(out.frame_seq == 4 && out.frames_lost == 2 && out.recovered);
	std::vector<NackEntry> nacks;
	bool key = false;
	a.Poll(100, nacks, key);
	CHECK(nacks.empty() && !key);
}

TEST(assembler_does_not_ask_for_everything_after_a_stall)
{
	FrameAssembler a;
	Fragmented fk = Fragment(1, H264Key(300, 1), true, 1000);
	Feed(a, fk, 0, 0);
	AssembledFrame out;
	CHECK(a.PopReady(out));
	CHECK(out.capture_ms == 1000);

	// The connection stalls for a second. Frames 2..60 are gone; 61 and 62 arrive.
	Fragmented f61 = Fragment(61, H264Delta(300, 61), false, 2000);
	Fragmented f62 = Fragment(62, H264Delta(300, 62), false, 2016);
	Feed(a, f61, 0, 1000);
	Feed(a, f62, 0, 1016);
	std::vector<NackEntry> nacks;
	bool key = false;
	a.Poll(1020, nacks, key);
	// asking for 59 frames again would flood the connection for nothing: straight to a key frame
	CHECK(nacks.empty());
	CHECK(key);
	CHECK(a.WaitingForKey());

	// A single lost frame right before, by contrast, is asked for
	FrameAssembler b;
	Fragmented gk = Fragment(1, H264Key(300, 1), true, 1000);
	Feed(b, gk, 0, 0);
	CHECK(b.PopReady(out));
	Fragmented g3 = Fragment(3, H264Delta(300, 3), false, 1033);
	Feed(b, g3, 0, 33);
	b.Poll(40, nacks, key);
	CHECK(nacks.size() == 1 && nacks[0].frame_seq == 2);
	CHECK(!key);
}

// ---------------------------------------------------------------- network (loopback)

struct TestHost
{
	HostConfig config;
	std::unique_ptr<Host> host;
	std::atomic<int> input_changes{0};
	std::atomic<int> keyframe_requests{0};
	std::atomic<int> guest_changes{0};
	std::atomic<int> reach_changes{0};
	/** Friends found at the meeting point whose word never came (on_friend_unreached). */
	std::atomic<int> unreached{0};
	std::atomic<int> sleep_requests{0};
	std::atomic<int> pending_changes{0};
	/** The notices of who knocks (on_knock): the name, and how many more. */
	std::vector<std::pair<std::string, size_t>> knocks;
	std::atomic<int> behind{0};
	std::vector<std::string> logs;
	/** The smaller picture: -1 never said, else whether it is wanted; and its key frames asked for. */
	std::atomic<int> smaller_wanted{-1};
	std::atomic<int> smaller_keyframe_requests{0};
	std::mutex mutex;
	std::string sleep_name; // who asked for the console to sleep
	std::string behind_name; // whose browser cannot keep up
	std::vector<std::pair<uint8_t, std::vector<uint8_t>>> voice; // slot, frame
	std::vector<KeyMouseUpdate> key_mouse;
	std::atomic<int> wake_requests{0};
	std::atomic<int> mode_switches{0};
	std::vector<std::pair<std::string, MusicControl>> music_controls;
	std::vector<std::pair<uint8_t, QueueControl>> queue_controls;
	std::atomic<int> dj_slot{0};
	std::atomic<int> dj_changes{0};
	std::atomic<int> dj_frames{0};
	std::atomic<int> last_mode_switch{0};
	std::vector<std::pair<uint8_t, std::vector<uint8_t>>> cams;  // slot, picture
	std::vector<ChatMessage> chats;
	std::vector<BlobRef> chat_images;
	std::vector<Emote> emotes;
	std::vector<ClipNews> clips;
	/** Guests that proved who they are on the friends list (on_friend_proven): slot, fingerprint. */
	std::vector<std::pair<uint8_t, std::array<uint8_t, 16>>> friends_proven;
	/** Called after a proof is recorded, as the app's own decision would be (whether it is a friend). */
	std::function<void(uint8_t slot, const std::array<uint8_t, 16> &fp)> on_proven;

	~TestHost() { host->Stop(); } // before the counters the callbacks touch go away

	explicit TestHost(size_t max_guests = 4, const std::vector<uint8_t> &avatar = {},
		const std::function<void(HostConfig &)> &tweak = nullptr)
	{
		config.port = 0; // any free port
		config.secret = GenerateSecret();
		config.name = "Host";
		config.avatar = avatar;
		config.max_guests = max_guests;
		if(tweak)
			tweak(config);
		HostCallbacks cb;
		cb.on_log = [this](const std::string &line) {
			std::lock_guard<std::mutex> lock(mutex);
			logs.push_back(line);
		};
		cb.on_reach_changed = [this] { reach_changes++; };
		cb.on_friend_unreached = [this] { unreached++; };
		cb.on_input_changed = [this] { input_changes++; };
		cb.on_keyframe_needed = [this] { keyframe_requests++; };
		cb.on_smaller_wanted = [this](bool on) { smaller_wanted = on ? 1 : 0; };
		cb.on_smaller_keyframe_needed = [this] { smaller_keyframe_requests++; };
		cb.on_guests_changed = [this] { guest_changes++; };
		cb.on_pending_changed = [this] { pending_changes++; };
		cb.on_knock = [this](const PendingGuest &who, size_t more) {
			std::lock_guard<std::mutex> lock(mutex);
			knocks.emplace_back(who.name, more);
		};
		cb.on_guest_behind = [this](uint8_t, const std::string &name) {
			{
				std::lock_guard<std::mutex> lock(mutex);
				behind_name = name;
			}
			behind++;
		};
		cb.on_sleep_requested = [this](uint8_t, const std::string &name) {
			{
				std::lock_guard<std::mutex> lock(mutex);
				sleep_name = name;
			}
			sleep_requests++;
		};
		cb.on_voice = [this](uint8_t slot, const uint8_t *d, size_t n) {
			std::lock_guard<std::mutex> lock(mutex);
			voice.emplace_back(slot, std::vector<uint8_t>(d, d + n));
		};
		cb.on_cam_frame = [this](uint8_t slot, const std::vector<uint8_t> &jpeg) {
			std::lock_guard<std::mutex> lock(mutex);
			cams.emplace_back(slot, jpeg);
		};
		cb.on_wake_requested = [this](uint8_t, const std::string &) { wake_requests++; };
		cb.on_mode_switch_requested = [this](uint8_t, const std::string &, uint8_t mode) {
			last_mode_switch = mode;
			mode_switches++;
		};
		cb.on_music_control = [this](uint8_t, const std::string &name, const MusicControl &c) {
			std::lock_guard<std::mutex> lock(mutex);
			music_controls.emplace_back(name, c);
		};
		cb.on_queue_control = [this](uint8_t slot, const std::string &, const QueueControl &c) {
			std::lock_guard<std::mutex> lock(mutex);
			queue_controls.emplace_back(slot, c);
		};
		cb.on_dj_changed = [this](uint8_t slot, const std::string &) { dj_slot = slot; dj_changes++; };
		cb.on_dj_music = [this](const uint8_t *, size_t) { dj_frames++; };
		cb.on_key_mouse = [this](const KeyMouseUpdate &u) {
			std::lock_guard<std::mutex> lock(mutex);
			key_mouse.push_back(u);
		};
		cb.on_chat = [this](const ChatMessage &m) {
			std::lock_guard<std::mutex> lock(mutex);
			chats.push_back(m);
		};
		cb.on_chat_image = [this](const BlobRef &ref) {
			std::lock_guard<std::mutex> lock(mutex);
			chat_images.push_back(ref);
		};
		cb.on_emote = [this](const Emote &e) {
			std::lock_guard<std::mutex> lock(mutex);
			emotes.push_back(e);
		};
		cb.on_clip = [this](const ClipNews &c) {
			std::lock_guard<std::mutex> lock(mutex);
			clips.push_back(c);
		};
		cb.on_friend_proven = [this](uint8_t slot, const std::string &, const std::array<uint8_t, 16> &fp) {
			std::function<void(uint8_t, const std::array<uint8_t, 16> &)> then;
			{
				std::lock_guard<std::mutex> lock(mutex);
				friends_proven.emplace_back(slot, fp);
				then = on_proven;
			}
			if(then)
				then(slot, fp);
		};
		host = std::make_unique<Host>(config, cb);
		std::string error;
		bool ok = host->Start(&error);
		CHECK(ok);
		if(!ok)
			std::printf("    %s\n", error.c_str());
		StreamInfo info;
		info.codec = VideoCodec::H264;
		info.width = 1280;
		info.height = 720;
		info.fps = 60;
		host->SetStreamInfo(info);
	}

	Invite MakeInvite() const
	{
		Invite invite;
		invite.host = "127.0.0.1";
		invite.port = host->Port();
		invite.secret = config.secret;
		return invite;
	}

	std::vector<Emote> Emotes()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return emotes;
	}
	std::vector<ClipNews> Clips()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return clips;
	}
	/** How many lines of the log hold this. */
	int Logged(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return static_cast<int>(std::count_if(logs.begin(), logs.end(),
			[&](const std::string &line) { return line.find(part) != std::string::npos; }));
	}
};

struct TestGuest
{
	std::unique_ptr<Client> client;
	std::mutex mutex;
	std::vector<SessionState> states;
	std::vector<std::vector<uint8_t>> configs;
	std::vector<AssembledFrame> frames;
	std::vector<uint64_t> frame_ms; // when each of frames was handed out (NowMs)
	std::vector<std::vector<uint8_t>> audio;
	std::vector<std::vector<uint8_t>> music;
	std::vector<MusicNow> music_now;
	std::vector<BlobRef> music_covers;
	std::vector<BlobRef> music_lists;
	std::vector<QueueNow> queue_nows;
	std::vector<BlobRef> queue_states;
	std::vector<std::vector<uint8_t>> haptics;
	std::atomic<int> disconnects{0};
	DisconnectReason reason = DisconnectReason::Timeout;
	std::vector<InputsSnapshot> inputs;
	std::vector<BlobRef> avatars;
	std::vector<std::pair<uint8_t, std::vector<uint8_t>>> voice; // slot, frame
	std::vector<std::pair<uint8_t, std::vector<uint8_t>>> cams;  // slot, picture
	std::vector<ChatMessage> chats;
	std::vector<BlobRef> chat_images;
	std::vector<PictureState> pictures;
	std::vector<Emote> emotes;
	std::vector<ClipNews> clips;
	std::vector<Invite> new_invites;

	~TestGuest() { client->Stop(); } // callbacks use the members below

	TestGuest(const Invite &invite, const std::string &name, uint8_t want = kWantAll, uint32_t connect_timeout_ms = 3000,
		const std::vector<uint8_t> &avatar = {}, uint64_t player_id = 0, uint32_t host_timeout_ms = 1500,
		const std::function<void(ClientConfig &)> &tweak = nullptr)
	{
		ClientConfig config;
		config.invite = invite;
		config.name = name;
		config.avatar = avatar;
		config.player_id = player_id;
		config.want = want;
		config.controller = ControllerKind::Xbox;
		config.connect_timeout_ms = connect_timeout_ms;
		config.host_timeout_ms = host_timeout_ms;
		if(tweak)
			tweak(config);
		client = std::make_unique<Client>(config);
	}

	bool Connect(std::string *error = nullptr)
	{
		std::string e;
		bool ok = client->Connect(&e);
		if(error)
			*error = e;
		if(ok)
		{
			ClientCallbacks cb;
			cb.on_state = [this](const SessionState &s) {
				std::lock_guard<std::mutex> lock(mutex);
				states.push_back(s);
			};
			cb.on_video_config = [this](const uint8_t *d, size_t n) {
				std::lock_guard<std::mutex> lock(mutex);
				configs.emplace_back(d, d + n);
			};
			cb.on_video_frame = [this](const AssembledFrame &f) {
				std::lock_guard<std::mutex> lock(mutex);
				frames.push_back(f);
				frame_ms.push_back(NowMs());
			};
			cb.on_picture = [this](const PictureState &p) {
				std::lock_guard<std::mutex> lock(mutex);
				pictures.push_back(p);
			};
			cb.on_audio = [this](const uint8_t *d, size_t n) {
				std::lock_guard<std::mutex> lock(mutex);
				audio.emplace_back(d, d + n);
			};
			cb.on_music = [this](const uint8_t *d, size_t n) {
				std::lock_guard<std::mutex> lock(mutex);
				music.emplace_back(d, d + n);
			};
			cb.on_music_now = [this](const MusicNow &m) {
				std::lock_guard<std::mutex> lock(mutex);
				music_now.push_back(m);
			};
			cb.on_music_cover = [this](const BlobRef &ref) {
				std::lock_guard<std::mutex> lock(mutex);
				music_covers.push_back(ref);
			};
			cb.on_music_list = [this](const BlobRef &ref) {
				std::lock_guard<std::mutex> lock(mutex);
				music_lists.push_back(ref);
			};
			cb.on_queue_now = [this](const QueueNow &q) {
				std::lock_guard<std::mutex> lock(mutex);
				queue_nows.push_back(q);
			};
			cb.on_queue_state = [this](const BlobRef &ref) {
				std::lock_guard<std::mutex> lock(mutex);
				queue_states.push_back(ref);
			};
			cb.on_haptics = [this](const uint8_t *d, size_t n) {
				std::lock_guard<std::mutex> lock(mutex);
				haptics.emplace_back(d, d + n);
			};
			cb.on_disconnected = [this](DisconnectReason r) {
				reason = r;
				disconnects++;
			};
			cb.on_inputs = [this](const InputsSnapshot &snapshot) {
				std::lock_guard<std::mutex> lock(mutex);
				inputs.push_back(snapshot);
			};
			cb.on_avatar = [this](const BlobRef &ref) {
				std::lock_guard<std::mutex> lock(mutex);
				avatars.push_back(ref);
			};
			cb.on_voice = [this](uint8_t slot, const uint8_t *d, size_t n) {
				std::lock_guard<std::mutex> lock(mutex);
				voice.emplace_back(slot, std::vector<uint8_t>(d, d + n));
			};
			cb.on_cam_frame = [this](uint8_t slot, const std::vector<uint8_t> &jpeg) {
				std::lock_guard<std::mutex> lock(mutex);
				cams.emplace_back(slot, jpeg);
			};
			cb.on_chat = [this](const ChatMessage &m) {
				std::lock_guard<std::mutex> lock(mutex);
				chats.push_back(m);
			};
			cb.on_chat_image = [this](const BlobRef &ref) {
				std::lock_guard<std::mutex> lock(mutex);
				chat_images.push_back(ref);
			};
			cb.on_emote = [this](const Emote &e) {
				std::lock_guard<std::mutex> lock(mutex);
				emotes.push_back(e);
			};
			cb.on_clip = [this](const ClipNews &c) {
				std::lock_guard<std::mutex> lock(mutex);
				clips.push_back(c);
			};
			cb.on_new_invite = [this](const Invite &i) {
				std::lock_guard<std::mutex> lock(mutex);
				new_invites.push_back(i);
			};
			client->Start(cb);
		}
		return ok;
	}

	SessionState LastState()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return states.empty() ? SessionState() : states.back();
	}

	/** Waits until this guest's own last state lists count players, the host with them: each guest hears of the others by
	 *  itself, one of them later than another. */
	bool SeesPlayers(size_t count, int timeout_ms = 3000)
	{
		return WaitFor([&] { return LastState().participants.size() == count; }, timeout_ms);
	}

	/** The invites the host handed over (on_new_invite), oldest first. */
	std::vector<Invite> NewInvites()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return new_invites;
	}
	/** The last of them; one without a key while there is none. */
	Invite NewInvite()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return new_invites.empty() ? Invite() : new_invites.back();
	}

	size_t FrameCount()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return frames.size();
	}

	size_t VoiceCount(int slot = -1)
	{
		std::lock_guard<std::mutex> lock(mutex);
		size_t n = 0;
		for(const auto &v : voice)
			n += slot < 0 || v.first == slot;
		return n;
	}

	std::vector<ChatMessage> Chats()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return chats;
	}

	std::vector<Emote> Emotes()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return emotes;
	}
	std::vector<ClipNews> Clips()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return clips;
	}

	size_t CamCount(int slot = -1)
	{
		std::lock_guard<std::mutex> lock(mutex);
		size_t n = 0;
		for(const auto &c : cams)
			n += slot < 0 || c.first == slot;
		return n;
	}
};

TEST(net_handshake_and_roster)
{
	TestHost h;
	h.host->SetAudioHeader({ true, 2, 16, 48000, 480, 0 });
	TestGuest g(h.MakeInvite(), "Friend");
	std::string error;
	CHECK(g.Connect(&error));
	if(!error.empty())
		std::printf("    %s\n", error.c_str());
	CHECK(g.client->Welcome().slot == 1);
	CHECK(g.client->Welcome().host_name == "Host");
	CHECK(g.client->Welcome().stream.width == 1280 && g.client->Welcome().stream.fps == 60);
	CHECK(g.client->Welcome().audio.valid && g.client->Welcome().audio.rate == 48000);

	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	auto guests = h.host->Guests();
	CHECK(guests.size() == 1);
	if(guests.size() == 1)
	{
		CHECK(guests[0].name == "Friend" && guests[0].slot == 1 && guests[0].can_control);
		CHECK(guests[0].controller == ControllerKind::Xbox);
		CHECK(guests[0].want == kWantAll);
	}
	// The host says so a moment after its list has changed, outside its lock
	CHECK(WaitFor([&] { return h.guest_changes > 0; }, 2000));
	// a guest that wants video needs a key frame to start
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));

	CHECK(WaitFor([&] { return g.LastState().participants.size() == 2; }, 2000));
	SessionState s = g.LastState();
	CHECK(s.your_slot == 1);
	CHECK(s.mix_mode == MixMode::Together);
	if(s.participants.size() == 2)
	{
		CHECK(s.participants[0].slot == 0 && (s.participants[0].flags & kParticipantHost) && s.participants[0].name == "Host");
		CHECK(s.participants[1].slot == 1 && s.participants[1].name == "Friend");
		CHECK(s.participants[1].flags & kParticipantCanControl);
	}

	// second guest gets the next slot and both see three participants
	TestGuest g2(h.MakeInvite(), "Other");
	CHECK(g2.Connect());
	CHECK(g2.client->Welcome().slot == 2);
	CHECK(WaitFor([&] { return g.LastState().participants.size() == 3 && g2.LastState().participants.size() == 3; }, 2000));

	// leaving is noticed right away
	g2.client->Stop();
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 1000));
	CHECK(WaitFor([&] { return g.LastState().participants.size() == 2; }, 1000));

	// RTT gets measured on loopback
	CHECK(WaitFor([&] { return g.client->Stats().packets_received > 3; }, 2000));
	CHECK(g.client->Stats().rtt_ms < 50);
}

/** The flags of a player as a guest sees them, or 0 while that player is not in its state. */
static uint8_t FlagsOf(TestGuest &g, uint8_t slot)
{
	for(const Participant &p : g.LastState().participants)
	{
		if(p.slot == slot)
			return p.flags;
	}
	return 0;
}

/** What a guest's app was told of a player's microphone and webcam (MediaFlags). */
static uint8_t MediaOf(TestGuest &g, uint8_t slot)
{
	for(const Participant &p : g.LastState().participants)
	{
		if(p.slot == slot)
			return p.media;
	}
	return 0;
}

TEST(net_guest_sends_the_console_to_sleep_only_where_the_host_allows_and_last_out)
{
	// By default only the host decides: a guest is told so, and asking changes nothing
	{
		TestHost h;
		TestGuest g(h.MakeInvite(), "Friend");
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return g.LastState().participants.size() == 2; }, 2000));
		CHECK(FlagsOf(g, 0) & kParticipantMaySleep);
		CHECK(!(FlagsOf(g, 1) & kParticipantMaySleep));
		g.client->Stop(true);
		// It left, like any guest
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
		CHECK(h.sleep_requests == 0);
	}
	// Allowed: the last one out only. While others are in, nobody is told so and asking
	// changes nothing (an app that does not look); alone, the guest is told at once, loses it
	// again when somebody comes, and leaving that way is heard once
	{
		TestHost h(4, {}, [](HostConfig &c) { c.guests_may_sleep = true; });
		CHECK(h.host->GuestsMaySleep());
		TestGuest early(h.MakeInvite(), "Early");
		TestGuest stays(h.MakeInvite(), "Stays");
		TestGuest g(h.MakeInvite(), "Sleepy");
		CHECK(early.Connect());
		CHECK(stays.Connect());
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return g.LastState().participants.size() == 4; }, 2000));
		CHECK(FlagsOf(g, 0) & kParticipantMaySleep);
		CHECK(!(FlagsOf(g, g.LastState().your_slot) & kParticipantMaySleep));
		early.client->Stop(true);
		CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
		CHECK(h.sleep_requests == 0);
		CHECK(!(FlagsOf(g, g.LastState().your_slot) & kParticipantMaySleep));
		// A guest that just leaves does not put anything to sleep
		stays.client->Stop();
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		CHECK(h.sleep_requests == 0);
		CHECK(WaitFor([&] { return (FlagsOf(g, g.LastState().your_slot) & kParticipantMaySleep) != 0; }, 2000));
		{
			TestGuest late(h.MakeInvite(), "Late");
			CHECK(late.Connect());
			CHECK(WaitFor([&] { return (FlagsOf(g, g.LastState().your_slot) & kParticipantMaySleep) == 0; }, 2000));
			CHECK(!(FlagsOf(late, late.LastState().your_slot) & kParticipantMaySleep));
			late.client->Stop();
			CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		}
		CHECK(WaitFor([&] { return (FlagsOf(g, g.LastState().your_slot) & kParticipantMaySleep) != 0; }, 2000));
		CHECK(h.sleep_requests == 0);
		g.client->Stop(true);
		CHECK(WaitFor([&] { return h.sleep_requests == 1; }, 2000));
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
		{
			std::lock_guard<std::mutex> lock(h.mutex);
			CHECK(h.sleep_name == "Sleepy");
		}
		// The goodbye goes out twice; the second one is nobody's
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
		CHECK(h.sleep_requests == 1);
	}
	// Switched while guests are there: they are told at once
	{
		TestHost h;
		TestGuest g(h.MakeInvite(), "Friend");
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return g.LastState().participants.size() == 2; }, 2000));
		CHECK(!(FlagsOf(g, 1) & kParticipantMaySleep));
		h.host->SetGuestsMaySleep(true);
		CHECK(WaitFor([&] { return (FlagsOf(g, 1) & kParticipantMaySleep) != 0; }, 2000));
		h.host->SetGuestsMaySleep(false);
		CHECK(WaitFor([&] { return (FlagsOf(g, 1) & kParticipantMaySleep) == 0; }, 2000));
		g.client->Stop(true);
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
		std::this_thread::sleep_for(std::chrono::milliseconds(150));
		CHECK(h.sleep_requests == 0);
	}
}

/** Connects on a thread of its own, for a guest that waits for the host. */
struct Knocker
{
	TestGuest guest;
	std::atomic<bool> waiting{false};
	std::atomic<int> done{0}; // 1 in, 2 not
	std::string error;
	std::thread thread;

	Knocker(const Invite &invite, const std::string &name, uint64_t player_id)
		: guest(invite, name, kWantAll, 3000, {}, player_id, 1500, [this](ClientConfig &c) {
			c.admission_timeout_ms = 6000;
			c.on_waiting = [this] { waiting = true; };
		})
	{
		thread = std::thread([this] {
			std::string e;
			bool ok = guest.Connect(&e);
			error = e;
			done = ok ? 1 : 2;
		});
	}
	~Knocker()
	{
		guest.client->CancelConnect();
		if(thread.joinable())
			thread.join();
	}
};

TEST(net_host_lets_each_newcomer_in_by_hand)
{
	TestHost h(4, {}, [](HostConfig &c) { c.join_policy = JoinPolicy::Ask; c.pending_timeout_ms = 1500; });
	CHECK(h.host->GetJoinPolicy() == JoinPolicy::Ask);

	// Knocks, is told to wait, and is let in
	{
		Knocker k(h.MakeInvite(), "Pixel", 0x1111);
		CHECK(WaitFor([&] { return k.waiting.load(); }, 2000));
		CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 1000));
		CHECK(h.pending_changes > 0);
		std::vector<PendingGuest> pending = h.host->Pending();
		CHECK(!pending.empty() && pending[0].name == "Pixel" && !pending[0].web);
		CHECK(h.host->Guests().empty());
		if(!pending.empty())
			h.host->Admit(pending[0].id, true);
		CHECK(WaitFor([&] { return k.done.load() == 1; }, 3000));
		CHECK(h.host->Pending().empty());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		k.guest.client->Stop();
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
	}
	// Who was let in once comes back without asking
	{
		TestGuest again(h.MakeInvite(), "Pixel", kWantAll, 3000, {}, 0x1111);
		CHECK(again.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}
	// Refused: told so, and refused again later
	{
		Knocker k(h.MakeInvite(), "Troll", 0x2222);
		CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 2000));
		std::vector<PendingGuest> pending = h.host->Pending();
		if(!pending.empty())
			h.host->Admit(pending[0].id, false);
		CHECK(WaitFor([&] { return k.done.load() == 2; }, 3000));
		CHECK(k.error == "The host did not let you in.");
	}
	{
		TestGuest again(h.MakeInvite(), "Troll", kWantAll, 3000, {}, 0x2222);
		std::string error;
		CHECK(!again.Connect(&error));
		CHECK(error == "The host did not let you in.");
		CHECK(h.host->Pending().empty());
	}
	// One that gives up is forgotten
	{
		auto k = std::make_unique<Knocker>(h.MakeInvite(), "Shy", 0x3333);
		CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 2000));
		k.reset();
		CHECK(WaitFor([&] { return h.host->Pending().empty(); }, 4000));
	}
	// Nobody asked any more: who waits gets in
	{
		Knocker k(h.MakeInvite(), "Late", 0x4444);
		CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 2000));
		h.host->SetJoinPolicy(JoinPolicy::Open);
		CHECK(WaitFor([&] { return k.done.load() == 1; }, 3000));
		CHECK(h.host->Pending().empty());
	}
}

TEST(net_newcomers_watch_first_and_keep_the_hosts_choice)
{
	TestHost h(4, {}, [](HostConfig &c) { c.join_policy = JoinPolicy::WatchFirst; });
	auto can_control = [&](const std::string &name) {
		for(const GuestInfo &g : h.host->Guests())
		{
			if(g.name == name)
				return g.can_control ? 1 : 0;
		}
		return -1;
	};
	uint8_t slot = 0;
	{
		TestGuest g(h.MakeInvite(), "Pixel", kWantAll, 3000, {}, 0x5555);
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return can_control("Pixel") == 0; }, 2000));
		slot = g.client->Welcome().slot;
		// The host lets it play, and that holds when it comes back
		h.host->SetGuestCanControl(slot, true);
		CHECK(WaitFor([&] { return can_control("Pixel") == 1; }, 2000));
	}
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
	{
		TestGuest g(h.MakeInvite(), "Pixel", kWantAll, 3000, {}, 0x5555);
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return can_control("Pixel") == 1; }, 2000));
	}
	{
		TestGuest other(h.MakeInvite(), "Other", kWantAll, 3000, {}, 0x6666);
		CHECK(other.Connect());
		CHECK(WaitFor([&] { return can_control("Other") == 0; }, 2000));
	}
}

TEST(net_closed_session_and_blocked_players)
{
	TestHost h;
	TestGuest in(h.MakeInvite(), "In", kWantAll, 3000, {}, 0x7777);
	CHECK(in.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));

	h.host->SetLocked(true);
	CHECK(h.host->Locked());
	{
		TestGuest newcomer(h.MakeInvite(), "New", kWantAll, 3000, {}, 0x8888);
		std::string error;
		CHECK(!newcomer.Connect(&error));
		CHECK(error == "The host has closed the session to newcomers.");
	}
	// Who is in may come back, closed or not
	in.client->Stop();
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
	{
		TestGuest back(h.MakeInvite(), "In", kWantAll, 3000, {}, 0x7777);
		CHECK(back.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		h.host->SetLocked(false);
		// Removed and blocked: gone, and kept out
		h.host->KickGuest(back.client->Welcome().slot, true);
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
	}
	{
		TestGuest again(h.MakeInvite(), "In", kWantAll, 3000, {}, 0x7777);
		std::string error;
		CHECK(!again.Connect(&error));
		CHECK(error == "The host did not let you in.");
	}
	// Removed without blocking: may come back
	{
		TestGuest other(h.MakeInvite(), "Other", kWantAll, 3000, {}, 0x9999);
		CHECK(other.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		h.host->KickGuest(other.client->Welcome().slot);
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
	}
	{
		TestGuest other(h.MakeInvite(), "Other", kWantAll, 3000, {}, 0x9999);
		CHECK(other.Connect());
	}
}

TEST(net_wrong_secret_gets_no_answer)
{
	TestHost h;
	Invite invite = h.MakeInvite();
	invite.secret[0] ^= 0x55;
	TestGuest g(invite, "Intruder", kWantAll, 600);
	std::string error;
	CHECK(!g.Connect(&error));
	CHECK(!error.empty());
	CHECK(h.host->Guests().empty());
}

TEST(net_garbage_packets_are_ignored)
{
	TestHost h;
	UdpSocket s;
	std::vector<Address> addrs;
	CHECK(Resolve("127.0.0.1", h.host->Port(), addrs, nullptr));
	CHECK(s.OpenFor(addrs[0], nullptr));
	std::mt19937 rng(42);
	for(int i = 0; i < 300; i++)
	{
		std::vector<uint8_t> junk(1 + rng() % 1400);
		for(auto &b : junk)
			b = static_cast<uint8_t>(rng());
		if(i % 3 == 0 && junk.size() > 2)
		{
			junk[0] = static_cast<uint8_t>(PacketType::Hello);
			junk[1] = kProtocolVersion;
		}
		s.SendTo(junk.data(), junk.size(), addrs[0]);
	}
	// nothing comes back, nobody joined, and a real guest can still connect
	uint8_t buf[2048];
	Address from;
	CHECK(s.RecvFrom(buf, sizeof(buf), from, 200) == 0);
	CHECK(h.host->Guests().empty());
	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
}

TEST(net_session_full)
{
	TestHost h(1);
	TestGuest g1(h.MakeInvite(), "One");
	CHECK(g1.Connect());
	TestGuest g2(h.MakeInvite(), "Two", kWantAll, 1500);
	std::string error;
	CHECK(!g2.Connect(&error));
	CHECK(error.find("full") != std::string::npos);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 1000));
}

TEST(net_room_size_changes_while_the_session_runs)
{
	TestHost h(1);
	TestGuest g1(h.MakeInvite(), "One");
	CHECK(g1.Connect());
	CHECK(h.host->MaxGuests() == 1);
	// one more place: the second gets in
	h.host->SetMaxGuests(2);
	TestGuest g2(h.MakeInvite(), "Two");
	CHECK(g2.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 1000));
	// fewer places than are in: nobody goes, a newcomer finds it full
	h.host->SetMaxGuests(1);
	TestGuest g3(h.MakeInvite(), "Three", kWantAll, 1500);
	std::string error;
	CHECK(!g3.Connect(&error));
	CHECK(error.find("full") != std::string::npos);
	CHECK(h.host->Guests().size() == 2);
	// never fewer than one, never more than a room holds: 16 with the host, so 15 guests
	h.host->SetMaxGuests(0);
	CHECK(h.host->MaxGuests() == 1);
	h.host->SetMaxGuests(100);
	CHECK(h.host->MaxGuests() == kRoomGuests && kRoomGuests == 15);
	h.host->SetMaxGuests(16);
	CHECK(h.host->MaxGuests() == 15);
	h.host->SetMaxGuests(15);
	CHECK(h.host->MaxGuests() == 15);
	// and one made for more starts with as many
	TestHost big(16);
	CHECK(big.host->MaxGuests() == 15);
}

TEST(net_new_invite_while_the_session_runs)
{
	TestHost h;
	const Invite old_invite = h.MakeInvite();
	TestGuest g1(old_invite, "One");
	CHECK(g1.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 1000));

	Secret fresh = GenerateSecret();
	h.host->SetSecret(fresh);
	// the old invite gets no answer any more
	TestGuest g2(old_invite, "Two", kWantAll, 1200);
	std::string error;
	CHECK(!g2.Connect(&error));
	CHECK(h.host->Guests().size() == 1);
	// the new one gets in
	Invite new_invite = old_invite;
	new_invite.secret = fresh;
	TestGuest g3(new_invite, "Three");
	CHECK(g3.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 1000));
	// and who was in before stays in, and is still heard
	g1.client->SetInput(Pad(kButtonCircle));
	CHECK(WaitFor([&] { return (h.host->MixedInput().buttons & kButtonCircle) != 0; }, 1000));
}

TEST(new_key_round_trip)
{
	NewKey k;
	k.number = 3;
	for(size_t i = 0; i < k.secret.size(); i++)
		k.secret[i] = static_cast<uint8_t>(i);
	std::vector<uint8_t> bytes;
	ByteWriter w(bytes);
	WriteNewKey(w, k);
	// As the page for web browsers reads it (test/web/newkey.test.mjs)
	CHECK(bytes == std::vector<uint8_t>({ 0, 0, 0, 3, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }));
	NewKey back;
	ByteReader r(bytes.data(), bytes.size());
	CHECK(ReadNewKey(r, back) && back.number == 3 && back.secret == k.secret);
	// What a later version adds is read past; a short one and one without a number are none
	bytes.push_back(7);
	ByteReader longer(bytes.data(), bytes.size());
	CHECK(ReadNewKey(longer, back) && back.secret == k.secret);
	ByteReader cut(bytes.data(), 19);
	CHECK(!ReadNewKey(cut, back));
	std::vector<uint8_t> none(20, 0);
	ByteReader unnumbered(none.data(), none.size());
	CHECK(!ReadNewKey(unnumbered, back));
}

TEST(net_a_new_invite_reaches_who_is_in_so_that_they_come_back)
{
	TestHost h;
	// A guest whose packets get lost now and then, and one of the viewer queue
	h.host->AddTicket("ticket-luna", TicketRights{}, 5000);
	const Invite old_invite = h.MakeInvite();
	auto ann = std::make_unique<TestGuest>(old_invite, "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
	TestGuest luna(old_invite, "Luna", 0, 3000, {}, 0x2222, 1500, [](ClientConfig &c) { c.ticket = "ticket-luna"; });
	CHECK(ann->Connect() && luna.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	h.host->SetSimulatedLoss(0.4, 7);
	ann->client->SetSimulatedLoss(0.4, 8);

	const Secret first = GenerateSecret(), fresh = GenerateSecret();
	h.host->SetSecret(first, NewKeyFor::GuestsInside);
	h.host->SetSecret(fresh, NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return ann->NewInvite().secret == fresh; }, 5000));
	h.host->SetSimulatedLoss(0.0);
	ann->client->SetSimulatedLoss(0.0);
	const Invite handed = ann->NewInvite();
	CHECK(handed.host == old_invite.host && handed.port == old_invite.port);
	// Each once, however often it was sent
	SleepMs(1000);
	CHECK(ann->NewInvites().size() <= 2);
	// Who came through the viewer queue has a turn, not the invite
	CHECK(luna.NewInvites().empty());

	// Ann's connection breaks: she is back with the invite she was handed, in her place
	const uint8_t place = ann->client->Welcome().slot;
	ann.reset();
	TestGuest late(old_invite, "Late", 0, 1000, {}, 0x3333);
	CHECK(!late.Connect());
	ann = std::make_unique<TestGuest>(handed, "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
	CHECK(ann->Connect());
	CHECK(ann->client->Welcome().slot == place);

	// The host gets its console back: the room that follows has the new key and its players, and she joins that
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const HostMemory memory = h.host->Memory();
	HostConfig config = h.config;
	config.port = h.host->Port();
	config.secret = fresh;
	h.host->StopForReconnect();
	CHECK(WaitFor([&] { return ann->disconnects == 1 && ann->reason == DisconnectReason::HostReconnecting; }, 1000));
	Host next(config, HostCallbacks());
	next.Remember(memory);
	std::string error;
	CHECK(next.Start(&error));
	TestGuest again(handed, "Ann", 0, 3000, {}, 0x1111);
	CHECK(again.Connect());
	CHECK(again.client->Welcome().slot == place);
}

TEST(net_a_new_key_is_handed_to_nobody_unless_the_host_says_so)
{
	TestHost h;
	TestGuest g(h.MakeInvite(), "One", 0);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	// Another key without a word to who is in: they stay, and are told nothing
	h.host->SetSecret(GenerateSecret());
	SleepMs(1000);
	CHECK(g.NewInvites().empty() && h.host->Guests().size() == 1);
	// One on its way is taken back by such a change, and by the start of the next group
	const Secret given = GenerateSecret();
	h.host->SetSimulatedLoss(1.0, 1);
	h.host->SetSecret(given, NewKeyFor::GuestsInside);
	h.host->SetSecret(GenerateSecret());
	h.host->SetSimulatedLoss(0.0);
	SleepMs(1000);
	CHECK(g.NewInvites().empty());
	h.host->StartOver(GenerateSecret());
	CHECK(WaitFor([&] { return g.disconnects == 1; }, 2000));
	CHECK(g.NewInvites().empty());
}

TEST(net_host_starts_over_with_a_new_group)
{
	TestHost h(4, {}, [](HostConfig &c) { c.join_policy = JoinPolicy::WatchFirst; });
	const Invite old_invite = h.MakeInvite();
	TestGuest a(old_invite, "Ann", kWantAll, 3000, {}, 0x1111);
	TestGuest b(old_invite, "Ben", kWantAll, 3000, {}, 0x2222);
	CHECK(a.Connect() && b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t sa = a.client->Welcome().slot;
	h.host->SetGuestCanControl(sa, true);
	h.host->SetMixMode(MixMode::LastActive);
	h.host->SetTurnPolicy(TurnPolicy::Turns);
	h.host->GiveControl(sa);
	CHECK(h.host->SendChat("the first group's secret plan", ChatEmbed(), {}).seq != 0);
	CHECK(WaitFor([&] { return a.Chats().size() == 1; }, 2000));

	Secret fresh = GenerateSecret();
	h.host->StartOver(fresh);
	// Everybody is gone at once, and told that the session has ended (they do not try again)
	CHECK(h.host->Guests().empty());
	CHECK(WaitFor([&] { return a.disconnects.load() == 1 && b.disconnects.load() == 1; }, 2000));
	CHECK(a.reason == DisconnectReason::HostEnded && b.reason == DisconnectReason::HostEnded);
	// The host plays again, the turns begin with it
	ControlState c = h.host->Control();
	CHECK(c.holder == 0 && c.order == std::vector<uint8_t>({ 0 }));
	CHECK(h.host->HostInControl());
	// The old invite gets no answer
	TestGuest late(old_invite, "Late", kWantAll, 1200, {}, 0x3333);
	CHECK(!late.Connect());
	// The next group comes with the new one: no chat of the group before, and the host's
	// choice to let Ann play is not remembered (watch first, as for anybody new)
	Invite new_invite = old_invite;
	new_invite.secret = fresh;
	TestGuest again(new_invite, "Ann", kWantAll, 3000, {}, 0x1111);
	TestGuest next(new_invite, "Cleo", kWantAll, 3000, {}, 0x4444);
	CHECK(again.Connect() && next.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(again.Chats().empty() && next.Chats().empty());
	for(const GuestInfo &g : h.host->Guests())
		CHECK(!g.can_control);
	CHECK(h.host->GetChatMarks().reactions.empty());
	// The chat goes on for the new group
	CHECK(h.host->SendChat("welcome, next group", ChatEmbed(), {}).seq != 0);
	CHECK(WaitFor([&] { return again.Chats().size() == 1 && again.Chats()[0].text == "welcome, next group"; }, 2000));
}

TEST(net_input_reaches_host_and_is_merged)
{
	TestHost h;
	TestGuest g(h.MakeInvite(), "Friend", 0);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));

	h.host->SetLocalInput(Pad(kButtonCross));
	CHECK(h.host->MixedInput().buttons == kButtonCross);

	int before = h.input_changes;
	PadState guest_state = Pad(kButtonCircle, -20000, 15000, 0, 180);
	guest_state.gyro[2] = 0.5f;
	g.client->SetInput(guest_state);
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == (kButtonCross | kButtonCircle); }, 1000));
	// the host was told to fetch the new state (the callback runs a moment after the input is in)
	CHECK(WaitFor([&] { return h.input_changes > before; }, 1000));
	PadState m = h.host->MixedInput();
	CHECK(m.left_x == -20000 && m.left_y == 15000 && m.r2 == 180);
	CHECK(m.gyro[2] == 0.5f);

	// release
	g.client->SetInput(Pad(0));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonCross; }, 1000));

	// host takes the guest's control away
	g.client->SetInput(Pad(kButtonTriangle));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == (kButtonCross | kButtonTriangle); }, 1000));
	h.host->SetGuestCanControl(1, false);
	CHECK(h.host->MixedInput().buttons == kButtonCross);
	CHECK(WaitFor([&] {
		SessionState s = g.LastState();
		return s.participants.size() == 2 && !(s.participants[1].flags & kParticipantCanControl);
	}, 1000));
	h.host->SetGuestCanControl(1, true);
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == (kButtonCross | kButtonTriangle); }, 1000));

	// watch-only mode for everybody
	h.host->SetMixMode(MixMode::HostOnly);
	CHECK(h.host->MixedInput().buttons == kButtonCross);
	CHECK(WaitFor([&] { return g.LastState().mix_mode == MixMode::HostOnly; }, 1000));
	h.host->SetMixMode(MixMode::Together);
}

/** The guests' latest word on who plays. */
static ControlState GuestControl(TestGuest &g)
{
	return g.LastState().control;
}

static bool InControl(Host &host, uint8_t slot)
{
	if(slot == 0)
		return host.HostInControl();
	for(const GuestInfo &g : host.Guests())
	{
		if(g.slot == slot)
			return g.in_control;
	}
	return false;
}

TEST(supporter_keys_are_signed_and_run_out)
{
	SupporterPrivateKey priv;
	SupporterPublicKey pub;
	CHECK(GenerateSupporterKeyPair(priv, pub));
	SupporterPublicKey again;
	CHECK(SupporterPublicFromPrivate(priv, again) && again == pub);
	const std::string pub_text = SupporterPublicKeyToText(pub);
	SupporterPublicKey parsed;
	CHECK(SupporterPublicKeyFromText(pub_text, parsed) && parsed == pub);
	CHECK(!SupporterPublicKeyFromText("", parsed) && !SupporterPublicKeyFromText("abc", parsed));

	const std::string id = NewSupporterId();
	CHECK(id.size() == 16 && id != NewSupporterId());
	const int64_t now = 1800000000;
	const std::string key = IssueSupporterKey(priv, id, now + 3600);
	CHECK(key.compare(0, 9, "psrpt-s1.") == 0 && key.size() <= kMaxSupporterKeyText);
	SupporterKey k;
	CHECK(CheckSupporterKey(key, pub, now, {}, &k) == SupporterCheck::Valid);
	CHECK(k.id == id && k.expires == now + 3600);
	CHECK(CheckSupporterKey(key, pub_text, now, {}) == SupporterCheck::Valid);
	// Runs out
	CHECK(CheckSupporterKey(key, pub, now + 3600, {}, &k) == SupporterCheck::Expired && k.id == id);
	// Withdrawn
	CHECK(CheckSupporterKey(key, pub, now, { id }) == SupporterCheck::Revoked);
	// Somebody else's key pair
	SupporterPrivateKey other_priv;
	SupporterPublicKey other_pub;
	CHECK(GenerateSupporterKeyPair(other_priv, other_pub));
	CHECK(CheckSupporterKey(key, other_pub, now, {}) == SupporterCheck::BadSignature);
	CHECK(CheckSupporterKey(IssueSupporterKey(other_priv, id, now + 3600), pub, now, {}) == SupporterCheck::BadSignature);
	// A longer life written into the payload breaks the signature
	{
		const size_t dot = key.find('.', 9);
		std::vector<uint8_t> payload;
		CHECK(Base64UrlDecode(key.substr(9, dot - 9), payload));
		std::string p(payload.begin(), payload.end());
		p.replace(p.find("\"exp\":") + 6, 1, "9");
		std::string forged = "psrpt-s1." + Base64UrlEncode(reinterpret_cast<const uint8_t *>(p.data()), p.size()) + key.substr(dot);
		CHECK(CheckSupporterKey(forged, pub, now, {}) == SupporterCheck::BadSignature);
	}
	// Not a key
	for(const std::string &bad : { std::string(), std::string("psrpt-s1."), std::string("psrpt-s1.a.b"), std::string("psrpt-s2.") + key.substr(9),
		key + ".x", key.substr(0, key.size() - 4), std::string(300, 'a') })
		CHECK(CheckSupporterKey(bad, pub, now, {}) == SupporterCheck::Malformed);
	// A build without the project's public key knows no supporters
	CHECK(CheckSupporterKey(key, std::string(), now, {}) == SupporterCheck::NoPublicKey);
	// The id is 16 lowercase hex digits; renewing keeps it
	CHECK(IssueSupporterKey(priv, "XYZ", now + 10).empty());
	CHECK(IssueSupporterKey(priv, "0123456789ABCDEF", now + 10).empty());
	const std::string renewed = IssueSupporterKey(priv, id, now + 86400 * 31);
	CHECK(CheckSupporterKey(renewed, pub, now + 7200, {}, &k) == SupporterCheck::Valid && k.id == id);
}

TEST(supporter_key_matches_a_known_signature)
{
	// RFC 8032 test 1's key pair: what every other verifier (PHP sodium, a relay) gets the same
	const uint8_t seed[32] = { 0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba, 0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4,
		0x44, 0x49, 0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac, 0x03, 0x1c, 0xae, 0x7f, 0x60 };
	SupporterPrivateKey priv;
	std::memcpy(priv.data(), seed, 32);
	SupporterPublicKey pub;
	CHECK(SupporterPublicFromPrivate(priv, pub));
	CHECK(SupporterPublicKeyToText(pub) == "11qYAYKxCrfVS_7TyWQHOg7hcvPapiMlrwIaaPcHURo");
	const std::string key = IssueSupporterKey(priv, "0123456789abcdef", 2000000000);
	// Ed25519 is deterministic: the same key every time, and the one PHP's sodium makes
	// (sodium_crypto_sign_detached with this seed), which the servers check with
	CHECK(key == "psrpt-s1.eyJ2IjoxLCJpZCI6IjAxMjM0NTY3ODlhYmNkZWYiLCJleHAiOjIwMDAwMDAwMDB9."
		"APLyhR-8sEAj2bApRe9t0kyuKdDn5mjX6tTTr_zBFmSEG_FHBK1UO-d-3ywxONeDccogfx8d_RQOJgkWsWhhBA");
	CHECK(CheckSupporterKey(key, pub, 1999999999, {}) == SupporterCheck::Valid);
}

TEST(net_supporters_get_a_heart_the_host_has_checked)
{
	SupporterPrivateKey priv;
	SupporterPublicKey pub;
	CHECK(GenerateSupporterKeyPair(priv, pub));
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	const std::string good = IssueSupporterKey(priv, NewSupporterId(), now + 3600);
	// Guests prove it with the looks server's proof, bound to their installation, never with the key
	std::array<uint8_t, 32> server_seed, other_seed;
	InstallationPublicKey server_pub, other_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub) && GenerateInstallationKey(other_seed, other_pub));
	InstallationPrivateKey ann_priv, ben_priv, cleo_priv, finn_priv;
	InstallationPublicKey ann_pub, ben_pub, cleo_pub, finn_pub;
	CHECK(GenerateInstallationKey(ann_priv, ann_pub) && GenerateInstallationKey(ben_priv, ben_pub)
		&& GenerateInstallationKey(cleo_priv, cleo_pub) && GenerateInstallationKey(finn_priv, finn_pub));
	auto proof_for = [&](const InstallationPublicKey &inst, int64_t expires, const std::array<uint8_t, 32> &seed) {
		OwnershipProof p;
		p.installation = InstallationKeyToText(inst);
		p.kind = "supporter";
		p.id = kSupporterProofId;
		p.issued = now - 10;
		p.expires = expires;
		return IssueOwnershipProof(seed, p);
	};
	const std::string ann_proof = proof_for(ann_pub, now + 3600, server_seed);
	auto with_proof = [](const std::string &proof, const InstallationPrivateKey &key) {
		return [proof, key](ClientConfig &c) {
			c.supporter_proof = proof;
			c.installation_key = key;
			c.has_installation_key = true;
		};
	};

	TestHost h(6, {}, [&](HostConfig &c) {
		c.supporter_public_key = SupporterPublicKeyToText(pub);
		c.proof_public_key = InstallationKeyToText(server_pub);
		c.own_supporter_key = good;
	});
	TestGuest a(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, with_proof(ann_proof, ann_priv));
	// Run out; signed by somebody else; Ann's proof in another installation; none
	TestGuest b(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, with_proof(proof_for(ben_pub, now - 10, server_seed), ben_priv));
	TestGuest c(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500, with_proof(proof_for(cleo_pub, now + 3600, other_seed), cleo_priv));
	TestGuest f(h.MakeInvite(), "Finn", kWantAll, 3000, {}, 0, 1500, with_proof(ann_proof, finn_priv));
	TestGuest d(h.MakeInvite(), "Dan");
	CHECK(a.Connect() && b.Connect() && c.Connect() && f.Connect() && d.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 5; }, 3000));
	auto heart = [&](TestGuest &g, const std::string &name) {
		for(const Participant &p : g.LastState().participants)
		{
			if(p.name == name)
				return (p.flags & kParticipantSupporter) ? 1 : 0;
		}
		return -1;
	};
	CHECK(WaitFor([&] { return heart(d, "Ann") == 1 && heart(d, "Dan") == 0; }, 2000));
	CHECK(heart(d, "Ben") == 0 && heart(d, "Cleo") == 0 && heart(d, "Finn") == 0);
	// The host's own key, which never leaves it
	CHECK(heart(d, "Host") == 1);
	h.host->SetOwnSupporterKey("");
	CHECK(WaitFor([&] { return heart(a, "Host") == 0; }, 2000));
	int supporters = 0;
	for(const GuestInfo &g : h.host->Guests())
		supporters += g.supporter ? 1 : 0;
	CHECK(supporters == 1);

	// A host without the proofs' key shows no hearts for guests
	TestHost plain;
	TestGuest e(plain.MakeInvite(), "Eve", kWantAll, 3000, {}, 0, 1500, with_proof(ann_proof, ann_priv));
	CHECK(e.Connect());
	CHECK(WaitFor([&] { return plain.host->Guests().size() == 1; }, 2000));
	CHECK(!plain.host->Guests()[0].supporter);
	CHECK(WaitFor([&] { return heart(e, "Eve") == 0; }, 2000));

	// The Hello: the proof after everything hosts before 1.2.3 know, the key, the look and the skin's
	// proof before it written empty; the key itself is never in it
	HelloPayload hello;
	hello.name = "Ann";
	hello.player_id = 7;
	hello.supporter_proof = ann_proof;
	CHECK(SignWithInstallation(ann_priv, SupporterChallenge(hello.guest_nonce), hello.supporter_sig));
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteHello(w, hello);
	HelloPayload back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadHello(r, back) && back.supporter_key.empty() && back.look.kind == LookKind::None && back.ownership_proof.empty()
		&& back.supporter_proof == ann_proof && back.supporter_sig == hello.supporter_sig && back.player_id == 7);
	CHECK(CheckSupporterProof(back.supporter_proof, back.supporter_sig, back.guest_nonce, InstallationKeyToText(server_pub), now));
	// Signed for another Hello, or a proof of a skin: not a supporter's
	std::array<uint8_t, 16> other_nonce{};
	other_nonce[0] = 1;
	CHECK(!CheckSupporterProof(back.supporter_proof, back.supporter_sig, other_nonce, InstallationKeyToText(server_pub), now));
	OwnershipProof skin;
	skin.installation = InstallationKeyToText(ann_pub);
	skin.kind = "skin";
	skin.id = "walnut";
	skin.issued = now - 10;
	skin.expires = now + 3600;
	CHECK(!CheckSupporterProof(IssueOwnershipProof(server_seed, skin), back.supporter_sig, back.guest_nonce, InstallationKeyToText(server_pub), now));
	// A supporter's proof with another id is not one
	OwnershipProof odd = skin;
	odd.kind = "supporter";
	odd.id = "0123456789abcdef";
	CHECK(CheckOwnershipProof(IssueOwnershipProof(server_seed, odd), InstallationKeyToText(server_pub), now) == OwnershipCheck::Malformed);
	// Without the proof the Hello is as before
	hello.supporter_proof.clear();
	std::vector<uint8_t> plain_buf;
	ByteWriter pw(plain_buf);
	WriteHello(pw, hello);
	HelloPayload plain_back;
	ByteReader pr(plain_buf.data(), plain_buf.size());
	CHECK(ReadHello(pr, plain_back) && plain_back.supporter_proof.empty() && plain_buf.size() < buf.size());
	// Older apps' keys are still read, for the heart only
	hello.supporter_key = good;
	std::vector<uint8_t> key_buf;
	ByteWriter kw(key_buf);
	WriteHello(kw, hello);
	HelloPayload key_back;
	ByteReader kr(key_buf.data(), key_buf.size());
	CHECK(ReadHello(kr, key_back) && key_back.supporter_key == good);
}

TEST(net_nameplates_everybody_sees_only_what_the_host_checked)
{
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	std::array<uint8_t, 32> server_seed, other_seed;
	InstallationPublicKey server_pub, other_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub) && GenerateInstallationKey(other_seed, other_pub));
	InstallationPrivateKey ann_priv, ben_priv, cleo_priv, dan_priv, eve_priv;
	InstallationPublicKey ann_pub, ben_pub, cleo_pub, dan_pub, eve_pub;
	CHECK(GenerateInstallationKey(ann_priv, ann_pub) && GenerateInstallationKey(ben_priv, ben_pub)
		&& GenerateInstallationKey(cleo_priv, cleo_pub) && GenerateInstallationKey(dan_priv, dan_pub)
		&& GenerateInstallationKey(eve_priv, eve_pub));
	auto proof_for = [&](const InstallationPublicKey &inst, const std::string &kind, const std::string &id, const std::array<uint8_t, 32> &seed) {
		OwnershipProof p;
		p.installation = InstallationKeyToText(inst);
		p.kind = kind;
		p.id = id;
		p.issued = now - 10;
		p.expires = now + 3600;
		return IssueOwnershipProof(seed, p);
	};
	auto wearing = [](const std::string &item, const std::string &proof, const InstallationPrivateKey &key, const std::string &supporter = std::string()) {
		return [item, proof, key, supporter](ClientConfig &c) {
			Wear w;
			w.item = item;
			w.proof = proof;
			c.wears = { w };
			c.supporter_proof = supporter;
			c.installation_key = key;
			c.has_installation_key = true;
		};
	};
	TestHost h(6, {}, [&](HostConfig &c) {
		c.proof_public_key = InstallationKeyToText(server_pub);
		c.own_wears = { "plate:royal", "plate:aurora", "hat:top" };
	});
	// Ann bought Aurora; Ben shows Aurora with a proof of Sakura; Cleo's proof is signed by somebody
	// else; Dan supports the project (no proof needed); Eve wears Ann's proof in another installation
	TestGuest a(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, wearing("plate:aurora", proof_for(ann_pub, "plate", "aurora", server_seed), ann_priv));
	TestGuest b(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, wearing("plate:aurora", proof_for(ben_pub, "plate", "sakura", server_seed), ben_priv));
	TestGuest c(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500, wearing("plate:imp", proof_for(cleo_pub, "plate", "imp", other_seed), cleo_priv));
	TestGuest d(h.MakeInvite(), "Dan", kWantAll, 3000, {}, 0, 1500,
		wearing("plate:neon", "", dan_priv, proof_for(dan_pub, "supporter", kSupporterProofId, server_seed)));
	TestGuest e(h.MakeInvite(), "Eve", kWantAll, 3000, {}, 0, 1500, wearing("plate:aurora", proof_for(ann_pub, "plate", "aurora", server_seed), eve_priv));
	// Kindred is never sold: a supporter shows it only with its proof (Bring your friends)
	InstallationPrivateKey fay_priv;
	InstallationPublicKey fay_pub;
	CHECK(GenerateInstallationKey(fay_priv, fay_pub));
	TestGuest f(h.MakeInvite(), "Fay", kWantAll, 3000, {}, 0, 1500,
		wearing("plate:kindred", "", fay_priv, proof_for(fay_pub, "supporter", kSupporterProofId, server_seed)));
	CHECK(a.Connect() && b.Connect() && c.Connect() && d.Connect() && e.Connect() && f.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 6; }, 3000));
	CHECK(a.SeesPlayers(7) && b.SeesPlayers(7) && e.SeesPlayers(7));
	auto plate = [&](TestGuest &g, const std::string &name) {
		for(const Participant &p : g.LastState().participants)
		{
			if(p.name == name)
				return WornOf(p.wears, "plate");
		}
		return std::string("?");
	};
	CHECK(WaitFor([&] { return plate(e, "Ann") == "aurora" && plate(e, "Dan") == "neon"; }, 2000));
	CHECK(plate(a, "Ben").empty() && plate(a, "Cleo").empty() && plate(a, "Eve").empty() && plate(a, "Fay").empty());
	CHECK(WearNeedsProof("plate:kindred") && !WearNeedsProof("plate:aurora"));
	// The host's own: one of each kind, and nothing it does not know
	CHECK(plate(a, "Host") == "royal");
	for(const Participant &p : a.LastState().participants)
	{
		if(p.name == "Host")
			CHECK(p.wears.size() == 1);
	}
	h.host->SetOwnWears({ "plate:galaxy" });
	CHECK(WaitFor([&] { return plate(b, "Host") == "galaxy"; }, 2000));
	h.host->SetOwnWears({});
	CHECK(WaitFor([&] { return plate(b, "Host").empty(); }, 2000));
	int shown = 0;
	for(const GuestInfo &g : h.host->Guests())
		shown += WornOf(g.wears, "plate").empty() ? 0 : 1;
	CHECK(shown == 2);

	// The Hello: what one wears after the supporter's proof (written empty before it), a signature only with a proof
	HelloPayload hello;
	hello.name = "Ann";
	Wear wear;
	wear.item = "plate:aurora";
	wear.proof = proof_for(ann_pub, "plate", "aurora", server_seed);
	CHECK(SignWithInstallation(ann_priv, WearChallenge(hello.guest_nonce, wear.item), wear.sig));
	Wear unknown;
	unknown.item = "hat:top";
	hello.wears = { wear, unknown };
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteHello(w, hello);
	HelloPayload back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadHello(r, back) && back.supporter_proof.empty() && back.wears.size() == 1 && back.wears[0].item == "plate:aurora"
		&& back.wears[0].proof == wear.proof && back.wears[0].sig == wear.sig);
	CHECK(CheckWearProof(back.wears[0].proof, back.wears[0].sig, back.guest_nonce, "plate:aurora", InstallationKeyToText(server_pub), now));
	// Another item, another Hello, a supporter's proof: no
	CHECK(!CheckWearProof(back.wears[0].proof, back.wears[0].sig, back.guest_nonce, "plate:neon", InstallationKeyToText(server_pub), now));
	std::array<uint8_t, 16> other_nonce{};
	other_nonce[0] = 1;
	CHECK(!CheckWearProof(back.wears[0].proof, back.wears[0].sig, other_nonce, "plate:aurora", InstallationKeyToText(server_pub), now));
	CHECK(!CheckWearProof(proof_for(ann_pub, "supporter", kSupporterProofId, server_seed), back.wears[0].sig, back.guest_nonce, "supporter:project",
		InstallationKeyToText(server_pub), now));
	// A host before 1.3.0 reads the Hello up to the supporter's proof and no further: the same bytes
	// without what follows read the same
	HelloPayload bare = hello;
	bare.wears.clear();
	std::vector<uint8_t> bare_buf;
	ByteWriter bw(bare_buf);
	WriteHello(bw, bare);
	HelloPayload bare_back;
	ByteReader br(bare_buf.data(), bare_buf.size());
	CHECK(ReadHello(br, bare_back) && bare_back.wears.empty() && bare_buf.size() < buf.size());
	// Without wears the Hello is as before (nothing after the abilities for a plain guest)
	HelloPayload plain;
	plain.name = "Ann";
	std::vector<uint8_t> plain_buf;
	ByteWriter plw(plain_buf);
	WriteHello(plw, plain);
	CHECK(plain_buf == bare_buf);

	// The session state: the desktop byte written (0) when someone wears something, items per slot
	SessionState s;
	s.has_control = true;
	Participant host;
	host.slot = 0;
	host.name = "Host";
	host.wears = { "plate:royal" };
	Participant guest;
	guest.slot = 1;
	guest.name = "Ann";
	guest.wears = { "hat:top", "plate:aurora" };
	Participant plain_guest;
	plain_guest.slot = 2;
	plain_guest.name = "Ben";
	s.participants = { host, guest, plain_guest };
	std::vector<uint8_t> sbuf;
	ByteWriter sw(sbuf);
	WriteSessionState(sw, s);
	SessionState sback;
	ByteReader sr(sbuf.data(), sbuf.size());
	CHECK(ReadSessionState(sr, sback) && sback.participants.size() == 3 && !sback.desktop && sr.remaining() == 0);
	CHECK(WornOf(sback.participants[0].wears, "plate") == "royal" && sback.participants[1].wears == std::vector<std::string>{ "plate:aurora" }
		&& sback.participants[2].wears.empty());
	// Nobody wearing anything: not a byte more than before
	SessionState none = s;
	for(Participant &p : none.participants)
		p.wears.clear();
	std::vector<uint8_t> nbuf;
	ByteWriter nw(nbuf);
	WriteSessionState(nw, none);
	SessionState nback;
	ByteReader nr(nbuf.data(), nbuf.size());
	CHECK(ReadSessionState(nr, nback) && nr.remaining() == 0 && nbuf.size() < sbuf.size());
	// A broken list costs only the items
	std::vector<uint8_t> broken = sbuf;
	broken.back() ^= 0xff;
	broken.push_back(9);
	SessionState bback;
	ByteReader brr(broken.data(), broken.size());
	CHECK(ReadSessionState(brr, bback) && bback.participants.size() == 3);
	// A plate by its form: the apps' own and a look's own of the looks server's list alike
	CHECK(ValidWearItem("plate:sunburst") && ValidWearItem("plate:coffee-house") && !ValidWearItem("plate:") && !ValidWearItem("plate:-x")
		&& !ValidWearItem("plate:Aurora") && !ValidWearItem("Plate:aurora") && !ValidWearItem("plate:" + std::string(33, 'a')));
}

TEST(net_entrances_everybody_sees_only_what_the_host_checked)
{
	// docs/entrances.md: an entrance is worn as "entrance:<id>", the nameplate's way; Pop in never
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	std::array<uint8_t, 32> server_seed, other_seed;
	InstallationPublicKey server_pub, other_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub) && GenerateInstallationKey(other_seed, other_pub));
	auto proof_for = [&](const InstallationPublicKey &inst, const std::string &kind, const std::string &id, const std::array<uint8_t, 32> &seed) {
		OwnershipProof p;
		p.installation = InstallationKeyToText(inst);
		p.kind = kind;
		p.id = id;
		p.issued = now - 10;
		p.expires = now + 3600;
		return IssueOwnershipProof(seed, p);
	};
	struct Who
	{
		InstallationPrivateKey priv;
		InstallationPublicKey pub;
	};
	Who ann, ben, cleo, dan, fay, gus;
	for(Who *w : { &ann, &ben, &cleo, &dan, &fay, &gus })
		CHECK(GenerateInstallationKey(w->priv, w->pub));
	// What each wears: items with their proofs ("" for none), and a supporter's proof or none
	auto wearing = [](std::vector<std::pair<std::string, std::string>> items, const InstallationPrivateKey &key,
		const std::string &supporter = std::string()) {
		return [items, key, supporter](ClientConfig &c) {
			for(const auto &item : items)
			{
				Wear w;
				w.item = item.first;
				w.proof = item.second;
				c.wears.push_back(w);
			}
			c.supporter_proof = supporter;
			c.installation_key = key;
			c.has_installation_key = true;
		};
	};
	TestHost h(6, {}, [&](HostConfig &c) {
		c.proof_public_key = InstallationKeyToText(server_pub);
		// One of each kind, and never Pop in, which everybody has
		c.own_wears = { "entrance:hello", "entrance:warp", "plate:royal", "entrance:royal" };
	});
	// Ann bought Royal and the Aurora nameplate; Ben arrives in Thunder with a proof of Royal; Cleo's
	// proof is signed by somebody else; Dan supports the project (no proof needed); Fay supports it
	// but never earned Kindred; Gus brought his friends (Kindred's proof)
	TestGuest a(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500,
		wearing({ { "plate:aurora", proof_for(ann.pub, "plate", "aurora", server_seed) },
			{ "entrance:royal", proof_for(ann.pub, "entrance", "royal", server_seed) } }, ann.priv));
	TestGuest b(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500,
		wearing({ { "entrance:thunder", proof_for(ben.pub, "entrance", "royal", server_seed) } }, ben.priv));
	TestGuest c(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500,
		wearing({ { "entrance:ninja", proof_for(cleo.pub, "entrance", "ninja", other_seed) } }, cleo.priv));
	TestGuest d(h.MakeInvite(), "Dan", kWantAll, 3000, {}, 0, 1500,
		wearing({ { "entrance:coffee-house", "" } }, dan.priv, proof_for(dan.pub, "supporter", kSupporterProofId, server_seed)));
	TestGuest f(h.MakeInvite(), "Fay", kWantAll, 3000, {}, 0, 1500,
		wearing({ { "entrance:kindred", "" } }, fay.priv, proof_for(fay.pub, "supporter", kSupporterProofId, server_seed)));
	TestGuest g(h.MakeInvite(), "Gus", kWantAll, 3000, {}, 0, 1500,
		wearing({ { "entrance:kindred", proof_for(gus.pub, "entrance", "kindred", server_seed) } }, gus.priv));
	CHECK(a.Connect() && b.Connect() && c.Connect() && d.Connect() && f.Connect() && g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 6; }, 3000));
	CHECK(a.SeesPlayers(7) && b.SeesPlayers(7) && g.SeesPlayers(7));
	auto worn = [&](TestGuest &guest, const std::string &name, const std::string &kind) {
		for(const Participant &p : guest.LastState().participants)
		{
			if(p.name == name)
				return WornOf(p.wears, kind);
		}
		return std::string("?");
	};
	CHECK(WaitFor([&] { return worn(g, "Ann", "entrance") == "royal" && worn(g, "Dan", "entrance") == "coffee-house"
		&& worn(g, "Gus", "entrance") == "kindred"; }, 2000));
	// Both worn at once, each by its own proof
	CHECK(worn(b, "Ann", "plate") == "aurora" && worn(b, "Ann", "entrance") == "royal");
	CHECK(worn(a, "Ben", "entrance").empty() && worn(a, "Cleo", "entrance").empty() && worn(a, "Fay", "entrance").empty());
	CHECK(WearNeedsProof("entrance:kindred") && !WearNeedsProof("entrance:royal") && !WearNeedsProof("entrance:coffee-house")
		&& !WearNeedsProof("hat:top"));
	// The host's own: one of each kind, Pop in never
	CHECK(worn(a, "Host", "entrance") == "warp" && worn(a, "Host", "plate") == "royal");
	for(const Participant &p : a.LastState().participants)
	{
		if(p.name == "Host")
			CHECK(p.wears.size() == 2);
	}
	h.host->SetOwnWears({ "plate:galaxy", "entrance:pixel" });
	CHECK(WaitFor([&] { return worn(b, "Host", "entrance") == "pixel" && worn(b, "Host", "plate") == "galaxy"; }, 2000));
	h.host->SetOwnWears({ "plate:galaxy" });
	CHECK(WaitFor([&] { return worn(b, "Host", "entrance").empty() && worn(b, "Host", "plate") == "galaxy"; }, 2000));
	int arriving = 0;
	for(const GuestInfo &guest : h.host->Guests())
		arriving += WornOf(guest.wears, "entrance").empty() ? 0 : 1;
	CHECK(arriving == 3);

	// A proof is for its own kind: a nameplate's never shows the entrance of the same name
	HelloPayload hello;
	hello.name = "Ann";
	Wear wear;
	wear.item = "entrance:royal";
	wear.proof = proof_for(ann.pub, "plate", "royal", server_seed);
	CHECK(SignWithInstallation(ann.priv, WearChallenge(hello.guest_nonce, wear.item), wear.sig));
	CHECK(!CheckWearProof(wear.proof, wear.sig, hello.guest_nonce, "entrance:royal", InstallationKeyToText(server_pub), now));
	wear.proof = proof_for(ann.pub, "entrance", "royal", server_seed);
	CHECK(CheckWearProof(wear.proof, wear.sig, hello.guest_nonce, "entrance:royal", InstallationKeyToText(server_pub), now));
	CHECK(!CheckWearProof(wear.proof, wear.sig, hello.guest_nonce, "plate:royal", InstallationKeyToText(server_pub), now));
	OwnershipProof read;
	CHECK(CheckOwnershipProof(wear.proof, InstallationKeyToText(server_pub), now, &read) == OwnershipCheck::Valid && read.kind == "entrance"
		&& read.id == "royal");

	// A version that does not know a kind reads past it, proof and signature too, and keeps the rest:
	// so a host of the first 1.3.0 builds (nameplates only) leaves an entrance out and shows the plate
	Wear unknown;
	unknown.item = "hat:top";
	unknown.proof = wear.proof;
	unknown.sig = wear.sig;
	Wear plate;
	plate.item = "plate:aurora";
	plate.proof = proof_for(ann.pub, "plate", "aurora", server_seed);
	CHECK(SignWithInstallation(ann.priv, WearChallenge(hello.guest_nonce, plate.item), plate.sig));
	HelloPayload mixed = hello;
	mixed.wears = { plate, wear };
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteHello(w, mixed);
	// The same bytes with the entrance's item renamed to one this version does not know
	const std::string entrance_item = "entrance:royal";
	const std::string unknown_item = "entrance+royal";
	auto at = std::search(buf.begin(), buf.end(), entrance_item.begin(), entrance_item.end());
	CHECK(at != buf.end());
	std::copy(unknown_item.begin(), unknown_item.end(), at);
	HelloPayload back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadHello(r, back) && back.wears.size() == 1 && back.wears[0].item == "plate:aurora" && back.wears[0].sig == plate.sig);

	// A whole set bought (its skin, nameplate and entrance, each with its proof) fits the Hello's one
	// packet with the longest name; what does not fit goes, the entrance first (ClientConfig::wears).
	// With the longest look id in use (16 letters, Midnight Circuit): a new look's id stays this short,
	// or a whole set's entrance would not fit and its wearer would arrive in Pop in.
	const std::string longest = "midnight-circuit";
	CHECK(longest.size() == 16);
	HelloPayload set;
	set.name = std::string(kMaxNameLength, 'n');
	set.avatar.size = 1000;
	set.look.kind = LookKind::Skin;
	set.look.skin.size = 4000;
	set.ownership_proof = proof_for(ann.pub, "skin", longest, server_seed);
	Wear set_plate;
	set_plate.item = "plate:" + longest;
	set_plate.proof = proof_for(ann.pub, "plate", longest, server_seed);
	Wear set_entrance;
	set_entrance.item = "entrance:" + longest;
	set_entrance.proof = proof_for(ann.pub, "entrance", longest, server_seed);
	set.wears = { set_plate, set_entrance };
	std::vector<uint8_t> set_buf;
	ByteWriter sw(set_buf);
	WriteHello(sw, set);
	CHECK(set_buf.size() <= kMaxPayload);
	// and two letters more do not fit (17 just does, without a byte to spare): the looks server leaves out
	// every id longer than 16 (PSRPT_LOOKS_WORN_ID_MAX), one letter under the edge
	{
		const std::string over = longest + "xx";
		HelloPayload probe = set;
		probe.ownership_proof = proof_for(ann.pub, "skin", over, server_seed);
		probe.wears[0].item = "plate:" + over;
		probe.wears[0].proof = proof_for(ann.pub, "plate", over, server_seed);
		probe.wears[1].item = "entrance:" + over;
		probe.wears[1].proof = proof_for(ann.pub, "entrance", over, server_seed);
		std::vector<uint8_t> probe_buf;
		ByteWriter pw(probe_buf);
		WriteHello(pw, probe);
		CHECK(probe_buf.size() > kMaxPayload);
	}

	// An entrance by its form: the apps' own and a look's own of the looks server's list alike; Pop in is
	// never worn
	CHECK(ValidWearItem("entrance:spotlight") && ValidWearItem("entrance:kindred") && ValidWearItem("entrance:coffee-house")
		&& !ValidWearItem("entrance:hello") && !ValidWearItem("entrance:") && !ValidWearItem("entrance:-x")
		&& !ValidWearItem("entrance:Royal") && !ValidWearItem("Entrance:royal") && !ValidWearItem("entrance:" + std::string(33, 'a')));
	CHECK(kEntranceCount == 7 && IsEntranceId("pixel") && !IsEntranceId("hello") && !IsEntranceId("coffee-house")
		&& EntranceSold("royal") && !EntranceSold("kindred"));
}

TEST(look_colours_per_controller_and_as_before_without_them)
{
	// From 0.9.8: the PS4's and the Xbox's own colour travel with the PS5 one (LookKind::Colours);
	// without either, the look goes as Colour, which every version reads
	PlayerLook l;
	l.kind = LookKind::Colours;
	l.colour = "PS5 (cosmic red)";
	l.colour_ds4 = "PS4 (red)";
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteLook(w, l);
	const std::string name = "PS5 (cosmic red)", ds4 = "PS4 (red)";
	CHECK(buf.size() == 2 + 3 + name.size() + ds4.size());
	CHECK(buf[0] == 3 && buf[1] == 3 + name.size() + ds4.size());
	CHECK(buf[2] == name.size() && std::string(buf.begin() + 3, buf.begin() + 3 + static_cast<long>(name.size())) == name);
	CHECK(buf.back() == 0); // no Xbox colour of its own
	ByteReader r(buf.data(), buf.size());
	PlayerLook back;
	CHECK(ReadLook(r, back) && back == l && r.remaining() == 0);

	// Both followed: as before
	PlayerLook plain = l;
	plain.colour_ds4.clear();
	buf.clear();
	ByteWriter w2(buf);
	WriteLook(w2, plain);
	CHECK(buf[0] == 1 && buf[1] == name.size());
	ByteReader r2(buf.data(), buf.size());
	CHECK(ReadLook(r2, back) && back.kind == LookKind::Colour && back.colour == name && back.colour_ds4.empty());

	// Broken names inside are dropped, a missing PS5 colour drops the look, the bytes after it stay readable
	const uint8_t broken[] = { 3, 5, 0, 2, 'P', 'S', 0, 7 };
	ByteReader r3(broken, sizeof(broken));
	CHECK(ReadLook(r3, back) && back.kind == LookKind::None && r3.U8() == 7 && r3.ok());
}

TEST(looks_travel_after_who_plays_and_older_readers_stop_before)
{
	SessionState s;
	s.state_seq = 9;
	s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nico" });
	s.participants.push_back({ 1, kParticipantCanControl, "Ann" });
	s.participants.push_back({ 2, kParticipantCanControl, "Ben" });
	s.has_control = true;
	std::vector<uint8_t> plain;
	ByteWriter wp(plain);
	WriteSessionState(wp, s);
	// Nobody with a look: the bytes are what they were
	SessionState t;
	ByteReader rp(plain.data(), plain.size());
	CHECK(ReadSessionState(rp, t) && !t.has_looks);

	s.participants[0].look.kind = LookKind::Skin;
	s.participants[0].look.skin.hash = { 1, 2, 3, 4, 5, 6, 7, 8 };
	s.participants[0].look.skin.size = 31000;
	s.participants[2].look.kind = LookKind::Colour;
	s.participants[2].look.colour = "PS5 (cosmic red)";
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	CHECK(buf.size() > plain.size() && std::equal(plain.begin(), plain.end(), buf.begin()));
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, t) && t.has_looks);
	CHECK(t.participants[0].look == s.participants[0].look);
	CHECK(t.participants[1].look.kind == LookKind::None);
	CHECK(t.participants[2].look.kind == LookKind::Colour && t.participants[2].look.colour == "PS5 (cosmic red)");
	// A version that knows who plays but not looks stops before them: it reads exactly the old state
	// (the prefix above); a cut or broken block of looks costs only the looks, never the state
	for(size_t cut = plain.size() + 1; cut < buf.size(); cut++)
	{
		ByteReader rc(buf.data(), cut);
		SessionState u;
		CHECK(ReadSessionState(rc, u) && !u.has_looks && u.participants.size() == 3 && u.participants[0].look.kind == LookKind::None);
	}
	// A kind of look that comes later is skipped by its length; the next one is still read
	std::vector<uint8_t> later = plain;
	ByteWriter wl(later);
	wl.U8(2);
	wl.U8(1);
	wl.U8(7);
	wl.U8(3);
	wl.U8('a');
	wl.U8('b');
	wl.U8('c');
	wl.U8(2);
	WriteLook(wl, s.participants[2].look);
	ByteReader rl(later.data(), later.size());
	CHECK(ReadSessionState(rl, t) && t.has_looks && t.participants[1].look.kind == LookKind::None
		&& t.participants[2].look.colour == "PS5 (cosmic red)");
	// A colour's name is printable and short
	CHECK(CleanLookColour("PS5 (black)") == "PS5 (black)");
	CHECK(CleanLookColour("").empty() && CleanLookColour(std::string(33, 'a')).empty() && CleanLookColour("a\nb").empty());

	// In the Hello the look comes after the supporter key, written then also when empty: hosts of
	// 0.8.0 read the key (empty) and stop
	HelloPayload hello;
	hello.name = "Ann";
	hello.player_id = 3;
	hello.look = s.participants[2].look;
	std::vector<uint8_t> hb;
	ByteWriter hw(hb);
	WriteHello(hw, hello);
	HelloPayload back;
	ByteReader hr(hb.data(), hb.size());
	CHECK(ReadHello(hr, back) && back.supporter_key.empty() && back.look == hello.look);
	HelloPayload without = hello;
	without.look = PlayerLook();
	std::vector<uint8_t> hp;
	ByteWriter hpw(hp);
	WriteHello(hpw, without);
	CHECK(hb.size() > hp.size() + 1 && std::equal(hp.begin(), hp.end(), hb.begin()) && hb[hp.size()] == 0);
	HelloPayload old_back;
	ByteReader hro(hb.data(), hp.size() + 1);
	CHECK(ReadHello(hro, old_back) && old_back.look.kind == LookKind::None && old_back.player_id == 3);
}

/** A skin file as the project signs one; its body need not unpack for coplay, which only checks the signature. */
static std::vector<uint8_t> TestSkinFile(const SkinPrivateKey &priv, uint8_t fill, size_t size = 3000)
{
	std::vector<uint8_t> body(size, fill);
	body[0] = 0;
	body[1] = 0;
	body[2] = 0x20;
	body[3] = 0;
	return SignSkinFile(priv, body);
}

TEST(skin_files_are_the_projects_or_nothing)
{
	SkinPrivateKey priv, other_priv;
	SkinPublicKey pub, other_pub;
	CHECK(GenerateSupporterKeyPair(priv, pub) && GenerateSupporterKeyPair(other_priv, other_pub));
	const std::vector<uint8_t> file = TestSkinFile(priv, 0x5a);
	CHECK(file.size() == kSkinHeaderSize + 3000 && std::memcmp(file.data(), "PSKN", 4) == 0 && file[4] == kSkinFormat);
	CHECK(CheckSkinFile(file.data(), file.size(), pub) == SkinCheck::Valid);
	CHECK(CheckSkinFile(file, SupporterPublicKeyToText(pub)) == SkinCheck::Valid);
	CHECK(CheckSkinFile(file.data(), file.size(), other_pub) == SkinCheck::BadSignature);
	CHECK(CheckSkinFile(file, "") == SkinCheck::NoPublicKey);
	CHECK(SkinFileBody(file).size() == 3000);
	// Any byte changed, in the header or the body
	for(size_t at : { size_t(4), size_t(5), size_t(70), file.size() - 1 })
	{
		std::vector<uint8_t> bad = file;
		bad[at] ^= 1;
		CHECK(CheckSkinFile(bad.data(), bad.size(), pub) != SkinCheck::Valid);
	}
	// Cut short, too large, or unpacking to more than a skin may
	CHECK(CheckSkinFile(file.data(), kSkinHeaderSize + 5, pub) == SkinCheck::Malformed);
	CHECK(TestSkinFile(priv, 1, kMaxSkinSize).empty());
	CHECK(!TestSkinFile(priv, 1, kMaxSkinSize - kSkinHeaderSize).empty());
	std::vector<uint8_t> huge(100, 1);
	huge[0] = 0x7f;
	CHECK(SignSkinFile(priv, huge).empty());
}

TEST(entrance_files_are_the_projects_and_never_a_pack_or_a_skin)
{
	SkinPrivateKey priv, other_priv;
	SkinPublicKey pub, other_pub;
	CHECK(GenerateSupporterKeyPair(priv, pub) && GenerateSupporterKeyPair(other_priv, other_pub));
	std::vector<uint8_t> body(150000, 0x3c);
	body[0] = 0;
	body[1] = 0x06;
	body[2] = 0;
	body[3] = 0;
	const std::vector<uint8_t> file = SignEntranceFile(priv, body);
	CHECK(file.size() == kEmotePackHeaderSize + body.size() && std::memcmp(file.data(), "PSEN", 4) == 0 && file[4] == kEntranceFormat);
	CHECK(CheckEntranceFile(file.data(), file.size(), pub) == EmotePackCheck::Valid);
	CHECK(CheckEntranceFile(file, SupporterPublicKeyToText(pub)) == EmotePackCheck::Valid);
	CHECK(CheckEntranceFile(file.data(), file.size(), other_pub) == EmotePackCheck::BadSignature);
	CHECK(CheckEntranceFile(file, "") == EmotePackCheck::NoPublicKey);
	CHECK(EntranceFileBody(file) == body);
	for(size_t at : { size_t(4), size_t(5), size_t(70), file.size() - 1 })
	{
		std::vector<uint8_t> bad = file;
		bad[at] ^= 1;
		CHECK(CheckEntranceFile(bad.data(), bad.size(), pub) != EmotePackCheck::Valid);
	}
	// Signed with the same content key: an entrance is never a pack, a pack never an entrance, and a
	// file renamed to the other kind fails its signature
	const std::vector<uint8_t> pack = SignEmotePackFile(priv, body);
	CHECK(CheckEntranceFile(pack.data(), pack.size(), pub) == EmotePackCheck::Malformed);
	CHECK(CheckEmotePackFile(file.data(), file.size(), pub) == EmotePackCheck::Malformed);
	CHECK(EmotePackFileBody(file).empty() && EntranceFileBody(pack).empty());
	std::vector<uint8_t> renamed = pack;
	std::memcpy(renamed.data(), "PSEN", 4);
	CHECK(CheckEntranceFile(renamed.data(), renamed.size(), pub) == EmotePackCheck::BadSignature);
	CHECK(CheckSkinFile(file.data(), file.size(), pub) == SkinCheck::Malformed);
	// Too large for an entrance (a pack may be larger)
	std::vector<uint8_t> big(kMaxEntranceFileSize, 1);
	big[0] = 0;
	big[1] = 0x10;
	big[2] = 0;
	big[3] = 0;
	CHECK(SignEntranceFile(priv, big).empty());
	CHECK(std::string(EntranceCheckText(EmotePackCheck::Malformed)) == "this is not an entrance");
}

TEST(emote_pack_files_are_the_projects_and_never_a_skin)
{
	SkinPrivateKey priv, other_priv;
	SkinPublicKey pub, other_pub;
	CHECK(GenerateSupporterKeyPair(priv, pub) && GenerateSupporterKeyPair(other_priv, other_pub));
	std::vector<uint8_t> body(200000, 0x5a);
	body[0] = 0;
	body[1] = 0x08;
	body[2] = 0;
	body[3] = 0;
	const std::vector<uint8_t> file = SignEmotePackFile(priv, body);
	CHECK(file.size() == kEmotePackHeaderSize + body.size() && std::memcmp(file.data(), "PSEM", 4) == 0 && file[4] == kEmotePackFormat);
	CHECK(CheckEmotePackFile(file.data(), file.size(), pub) == EmotePackCheck::Valid);
	CHECK(CheckEmotePackFile(file, SupporterPublicKeyToText(pub)) == EmotePackCheck::Valid);
	CHECK(CheckEmotePackFile(file.data(), file.size(), other_pub) == EmotePackCheck::BadSignature);
	CHECK(CheckEmotePackFile(file, "") == EmotePackCheck::NoPublicKey);
	CHECK(EmotePackFileBody(file) == body);
	// Any byte changed, in the header or the body
	for(size_t at : { size_t(4), size_t(5), size_t(70), file.size() - 1 })
	{
		std::vector<uint8_t> bad = file;
		bad[at] ^= 1;
		CHECK(CheckEmotePackFile(bad.data(), bad.size(), pub) != EmotePackCheck::Valid);
	}
	// Signed with the same content key, a skin is never a pack, nor a pack a skin
	std::vector<uint8_t> small(3000, 0x11);
	small[0] = 0;
	small[1] = 0;
	small[2] = 0x20;
	small[3] = 0;
	const std::vector<uint8_t> skin = SignSkinFile(priv, small);
	CHECK(!skin.empty() && CheckEmotePackFile(skin.data(), skin.size(), pub) == EmotePackCheck::Malformed);
	std::vector<uint8_t> renamed = skin;
	std::memcpy(renamed.data(), "PSEM", 4);
	CHECK(CheckEmotePackFile(renamed.data(), renamed.size(), pub) == EmotePackCheck::BadSignature);
	const std::vector<uint8_t> small_pack = SignEmotePackFile(priv, small);
	CHECK(CheckSkinFile(small_pack.data(), small_pack.size(), pub) == SkinCheck::Malformed);
	// Cut short, too large, or unpacking to more than a pack may
	CHECK(CheckEmotePackFile(file.data(), kEmotePackHeaderSize + 5, pub) == EmotePackCheck::Malformed);
	std::vector<uint8_t> big(kMaxEmotePackSize, 1);
	big[0] = 0;
	big[1] = 0x10;
	big[2] = 0;
	big[3] = 0;
	CHECK(SignEmotePackFile(priv, big).empty());
	big.resize(kMaxEmotePackSize - kEmotePackHeaderSize);
	CHECK(!SignEmotePackFile(priv, big).empty());
	std::vector<uint8_t> huge(100, 1);
	huge[0] = 0x7f;
	CHECK(SignEmotePackFile(priv, huge).empty());
}

TEST(nameplate_pictures_are_the_projects_and_never_a_skin_or_an_emote_pack)
{
	SkinPrivateKey priv, other_priv;
	SkinPublicKey pub, other_pub;
	CHECK(GenerateSupporterKeyPair(priv, pub) && GenerateSupporterKeyPair(other_priv, other_pub));
	std::vector<uint8_t> body(900000, 0x3c);
	body[0] = 0;
	body[1] = 0x10;
	body[2] = 0;
	body[3] = 0;
	const std::vector<uint8_t> file = SignPlateArtFile(priv, body);
	CHECK(file.size() == kPlateArtHeaderSize + body.size() && std::memcmp(file.data(), "PSPL", 4) == 0 && file[4] == kPlateArtFormat);
	CHECK(CheckPlateArtFile(file.data(), file.size(), pub) == PlateArtCheck::Valid);
	CHECK(CheckPlateArtFile(file, SupporterPublicKeyToText(pub)) == PlateArtCheck::Valid);
	CHECK(CheckPlateArtFile(file.data(), file.size(), other_pub) == PlateArtCheck::BadSignature);
	CHECK(CheckPlateArtFile(file, "") == PlateArtCheck::NoPublicKey);
	CHECK(PlateArtFileBody(file) == body);
	for(size_t at : { size_t(4), size_t(5), size_t(70), file.size() - 1 })
	{
		std::vector<uint8_t> bad = file;
		bad[at] ^= 1;
		CHECK(CheckPlateArtFile(bad.data(), bad.size(), pub) != PlateArtCheck::Valid);
	}
	// Signed with the same content key: a skin or an emote pack is never a nameplate picture, nor one of those
	std::vector<uint8_t> small(3000, 0x11);
	small[0] = 0;
	small[1] = 0;
	small[2] = 0x20;
	small[3] = 0;
	const std::vector<uint8_t> skin = SignSkinFile(priv, small);
	const std::vector<uint8_t> pack = SignEmotePackFile(priv, small);
	CHECK(!skin.empty() && CheckPlateArtFile(skin.data(), skin.size(), pub) == PlateArtCheck::Malformed);
	CHECK(!pack.empty() && CheckPlateArtFile(pack.data(), pack.size(), pub) == PlateArtCheck::Malformed);
	std::vector<uint8_t> renamed = pack;
	std::memcpy(renamed.data(), "PSPL", 4);
	CHECK(CheckPlateArtFile(renamed.data(), renamed.size(), pub) == PlateArtCheck::BadSignature);
	const std::vector<uint8_t> plate = SignPlateArtFile(priv, small);
	CHECK(CheckSkinFile(plate.data(), plate.size(), pub) == SkinCheck::Malformed);
	CHECK(CheckEmotePackFile(plate.data(), plate.size(), pub) == EmotePackCheck::Malformed);
	// Cut short, too large, or unpacking to more than a picture may
	CHECK(CheckPlateArtFile(file.data(), kPlateArtHeaderSize + 5, pub) == PlateArtCheck::Malformed);
	std::vector<uint8_t> big(kMaxPlateArtSize, 1);
	big[0] = 0;
	big[1] = 0x20;
	big[2] = 0;
	big[3] = 0;
	CHECK(SignPlateArtFile(priv, big).empty());
	big.resize(kMaxPlateArtSize - kPlateArtHeaderSize);
	CHECK(!SignPlateArtFile(priv, big).empty());
	std::vector<uint8_t> huge(100, 1);
	huge[0] = 0x7f;
	CHECK(SignPlateArtFile(priv, huge).empty());
}

TEST(net_skins_reach_everybody_once_the_host_has_checked_them)
{
	SkinPrivateKey priv, other_priv;
	SkinPublicKey pub, other_pub;
	CHECK(GenerateSupporterKeyPair(priv, pub) && GenerateSupporterKeyPair(other_priv, other_pub));
	const std::vector<uint8_t> ann_skin = TestSkinFile(priv, 0x11, 30000);
	const std::vector<uint8_t> host_skin = TestSkinFile(priv, 0x22);
	const std::vector<uint8_t> forged = TestSkinFile(other_priv, 0x33);
	auto skin_of = [](const std::vector<uint8_t> &file) {
		return [file](ClientConfig &c) {
			c.look.kind = LookKind::Skin;
			c.skin = file;
		};
	};
	TestHost h(4, {}, [&](HostConfig &c) {
		c.skin_public_key = SupporterPublicKeyToText(pub);
		c.own_look.kind = LookKind::Skin;
		c.own_skin = host_skin;
	});
	TestGuest a(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, skin_of(ann_skin));
	TestGuest b(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, skin_of(forged));
	TestGuest c(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500, [](ClientConfig &cfg) {
		cfg.look.kind = LookKind::Colour;
		cfg.look.colour = "PS5 (black)";
	});
	TestGuest d(h.MakeInvite(), "Dan");
	CHECK(a.Connect() && b.Connect() && c.Connect() && d.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 4; }, 3000));
	auto look = [&](TestGuest &g, const std::string &name) {
		for(const Participant &p : g.LastState().participants)
		{
			if(p.name == name)
				return p.look;
		}
		return PlayerLook();
	};
	const BlobRef ann_ref = MakeBlobRef(ann_skin);
	// Ann's skin: fetched from her by the host, checked, then everybody hears of it and can fetch it
	CHECK(WaitFor([&] { return look(d, "Ann").kind == LookKind::Skin; }, 4000));
	CHECK(look(d, "Ann").skin == ann_ref);
	CHECK(WaitFor([&] {
		BlobData got = d.client->Avatar(ann_ref.hash);
		return got && *got == ann_skin;
	}, 4000));
	// The host's own skin, and Cleo's free colour
	CHECK(look(d, "Host").kind == LookKind::Skin && look(d, "Host").skin == MakeBlobRef(host_skin));
	CHECK(WaitFor([&] {
		BlobData got = d.client->Avatar(MakeBlobRef(host_skin).hash);
		return got && *got == host_skin;
	}, 4000));
	CHECK(look(d, "Cleo").kind == LookKind::Colour && look(d, "Cleo").colour == "PS5 (black)");
	// Ben's was signed by somebody else: nobody hears of it, his controller has no look (his file is
	// small: it arrived long before Ann's, so the host has already thrown it away)
	CHECK(look(d, "Ben").kind == LookKind::None);
	CHECK(!h.host->Avatar(MakeBlobRef(forged).hash));
	for(const GuestInfo &g : h.host->Guests())
	{
		if(g.name == "Ann")
			CHECK(g.look.kind == LookKind::Skin);
		if(g.name == "Ben")
			CHECK(g.look.kind == LookKind::None);
	}

	// A host that knows no skins passes on colours only
	TestHost plain;
	TestGuest e(plain.MakeInvite(), "Eve", kWantAll, 3000, {}, 0, 1500, skin_of(ann_skin));
	TestGuest f(plain.MakeInvite(), "Finn", kWantAll, 3000, {}, 0, 1500, [](ClientConfig &cfg) {
		cfg.look.kind = LookKind::Colour;
		cfg.look.colour = "PS5 (black)";
	});
	CHECK(e.Connect() && f.Connect());
	CHECK(WaitFor([&] { return look(e, "Finn").kind == LookKind::Colour; }, 3000));
	CHECK(look(e, "Eve").kind == LookKind::None && look(f, "Eve").kind == LookKind::None);
}

TEST(ownership_proofs_are_the_servers_and_bound_to_an_installation)
{
	// The looks server's proof, made with PHP's sodium from a test seed (7 x 32) for an installation
	// key of 9 x 32: the library reads it, and makes the very same text from the same seed
	const std::string php_pub = "6kpsY-KcUgq-9VB7Ey7F-ZVHdq6-vnuSQh7qaRRG0iw";
	const std::string php_proof = "psrpt-o1.eyJ2IjoxLCJpbnN0IjoiQ1FrSkNRa0pDUWtKQ1FrSkNRa0pDUWtKQ1FrSkNRa0pDUWtKQ1FrSkNRayIsIml0ZW0iOiJza2luOndhbG51dCIsImlhdCI6MTcwMDAwMDAwMCwiZXhwIjoxNzMxNTM2MDAwfQ"
		".voWQRjpJRremlWgPfCz2nqrr-TnPICwEsPxyzyMbkmr8HFmbZBIOxLPe1_yfqwSaUsdq83OeBeVgwfxWG19oBw";
	OwnershipProof back;
	CHECK(CheckOwnershipProof(php_proof, php_pub, 1710000000, &back) == OwnershipCheck::Valid);
	CHECK(back.kind == "skin" && back.id == "walnut" && back.issued == 1700000000 && back.expires == 1731536000);
	CHECK(back.installation == "CQkJCQkJCQkJCQkJCQkJCQkJCQkJCQkJCQkJCQkJCQk");
	std::array<uint8_t, 32> seed;
	seed.fill(7);
	CHECK(IssueOwnershipProof(seed, back) == php_proof);
	// Run out, another key, no key, anything changed
	CHECK(CheckOwnershipProof(php_proof, php_pub, 1731536000) == OwnershipCheck::Expired);
	InstallationPrivateKey other_priv;
	InstallationPublicKey other_pub;
	CHECK(GenerateInstallationKey(other_priv, other_pub));
	CHECK(CheckOwnershipProof(php_proof, InstallationKeyToText(other_pub), 1710000000) == OwnershipCheck::BadSignature);
	CHECK(CheckOwnershipProof(php_proof, "", 1710000000) == OwnershipCheck::NoPublicKey);
	for(size_t at : { size_t(12), size_t(40), php_proof.size() - 3 })
	{
		std::string bad = php_proof;
		bad[at] = bad[at] == 'A' ? 'B' : 'A';
		CHECK(CheckOwnershipProof(bad, php_pub, 1710000000) != OwnershipCheck::Valid);
	}
	CHECK(CheckOwnershipProof("psrpt-s1.abc.def", php_pub, 1710000000) == OwnershipCheck::Malformed);
	// A look's proof
	OwnershipProof look = back;
	look.kind = "look";
	look.id = "neon-arcade";
	OwnershipProof look_back;
	CHECK(CheckOwnershipProof(IssueOwnershipProof(seed, look), php_pub, 1710000000, &look_back) == OwnershipCheck::Valid);
	CHECK(look_back.kind == "look" && look_back.id == "neon-arcade");

	// The installation signs its Hello: only its own key, only that Hello and that skin
	InstallationPrivateKey inst_priv;
	InstallationPublicKey inst_pub;
	CHECK(GenerateInstallationKey(inst_priv, inst_pub));
	InstallationPublicKey again;
	CHECK(InstallationPublicFromPrivate(inst_priv, again) && again == inst_pub);
	std::array<uint8_t, 16> nonce;
	nonce.fill(3);
	std::array<uint8_t, 8> skin_hash;
	skin_hash.fill(5);
	InstallationSignature sig;
	CHECK(SignWithInstallation(inst_priv, OwnershipChallenge(nonce, skin_hash), sig));
	const std::string inst_text = InstallationKeyToText(inst_pub);
	CHECK(CheckInstallationSignature(inst_text, OwnershipChallenge(nonce, skin_hash), sig));
	std::array<uint8_t, 16> other_nonce = nonce;
	other_nonce[0] = 4;
	CHECK(!CheckInstallationSignature(inst_text, OwnershipChallenge(other_nonce, skin_hash), sig));
	std::array<uint8_t, 8> other_skin = skin_hash;
	other_skin[7] = 6;
	CHECK(!CheckInstallationSignature(inst_text, OwnershipChallenge(nonce, other_skin), sig));
	CHECK(!CheckInstallationSignature(InstallationKeyToText(other_pub), OwnershipChallenge(nonce, skin_hash), sig));

	// The proof and its signature in the Hello, after the look; older hosts stop before them
	HelloPayload h;
	h.guest_nonce = nonce;
	h.name = "Ann";
	h.look.kind = LookKind::Skin;
	h.look.skin.hash = skin_hash;
	h.look.skin.size = 3000;
	h.ownership_proof = php_proof;
	h.ownership_sig = sig;
	std::vector<uint8_t> hb;
	ByteWriter hw(hb);
	WriteHello(hw, h);
	ByteReader hr(hb.data(), hb.size());
	HelloPayload hback;
	CHECK(ReadHello(hr, hback) && hback.ownership_proof == php_proof && hback.ownership_sig == sig && hback.look.kind == LookKind::Skin);
}

TEST(net_a_skin_shows_only_with_its_proof_once_proofs_are_needed)
{
	SkinPrivateKey skin_priv;
	SkinPublicKey skin_pub;
	CHECK(GenerateSupporterKeyPair(skin_priv, skin_pub));
	std::array<uint8_t, 32> server_seed;
	InstallationPublicKey server_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub));
	InstallationPrivateKey ann_priv, cleo_priv;
	InstallationPublicKey ann_pub, cleo_pub;
	CHECK(GenerateInstallationKey(ann_priv, ann_pub) && GenerateInstallationKey(cleo_priv, cleo_pub));
	const std::vector<uint8_t> walnut = TestSkinFile(skin_priv, 0x44);
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	OwnershipProof p;
	p.installation = InstallationKeyToText(ann_pub);
	p.kind = "skin";
	p.id = "walnut";
	p.issued = now - 10;
	p.expires = now + 100000;
	const std::string ann_proof = IssueOwnershipProof(server_seed, p);
	auto guest = [&](const std::string &proof, const InstallationPrivateKey *key) {
		return [&walnut, proof, key](ClientConfig &c) {
			c.look.kind = LookKind::Skin;
			c.skin = walnut;
			c.ownership_proof = proof;
			if(key)
			{
				c.installation_key = *key;
				c.has_installation_key = true;
			}
		};
	};
	auto host_with = [&](int64_t required_from) {
		return [&, required_from](HostConfig &c) {
			c.skin_public_key = SupporterPublicKeyToText(skin_pub);
			c.proof_public_key = InstallationKeyToText(server_pub);
			c.proofs_required_from = required_from;
			c.skin_id_of = [&walnut](const std::vector<uint8_t> &file) { return file == walnut ? std::string("walnut") : std::string(); };
		};
	};
	auto look = [](TestGuest &g, const std::string &name) {
		for(const Participant &part : g.LastState().participants)
		{
			if(part.name == name)
				return part.look;
		}
		return PlayerLook();
	};
	{
		// Proofs are needed already: Ann's own proof shows her skin; Ben has none, Cleo has Ann's
		// copied into her installation: theirs do not show
		TestHost h(4, {}, host_with(now - 1));
		TestGuest ann(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, guest(ann_proof, &ann_priv));
		TestGuest ben(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, guest("", nullptr));
		TestGuest cleo(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500, guest(ann_proof, &cleo_priv));
		TestGuest dan(h.MakeInvite(), "Dan");
		CHECK(ann.Connect() && ben.Connect() && cleo.Connect() && dan.Connect());
		CHECK(WaitFor([&] { return look(dan, "Ann").kind == LookKind::Skin; }, 4000));
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		CHECK(look(dan, "Ben").kind == LookKind::None);
		CHECK(look(dan, "Cleo").kind == LookKind::None);
	}
	{
		// Before that day, a skin without a proof (an app before 0.9.8) still shows
		TestHost h(4, {}, host_with(now + 100000));
		TestGuest ben(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, guest("", nullptr));
		TestGuest dan(h.MakeInvite(), "Dan");
		CHECK(ben.Connect() && dan.Connect());
		CHECK(WaitFor([&] { return look(dan, "Ben").kind == LookKind::Skin; }, 4000));
	}
}

TEST(net_an_earned_skin_needs_its_proof_also_from_a_supporter)
{
	// Kindred (Bring your friends' set) is earned, never sold: a supporter has every other skin by
	// being one, that one only by its proof, as anybody else
	SkinPrivateKey skin_priv;
	SkinPublicKey skin_pub;
	CHECK(GenerateSupporterKeyPair(skin_priv, skin_pub));
	std::array<uint8_t, 32> server_seed;
	InstallationPublicKey server_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub));
	InstallationPrivateKey ann_priv, ben_priv, cleo_priv;
	InstallationPublicKey ann_pub, ben_pub, cleo_pub;
	CHECK(GenerateInstallationKey(ann_priv, ann_pub) && GenerateInstallationKey(ben_priv, ben_pub) && GenerateInstallationKey(cleo_priv, cleo_pub));
	const std::vector<uint8_t> walnut = TestSkinFile(skin_priv, 0x44);
	const std::vector<uint8_t> kindred = TestSkinFile(skin_priv, 0x4b);
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	auto proof = [&](const InstallationPublicKey &inst, const std::string &kind, const std::string &id) {
		OwnershipProof p;
		p.installation = InstallationKeyToText(inst);
		p.kind = kind;
		p.id = id;
		p.issued = now - 10;
		p.expires = now + 100000;
		return IssueOwnershipProof(server_seed, p);
	};
	auto guest = [&](const std::vector<uint8_t> &file, const std::string &skin_proof, const InstallationPublicKey &pub, const InstallationPrivateKey &key) {
		const std::string supporter = proof(pub, "supporter", kSupporterProofId);
		return [file, skin_proof, supporter, key](ClientConfig &c) {
			c.look.kind = LookKind::Skin;
			c.skin = file;
			c.ownership_proof = skin_proof;
			c.supporter_proof = supporter;
			c.installation_key = key;
			c.has_installation_key = true;
		};
	};
	TestHost h(4, {}, [&](HostConfig &c) {
		c.skin_public_key = SupporterPublicKeyToText(skin_pub);
		c.proof_public_key = InstallationKeyToText(server_pub);
		c.proofs_required_from = now - 1;
		c.skin_id_of = [&](const std::vector<uint8_t> &file) { return file == walnut ? std::string("walnut") : file == kindred ? std::string("kindred") : std::string(); };
		c.skin_earned = [&](const std::vector<uint8_t> &file) { return file == kindred; };
	});
	// Ann, a supporter, wears Kindred without its proof; Ben, a supporter, Walnut without one; Cleo, a
	// supporter, Kindred with its proof
	TestGuest ann(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, guest(kindred, "", ann_pub, ann_priv));
	TestGuest ben(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, guest(walnut, "", ben_pub, ben_priv));
	TestGuest cleo(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500, guest(kindred, proof(cleo_pub, "skin", "kindred"), cleo_pub, cleo_priv));
	TestGuest dan(h.MakeInvite(), "Dan");
	CHECK(ann.Connect() && ben.Connect() && cleo.Connect() && dan.Connect());
	auto participant = [&](const std::string &name) {
		for(const Participant &part : dan.LastState().participants)
		{
			if(part.name == name)
				return part;
		}
		return Participant();
	};
	CHECK(WaitFor([&] { return participant("Ben").look.kind == LookKind::Skin && participant("Cleo").look.kind == LookKind::Skin; }, 4000));
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(participant("Ann").look.kind == LookKind::None);
	// All three are supporters all the same
	CHECK((participant("Ann").flags & kParticipantSupporter) && (participant("Ben").flags & kParticipantSupporter));
}

TEST(net_host_decides_who_plays_and_who_may_pass_it_on)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "Ann");
	TestGuest b(h.MakeInvite(), "Ben");
	CHECK(a.Connect() && b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t sa = a.client->Welcome().slot, sb = b.client->Welcome().slot;
	h.host->SetMixMode(MixMode::LastActive);
	h.host->SetTurnPolicy(TurnPolicy::HostPicks);
	// Both hear of it (each on their own: on a slow machine one may be a moment later)
	CHECK(WaitFor([&] {
		return a.LastState().has_control && GuestControl(a).policy == TurnPolicy::HostPicks
			&& GuestControl(b).policy == TurnPolicy::HostPicks;
	}, 1000));
	// Nobody was playing: the host does
	CHECK(GuestControl(a).holder == 0 && GuestControl(b).holder == 0 && h.host->HostInControl());

	// Ann presses: nothing of it reaches the console
	h.host->SetLocalInput(Pad(kButtonCircle));
	a.client->SetInput(Pad(kButtonCross));
	CHECK(WaitFor([&] { return h.host->Inputs().players.size() == 3 && h.host->Inputs().players[sa].buttons == kButtonCross; }, 1000));
	CHECK(h.host->MixedInput().buttons == kButtonCircle);

	// The host gives it to Ann: from now on only Ann plays, the host's own presses do not count
	h.host->GiveControl(sa);
	CHECK(h.host->MixedInput().buttons == kButtonCross);
	CHECK(WaitFor([&] { return GuestControl(b).holder == sa && InControl(*h.host, sa); }, 1000));
	CHECK(!h.host->HostInControl());
	CHECK(WaitFor([&] {
		SessionState s = b.LastState();
		return s.participants.size() == 3 && (s.participants[sa].flags & kParticipantInControl) && !(s.participants[0].flags & kParticipantInControl);
	}, 1000));

	// Handing on is not allowed yet: Ann's request changes nothing
	a.client->PassControl(sb);
	std::this_thread::sleep_for(std::chrono::milliseconds(500));
	CHECK(h.host->Control().holder == sa);
	h.host->SetMayPass(true);
	CHECK(WaitFor([&] { return (GuestControl(a).flags & kControlMayPass) != 0; }, 1000));
	// Ben is not in control: he cannot take it
	b.client->PassControl(sb);
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(h.host->Control().holder == sa);
	// Ann hands it to Ben
	b.client->SetInput(Pad(kButtonTriangle));
	a.client->PassControl(sb);
	CHECK(WaitFor([&] { return h.host->Control().holder == sb && GuestControl(a).holder == sb; }, 1000));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonTriangle; }, 1000));
	// Not to somebody who may not play
	h.host->SetGuestCanControl(sa, false);
	b.client->PassControl(sa);
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(h.host->Control().holder == sb);
	h.host->SetGuestCanControl(sa, true);
	// Ben gives it back to the host
	b.client->PassControl(0);
	CHECK(WaitFor([&] { return h.host->Control().holder == 0 && h.host->HostInControl(); }, 1000));
	CHECK(h.host->MixedInput().buttons == kButtonCircle);

	// The player in control may not play any more, or leaves: the host plays
	h.host->GiveControl(sb);
	CHECK(InControl(*h.host, sb) || WaitFor([&] { return InControl(*h.host, sb); }, 1000));
	h.host->SetGuestCanControl(sb, false);
	CHECK(WaitFor([&] { return h.host->Control().holder == 0 && h.host->HostInControl(); }, 1000));
	h.host->SetGuestCanControl(sb, true);
	h.host->GiveControl(sa);
	CHECK(WaitFor([&] { return InControl(*h.host, sa); }, 1000));
	a.client->Stop();
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1 && h.host->Control().holder == 0; }, 3000));
	CHECK(h.host->HostInControl());

	// Back to whoever picks up: everybody hears of it
	h.host->SetTurnPolicy(TurnPolicy::PickUp);
	CHECK(WaitFor([&] { return GuestControl(b).policy == TurnPolicy::PickUp && GuestControl(b).holder == kNoSlot; }, 1000));
}

TEST(net_turns_go_round_on_a_clock)
{
	TestHost h(4, {}, [](HostConfig &c) { c.turn_pick_up_ms = 700; });
	TestGuest a(h.MakeInvite(), "Ann");
	TestGuest b(h.MakeInvite(), "Ben");
	CHECK(a.Connect() && b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t sa = a.client->Welcome().slot, sb = b.client->Welcome().slot;
	h.host->SetSkipAbsent(false);
	h.host->SetTurnLength(600);
	h.host->SetMixMode(MixMode::LastActive);
	h.host->SetTurnPolicy(TurnPolicy::Turns);
	ControlState c = h.host->Control();
	CHECK(c.policy == TurnPolicy::Turns && c.holder == 0 && c.next == sa);
	CHECK(c.order == std::vector<uint8_t>({ 0, sa, sb }));
	CHECK(c.turn_ms == 600 && c.left_ms > 300 && c.left_ms <= 600);
	CHECK(WaitFor([&] { return GuestControl(a).holder == 0 && GuestControl(a).next == sa && GuestControl(a).left_ms > 0; }, 1000));

	// Time is up: Ann's turn, then Ben's, then the host's again
	CHECK(WaitFor([&] { return h.host->Control().holder == sa; }, 1500));
	CHECK(WaitFor([&] { return GuestControl(b).holder == sa && GuestControl(b).next == sb; }, 1000));
	CHECK(WaitFor([&] { return h.host->Control().holder == sb; }, 1500));
	CHECK(WaitFor([&] { return h.host->Control().holder == 0; }, 1500));

	// Without a clock a turn lasts until it is passed on
	h.host->SetTurnLength(0);
	h.host->GiveControl(sa);
	std::this_thread::sleep_for(std::chrono::milliseconds(800));
	c = h.host->Control();
	CHECK(c.holder == sa && c.left_ms == 0 && c.turn_ms == 0);
	// Only the player whose turn it is can end it
	b.client->EndTurn();
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(h.host->Control().holder == sa);
	a.client->EndTurn();
	CHECK(WaitFor([&] { return h.host->Control().holder == sb && GuestControl(a).holder == sb; }, 1000));
	// The host skips one
	h.host->NextTurn();
	CHECK(h.host->Control().holder == 0);

	// The host stops the clock: the turn does not end
	h.host->SetTurnLength(500);
	h.host->PauseTurns(true);
	CHECK(WaitFor([&] { return (GuestControl(a).flags & kControlPaused) != 0; }, 1000));
	// What was left when it stopped: a slow computer (Wine on CI) lets a few ms run before the pause
	const uint32_t paused_left = h.host->Control().left_ms;
	CHECK(paused_left > 300 && paused_left <= 500);
	std::this_thread::sleep_for(std::chrono::milliseconds(800));
	c = h.host->Control();
	CHECK(c.holder == 0 && c.left_ms == paused_left);
	// More time, while it stands and while it runs
	h.host->ExtendTurn(1000);
	CHECK(h.host->Control().left_ms == paused_left + 1000);
	h.host->PauseTurns(false);
	std::this_thread::sleep_for(std::chrono::milliseconds(700));
	CHECK(h.host->Control().holder == 0);
	CHECK(WaitFor([&] { return h.host->Control().holder == sa; }, 1500));

	// Another order
	h.host->SetTurnLength(0);
	h.host->SetTurnOrder({ sb, 0, sa });
	c = h.host->Control();
	CHECK(c.order == std::vector<uint8_t>({ sb, 0, sa }) && c.next == sb);
	CHECK(WaitFor([&] { return GuestControl(b).order == std::vector<uint8_t>({ sb, 0, sa }); }, 1000));
	// The host only watches: its turns are skipped
	h.host->SetHostTakesTurns(false);
	c = h.host->Control();
	CHECK(c.order == std::vector<uint8_t>({ sb, sa }) && c.holder == sa && c.next == sb);
	h.host->NextTurn();
	CHECK(h.host->Control().holder == sb && h.host->Control().next == sa);
	// Who may not play is skipped too
	h.host->SetGuestCanControl(sa, false);
	c = h.host->Control();
	CHECK(c.order == std::vector<uint8_t>({ sb }) && c.next == kNoSlot);
	h.host->NextTurn();
	CHECK(h.host->Control().holder == sb);
	h.host->SetGuestCanControl(sa, true);

	// Who does not pick up is skipped
	h.host->SetSkipAbsent(true);
	h.host->GiveControl(sa);
	CHECK(WaitFor([&] { return h.host->Control().holder == sb; }, 2000));
	// ... but not who plays
	b.client->SetInput(Pad(kButtonCross));
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));
	CHECK(h.host->Control().holder == sb);
	CHECK(h.host->MixedInput().buttons == kButtonCross);

	// The player whose turn it is leaves: the next one's turn
	b.client->Stop();
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1 && h.host->Control().holder == sa; }, 3000));
	CHECK(h.host->Control().order == std::vector<uint8_t>({ sa }));
	// Nobody else: the host plays again while it watches otherwise
	a.client->Stop();
	CHECK(WaitFor([&] { return h.host->Guests().empty() && h.host->Control().holder == 0 && h.host->HostInControl(); }, 3000));
}

TEST(net_guests_ps_and_share_can_be_kept_from_the_console)
{
	TestHost h;
	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	g.client->SetInput(Pad(kButtonCross | kButtonPs | kButtonShare | kButtonOptions));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == (kButtonCross | kButtonPs | kButtonShare | kButtonOptions); }, 1000));
	h.host->SetGuestSystemButtons(false);
	CHECK(h.host->MixedInput().buttons == (kButtonCross | kButtonOptions));
	CHECK(WaitFor([&] { return (GuestControl(g).flags & kControlNoSystemButtons) != 0; }, 1000));
	// The host's own still work
	h.host->SetLocalInput(Pad(kButtonPs));
	CHECK(h.host->MixedInput().buttons == (kButtonCross | kButtonOptions | kButtonPs));
	// Also for who comes later, and on a controller of their own
	TestGuest later(h.MakeInvite(), "Later");
	CHECK(later.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	h.host->SetLocalInput(Pad(0));
	later.client->SetInput(Pad(kButtonShare | kButtonSquare));
	CHECK(WaitFor([&] { return (h.host->MixedInput().buttons & kButtonSquare) != 0; }, 1000));
	CHECK(!(h.host->MixedInput().buttons & (kButtonShare | kButtonPs)));
	h.host->SetGuestSystemButtons(true);
	CHECK(WaitFor([&] { return (h.host->MixedInput().buttons & (kButtonShare | kButtonPs)) == (kButtonShare | kButtonPs); }, 1000));
	CHECK(WaitFor([&] { return (GuestControl(g).flags & kControlNoSystemButtons) == 0; }, 1000));
}

TEST(protocol_key_mouse_roundtrip)
{
	KeyMouseState s;
	s.buttons = kMouseLeft | kMouseBack;
	s.move_x = -123456;
	s.move_y = 789;
	s.wheel_y = -240;
	s.wheel_x = 120;
	s.keys = { 0x04, 0x1a, 0xe1 };
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteKeyMouseState(w, s);
	ByteReader r(buf.data(), buf.size());
	KeyMouseState t;
	CHECK(ReadKeyMouseState(r, t));
	CHECK(t.buttons == s.buttons && t.move_x == s.move_x && t.move_y == s.move_y);
	CHECK(t.wheel_y == s.wheel_y && t.wheel_x == s.wheel_x && t.keys == s.keys);
	// More keys than allowed are refused
	buf.back() = 0;
	buf[buf.size() - 4] = 40;
	ByteReader bad(buf.data(), buf.size());
	CHECK(!ReadKeyMouseState(bad, t));
}

TEST(net_key_mouse_only_from_guests_allowed)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "One", 0);
	CHECK(a.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	uint8_t slot = h.host->Guests()[0].slot;
	h.host->SetKeyMouseOn(true);
	auto count = [&] { std::lock_guard<std::mutex> lock(h.mutex); return h.key_mouse.size(); };

	// Not allowed: nothing reaches the host's computer
	KeyMouseState s;
	s.move_x = 10;
	a.client->SetKeyMouse(s);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(count() == 0);

	// Allowed: everybody's list says so, and movement arrives as the difference of the totals
	h.host->SetGuestKeyMouse(slot, true);
	CHECK(WaitFor([&] {
		for(const Participant &p : a.LastState().participants)
			if(p.slot == slot)
				return (p.flags & kParticipantKeyMouse) != 0;
		return false;
	}, 1000));
	CHECK(h.host->Guests()[0].key_mouse);
	s.move_x = 25;
	s.move_y = -7;
	s.buttons = kMouseLeft;
	s.keys = { 0x1a };
	a.client->SetKeyMouse(s);
	int dx = 0, dy = 0;
	bool held = false;
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		dx = dy = 0;
		for(const KeyMouseUpdate &u : h.key_mouse)
		{
			dx += u.dx;
			dy += u.dy;
			held = u.state.buttons == kMouseLeft && u.state.keys == std::vector<uint8_t>{ 0x1a };
		}
		return held && dx == 15 && dy == -7;
	}, 1000));
	// Sent again (burst and refresh): no further movement
	std::this_thread::sleep_for(std::chrono::milliseconds(120));
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		int total = 0;
		for(const KeyMouseUpdate &u : h.key_mouse)
			total += u.dx;
		CHECK(total == 15);
	}

	// Not allowed any more: let go of everything
	h.host->SetGuestKeyMouse(slot, false);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return !h.key_mouse.empty() && h.key_mouse.back().gone;
	}, 1000));
}

TEST(net_nobody_has_mouse_and_keyboard_by_coming_in)
{
	// The host shares a game that takes them, in a room where newcomers watch first
	TestHost h(4, {}, [](HostConfig &c) { c.join_policy = JoinPolicy::WatchFirst; });
	h.host->SetKeyMouseOn(true);
	TestGuest g(h.MakeInvite(), "One", 0, 3000, {}, 0x1111);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	const uint8_t slot = g.client->Welcome().slot;
	auto reached = [&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		size_t n = 0;
		for(const KeyMouseUpdate &u : h.key_mouse)
			n += u.gone ? 0 : 1;
		return n;
	};
	auto let_go = [&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return !h.key_mouse.empty() && h.key_mouse.back().gone;
	};
	auto told = [&] {
		for(const Participant &p : g.LastState().participants)
			if(p.slot == slot)
				return (p.flags & kParticipantKeyMouse) != 0;
		return false;
	};
	int moved = 0;
	auto press = [&](uint8_t key) {
		KeyMouseState s;
		s.move_x = ++moved;
		s.keys = { key };
		g.client->SetKeyMouse(s);
	};
	press(0x04);
	SleepMs(200);
	CHECK(reached() == 0 && !told() && !h.host->Guests()[0].key_mouse);
	// Let them play: that alone gives nothing either. The host's own word does
	h.host->SetGuestCanControl(slot, true);
	press(0x05);
	SleepMs(200);
	CHECK(reached() == 0);
	h.host->SetGuestKeyMouse(slot, true);
	press(0x06);
	CHECK(WaitFor([&] { return reached() > 0 && told(); }, 1000));

	// Only let them watch: what they held is let go of, and nothing more goes through
	h.host->SetGuestCanControl(slot, false);
	CHECK(WaitFor([&] { return let_go() && !told(); }, 1000));
	size_t before = reached();
	press(0x07);
	SleepMs(200);
	CHECK(reached() == before && !h.host->Guests()[0].key_mouse);
	// The same while only the host plays
	h.host->SetGuestCanControl(slot, true);
	press(0x08);
	CHECK(WaitFor([&] { return reached() > before; }, 1000));
	h.host->SetMixMode(MixMode::HostOnly);
	CHECK(WaitFor([&] { return let_go() && !told(); }, 1000));
	before = reached();
	press(0x09);
	SleepMs(200);
	CHECK(reached() == before);
	h.host->SetMixMode(MixMode::Together);
	// What is shared does not take them any more
	press(0x0a);
	CHECK(WaitFor([&] { return reached() > before; }, 1000));
	h.host->SetKeyMouseOn(false);
	CHECK(WaitFor([&] { return let_go() && !told(); }, 1000));
}

TEST(net_the_hosts_word_on_mouse_and_keyboard_holds_when_a_player_comes_back)
{
	TestHost h;
	h.host->SetKeyMouseOn(true);
	const Invite invite = h.MakeInvite();
	std::unique_ptr<TestGuest> g;
	auto comes_with_it = [&](Host &host) {
		g.reset();
		g = std::make_unique<TestGuest>(invite, "One", 0, 3000, std::vector<uint8_t>(), 0x1111);
		CHECK(g->Connect());
		CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));
		const std::vector<GuestInfo> guests = host.Guests();
		return !guests.empty() && guests[0].key_mouse;
	};
	CHECK(!comes_with_it(*h.host));
	h.host->SetGuestKeyMouse(1, true);
	CHECK(comes_with_it(*h.host));
	// "No mouse and keyboard" holds when they come back, too
	h.host->SetGuestKeyMouse(1, false);
	CHECK(!comes_with_it(*h.host));
	// Removed: whoever gets in again starts without
	h.host->SetGuestKeyMouse(1, true);
	h.host->KickGuest(1);
	CHECK(!comes_with_it(*h.host));
	h.host->SetGuestKeyMouse(1, true);
	// The room that follows keeps it for a source that takes them; for one that does not, nobody has them
	const HostMemory memory = h.host->Memory();
	CHECK(memory.key_mouse == std::set<uint64_t>{ 0x1111 });
	h.host->StopForReconnect();
	HostConfig config = h.config;
	config.port = invite.port;
	Host next(config, HostCallbacks());
	next.Remember(memory);
	std::string error;
	CHECK(next.Start(&error));
	CHECK(!comes_with_it(next));
	next.SetKeyMouseOn(true);
	CHECK(comes_with_it(next));
	// A new group starts with nothing
	next.StartOver(GenerateSecret());
	CHECK(next.Memory().key_mouse.empty());
	g.reset();
}

TEST(net_remote_desktop_only_for_the_guest_allowed)
{
	// Remote desktop: the pointer over the shared picture and every key, only from the guest the
	// host lets control its computer; only that guest hears it may; taken back, it lets go
	TestHost h;
	TestGuest a(h.MakeInvite(), "One", 0);
	TestGuest b(h.MakeInvite(), "Two", 0);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	CHECK(a.SeesPlayers(3) && b.SeesPlayers(3));
	const uint8_t slot = a.client->Welcome().slot;
	auto updates = [&] { std::lock_guard<std::mutex> lock(h.mutex); return h.key_mouse; };

	KeyMouseState s;
	s.absolute = true;
	s.x = 32768;
	s.y = 1000;
	s.buttons = kMouseLeft;
	s.keys = { 0xe3, 0x2b }; // the Windows/Command key and Tab: on a desktop they go through
	a.client->SetKeyMouse(s);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(updates().empty());

	h.host->SetGuestDesktop(slot, true);
	CHECK(WaitFor([&] { return a.LastState().desktop; }, 1000));
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	CHECK(!b.LastState().desktop);
	int allowed = 0;
	for(const GuestInfo &guest : h.host->Guests())
		allowed += guest.desktop ? 1 : 0;
	CHECK(allowed == 1);
	s.x = 40000;
	a.client->SetKeyMouse(s);
	CHECK(WaitFor([&] {
		for(const KeyMouseUpdate &u : updates())
			if(u.desktop && u.slot == slot && u.state.x == 40000 && u.state.y == 1000 && u.state.keys.size() == 2)
				return true;
		return false;
	}, 1000));
	// The other guest's pointer goes nowhere
	KeyMouseState other = s;
	other.x = 1;
	b.client->SetKeyMouse(other);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	for(const KeyMouseUpdate &u : updates())
		CHECK(u.slot == slot);

	// The guest goes back to its game (its own switch): what it held on the computer is let go of
	// there, even if the one update that says so were lost
	KeyMouseState game;
	game.keys = { 0x1a };
	a.client->SetKeyMouse(game);
	CHECK(WaitFor([&] {
		for(const KeyMouseUpdate &u : updates())
			if(u.slot == slot && u.gone && u.desktop)
				return true;
		return false;
	}, 1000));
	for(const KeyMouseUpdate &u : updates())
		CHECK(!(u.slot == slot && !u.gone && !u.desktop)); // its game keys go nowhere: no mouse and keyboard for the game
	// And to the computer again: the game's keys are let go of first
	const size_t before_back = updates().size();
	a.client->SetKeyMouse(s);
	CHECK(WaitFor([&] {
		const auto all = updates();
		return all.size() >= before_back + 2 && all.back().desktop && !all.back().gone && all.back().state.x == 40000;
	}, 1000));
	{
		const auto all = updates();
		CHECK(all.size() > before_back && all[before_back].gone && !all[before_back].desktop);
	}

	// Taken back: let go of everything
	h.host->SetGuestDesktop(slot, false);
	CHECK(WaitFor([&] {
		const auto all = updates();
		return !all.empty() && all.back().gone && all.back().desktop;
	}, 1000));
	CHECK(WaitFor([&] { return !a.LastState().desktop; }, 1000));
	// Round trip of the pointer, and older states without it
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteKeyMouseState(w, s);
	ByteReader r(buf.data(), buf.size());
	KeyMouseState back;
	CHECK(ReadKeyMouseState(r, back) && back.absolute && back.x == 40000 && back.y == 1000);
	ByteReader old(buf.data(), buf.size() - 5);
	CHECK(ReadKeyMouseState(old, back) && !back.absolute);
}

TEST(net_guest_wakes_the_sleeping_console_only_when_allowed)
{
	TestHost h;
	StreamInfo info;
	info.console_asleep = true;
	h.host->SetStreamInfo(info);
	TestGuest a(h.MakeInvite(), "One", 0);
	CHECK(a.Connect());
	CHECK(WaitFor([&] { return a.LastState().stream.console_asleep; }, 1000));
	uint8_t slot = a.LastState().your_slot;
	auto may_wake = [&] {
		for(const Participant &p : a.LastState().participants)
			if(p.slot == slot)
				return (p.flags & kParticipantMayWake) != 0;
		return false;
	};
	// Not allowed: nothing happens
	CHECK(!may_wake());
	a.client->RequestWake();
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(h.wake_requests == 0);
	// Allowed: the guest is told, and its wish reaches the host
	h.host->SetGuestsMayWake(true);
	CHECK(WaitFor([&] { return may_wake(); }, 1000));
	a.client->RequestWake();
	CHECK(WaitFor([&] { return h.wake_requests >= 1; }, 1000));
	// Awake again: nothing more to wake
	int before = h.wake_requests;
	info.console_asleep = false;
	h.host->SetStreamInfo(info);
	CHECK(WaitFor([&] { return !a.LastState().stream.console_asleep; }, 1000));
	a.client->RequestWake();
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(h.wake_requests == before);
}

TEST(stream_info_carries_a_game_computers_modes_in_its_spare_bits)
{
	// Every combination the host sends comes back as it was, the rest of the flags untouched
	struct Case { uint8_t switching, may; uint8_t back_switching, back_may; };
	const Case cases[] = {
		{ 0, 0, 0, 0 }, { 1, 0, 1, 0 }, { 2, 0, 2, 0 }, { 3, 0, 3, 0 },
		{ 0, 1, 0, 1 }, { 0, 2, 0, 2 }, { 3, 2, 3, 2 },
		// Going from one mode to the other, guests switch nothing
		{ 1, 1, 1, 0 }, { 2, 2, 2, 0 },
		// From 1.0.0: the host's app comes back to its game computer after a drop (kGcSwitchingReconnecting)
		{ 5, 0, 5, 0 }, { 5, 2, 5, 0 },
	};
	for(const Case &c : cases)
	{
		WelcomePayload p;
		p.stream.width = 1920;
		p.stream.height = 1080;
		p.stream.fps = 60;
		p.stream.ps5 = false;
		p.stream.dualsense = true;
		p.stream.source = GameSource::Computer;
		p.stream.console_asleep = true;
		p.stream.gc_switching = c.switching;
		p.stream.gc_mode_for_guests = c.may;
		std::vector<uint8_t> buf;
		ByteWriter w(buf);
		WriteWelcome(w, p);
		ByteReader r(buf.data(), buf.size());
		WelcomePayload back;
		CHECK(ReadWelcome(r, back));
		CHECK(back.stream.gc_switching == c.back_switching && back.stream.gc_mode_for_guests == c.back_may);
		CHECK(back.stream.source == GameSource::Computer && back.stream.dualsense && !back.stream.ps5);
		CHECK(back.stream.console_asleep && back.stream.width == 1920 && back.stream.fps == 60);
	}
}

TEST(net_guest_switches_the_game_computer_only_when_allowed)
{
	TestHost h;
	StreamInfo info;
	info.source = GameSource::Computer;
	info.width = 1280;
	info.height = 720;
	h.host->SetStreamInfo(info);
	TestGuest a(h.MakeInvite(), "One", 0);
	CHECK(a.Connect());
	// Not allowed: nothing reaches the host
	a.client->RequestModeSwitch(2);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(h.mode_switches == 0);
	// Allowed, in Game Mode: the guest sees it, and its wish for the desktop arrives (asked three
	// times, it may arrive more than once: the app acts on the first)
	info.gc_mode_for_guests = 1;
	h.host->SetStreamInfo(info);
	CHECK(WaitFor([&] { return a.LastState().stream.gc_mode_for_guests == 1; }, 1000));
	a.client->RequestModeSwitch(2);
	CHECK(WaitFor([&] { return h.mode_switches >= 1; }, 1000));
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(h.mode_switches >= 1 && h.mode_switches <= 3 && h.last_mode_switch == 2);
	// Switching: everybody sees it, and nobody switches meanwhile
	const int before = h.mode_switches;
	info.gc_switching = 1;
	h.host->SetStreamInfo(info);
	CHECK(WaitFor([&] { return a.LastState().stream.gc_switching == 1; }, 1000));
	CHECK(a.LastState().stream.gc_mode_for_guests == 0);
	a.client->RequestModeSwitch(1);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	CHECK(h.mode_switches == before);
}

TEST(net_each_player_on_a_controller_of_their_own)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "One", 0);
	TestGuest b(h.MakeInvite(), "Two", 0);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	h.host->SetMixMode(MixMode::EachOwn);
	// Both have to have heard it: the second one's state may still be on its way when the first one's is here
	CHECK(WaitFor([&] { return a.LastState().mix_mode == MixMode::EachOwn && b.LastState().mix_mode == MixMode::EachOwn
		&& a.LastState().your_slot != 0 && b.LastState().your_slot != 0; }, 2000));
	uint8_t slot_a = a.LastState().your_slot, slot_b = b.LastState().your_slot;
	CHECK(slot_a != slot_b && slot_a != 0 && slot_b != 0);

	h.host->SetLocalInput(Pad(kButtonCross));
	int before = h.input_changes;
	a.client->SetInput(Pad(kButtonCircle));
	b.client->SetInput(Pad(kButtonSquare, 0, 0, 0, 200));
	CHECK(WaitFor([&] { return h.host->GuestInput(slot_a).buttons == kButtonCircle
		&& h.host->GuestInput(slot_b).buttons == kButtonSquare; }, 1000));
	// The host hears about it, although player 1 stays the same (a moment after the input is in)
	CHECK(WaitFor([&] { return h.input_changes > before; }, 1000));
	CHECK(h.host->MixedInput().buttons == kButtonCross);
	CHECK(h.host->GuestInput(slot_b).r2 == 200);
	// everybody plays, on their own controller
	std::vector<GuestInfo> guests = h.host->Guests();
	CHECK(guests.size() == 2 && guests[0].in_control && guests[1].in_control);
	// a guest who may not play gets an idle controller
	h.host->SetGuestCanControl(slot_b, false);
	CHECK(h.host->GuestInput(slot_b) == PadState());

	// each one's rumble and player number reach that one only
	h.host->SetRumble(0, 0);
	h.host->SetGuestRumble(slot_a, 180, 40);
	h.host->SetGuestPlayerIndex(slot_a, 2);
	h.host->SetGuestPlayerIndex(slot_b, 3);
	CHECK(WaitFor([&] { return a.LastState().feedback.rumble_left == 180
		&& a.LastState().feedback.player_index == 2 && b.LastState().feedback.player_index == 3; }, 1000));
	CHECK(a.LastState().feedback.rumble_right == 40);
	CHECK(b.LastState().feedback.rumble_left == 0);
	// and everybody's list says who is which player: the host 1, the guests as given
	auto player_of = [](const SessionState &s, uint8_t slot) {
		for(const Participant &p : s.participants)
			if(p.slot == slot)
				return static_cast<int>(p.player);
		return -1;
	};
	CHECK(WaitFor([&] { return player_of(b.LastState(), slot_a) == 3 && player_of(b.LastState(), slot_b) == 4; }, 1000));
	CHECK(player_of(a.LastState(), 0) == 1);
	// a guest without a controller of its own watches: no number
	h.host->SetGuestPlayerIndex(slot_b, Host::kNoPlayer);
	CHECK(WaitFor([&] { return player_of(a.LastState(), slot_b) == 0; }, 1000));
	h.host->SetGuestPlayerIndex(slot_b, 3);
	uint16_t seq = a.LastState().feedback.rumble_seq;
	h.host->SetGuestRumble(slot_a, 0, 0);
	CHECK(WaitFor([&] { return a.LastState().feedback.rumble_seq != seq; }, 1000));
	CHECK(a.LastState().feedback.rumble_left == 0);

	// back to one controller for all: the shared rumble again
	h.host->SetMixMode(MixMode::Together);
	h.host->SetRumble(90, 90);
	CHECK(WaitFor([&] { return a.LastState().feedback.rumble_left == 90 && b.LastState().feedback.rumble_left == 90; }, 1000));
	// no player numbers outside Each their own controller
	CHECK(WaitFor([&] { return player_of(a.LastState(), slot_b) == 0 && player_of(a.LastState(), 0) == 0; }, 1000));
}

TEST(net_held_button_is_released_when_guest_vanishes)
{
	HostConfig probe;
	TestHost h;
	TestGuest g(h.MakeInvite(), "Friend", 0);
	CHECK(g.Connect());
	g.client->SetInput(Pad(kButtonR1, 32767, 0, 0, 255));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonR1; }, 1000));
	// The host's own notice about the press can come after the line above has already seen
	// it (on a slow machine by quite a bit). Wait until none is on its way any more, or it
	// would be taken for the release below.
	for(int seen = -1; seen != h.input_changes;)
	{
		seen = h.input_changes;
		SleepMs(120);
	}

	// the guest's process dies without saying goodbye: nothing it sends arrives any more
	g.client->SetSimulatedLoss(1.0);
	int before = h.input_changes;
	uint64_t t0 = NowMs();
	// The host is told on its own that the combined state changed (it does not have to ask),
	// so that it actually sends the released state to the console
	CHECK(WaitFor([&] { return h.input_changes > before; }, 2000));
	uint64_t took = NowMs() - t0;
	CHECK(h.host->MixedInput() == PadState());
	// well before the guest is dropped altogether, but not on a single late packet
	CHECK(took < probe.guest_timeout_ms / 2);
	CHECK(took >= 300);
	CHECK(h.host->Guests().size() == 1);
}

TEST(net_feedback_reaches_guest)
{
	TestHost h;
	TestGuest g(h.MakeInvite(), "Friend", 0);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return !g.LastState().participants.empty(); }, 2000));
	CHECK(g.LastState().feedback.rumble_seq == 0);

	h.host->SetRumble(200, 30);
	CHECK(WaitFor([&] { return g.LastState().feedback.rumble_left == 200; }, 1000));
	uint16_t seq1 = g.LastState().feedback.rumble_seq;
	CHECK(seq1 != 0 && g.LastState().feedback.rumble_right == 30);

	h.host->SetRumble(0, 0);
	CHECK(WaitFor([&] { return g.LastState().feedback.rumble_seq != seq1; }, 1000));
	CHECK(g.LastState().feedback.rumble_left == 0);

	uint8_t left[10], right[10];
	for(uint8_t i = 0; i < 10; i++)
	{
		left[i] = i;
		right[i] = static_cast<uint8_t>(100 + i);
	}
	h.host->SetTriggerEffects(0x21, 0x26, left, right);
	uint8_t led[3] = { 10, 20, 30 };
	h.host->SetLed(led);
	h.host->SetPlayerIndex(3);
	h.host->SetHapticIntensity(2);
	h.host->SetTriggerIntensity(1);
	h.host->NotifyMotionReset();
	CHECK(WaitFor([&] { return g.LastState().feedback.motion_reset_seq != 0; }, 1000));
	Feedback f = g.LastState().feedback;
	CHECK(f.trigger_seq != 0 && f.trigger_type_left == 0x21 && f.trigger_type_right == 0x26);
	CHECK(f.trigger_left[9] == 9 && f.trigger_right[0] == 100);
	CHECK(f.led_seq != 0 && f.led[0] == 10 && f.led[2] == 30);
	CHECK(f.player_index_seq != 0 && f.player_index == 3);
	CHECK(f.haptic_intensity_seq != 0 && f.haptic_intensity == 2);
	CHECK(f.trigger_intensity_seq != 0 && f.trigger_intensity == 1);
}

TEST(net_feedback_survives_packet_loss)
{
	TestHost h;
	TestGuest g(h.MakeInvite(), "Friend", 0);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return !g.LastState().participants.empty(); }, 2000));
	h.host->SetSimulatedLoss(0.6, 7);
	h.host->SetRumble(123, 45);
	// state is repeated, so it gets through although most packets are dropped
	CHECK(WaitFor([&] { return g.LastState().feedback.rumble_left == 123; }, 3000));
	h.host->SetRumble(0, 0);
	CHECK(WaitFor([&] { return g.LastState().feedback.rumble_left == 0; }, 3000));
}

TEST(net_audio_and_haptics)
{
	TestHost h;
	TestGuest all(h.MakeInvite(), "All");
	TestGuest pad_only(h.MakeInvite(), "PadOnly", 0);
	CHECK(all.Connect());
	CHECK(pad_only.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	for(uint8_t i = 0; i < 50; i++)
	{
		std::vector<uint8_t> opus(120, i);
		h.host->PushAudio(opus.data(), opus.size());
		std::vector<uint8_t> pcm(120, static_cast<uint8_t>(200 - i));
		h.host->PushHaptics(pcm.data(), pcm.size());
		SleepMs(1);
	}
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(all.mutex);
		return all.audio.size() == 50 && all.haptics.size() == 50;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(all.mutex);
		bool in_order = all.audio.size() == 50;
		for(size_t i = 0; in_order && i < all.audio.size(); i++)
			in_order = all.audio[i].size() == 120 && all.audio[i][0] == i;
		CHECK(in_order);
		CHECK(all.haptics.size() == 50 && all.haptics[49][0] == 151);
	}
	// controller-only guests are not sent media they did not ask for
	SleepMs(100);
	{
		std::lock_guard<std::mutex> lock(pad_only.mutex);
		CHECK(pad_only.audio.empty() && pad_only.haptics.empty() && pad_only.frames.empty());
	}
	CHECK(pad_only.client->Stats().audio_frames == 0);
}

TEST(net_music_only_to_guests_that_want_it)
{
	// The room's music is a stream of its own: only guests that ask for it get it, in order,
	// and the game sound is not touched
	TestHost h;
	TestGuest listens(h.MakeInvite(), "Listens", kWantAll | kWantMusic);
	TestGuest game_only(h.MakeInvite(), "GameOnly", kWantAll);
	CHECK(listens.Connect());
	CHECK(game_only.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	// Guests see that the host shares music, and whether it may be in their live streams
	h.host->SetLocalMedia(kMediaMusic);
	auto host_media = [](TestGuest &g) {
		SessionState st = g.LastState();
		for(const auto &p : st.participants)
			if(p.slot == 0)
				return static_cast<int>(p.media);
		return -1;
	};
	CHECK(WaitFor([&] { return host_media(listens) == kMediaMusic && host_media(game_only) == kMediaMusic; }, 2000));

	for(uint8_t i = 0; i < 40; i++)
	{
		std::vector<uint8_t> opus(300, i);
		h.host->PushMusic(opus.data(), opus.size());
		std::vector<uint8_t> game(120, static_cast<uint8_t>(100 + i));
		h.host->PushAudio(game.data(), game.size());
		SleepMs(1);
	}
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(listens.mutex);
		return listens.music.size() == 40 && listens.audio.size() == 40;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(listens.mutex);
		bool in_order = listens.music.size() == 40;
		for(size_t i = 0; in_order && i < listens.music.size(); i++)
			in_order = listens.music[i].size() == 300 && listens.music[i][0] == i;
		CHECK(in_order);
		CHECK(listens.audio[0][0] == 100);
	}
	SleepMs(100);
	{
		std::lock_guard<std::mutex> lock(game_only.mutex);
		CHECK(game_only.music.empty() && game_only.audio.size() == 40);
	}
	CHECK(game_only.client->Stats().music_frames == 0);

	// Muting the music asks the host to stop sending it
	listens.client->SetWant(kWantAll);
	SleepMs(300);
	size_t before;
	{
		std::lock_guard<std::mutex> lock(listens.mutex);
		before = listens.music.size();
	}
	std::vector<uint8_t> more(300, 77);
	h.host->PushMusic(more.data(), more.size());
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(listens.mutex);
		CHECK(listens.music.size() == before);
	}

	h.host->SetLocalMedia(kMediaMusic | kMediaMusicInStreams);
	CHECK(WaitFor([&] { return host_media(game_only) == (kMediaMusic | kMediaMusicInStreams); }, 2000));
	h.host->SetLocalMedia(0);
	CHECK(WaitFor([&] { return host_media(game_only) == 0; }, 2000));
}

TEST(music_now_round_trip)
{
	MusicNow m;
	m.kind = kMusicFiles;
	m.playing = true;
	m.track = 7;
	m.position_ms = 61000;
	m.duration_ms = 214000;
	m.title = "Midnight City";
	m.artist = "M83";
	m.album = std::string(300, 'a'); // longer than travels
	m.index = 3;
	m.count = 12;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteMusicNow(w, m);
	ByteReader r(buf.data(), buf.size());
	MusicNow back;
	CHECK(ReadMusicNow(r, back));
	CHECK(back.kind == kMusicFiles && back.playing && back.track == 7 && back.position_ms == 61000 && back.duration_ms == 214000);
	CHECK(back.title == "Midnight City" && back.artist == "M83" && back.album.size() == kMusicTextMax);
	CHECK(back.index == 3 && back.count == 12 && !back.cover.Valid());
	// Cut short (into what every host sends: the flags, whose, the list and the jam link may be missing): nothing
	ByteReader cut(buf.data(), buf.size() - 16);
	MusicNow broken;
	CHECK(!ReadMusicNow(cut, broken));
	// A kind from a newer host reads as none
	buf[0] = 9;
	ByteReader newer(buf.data(), buf.size());
	CHECK(ReadMusicNow(newer, broken) && broken.kind == kMusicNone);
}

/** These bytes with the start of a JPEG of w x h pixels over them: what is read of a picture on its way. */
static std::vector<uint8_t> AsJpeg(std::vector<uint8_t> d, uint16_t w = 320, uint16_t h = 180)
{
	const uint8_t start[] = { 0xff, 0xd8, 0xff, 0xc0, 0, 11, 8, static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h),
		static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w), 1, 1, 0x11, 0 };
	if(d.size() < sizeof(start))
		d.resize(sizeof(start));
	std::memcpy(d.data(), start, sizeof(start));
	return d;
}

TEST(net_music_now_to_every_guest_with_its_cover)
{
	// What plays goes to every guest, listening or not, with its cover as a blob; the position
	// counts on while it plays, and "none" comes when it stops
	TestHost h;
	TestGuest listens(h.MakeInvite(), "Listens", kWantAll | kWantMusic);
	TestGuest game_only(h.MakeInvite(), "GameOnly", kWantAll);
	CHECK(listens.Connect());
	CHECK(game_only.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	MusicNow m;
	m.kind = kMusicFiles;
	m.playing = true;
	m.track = 1;
	m.position_ms = 1000;
	m.duration_ms = 200000;
	m.title = "Track one";
	m.artist = "Someone";
	m.index = 1;
	m.count = 2;
	std::vector<uint8_t> cover(5000);
	for(size_t i = 0; i < cover.size(); i++)
		cover[i] = static_cast<uint8_t>(i * 7);
	cover = AsJpeg(cover);
	h.host->SetMusicNow(m, cover);
	auto last = [](TestGuest &g) {
		std::lock_guard<std::mutex> lock(g.mutex);
		return g.music_now.empty() ? MusicNow() : g.music_now.back();
	};
	CHECK(WaitFor([&] { return last(listens).title == "Track one" && last(game_only).title == "Track one"; }, 2000));
	const MusicNow got = last(game_only);
	CHECK(got.kind == kMusicFiles && got.playing && got.cover.Valid() && got.cover.size == cover.size());
	// The cover arrives as a whole
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(game_only.mutex);
		return !game_only.music_covers.empty();
	}, 3000));
	BlobData data = game_only.client->Avatar(got.cover.hash);
	CHECK(data && *data == cover);
	// Again two seconds later, further on
	size_t seen;
	{
		std::lock_guard<std::mutex> lock(listens.mutex);
		seen = listens.music_now.size();
	}
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(listens.mutex);
		return listens.music_now.size() > seen;
	}, 3500));
	CHECK(last(listens).position_ms >= 2500 && last(listens).position_ms < 6000);
	// Paused: the position stays
	m.playing = false;
	m.position_ms = 4000;
	h.host->SetMusicNow(m, cover);
	CHECK(WaitFor([&] { return !last(listens).playing && last(listens).position_ms == 4000; }, 2000));
	// Guests press the controls only where the host lets them: off, nothing reaches it
	listens.client->SendMusicControl(kMusicNext, got.track);
	SleepMs(300);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.music_controls.empty());
	}
	m.guests_control = true;
	m.playing = true;
	h.host->SetMusicNow(m, cover);
	CHECK(WaitFor([&] { return last(listens).guests_control; }, 2000));
	// On: each press once, although it comes three times; another press is another
	listens.client->SendMusicControl(kMusicPause, m.track);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.music_controls.size() == 1;
	}, 2000));
	SleepMs(200);
	game_only.client->SendMusicControl(kMusicSeek, m.track, 90000);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.music_controls.size() == 2;
	}, 2000));
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.music_controls.size() == 2);
		CHECK(h.music_controls[0].first == "Listens" && h.music_controls[0].second.action == kMusicPause);
		CHECK(h.music_controls[1].first == "GameOnly" && h.music_controls[1].second.action == kMusicSeek
			&& h.music_controls[1].second.position_ms == 90000 && h.music_controls[1].second.track == m.track);
	}

	// Stopped
	MusicNow none;
	h.host->SetMusicNow(none, {});
	CHECK(WaitFor([&] { return last(listens).kind == kMusicNone && last(game_only).kind == kMusicNone; }, 2000));
}

TEST(music_list_and_jam)
{
	// The host's list: as many songs as fit, read back alike; the jam link travels in MusicNow
	std::vector<MusicListEntry> entries;
	for(int i = 0; i < 2000; i++)
		entries.push_back({ "Song number " + std::to_string(i), "Some artist", static_cast<uint32_t>(180000 + i) });
	const std::vector<uint8_t> list = WriteMusicList(entries);
	CHECK(list.size() <= kMusicListMax);
	std::vector<MusicListEntry> back;
	uint16_t total = 0;
	CHECK(ReadMusicList(list.data(), list.size(), back, total));
	CHECK(total == 2000 && back.size() > 500 && back.size() < 2000);
	CHECK(back[7].title == "Song number 7" && back[7].artist == "Some artist" && back[7].duration_ms == 180007);
	CHECK(!ReadMusicList(list.data(), 10, back, total));
	MusicNow m;
	m.kind = kMusicNone;
	m.jam = "https://open.spotify.com/socialsession/abc";
	m.list.size = 100;
	m.list.hash[0] = 1;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteMusicNow(w, m);
	ByteReader r(buf.data(), buf.size());
	MusicNow read;
	CHECK(ReadMusicNow(r, read) && read.jam == m.jam && read.list.size == 100 && read.list.hash[0] == 1);
	MusicControl c;
	c.seq = 1;
	c.action = kMusicPlayNext;
	c.track = MusicListId(m.list);
	c.position_ms = 12;
	std::vector<uint8_t> cbuf;
	ByteWriter cw(cbuf);
	WriteMusicControl(cw, c);
	ByteReader cr(cbuf.data(), cbuf.size());
	MusicControl cback;
	CHECK(ReadMusicControl(cr, cback) && cback.action == kMusicPlayNext && cback.track == 0x01000000u && cback.position_ms == 12);
}

TEST(net_music_list_and_jam_reach_the_guests)
{
	TestHost h;
	TestGuest mia(h.MakeInvite(), "Mia", kWantAll);
	CHECK(mia.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	auto last = [](TestGuest &g) {
		std::lock_guard<std::mutex> lock(g.mutex);
		return g.music_now.empty() ? MusicNow() : g.music_now.back();
	};
	// A jam link, with no music of the room's own
	h.host->SetMusicJam("https://spotify.link/xyz");
	CHECK(WaitFor([&] { return last(mia).jam == "https://spotify.link/xyz"; }, 3000));
	// The host's list, with its music, fetched by the guest
	const std::vector<uint8_t> list = WriteMusicList({ { "One", "A", 1000 }, { "Two", "B", 2000 } });
	h.host->SetMusicList(list);
	MusicNow m;
	m.kind = kMusicFiles;
	m.playing = true;
	m.title = "One";
	h.host->SetMusicNow(m, {});
	CHECK(WaitFor([&] { return last(mia).list.Valid(); }, 3000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(mia.mutex);
		return !mia.music_lists.empty();
	}, 3000));
	BlobData data = mia.client->Avatar(last(mia).list.hash);
	std::vector<MusicListEntry> back;
	uint16_t total = 0;
	CHECK(data && ReadMusicList(data->data(), data->size(), back, total) && total == 2 && back[1].title == "Two");
	CHECK(last(mia).jam == "https://spotify.link/xyz");
	h.host->SetMusicJam("");
	CHECK(WaitFor([&] { return last(mia).jam.empty(); }, 3000));
}

TEST(net_guests_play_music_to_the_room)
{
	// Where the host lets them, a guest plays its own music to the room: the others hear it and
	// see what it is with its cover, the guest does not get it back; the last who starts plays,
	// the host's own takes over, and leaving or switching it off stops it
	TestHost h;
	TestGuest mia(h.MakeInvite(), "Mia", kWantAll | kWantMusic);
	TestGuest leo(h.MakeInvite(), "Leo", kWantAll | kWantMusic);
	CHECK(mia.Connect());
	CHECK(leo.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	auto last = [](TestGuest &g) {
		std::lock_guard<std::mutex> lock(g.mutex);
		return g.music_now.empty() ? MusicNow() : g.music_now.back();
	};
	auto slot_of = [&](TestGuest &g) { return g.LastState().your_slot; };
	MusicNow mine;
	mine.kind = kMusicFiles;
	mine.playing = true;
	mine.track = 1;
	mine.duration_ms = 180000;
	mine.title = "Mia's song";
	const std::vector<uint8_t> cover = AsJpeg(std::vector<uint8_t>(3000, 42));
	mine.cover = mia.client->SetMusicCover(cover);
	CHECK(mine.cover.Valid());

	// Not allowed: nothing happens
	mia.client->SendMusicNowUp(mine);
	SleepMs(300);
	CHECK(h.dj_changes == 0);

	h.host->SetGuestsPlayMusic(true);
	CHECK(WaitFor([&] { return last(leo).guests_play; }, 2000));
	mia.client->SendMusicNowUp(mine);
	CHECK(WaitFor([&] { return h.dj_slot == slot_of(mia); }, 2000));
	CHECK(WaitFor([&] { return last(leo).title == "Mia's song" && last(leo).dj == slot_of(mia); }, 2000));
	CHECK(last(mia).dj == slot_of(mia));
	// Its cover comes from it through the host
	CHECK(WaitFor([&] { return last(leo).cover.Valid(); }, 3000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(leo.mutex);
		return !leo.music_covers.empty();
	}, 3000));
	BlobData got = leo.client->Avatar(mine.cover.hash);
	CHECK(got && *got == cover);
	// Its frames: to Leo and the host, not back to Mia
	size_t mia_before;
	{
		std::lock_guard<std::mutex> lock(mia.mutex);
		mia_before = mia.music.size();
	}
	for(uint8_t i = 0; i < 20; i++)
	{
		std::vector<uint8_t> opus(200, i);
		mia.client->SendMusicUp(opus.data(), opus.size());
		SleepMs(1);
	}
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(leo.mutex);
		return leo.music.size() >= 20;
	}, 2000));
	CHECK(WaitFor([&] { return h.dj_frames >= 20; }, 2000));
	SleepMs(100);
	{
		std::lock_guard<std::mutex> lock(mia.mutex);
		CHECK(mia.music.size() == mia_before);
	}
	// Leo's frames do not go anywhere while Mia plays
	const int frames = h.dj_frames;
	std::vector<uint8_t> other(100, 9);
	leo.client->SendMusicUp(other.data(), other.size());
	SleepMs(200);
	CHECK(h.dj_frames == frames);

	// Leo starts his: his plays now
	MusicNow his = mine;
	his.title = "Leo's song";
	his.cover = BlobRef();
	leo.client->SendMusicNowUp(his);
	CHECK(WaitFor([&] { return h.dj_slot == slot_of(leo) && last(mia).dj == slot_of(leo); }, 2000));
	CHECK(last(mia).title == "Leo's song");

	// The host's own takes over
	MusicNow host;
	host.kind = kMusicFiles;
	host.playing = true;
	host.title = "The host's";
	h.host->SetMusicNow(host, {});
	CHECK(WaitFor([&] { return last(leo).dj == 0 && last(leo).title == "The host's"; }, 2000));
	// ... and its "nothing" does not end a guest's: Mia again, then the host says nothing
	mia.client->SendMusicNowUp(mine);
	CHECK(WaitFor([&] { return last(leo).dj == slot_of(mia); }, 2000));
	h.host->SetMusicNow(MusicNow(), {});
	SleepMs(300);
	CHECK(last(leo).dj == slot_of(mia) && last(leo).kind == kMusicFiles);

	// Mia leaves: her music stops
	const uint8_t mia_slot = slot_of(mia);
	mia.client->Stop();
	CHECK(WaitFor([&] { return last(leo).kind == kMusicNone && last(leo).dj == 0; }, 4000));
	// The host hears of it after the guests were told (its callback runs once the lock is let go)
	CHECK(WaitFor([&] { return h.dj_slot == 0; }, 2000));
	(void)mia_slot;

	// Switched off: Leo's stops at once
	leo.client->SendMusicNowUp(his);
	CHECK(WaitFor([&] { return h.dj_slot == slot_of(leo); }, 2000));
	h.host->SetGuestsPlayMusic(false);
	CHECK(WaitFor([&] { return last(leo).kind == kMusicNone && !last(leo).guests_play; }, 2000));
}

/** Plays the console: produces frames and answers key frame requests. */
struct FakeConsole
{
	TestHost &h;
	std::map<uint32_t, std::vector<uint8_t>> sent; // by order of sending, starting at 1
	uint32_t count = 0;
	int handled_keyframe_requests = 0;
	std::mt19937 rng{ 123 };

	explicit FakeConsole(TestHost &h) : h(h) {}

	void PushConfig()
	{
		auto config = H264Config();
		h.host->PushVideo(config.data(), config.size(), 0, false);
	}

	void PushFrame(bool force_key = false)
	{
		bool key = force_key || h.keyframe_requests > handled_keyframe_requests;
		handled_keyframe_requests = h.keyframe_requests;
		size_t size = key ? 20000 + rng() % 40000 : 1500 + rng() % 12000;
		auto frame = key ? H264Key(size, rng()) : H264Delta(size, rng());
		sent[++count] = frame;
		h.host->PushVideo(frame.data(), frame.size(), 0, false);
	}
};

/**
 * Keeps the consoles sending, as real ones do, until done() or the time is up. A guest that lost part
 * of a frame for good on a slow machine (Wine on CI) asks for a key frame; it comes with the next one.
 */
static bool KeepStreamingUntil(std::initializer_list<FakeConsole *> consoles, const std::function<bool()> &done, int timeout_ms)
{
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
	while(!WaitFor(done, 16) && std::chrono::steady_clock::now() < deadline)
	{
		for(FakeConsole *c : consoles)
			c->PushFrame();
	}
	return done();
}

/** Every delivered frame is intact, and no frame is delivered whose predecessor is missing. */
static void CheckDecodable(TestGuest &g, FakeConsole &console, size_t *delivered_out = nullptr)
{
	std::lock_guard<std::mutex> lock(g.mutex);
	bool intact = true;
	bool chain_ok = true;
	uint32_t prev = 0;
	// The host numbers only the frames it relays, so match by content
	std::map<std::vector<uint8_t>, uint32_t> index;
	for(auto &e : console.sent)
		index[e.second] = e.first;
	for(const AssembledFrame &f : g.frames)
	{
		auto it = index.find(f.data);
		if(it == index.end())
		{
			intact = false;
			continue;
		}
		uint32_t n = it->second;
		if(prev == 0)
		{
			if(!f.key)
				chain_ok = false; // must start with a key frame
		}
		else if(n != prev + 1 && !f.key)
			chain_ok = false; // a gap may only be followed by a key frame
		else if(n <= prev)
			chain_ok = false;
		prev = n;
	}
	CHECK(intact);
	CHECK(chain_ok);
	if(delivered_out)
		*delivered_out = g.frames.size();
}

TEST(net_video_without_loss)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	// frames before anyone joined are not relayed
	console.PushFrame(true);
	console.PushFrame();

	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));
	for(int i = 0; i < 200; i++)
	{
		console.PushFrame();
		SleepMs(1);
	}
	CHECK(WaitFor([&] { return g.FrameCount() == 200; }, 3000));
	CHECK(g.FrameCount() == 200);
	{
		std::lock_guard<std::mutex> lock(g.mutex);
		CHECK(!g.configs.empty() && g.configs[0] == H264Config());
		CHECK(!g.frames.empty() && g.frames[0].key);
	}
	CheckDecodable(g, console);
	ClientStats stats = g.client->Stats();
	CHECK(stats.video.frames_dropped == 0);
}

TEST(net_guest_reports_its_stats_to_the_host)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));
	// What only the app knows, as it would say it
	g.client->SetShownStats(59.9, 3.24, 4);
	// About 60 pictures a second for a while: the reports come once a second
	auto stats_of = [&](GuestStatsInfo &out) {
		const std::vector<GuestStatsInfo> all = h.host->GuestStats();
		if(all.size() != 1)
			return false;
		out = all[0];
		return true;
	};
	GuestStatsInfo info;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(6000);
	int reports_seen = 0;
	uint64_t last_age = UINT64_MAX;
	while(std::chrono::steady_clock::now() < deadline)
	{
		console.PushFrame();
		SleepMs(16);
		if(stats_of(info) && info.have_report && info.report_age_ms < last_age)
			reports_seen++;
		if(info.have_report)
			last_age = info.report_age_ms;
		// Two whole seconds of pictures arrived
		if(reports_seen >= 3 && info.report.fps_x10 > 0 && info.report.fps_x10 != kStatUnknown16)
			break;
	}
	CHECK(stats_of(info));
	CHECK(info.name == "Friend");
	CHECK(info.route == GuestRoute::Direct);
	CHECK(info.video);
	CHECK(info.reports);
	CHECK(info.have_report);
	CHECK(info.report_age_ms < 1500);
	// Pictures every 16 ms or so, on a busy test machine somewhere between
	std::printf("    report: %.1f fps, %.1f ms frame time, %.1f ms jitter, %u kbit/s, %u per thousand lost, %zu frame times kept\n",
		info.report.fps_x10 / 10.0, info.report.frame_time_x10 / 10.0, info.report.jitter_x10 / 10.0,
		info.report.kbps, static_cast<unsigned>(info.loss_permille), info.frame_times.size());
	// How fast the pictures come depends on the machine (a CI runner sleeps much longer than asked):
	// some came, and their rate and their average time from one to the next agree
	CHECK(info.report.fps_x10 > 0 && info.report.fps_x10 != kStatUnknown16);
	CHECK(info.report.frame_time_x10 > 0 && info.report.frame_time_x10 != kStatUnknown16);
	const double product = (info.report.fps_x10 / 10.0) * (info.report.frame_time_x10 / 10.0);
	CHECK(product > 500.0 && product < 2000.0); // fps x ms per frame is about 1000
	CHECK(info.report.jitter_x10 != kStatUnknown16);
	CHECK(info.report.kbps > 0 && info.report.kbps != kStatUnknown32);
	CHECK(info.report.shown_fps_x10 == 599);
	CHECK(info.report.decode_x10 == 32);
	CHECK(info.report.frames_dropped == 4);
	CHECK(info.report.frames_lost == 0);
	CHECK(info.loss_permille != kStatUnknown16 && info.loss_permille < 10);
	CHECK(info.frame_times.size() >= 20);
	// The host's copy is what the guest sent last
	StatsReport sent;
	CHECK(g.client->LastStatsReport(sent));
	CHECK(sent.shown_fps_x10 == 599);

	// What the app does not know stays unknown
	g.client->SetShownStats(-1, -1, -1);
	CHECK(KeepStreamingUntil({ &console }, [&] {
		return stats_of(info) && info.report.shown_fps_x10 == kStatUnknown16;
	}, 3000));
	CHECK(info.report.decode_x10 == kStatUnknown16 && info.report.frames_dropped == kStatUnknown32);

	// Without the picture, the reports stop; with it again, they come back
	g.client->SetWant(kWantAudio | kWantHaptics);
	CHECK(WaitFor([&] { return stats_of(info) && !info.video; }, 2000));
	SleepMs(1500);
	CHECK(stats_of(info) && info.report_age_ms >= 1000);
}

TEST(net_older_guest_says_no_stats)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	// An app before 1.0.1: no kAbilityStats, no reports
	TestGuest g(h.MakeInvite(), "Old", kWantAll, 3000, {}, 0, 1500, [](ClientConfig &c) {
		c.abilities = kAbilityBigRooms | kAbilityVideoParity;
	});
	CHECK(g.Connect());
	CHECK(KeepStreamingUntil({ &console }, [&] {
		const std::vector<GuestStatsInfo> all = h.host->GuestStats();
		return all.size() == 1 && all[0].loss_permille != kStatUnknown16;
	}, 4000));
	KeepStreamingUntil({ &console }, [] { return false; }, 1500);
	const std::vector<GuestStatsInfo> all = h.host->GuestStats();
	CHECK(all.size() == 1);
	if(all.size() == 1)
	{
		CHECK(!all[0].reports);
		CHECK(!all[0].have_report);
		CHECK(all[0].frame_times.empty());
		// What the host knows anyway: the round trip (under a millisecond here) and the loss from its Ping
		CHECK(all[0].rtt_ms < 100);
		CHECK(all[0].loss_permille != kStatUnknown16);
	}
}

TEST(net_video_recovers_from_packet_loss)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));

	// 5% of all datagrams from the host are lost
	h.host->SetSimulatedLoss(0.05, 99);
	const int total = 300;
	for(int i = 0; i < total; i++)
	{
		console.PushFrame();
		SleepMs(5);
	}
	h.host->SetSimulatedLoss(0.0);
	// let retransmissions finish, then end on a clean frame
	SleepMs(300);
	console.PushFrame();
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(g.mutex);
		return !g.frames.empty() && g.frames.back().data == console.sent[console.count];
	}, 3000));

	size_t delivered = 0;
	CheckDecodable(g, console, &delivered);
	ClientStats stats = g.client->Stats();
	std::printf("    5%% loss: %zu of %d frames delivered, %llu fragments re-requested, %llu key frame requests\n",
		delivered, total + 1, static_cast<unsigned long long>(stats.video.nack_fragments),
		static_cast<unsigned long long>(stats.video.keyframe_requests));
	// With frames of ~6 fragments about a quarter of all frames lose a fragment.
	// Retransmission has to save nearly all of them.
	CHECK(delivered >= static_cast<size_t>(total) * 95 / 100);
	CHECK(stats.video.nack_fragments > 0);
}

/** What a session over a long, lossy way looks like for an app guest: numbers for the notes, and a floor. */
struct LongWayResult
{
	size_t pushed = 0, delivered = 0;
	int freezes = 0;          // gaps of more than 250 ms between two frames shown
	uint64_t worst_gap_ms = 0;
	uint32_t median_delay_ms = 0, p95_delay_ms = 0;
	int console_keyframes = 0; // key frames the console was asked for
	uint64_t nack_fragments = 0;
	uint64_t parity_recovered = 0;
	uint64_t settle_ms = 0;    // how long the loss was on before counting
};

/**
 * A console at 60 frames a second and about 15 Mbit/s (the PS5's default at home), a guest
 * `one_way_ms` away, `loss` of what goes either way lost. Streams for `seconds`.
 */
static LongWayResult StreamLongWay(uint32_t one_way_ms, double loss, int seconds, uint32_t seed,
	uint8_t abilities = kAbilitiesOfThisVersion)
{
	LongWayResult out;
	TestHost h;
	std::mt19937 rng(seed);
	auto config = H264Config();
	h.host->PushVideo(config.data(), config.size(), 0, false);
	TestGuest g(h.MakeInvite(), "Far away", kWantAll, 5000, {}, 0, 6000, [&](ClientConfig &c) { c.abilities = abilities; });
	// Far away from the start, as a real guest is: its first pings learn the round trip
	h.host->SetSimulatedDelay(one_way_ms);
	g.client->SetSimulatedDelay(one_way_ms);
	if(!g.Connect())
		return out;
	int handled = 0;
	auto push = [&]() {
		const bool key = h.keyframe_requests > handled;
		handled = h.keyframe_requests;
		const size_t size = key ? 120000 + rng() % 40000 : 24000 + rng() % 14000;
		auto frame = key ? H264Key(size, rng()) : H264Delta(size, rng());
		h.host->PushVideo(frame.data(), frame.size(), 0, false);
	};
	// Sixty frames a second by the clock (one that fell behind catches up at once)
	uint64_t next = NowMs();
	auto push_on_time = [&]() {
		push();
		next += 16;
		const uint64_t now = NowMs();
		if(next > now)
			SleepMs(static_cast<int>(next - now));
	};
	// Two seconds without loss to start: the first key frame, and a few pings. On a busy machine
	// the first frame may take longer: waited for, not given up on after a fixed time.
	const uint64_t start = NowMs();
	while((g.FrameCount() == 0 || NowMs() - start < 2000) && NowMs() - start < 20000)
	{
		push();
		SleepMs(16);
	}
	size_t frames_before = 0;
	{
		std::lock_guard<std::mutex> lock(g.mutex);
		frames_before = g.frames.size();
	}
	h.host->SetSimulatedLoss(loss, seed);
	g.client->SetSimulatedLoss(loss, seed + 1);
	// The loss before counting: the guest measures it (every two seconds), the host learns of it and
	// sends parity to match. Four seconds at least, and until the host heard of at least half of the
	// loss: on a busy machine that can take longer, and the parity would be counted too weak.
	const uint16_t heard_enough = static_cast<uint16_t>(loss * 1000 / 2);
	next = NowMs();
	const uint64_t settle = next;
	auto host_heard = [&]() {
		const std::vector<GuestStatsInfo> all = h.host->GuestStats();
		return all.size() == 1 && all[0].loss_permille != kStatUnknown16 && all[0].loss_permille >= heard_enough;
	};
	while(NowMs() - settle < 4000 || (!host_heard() && NowMs() - settle < 20000))
		push_on_time();
	out.settle_ms = NowMs() - settle;
	ClientStats before = g.client->Stats();
	const int keyframes_settled = h.keyframe_requests;
	const uint64_t from = NowMs();
	while(NowMs() - from < static_cast<uint64_t>(seconds) * 1000)
	{
		push_on_time();
		out.pushed++;
	}
	const uint64_t until = NowMs();
	// What is still on its way: the console goes on (its frames are not counted), the loss too,
	// until the guest shows a frame from after the counting; frames come out strictly in order, so
	// by then every counted one has been shown or given up on. Not a fixed time: on a busy
	// machine the last ones may take longer than their few round trips.
	while(NowMs() <= until)
		SleepMs(1);
	auto past_the_counting = [&]() {
		std::lock_guard<std::mutex> lock(g.mutex);
		return !g.frames.empty() && static_cast<int32_t>(g.frames.back().capture_ms - static_cast<uint32_t>(until)) > 0;
	};
	while(!past_the_counting() && NowMs() - until < 20000)
		push_on_time();
	h.host->SetSimulatedLoss(0.0);
	g.client->SetSimulatedLoss(0.0);
	{
		std::lock_guard<std::mutex> lock(g.mutex);
		std::vector<uint32_t> delays;
		uint64_t last = 0;
		for(size_t i = frames_before; i < g.frames.size(); i++)
		{
			const uint64_t at = g.frame_ms[i];
			const uint32_t captured = g.frames[i].capture_ms;
			// Only frames pushed while the loss was on
			if(static_cast<int32_t>(captured - static_cast<uint32_t>(from)) < 0
				|| static_cast<int32_t>(captured - static_cast<uint32_t>(until)) > 0)
				continue;
			out.delivered++;
			delays.push_back(static_cast<uint32_t>(at) - captured);
			if(last && at - last > 250)
				out.freezes++;
			if(last)
				out.worst_gap_ms = std::max(out.worst_gap_ms, at - last);
			last = at;
		}
		std::sort(delays.begin(), delays.end());
		if(!delays.empty())
		{
			out.median_delay_ms = delays[delays.size() / 2];
			out.p95_delay_ms = delays[delays.size() * 95 / 100];
		}
	}
	out.console_keyframes = h.keyframe_requests - keyframes_settled;
	const ClientStats after = g.client->Stats();
	out.nack_fragments = after.video.nack_fragments - before.video.nack_fragments;
	out.parity_recovered = after.video.parity_recovered - before.video.parity_recovered;
	return out;
}

static void PrintLongWay(uint32_t one_way_ms, double loss, const LongWayResult &r)
{
	std::printf("    %u ms round trip, %2.0f%% loss: %zu of %zu frames shown, %d freezes (worst %llu ms), "
		"delay median %u ms / 95%% %u ms, %d key frames asked for, %llu fragments asked for again, %llu made from parity "
		"(counted after %.1f s of loss)\n",
		one_way_ms * 2, loss * 100, r.delivered, r.pushed, r.freezes,
		static_cast<unsigned long long>(r.worst_gap_ms), r.median_delay_ms, r.p95_delay_ms,
		r.console_keyframes, static_cast<unsigned long long>(r.nack_fragments),
		static_cast<unsigned long long>(r.parity_recovered), r.settle_ms / 1000.0);
}

TEST(net_video_over_a_long_lossy_way)
{
	// 300 ms round trip and 5 % loss both ways: the guest measures the loss, the host sends it
	// parity, and most of what gets lost is made again without a round trip of asking. Counted over
	// eight seconds: a frame given up on now and then (more often on a busy machine) costs about a
	// second and a half of pictures until the key frame is there, half of three seconds.
	LongWayResult r = StreamLongWay(150, 0.05, 8, 4242);
	PrintLongWay(150, 0.05, r);
	CHECK(r.parity_recovered > 0);
	CHECK(r.delivered * 2 >= r.pushed);
	// An app before 0.8.3 never says it can use parity: it gets none (only the second copies)
	LongWayResult old = StreamLongWay(150, 0.05, 3, 4242, kAbilityBigRooms);
	PrintLongWay(150, 0.05, old);
	CHECK(old.parity_recovered == 0);
	CHECK(old.delivered > 0);

	// The whole table (about five minutes): COPLAY_LONG_WAY=1 coplay-tests net_video_over_a_long
	if(!std::getenv("COPLAY_LONG_WAY"))
		return;
	std::printf("    near and far, a line that loses a lot (0.8.3, then an older app):\n");
	for(uint32_t one_way_ms : { 10u, 100u })
	{
		for(double loss : { 0.05, 0.10, 0.20 })
		{
			PrintLongWay(one_way_ms, loss, StreamLongWay(one_way_ms, loss, 8, 4242));
			PrintLongWay(one_way_ms, loss, StreamLongWay(one_way_ms, loss, 8, 4242, kAbilityBigRooms));
		}
	}
	const double losses[] = { 0.0, 0.02, 0.05, 0.10 };
	std::printf("    a guest that makes lost fragments from parity (0.8.3):\n");
	for(double loss : losses)
		PrintLongWay(150, loss, StreamLongWay(150, loss, 5, 4242));
	std::printf("    a guest that cannot (an older app):\n");
	for(double loss : losses)
		PrintLongWay(150, loss, StreamLongWay(150, loss, 5, 4242, kAbilityBigRooms));
}

TEST(elapsed_time_never_wraps)
{
	CHECK(ElapsedMs(1500, 1000) == 500);
	CHECK(ElapsedMs(1000, 1000) == 0);
	// "then" is newer than "now": the two were read by different threads. A plain
	// subtraction would give 2^64 - 1 here, and every timeout would count as over.
	CHECK(ElapsedMs(1000, 1001) == 0);
	CHECK(ElapsedMs(0, UINT64_MAX) == 0);
}

TEST(net_video_recovers_from_a_blackout)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));
	for(int i = 0; i < 30; i++)
	{
		console.PushFrame();
		SleepMs(2);
	}
	CHECK(WaitFor([&] { return g.FrameCount() == 30; }, 2000));

	// Frames two milliseconds apart for a stretch of time. By the clock, not by a number of
	// frames: where a 2 ms sleep takes several times as long (a busy or virtual machine), a
	// count would stretch the blackout below past the 1.5 s after which this guest gives the
	// host up, and the test would be about a lost host instead of a recovery.
	auto push_frames_for = [&](int ms) {
		auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
		while(std::chrono::steady_clock::now() < end)
		{
			console.PushFrame();
			SleepMs(2);
		}
	};

	// half a second during which nothing arrives: far more than can be retransmitted
	int requests_before = h.keyframe_requests;
	h.host->SetSimulatedLoss(1.0);
	push_frames_for(500);
	h.host->SetSimulatedLoss(0.0);
	push_frames_for(400);
	// the guest asked for a key frame, got one and is showing the latest frames again
	CHECK(h.keyframe_requests > requests_before);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(g.mutex);
		return !g.frames.empty() && g.frames.back().data == console.sent[console.count];
	}, 3000));
	CheckDecodable(g, console);
	CHECK(g.client->Stats().video.frames_dropped > 0);
	CHECK(g.disconnects == 0);
}

TEST(net_switching_video_off_and_on)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));
	for(int i = 0; i < 20; i++)
	{
		console.PushFrame();
		SleepMs(2);
	}
	CHECK(WaitFor([&] { return g.FrameCount() == 20; }, 2000));

	// controller only
	g.client->SetWant(0);
	CHECK(WaitFor([&] { return !h.host->AnyGuestWantsVideo(); }, 1000));
	for(int i = 0; i < 20; i++)
	{
		console.PushFrame();
		SleepMs(2);
	}
	SleepMs(100);
	CHECK(g.FrameCount() == 20);

	// video back on: starts again with a key frame
	int requests_before = h.keyframe_requests;
	g.client->SetWant(kWantAll);
	CHECK(WaitFor([&] { return h.keyframe_requests > requests_before; }, 1000));
	for(int i = 0; i < 20; i++)
	{
		console.PushFrame();
		SleepMs(2);
	}
	CHECK(WaitFor([&] { return g.FrameCount() == 40; }, 2000));
	{
		std::lock_guard<std::mutex> lock(g.mutex);
		CHECK(g.frames.size() > 20 && g.frames[20].key);
	}
	CheckDecodable(g, console);
}

TEST(net_kick_host_end_and_timeout)
{
	TestHost h;
	TestGuest kicked(h.MakeInvite(), "Kicked", 0);
	TestGuest stays(h.MakeInvite(), "Stays", 0);
	CHECK(kicked.Connect());
	CHECK(stays.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	h.host->KickGuest(1);
	CHECK(WaitFor([&] { return kicked.disconnects == 1; }, 1000));
	CHECK(kicked.reason == DisconnectReason::Kicked);
	CHECK(h.host->Guests().size() == 1);
	// a kicked guest's packets no longer do anything
	kicked.client->SetInput(Pad(kButtonCross));
	SleepMs(100);
	CHECK(h.host->MixedInput().buttons == 0);

	h.host->Stop();
	CHECK(WaitFor([&] { return stays.disconnects == 1; }, 1000));
	CHECK(stays.reason == DisconnectReason::HostEnded);

	// a host that disappears without a word is noticed through the timeout (1.5 s in tests)
	TestHost h2;
	TestGuest g(h2.MakeInvite(), "Friend", 0);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h2.host->Guests().size() == 1; }, 2000));
	h2.host->SetSimulatedLoss(1.0);
	CHECK(WaitFor([&] { return g.disconnects == 1; }, 4000));
	CHECK(g.reason == DisconnectReason::Timeout);
}

static std::vector<uint8_t> FakeImage(size_t size, uint32_t seed)
{
	std::vector<uint8_t> out(size);
	std::mt19937 rng(seed);
	for(auto &b : out)
		b = static_cast<uint8_t>(rng());
	return out;
}

TEST(blob_store)
{
	auto image = FakeImage(kBlobChunkSize * 3 + 100, 1);
	BlobRef ref = MakeBlobRef(image);
	CHECK(ref.Valid() && ref.size == image.size());
	CHECK(MakeBlobRef(FakeImage(100, 2)) != ref);
	CHECK(!MakeBlobRef({}).Valid());
	CHECK(!MakeBlobRef(FakeImage(kMaxAvatarSize + 1, 3)).Valid());
	CHECK(MakeBlobRef(FakeImage(kMaxAvatarSize, 3)).Valid());
	CHECK(BlobChunkCount(image.size()) == 4);

	BlobStore sender, receiver;
	CHECK(sender.Put(image) == ref);
	CHECK(sender.Has(ref) && !receiver.Has(ref));

	receiver.Want(ref);
	std::vector<BlobStore::Request> requests;
	receiver.Poll(1000, requests, 2);
	CHECK(requests.size() == 2 && requests[0].index == 0 && requests[1].index == 1);
	receiver.Poll(1001, requests, 8);
	CHECK(requests.size() == 2 && requests[0].index == 2 && requests[1].index == 3); // 0 and 1 were just asked for
	receiver.Poll(1100, requests, 8);
	CHECK(requests.empty());
	receiver.Poll(1300, requests, 8);
	CHECK(requests.size() == 4); // no answers: ask again

	auto deliver = [&](uint16_t index, BlobStore &to) {
		std::vector<uint8_t> payload;
		CHECK(BuildBlobChunk(ref.hash, image, index, payload));
		CHECK(payload.size() <= kMaxPayload);
		ByteReader r(payload.data(), payload.size());
		BlobChunkHeader h;
		CHECK(ReadBlobChunkHeader(r, h));
		return to.OnChunk(h, r.cursor(), r.remaining());
	};
	CHECK(!deliver(3, receiver));
	CHECK(!deliver(3, receiver)); // duplicate
	CHECK(!deliver(0, receiver));
	CHECK(!deliver(2, receiver));
	CHECK(!receiver.Has(ref));
	CHECK(deliver(1, receiver));
	CHECK(receiver.Has(ref));
	CHECK(*receiver.Get(ref.hash) == image);
	receiver.Poll(5000, requests, 8);
	CHECK(requests.empty());
	std::vector<uint8_t> payload;
	CHECK(!BuildBlobChunk(ref.hash, image, 4, payload));

	// Chunks nobody asked for are not stored
	BlobStore stranger;
	CHECK(!deliver(0, stranger));
	CHECK(!stranger.Wanted(ref.hash));

	// Data that does not match the announced hash is thrown away
	BlobStore fooled;
	auto other = FakeImage(image.size(), 99);
	fooled.Want(ref);
	for(uint16_t i = 0; i < 4; i++)
	{
		std::vector<uint8_t> p;
		BuildBlobChunk(ref.hash, other, i, p);
		ByteReader r(p.data(), p.size());
		BlobChunkHeader h;
		ReadBlobChunkHeader(r, h);
		CHECK(!fooled.OnChunk(h, r.cursor(), r.remaining()));
	}
	CHECK(!fooled.Has(ref));
	CHECK(!fooled.Get(ref.hash));
}

/** A JPEG's start: its application data, its tables, then its frame of w x h (progressive: SOF2) and `scans` passes. */
static std::vector<uint8_t> JpegFile(uint16_t w, uint16_t h, bool progressive, int scans, size_t app = 14)
{
	std::vector<uint8_t> d = { 0xff, 0xd8, 0xff, 0xe0, static_cast<uint8_t>((app + 2) >> 8), static_cast<uint8_t>(app + 2) };
	d.insert(d.end(), app, 'J');
	d.insert(d.end(), { 0xff, 0xff, 0xdb, 0, 67 }); // with a byte of filling, as is allowed
	d.insert(d.end(), 65, 1);
	d.insert(d.end(), { 0xff, static_cast<uint8_t>(progressive ? 0xc2 : 0xc0), 0, 11, 8, static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h),
		static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w), 1, 1, 0x11, 0 });
	for(int i = 0; i < scans; i++)
		d.insert(d.end(), { 0xff, 0xda, 0, 8, 1, 1, 0, 0, 0, 0, 0x55, 0xff, 0, 0x55 });
	d.insert(d.end(), { 0xff, 0xd9 });
	return d;
}

static std::vector<uint8_t> PngFile(uint32_t w, uint32_t h)
{
	std::vector<uint8_t> d = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };
	for(uint32_t v : { w, h })
		d.insert(d.end(), { static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v) });
	d.insert(d.end(), { 1, 0, 0, 0, 0, 1, 2, 3, 4 });
	return d;
}

/** kind: ' ' lossy, 'L' lossless, 'X' extended. */
static std::vector<uint8_t> WebpFile(char kind, uint32_t w, uint32_t h)
{
	std::vector<uint8_t> d = { 'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', static_cast<uint8_t>(kind), 20, 0, 0, 0 };
	auto low = [&](uint32_t v, int bytes) {
		for(int i = 0; i < bytes; i++)
			d.push_back(static_cast<uint8_t>(v >> (8 * i)));
	};
	if(kind == ' ')
	{
		d.insert(d.end(), { 0x30, 1, 0, 0x9d, 1, 0x2a });
		low(w, 2);
		low(h, 2);
	}
	else if(kind == 'L')
	{
		d.push_back(0x2f);
		low((w - 1) | (h - 1) << 14, 4);
	}
	else
	{
		low(0, 4);
		low(w - 1, 3);
		low(h - 1, 3);
	}
	d.insert(d.end(), 12, 0);
	return d;
}

TEST(image_check_reads_the_size_before_anything_decodes_it)
{
	auto sane = [](const std::vector<uint8_t> &d, uint32_t most = kMaxImageSide) { return IsSaneImage(d.data(), d.size(), most); };
	auto is = [](const std::vector<uint8_t> &d, ImageFormat format, uint32_t w, uint32_t h) {
		const ImageHead head = ReadImageHead(d.data(), d.size());
		return head.format == format && head.width == w && head.height == h;
	};
	// Each format says its size
	CHECK(is(JpegFile(256, 200, false, 1), ImageFormat::Jpeg, 256, 200));
	CHECK(is(JpegFile(640, 360, true, 10), ImageFormat::Jpeg, 640, 360));
	CHECK(is(PngFile(160, 90), ImageFormat::Png, 160, 90));
	CHECK(is(WebpFile(' ', 300, 200), ImageFormat::Webp, 300, 200));
	CHECK(is(WebpFile('L', 300, 1000), ImageFormat::Webp, 300, 1000));
	CHECK(is(WebpFile('X', 70000, 200), ImageFormat::Webp, 70000, 200));
	// What the apps and the page send, and as large as it may be
	CHECK(sane(JpegFile(256, 256, false, 1)) && sane(JpegFile(400, 225, false, 3)) && sane(JpegFile(640, 360, true, 10)));
	CHECK(sane(JpegFile(kMaxImageSide, kMaxImageSide, false, 1)) && !sane(JpegFile(kMaxImageSide + 1, 8, false, 1)));
	CHECK(sane(JpegFile(1920, 1080, false, 1), kMaxCamSide) && !sane(JpegFile(1920, 1080, false, 1)));
	for(char kind : { ' ', 'L', 'X' })
		CHECK(sane(WebpFile(kind, 512, 512)) && !sane(WebpFile(kind, 512, 12000)) && !sane(WebpFile(kind, 12000, 512)));
	// Too large in one direction or both, and one of no size
	CHECK(sane(PngFile(1, 1)) && !sane(PngFile(12000, 12000)) && !sane(PngFile(1, 0x7fffffff)) && !sane(PngFile(0xffffffff, 1)));
	CHECK(!sane(PngFile(0, 5)) && !sane(JpegFile(65535, 65535, true, 1)) && !sane(JpegFile(0, 100, false, 1)) && !sane(WebpFile(' ', 0, 5)));
	// Behind much application data all the same
	CHECK(sane(JpegFile(100, 100, false, 1, 40000)) && !sane(JpegFile(9000, 100, false, 1, 40000)));
	// More passes than any picture has
	CHECK(sane(JpegFile(256, 256, true, kMaxJpegScans)) && !sane(JpegFile(256, 256, true, kMaxJpegScans + 1)));
	// Another picture inside or behind the first: no larger than one alone may be
	auto with = [](std::vector<uint8_t> d, const std::vector<uint8_t> &more) {
		d.insert(d.end(), more.begin(), more.end());
		return d;
	};
	CHECK(sane(with(JpegFile(256, 256, false, 1), JpegFile(128, 128, false, 1))));
	CHECK(!sane(with(JpegFile(256, 256, false, 1), JpegFile(12000, 12000, false, 1))));
	// Cut off before its size: not one byte beyond the end is read (each copy ends where the file does)
	for(const auto &whole : { JpegFile(200, 100, false, 0), PngFile(200, 100), WebpFile(' ', 200, 100), WebpFile('L', 200, 100), WebpFile('X', 200, 100) })
	{
		size_t told = 0;
		for(size_t n = 0; n <= whole.size(); n++)
		{
			const std::vector<uint8_t> cut(whole.begin(), whole.begin() + static_cast<long>(n));
			const ImageHead head = ReadImageHead(cut.data(), cut.size());
			if(head.format == ImageFormat::None)
				CHECK(told == 0 && !sane(cut));
			else
			{
				told++;
				CHECK(head.width == 200 && head.height == 100);
			}
		}
		CHECK(told > 0 && told < whole.size() - 8);
	}
	// Anything else is no picture
	auto text = [](const char *t) { return std::vector<uint8_t>(t, t + std::strlen(t)); };
	for(const char *t : { "<svg xmlns='http://www.w3.org/2000/svg' width='9' height='9'/>", "<?xml version='1.0'?><svg/>",
			"GIF89a\x01\x01\x01\x01 and more bytes than a head has", "BM and thirty more bytes of a bitmap file", "PSKN", "RIFF1234WEBPVP8Z and thirty more bytes", "" })
		CHECK(!sane(text(t)));
	CHECK(!sane({ 0xff, 0xd8, 0xff, 0xd9 }) && !sane({ 0xff, 0xd8, 0xff, 0xe0, 0, 0, 0, 0, 0, 0 }) && !IsSaneImage(nullptr, 0));
}

TEST(blob_store_keeps_a_picture_only_if_it_is_one)
{
	auto fetch = [](BlobStore &to, const std::vector<uint8_t> &data) {
		std::vector<BlobStore::Request> requests;
		to.Poll(1000, requests, 64);
		bool complete = false;
		for(const BlobStore::Request &q : requests)
		{
			std::vector<uint8_t> payload;
			CHECK(BuildBlobChunk(q.hash, data, q.index, payload));
			ByteReader r(payload.data(), payload.size());
			BlobChunkHeader h;
			ReadBlobChunkHeader(r, h);
			complete = to.OnChunk(h, r.cursor(), r.remaining()) || complete;
		}
		return complete;
	};
	const auto good = JpegFile(256, 256, false, 1), huge = PngFile(12000, 12000);
	const BlobRef good_ref = MakeBlobRef(good), huge_ref = MakeBlobRef(huge);
	BlobStore s;
	s.WantPicture(good_ref);
	CHECK(fetch(s, good) && s.HasPicture(good_ref) && s.Get(good_ref.hash) && *s.Get(good_ref.hash) == good);
	// One of an absurd size never gets complete, and nobody is asked for it again
	s.WantPicture(huge_ref);
	CHECK(s.Wanted(huge_ref.hash) && !fetch(s, huge));
	CHECK(!s.Has(huge_ref) && !s.HasPicture(huge_ref) && !s.Get(huge_ref.hash));
	s.WantPicture(huge_ref);
	s.Want(huge_ref);
	CHECK(!s.Wanted(huge_ref.hash));
	s.Forget(huge_ref.hash);
	s.Want(huge_ref);
	CHECK(s.Wanted(huge_ref.hash));
	// Asked for as something else first: a picture as soon as one player names it as one
	s.WantPicture(huge_ref);
	CHECK(!fetch(s, huge) && !s.Get(huge_ref.hash));
	// Data that is no picture and is not wanted as one comes as before
	BlobStore other;
	other.Want(huge_ref);
	CHECK(fetch(other, huge) && other.Has(huge_ref) && !other.HasPicture(huge_ref));
	// Our own as well, until it is forgotten; and data here before that is no picture stays none
	CHECK(other.Put(good) == good_ref && other.HasPicture(good_ref));
	other.Forget(good_ref.hash);
	CHECK(!other.HasPicture(good_ref));
	other.WantPicture(huge_ref);
	CHECK(other.Has(huge_ref) && !other.HasPicture(huge_ref));
}

TEST(blob_store_reads_a_picture_once_however_often_it_is_asked_for)
{
	// Every guest's state asks for every player's picture, many times a second: that must not take longer
	// for one that is slow to read
	auto slow = JpegFile(256, 256, false, 1);
	slow.resize(kMaxAvatarSize, 0xff);
	BlobStore s;
	const BlobRef ref = s.Put(slow);
	const uint64_t start = NowMs();
	int there = 0;
	for(int i = 0; i < 10000; i++)
		there += s.HasPicture(ref);
	CHECK(there == 10000);
	CHECK(NowMs() - start < 1000); // read each time, it takes several seconds
}

TEST(inputs_snapshot_round_trip)
{
	InputsSnapshot s;
	s.seq = 9;
	for(uint8_t i = 0; i <= kMaxGuests; i++)
	{
		PadState pad = Pad(kButtonCross << i, static_cast<int16_t>(-1000 * i), 77, i, static_cast<uint8_t>(255 - i));
		pad.right_y = -32768;
		pad.gyro[0] = 3.0f; // not part of a snapshot
		s.players.push_back(ToPlayerInput(i, pad));
	}
	s.combined = ToPlayerInput(0, Pad(kButtonPs, 5, 6, 7, 8));
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteInputs(w, s);
	CHECK(buf.size() <= kMaxPayload);
	InputsSnapshot t;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadInputs(r, t));
	CHECK(t.seq == 9 && t.SameInputs(s));
	CHECK(t.players.size() == kMaxGuests + 1 && t.players[3].slot == 3 && t.players[3].right_y == -32768);
	CHECK(t.combined.buttons == kButtonPs && t.combined.r2 == 8);
	ByteReader cut(buf.data(), buf.size() - 1);
	CHECK(!ReadInputs(cut, t));
}

TEST(net_everyone_sees_what_everyone_presses)
{
	TestHost h;
	TestGuest watcher(h.MakeInvite(), "Watcher", kWantInputs);
	TestGuest player(h.MakeInvite(), "Player", 0);
	CHECK(watcher.Connect());
	CHECK(player.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	h.host->SetLocalInput(Pad(kButtonSquare));
	player.client->SetInput(Pad(kButtonCross, 12000, -3000, 0, 99));

	auto last = [&](InputsSnapshot &out) {
		std::lock_guard<std::mutex> lock(watcher.mutex);
		if(watcher.inputs.empty())
			return false;
		out = watcher.inputs.back();
		return true;
	};
	CHECK(WaitFor([&] {
		InputsSnapshot s;
		return last(s) && s.players.size() == 3 && s.players[2].buttons == kButtonCross && s.players[0].buttons == kButtonSquare;
	}, 2000));
	InputsSnapshot s;
	CHECK(last(s));
	if(s.players.size() == 3)
	{
		CHECK(s.players[0].slot == 0 && s.players[1].slot == 1 && s.players[2].slot == 2);
		CHECK(s.players[1].buttons == 0); // the watcher itself presses nothing
		CHECK(s.players[2].left_x == 12000 && s.players[2].left_y == -3000 && s.players[2].r2 == 99);
		CHECK(s.combined.buttons == (kButtonSquare | kButtonCross) && s.combined.left_x == 12000);
	}

	// A player who may not control still shows what they press; the console just does not get it
	h.host->SetGuestCanControl(2, false);
	CHECK(WaitFor([&] {
		InputsSnapshot t;
		return last(t) && t.combined.buttons == kButtonSquare && t.players.size() == 3 && t.players[2].buttons == kButtonCross;
	}, 2000));

	// The host has the same view without asking anybody
	InputsSnapshot own = h.host->Inputs();
	CHECK(own.players.size() == 3 && own.players[2].buttons == kButtonCross && own.combined.buttons == kButtonSquare);

	// Guests that did not ask for it are not sent any
	{
		std::lock_guard<std::mutex> lock(player.mutex);
		CHECK(player.inputs.empty());
	}
}

TEST(net_pictures_reach_everyone)
{
	auto host_image = AsJpeg(FakeImage(9000, 1));
	auto alice_image = AsJpeg(FakeImage(20000, 2));
	auto bob_image = AsJpeg(FakeImage(kMaxAvatarSize, 3));
	TestHost h(4, host_image);
	h.host->SetSimulatedLoss(0.1, 5); // chunks get lost and are asked for again

	TestGuest alice(h.MakeInvite(), "Alice", 0, 3000, alice_image);
	alice.client->SetSimulatedLoss(0.1, 6);
	CHECK(alice.Connect());

	BlobRef host_ref = MakeBlobRef(host_image), alice_ref = MakeBlobRef(alice_image), bob_ref = MakeBlobRef(bob_image);
	CHECK(h.host->OwnAvatar() == host_ref);
	CHECK(alice.client->OwnAvatar() == alice_ref);

	// Alice gets the host's picture, the host gets Alice's
	CHECK(WaitFor([&] { return alice.client->Avatar(host_ref.hash) != nullptr; }, 5000));
	CHECK(WaitFor([&] { return h.host->Avatar(alice_ref.hash) != nullptr; }, 5000));
	if(alice.client->Avatar(host_ref.hash))
		CHECK(*alice.client->Avatar(host_ref.hash) == host_image);
	if(h.host->Avatar(alice_ref.hash))
		CHECK(*h.host->Avatar(alice_ref.hash) == alice_image);
	CHECK(WaitFor([&] {
		auto guests = h.host->Guests();
		return guests.size() == 1 && guests[0].avatar == alice_ref;
	}, 2000));

	// Bob joins later and gets both, Alice gets Bob's through the host
	TestGuest bob(h.MakeInvite(), "Bob", 0, 3000, bob_image);
	CHECK(bob.Connect());
	CHECK(WaitFor([&] {
		return bob.client->Avatar(host_ref.hash) && bob.client->Avatar(alice_ref.hash) && alice.client->Avatar(bob_ref.hash);
	}, 8000));
	if(alice.client->Avatar(bob_ref.hash))
		CHECK(*alice.client->Avatar(bob_ref.hash) == bob_image);
	if(bob.client->Avatar(alice_ref.hash))
		CHECK(*bob.client->Avatar(alice_ref.hash) == alice_image);
	{
		std::lock_guard<std::mutex> lock(alice.mutex);
		CHECK(alice.avatars.size() == 2); // told once per picture
	}

	// The roster says whose picture is whose
	SessionState state = bob.LastState();
	CHECK(state.participants.size() == 3);
	if(state.participants.size() == 3)
	{
		CHECK(state.participants[0].avatar == host_ref);
		CHECK(state.participants[1].avatar == alice_ref);
		CHECK(state.participants[2].avatar == bob_ref);
	}

	// A player without a picture simply has none
	TestGuest carl(h.MakeInvite(), "Carl", 0);
	CHECK(carl.Connect());
	CHECK(WaitFor([&] { return carl.LastState().participants.size() == 4; }, 2000));
	CHECK(!carl.LastState().participants[3].avatar.Valid());
	CHECK(!carl.client->OwnAvatar().Valid());
}

TEST(net_only_sane_pictures_reach_an_app)
{
	// Pictures of an absurd size, and files that are no pictures: neither the host's app nor another
	// player's hears of them
	const auto huge = PngFile(12000, 12000);
	const std::string svg_text = "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'></svg>";
	const std::vector<uint8_t> svg(svg_text.begin(), svg_text.end());
	const auto good = AsJpeg(FakeImage(3000, 8), 256, 256);
	TestHost h;
	h.host->SetGuestsPlayMusic(true);
	TestGuest mal(h.MakeInvite(), "Mal", kWantAll | kWantMusic | kWantCams, 3000, huge);
	TestGuest sven(h.MakeInvite(), "Sven", kWantAll | kWantMusic | kWantCams, 3000, svg);
	TestGuest ann(h.MakeInvite(), "Ann", kWantAll | kWantMusic | kWantCams, 3000, good);
	CHECK(mal.Connect() && sven.Connect() && ann.Connect());
	auto avatar_of = [](const SessionState &s, const std::string &name) {
		for(const Participant &p : s.participants)
			if(p.name == name)
				return p.avatar;
		return BlobRef();
	};
	CHECK(WaitFor([&] { return avatar_of(mal.LastState(), "Ann") == MakeBlobRef(good) && mal.client->Avatar(MakeBlobRef(good).hash); }, 5000));
	// The files came to the host long ago (they are smaller than Ann's), and stay there
	CHECK(WaitFor([&] { return h.host->Avatar(MakeBlobRef(huge).hash) && h.host->Avatar(MakeBlobRef(svg).hash); }, 3000));
	for(const GuestInfo &g : h.host->Guests())
		CHECK(g.avatar.Valid() == (g.name == "Ann"));
	CHECK(!avatar_of(ann.LastState(), "Mal").Valid() && !avatar_of(ann.LastState(), "Sven").Valid());

	// Webcam: the frame in between is dropped, for the host and for the others
	const std::vector<uint8_t> frame = AsJpeg(FakeImage(5000, 1)), wide = AsJpeg(FakeImage(5000, 2), 16000, 16000);
	const uint8_t slot = mal.client->Welcome().slot;
	mal.client->SetMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(ann, slot) & kMediaCamera) != 0; }, 3000));
	mal.client->SendCamFrame(huge.data(), huge.size());
	mal.client->SendCamFrame(wide.data(), wide.size());
	mal.client->SendCamFrame(svg.data(), svg.size());
	mal.client->SendCamFrame(frame.data(), frame.size());
	CHECK(WaitFor([&] { return ann.CamCount(slot) > 0; }, 3000));
	SleepMs(100);
	{
		std::lock_guard<std::mutex> lock(ann.mutex);
		CHECK(ann.cams.size() == 1 && ann.cams[0].second == frame);
	}
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.cams.size() == 1 && h.cams[0].second == frame);
	}

	// The picture of a link preview: the message comes, its picture never does
	ChatEmbed embed;
	embed.url = "https://example.com/a";
	embed.title = "A page";
	mal.client->SendChat("huge", embed, huge);
	mal.client->SendChat("svg", embed, svg);
	mal.client->SendChat("good", embed, good);
	CHECK(WaitFor([&] { return ann.Chats().size() == 3 && ann.client->ChatImage(MakeBlobRef(good).hash); }, 4000));
	SleepMs(300);
	CHECK(!ann.client->ChatImage(MakeBlobRef(huge).hash) && !ann.client->ChatImage(MakeBlobRef(svg).hash));
	CHECK(!h.host->ChatImage(MakeBlobRef(huge).hash) && !h.host->ChatImage(MakeBlobRef(svg).hash));
	{
		std::lock_guard<std::mutex> lock(ann.mutex);
		CHECK(ann.chat_images.size() == 1);
	}

	// A guest's music with such a cover plays without one
	MusicNow mine;
	mine.kind = kMusicFiles;
	mine.playing = true;
	mine.title = "Loud";
	mine.cover = mal.client->SetMusicCover(PngFile(12000, 9000));
	CHECK(mine.cover.Valid());
	mal.client->SendMusicNowUp(mine);
	auto last = [](TestGuest &g) {
		std::lock_guard<std::mutex> lock(g.mutex);
		return g.music_now.empty() ? MusicNow() : g.music_now.back();
	};
	CHECK(WaitFor([&] { return last(ann).title == "Loud"; }, 3000));
	CHECK(WaitFor([&] { return h.host->Avatar(mine.cover.hash) != nullptr; }, 3000));
	SleepMs(100);
	mal.client->SendMusicNowUp(mine);
	SleepMs(300);
	CHECK(last(ann).title == "Loud" && !last(ann).cover.Valid());

	// The guest's side looks at them as well, whichever host they come from, also where the same file is
	// named as something else too (here as the list of songs)
	TestHost bad(4, huge);
	TestGuest eve(bad.MakeInvite(), "Eve", kWantAll | kWantMusic | kWantCams);
	CHECK(eve.Connect());
	CHECK(WaitFor([&] { return avatar_of(eve.LastState(), "Host") == MakeBlobRef(huge); }, 3000));
	bad.host->SetLocalMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(eve, 0) & kMediaCamera) != 0; }, 3000));
	bad.host->SetMusicNow(mine, svg);
	bad.host->SetMusicList(huge);
	bad.host->SendChat("", embed, huge);
	bad.host->PushCamFrame(wide.data(), wide.size());
	bad.host->PushCamFrame(frame.data(), frame.size());
	CHECK(WaitFor([&] { return eve.CamCount(0) == 1 && last(eve).title == "Loud" && eve.Chats().size() == 1; }, 3000));
	SleepMs(500);
	CHECK(!eve.client->Avatar(MakeBlobRef(huge).hash) && !eve.client->Avatar(MakeBlobRef(svg).hash) && !eve.client->ChatImage(MakeBlobRef(huge).hash));
	std::lock_guard<std::mutex> lock(eve.mutex);
	CHECK(eve.avatars.empty() && eve.music_covers.empty() && eve.chat_images.empty() && eve.cams.size() == 1);
}

TEST(net_battery_levels_reach_everyone)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "Alice", 0);
	TestGuest b(h.MakeInvite(), "Bob", 0);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return b.LastState().participants.size() == 3; }, 2000));
	// nobody said anything yet
	for(const Participant &p : b.LastState().participants)
		CHECK(p.battery == kBatteryUnknown);

	h.host->SetBattery(kBatteryWired);
	a.client->SetBattery(37);
	CHECK(WaitFor([&] {
		SessionState s = b.LastState();
		return s.participants.size() == 3 && s.participants[0].battery == kBatteryWired && s.participants[1].battery == 37;
	}, 2000));
	CHECK(b.LastState().participants[2].battery == kBatteryUnknown);
	auto guests = h.host->Guests();
	CHECK(guests.size() == 2 && guests[0].battery == 37);

	// it drains
	a.client->SetBattery(12);
	CHECK(WaitFor([&] { return b.LastState().participants[1].battery == 12; }, 2000));
}

TEST(net_player_who_joins_again_gets_the_same_place)
{
	TestHost h;
	const uint64_t alice_id = 0x1122334455667788ull;
	auto alice = std::make_unique<TestGuest>(h.MakeInvite(), "Alice", 0, 3000, std::vector<uint8_t>(), alice_id);
	TestGuest bob(h.MakeInvite(), "Bob", 0, 3000, std::vector<uint8_t>(), 42);
	CHECK(alice->Connect());
	CHECK(bob.Connect());
	CHECK(alice->client->Welcome().slot == 1 && bob.client->Welcome().slot == 2);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	// Alice's connection breaks: nothing she sends arrives, and she does not say goodbye
	alice->client->SetInput(Pad(kButtonCross));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonCross; }, 1000));
	alice->client->SetSimulatedLoss(1.0);

	// She joins again right away. The host still has her old connection, which
	// would only time out after seconds; she must not show up twice.
	TestGuest again(h.MakeInvite(), "Alice", 0, 3000, std::vector<uint8_t>(), alice_id);
	CHECK(again.Connect());
	CHECK(again.client->Welcome().slot == 1);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 1000));
	auto guests = h.host->Guests();
	CHECK(guests.size() == 2);
	if(guests.size() == 2)
		CHECK(guests[0].slot == 1 && guests[0].name == "Alice" && guests[1].slot == 2);
	// and the button the broken connection was holding is released
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == 0; }, 1000));
	CHECK(WaitFor([&] { return bob.LastState().participants.size() == 3; }, 1000));

	// Somebody else (another id, or none) gets a place of their own
	TestGuest carl(h.MakeInvite(), "Carl", 0);
	CHECK(carl.Connect());
	CHECK(carl.client->Welcome().slot == 3);
	alice.reset();
}

TEST(net_host_says_when_it_is_coming_back)
{
	TestHost h;
	TestGuest g(h.MakeInvite(), "Friend", 0);
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	uint16_t port = h.host->Port();

	// The host lost its console and will share again once it has it back
	h.host->StopForReconnect();
	CHECK(WaitFor([&] { return g.disconnects == 1; }, 1000));
	CHECK(g.reason == DisconnectReason::HostReconnecting);

	// It comes back on the same port with the same invite, and the guest can join again
	HostConfig config = h.config;
	config.port = port;
	Host back(config, HostCallbacks());
	std::string error;
	CHECK(back.Start(&error));
	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = port;
	invite.secret = config.secret;
	TestGuest again(invite, "Friend", 0);
	CHECK(again.Connect());
	CHECK(WaitFor([&] { return back.Guests().size() == 1; }, 2000));
}

TEST(net_the_room_that_follows_remembers_its_players)
{
	// The host shares another source and the room stays: a new Host on the same port, told what the
	// one before remembered (Memory(), Remember()), as the desktop's source switch does it
	TestHost h;
	TestGuest alice(h.MakeInvite(), "Alice", 0, 3000, std::vector<uint8_t>(), 0x1111);
	TestGuest bob(h.MakeInvite(), "Bob", 0, 3000, std::vector<uint8_t>(), 0x2222);
	CHECK(alice.Connect());
	CHECK(bob.Connect());
	CHECK(alice.client->Welcome().slot == 1 && bob.client->Welcome().slot == 2);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	// The host makes Bob watch, and closes the room
	h.host->SetGuestCanControl(2, false);
	h.host->SetLocked(true);
	const HostMemory memory = h.host->Memory();
	CHECK(memory.admitted.count(0x1111) == 1 && memory.admitted.count(0x2222) == 1);
	CHECK(memory.places.size() == 2 && memory.places.at(0x2222) == 2);
	CHECK(memory.control.count(0x2222) == 1 && !memory.control.at(0x2222));
	const uint16_t port = h.host->Port();
	h.host->StopForReconnect();
	CHECK(WaitFor([&] { return alice.disconnects == 1 && bob.disconnects == 1; }, 1000));

	HostConfig config = h.config;
	config.port = port;
	Host next(config, HostCallbacks());
	next.Remember(memory);
	next.SetLocked(true);
	std::string error;
	CHECK(next.Start(&error));
	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = port;
	invite.secret = config.secret;
	// Bob is back first, and still in his place, still watching; then Alice in hers
	TestGuest bob_again(invite, "Bob", 0, 3000, std::vector<uint8_t>(), 0x2222);
	CHECK(bob_again.Connect());
	CHECK(bob_again.client->Welcome().slot == 2);
	TestGuest alice_again(invite, "Alice", 0, 3000, std::vector<uint8_t>(), 0x1111);
	CHECK(alice_again.Connect());
	CHECK(alice_again.client->Welcome().slot == 1);
	CHECK(WaitFor([&] { return next.Guests().size() == 2; }, 2000));
	for(const GuestInfo &g : next.Guests())
		CHECK(g.slot == 2 ? !g.can_control : g.can_control);
	// The room is still closed to anybody new
	TestGuest carl(invite, "Carl", 0, 1500, std::vector<uint8_t>(), 0x3333);
	CHECK(!carl.Connect());
}

TEST(net_a_new_invite_made_while_the_room_waits_is_the_one_that_gets_in)
{
	// The host's console is lost: this room is over, the one that follows not there yet. A new invite made then, in
	// either of them, is the room's as it comes back; who was in needs it, too, and has their place with it
	for(const bool in_the_next : { false, true })
	{
		TestHost h;
		TestGuest ann(h.MakeInvite(), "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
		TestGuest tom(h.MakeInvite(), "Tom", 0, 3000, std::vector<uint8_t>(), 0x2222);
		CHECK(ann.Connect() && tom.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
		const uint8_t place = tom.client->Welcome().slot;
		const HostMemory memory = h.host->Memory();
		HostConfig config = h.config;
		config.port = h.host->Port();
		h.host->StopForReconnect();
		CHECK(WaitFor([&] { return ann.disconnects == 1 && tom.disconnects == 1; }, 1000));

		const Secret fresh = GenerateSecret();
		if(!in_the_next)
		{
			h.host->SetSecret(fresh, NewKeyFor::GuestsInside);
			config.secret = fresh;
		}
		Host next(config, HostCallbacks());
		next.Remember(memory);
		if(in_the_next)
			next.SetSecret(fresh, NewKeyFor::GuestsInside);
		std::string error;
		CHECK(next.Start(&error));
		Invite old_invite = h.MakeInvite(), new_invite;
		old_invite.port = config.port;
		new_invite = old_invite;
		new_invite.secret = fresh;
		TestGuest with_the_old(old_invite, "Ann", 0, 1000, std::vector<uint8_t>(), 0x1111);
		CHECK(!with_the_old.Connect());
		TestGuest with_the_new(new_invite, "Tom", 0, 3000, std::vector<uint8_t>(), 0x2222);
		CHECK(with_the_new.Connect());
		CHECK(with_the_new.client->Welcome().slot == place);
	}
}

TEST(net_replayed_packets_are_ignored)
{
	// A recorded Input packet sent again later must not move the controller
	TestHost h;
	Invite invite = h.MakeInvite();

	// hand-rolled guest so that the raw packets are available
	Secret secret = invite.secret;
	UdpSocket s;
	std::vector<Address> addrs;
	CHECK(Resolve("127.0.0.1", invite.port, addrs, nullptr));
	CHECK(s.OpenFor(addrs[0], nullptr));
	HelloPayload hello;
	RandomBytes(hello.guest_nonce.data(), hello.guest_nonce.size());
	hello.want = 0;
	hello.name = "Raw";
	std::vector<uint8_t> body, packet;
	ByteWriter w(body);
	WriteHello(w, hello);
	CHECK(SealHandshakePacket(DeriveHelloKey(secret), PacketType::Hello, body.data(), body.size(), packet));
	s.SendTo(packet.data(), packet.size(), addrs[0]);
	uint8_t buf[2048];
	Address from;
	int n = s.RecvFrom(buf, sizeof(buf), from, 1000);
	CHECK(n > 0);
	std::vector<uint8_t> payload;
	CHECK(n > 0 && OpenPacket(DeriveWelcomeKey(secret), buf, static_cast<size_t>(n), payload));
	WelcomePayload welcome;
	ByteReader r(payload.data(), payload.size());
	CHECK(ReadWelcome(r, welcome));
	SessionKeys keys = DeriveSessionKeys(secret, hello.guest_nonce, welcome.host_nonce);

	auto input_packet = [&](uint64_t counter, uint32_t seq, uint32_t buttons) {
		std::vector<uint8_t> p, out;
		ByteWriter pw(p);
		pw.U32(seq);
		WritePadState(pw, Pad(buttons));
		SealPacket(keys.guest_to_host, PacketType::Input, welcome.conn_id, counter, p.data(), p.size(), out);
		return out;
	};
	auto press = input_packet(1, 1, kButtonCross);
	auto release = input_packet(2, 2, 0);
	s.SendTo(press.data(), press.size(), addrs[0]);
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonCross; }, 1000));
	s.SendTo(release.data(), release.size(), addrs[0]);
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == 0; }, 1000));

	// the attacker replays the recorded "press"
	for(int i = 0; i < 5; i++)
		s.SendTo(press.data(), press.size(), addrs[0]);
	SleepMs(150);
	CHECK(h.host->MixedInput().buttons == 0);

	// packets sealed for the other direction are not accepted either
	std::vector<uint8_t> p, wrong_dir;
	ByteWriter pw(p);
	pw.U32(3);
	WritePadState(pw, Pad(kButtonCircle));
	SealPacket(keys.host_to_guest, PacketType::Input, welcome.conn_id, 3, p.data(), p.size(), wrong_dir);
	s.SendTo(wrong_dir.data(), wrong_dir.size(), addrs[0]);
	SleepMs(100);
	CHECK(h.host->MixedInput().buttons == 0);

	// and a fresh, valid packet still works
	auto press2 = input_packet(3, 3, kButtonSquare);
	s.SendTo(press2.data(), press2.size(), addrs[0]);
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonSquare; }, 1000));
}

// ---------------------------------------------------------------- voice and webcams

static std::vector<uint8_t> FakePicture(size_t size, uint32_t seed)
{
	std::vector<uint8_t> d(size);
	std::mt19937 rng(seed);
	for(uint8_t &b : d)
		b = static_cast<uint8_t>(rng());
	return AsJpeg(d); // looks like a JPEG from the outside
}

struct CamPieces
{
	std::vector<CamFragmentHeader> headers;
	std::vector<std::vector<uint8_t>> bodies;
};

static CamPieces CutPicture(uint32_t seq, const std::vector<uint8_t> &picture)
{
	CamPieces out;
	std::vector<uint8_t> payload;
	for(uint32_t i = 0; BuildCamFragment(seq, picture.data(), picture.size(), i, payload); i++)
	{
		ByteReader r(payload.data(), payload.size());
		CamFragmentHeader h;
		bool ok = ReadCamFragmentHeader(r, h);
		CHECK(ok);
		out.headers.push_back(h);
		out.bodies.emplace_back(r.cursor(), r.cursor() + r.remaining());
	}
	return out;
}

TEST(cam_fragments)
{
	std::vector<uint8_t> picture = FakePicture(3 * kCamFragmentSize + 17, 1);
	CamPieces p = CutPicture(5, picture);
	CHECK(p.headers.size() == 4);
	CHECK(p.bodies[0].size() == kCamFragmentSize && p.bodies[3].size() == 17);
	CHECK(p.headers[2].frag_index == 2 && p.headers[2].frag_count == 4 && p.headers[2].total_size == picture.size());

	// one fragment exactly, and one byte more
	CHECK(CutPicture(1, FakePicture(kCamFragmentSize, 2)).headers.size() == 1);
	CHECK(CutPicture(1, FakePicture(kCamFragmentSize + 1, 2)).headers.size() == 2);

	// every packet fits a datagram even with the sender's slot in front
	CHECK(1 + kCamFragmentHeaderSize + kCamFragmentSize <= kMaxPayload);
	CHECK(5 + kMaxVoiceFrameSize <= kMaxPayload);

	std::vector<uint8_t> payload;
	CHECK(!BuildCamFragment(1, picture.data(), picture.size(), 4, payload));
	CHECK(!BuildCamFragment(1, picture.data(), 0, 0, payload));
	std::vector<uint8_t> huge(kMaxCamFrameSize + 1);
	CHECK(!BuildCamFragment(1, huge.data(), huge.size(), 0, payload));

	// headers that do not add up are turned down
	CHECK(BuildCamFragment(1, picture.data(), picture.size(), 1, payload));
	for(size_t cut = 0; cut < payload.size(); cut++)
	{
		ByteReader r(payload.data(), cut);
		CamFragmentHeader h;
		CHECK(!ReadCamFragmentHeader(r, h));
	}
	std::vector<uint8_t> bad = payload;
	bad[7] = 9; // frag_count
	{
		ByteReader r(bad.data(), bad.size());
		CamFragmentHeader h;
		CHECK(!ReadCamFragmentHeader(r, h));
	}
}

TEST(cam_assembler)
{
	CamAssembler a;
	std::vector<uint8_t> one = FakePicture(5000, 1);
	std::vector<uint8_t> two = FakePicture(4000, 2);
	std::vector<uint8_t> three = FakePicture(6000, 3);
	CamPieces p1 = CutPicture(1, one);
	CamPieces p2 = CutPicture(2, two);
	CamPieces p3 = CutPicture(3, three);
	uint64_t now = 1000;

	// in any order, complete exactly once
	std::vector<size_t> order = { 3, 0, 4, 1 };
	for(size_t i : order)
		CHECK(!a.OnFragment(p1.headers[i], p1.bodies[i].data(), p1.bodies[i].size(), now));
	CHECK(a.OnFragment(p1.headers[2], p1.bodies[2].data(), p1.bodies[2].size(), now));
	CHECK(a.Frame() == one);
	// a duplicate afterwards does not deliver it again
	CHECK(!a.OnFragment(p1.headers[2], p1.bodies[2].data(), p1.bodies[2].size(), now));

	// picture 2 loses a fragment: picture 3 simply takes over
	CHECK(!a.OnFragment(p2.headers[0], p2.bodies[0].data(), p2.bodies[0].size(), now));
	CHECK(!a.OnFragment(p2.headers[1], p2.bodies[1].data(), p2.bodies[1].size(), now));
	bool done = false;
	for(size_t i = 0; i < p3.headers.size(); i++)
		done = a.OnFragment(p3.headers[i], p3.bodies[i].data(), p3.bodies[i].size(), now);
	CHECK(done);
	CHECK(a.Frame() == three);
	// the rest of picture 2 arriving late changes nothing
	for(size_t i = 2; i < p2.headers.size(); i++)
		CHECK(!a.OnFragment(p2.headers[i], p2.bodies[i].data(), p2.bodies[i].size(), now));
	CHECK(a.Frame() == three);

	// a sender that starts over after a pause is accepted again
	now += 5000;
	done = false;
	for(size_t i = 0; i < p1.headers.size(); i++)
		done = a.OnFragment(p1.headers[i], p1.bodies[i].data(), p1.bodies[i].size(), now);
	CHECK(done);
	CHECK(a.Frame() == one);

	// fragments whose numbers do not fit the picture
	CamFragmentHeader h = p2.headers[0];
	h.frag_index = 9;
	CHECK(!a.OnFragment(h, p2.bodies[0].data(), p2.bodies[0].size(), now));
	h = p2.headers[0];
	h.total_size = 10; // does not hold a full fragment
	CHECK(!a.OnFragment(h, p2.bodies[0].data(), p2.bodies[0].size(), now));
}

TEST(cam_rate)
{
	// About twenty a second, each picture with all its fragments or with none
	CamRate rate;
	uint32_t taken = 0;
	bool whole = true;
	for(uint32_t seq = 1; seq <= 2000; seq++) // 200 a second for ten seconds
	{
		const uint64_t now = 5000 + seq * 5;
		const bool first = rate.Accept(seq, now);
		taken += first;
		for(int i = 0; i < 5; i++)
			whole = whole && rate.Accept(seq, now + static_cast<uint64_t>(i)) == first;
	}
	CHECK(whole);
	CHECK(taken >= 200 && taken <= 211);
	// The apps' fastest, 16 a second: every one, also after a stall that hands over several together
	CamRate steady;
	bool all = true;
	for(uint32_t seq = 1; seq < 200; seq++)
	{
		const uint64_t sent = 5000 + seq * 62;
		const uint64_t came = seq >= 100 && seq < 107 ? 5000 + 107 * 62 : sent;
		all = all && steady.Accept(seq, came);
	}
	CHECK(all);
	// A straggler of an older picture is none; after a second without any the numbers may start over
	CHECK(!steady.Accept(150, 5000 + 200 * 62));
	CHECK(steady.Accept(3, 5000 + 200 * 62 + 1100));
	// Switched off and on again: at once
	CHECK(!steady.Accept(1, 5000 + 200 * 62 + 1200));
	steady.Reset();
	CHECK(steady.Accept(1, 5000 + 200 * 62 + 1200));
}

TEST(voice_sequence)
{
	VoiceSequence v;
	CHECK(v.Accept(10, 100));
	CHECK(!v.Accept(10, 110)); // duplicate
	CHECK(!v.Accept(9, 120));  // late
	CHECK(v.Accept(12, 130));  // 11 was lost
	CHECK(!v.Accept(11, 140));
	// numbering wraps around
	VoiceSequence w;
	CHECK(w.Accept(0xfffffffful, 100));
	CHECK(w.Accept(0, 120));
	CHECK(!w.Accept(0xfffffffful, 130));
	// after a pause the speaker may start over
	CHECK(v.Accept(1, 5000));
	CHECK(v.Accept(2, 5020));
}

TEST(net_media_flags_reach_everyone)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantVoice | kWantCams);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantVoice | kWantCams);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;

	auto media_of = [](TestGuest &g, uint8_t slot) -> int {
		SessionState s = g.LastState();
		for(const Participant &p : s.participants)
		{
			if(p.slot == slot)
				return p.media;
		}
		return -1;
	};

	CHECK(WaitFor([&] { return media_of(b, slot_a) == 0 && media_of(b, 0) == 0; }, 2000));

	a.client->SetMedia(kMediaVoice | kMediaCamera);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == (kMediaVoice | kMediaCamera); }, 2000));
	CHECK(WaitFor([&] { return media_of(a, slot_a) == (kMediaVoice | kMediaCamera); }, 2000));
	{
		std::vector<GuestInfo> guests = h.host->Guests();
		bool found = false;
		for(const GuestInfo &g : guests)
			found = found || (g.slot == slot_a && g.media == (kMediaVoice | kMediaCamera));
		CHECK(found);
	}

	a.client->SetMedia(kMediaVoice | kMediaMuted);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == (kMediaVoice | kMediaMuted); }, 2000));

	// a guest cannot claim what only the host decides
	a.client->SetMedia(0xff);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == kMediaOwnMask; }, 2000));

	h.host->SetLocalMedia(kMediaVoice);
	CHECK(h.host->LocalMedia() == kMediaVoice);
	CHECK(WaitFor([&] { return media_of(a, 0) == kMediaVoice && media_of(b, 0) == kMediaVoice; }, 2000));

	h.host->SetGuestSilenced(slot_a, true);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == (kMediaOwnMask | kMediaSilenced); }, 2000));
	CHECK(WaitFor([&] { return media_of(a, slot_a) == (kMediaOwnMask | kMediaSilenced); }, 2000));
	h.host->SetGuestSilenced(slot_a, false);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == kMediaOwnMask; }, 2000));
}

TEST(net_live_flags_reach_everyone)
{
	// Who streams live, and who asks to be left out of streams: everybody sees both
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantVoice | kWantCams);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantVoice | kWantCams);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;
	uint8_t slot_b = b.client->Welcome().slot;

	auto media_of = [](TestGuest &g, uint8_t slot) -> int {
		SessionState s = g.LastState();
		for(const Participant &p : s.participants)
		{
			if(p.slot == slot)
				return p.media;
		}
		return -1;
	};

	a.client->SetMedia(kMediaVoice | kMediaLive);
	b.client->SetMedia(kMediaNoStreams);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == (kMediaVoice | kMediaLive); }, 2000));
	CHECK(WaitFor([&] { return media_of(a, slot_b) == kMediaNoStreams; }, 2000));

	h.host->SetLocalMedia(kMediaLive | kMediaNoStreams);
	CHECK(WaitFor([&] { return media_of(a, 0) == (kMediaLive | kMediaNoStreams) && media_of(b, 0) == (kMediaLive | kMediaNoStreams); }, 2000));

	// Stopping is seen as well
	a.client->SetMedia(kMediaVoice);
	CHECK(WaitFor([&] { return media_of(b, slot_a) == kMediaVoice; }, 2000));
}

TEST(net_guest_twitch_login_reaches_the_host)
{
	// A guest live on Twitch tells the host its channel, for the public room list
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll);
	CHECK(a.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	auto login = [&]() { auto guests = h.host->Guests(); return guests.empty() ? std::string("?") : guests[0].twitch; };
	CHECK(login().empty());
	a.client->SetTwitch("nova_plays");
	CHECK(WaitFor([&] { return login() == "nova_plays"; }, 2000));
	// Anything but a login is not sent at all
	a.client->SetTwitch("https://example.com/x");
	CHECK(WaitFor([&] { return login().empty(); }, 2000));
	a.client->SetTwitch("nova_plays");
	CHECK(WaitFor([&] { return login() == "nova_plays"; }, 2000));
	a.client->SetTwitch("");
	CHECK(WaitFor([&] { return login().empty(); }, 2000));
	CHECK(ValidTwitchLogin("abc") && !ValidTwitchLogin("ab") && !ValidTwitchLogin("Nova") && !ValidTwitchLogin(std::string(26, 'a')));
}

TEST(net_voice_reaches_everyone_but_the_speaker)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantVoice);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantVoice);
	TestGuest deaf(h.MakeInvite(), "Deaf"); // did not ask for voices
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(deaf.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 3; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;
	uint8_t slot_b = b.client->Welcome().slot;

	for(uint8_t i = 0; i < 40; i++)
	{
		std::vector<uint8_t> frame(60 + i, i);
		a.client->SendVoice(frame.data(), frame.size());
		SleepMs(1);
	}
	CHECK(WaitFor([&] { return b.VoiceCount(slot_a) == 40; }, 2000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.voice.size() == 40;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(b.mutex);
		bool intact = b.voice.size() == 40;
		for(size_t i = 0; intact && i < b.voice.size(); i++)
			intact = b.voice[i].first == slot_a && b.voice[i].second.size() == 60 + i && b.voice[i].second[0] == i;
		CHECK(intact);
	}
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		bool intact = h.voice.size() == 40;
		for(size_t i = 0; intact && i < h.voice.size(); i++)
			intact = h.voice[i].first == slot_a && h.voice[i].second.size() == 60 + i;
		CHECK(intact);
	}

	// the host talks: both hear it under slot 0
	for(uint8_t i = 0; i < 25; i++)
	{
		std::vector<uint8_t> frame(80, static_cast<uint8_t>(100 + i));
		h.host->PushVoice(frame.data(), frame.size());
		SleepMs(1);
	}
	CHECK(WaitFor([&] { return a.VoiceCount(0) == 25 && b.VoiceCount(0) == 25; }, 2000));

	// B answers
	std::vector<uint8_t> reply(50, 7);
	b.client->SendVoice(reply.data(), reply.size());
	CHECK(WaitFor([&] { return a.VoiceCount(slot_b) == 1; }, 2000));

	SleepMs(100);
	CHECK(a.VoiceCount(slot_a) == 0); // nobody hears their own voice back
	CHECK(b.VoiceCount(slot_b) == 0);
	CHECK(deaf.VoiceCount() == 0);
	CHECK(deaf.client->Stats().voice_frames == 0);
	CHECK(b.client->Stats().voice_frames == 65);

	// oversized and empty frames never leave
	std::vector<uint8_t> big(kMaxVoiceFrameSize + 1, 1);
	a.client->SendVoice(big.data(), big.size());
	a.client->SendVoice(big.data(), 0);
	SleepMs(100);
	CHECK(b.VoiceCount(slot_a) == 40);
}

TEST(net_silenced_guest_is_not_heard)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantVoice);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantVoice);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;

	std::vector<uint8_t> frame(70, 1);
	a.client->SendVoice(frame.data(), frame.size());
	CHECK(WaitFor([&] { return b.VoiceCount(slot_a) == 1; }, 2000));

	h.host->SetGuestSilenced(slot_a, true);
	for(int i = 0; i < 10; i++)
	{
		a.client->SendVoice(frame.data(), frame.size());
		SleepMs(2);
	}
	SleepMs(150);
	CHECK(b.VoiceCount(slot_a) == 1);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.voice.size() == 1);
	}
	// A still hears the others
	h.host->PushVoice(frame.data(), frame.size());
	CHECK(WaitFor([&] { return a.VoiceCount(0) == 1; }, 2000));

	h.host->SetGuestSilenced(slot_a, false);
	a.client->SendVoice(frame.data(), frame.size());
	CHECK(WaitFor([&] { return b.VoiceCount(slot_a) == 2; }, 2000));
}

TEST(hello_carries_a_viewer_queue_ticket_after_everything_else)
{
	// Only a ticket: the parts before it are written empty
	HelloPayload h;
	h.name = "Luna";
	h.player_id = 0x77;
	h.abilities = kAbilityBigRooms;
	h.ticket = "0123456789abcdef0123456789abcdef";
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteHello(w, h);
	HelloPayload got;
	ByteReader r(body.data(), body.size());
	CHECK(ReadHello(r, got));
	CHECK(got.ticket == h.ticket);
	CHECK(got.name == "Luna" && got.player_id == 0x77 && got.wears.empty() && got.supporter_proof.empty());

	// With what it wears before it
	h.wears.push_back(Wear{ "plate:galaxy", "", {} });
	body.clear();
	ByteWriter w2(body);
	WriteHello(w2, h);
	HelloPayload got2;
	ByteReader r2(body.data(), body.size());
	CHECK(ReadHello(r2, got2));
	CHECK(got2.ticket == h.ticket && got2.wears.size() == 1 && got2.wears[0].item == "plate:galaxy");

	// None: nothing more is written than before
	HelloPayload plain;
	plain.name = "Leo";
	std::vector<uint8_t> a;
	ByteWriter wa(a);
	WriteHello(wa, plain);
	HelloPayload got3;
	ByteReader r3(a.data(), a.size());
	CHECK(ReadHello(r3, got3));
	CHECK(got3.ticket.empty());
	// A ticket that is too long is not sent
	plain.ticket = std::string(kMaxTicketLength + 1, 'x');
	std::vector<uint8_t> b;
	ByteWriter wb(b);
	WriteHello(wb, plain);
	CHECK(a == b);
}

TEST(session_state_carries_the_guests_own_rights_after_the_wears)
{
	SessionState s;
	s.your_slot = 2;
	Participant host;
	host.slot = 0;
	host.name = "Nova";
	Participant me;
	me.slot = 2;
	me.name = "luna_plays";
	s.participants = { host, me };
	s.has_control = true;
	s.rights = kRightNoCamera | kRightFromQueue;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteSessionState(w, s);
	SessionState got;
	ByteReader r(body.data(), body.size());
	CHECK(ReadSessionState(r, got));
	CHECK(got.rights == (kRightNoCamera | kRightFromQueue));
	CHECK(!got.desktop && got.participants.size() == 2 && got.participants[1].wears.empty());

	// With wears and the desktop before them
	s.participants[1].wears = { "plate:galaxy" };
	s.desktop = true;
	s.rights = kRightNoChat;
	body.clear();
	ByteWriter w2(body);
	WriteSessionState(w2, s);
	SessionState got2;
	ByteReader r2(body.data(), body.size());
	CHECK(ReadSessionState(r2, got2));
	CHECK(got2.rights == kRightNoChat && got2.desktop && got2.participants[1].wears.size() == 1);

	// No rights: as before
	s.rights = 0;
	s.desktop = false;
	s.participants[1].wears.clear();
	body.clear();
	ByteWriter w3(body);
	WriteSessionState(w3, s);
	SessionState got3;
	ByteReader r3(body.data(), body.size());
	CHECK(ReadSessionState(r3, got3));
	CHECK(got3.rights == 0);
}

TEST(session_state_says_who_runs_the_viewer_queue_last)
{
	SessionState s;
	s.your_slot = 2;
	Participant host;
	host.slot = 0;
	host.name = "Home";
	Participant mika;
	mika.slot = 2;
	mika.name = "Mika";
	s.participants = { host, mika };
	s.has_control = true;
	s.queue_manager = 2;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteSessionState(w, s);
	SessionState got;
	ByteReader r(body.data(), body.size());
	CHECK(ReadSessionState(r, got));
	CHECK(got.queue_manager == 2 && got.rights == 0);

	// With rights before it
	s.rights = kRightNoChat;
	body.clear();
	ByteWriter w2(body);
	WriteSessionState(w2, s);
	SessionState got2;
	ByteReader r2(body.data(), body.size());
	CHECK(ReadSessionState(r2, got2));
	CHECK(got2.queue_manager == 2 && got2.rights == kRightNoChat);

	// A reader of 1.4.1 stops after the rights: the byte after them is all that is new
	s.queue_manager = 0;
	std::vector<uint8_t> without;
	ByteWriter w3(without);
	WriteSessionState(w3, s);
	CHECK(body.size() == without.size() + 1);
	CHECK(std::equal(without.begin(), without.end(), body.begin()));

	// Nobody runs it and no rights: as before
	s.rights = 0;
	without.clear();
	ByteWriter w4(without);
	WriteSessionState(w4, s);
	SessionState got4;
	ByteReader r4(without.data(), without.size());
	CHECK(ReadSessionState(r4, got4));
	CHECK(got4.queue_manager == 0 && got4.rights == 0);
}

TEST(queue_now_and_queue_control_round_trip)
{
	QueueNow q;
	q.on = true;
	q.allowed = true;
	q.age_ms = 1234;
	q.state.hash = BlobHash{ 1, 2, 3, 4, 5, 6, 7, 8 };
	q.state.size = 4000;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteQueueNow(w, q);
	QueueNow got;
	ByteReader r(body.data(), body.size());
	CHECK(ReadQueueNow(r, got));
	CHECK(got == q);

	auto trip = [](const QueueControl &c, QueueControl &out) {
		std::vector<uint8_t> b;
		ByteWriter wr(b);
		WriteQueueControl(wr, c);
		ByteReader rd(b.data(), b.size());
		return ReadQueueControl(rd, out);
	};
	QueueControl c;
	c.seq = 7;
	c.action = QueueAction::Settings;
	c.seats = 3;
	c.turn_minutes = 15;
	c.subscribers_first = false;
	c.skip_absent = true;
	c.twitch_only = true;
	c.open = false;
	c.microphone = true;
	c.camera = false;
	c.chat = true;
	QueueControl out;
	CHECK(trip(c, out));
	CHECK(out.seq == 7 && out.action == QueueAction::Settings && out.seats == 3 && out.turn_minutes == 15);
	CHECK(!out.subscribers_first && out.skip_absent && out.twitch_only && !out.open && out.microphone && !out.camera && out.chat);

	QueueControl p;
	p.seq = 8;
	p.action = QueueAction::Proven;
	p.entry = "K7P2";
	p.twitch_id = "12345";
	p.login = "luna_plays";
	p.name = "Luna_Plays";
	p.badges = kBadgeSubscriber | kBadgeVip;
	CHECK(trip(p, out));
	CHECK(out.action == QueueAction::Proven && out.entry == "K7P2" && out.twitch_id == "12345" && out.login == "luna_plays"
		&& out.name == "Luna_Plays" && out.badges == (kBadgeSubscriber | kBadgeVip));
	// A display name in another script: 25 characters are up to 75 bytes, and still a name
	p.name.clear();
	for(int i = 0; i < 25; i++)
		p.name += "\xe6\x9c\x88";
	CHECK(trip(p, out));
	CHECK(out.name == p.name);
	p.name = std::string(kQueueNameMax + 1, 'x');
	CHECK(!trip(p, out));
	p.name = "Luna_Plays";

	QueueControl own;
	own.action = QueueAction::Own;
	own.entry = "0123456789abcdef";
	own.which = 1;
	own.on = true;
	CHECK(trip(own, out));
	CHECK(out.action == QueueAction::Own && out.entry == own.entry && out.which == 1 && out.on);

	QueueControl chat;
	chat.action = QueueAction::Chat;
	chat.on = true;
	chat.entry = "mika_tv";
	CHECK(trip(chat, out));
	CHECK(out.action == QueueAction::Chat && out.on && out.entry == "mika_tv");

	// What makes no sense is refused
	QueueControl bad = c;
	bad.seats = 0;
	CHECK(!trip(bad, out));
	bad = c;
	bad.turn_minutes = 241;
	CHECK(!trip(bad, out));
	bad = own;
	bad.which = 3;
	CHECK(!trip(bad, out));
	bad = p;
	bad.twitch_id.clear();
	CHECK(!trip(bad, out));
	std::vector<uint8_t> unknown = { 0, 0, 0, 1, 99 };
	ByteReader ru(unknown.data(), unknown.size());
	CHECK(!ReadQueueControl(ru, out));
}

TEST(viewer_queue_state_for_the_guest_that_runs_it)
{
	int made = 0;
	ViewerQueue q([&made] { return "t" + std::to_string(++made); });
	uint64_t now = 1000000;
	QueueActions a;
	QueueSettings settings;
	settings.seats = 1;
	q.SetSettings(settings, now, a);
	std::vector<QueueSeen> line;
	for(int i = 0; i < 3; i++)
	{
		QueueSeen e;
		e.id = "id" + std::to_string(i);
		e.code = "C" + std::to_string(i);
		e.name = i == 2 ? "say \"hi\"" : "viewer" + std::to_string(i);
		e.kind = "browser";
		line.push_back(e);
	}
	q.Seen(line, now, a);
	// The first is called on the queue's next tick
	q.Tick(now, a);
	CHECK(q.Players().size() == 1);
	QueueShared shared;
	shared.on = true;
	shared.id = "00112233445566ff";
	shared.link = "https://play.controltogether.com/r/home";
	shared.room_link = true;
	shared.allowed = true;
	shared.seats_most = 15;
	shared.chat_of = "mika_tv";
	shared.chat_read = true;
	now += 5000;
	const std::string with = QueueStateJson(q, settings, shared, now, true);
	const std::string without = QueueStateJson(q, settings, shared, now, false);
	CHECK(with.find("\"on\":true") != std::string::npos);
	CHECK(with.find("\"link\":\"https://play.controltogether.com/r/home\"") != std::string::npos);
	CHECK(with.find("\"chatOf\":\"mika_tv\",\"chatRead\":true") != std::string::npos);
	CHECK(with.find("\"lineCount\":2") != std::string::npos);
	CHECK(with.find("\"since\":5000") != std::string::npos); // the first one is called
	CHECK(without.find("\"since\":5000") == std::string::npos);
	CHECK(with.find("say \\\"hi\\\"") != std::string::npos);
	// Only time went on: the same without clocks, other with
	const std::string later = QueueStateJson(q, settings, shared, now + 3000, false);
	CHECK(later == without);
	CHECK(QueueStateJson(q, settings, shared, now + 3000, true) != with);
	// Nobody's ticket or invite is in it
	CHECK(with.find("\"t1\"") == std::string::npos);
	// "Keep them a round": the same players, the same round, but its clock starts again, so it is news
	q.KeepRound(now + 3000, a);
	CHECK(QueueStateJson(q, settings, shared, now + 3000, false) != without);

	// Off: the settings, nobody
	QueueShared off;
	off.allowed = false;
	off.why_not = "The queue needs a relay.";
	const std::string idle = QueueStateJson(q, settings, off, now, true);
	CHECK(idle.find("\"on\":false") != std::string::npos && idle.find("\"playing\":[]") != std::string::npos);
	CHECK(idle.find("\"why\":\"The queue needs a relay.\"") != std::string::npos);

	// A long line is cut, never longer than a queue state may be
	std::vector<QueueSeen> many;
	for(int i = 0; i < 250; i++)
	{
		QueueSeen e;
		e.id = "m" + std::to_string(i);
		e.code = "M" + std::to_string(i);
		e.name = std::string(30, 'x');
		e.kind = "browser";
		many.push_back(e);
	}
	q.Seen(many, now, a);
	const std::string big = QueueStateJson(q, settings, shared, now, true);
	CHECK(big.size() <= kQueueStateMax);
	const size_t at = big.find("\"lineCount\":");
	CHECK(at != std::string::npos && std::atoi(big.c_str() + at + 12) >= 200);
	// At most kQueueSharedLine of them
	size_t shown = 0;
	for(size_t p = big.find("\"line\":["); p != std::string::npos; p = big.find("\"code\":", p + 1))
		shown++;
	CHECK(shown - 1 <= kQueueSharedLine);
}

TEST(net_a_guest_runs_the_viewer_queue)
{
	TestHost h;
	TestGuest mika(h.MakeInvite(), "Mika", kWantAll);
	TestGuest luna(h.MakeInvite(), "Luna", kWantAll);
	CHECK(mika.Connect());
	CHECK(luna.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t slot_mika = mika.client->Welcome().slot;

	// Before the host lets it, nothing Mika presses counts
	QueueControl press;
	press.action = QueueAction::RoundOver;
	mika.client->SendQueueControl(press);
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.queue_controls.empty());
	}

	const std::string json = "{\"on\":true,\"playing\":[],\"line\":[]}";
	h.host->SetQueueState(true, true, json, json);
	h.host->SetQueueManager(slot_mika);
	CHECK(h.host->QueueManager() == slot_mika);
	// Everybody hears who runs it; Mika gets how it is, and its state
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(luna.mutex);
		return !luna.states.empty() && luna.states.back().queue_manager == slot_mika;
	}, 2000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(mika.mutex);
		return !mika.queue_nows.empty() && mika.queue_nows.back().on && mika.queue_nows.back().allowed && !mika.queue_states.empty();
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(mika.mutex);
		const BlobData got = mika.client->Avatar(mika.queue_states.back().hash);
		CHECK(got && std::string(got->begin(), got->end()) == json);
	}
	// Luna never gets it
	{
		std::lock_guard<std::mutex> lock(luna.mutex);
		CHECK(luna.queue_nows.empty());
	}

	// Mika's presses count, each once
	mika.client->SendQueueControl(press);
	QueueControl proven;
	proven.action = QueueAction::Proven;
	proven.entry = "K7P2";
	proven.twitch_id = "42";
	proven.login = "viewer_one";
	proven.name = "Viewer_One";
	mika.client->SendQueueControl(proven);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.queue_controls.size() >= 2;
	}, 2000));
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.queue_controls.size() == 2);
		CHECK(h.queue_controls[0].first == slot_mika && h.queue_controls[0].second.action == QueueAction::RoundOver);
		CHECK(h.queue_controls[1].second.action == QueueAction::Proven && h.queue_controls[1].second.entry == "K7P2");
	}
	// Luna's do not
	luna.client->SendQueueControl(press);
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.queue_controls.size() == 2);
	}

	// A new state reaches Mika; the same one again (only time went on) is no new blob
	const std::string json2 = "{\"on\":true,\"playing\":[{\"id\":\"a\"}],\"line\":[]}";
	h.host->SetQueueState(true, true, json2, json2);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(mika.mutex);
		if(mika.queue_states.empty())
			return false;
		const BlobData got = mika.client->Avatar(mika.queue_states.back().hash);
		return got && std::string(got->begin(), got->end()) == json2;
	}, 3000));

	// Mika leaves: the host runs it again, everybody hears it
	mika.client->Stop();
	CHECK(WaitFor([&] { return h.host->QueueManager() == 0; }, 5000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(luna.mutex);
		return !luna.states.empty() && luna.states.back().queue_manager == 0;
	}, 2000));
}

TEST(net_a_web_browser_guest_cannot_run_the_viewer_queue_nor_a_stranger)
{
	TestHost h;
	h.host->SetQueueManager(5);
	CHECK(h.host->QueueManager() == 0);
}

TEST(net_a_ticket_lets_its_viewer_in_past_the_knock_with_its_rights)
{
	TestHost h(4, {}, [](HostConfig &c) { c.join_policy = JoinPolicy::Ask; });
	h.host->SetLocked(true);
	TicketRights rights;
	rights.microphone = false;
	rights.camera = false;
	rights.chat = true;
	h.host->AddTicket("ticket-luna", rights, 5000);
	CHECK(h.host->OpenTickets().size() == 1);

	TestGuest luna(h.MakeInvite(), "luna_plays", kWantAll, 3000, {}, 0x1111, 1500,
		[](ClientConfig &c) { c.ticket = "ticket-luna"; });
	CHECK(luna.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	const GuestInfo info = h.host->Guests()[0];
	CHECK(info.ticket == "ticket-luna");
	CHECK(info.can_control);
	CHECK((info.media & kMediaSilenced) != 0);
	CHECK(info.cam_blocked && !info.chat_blocked);
	CHECK(h.host->Pending().empty());
	CHECK(h.host->OpenTickets().empty());
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(luna.mutex);
		return !luna.states.empty() && luna.states.back().rights == (kRightNoCamera | kRightFromQueue);
	}, 2000));

	// A ticket the host does not hold, and one used by another player: refused, without a knock
	std::string error;
	TestGuest stranger(h.MakeInvite(), "Stranger", kWantAll, 1500, {}, 0x2222, 1500,
		[](ClientConfig &c) { c.ticket = "not-a-ticket"; });
	CHECK(!stranger.Connect(&error));
	TestGuest copy(h.MakeInvite(), "Copy", kWantAll, 1500, {}, 0x3333, 1500,
		[](ClientConfig &c) { c.ticket = "ticket-luna"; });
	CHECK(!copy.Connect(&error));
	CHECK(h.host->Pending().empty());
	CHECK(h.host->Guests().size() == 1);
}

TEST(net_a_ticket_comes_back_after_a_lost_connection_and_ends_with_the_turn)
{
	TestHost h(4, {}, [](HostConfig &c) { c.join_policy = JoinPolicy::Ask; });
	h.host->AddTicket("t-kiro", TicketRights{}, 5000);
	{
		TestGuest kiro(h.MakeInvite(), "kirobyte", kWantAll, 3000, {}, 0x4444, 1500,
			[](ClientConfig &c) { c.ticket = "t-kiro"; });
		CHECK(kiro.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}
	// The same player again with its ticket: in at once
	TestGuest again(h.MakeInvite(), "kirobyte", kWantAll, 3000, {}, 0x4444, 1500,
		[](ClientConfig &c) { c.ticket = "t-kiro"; });
	CHECK(again.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1 && h.host->Guests()[0].ticket == "t-kiro"; }, 2000));

	// Its turn is over: it hears so, and without a new ticket it knocks
	h.host->EndTurn(h.host->Guests()[0].slot);
	CHECK(WaitFor([&] { return again.disconnects == 1; }, 1000));
	CHECK(again.reason == DisconnectReason::TurnOver);
	CHECK(h.host->Guests().empty());
	std::string error;
	TestGuest old_ticket(h.MakeInvite(), "kirobyte", kWantAll, 1500, {}, 0x4444, 1500,
		[](ClientConfig &c) { c.ticket = "t-kiro"; });
	CHECK(!old_ticket.Connect(&error));
	Knocker knock(h.MakeInvite(), "kirobyte", 0x4444);
	CHECK(WaitFor([&] { return !h.host->Pending().empty(); }, 2000));
	h.host->Admit(h.host->Pending()[0].id, false);
}

TEST(net_a_queue_makes_everybody_without_a_ticket_knock)
{
	// An open door (a private room), and a queue running
	TestHost h;
	TestGuest friend_in(h.MakeInvite(), "Friend", kWantAll, 3000, {}, 0x5151);
	CHECK(friend_in.Connect());
	h.host->SetQueueDoor(true);
	Knocker stranger(h.MakeInvite(), "Stranger", 0x5252);
	CHECK(WaitFor([&] { return h.host->Pending().size() == 1 && stranger.waiting; }, 2000));
	// Another door does not let in who knocks because of the queue
	h.host->SetJoinPolicy(JoinPolicy::WatchFirst);
	h.host->SetJoinPolicy(JoinPolicy::Open);
	SleepMs(300);
	CHECK(h.host->Pending().size() == 1 && h.host->Guests().size() == 1);
	// Who was in comes back as before
	friend_in.client->Stop();
	TestGuest back(h.MakeInvite(), "Friend", kWantAll, 3000, {}, 0x5151);
	CHECK(back.Connect());
	// The queue over: the door is as it was with a new invite, not with the one its viewers had
	const Invite viewers = h.MakeInvite();
	h.host->SetQueueDoor(false);
	Knocker again(viewers, "Again", 0x5353);
	CHECK(WaitFor([&] { return h.host->Pending().size() == 2 && again.waiting; }, 2000));
	h.config.secret = GenerateSecret();
	h.host->SetSecret(h.config.secret, NewKeyFor::GuestsInside);
	CHECK(h.host->Pending().empty());
	TestGuest later(h.MakeInvite(), "Later", kWantAll, 3000, {}, 0x5454);
	CHECK(later.Connect());
	TestGuest old(viewers, "Old", kWantAll, 700, {}, 0x5555);
	CHECK(!old.Connect());
	CHECK(WaitFor([&] { return back.NewInvite().secret == h.config.secret; }, 3000));
}

TEST(net_a_viewer_of_a_queue_is_in_with_its_ticket_alone)
{
	TestHost h;
	h.host->SetQueueDoor(true);
	h.host->AddTicket("t-luna", TicketRights{}, 5000);
	h.host->AddTicket("t-kiro", TicketRights{}, 5000);
	const Invite invite = h.MakeInvite();
	TestGuest luna(invite, "Luna", kWantAll, 3000, {}, 0x6161, 1500, [](ClientConfig &c) { c.ticket = "t-luna"; });
	TestGuest kiro(invite, "Kiro", kWantAll, 3000, {}, 0x6262, 1500, [](ClientConfig &c) { c.ticket = "t-kiro"; });
	CHECK(luna.Connect() && kiro.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	// Back without it, as a page whose connection broke: in at once, still for that turn alone
	TestGuest back(invite, "Luna", kWantAll, 3000, {}, 0x6161);
	CHECK(back.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	CHECK(h.host->Pending().empty());
	for(const GuestInfo &g : h.host->Guests())
		CHECK(g.ticket == (g.name == "Luna" ? "t-luna" : "t-kiro"));
	h.host->DropTicket("t-luna");
	h.host->EndTurn(back.client->Welcome().slot);
	CHECK(WaitFor([&] { return back.disconnects == 1; }, 2000));
	CHECK(back.reason == DisconnectReason::TurnOver);
	Knocker again(invite, "Luna", 0x6161);
	CHECK(WaitFor([&] { return h.host->Pending().size() == 1 && again.waiting; }, 2000));
	CHECK(h.host->Guests().size() == 1);
	// Off: whose turn the queue did not end leaves too, and gets no new invite
	h.host->SetQueueDoor(false);
	CHECK(WaitFor([&] { return kiro.disconnects == 1; }, 2000));
	CHECK(kiro.reason == DisconnectReason::TurnOver);
	h.host->SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
	SleepMs(300);
	CHECK(h.host->Guests().empty() && kiro.NewInvites().empty() && back.NewInvites().empty());
}

TEST(net_a_room_that_goes_on_after_a_queue_lets_nobody_new_in_with_the_viewers_invite)
{
	// The console connection was lost, or another source is shared: the queue ended with the host before
	TestHost h;
	TestGuest friend_in(h.MakeInvite(), "Friend", kWantAll, 3000, {}, 0x7171);
	CHECK(friend_in.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	h.host->SetQueueDoor(true);
	h.host->SetQueueDoor(false);
	const HostMemory memory = h.host->Memory();
	HostConfig config = h.config;
	config.port = h.host->Port();
	const Invite invite = h.MakeInvite();
	h.host->StopForReconnect();
	Host next(config, HostCallbacks());
	next.Remember(memory);
	std::string error;
	CHECK(next.Start(&error));
	TestGuest back(invite, "Friend", kWantAll, 3000, {}, 0x7171);
	CHECK(back.Connect());
	Knocker viewer(invite, "Viewer", 0x7272);
	CHECK(WaitFor([&] { return next.Pending().size() == 1 && viewer.waiting; }, 2000));
	CHECK(next.Guests().size() == 1);
}

TEST(net_a_blocked_webcam_and_chat_reach_nobody)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantCams);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantCams);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t slot_a = a.client->Welcome().slot;
	a.client->SetMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(b, slot_a) & kMediaCamera) != 0; }, 2000));

	h.host->SetGuestCamBlocked(slot_a, true);
	h.host->SetGuestChatBlocked(slot_a, true);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(a.mutex);
		return !a.states.empty() && a.states.back().rights == (kRightNoCamera | kRightNoChat);
	}, 2000));
	const std::vector<uint8_t> picture = FakePicture(9000, 3);
	a.client->SendCamFrame(picture.data(), picture.size());
	a.client->SendChat("hello everybody", ChatEmbed{}, {});
	SleepMs(300);
	CHECK(b.CamCount(slot_a) == 0);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.cams.empty());
		CHECK(h.chats.empty());
	}
	{
		std::lock_guard<std::mutex> lock(b.mutex);
		CHECK(b.chats.empty());
	}
	// Everybody sees its webcam as off
	for(const GuestInfo &g : h.host->Guests())
	{
		if(g.slot == slot_a)
			CHECK(g.cam_blocked && g.chat_blocked);
	}

	h.host->SetGuestCamBlocked(slot_a, false);
	h.host->SetGuestChatBlocked(slot_a, false);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(a.mutex);
		return !a.states.empty() && a.states.back().rights == 0;
	}, 2000));
	CHECK(WaitFor([&] { return (MediaOf(b, slot_a) & kMediaCamera) != 0; }, 2000));
	a.client->SendCamFrame(picture.data(), picture.size());
	a.client->SendChat("now it works", ChatEmbed{}, {});
	CHECK(WaitFor([&] { return b.CamCount(slot_a) == 1; }, 3000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(b.mutex);
		return b.chats.size() == 1 && b.chats[0].text == "now it works";
	}, 2000));
}

namespace
{

/** A queue whose tickets are "t1", "t2", ... */
struct TestQueue
{
	int made = 0;
	ViewerQueue q{ [this] { return "t" + std::to_string(++made); } };
	uint64_t now = 1000000;

	QueueActions Seen(const std::vector<std::string> &ids)
	{
		std::vector<QueueSeen> line;
		for(const std::string &id : ids)
		{
			QueueSeen s;
			s.id = id;
			s.code = "C" + id;
			s.name = "name-" + id;
			s.kind = "browser";
			line.push_back(s);
		}
		QueueActions a;
		q.Seen(line, now, a);
		return a;
	}
	QueueActions Tick()
	{
		QueueActions a;
		q.Tick(now, a);
		return a;
	}
	std::string State(const std::string &id) const
	{
		const QueueEntry *e = q.Find(id);
		return e ? QueueStateName(e->state) : "none";
	}
	std::vector<std::string> LineIds() const
	{
		std::vector<std::string> out;
		for(const QueueEntry *e : q.Line())
			out.push_back(e->id);
		return out;
	}
};

} // namespace

TEST(viewer_queue_reads_join_commands)
{
	CHECK(JoinCommandCode("!join K7P2") == "K7P2");
	CHECK(JoinCommandCode("  !JOIN k7p2  ") == "K7P2");
	CHECK(JoinCommandCode("!join k7p2 please") == "K7P2");
	CHECK(JoinCommandCode("!join") == "");
	CHECK(JoinCommandCode("!joink7p2") == "");
	CHECK(JoinCommandCode("!join K7") == "");
	CHECK(JoinCommandCode("!join K7P2!") == "");
	CHECK(JoinCommandCode("hello !join K7P2") == "");
	CHECK(JoinCommandCode("!join ABCDEFGHI") == "");
}

TEST(viewer_queue_tells_the_platforms_apart)
{
	// As web/js/live/chat.js makes them (accountOf), and test/web/streamchat.test.mjs checks
	CHECK(std::string(QueueAccountFrom("")) == "");
	CHECK(std::string(QueueAccountFrom("77")) == "twitch");
	CHECK(std::string(QueueAccountFrom("UCabcdefghijklmnopqrstuv")) == "youtube");
	CHECK(std::string(QueueAccountFrom("t7123456789012345678")) == "tiktok");
	CHECK(std::string(QueueAccountFrom("tkiki")) == "tiktok");
}

TEST(viewer_queue_calls_the_first_ones_and_plays_rounds)
{
	TestQueue t;
	QueueSettings s;
	s.seats = 2;
	s.subscribers_first = false;
	QueueActions a;
	t.q.SetSettings(s, t.now, a);
	t.Seen({ "a" });
	t.now += 10;
	t.Seen({ "a", "b", "c", "d", "e" });
	CHECK(t.LineIds() == (std::vector<std::string>{ "a", "b", "c", "d", "e" }));
	CHECK(t.State("a") == "next" && t.State("b") == "next" && t.State("c") == "wait");

	// Nobody plays: the first two are called
	QueueActions first = t.Tick();
	CHECK(first.calls.size() == 2 && first.calls[0].entry == "a" && first.calls[0].ticket == "t1" && first.calls[1].entry == "b");
	CHECK(t.q.Round() == 1);
	CHECK(t.State("a") == "called" && t.State("c") == "next" && t.State("d") == "next");
	CHECK(t.q.PlaceOf(*t.q.Find("c")) == 1);

	// They come in
	QueueActions in;
	t.q.InRoom({ { "t1", 3 }, { "t2", 4 } }, t.now, in);
	CHECK(t.State("a") == "playing" && t.q.Find("b")->slot == 4);
	CHECK(t.Tick().calls.empty());

	// Round over: they leave, the next two are called
	t.now += 600000;
	QueueActions over;
	t.q.RoundOver(t.now, over);
	CHECK(over.end_turns == (std::vector<uint8_t>{ 3, 4 }));
	CHECK(over.drop_tickets.size() == 2);
	CHECK(over.calls.size() == 2 && over.calls[0].entry == "c" && over.calls[1].entry == "d");
	CHECK(t.State("a") == "done" && t.State("e") == "next" && t.q.Round() == 2);

	// Keep them a round: nobody changes
	QueueActions keep;
	t.q.KeepRound(t.now, keep);
	CHECK(keep.calls.empty() && keep.end_turns.empty());
}

TEST(viewer_queue_skips_who_does_not_come_and_who_is_away_too_long)
{
	TestQueue t;
	QueueSettings s;
	s.seats = 1;
	QueueActions a;
	t.q.SetSettings(s, t.now, a);
	t.Seen({ "a", "b", "c" });
	t.Tick();
	CHECK(t.State("a") == "called");
	t.now += kQueueCallMs - 1;
	CHECK(t.Tick().calls.empty());
	t.now += 1;
	QueueActions missed = t.Tick();
	CHECK(t.State("a") == "missed");
	CHECK(missed.drop_tickets == (std::vector<std::string>{ "t1" }));
	CHECK(missed.calls.size() == 1 && missed.calls[0].entry == "b");

	// b comes in, then its connection is lost for longer than a minute
	QueueActions in;
	t.q.InRoom({ { "t2", 5 } }, t.now, in);
	CHECK(t.State("b") == "playing");
	QueueActions gone;
	t.q.InRoom({}, t.now, gone);
	CHECK(t.State("b") == "playing" && t.q.Find("b")->slot == 0);
	t.now += kQueueAwayMs;
	QueueActions later = t.Tick();
	CHECK(t.State("b") == "done");
	// Nobody plays any more: c's round starts
	QueueActions next = t.Tick();
	CHECK(next.calls.size() == 1 && next.calls[0].entry == "c");

	// Without skipping, a called viewer keeps its turn
	TestQueue w;
	QueueSettings patient;
	patient.skip_absent = false;
	QueueActions pa;
	w.q.SetSettings(patient, w.now, pa);
	w.Seen({ "x", "y" });
	w.Tick();
	w.now += kQueueCallMs * 3;
	CHECK(w.Tick().calls.empty());
	CHECK(w.State("x") == "called");
}

TEST(viewer_queue_puts_subscribers_first_and_waits_for_twitch_names)
{
	TestQueue t;
	QueueSettings s;
	s.seats = 1;
	s.subscribers_first = true;
	QueueActions a;
	t.q.SetSettings(s, t.now, a);
	t.Seen({ "a" });
	t.now += 5;
	t.Seen({ "a", "b" });
	t.now += 5;
	t.Seen({ "a", "b", "c" });
	QueueActions p;
	CHECK(t.q.Proven("Cc", "id-c", "sunny_k", "sunny_k", kBadgeSubscriber, t.now, p));
	CHECK(!t.q.Proven("NOPE", "id-x", "x", "x", 0, t.now, p));
	CHECK(t.LineIds() == (std::vector<std::string>{ "c", "a", "b" }));
	CHECK(t.q.Find("c")->Shown() == "sunny_k" && t.q.Find("a")->Shown() == "name-a");

	// The same account from another page: its name and badges are on that place now, the older one stays in line
	t.now += 5;
	t.Seen({ "a", "b", "c", "d" });
	QueueActions again;
	CHECK(t.q.Proven("Cd", "id-c", "sunny_k", "sunny_k", kBadgeSubscriber, t.now, again));
	CHECK(t.State("c") == "wait" && t.q.Find("c")->twitch_id.empty() && t.q.Find("c")->Shown() == "name-c");
	CHECK(t.LineIds() == (std::vector<std::string>{ "d", "a", "b", "c" }));

	// Only with a Twitch name: the others wait behind, and nobody of them is called
	QueueSettings only = s;
	only.twitch_only = true;
	QueueActions o;
	t.q.SetSettings(only, t.now, o);
	QueueActions first = t.Tick();
	CHECK(first.calls.size() == 1 && first.calls[0].entry == "d");
	QueueActions in;
	t.q.InRoom({ { first.calls[0].ticket, 2 } }, t.now, in);
	QueueActions over;
	t.q.RoundOver(t.now, over);
	CHECK(over.calls.empty());
	CHECK(t.State("a") == "wait");
}

TEST(viewer_queue_a_place_is_its_devices_and_the_first_account_names_it)
{
	TestQueue t;
	QueueSettings s;
	s.seats = 1;
	s.subscribers_first = true;
	QueueActions a;
	t.q.SetSettings(s, t.now, a);
	t.Seen({ "a", "b", "c", "d" });
	const auto proven = [&t](const char *code, const char *who, uint8_t badges) {
		QueueActions p;
		const std::string name = who;
		return t.q.Proven(code, "id-" + name, name, name, badges, t.now, p);
	};
	const auto name = [&t](const char *id) { return t.q.Find(id)->Shown(); };

	// After it: the place, its name and its badges stay, waiting, called and playing
	CHECK(proven("Cb", "luna", kBadgeSubscriber));
	CHECK(!proven("Cb", "somebody", 0));
	CHECK(name("b") == "luna" && t.q.Find("b")->badges == kBadgeSubscriber);
	CHECK(t.LineIds() == (std::vector<std::string>{ "b", "a", "c", "d" }));
	const QueueActions first = t.Tick();
	CHECK(first.calls.size() == 1 && first.calls[0].entry == "b");
	CHECK(!proven("Cb", "somebody", 0) && name("b") == "luna" && t.State("b") == "called");
	QueueActions in;
	t.q.InRoom({ { first.calls[0].ticket, 2 } }, t.now, in);
	CHECK(!proven("Cb", "somebody", 0) && name("b") == "luna" && t.State("b") == "playing");
	// The same account again: its badges as they are now
	CHECK(proven("Cb", "luna", kBadgeSubscriber | kBadgeVip) && t.q.Find("b")->badges == (kBadgeSubscriber | kBadgeVip));

	// Before it: the name is the first one's, the place is not. It goes to that account's own place, and the
	// one before is in line as it was, for its own name
	CHECK(proven("Ca", "somebody", 0) && name("a") == "somebody");
	CHECK(!proven("Ca", "tobi", kBadgeSubscriber));
	CHECK(proven("Cd", "somebody", 0) && name("d") == "somebody");
	CHECK(t.q.Find("a")->InLine() && name("a") == "name-a");
	CHECK(proven("Ca", "tobi", kBadgeSubscriber) && name("a") == "tobi" && t.q.PlaceOf(*t.q.Find("a")) == 1);

	// Its device asked for a new code: the same place, without that name; the code before proves nothing any more
	CHECK(proven("Cc", "somebody", kBadgeVip) && t.q.PlaceOf(*t.q.Find("c")) == 2);
	QueueActions fresh;
	std::vector<QueueSeen> line;
	for(const char *id : { "a", "b", "c", "d" })
		line.push_back({ id, std::string(id) == "c" ? "NEWC" : std::string("C") + id, std::string("name-") + id, "browser", true, false });
	t.q.Seen(line, t.now, fresh);
	CHECK(fresh.changed && fresh.drop_tickets.empty() && fresh.end_turns.empty());
	CHECK(t.q.Find("c")->InLine() && name("c") == "name-c" && t.q.Find("c")->badges == 0);
	CHECK(name("a") == "tobi" && name("b") == "luna");
	CHECK(!proven("Cc", "somebody", 0));
	CHECK(proven("NEWC", "mika", 0) && name("c") == "mika");

	// Only with a name from the chat: a place without one waits, and is called again once it has one
	QueueSettings only = s;
	only.twitch_only = true;
	QueueActions o;
	t.q.SetSettings(only, t.now, o);
	CHECK(proven("Cd", "tobi", kBadgeSubscriber) && t.State("a") == "wait" && t.State("d") == "next");
	CHECK(proven("Ca", "tobi", kBadgeSubscriber) && t.State("a") == "next" && t.State("d") == "wait");
}

TEST(viewer_queue_rights_for_everybody_and_for_one)
{
	TestQueue t;
	QueueSettings s;
	s.seats = 2;
	s.everybody.microphone = false;
	s.everybody.camera = false;
	s.everybody.chat = true;
	QueueActions a;
	t.q.SetSettings(s, t.now, a);
	t.Seen({ "a", "b", "c" });
	QueueActions first = t.Tick();
	CHECK(first.calls.size() == 2);
	CHECK(!first.calls[0].rights.microphone && !first.calls[0].rights.camera && first.calls[0].rights.chat);
	QueueActions in;
	t.q.InRoom({ { "t1", 1 }, { "t2", 2 } }, t.now, in);

	// One player's microphone on
	QueueActions one;
	t.q.SetOwn("b", QueueRight::Microphone, true, one);
	CHECK(one.rights.size() == 1 && one.rights[0].slot == 2 && one.rights[0].rights.microphone);
	CHECK(t.q.RightsOf(*t.q.Find("b")).microphone && !t.q.RightsOf(*t.q.Find("a")).microphone);
	// Someone in line, its chat off
	QueueActions line;
	t.q.SetOwn("c", QueueRight::Chat, false, line);
	CHECK(line.rights.empty() && !t.q.RightsOf(*t.q.Find("c")).chat);

	// The webcam for everybody: b keeps its microphone, everybody playing hears of it
	QueueSettings cams = s;
	cams.everybody.camera = true;
	QueueActions all;
	t.q.SetSettings(cams, t.now, all);
	CHECK(all.rights.size() == 2);
	CHECK(t.q.RightsOf(*t.q.Find("b")).microphone && t.q.RightsOf(*t.q.Find("a")).camera);
	CHECK(!t.q.RightsOf(*t.q.Find("c")).chat);
	// The microphone for everybody (off again): b's own goes
	QueueSettings mics = cams;
	mics.everybody.microphone = true;
	QueueActions m1;
	t.q.SetSettings(mics, t.now, m1);
	mics.everybody.microphone = false;
	QueueActions m2;
	t.q.SetSettings(mics, t.now, m2);
	CHECK(!t.q.RightsOf(*t.q.Find("b")).microphone);
}

TEST(viewer_queue_seats_time_limits_and_leaving)
{
	TestQueue t;
	QueueSettings s;
	s.seats = 1;
	s.turn_ms = 300000;
	QueueActions a;
	t.q.SetSettings(s, t.now, a);
	t.Seen({ "a", "b", "c", "d" });
	t.Tick();
	CHECK(t.q.RoundEndsMs() == t.now + 300000);
	QueueActions in;
	t.q.InRoom({ { "t1", 1 } }, t.now, in);

	// One more seat while the round runs: b comes in now
	QueueSettings two = s;
	two.seats = 2;
	QueueActions more;
	t.q.SetSettings(two, t.now, more);
	CHECK(more.calls.size() == 1 && more.calls[0].entry == "b");

	// The time is up: the round ends by itself
	t.now += 300000;
	QueueActions over = t.Tick();
	CHECK(over.end_turns == (std::vector<uint8_t>{ 1 }));
	CHECK(over.calls.size() == 2 && over.calls[0].entry == "c");

	// Who leaves the line goes; who was called and leaves misses its turn and the next is called
	t.Seen({ "a", "b", "c", "d", "e", "f" });
	QueueActions left = t.Seen({ "a", "b", "d", "e", "f" });
	CHECK(t.State("c") == "missed");
	CHECK(left.calls.size() == 1 && left.calls[0].entry == "e");
	QueueActions gone = t.Seen({ "a", "b", "d", "e" });
	CHECK(t.State("f") == "removed");

	// The streamer takes one out, then ends everything
	QueueActions rm;
	t.q.Remove("e", rm);
	CHECK(t.State("e") == "removed" && rm.drop_tickets.size() == 1);
	QueueActions close;
	t.q.Close(close);
	CHECK(t.State("d") == "done");
	CHECK(t.q.Players().empty());
}

TEST(net_webcam_pictures_reach_everyone)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantCams);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantCams);
	TestGuest blind(h.MakeInvite(), "Blind"); // did not ask for webcams
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(blind.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 3; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;
	a.client->SetMedia(kMediaCamera);
	h.host->SetLocalMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(b, slot_a) & kMediaCamera) && (MediaOf(b, 0) & kMediaCamera) && (MediaOf(a, 0) & kMediaCamera); }, 2000));

	std::vector<std::vector<uint8_t>> pictures;
	for(uint32_t i = 0; i < 12; i++)
		pictures.push_back(FakePicture(9000 + i * 700, 100 + i));
	for(const auto &picture : pictures)
	{
		a.client->SendCamFrame(picture.data(), picture.size());
		SleepMs(60);
	}
	CHECK(WaitFor([&] { return b.CamCount(slot_a) == pictures.size(); }, 3000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.cams.size() == pictures.size();
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(b.mutex);
		bool intact = b.cams.size() == pictures.size();
		for(size_t i = 0; intact && i < b.cams.size(); i++)
			intact = b.cams[i].first == slot_a && b.cams[i].second == pictures[i];
		CHECK(intact);
	}
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		bool intact = h.cams.size() == pictures.size();
		for(size_t i = 0; intact && i < h.cams.size(); i++)
			intact = h.cams[i].first == slot_a && h.cams[i].second == pictures[i];
		CHECK(intact);
	}

	// the host's own webcam
	std::vector<uint8_t> host_picture = FakePicture(30000, 7);
	h.host->PushCamFrame(host_picture.data(), host_picture.size());
	CHECK(WaitFor([&] { return a.CamCount(0) == 1 && b.CamCount(0) == 1; }, 3000));
	{
		std::lock_guard<std::mutex> lock(a.mutex);
		CHECK(a.cams.back().second == host_picture);
	}

	SleepMs(100);
	CHECK(a.CamCount(slot_a) == 0); // not back to where it came from
	CHECK(blind.CamCount() == 0);
	CHECK(blind.client->Stats().cam_frames == 0);

	// too large for a picture: nothing is sent
	std::vector<uint8_t> huge(kMaxCamFrameSize + 1, 1);
	a.client->SendCamFrame(huge.data(), huge.size());
	SleepMs(100);
	CHECK(b.CamCount(slot_a) == pictures.size());
}

TEST(net_webcam_pictures_arrive_whole_or_not_at_all)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantCams);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantCams);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;
	a.client->SetMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(b, slot_a) & kMediaCamera) != 0; }, 2000));

	a.client->SetSimulatedLoss(0.03, 5);
	h.host->SetSimulatedLoss(0.03, 6);

	std::map<uint32_t, std::vector<uint8_t>> sent; // by seed, which is in the picture
	for(uint32_t i = 0; i < 80; i++)
	{
		std::vector<uint8_t> picture = FakePicture(8000, 1000 + i);
		picture[20] = static_cast<uint8_t>(i);
		sent[i] = picture;
		a.client->SendCamFrame(picture.data(), picture.size());
		SleepMs(52);
	}
	SleepMs(300);
	std::lock_guard<std::mutex> lock(b.mutex);
	size_t got = 0;
	bool intact = true;
	int last = -1;
	for(const auto &c : b.cams)
	{
		if(c.first != slot_a)
			continue;
		got++;
		uint32_t index = c.second.size() > 20 ? c.second[20] : 999;
		intact = intact && sent.count(index) && sent[index] == c.second;
		intact = intact && static_cast<int>(index) > last; // never an older picture after a newer one
		last = static_cast<int>(index);
	}
	CHECK(intact);
	// 7 fragments each way at 3 % loss: about two thirds get through
	CHECK(got > 32 && got < 80);
}

TEST(net_webcam_pictures_only_while_it_is_on_and_a_few_a_second)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll | kWantCams);
	TestGuest b(h.MakeInvite(), "B", kWantAll | kWantCams);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t slot_a = a.client->Welcome().slot;
	const std::vector<uint8_t> picture = FakePicture(3000, 3);
	auto at_host = [&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.cams.size();
	};
	auto send = [&](int count) { // a hundred a second, from the guest and from the host
		const uint64_t start = NowMs();
		for(int i = 0; i < count; i++)
		{
			a.client->SendCamFrame(picture.data(), picture.size());
			h.host->PushCamFrame(picture.data(), picture.size());
			SleepMs(10);
		}
		SleepMs(100);
		return NowMs() - start;
	};

	// Nobody's webcam is on
	send(20);
	CHECK(at_host() == 0 && b.CamCount() == 0 && a.CamCount() == 0);

	// Both on: about twenty a second of each, at the host and at a guest
	a.client->SetMedia(kMediaCamera);
	h.host->SetLocalMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(b, slot_a) & kMediaCamera) && (MediaOf(b, 0) & kMediaCamera); }, 2000));
	const uint64_t took_ms = send(150);
	const size_t most = 10 + 1 + took_ms * kMaxCamRate / 1000;
	std::printf("    150 pictures in %llu ms: %zu at the host, %zu of the guest's and %zu of the host's at a guest\n",
		static_cast<unsigned long long>(took_ms), at_host(), b.CamCount(slot_a), b.CamCount(0));
	CHECK(at_host() >= 20 && at_host() <= most);
	CHECK(b.CamCount(slot_a) >= 20 && b.CamCount(slot_a) <= most);
	CHECK(b.CamCount(0) >= 20 && b.CamCount(0) <= most);

	// Off again: none
	a.client->SetMedia(0);
	h.host->SetLocalMedia(0);
	CHECK(WaitFor([&] { return !(MediaOf(b, slot_a) & kMediaCamera) && !(MediaOf(b, 0) & kMediaCamera); }, 2000));
	const size_t host_before = at_host(), guest_before = b.CamCount();
	send(20);
	CHECK(at_host() == host_before && b.CamCount() == guest_before);
}

// ---------------------------------------------------------------- public address (STUN)

// The STUN messages for these tests are put together by hand, so that they do
// not share a mistake with the code they test.

static const uint8_t kStunCookie[4] = { 0x21, 0x12, 0xa4, 0x42 };
static const uint16_t kStunSuccess = 0x0101;
static const uint16_t kStunError = 0x0111;
static const uint16_t kStunMapped = 0x0001;
static const uint16_t kStunXorMapped = 0x0020;

using Datagrams = std::vector<std::vector<uint8_t>>;

static void PutU16(std::vector<uint8_t> &out, uint16_t v)
{
	out.push_back(static_cast<uint8_t>(v >> 8));
	out.push_back(static_cast<uint8_t>(v));
}

static std::vector<uint8_t> StunAttr(uint16_t type, const std::vector<uint8_t> &value)
{
	std::vector<uint8_t> out;
	PutU16(out, type);
	PutU16(out, static_cast<uint16_t>(value.size()));
	out.insert(out.end(), value.begin(), value.end());
	while(out.size() % 4)
		out.push_back(0);
	return out;
}

/** Value of XOR-MAPPED-ADDRESS (or, not xored, of MAPPED-ADDRESS) for 4 or 16 address bytes. */
static std::vector<uint8_t> StunAddress(bool xored, const uint8_t *id, std::vector<uint8_t> address, uint16_t port)
{
	if(xored)
	{
		port ^= 0x2112;
		for(size_t i = 0; i < address.size(); i++)
			address[i] ^= i < 4 ? kStunCookie[i] : id[i - 4];
	}
	std::vector<uint8_t> out = { 0, static_cast<uint8_t>(address.size() == 4 ? 1 : 2) };
	PutU16(out, port);
	out.insert(out.end(), address.begin(), address.end());
	return out;
}

static std::vector<uint8_t> StunMessage(uint16_t type, const uint8_t *id, const std::vector<std::vector<uint8_t>> &attrs)
{
	std::vector<uint8_t> body;
	for(const auto &a : attrs)
		body.insert(body.end(), a.begin(), a.end());
	std::vector<uint8_t> out;
	PutU16(out, type);
	PutU16(out, static_cast<uint16_t>(body.size()));
	out.insert(out.end(), kStunCookie, kStunCookie + 4);
	out.insert(out.end(), id, id + 12);
	out.insert(out.end(), body.begin(), body.end());
	return out;
}

/** The usual answer: here is your address. */
static std::vector<uint8_t> StunAnswer(const uint8_t *id, const std::vector<uint8_t> &address, uint16_t port)
{
	return StunMessage(kStunSuccess, id, { StunAttr(kStunXorMapped, StunAddress(true, id, address, port)) });
}

// The transaction id and the answers of the test vectors in RFC 5769 (sections 2.2 and 2.3)
static const StunTransactionId kRfcStunId = { 0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86, 0xfa, 0x87, 0xdf, 0xae };
static const uint8_t kRfcStunAnswerIPv4[] = {
	0x01, 0x01, 0x00, 0x3c, 0x21, 0x12, 0xa4, 0x42, 0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86,
	0xfa, 0x87, 0xdf, 0xae,
	// SOFTWARE
	0x80, 0x22, 0x00, 0x0b, 0x74, 0x65, 0x73, 0x74, 0x20, 0x76, 0x65, 0x63, 0x74, 0x6f, 0x72, 0x20,
	// XOR-MAPPED-ADDRESS
	0x00, 0x20, 0x00, 0x08, 0x00, 0x01, 0xa1, 0x47, 0xe1, 0x12, 0xa6, 0x43,
	// MESSAGE-INTEGRITY
	0x00, 0x08, 0x00, 0x14, 0x2b, 0x91, 0xf5, 0x99, 0xfd, 0x9e, 0x90, 0xc3, 0x8c, 0x74, 0x89, 0xf9,
	0x2f, 0x2a, 0xf9, 0xba, 0x53, 0xf0, 0x6b, 0xe7,
	// FINGERPRINT
	0x80, 0x28, 0x00, 0x04, 0xc0, 0x7d, 0x4c, 0x96
};
static const uint8_t kRfcStunAnswerIPv6[] = {
	0x01, 0x01, 0x00, 0x48, 0x21, 0x12, 0xa4, 0x42, 0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86,
	0xfa, 0x87, 0xdf, 0xae,
	0x80, 0x22, 0x00, 0x0b, 0x74, 0x65, 0x73, 0x74, 0x20, 0x76, 0x65, 0x63, 0x74, 0x6f, 0x72, 0x20,
	0x00, 0x20, 0x00, 0x14, 0x00, 0x02, 0xa1, 0x47, 0x01, 0x13, 0xa9, 0xfa, 0xa5, 0xd3, 0xf1, 0x79,
	0xbc, 0x25, 0xf4, 0xb5, 0xbe, 0xd2, 0xb9, 0xd9,
	0x00, 0x08, 0x00, 0x14, 0xa3, 0x82, 0x95, 0x4e, 0x4b, 0xe6, 0x7b, 0xf1, 0x17, 0x84, 0xc9, 0x7c,
	0x82, 0x92, 0xc2, 0x75, 0xbf, 0xe3, 0xed, 0x41,
	0x80, 0x28, 0x00, 0x04, 0xc8, 0xfb, 0x0b, 0x4c
};

static const std::vector<uint8_t> kStunTestIPv4 = { 198, 51, 100, 23 };
static const std::vector<uint8_t> kStunTestIPv6 = { 0x20, 0x01, 0x0d, 0xb8, 0x85, 0xa3, 0, 0, 0, 0, 0x8a, 0x2e, 0x03, 0x70, 0x73, 0x34 };

TEST(stun_request_and_rfc5769_answers)
{
	std::vector<uint8_t> request = StunBindingRequest(kRfcStunId);
	static const uint8_t header[8] = { 0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xa4, 0x42 };
	CHECK(request.size() == 20);
	CHECK(request.size() == 20 && std::memcmp(request.data(), header, 8) == 0);
	CHECK(request.size() == 20 && std::memcmp(request.data() + 8, kRfcStunId.data(), 12) == 0);

	std::string address, error;
	uint16_t port = 0;
	CHECK(StunParseBindingResponse(kRfcStunAnswerIPv4, sizeof(kRfcStunAnswerIPv4), kRfcStunId, address, &port, &error));
	CHECK(address == "192.0.2.1" && port == 32853);
	port = 0;
	CHECK(StunParseBindingResponse(kRfcStunAnswerIPv6, sizeof(kRfcStunAnswerIPv6), kRfcStunId, address, &port, &error));
	CHECK(address == "2001:db8:1234:5678:11:2233:4455:6677" && port == 32853);
	// the port and the reason are optional
	address.clear();
	CHECK(StunParseBindingResponse(kRfcStunAnswerIPv4, sizeof(kRfcStunAnswerIPv4), kRfcStunId, address, nullptr, nullptr));
	CHECK(address == "192.0.2.1");
}

TEST(stun_takes_the_right_address_attribute)
{
	const uint8_t *id = kRfcStunId.data();
	const std::vector<uint8_t> b = { 203, 0, 113, 7 };
	std::string address, error;
	uint16_t port = 0;

	// both kinds: the scrambled one counts, in whichever order they come
	std::vector<uint8_t> m = StunMessage(kStunSuccess, id,
		{ StunAttr(kStunMapped, StunAddress(false, id, b, 1111)), StunAttr(kStunXorMapped, StunAddress(true, id, kStunTestIPv4, 40001)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "198.51.100.23" && port == 40001);
	m = StunMessage(kStunSuccess, id,
		{ StunAttr(kStunXorMapped, StunAddress(true, id, kStunTestIPv4, 40001)), StunAttr(kStunMapped, StunAddress(false, id, b, 1111)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "198.51.100.23" && port == 40001);

	// a server from before RFC 5389 only sends the plain one
	m = StunMessage(kStunSuccess, id, { StunAttr(kStunMapped, StunAddress(false, id, b, 1111)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "203.0.113.7" && port == 1111);

	// the number the scrambled one had in the drafts
	m = StunMessage(kStunSuccess, id, { StunAttr(0x8020, StunAddress(true, id, kStunTestIPv4, 40002)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "198.51.100.23" && port == 40002);

	// a scrambled one that cannot be read does not hide a plain one that can
	m = StunMessage(kStunSuccess, id,
		{ StunAttr(kStunXorMapped, { 0, 9, 1, 2, 3, 4, 5, 6 }), StunAttr(kStunMapped, StunAddress(false, id, b, 1111)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "203.0.113.7" && port == 1111);

	// attributes we do not know are skipped, padding included
	m = StunMessage(kStunSuccess, id,
		{ StunAttr(0x8022, { 'a', 'b', 'c', 'd', 'e' }), StunAttr(0x7777, {}),
			StunAttr(kStunXorMapped, StunAddress(true, id, kStunTestIPv4, 40001)), StunAttr(0x8028, { 1, 2, 3, 4 }) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "198.51.100.23" && port == 40001);

	// IPv6, both ways of writing it
	m = StunMessage(kStunSuccess, id, { StunAttr(kStunXorMapped, StunAddress(true, id, kStunTestIPv6, 9410)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "2001:db8:85a3::8a2e:370:7334" && port == 9410);
	m = StunMessage(kStunSuccess, id, { StunAttr(kStunMapped, StunAddress(false, id, kStunTestIPv6, 9411)) });
	CHECK(StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(address == "2001:db8:85a3::8a2e:370:7334" && port == 9411);
}

TEST(stun_rejects_what_is_not_an_answer)
{
	const uint8_t *id = kRfcStunId.data();
	const std::vector<uint8_t> good = StunAnswer(id, kStunTestIPv4, 40001);
	std::string address, error;
	uint16_t port = 0;
	CHECK(StunParseBindingResponse(good.data(), good.size(), kRfcStunId, address, &port, &error));
	// turned away with a reason, and without touching what the caller has
	auto rejected = [&](const std::vector<uint8_t> &m) {
		std::string addr = "untouched", err;
		uint16_t p = 7;
		bool ok = StunParseBindingResponse(m.data(), m.size(), kRfcStunId, addr, &p, &err);
		return !ok && !err.empty() && addr == "untouched" && p == 7;
	};

	// cut off anywhere, or with something behind it
	for(size_t n = 0; n < good.size(); n++)
		CHECK(rejected(std::vector<uint8_t>(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))));
	std::vector<uint8_t> m = good;
	m.push_back(0);
	CHECK(rejected(m));
	m.insert(m.end(), 3, 0);
	CHECK(rejected(m));
	CHECK(!StunParseBindingResponse(nullptr, 0, kRfcStunId, address, &port, &error));

	// an answer to somebody else's request
	StunTransactionId other = kRfcStunId;
	other[11] ^= 1;
	error.clear();
	CHECK(!StunParseBindingResponse(good.data(), good.size(), other, address, &port, &error));
	CHECK(!error.empty());

	// not the magic cookie
	m = good;
	m[5] ^= 0x10;
	CHECK(rejected(m));

	// a request, an indication, and no STUN at all
	m = good;
	m[0] = 0x00;
	m[1] = 0x01;
	CHECK(rejected(m));
	m[1] = 0x11;
	CHECK(rejected(m));
	m[0] = 0x81;
	m[1] = 0x01;
	CHECK(rejected(m));

	// the server says no
	m = StunMessage(kStunError, id, { StunAttr(0x0009, { 0, 0, 4, 20, 'n', 'o' }) });
	CHECK(rejected(m));
	error.clear();
	CHECK(!StunParseBindingResponse(m.data(), m.size(), kRfcStunId, address, &port, &error));
	CHECK(error.find("420") != std::string::npos);
	// ... even if it adds an address
	CHECK(rejected(StunMessage(kStunError, id, { StunAttr(kStunXorMapped, StunAddress(true, id, kStunTestIPv4, 40001)) })));

	// success without an address
	CHECK(rejected(StunMessage(kStunSuccess, id, {})));
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(0x8022, { 'x' }) })));

	// an attribute that claims to be longer than the message
	m = good;
	m[23] = 200;
	CHECK(rejected(m));

	// address attributes that make no sense: unknown family, too short for the family, no address
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(kStunXorMapped, { 0, 3, 0x12, 0x34, 1, 2, 3, 4 }) })));
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(kStunXorMapped, { 0, 1, 0x12, 0x34, 1, 2, 3 }) })));
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(kStunXorMapped, { 0, 2, 0x12, 0x34, 1, 2, 3, 4, 5, 6, 7, 8 }) })));
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(kStunMapped, { 0, 1 }) })));
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(kStunMapped, StunAddress(false, id, { 0, 0, 0, 0 }, 1234)) })));
	CHECK(rejected(StunMessage(kStunSuccess, id, { StunAttr(kStunXorMapped, StunAddress(true, id, std::vector<uint8_t>(16, 0), 1234)) })));

	// whatever arrives, the parser neither crashes nor reads past the end
	std::mt19937 rng(7);
	for(int i = 0; i < 4000; i++)
	{
		std::vector<uint8_t> junk;
		if(i % 2)
		{
			junk.resize(rng() % 200);
			for(auto &v : junk)
				v = static_cast<uint8_t>(rng());
		}
		else
		{
			// a real answer with a few bytes changed gets much further into the parser
			junk.assign(kRfcStunAnswerIPv6, kRfcStunAnswerIPv6 + sizeof(kRfcStunAnswerIPv6));
			int changes = 1 + static_cast<int>(rng() % 3);
			for(int k = 0; k < changes; k++)
				junk[rng() % junk.size()] = static_cast<uint8_t>(rng());
			if(rng() % 4 == 0)
				junk.resize(rng() % junk.size());
		}
		// in a buffer of exactly this size, so that a memory checker sees a read past the end
		std::unique_ptr<uint8_t[]> exact(new uint8_t[junk.size() ? junk.size() : 1]);
		if(!junk.empty())
			std::memcpy(exact.get(), junk.data(), junk.size());
		std::string addr;
		if(StunParseBindingResponse(exact.get(), junk.size(), kRfcStunId, addr, &port, &error))
			CHECK(!addr.empty());
	}
}

TEST(stun_server_text)
{
	StunServer s;
	CHECK(ParseStunServer("stun.example.org", s) && s.host == "stun.example.org" && s.port == 3478);
	CHECK(ParseStunServer("  stun.example.org:19302\n", s) && s.host == "stun.example.org" && s.port == 19302);
	CHECK(ParseStunServer("192.0.2.1:3479", s) && s.host == "192.0.2.1" && s.port == 3479);
	CHECK(ParseStunServer("2001:db8::1", s) && s.host == "2001:db8::1" && s.port == 3478);
	CHECK(ParseStunServer("[2001:db8::1]", s) && s.host == "2001:db8::1" && s.port == 3478);
	CHECK(ParseStunServer("[2001:db8::1]:5000", s) && s.host == "2001:db8::1" && s.port == 5000);

	s.host = "untouched";
	s.port = 7;
	CHECK(!ParseStunServer("", s));
	CHECK(!ParseStunServer("   ", s));
	CHECK(!ParseStunServer(":3478", s));
	CHECK(!ParseStunServer("host:", s));
	CHECK(!ParseStunServer("host:0", s));
	CHECK(!ParseStunServer("host:65536", s));
	CHECK(!ParseStunServer("host:12x", s));
	CHECK(!ParseStunServer("[2001:db8::1", s));
	CHECK(!ParseStunServer("[2001:db8::1]5000", s));
	CHECK(!ParseStunServer("[2001:db8::1]:", s));
	CHECK(!ParseStunServer("[]:5000", s));
	CHECK(!ParseStunServer("stun://host", s));
	CHECK(!ParseStunServer("two words", s));
	CHECK(s.host == "untouched" && s.port == 7);

	// the servers asked without a setting can be read the same way
	std::vector<StunServer> defaults = DefaultStunServers();
	CHECK(defaults.size() >= 2);
	for(const StunServer &d : defaults)
	{
		StunServer again;
		CHECK(ParseStunServer(d.host + ":" + std::to_string(d.port), again) && again.host == d.host && again.port == d.port);
	}
}

TEST(global_ipv6_addresses)
{
	CHECK(IsGlobalIPv6Address("2a02:8109:9a40:1b3c:1c2d:3e4f:5a6b:7c8d"));
	CHECK(IsGlobalIPv6Address("2003:e2:af12:3400::17"));
	CHECK(IsGlobalIPv6Address("2600::1"));
	CHECK(!IsGlobalIPv6Address("fe80::1c2d:3e4f:5a6b:7c8d")); // only on the own link
	CHECK(!IsGlobalIPv6Address("fd12:3456:789a::1"));         // only on the own site
	CHECK(!IsGlobalIPv6Address("fc00::1"));
	CHECK(!IsGlobalIPv6Address("::1"));
	CHECK(!IsGlobalIPv6Address("::"));
	CHECK(!IsGlobalIPv6Address("ff02::1"));
	CHECK(!IsGlobalIPv6Address("::ffff:192.0.2.1"));
	CHECK(!IsGlobalIPv6Address("2001:db8::1"));                      // documentation
	CHECK(!IsGlobalIPv6Address("2001:0:53aa:64c:0:fbff:ad4d:21a9")); // Teredo
	CHECK(!IsGlobalIPv6Address("2002:c000:201::1"));                 // 6to4
	CHECK(!IsGlobalIPv6Address("192.0.2.1"));
	CHECK(!IsGlobalIPv6Address("not an address"));
	CHECK(!IsGlobalIPv6Address(""));

	const uint8_t v4[4] = { 192, 0, 2, 1 };
	const uint8_t v6[16] = { 0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	CHECK(AddressBytesToString(v4, 4) == "192.0.2.1");
	CHECK(AddressBytesToString(v6, 16) == "2001:db8::1");
	CHECK(AddressBytesToString(v6, 5).empty());
	CHECK(AddressBytesToString(nullptr, 4).empty());

	// Whether this machine has one depends on where the test runs; what it reports must be one
	std::string mine = GuessGlobalIPv6Address();
	CHECK(mine.empty() || IsGlobalIPv6Address(mine));
	std::printf("    this machine has %s global IPv6 address\n", mine.empty() ? "no" : "a");
}

/**
 * A STUN server on the loopback interface that answers whatever the test tells it to.
 *
 * About the numbers of requests checked below: a client that gets no answer in
 * time rightly asks again, and on a machine busy with other things "in time"
 * can be missed by a thread that simply was not woken up. So the tests that
 * want an exact number give the client far more time than it will need, and
 * the others accept one request more.
 */
struct FakeStunServer
{
	// The datagrams to send back for the n-th request (counting from 1) with this transaction id
	using Responder = std::function<Datagrams(int n, const uint8_t *id)>;
	// For what the server itself cannot do, like an answer from another address
	using Observer = std::function<void(const uint8_t *id, const Address &from)>;

	UdpSocket socket;
	std::thread thread;
	std::atomic<bool> quit{false};
	std::atomic<int> requests{0};
	std::atomic<int> malformed{0};
	uint16_t port = 0;

	explicit FakeStunServer(Responder responder, Observer observer = nullptr)
	{
		std::string error;
		if(!socket.Bind(0, &error))
			std::printf("    fake STUN server: %s\n", error.c_str());
		port = socket.LocalPort();
		thread = std::thread([this, responder, observer] {
			uint8_t buf[1500];
			while(!quit)
			{
				Address from;
				int r = socket.RecvFrom(buf, sizeof(buf), from, 10);
				if(r <= 0)
					continue;
				// A Binding Request without attributes, as RFC 5389 wants it
				static const uint8_t header[8] = { 0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xa4, 0x42 };
				if(r != 20 || std::memcmp(buf, header, 8) != 0)
				{
					malformed++;
					continue;
				}
				int n = ++requests;
				if(observer)
					observer(buf + 8, from);
				for(const auto &datagram : responder(n, buf + 8))
				{
					// An empty vector stands for an empty datagram, which still needs a buffer to point at
					static const uint8_t nothing = 0;
					socket.SendTo(datagram.empty() ? &nothing : datagram.data(), datagram.size(), from);
				}
			}
		});
	}

	~FakeStunServer()
	{
		quit = true;
		thread.join();
	}

	/** For requests that may still be on their way when the client has given up. */
	bool WaitForRequests(int count)
	{
		return WaitFor([&] { return requests >= count; }, 2000) && requests == count;
	}
};

// Long enough that the client never asks twice when the first answer comes
static const uint32_t kStunPlenty = 30000;

TEST(net_stun_finds_the_public_address)
{
	{
		FakeStunServer server([](int, const uint8_t *id) {
			return Datagrams{ StunMessage(kStunSuccess, id,
				{ StunAttr(0x8022, { 't', 'e', 's', 't' }), StunAttr(kStunXorMapped, StunAddress(true, id, kStunTestIPv4, 40001)) }) };
		});
		std::string address, error;
		uint16_t port = 0;
		CHECK(StunQuery("127.0.0.1", server.port, kStunPlenty, address, &port, &error));
		CHECK(address == "198.51.100.23" && port == 40001);
		CHECK(server.requests == 1 && server.malformed == 0);
		// asked for by kind of address, and without wanting the port or a reason
		address.clear();
		CHECK(StunQuery("127.0.0.1", server.port, kStunPlenty, address, nullptr, nullptr, StunFamily::IPv4));
		CHECK(address == "198.51.100.23");
		CHECK(server.requests == 2 && server.malformed == 0);
		// 127.0.0.1 has no IPv6 address to ask
		address = "untouched";
		CHECK(!StunQuery("127.0.0.1", server.port, kStunPlenty, address, &port, &error, StunFamily::IPv6));
		CHECK(address == "untouched" && !error.empty());
		CHECK(server.requests == 2);
	}
	{
		// an old server: only the plain attribute
		FakeStunServer server([](int, const uint8_t *id) {
			return Datagrams{ StunMessage(kStunSuccess, id, { StunAttr(kStunMapped, StunAddress(false, id, { 203, 0, 113, 7 }, 9410)) }) };
		});
		std::string address, error;
		uint16_t port = 0;
		CHECK(StunQuery("127.0.0.1", server.port, kStunPlenty, address, &port, &error));
		CHECK(address == "203.0.113.7" && port == 9410);
	}
	{
		// an IPv6 address in the answer
		FakeStunServer server([](int, const uint8_t *id) { return Datagrams{ StunAnswer(id, kStunTestIPv6, 50000) }; });
		std::string address, error;
		uint16_t port = 0;
		CHECK(StunQuery("127.0.0.1", server.port, kStunPlenty, address, &port, &error));
		CHECK(address == "2001:db8:85a3::8a2e:370:7334" && port == 50000);
	}
}

TEST(net_stun_over_ipv6)
{
	FakeStunServer server([](int, const uint8_t *id) { return Datagrams{ StunAnswer(id, kStunTestIPv6, 50000) }; });
	// Not every machine that runs the tests has IPv6, not even on the loopback interface
	std::vector<Address> loopback;
	UdpSocket probe;
	uint8_t byte = 0;
	bool have_ipv6 = Resolve("::1", server.port, loopback, nullptr) && probe.OpenFor(loopback[0], nullptr)
		&& probe.SendTo(&byte, 1, loopback[0]) && WaitFor([&] { return server.malformed == 1; }, 300);
	if(!have_ipv6)
	{
		std::printf("    skipped: no IPv6 on the loopback interface\n");
		return;
	}
	std::string address, error;
	uint16_t port = 0;
	CHECK(StunQuery("::1", server.port, kStunPlenty, address, &port, &error, StunFamily::IPv6));
	CHECK(address == "2001:db8:85a3::8a2e:370:7334" && port == 50000);
	CHECK(server.requests == 1);
	address.clear();
	CHECK(StunQuery("::1", server.port, kStunPlenty, address, &port, &error));
	CHECK(address == "2001:db8:85a3::8a2e:370:7334");
	// ::1 has no IPv4 address to ask
	address = "untouched";
	CHECK(!StunQuery("::1", server.port, kStunPlenty, address, &port, &error, StunFamily::IPv4));
	CHECK(address == "untouched" && !error.empty());
	CHECK(server.requests == 2);
}

TEST(net_stun_repeats_a_lost_request)
{
	// the first request "gets lost"
	FakeStunServer server([](int n, const uint8_t *id) {
		return n >= 2 ? Datagrams{ StunAnswer(id, kStunTestIPv4, 40001) } : Datagrams{};
	});
	std::string address, error;
	uint16_t port = 0;
	uint64_t start = NowMs();
	CHECK(StunQuery("127.0.0.1", server.port, 1400, address, &port, &error));
	uint64_t took = NowMs() - start;
	CHECK(address == "198.51.100.23" && port == 40001);
	CHECK(server.requests == 2 || server.requests == 3);
	// the second request goes out after a seventh of the time
	CHECK(took >= 190);
}

TEST(net_stun_ignores_answers_that_are_not_ours)
{
	const std::vector<uint8_t> wrong = { 203, 0, 113, 66 };
	// an answer to a request we never made, noise, half an answer and nothing at all
	auto not_ours = [wrong](const uint8_t *id) {
		uint8_t other[12];
		std::memcpy(other, id, 12);
		other[0] ^= 0x80;
		std::vector<uint8_t> half = StunAnswer(id, wrong, 2);
		half.resize(half.size() - 3);
		return Datagrams{ StunAnswer(other, wrong, 1), { 0xde, 0xad, 0xbe, 0xef, 0x00 }, half, {} };
	};
	{
		// only such answers: the wrong address is never taken, the request is repeated, and then it is over
		FakeStunServer server([&](int, const uint8_t *id) { return not_ours(id); });
		std::string address = "untouched", error;
		uint16_t port = 7;
		uint64_t start = NowMs();
		CHECK(!StunQuery("127.0.0.1", server.port, 350, address, &port, &error));
		uint64_t took = NowMs() - start;
		CHECK(address == "untouched" && port == 7);
		CHECK(!error.empty());
		CHECK(took >= 330 && took < 5000);
		CHECK(server.WaitForRequests(3));
	}
	{
		// the real answer after them is found
		FakeStunServer server([&](int, const uint8_t *id) {
			Datagrams out = not_ours(id);
			out.push_back(StunAnswer(id, kStunTestIPv4, 40001));
			return out;
		});
		std::string address, error;
		uint16_t port = 0;
		CHECK(StunQuery("127.0.0.1", server.port, kStunPlenty, address, &port, &error));
		CHECK(address == "198.51.100.23" && port == 40001);
		CHECK(server.requests == 1);
	}
	{
		// Somebody else who has seen the request answers it, with the right transaction id but
		// from another address than the one asked. That does not count; the server's own
		// answer to the repeated request does.
		UdpSocket stranger;
		CHECK(stranger.Bind(0, nullptr));
		std::atomic<int> forged{0};
		FakeStunServer server(
			[](int n, const uint8_t *id) { return n >= 2 ? Datagrams{ StunAnswer(id, kStunTestIPv4, 40001) } : Datagrams{}; },
			[&](const uint8_t *id, const Address &from) {
				std::vector<uint8_t> lie = StunAnswer(id, wrong, 3);
				if(stranger.SendTo(lie.data(), lie.size(), from))
					forged++;
			});
		std::string address, error;
		uint16_t port = 0;
		CHECK(StunQuery("127.0.0.1", server.port, 1400, address, &port, &error));
		CHECK(address == "198.51.100.23" && port == 40001);
		CHECK(forged >= 2);
	}
}

TEST(net_stun_gives_up_after_the_timeout)
{
	{
		// a server that never answers
		FakeStunServer server([](int, const uint8_t *) { return Datagrams{}; });
		std::string address = "untouched", error;
		uint16_t port = 7;
		uint64_t start = NowMs();
		CHECK(!StunQuery("127.0.0.1", server.port, 420, address, &port, &error));
		uint64_t took = NowMs() - start;
		CHECK(address == "untouched" && port == 7);
		CHECK(error.find("No answer") != std::string::npos);
		CHECK(took >= 400 && took < 5000);
		// sent three times: at once, after 1/7 and after 3/7 of the time
		CHECK(server.WaitForRequests(3));
		CHECK(server.malformed == 0);
	}
	{
		// nobody there at all
		uint16_t closed_port = 0;
		{
			UdpSocket s;
			CHECK(s.Bind(0, nullptr));
			closed_port = s.LocalPort();
		}
		std::string address = "untouched", error;
		uint64_t start = NowMs();
		CHECK(!StunQuery("127.0.0.1", closed_port, 200, address, nullptr, &error));
		CHECK(address == "untouched" && !error.empty());
		CHECK(NowMs() - start < 5000);
	}
}

TEST(net_stun_server_that_refuses)
{
	FakeStunServer server([](int, const uint8_t *id) {
		return Datagrams{ StunMessage(kStunError, id, { StunAttr(0x0009, { 0, 0, 5, 0, 'b', 'u', 's', 'y' }) }) };
	});
	std::string address = "untouched", error;
	uint64_t start = NowMs();
	CHECK(!StunQuery("127.0.0.1", server.port, kStunPlenty, address, nullptr, &error));
	// a clear no is not waited out
	CHECK(NowMs() - start < 10000);
	CHECK(address == "untouched");
	CHECK(error.find("500") != std::string::npos);
	CHECK(server.requests == 1);
}

TEST(net_stun_asks_the_next_server_when_one_is_silent)
{
	FakeStunServer silent([](int, const uint8_t *) { return Datagrams{}; });
	FakeStunServer refusing([](int, const uint8_t *id) { return Datagrams{ StunMessage(kStunError, id, {}) }; });
	FakeStunServer working([](int, const uint8_t *id) { return Datagrams{ StunAnswer(id, kStunTestIPv4, 40001) }; });
	FakeStunServer spare([](int, const uint8_t *id) { return Datagrams{ StunAnswer(id, { 203, 0, 113, 66 }, 1) }; });
	std::vector<StunServer> servers = {
		{ "127.0.0.1", silent.port }, { "127.0.0.1", refusing.port }, { "127.0.0.1", working.port }, { "127.0.0.1", spare.port } };
	std::string address, error;
	uint16_t port = 0;
	CHECK(StunQueryFirst(servers, 280, address, &port, &error, StunFamily::IPv4));
	CHECK(address == "198.51.100.23" && port == 40001);
	// every server before the one that answers was asked, none after it
	CHECK(silent.WaitForRequests(3));
	CHECK(refusing.requests >= 1 && working.requests >= 1 && spare.requests == 0);

	// nobody answers: the reason is the last server's
	servers = { { "127.0.0.1", refusing.port }, { "127.0.0.1", silent.port } };
	address = "untouched";
	CHECK(!StunQueryFirst(servers, 280, address, &port, &error));
	CHECK(address == "untouched" && error.find("No answer") != std::string::npos);
	error.clear();
	CHECK(!StunQueryFirst({}, 280, address, &port, &error));
	CHECK(address == "untouched" && !error.empty());
}

// ---------------------------------------------------------------- chat

TEST(chat_message_round_trip)
{
	ChatMessage m;
	m.seq = 7;
	m.up_id = 3;
	m.slot = 2;
	m.flags = kChatHistory;
	m.time_ms = 1795000000123ull;
	m.name = "Nova";
	m.text = "gg \xF0\x9F\x8E\xAE https://example.com/a";
	m.embed.url = "https://example.com/a";
	m.embed.site = "Example";
	m.embed.title = "A page";
	m.embed.description = "Something to read";
	m.embed.image.hash[0] = 9;
	m.embed.image.size = 1234;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteChatMessage(w, m);
	CHECK(buf.size() <= kMaxPayload);
	ChatMessage back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadChatMessage(r, back));
	CHECK(back.seq == 7 && back.up_id == 3 && back.slot == 2 && back.flags == kChatHistory);
	CHECK(back.time_ms == m.time_ms && back.name == "Nova" && back.text == m.text);
	CHECK(back.embed.url == m.embed.url && back.embed.site == "Example" && back.embed.title == "A page");
	CHECK(back.embed.description == m.embed.description && back.embed.image == m.embed.image);

	// the largest message still fits one packet
	ChatMessage big;
	big.name = std::string(100, 'n');
	big.text = std::string(5000, 'x');
	big.embed.url = std::string(1000, 'u');
	big.embed.site = std::string(1000, 's');
	big.embed.title = std::string(1000, 't');
	big.embed.description = std::string(1000, 'd');
	big.embed.image.size = 100;
	buf.clear();
	ByteWriter w2(buf);
	WriteChatMessage(w2, big);
	CHECK(buf.size() <= kMaxPayload);
	ByteReader r2(buf.data(), buf.size());
	CHECK(ReadChatMessage(r2, back));
	CHECK(back.text.size() == kMaxChatText && back.embed.url.size() == kMaxChatUrl);

	// nothing to say is not a message
	ChatMessage empty;
	buf.clear();
	ByteWriter w3(buf);
	WriteChatMessage(w3, empty);
	ByteReader r3(buf.data(), buf.size());
	CHECK(!ReadChatMessage(r3, back));
}

TEST(chat_text_is_cut_between_characters)
{
	std::string s = "ab\xC3\xA4\xF0\x9F\x98\x80"; // a b ä 😀
	CHECK(TruncateUtf8(s, 100) == s);
	CHECK(TruncateUtf8(s, 3) == "ab");
	CHECK(TruncateUtf8(s, 4) == "ab\xC3\xA4");
	CHECK(TruncateUtf8(s, 7) == "ab\xC3\xA4");
	CHECK(TruncateUtf8(s, 8) == s);
	CHECK(TruncateUtf8(s, 0).empty());
}

TEST(a_name_holds_no_tag_and_no_half_character)
{
	CHECK(PlainName("Nova") == "Nova");
	CHECK(PlainName("No\nva\x7f \xC3\xA4") == "Nova \xC3\xA4");
	CHECK(PlainName("<b>Nova</b>") == "\xE2\x80\xB9" "b\xE2\x80\xBANova\xE2\x80\xB9/b\xE2\x80\xBA");
	CHECK(PlainName(PlainName("I <3 it")) == "I \xE2\x80\xB9" "3 it");
	// Longer for it, but never too long, and cut between characters
	const std::string many = PlainName(std::string(kMaxNameLength, '<'));
	CHECK(many.size() == kMaxNameLength / 3 * 3);
	const std::string umlauts = PlainName("x" + std::string("\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4"
		"\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4"));
	CHECK(umlauts.size() == kMaxNameLength - 1);

	// The same as they are read, whichever host they come from
	SessionState s;
	s.participants.push_back({ 0, kParticipantHost, "<i>Host</i>" });
	s.participants.push_back({ 1, 0, "Leo" });
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	SessionState back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, back) && back.participants.size() == 2);
	CHECK(back.participants[0].name == PlainName("<i>Host</i>") && back.participants[1].name == "Leo");
	ChatMessage m;
	m.name = "<i>Host</i>";
	m.text = "1 < 2";
	buf.clear();
	ByteWriter wm(buf);
	WriteChatMessage(wm, m);
	ChatMessage said;
	ByteReader rm(buf.data(), buf.size());
	CHECK(ReadChatMessage(rm, said) && said.name == PlainName("<i>Host</i>") && said.text == "1 < 2");
}

TEST(net_chat_reaches_everyone_and_newcomers_get_what_was_said)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A");
	TestGuest b(h.MakeInvite(), "B");
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	uint8_t slot_a = a.client->Welcome().slot;

	uint32_t id = a.client->SendChat("hello from A", ChatEmbed(), {});
	CHECK(id != 0);
	CHECK(WaitFor([&] { return b.Chats().size() == 1 && a.Chats().size() == 1; }, 2000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.chats.size() == 1;
	}, 2000));
	ChatMessage got = b.Chats()[0];
	CHECK(got.text == "hello from A" && got.slot == slot_a && got.name == "A" && got.time_ms > 0 && !(got.flags & kChatHistory));
	// the writer recognises its own message
	CHECK(a.Chats()[0].up_id == id && a.Chats()[0].slot == slot_a);

	ChatMessage mine = h.host->SendChat("hello from the host", ChatEmbed(), {});
	CHECK(mine.seq != 0 && mine.slot == 0 && mine.name == "Host");
	CHECK(WaitFor([&] { return a.Chats().size() == 2 && b.Chats().size() == 2; }, 2000));
	CHECK(b.Chats()[1].text == "hello from the host" && b.Chats()[1].slot == 0 && b.Chats()[1].seq > got.seq);

	// a newcomer gets both, marked as said before it came
	TestGuest c(h.MakeInvite(), "C");
	CHECK(c.Connect());
	CHECK(WaitFor([&] { return c.Chats().size() == 2; }, 2000));
	std::vector<ChatMessage> history = c.Chats();
	CHECK(history[0].text == "hello from A" && (history[0].flags & kChatHistory));
	CHECK(history[1].text == "hello from the host" && (history[1].flags & kChatHistory));
	SleepMs(600);
	CHECK(c.Chats().size() == 2); // acknowledged, so nothing comes twice
}

TEST(net_chat_gets_through_heavy_loss_exactly_once)
{
	TestHost h;
	// The loss hits everything the host sends, the session state too: the guests are
	// given the app's own patience, so that a slow machine (the Windows build runs
	// these under wine on a busy runner) does not count as a lost host
	TestGuest a(h.MakeInvite(), "A", kWantAll, 3000, {}, 0, 6000);
	TestGuest b(h.MakeInvite(), "B", kWantAll, 3000, {}, 0, 6000);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	h.host->SetSimulatedLoss(0.4, 11);
	a.client->SetSimulatedLoss(0.4, 12);
	for(int i = 0; i < 10; i++)
		a.client->SendChat("message " + std::to_string(i), ChatEmbed(), {});
	CHECK(WaitFor([&] { return b.Chats().size() >= 10; }, 18000));
	CHECK(a.disconnects == 0 && b.disconnects == 0);
	SleepMs(1500);
	std::vector<ChatMessage> got = b.Chats();
	CHECK(got.size() == 10);
	std::vector<std::string> texts;
	for(const ChatMessage &m : got)
		texts.push_back(m.text);
	std::sort(texts.begin(), texts.end());
	bool all = texts.size() == 10;
	for(int i = 0; all && i < 10; i++)
		all = texts[static_cast<size_t>(i)] == "message " + std::to_string(i);
	CHECK(all);
	h.host->SetSimulatedLoss(0.0);
	a.client->SetSimulatedLoss(0.0);
}

TEST(chat_reactions_are_emoji)
{
	CHECK(ValidReaction("👍"));
	CHECK(ValidReaction("❤️"));
	CHECK(ValidReaction("👍🏽"));
	CHECK(ValidReaction("1️⃣"));
	CHECK(!ValidReaction(""));
	CHECK(!ValidReaction("a"));
	CHECK(!ValidReaction("1"));
	CHECK(!ValidReaction("ok"));
	CHECK(!ValidReaction(" 👍"));
	CHECK(!ValidReaction("<img>"));
	CHECK(!ValidReaction(std::string("\xff\xfe")));
	CHECK(!ValidReaction("👍👍👍👍👍"));
	// Emoji of every kind, and nothing that only looks like one
	CHECK(ValidReaction("❤️‍🔥"));
	CHECK(ValidReaction("🇩🇪"));
	CHECK(ValidReaction("#️⃣"));
	CHECK(ValidReaction("*⃣"));
	CHECK(ValidReaction("‼️"));
	CHECK(ValidReaction("⬆️"));
	CHECK(ValidReaction("🫶"));
	CHECK(!ValidReaction("é"));
	CHECK(!ValidReaction("日本"));
	CHECK(!ValidReaction("ок"));
	CHECK(!ValidReaction("1👍"));
	CHECK(!ValidReaction("👍1"));
	CHECK(!ValidReaction("1\xe2\x83\xa3x"));
	CHECK(!ValidReaction("\xe2\x83\xa3"));
	CHECK(!ValidReaction("\xef\xb8\x8f"));
	CHECK(!ValidReaction("\xe2\x80\x8d"));
	CHECK(!ValidReaction("👍\xe2\x80\x8b"));
	CHECK(!ValidReaction("👍\xe2\x80\xae"));
	CHECK(!ValidReaction(std::string("\xc1\x81")));
	CHECK(!ValidReaction(std::string("\xf0\x80\x80\xb1\xe2\x83\xa3")));
	ChatMarks marks;
	ChatMark m;
	m.kind = ChatMarkKind::Reaction;
	m.slot = 2;
	m.seq = 7;
	m.emoji = "🔥";
	CHECK(ApplyChatMark(marks, m));
	CHECK(!ApplyChatMark(marks, m));
	CHECK(marks.reactions[7]["🔥"] == std::vector<uint8_t>{ 2 });
	m.on = false;
	CHECK(ApplyChatMark(marks, m) && marks.reactions.empty());
}

TEST(net_chat_read_marks_and_reactions_reach_everyone)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll, 3000, {}, 0, 6000);
	TestGuest b(h.MakeInvite(), "B", kWantAll, 3000, {}, 0, 6000);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t slot_a = a.client->Welcome().slot;
	const uint8_t slot_b = b.client->Welcome().slot;
	a.client->SendChat("first", ChatEmbed(), {});
	CHECK(WaitFor([&] { return b.Chats().size() == 1; }, 2000));
	const uint32_t seq = b.Chats()[0].seq;

	// Read marks and reactions, also through heavy loss
	h.host->SetSimulatedLoss(0.4, 21);
	b.client->SetSimulatedLoss(0.4, 22);
	b.client->SetChatRead(seq);
	b.client->React(seq, "🔥", true);
	b.client->React(seq, "👍", true);
	h.host->React(seq, "🔥", true);
	CHECK(WaitFor([&] {
		const ChatMarks m = a.client->GetChatMarks();
		const auto r = m.reactions.find(seq);
		return m.read.count(slot_b) && m.read.at(slot_b) == seq && r != m.reactions.end() && r->second.count("🔥")
			&& r->second.at("🔥").size() == 2 && r->second.count("👍");
	}, 15000));
	h.host->SetSimulatedLoss(0.0);
	b.client->SetSimulatedLoss(0.0);
	// The host has the same
	CHECK(WaitFor([&] { return h.host->GetChatMarks().reactions[seq].size() == 2; }, 3000));

	// Taken back
	b.client->React(seq, "👍", false);
	CHECK(WaitFor([&] { return a.client->GetChatMarks().reactions[seq].count("👍") == 0; }, 3000));

	// Given and taken back at once, and the taking back lost: the host's mark for the giving comes
	// in between, and the taking back is still sent again
	b.client->React(seq, "😎", true);
	b.client->SetSimulatedLoss(1.0, 23);
	b.client->React(seq, "😎", false);
	CHECK(WaitFor([&] { return b.client->GetChatMarks().reactions[seq].count("😎") == 1; }, 2000));
	b.client->SetSimulatedLoss(0.0);
	CHECK(WaitFor([&] { return h.host->GetChatMarks().reactions[seq].count("😎") == 0; }, 3000));
	CHECK(WaitFor([&] { return b.client->GetChatMarks().reactions[seq].count("😎") == 0; }, 3000));

	// The limits: a fourth reaction of one player is refused
	b.client->React(seq, "😂", true);
	b.client->React(seq, "😮", true);
	b.client->React(seq, "😢", true);
	SleepMs(800);
	size_t of_b = 0;
	const ChatMarks host_marks = h.host->GetChatMarks();
	for(const auto &kind : host_marks.reactions.at(seq))
		of_b += std::count(kind.second.begin(), kind.second.end(), slot_b);
	CHECK(of_b == 3);

	// A newcomer gets how it stands
	TestGuest c(h.MakeInvite(), "C");
	CHECK(c.Connect());
	CHECK(WaitFor([&] {
		const ChatMarks m = c.client->GetChatMarks();
		return m.read.count(slot_b) && m.reactions.count(seq) && m.reactions.at(seq).count("🔥");
	}, 3000));

	// Who leaves takes their mark and reactions along
	b.client->Stop();
	CHECK(WaitFor([&] {
		const ChatMarks m = a.client->GetChatMarks();
		bool any_b = m.read.count(slot_b) > 0;
		for(const auto &message : m.reactions)
			for(const auto &kind : message.second)
				any_b = any_b || std::count(kind.second.begin(), kind.second.end(), slot_b) > 0;
		return !any_b;
	}, 8000));
	CHECK(slot_a != slot_b);
}

TEST(chat_reply_is_read_by_versions_without_it)
{
	// The reply is last: without its four bytes the packet is what versions before it wrote
	ChatMessage m;
	m.seq = 4;
	m.text = "same here";
	m.reply = 3;
	std::vector<uint8_t> with;
	ByteWriter w(with);
	WriteChatMessage(w, m);
	ByteReader r(with.data(), with.size());
	ChatMessage back;
	CHECK(ReadChatMessage(r, back) && back.reply == 3 && back.text == "same here");
	std::vector<uint8_t> old(with.begin(), with.end() - 4);
	ByteReader r2(old.data(), old.size());
	ChatMessage from_old;
	CHECK(ReadChatMessage(r2, from_old) && from_old.reply == 0 && from_old.text == "same here");
	// With a preview too
	m.embed.url = "https://example.com/";
	m.embed.title = "Example";
	std::vector<uint8_t> embedded;
	ByteWriter w3(embedded);
	WriteChatMessage(w3, m);
	ByteReader r3(embedded.data(), embedded.size());
	CHECK(ReadChatMessage(r3, back) && back.reply == 3 && back.embed.title == "Example");
	// A deleted mark
	ChatMarks marks;
	ChatMark react;
	react.kind = ChatMarkKind::Reaction;
	react.slot = 1;
	react.seq = 4;
	react.emoji = "👍";
	CHECK(ApplyChatMark(marks, react));
	ChatMark gone;
	gone.kind = ChatMarkKind::Deleted;
	gone.slot = 0;
	gone.seq = 4;
	gone.mark = 9;
	std::vector<uint8_t> bytes;
	ByteWriter w4(bytes);
	WriteChatMark(w4, gone);
	ByteReader r4(bytes.data(), bytes.size());
	ChatMark read_back;
	CHECK(ReadChatMark(r4, read_back) && read_back.kind == ChatMarkKind::Deleted && read_back.seq == 4 && read_back.mark == 9);
	CHECK(ApplyChatMark(marks, read_back));
	CHECK(marks.deleted.count(4) == 1 && marks.reactions.empty());
	CHECK(!ApplyChatMark(marks, read_back));
	gone.seq = 0;
	std::vector<uint8_t> zero;
	ByteWriter w5(zero);
	WriteChatMark(w5, gone);
	ByteReader r5(zero.data(), zero.size());
	CHECK(!ReadChatMark(r5, read_back));
}

TEST(net_chat_replies_and_deleting)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A", kWantAll, 3000, {}, 0, 6000);
	TestGuest b(h.MakeInvite(), "B", kWantAll, 3000, {}, 0, 6000);
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	a.client->SendChat("who is in?", ChatEmbed(), {});
	CHECK(WaitFor([&] { return b.Chats().size() == 1; }, 2000));
	const uint32_t question = b.Chats()[0].seq;

	// A reply, and one to a message nobody has: no reply
	b.client->SendChat("me!", ChatEmbed(), {}, question);
	b.client->SendChat("and?", ChatEmbed(), {}, 999);
	CHECK(WaitFor([&] { return a.Chats().size() == 3; }, 2000));
	CHECK(a.Chats()[1].reply == question && a.Chats()[1].text == "me!");
	CHECK(a.Chats()[2].reply == 0);
	ChatMessage from_host = h.host->SendChat("great", ChatEmbed(), {}, question);
	CHECK(from_host.reply == question);
	CHECK(WaitFor([&] { return a.Chats().size() == 4; }, 2000));
	CHECK(a.Chats()[3].reply == question);

	// Deleting: only one's own, through loss, and it reaches everybody
	const uint32_t me = a.Chats()[1].seq;
	a.client->DeleteChat(me);
	SleepMs(600);
	CHECK(h.host->GetChatMarks().deleted.count(me) == 0);
	h.host->SetSimulatedLoss(0.4, 31);
	b.client->SetSimulatedLoss(0.4, 32);
	b.client->React(me, "🔥", true);
	CHECK(WaitFor([&] { return a.client->GetChatMarks().reactions.count(me) == 1; }, 8000));
	b.client->DeleteChat(me);
	CHECK(WaitFor([&] {
		const ChatMarks m = a.client->GetChatMarks();
		return m.deleted.count(me) == 1 && m.reactions.count(me) == 0;
	}, 15000));
	CHECK(WaitFor([&] { return b.client->GetChatMarks().deleted.count(me) == 1; }, 15000));
	h.host->SetSimulatedLoss(0.0);
	b.client->SetSimulatedLoss(0.0);
	CHECK(h.host->GetChatMarks().deleted.count(me) == 1);
	// The host deletes its own
	h.host->DeleteChat(from_host.seq);
	CHECK(WaitFor([&] { return b.client->GetChatMarks().deleted.count(from_host.seq) == 1; }, 3000));
	// A newcomer does not get them, nor answers to them that went
	TestGuest c(h.MakeInvite(), "C");
	CHECK(c.Connect());
	CHECK(WaitFor([&] { return c.Chats().size() == 2; }, 3000));
	SleepMs(300);
	CHECK(c.Chats().size() == 2);
	for(const ChatMessage &m : c.Chats())
		CHECK(m.seq != me && m.seq != from_host.seq);
	// No reply to a message that went
	a.client->SendChat("late", ChatEmbed(), {}, me);
	CHECK(WaitFor([&] { return c.Chats().size() == 3; }, 2000));
	CHECK(c.Chats()[2].reply == 0);
}

TEST(net_chat_link_preview_picture_travels)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "A");
	TestGuest b(h.MakeInvite(), "B");
	CHECK(a.Connect());
	CHECK(b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	std::vector<uint8_t> picture(5000);
	for(size_t i = 0; i < picture.size(); i++)
		picture[i] = static_cast<uint8_t>(i * 7);
	picture = AsJpeg(picture);
	ChatEmbed embed;
	embed.url = "https://example.com/clip";
	embed.title = "A clip";
	a.client->SendChat("look https://example.com/clip", embed, picture);
	CHECK(WaitFor([&] { return b.Chats().size() == 1; }, 2000));
	ChatMessage m = b.Chats()[0];
	CHECK(m.embed.Valid() && m.embed.title == "A clip" && m.embed.image.Valid());
	// it went from A to the host, and from the host to B
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(b.mutex);
		return b.chat_images.size() == 1;
	}, 3000));
	BlobData at_b = b.client->ChatImage(m.embed.image.hash);
	CHECK(at_b && *at_b == picture);
	BlobData at_host = h.host->ChatImage(m.embed.image.hash);
	CHECK(at_host && *at_host == picture);

	// the host's own preview goes straight out
	const std::vector<uint8_t> other = AsJpeg(std::vector<uint8_t>(300, 0x42));
	ChatEmbed host_embed;
	host_embed.url = "https://example.com/b";
	ChatMessage sent = h.host->SendChat("", host_embed, other);
	CHECK(sent.seq != 0 && sent.embed.image.Valid());
	CHECK(WaitFor([&] { return a.Chats().size() == 2; }, 2000));
	CHECK(WaitFor([&] {
		BlobData d = a.client->ChatImage(sent.embed.image.hash);
		return d && *d == other;
	}, 3000));
}

// ------------------------------------------------------------------ joining without a forwarded port

static Address Loopback(uint16_t port)
{
	Address a;
	ParseAddress("127.0.0.1", port, a);
	return a;
}

TEST(addresses_in_both_writings)
{
	Address v4, mapped, v6;
	CHECK(ParseAddress("192.0.2.7", 9410, v4));
	CHECK(ParseAddress("::ffff:192.0.2.7", 9410, mapped));
	CHECK(ParseAddress("2001:db8::7", 9410, v6));
	CHECK(!ParseAddress("example.org", 9410, v4) && !ParseAddress("", 1, v4));
	uint8_t a[16], b[16];
	CHECK(v4.Bytes(a) == 4 && mapped.Bytes(b) == 4 && std::memcmp(a, b, 4) == 0);
	CHECK(v6.Bytes(a) == 16);
	CHECK(v4.SameEndpoint(mapped) && mapped.SameEndpoint(v4));
	CHECK(v4 != mapped); // the plain comparison stays exact
	CHECK(!v4.SameEndpoint(v6));
	Address other_port;
	ParseAddress("192.0.2.7", 9411, other_port);
	CHECK(!v4.SameEndpoint(other_port));
	CHECK(Address::FromBytes(a, 16, 9410).SameEndpoint(v6));
	CHECK(!Address::FromBytes(a, 5, 9410).IsValid());
	CHECK(!Address().SameEndpoint(Address()));
	CHECK(mapped.ToString() == "192.0.2.7:9410");
}

TEST(net_one_socket_for_both_kinds_of_address)
{
	UdpSocket a, b;
	CHECK(a.Bind(0, nullptr) && b.Bind(0, nullptr));
	// an IPv4 address written the plain way goes out through a socket that is open for both
	const uint8_t hello[] = { 1, 2, 3 };
	CHECK(a.SendTo(hello, sizeof(hello), Loopback(b.LocalPort())));
	uint8_t buf[16];
	Address from;
	CHECK(b.RecvFrom(buf, sizeof(buf), from, 1000) == 3);
	CHECK(from.SameEndpoint(Loopback(a.LocalPort())));
	// and the answer finds its way with the address as it was received
	CHECK(b.SendTo(hello, 2, from));
	CHECK(a.RecvFrom(buf, sizeof(buf), from, 1000) == 2);
}

TEST(net_simulated_router_lets_in_only_answers)
{
	const uint8_t data[] = { 7 };
	uint8_t buf[16];
	Address from;
	{
		UdpSocket inside, outside, stranger;
		CHECK(inside.Bind(0, nullptr) && outside.Bind(0, nullptr) && stranger.Bind(0, nullptr));
		inside.SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		CHECK(outside.SendTo(data, 1, Loopback(inside.LocalPort())));
		CHECK(inside.RecvFrom(buf, sizeof(buf), from, 150) == 0); // nobody asked for this
		CHECK(inside.SendTo(data, 1, Loopback(outside.LocalPort())));
		CHECK(outside.SendTo(data, 1, Loopback(inside.LocalPort())));
		CHECK(inside.RecvFrom(buf, sizeof(buf), from, 1000) == 1);
		// the same machine, another port: still closed
		CHECK(stranger.SendTo(data, 1, Loopback(inside.LocalPort())));
		CHECK(inside.RecvFrom(buf, sizeof(buf), from, 150) == 0);
	}
	{
		UdpSocket inside, outside, other_port;
		CHECK(inside.Bind(0, nullptr) && outside.Bind(0, nullptr) && other_port.Bind(0, nullptr));
		inside.SetSimulatedFilter(UdpSocket::Filter::Address);
		CHECK(other_port.SendTo(data, 1, Loopback(inside.LocalPort())));
		CHECK(inside.RecvFrom(buf, sizeof(buf), from, 150) == 0);
		CHECK(inside.SendTo(data, 1, Loopback(outside.LocalPort())));
		// this kind of router only looks at the machine, not at the port
		CHECK(other_port.SendTo(data, 1, Loopback(inside.LocalPort())));
		CHECK(inside.RecvFrom(buf, sizeof(buf), from, 1000) == 1);
	}
}

TEST(meet_room_and_note)
{
	Secret secret = GenerateSecret();
	Secret other = GenerateSecret();
	std::string room = MeetRoomId(secret);
	CHECK(room.size() == kMeetRoomIdLength);
	CHECK(room.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos);
	CHECK(room == MeetRoomId(secret) && room != MeetRoomId(other));
	// the room does not give the key away, not even its text form
	CHECK(room != SecretToString(secret));

	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 0x1122334455667788ull;
	note.seq = 7;
	MeetCandidate c;
	c.kind = CandidateKind::Public;
	ParseAddress("203.0.113.7", 40123, c.address);
	note.candidates.push_back(c);
	c.kind = CandidateKind::Local;
	ParseAddress("192.168.1.20", 9410, c.address);
	note.candidates.push_back(c);
	c.kind = CandidateKind::IPv6;
	ParseAddress("2001:db8:12:34::5", 9410, c.address);
	note.candidates.push_back(c);

	std::string text, again;
	CHECK(SealMeetNote(secret, note, text) && SealMeetNote(secret, note, again));
	CHECK(!text.empty() && text.size() <= kMeetMaxNoteText);
	CHECK(text != again); // a fresh nonce every time
	MeetNote opened;
	CHECK(OpenMeetNote(secret, text, opened));
	CHECK(opened.role == MeetRole::Host && opened.peer_id == note.peer_id && opened.seq == 7);
	CHECK(opened.candidates.size() == 3 && opened.SameAddresses(note));
	CHECK(opened.candidates[2].address.ToString() == "[2001:db8:12:34::5]:9410");
	CHECK(OpenMeetNote(secret, again, opened) && opened.SameAddresses(note));

	// only with the invite's key, and only unchanged
	CHECK(!OpenMeetNote(other, text, opened));
	std::string changed = text;
	changed[changed.size() / 2] = changed[changed.size() / 2] == 'A' ? 'B' : 'A';
	CHECK(!OpenMeetNote(secret, changed, opened));
	CHECK(!OpenMeetNote(secret, text.substr(0, text.size() - 4), opened));
	CHECK(!OpenMeetNote(secret, "", opened) && !OpenMeetNote(secret, "not a note", opened));
	CHECK(!OpenMeetNote(secret, std::string(kMeetMaxNoteText + 1, 'A'), opened));

	// something else sealed with the same key is no note
	std::vector<uint8_t> packet;
	const uint8_t body[] = { 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0 };
	CHECK(SealHandshakePacket(DeriveMeetKey(secret), PacketType::Punch, body, sizeof(body), packet));
	CHECK(!OpenMeetNote(secret, Base64UrlEncode(packet.data(), packet.size()), opened));
	// while the same bytes as a note are one
	CHECK(SealHandshakePacket(DeriveMeetKey(secret), PacketType::MeetNote, body, sizeof(body), packet));
	CHECK(OpenMeetNote(secret, Base64UrlEncode(packet.data(), packet.size()), opened) && opened.candidates.empty());
	// a role that does not exist
	const uint8_t bad_role[] = { 1, 9, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0 };
	CHECK(SealHandshakePacket(DeriveMeetKey(secret), PacketType::MeetNote, bad_role, sizeof(bad_role), packet));
	CHECK(!OpenMeetNote(secret, Base64UrlEncode(packet.data(), packet.size()), opened));
	// an address that is cut off
	const uint8_t cut[] = { 1, 2, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 4, 203, 0 };
	CHECK(SealHandshakePacket(DeriveMeetKey(secret), PacketType::MeetNote, cut, sizeof(cut), packet));
	CHECK(!OpenMeetNote(secret, Base64UrlEncode(packet.data(), packet.size()), opened));
	// a kind of address from a later version is skipped, the others count
	const uint8_t later[] = { 1, 2, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 2,
		9, 4, 10, 0, 0, 1, 0x24, 0xc2, 1, 4, 198, 51, 100, 2, 0x24, 0xc2 };
	CHECK(SealHandshakePacket(DeriveMeetKey(secret), PacketType::MeetNote, later, sizeof(later), packet));
	CHECK(OpenMeetNote(secret, Base64UrlEncode(packet.data(), packet.size()), opened));
	CHECK(opened.candidates.size() == 1 && opened.candidates[0].address.ToString() == "198.51.100.2:9410");

	// never more addresses than the limit, however many are known
	MeetNote many;
	for(int i = 0; i < 20; i++)
	{
		ParseAddress("198.51.100." + std::to_string(i + 1), 9410, c.address);
		c.kind = CandidateKind::Public;
		many.candidates.push_back(c);
	}
	CHECK(SealMeetNote(secret, many, text) && text.size() <= kMeetMaxNoteText);
	CHECK(OpenMeetNote(secret, text, opened) && opened.candidates.size() == kMeetMaxCandidates);
}

TEST(meet_request_and_reply_text)
{
	CHECK(MeetRequestBody("ROOM", 0x1234, MeetRole::Host, "abc") == "v=1&room=ROOM&id=0000000000001234&role=h&note=abc");
	CHECK(MeetRequestBody("ROOM", 0xfedcba9876543210ull, MeetRole::Guest, "") == "v=1&room=ROOM&id=fedcba9876543210&role=g&note=");

	MeetReply reply;
	std::string error;
	CHECK(ParseMeetReply("psrpt-meet 1\npoll 3000\nnote AAA\nnote BBB\n", reply, &error));
	CHECK(reply.poll_ms == 3000 && reply.notes.size() == 2 && reply.notes[0] == "AAA" && reply.notes[1] == "BBB");
	// other line ends, lines of a later version, no notes at all
	CHECK(ParseMeetReply("psrpt-meet 1\r\nlater 1 2 3\r\nnote AAA\r\n\r\n", reply, &error));
	CHECK(reply.poll_ms == 0 && reply.notes.size() == 1 && reply.notes[0] == "AAA");
	CHECK(ParseMeetReply("psrpt-meet 1", reply, &error) && reply.notes.empty());
	CHECK(ParseMeetReply("psrpt-meet 1\npoll soon\npoll 99999999\n", reply, &error) && reply.poll_ms == 0);
	// what is no answer of a meeting point
	CHECK(!ParseMeetReply("", reply, &error) && !error.empty());
	CHECK(!ParseMeetReply("<!doctype html><html>Not found</html>", reply, &error));
	CHECK(!ParseMeetReply("psrpt-meet 1\nerror the room is full\n", reply, &error));
	CHECK(error.find("the room is full") != std::string::npos);
}

TEST(meet_worker_moves_to_a_new_key)
{
	Secret first = GenerateSecret();
	Secret second = GenerateSecret();
	std::mutex m;
	std::vector<std::string> bodies;
	MeetConfig config;
	config.url = "https://meet.example/psrpt_meet.php";
	config.host_poll_ms = 40;
	config.post = [&](const HttpRequest &request, HttpResponse &response, std::string *) {
		{
			std::lock_guard<std::mutex> lock(m);
			bodies.push_back(request.body);
		}
		response.status = 200;
		response.body = "psrpt-meet 1\npoll 40\n";
		return true;
	};
	MeetWorker worker(config, first, MeetRole::Host, nullptr);
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 5;
	worker.SetNote(note);
	auto sent_to = [&](const Secret &s) {
		std::lock_guard<std::mutex> lock(m);
		for(const std::string &b : bodies)
		{
			if(b.find("room=" + MeetRoomId(s) + "&") != std::string::npos)
				return true;
		}
		return false;
	};
	CHECK(WaitFor([&] { return sent_to(first); }, 1000));
	worker.SetSecret(second);
	CHECK(WaitFor([&] { return sent_to(second); }, 1000));
	worker.Stop();
	std::lock_guard<std::mutex> lock(m);
	// the note in the new room opens with the new key; the old room got an empty note once
	bool opened = false, left = false;
	for(const std::string &b : bodies)
	{
		const size_t at = b.find("&note=");
		std::string text = b.substr(at + 6);
		text = text.substr(0, text.find('&')); // a host's tally follows (MeetTallyFields)
		if(b.find("room=" + MeetRoomId(second) + "&") != std::string::npos && !text.empty())
		{
			MeetNote opened_note;
			opened = opened || (OpenMeetNote(second, text, opened_note) && opened_note.peer_id == 5);
		}
		if(b.find("room=" + MeetRoomId(first) + "&") != std::string::npos && text.empty())
			left = true;
	}
	CHECK(opened);
	CHECK(left);
}

TEST(a_public_room_is_listed_only_while_its_invite_leads_to_its_host)
{
	const Secret first = GenerateSecret(), second = GenerateSecret();
	ListedRoom room;
	// Not before the meeting point has answered, and not while a chosen relay is not there
	CHECK(!room.Look(first, MeetState::Trying, false, true));
	CHECK(!room.Look(first, MeetState::Failed, false, true));
	CHECK(!room.Look(first, MeetState::Ok, false, false));
	CHECK(room.Look(first, MeetState::Ok, false, true));
	// A meeting point or a relay that does not answer for a while: it stays
	CHECK(room.Look(first, MeetState::Failed, false, true));
	CHECK(room.Look(first, MeetState::Failed, false, false));
	CHECK(room.Look(first, MeetState::Ok, false, false));
	CHECK(!room.TellTaken());
	// Another host has it: off the list at once, also when the meeting point then fails; the host is told once
	CHECK(!room.Look(first, MeetState::Ok, true, true));
	CHECK(room.TellTaken() && !room.TellTaken());
	CHECK(!room.Look(first, MeetState::Failed, true, true));
	// The host's again; and lost once more, which the host has been told
	CHECK(room.Look(first, MeetState::Ok, false, true));
	CHECK(!room.Look(first, MeetState::Ok, true, true));
	CHECK(!room.TellTaken());
	// A new invite: only once its own room is this host's
	CHECK(!room.Look(second, MeetState::Trying, false, true));
	CHECK(!room.Look(second, MeetState::Failed, false, true));
	CHECK(room.Look(second, MeetState::Ok, false, true));
	CHECK(!room.Look(second, MeetState::Ok, true, true));
	CHECK(room.TellTaken() && !room.TellTaken());
}

TEST(meet_look_for_host_leaves_nothing_there)
{
	Secret secret = GenerateSecret();
	Secret other = GenerateSecret();
	MeetNote host;
	host.role = MeetRole::Host;
	host.peer_id = 77;
	MeetNote guest = host;
	guest.role = MeetRole::Guest;
	std::string host_text, guest_text, strange_text;
	CHECK(SealMeetNote(secret, host, host_text) && SealMeetNote(secret, guest, guest_text));
	CHECK(SealMeetNote(other, host, strange_text));

	std::string answer;
	int status = 200;
	bool answers = true;
	std::vector<std::string> bodies;
	HttpPost post = [&](const HttpRequest &request, HttpResponse &response, std::string *error) {
		bodies.push_back(request.body);
		if(!answers)
		{
			if(error)
				*error = "timed out";
			return false;
		}
		response.status = status;
		response.body = answer;
		return true;
	};
	const std::string url = "https://meet.example/psrpt_meet.php";

	answer = "psrpt-meet 1\npoll 3000\nnote " + host_text + "\n";
	CHECK(LookForHost(url, post, secret) == HostLook::There);
	// asked as a guest, under the session's room, and with no note of its own
	CHECK(bodies.size() == 1);
	CHECK(bodies[0].find("room=" + MeetRoomId(secret) + "&") != std::string::npos);
	CHECK(bodies[0].find("&role=g&note=") != std::string::npos);
	CHECK(bodies[0].compare(bodies[0].size() - 6, 6, "&note=") == 0);
	// a new id every time: one look is never taken for the next
	CHECK(LookForHost(url, post, secret) == HostLook::There && bodies[1] != bodies[0]);

	// nobody there, only a guest's note, or one that is not of this session
	answer = "psrpt-meet 1\npoll 3000\n";
	CHECK(LookForHost(url, post, secret) == HostLook::NotThere);
	answer = "psrpt-meet 1\nnote " + guest_text + "\n";
	CHECK(LookForHost(url, post, secret) == HostLook::NotThere);
	answer = "psrpt-meet 1\nnote " + strange_text + "\nnote not-a-note\n";
	CHECK(LookForHost(url, post, secret) == HostLook::NotThere);
	// a browser's answers next to the host's own note change nothing
	answer = "psrpt-meet 1\nnote not-a-note\nnote " + host_text + "\n";
	CHECK(LookForHost(url, post, secret) == HostLook::There);

	// what does not tell: no answer, another status, no meeting point, no meeting point at all
	std::string error;
	answers = false;
	CHECK(LookForHost(url, post, secret, &error) == HostLook::Unknown && error == "timed out");
	answers = true;
	status = 503;
	CHECK(LookForHost(url, post, secret, &error) == HostLook::Unknown && error.find("503") != std::string::npos);
	status = 200;
	answer = "<html>Not found</html>";
	CHECK(LookForHost(url, post, secret) == HostLook::Unknown);
	answer = "psrpt-meet 1\nerror this meeting point only knows version 1 of the protocol\n";
	CHECK(LookForHost(url, post, secret) == HostLook::Unknown);
	const size_t asked = bodies.size();
	CHECK(LookForHost("", post, secret) == HostLook::Unknown && LookForHost(url, nullptr, secret) == HostLook::Unknown);
	CHECK(bodies.size() == asked);
}

TEST(meet_address_text)
{
	const std::string standard = kDefaultMeetUrl;
	CHECK(standard.compare(0, 8, "https://") == 0);
	CHECK(MeetUrlFromText("") == standard && MeetUrlFromText("   ") == standard);
	CHECK(MeetUrlFromText("off").empty() && MeetUrlFromText(" OFF ").empty());
	CHECK(MeetIsOff("Off") && !MeetIsOff("") && !MeetIsOff("offline.example.org"));
	CHECK(MeetUrlFromText("example.org/meet.php") == "https://example.org/meet.php");
	CHECK(MeetUrlFromText(" https://example.org/meet.php ") == "https://example.org/meet.php");
	CHECK(MeetUrlFromText("http://127.0.0.1:8080/meet.php") == "http://127.0.0.1:8080/meet.php");
	CHECK(MeetUrlFromText("ftp://example.org/meet").empty());
	CHECK(MeetUrlFromText("example.org/a b").empty());
	CHECK(MeetUrlFromText("", "http://127.0.0.1:1/x") == "http://127.0.0.1:1/x");

	// in an invite: nothing for the standard one, otherwise without the "https://"
	CHECK(MeetUrlToInvite(standard).empty() && MeetUrlToInvite("").empty());
	CHECK(MeetUrlToInvite("https://example.org/meet.php") == "example.org/meet.php");
	CHECK(MeetUrlToInvite("http://example.org/meet.php").empty());
	CHECK(MeetUrlToInvite("https://example.org/meet.php?x=1").empty());
	CHECK(MeetUrlFromInvite("") == standard);
	CHECK(MeetUrlFromInvite("example.org/meet.php") == "https://example.org/meet.php");
	CHECK(MeetUrlFromInvite("exa mple.org").empty());
	CHECK(IsInviteMeetAddress("example.org:8443/a/b_c-d.php") && IsInviteMeetAddress("[2001:db8::1]/meet"));
	CHECK(!IsInviteMeetAddress("") && !IsInviteMeetAddress("/etc/passwd") && !IsInviteMeetAddress("a//b")
		&& !IsInviteMeetAddress("a?b") && !IsInviteMeetAddress("a&b") && !IsInviteMeetAddress(std::string(201, 'a')));
}

TEST(invite_without_address_and_with_meeting_point)
{
	Invite invite;
	invite.secret = GenerateSecret();
	std::string key = SecretToString(invite.secret);

	// no address: the host is found through the meeting point
	CHECK(EncodeInvite(invite) == "psrpt://-/" + key);
	Invite decoded;
	std::string error;
	decoded.host = "left over";
	CHECK(DecodeInvite("psrpt://-/" + key, decoded, &error));
	CHECK(decoded.host.empty() && decoded.secret == invite.secret && decoded.meet.empty());
	CHECK(!DecodeInvite("psrpt://-:9410/" + key, decoded, &error));

	// a meeting point of one's own
	invite.host = "203.0.113.7";
	invite.port = 9410;
	invite.meet = "example.org/psrpt_meet.php";
	std::string text = EncodeInvite(invite);
	CHECK(text == "psrpt://203.0.113.7:9410/" + key + "?meet=example.org/psrpt_meet.php");
	CHECK(DecodeInvite(text, decoded, &error));
	CHECK(decoded.host == "203.0.113.7" && decoded.port == 9410 && decoded.secret == invite.secret
		&& decoded.meet == "example.org/psrpt_meet.php");
	invite.host.clear();
	CHECK(DecodeInvite(EncodeInvite(invite), decoded, &error) && decoded.host.empty() && decoded.meet == invite.meet);
	invite.host = "2001:db8::1";
	CHECK(DecodeInvite(EncodeInvite(invite), decoded, &error) && decoded.host == "2001:db8::1" && decoded.meet == invite.meet);

	// additions of a later version are skipped
	CHECK(DecodeInvite("psrpt://203.0.113.7:9410/" + key + "?x=1&meet=a.example/m&y=2", decoded, &error));
	CHECK(decoded.meet == "a.example/m" && decoded.host == "203.0.113.7");
	CHECK(DecodeInvite("psrpt://203.0.113.7:9410/" + key + "?x=1", decoded, &error) && decoded.meet.empty());
	CHECK(!DecodeInvite("psrpt://203.0.113.7:9410/" + key + "?meet=a b", decoded, &error));
	CHECK(!DecodeInvite("psrpt://203.0.113.7:9410/" + key + "?meet=", decoded, &error));

	// an invite as it always was
	CHECK(DecodeInvite("psrpt://203.0.113.7:9410/" + key, decoded, &error) && decoded.meet.empty() && decoded.host == "203.0.113.7");
}

/** A STUN server that tells the truth: the address a request came from. */
struct EchoStunServer
{
	Address asked_from; // only on the server's thread
	std::atomic<int> port_offset{0}; // a lie, the way a router with a new port for every destination makes STUN lie
	std::atomic<int> silent_for{0};  // this many requests get no answer
	FakeStunServer server;
	uint16_t port;

	EchoStunServer()
		: server([this](int n, const uint8_t *id) {
			if(n <= silent_for)
				return Datagrams{};
			uint8_t bytes[16];
			size_t size = asked_from.Bytes(bytes);
			return Datagrams{ StunAnswer(id, std::vector<uint8_t>(bytes, bytes + size),
				static_cast<uint16_t>(asked_from.Port() + port_offset)) };
		}, [this](const uint8_t *, const Address &from) { asked_from = from; }),
		port(server.port)
	{
	}
};

/** Lets a StunProbe work on a socket until the condition holds. */
static bool RunProbe(StunProbe &probe, UdpSocket &socket, const std::function<bool()> &until, int timeout_ms,
	int *strangers = nullptr)
{
	uint64_t end = NowMs() + static_cast<uint64_t>(timeout_ms);
	uint8_t buf[1500];
	while(NowMs() < end)
	{
		probe.Tick(socket, NowMs());
		Address from;
		int n = socket.RecvFrom(buf, sizeof(buf), from, 5);
		if(n > 0 && !probe.Handle(buf, static_cast<size_t>(n), from, NowMs()) && strangers)
			(*strangers)++;
		if(until())
			return true;
	}
	return until();
}

TEST(net_stun_probe_on_a_socket_in_use)
{
	{
		EchoStunServer one, two;
		UdpSocket socket, friend_socket;
		CHECK(socket.Bind(0, nullptr) && friend_socket.Bind(0, nullptr));
		StunProbe probe;
		CHECK(!probe.HasServers() && !probe.Public().IsValid() && probe.Mapping() == PortMapping::Unknown && !probe.GaveUp());
		// nothing is asked before there is somebody to ask
		probe.Tick(socket, NowMs());
		uint32_t before = probe.Generation();
		probe.SetServers({ Loopback(one.port), Loopback(two.port), Loopback(one.port) });
		CHECK(probe.HasServers());

		// other traffic on the socket is not touched
		const uint8_t other[] = { 0x10, 4, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30 };
		friend_socket.SendTo(other, sizeof(other), Loopback(socket.LocalPort()));
		int strangers = 0;
		CHECK(RunProbe(probe, socket, [&] { return probe.Mapping() != PortMapping::Unknown && strangers == 1; }, 3000, &strangers));
		// both servers saw the same port: the address can be handed out
		CHECK(probe.Mapping() == PortMapping::Stable);
		CHECK(probe.Public().SameEndpoint(Loopback(socket.LocalPort())));
		CHECK(probe.Generation() != before);
		// (on a slow machine the request may have been repeated before the answer was read)
		CHECK(one.server.requests >= 1 && two.server.requests >= 1 && one.server.malformed == 0);

		// what merely looks like an answer is none
		uint8_t fake[32] = { 0x01, 0x01, 0x00, 0x0c, 0x21, 0x12, 0xa4, 0x42 };
		CHECK(!probe.Handle(fake, sizeof(fake), Loopback(one.port), NowMs()));
		CHECK(!probe.Handle(other, sizeof(other), Loopback(one.port), NowMs()));
	}
	{
		// a router that gives every destination another port
		EchoStunServer one, two;
		two.port_offset = 1;
		UdpSocket socket;
		CHECK(socket.Bind(0, nullptr));
		StunProbe probe;
		probe.SetServers({ Loopback(one.port), Loopback(two.port) });
		CHECK(RunProbe(probe, socket, [&] { return probe.Mapping() != PortMapping::Unknown; }, 3000));
		CHECK(probe.Mapping() == PortMapping::PerDestination);
	}
	{
		// one server: an address, but no saying what kind of router it is. And a lost request is asked again.
		EchoStunServer one;
		one.silent_for = 2;
		UdpSocket socket;
		CHECK(socket.Bind(0, nullptr));
		StunProbe probe;
		probe.SetServers({ Loopback(one.port) });
		CHECK(RunProbe(probe, socket, [&] { return probe.Public().IsValid(); }, 5000));
		CHECK(probe.Public().SameEndpoint(Loopback(socket.LocalPort())));
		CHECK(probe.Mapping() == PortMapping::Unknown && !probe.GaveUp());
		CHECK(one.server.requests >= 3);
	}
}

/** A meeting point in memory that follows the same rules as server/meeting-point/psrpt_meet.php. */
struct FakeMeetingPoint
{
	struct Entry
	{
		std::string id;
		std::string role;
		std::string note;
		uint64_t at_ms;
		/** A host's token (MeetHostToken); empty from an older app. */
		std::string token;
	};
	std::mutex mutex;
	std::map<std::string, std::vector<Entry>> rooms;
	std::atomic<int> requests{0};
	std::atomic<int> status{200};
	std::atomic<bool> unreachable{false};
	std::atomic<bool> hangs{false};
	std::atomic<uint32_t> poll_ms{0};
	uint64_t ttl_ms = 30000;
	/** What hosts said for the day's totals (MeetTally): each field's sum, and how often a room was new ("again=0"). */
	std::map<std::string, int> told;

	int Told(const std::string &field)
	{
		std::lock_guard<std::mutex> lock(mutex);
		return told[field];
	}

	static std::map<std::string, std::string> Form(const std::string &body)
	{
		std::map<std::string, std::string> out;
		size_t pos = 0;
		while(pos <= body.size())
		{
			size_t end = body.find('&', pos);
			if(end == std::string::npos)
				end = body.size();
			std::string pair = body.substr(pos, end - pos);
			size_t eq = pair.find('=');
			if(eq != std::string::npos)
				out[pair.substr(0, eq)] = pair.substr(eq + 1);
			pos = end + 1;
		}
		return out;
	}

	HttpPost Post()
	{
		return [this](const HttpRequest &request, HttpResponse &response, std::string *error) {
			requests++;
			if(hangs)
			{
				// a server that accepts the connection and never answers
				uint64_t end = NowMs() + request.timeout_ms;
				while(NowMs() < end && !(request.cancel && *request.cancel))
					SleepMs(2);
				if(error)
					*error = "timed out";
				return false;
			}
			if(unreachable)
			{
				if(error)
					*error = "cannot connect";
				return false;
			}
			if(status != 200)
			{
				response.status = status;
				response.body = "<!doctype html><title>Not found</title>";
				return true;
			}
			auto form = Form(request.body);
			const std::string &role = form["role"];
			if(form["v"] != "1" || form["room"].size() != kMeetRoomIdLength || form["id"].size() != 16
				|| (role != "h" && role != "g") || form["note"].size() > kMeetMaxNoteText)
			{
				response.status = 400;
				response.body = "psrpt-meet 1\nerror malformed request\n";
				return true;
			}
			std::lock_guard<std::mutex> lock(mutex);
			for(const char *field : { "in", "first", "out", "try" })
				if(form.count(field))
					told[field] += std::atoi(form[field].c_str());
			if(form.count("again") && form["again"] == "0")
				told["new"]++;
			if(role == "g" && (form.count("again") || form.count("in")))
				told["guest"]++;
			uint64_t now = NowMs();
			auto &room = rooms[form["room"]];
			room.erase(std::remove_if(room.begin(), room.end(), [&](const Entry &e) { return now - e.at_ms > ttl_ms; }), room.end());
			// A room whose host showed its token is that host's
			if(role == "h" && std::any_of(room.begin(), room.end(), [&](const Entry &e) { return !e.token.empty() && e.token != form["token"]; }))
			{
				response.status = 200;
				response.body = "psrpt-meet 1\ntaken 1\n";
				return true;
			}
			room.erase(std::remove_if(room.begin(), room.end(), [&](const Entry &e) { return e.id == form["id"]; }), room.end());
			if(!form["note"].empty())
				room.push_back({ form["id"], role, form["note"], now, form["token"] });
			std::string out = "psrpt-meet 1\n";
			if(poll_ms)
				out += "poll " + std::to_string(poll_ms.load()) + "\n";
			for(const Entry &e : room)
			{
				if(e.role != role)
					out += "note " + e.note + "\n";
			}
			response.status = 200;
			response.body = out;
			return true;
		};
	}

	int Notes(const std::string &role)
	{
		std::lock_guard<std::mutex> lock(mutex);
		int n = 0;
		for(const auto &room : rooms)
		{
			for(const Entry &e : room.second)
				n += e.role == role;
		}
		return n;
	}
};

/** Holds the meeting point's answers back on their way, for what happens meanwhile. */
struct SlowAnswers
{
	std::atomic<bool> hold{false};
	/** How many it held, and how many of these go on all the same. */
	std::atomic<int> held{0};
	std::atomic<int> let{0};

	HttpPost Post(FakeMeetingPoint &point)
	{
		return [this, post = point.Post()](const HttpRequest &request, HttpResponse &response, std::string *error) {
			const bool ok = post(request, response, error);
			const int number = hold ? ++held : 0;
			while(hold && number > let && !(request.cancel && *request.cancel))
				SleepMs(2);
			return ok;
		};
	}
};

/** Fast enough for a test, and without the machine's real addresses: only what the STUN stand-in says. */
static MeetConfig TestMeet(FakeMeetingPoint &point, const std::vector<uint16_t> &stun_ports)
{
	MeetConfig m;
	m.url = "https://meet.test/psrpt_meet.php";
	m.post = point.Post();
	for(uint16_t port : stun_ports)
		m.stun_servers.push_back({ "127.0.0.1", port });
	m.own_addresses = false;
	m.host_poll_ms = 40;
	m.guest_poll_ms = 30;
	m.host_retry_ms = 100;
	m.guest_retry_ms = 60;
	m.punch_ms = 2500;
	m.connect_ms = 6000;
	return m;
}

TEST(net_meet_worker_keeps_a_note_and_collects_the_others)
{
	FakeMeetingPoint point;
	Secret secret = GenerateSecret();
	MeetConfig config = TestMeet(point, {});
	std::mutex mutex;
	std::vector<MeetNote> seen_by_host, seen_by_guest;
	MeetWorker host(config, secret, MeetRole::Host, [&](const std::vector<MeetNote> &notes, const Secret &) {
		std::lock_guard<std::mutex> lock(mutex);
		seen_by_host.insert(seen_by_host.end(), notes.begin(), notes.end());
	});
	// nothing is sent before there is a note
	SleepMs(150);
	CHECK(point.requests == 0 && host.State() == MeetState::Trying);

	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 1;
	note.seq = 1;
	MeetCandidate c;
	ParseAddress("203.0.113.7", 9410, c.address);
	note.candidates.push_back(c);
	host.SetNote(note);
	CHECK(WaitFor([&] { return point.Notes("h") == 1 && host.State() == MeetState::Ok; }, 2000));

	MeetWorker guest(config, secret, MeetRole::Guest, [&](const std::vector<MeetNote> &notes, const Secret &) {
		std::lock_guard<std::mutex> lock(mutex);
		seen_by_guest.insert(seen_by_guest.end(), notes.begin(), notes.end());
	});
	MeetNote guest_note;
	guest_note.role = MeetRole::Guest;
	guest_note.peer_id = 2;
	guest_note.seq = 1;
	ParseAddress("198.51.100.9", 50000, c.address);
	guest_note.candidates.push_back(c);
	guest.SetNote(guest_note);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(mutex);
		return !seen_by_host.empty() && !seen_by_guest.empty();
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(mutex);
		CHECK(seen_by_host[0].role == MeetRole::Guest && seen_by_host[0].peer_id == 2 && seen_by_host[0].SameAddresses(guest_note));
		CHECK(seen_by_guest[0].role == MeetRole::Host && seen_by_guest[0].peer_id == 1 && seen_by_guest[0].SameAddresses(note));
	}

	// somebody with another invite is in another room and sees nothing
	std::atomic<int> stranger_saw{0};
	MeetWorker stranger(config, GenerateSecret(), MeetRole::Guest, [&](const std::vector<MeetNote> &notes, const Secret &) {
		stranger_saw += static_cast<int>(notes.size());
	});
	stranger.SetNote(guest_note);
	CHECK(WaitFor([&] { return stranger.State() == MeetState::Ok; }, 2000));
	SleepMs(150);
	CHECK(stranger_saw == 0);

	// a note that was not sealed with the invite's key is not passed on
	{
		std::lock_guard<std::mutex> lock(point.mutex);
		point.rooms[MeetRoomId(secret)].push_back({ "ffffffffffffffff", "g", "bm90IGEgbm90ZQ", NowMs() });
	}
	size_t before;
	{
		std::lock_guard<std::mutex> lock(mutex);
		before = seen_by_host.size();
	}
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(mutex);
		CHECK(seen_by_host.size() > before); // the real guest's note keeps coming
		for(const MeetNote &n : seen_by_host)
			CHECK(n.peer_id == 2);
	}
}

TEST(net_meet_the_room_stays_the_hosts_against_another_with_the_invite)
{
	// What a host shows the meeting point: its own for each room, and not for who only has the invite
	const Secret key = GenerateSecret();
	const std::string token = MeetHostToken(key, "roomA");
	CHECK(token.size() == 32 && token.find_first_not_of("0123456789abcdef") == std::string::npos);
	CHECK(token == MeetHostToken(key, "roomA"));
	CHECK(token != MeetHostToken(key, "roomB") && token != MeetHostToken(GenerateSecret(), "roomA"));
	MeetReply reply;
	std::string error;
	CHECK(ParseMeetReply("psrpt-meet 1\npoll 3000\ntaken 1\n", reply, &error) && reply.taken && reply.notes.empty());
	CHECK(ParseMeetReply("psrpt-meet 1\npoll 3000\n", reply, &error) && !reply.taken);

	FakeMeetingPoint point;
	const Secret secret = GenerateSecret();
	auto setup = [&](HostConfig &c) {
		c.secret = secret;
		c.meet = TestMeet(point, {});
		c.meet.own_addresses = true;
	};
	auto real = std::make_unique<TestHost>(4, std::vector<uint8_t>(), setup);
	auto there = [&](TestHost &h) {
		std::lock_guard<std::mutex> lock(point.mutex);
		for(const auto &e : point.rooms[MeetRoomId(secret)])
		{
			MeetNote note;
			if(e.role == "h" && OpenMeetNote(secret, e.note, note)
				&& std::any_of(note.candidates.begin(), note.candidates.end(), [&](const MeetCandidate &c) { return c.address.Port() == h.host->Port(); }))
				return true;
		}
		return false;
	};
	CHECK(WaitFor([&] { return there(*real); }, 5000));

	// Another host with the same invite is told that the room has one, and finds no guests there
	TestHost other(4, {}, setup);
	CHECK(WaitFor([&] { return other.host->Reach().meet_taken; }, 5000));
	CHECK(!there(other));
	CHECK(there(*real) && !real->host->Reach().meet_taken);
	Invite through_the_point = real->MakeInvite();
	through_the_point.host.clear();
	TestGuest guest(through_the_point, "Ann", kWantAll, 6000, {}, 0, 1500, [&](ClientConfig &c) {
		c.meet = TestMeet(point, {});
		c.meet.own_addresses = true;
	});
	CHECK(guest.Connect());
	CHECK(WaitFor([&] { return real->host->Guests().size() == 1; }, 3000));
	CHECK(other.host->Guests().empty());

	// The session goes on in another Host (the console back after a loss): the room is still its own
	const HostMemory memory = real->host->Memory();
	real->host->Stop();
	HostConfig next_config;
	next_config.port = 0;
	setup(next_config);
	Host next(next_config, HostCallbacks());
	next.Remember(memory);
	CHECK(next.Start(&error));
	CHECK(WaitFor([&] { return next.Reach().meet == MeetState::Ok; }, 3000));
	SleepMs(200);
	CHECK(!next.Reach().meet_taken && other.host->Reach().meet_taken);

	// A new invite leads to a room of its own
	other.host->SetSecret(GenerateSecret());
	CHECK(WaitFor([&] { return !other.host->Reach().meet_taken; }, 5000));
	next.Stop();
}

TEST(net_meet_nothing_is_known_of_a_new_invites_room_before_its_first_answer)
{
	FakeMeetingPoint point;
	SlowAnswers slow;
	TestHost h(4, {}, [&](HostConfig &c) {
		c.meet = TestMeet(point, {});
		c.meet.post = slow.Post(point);
	});
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 3000));
	// The new key comes while an answer for the old room is on its way
	slow.hold = true;
	CHECK(WaitFor([&] { return slow.held == 1; }, 2000));
	const int changes = h.reach_changes;
	h.config.secret = GenerateSecret();
	h.host->SetSecret(h.config.secret);
	CHECK(h.host->Reach().meet == MeetState::Trying && h.reach_changes > changes);
	// That answer, and the one to taking the note out of the old room, say nothing about the new one
	slow.let = 2;
	CHECK(WaitFor([&] { return slow.held == 3; }, 2000));
	SleepMs(700);
	CHECK(h.host->Reach().meet == MeetState::Trying);
	slow.hold = false;
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 3000));

	// Another host has the room of the next one: that is known before it could count as ours, and forgotten with it
	const Secret theirs = GenerateSecret();
	TestHost other(4, {}, [&](HostConfig &c) {
		c.secret = theirs;
		c.meet = TestMeet(point, {});
	});
	CHECK(WaitFor([&] { return other.host->Reach().meet == MeetState::Ok; }, 3000));
	h.host->SetSecret(theirs);
	std::atomic<bool> ours{false};
	CHECK(WaitFor([&] {
		const HostReach reach = h.host->Reach();
		ours = ours || (reach.meet == MeetState::Ok && !reach.meet_taken);
		return reach.meet_taken;
	}, 3000));
	CHECK(!ours);
	// Held back, or the new room's own answer could be here before the look at it
	slow.hold = true;
	h.host->SetSecret(h.config.secret);
	CHECK(!h.host->Reach().meet_taken && h.host->Reach().meet != MeetState::Ok);
	slow.hold = false;
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 3000));
}

/** Twenty seconds without the meeting point, at the app's own times and the meeting point's, `faster` times as fast: does the host keep its room? */
static bool KeepsRoomOverAFailure(uint32_t faster)
{
	const MeetConfig usual;
	FakeMeetingPoint point;
	point.ttl_ms = 30000 / faster;
	const Secret secret = GenerateSecret();
	MeetConfig config = TestMeet(point, {});
	config.host_poll_ms = usual.host_poll_ms / faster;
	config.host_retry_ms = usual.host_retry_ms / faster;
	MeetWorker real(config, secret, MeetRole::Host, nullptr);
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 1;
	real.SetNote(note);
	CHECK(WaitFor([&] { return real.State() == MeetState::Ok; }, 5000));
	const int before = point.requests;
	CHECK(WaitFor([&] { return point.requests > before; }, 5000));
	SleepMs(10);
	point.unreachable = true;

	// Meanwhile, and long after, somebody else with the invite asks for the room all the time
	const Secret other_key = GenerateSecret();
	std::string text;
	CHECK(SealMeetNote(secret, note, text));
	int got_it = 0, told = 0;
	const uint64_t start = NowMs();
	while(NowMs() - start < 70000 / faster)
	{
		if(NowMs() - start >= 20000 / faster)
			point.unreachable = false;
		HttpRequest request;
		request.body = MeetRequestBody(MeetRoomId(secret), 0x999, MeetRole::Host, text) + "&token=" + MeetHostToken(other_key, MeetRoomId(secret));
		HttpResponse response;
		MeetReply reply;
		if(point.Post()(request, response, nullptr) && ParseMeetReply(response.body, reply, nullptr))
			(reply.taken ? told : got_it)++;
		SleepMs(10);
	}
	return got_it == 0 && told > 0 && real.State() == MeetState::Ok && !real.Taken();
}

TEST(net_meet_a_host_keeps_its_room_over_a_failure_of_twenty_seconds)
{
	// The pauses leave six seconds of the thirty: at twenty times the speed 0.3 s, which a machine whose sleeps run
	// late (GitHub's Macs) can miss. Then once more slower, with more of it: what is wrong in the app fails there, too
	CHECK(KeepsRoomOverAFailure(20) || KeepsRoomOverAFailure(4));
}

TEST(net_meet_worker_leaves_a_failing_meeting_point_alone)
{
	FakeMeetingPoint point;
	point.status = 404; // as if nothing was installed at that address
	MeetConfig config = TestMeet(point, {});
	MeetWorker worker(config, GenerateSecret(), MeetRole::Host, nullptr);
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 1;
	worker.SetNote(note);
	CHECK(WaitFor([&] { return worker.State() == MeetState::Failed; }, 2000));
	CHECK(worker.Error().find("404") != std::string::npos);
	// At the pace of a working meeting point this second would see 25 requests. After
	// failures the pauses are 100, 200, 400, 800 ms: five at most.
	uint64_t start = NowMs();
	while(NowMs() - start < 1000)
	{
		worker.SetNote(note); // a changed note is no reason to ask sooner
		SleepMs(20);
	}
	CHECK(point.requests >= 2 && point.requests <= 5);

	// it is found again by itself
	point.status = 200;
	CHECK(WaitFor([&] { return worker.State() == MeetState::Ok; }, 4000));
	CHECK(worker.Error().empty());

	// a web page where a meeting point should be
	FakeMeetingPoint page;
	MeetConfig other = TestMeet(page, {});
	other.post = [](const HttpRequest &, HttpResponse &response, std::string *) {
		response.status = 200;
		response.body = "<html><body>Welcome!</body></html>";
		return true;
	};
	MeetWorker lost(other, GenerateSecret(), MeetRole::Guest, nullptr);
	lost.SetNote(note);
	CHECK(WaitFor([&] { return lost.State() == MeetState::Failed; }, 2000));

	// the meeting point can ask a host for a slower pace
	FakeMeetingPoint slow;
	slow.poll_ms = 400;
	MeetConfig paced = TestMeet(slow, {});
	MeetWorker patient(paced, GenerateSecret(), MeetRole::Host, nullptr);
	patient.SetNote(note);
	CHECK(WaitFor([&] { return slow.requests >= 1; }, 2000));
	start = NowMs();
	while(NowMs() - start < 1000)
		SleepMs(20);
	CHECK(slow.requests >= 2 && slow.requests <= 5); // not 25
}

TEST(net_closed_port_keeps_guests_out_without_a_meeting_point)
{
	// The control for the tests below: the simulated router does what a real one does
	TestHost h;
	h.host->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
	TestGuest g(h.MakeInvite(), "Ann", kWantAll, 500);
	g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
	std::string error;
	CHECK(!g.Connect(&error));
	CHECK(error.find("No answer from the host") != std::string::npos);
	CHECK(h.host->Guests().empty());

	// an invite without an address is of no use when no meeting point is asked
	Invite nameless = h.MakeInvite();
	nameless.host.clear();
	TestGuest g2(nameless, "Ann", kWantAll, 500);
	CHECK(!g2.Connect(&error));
	CHECK(error.find("meeting point") != std::string::npos);
}

TEST(net_join_through_the_meeting_point_with_closed_ports)
{
	FakeMeetingPoint point;
	EchoStunServer stun;
	TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, { stun.port }); });
	h.host->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
	CHECK(WaitFor([&] { return point.Notes("h") == 1; }, 3000));
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 3000));

	// The invite as it is today, with the host's address in it: the address is right,
	// only the router does not let anybody in who was not sent to first
	{
		TestGuest g(h.MakeInvite(), "Ann", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		std::string error;
		bool ok = g.Connect(&error);
		CHECK(ok);
		if(!ok)
			std::printf("    %s\n", error.c_str());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		CHECK(WaitFor([&] { return g.LastState().participants.size() == 2; }, 2000));
		// and the session itself runs through the opened way
		PadState pad = Pad(1);
		g.client->SetInput(pad);
		CHECK(WaitFor([&] { return h.host->MixedInput().buttons == 1; }, 2000));
	}
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 3000));

	// An invite without any address: everything comes from the meeting point
	{
		Invite nameless = h.MakeInvite();
		nameless.host.clear();
		TestGuest g(nameless, "Ben", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		std::string error;
		bool ok = g.Connect(&error);
		CHECK(ok);
		if(!ok)
			std::printf("    %s\n", error.c_str());
		CHECK(g.client->ViaMeetingPoint());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}

	// An invite whose address is out of date (a new address over night) still leads in
	{
		Invite stale = h.MakeInvite();
		stale.port = static_cast<uint16_t>(stale.port == 65535 ? 65534 : stale.port + 1);
		TestGuest g(stale, "Cleo", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		CHECK(g.Connect());
		CHECK(g.client->ViaMeetingPoint());
	}
}

TEST(net_a_new_invite_handed_over_leads_back_through_the_meeting_point)
{
	FakeMeetingPoint point;
	EchoStunServer stun;
	TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, { stun.port }); });
	h.host->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 3000));
	Invite invite = h.MakeInvite();
	invite.host.clear();
	auto join = [&](const Invite &with) {
		auto g = std::make_unique<TestGuest>(with, "Ann", 0, 2000, std::vector<uint8_t>(), 0x1111, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		g->client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		return g;
	};
	auto g = join(invite);
	CHECK(g->Connect());
	h.host->SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return g->NewInvites().size() == 1; }, 3000));
	const Invite handed = g->NewInvite();
	g.reset();
	// The host's note is in the new key's room, where she looks now
	g = join(handed);
	CHECK(g->Connect());
	CHECK(g->client->ViaMeetingPoint());
}

TEST(net_a_new_invites_room_is_the_hosts_before_who_is_in_gets_the_key)
{
	FakeMeetingPoint point;
	SlowAnswers slow;
	TestHost h(4, {}, [&](HostConfig &c) {
		c.meet = TestMeet(point, {});
		c.meet.post = slow.Post(point);
	});
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 3000));
	TestGuest g(h.MakeInvite(), "Ann", 0, 2000);
	CHECK(g.Connect());
	auto here = [&](const Secret &secret) {
		std::lock_guard<std::mutex> lock(point.mutex);
		const auto room = point.rooms.find(MeetRoomId(secret));
		return room != point.rooms.end() && std::any_of(room->second.begin(), room->second.end(),
			[](const FakeMeetingPoint::Entry &e) { return e.role == "h" && !e.token.empty(); });
	};
	// The meeting point takes its time: until it has answered for the new room nobody is told the key
	const Secret first = GenerateSecret();
	slow.hold = true;
	h.host->SetSecret(first, NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return here(first); }, 3000));
	SleepMs(300);
	CHECK(g.NewInvites().empty());
	slow.hold = false;
	CHECK(WaitFor([&] { return g.NewInvites().size() == 1; }, 3000));
	CHECK(g.NewInvite().secret == first);
	// One that does not answer at all holds nobody up for long, and only the last key is handed over
	point.unreachable = true;
	const Secret last = GenerateSecret();
	h.host->SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
	h.host->SetSecret(last, NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return g.NewInvites().size() == 2; }, 8000));
	CHECK(g.NewInvite().secret == last);
}

TEST(net_open_port_never_waits_for_the_meeting_point)
{
	// The host has its port open. The meeting point accepts connections and then says nothing.
	FakeMeetingPoint point;
	point.hangs = true;
	EchoStunServer stun;
	TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, { stun.port }); });
	uint64_t start = NowMs();
	{
		TestGuest g(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		CHECK(g.Connect());
		CHECK(!g.client->ViaMeetingPoint());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}
	// joining and leaving again, with a request to the meeting point hanging on both sides:
	// well below the 4 seconds after which such a request is given up
	CHECK(NowMs() - start < 3500);

	// The same when it cannot be reached at all, or is not there
	point.hangs = false;
	point.unreachable = true;
	{
		TestGuest g(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		CHECK(g.Connect());
	}
	point.unreachable = false;
	point.status = 404;
	{
		TestGuest g(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		CHECK(g.Connect());
	}
	// and a host from before the meeting point existed
	TestHost old_host;
	{
		point.status = 200;
		TestGuest g(old_host.MakeInvite(), "Dana", kWantAll, 3000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		CHECK(g.Connect());
		CHECK(!g.client->ViaMeetingPoint());
	}
}

TEST(net_guest_is_told_why_it_did_not_get_in)
{
	FakeMeetingPoint point;
	EchoStunServer stun;
	// A host with a closed port that does not use the meeting point
	TestHost h;
	h.host->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
	{
		TestGuest g(h.MakeInvite(), "Ann", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		std::string error;
		CHECK(!g.Connect(&error));
		CHECK(error.find("not at the meeting point") != std::string::npos);
	}
	// The meeting point cannot be asked
	point.unreachable = true;
	{
		TestGuest g(h.MakeInvite(), "Ann", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { stun.port }); });
		std::string error;
		CHECK(!g.Connect(&error));
		CHECK(error.find("could not be asked") != std::string::npos && error.find("cannot connect") != std::string::npos);
	}
}

TEST(net_router_with_a_new_port_for_every_destination)
{
	// The host's router gives every destination another port, so what the STUN server
	// saw is not where the guest has to send to.
	FakeMeetingPoint point;
	EchoStunServer truth, lie;
	lie.port_offset = 1;
	TestHost h(4, {}, [&](HostConfig &c) {
		c.meet = TestMeet(point, { lie.port });
		c.meet.unreached_ms = 1500;
	});
	h.host->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
	CHECK(WaitFor([&] { return point.Notes("h") == 1; }, 3000));
	Invite nameless = h.MakeInvite();
	nameless.host.clear();

	// A guest whose router only looks at the machine a packet comes from: the host's
	// first packet shows the right port, and the guest follows it
	{
		TestGuest g(nameless, "Ann", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { truth.port }); });
		g.client->SetSimulatedFilter(UdpSocket::Filter::Address);
		std::string error;
		bool ok = g.Connect(&error);
		CHECK(ok);
		if(!ok)
			std::printf("    %s\n", error.c_str());
		CHECK(g.client->ViaMeetingPoint());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 3000));
	// Ann got through: nothing to tell the host
	SleepMs(1800);
	CHECK(h.unreached == 0);

	// A guest whose router also looks at the port: no way in, and the guest is told
	// that the host was found but could not be reached, and that the host's relay would do
	{
		TestGuest g(nameless, "Ben", kWantAll, 2000, {}, 0, 1500, [&](ClientConfig &c) {
			c.meet = TestMeet(point, { truth.port });
			c.meet.connect_ms = 900;
		});
		g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		std::string error;
		uint64_t start = NowMs();
		CHECK(!g.Connect(&error));
		CHECK(error.find("The host is sharing, but your two routers could not connect") == 0);
		CHECK(error.find("Your own router") == std::string::npos); // the guest's is fine, as far as it can tell
		CHECK(error.find("relay") != std::string::npos);
		CHECK(NowMs() - start >= 1900); // it kept trying, and gave up when its time was over
		CHECK(h.host->Guests().empty());
		// The host is told that a friend found it and never got in, once
		CHECK(WaitFor([&] { return h.unreached == 1; }, 4000));
		// and tells the day's totals: Ann was in, one friend could not get in
		CHECK(WaitFor([&] { return point.Told("out") == 1; }, 2000));
		CHECK(point.Told("in") == 1 && point.Told("first") == 1);
	}
	// Not again for a while, however many try
	{
		TestGuest g(nameless, "Dan", kWantAll, 2000, {}, 0, 1500, [&](ClientConfig &c) {
			c.meet = TestMeet(point, { truth.port });
			c.meet.connect_ms = 900;
		});
		g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		CHECK(!g.Connect());
		SleepMs(2500);
		CHECK(h.unreached == 1);
	}

	// The other way round: the guest's router is the one with a new port every time.
	// The host follows the address the join request really comes from, as it always did.
	TestHost h2(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, { truth.port }); });
	h2.host->SetSimulatedFilter(UdpSocket::Filter::Address);
	CHECK(WaitFor([&] { return point.Notes("h") == 2; }, 3000));
	{
		Invite invite = h2.MakeInvite();
		invite.host.clear();
		TestGuest g(invite, "Cleo", kWantAll, 2000, {}, 0, 1500,
			[&](ClientConfig &c) { c.meet = TestMeet(point, { lie.port, truth.port }); });
		g.client->SetSimulatedFilter(UdpSocket::Filter::AddressAndPort);
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return h2.host->Guests().size() == 1; }, 2000));
	}
}

TEST(net_host_says_how_it_can_be_reached)
{
	{
		TestHost plain;
		CHECK(plain.host->Reach().meet == MeetState::Off);
	}
	FakeMeetingPoint point;
	EchoStunServer one, two;
	{
		TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, { one.port, two.port }); });
		CHECK(WaitFor([&] {
			HostReach r = h.host->Reach();
			return r.meet == MeetState::Ok && r.mapping == PortMapping::Stable;
		}, 4000));
		HostReach r = h.host->Reach();
		CHECK(r.public_address == "127.0.0.1:" + std::to_string(h.host->Port()));
		CHECK(r.meet_error.empty() && !r.stun_silent);
		CHECK(h.reach_changes >= 1);

		// the meeting point goes away and comes back
		point.unreachable = true;
		CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Failed; }, 4000));
		CHECK(h.host->Reach().meet_error.find("cannot connect") != std::string::npos);
		point.unreachable = false;
		CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 6000));
	}
	{
		two.port_offset = 3;
		TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, { one.port, two.port }); });
		CHECK(WaitFor([&] { return h.host->Reach().mapping == PortMapping::PerDestination; }, 4000));
	}
	{
		// no STUN server at all: the note still goes out (with nothing in it here), the host just has no address to show
		TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, {}); });
		CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 4000));
		CHECK(h.host->Reach().public_address.empty() && h.host->Reach().mapping == PortMapping::Unknown);
	}
}

// ---------------------------------------------------------------- guests in a web browser

static WebOffer SampleOffer()
{
	WebOffer o;
	o.peer_id = 0x1122334455667788ull;
	o.protocol = kProtocolVersion;
	for(size_t i = 0; i < o.fingerprint.size(); i++)
		o.fingerprint[i] = static_cast<uint8_t>(i * 7 + 1);
	o.mid = "0";
	o.side.ufrag = "abcd";
	o.side.pwd = "0123456789abcdefghijklmn";
	WebCandidate c;
	c.type = WebCandidateType::Reflexive;
	ParseAddress("203.0.113.7", 54321, c.address);
	o.side.candidates.push_back(c);
	c.type = WebCandidateType::Host;
	ParseAddress("2001:db8::5", 4242, c.address);
	o.side.candidates.push_back(c);
	return o;
}

TEST(web_notes_round_trip_and_are_sealed)
{
	Secret secret = GenerateSecret();
	WebOffer offer = SampleOffer();
	std::string text;
	CHECK(SealWebOffer(secret, offer, text));
	CHECK(!text.empty() && text.size() <= kMeetMaxNoteText);
	// the meeting point only takes letters, digits, "-" and "_"
	CHECK(text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos);

	WebOffer back;
	CHECK(OpenWebOffer(secret, text, back));
	CHECK(back.peer_id == offer.peer_id && back.protocol == offer.protocol && back.fingerprint == offer.fingerprint);
	CHECK(back.mid == "0" && back.side.ufrag == offer.side.ufrag && back.side.pwd == offer.side.pwd);
	CHECK(back.side.candidates.size() == 2);
	if(back.side.candidates.size() == 2)
	{
		CHECK(back.side.candidates[0] == offer.side.candidates[0]);
		CHECK(back.side.candidates[1] == offer.side.candidates[1]);
		CHECK(back.side.candidates[0].address.ToString() == "203.0.113.7:54321");
	}

	// sealed twice, it never looks the same
	std::string again;
	CHECK(SealWebOffer(secret, offer, again) && again != text);

	// nobody without the invite reads or writes one
	CHECK(!OpenWebOffer(GenerateSecret(), text, back));
	std::string tampered = text;
	tampered[tampered.size() / 2] = tampered[tampered.size() / 2] == 'A' ? 'B' : 'A';
	CHECK(!OpenWebOffer(secret, tampered, back));
	CHECK(!OpenWebOffer(secret, "", back));
	CHECK(!OpenWebOffer(secret, "not base64 !", back));

	// the app's own notes and the browsers' are told apart by what opens them
	MeetNote app_note;
	app_note.role = MeetRole::Guest;
	app_note.peer_id = 5;
	std::string app_text;
	CHECK(SealMeetNote(secret, app_note, app_text));
	CHECK(!OpenWebOffer(secret, app_text, back));
	MeetNote not_an_app_note;
	CHECK(!OpenMeetNote(secret, text, not_an_app_note));

	// what would end up in a session description is checked
	WebOffer bad = offer;
	bad.mid = "0\r\na=evil";
	CHECK(SealWebOffer(secret, bad, text) && !OpenWebOffer(secret, text, back));
	bad = offer;
	bad.side.pwd = "too short";
	CHECK(SealWebOffer(secret, bad, text) && !OpenWebOffer(secret, text, back));
	bad = offer;
	bad.side.ufrag = "ab cd";
	CHECK(SealWebOffer(secret, bad, text) && !OpenWebOffer(secret, text, back));
	bad = offer;
	bad.peer_id = 0;
	CHECK(SealWebOffer(secret, bad, text) && !OpenWebOffer(secret, text, back));

	// the host's answers
	WebAnswers answers;
	answers.protocol = kProtocolVersion;
	answers.fingerprint = offer.fingerprint;
	for(uint64_t i = 1; i <= 3; i++)
	{
		WebAnswer a;
		a.peer_id = i * 1000;
		a.active = i != 2;
		a.side = offer.side;
		answers.answers.push_back(a);
	}
	CHECK(SealWebAnswers(secret, answers, text));
	WebAnswers answers_back;
	CHECK(OpenWebAnswers(secret, text, answers_back));
	CHECK(answers_back.protocol == kProtocolVersion && answers_back.fingerprint == answers.fingerprint);
	CHECK(answers_back.answers.size() == 3);
	if(answers_back.answers.size() == 3)
	{
		CHECK(answers_back.answers[0] == answers.answers[0]);
		CHECK(answers_back.answers[1] == answers.answers[1] && !answers_back.answers[1].active);
		CHECK(answers_back.answers[2] == answers.answers[2]);
	}
	// an offer is no answer and the other way round
	CHECK(!OpenWebOffer(secret, text, back));
	std::string offer_text;
	CHECK(SealWebOffer(secret, offer, offer_text) && !OpenWebAnswers(secret, offer_text, answers_back));
	CHECK(!OpenWebAnswers(GenerateSecret(), text, answers_back));

	// The largest answers there can be still fit into a note: four browsers at once, IPv6 everywhere
	WebAnswers large;
	large.protocol = kProtocolVersion;
	for(uint64_t i = 1; i <= kWebMaxPending; i++)
	{
		WebAnswer a;
		a.peer_id = i;
		a.side.ufrag = "abcdefgh";
		a.side.pwd = "0123456789abcdefghijklmnopqrstuv";
		for(uint16_t k = 0; k < 4; k++)
		{
			WebCandidate c;
			ParseAddress("2001:db8:1:2:3:4:5:" + std::to_string(k + 1), static_cast<uint16_t>(9000 + k), c.address);
			a.side.candidates.push_back(c);
		}
		large.answers.push_back(a);
	}
	CHECK(SealWebAnswers(secret, large, text));
	CHECK(OpenWebAnswers(secret, text, answers_back) && answers_back.answers.size() == kWebMaxPending);
}

TEST(web_session_description_and_link)
{
	WebOffer offer = SampleOffer();
	std::string print = WebFingerprintToString(offer.fingerprint);
	CHECK(print.size() == 32 * 3 - 1 && print.substr(0, 5) == "01:08");
	std::array<uint8_t, kWebFingerprintSize> parsed{};
	CHECK(WebFingerprintFromString(print, parsed) && parsed == offer.fingerprint);
	CHECK(WebFingerprintFromString("01:08:0f", parsed) == false);
	CHECK(WebFingerprintFromString(print + ":00", parsed) == false);
	CHECK(WebFingerprintFromString("zz" + print.substr(2), parsed) == false);

	std::string sdp = WebOfferToSdp(offer);
	CHECK(sdp.find("m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n") != std::string::npos);
	CHECK(sdp.find("a=mid:0\r\n") != std::string::npos);
	CHECK(sdp.find("a=ice-ufrag:abcd\r\n") != std::string::npos);
	CHECK(sdp.find("a=ice-pwd:0123456789abcdefghijklmn\r\n") != std::string::npos);
	CHECK(sdp.find("a=fingerprint:sha-256 " + print + "\r\n") != std::string::npos);
	CHECK(sdp.find("a=setup:actpass\r\n") != std::string::npos);
	CHECK(sdp.find(" 203.0.113.7 54321 typ srflx raddr 0.0.0.0 rport 0\r\n") != std::string::npos);
	CHECK(sdp.find(" 2001:db8::5 4242 typ host\r\n") != std::string::npos);

	Secret secret{};
	for(size_t i = 0; i < secret.size(); i++)
		secret[i] = static_cast<uint8_t>(i);
	std::string key = SecretToString(secret);
	CHECK(WebInviteLink("https://example.org/play/", secret, "") == "https://example.org/play/#" + key);
	CHECK(WebInviteLink("https://example.org/play/", secret, "meet.example.org/m.php")
		== "https://example.org/play/#" + key + "?meet=meet.example.org/m.php");
	CHECK(WebInviteLink("", secret, "").empty());
	// the host's choice of STUN server travels with the link
	CHECK(WebInviteLink("https://example.org/play/", secret, "", "off") == "https://example.org/play/#" + key + "?stun=off");
	CHECK(WebInviteLink("https://example.org/play/", secret, "m.example.org/m.php", "stun.example.org:3478")
		== "https://example.org/play/#" + key + "?meet=m.example.org/m.php&stun=stun.example.org:3478");
	// Who invites and on what, right after the key, behind a "?" that older pages and apps skip
	CHECK(WebInviteLink("https://example.org/play/", secret, "", "", "Crypto90", "ps5")
		== "https://example.org/play/#" + key + "?n=Crypto90&c=ps5");
	CHECK(WebInviteLink("https://example.org/play/", secret, "m.example.org/m.php", "off", "Lea M\xc3\xbcller & Co", "pc")
		== "https://example.org/play/#" + key + "?n=Lea%20M%C3%BCller%20%26%20Co&c=pc&meet=m.example.org/m.php&stun=off");
	CHECK(WebInviteLink("https://example.org/play/", secret, "", "", "  ", "") == "https://example.org/play/#" + key);
	CHECK(WebInviteLink("https://example.org/play/", secret, "", "", "", "ps9") == "https://example.org/play/#" + key);
	CHECK(WebInviteLink("https://example.org/play/", secret, "", "", std::string(40, 'x'), "")
		== "https://example.org/play/#" + key + "?n=" + std::string(32, 'x'));
	{
		// and the app reads back what it writes
		Invite back;
		std::string error;
		CHECK(DecodeInvite(WebInviteLink("https://example.org/play/", secret, "m.example.org/m.php", "off", "Lea M\xc3\xbcller & Co", "xbox"),
			back, &error));
		CHECK(back.secret == secret && back.meet == "m.example.org/m.php" && back.host_name == "Lea M\xc3\xbcller & Co" && back.console == "xbox");
	}
	CHECK(WebStunForLink("").empty() && WebStunForLink("  ").empty());
	CHECK(WebStunForLink("off") == "off" && WebStunForLink(" OFF ") == "off");
	CHECK(WebStunForLink("stun.example.org") == "stun.example.org:3478");
	CHECK(WebStunForLink("stun.example.org:19302") == "stun.example.org:19302");
	CHECK(WebStunForLink("[2001:db8::1]:3478") == "[2001:db8::1]:3478");
	CHECK(WebStunForLink("exa mple").empty() && WebStunForLink("a&b=c").empty());

	CHECK(WebUrlFromText("") == kDefaultWebUrl);
	CHECK(WebUrlFromText("  ") == kDefaultWebUrl);
	CHECK(WebUrlFromText("example.org/play/") == "https://example.org/play/");
	CHECK(WebUrlFromText(" https://example.org/p/ ") == "https://example.org/p/");
	CHECK(WebUrlFromText("http://127.0.0.1:8080/web/") == "http://127.0.0.1:8080/web/");
	// nothing that would put the key where a server sees it, or that is no web address
	CHECK(WebUrlFromText("example.org/play/?x=").empty());
	CHECK(WebUrlFromText("example.org/#top").empty());
	CHECK(WebUrlFromText("ftp://example.org/").empty());
	CHECK(WebUrlFromText("exa mple.org").empty());
}

/** Stands in for the WebRTC side: what the host sends is kept, what a browser would send is handed in by the test. */
struct FakeGateway : WebGateway
{
	struct Shared
	{
		std::mutex mutex;
		Callbacks callbacks;
		std::vector<WebOffer> offers;
		size_t room = SIZE_MAX; // so many may be on their way in at once, as with the real one (kWebMaxPending)
		size_t own_addresses = 1; // so many addresses of this side stand in each answer
		size_t turned_away = 0; // offers handed in while there was no room
		std::map<uint64_t, std::vector<std::vector<uint8_t>>> sent;
		std::map<uint64_t, size_t> buffered;
		std::vector<uint64_t> closed;
		std::vector<uint64_t> connected;
		std::map<uint64_t, std::string> addresses; // where a browser is, if not at 203.0.113.7
		bool alive = true;
		std::function<void()> stop; // a test's own thread that calls back ends here
	};
	std::shared_ptr<Shared> shared;

	explicit FakeGateway(std::shared_ptr<Shared> s) : shared(std::move(s)) {}
	/** Of this browser's certificate: the test's page has the same. */
	static std::array<uint8_t, kWebFingerprintSize> Certificate(uint64_t peer_id)
	{
		std::array<uint8_t, kWebFingerprintSize> f{};
		f[0] = 0x77;
		f[1] = static_cast<uint8_t>(peer_id);
		return f;
	}
	void Stop() override
	{
		if(shared->stop)
			shared->stop();
	}
	std::array<uint8_t, kWebFingerprintSize> PeerFingerprint(uint64_t peer_id) override { return Certificate(peer_id); }
	~FakeGateway() override
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		shared->alive = false;
	}

	bool Offer(const WebOffer &offer) override
	{
		Callbacks cb;
		{
			std::lock_guard<std::mutex> lock(shared->mutex);
			size_t pending = 0;
			for(const WebOffer &o : shared->offers)
				pending += std::find(shared->connected.begin(), shared->connected.end(), o.peer_id) == shared->connected.end() ? 1 : 0;
			if(pending >= shared->room)
			{
				shared->turned_away++;
				return false;
			}
			shared->offers.push_back(offer);
			cb = shared->callbacks;
		}
		cb.on_answers_changed();
		return true;
	}

	WebAnswers Answers() override
	{
		WebAnswers out;
		out.protocol = kProtocolVersion;
		out.fingerprint.fill(0x42);
		std::lock_guard<std::mutex> lock(shared->mutex);
		for(const WebOffer &o : shared->offers)
		{
			if(std::find(shared->connected.begin(), shared->connected.end(), o.peer_id) != shared->connected.end())
				continue;
			WebAnswer a;
			a.peer_id = o.peer_id;
			a.side.ufrag = "host";
			a.side.pwd = "hosthosthosthosthosthost";
			for(size_t i = 0; i < shared->own_addresses; i++)
			{
				WebCandidate c;
				ParseAddress(i % 2 ? "2001:db8::" + std::to_string(9 + i) : "198.51.100." + std::to_string(9 + i), 9411, c.address);
				a.side.candidates.push_back(c);
			}
			out.answers.push_back(a);
		}
		return out;
	}

	bool Send(uint64_t peer_id, const uint8_t *data, size_t size) override
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		shared->sent[peer_id].emplace_back(data, data + size);
		return true;
	}

	size_t Buffered(uint64_t peer_id) override
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		auto it = shared->buffered.find(peer_id);
		return it == shared->buffered.end() ? 0 : it->second;
	}

	void Close(uint64_t peer_id) override
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		shared->closed.push_back(peer_id);
	}

	std::string PeerAddress(uint64_t peer_id) override
	{
		std::lock_guard<std::mutex> lock(shared->mutex);
		const auto at = shared->addresses.find(peer_id);
		return at == shared->addresses.end() ? "203.0.113.7:54321" : at->second;
	}
};

/** A host that takes browser guests through a FakeGateway, with a stand-in meeting point. */
struct WebTestHost
{
	FakeMeetingPoint point;
	std::shared_ptr<FakeGateway::Shared> web = std::make_shared<FakeGateway::Shared>();
	std::unique_ptr<TestHost> h;

	explicit WebTestHost(size_t max_guests = 4, JoinPolicy policy = JoinPolicy::Open,
		const std::function<void(HostConfig &)> &tweak = nullptr)
	{
		h = std::make_unique<TestHost>(max_guests, std::vector<uint8_t>(), [this, policy, tweak](HostConfig &c) {
			if(tweak)
				tweak(c);
			c.join_policy = policy;
			c.meet = TestMeet(point, {});
			c.web.enabled = true;
			c.web_factory = [this](const WebConfig &, const WebGateway::Callbacks &cb) {
				{
					std::lock_guard<std::mutex> lock(web->mutex);
					web->callbacks = cb;
				}
				return std::unique_ptr<WebGateway>(new FakeGateway(web));
			};
		});
	}

	/** As if a browser's data channel delivered this message. */
	void FromBrowser(uint64_t peer, const std::vector<uint8_t> &frame)
	{
		WebGateway::Callbacks cb;
		{
			std::lock_guard<std::mutex> lock(web->mutex);
			if(!web->alive)
				return;
			cb = web->callbacks;
		}
		cb.on_message(peer, frame.data(), frame.size());
	}

	std::vector<uint8_t> HelloFrame(const std::string &name, uint8_t version = kProtocolVersion, uint64_t player_id = 0)
	{
		HelloPayload hello;
		hello.name = name;
		hello.want = kWantVideo | kWantAudio;
		hello.controller = ControllerKind::Xbox;
		hello.player_id = player_id;
		std::vector<uint8_t> frame;
		frame.push_back(static_cast<uint8_t>(PacketType::Hello));
		frame.push_back(version);
		ByteWriter w(frame);
		WriteHello(w, hello);
		return frame;
	}

	void Join(uint64_t peer, const std::string &name, uint64_t player_id = 0)
	{
		{
			std::lock_guard<std::mutex> lock(web->mutex);
			web->connected.push_back(peer);
		}
		FromBrowser(peer, HelloFrame(name, kProtocolVersion, player_id));
	}

	/** What the host has sent to this browser so far, of one type. */
	std::vector<std::vector<uint8_t>> Sent(uint64_t peer, PacketType type)
	{
		std::vector<std::vector<uint8_t>> out;
		std::lock_guard<std::mutex> lock(web->mutex);
		for(const auto &frame : web->sent[peer])
		{
			if(!frame.empty() && frame[0] == static_cast<uint8_t>(type))
				out.push_back(frame);
		}
		return out;
	}

	size_t Count(uint64_t peer, PacketType type) { return Sent(peer, type).size(); }
};

/** The browsers a stand-in gateway took, in the order it took them. */
static std::vector<uint64_t> Taken(FakeGateway::Shared &web)
{
	std::vector<uint64_t> out;
	std::lock_guard<std::mutex> lock(web.mutex);
	for(const WebOffer &o : web.offers)
		out.push_back(o.peer_id);
	return out;
}

/** The Hello of a browser that reads big rooms, as the page's does. */
static std::vector<uint8_t> BrowserHello(uint64_t peer)
{
	HelloPayload hello;
	hello.name = "Guest " + std::to_string(peer);
	hello.want = kWantVideo | kWantAudio;
	hello.controller = ControllerKind::Xbox;
	hello.abilities = kAbilityBigRooms;
	std::vector<uint8_t> frame{ static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
	ByteWriter w(frame);
	WriteHello(w, hello);
	return frame;
}

/** A browser's note at a meeting point, as the page leaves it, or takes it away again once it is in. */
static void BrowserNote(FakeMeetingPoint &point, const Secret &secret, uint64_t peer, bool there)
{
	WebOffer offer = SampleOffer();
	offer.peer_id = peer;
	std::string note;
	CHECK(!there || SealWebOffer(secret, offer, note));
	HttpRequest request;
	request.url = "https://meet.test/psrpt_meet.php";
	request.body = MeetRequestBody(MeetRoomId(secret), peer, MeetRole::Guest, note);
	HttpResponse response;
	CHECK(point.Post()(request, response, nullptr) && response.status == 200);
}

/** The companion's side of the app with a stand-in gateway and meeting point; the test is the page. */
struct TestCompanion
{
	FakeMeetingPoint point;
	std::shared_ptr<FakeGateway::Shared> web = std::make_shared<FakeGateway::Shared>();
	std::atomic<uint64_t> now{1000};
	std::mutex mutex;
	std::vector<std::string> said; // what the app was told, in order
	CompanionConfig config;
	std::unique_ptr<Companion> c;

	explicit TestCompanion(std::vector<CompanionDevice> devices = {})
	{
		config.secret = GenerateSecret();
		config.meet = TestMeet(point, {});
		config.devices = std::move(devices);
		config.now_ms = [this] { return now.load(); };
		config.web_factory = [this](const WebConfig &, const WebGateway::Callbacks &cb) {
			web->callbacks = cb;
			return std::unique_ptr<WebGateway>(new FakeGateway(web));
		};
		CompanionCallbacks cb;
		cb.on_ask = [this](uint64_t peer, const std::string &name, const std::string &kind, const std::string &shown) {
			number = shown;
			Note("ask " + std::to_string(peer) + " " + name + " " + kind);
		};
		cb.on_open = [this](uint64_t peer, const CompanionDevice &d) { Note("open " + std::to_string(peer) + " " + d.name); };
		cb.on_message = [this](uint64_t peer, const std::string &text) { Note("text " + std::to_string(peer) + " " + std::to_string(text.size()) + " " + text.substr(0, 20)); };
		cb.on_closed = [this](uint64_t peer) { Note("closed " + std::to_string(peer)); };
		cb.on_devices = [this] {
			Note("devices " + std::to_string(c->Devices().size()));
			if(meanwhile)
				std::exchange(meanwhile, nullptr)();
		};
		c = std::make_unique<Companion>(config, cb);
	}

	void Note(const std::string &text)
	{
		std::lock_guard<std::mutex> lock(mutex);
		said.push_back(text);
	}
	std::vector<std::string> Said()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return std::exchange(said, {});
	}
	void Open(uint64_t peer) { web->callbacks.on_open(peer); }
	void Say(uint64_t peer, const std::string &text, size_t piece = 1000)
	{
		for(size_t from = 0; from == 0 || from < text.size(); from += piece)
		{
			const std::string part = text.substr(from, piece);
			std::vector<uint8_t> data(1, static_cast<uint8_t>((from == 0 ? 1 : 0) | (from + piece >= text.size() ? 2 : 0)));
			data.insert(data.end(), part.begin(), part.end());
			web->callbacks.on_message(peer, data.data(), data.size());
		}
	}
	static constexpr const char *kRandom = "0123456789abcdef";
	bool proved = false; // the app showed the last Hello() that it is the one
	std::string number; // of the last question here
	std::string shown; // on the last page that said Hello()
	std::function<void()> meanwhile; // once, while the app keeps its devices
	std::map<uint64_t, std::vector<std::string>> before; // what a page got while it said hello
	/** The way in as the page goes it; it tells its secret also to an app that proved nothing. */
	void Hello(uint64_t peer, const std::string &how, const std::string &with, const std::string &name = "Tablet", const std::string &id = std::string())
	{
		Open(peer);
		Say(peer, "hello\n1\n" + how + "\n" + id + "\n" + kRandom + "\n" + name + "\ntablet");
		std::vector<std::string> got = Got(peer);
		FakeGateway mine(web);
		proved = got.size() == 1 && got[0] == "app\n" + CompanionProof(how == "token" ? CompanionTokenMark(with) : with, kRandom,
			mine.Answers().fingerprint, FakeGateway::Certificate(peer));
		if(got.size() == 1 && got[0].compare(0, 4, "app\n") == 0)
		{
			shown = CompanionNumber(got[0].substr(4));
			Say(peer, "secret\n" + with);
		}
		else
			before[peer] = got;
	}
	/** The messages this page got since the last call. */
	std::vector<std::string> Got(uint64_t peer)
	{
		std::vector<std::string> out = std::exchange(before[peer], {});
		std::lock_guard<std::mutex> lock(web->mutex);
		for(const auto &piece : web->sent[peer])
		{
			if(piece[0] & 1)
				out.emplace_back();
			CHECK(!out.empty() && piece.size() <= 1200);
			out.back().append(piece.begin() + 1, piece.end());
		}
		web->sent[peer].clear();
		return out;
	}
	/** The token this page got with its "ok" (after `before`, when given), the only place it is ever told. */
	std::string Token(uint64_t peer, const std::string &id, const std::string &rights, const std::string &before = std::string())
	{
		std::vector<std::string> got = Got(peer);
		if(!before.empty() && !got.empty() && got[0] == before)
			got.erase(got.begin());
		const std::string start = "ok\n" + id + "\n", end = "\n" + rights;
		CHECK(got.size() == 1 && got[0].size() > start.size() + end.size() && got[0].compare(0, start.size(), start) == 0
			&& got[0].compare(got[0].size() - end.size(), end.size(), end) == 0);
		return got.empty() ? std::string() : got[0].substr(start.size(), got[0].size() - start.size() - end.size());
	}
	bool Closed(uint64_t peer)
	{
		std::lock_guard<std::mutex> lock(web->mutex);
		return std::find(web->closed.begin(), web->closed.end(), peer) != web->closed.end();
	}
};

TEST(companion_pairs_once_and_comes_back_by_its_token)
{
	TestCompanion t;
	using S = std::vector<std::string>;
	// Nobody gets in without a code, nor with a wrong one
	t.Hello(1, "code", "");
	CHECK(t.Got(1) == S{"no\ncode"});
	const std::string code = t.c->NewCode();
	CHECK(t.c->Link("https://example.org/play", code) == "https://example.org/play/companion/#" + SecretToString(t.config.secret) + "?p=" + code);
	t.Hello(2, "code", std::string(code.size(), 'A'));
	CHECK(t.Got(2) == S{"no\ncode"} && !t.proved);
	CHECK(t.Said().empty());

	// The right one waits for the word here, says nothing to the app before it, and works once
	t.Hello(3, "code", code, "Mika's tablet");
	CHECK(t.Got(3) == S{"wait"} && t.proved);
	CHECK(t.number.size() == 2 && t.number == t.shown);
	t.Say(3, "{\"do\":\"end\"}");
	CHECK(!t.c->Send(3, "{}"));
	CHECK(t.Said() == S{"ask 3 Mika's tablet tablet"});
	t.Hello(4, "code", code);
	CHECK(t.Got(4) == S{"no\ncode"});
	t.c->Allow(3, CompanionRights::Stream);
	t.c->Allow(3, CompanionRights::Everything); // a second click counts for nothing
	CHECK(t.Said() == (S{"devices 1", "open 3 Mika's tablet"}));
	const CompanionDevice device = t.c->Devices()[0];
	CHECK(device.rights == CompanionRights::Stream && device.kind == "tablet");
	const std::string token = t.Token(3, device.id, "stream");
	// The app keeps no more of the token than it needs to know it again
	CHECK(token.size() == 32 && device.mark == CompanionTokenMark(token) && device.mark.find(token) == std::string::npos);

	// Messages both ways, long ones in pieces
	t.Say(3, std::string(5000, 'x'));
	CHECK(t.Said() == S{"text 3 5000 xxxxxxxxxxxxxxxxxxxx"});
	const std::string state(300000, 'y');
	CHECK(t.c->Send(3, state));
	CHECK(t.Got(3) == S{state});
	CHECK(t.c->Send(3, ""));
	CHECK(t.Got(3) == S{""});

	// Gone and back, also after the app was started anew; another token does not work
	t.web->callbacks.on_closed(3);
	CHECK(t.Said() == S{"closed 3"});
	CHECK(!t.c->Send(3, "{}"));
	TestCompanion later({device});
	later.Hello(9, "token", token, "Tablet", device.id);
	CHECK(later.Said() == S{"open 9 Mika's tablet"} && later.proved);
	later.Hello(10, "token", std::string(32, 'b'), "Tablet", device.id);
	CHECK(later.Got(10) == S{"no\ntoken"} && !later.proved);
	later.Hello(12, "token", device.mark, "Tablet", device.id);
	CHECK(later.Got(12) == S{"no\ntoken"});
	later.Hello(13, "token", token, "Tablet", "another");
	CHECK(later.Got(13) == S{"no\ntoken"} && !later.proved);
	// Forgotten: out at once, and the token is worth nothing
	later.Got(9);
	later.c->SetRights(device.id, CompanionRights::Look);
	CHECK(later.c->Devices()[0].rights == CompanionRights::Look);
	later.c->Forget(device.id);
	CHECK(later.Got(9) == S{"no\ntoken"});
	CHECK(later.Closed(9));
	CHECK(later.Said() == (S{"devices 1", "closed 9", "devices 0"}));
	later.Hello(11, "token", token, "Tablet", device.id);
	CHECK(later.Got(11) == S{"no\ntoken"});
}

TEST(companion_keeps_strangers_and_oversized_messages_out)
{
	TestCompanion t;
	using S = std::vector<std::string>;
	// The code runs out, and ends with the QR code
	std::string code = t.c->NewCode();
	t.now += kCompanionCodeMs;
	t.Hello(1, "code", code);
	CHECK(t.Got(1) == S{"no\ncode"});
	code = t.c->NewCode();
	t.c->EndCode();
	t.Hello(2, "code", code);
	CHECK(t.Got(2) == S{"no\ncode"});
	// Another version, no hello, bytes of nothing
	t.Open(3);
	t.Say(3, "hello\n2\ncode\n\n0123456789abcdef\ny\nphone");
	CHECK(t.Got(3) == S{"no\nversion"});
	t.Open(4);
	t.Say(4, "{}");
	CHECK(t.Got(4) == S{"no\nversion"});
	const uint8_t middle[] = {0, 'x'};
	t.Open(5);
	t.web->callbacks.on_message(5, middle, 0);
	t.web->callbacks.on_message(5, middle, sizeof(middle));
	CHECK(t.Got(5).empty());
	// A stranger has nothing long to say
	t.Say(5, std::string(3000, 'x'));
	CHECK(t.Closed(5));
	// Denied; and who is in and sends too much is out
	t.Hello(6, "code", t.c->NewCode());
	t.c->Deny(6);
	CHECK(t.Got(6) == (S{"wait", "no\ndenied"}));
	t.Hello(7, "code", t.c->NewCode());
	t.c->Allow(7, CompanionRights::Everything);
	t.Said();
	const std::string token = t.Token(7, t.c->Devices()[0].id, "everything", "wait");
	t.Say(7, std::string(kCompanionMaxIn + 1, 'x'));
	CHECK(t.Closed(7));
	CHECK(t.Said() == S{"closed 7"});
	// Six at once
	const std::string id = t.c->Devices()[0].id;
	for(uint64_t peer = 20; peer < 20 + kCompanionMaxConnected; peer++)
		t.Hello(peer, "token", token, "Tablet", id);
	CHECK(t.Said().size() == kCompanionMaxConnected);
	t.Hello(30, "token", token, "Tablet", id);
	CHECK(t.Got(30) == S{"no\nfull"});
	CHECK(t.Said().empty());
	// Nor with a yes at the app; nothing is kept of it then
	t.Hello(31, "code", t.c->NewCode());
	CHECK(t.Said() == S{"ask 31 Tablet tablet"});
	t.c->Allow(31, CompanionRights::Everything);
	CHECK(t.Got(31) == (S{"wait", "no\nfull"}) && t.Said().empty() && t.c->Devices().size() == 1);
	// The sixth comes in between the yes and the way in, or the one who waited goes: nobody has that token
	t.web->callbacks.on_closed(20);
	t.Hello(32, "code", t.c->NewCode());
	t.Said();
	t.meanwhile = [&t, token, id] { t.Hello(33, "token", token, "Tablet", id); };
	t.c->Allow(32, CompanionRights::Everything);
	CHECK(t.Got(32) == (S{"wait", "no\nfull"}) && t.c->Devices().size() == 1);
	CHECK(t.Said() == (S{"devices 2", "open 33 Tablet", "devices 1"}));
	t.web->callbacks.on_closed(21);
	t.Hello(34, "code", t.c->NewCode());
	t.meanwhile = [&t] { t.web->callbacks.on_closed(34); };
	t.c->Allow(34, CompanionRights::Everything);
	CHECK(t.c->Devices().size() == 1 && t.c->Devices()[0].id == id);
}

TEST(companion_shows_that_it_is_the_app_first)
{
	// Nobody but the app of this connection can say the proof: another secret, another random text or somebody in between
	std::array<uint8_t, kWebFingerprintSize> app{}, device{}, between{};
	app[0] = 1;
	device[0] = 2;
	between[0] = 3;
	const std::string proof = CompanionProof("the code", "0123456789abcdef", app, device);
	CHECK(proof.size() == 43 && proof == CompanionProof("the code", "0123456789abcdef", app, device));
	// The page's companion/link.js makes the same (test/web/companion.test.mjs)
	CHECK(proof == "Rpj1W2x6pRDoy7Nxy-r94myiXitJsWMDdnLWrJQjQHE");
	CHECK(proof != CompanionProof("the code", "0123456789abcdef", app, between) && proof != CompanionProof("the code", "0123456789abcdef", between, device));
	CHECK(proof != CompanionProof("the cod", "0123456789abcdef", app, device) && proof != CompanionProof("the code", "0123456789abcdee", app, device));
	CHECK(CompanionProof("", "0123456789abcdef", app, device).empty());
	CHECK(CompanionNumber(proof) == "72" && CompanionNumber("AAAA") == "00" && CompanionNumber("").empty());

	TestCompanion t;
	using S = std::vector<std::string>;
	// The code stays good for the one who knows it, whoever only said hello
	const std::string code = t.c->NewCode();
	t.Open(1);
	t.Say(1, std::string("hello\n1\ncode\n\n") + TestCompanion::kRandom + "\nStranger\nphone");
	CHECK(t.Got(1).size() == 1);
	t.Say(1, "hello again");
	CHECK(t.Got(1) == S{"no\ncode"});
	// Too short a text to be random: no page of ours
	t.Open(2);
	t.Say(2, "hello\n1\ncode\n\nshort\nStranger\nphone");
	CHECK(t.Got(2) == S{"no\nversion"});
	// Without a name it can still be asked about
	t.Hello(3, "code", code, "");
	CHECK(t.proved && t.Said() == S{"ask 3 Companion tablet"});
	t.c->Allow(3, CompanionRights::Look);
	CompanionDevice who;
	CHECK(t.c->Who(3, who) && who.name == "Companion" && who.rights == CompanionRights::Look);
	t.c->SetRights(who.id, CompanionRights::Stream);
	CHECK(t.c->Who(3, who) && who.rights == CompanionRights::Stream);
	t.c->Forget(who.id);
	CHECK(!t.c->Who(3, who) && !t.c->Who(4, who));
	t.Said();
	// Nobody waits for ever, and in the way of others
	t.Hello(5, "code", t.c->NewCode());
	t.Said();
	t.now += kCompanionCodeMs + 1;
	WebOffer offer = SampleOffer();
	std::string text;
	CHECK(SealWebOffer(t.config.secret, offer, text));
	HttpRequest request;
	request.url = "https://meet.test/psrpt_meet.php";
	request.body = MeetRequestBody(MeetRoomId(t.config.secret), offer.peer_id, MeetRole::Guest, text);
	HttpResponse response;
	CHECK(t.point.Post()(request, response, nullptr));
	CHECK(WaitFor([&] { return t.Closed(5); }, 8000));
	CHECK(WaitFor([&] { return t.Said() == S{"closed 5"}; }, 1000));
}

TEST(companion_ends_while_browsers_still_talk)
{
	for(int round = 0; round < 200; round++)
	{
		TestCompanion t;
		std::atomic<bool> end{false};
		std::thread talks([&] {
			for(uint64_t peer = 1; !end; peer++)
			{
				t.web->callbacks.on_answers_changed();
				t.Open(peer);
				t.Say(peer, "nothing we know");
			}
		});
		t.web->stop = [&] {
			end = true;
			if(talks.joinable())
				talks.join();
		};
		std::this_thread::sleep_for(std::chrono::microseconds(200 * (round % 5)));
		t.c.reset();
		CHECK(end);
	}
}

TEST(net_companion_is_found_at_the_meeting_point)
{
	TestCompanion t;
	const std::string room = MeetRoomId(t.config.secret);
	CHECK(WaitFor([&] { return t.c->State() == MeetState::Ok; }, 4000));
	t.Open(77); // connected, and never says who it is
	t.now += 11000;
	WebOffer offer = SampleOffer();
	std::string text;
	CHECK(SealWebOffer(t.config.secret, offer, text));
	HttpPost post = t.point.Post();
	// Its answer stands there for the page, and the silent one is let go of
	CHECK(WaitFor([&] {
		HttpRequest request;
		request.url = "https://meet.test/psrpt_meet.php";
		request.body = MeetRequestBody(room, offer.peer_id, MeetRole::Guest, text);
		HttpResponse response;
		MeetReply reply;
		if(!post(request, response, nullptr) || !ParseMeetReply(response.body, reply, nullptr))
			return false;
		for(const std::string &note : reply.notes)
		{
			WebAnswers answers;
			if(OpenWebAnswers(t.config.secret, note, answers))
				return answers.answers.size() == 1 && answers.answers[0].peer_id == offer.peer_id;
		}
		return false;
	}, 4000));
	CHECK(t.Closed(77));
	std::lock_guard<std::mutex> lock(t.web->mutex);
	CHECK(t.web->offers.size() == 1);
}

TEST(net_companion_takes_a_device_that_had_to_wait_once_there_is_room)
{
	TestCompanion t;
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->room = 1;
	}
	CHECK(WaitFor([&] { return t.c->State() == MeetState::Ok; }, 4000));
	const auto offers = [&] {
		std::lock_guard<std::mutex> lock(t.web->mutex);
		return t.web->offers.size();
	};
	BrowserNote(t.point, t.config.secret, 1000, true);
	CHECK(WaitFor([&] { return offers() == 1; }, 4000));
	BrowserNote(t.point, t.config.secret, 1001, true);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(t.web->mutex);
		return t.web->turned_away >= 2;
	}, 4000));
	CHECK(offers() == 1);
	// The first one is in: the other's turn, and each only once
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->connected.push_back(1000);
	}
	CHECK(WaitFor([&] { return offers() == 2; }, 4000));
	SleepMs(200);
	std::lock_guard<std::mutex> lock(t.web->mutex);
	CHECK(t.web->offers.size() == 2 && t.web->offers[0].peer_id == 1000 && t.web->offers[1].peer_id == 1001);
}

TEST(net_browser_is_led_to_the_host_by_the_meeting_point)
{
	WebTestHost t;
	const Secret secret = t.h->config.secret;
	const std::string room = MeetRoomId(secret);
	CHECK(t.h->host->WebGuestsOn());
	CHECK(WaitFor([&] { return t.h->host->Reach().meet == MeetState::Ok; }, 4000));

	// A browser leaves its note, as the page does
	WebOffer offer = SampleOffer();
	std::string note;
	CHECK(SealWebOffer(secret, offer, note));
	HttpPost post = t.point.Post();
	auto visit = [&](const std::string &text) {
		HttpRequest request;
		request.url = "https://meet.test/psrpt_meet.php";
		request.body = MeetRequestBody(room, offer.peer_id, MeetRole::Guest, text);
		HttpResponse response;
		MeetReply reply;
		if(post(request, response, nullptr) && response.status == 200)
			ParseMeetReply(response.body, reply, nullptr);
		return reply.notes;
	};
	visit(note);

	// The host finds it, hands it to the WebRTC side once, and answers with a note of its own
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(t.web->mutex);
		return t.web->offers.size() == 1;
	}, 4000));
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		CHECK(t.web->offers[0].peer_id == offer.peer_id && t.web->offers[0].side.ufrag == "abcd");
	}
	WebAnswers answers;
	CHECK(WaitFor([&] {
		for(const std::string &text : visit(note))
		{
			if(OpenWebAnswers(secret, text, answers))
				return true;
		}
		return false;
	}, 4000));
	CHECK(answers.protocol == kProtocolVersion && answers.answers.size() == 1);
	if(answers.answers.size() == 1)
	{
		CHECK(answers.answers[0].peer_id == offer.peer_id && answers.answers[0].side.ufrag == "host");
		CHECK(answers.answers[0].side.candidates.size() == 1);
	}
	// the app's own note is still there next to it: two notes of the host
	CHECK(visit(note).size() == 2);

	// The note stays at the meeting point for a while: it is acted on only once
	SleepMs(300);
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		CHECK(t.web->offers.size() == 1);
	}

	// Once the browser is in, the answer is taken away again
	t.Join(offer.peer_id, "Pixel");
	CHECK(WaitFor([&] { return t.h->host->Guests().size() == 1; }, 2000));
	{
		WebGateway::Callbacks cb;
		{
			std::lock_guard<std::mutex> lock(t.web->mutex);
			cb = t.web->callbacks;
		}
		cb.on_answers_changed();
	}
	CHECK(WaitFor([&] { return visit(note).size() == 1; }, 4000));

	// Somebody without the invite leaves a note: nothing happens
	WebOffer stranger = SampleOffer();
	stranger.peer_id = 99;
	std::string stranger_note;
	CHECK(SealWebOffer(GenerateSecret(), stranger, stranger_note));
	HttpRequest request;
	request.url = "https://meet.test/psrpt_meet.php";
	request.body = MeetRequestBody(room, stranger.peer_id, MeetRole::Guest, stranger_note);
	HttpResponse response;
	post(request, response, nullptr);
	SleepMs(300);
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		CHECK(t.web->offers.size() == 1);
	}
}

TEST(net_more_browsers_at_once_than_can_be_on_their_way_in_get_their_turn)
{
	WebTestHost t(15);
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->room = kWebMaxPending;
	}
	CHECK(WaitFor([&] { return t.h->host->Reach().meet == MeetState::Ok; }, 4000));
	const size_t count = 14;
	for(uint64_t i = 0; i < count; i++)
		BrowserNote(t.point, t.h->config.secret, 1000 + i, true);
	std::vector<uint64_t> in;
	for(size_t round = 0; in.size() < count && round < 2 * count; round++)
	{
		// As many as can be are on their way in, never more; the others are handed in again until there is room
		const size_t want = std::min(count, in.size() + kWebMaxPending);
		CHECK(WaitFor([&] { return Taken(*t.web).size() == want; }, 4000));
		if(want < count)
		{
			size_t before;
			{
				std::lock_guard<std::mutex> lock(t.web->mutex);
				before = t.web->turned_away;
			}
			CHECK(WaitFor([&] {
				std::lock_guard<std::mutex> lock(t.web->mutex);
				return t.web->turned_away > before + 1;
			}, 4000));
			CHECK(Taken(*t.web).size() == want);
		}
		// These are in: the next ones' turn
		for(const uint64_t peer : Taken(*t.web))
		{
			if(std::find(in.begin(), in.end(), peer) != in.end())
				continue;
			{
				std::lock_guard<std::mutex> lock(t.web->mutex);
				t.web->connected.push_back(peer);
			}
			t.FromBrowser(peer, BrowserHello(peer));
			in.push_back(peer);
		}
		CHECK(WaitFor([&] { return t.h->host->Guests().size() == in.size(); }, 2000));
	}
	CHECK(in.size() == count && t.h->host->Guests().size() == count);
	// Each of them once: who is in is not handed in again while the note is still there
	SleepMs(200);
	std::vector<uint64_t> taken = Taken(*t.web);
	std::sort(taken.begin(), taken.end());
	CHECK(taken.size() == count && std::unique(taken.begin(), taken.end()) == taken.end());
}

TEST(web_gateway_says_when_it_has_no_room_for_one_more)
{
	if(!WebGuestsSupported())
		return;
	WebConfig config;
	config.enabled = true;
	std::unique_ptr<WebGateway> web = CreateWebGateway(config, WebGateway::Callbacks());
	CHECK(web != nullptr);
	if(!web)
		return;
	WebOffer offer = SampleOffer();
	for(uint64_t i = 1; i <= kWebMaxPending; i++)
	{
		offer.peer_id = i;
		CHECK(web->Offer(offer));
	}
	offer.peer_id = 1;
	CHECK(web->Offer(offer)); // being taken care of
	offer.peer_id = 99;
	CHECK(!web->Offer(offer) && !web->Offer(offer));
	// One of them is gone: there is room again
	web->Close(1);
	CHECK(WaitFor([&] { return web->Offer(offer); }, 4000));
	web->Stop();
}

TEST(net_no_name_holds_a_tag_before_or_after_its_player_is_let_in)
{
	WebTestHost t(4, JoinPolicy::Ask, [](HostConfig &c) { c.name = "<b>Nova</b>"; });
	Host &host = *t.h->host;
	const uint64_t peer = 7001;
	t.Join(peer, "<i>Leo</i>");
	CHECK(WaitFor([&] { return host.Pending().size() == 1; }, 2000));
	const std::vector<PendingGuest> pending = host.Pending();
	CHECK(!pending.empty() && pending[0].name == PlainName("<i>Leo</i>"));
	if(pending.empty())
		return;
	host.Admit(pending[0].id, true);
	t.FromBrowser(peer, t.HelloFrame("<i>Leo</i>")); // asks until it is answered
	CHECK(WaitFor([&] { return host.Guests().size() == 1 && t.Count(peer, PacketType::State) >= 1; }, 2000));
	CHECK(host.Guests().size() == 1 && host.Guests()[0].name == PlainName("<i>Leo</i>"));
	CHECK(host.SendChat("hello", {}, {}).name == PlainName("<b>Nova</b>"));
	// As it goes out
	for(const PacketType type : { PacketType::Welcome, PacketType::State })
	{
		for(const std::vector<uint8_t> &sent : t.Sent(peer, type))
		{
			const std::string bytes(sent.begin(), sent.end());
			CHECK(bytes.find("<b>") == std::string::npos && bytes.find("<i>") == std::string::npos);
			CHECK(bytes.find("Nova") != std::string::npos);
		}
	}
}

TEST(net_browser_guest_is_a_guest_like_any_other)
{
	WebTestHost t;
	Host &host = *t.h->host;
	const uint64_t peer = 7001;

	t.Join(peer, "Pixel");
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));
	std::vector<GuestInfo> guests = host.Guests();
	CHECK(guests.size() == 1);
	if(guests.size() != 1)
		return;
	CHECK(guests[0].name == "Pixel" && guests[0].slot == 1 && guests[0].web);
	CHECK(guests[0].address == "203.0.113.7:54321" && guests[0].controller == ControllerKind::Xbox);
	CHECK(t.h->keyframe_requests >= 1); // it wants video and needs a place to start

	// Welcome first, then it is kept informed like everybody else
	auto welcomes = t.Sent(peer, PacketType::Welcome);
	CHECK(welcomes.size() == 1);
	if(welcomes.size() == 1)
	{
		WelcomePayload w;
		ByteReader r(welcomes[0].data() + 1, welcomes[0].size() - 1);
		CHECK(ReadWelcome(r, w) && w.slot == 1 && w.host_name == "Host" && w.conn_id != 0 && w.stream.width == 1280);
	}
	CHECK(WaitFor([&] { return t.Count(peer, PacketType::State) >= 2; }, 2000));
	{
		auto states = t.Sent(peer, PacketType::State);
		SessionState s;
		ByteReader r(states.back().data() + 1, states.back().size() - 1);
		CHECK(ReadSessionState(r, s) && s.your_slot == 1 && s.participants.size() == 2);
		// everybody is told who came with a browser: the host did not, this guest did
		if(s.participants.size() == 2)
		{
			CHECK(!(s.participants[0].flags & kParticipantWeb));
			CHECK(s.participants[1].slot == 1 && (s.participants[1].flags & kParticipantWeb));
		}
	}
	// a Hello that comes again (its Welcome got lost) is answered again, without a second guest
	t.FromBrowser(peer, t.HelloFrame("Pixel"));
	CHECK(t.Count(peer, PacketType::Welcome) == 2 && host.Guests().size() == 1);

	// its controller reaches the console
	PadState pad;
	pad.buttons = kButtonCross | kButtonR1;
	pad.left_x = 12000;
	std::vector<uint8_t> input{ static_cast<uint8_t>(PacketType::Input) };
	ByteWriter iw(input);
	iw.U32(1);
	WritePadState(iw, pad);
	t.FromBrowser(peer, input);
	CHECK(WaitFor([&] { return host.MixedInput().buttons == (kButtonCross | kButtonR1); }, 2000));
	CHECK(host.MixedInput().left_x == 12000);

	// a ping is answered
	std::vector<uint8_t> ping{ static_cast<uint8_t>(PacketType::Ping) };
	ByteWriter pw(ping);
	pw.U32(5);
	pw.U64(123456);
	pw.U8(kWantVideo | kWantAudio);
	pw.U16(17);
	pw.U8(static_cast<uint8_t>(ControllerKind::DualSense));
	pw.U8(0);
	pw.U8(80);
	t.FromBrowser(peer, ping);
	auto pongs = t.Sent(peer, PacketType::Pong);
	CHECK(pongs.size() == 1);
	if(pongs.size() == 1)
	{
		ByteReader r(pongs[0].data() + 1, pongs[0].size() - 1);
		CHECK(r.U32() == 5 && r.U64() == 123456);
	}
	CHECK(WaitFor([&] {
		auto g = host.Guests();
		return g.size() == 1 && g[0].controller == ControllerKind::DualSense && g[0].battery == 80 && g[0].rtt_ms == 17;
	}, 2000));

	// the console's picture and sound go out to it, without header and seal
	std::vector<uint8_t> sps = { 0, 0, 0, 1, 0x67, 0x64, 0x00, 0x20, 0, 0, 0, 1, 0x68, 0xee };
	host.PushVideo(sps.data(), sps.size(), 0, false);
	std::vector<uint8_t> key(3000, 0x55);
	key[0] = 0;
	key[1] = 0;
	key[2] = 1;
	key[3] = 0x65; // IDR
	host.PushVideo(key.data(), key.size(), 0, false);
	CHECK(t.Count(peer, PacketType::VideoConfig) >= 1);
	auto video = t.Sent(peer, PacketType::Video);
	CHECK(video.size() == VideoFragmentCount(key.size()));
	if(!video.empty())
	{
		VideoFragmentHeader vh;
		ByteReader r(video[0].data() + 1, video[0].size() - 1);
		CHECK(ReadVideoFragmentHeader(r, vh) && vh.total_size == key.size() && (vh.flags & kVideoKey));
		CHECK(r.remaining() == kVideoFragmentSize);
	}
	uint8_t opus[40] = { 1, 2, 3 };
	host.PushAudio(opus, sizeof(opus));
	CHECK(t.Count(peer, PacketType::Audio) == 1);

	// it writes in the chat, and reads what the host writes
	ChatMessage up;
	up.seq = 1;
	up.text = "hello from a browser";
	std::vector<uint8_t> chat{ static_cast<uint8_t>(PacketType::ChatUp) };
	ByteWriter cw(chat);
	WriteChatMessage(cw, up);
	t.FromBrowser(peer, chat);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(t.h->mutex);
		return t.h->chats.size() == 1;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(t.h->mutex);
		CHECK(t.h->chats.size() == 1 && t.h->chats[0].text == "hello from a browser" && t.h->chats[0].name == "Pixel");
	}
	CHECK(t.Count(peer, PacketType::ChatUpAck) == 1 && t.Count(peer, PacketType::Chat) >= 1);
	host.SendChat("welcome", ChatEmbed(), {});
	CHECK(WaitFor([&] { return t.Count(peer, PacketType::Chat) >= 2; }, 2000));

	// a second browser, and one too many
	t.Join(7002, "Second");
	CHECK(WaitFor([&] { return host.Guests().size() == 2; }, 2000));
	CHECK(host.Guests()[1].slot == 2);

	// the host removes the first one: it is told, and its connection is closed a moment later
	host.KickGuest(1);
	auto byes = t.Sent(peer, PacketType::Bye);
	CHECK(byes.size() == 2 && byes[0].size() == 2 && byes[0][1] == static_cast<uint8_t>(ByeReason::Kicked));
	CHECK(host.Guests().size() == 1);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(t.web->mutex);
		return std::find(t.web->closed.begin(), t.web->closed.end(), peer) != t.web->closed.end();
	}, 3000));

	// the second one's connection breaks: it is gone at once
	WebGateway::Callbacks cb;
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		cb = t.web->callbacks;
	}
	cb.on_closed(7002);
	CHECK(host.Guests().empty());
}

TEST(net_browser_guests_version_places_and_goodbye)
{
	WebTestHost t(2);
	Host &host = *t.h->host;

	// a page that speaks another version is told so
	t.FromBrowser(1, t.HelloFrame("Old", kProtocolVersion + 1));
	auto rejects = t.Sent(1, PacketType::Reject);
	CHECK(rejects.size() == 1 && host.Guests().empty());
	if(rejects.size() == 1)
	{
		CHECK(rejects[0].size() == 2 + kHandshakeNonceSize);
		CHECK(rejects[0].back() == static_cast<uint8_t>(RejectReason::Version));
	}

	// garbage is ignored
	t.FromBrowser(2, { static_cast<uint8_t>(PacketType::Hello) });
	t.FromBrowser(2, { static_cast<uint8_t>(PacketType::Hello), kProtocolVersion, 1, 2, 3 });
	t.FromBrowser(2, { static_cast<uint8_t>(PacketType::Input), 0, 0, 0, 1 }); // not from a guest
	CHECK(host.Guests().empty());

	// two places, a third browser finds the session full
	t.Join(10, "One", 111);
	t.Join(11, "Two", 222);
	CHECK(WaitFor([&] { return host.Guests().size() == 2; }, 2000));
	t.Join(12, "Three", 333);
	auto full = t.Sent(12, PacketType::Reject);
	CHECK(full.size() == 1 && host.Guests().size() == 2);
	if(full.size() == 1)
		CHECK(full[0].back() == static_cast<uint8_t>(RejectReason::Full));

	// the first one's connection broke and it comes back over a new one: same place, no ghost
	t.Join(13, "One", 111);
	CHECK(WaitFor([&] {
		auto g = host.Guests();
		return g.size() == 2 && g[0].slot == 1 && g[0].name == "One";
	}, 2000));
	CHECK(t.Count(13, PacketType::Welcome) == 1);

	// it leaves on its own
	t.FromBrowser(13, { static_cast<uint8_t>(PacketType::Bye), static_cast<uint8_t>(ByeReason::Quit) });
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));

	// the host stops sharing: whoever is left is told
	t.h->host->Stop();
	auto byes = t.Sent(11, PacketType::Bye);
	CHECK(byes.size() == 2);
	if(!byes.empty())
		CHECK(byes[0][1] == static_cast<uint8_t>(ByeReason::HostEnded));
}

TEST(net_browser_is_handed_a_new_invite_until_it_says_so)
{
	WebTestHost t;
	Host &host = *t.h->host;
	t.Join(40, "Webby", 0x4040);
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));
	const Secret fresh = GenerateSecret();
	host.SetSecret(fresh, NewKeyFor::GuestsInside);
	// Sent again while the page says nothing (one from before never does)
	CHECK(WaitFor([&] { return t.Count(40, PacketType::NewKey) >= 2; }, 3000));
	const std::vector<std::vector<uint8_t>> frames = t.Sent(40, PacketType::NewKey);
	if(frames.empty())
		return;
	NewKey k;
	ByteReader r(frames.back().data() + 1, frames.back().size() - 1);
	CHECK(ReadNewKey(r, k) && k.secret == fresh);
	std::vector<uint8_t> ack = { static_cast<uint8_t>(PacketType::NewKeyAck) };
	ByteWriter w(ack);
	w.U32(k.number);
	t.FromBrowser(40, ack);
	const size_t sent = t.Count(40, PacketType::NewKey);
	SleepMs(1000);
	CHECK(t.Count(40, PacketType::NewKey) == sent);
	CHECK(host.Guests().size() == 1);
}

TEST(net_browser_with_a_queue_ticket_gets_in_at_once)
{
	// The page joins as a streamer's viewer queue called it (docs/viewer-queue.md): with its ticket
	WebTestHost t(4, JoinPolicy::Ask);
	Host &host = *t.h->host;
	TicketRights rights;
	rights.camera = false;
	rights.chat = false;
	host.AddTicket("ticket-web", rights, 5000);
	host.SetQueueDoor(true);
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->connected.push_back(30);
		t.web->connected.push_back(31);
	}
	HelloPayload hello;
	hello.name = "luna_plays";
	hello.want = kWantVideo | kWantAudio;
	hello.controller = ControllerKind::DualSense;
	hello.player_id = 0x3030;
	hello.ticket = "ticket-web";
	std::vector<uint8_t> frame = { static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
	ByteWriter w(frame);
	WriteHello(w, hello);
	t.FromBrowser(30, frame);
	CHECK(WaitFor([&] { return t.Count(30, PacketType::Welcome) == 1; }, 2000));
	CHECK(host.Pending().empty());
	// Without a ticket another browser knocks
	t.FromBrowser(31, t.HelloFrame("Stranger", kProtocolVersion, 0x3131));
	CHECK(WaitFor([&] { return host.Pending().size() == 1; }, 2000));
	CHECK(t.Count(31, PacketType::Welcome) == 0);
	host.Admit(host.Pending()[0].id, false);
}

TEST(net_browser_guest_waits_to_be_let_in)
{
	WebTestHost t(4, JoinPolicy::Ask);
	Host &host = *t.h->host;
	t.Join(20, "Webby", 4242);
	CHECK(WaitFor([&] { return host.Pending().size() == 1; }, 2000));
	auto waits = t.Sent(20, PacketType::Waiting);
	CHECK(!waits.empty());
	if(!waits.empty())
		CHECK(waits[0].size() == 1 + kHandshakeNonceSize);
	std::vector<PendingGuest> pending = host.Pending();
	CHECK(!pending.empty() && pending[0].web && pending[0].name == "Webby");
	CHECK(host.Guests().empty() && t.Count(20, PacketType::Welcome) == 0);
	if(!pending.empty())
		host.Admit(pending[0].id, true);
	// The page asks again and gets in
	t.Join(20, "Webby", 4242);
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));
	CHECK(t.Count(20, PacketType::Welcome) == 1);

	// Another one is refused
	t.Join(21, "Troll", 4343);
	CHECK(WaitFor([&] { return host.Pending().size() == 1; }, 2000));
	pending = host.Pending();
	if(!pending.empty())
		host.Admit(pending[0].id, false);
	t.Join(21, "Troll", 4343);
	auto refused = t.Sent(21, PacketType::Reject);
	CHECK(!refused.empty() && host.Guests().size() == 1);
	if(!refused.empty())
		CHECK(refused.back().back() == static_cast<uint8_t>(RejectReason::Refused));
}

TEST(net_browser_that_cannot_keep_up_gets_no_more_video_until_it_can)
{
	WebTestHost t;
	Host &host = *t.h->host;
	const uint64_t peer = 5;
	t.Join(peer, "Slow");
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));

	std::vector<uint8_t> sps = { 0, 0, 0, 1, 0x67, 0x64, 0x00, 0x20, 0, 0, 0, 1, 0x68, 0xee };
	host.PushVideo(sps.data(), sps.size(), 0, false);
	std::vector<uint8_t> key(2000, 0x11);
	key[0] = 0, key[1] = 0, key[2] = 1, key[3] = 0x65;
	std::vector<uint8_t> delta(1500, 0x22);
	delta[0] = 0, delta[1] = 0, delta[2] = 1, delta[3] = 0x41;
	host.PushVideo(key.data(), key.size(), 0, false);
	host.PushVideo(delta.data(), delta.size(), 0, false);
	size_t before = t.Count(peer, PacketType::Video);
	CHECK(before == VideoFragmentCount(key.size()) + VideoFragmentCount(delta.size()));

	// packets pile up in front of its connection, for longer than a moment
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->buffered[peer] = 50000;
	}
	host.PushVideo(delta.data(), delta.size(), 0, false); // the pile is noticed here
	SleepMs(350);
	size_t sent_until_held = t.Count(peer, PacketType::Video);
	host.PushVideo(delta.data(), delta.size(), 0, false);
	host.PushVideo(delta.data(), delta.size(), 0, false);
	CHECK(t.Count(peer, PacketType::Video) == sent_until_held); // held back
	uint8_t opus[20] = { 9 };
	host.PushAudio(opus, sizeof(opus));
	CHECK(t.Count(peer, PacketType::Audio) == 1); // sound still goes out: it is small

	// the pile is gone: a key frame is asked for, and the picture starts over with it
	int requests = t.h->keyframe_requests;
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->buffered[peer] = 0;
	}
	CHECK(WaitFor([&] { return t.h->keyframe_requests > requests; }, 3000));
	host.PushVideo(delta.data(), delta.size(), 0, false);
	CHECK(t.Count(peer, PacketType::Video) == sent_until_held); // nothing decodes without the key frame
	host.PushVideo(key.data(), key.size(), 0, false);
	CHECK(t.Count(peer, PacketType::Video) == sent_until_held + VideoFragmentCount(key.size()));
	host.PushVideo(delta.data(), delta.size(), 0, false);
	CHECK(t.Count(peer, PacketType::Video) == sent_until_held + VideoFragmentCount(key.size()) + VideoFragmentCount(delta.size()));
}

TEST(net_browser_that_keeps_falling_behind_is_named_to_the_host_once)
{
	WebTestHost t;
	Host &host = *t.h->host;
	const uint64_t peer = 6;
	t.Join(peer, "Slow");
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));

	std::vector<uint8_t> sps = { 0, 0, 0, 1, 0x67, 0x64, 0x00, 0x20, 0, 0, 0, 1, 0x68, 0xee };
	host.PushVideo(sps.data(), sps.size(), 0, false);
	std::vector<uint8_t> key(2000, 0x11);
	key[0] = 0, key[1] = 0, key[2] = 1, key[3] = 0x65;
	std::vector<uint8_t> delta(1500, 0x22);
	delta[0] = 0, delta[1] = 0, delta[2] = 1, delta[3] = 0x41;
	host.PushVideo(key.data(), key.size(), 0, false);

	// Its connection falls behind, the pile goes away, the picture starts over with a key frame
	auto falls_behind_and_recovers = [&] {
		{
			std::lock_guard<std::mutex> lock(t.web->mutex);
			t.web->buffered[peer] = 50000;
		}
		host.PushVideo(delta.data(), delta.size(), 0, false); // the pile is noticed here
		SleepMs(350);
		size_t held_at = t.Count(peer, PacketType::Video);
		host.PushVideo(delta.data(), delta.size(), 0, false);
		CHECK(t.Count(peer, PacketType::Video) == held_at); // held back
		{
			std::lock_guard<std::mutex> lock(t.web->mutex);
			t.web->buffered[peer] = 0;
		}
		// Video flows again with the first key frame after the host has seen the pile gone
		CHECK(WaitFor([&] {
			host.PushVideo(key.data(), key.size(), 0, false);
			return t.Count(peer, PacketType::Video) > held_at;
		}, 3000));
	};

	// Once or twice is a hiccup: nothing is said
	falls_behind_and_recovers();
	falls_behind_and_recovers();
	SleepMs(100);
	CHECK(t.h->behind == 0);
	// The third time within seconds, the host is told who it is
	falls_behind_and_recovers();
	CHECK(WaitFor([&] { return t.h->behind == 1; }, 2000));
	{
		std::lock_guard<std::mutex> lock(t.h->mutex);
		CHECK(t.h->behind_name == "Slow");
	}
	// And not again, however often it goes on
	falls_behind_and_recovers();
	falls_behind_and_recovers();
	SleepMs(100);
	CHECK(t.h->behind == 1);
}


// ------------------------------------------------------------------ friends: the cryptography (docs/friends-protocol.md)

namespace fc = coplay::friends;

// ------------------------------------------------------------------ the relay

TEST(relay_link_round_trip)
{
	RelayLink k;
	k.host = "203.0.113.7";
	k.port = 9410;
	Key identity_private{};
	CHECK(MakeRelayKeyPair(identity_private, k.identity));
	const std::string text = EncodeRelayLink(k);
	CHECK(text.compare(0, 14, "psrpt-relay://") == 0);
	CHECK(text.find("203.0.113.7:9410/") != std::string::npos && text.find("?key=") == std::string::npos);
	RelayLink back;
	std::string error;
	// pasted with the spaces and line breaks that come along
	CHECK(DecodeRelayLink("  " + text + "\n", back, &error));
	CHECK(back.host == k.host && back.port == 9410 && back.identity == k.identity && back.access.empty() && back.Valid());

	// with an access key
	k.access = MakeRelayAccessKey();
	CHECK(ValidRelayAccessKey(k.access) && k.access.size() == 22);
	CHECK(EncodeRelayLink(k).find("?key=" + k.access) != std::string::npos);
	CHECK(DecodeRelayLink(EncodeRelayLink(k), back, &error) && back.access == k.access && back.identity == k.identity);
	CHECK(MakeRelayAccessKey() != k.access);

	k.host = "2001:db8::1";
	k.port = 443;
	CHECK(EncodeRelayLink(k).find("[2001:db8::1]:443/") != std::string::npos);
	CHECK(DecodeRelayLink(EncodeRelayLink(k), back, &error) && back.host == "2001:db8::1" && back.port == 443);
	k.host = "relay.example.org";
	CHECK(DecodeRelayLink(EncodeRelayLink(k), back, &error) && back.host == "relay.example.org");
	// without a port it is the usual one; parts after "?" that this version does not know are skipped
	const std::string id = RelayKeyToString(k.identity);
	CHECK(DecodeRelayLink("psrpt-relay://relay.example.org/" + id + "?later=1", back, &error) && back.port == kDefaultPort && back.access.empty());
	// "controltogether-relay://" since 0.9.0
	CHECK(DecodeRelayLink("controltogether-relay://relay.example.org:9410/" + id, back, &error) && back.host == "relay.example.org" && back.port == 9410);

	// what is no relay link is told apart
	CHECK(!DecodeRelayLink("psrpt://203.0.113.7:9410/" + id, back, &error) && !error.empty());
	CHECK(!DecodeRelayLink("psrpt-relay://203.0.113.7:9410/" + id.substr(0, 20), back, &error));
	CHECK(!DecodeRelayLink("psrpt-relay://:9410/" + id, back, &error));
	CHECK(!DecodeRelayLink("psrpt-relay://-/" + id, back, &error));
	CHECK(!DecodeRelayLink("psrpt-relay://203.0.113.7:70000/" + id, back, &error));
	CHECK(!DecodeRelayLink("psrpt-relay://203.0.113.7:94x0/" + id, back, &error));
	CHECK(!DecodeRelayLink("psrpt-relay://203.0.113.7:9410/" + id + "?key=short", back, &error));
	CHECK(!DecodeRelayLink("psrpt-relay://203.0.113.7:9410/" + id + "?key=has spaces in it!!", back, &error));
	CHECK(!DecodeRelayLink("", back, &error));
	CHECK(!ValidRelayAccessKey("") && !ValidRelayAccessKey(std::string(65, 'a')) && ValidRelayAccessKey(std::string(64, 'a')));

	// Both sides of a key agreement come to the same secret; another key pair does not
	Key a_private{}, a_public{}, b_private{}, b_public{}, check{};
	CHECK(MakeRelayKeyPair(a_private, a_public) && MakeRelayKeyPair(b_private, b_public));
	CHECK(RelayPublicKey(a_private, check) && check == a_public);
	Key ab{}, ba{}, ai{};
	CHECK(RelayAgree(a_private, b_public, ab) && RelayAgree(b_private, a_public, ba) && ab == ba);
	CHECK(RelayAgree(a_private, k.identity, ai) && ai != ab);
	// a public key of small order gives nothing secret
	Key zero{};
	Key nothing{};
	CHECK(!RelayAgree(a_private, zero, nothing));

	// the trunk's keys depend on both nonces and differ per direction
	HandshakeNonce a{}, b{};
	a[0] = 1;
	b[0] = 2;
	RelaySessionKeys k1 = DeriveRelaySessionKeys(ab, a, b);
	RelaySessionKeys k2 = DeriveRelaySessionKeys(ab, b, a);
	CHECK(k1.host_to_relay != k1.relay_to_host);
	CHECK(k1.host_to_relay != k2.host_to_relay);
	CHECK(DeriveRelayHelloKey(ab, a_public, b_public) != DeriveRelayWelcomeKey(ab, a_public, b_public));

	// A hello carries the public key in the clear, and only the right key opens the rest
	std::vector<uint8_t> payload = { 1, 2, 3, 4 };
	std::vector<uint8_t> hello;
	const Key hello_key = DeriveRelayHelloKey(ab, a_public, b_public);
	CHECK(SealRelayHello(hello_key, a_public, payload, hello));
	Key seen{};
	std::vector<uint8_t> opened;
	CHECK(RelayHelloEphemeral(hello.data(), hello.size(), seen) && seen == a_public);
	CHECK(OpenRelayHello(hello_key, hello.data(), hello.size(), opened) && opened == payload);
	// another public key put in: the relay comes to another key, and nothing opens
	hello[kHeaderSize + 3] ^= 1;
	Key tampered{}, shared_tampered{};
	CHECK(RelayHelloEphemeral(hello.data(), hello.size(), tampered) && tampered != a_public);
	if(RelayAgree(b_private, tampered, shared_tampered))
		CHECK(!OpenRelayHello(DeriveRelayHelloKey(shared_tampered, tampered, b_public), hello.data(), hello.size(), opened));
}

/** A relay on the loopback interface, with a stand-in for the WebRTC side if browsers are to come. */
struct TestRelay
{
	RelayConfig config;
	std::unique_ptr<Relay> relay;
	std::shared_ptr<FakeGateway::Shared> web;
	std::mutex mutex;
	std::vector<std::string> logs;

	explicit TestRelay(bool browsers = false, const std::function<void(RelayConfig &)> &tweak = nullptr)
	{
		config.port = 0;
		Key identity_public{};
		CHECK(MakeRelayKeyPair(config.identity, identity_public));
		config.open = true; // the tests of access keys say otherwise
		config.version = "test";
		if(browsers)
		{
			web = std::make_shared<FakeGateway::Shared>();
			config.web.enabled = true;
			config.web_factory = [this](const WebConfig &, const WebGateway::Callbacks &cb) {
				{
					std::lock_guard<std::mutex> lock(web->mutex);
					web->callbacks = cb;
				}
				return std::unique_ptr<WebGateway>(new FakeGateway(web));
			};
		}
		if(tweak)
			tweak(config);
		RelayCallbacks cb;
		cb.on_log = [this](const std::string &line) {
			std::lock_guard<std::mutex> lock(mutex);
			logs.push_back(line);
		};
		relay = std::make_unique<Relay>(config, cb);
		std::string error;
		bool ok = relay->Start(&error);
		CHECK(ok);
		if(!ok)
			std::printf("    %s\n", error.c_str());
	}
	~TestRelay() { relay->Stop(); }

	/** The relay's link, as it prints it, with an access key or without. */
	RelayLink Link(const std::string &access = std::string()) const
	{
		RelayLink k;
		k.host = "127.0.0.1";
		k.port = relay->Port();
		k.identity = relay->Identity();
		k.access = access;
		return k;
	}

	/** An invite as the app writes it with a relay: the relay's address, the session's key. */
	Invite InviteFor(const TestHost &h) const
	{
		Invite invite;
		invite.host = "127.0.0.1";
		invite.port = relay->Port();
		invite.secret = h.config.secret;
		return invite;
	}

	bool Logged(const std::string &part)
	{
		std::lock_guard<std::mutex> lock(mutex);
		for(const std::string &line : logs)
		{
			if(line.find(part) != std::string::npos)
				return true;
		}
		return false;
	}

	/** As if a browser's data channel to the relay delivered this message. */
	void FromBrowser(uint64_t peer, const std::vector<uint8_t> &frame)
	{
		WebGateway::Callbacks cb;
		{
			std::lock_guard<std::mutex> lock(web->mutex);
			if(!web->alive)
				return;
			cb = web->callbacks;
		}
		cb.on_message(peer, frame.data(), frame.size());
	}

	std::vector<std::vector<uint8_t>> Sent(uint64_t peer, PacketType type)
	{
		std::vector<std::vector<uint8_t>> out;
		std::lock_guard<std::mutex> lock(web->mutex);
		for(const auto &frame : web->sent[peer])
		{
			if(!frame.empty() && frame[0] == static_cast<uint8_t>(type))
				out.push_back(frame);
		}
		return out;
	}
};

/** A host whose guests all come through the relay, connected to it. */
static std::unique_ptr<TestHost> HostWithRelay(TestRelay &r, size_t max_guests = 4,
	const std::function<void(HostConfig &)> &tweak = nullptr)
{
	auto h = std::make_unique<TestHost>(max_guests, std::vector<uint8_t>(), [&](HostConfig &c) {
		c.relay = r.Link();
		if(tweak)
			tweak(c);
	});
	CHECK(WaitFor([&] { return h->host->Reach().relay == RelayState::Ok; }, 3000));
	return h;
}

TEST(net_relay_serves_every_guest_from_one_stream)
{
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	// What the app shows as this session's address is the relay's
	CHECK(h.host->Reach().public_address == "127.0.0.1:" + std::to_string(r.relay->Port()));
	CHECK(r.Logged("A host connected"));
	FakeConsole console(h);
	console.PushConfig();

	TestGuest a(r.InviteFor(h), "Ann");
	TestGuest b(r.InviteFor(h), "Ben");
	TestGuest c(r.InviteFor(h), "Cleo");
	std::string error;
	CHECK(a.Connect(&error));
	if(!error.empty())
		std::printf("    %s\n", error.c_str());
	CHECK(b.Connect());
	CHECK(c.Connect());
	CHECK(a.client->Welcome().slot == 1 && b.client->Welcome().slot == 2 && c.client->Welcome().slot == 3);
	CHECK(a.client->Welcome().host_name == "Host" && a.client->Welcome().stream.width == 1280);

	// The host sees each of them as it would without a relay
	CHECK(WaitFor([&] { return h.host->Guests().size() == 3; }, 3000));
	std::vector<GuestInfo> guests = h.host->Guests();
	CHECK(guests.size() == 3);
	if(guests.size() == 3)
	{
		CHECK(guests[0].name == "Ann" && guests[1].name == "Ben" && guests[2].name == "Cleo");
		CHECK(!guests[0].web && guests[0].controller == ControllerKind::Xbox);
		CHECK(guests[0].address.compare(0, 10, "127.0.0.1:") == 0);
	}
	CHECK(WaitFor([&] {
		return a.LastState().participants.size() == 4 && b.LastState().participants.size() == 4
			&& c.LastState().participants.size() == 4;
	}, 3000));
	CHECK(a.LastState().your_slot == 1 && c.LastState().your_slot == 3);
	CHECK(WaitFor([&] { return r.relay->Status().guests == 3; }, 2000));

	// The host's own port lets nobody in while a relay is used
	{
		TestGuest direct(h.MakeInvite(), "Direct", kWantAll, 700);
		CHECK(!direct.Connect());
		CHECK(h.host->Guests().size() == 3);
	}

	// Everybody gets the whole picture, and the host sends it once
	CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));
	const RelayStatus before = r.relay->Status();
	const int total = 150;
	for(int i = 0; i < total; i++)
	{
		console.PushFrame();
		SleepMs(2);
	}
	const bool all_have = KeepStreamingUntil({ &console }, [&] {
		return a.FrameCount() >= static_cast<size_t>(total) && b.FrameCount() >= static_cast<size_t>(total)
			&& c.FrameCount() >= static_cast<size_t>(total);
	}, 6000);
	if(!all_have)
		std::printf("    frames: Ann %zu, Ben %zu, Cleo %zu of %d\n", a.FrameCount(), b.FrameCount(), c.FrameCount(), total);
	CHECK(all_have);
	CheckDecodable(a, console);
	CheckDecodable(b, console);
	CheckDecodable(c, console);
	const RelayStatus after = r.relay->Status();
	const uint64_t up = after.bytes_from_host - before.bytes_from_host;
	const uint64_t down = after.bytes_to_guests - before.bytes_to_guests;
	std::printf("    3 guests: %llu bytes up the trunk, %llu bytes to the guests\n",
		static_cast<unsigned long long>(up), static_cast<unsigned long long>(down));
	CHECK(down > up * 5 / 2);
	CHECK(down < up * 4);

	// What they press comes back to the host, each under its own place
	a.client->SetInput(Pad(kButtonCross));
	b.client->SetInput(Pad(kButtonCircle, 0, 0, 0, 200));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == (kButtonCross | kButtonCircle); }, 2000));
	CHECK(h.host->MixedInput().r2 == 200);
	InputsSnapshot inputs = h.host->Inputs();
	CHECK(inputs.players.size() == 4);
	if(inputs.players.size() == 4)
		CHECK(inputs.players[1].slot == 1 && inputs.players[1].buttons == kButtonCross && inputs.players[2].buttons == kButtonCircle);

	// Sound and controller feedback reach everybody
	h.host->SetAudioHeader({ true, 2, 16, 48000, 480, 0 });
	uint8_t opus[60] = { 7, 7, 7 };
	for(int i = 0; i < 5; i++)
		h.host->PushAudio(opus, sizeof(opus));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> la(a.mutex), lc(c.mutex);
		return a.audio.size() == 5 && c.audio.size() == 5;
	}, 2000));
	h.host->SetRumble(10, 200);
	CHECK(WaitFor([&] {
		const Feedback f = b.LastState().feedback;
		return f.rumble_left == 10 && f.rumble_right == 200;
	}, 2000));
}

TEST(net_relay_a_new_invite_reaches_who_is_in_so_that_they_come_back)
{
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	const Invite old_invite = r.InviteFor(h);
	auto g = std::make_unique<TestGuest>(old_invite, "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
	CHECK(g->Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 3000));
	h.host->SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return g->NewInvites().size() == 1; }, 3000));
	const Invite handed = g->NewInvite();
	CHECK(handed.port == r.relay->Port());
	g.reset();
	TestGuest late(old_invite, "Late", 0, 1000);
	CHECK(!late.Connect());
	g = std::make_unique<TestGuest>(handed, "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
	CHECK(g->Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 3000));
}

TEST(net_relay_passes_on_chat_voice_and_webcams)
{
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	const uint8_t want = kWantAll | kWantVoice | kWantCams;
	TestGuest a(r.InviteFor(h), "Ann", want);
	TestGuest b(r.InviteFor(h), "Ben", want);
	CHECK(a.Connect() && b.Connect());
	CHECK(WaitFor([&] { return a.LastState().participants.size() == 3 && b.LastState().participants.size() == 3; }, 3000));

	// Chat: from a guest to the host and the other guest, and from the host to both
	a.client->SendChat("hello through the relay", ChatEmbed(), {});
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.chats.size() == 1;
	}, 2000));
	CHECK(WaitFor([&] {
		auto chats = b.Chats();
		return chats.size() == 1 && chats[0].text == "hello through the relay" && chats[0].name == "Ann";
	}, 2000));
	h.host->SendChat("welcome", ChatEmbed(), {});
	CHECK(WaitFor([&] { return a.Chats().size() == 2 && b.Chats().size() == 2; }, 2000));

	// A voice goes to everybody but the speaker
	a.client->SetMedia(kMediaVoice);
	uint8_t frame[80] = { 1, 2, 3 };
	for(int i = 0; i < 10; i++)
	{
		a.client->SendVoice(frame, sizeof(frame));
		SleepMs(2);
	}
	CHECK(WaitFor([&] { return b.VoiceCount(1) == 10; }, 2000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(h.mutex);
		return h.voice.size() == 10;
	}, 2000));
	CHECK(a.VoiceCount() == 0);
	// and the host's own voice to both
	for(int i = 0; i < 4; i++)
		h.host->PushVoice(frame, sizeof(frame));
	CHECK(WaitFor([&] { return a.VoiceCount(0) == 4 && b.VoiceCount(0) == 4; }, 2000));

	// A webcam picture arrives whole
	std::vector<uint8_t> picture(5000);
	for(size_t i = 0; i < picture.size(); i++)
		picture[i] = static_cast<uint8_t>(i * 7);
	picture = AsJpeg(picture);
	b.client->SetMedia(kMediaCamera);
	h.host->SetLocalMedia(kMediaCamera);
	CHECK(WaitFor([&] { return (MediaOf(a, 2) & kMediaCamera) && (MediaOf(a, 0) & kMediaCamera) && (MediaOf(b, 0) & kMediaCamera); }, 2000));
	b.client->SendCamFrame(picture.data(), picture.size());
	CHECK(WaitFor([&] { return a.CamCount(2) == 1; }, 2000));
	{
		std::lock_guard<std::mutex> lock(a.mutex);
		CHECK(!a.cams.empty() && a.cams[0].second == picture);
	}
	h.host->PushCamFrame(picture.data(), picture.size());
	CHECK(WaitFor([&] { return a.CamCount(0) == 1 && b.CamCount(0) == 1; }, 2000));
}

TEST(net_relay_guests_leave_are_removed_and_hear_the_end)
{
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	TestGuest a(r.InviteFor(h), "Ann");
	TestGuest b(r.InviteFor(h), "Ben");
	TestGuest c(r.InviteFor(h), "Cleo");
	CHECK(a.Connect() && b.Connect() && c.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 3; }, 3000));

	// One leaves on purpose: gone at once, for the host and for the others
	a.client->Stop();
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	CHECK(WaitFor([&] { return b.LastState().participants.size() == 3; }, 2000));
	CHECK(WaitFor([&] { return r.relay->Status().guests == 2; }, 2000));

	// The host removes one: it is told why
	h.host->KickGuest(2);
	CHECK(WaitFor([&] { return b.disconnects > 0; }, 2000));
	CHECK(b.reason == DisconnectReason::Kicked);
	CHECK(WaitFor([&] { return r.relay->Status().guests == 1; }, 2000));

	// The same player coming back gets its place again
	TestGuest again(r.InviteFor(h), "Ann again", kWantAll, 3000, {}, 77);
	CHECK(again.Connect());
	CHECK(again.client->Welcome().slot == 1);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));

	// The host stops sharing: everybody hears it, and the relay lets go of them
	h.host->Stop();
	CHECK(WaitFor([&] { return c.disconnects > 0 && again.disconnects > 0; }, 2000));
	CHECK(c.reason == DisconnectReason::HostEnded);
	CHECK(WaitFor([&] { return r.relay->Status().guests == 0 && !r.relay->Status().host; }, 2000));
	CHECK(r.Logged("A host stopped sharing"));
}

TEST(net_relay_lets_in_only_whom_the_host_lets_in)
{
	TestRelay r;
	auto hp = HostWithRelay(r, 4, [](HostConfig &c) {
		c.join_policy = JoinPolicy::Ask;
		c.pending_timeout_ms = 1500;
	});
	TestHost &h = *hp;

	// Knocks at the relay, the host is asked, and lets it in
	{
		Knocker k(r.InviteFor(h), "Kim", 501);
		CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 3000));
		CHECK(WaitFor([&] { return k.waiting.load(); }, 3000));
		std::vector<PendingGuest> pending = h.host->Pending();
		CHECK(pending.size() == 1 && pending[0].name == "Kim" && !pending[0].web);
		h.host->Admit(pending[0].id, true);
		CHECK(WaitFor([&] { return k.done == 1; }, 4000));
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 3000));

	// One that is refused hears it
	{
		Knocker no(r.InviteFor(h), "Nope", 503);
		CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 3000));
		h.host->Admit(h.host->Pending()[0].id, false);
		CHECK(WaitFor([&] { return no.done == 2; }, 4000));
		CHECK(no.error.find("did not let you in") != std::string::npos);
	}

	// Closed to newcomers: told so
	h.host->SetLocked(true);
	{
		TestGuest late(r.InviteFor(h), "Late", kWantAll, 2000, {}, 504);
		std::string error;
		CHECK(!late.Connect(&error));
		CHECK(error.find("closed") != std::string::npos);
	}
	h.host->SetLocked(false);

	// Somebody with another session's invite gets no answer from the relay at all
	Invite wrong = r.InviteFor(h);
	wrong.secret = GenerateSecret();
	TestGuest stranger(wrong, "Stranger", kWantAll, 700);
	CHECK(!stranger.Connect());
	CHECK(h.host->Pending().empty());

	// A full room says so
	TestRelay plain;
	auto open_host = HostWithRelay(plain, 1);
	TestGuest first(plain.InviteFor(*open_host), "First");
	CHECK(first.Connect());
	TestGuest full(plain.InviteFor(*open_host), "Full", kWantAll, 2000);
	std::string error;
	CHECK(!full.Connect(&error));
	CHECK(error.find("full") != std::string::npos);
}

TEST(net_relay_video_survives_a_lossy_link)
{
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	FakeConsole console(h);
	console.PushConfig();
	TestGuest a(r.InviteFor(h), "Ann");
	TestGuest b(r.InviteFor(h), "Ben");
	TestGuest c(r.InviteFor(h), "Cleo");
	CHECK(a.Connect() && b.Connect() && c.Connect());
	CHECK(WaitFor([&] { return h.keyframe_requests > 0 && h.host->Guests().size() == 3; }, 3000));

	// 5% lost on the way up to the relay, and 5% of what the relay sends
	h.host->SetSimulatedLoss(0.05, 7);
	r.relay->SetSimulatedLoss(0.05, 11);
	const int total = 300;
	for(int i = 0; i < total; i++)
	{
		console.PushFrame();
		SleepMs(5);
	}
	h.host->SetSimulatedLoss(0.0);
	r.relay->SetSimulatedLoss(0.0);
	SleepMs(400);
	console.PushFrame(true);
	uint64_t asked_by_guests = 0;
	for(TestGuest *g : { &a, &b, &c })
	{
		CHECK(WaitFor([&] {
			std::lock_guard<std::mutex> lock(g->mutex);
			return !g->frames.empty() && g->frames.back().data == console.sent[console.count];
		}, 4000));
		size_t delivered = 0;
		CheckDecodable(*g, console, &delivered);
		ClientStats stats = g->client->Stats();
		asked_by_guests += stats.video.nack_fragments;
		std::printf("    5%% loss both ways: %zu of %d frames delivered, %llu fragments re-requested\n", delivered, total + 1,
			static_cast<unsigned long long>(stats.video.nack_fragments));
		CHECK(delivered >= static_cast<size_t>(total) * 95 / 100);
	}
	// What a guest lost after the relay comes from the relay's own copy; what was lost on the
	// way up is missing for all three at once, and the host is asked for it once
	const RelayStatus s = r.relay->Status();
	std::printf("    the relay sent %llu fragments again itself and asked the host for %llu\n",
		static_cast<unsigned long long>(s.fragments_from_cache), static_cast<unsigned long long>(s.fragments_asked));
	CHECK(s.fragments_from_cache > 0);
	CHECK(s.fragments_asked > 0 && s.fragments_asked < asked_by_guests / 2);
	// Everybody stays in, and their controllers still reach the console
	CHECK(h.host->Guests().size() == 3);
	a.client->SetInput(Pad(kButtonSquare));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonSquare; }, 2000));
}

TEST(net_relay_serves_several_sessions_each_with_its_own_guests)
{
	TestRelay r;
	auto first = HostWithRelay(r);
	auto second = HostWithRelay(r);
	CHECK(first->host->Reach().relay == RelayState::Ok && second->host->Reach().relay == RelayState::Ok);
	CHECK(WaitFor([&] { return r.relay->Status().sessions == 2; }, 2000));
	first->host->SetLocalMedia(0);
	FakeConsole console_a(*first);
	FakeConsole console_b(*second);
	console_a.PushConfig();
	console_b.PushConfig();

	// Each invite leads into its own session, at the same relay
	TestGuest ann(r.InviteFor(*first), "Ann");
	TestGuest ben(r.InviteFor(*second), "Ben");
	TestGuest cleo(r.InviteFor(*second), "Cleo");
	CHECK(ann.Connect() && ben.Connect() && cleo.Connect());
	CHECK(WaitFor([&] { return first->host->Guests().size() == 1 && second->host->Guests().size() == 2; }, 3000));
	CHECK(ann.client->Welcome().slot == 1 && ben.client->Welcome().slot == 1 && cleo.client->Welcome().slot == 2);
	CHECK(WaitFor([&] { return ann.LastState().participants.size() == 2 && ben.LastState().participants.size() == 3; }, 3000));

	// What each host sends reaches its own guests only, though both have a guest at place 1
	for(int i = 0; i < 60; i++)
	{
		console_a.PushFrame();
		console_b.PushFrame();
		SleepMs(2);
	}
	const bool all_have = KeepStreamingUntil({ &console_a, &console_b },
		[&] { return ann.FrameCount() >= 60 && ben.FrameCount() >= 60 && cleo.FrameCount() >= 60; }, 6000);
	if(!all_have)
		std::printf("    frames: Ann %zu, Ben %zu, Cleo %zu of 60\n", ann.FrameCount(), ben.FrameCount(), cleo.FrameCount());
	CHECK(all_have);
	CheckDecodable(ann, console_a);
	CheckDecodable(ben, console_b);
	CheckDecodable(cleo, console_b);
	first->host->SendChat("for Ann only", ChatEmbed(), {});
	CHECK(WaitFor([&] { return !ann.Chats().empty(); }, 2000));
	SleepMs(200);
	CHECK(ben.Chats().empty() && cleo.Chats().empty());

	// And what each guest presses reaches its own host
	ann.client->SetInput(Pad(kButtonCross));
	ben.client->SetInput(Pad(kButtonCircle));
	CHECK(WaitFor([&] { return first->host->MixedInput().buttons == kButtonCross; }, 2000));
	CHECK(WaitFor([&] { return second->host->MixedInput().buttons == kButtonCircle; }, 2000));

	// One stops: the other goes on
	first->host->Stop();
	CHECK(WaitFor([&] { return ann.disconnects > 0 && r.relay->Status().sessions == 1; }, 2000));
	SleepMs(300);
	CHECK(ben.disconnects == 0 && second->host->Guests().size() == 2);
	CHECK(r.Logged("A host stopped sharing"));

	// A host with the link of another relay gets no answer at all
	RelayLink wrong = r.Link();
	wrong.identity[0] ^= 1;
	TestHost stranger(4, {}, [&](HostConfig &c) { c.relay = wrong; });
	SleepMs(800);
	CHECK(stranger.host->Reach().relay == RelayState::Connecting);
}

TEST(net_relay_one_session_per_key_and_as_many_as_it_takes)
{
	const std::string ann = MakeRelayAccessKey();
	const std::string ben = MakeRelayAccessKey();
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		c.max_sessions = 2;
		c.access_keys = { { RelayAccessKeyHash(ann), "Ko-fi: Ann" }, { RelayAccessKeyHash(ben), "Ko-fi: Ben" } };
	});
	auto first = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ann); });
	// The same key for a second session while the first one runs: busy
	{
		TestHost again(4, {}, [&](HostConfig &c) { c.relay = r.Link(ann); });
		CHECK(WaitFor([&] { return again.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(again.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::Busy));
	}
	// Another key: in
	auto second = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ben); });
	CHECK(second->host->Reach().relay == RelayState::Ok);
	// A third session where it takes two: full
	r.relay->SetAccess(true, {});
	TestHost third(4, {}, [&](HostConfig &c) { c.relay = r.Link(); });
	CHECK(WaitFor([&] { return third.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(third.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::Full));

	// Each key's use is counted for whoever runs the relay
	SleepMs(1200);
	std::vector<RelayKeyUsage> usage = r.relay->Usage();
	bool counted = false;
	for(const RelayKeyUsage &u : usage)
	{
		if(u.account == RelayAccessKeyHash(ann))
			counted = u.sessions == 1 && u.seconds >= 1 && u.bytes_from_host > 0 && u.last_used > 0;
	}
	CHECK(counted);
}

TEST(net_relay_key_that_ran_out_lets_no_new_session_in)
{
	const std::string ann = MakeRelayAccessKey();
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		RelayAccessKey k;
		k.hash = RelayAccessKeyHash(ann);
		k.name = "Ko-fi: Ann";
		k.expires = 1; // long ago
		c.access_keys = { k };
	});
	TestHost h(4, {}, [&](HostConfig &c) { c.relay = r.Link(ann); });
	CHECK(WaitFor([&] { return h.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(h.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyExpired));
	CHECK(h.host->Reach().relay_error.find("run out") != std::string::npos);
	CHECK(!h.host->Reach().relay_fallback);
}

TEST(net_relay_tells_the_host_the_most_to_send_for_each_guest)
{
	// Since 0.9.5 (--max-kbps): at the end of the welcome, which apps before read only up to
	// the version; the app keeps all it sends within it
	TestRelay limited(false, [](RelayConfig &c) { c.max_kbps = 10000; });
	auto h = HostWithRelay(limited);
	CHECK(h->host->Reach().relay_max_kbps == 10000);
	// Without the option: no limit
	TestRelay open;
	auto other = HostWithRelay(open);
	CHECK(other->host->Reach().relay_max_kbps == 0);
}

TEST(net_project_relay_that_refuses_the_key_and_the_session_goes_on)
{
	// The project's relay: a key it does not take, and the session goes on without it
	TestRelay r(false, [](RelayConfig &c) { c.open = false; });
	FakeMeetingPoint point;
	auto h = std::make_unique<TestHost>(4, std::vector<uint8_t>(), [&](HostConfig &c) {
		c.relay = r.Link(MakeRelayAccessKey());
		c.relay_fallback = true;
		c.meet = TestMeet(point, {});
	});
	CHECK(WaitFor([&] { return h->host->Reach().relay_fallback; }, 3000));
	HostReach reach = h->host->Reach();
	CHECK(reach.relay == RelayState::Failed && reach.relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	// Guests join this computer directly now, by its own address and through the meeting point
	TestGuest direct(h->MakeInvite(), "Ann");
	CHECK(direct.Connect());
	CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
	// Its note at the meeting point names this computer now, not the relay (the test's meeting
	// point asks no STUN server and names no own addresses, so the note lists none)
	CHECK(WaitFor([&] { return h->host->Reach().meet == MeetState::Ok; }, 4000));
	SleepMs(300);
	{
		std::lock_guard<std::mutex> lock(point.mutex);
		int host_notes = 0;
		for(const auto &room : point.rooms)
		{
			for(const auto &e : room.second)
			{
				MeetNote note;
				if(e.role != "h" || !OpenMeetNote(h->config.secret, e.note, note))
					continue;
				host_notes++;
				for(const MeetCandidate &c : note.candidates)
					CHECK(c.address.Port() != r.relay->Port());
			}
		}
		CHECK(host_notes == 1);
	}
	h.reset();

	// A relay that does not answer at all: after a while, the same
	UdpSocket nobody;
	CHECK(nobody.Bind(0, nullptr));
	RelayLink dead = r.Link();
	dead.port = nobody.LocalPort();
	TestHost alone(4, {}, [&](HostConfig &c) {
		c.relay = dead;
		c.relay_fallback = true;
		c.relay_fallback_ms = 500;
	});
	CHECK(WaitFor([&] { return alone.host->Reach().relay_fallback; }, 3000));
	TestGuest g(alone.MakeInvite(), "Ben");
	CHECK(g.Connect());
}

/** Every note of a host at the meeting point that opens with `secret`, in any room. */
static std::vector<MeetNote> HostNotesFor(FakeMeetingPoint &point, const Secret &secret)
{
	std::vector<MeetNote> out;
	std::lock_guard<std::mutex> lock(point.mutex);
	for(const auto &room : point.rooms)
	{
		for(const auto &e : room.second)
		{
			MeetNote note;
			if(e.role == "h" && OpenMeetNote(secret, e.note, note))
				out.push_back(note);
		}
	}
	return out;
}

/** Whether a note names this port on any address: where the test's host itself is. */
static bool NamesPort(const std::vector<MeetNote> &notes, uint16_t port)
{
	for(const MeetNote &note : notes)
	{
		for(const MeetCandidate &c : note.candidates)
		{
			if(c.address.Port() == port)
				return true;
		}
	}
	return false;
}

TEST(relay_gone_is_told_in_a_few_sentences_that_name_the_address)
{
	RelayGone gone;
	gone.refusal = static_cast<uint8_t>(TrunkRefusal::KeyOverShare);
	CHECK(RelayGoneText(gone) == "Your key used its share of the project's relay for this month. Friends join this computer directly until "
		"the 1st and so learn its internet address; your invites and room work as before.");
	gone.link_off = true;
	CHECK(RelayGoneText(gone).find("; your invites and room work as before, only your room link is off.") != std::string::npos);
	gone.refusal = static_cast<uint8_t>(TrunkRefusal::KeyRefused);
	gone.device = true;
	gone.new_invite = gone.queue_ended = gone.made_private = gone.link_off = true;
	CHECK(RelayGoneText(gone) == "The project's relay did not take your key (it is not valid or has run out), so the viewer queue has ended, "
		"your room is private now, your room link is off and there is a new invite. Everybody who was in is out, and the old invites no "
		"longer work: send your friends the new one. Whoever joins with it connects to this device and learns its internet address.");
	gone.refusal = 0;
	gone.error = "it does not answer";
	gone.queue_ended = gone.made_private = gone.link_off = false;
	CHECK(RelayGoneText(gone) == "The project's relay cannot be used right now (it does not answer), so there is a new invite. "
		"Everybody who was in is out, and the old invites no longer work: send your friends the new one. "
		"Whoever joins with it connects to this device and learns its internet address.");
}

TEST(net_project_relay_gone_and_strangers_with_the_invite_do_not_learn_the_address)
{
	// A viewer queue or a public room behind the project's relay: when the relay turns the key away, who
	// holds the invite must not be told where this computer is. The room waits for a new key.
	struct Way
	{
		const char *name;
		std::function<void(Host &)> before;
		std::function<void(Host &)> close;
	};
	const Way ways[] = {
		{ "queue on", [](Host &h) { h.SetQueueDoor(true); }, [](Host &h) { h.SetQueueDoor(false); } },
		{ "queue was on", [](Host &h) { h.SetQueueDoor(true); h.SetQueueDoor(false); }, [](Host &) {} },
		{ "public", nullptr, [](Host &) {} },
		// The queue's end comes after the new key (the phones' queue has a thread of its own)
		{ "queue still on", [](Host &h) { h.SetQueueDoor(true); }, nullptr },
	};
	for(const Way &way : ways)
	{
		std::printf("  %s\n", way.name);
		const std::string ann = MakeRelayAccessKey();
		TestRelay r(false, [&](RelayConfig &c) {
			c.open = false;
			RelayAccessKey k;
			k.hash = RelayAccessKeyHash(ann);
			k.name = "Ann";
			c.access_keys = { k };
		});
		FakeMeetingPoint point;
		auto hp = HostWithRelay(r, 4, [&](HostConfig &c) {
			c.relay = r.Link(ann);
			c.relay_fallback = true;
			c.meet = TestMeet(point, {});
			c.meet.own_addresses = true;
		});
		TestHost &h = *hp;
		if(way.before)
			way.before(*h.host);
		else
			h.host->KeyWentToStrangers(h.config.secret);
		h.host->AddTicket("ticket-1", TicketRights(), 60000);
		CHECK(WaitFor([&] { return HostNotesFor(point, h.config.secret).size() == 1; }, 3000));
		CHECK(NamesPort(HostNotesFor(point, h.config.secret), r.relay->Port()));

		// The key is taken away
		r.relay->SetAccess(false, {});
		CHECK(WaitFor([&] { return h.host->Reach().relay_fallback; }, 4000));
		CHECK(h.host->Reach().needs_new_key);
		const Invite old_invite = h.MakeInvite();
		h.host->KeyWentToStrangers(h.config.secret); // somebody hands it out still: that is the old one's business
		// Longer than the first note without a relay would take
		SleepMs(700);
		CHECK(!NamesPort(HostNotesFor(point, h.config.secret), h.host->Port()));
		CHECK(h.host->Reach().public_address.empty());
		CHECK(!h.host->WebGuestsOn());
		CHECK(h.host->OpenTickets().empty());
		h.host->AddTicket("ticket-2", TicketRights(), 60000);
		CHECK(h.host->OpenTickets().empty());
		{
			// Not even who knows where it is gets an answer
			TestGuest late(old_invite, "Late", kWantAll, 700);
			std::string why;
			CHECK(!late.Connect(&why));
			CHECK(why.find("No answer") != std::string::npos);
		}

		// The new key is not handed to anybody, and friends who get it join this computer
		if(way.close)
			way.close(*h.host);
		const Secret old_secret = h.config.secret;
		h.config.secret = GenerateSecret();
		h.host->SetSecret(h.config.secret);
		CHECK(!h.host->Reach().needs_new_key);
		CHECK(h.host->Reach().relay_fallback);
		CHECK(WaitFor([&] { return NamesPort(HostNotesFor(point, h.config.secret), h.host->Port()); }, 5000));
		CHECK(!NamesPort(HostNotesFor(point, old_secret), h.host->Port()));
		TestGuest friend_guest(h.MakeInvite(), "Friend");
		h.host->SetQueueDoor(false);
		CHECK(friend_guest.Connect());
		TestGuest again(old_invite, "Again", kWantAll, 700);
		CHECK(!again.Connect());
	}
}

TEST(net_project_relay_gone_and_an_answer_from_the_old_room_still_on_its_way)
{
	// The app gives the new key while the meeting point's answer for the old invite's room is under way: the
	// strangers whose notes are in it still get nothing from this computer
	const std::string ann = MakeRelayAccessKey();
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		RelayAccessKey k;
		k.hash = RelayAccessKeyHash(ann);
		k.name = "Ann";
		c.access_keys = { k };
	});
	FakeMeetingPoint point;
	SlowAnswers slow;
	auto hp = HostWithRelay(r, 4, [&](HostConfig &c) {
		c.relay = r.Link(ann);
		c.relay_fallback = true;
		c.meet = TestMeet(point, {});
		c.meet.post = slow.Post(point);
	});
	TestHost &h = *hp;
	const Secret old_secret = h.config.secret;
	h.host->KeyWentToStrangers(old_secret);
	auto leave_note = [&](const Secret &secret, const UdpSocket &socket, uint64_t id) {
		MeetNote note;
		note.role = MeetRole::Guest;
		note.peer_id = id;
		note.seq = 1;
		MeetCandidate c;
		CHECK(ParseAddress("127.0.0.1", socket.LocalPort(), c.address));
		note.candidates.push_back(c);
		std::string text;
		CHECK(SealMeetNote(secret, note, text));
		HttpRequest request;
		request.body = MeetRequestBody(MeetRoomId(secret), id, MeetRole::Guest, text);
		HttpResponse response;
		CHECK(point.Post()(request, response, nullptr) && response.status == 200);
	};
	auto heard = [&](UdpSocket &socket, uint32_t ms) {
		int packets = 0;
		for(const uint64_t end = NowMs() + ms; NowMs() < end;)
		{
			uint8_t buf[2048];
			Address from;
			packets += socket.RecvFrom(buf, sizeof(buf), from, 20) > 0 && from.Port() == h.host->Port();
		}
		return packets;
	};
	UdpSocket stranger, invited;
	CHECK(stranger.Bind(0, nullptr) && invited.Bind(0, nullptr));
	leave_note(old_secret, stranger, 0x777);
	r.relay->SetAccess(false, {});
	CHECK(WaitFor([&] { return h.host->Reach().needs_new_key; }, 4000));
	slow.hold = true;
	CHECK(WaitFor([&] { return slow.held > 0; }, 3000));
	h.config.secret = GenerateSecret();
	h.host->SetSecret(h.config.secret);
	slow.hold = false;
	CHECK(heard(stranger, 700) == 0);
	// Who has the new invite is met as always
	leave_note(h.config.secret, invited, 0x778);
	CHECK(heard(invited, 700) > 0);
}

TEST(net_project_relay_gone_after_a_new_invite_was_handed_to_who_came_in_with_a_strangers_key)
{
	// The queue is over, and the host makes a new invite: who is in is handed it. If they came in with a key that
	// strangers have, so may these be; with nobody in, the new key is nobody's but the host's
	for(const bool somebody_in : { true, false })
	{
		const std::string ann = MakeRelayAccessKey();
		TestRelay r(false, [&](RelayConfig &c) {
			c.open = false;
			RelayAccessKey k;
			k.hash = RelayAccessKeyHash(ann);
			k.name = "Ann";
			c.access_keys = { k };
		});
		FakeMeetingPoint point;
		auto hp = HostWithRelay(r, 4, [&](HostConfig &c) {
			c.relay = r.Link(ann);
			c.relay_fallback = true;
			c.meet = TestMeet(point, {});
			c.meet.own_addresses = true;
		});
		TestHost &h = *hp;
		h.host->SetQueueDoor(true);
		h.host->SetQueueDoor(false);
		// (who comes with the key the viewers had knocks)
		std::unique_ptr<Knocker> guest;
		if(somebody_in)
		{
			guest = std::make_unique<Knocker>(r.InviteFor(h), "Guest", 0x8181);
			CHECK(WaitFor([&] { return h.host->Pending().size() == 1; }, 2000));
			for(const PendingGuest &p : h.host->Pending())
				h.host->Admit(p.id, true);
			CHECK(WaitFor([&] { return h.host->Guests().size() == 1 && guest->done == 1; }, 3000));
		}
		h.config.secret = GenerateSecret();
		h.host->SetSecret(h.config.secret, NewKeyFor::GuestsInside);
		if(somebody_in)
			CHECK(WaitFor([&] { return guest->guest.NewInvite().secret == h.config.secret; }, 2000));
		CHECK(h.host->Memory().stranger_keys.count(h.config.secret) == (somebody_in ? 1u : 0u));
		r.relay->SetAccess(false, {});
		CHECK(WaitFor([&] { return h.host->Reach().relay_fallback; }, 4000));
		CHECK(h.host->Reach().needs_new_key == somebody_in);
		if(somebody_in)
			SleepMs(700); // longer than the first note without a relay would take
		CHECK(WaitFor([&] { return NamesPort(HostNotesFor(point, h.config.secret), h.host->Port()); }, somebody_in ? 0 : 5000) == !somebody_in);
	}
}

TEST(net_project_relay_gone_is_known_to_the_room_that_follows)
{
	// Another source, the console back after a loss: a new Host with the same key and the room's memory
	const std::string ann = MakeRelayAccessKey();
	TestRelay r(false, [&](RelayConfig &c) { c.open = false; });
	FakeMeetingPoint point;
	HostMemory memory;
	Secret secret;
	{
		TestHost before(4);
		before.host->SetQueueDoor(true);
		before.host->SetQueueDoor(false);
		secret = before.config.secret;
		memory = before.host->Memory();
	}
	CHECK(memory.stranger_keys.count(secret) == 1);
	HostConfig config;
	config.port = 0;
	config.secret = secret;
	config.relay = r.Link(ann);
	config.relay_fallback = true;
	config.meet = TestMeet(point, {});
	config.meet.own_addresses = true;
	Host next(config, HostCallbacks());
	next.Remember(memory);
	std::string error;
	CHECK(next.Start(&error));
	CHECK(WaitFor([&] { return next.Reach().relay_fallback; }, 3000));
	CHECK(next.Reach().needs_new_key);
	SleepMs(300);
	CHECK(!NamesPort(HostNotesFor(point, secret), next.Port()));
	next.Stop();
	// With another key than the one the strangers have, it goes on at once
	config.secret = GenerateSecret();
	Host other(config, HostCallbacks());
	other.Remember(memory);
	CHECK(other.Start(&error));
	CHECK(WaitFor([&] { return other.Reach().relay_fallback; }, 3000));
	CHECK(!other.Reach().needs_new_key);
	other.Stop();
}

TEST(net_relay_keeps_the_guests_when_the_host_comes_back)
{
	TestRelay r(false, [](RelayConfig &c) { c.trunk_timeout_ms = 600; });
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	TestGuest a(r.InviteFor(h), "Ann", kWantAll, 3000, {}, 0, 4000);
	CHECK(a.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));

	// Everything the host sends is lost for a second: the relay thinks it has gone
	h.host->SetSimulatedLoss(1.0);
	CHECK(WaitFor([&] { return r.Logged("A host has gone quiet"); }, 3000));
	h.host->SetSimulatedLoss(0.0);
	// It comes back over a new connection of the same session, and nobody had to leave
	CHECK(WaitFor([&] { return r.relay->Status().host; }, 7000));
	CHECK(WaitFor([&] { return r.Logged("A host is back"); }, 2000));
	a.client->SetInput(Pad(kButtonTriangle));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonTriangle; }, 3000));
	CHECK(a.disconnects == 0);
	CHECK(h.host->Guests().size() == 1);
}

TEST(net_relay_meeting_point_names_the_relay_and_browsers_join_there)
{
	TestRelay r(true);
	FakeMeetingPoint point;
	auto hp = HostWithRelay(r, 4, [&](HostConfig &c) {
		c.meet = TestMeet(point, {});
		c.web.enabled = true;
	});
	TestHost &h = *hp;
	const Secret secret = h.config.secret;
	const std::string room = MeetRoomId(secret);
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok; }, 4000));
	CHECK(WaitFor([&] { return h.host->WebGuestsOn(); }, 2000));

	// The note at the meeting point names the relay, and nothing of the host
	HttpPost post = point.Post();
	auto visit = [&](uint64_t id, const std::string &text) {
		HttpRequest request;
		request.url = "https://meet.test/psrpt_meet.php";
		request.body = MeetRequestBody(room, id, MeetRole::Guest, text);
		HttpResponse response;
		MeetReply reply;
		if(post(request, response, nullptr) && response.status == 200)
			ParseMeetReply(response.body, reply, nullptr);
		return reply.notes;
	};
	bool found = false;
	for(const std::string &text : visit(1, std::string()))
	{
		MeetNote note;
		if(!OpenMeetNote(secret, text, note))
			continue;
		found = true;
		CHECK(note.role == MeetRole::Host && note.candidates.size() == 1);
		if(note.candidates.size() == 1)
			CHECK(note.candidates[0].address.Port() == r.relay->Port() && note.candidates[0].address.Port() != h.host->Port());
	}
	CHECK(found);

	// A guest whose invite names no address finds the relay there
	{
		Invite nameless = r.InviteFor(h);
		nameless.host.clear();
		TestGuest g(nameless, "Ann", kWantAll, 3000, {}, 0, 1500, [&](ClientConfig &c) { c.meet = TestMeet(point, {}); });
		std::string error;
		bool ok = g.Connect(&error);
		CHECK(ok);
		if(!ok)
			std::printf("    %s\n", error.c_str());
		CHECK(g.client->ViaMeetingPoint());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	}
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 3000));

	// A browser leaves its note; the host hands it to the relay, whose WebRTC side answers
	WebOffer offer = SampleOffer();
	std::string note;
	CHECK(SealWebOffer(secret, offer, note));
	visit(offer.peer_id, note);
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(r.web->mutex);
		return r.web->offers.size() == 1;
	}, 4000));
	WebAnswers answers;
	CHECK(WaitFor([&] {
		for(const std::string &text : visit(offer.peer_id, note))
		{
			if(OpenWebAnswers(secret, text, answers))
				return true;
		}
		return false;
	}, 4000));
	CHECK(answers.answers.size() == 1 && answers.answers[0].peer_id == offer.peer_id);
	SleepMs(300);
	{
		// seen again and again at the meeting point, handed to the WebRTC side once
		std::lock_guard<std::mutex> lock(r.web->mutex);
		CHECK(r.web->offers.size() == 1);
	}

	// The browser connects to the relay and is a guest of the host like any other
	const uint64_t peer = offer.peer_id;
	{
		std::lock_guard<std::mutex> lock(r.web->mutex);
		r.web->connected.push_back(peer);
	}
	HelloPayload hello;
	hello.name = "Pixel";
	hello.want = kWantVideo | kWantAudio;
	hello.controller = ControllerKind::DualSense;
	std::vector<uint8_t> frame{ static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
	ByteWriter hw(frame);
	WriteHello(hw, hello);
	r.FromBrowser(peer, frame);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	std::vector<GuestInfo> guests = h.host->Guests();
	if(guests.size() == 1)
		CHECK(guests[0].name == "Pixel" && guests[0].web && guests[0].address == "203.0.113.7:54321");
	CHECK(WaitFor([&] { return r.Sent(peer, PacketType::Welcome).size() == 1; }, 2000));
	CHECK(WaitFor([&] { return !r.Sent(peer, PacketType::State).empty(); }, 2000));
	{
		auto states = r.Sent(peer, PacketType::State);
		SessionState s;
		ByteReader sr(states.back().data() + 1, states.back().size() - 1);
		CHECK(ReadSessionState(sr, s) && s.your_slot == 1 && s.participants.size() == 2);
		if(s.participants.size() == 2)
			CHECK(s.participants[1].flags & kParticipantWeb);
	}
	// its controller reaches the console, the picture reaches it
	std::vector<uint8_t> input{ static_cast<uint8_t>(PacketType::Input) };
	ByteWriter iw(input);
	iw.U32(1);
	WritePadState(iw, Pad(kButtonOptions));
	r.FromBrowser(peer, input);
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonOptions; }, 2000));
	FakeConsole console(h);
	console.PushConfig();
	console.PushFrame(true);
	CHECK(WaitFor([&] { return r.Sent(peer, PacketType::Video).size() >= 1; }, 2000));
	CHECK(!r.Sent(peer, PacketType::VideoConfig).empty());

	// Its connection ends: it is gone for the host at once
	WebGateway::Callbacks cb;
	{
		std::lock_guard<std::mutex> lock(r.web->mutex);
		cb = r.web->callbacks;
	}
	cb.on_closed(peer);
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
}

TEST(net_relay_gives_more_browsers_at_once_than_can_be_on_their_way_in_their_turn)
{
	TestRelay r(true);
	{
		std::lock_guard<std::mutex> lock(r.web->mutex);
		r.web->room = kWebMaxPending;
	}
	FakeMeetingPoint point;
	auto hp = HostWithRelay(r, 15, [&](HostConfig &c) {
		c.meet = TestMeet(point, {});
		c.web.enabled = true;
	});
	TestHost &h = *hp;
	CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Ok && h.host->WebGuestsOn(); }, 4000));
	const size_t count = 14;
	for(uint64_t i = 0; i < count; i++)
		BrowserNote(point, h.config.secret, 1000 + i, true);
	std::vector<uint64_t> in;
	for(size_t round = 0; in.size() < count && round < 2 * count; round++)
	{
		const size_t want = std::min(count, in.size() + kWebMaxPending);
		CHECK(WaitFor([&] { return Taken(*r.web).size() == want; }, 4000));
		SleepMs(120); // its host hands the notes on again and again, and there is no room
		CHECK(Taken(*r.web).size() == want);
		for(const uint64_t peer : Taken(*r.web))
		{
			if(std::find(in.begin(), in.end(), peer) != in.end())
				continue;
			{
				std::lock_guard<std::mutex> lock(r.web->mutex);
				r.web->connected.push_back(peer);
			}
			r.FromBrowser(peer, BrowserHello(peer));
			BrowserNote(point, h.config.secret, peer, false);
			in.push_back(peer);
		}
		CHECK(WaitFor([&] { return h.host->Guests().size() == in.size(); }, 3000));
	}
	CHECK(in.size() == count && h.host->Guests().size() == count);
	std::lock_guard<std::mutex> lock(r.web->mutex);
	CHECK(r.web->offers.size() == count && r.web->turned_away > 0);
}

TEST(net_relay_browser_that_cannot_keep_up_waits_for_a_key_frame)
{
	TestRelay r(true);
	FakeMeetingPoint point;
	auto hp = HostWithRelay(r, 4, [&](HostConfig &c) {
		c.web.enabled = true;
		c.meet = TestMeet(point, {});
	});
	TestHost &h = *hp;
	// The browser's note comes through the host, as always: it joins that host's session
	WebOffer offer = SampleOffer();
	std::string note;
	CHECK(SealWebOffer(h.config.secret, offer, note));
	{
		HttpRequest request;
		request.url = "https://meet.test/psrpt_meet.php";
		request.body = MeetRequestBody(MeetRoomId(h.config.secret), offer.peer_id, MeetRole::Guest, note);
		HttpResponse response;
		point.Post()(request, response, nullptr);
	}
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(r.web->mutex);
		return r.web->offers.size() == 1;
	}, 4000));
	const uint64_t peer = offer.peer_id;
	{
		std::lock_guard<std::mutex> lock(r.web->mutex);
		r.web->connected.push_back(peer);
	}
	HelloPayload hello;
	hello.name = "Slow";
	hello.want = kWantVideo;
	std::vector<uint8_t> frame{ static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
	ByteWriter hw(frame);
	WriteHello(hw, hello);
	r.FromBrowser(peer, frame);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	FakeConsole console(h);
	console.PushConfig();
	console.PushFrame(true);
	CHECK(WaitFor([&] { return !r.Sent(peer, PacketType::Video).empty(); }, 2000));

	// Its connection backs up: after a moment it gets no more picture
	{
		std::lock_guard<std::mutex> lock(r.web->mutex);
		r.web->buffered[peer] = 500000;
	}
	console.PushFrame();
	SleepMs(350);
	const int requests = h.keyframe_requests;
	const size_t held = r.Sent(peer, PacketType::Video).size();
	for(int i = 0; i < 3; i++)
		console.PushFrame();
	SleepMs(50);
	CHECK(r.Sent(peer, PacketType::Video).size() == held);

	// It catches up: the relay asks the host for a key frame on its behalf, and sends nothing
	// that cannot be decoded before it
	{
		std::lock_guard<std::mutex> lock(r.web->mutex);
		r.web->buffered[peer] = 0;
	}
	CHECK(WaitFor([&] { return h.keyframe_requests > requests; }, 2000));
	console.handled_keyframe_requests = h.keyframe_requests;
	console.PushFrame(false); // a frame that needs the ones held back: not for it
	SleepMs(50);
	CHECK(r.Sent(peer, PacketType::Video).size() == held);
	console.PushFrame(true);
	CHECK(WaitFor([&] { return r.Sent(peer, PacketType::Video).size() > held; }, 2000));
	auto video = r.Sent(peer, PacketType::Video);
	if(video.size() > held)
	{
		VideoFragmentHeader vh;
		ByteReader vr(video[held].data() + 1, video[held].size() - 1);
		CHECK(ReadVideoFragmentHeader(vr, vh) && (vh.flags & kVideoKey));
	}
}

/** A host's hello to a relay as it goes over the network, for sending it again as somebody else would. */
static std::vector<uint8_t> RelayHelloPacket(const Key &identity, uint64_t session)
{
	std::vector<uint8_t> body;
	ByteWriter w(body);
	HandshakeNonce nonce{};
	RandomBytes(nonce.data(), nonce.size());
	w.Bytes(nonce.data(), nonce.size());
	w.U8(kRelayVersion);
	w.U8(kProtocolVersion);
	w.U64(session);
	w.Str8(std::string());
	Key ephemeral_private{}, ephemeral_public{}, shared{};
	MakeRelayKeyPair(ephemeral_private, ephemeral_public);
	RelayAgree(ephemeral_private, identity, shared);
	std::vector<uint8_t> packet;
	SealRelayHello(DeriveRelayHelloKey(shared, ephemeral_public, identity), ephemeral_public, body, packet);
	return packet;
}

TEST(net_relay_hellos_sent_again_change_nothing)
{
	TestRelay r;
	Address relay_address;
	CHECK(ParseAddress("127.0.0.1", r.relay->Port(), relay_address));
	UdpSocket attacker;
	CHECK(attacker.Bind(0, nullptr));

	// While the relay is idle, an old hello sent again over and over does not keep a host out
	const std::vector<uint8_t> old_hello = RelayHelloPacket(r.relay->Identity(), 4242);
	std::atomic<bool> replaying{true};
	std::thread replay([&] {
		while(replaying)
		{
			attacker.SendTo(old_hello.data(), old_hello.size(), relay_address);
			SleepMs(20);
		}
	});
	SleepMs(100);
	CHECK(!r.relay->Status().host);
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	CHECK(h.host->Reach().relay == RelayState::Ok);

	// Nor does it take over the trunk of the running session, nor does one of its own session
	TestGuest g(r.InviteFor(h), "Ann");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	const std::vector<uint8_t> same_session = RelayHelloPacket(r.relay->Identity(), 0); // a session id the attacker guessed
	for(int i = 0; i < 20; i++)
	{
		attacker.SendTo(same_session.data(), same_session.size(), relay_address);
		SleepMs(10);
	}
	SleepMs(300);
	g.client->SetInput(Pad(kButtonCross));
	CHECK(WaitFor([&] { return h.host->MixedInput().buttons == kButtonCross; }, 2000));
	SleepMs(1500);
	CHECK(h.host->Reach().relay == RelayState::Ok && h.host->Guests().size() == 1 && g.disconnects == 0);
	CHECK(r.relay->Status().sessions == 1);
	replaying = false;
	replay.join();
}

TEST(net_relay_takes_only_hosts_with_its_access_keys)
{
	const std::string alex = MakeRelayAccessKey();
	const std::string sam = MakeRelayAccessKey();
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		c.access_keys = { { RelayAccessKeyHash(alex), "alex" }, { RelayAccessKeyHash(sam), "sam" } };
	});

	// Without a key, and with one the relay does not have: turned away, and told why
	{
		TestHost none(4, {}, [&](HostConfig &c) { c.relay = r.Link(); });
		CHECK(WaitFor([&] { return none.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(none.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyNeeded));
	}
	{
		TestHost stranger(4, {}, [&](HostConfig &c) { c.relay = r.Link(MakeRelayAccessKey()); });
		CHECK(WaitFor([&] { return stranger.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(stranger.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
		CHECK(!stranger.host->Reach().relay_error.empty());
	}

	// With one of its keys: in
	auto hp = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(alex); });
	TestHost &h = *hp;
	CHECK(h.host->Reach().relay == RelayState::Ok && h.host->Reach().relay_refusal == 0);
	TestGuest g(r.InviteFor(h), "Ann");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	CHECK(WaitFor([&] {
		for(const RelayKeyUsage &u : r.relay->Usage())
		{
			if(u.account == RelayAccessKeyHash(alex) && u.sessions == 1)
				return true;
		}
		return false;
	}, 2000));

	// Another key taken back changes nothing for this session
	r.relay->SetAccess(false, { { RelayAccessKeyHash(alex), "alex" } });
	SleepMs(300);
	CHECK(h.host->Reach().relay == RelayState::Ok && h.host->Guests().size() == 1);

	// Its own key taken back: the session ends at the relay, the host is told and its guest goes
	r.relay->SetAccess(false, {});
	CHECK(WaitFor([&] { return h.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(h.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 2000));
	CHECK(WaitFor([&] { return r.relay->Status().guests == 0 && !r.relay->Status().host; }, 2000));

	// An open relay takes a host without a key
	r.relay->SetAccess(true, {});
	TestHost later(4, {}, [&](HostConfig &c) { c.relay = r.Link(); });
	CHECK(WaitFor([&] { return later.host->Reach().relay == RelayState::Ok; }, 4000));

	// The keys themselves never go into the relay's log
	std::lock_guard<std::mutex> lock(r.mutex);
	for(const std::string &line : r.logs)
		CHECK(line.find(alex) == std::string::npos && line.find(sam) == std::string::npos);
}

/**
 * A signed supporter key as the tests make it: what the payload says stands for what the
 * project's verifier would find ("ok:<id>", "old:<id>" for one that ran out), and the signature
 * is not looked at. The relay sees only what the check says.
 */
static std::string FakeSupporterKey(const std::string &payload)
{
	const std::string sig(64, 's');
	return "psrpt-s1." + Base64UrlEncode(reinterpret_cast<const uint8_t *>(payload.data()), payload.size()) + "."
		+ Base64UrlEncode(reinterpret_cast<const uint8_t *>(sig.data()), sig.size());
}

static RelayKeyCheck FakeSupporterCheck(const std::string &key)
{
	RelayKeyCheck check;
	const size_t prefix = std::strlen("psrpt-s1.");
	const size_t dot = key.find('.', prefix);
	std::vector<uint8_t> raw;
	if(key.compare(0, prefix, "psrpt-s1.") != 0 || dot == std::string::npos || !Base64UrlDecode(key.substr(prefix, dot - prefix), raw))
		return check;
	const std::string payload(raw.begin(), raw.end());
	if(payload.compare(0, 3, "ok:") == 0)
	{
		check.valid = true;
		check.id = payload.substr(3);
	}
	else if(payload.compare(0, 4, "old:") == 0)
	{
		check.refusal = TrunkRefusal::KeyExpired;
		check.id = payload.substr(4);
	}
	return check;
}

TEST(relay_key_forms)
{
	// Plain keys of a relay's own list, as before
	const std::string plain = MakeRelayAccessKey();
	CHECK(ValidRelayAccessKey(plain) && !IsSupporterKey(plain));
	CHECK(!ValidRelayAccessKey("short") && !ValidRelayAccessKey(std::string(65, 'a')));
	// Signed supporter keys: "psrpt-s1." payload "." signature, base64url
	const std::string signed_key = FakeSupporterKey("{\"v\":1,\"id\":\"0123456789abcdef\",\"exp\":1798761600}");
	CHECK(IsSupporterKey(signed_key) && ValidRelayAccessKey(signed_key));
	CHECK(signed_key.size() < 200);
	CHECK(!IsSupporterKey("psrpt-s1."));
	CHECK(!IsSupporterKey("psrpt-s1.abc"));
	CHECK(!IsSupporterKey("psrpt-s1.abc."));
	CHECK(!IsSupporterKey("psrpt-s1..abc"));
	CHECK(!IsSupporterKey("psrpt-s1.a+c.abc"));
	CHECK(!IsSupporterKey("psrpt-s2.abc.abc"));
	CHECK(!IsSupporterKey("psrpt-s1." + std::string(200, 'a') + "." + std::string(60, 'b')));
	CHECK(!ValidRelayAccessKey("psrpt-s1.abc.ab=c"));
	// It travels in a relay's link like a plain key
	RelayLink link;
	link.host = "relay.example.net";
	link.port = 9410;
	Key pub{};
	CHECK(MakeRelayKeyPair(link.identity, pub));
	link.identity = pub;
	link.access = signed_key;
	RelayLink back;
	CHECK(DecodeRelayLink(EncodeRelayLink(link), back, nullptr));
	CHECK(back.access == signed_key);
	// Until coplay's verifier comes in, the check with the project's key lets nothing in
	Key project{};
	CHECK(!CheckSupporterKey(signed_key, project, 1).valid);
	CHECK(!CheckSupporterKey(plain, project, 1).valid);
}

TEST(relay_checks_supporter_keys_with_coplays_verifier)
{
	SupporterPrivateKey priv;
	SupporterPublicKey pub;
	CHECK(GenerateSupporterKeyPair(priv, pub));
	Key relay_pub;
	std::memcpy(relay_pub.data(), pub.data(), relay_pub.size());
	const uint64_t now = 1800000000;
	const std::string id = "00000000000000a1";
	RelayKeyCheck c = CheckSupporterKey(IssueSupporterKey(priv, id, static_cast<int64_t>(now) + 3600), relay_pub, now);
	CHECK(c.valid && c.id == id);
	c = CheckSupporterKey(IssueSupporterKey(priv, id, static_cast<int64_t>(now) - 1), relay_pub, now);
	CHECK(!c.valid && c.refusal == TrunkRefusal::KeyExpired && c.id == id);
	SupporterPrivateKey other;
	SupporterPublicKey other_pub;
	CHECK(GenerateSupporterKeyPair(other, other_pub));
	c = CheckSupporterKey(IssueSupporterKey(other, id, static_cast<int64_t>(now) + 3600), relay_pub, now);
	CHECK(!c.valid && c.refusal == TrunkRefusal::KeyRefused);
	c = CheckSupporterKey(MakeRelayAccessKey(), relay_pub, now);
	CHECK(!c.valid && c.refusal == TrunkRefusal::KeyRefused);
}

TEST(net_relay_takes_signed_supporter_keys)
{
	const std::string plain = MakeRelayAccessKey();
	const std::string ann = FakeSupporterKey("ok:00000000000000a1");
	const std::string ben = FakeSupporterKey("ok:00000000000000b2");
	const std::string gone = FakeSupporterKey("ok:00000000000000c3");
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		c.access_keys = { { RelayAccessKeyHash(plain), "friend" } };
		c.check_supporter_key = FakeSupporterCheck;
		c.revoked_supporter_ids = { "00000000000000c3" };
	});

	// Turned away, and told why: one that ran out, one whose signature does not hold, one revoked
	{
		TestHost old(4, {}, [&](HostConfig &c) { c.relay = r.Link(FakeSupporterKey("old:00000000000000d4")); });
		CHECK(WaitFor([&] { return old.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(old.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyExpired));
	}
	{
		TestHost forged(4, {}, [&](HostConfig &c) { c.relay = r.Link(FakeSupporterKey("forged")); });
		CHECK(WaitFor([&] { return forged.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(forged.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	}
	{
		TestHost revoked(4, {}, [&](HostConfig &c) { c.relay = r.Link(gone); });
		CHECK(WaitFor([&] { return revoked.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(revoked.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	}

	// A valid one: in, next to a host with a plain key of the relay's list
	auto ap = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ann); });
	TestHost &a = *ap;
	auto pp = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(plain); });
	CHECK(r.relay->Status().sessions == 2);
	TestGuest g(r.InviteFor(a), "Ann's friend");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return a.host->Guests().size() == 1; }, 2000));

	// One session per supporter key at a time, as with plain keys
	{
		TestHost again(4, {}, [&](HostConfig &c) { c.relay = r.Link(ann); });
		CHECK(WaitFor([&] { return again.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(again.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::Busy));
	}

	// Its use is counted under its id, never under the key
	SleepMs(1200);
	bool counted = false;
	for(const RelayKeyUsage &u : r.relay->Usage())
	{
		CHECK(u.account.find(ann) == std::string::npos);
		if(u.account == "id:00000000000000a1")
			counted = u.sessions == 1 && u.seconds >= 1 && u.bytes_from_host > 0 && u.bytes_to_guests > 0;
	}
	CHECK(counted);

	// Another id revoked changes nothing for it; its own ends the session at once
	r.relay->SetRevokedSupporterIds({ "00000000000000c3", "00000000000000b2" });
	SleepMs(300);
	CHECK(a.host->Reach().relay == RelayState::Ok && a.host->Guests().size() == 1);
	r.relay->SetRevokedSupporterIds({ "00000000000000c3", "00000000000000a1" });
	CHECK(WaitFor([&] { return a.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(a.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	CHECK(WaitFor([&] { return a.host->Guests().empty(); }, 2000));
	// The host with the plain key goes on; the plain keys read again leave the revocations as they are
	CHECK(pp->host->Reach().relay == RelayState::Ok);
	r.relay->SetAccess(false, { { RelayAccessKeyHash(plain), "friend" } });
	SleepMs(300);
	CHECK(pp->host->Reach().relay == RelayState::Ok);
	{
		TestHost still(4, {}, [&](HostConfig &c) { c.relay = r.Link(ann); });
		CHECK(WaitFor([&] { return still.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(still.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	}
	// Revoked no longer (b2 was taken back a moment ago, and is not now): in
	auto bp = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ben); });
	CHECK(bp->host->Reach().relay == RelayState::Ok);

	// The keys themselves never go into the relay's log
	std::lock_guard<std::mutex> lock(r.mutex);
	for(const std::string &line : r.logs)
		CHECK(line.find(ann) == std::string::npos && line.find(plain) == std::string::npos);
}

TEST(net_relay_without_the_project_key_takes_no_signed_keys)
{
	// A relay of one's own, started without the project's public key: a signed key is just unknown
	TestRelay r(false, [](RelayConfig &c) { c.open = false; });
	TestHost h(4, {}, [&](HostConfig &c) { c.relay = r.Link(FakeSupporterKey("ok:00000000000000a1")); });
	CHECK(WaitFor([&] { return h.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(h.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
	// A check that says valid but names no id lets nobody in either: there is nothing to count it under
	TestRelay odd(false, [](RelayConfig &c) {
		c.open = false;
		c.check_supporter_key = [](const std::string &) { RelayKeyCheck k; k.valid = true; return k; };
	});
	TestHost o(4, {}, [&](HostConfig &c) { c.relay = odd.Link(FakeSupporterKey("ok:")); });
	CHECK(WaitFor([&] { return o.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(o.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyRefused));
}

TEST(relay_month_of_a_time)
{
	CHECK(RelayMonthOf(0) == 197001);
	CHECK(RelayMonthOf(946684799) == 199912);  // 1999-12-31 23:59:59
	CHECK(RelayMonthOf(951868800) == 200003);  // 2000-03-01, after a leap day
	CHECK(RelayMonthOf(1709208000) == 202402); // 2024-02-29
	CHECK(RelayMonthOf(1796083199) == 202611); // the last second of November 2026
	CHECK(RelayMonthOf(1796083200) == 202612); // December 1st, 00:00 UTC
	CHECK(RelayMonthOf(1800000000) == 202701);
}

/** What a key's sessions used, as the relay counts it; an empty one if nothing yet. */
static RelayKeyUsage UsageOf(TestRelay &r, const std::string &account)
{
	for(const RelayKeyUsage &u : r.relay->Usage())
	{
		if(u.account == account)
			return u;
	}
	return RelayKeyUsage();
}

TEST(net_relay_share_per_key_and_month)
{
	// The last minute of November (UTC), and a small share: a few frames' worth
	std::atomic<uint64_t> clock{ 1796083140 };
	const uint64_t share = 300000;
	const std::string ann = MakeRelayAccessKey();
	const std::string ben = MakeRelayAccessKey();
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		c.access_keys = { { RelayAccessKeyHash(ann), "Ann" }, { RelayAccessKeyHash(ben), "Ben" } };
		c.key_month_bytes = share;
		c.clock = [&clock] { return clock.load(); };
	});

	// Under the share it works as without one
	auto ap = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ann); });
	TestHost &a = *ap;
	auto bp = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ben); });
	TestGuest ga(r.InviteFor(a), "Ann's friend");
	TestGuest gb(r.InviteFor(*bp), "Ben's friend");
	CHECK(ga.Connect());
	CHECK(gb.Connect());
	CHECK(WaitFor([&] { return a.host->Guests().size() == 1 && bp->host->Guests().size() == 1; }, 3000));
	FakeConsole console(a);
	console.PushConfig();
	CHECK(WaitFor([&] { return a.keyframe_requests > 0; }, 2000));
	for(int i = 0; i < 4; i++)
	{
		console.PushFrame();
		SleepMs(5);
	}
	CHECK(WaitFor([&] { return ga.FrameCount() >= 4; }, 3000));
	RelayKeyUsage u = UsageOf(r, RelayAccessKeyHash(ann));
	CHECK(u.month == 202611 && u.month_bytes_to_guests > 0 && u.month_bytes_to_guests < share);
	CHECK(u.month_bytes_to_guests == u.bytes_to_guests);
	CHECK(a.host->Reach().relay == RelayState::Ok && a.host->Guests().size() == 1);

	// A running session that crosses its share ends there: its host is told why, and its guest goes
	for(int i = 0; i < 300 && a.host->Reach().relay == RelayState::Ok; i++)
	{
		console.PushFrame();
		SleepMs(5);
	}
	CHECK(WaitFor([&] { return a.host->Reach().relay == RelayState::Failed; }, 3000));
	CHECK(a.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyOverShare));
	CHECK(a.host->Reach().relay_error.find("share for this month") != std::string::npos);
	CHECK(WaitFor([&] { return a.host->Guests().empty(); }, 2000));
	CHECK(r.Logged("its share for this month"));
	CHECK(UsageOf(r, RelayAccessKeyHash(ann)).month_bytes_to_guests >= share);
	// Another key's session goes on
	CHECK(bp->host->Reach().relay == RelayState::Ok && bp->host->Guests().size() == 1);

	// Over its share, a new session with the key is turned away and told why
	{
		TestHost again(4, {}, [&](HostConfig &c) { c.relay = r.Link(ann); });
		CHECK(WaitFor([&] { return again.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(again.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyOverShare));
		CHECK(again.host->Reach().relay_error.find("share for this month") != std::string::npos);
		CHECK(!again.host->Reach().relay_fallback);
	}
	// With the project's relay, the session goes on without it: friends join this computer
	{
		TestHost project(4, {}, [&](HostConfig &c) {
			c.relay = r.Link(ann);
			c.relay_fallback = true;
		});
		CHECK(WaitFor([&] { return project.host->Reach().relay_fallback; }, 3000));
		CHECK(project.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyOverShare));
		TestGuest direct(project.MakeInvite(), "Cleo");
		CHECK(direct.Connect());
	}

	// The 1st of the next month: the key has its share again
	clock = 1796083200 + 5;
	auto next = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ann); });
	CHECK(next->host->Reach().relay == RelayState::Ok);
	u = UsageOf(r, RelayAccessKeyHash(ann));
	CHECK(u.month == 202612 && u.month_bytes_to_guests < share);
	CHECK(u.bytes_to_guests >= share); // what it used in all stays
}

TEST(net_relay_share_counts_across_restarts_and_is_off_without_the_option)
{
	const uint64_t now = 1800000000; // January 2027
	const std::string ann = MakeRelayAccessKey();
	RelayKeyUsage before;
	before.account = RelayAccessKeyHash(ann);
	before.month = 202701;
	before.month_bytes_to_guests = 500000;
	auto setup = [&](RelayConfig &c, uint64_t share, const RelayKeyUsage &kept) {
		c.open = false;
		c.access_keys = { { RelayAccessKeyHash(ann), "Ann" } };
		c.key_month_bytes = share;
		c.month_before = { kept };
		c.clock = [now] { return now; };
	};

	// What the key sent this month before the relay started counts: over the share, turned away
	{
		TestRelay r(false, [&](RelayConfig &c) { setup(c, 400000, before); });
		TestHost h(4, {}, [&](HostConfig &c) { c.relay = r.Link(ann); });
		CHECK(WaitFor([&] { return h.host->Reach().relay == RelayState::Failed; }, 3000));
		CHECK(h.host->Reach().relay_refusal == static_cast<uint8_t>(TrunkRefusal::KeyOverShare));
		CHECK(UsageOf(r, RelayAccessKeyHash(ann)).month_bytes_to_guests == 500000);
	}
	// What it sent in an earlier month does not
	{
		RelayKeyUsage december = before;
		december.month = 202612;
		TestRelay r(false, [&](RelayConfig &c) { setup(c, 400000, december); });
		auto h = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ann); });
		CHECK(h->host->Reach().relay == RelayState::Ok);
	}
	// Without the option nothing changes: the month is counted on, nobody is turned away
	{
		TestRelay r(false, [&](RelayConfig &c) { setup(c, 0, before); });
		auto hp = HostWithRelay(r, 4, [&](HostConfig &c) { c.relay = r.Link(ann); });
		TestHost &h = *hp;
		TestGuest g(r.InviteFor(h), "Ben");
		CHECK(g.Connect());
		FakeConsole console(h);
		console.PushConfig();
		CHECK(WaitFor([&] { return h.keyframe_requests > 0; }, 2000));
		for(int i = 0; i < 20; i++)
		{
			console.PushFrame();
			SleepMs(5);
		}
		CHECK(WaitFor([&] { return g.FrameCount() >= 20; }, 3000));
		SleepMs(100);
		CHECK(h.host->Reach().relay == RelayState::Ok && h.host->Guests().size() == 1);
		const RelayKeyUsage u = UsageOf(r, RelayAccessKeyHash(ann));
		CHECK(u.month == 202701 && u.month_bytes_to_guests == 500000 + u.bytes_to_guests);
		CHECK(!r.Logged("share"));
	}
}

/**
 * Sends a relay a host's hello with this access key and returns what it answers, opened: as an app
 * of any version reads it.
 */
static bool RelayAnswerTo(TestRelay &r, const std::string &access, PacketType &type, std::vector<uint8_t> &payload)
{
	UdpSocket app;
	Address relay_address;
	if(!app.Bind(0, nullptr) || !ParseAddress("127.0.0.1", r.relay->Port(), relay_address))
		return false;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	HandshakeNonce nonce{};
	RandomBytes(nonce.data(), nonce.size());
	w.Bytes(nonce.data(), nonce.size());
	w.U8(kRelayVersion);
	w.U8(kProtocolVersion);
	w.U64(77);
	w.Str8(access);
	const Key identity = r.relay->Identity();
	Key ephemeral_private{}, ephemeral_public{}, shared{};
	if(!MakeRelayKeyPair(ephemeral_private, ephemeral_public) || !RelayAgree(ephemeral_private, identity, shared))
		return false;
	std::vector<uint8_t> hello;
	if(!SealRelayHello(DeriveRelayHelloKey(shared, ephemeral_public, identity), ephemeral_public, body, hello))
		return false;
	const Key welcome_key = DeriveRelayWelcomeKey(shared, ephemeral_public, identity);
	for(int i = 0; i < 20; i++)
	{
		app.SendTo(hello.data(), hello.size(), relay_address);
		uint8_t buf[2048];
		Address from;
		const int n = app.RecvFrom(buf, sizeof(buf), from, 100);
		PacketHeader header;
		if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header) && OpenPacket(welcome_key, buf, static_cast<size_t>(n), payload))
		{
			type = header.type;
			return true;
		}
	}
	return false;
}

TEST(net_relay_share_reads_as_a_key_that_ran_out_in_older_apps)
{
	const std::string ann = MakeRelayAccessKey();
	RelayKeyUsage used;
	used.account = RelayAccessKeyHash(ann);
	used.month = 202701;
	used.month_bytes_to_guests = 1000;
	TestRelay r(false, [&](RelayConfig &c) {
		c.open = false;
		c.access_keys = { { RelayAccessKeyHash(ann), "Ann" } };
		c.key_month_bytes = 1000;
		c.month_before = { used };
		c.clock = [] { return uint64_t(1800000000); };
	});
	// An app built before the share reads the first reason and stops after the relay's version: "the key has
	// run out", and the project's relay goes on without it. The full reason follows for the others.
	PacketType type = PacketType::Hello;
	std::vector<uint8_t> payload;
	CHECK(RelayAnswerTo(r, ann, type, payload) && type == kRelayRefuse);
	{
		ByteReader rd(payload.data(), payload.size());
		HandshakeNonce nonce{};
		rd.Bytes(nonce.data(), nonce.size());
		const uint8_t reason = rd.U8();
		rd.U8();
		rd.U8();
		CHECK(rd.Str8() == "test");
		CHECK(rd.ok() && reason == static_cast<uint8_t>(TrunkRefusal::KeyExpired));
		CHECK(rd.remaining() == 1 && rd.U8() == static_cast<uint8_t>(TrunkRefusal::KeyOverShare));
	}
	// Every other reason is the same in both
	CHECK(RelayAnswerTo(r, std::string(), type, payload) && type == kRelayRefuse);
	{
		ByteReader rd(payload.data(), payload.size());
		HandshakeNonce nonce{};
		rd.Bytes(nonce.data(), nonce.size());
		const uint8_t reason = rd.U8();
		rd.U8();
		rd.U8();
		rd.Str8();
		CHECK(rd.ok() && reason == static_cast<uint8_t>(TrunkRefusal::KeyNeeded));
		CHECK(rd.remaining() == 1 && rd.U8() == static_cast<uint8_t>(TrunkRefusal::KeyNeeded));
	}
}

TEST(net_relay_guest_hello_sent_again_does_not_move_its_stream)
{
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	Address relay_address;
	CHECK(ParseAddress("127.0.0.1", r.relay->Port(), relay_address));

	// A guest in the app, by hand: its Hello, the Welcome, then sealed packets
	UdpSocket guest;
	CHECK(guest.Bind(0, nullptr));
	HelloPayload hello;
	RandomBytes(hello.guest_nonce.data(), hello.guest_nonce.size());
	hello.name = "ByHand";
	hello.want = kWantAll;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteHello(w, hello);
	std::vector<uint8_t> hello_packet;
	CHECK(SealHandshakePacket(DeriveHelloKey(h.config.secret), PacketType::Hello, body.data(), body.size(), hello_packet));
	uint8_t buf[2048];
	WelcomePayload welcome;
	bool welcomed = false;
	for(int i = 0; i < 100 && !welcomed; i++)
	{
		guest.SendTo(hello_packet.data(), hello_packet.size(), relay_address);
		Address from;
		int n = guest.RecvFrom(buf, sizeof(buf), from, 20);
		PacketHeader header;
		std::vector<uint8_t> payload;
		if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header) && header.type == PacketType::Welcome
			&& OpenPacket(DeriveWelcomeKey(h.config.secret), buf, static_cast<size_t>(n), payload))
		{
			ByteReader rr(payload.data(), payload.size());
			welcomed = ReadWelcome(rr, welcome) && welcome.guest_nonce == hello.guest_nonce && welcome.conn_id != 0;
		}
	}
	CHECK(welcomed);
	if(!welcomed)
		return;
	const SessionKeys keys = DeriveSessionKeys(h.config.secret, hello.guest_nonce, welcome.host_nonce);
	uint64_t counter = 0;
	auto send_ping = [&] {
		std::vector<uint8_t> ping;
		ByteWriter pw(ping);
		pw.U32(1);
		pw.U64(0);
		pw.U8(kWantAll);
		pw.U16(0);
		pw.U8(0);
		pw.U8(0);
		pw.U8(kBatteryUnknown);
		std::vector<uint8_t> packet;
		SealPacket(keys.guest_to_host, PacketType::Ping, welcome.conn_id, ++counter, ping.data(), ping.size(), packet);
		guest.SendTo(packet.data(), packet.size(), relay_address);
	};
	send_ping();
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));

	// Somebody sends its Hello again from elsewhere: no answer there, and nothing of the session
	UdpSocket elsewhere;
	CHECK(elsewhere.Bind(0, nullptr));
	for(int i = 0; i < 5; i++)
		elsewhere.SendTo(hello_packet.data(), hello_packet.size(), relay_address);
	h.host->SetRumble(1, 2); // a state goes out at once
	int stray = 0;
	for(int i = 0; i < 30; i++)
	{
		Address from;
		if(elsewhere.RecvFrom(buf, sizeof(buf), from, 10) > 0)
			stray++;
	}
	CHECK(stray == 0);
	// The guest itself still gets the session
	int got = 0;
	for(int i = 0; i < 50 && got == 0; i++)
	{
		Address from;
		int n = guest.RecvFrom(buf, sizeof(buf), from, 20);
		PacketHeader header;
		std::vector<uint8_t> payload;
		if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header) && header.conn_id == welcome.conn_id
			&& OpenPacket(keys.host_to_guest, buf, static_cast<size_t>(n), payload))
			got++;
	}
	CHECK(got > 0);
}

// ------------------------------------------------------------------ rooms beyond 8 guests

TEST(hello_says_what_the_app_can_do)
{
	HelloPayload h;
	h.name = "New";
	h.abilities = kAbilitiesOfThisVersion;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteHello(w, h);
	HelloPayload back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadHello(r, back) && back.abilities == kAbilitiesOfThisVersion && (back.abilities & kAbilityBigRooms));
	// An older app's Hello ends after the player id: it can do none of it
	buf.pop_back();
	ByteReader old(buf.data(), buf.size());
	CHECK(ReadHello(old, back) && back.abilities == 0 && back.name == "New");
}

TEST(largest_room_fits_through_the_relay_too)
{
	// The session state of a full large room, with the longest names, in one packet for a guest
	// and with the few bytes in front that the trunk adds
	SessionState s;
	for(uint8_t i = 0; i <= kMaxGuests; i++)
		s.participants.push_back({ i, 0xff, std::string(kMaxNameLength, 'x') });
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteSessionState(w, s);
	CHECK(buf.size() + 6 <= kTrunkMaxPayload);
	SessionState back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadSessionState(r, back) && back.participants.size() == kMaxGuests + 1 && back.participants.back().slot == kMaxGuests);
	InputsSnapshot in;
	for(uint8_t i = 0; i <= kMaxGuests; i++)
		in.players.push_back(ToPlayerInput(i, Pad(kButtonCross)));
	std::vector<uint8_t> ib;
	ByteWriter iw(ib);
	WriteInputs(iw, in);
	InputsSnapshot in_back;
	ByteReader ir(ib.data(), ib.size());
	CHECK(ReadInputs(ir, in_back) && in_back.players.size() == kMaxGuests + 1);
}

/**
 * A guest as an app before larger rooms joins: its Hello ends after the player id. By hand, over
 * a socket of its own, to see what such an app would be sent.
 */
struct OlderGuest
{
	UdpSocket socket;
	Address to;
	Secret secret{};
	SessionKeys keys;
	uint32_t conn_id = 0;
	uint64_t counter = 0;
	size_t most_players = 0;
	uint8_t highest_slot_seen = 0;

	/** @return 0 if let in, else the reason of the Reject; 0xff for no answer */
	uint8_t Join(const Address &host, const Secret &s, const std::string &name)
	{
		to = host;
		secret = s;
		socket.Bind(0, nullptr);
		HelloPayload hello;
		RandomBytes(hello.guest_nonce.data(), hello.guest_nonce.size());
		hello.name = name;
		hello.want = kWantAll;
		std::vector<uint8_t> body;
		ByteWriter w(body);
		WriteHello(w, hello);
		body.pop_back(); // what an older app sends: no abilities
		std::vector<uint8_t> packet;
		SealHandshakePacket(DeriveHelloKey(secret), PacketType::Hello, body.data(), body.size(), packet);
		uint8_t buf[2048];
		for(int i = 0; i < 100; i++)
		{
			socket.SendTo(packet.data(), packet.size(), to);
			Address from;
			const int n = socket.RecvFrom(buf, sizeof(buf), from, 20);
			PacketHeader header;
			std::vector<uint8_t> payload;
			if(n <= 0 || !ParseHeader(buf, static_cast<size_t>(n), header)
				|| !OpenPacket(DeriveWelcomeKey(secret), buf, static_cast<size_t>(n), payload))
				continue;
			if(header.type == PacketType::Reject && payload.size() > kHandshakeNonceSize)
				return payload[kHandshakeNonceSize];
			WelcomePayload welcome;
			ByteReader r(payload.data(), payload.size());
			if(header.type == PacketType::Welcome && ReadWelcome(r, welcome) && welcome.guest_nonce == hello.guest_nonce)
			{
				keys = DeriveSessionKeys(secret, hello.guest_nonce, welcome.host_nonce);
				conn_id = welcome.conn_id;
				highest_slot_seen = welcome.slot;
				Ping();
				return 0;
			}
		}
		return 0xff;
	}

	void Ping()
	{
		std::vector<uint8_t> ping;
		ByteWriter pw(ping);
		pw.U32(1);
		pw.U64(0);
		pw.U8(kWantAll);
		pw.U16(0);
		pw.U8(0);
		pw.U8(0);
		pw.U8(kBatteryUnknown);
		std::vector<uint8_t> packet;
		SealPacket(keys.guest_to_host, PacketType::Ping, conn_id, ++counter, ping.data(), ping.size(), packet);
		socket.SendTo(packet.data(), packet.size(), to);
	}

	/** Reads what comes for a while, as such an app would, and stays in. */
	void Pump(int ms)
	{
		const uint64_t end = NowMs() + static_cast<uint64_t>(ms);
		uint64_t last_ping = 0;
		uint8_t buf[2048];
		while(NowMs() < end)
		{
			if(NowMs() - last_ping > 200)
			{
				last_ping = NowMs();
				Ping();
			}
			Address from;
			const int n = socket.RecvFrom(buf, sizeof(buf), from, 10);
			PacketHeader header;
			std::vector<uint8_t> payload;
			if(n <= 0 || !ParseHeader(buf, static_cast<size_t>(n), header) || header.type != PacketType::State
				|| !OpenPacket(keys.host_to_guest, buf, static_cast<size_t>(n), payload))
				continue;
			SessionState s;
			ByteReader r(payload.data(), payload.size());
			if(!ReadSessionState(r, s))
				continue;
			most_players = std::max(most_players, s.participants.size());
			for(const Participant &p : s.participants)
				highest_slot_seen = std::max(highest_slot_seen, p.slot);
		}
	}
};

TEST(net_an_app_from_before_stays_in_when_a_new_invite_comes)
{
	// It cannot read the new key: it plays on, and needs the new invite once its connection breaks
	TestHost h;
	OlderGuest older;
	Address address;
	CHECK(ParseAddress("127.0.0.1", h.host->Port(), address));
	CHECK(older.Join(address, h.config.secret, "Older") == 0);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	h.host->SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
	older.Pump(1500);
	CHECK(h.host->Guests().size() == 1);
	CHECK(older.most_players == 2);
}

TEST(net_relay_room_of_twelve)
{
	TestRelay r;
	auto hp = HostWithRelay(r, 12);
	TestHost &h = *hp;
	CHECK(h.host->MaxGuests() == 12);
	const uint8_t want = kWantAll | kWantVoice | kWantInputs;
	std::vector<std::unique_ptr<TestGuest>> gs;
	for(int i = 0; i < 12; i++)
	{
		gs.push_back(std::make_unique<TestGuest>(r.InviteFor(h), "G" + std::to_string(i + 1), want));
		std::string error;
		CHECK(gs.back()->Connect(&error));
		if(!error.empty())
			std::printf("    %s\n", error.c_str());
	}
	CHECK(WaitFor([&] { return h.host->Guests().size() == 12; }, 5000));
	for(size_t i = 0; i < gs.size(); i++)
		CHECK(gs[i]->client->Welcome().slot == i + 1);
	// Everybody sees all 13, also those at places above 8
	CHECK(WaitFor([&] {
		for(auto &g : gs)
		{
			if(g->LastState().participants.size() != 13)
				return false;
		}
		return true;
	}, 5000));
	// One room too many is full
	TestGuest late(r.InviteFor(h), "Late", kWantAll, 2000);
	std::string error;
	CHECK(!late.Connect(&error) && error.find("full") != std::string::npos);

	// What the twelfth presses and says reaches the host and the first
	gs[11]->client->SetInput(Pad(kButtonTriangle));
	CHECK(WaitFor([&] { return (h.host->MixedInput().buttons & kButtonTriangle) != 0; }, 2000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(gs[0]->mutex);
		for(const InputsSnapshot &s : gs[0]->inputs)
		{
			for(const PlayerInput &p : s.players)
			{
				if(p.slot == 12 && p.buttons == kButtonTriangle)
					return true;
			}
		}
		return false;
	}, 3000));
	gs[11]->client->SetMedia(kMediaVoice);
	uint8_t frame[40] = { 9 };
	for(int i = 0; i < 5; i++)
		gs[11]->client->SendVoice(frame, sizeof(frame));
	CHECK(WaitFor([&] { return gs[0]->VoiceCount(12) == 5; }, 2000));
	gs[10]->client->SendChat("from place eleven", ChatEmbed(), {});
	CHECK(WaitFor([&] {
		auto chats = gs[0]->Chats();
		return !chats.empty() && chats.back().slot == 11 && chats.back().text == "from place eleven";
	}, 2000));
}

TEST(net_relay_room_of_sixteen_counts_the_host)
{
	// A room's size counts the host: 16 through a relay are the host and 15 friends
	TestRelay r;
	auto hp = HostWithRelay(r, 16);
	TestHost &h = *hp;
	CHECK(h.host->MaxGuests() == kRoomGuests);
	std::vector<std::unique_ptr<TestGuest>> gs;
	for(size_t i = 0; i < kRoomGuests; i++)
	{
		gs.push_back(std::make_unique<TestGuest>(r.InviteFor(h), "G" + std::to_string(i + 1), kWantAll));
		std::string error;
		CHECK(gs.back()->Connect(&error));
		if(!error.empty())
			std::printf("    %s\n", error.c_str());
	}
	CHECK(WaitFor([&] { return h.host->Guests().size() == kRoomGuests; }, 8000));
	CHECK(WaitFor([&] {
		for(auto &g : gs)
		{
			if(g->LastState().participants.size() != kRoomSize)
				return false;
		}
		return true;
	}, 8000));
	// The sixteenth friend would make 17: full
	TestGuest late(r.InviteFor(h), "Late", kWantAll, 2000);
	std::string error;
	CHECK(!late.Connect(&error) && error.find("full") != std::string::npos);
	CHECK(h.host->Guests().size() == kRoomGuests);
}

TEST(net_older_apps_never_see_a_room_larger_than_theirs)
{
	// A room for 12 (with a relay the app allows it; the rule is the host's either way)
	{
		TestHost h(12);
		Address host_address;
		CHECK(ParseAddress("127.0.0.1", h.host->Port(), host_address));
		std::vector<std::unique_ptr<TestGuest>> gs;
		for(int i = 0; i < 9; i++)
		{
			gs.push_back(std::make_unique<TestGuest>(h.MakeInvite(), "New" + std::to_string(i + 1)));
			CHECK(gs.back()->Connect());
		}
		CHECK(WaitFor([&] { return h.host->Guests().size() == 9; }, 4000));
		// Nine are in: an older app could not show them, and hears that the room is full
		OlderGuest old;
		CHECK(old.Join(host_address, h.config.secret, "Old") == static_cast<uint8_t>(RejectReason::Full));
		CHECK(h.host->Guests().size() == 9);
	}
	// Its room counts the host too: with 7 in (8 with the host) an older app finds it full,
	// with 6 it gets in as the seventh
	{
		TestHost h(12);
		Address host_address;
		CHECK(ParseAddress("127.0.0.1", h.host->Port(), host_address));
		std::vector<std::unique_ptr<TestGuest>> gs;
		for(int i = 0; i < 7; i++)
		{
			gs.push_back(std::make_unique<TestGuest>(h.MakeInvite(), "New" + std::to_string(i + 1)));
			CHECK(gs.back()->Connect());
		}
		CHECK(WaitFor([&] { return h.host->Guests().size() == 7; }, 4000));
		OlderGuest full;
		CHECK(full.Join(host_address, h.config.secret, "Old") == static_cast<uint8_t>(RejectReason::Full));
		gs.pop_back();
		CHECK(WaitFor([&] { return h.host->Guests().size() == 6; }, 4000));
		OlderGuest old;
		CHECK(old.Join(host_address, h.config.secret, "Old") == 0);
		old.Pump(200);
		CHECK(WaitFor([&] { return h.host->Guests().size() == 7; }, 2000));
	}
	// An older app is in first: the room holds 8 with the host (7 guests), at places up to 7,
	// while it is
	{
		TestHost h(12);
		Address host_address;
		CHECK(ParseAddress("127.0.0.1", h.host->Port(), host_address));
		OlderGuest old;
		CHECK(old.Join(host_address, h.config.secret, "Old") == 0);
		old.Pump(200);
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		std::vector<std::unique_ptr<TestGuest>> gs;
		for(int i = 0; i < 6; i++)
		{
			gs.push_back(std::make_unique<TestGuest>(h.MakeInvite(), "New" + std::to_string(i + 1)));
			CHECK(gs.back()->Connect());
			old.Pump(50);
		}
		TestGuest eighth(h.MakeInvite(), "Eighth", kWantAll, 2000);
		std::string error;
		CHECK(!eighth.Connect(&error) && error.find("full") != std::string::npos);
		old.Pump(600);
		CHECK(h.host->Guests().size() == 7);
		CHECK(old.most_players == kRoomSizeDirect && old.highest_slot_seen <= kRoomGuestsDirect);
	}
}

TEST(friends_keys_sign_and_agree)
{
	fc::KeyPair a, b;
	CHECK(fc::GenerateKeyPair(a) && fc::GenerateKeyPair(b));
	CHECK(fc::ValidPublic(a.pub) && a.pub[0] == 0x04);
	// the public point comes back from the private scalar alone
	fc::KeyPair again;
	CHECK(fc::KeyPairFromPrivate(a.d, again) && again == a);
	// both sides of a key agreement get the same
	fc::Key32 ab, ba;
	CHECK(fc::Dh(a, b.pub, ab) && fc::Dh(b, a.pub, ba) && ab == ba);
	// signatures: right message, right key only
	fc::Sig sig;
	const fc::Bytes msg = fc::Label("hello");
	CHECK(fc::Sign(a, msg, sig));
	CHECK(fc::Verify(a.pub, msg, sig));
	CHECK(!fc::Verify(b.pub, msg, sig));
	CHECK(!fc::Verify(a.pub, fc::Label("hellO"), sig));
	sig[10] ^= 1;
	CHECK(!fc::Verify(a.pub, msg, sig));
	// what is no point on the curve, and no scalar
	fc::Pub bad = a.pub;
	bad[64] ^= 1;
	CHECK(!fc::ValidPublic(bad));
	fc::Key32 out;
	CHECK(!fc::Dh(a, bad, out));
	fc::Key32 zero{};
	CHECK(!fc::KeyPairFromPrivate(zero, again));
	fc::Key32 big;
	big.fill(0xFF);
	CHECK(!fc::KeyPairFromPrivate(big, again));
}

TEST(friends_hkdf_matches_rfc5869_case_1)
{
	fc::Bytes ikm(22, 0x0b);
	fc::Bytes salt = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c };
	std::string info = "\xf0\xf1\xf2\xf3\xf4\xf5\xf6\xf7\xf8\xf9";
	fc::Bytes okm = fc::Hkdf(salt, ikm, info, 42);
	const uint8_t expected[42] = { 0x3c, 0xb2, 0x5f, 0x25, 0xfa, 0xac, 0xd5, 0x7a, 0x90, 0x43, 0x4f, 0x64, 0xd0, 0x36,
		0x2f, 0x2a, 0x2d, 0x2d, 0x0a, 0x90, 0xcf, 0x1a, 0x5a, 0x4c, 0x5d, 0xb0, 0x2d, 0x56, 0xec, 0xc4, 0xc5, 0xbf,
		0x34, 0x00, 0x72, 0x08, 0xd5, 0xb8, 0x87, 0x18, 0x58, 0x65 };
	CHECK(okm.size() == 42 && std::memcmp(okm.data(), expected, 42) == 0);
}

TEST(friends_card_carries_its_own_proof)
{
	fc::Identity id;
	CHECK(fc::MakeIdentity(id));
	CHECK(id.fp == fc::Fingerprint(id.iks.pub, id.ikd.pub));
	fc::Card card;
	card.seq = 3;
	for(int i = 0; i < 2; i++)
	{
		fc::CardDevice d;
		d.id.fill(static_cast<uint8_t>(i + 1));
		d.kind = static_cast<uint8_t>(i + 1);
		d.spk_id = 7;
		fc::KeyPair spk;
		CHECK(fc::GenerateKeyPair(spk));
		d.spk = spk.pub;
		CHECK(fc::SignPrekey(id, d.id, d.spk_id, d.spk, d.spk_sig));
		card.devices.push_back(d);
	}
	fc::Id16 lk{};
	lk.fill(9);
	CHECK(fc::SealProfile(lk, id.fp, "{\"name\":\"Mara\"}", card.profile));
	fc::Bytes bytes;
	CHECK(fc::EncodeCard(id, card, bytes));
	fc::Card read;
	CHECK(fc::DecodeCard(bytes, read));
	CHECK(read.fp == id.fp && read.seq == 3 && read.devices.size() == 2 && read.devices[1].kind == 2);
	std::string profile;
	CHECK(fc::OpenProfile(lk, read.fp, read.profile, profile) && profile == "{\"name\":\"Mara\"}");
	fc::Id16 other_lk = lk;
	other_lk[0] ^= 1;
	CHECK(!fc::OpenProfile(other_lk, read.fp, read.profile, profile));
	// any changed byte, anywhere, makes it no card
	int refused = 0;
	for(size_t i = 0; i < bytes.size(); i += 7)
	{
		fc::Bytes changed = bytes;
		changed[i] ^= 0x20;
		fc::Card c;
		refused += fc::DecodeCard(changed, c) ? 0 : 1;
	}
	CHECK(refused == static_cast<int>((bytes.size() + 6) / 7));
	// a prekey signed by somebody else
	fc::Identity other;
	CHECK(fc::MakeIdentity(other));
	CHECK(fc::SignPrekey(other, card.devices[0].id, 7, card.devices[0].spk, card.devices[0].spk_sig));
	fc::Bytes forged;
	CHECK(fc::EncodeCard(id, card, forged));
	fc::Card c;
	CHECK(!fc::DecodeCard(forged, c));
	// cut short, too long
	CHECK(!fc::DecodeCard(fc::Bytes(bytes.begin(), bytes.end() - 1), c));
	fc::Bytes longer = bytes;
	longer.push_back(0);
	CHECK(!fc::DecodeCard(longer, c));
}

/** Two devices that met through X3DH, with their ratchets. */
struct FriendsPair
{
	fc::Identity alice, bob;
	fc::DeviceId alice_device{}, bob_device{};
	fc::KeyPair bob_spk, bob_opk;
	fc::Ratchet a, b;
	fc::Bytes ad_a, ad_b;
	fc::Envelope first;

	bool Start(bool with_opk, const std::string &hello)
	{
		alice_device.fill(0xA1);
		bob_device.fill(0xB2);
		if(!fc::MakeIdentity(alice) || !fc::MakeIdentity(bob) || !fc::GenerateKeyPair(bob_spk) || !fc::GenerateKeyPair(bob_opk))
			return false;
		fc::PrekeyBundle bundle;
		bundle.fp = bob.fp;
		bundle.ikd = bob.ikd.pub;
		bundle.device = bob_device;
		bundle.spk_id = 1;
		bundle.spk = bob_spk.pub;
		bundle.opk_id = with_opk ? 5 : 0;
		bundle.opk = bob_opk.pub;
		fc::X3dhStart start;
		if(!fc::X3dhInitiate(alice, alice_device, bundle, start) || !a.InitInitiator(start.sk, bob_spk.pub))
			return false;
		ad_a = start.ad;
		first.kind = 1;
		first.from_fp = alice.fp;
		first.from_device = alice_device;
		first.to_device = bob_device;
		first.ek = start.ek.pub;
		first.spk_id = 1;
		first.opk_id = bundle.opk_id;
		if(!a.Encrypt(ad_a, fc::Label(hello), first.header, first.sealed))
			return false;
		// Bob, from what the envelope says
		fc::Envelope e;
		if(!fc::Envelope::Decode(first.Encode(), e))
			return false;
		fc::Key32 sk;
		if(!fc::X3dhRespond(bob, bob_device, bob_spk, e.opk_id ? &bob_opk : nullptr, e.from_fp, alice.ikd.pub, e.from_device, e.ek, sk, ad_b))
			return false;
		if(sk != start.sk || ad_b != ad_a)
			return false;
		b.InitResponder(sk, bob_spk);
		fc::Bytes plain;
		return b.Decrypt(ad_b, e.header, e.sealed, plain, 1000) && plain == fc::Label(hello);
	}
};

TEST(friends_x3dh_both_sides_agree)
{
	FriendsPair with, without;
	CHECK(with.Start(true, "hi"));
	CHECK(without.Start(false, "hi"));
	// the wrong prekey, or none where one was used, does not get there
	FriendsPair p;
	CHECK(p.Start(true, "x"));
	fc::Key32 sk;
	fc::Bytes ad;
	fc::KeyPair other;
	CHECK(fc::GenerateKeyPair(other));
	fc::X3dhRespond(p.bob, p.bob_device, p.bob_spk, nullptr, p.alice.fp, p.alice.ikd.pub, p.alice_device, p.first.ek, sk, ad);
	fc::Ratchet b2;
	b2.InitResponder(sk, p.bob_spk);
	fc::Bytes plain;
	CHECK(!b2.Decrypt(ad, p.first.header, p.first.sealed, plain, 1000));
}

TEST(friends_ratchet_conversation)
{
	FriendsPair p;
	CHECK(p.Start(true, "hello Bob"));
	struct Sent
	{
		fc::RatchetHeader h;
		fc::Bytes sealed;
	};
	auto send = [](fc::Ratchet &r, const fc::Bytes &ad, const std::string &text) {
		Sent s;
		CHECK(r.Encrypt(ad, fc::Label(text), s.h, s.sealed));
		return s;
	};
	auto receive = [](fc::Ratchet &r, const fc::Bytes &ad, const Sent &s, std::string &text) {
		fc::Bytes plain;
		if(!r.Decrypt(ad, s.h, s.sealed, plain, 2000))
			return false;
		text.assign(plain.begin(), plain.end());
		return true;
	};
	std::string text;
	// Bob answers: a new key agreement
	Sent b1 = send(p.b, p.ad_b, "hi Alice");
	CHECK(receive(p.a, p.ad_a, b1, text) && text == "hi Alice");
	// Alice sends three, the second arrives last, the third first
	Sent a1 = send(p.a, p.ad_a, "one");
	Sent a2 = send(p.a, p.ad_a, "two");
	Sent a3 = send(p.a, p.ad_a, "three");
	CHECK(receive(p.b, p.ad_b, a3, text) && text == "three");
	CHECK(receive(p.b, p.ad_b, a1, text) && text == "one");
	CHECK(p.b.skipped.size() == 1);
	// the state is saved and loaded between two messages
	fc::Ratchet loaded;
	CHECK(fc::Ratchet::Load(p.b.Save(), loaded));
	p.b = loaded;
	CHECK(receive(p.b, p.ad_b, a2, text) && text == "two");
	CHECK(p.b.skipped.empty());
	// a message read twice does not open twice
	CHECK(!receive(p.b, p.ad_b, a2, text));
	// a changed byte in the text, the header or the associated data
	Sent b2 = send(p.b, p.ad_b, "four");
	Sent changed = b2;
	changed.sealed[0] ^= 1;
	CHECK(!receive(p.a, p.ad_a, changed, text));
	changed = b2;
	changed.h.n += 1;
	CHECK(!receive(p.a, p.ad_a, changed, text));
	fc::Bytes other_ad = p.ad_a;
	other_ad[0] ^= 1;
	CHECK(!receive(p.a, other_ad, b2, text));
	// and the real one still opens after all that
	CHECK(receive(p.a, p.ad_a, b2, text) && text == "four");
	// a long back and forth
	for(int i = 0; i < 20; i++)
	{
		Sent x = send(i % 3 ? p.a : p.b, i % 3 ? p.ad_a : p.ad_b, "m" + std::to_string(i));
		CHECK(receive(i % 3 ? p.b : p.a, i % 3 ? p.ad_b : p.ad_a, x, text) && text == "m" + std::to_string(i));
	}
	// far too many skipped messages are refused (not named "far": the Windows headers define that as a macro)
	Sent distant;
	for(size_t i = 0; i < fc::kMaxSkippedKeys + 5; i++)
		distant = send(p.a, p.ad_a, "x");
	CHECK(!receive(p.b, p.ad_b, distant, text));
}

TEST(friends_envelope_round_trip)
{
	FriendsPair p;
	CHECK(p.Start(true, "hello"));
	fc::Envelope e;
	CHECK(fc::Envelope::Decode(p.first.Encode(), e));
	CHECK(e.kind == 1 && e.from_fp == p.alice.fp && e.ek == p.first.ek && e.opk_id == 5 && e.sealed == p.first.sealed);
	fc::Bytes bytes = p.first.Encode();
	bytes.push_back(0);
	CHECK(!fc::Envelope::Decode(bytes, e));
	bytes = p.first.Encode();
	bytes[1] = 3;
	CHECK(!fc::Envelope::Decode(bytes, e));
}

TEST(friends_group_sender_keys)
{
	fc::SenderChain mine, theirs;
	CHECK(mine.New(1));
	// what the others get of it
	theirs.chain = mine.chain;
	theirs.ck = mine.ck;
	theirs.sign_pub = mine.sign.pub;
	fc::Id16 group{}, fp{};
	group.fill(3);
	fp.fill(4);
	fc::DeviceId device{};
	std::vector<fc::Bytes> sent(5);
	for(int i = 0; i < 5; i++)
		CHECK(fc::GroupSeal(mine, group, fp, device, fc::Label("g" + std::to_string(i)), sent[static_cast<size_t>(i)]));
	auto open = [&](const fc::Bytes &bytes, std::string &text) {
		fc::GroupMessage m;
		fc::Bytes plain;
		if(!fc::GroupMessage::Decode(bytes, m) || !fc::GroupOpen(theirs, m, plain))
			return false;
		text.assign(plain.begin(), plain.end());
		return true;
	};
	std::string text;
	CHECK(open(sent[0], text) && text == "g0");
	CHECK(open(sent[3], text) && text == "g3");
	CHECK(open(sent[1], text) && text == "g1");
	CHECK(open(sent[2], text) && text == "g2");
	CHECK(!open(sent[2], text));
	CHECK(open(sent[4], text) && text == "g4");
	// signed by somebody else, or changed
	fc::GroupMessage m;
	CHECK(fc::GroupMessage::Decode(sent[4], m));
	fc::KeyPair impostor;
	CHECK(fc::GenerateKeyPair(impostor));
	fc::SenderChain fake = theirs;
	fake.sign_pub = impostor.pub;
	fc::Bytes plain;
	CHECK(!fc::GroupOpen(fake, m, plain));
	fc::Bytes changed = sent[4];
	changed[changed.size() - 70] ^= 1;
	CHECK(!open(changed, text));
}

TEST(friends_status_box)
{
	using namespace coplay::friends;
	Key32 a{}, b{};
	a[0] = 1;
	b[0] = 2;
	// A name per key and day: the same for everybody who has the key, another the next day
	CHECK(StatusBox(a, 20420) == StatusBox(a, 20420));
	CHECK(StatusBox(a, 20420) != StatusBox(a, 20421));
	CHECK(StatusBox(a, 20420) != StatusBox(b, 20420));
}

TEST(friends_status_note)
{
	fc::Key32 epoch_key;
	epoch_key.fill(7);
	fc::Id16 fp{};
	fp.fill(1);
	fc::Bytes note;
	CHECK(fc::SealStatus(epoch_key, 2, 5, fp, "{\"state\":\"online\"}", note));
	std::string json;
	uint32_t day = 0;
	CHECK(fc::OpenStatus(epoch_key, 2, fp, note, json, &day) && json == "{\"state\":\"online\"}" && day == 5);
	// another epoch, another identity, another key
	CHECK(!fc::OpenStatus(epoch_key, 3, fp, note, json));
	fc::Id16 other = fp;
	other[0] = 9;
	CHECK(!fc::OpenStatus(epoch_key, 2, other, note, json));
	fc::Key32 wrong = epoch_key;
	wrong[0] ^= 1;
	CHECK(!fc::OpenStatus(wrong, 2, fp, note, json));
	// a day's key comes from the day before, not the other way round
	CHECK(fc::FriendsKeyForDay(epoch_key, 0) == epoch_key);
	CHECK(fc::FriendsKeyForDay(fc::FriendsKeyForDay(epoch_key, 3), 2) == fc::FriendsKeyForDay(epoch_key, 5));
}

TEST(friends_codes_links_and_backup)
{
	fc::Id16 a{}, b{};
	a.fill(1);
	b.fill(2);
	const std::string code = fc::SafetyCode(a, b);
	CHECK(code == fc::SafetyCode(b, a) && code.size() == 29);
	fc::Key32 k;
	k.fill(5);
	const std::string link = fc::LinkCode(k);
	CHECK(link.size() == 7 && link[3] == ' ');
	CHECK(fc::RequestBox(a) != fc::RequestBox(b) && fc::LinkBox(a) != fc::RequestBox(a));
	std::string text;
	CHECK(fc::SealBackup("correct horse", "{\"x\":1}", text, 100000));
	CHECK(text.compare(0, 15, "PSRPT-BACKUP 1\n") == 0);
	std::string json;
	CHECK(fc::OpenBackup("correct horse", text, json) && json == "{\"x\":1}");
	CHECK(!fc::OpenBackup("Correct horse", text, json));
	// a file that asks for too few rounds is refused, as one that was changed
	std::string weak;
	CHECK(fc::SealBackup("p", "{}", weak, 1000));
	CHECK(!fc::OpenBackup("p", weak, json));
	std::string changed = text;
	changed[40] = changed[40] == 'A' ? 'B' : 'A';
	CHECK(!fc::OpenBackup("correct horse", changed, json));
	// the message a request is signed over
	const fc::Bytes m = fc::RequestMessage("status_put", "123", { { "note", "N" }, { "fp", "F" } });
	CHECK(std::string(m.begin(), m.end()) == "psrpt friends 1\nstatus_put\n123\nfp=F\nnote=N\n");
}

TEST(friends_friend_codes)
{
	fc::Id16 lk{}, other{};
	lk.fill(3);
	other.fill(4);
	// Twelve digits, the same every time for a link key, another for another key or candidate
	const std::string code = fc::FriendCode(lk);
	CHECK(code.size() == 12 && code.find_first_not_of("0123456789") == std::string::npos);
	CHECK(code == fc::FriendCode(lk, 0) && code != fc::FriendCode(lk, 1) && code != fc::FriendCode(other));
	CHECK(fc::FormatFriendCode("123456789012") == "1234 5678 9012");
	// What was typed: spaces and dashes do not count, anything else is no code
	std::string digits;
	CHECK(fc::ParseFriendCode("1234 5678-9012", digits) == 2 && digits == "123456789012");
	CHECK(fc::ParseFriendCode(" 1234 56", digits) == 1);
	CHECK(fc::ParseFriendCode("1234567890123", digits) == 3);
	CHECK(fc::ParseFriendCode("psrpt://friend/abc.def", digits) == 0);
	CHECK(fc::ParseFriendCode("1234 5678 901x", digits) == 0);
	CHECK(fc::ParseFriendCode(" - ", digits) == 0);
	// The alias: the link sealed under it opens with the same code only (few rounds here, for speed)
	const fc::CodeAlias alias = fc::FriendCodeAlias(code, 1000);
	CHECK(alias.id != alias.key);
	fc::Id16 fp{};
	fp.fill(9);
	fc::Bytes data;
	CHECK(fc::SealCodeLink(alias, fp, lk, data) && data.size() == 12 + 32 + 16);
	fc::Id16 fp_out{}, lk_out{};
	CHECK(fc::OpenCodeLink(fc::FriendCodeAlias(code, 1000), data, fp_out, lk_out) && fp_out == fp && lk_out == lk);
	CHECK(!fc::OpenCodeLink(fc::FriendCodeAlias(fc::FriendCode(other), 1000), data, fp_out, lk_out));
	fc::CodeAlias moved = alias;
	moved.id[0] ^= 1;
	CHECK(!fc::OpenCodeLink(moved, data, fp_out, lk_out));
	data.back() ^= 1;
	CHECK(!fc::OpenCodeLink(alias, data, fp_out, lk_out));
}

// ------------------------------------------------------------------ friends in a session (Friends may control this computer)

static fc::KnownFriend KnownAs(const fc::Identity &id)
{
	fc::KnownFriend f;
	f.fp = id.fp;
	f.iks = id.iks.pub;
	f.ikd = id.ikd.pub;
	return f;
}

/** Whether `part` appears anywhere in `bytes`. */
template<size_t N> static bool Contains(const std::vector<uint8_t> &bytes, const std::array<uint8_t, N> &part)
{
	return std::search(bytes.begin(), bytes.end(), part.begin(), part.end()) != bytes.end();
}

static std::array<uint8_t, 16> Random16()
{
	std::array<uint8_t, 16> out{};
	RandomBytes(out.data(), out.size());
	return out;
}

TEST(friends_session_ask_and_proof)
{
	fc::Identity host, guest, other, stranger;
	CHECK(fc::MakeIdentity(host) && fc::MakeIdentity(guest) && fc::MakeIdentity(other) && fc::MakeIdentity(stranger));
	const auto challenge = Random16(), hello_nonce = Random16();

	fc::Bytes ask;
	CHECK(fc::MakeFriendAsk(host, challenge, hello_nonce, ask) && ask.size() == fc::kFriendAskSize);
	// Nothing in it names the host to who does not know it: no fingerprint, no public key, and the
	// signature sealed (a signature in the clear would give its public key back)
	CHECK(!Contains(ask, host.fp) && !Contains(ask, host.iks.pub) && !Contains(ask, host.ikd.pub));
	CHECK(fc::FriendAskTag(host.fp, challenge) != fc::FriendAskTag(host.fp, Random16())); // another for every connection
	fc::Bytes again;
	CHECK(fc::MakeFriendAsk(host, Random16(), hello_nonce, again) && again != ask);

	// A friend answers, sealed: only the host reads who it is
	fc::Bytes proof;
	fc::Id16 named{};
	CHECK(fc::AnswerFriendAsk(guest, { KnownAs(other), KnownAs(host) }, hello_nonce, ask, proof, &named));
	CHECK(proof.size() == fc::kFriendProofSize && named == host.fp);
	CHECK(!Contains(proof, guest.fp) && !Contains(proof, guest.iks.pub) && !Contains(proof, guest.ikd.pub));
	fc::Id16 fp{};
	CHECK(fc::CheckFriendProof(host, challenge, hello_nonce, proof, fp) && fp == guest.fp);
	// Nobody else opens it, not even with the host's fingerprint
	fc::Identity posing = other;
	posing.fp = host.fp;
	CHECK(!fc::CheckFriendProof(other, challenge, hello_nonce, proof, fp));
	CHECK(!fc::CheckFriendProof(posing, challenge, hello_nonce, proof, fp));
	// On another connection it is worth nothing: another challenge, or another guest's Hello
	CHECK(!fc::CheckFriendProof(host, Random16(), hello_nonce, proof, fp));
	CHECK(!fc::CheckFriendProof(host, challenge, Random16(), proof, fp));
	// Changed on the way: nothing
	for(size_t at : { size_t(0), size_t(1), size_t(20), size_t(90), fc::kFriendProofSize - 1 })
	{
		fc::Bytes broken = proof;
		broken[at] ^= 1;
		CHECK(!fc::CheckFriendProof(host, challenge, hello_nonce, broken, fp));
	}
	CHECK(!fc::CheckFriendProof(host, challenge, hello_nonce, fc::Bytes(proof.begin(), proof.end() - 1), fp));

	// Who does not have the host among its friends says nothing; nor with no friends at all
	fc::Bytes none;
	CHECK(!fc::AnswerFriendAsk(guest, { KnownAs(other), KnownAs(stranger) }, hello_nonce, ask, none) && none.empty());
	CHECK(!fc::AnswerFriendAsk(guest, {}, hello_nonce, ask, none));
	// An ask made for another guest's Hello (recorded, played to this one) is not answered
	CHECK(!fc::AnswerFriendAsk(guest, { KnownAs(host) }, Random16(), ask, none));
	// Somebody who knows the host's fingerprint but not its keys asks in its name: not answered,
	// so they learn not even that this guest is the host's friend
	fc::Bytes forged;
	CHECK(fc::MakeFriendAsk(posing, challenge, hello_nonce, forged));
	CHECK(forged.size() == ask.size() && std::equal(forged.begin(), forged.begin() + 33, ask.begin()));
	CHECK(!fc::AnswerFriendAsk(guest, { KnownAs(host) }, hello_nonce, forged, none));
	// A friend's keys that are not its fingerprint's are not believed
	fc::KnownFriend wrong = KnownAs(host);
	wrong.ikd = other.ikd.pub;
	CHECK(!fc::AnswerFriendAsk(guest, { wrong }, hello_nonce, ask, none));
	// A changed ask, or one of a version not known yet, is not answered
	fc::Bytes changed = ask;
	changed.back() ^= 1;
	CHECK(!fc::AnswerFriendAsk(guest, { KnownAs(host) }, hello_nonce, changed, none));
	changed = ask;
	changed[0] = 2;
	CHECK(!fc::AnswerFriendAsk(guest, { KnownAs(host) }, hello_nonce, changed, none));
	// The host's own other device in the room does not answer for itself
	CHECK(!fc::AnswerFriendAsk(host, { KnownAs(host) }, hello_nonce, ask, none));
}

/** A guest in the app with a friends identity and its friends. */
static std::function<void(ClientConfig &)> WithFriends(const fc::Identity &own, const std::vector<fc::Identity> &friends)
{
	return [own, friends](ClientConfig &c) {
		c.has_friends_identity = true;
		c.friends_identity = own;
		for(const fc::Identity &f : friends)
			c.friends.push_back(KnownAs(f));
	};
}

static bool Proven(TestHost &h, uint8_t slot, std::array<uint8_t, 16> *fp = nullptr)
{
	for(const GuestInfo &g : h.host->Guests())
	{
		if(g.slot == slot && g.friend_proven)
		{
			if(fp)
				*fp = g.friend_fp;
			return true;
		}
	}
	return false;
}

TEST(net_friends_get_the_computer_others_never)
{
	// Friends may control this computer: the host asks, its friends prove who they are, and the
	// app's own list decides (here: only `friend_one` is the host's friend). Somebody who has the
	// host among its friends but is not the host's own friend proves who it is and gets nothing;
	// a guest who is no friend of the host says nothing; an older app never hears of it.
	fc::Identity host_id, friend_one, one_sided, nobody, others_friend;
	CHECK(fc::MakeIdentity(host_id) && fc::MakeIdentity(friend_one) && fc::MakeIdentity(one_sided) && fc::MakeIdentity(nobody)
		&& fc::MakeIdentity(others_friend));
	TestHost h(6);
	h.on_proven = [&](uint8_t slot, const std::array<uint8_t, 16> &fp) {
		if(fp == friend_one.fp)
			h.host->SetGuestDesktop(slot, true);
	};
	TestGuest a(h.MakeInvite(), "Friend", 0, 3000, {}, 0, 1500, WithFriends(friend_one, { others_friend, host_id }));
	TestGuest b(h.MakeInvite(), "OneSided", 0, 3000, {}, 0, 1500, WithFriends(one_sided, { host_id }));
	TestGuest c(h.MakeInvite(), "Nobody", 0, 3000, {}, 0, 1500, WithFriends(nobody, { others_friend }));
	TestGuest old(h.MakeInvite(), "Older", 0);
	CHECK(a.Connect() && b.Connect() && c.Connect() && old.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 4; }, 2000));
	const uint8_t sa = a.client->Welcome().slot, sb = b.client->Welcome().slot, sc = c.client->Welcome().slot,
		so = old.client->Welcome().slot;

	// Off at first: nobody is asked
	SleepMs(300);
	CHECK(!Proven(h, sa) && !Proven(h, sb));
	h.host->SetFriendCheck(&host_id);
	std::array<uint8_t, 16> fp{};
	CHECK(WaitFor([&] { return Proven(h, sa, &fp); }, 2000));
	CHECK(fp == friend_one.fp);
	CHECK(WaitFor([&] { return a.LastState().desktop; }, 1000));
	CHECK(WaitFor([&] { return Proven(h, sb, &fp); }, 2000));
	CHECK(fp == one_sided.fp);
	// Two more rounds of asking: the others stay silent, and only the friend may control the computer
	SleepMs(2300);
	CHECK(!Proven(h, sc) && !Proven(h, so));
	CHECK(!b.LastState().desktop && !c.LastState().desktop && !old.LastState().desktop);
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.friends_proven.size() == 2); // each once, not at every ask
	}
	// The older app is in the room as before
	CHECK(old.disconnects == 0 && old.LastState().your_slot == so);

	// Switched off: a newcomer is not asked; on again, it is
	h.host->SetFriendCheck(nullptr);
	TestGuest later(h.MakeInvite(), "Later", 0, 3000, {}, 0, 1500, WithFriends(friend_one, { host_id }));
	CHECK(later.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 5; }, 2000));
	const uint8_t sl = later.client->Welcome().slot;
	SleepMs(400);
	CHECK(!Proven(h, sl));
	CHECK(Proven(h, sa)); // what was proved stays
	h.host->SetFriendCheck(&host_id);
	CHECK(WaitFor([&] { return Proven(h, sl); }, 2000));
}

TEST(friend_removed_is_found_by_proof_or_name_or_said_to_be_unsure)
{
	const auto fp = [](uint8_t n) { fc::Id16 id{}; id[0] = n; return id; };
	const auto guest = [&](const char *name, uint8_t proven = 0) {
		GuestInfo g;
		g.name = name;
		g.friend_proven = proven != 0;
		g.friend_fp = fp(proven);
		return g;
	};
	const auto find = [&](const std::vector<GuestInfo> &guests) {
		return FindFriend(guests, fp(1), [](const std::string &name) { return name == "Tom"; });
	};
	// By what they proved, whatever they are called; without a proof by the name
	FriendInRoom found = find({ guest("Mia"), guest("Somebody", 1), guest("Tom", 2) });
	CHECK(found.guests.size() == 1 && found.guests[0].name == "Somebody" && !found.unsure);
	found = find({ guest("Mia"), guest("Tom") });
	CHECK(found.guests.size() == 1 && found.guests[0].name == "Tom" && found.NewKey() == NewKeyFor::GuestsInside);
	// Nobody is: it may be whoever proved nothing
	found = find({ guest("Mia"), guest("Ann", 2) });
	CHECK(found.guests.empty() && found.unsure && found.NewKey() == NewKeyFor::ProvenInside);
	// Everybody proved to be somebody else, or nobody is in
	found = find({ guest("Ann", 2), guest("Tom", 3) });
	CHECK(found.guests.empty() && !found.unsure && found.NewKey() == NewKeyFor::GuestsInside);
	CHECK(!find({}).unsure);
}

TEST(net_a_new_invite_after_a_friend_was_removed_goes_to_nobody_who_may_be_them)
{
	fc::Identity host_id, ann_id, tom_id;
	CHECK(fc::MakeIdentity(host_id) && fc::MakeIdentity(ann_id) && fc::MakeIdentity(tom_id));
	// Tom is in under another name, with an app that proves who he is or with one that does not
	for(const bool proves : { true, false })
	{
		TestHost h(4);
		const Invite invite = h.MakeInvite();
		TestGuest ann(invite, "Ann", 0, 3000, {}, 0x1111, 1500, WithFriends(ann_id, { host_id }));
		TestGuest mia(invite, "Mia", 0, 3000, {}, 0x2222);
		TestGuest tom(invite, "Somebody", 0, 3000, {}, 0x3333, 1500, proves ? WithFriends(tom_id, { host_id }) : nullptr);
		CHECK(ann.Connect() && mia.Connect() && tom.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 3; }, 2000));
		h.host->SetFriendCheck(&host_id);
		CHECK(WaitFor([&] { return Proven(h, ann.client->Welcome().slot) && Proven(h, tom.client->Welcome().slot) == proves; }, 2000));

		const FriendInRoom found = FindFriend(h.host->Guests(), tom_id.fp, [](const std::string &name) { return name == "Tom"; });
		CHECK(found.guests.size() == (proves ? 1u : 0u));
		for(const GuestInfo &g : found.guests)
			h.host->KickGuest(g.slot, true);
		h.config.secret = GenerateSecret();
		h.host->SetSecret(h.config.secret, found.NewKey());
		CHECK(WaitFor([&] { return ann.NewInvite().secret == h.config.secret; }, 2000));
		if(proves)
			CHECK(WaitFor([&] { return mia.NewInvite().secret == h.config.secret; }, 2000));
		else
		{
			// Who did not prove to be somebody else stays, and is not handed it
			SleepMs(1000);
			CHECK(mia.NewInvites().empty() && h.host->Guests().size() == 3);
		}
		CHECK(tom.NewInvites().empty() && tom.disconnects == (proves ? 1 : 0));
	}
}

/** A guest by hand, straight to the host: its Hello and Welcome, then sealed packets both ways. */
struct RawGuest
{
	UdpSocket s;
	Address host;
	HelloPayload hello;
	WelcomePayload welcome;
	SessionKeys keys;
	uint64_t counter = 0;
	uint8_t want = 0;

	bool Join(const Invite &invite)
	{
		std::vector<Address> addrs;
		if(!Resolve("127.0.0.1", invite.port, addrs, nullptr) || !s.OpenFor(addrs[0], nullptr))
			return false;
		host = addrs[0];
		RandomBytes(hello.guest_nonce.data(), hello.guest_nonce.size());
		hello.want = want;
		hello.name = "ByHand";
		std::vector<uint8_t> body, packet;
		ByteWriter w(body);
		WriteHello(w, hello);
		if(!SealHandshakePacket(DeriveHelloKey(invite.secret), PacketType::Hello, body.data(), body.size(), packet))
			return false;
		s.SendTo(packet.data(), packet.size(), host);
		uint8_t buf[2048];
		Address from;
		const int n = s.RecvFrom(buf, sizeof(buf), from, 1000);
		std::vector<uint8_t> payload;
		if(n <= 0 || !OpenPacket(DeriveWelcomeKey(invite.secret), buf, static_cast<size_t>(n), payload))
			return false;
		ByteReader r(payload.data(), payload.size());
		if(!ReadWelcome(r, welcome))
			return false;
		keys = DeriveSessionKeys(invite.secret, hello.guest_nonce, welcome.host_nonce);
		// The first sealed packet makes it a guest of the room
		std::vector<uint8_t> ping;
		ByteWriter pw(ping);
		pw.U32(1);
		pw.U64(0);
		pw.U8(want);
		pw.U16(0);
		pw.U8(0);
		pw.U8(0);
		pw.U8(kBatteryUnknown);
		Send(PacketType::Ping, ping);
		return true;
	}

	void Send(PacketType type, const std::vector<uint8_t> &payload)
	{
		std::vector<uint8_t> packet;
		if(SealPacket(keys.guest_to_host, type, welcome.conn_id, ++counter, payload.data(), payload.size(), packet))
			s.SendTo(packet.data(), packet.size(), host);
	}

	/** The next packet of this type, opened, within the time. */
	bool Receive(PacketType type, std::vector<uint8_t> &payload, int timeout_ms)
	{
		const uint64_t until = NowMs() + static_cast<uint64_t>(timeout_ms);
		uint8_t buf[2048];
		while(NowMs() < until)
		{
			Address from;
			const int n = s.RecvFrom(buf, sizeof(buf), from, 20);
			PacketHeader header;
			if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header) && header.type == type
				&& OpenPacket(keys.host_to_guest, buf, static_cast<size_t>(n), payload))
				return true;
		}
		return false;
	}
};

/** What came of the picture: bytes sent the first time, bytes sent again, the largest key frame and the newest frame. */
struct PictureCount
{
	size_t first = 0, again = 0, key = 0;
	uint32_t newest = 0;
	std::map<uint64_t, int> copies; // of a fragment sent again

	void Add(const uint8_t *payload, size_t size)
	{
		ByteReader r(payload, size);
		VideoFragmentHeader h;
		if(!ReadVideoFragmentHeader(r, h))
			return;
		if(h.flags & kVideoRetransmit)
		{
			again += size;
			copies[(static_cast<uint64_t>(h.frame_seq) << 16) | h.frag_index]++;
		}
		else
			first += size;
		if(h.flags & kVideoKey)
			key = std::max<size_t>(key, h.total_size);
		newest = std::max(newest, h.frame_seq);
	}
	/** Half of what was sent, a key frame and one full Nack twice, and a little for what is on its way. */
	size_t Budget() const { return first / 2 + 2 * (key + (kMaxRetransmitFragmentsPerNack + 16) * kVideoFragmentSize); }
};

/** A Nack for this frame and the nine before it, each whole. */
static std::vector<uint8_t> WholeFramesNack(uint32_t newest)
{
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	std::vector<NackEntry> entries(10);
	for(size_t i = 0; i < entries.size(); i++)
		entries[i].frame_seq = newest - static_cast<uint32_t>(i);
	WriteNack(w, entries, 0, kMaxPayload);
	return payload;
}

TEST(resend_budget)
{
	const size_t piece = kVideoFragmentSize;
	const size_t nack = kMaxRetransmitFragmentsPerNack * piece;
	// Each fragment for three requests, the second and third twice; a guest that loses a lot always twice
	{
		ResendBudget b;
		b.OnSent(200 * piece, true, 200 * piece);
		CHECK(b.Answer(1, 0, piece, false, 100) == 1);
		CHECK(b.Answer(1, 0, piece, false, 150) == 2);
		CHECK(b.Answer(1, 0, piece, false, 200) == 2);
		CHECK(b.Answer(1, 0, piece, false, 250) == 0);
		CHECK(!b.TakeRefused()); // asked often enough, but nothing is used up
		CHECK(b.Answer(1, 1, piece, true, 100) == 2);
		CHECK(b.Answer(2, 0, piece, false, 250) == 1); // another frame's
	}
	// A whole key frame lost at once comes back whole
	{
		ResendBudget b;
		b.OnSent(700 * piece, true, 700 * piece);
		uint32_t copies = 0;
		for(uint16_t i = 0; i < 700; i++)
			copies += b.Answer(1, i, piece, true, 100);
		CHECK(copies == 1400 && !b.TakeRefused());
	}
	// Who has just come has three times what it was sent, nothing before that
	{
		ResendBudget b;
		CHECK(b.Answer(1, 0, piece, false, 100) == 0 && b.TakeRefused());
		b.OnSent(10 * piece, true, 10 * piece);
		uint32_t copies = 0;
		for(uint32_t seq = 1; seq < 100; seq++)
			copies += b.Answer(seq, 0, piece, false, 100);
		CHECK(copies == 30 && b.TakeRefused());
	}
	// Used up, it grows with half of what is sent and with nothing else
	{
		ResendBudget b;
		b.OnSent(nack, false, nack);
		b.OnSent(10 * piece, true, 10 * piece);
		size_t used = 0;
		for(uint32_t seq = 1; seq < 1000; seq++)
			used += b.Answer(seq, 0, piece, false, 100) * piece;
		CHECK(used == 2 * (nack + 10 * piece));
		CHECK(b.Empty() && b.TakeRefused() && !b.TakeRefused());
		CHECK(b.Answer(2000, 0, piece, false, 60000) == 0);
		b.OnSent(20 * piece, false, 20 * piece);
		used = 0;
		for(uint32_t seq = 3000; seq < 3100; seq++)
			used += b.Answer(seq, 0, piece, true, 60000) * piece;
		CHECK(used == 10 * piece); // once each, while so much of it is used
	}
	// A fifth of a steady picture lost, asked for with every answer twice, fits for good
	{
		ResendBudget b;
		b.OnSent(130 * piece, true, 130 * piece);
		bool all_twice = true;
		for(uint32_t seq = 1; seq < 5000; seq++)
		{
			b.OnSent(30 * piece, false, 30 * piece);
			for(uint16_t i = 0; i < 6; i++)
				all_twice = all_twice && b.Answer(seq, i, piece, true, seq * 16) == 2;
		}
		CHECK(all_twice);
	}
	// Who goes on asking for too much for five seconds is named once; now and then is nothing
	{
		ResendBudget b;
		for(uint64_t t = 1000; t < 60000; t += 3000)
			CHECK(!b.KeepsAsking(t));
		int told = 0;
		for(uint64_t t = 100000; t < 130000; t += 100)
			told += b.KeepsAsking(t);
		CHECK(told == 1);
	}
	// What is asked for that the relay does not have costs nothing yet, but only so much of it is remembered
	{
		ResendBudget b;
		b.OnSent(piece, true, piece);
		uint32_t answered = 0;
		for(uint32_t seq = 1; seq <= 100000; seq++)
			answered += b.Answer(seq, 0, 0, false, 1000 + seq / 100);
		CHECK(answered == 16384 && b.TakeRefused());
		CHECK(b.Answer(1, 0, 0, false, 2000) > 0); // one of those still
		CHECK(b.Answer(200000, 0, 0, false, 10000) > 0); // and new ones once they are forgotten
	}
	// Pieces of pictures and looks: so many a second
	{
		ResendBudget b;
		int pieces = 0;
		for(int i = 0; i < 1000; i++)
			pieces += b.TakeBlobChunk(5000 + static_cast<uint64_t>(i) / 2);
		CHECK(pieces == 400);
		CHECK(b.TakeBlobChunk(6000));
	}
}

TEST(resend_budget_of_a_guest_that_left)
{
	// Whoever comes from there next goes on with it; from elsewhere, or a minute later, it is a new one
	const size_t piece = kVideoFragmentSize;
	const uint32_t all = 2 * (100 + static_cast<uint32_t>(kMaxRetransmitFragmentsPerNack));
	auto used = [&](uint32_t pieces) {
		ResendBudget b;
		b.OnSent(1000 * piece, false, 1000 * piece);
		b.OnSent(100 * piece, true, 100 * piece);
		for(uint32_t seq = 1; seq <= pieces; seq++)
			CHECK(b.Answer(seq, 0, piece, false, 100) == 1);
		return b;
	};
	// How much is left of one, after another key frame
	auto left = [&](ResendBudget b) {
		b.OnSent(100 * piece, true, 100 * piece);
		uint32_t pieces = 0;
		for(uint32_t seq = 1000; seq < 5000; seq++)
			pieces += b.Answer(seq, 0, piece, false, 200);
		return pieces;
	};
	const uint32_t whole = left(ResendBudget());
	ResendBudgets kept;
	kept.Keep("192.0.2.1", used(all), 1000);
	kept.Keep("192.0.2.1", used(20), 1000);
	CHECK(left(kept.Take("192.0.2.2", 1000)) == whole);
	CHECK(left(kept.Take("192.0.2.1", 2000)) == 50); // the one used up, with half of what came since
	CHECK(left(kept.Take("192.0.2.1", 2000)) > whole); // the other one was sent more, and lost little
	CHECK(left(kept.Take("192.0.2.1", 2000)) == whole);
	kept.Keep("192.0.2.1", used(all), 3000);
	CHECK(left(kept.Take("192.0.2.1", 64000)) == whole);
	// And no more than a few are kept
	for(int i = 0; i < 1000; i++)
		kept.Keep("2001:db8:" + std::to_string(i) + "::", used(all), 70000);
	int found = 0;
	for(int i = 0; i < 1000; i++)
		found += left(kept.Take("2001:db8:" + std::to_string(i) + "::", 70000)) == 50;
	CHECK(found == 64);
}

TEST(net_a_guest_gets_no_more_again_than_its_budget)
{
	// A guest asks for the newest frames again a hundred times a second, whole: it gets its budget and
	// a new key frame, the others see nothing of it, and the log names it once
	auto stream = [](TestHost &h, const std::function<void()> &every, const std::function<void()> &read, int ms) {
		std::mt19937 rng(77);
		int handled = h.keyframe_requests;
		uint32_t i = 0;
		const uint64_t until = NowMs() + static_cast<uint64_t>(ms);
		while(NowMs() < until)
		{
			if(i++ % 2 == 0)
			{
				const bool key = h.keyframe_requests > handled;
				handled = h.keyframe_requests;
				auto frame = key ? H264Key(100000, rng()) : H264Delta(8000, rng());
				h.host->PushVideo(frame.data(), frame.size(), 0, false);
			}
			every();
			const uint64_t next = NowMs() + 10;
			do
				read();
			while(NowMs() < next);
		}
	};
	auto start = [](TestHost &h) {
		auto config = H264Config();
		h.host->PushVideo(config.data(), config.size(), 0, false);
		auto key = H264Key(200000, 5);
		h.host->PushVideo(key.data(), key.size(), 0, false);
	};
	auto check = [](const char *what, const PictureCount &c, int keyframes) {
		std::printf("    %s: %zu KB sent, %zu KB again, %d key frames asked for\n", what, c.first / 1000, c.again / 1000, keyframes);
		CHECK(c.first > 0 && c.again > 0);
		CHECK(c.again <= c.Budget());
		int most = 0;
		for(const auto &f : c.copies)
			most = std::max(most, f.second);
		CHECK(most <= 6); // three answers, two copies each at most
		CHECK(keyframes > 0);
	};
	for(const bool relayed : { false, true })
	{
		std::unique_ptr<TestRelay> r = relayed ? std::make_unique<TestRelay>() : nullptr;
		std::unique_ptr<TestHost> h = relayed ? HostWithRelay(*r) : std::make_unique<TestHost>();
		const Invite invite = relayed ? r->InviteFor(*h) : h->MakeInvite();
		RawGuest g;
		g.want = kWantVideo;
		CHECK(g.Join(invite));
		TestGuest other(invite, "Other");
		CHECK(other.Connect());
		CHECK(WaitFor([&] { return h->host->Guests().size() == 2; }, 2000));
		start(*h);
		PictureCount c;
		auto read = [&]() {
			uint8_t buf[2048];
			Address from;
			const int n = g.s.RecvFrom(buf, sizeof(buf), from, 1);
			PacketHeader header;
			std::vector<uint8_t> payload;
			if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header) && header.type == PacketType::Video
				&& OpenPacket(g.keys.host_to_guest, buf, static_cast<size_t>(n), payload))
				c.Add(payload.data(), payload.size());
		};
		const int before = h->keyframe_requests;
		stream(*h, [&] { g.Send(PacketType::Nack, WholeFramesNack(c.newest)); }, read, 6500);
		check(relayed ? "through the relay" : "straight to the host", c, h->keyframe_requests - before);
		CHECK(h->Logged("ByHand keeps asking for more of the picture again") == 1);
		CHECK(h->Logged("keeps asking") == 1);
		CHECK(h->host->Guests().size() == 2);
		CHECK(WaitFor([&] { return other.FrameCount() > 100; }, 1000));
	}
	// A browser asks over its data channel: the same
	{
		WebTestHost t;
		t.Join(1, "Page");
		CHECK(WaitFor([&] { return t.h->host->Guests().size() == 1; }, 2000));
		start(*t.h);
		uint32_t newest = 0;
		const int before = t.h->keyframe_requests;
		auto count = [&]() {
			PictureCount c;
			for(const auto &frame : t.Sent(1, PacketType::Video))
				c.Add(frame.data() + 1, frame.size() - 1);
			return c;
		};
		int round = 0;
		stream(*t.h, [&] {
			if(round++ % 10 == 0)
				newest = count().newest;
			std::vector<uint8_t> frame = WholeFramesNack(newest);
			frame.insert(frame.begin(), static_cast<uint8_t>(PacketType::Nack));
			t.FromBrowser(1, frame);
		}, [] { SleepMs(2); }, 3500);
		check("a browser", count(), t.h->keyframe_requests - before);
	}
}

TEST(net_joining_again_is_no_new_resend_budget)
{
	// Who joins again goes on with the budget they had, as the same player or as another one: what goes out
	// again is no more than for a guest that stays
	for(const bool relayed : { false, true })
	{
		std::unique_ptr<TestRelay> r = relayed ? std::make_unique<TestRelay>() : nullptr;
		std::unique_ptr<TestHost> h = relayed ? HostWithRelay(*r) : std::make_unique<TestHost>();
		const Invite invite = relayed ? r->InviteFor(*h) : h->MakeInvite();
		std::atomic<bool> stop{false};
		std::thread video([&] {
			std::mt19937 rng(5);
			auto config = H264Config();
			h->host->PushVideo(config.data(), config.size(), 0, false);
			int handled = h->keyframe_requests;
			while(!stop)
			{
				const bool key = h->keyframe_requests > handled;
				handled = h->keyframe_requests;
				auto frame = key ? H264Key(200000, rng()) : H264Delta(4000, rng());
				h->host->PushVideo(frame.data(), frame.size(), 0, false);
				SleepMs(16);
			}
		});
		PictureCount c;
		int joins = 0;
		const uint64_t start = NowMs();
		while(NowMs() - start < 5000)
		{
			RawGuest g;
			g.want = kWantVideo;
			g.hello.player_id = 0x7100 + static_cast<uint64_t>(joins / 2);
			if(!g.Join(invite))
				continue;
			joins++;
			c.newest = 0;
			uint32_t key_seq = 0, count = 0;
			uint64_t asked_ms = 0;
			const uint64_t until = NowMs() + 600;
			for(int asks = 0; asks < 4 && NowMs() < until;)
			{
				std::vector<uint8_t> payload;
				if(g.Receive(PacketType::Video, payload, 5))
				{
					c.Add(payload.data(), payload.size());
					ByteReader pr(payload.data(), payload.size());
					VideoFragmentHeader v;
					if(!key_seq && ReadVideoFragmentHeader(pr, v) && (v.flags & kVideoKey))
					{
						key_seq = v.frame_seq;
						count = v.frag_count;
					}
				}
				if(!key_seq || NowMs() - asked_ms < 10)
					continue;
				asked_ms = NowMs();
				asks++;
				NackEntry whole;
				whole.frame_seq = key_seq;
				for(uint32_t i = 0; i < count; i++)
					whole.fragments.push_back(static_cast<uint16_t>(i));
				std::vector<uint8_t> nack;
				ByteWriter w(nack);
				WriteNack(w, { whole }, 0, kMaxPayload);
				g.Send(PacketType::Nack, nack);
			}
			if(joins % 2 == 0)
				g.Send(PacketType::Bye, { static_cast<uint8_t>(ByeReason::Quit) });
		}
		stop = true;
		video.join();
		std::printf("    %s: joined %d times, %zu KB sent, %zu KB again\n", relayed ? "through the relay" : "straight to the host",
			joins, c.first / 1000, c.again / 1000);
		CHECK(joins >= 4 && c.first > 0 && c.again > 0);
		// (what was still on its way when a guest left was sent as well, and is not counted here)
		CHECK(c.again <= c.Budget() * 5 / 4);
	}
}

TEST(net_a_guest_gets_a_picture_no_faster_than_the_apps_ask_for_it)
{
	const std::vector<uint8_t> avatar = AsJpeg(FakeImage(40000, 9), 256, 256);
	TestHost h(4, avatar);
	RawGuest g;
	g.hello.player_id = 0x7000;
	CHECK(g.Join(h.MakeInvite()));
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	std::vector<uint8_t> ask;
	ByteWriter w(ask);
	WriteBlobRequest(w, MakeBlobRef(avatar).hash, 3);
	int chunks = 0;
	const uint64_t start = NowMs();
	std::vector<uint8_t> payload;
	for(int i = 0; i < 3000; i++)
	{
		g.Send(PacketType::BlobRequest, ask);
		if(i % 50 == 49)
		{
			while(g.Receive(PacketType::BlobChunk, payload, 3))
				chunks++;
		}
	}
	while(g.Receive(PacketType::BlobChunk, payload, 100))
		chunks++;
	// Joining again makes it no more
	for(int join = 0; join < 10; join++)
	{
		RawGuest again;
		again.hello.player_id = g.hello.player_id;
		CHECK(again.Join(h.MakeInvite()));
		for(int i = 0; i < 400; i++)
		{
			again.Send(PacketType::BlobRequest, ask);
			if(i % 50 == 49)
			{
				while(again.Receive(PacketType::BlobChunk, payload, 3))
					chunks++;
			}
		}
	}
	const int seconds = static_cast<int>((NowMs() - start) / 1000) + 2;
	CHECK(chunks >= 400 && chunks <= 400 * seconds);
	// And a guest as ever has it soon
	TestGuest other(h.MakeInvite(), "Other");
	CHECK(other.Connect());
	CHECK(WaitFor([&] { return other.client->Avatar(MakeBlobRef(avatar).hash) != nullptr; }, 3000));
}

TEST(address_network)
{
	// Of an IPv4 address all of it, however it is written; of an IPv6 one what a connection gets
	Address a;
	CHECK(ParseAddress("203.0.113.7", 9410, a) && a.Network() == "203.0.113.7");
	CHECK(ParseAddress("::ffff:203.0.113.7", 1, a) && a.Network() == "203.0.113.7");
	CHECK(ParseAddress("2001:db8:1:2ab:3::4", 9410, a) && a.Network() == "2001:db8:1:200::");
	CHECK(Address().Network().empty());
	CHECK(NetworkOf("203.0.113.7:54321") == "203.0.113.7");
	CHECK(NetworkOf("[2001:db8:1:2ab:3::4]:9410") == "2001:db8:1:200::");
	CHECK(NetworkOf("2001:db8:1:2cd:3::4:9410") == "2001:db8:1:200::"); // as a browser's address is written
	CHECK(NetworkOf("").empty());
}

TEST(net_waiting_at_the_door_has_a_limit)
{
	auto t = std::make_unique<WebTestHost>(4, JoinPolicy::Ask);
	uint64_t next_peer = 1;
	// Somebody in a browser at this address knocks once; `player` tells them apart
	auto knock = [&](const std::string &address, uint64_t player) {
		const uint64_t peer = next_peer++;
		{
			std::lock_guard<std::mutex> lock(t->web->mutex);
			t->web->addresses[peer] = address;
		}
		t->Join(peer, "P" + std::to_string(player), player);
	};
	auto waiting = [&] {
		std::set<std::string> names;
		for(const PendingGuest &p : t->h->host->Pending())
			names.insert(p.name);
		return names;
	};
	auto notices = [&] {
		std::lock_guard<std::mutex> lock(t->h->mutex);
		return t->h->knocks;
	};

	// One friend knocks, then hundreds from one address: four of those wait beside them
	knock("198.51.100.1:1000", 1);
	CHECK(WaitFor([&] { return notices().size() == 1; }, 1000));
	CHECK(notices()[0] == std::make_pair(std::string("P1"), size_t(0)));
	for(uint64_t i = 0; i < 300; i++)
		knock("203.0.113.5:" + std::to_string(2000 + i), 1000 + i);
	CHECK(t->h->host->Pending().size() == 1 + kMaxKnocksPerNetwork);
	CHECK(waiting().count("P1") == 1 && waiting().count("P1000") == 1);
	// The app hears of all of them in one word, and the notice names one for many
	SleepMs(600);
	CHECK(t->h->pending_changes <= 3);
	CHECK(notices().size() == 1);
	CHECK(t->h->Logged("asks to join") <= 2);
	CHECK(WaitFor([&] { return notices().size() == 2; }, 4000));
	CHECK(notices()[1] == std::make_pair(std::string("P1000"), kMaxKnocksPerNetwork - 1));

	// The room is full of others, four from each network; one from elsewhere takes a place of those
	t->h->host->SetSecret(GenerateSecret()); // everybody at the door goes
	CHECK(t->h->host->Pending().empty());
	t = std::make_unique<WebTestHost>(4, JoinPolicy::Ask);
	for(uint64_t i = 0; i < 100; i++)
		knock("192.0.2." + std::to_string(i % 10) + ":1", 5000 + i);
	CHECK(t->h->host->Pending().size() == kMaxKnocks);
	knock("198.51.100.1:1000", 1);
	CHECK(t->h->host->Pending().size() == kMaxKnocks);
	CHECK(waiting().count("P1") == 1);

	// As many as fit, each from elsewhere: who goes on knocking keeps the place, and one more waits
	// outside until somebody has stopped
	t = std::make_unique<WebTestHost>(4, JoinPolicy::Ask);
	auto all_knock = [&](uint64_t from) {
		for(uint64_t i = from; i < kMaxKnocks; i++)
			knock("192.0.2." + std::to_string(i) + ":1", 7000 + i);
	};
	all_knock(0);
	CHECK(t->h->host->Pending().size() == kMaxKnocks);
	const uint64_t start = NowMs();
	while(NowMs() - start < kKnockQuietMs / 2)
	{
		knock("198.51.100.9:1", 9999);
		all_knock(0);
		SleepMs(100);
	}
	CHECK(waiting().count("P9999") == 0 && t->h->host->Pending().size() == kMaxKnocks);
	const uint64_t alone = NowMs(); // the first of them has given up
	while(waiting().count("P9999") == 0 && NowMs() - alone < 6000)
	{
		knock("198.51.100.9:1", 9999);
		all_knock(1);
		SleepMs(100);
	}
	CHECK(waiting().count("P9999") == 1 && waiting().count("P7000") == 0);
	CHECK(t->h->host->Pending().size() == kMaxKnocks);
	// Let in all the same
	for(const PendingGuest &p : t->h->host->Pending())
	{
		if(p.name == "P9999")
			t->h->host->Admit(p.id, true);
	}
	knock("198.51.100.9:1", 9999);
	CHECK(WaitFor([&] { return t->h->host->Guests().size() == 1; }, 2000));
}

TEST(net_relay_guests_on_their_way_in_leave_room_for_others)
{
	// Many Hellos with the invite of one session, whose host asks first: the relay keeps a few of them,
	// and the guests of another session find room
	TestRelay r(false, [](RelayConfig &c) { c.max_peers = 8; });
	auto asking = HostWithRelay(r, 4, [](HostConfig &c) { c.join_policy = JoinPolicy::Ask; });
	auto open = HostWithRelay(r);
	const Invite invite = r.InviteFor(*asking);
	std::vector<Address> addrs;
	UdpSocket s;
	CHECK(Resolve("127.0.0.1", invite.port, addrs, nullptr) && s.OpenFor(addrs[0], nullptr));
	for(uint32_t i = 0; i < 60; i++)
	{
		HelloPayload hello;
		RandomBytes(hello.guest_nonce.data(), hello.guest_nonce.size());
		hello.name = "Many";
		hello.player_id = 100 + i;
		std::vector<uint8_t> body, packet;
		ByteWriter w(body);
		WriteHello(w, hello);
		CHECK(SealHandshakePacket(DeriveHelloKey(invite.secret), PacketType::Hello, body.data(), body.size(), packet));
		s.SendTo(packet.data(), packet.size(), addrs[0]);
		if(i % 20 == 19)
			SleepMs(20);
	}
	CHECK(WaitFor([&] { return asking->host->Pending().size() == kMaxKnocksPerNetwork; }, 2000));
	TestGuest a(r.InviteFor(*open), "Ann"), b(r.InviteFor(*open), "Ben");
	CHECK(a.Connect() && b.Connect());
	CHECK(asking->host->Pending().size() == kMaxKnocksPerNetwork);
	// And one more at the first door, as soon as the others have stopped
	Knocker late(invite, "Late", 7);
	CHECK(WaitFor([&] {
		for(const PendingGuest &p : asking->host->Pending())
		{
			if(p.name == "Late")
				return true;
		}
		return false;
	}, 5000));
}

/**
 * A host at a relay, spoken by hand: it answers each Hello as `lets_in` says, at once or after `answer_ms`,
 * and keeps who came.
 */
struct HostByHand
{
	struct Answer
	{
		uint32_t peer = 0;
		bool in = false;
		uint64_t due_ms = 0;
	};
	Invite invite;
	std::function<bool(const HelloPayload &)> lets_in;
	std::atomic<int> answer_ms{0};
	std::mutex mutex;
	std::map<uint64_t, int> came; // Hellos by player id
	std::atomic<bool> up{false};

	HostByHand(TestRelay &r, std::function<bool(const HelloPayload &)> lets_in) : lets_in(std::move(lets_in))
	{
		invite.host = "127.0.0.1";
		invite.port = r.relay->Port();
		invite.secret = GenerateSecret();
		std::vector<Address> addrs;
		CHECK(Resolve("127.0.0.1", invite.port, addrs, nullptr) && s.OpenFor(addrs[0], nullptr));
		to = addrs[0];
		Key ephemeral{}, ephemeral_public{}, shared{};
		CHECK(MakeRelayKeyPair(ephemeral, ephemeral_public) && RelayAgree(ephemeral, r.relay->Identity(), shared));
		std::vector<uint8_t> body, packet;
		ByteWriter w(body);
		HandshakeNonce nonce{};
		RandomBytes(nonce.data(), nonce.size());
		w.Bytes(nonce.data(), nonce.size());
		w.U8(kRelayVersion);
		w.U8(kProtocolVersion);
		w.U64(7);
		w.Str8("");
		CHECK(SealRelayHello(DeriveRelayHelloKey(shared, ephemeral_public, r.relay->Identity()), ephemeral_public, body, packet));
		s.SendTo(packet.data(), packet.size(), to);
		uint8_t buf[2048];
		Address from;
		const int n = s.RecvFrom(buf, sizeof(buf), from, 2000);
		std::vector<uint8_t> welcome;
		CHECK(n > 0 && OpenPacket(DeriveRelayWelcomeKey(shared, ephemeral_public, r.relay->Identity()), buf, static_cast<size_t>(n), welcome));
		ByteReader wr(welcome.data(), welcome.size());
		HandshakeNonce relay_nonce{};
		wr.Bytes(nonce.data(), nonce.size());
		wr.Bytes(relay_nonce.data(), relay_nonce.size());
		id = wr.U32();
		keys = DeriveRelaySessionKeys(shared, nonce, relay_nonce);
		thread = std::thread([this] { Run(); });
		CHECK(WaitFor([&] { return up.load(); }, 2000));
	}
	~HostByHand()
	{
		stop = true;
		thread.join();
	}
	/** Stops sharing. */
	void End() { Send({ static_cast<uint8_t>(TrunkMessage::End) }); }
	/** Browsers with these ids may connect to the relay for this session. */
	void ExpectBrowsers(TestRelay &r, uint64_t first, uint64_t count)
	{
		for(uint64_t peer = first; peer < first + count; peer++)
		{
			WebOffer offer = SampleOffer();
			offer.peer_id = peer;
			std::string text;
			CHECK(SealWebOffer(invite.secret, offer, text));
			std::vector<uint8_t> m;
			ByteWriter w(m);
			w.U8(static_cast<uint8_t>(TrunkMessage::WebOffer));
			w.Str16(text);
			Send(m);
			if(peer % 16 == 15)
				SleepMs(5);
		}
		CHECK(WaitFor([&] {
			std::lock_guard<std::mutex> lock(r.web->mutex);
			return !r.web->offers.empty() && r.web->offers.back().peer_id == first + count - 1;
		}, 3000));
	}
	int Came(uint64_t player)
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto it = came.find(player);
		return it == came.end() ? 0 : it->second;
	}
	size_t Players()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return came.size();
	}

private:
	UdpSocket s;
	Address to;
	RelaySessionKeys keys;
	uint32_t id = 0;
	std::mutex send_mutex;
	uint64_t counter = 0;
	std::atomic<bool> stop{false};
	std::thread thread;

	void Send(const std::vector<uint8_t> &m)
	{
		std::lock_guard<std::mutex> lock(send_mutex);
		std::vector<uint8_t> packet;
		if(SealPacket(keys.host_to_relay, kRelayData, id, ++counter, m.data(), m.size(), packet, kTrunkMaxPayload))
			s.SendTo(packet.data(), packet.size(), to);
	}
	void Run()
	{
		uint64_t keepalive_ms = 0;
		std::deque<Answer> answers;
		uint8_t buf[2048];
		while(!stop)
		{
			const uint64_t now = NowMs();
			if(!keepalive_ms || now - keepalive_ms >= 500)
			{
				keepalive_ms = now;
				std::vector<uint8_t> m;
				ByteWriter w(m);
				w.U8(static_cast<uint8_t>(TrunkMessage::Keepalive));
				w.U32(1);
				w.Bytes(invite.secret.data(), invite.secret.size());
				Send(m);
			}
			while(!answers.empty() && now >= answers.front().due_ms)
			{
				Say(answers.front());
				answers.pop_front();
			}
			Address from;
			const int n = s.RecvFrom(buf, sizeof(buf), from, 2);
			std::vector<uint8_t> m;
			if(n <= 0 || !OpenPacket(keys.relay_to_host, buf, static_cast<size_t>(n), m, kTrunkMaxDatagram) || m.empty())
				continue;
			up = true;
			ByteReader r(m.data() + 1, m.size() - 1);
			if(m[0] != static_cast<uint8_t>(TrunkMessage::Hello))
				continue;
			Answer answer;
			answer.peer = r.U32();
			r.U8();
			r.Str8();
			r.U8();
			HelloPayload hello;
			if(!ReadHello(r, hello))
				continue;
			{
				std::lock_guard<std::mutex> lock(mutex);
				came[hello.player_id]++;
			}
			answer.in = lets_in(hello);
			answer.due_ms = NowMs() + static_cast<uint64_t>(answer_ms.load());
			answers.push_back(answer);
		}
	}
	void Say(const Answer &a)
	{
		std::vector<uint8_t> m;
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(a.in ? TrunkMessage::Welcome : TrunkMessage::Frame));
		w.U32(a.peer);
		w.U8(a.in ? 1 : static_cast<uint8_t>(PacketType::Waiting));
		if(a.in)
		{
			WelcomePayload welcome;
			welcome.slot = 1;
			welcome.host_name = "ByHand";
			WriteWelcome(w, welcome);
		}
		else
		{
			const uint8_t nonce[kHandshakeNonceSize] = { 0 };
			w.Bytes(nonce, sizeof(nonce));
		}
		Send(m);
	}
};

/** Browsers that knock at a relay, each from an address of its own unless told otherwise; the test sends their Hellos. */
struct BrowsersKnocking
{
	TestRelay &r;
	std::map<uint64_t, std::vector<uint8_t>> hello; // by connection

	explicit BrowsersKnocking(TestRelay &r) : r(r) {}
	void Knock(uint64_t peer, uint64_t player, const std::string &address, const std::string &ticket = std::string())
	{
		std::vector<uint8_t> &frame = hello[peer];
		if(frame.empty())
		{
			{
				std::lock_guard<std::mutex> lock(r.web->mutex);
				r.web->addresses[peer] = address;
			}
			HelloPayload h;
			RandomBytes(h.guest_nonce.data(), h.guest_nonce.size());
			h.name = "P" + std::to_string(player);
			h.player_id = player;
			h.ticket = ticket;
			frame = { static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
			ByteWriter w(frame);
			WriteHello(w, h);
		}
		r.FromBrowser(peer, frame);
	}
	bool In(uint64_t peer) { return !r.Sent(peer, PacketType::Welcome).empty(); }
	bool Waits(uint64_t peer) { return !r.Sent(peer, PacketType::Waiting).empty(); }
};

TEST(net_relay_a_full_door_keeps_out_nobody_the_host_lets_in)
{
	// Four of one network wait to be let in; from there too come a viewer the queue called, and a
	// player who was in before
	TestRelay r;
	auto h = HostWithRelay(r, 6, [](HostConfig &c) { c.join_policy = JoinPolicy::Ask; });
	const Invite invite = r.InviteFor(*h);
	h->host->SetQueueDoor(true);
	h->host->AddTicket("t-luna", TicketRights{}, 60000);
	{
		Knocker ann(invite, "Ann", 5);
		CHECK(WaitFor([&] { return h->host->Pending().size() == 1; }, 3000));
		for(const PendingGuest &p : h->host->Pending())
			h->host->Admit(p.id, true);
		CHECK(WaitFor([&] { return ann.done == 1; }, 3000));
	}
	std::vector<std::unique_ptr<Knocker>> waiting;
	for(uint64_t i = 0; i < kMaxKnocksPerNetwork; i++)
		waiting.push_back(std::make_unique<Knocker>(invite, "K" + std::to_string(i), 100 + i));
	CHECK(WaitFor([&] { return h->host->Pending().size() == kMaxKnocksPerNetwork; }, 3000));
	auto quick = [](ClientConfig &c) { c.admission_timeout_ms = 3000; };
	TestGuest luna(invite, "Luna", kWantAll, 3000, {}, 0x6161, 1500, [&](ClientConfig &c) { quick(c); c.ticket = "t-luna"; });
	CHECK(luna.Connect());
	TestGuest ann(invite, "Ann", kWantAll, 3000, {}, 5, 1500, quick);
	CHECK(ann.Connect());
	// The four wait as before, and one of them is let in
	CHECK(h->host->Pending().size() == kMaxKnocksPerNetwork);
	h->host->Admit(h->host->Pending()[0].id, true);
	CHECK(WaitFor([&] {
		return std::count_if(waiting.begin(), waiting.end(), [](const std::unique_ptr<Knocker> &k) { return k->done == 1; }) == 1;
	}, 3000));
}

TEST(net_relay_a_guest_on_its_way_in_keeps_to_its_first_hello)
{
	// Its ticket too: whether a host knows tickets shows by its answer to one
	TestRelay r;
	auto h = HostWithRelay(r, 6, [](HostConfig &c) { c.join_policy = JoinPolicy::Ask; });
	const Invite invite = r.InviteFor(*h);
	h->host->SetQueueDoor(true);
	std::vector<Address> to;
	UdpSocket s;
	CHECK(Resolve("127.0.0.1", invite.port, to, nullptr) && s.OpenFor(to[0], nullptr));
	auto say = [&](const HandshakeNonce &nonce, uint64_t player, const std::string &ticket) {
		HelloPayload hello;
		hello.guest_nonce = nonce;
		hello.name = "P" + std::to_string(player);
		hello.player_id = player;
		hello.ticket = ticket;
		std::vector<uint8_t> body, packet;
		ByteWriter w(body);
		WriteHello(w, hello);
		CHECK(SealHandshakePacket(DeriveHelloKey(invite.secret), PacketType::Hello, body.data(), body.size(), packet));
		s.SendTo(packet.data(), packet.size(), to[0]);
	};
	auto fresh = [] {
		HandshakeNonce nonce{};
		RandomBytes(nonce.data(), nonce.size());
		return nonce;
	};
	const HandshakeNonce first = fresh();
	say(first, 900, "t-over");
	say(first, 900, "");
	SleepMs(300);
	CHECK(h->host->Pending().empty());

	// The door full, a viewer whom the queue called does not stand in line with newcomers
	std::vector<std::unique_ptr<Knocker>> waiting;
	for(uint64_t i = 0; i < kMaxKnocksPerNetwork; i++)
		waiting.push_back(std::make_unique<Knocker>(invite, "K" + std::to_string(i), 100 + i));
	CHECK(WaitFor([&] { return h->host->Pending().size() == kMaxKnocksPerNetwork; }, 3000));
	h->host->AddTicket("t-luna", TicketRights{}, 60000);
	uint8_t buf[2048];
	Address from;
	while(s.RecvFrom(buf, sizeof(buf), from, 0) > 0) {}
	const HandshakeNonce luna = fresh();
	say(fresh(), 901, "");
	say(luna, 0x6161, "t-luna");
	PacketType answer = PacketType::Hello;
	for(const uint64_t start = NowMs(); answer == PacketType::Hello && NowMs() - start < 2000;)
	{
		const int n = s.RecvFrom(buf, sizeof(buf), from, 20);
		PacketHeader header;
		std::vector<uint8_t> payload;
		if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header)
			&& OpenPacket(DeriveWelcomeKey(invite.secret), buf, static_cast<size_t>(n), payload)
			&& payload.size() >= luna.size() && std::equal(luna.begin(), luna.end(), payload.begin()))
			answer = header.type;
	}
	CHECK(answer == PacketType::Welcome);
}

TEST(net_relay_asks_its_host_about_everybody_once)
{
	// It lets in whom it knows. More knock than may wait
	TestRelay r(true);
	const std::set<uint64_t> known = { 5, 6 };
	HostByHand h(r, [&](const HelloPayload &hello) { return known.count(hello.player_id) > 0 || hello.ticket == "t-luna"; });
	h.ExpectBrowsers(r, 1, 200);
	BrowsersKnocking web(r);
	const uint64_t many = kMaxKnocks + 20;
	auto all_knock = [&] {
		for(uint64_t i = 0; i < many; i++)
			web.Knock(1 + i, 1000 + i, "192.0.2." + std::to_string(i) + ":1");
	};
	const uint64_t start = NowMs();
	for(int round = 0; round < 30 || (h.Players() < many && round < 100); round++)
	{
		all_knock();
		SleepMs(100);
	}
	// It heard of each of them; from then on only those with a place knock there, the others here (and there
	// again every five seconds)
	CHECK(h.Players() == many);
	const int again = static_cast<int>((NowMs() - start) / 5000);
	size_t often = 0, once = 0;
	for(uint64_t i = 0; i < many; i++)
	{
		const int came = h.Came(1000 + i);
		often += came > 10;
		once += came >= 1 && came <= 1 + again;
		CHECK(web.Waits(1 + i));
	}
	std::printf("    %zu knock at the host, %zu came once\n", often, once);
	CHECK(often == kMaxKnocks && once == many - kMaxKnocks);
	// None of them lost its connection over that
	auto closed = [&] {
		std::lock_guard<std::mutex> lock(r.web->mutex);
		const std::set<uint64_t> peers(r.web->closed.begin(), r.web->closed.end());
		return static_cast<uint64_t>(std::count_if(peers.begin(), peers.end(), [&](uint64_t peer) { return peer <= many; }));
	};
	CHECK(closed() == 0);

	// Who the relay has not seen before but the host knows is in after a moment
	for(int tries = 0; tries < 10 && !web.In(100); tries++)
	{
		all_knock();
		web.Knock(100, 5, "198.51.100.1:1");
		SleepMs(100);
	}
	CHECK(web.In(100));

	// Then somebody knocks with a new Hello each time, from everywhere and all the time: the host hears of
	// few of those, and whom it lets in is in all the same
	h.answer_ms = 50;
	const size_t before = h.Players();
	std::atomic<bool> stop{false};
	std::thread flood([&] {
		std::vector<Address> to;
		UdpSocket s;
		CHECK(Resolve("127.0.0.1", h.invite.port, to, nullptr) && s.OpenFor(to[0], nullptr));
		BrowsersKnocking more(r);
		for(uint64_t i = 0; !stop; i++)
		{
			HelloPayload hello;
			RandomBytes(hello.guest_nonce.data(), hello.guest_nonce.size());
			hello.player_id = 100000 + i;
			std::vector<uint8_t> body, packet;
			ByteWriter w(body);
			WriteHello(w, hello);
			if(SealHandshakePacket(DeriveHelloKey(h.invite.secret), PacketType::Hello, body.data(), body.size(), packet))
				s.SendTo(packet.data(), packet.size(), to[0]);
			// Under one connection another player each time
			more.hello.clear();
			more.Knock(120 + i % 60, 500000 + i, "203.0.113." + std::to_string(i % 60) + ":1");
			SleepMs(1);
		}
	});
	SleepMs(1000);
	web.Knock(101, 6, "203.0.113.1:1", "t-luna");
	for(int tries = 0; tries < 8 && !web.In(101); tries++)
	{
		SleepMs(250);
		web.Knock(101, 6, "203.0.113.1:1", "t-luna");
	}
	CHECK(web.In(101));
	// Let in before, over a new connection
	for(int tries = 0; tries < 8 && !web.In(102); tries++)
	{
		web.Knock(102, 5, "203.0.113.2:1");
		SleepMs(250);
	}
	CHECK(web.In(102));
	SleepMs(1000);
	stop = true;
	flood.join();
	std::printf("    %zu of the flood came to the host\n", h.Players() - before);
	CHECK(h.Players() - before < 150);

	// Its host stops: everybody who knocked hears that, whether they had a place or not
	h.End();
	CHECK(WaitFor([&] { return closed() == many; }, 3000));
}

TEST(net_relay_with_a_full_door_lets_in_soon_whom_its_host_lets_in)
{
	// A household of six knocks. The relay has a place for four of them; one of the others is let in
	TestRelay r(true);
	std::atomic<bool> let_in{false};
	const uint64_t last = 6;
	HostByHand h(r, [&](const HelloPayload &hello) { return let_in && hello.player_id == last; });
	h.ExpectBrowsers(r, 1, last);
	BrowsersKnocking web(r);
	auto all_knock = [&] {
		for(uint64_t i = 1; i <= last; i++)
			web.Knock(i, i, "192.0.2.7:" + std::to_string(1000 + i));
	};
	// (sooner than HostConfig::pending_timeout_ms, after which it forgets who knocked)
	auto knock_until = [&](const std::function<bool()> &there) {
		for(const uint64_t start = NowMs(); !there() && NowMs() - start < 7000;)
		{
			all_knock();
			SleepMs(100);
		}
		return there();
	};
	CHECK(knock_until([&] { return h.Came(last) > 0; }));
	const int before = h.Came(last);
	SleepMs(100);
	CHECK(!web.In(last) && web.Waits(last));
	let_in = true;
	const uint64_t start = NowMs();
	CHECK(knock_until([&] { return web.In(last); }));
	std::printf("    in after %llu ms\n", static_cast<unsigned long long>(NowMs() - start));
	CHECK(h.Came(last) > before);
}

TEST(net_a_browser_gets_in_with_the_invite_its_connection_was_opened_with)
{
	// A viewer queue goes off, and the room has a new invite. The host asks nobody after that
	for(const bool relayed : { false, true })
	{
		std::unique_ptr<WebTestHost> own = relayed ? nullptr : std::make_unique<WebTestHost>(6);
		std::unique_ptr<TestRelay> r = relayed ? std::make_unique<TestRelay>(true) : nullptr;
		FakeMeetingPoint its_point;
		FakeMeetingPoint &point = relayed ? its_point : own->point;
		std::unique_ptr<TestHost> behind = !relayed ? nullptr : HostWithRelay(*r, 6, [&](HostConfig &c) {
			c.meet = TestMeet(point, {});
			c.web.enabled = true;
		});
		Host &host = relayed ? *behind->host : *own->h->host;
		Secret secret = relayed ? behind->config.secret : own->h->config.secret;
		const std::shared_ptr<FakeGateway::Shared> web = relayed ? r->web : own->web;
		CHECK(WaitFor([&] { return host.Reach().meet == MeetState::Ok && host.WebGuestsOn(); }, 4000));
		// Browsers leave their notes, and are connected
		auto connect = [&](const std::vector<uint64_t> &peers) {
			for(const uint64_t peer : peers)
			{
				WebOffer offer = SampleOffer();
				offer.peer_id = peer;
				std::string note;
				CHECK(SealWebOffer(secret, offer, note));
				HttpRequest request;
				request.url = "https://meet.test/psrpt_meet.php";
				request.body = MeetRequestBody(MeetRoomId(secret), peer, MeetRole::Guest, note);
				HttpResponse response;
				point.Post()(request, response, nullptr);
			}
			CHECK(WaitFor([&] {
				std::lock_guard<std::mutex> lock(web->mutex);
				return std::all_of(peers.begin(), peers.end(), [&](uint64_t peer) {
					return std::any_of(web->offers.begin(), web->offers.end(), [&](const WebOffer &o) { return o.peer_id == peer; });
				});
			}, 4000));
		};
		auto say = [&](uint64_t peer, const std::string &name, const std::string &ticket = std::string()) {
			HelloPayload hello;
			hello.guest_nonce[0] = static_cast<uint8_t>(peer);
			hello.name = name;
			hello.player_id = 0x9000 + peer;
			hello.ticket = ticket;
			std::vector<uint8_t> frame{ static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
			ByteWriter w(frame);
			WriteHello(w, hello);
			WebGateway::Callbacks cb;
			{
				std::lock_guard<std::mutex> lock(web->mutex);
				cb = web->callbacks;
			}
			cb.on_message(peer, frame.data(), frame.size());
		};
		auto got = [&](uint64_t peer, PacketType type) {
			std::vector<uint8_t> last;
			std::lock_guard<std::mutex> lock(web->mutex);
			for(const auto &frame : web->sent[peer])
			{
				if(!frame.empty() && frame[0] == static_cast<uint8_t>(type))
					last = frame;
			}
			return last;
		};
		auto closed = [&](uint64_t peer) {
			std::lock_guard<std::mutex> lock(web->mutex);
			return std::find(web->closed.begin(), web->closed.end(), peer) != web->closed.end();
		};
		auto names = [&] {
			std::string out;
			for(const GuestInfo &g : host.Guests())
				out += g.name + " ";
			return out;
		};
		auto slot_of = [&](const std::string &name) {
			for(const GuestInfo &g : host.Guests())
			{
				if(g.name == name)
					return g.slot;
			}
			return static_cast<uint8_t>(0);
		};

		// Kim and Lea are let in by hand, Luna is called, Stranger knocks, and somebody says nothing yet
		host.SetQueueDoor(true);
		host.AddTicket("t-luna", TicketRights{}, 60000);
		connect({ 1, 2, 3, 4, 5 });
		say(1, "Kim");
		say(2, "Lea");
		CHECK(WaitFor([&] { return host.Pending().size() == 2; }, 2000));
		for(const PendingGuest &p : host.Pending())
			host.Admit(p.id, true);
		say(1, "Kim");
		say(2, "Lea");
		say(3, "Luna", "t-luna");
		say(4, "Stranger");
		CHECK(WaitFor([&] { return host.Guests().size() == 3 && host.Pending().size() == 1; }, 2000));

		// Lea is removed, Luna's turn ends with the queue: they, too, came with the invite from before
		host.KickGuest(slot_of("Lea"), false);
		host.SetQueueDoor(false);
		secret = GenerateSecret();
		host.SetSecret(secret, NewKeyFor::GuestsInside);
		for(int i = 0; i < 8; i++)
		{
			say(2, "Lea");
			say(3, "Luna");
			say(4, "Stranger");
			say(5, "Silent");
			SleepMs(50);
		}
		CHECK(names() == "Kim ");
		CHECK(host.Pending().empty());
		// The page says so and does not go on waiting
		for(const uint64_t peer : { 4, 5 })
		{
			const std::vector<uint8_t> refused = got(peer, PacketType::Reject);
			CHECK(refused.size() == 2 + kHandshakeNonceSize && refused.back() == static_cast<uint8_t>(RejectReason::Refused));
			CHECK(WaitFor([&] { return closed(peer); }, 2000));
		}
		CHECK(WaitFor([&] { return closed(2) && closed(3); }, 2000));

		// Who is in stays and has the new invite, and with that one a browser is in at once
		CHECK(WaitFor([&] { return !got(1, PacketType::NewKey).empty(); }, 2000));
		CHECK(!closed(1));
		connect({ 6 });
		say(6, "Mia");
		CHECK(WaitFor([&] { return host.Guests().size() == 2; }, 2000));
		// Removed later, Kim comes back with that, not over this connection
		host.KickGuest(slot_of("Kim"), false);
		for(int i = 0; i < 8; i++)
		{
			say(1, "Kim");
			SleepMs(50);
		}
		CHECK(names() == "Mia " && host.Pending().empty());
		CHECK(WaitFor([&] { return closed(1); }, 2000));
		CHECK(!closed(6));
		connect({ 7 });
		say(7, "Kim");
		CHECK(WaitFor([&] { return host.Guests().size() == 2; }, 2000));

		// A connection that is turned away is closed once, however often it goes on saying Hello
		connect({ 8 });
		host.SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
		CHECK(WaitFor([&] { say(8, "Late"); SleepMs(10); return !got(8, PacketType::Reject).empty(); }, 2000));
		for(int i = 0; i < 50 && !closed(8); i++)
			say(8, "Late");
		CHECK(WaitFor([&] { return closed(8); }, 2000));
		SleepMs(500);
		std::lock_guard<std::mutex> lock(web->mutex);
		CHECK(std::count(web->closed.begin(), web->closed.end(), 8) == 1);
	}
}

/** A relay spoken by hand for one host: it passes on the Hellos the test tells it to, and keeps what the host answers. */
struct RelayByHand
{
	RelayLink link;
	std::atomic<uint8_t> flags{kTrunkWeb};
	/** It has the invite's key from the host, and says so. */
	std::atomic<bool> answers{true};

	RelayByHand()
	{
		CHECK(MakeRelayKeyPair(identity, link.identity));
		CHECK(s.Bind(0, nullptr));
		link.host = "127.0.0.1";
		link.port = s.LocalPort();
		thread = std::thread([this] { Run(); });
	}
	~RelayByHand()
	{
		stop = true;
		thread.join();
	}
	/** A guest whose connection to the relay has this number says Hello. */
	void Hello(uint32_t peer, const std::string &name, uint64_t player, bool browser = true)
	{
		HelloPayload hello;
		hello.guest_nonce[0] = static_cast<uint8_t>(peer);
		hello.name = name;
		hello.player_id = player;
		std::vector<uint8_t> m;
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(TrunkMessage::Hello));
		w.U32(peer);
		w.U8(browser ? 1 : 0);
		w.Str8("192.0.2." + std::to_string(peer) + ":1");
		w.U8(kProtocolVersion);
		WriteHello(w, hello);
		Send(m);
	}
	/** What the host last said to it: Welcome, Waiting or Reject; Hello for nothing. */
	PacketType Answer(uint32_t peer)
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto it = said.find(peer);
		return it == said.end() ? PacketType::Hello : it->second;
	}

private:
	UdpSocket s;
	Key identity{};
	std::mutex mutex;
	std::map<uint32_t, PacketType> said;
	Address host;
	RelaySessionKeys keys;
	uint32_t id = 0;
	uint64_t counter = 0;
	std::atomic<bool> stop{false};
	std::thread thread;

	void Send(const std::vector<uint8_t> &m)
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::vector<uint8_t> packet;
		if(SealPacket(keys.relay_to_host, kRelayData, id, ++counter, m.data(), m.size(), packet, kTrunkMaxPayload))
			s.SendTo(packet.data(), packet.size(), host);
	}
	void Welcome(const uint8_t *data, size_t size, const Address &from)
	{
		Key ephemeral{}, shared{};
		std::vector<uint8_t> payload, body, packet;
		if(!RelayHelloEphemeral(data, size, ephemeral) || !RelayAgree(identity, ephemeral, shared)
			|| !OpenRelayHello(DeriveRelayHelloKey(shared, ephemeral, link.identity), data, size, payload))
			return;
		ByteReader r(payload.data(), payload.size());
		HandshakeNonce nonce{}, own{};
		r.Bytes(nonce.data(), nonce.size());
		RandomBytes(own.data(), own.size());
		ByteWriter w(body);
		w.Bytes(nonce.data(), nonce.size());
		w.Bytes(own.data(), own.size());
		w.U32(77);
		w.U8(kRelayVersion);
		w.U8(kProtocolVersion);
		w.U8(flags);
		w.Str8("by hand");
		if(!SealHandshakePacket(DeriveRelayWelcomeKey(shared, ephemeral, link.identity), kRelayWelcome, body.data(), body.size(), packet))
			return;
		{
			std::lock_guard<std::mutex> lock(mutex);
			host = from;
			keys = DeriveRelaySessionKeys(shared, nonce, own);
			id = 77;
			counter = 0;
		}
		s.SendTo(packet.data(), packet.size(), from);
	}
	void Run()
	{
		uint8_t buf[2048];
		while(!stop)
		{
			Address from;
			const int n = s.RecvFrom(buf, sizeof(buf), from, 5);
			PacketHeader header;
			if(n <= 0 || !ParseHeader(buf, static_cast<size_t>(n), header))
				continue;
			if(header.type == kRelayHello)
			{
				Welcome(buf, static_cast<size_t>(n), from);
				continue;
			}
			std::vector<uint8_t> m;
			if(!id || !OpenPacket(keys.host_to_relay, buf, static_cast<size_t>(n), m, kTrunkMaxDatagram) || m.empty())
				continue;
			ByteReader r(m.data() + 1, m.size() - 1);
			const uint32_t first = r.U32(); // a keepalive's number, or the guest it is about
			const TrunkMessage type = static_cast<TrunkMessage>(m[0]);
			if(type == TrunkMessage::Keepalive && answers)
			{
				std::vector<uint8_t> ack;
				ByteWriter w(ack);
				w.U8(static_cast<uint8_t>(TrunkMessage::KeepaliveAck));
				w.U32(first);
				w.U16(0);
				w.U8(flags);
				Send(ack);
			}
			const PacketType about = type == TrunkMessage::Welcome ? PacketType::Welcome
				: type == TrunkMessage::Frame ? static_cast<PacketType>(r.U8()) : PacketType::Hello;
			if(about == PacketType::Welcome || about == PacketType::Waiting || about == PacketType::Reject)
			{
				std::lock_guard<std::mutex> lock(mutex);
				said[first] = about;
			}
		}
	}
};

TEST(net_relay_that_tells_browsers_not_apart_by_invite_has_them_knock_after_a_new_one)
{
	RelayByHand r;
	TestHost h(6, {}, [&](HostConfig &c) {
		c.relay = r.link;
		c.web.enabled = true;
	});
	CHECK(WaitFor([&] { return h.host->Reach().relay == RelayState::Ok && h.host->WebGuestsOn(); }, 3000));
	auto pending = [&] {
		std::set<std::string> out;
		for(const PendingGuest &p : h.host->Pending())
			out.insert(p.name);
		return out;
	};
	auto in = [&] {
		std::set<std::string> out;
		for(const GuestInfo &g : h.host->Guests())
			out.insert(g.name);
		return out;
	};
	using Names = std::set<std::string>;
	// An open door: nobody is asked about
	r.Hello(1, "Kim", 10);
	r.Hello(2, "Lea", 20);
	CHECK(WaitFor([&] { return in() == Names({ "Kim", "Lea" }); }, 2000));
	h.host->KickGuest(h.host->Guests()[1].slot, false);
	CHECK(in() == Names({ "Kim" }));

	// A new invite. What the relay let through before it had that one counts for nothing
	r.answers = false;
	SleepMs(50);
	h.host->SetSecret(GenerateSecret(), NewKeyFor::GuestsInside);
	for(int i = 0; i < 4; i++)
	{
		r.Hello(3, "Lea", 20);
		r.Hello(4, "New", 40);
		r.Hello(5, "App", 50, false);
		SleepMs(50);
	}
	CHECK(in() == Names({ "Kim" }) && pending().empty() && r.Answer(5) == PacketType::Hello);
	r.answers = true;
	auto say = [&] {
		r.Hello(3, "Lea", 20);
		r.Hello(4, "New", 40);
		r.Hello(5, "App", 50, false);
		SleepMs(50);
	};
	// Then browsers knock, whoever they say they are. The app named the new key to the relay
	CHECK(WaitFor([&] { say(); return pending() == Names({ "Lea", "New" }) && r.Answer(5) == PacketType::Welcome; }, 2000));
	CHECK(in() == Names({ "Kim" }));
	CHECK(r.Answer(3) == PacketType::Waiting && r.Answer(4) == PacketType::Waiting);
	// Kim was in and has the new invite: back at once
	r.Hello(6, "Kim", 10);
	CHECK(WaitFor([&] { return r.Answer(6) == PacketType::Welcome; }, 2000));
	// Let in by hand, and only so: another door that asks nobody does not let in who waits here
	auto admit = [&](const std::string &name) {
		for(const PendingGuest &p : h.host->Pending())
		{
			if(p.name == name)
				h.host->Admit(p.id, true);
		}
	};
	admit("Lea");
	CHECK(WaitFor([&] { say(); return in() == Names({ "Kim", "Lea" }); }, 2000));
	for(const JoinPolicy policy : { JoinPolicy::WatchFirst, JoinPolicy::Ask, JoinPolicy::Open })
	{
		h.host->SetJoinPolicy(policy);
		for(int i = 0; i < 4; i++)
			say();
		CHECK(in() == Names({ "Kim", "Lea" }) && pending() == Names({ "New" }));
	}
	admit("New");
	CHECK(WaitFor([&] { say(); return in() == Names({ "Kim", "Lea", "New" }); }, 2000));

	// A relay that does tell them apart: a browser is in at once
	r.flags = kTrunkWeb | kTrunkWebByInvite;
	CHECK(WaitFor([&] { r.Hello(7, "Mia", 70); SleepMs(50); return r.Answer(7) == PacketType::Welcome; }, 5000));
}

TEST(net_every_packet_of_a_burst_is_handled)
{
	// More packets wait than one round takes in (64 at the host and the relay, 256 at a guest):
	// each is handled, none is read and dropped. Voice frames, which nobody sends again; the thread
	// stands in a callback until all of them wait.
	const int burst = 200, burst_guest = 300;
	const uint8_t frame[40] = { 7 };
	auto say = [&](RawGuest &g, uint32_t seq) {
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U32(seq);
		w.Bytes(frame, sizeof(frame));
		g.Send(PacketType::VoiceUp, payload);
	};
	auto heard = [](TestHost &h) {
		std::lock_guard<std::mutex> lock(h.mutex);
		return static_cast<int>(h.voice.size());
	};

	// The host
	{
		TestHost h;
		RawGuest g;
		CHECK(g.Join(h.MakeInvite()));
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		{
			std::lock_guard<std::mutex> lock(h.mutex);
			say(g, 1); // its thread waits for the lock in on_voice
			SleepMs(100);
			for(int i = 0; i < burst; i++)
				say(g, 2 + static_cast<uint32_t>(i));
			SleepMs(50);
		}
		CHECK(WaitFor([&] { return heard(h) == burst + 1; }, 3000));
		CHECK(heard(h) == burst + 1);
	}
	// The relay
	{
		TestRelay r;
		auto h = HostWithRelay(r);
		RawGuest g;
		CHECK(g.Join(r.InviteFor(*h)));
		CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
		std::unique_ptr<TestHost> other;
		{
			std::lock_guard<std::mutex> lock(r.mutex);
			// Its thread waits for the lock in on_log, where it tells of a second host
			other = std::make_unique<TestHost>(4, std::vector<uint8_t>(), [&](HostConfig &c) { c.relay = r.Link(); });
			CHECK(WaitFor([&] { return r.relay->Status().sessions == 2; }, 3000));
			SleepMs(50);
			for(int i = 0; i < burst; i++)
				say(g, 1 + static_cast<uint32_t>(i));
			SleepMs(50);
		}
		CHECK(WaitFor([&] { return heard(*h) == burst; }, 3000));
		CHECK(heard(*h) == burst);
	}
	// A guest
	{
		TestHost h;
		TestGuest g(h.MakeInvite(), "Friend", kWantAll | kWantVoice);
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
		{
			std::lock_guard<std::mutex> lock(g.mutex);
			h.host->PushVoice(frame, sizeof(frame));
			SleepMs(100);
			for(int i = 0; i < burst_guest; i++)
				h.host->PushVoice(frame, sizeof(frame));
			SleepMs(50);
		}
		CHECK(WaitFor([&] { return g.VoiceCount() == static_cast<size_t>(burst_guest) + 1; }, 3000));
		CHECK(g.VoiceCount() == static_cast<size_t>(burst_guest) + 1);
	}
}

TEST(net_friend_proof_of_another_connection_counts_for_nothing)
{
	// Somebody with the invite (it can read every guest's packets, as all keys come from the invite)
	// sends a friend's proof made on another connection as its own: the host does not take it.
	// And the ask it gets tells it nothing of who the host is.
	fc::Identity host_id, friend_one;
	CHECK(fc::MakeIdentity(host_id) && fc::MakeIdentity(friend_one));
	TestHost h;
	h.host->SetFriendCheck(&host_id);
	RawGuest m;
	CHECK(m.Join(h.MakeInvite()));
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	const uint8_t slot = m.welcome.slot;
	std::vector<uint8_t> ask;
	CHECK(m.Receive(PacketType::FriendAsk, ask, 1000));
	CHECK(ask.size() == fc::kFriendAskSize);
	CHECK(!Contains(ask, host_id.fp) && !Contains(ask, host_id.iks.pub) && !Contains(ask, host_id.ikd.pub));

	// The friend's real proof, from the friend's own connection to this host (its challenge, its Hello)
	fc::Bytes elsewhere_ask, elsewhere_proof;
	const auto friend_nonce = Random16();
	CHECK(fc::MakeFriendAsk(host_id, Random16(), friend_nonce, elsewhere_ask));
	CHECK(fc::AnswerFriendAsk(friend_one, { KnownAs(host_id) }, friend_nonce, elsewhere_ask, elsewhere_proof));
	for(int i = 0; i < 3; i++)
	{
		m.Send(PacketType::FriendProof, elsewhere_proof);
		SleepMs(300);
	}
	CHECK(!Proven(h, slot));
	{
		std::lock_guard<std::mutex> lock(h.mutex);
		CHECK(h.friends_proven.empty());
	}
	// It is asked again, for as long as it has not proved anything
	std::vector<uint8_t> again;
	CHECK(m.Receive(PacketType::FriendAsk, again, 2500));
	CHECK(again == ask);
}

TEST(net_friend_proves_itself_through_the_relay)
{
	// Behind a relay the guest's connection is the relay's (its own conn_id and host nonce); the
	// proof is bound to the host's challenge and the guest's Hello, which come through unchanged
	fc::Identity host_id, friend_one;
	CHECK(fc::MakeIdentity(host_id) && fc::MakeIdentity(friend_one));
	TestRelay r;
	auto hp = HostWithRelay(r);
	TestHost &h = *hp;
	h.host->SetFriendCheck(&host_id);
	TestGuest a(r.InviteFor(h), "Friend", 0, 3000, {}, 0, 1500, WithFriends(friend_one, { host_id }));
	CHECK(a.Connect());
	std::array<uint8_t, 16> fp{};
	CHECK(WaitFor([&] { return Proven(h, a.client->Welcome().slot, &fp); }, 3000));
	CHECK(fp == friend_one.fp);
}

TEST(room_codes)
{
	Secret secret{}, other{};
	secret.fill(5);
	other.fill(6);
	// Twelve digits from the secret: the same every time, another for another invite
	const std::string code = RoomCode(secret);
	CHECK(code.size() == 12 && code.find_first_not_of("0123456789") == std::string::npos);
	CHECK(code == RoomCode(secret) && code != RoomCode(other));
	// Not the friend code of the same bytes, and another alias than a friend code with the same digits
	fc::Id16 same{};
	std::memcpy(same.data(), secret.data(), 16);
	CHECK(code != fc::FriendCode(same));
	const fc::CodeAlias alias = RoomCodeAlias(code, 1000);
	CHECK(alias.id != fc::FriendCodeAlias(code, 1000).id);
	// The invite and the link for browsers, sealed under the alias, open with the same code only
	const std::string invite = "psrpt://-/" + SecretToString(secret) + "?meet=example.org/meet.php";
	const std::string web = "https://example.org/#" + SecretToString(secret) + "?n=Alice";
	fc::Bytes data;
	CHECK(SealRoomCode(alias, invite, web, data));
	std::string invite_out, web_out;
	CHECK(OpenRoomCode(RoomCodeAlias(code, 1000), data, invite_out, web_out) && invite_out == invite && web_out == web);
	CHECK(!OpenRoomCode(RoomCodeAlias(RoomCode(other), 1000), data, invite_out, web_out) && invite_out.empty());
	fc::CodeAlias moved = alias;
	moved.id[0] ^= 1;
	CHECK(!OpenRoomCode(moved, data, invite_out, web_out));
	data.back() ^= 1;
	CHECK(!OpenRoomCode(alias, data, invite_out, web_out));
	// The digits come from the invite's secret: worked out again, they fit this session's invite and link alone
	const std::string other_invite = "psrpt://-/" + SecretToString(other);
	CHECK(RoomCodeFits(code, invite) && RoomCodeFits(code, web) && RoomCodeFits(code, invite, web) && RoomCodeFits(code, invite, std::string()));
	CHECK(RoomCodeFits(code, "controltogether://203.0.113.7:9410/" + SecretToString(secret)));
	CHECK(RoomCodeFits(RoomCode(other), other_invite) && !RoomCodeFits(code, other_invite) && !RoomCodeFits(code, other_invite, web));
	CHECK(!RoomCodeFits(code, invite, "https://example.org/#" + SecretToString(other)));
	CHECK(!RoomCodeFits(code, std::string()) && !RoomCodeFits(code, "https://example.org/") && !RoomCodeFits(code, code));
	CHECK(!RoomCodeFits(fc::FormatFriendCode(code), invite)); // the twelve digits alone, as ParseFriendCode() gives them
	// Another session's invite kept under this code opens, and is told apart
	CHECK(SealRoomCode(alias, other_invite, std::string(), data) && OpenRoomCode(alias, data, invite_out, web_out));
	CHECK(invite_out == other_invite && !RoomCodeFits(code, invite_out, web_out));
	// Without a link for browsers, and what cannot be sealed
	CHECK(SealRoomCode(alias, invite, std::string(), data) && OpenRoomCode(alias, data, invite_out, web_out) && invite_out == invite && web_out.empty());
	CHECK(!SealRoomCode(alias, std::string(), web, data));
	CHECK(!SealRoomCode(alias, invite + "\nx", web, data));
	CHECK(!SealRoomCode(alias, invite, std::string(kRoomCodeMaxPlain, 'x'), data));
}

// ---------------------------------------------------------------- game computer (gamecomputer.h)

/** A game computer on the loopback interface, with its paired apps and PIN in memory. */
struct GcRig
{
	GameComputerServerConfig config;
	std::unique_ptr<GameComputerServer> server;
	std::mutex mutex;
	std::map<GameComputerId, GcPairedApp> apps;
	std::string pin;
	int tries = 0;
	int asked = 0;
	std::vector<std::vector<PadState>> pads;
	std::atomic<int> keyframes{0};
	std::vector<std::string> ended;
	std::vector<GcHello> requests;
	std::vector<uint8_t> mode_switches;
	struct DesktopSeen { KeyMouseState state; int wheel_y; bool gone; };
	std::vector<DesktopSeen> desktop;
	/** Accepts every request itself after this long; -1: the test does it. */
	int accept_after_ms = 0;
	std::vector<GameComputerTarget> targets;
	/** The bit rates the app asked for (kGcFeatureRate), as the encoder would take them. */
	std::vector<uint32_t> rates;
	/** What it says it can do in its status (GcStatus::features). */
	std::atomic<uint32_t> features{0};
	std::vector<std::vector<uint8_t>> kinds;
	struct Asked { uint32_t request; uint8_t what; uint32_t appid; };
	std::vector<Asked> power;
	std::vector<Asked> launches;
	/** What its encoders and its microphone can do (GcStatus::features), and whether its screen is in HDR. */
	uint32_t own_features = 0;
	bool hdr_picture = false;
	/** The codec it accepted the last session with, and whether the server took it. */
	VideoCodec accepted_codec = VideoCodec::H264;
	bool accepted = false;
	std::vector<std::vector<uint8_t>> mic;
	/** Pictures it started, as the service starts its capture: none for the controllers only (kGcFeaturePadsOnly). */
	std::atomic<int> captures{0};

	explicit GcRig(double loss = 0.0)
	{
		config.port = 0;
		config.info.id = RandomGameComputerId();
		config.info.name = "steamdeck";
		config.info.kind = "steamdeck";
		config.info.system = "linux";
		config.info.version = "0.8.0";
		config.simulated_loss = loss;
		config.find_app = [this](const GameComputerId &id, GcPairedApp &out) {
			std::lock_guard<std::mutex> lock(mutex);
			auto it = apps.find(id);
			if(it == apps.end())
				return false;
			out = it->second;
			return true;
		};
		config.open_pin = [this](const std::string &, bool &shown, uint32_t &seconds) {
			std::lock_guard<std::mutex> lock(mutex);
			asked++;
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
		config.list_targets = [this]() {
			std::lock_guard<std::mutex> lock(mutex);
			return targets;
		};
		config.on_session_request = [this](const GcPairedApp &, const GcHello &hello) {
			int after;
			{
				std::lock_guard<std::mutex> lock(mutex);
				requests.push_back(hello);
				after = accept_after_ms;
			}
			if(after < 0)
				return;
			// Like the service: the picture starts elsewhere (not for the controllers only), the answer
			// comes later
			uint32_t says;
			{
				std::lock_guard<std::mutex> lock(mutex);
				says = features | own_features;
			}
			const bool pads_only = GcPadsOnly(hello, says);
			if(!pads_only)
				captures++;
			std::thread([this, after, hello, pads_only]() {
				SleepMs(after);
				GcStatus s;
				s.title = pads_only ? "" : "Whole screen";
				s.game = "Celeste";
				s.pads = 4;
				s.features = features;
				AudioHeader a;
				if(!pads_only)
				{
					s.width = 1280;
					s.height = 800;
					s.fps = 60;
					s.encoder = "h264_test";
					a.valid = true;
					a.channels = 2;
					a.bits = 16;
					a.rate = 48000;
					a.frame_size = 480;
				}
				uint32_t own;
				bool hdr;
				{
					std::lock_guard<std::mutex> lock(mutex);
					own = own_features;
					hdr = hdr_picture;
				}
				s.features |= own;
				// As the service: the codec both can do
				const VideoCodec codec = ChooseGcCodec(hello.features, own, hdr);
				const bool ok = server->AcceptSession(s, a, codec);
				std::lock_guard<std::mutex> lock(mutex);
				accepted_codec = codec;
				accepted = ok;
			}).detach();
		};
		config.on_pads = [this](const std::vector<PadState> &p) {
			std::lock_guard<std::mutex> lock(mutex);
			pads.push_back(p);
		};
		config.on_keyframe_request = [this]() { keyframes++; };
		config.on_pad_kinds = [this](const std::vector<uint8_t> &k) {
			std::lock_guard<std::mutex> lock(mutex);
			kinds.push_back(k);
		};
		config.on_power = [this](uint32_t request, uint8_t action) {
			std::lock_guard<std::mutex> lock(mutex);
			power.push_back({ request, action, 0 });
		};
		config.on_launch = [this](uint32_t request, uint8_t op, uint32_t appid) {
			std::lock_guard<std::mutex> lock(mutex);
			launches.push_back({ request, op, appid });
		};
		config.on_mode_switch = [this](uint8_t mode) {
			std::lock_guard<std::mutex> lock(mutex);
			mode_switches.push_back(mode);
		};
		config.on_desktop = [this](const KeyMouseState &state, int wheel_y, int, bool gone) {
			std::lock_guard<std::mutex> lock(mutex);
			desktop.push_back({ state, wheel_y, gone });
		};
		config.on_session_end = [this](const std::string &why) {
			std::lock_guard<std::mutex> lock(mutex);
			ended.push_back(why);
		};
		config.on_rate = [this](uint32_t kbps, uint16_t) {
			std::lock_guard<std::mutex> lock(mutex);
			rates.push_back(kbps);
		};
		config.on_mic = [this](const uint8_t *data, size_t size) {
			std::lock_guard<std::mutex> lock(mutex);
			mic.emplace_back(data, data + size);
		};
		server.reset(new GameComputerServer(config));
		std::string error;
		CHECK(server->Start(&error));
	}

	/** A new server with the config as the test changed it (the apps stay paired). */
	void Restart()
	{
		server.reset(new GameComputerServer(config));
		std::string error;
		CHECK(server->Start(&error));
	}

	Address Where() const
	{
		Address a;
		ParseAddress("127.0.0.1", server->Port(), a);
		return a;
	}

	/** Pairs a new app, as the app does: ask for the PIN, then type it. */
	GcPairOutcome Pair(const GameComputerId &app_id, const std::string &name = "MacBook")
	{
		GcPinAsk ask = AskGameComputerForPin(Where(), app_id, name, 2000);
		CHECK(ask.answered);
		std::string shown;
		{
			std::lock_guard<std::mutex> lock(mutex);
			shown = pin;
		}
		return PairWithGameComputer(Where(), app_id, name, config.info.id, shown, 3000);
	}
};

/**
 * After the session ended (InSession() is false): the service was told so once, with `why` in
 * what it was told. The server tells it after letting go of its lock, so a moment after
 * InSession() turned false; waited for, not looked at once.
 */
static bool GcRigToldOfEnd(GcRig &rig, const std::string &why)
{
	if(!WaitFor([&]() {
			std::lock_guard<std::mutex> lock(rig.mutex);
			return !rig.ended.empty();
		}, 2000))
		return false;
	std::lock_guard<std::mutex> lock(rig.mutex);
	return rig.ended.size() == 1 && rig.ended[0].find(why) != std::string::npos;
}

TEST(gc_discovery_text_round_trip)
{
	CHECK(IsGameComputerSearch(reinterpret_cast<const uint8_t *>(GameComputerSearchText().data()), GameComputerSearchText().size()));
	// A PS5's search is not for us, and our answer is not a console's
	const std::string ps5 = "SRCH * HTTP/1.1\ndevice-discovery-protocol-version:00030010\n";
	CHECK(!IsGameComputerSearch(reinterpret_cast<const uint8_t *>(ps5.data()), ps5.size()));

	GameComputerInfo info;
	info.id = RandomGameComputerId();
	info.name = "Living room\nPC";
	info.kind = "tower";
	info.system = "windows";
	info.port = 9555;
	info.game = "Forza Horizon 5";
	info.busy = true;
	info.busy_with = "Nico's MacBook";
	info.version = "0.8.0";
	const std::string text = GameComputerInfoText(info);
	CHECK(text.find("host-type:GameComputer\n") != std::string::npos);
	GameComputerInfo back;
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(text.data()), text.size(), back));
	CHECK(back.id == info.id);
	CHECK(back.name == "Living room PC");
	CHECK(back.kind == "tower");
	CHECK(back.system == "windows");
	CHECK(back.port == 9555);
	CHECK(back.game == "Forza Horizon 5");
	CHECK(back.busy);
	CHECK(back.busy_with == "Nico's MacBook");
	CHECK(back.version == "0.8.0");
	// Says that it updates itself only when it does (0.8.1 on), and an answer without it is as before
	CHECK(text.find("host-update") == std::string::npos);
	CHECK(!back.updates);
	info.updates = true;
	const std::string updating = GameComputerInfoText(info);
	CHECK(updating.find("\nhost-update:1\n") != std::string::npos);
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(updating.data()), updating.size(), back));
	CHECK(back.updates && back.version == "0.8.0" && back.name == "Living room PC");
	// A line a later version may add is passed over, as 0.8.0 passes over host-update
	const std::string later = updating + "host-something-new:yes\nno colon here\n";
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(later.data()), later.size(), back));
	CHECK(back.updates && back.busy && back.id == info.id);

	// SteamOS's "steamdeck" from a game computer of before 0.9.7: named by its kind; a name of its own stays
	info.name = "steamdeck";
	info.kind = "steammachine";
	std::string steamos = GameComputerInfoText(info);
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(steamos.data()), steamos.size(), back));
	CHECK(back.name == "Steam Machine");
	info.kind = "steamdeck";
	steamos = GameComputerInfoText(info);
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(steamos.data()), steamos.size(), back));
	CHECK(back.name == "Steam Deck");
	info.name = "Wohnzimmer";
	steamos = GameComputerInfoText(info);
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(steamos.data()), steamos.size(), back));
	CHECK(back.name == "Wohnzimmer");

	// A console's answer (host-type PS5) is not a game computer
	const std::string console = "HTTP/1.1 200 Ok\nhost-id:" + GameComputerIdToString(info.id)
		+ "\nhost-type:PS5\nhost-name:PS5-123\ndevice-discovery-protocol-version:00030010\n";
	CHECK(!ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(console.data()), console.size(), back));
	// Without an id it is nothing
	const std::string no_id = "HTTP/1.1 200 Ok\nhost-type:GameComputer\ndevice-discovery-protocol-version:PSRPT-GC-1\n";
	CHECK(!ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(no_id.data()), no_id.size(), back));

	GameComputerId id{};
	CHECK(GameComputerIdFromString(GameComputerIdToString(info.id), id) && id == info.id);
	CHECK(!GameComputerIdFromString("xyz", id));
}

TEST(gc_finds_a_game_computer_by_its_address)
{
	GcRig rig;
	auto found = FindGameComputers({ rig.Where() }, 600);
	CHECK(found.size() == 1);
	if(found.size() == 1)
	{
		CHECK(found[0].id == rig.config.info.id);
		CHECK(found[0].name == "Steam Deck");
		CHECK(found[0].kind == "steamdeck");
		CHECK(found[0].port == rig.server->Port());
		CHECK(found[0].address == "127.0.0.1");
		CHECK(!found[0].busy);
	}
	rig.server->SetGame("Hades II");
	found = FindGameComputers({ rig.Where(), rig.Where() }, 400);
	CHECK(found.size() == 1 && found[0].game == "Hades II");
	// Nobody there: nothing, in about the time given
	Address nobody;
	ParseAddress("127.0.0.1", 9, nobody);
	const uint64_t start = NowMs();
	CHECK(FindGameComputers({ nobody }, 300).empty());
	CHECK(NowMs() - start < 1500);
}

TEST(gc_an_open_app_answers_the_search)
{
	// The answer of an app open on a computer that is no game computer (0.8.1)
	GameComputerInfo info;
	info.id = RandomGameComputerId();
	info.name = "steammachine";
	info.kind = "steammachine";
	info.system = "linux";
	info.version = "0.8.1";
	info.open_app = true;
	const std::string text = GameComputerInfoText(info);
	CHECK(text.find("host-type:App\n") != std::string::npos);
	// Apps of 0.8.0 take only host-type:GameComputer, so they pass over it
	CHECK(text.find("host-type:GameComputer") == std::string::npos);
	GameComputerInfo back;
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(text.data()), text.size(), back));
	CHECK(back.open_app && back.id == info.id && back.name == "steammachine" && back.version == "0.8.1");
	// A game computer's answer is no open app's
	info.open_app = false;
	const std::string gc = GameComputerInfoText(info);
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(gc.data()), gc.size(), back) && !back.open_app);

	// The yield is no search, and a search no yield
	const std::string yield = GameComputerYieldText();
	CHECK(IsGameComputerYield(reinterpret_cast<const uint8_t *>(yield.data()), yield.size()));
	CHECK(!IsGameComputerSearch(reinterpret_cast<const uint8_t *>(yield.data()), yield.size()));
	CHECK(!IsGameComputerYield(reinterpret_cast<const uint8_t *>(GameComputerSearchText().data()), GameComputerSearchText().size()));
	Address a;
	CHECK(ParseAddress("127.0.0.1", 1, a) && IsLoopbackAddress(a));
	CHECK(ParseAddress("::1", 1, a) && IsLoopbackAddress(a));
	CHECK(ParseAddress("192.168.1.20", 1, a) && !IsLoopbackAddress(a));
	CHECK(ParseAddress("::2", 1, a) && !IsLoopbackAddress(a));

	// Found like a game computer, marked as an open app
	OpenAppAnswerer answerer;
	std::atomic<int> yielded{0};
	answerer.on_yield = [&]() { yielded++; };
	std::string error;
	CHECK(answerer.Start(info, 0, &error));
	const uint16_t port = answerer.Port();
	Address where;
	CHECK(ParseAddress("127.0.0.1", port, where));
	auto found = FindGameComputers({ where }, 600);
	CHECK(found.size() == 1);
	if(found.size() == 1)
		CHECK(found[0].open_app && found[0].id == info.id && found[0].port == port && found[0].address == "127.0.0.1");
	// controltogether-host of this computer asks for the port: given up at once, and nothing answers any more
	CHECK(AskOpenAppForPort(port, 1500));
	CHECK(WaitFor([&] { return yielded == 1; }, 1000));
	CHECK(!answerer.Running());
	UdpSocket taken;
	CHECK(taken.Bind(port, &error));
	CHECK(FindGameComputers({ where }, 300).empty());
	// While controltogether-host holds it, the app cannot take it
	OpenAppAnswerer late;
	CHECK(!late.Start(info, port, &error));
	taken.Close();

	// A game computer that starts on the port of an open app gets it
	OpenAppAnswerer open;
	CHECK(open.Start(info, 0, &error));
	GameComputerServerConfig config;
	config.port = open.Port();
	config.info = info;
	config.info.open_app = false;
	GameComputerServer server(config);
	CHECK(server.Start(&error));
	CHECK(server.Port() == config.port);
	CHECK(WaitFor([&] { return !open.Running(); }, 1000));
	CHECK(!open.Start(info, config.port, &error));
	server.Stop();
}

TEST(gc_pin_and_cpace)
{
	for(int i = 0; i < 50; i++)
	{
		const std::string pin = RandomGameComputerPin();
		CHECK(ValidGameComputerPin(pin));
	}
	CHECK(!ValidGameComputerPin("1234567"));
	CHECK(!ValidGameComputerPin("1234567a"));

	// Elligator 2 gives points of the curve: u^3 + A u^2 + u is a square (Euler's criterion)
	BN_CTX *ctx = BN_CTX_new();
	BIGNUM *p = BN_new(), *u = BN_new(), *g = BN_new(), *t = BN_new(), *e = BN_new();
	BN_set_word(p, 1);
	BN_lshift(p, p, 255);
	BN_sub_word(p, 19);
	BN_copy(e, p);
	BN_sub_word(e, 1);
	BN_rshift1(e, e);
	std::mt19937 rng(5);
	int squares = 0;
	std::set<std::string> outputs;
	for(int i = 0; i < 40; i++)
	{
		uint8_t in[32];
		for(uint8_t &b : in)
			b = static_cast<uint8_t>(rng());
		Key out{};
		CHECK(GcElligator2(in, out));
		outputs.insert(std::string(out.begin(), out.end()));
		BN_lebin2bn(out.data(), 32, u);
		CHECK(BN_cmp(u, p) < 0);
		// g = u^3 + 486662 u^2 + u
		BN_mod_sqr(t, u, p, ctx);
		BN_copy(g, u);
		BN_add_word(g, 486662);
		BN_mod_mul(g, g, t, p, ctx);
		BN_mod_add(g, g, u, p, ctx);
		BN_mod_exp(t, g, e, p, ctx);
		if(BN_is_one(t) || BN_is_zero(t))
			squares++;
	}
	CHECK(squares == 40);
	CHECK(outputs.size() == 40);
	BN_free(p);
	BN_free(u);
	BN_free(g);
	BN_free(t);
	BN_free(e);
	BN_CTX_free(ctx);

	// Both sides agree with the same PIN, and not with another
	std::array<uint8_t, 16> sid{};
	RandomBytes(sid.data(), sid.size());
	const GameComputerId app = RandomGameComputerId(), host = RandomGameComputerId();
	GcPake a, b, c;
	CHECK(a.Start("12345678", sid, app, host));
	CHECK(b.Start("12345678", sid, app, host));
	CHECK(c.Start("12345679", sid, app, host));
	CHECK(a.generator == b.generator);
	CHECK(a.generator != c.generator);
	Key ka{}, kb{}, kc{};
	CHECK(a.Finish(b.own_public, ka));
	CHECK(b.Finish(a.own_public, kb));
	CHECK(ka == kb);
	CHECK(c.Finish(a.own_public, kc));
	CHECK(kc != ka);
	const GcPairKeys keys_a = DeriveGcPairKeys(ka, sid, app, host, a.own_public, b.own_public);
	const GcPairKeys keys_b = DeriveGcPairKeys(kb, sid, app, host, a.own_public, b.own_public);
	CHECK(keys_a.pair == keys_b.pair);
	CHECK(GcProof(keys_a, "gc") == GcProof(keys_b, "gc"));
	CHECK(GcProof(keys_a, "gc") != GcProof(keys_a, "app"));
	// A value of small order is refused
	Key zero{};
	Key shared{};
	CHECK(!a.Finish(zero, shared));
}

TEST(gc_pairs_with_the_pin_it_shows)
{
	GcRig rig;
	const GameComputerId app = RandomGameComputerId();
	// No PIN up yet: refused
	GcPairOutcome early = PairWithGameComputer(rig.Where(), app, "MacBook", rig.config.info.id, "12345678", 2000);
	CHECK(early.result == GcPairResult::NoPin);

	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	CHECK(paired.host_id == rig.config.info.id);
	CHECK(paired.name == "Steam Deck");
	CHECK(paired.kind == "steamdeck");
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.asked == 1);
		CHECK(rig.apps.count(app) == 1);
		CHECK(rig.apps[app].key == paired.key);
		CHECK(rig.apps[app].name == "MacBook");
		// The PIN is used up
		CHECK(rig.pin.empty());
	}
	// A second app pairs with a key of its own
	const GameComputerId other = RandomGameComputerId();
	GcPairOutcome second = rig.Pair(other, "Steam Deck");
	CHECK(second.result == GcPairResult::Paired);
	CHECK(second.key != paired.key);
}

TEST(gc_wrong_pin_pairs_nothing_and_uses_up_the_tries)
{
	GcRig rig;
	const GameComputerId app = RandomGameComputerId();
	GcPinAsk ask = AskGameComputerForPin(rig.Where(), app, "MacBook", 2000);
	CHECK(ask.answered && ask.shown && ask.seconds_left == 300);
	std::string pin;
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		pin = rig.pin;
	}
	std::string wrong = pin;
	wrong[0] = wrong[0] == '9' ? '0' : static_cast<char>(wrong[0] + 1);
	CHECK(PairWithGameComputer(rig.Where(), app, "MacBook", rig.config.info.id, wrong, 2000).result == GcPairResult::WrongPin);
	CHECK(PairWithGameComputer(rig.Where(), app, "MacBook", rig.config.info.id, wrong, 2000).result == GcPairResult::WrongPin);
	// The id it pairs with is part of it: another game computer's id does not pair, even with the right PIN
	CHECK(PairWithGameComputer(rig.Where(), app, "MacBook", RandomGameComputerId(), pin, 2000).result == GcPairResult::WrongPin);
	// Three tries were all it had
	CHECK(PairWithGameComputer(rig.Where(), app, "MacBook", rig.config.info.id, pin, 2000).result == GcPairResult::NoTriesLeft);
	std::lock_guard<std::mutex> lock(rig.mutex);
	CHECK(rig.apps.empty());
}

TEST(gc_pairs_with_addresses_of_ones_own_networks)
{
	auto home = [](const char *literal) {
		Address a;
		CHECK(ParseAddress(literal, 9413, a));
		return IsHomeAddress(a);
	};
	for(const char *a : { "127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.255.1", "192.168.178.20", "169.254.3.4", "100.64.0.1",
			"100.127.255.1", "::ffff:192.168.178.20", "::ffff:100.101.102.103", "::1", "fe80::1c2d:3e4f:5a6b:7c8d", "febf::1",
			"fd7a:115c:a1e0::1", "fc00::1" })
		CHECK(home(a));
	for(const char *a : { "9.9.9.9", "11.0.0.1", "172.15.0.1", "172.32.0.1", "192.169.0.1", "169.253.0.1", "100.63.255.1", "100.128.0.1",
			"198.51.100.7", "0.0.0.0", "::ffff:198.51.100.7", "::ffff:172.32.0.1", "2606:4700::1111", "fec0::1", "fe00::1", "::", "::2" })
		CHECK(!home(a));
	CHECK(!IsHomeAddress(Address()));

	Address a;
	CHECK(ParseAddress("192.168.178.20", 9413, a) && GcMayPairFrom(a));
	CHECK(ParseAddress("::1", 9413, a) && GcMayPairFrom(a));
	CHECK(ParseAddress("198.51.100.7", 9413, a) && !GcMayPairFrom(a));
	CHECK(ParseAddress("::ffff:198.51.100.7", 9413, a) && !GcMayPairFrom(a));
	CHECK(ParseAddress("2606:4700::1111", 9413, a) && !GcMayPairFrom(a));
	// This computer's own IPv6 network, where it has one
	const std::string own = GuessGlobalIPv6Address();
	if(!own.empty())
		CHECK(ParseAddress(own, 9413, a) && GcMayPairFrom(a));
}

TEST(gc_pairing_packets_are_looked_at_only_so_often)
{
	Address one, other, v6, neighbour, elsewhere;
	CHECK(ParseAddress("192.168.1.20", 1000, one) && ParseAddress("192.168.1.21", 1000, other));
	CHECK(ParseAddress("2606:4700:1:2::1", 1000, v6) && ParseAddress("2606:4700:1:2:3::9", 1000, neighbour));
	CHECK(ParseAddress("2606:4700:1:3::1", 1000, elsewhere));
	{
		GcPairGate gate;
		uint64_t now = 100000;
		for(int i = 0; i < 5; i++)
			CHECK(gate.Take(GcPairGate::Ask, one, now));
		CHECK(!gate.Take(GcPairGate::Ask, one, now));
		// Another port is the same sender, another address is not, and a try is not an ask
		Address port;
		CHECK(ParseAddress("192.168.1.20", 2000, port) && !gate.Take(GcPairGate::Ask, port, now));
		CHECK(gate.Take(GcPairGate::Ask, other, now) && gate.Take(GcPairGate::Start, one, now));
		// One more each second, and what was turned away does not count
		for(int i = 0; i < 50; i++)
			CHECK(!gate.Take(GcPairGate::Ask, one, now + 999));
		CHECK(gate.Take(GcPairGate::Ask, one, now + 1000) && !gate.Take(GcPairGate::Ask, one, now + 1000));
		// Quiet for a while: as at first
		now += 60000;
		for(int i = 0; i < 5; i++)
			CHECK(gate.Take(GcPairGate::Ask, one, now));
		CHECK(!gate.Take(GcPairGate::Ask, one, now));
		// An IPv6 network of the internet is one sender
		for(int i = 0; i < 5; i++)
			CHECK(gate.Take(GcPairGate::Start, i % 2 ? v6 : neighbour, now));
		CHECK(!gate.Take(GcPairGate::Start, v6, now) && !gate.Take(GcPairGate::Start, neighbour, now));
		CHECK(gate.Take(GcPairGate::Start, elsewhere, now));
	}
	{
		// Many senders together have a limit too: ten minutes of a thousand packets a second, each from
		// an address of its own
		GcPairGate gate;
		int taken = 0;
		for(uint32_t i = 0; i < 600000; i += 7)
		{
			const uint8_t bytes[4] = { 10, static_cast<uint8_t>(i >> 16), static_cast<uint8_t>(i >> 8), static_cast<uint8_t>(i) };
			taken += gate.Take(GcPairGate::Start, Address::FromBytes(bytes, 4, 1), 1000 + i) ? 1 : 0;
		}
		CHECK(taken > 1000 && taken <= 10 + 600000 / 500 + 1);
	}
	CHECK(GcWaitText(0) == "1 minute" && GcWaitText(60) == "1 minute" && GcWaitText(61) == "2 minutes");
	CHECK(GcWaitText(3600) == "60 minutes" && GcWaitText(20 * 3600 + 1) == "21 hours" && GcWaitText(0xffffffff) == "24 hours");
}

TEST(gc_says_how_long_a_new_pin_waits_after_too_many_wrong_ones)
{
	GcRig rig;
	rig.config.open_pin = [&](const std::string &, bool &shown, uint32_t &seconds) {
		std::lock_guard<std::mutex> lock(rig.mutex);
		rig.asked++;
		shown = false;
		seconds = 0;
	};
	rig.config.pin_wait = []() { return 290u; };
	rig.Restart();
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		rig.pin = "12345678"; // had its tries
	}
	const GameComputerId app = RandomGameComputerId();
	const GcPinAsk ask = AskGameComputerForPin(rig.Where(), app, "MacBook", 2000);
	CHECK(ask.answered && !ask.shown && ask.seconds_left == 0 && ask.wait_seconds == 290);
	const GcPairOutcome tried = PairWithGameComputer(rig.Where(), app, "MacBook", rig.config.info.id, "12345678", 2000);
	CHECK(tried.result == GcPairResult::NoTriesLeft && tried.wait_seconds == 290);

	// An older app reads the same as before: not on the screen, no seconds left
	UdpSocket socket;
	std::string error;
	CHECK(socket.OpenFor(rig.Where(), &error));
	std::vector<uint8_t> packet;
	ByteWriter w(packet);
	w.U8(static_cast<uint8_t>(GcPacket::PairAsk));
	w.U8(kGameComputerVersion);
	w.Bytes(app.data(), app.size());
	w.Str8("MacBook");
	socket.SendTo(packet.data(), packet.size(), rig.Where());
	uint8_t buf[256];
	Address from;
	const int n = socket.RecvFrom(buf, sizeof(buf), from, 2000);
	CHECK(n == 2 + 16 + 1 + 4 + 4);
	ByteReader r(buf, static_cast<size_t>(std::max(n, 0)));
	CHECK(r.U8() == static_cast<uint8_t>(GcPacket::PairWait) && r.U8() == kGameComputerVersion);
	r.Skip(16);
	CHECK(r.U8() == 0 && r.U32() == 0 && r.ok());

	// A PIN that is up has nothing to wait for, and says nothing about it
	rig.config.open_pin = [](const std::string &, bool &shown, uint32_t &seconds) {
		shown = true;
		seconds = 300;
	};
	rig.Restart();
	const GcPinAsk up = AskGameComputerForPin(rig.Where(), app, "MacBook", 2000);
	CHECK(up.answered && up.shown && up.seconds_left == 300 && up.wait_seconds == 0);
	socket.SendTo(packet.data(), packet.size(), rig.Where());
	CHECK(socket.RecvFrom(buf, sizeof(buf), from, 2000) == 2 + 16 + 1 + 4);
}

TEST(gc_pairing_packets_over_the_limit_cost_nothing)
{
	GcRig rig;
	std::atomic<int> tries{0};
	rig.config.take_pin_try = [&](const Address &, std::string &out, bool &) {
		tries++;
		out = "12345678";
		return true;
	};
	rig.Restart();
	const GameComputerId app = RandomGameComputerId();
	UdpSocket socket;
	std::string error;
	CHECK(socket.OpenFor(rig.Where(), &error));
	const uint64_t start = NowMs();
	for(int i = 0; i < 400; i++)
	{
		std::vector<uint8_t> packet;
		ByteWriter w(packet);
		w.U8(static_cast<uint8_t>(i % 2 ? GcPacket::PairAsk : GcPacket::PairStart));
		w.U8(kGameComputerVersion);
		if(!(i % 2))
		{
			std::array<uint8_t, 16> sid{};
			RandomBytes(sid.data(), sid.size());
			w.Bytes(sid.data(), sid.size());
		}
		w.Bytes(app.data(), app.size());
		if(!(i % 2))
		{
			Key value{};
			RandomBytes(value.data(), value.size());
			w.Bytes(value.data(), value.size());
		}
		w.Str8("MacBook");
		socket.SendTo(packet.data(), packet.size(), rig.Where());
		SleepMs(1);
	}
	CHECK(WaitFor([&]() { return tries >= 5; }, 2000));
	SleepMs(100);
	const int spent = static_cast<int>(ElapsedMs(NowMs(), start));
	CHECK(tries <= 5 + spent / 2000 + 1);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.asked >= 5 && rig.asked <= 5 + spent / 1000 + 1);
	}
	// An app that asks right after it is answered all the same: it asks again by itself
	CHECK(AskGameComputerForPin(rig.Where(), app, "MacBook", 3000).answered);
}

TEST(gc_answers_pairing_only_where_it_may)
{
	GcRig rig;
	const GameComputerId app = RandomGameComputerId();
	std::string pin;
	CHECK(AskGameComputerForPin(rig.Where(), app, "MacBook", 2000).answered);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		pin = rig.pin;
		CHECK(rig.asked == 1);
	}
	std::atomic<bool> may{false};
	std::atomic<int> logged{0};
	rig.config.may_pair = [&](const Address &from) { return may && IsLoopbackAddress(from); };
	rig.config.on_log = [&](const std::string &line) { logged += line.find("127.0.0.1") != std::string::npos ? 1 : 0; };
	rig.Restart();
	// Found as before, but no answer to pairing, not even with the PIN; the log says so once
	CHECK(FindGameComputers({ rig.Where() }, 300).size() == 1);
	CHECK(!AskGameComputerForPin(rig.Where(), app, "MacBook", 900).answered);
	CHECK(PairWithGameComputer(rig.Where(), app, "MacBook", rig.config.info.id, pin, 900).result == GcPairResult::NoAnswer);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.asked == 1 && rig.tries == 3 && rig.apps.empty());
	}
	CHECK(logged == 1);
	may = true;
	CHECK(rig.Pair(app).result == GcPairResult::Paired);
}

TEST(gc_lists_what_there_is_to_share)
{
	GcRig rig;
	for(int i = 0; i < 5; i++)
	{
		GameComputerTarget t;
		t.kind = i == 0 ? "screen" : "window";
		t.handle = 1000 + i;
		t.title = "Window " + std::to_string(i);
		t.app = "game.exe";
		t.width = 1920;
		t.height = 1080;
		t.game = i == 1;
		rig.targets.push_back(t);
	}
	const GameComputerId app = RandomGameComputerId();
	std::vector<GameComputerTarget> list;
	std::string error;
	// Not paired: nothing, and it says so
	CHECK(!ListGameComputerTargets(rig.Where(), app, Key{}, list, 1500, &error));
	CHECK(error == "not paired");
	GcPairOutcome paired = rig.Pair(app);
	CHECK(ListGameComputerTargets(rig.Where(), app, paired.key, list, 2000, &error));
	CHECK(list.size() == 5);
	if(list.size() == 5)
	{
		CHECK(list[0].kind == "screen" && list[0].handle == 1000);
		CHECK(list[1].game && list[1].title == "Window 1");
		CHECK(list[4].app == "game.exe" && list[4].width == 1920);
	}
	// Nothing to share is an answer too
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		rig.targets.clear();
	}
	CHECK(ListGameComputerTargets(rig.Where(), app, paired.key, list, 2000, &error));
	CHECK(list.empty());
}

TEST(gc_a_paired_app_asks_it_to_update)
{
	GcRig rig;
	std::atomic<int> asked{0};
	std::string asked_by;
	GcUpdateAnswer answer = GcUpdateAnswer::Cannot;
	std::string text;
	std::string error;
	const GameComputerId app = RandomGameComputerId();
	// Without the service's word: it cannot
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	CHECK(AskGameComputerToUpdate(rig.Where(), app, paired.key, answer, text, 2000, &error));
	CHECK(answer == GcUpdateAnswer::Cannot && !text.empty());

	// A service that updates itself (a new server, as the service makes one at its start)
	rig.server->Stop();
	rig.config.on_update_request = [&](const GcPairedApp &from, std::string &words) {
		asked++;
		{
			std::lock_guard<std::mutex> lock(rig.mutex);
			asked_by = from.name;
		}
		words = "once nobody plays";
		return GcUpdateAnswer::WillUpdate;
	};
	rig.server.reset(new GameComputerServer(rig.config));
	CHECK(rig.server->Start(&error));
	CHECK(AskGameComputerToUpdate(rig.Where(), app, paired.key, answer, text, 2000, &error));
	CHECK(answer == GcUpdateAnswer::WillUpdate && text == "once nobody plays");
	CHECK(asked >= 1);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(asked_by == "MacBook");
	}

	// Only a paired app: an unknown one hears that it is not paired, and nothing is asked
	const int before = asked;
	CHECK(!AskGameComputerToUpdate(rig.Where(), RandomGameComputerId(), paired.key, answer, text, 1500, &error));
	CHECK(error == "not paired");
	// A known app's id with a wrong key is no better
	Key wrong = paired.key;
	wrong[0] ^= 1;
	CHECK(!AskGameComputerToUpdate(rig.Where(), app, wrong, answer, text, 1500, &error));
	CHECK(error == "not paired");
	CHECK(asked == before);
	// A request in the clear, or one passed off as another kind of packet, is not even answered
	std::vector<uint8_t> payload;
	{
		ByteWriter w(payload);
		w.U8(kGameComputerVersion);
		HandshakeNonce nonce{};
		w.Bytes(nonce.data(), nonce.size());
	}
	std::vector<uint8_t> packet;
	CHECK(SealGcHandshake(GcPacket::TargetsAsk, app, DeriveGcHelloKey(paired.key), payload, packet));
	packet[0] = static_cast<uint8_t>(GcPacket::UpdateAsk);
	UdpSocket socket;
	CHECK(socket.OpenFor(rig.Where(), nullptr));
	socket.SendTo(packet.data(), packet.size(), rig.Where());
	uint8_t buf[2048];
	Address from;
	CHECK(socket.RecvFrom(buf, sizeof(buf), from, 400) <= 0);
	CHECK(asked == before);

	// A packet it does not know is left unanswered, as 0.8.0 leaves an UpdateAsk: nothing else changes
	GcRig old_one;
	GcPairOutcome old_pair = old_one.Pair(app);
	CHECK(old_pair.result == GcPairResult::Paired);
	std::vector<uint8_t> unknown;
	CHECK(SealGcHandshake(static_cast<GcPacket>(0x9F), app, DeriveGcHelloKey(old_pair.key), payload, unknown));
	UdpSocket other;
	CHECK(other.OpenFor(old_one.Where(), nullptr));
	other.SendTo(unknown.data(), unknown.size(), old_one.Where());
	CHECK(other.RecvFrom(buf, sizeof(buf), from, 400) <= 0);
	// And it still answers what it knows
	std::vector<GameComputerTarget> list;
	CHECK(ListGameComputerTargets(old_one.Where(), app, old_pair.key, list, 2000, &error));
}

TEST(gc_search_answer_says_which_adapters_wake_it)
{
	GameComputerInfo info;
	info.id = RandomGameComputerId();
	info.name = "steamdeck";
	info.kind = "steammachine";
	info.system = "linux";
	info.version = "0.9.7";
	info.wake = { "aa:bb:cc:dd:ee:01", "not a mac", "AA-BB-CC-DD-EE-02", "00:00:00:00:00:00", "ff:ff:ff:ff:ff:ff",
		"aa:bb:cc:dd:ee:03", "aa:bb:cc:dd:ee:04", "aa:bb:cc:dd:ee:05" };
	const std::string text = GameComputerInfoText(info);
	GameComputerInfo back;
	CHECK(ParseGameComputerInfo(reinterpret_cast<const uint8_t *>(text.data()), text.size(), back));
	// The good ones, at most four, as they were written
	CHECK(back.wake.size() == kGameComputerMaxWake);
	CHECK(back.wake.size() == 4 && back.wake[0] == "aa:bb:cc:dd:ee:01" && back.wake[1] == "AA-BB-CC-DD-EE-02"
		&& back.wake[3] == "aa:bb:cc:dd:ee:04");
	CHECK(back.name == "Steam Machine" && back.kind == "steammachine");
	// One that says none: none
	info.wake.clear();
	const std::string none = GameComputerInfoText(info);
	CHECK(none.find("host-wake") == std::string::npos);
}

TEST(wake_on_lan_magic_packet_reaches_the_address_it_is_sent_to)
{
	std::array<uint8_t, 6> mac{};
	CHECK(ParseMacAddress("12:34:56:78:9a:bc", mac));
	CHECK(mac[0] == 0x12 && mac[5] == 0xbc);
	CHECK(!ParseMacAddress("12:34:56:78:9a", mac) && !ParseMacAddress("12:34:56:78:9a:bg", mac));
	CHECK(!ParseMacAddress("12345678:9a:bc", mac));
	const std::vector<uint8_t> packet = WakeOnLanPacket({ 1, 2, 3, 4, 5, 6 });
	CHECK(packet.size() == 102);
	CHECK(packet.size() == 102 && packet[0] == 0xff && packet[5] == 0xff && packet[6] == 1 && packet[11] == 6
		&& packet[96] == 1 && packet[101] == 6);
	// Sent to a socket on the loopback interface, as it would go to a broadcast address
	UdpSocket listener;
	std::string error;
	CHECK(listener.Bind(0, &error));
	Address to;
	CHECK(ParseAddress("127.0.0.1", listener.LocalPort(), to));
	CHECK(SendWakeOnLan({ "01:02:03:04:05:06", "bad" }, { to }) == 1);
	uint8_t buf[256];
	Address from;
	const int n = listener.RecvFrom(buf, sizeof(buf), from, 1000);
	CHECK(n == 102 && std::equal(packet.begin(), packet.end(), buf));
}

TEST(gc_hello_says_what_the_app_can_do_older_ones_say_nothing)
{
	GcHello h;
	h.app_name = "Alex's Mac";
	h.app_version = "1.0.0";
	h.height = 1440;
	h.fps = 120;
	h.pads = 2;
	h.take_over = true;
	h.features = kGcFeatureResume | kGcFeaturePadMotion | kGcFeatureHdr;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteGcHello(w, h);
	{
		ByteReader r(buf.data(), buf.size());
		GcHello back;
		CHECK(ReadGcHello(r, back));
		CHECK(back.height == 1440 && back.fps == 120 && back.pads == 2 && back.take_over);
		CHECK(back.features == (kGcFeatureResume | kGcFeaturePadMotion | kGcFeatureHdr));
	}
	{
		// An app before 1.0.0 ends with take_over: it can do none of them
		ByteReader r(buf.data(), buf.size() - 4);
		GcHello older;
		CHECK(ReadGcHello(r, older));
		CHECK(older.take_over && older.features == 0);
	}
}

TEST(gc_status_says_when_it_switches_modes_older_ones_do_not)
{
	// A game computer switching between Game Mode and Desktop Mode says so last in its status;
	// one before it sends nothing there, which reads as not switching
	GcStatus s;
	s.width = 1920;
	s.height = 1080;
	s.title = "Switching modes";
	s.rumble_left[3] = 7;
	s.switching = kGcSwitchingToGameMode;
	s.mode = kGcModeDesktop;
	s.steam_menu = 1;
	s.features = kGcFeatureParity | kGcFeatureMic;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteGcStatus(w, s);
	{
		ByteReader r(buf.data(), buf.size());
		GcStatus back;
		CHECK(ReadGcStatus(r, back));
		CHECK(back.switching == kGcSwitchingToGameMode && back.rumble_left[3] == 7 && back.width == 1920);
		CHECK(back.mode == kGcModeDesktop && back.steam_menu == 1);
		// Steam's screens came with remote desktop (0.9.8): it takes Desktop packets
		CHECK(back.takes_desktop);
		CHECK(back.features == (kGcFeatureParity | kGcFeatureMic));
	}
	// Game computers before 1.0.0 end with Steam's own screens: no features
	buf.resize(buf.size() - 4);
	{
		ByteReader r(buf.data(), buf.size());
		GcStatus older;
		CHECK(ReadGcStatus(r, older));
		CHECK(older.steam_menu == 1 && older.features == 0 && older.takes_desktop);
	}
	{
		// From 0.9.7: the mode, but nothing about Steam's own screens, nor remote desktop
		ByteReader r(buf.data(), buf.size() - 1);
		GcStatus older;
		CHECK(ReadGcStatus(r, older));
		CHECK(older.mode == kGcModeDesktop && older.steam_menu == 0);
		CHECK(!older.takes_desktop);
	}
	{
		// From before 0.9.7: switching, but no mode to switch from the app
		ByteReader r(buf.data(), buf.size() - 2);
		GcStatus older;
		CHECK(ReadGcStatus(r, older));
		CHECK(older.switching == kGcSwitchingToGameMode && older.mode == kGcModeNone);
	}
	{
		ByteReader r(buf.data(), buf.size() - 3);
		GcStatus old;
		CHECK(ReadGcStatus(r, old));
		CHECK(old.switching == kGcNotSwitching && old.mode == kGcModeNone && old.rumble_left[3] == 7);
	}
}

TEST(gc_session_app_asks_to_switch_modes)
{
	// The app asks for Desktop Mode: the game computer hears it once per ask; a wrong mode is not passed on
	GcRig rig;
	rig.accept_after_ms = 0;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	client.Start(GameComputerClientCallbacks());
	client.SwitchMode(kGcModeDesktop);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return rig.mode_switches.size() >= 3;
	}, 2000));
	client.SwitchMode(7);
	SleepMs(200);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.mode_switches.size() == 3);
		for(uint8_t m : rig.mode_switches)
			CHECK(m == kGcModeDesktop);
	}
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
}

TEST(gc_session_remote_desktop)
{
	// Remote desktop on a game computer: each state once (it comes twice), the wheel as steps, letting go
	GcRig rig;
	rig.accept_after_ms = 0;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	client.Start(GameComputerClientCallbacks());
	KeyMouseState s;
	s.x = 100;
	s.y = 65535;
	s.buttons = kMouseLeft;
	s.keys = { 0x04 };
	s.wheel_y = 240;
	client.SetDesktop(s, false);
	s.wheel_y = 360;
	client.SetDesktop(s, false);
	client.SetDesktop(KeyMouseState(), true);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return rig.desktop.size() >= 3;
	}, 2000));
	SleepMs(150);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.desktop.size() == 3);
		CHECK(rig.desktop[0].state.absolute && rig.desktop[0].state.x == 100 && rig.desktop[0].state.y == 65535);
		CHECK(rig.desktop[0].state.buttons == kMouseLeft && rig.desktop[0].state.keys == std::vector<uint8_t>{ 0x04 });
		CHECK(rig.desktop[1].wheel_y == 120 && !rig.desktop[1].gone);
		CHECK(rig.desktop[2].gone);
	}
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
}

TEST(desktop_pointer_host_at_once_guests_after_a_rest)
{
	// One pointer: whoever uses it keeps it; a guest gets it once it rests half a second, the
	// host's own at once; what the one before held is let go of
	std::vector<std::string> out;
	DesktopPointer::Out o;
	o.apply = [&](const KeyMouseState &s, int wheel_y, int) {
		out.push_back("apply " + std::to_string(s.x) + " " + std::to_string(wheel_y));
	};
	o.let_go = [&]() { out.push_back("let go"); };
	DesktopPointer p(o);
	KeyMouseState a, b, h;
	a.x = 1;
	b.x = 2;
	h.x = 9;
	CHECK(p.Owner() == kDesktopNobody);
	CHECK(p.Update(3, a, 0, 0, 1000));
	CHECK(p.Owner() == 3);
	// Another guest, while guest 3 is at it: dropped
	CHECK(!p.Update(4, b, 0, 0, 1000 + kDesktopRestMs - 1));
	// Guest 3 rested long enough: guest 4 gets it, guest 3's keys go first
	CHECK(p.Update(4, b, 0, 0, 1000 + kDesktopRestMs));
	CHECK(p.Owner() == 4);
	// The host's own takes it at once
	CHECK(p.Update(kDesktopHost, h, 120, 0, 1600));
	CHECK(p.Owner() == kDesktopHost);
	// ... and keeps it while it uses it: a guest waits for its rest
	CHECK(!p.Update(4, b, 0, 0, 1601));
	CHECK(!p.Update(3, a, 0, 0, 1600 + kDesktopRestMs - 1));
	CHECK(p.Update(kDesktopHost, h, 0, 0, 2000));
	CHECK(!p.Update(3, a, 0, 0, 2000 + kDesktopRestMs - 1));
	// Somebody who does not have it stops: nothing happens
	CHECK(!p.Leave(3));
	// The host switches it off: everything is let go of, and the next guest has it at once
	CHECK(p.Leave(kDesktopHost));
	CHECK(p.Owner() == kDesktopNobody);
	CHECK(!p.Leave(kDesktopHost));
	CHECK(p.Update(3, a, 0, 0, 2001));
	CHECK(p.Owner() == 3);
	const std::vector<std::string> want = {
		"apply 1 0",
		"let go", "apply 2 0",
		"let go", "apply 9 120",
		"apply 9 0",
		"let go",
		"apply 1 0",
	};
	CHECK(out == want);
	// Its output gone (the game computer's session ended): nobody, and not a word to it
	p.Reset();
	CHECK(p.Owner() == kDesktopNobody);
	CHECK(out.size() == want.size());
}

TEST(gc_session_host_controls_its_game_computer)
{
	// The host's own mouse and keyboard on its game computer (Control the game computer): Desktop
	// packets like a guest's, the pointer the host's at once over a guest's; off lets go of it all
	GcRig rig;
	rig.accept_after_ms = 0;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	// A game computer of now says it takes remote desktop
	CHECK(client.Welcome().status.takes_desktop);
	client.Start(GameComputerClientCallbacks());
	DesktopPointer::Out o;
	o.apply = [&](const KeyMouseState &s, int wheel_y, int wheel_x) { client.MoveDesktop(s, wheel_y, wheel_x); };
	o.let_go = [&]() { client.LetGoDesktop(); };
	DesktopPointer pointer(o);
	auto seen = [&](size_t n) {
		return WaitFor([&]() {
			std::lock_guard<std::mutex> lock(rig.mutex);
			return rig.desktop.size() >= n;
		}, 2000);
	};

	// A guest the host lets holds A over the top left and scrolls
	KeyMouseState guest;
	guest.absolute = true;
	guest.x = 100;
	guest.y = 200;
	guest.keys = { 0x04 };
	CHECK(pointer.Update(5, guest, 0, 0, 1000));
	CHECK(pointer.Update(5, guest, 240, 0, 1010));
	CHECK(seen(2));
	// The host's own, 50 ms later: its at once, the guest's A let go of first
	KeyMouseState own;
	own.absolute = true;
	own.x = 32768;
	own.y = 40000;
	own.buttons = kMouseLeft;
	own.keys = { 0xE3 }; // the left Windows key or Command
	CHECK(pointer.Update(kDesktopHost, own, 0, 0, 1060));
	CHECK(pointer.Owner() == kDesktopHost);
	// The guest goes on: dropped while the host uses the pointer
	guest.x = 101;
	CHECK(!pointer.Update(5, guest, 0, 0, 1100));
	// The host's wheel, one notch down
	own.buttons = 0;
	CHECK(pointer.Update(kDesktopHost, own, -120, 0, 1200));
	CHECK(!pointer.Update(5, guest, 0, 0, 1200 + kDesktopRestMs - 1));
	// The host switches Control the game computer off: everything let go of
	CHECK(pointer.Leave(kDesktopHost));
	// The guest has it at once again, and its first step does not scroll
	CHECK(pointer.Update(5, guest, 0, 0, 1300));
	CHECK(seen(7));
	SleepMs(150);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.desktop.size() == 7);
		if(rig.desktop.size() == 7)
		{
			const auto &d = rig.desktop;
			CHECK(!d[0].gone && d[0].state.x == 100 && d[0].state.keys == std::vector<uint8_t>{ 0x04 });
			CHECK(!d[1].gone && d[1].wheel_y == 240);
			CHECK(d[2].gone && d[2].wheel_y == 0);
			CHECK(!d[3].gone && d[3].state.absolute && d[3].state.x == 32768 && d[3].state.y == 40000);
			CHECK(d[3].state.buttons == kMouseLeft && d[3].state.keys == std::vector<uint8_t>{ 0xE3 } && d[3].wheel_y == 0);
			CHECK(!d[4].gone && d[4].wheel_y == -120 && d[4].state.buttons == 0);
			CHECK(d[5].gone && d[5].wheel_y == 0);
			// No step out of nowhere after letting go (the totals stayed)
			CHECK(!d[6].gone && d[6].state.x == 101 && d[6].wheel_y == 0);
		}
	}
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
}

TEST(gc_session_handshake)
{
	GcRig rig;
	rig.accept_after_ms = 300;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);

	// Not paired: told so in the clear
	{
		GameComputerClientConfig c;
		c.address = rig.Where();
		c.app_id = RandomGameComputerId();
		c.pair_key = paired.key;
		GameComputerClient stranger(c);
		std::string error;
		GcRejectReason reason{};
		CHECK(!stranger.Connect(&error, &reason));
		CHECK(reason == GcRejectReason::NotPaired);
	}
	// Paired, but with a key that is not the one it keeps: not paired either
	{
		GameComputerClientConfig c;
		c.address = rig.Where();
		c.app_id = app;
		RandomBytes(c.pair_key.data(), c.pair_key.size());
		GameComputerClient wrong_key(c);
		std::string error;
		GcRejectReason reason{};
		CHECK(!wrong_key.Connect(&error, &reason));
		CHECK(reason == GcRejectReason::NotPaired);
	}

	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.app_name = "Nico's MacBook";
	c.hello.target.kind = "window";
	c.hello.target.title = "Celeste";
	c.hello.height = 720;
	c.hello.pads = 4;
	GameComputerClient client(c);
	bool waited = false;
	std::string error;
	CHECK(client.Connect(&error, nullptr, [&](uint8_t waiting_for) { waited = waiting_for == 0; }));
	CHECK(waited);
	CHECK(client.Welcome().status.width == 1280);
	CHECK(client.Welcome().status.game == "Celeste");
	CHECK(client.Welcome().audio.rate == 48000);
	CHECK(client.Welcome().id == rig.config.info.id);
	CHECK(client.Welcome().name == "Steam Deck");
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.requests.size() == 1);
		if(!rig.requests.empty())
		{
			CHECK(rig.requests[0].target.title == "Celeste");
			CHECK(rig.requests[0].height == 720);
			CHECK(rig.requests[0].pads == 4);
		}
	}
	CHECK(rig.server->InSession());
	CHECK(rig.server->SessionAppName() == "Nico's MacBook");
	// Searches say who plays on it
	auto found = FindGameComputers({ rig.Where() }, 400);
	CHECK(found.size() == 1 && found[0].busy && found[0].busy_with == "Nico's MacBook");

	// A second paired app is turned away: it says who plays
	const GameComputerId second_id = RandomGameComputerId();
	GcPairOutcome second_pair = rig.Pair(second_id, "Living room");
	CHECK(second_pair.result == GcPairResult::Paired);
	GameComputerClientConfig c2 = c;
	c2.app_id = second_id;
	c2.pair_key = second_pair.key;
	c2.hello.app_name = "Living room";
	{
		GameComputerClient busy(c2);
		GcRejectReason reason{};
		CHECK(!busy.Connect(&error, &reason));
		CHECK(reason == GcRejectReason::Busy);
		CHECK(error.find("Nico's MacBook") != std::string::npos);
	}
	// ... unless it takes over; the first one is told
	std::atomic<int> first_bye{-1};
	GameComputerClientCallbacks cb;
	cb.on_end = [&](GcEnd end, GcByeReason bye, const std::string &) {
		first_bye = end == GcEnd::Bye ? static_cast<int>(bye) : 100;
	};
	client.Start(cb);
	c2.hello.take_over = true;
	GameComputerClient taker(c2);
	CHECK(taker.Connect(&error));
	CHECK(WaitFor([&]() { return first_bye.load() >= 0; }, 3000));
	CHECK(first_bye.load() == static_cast<int>(GcByeReason::TakenOver));
	CHECK(rig.server->SessionAppName() == "Living room");
	client.Stop();
	taker.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));

	// Unpaired while playing: the session ends with that reason
	GameComputerClient again(c);
	CHECK(again.Connect(&error));
	std::atomic<int> bye{-1};
	cb.on_end = [&](GcEnd end, GcByeReason why, const std::string &) { bye = end == GcEnd::Bye ? static_cast<int>(why) : 100; };
	again.Start(cb);
	rig.server->Unpaired(app);
	CHECK(WaitFor([&]() { return bye.load() >= 0; }, 3000));
	CHECK(bye.load() == static_cast<int>(GcByeReason::Unpaired));
	again.Stop();
}

TEST(gc_session_start_tells_the_app_when_somebody_there_has_to_choose)
{
	// The desktop's screen sharing asks on the game computer's screen: the app hears it while it
	// waits, and the session starts once somebody there has chosen
	GcRig rig;
	rig.accept_after_ms = -1;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	GameComputerClient client(c);
	std::thread there([&rig]() {
		for(int i = 0; i < 200; i++)
		{
			{
				std::lock_guard<std::mutex> lock(rig.mutex);
				if(!rig.requests.empty())
					break;
			}
			SleepMs(10);
		}
		rig.server->SetWaitingFor(kGcSwitchingWaitsForChoice);
		SleepMs(1600); // the app asks again every second while it waits
		GcStatus s;
		s.width = 1920;
		s.height = 1080;
		s.fps = 60;
		s.title = "A window or a screen";
		AudioHeader a;
		rig.server->AcceptSession(s, a);
	});
	std::vector<uint8_t> heard;
	std::string error;
	const bool ok = client.Connect(&error, nullptr, [&](uint8_t waiting_for) { heard.push_back(waiting_for); });
	there.join();
	CHECK(ok);
	CHECK(heard.size() == 2);
	CHECK(heard.size() == 2 && heard[0] == 0 && heard[1] == kGcSwitchingWaitsForChoice);
	CHECK(client.Welcome().status.switching == 0);
	CHECK(client.Welcome().status.width == 1920);
	client.Stop();
	// Its thread tells the rig that the session ended: stopped while the rig is still whole
	rig.server->Stop();
}

TEST(gc_session_carries_picture_sound_and_four_controllers)
{
	// A tenth of what the game computer sends is lost: the picture still arrives whole, in order
	GcRig rig(0.1);
	rig.accept_after_ms = 0;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.pads = 4;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));

	std::mutex m;
	std::vector<AssembledFrame> frames;
	std::atomic<int> audio{0};
	GcStatus last_status;
	std::atomic<int> statuses{0};
	GameComputerClientCallbacks cb;
	cb.on_video = [&](const AssembledFrame &f) {
		std::lock_guard<std::mutex> lock(m);
		frames.push_back(f);
	};
	cb.on_audio = [&](const uint8_t *, size_t size) {
		if(size == 120)
			audio++;
	};
	cb.on_status = [&](const GcStatus &s) {
		std::lock_guard<std::mutex> lock(m);
		last_status = s;
		statuses++;
	};
	client.Start(cb);

	// An H.264 key frame (SPS, PPS, IDR) and delta frames, several fragments each
	auto frame = [](bool key, uint8_t fill, size_t size) {
		std::vector<uint8_t> f;
		if(key)
		{
			const uint8_t sps_pps[] = { 0, 0, 0, 1, 0x67, 1, 2, 3, 0, 0, 0, 1, 0x68, 4, 5 };
			f.insert(f.end(), sps_pps, sps_pps + sizeof(sps_pps));
		}
		const uint8_t start[] = { 0, 0, 0, 1, static_cast<uint8_t>(key ? 0x65 : 0x41) };
		f.insert(f.end(), start, start + sizeof(start));
		f.resize(size, fill);
		return f;
	};
	std::vector<std::vector<uint8_t>> sent;
	for(int i = 0; i < 30; i++)
	{
		sent.push_back(frame(i == 0, static_cast<uint8_t>(i), i == 0 ? 40000 : 3000 + 500 * i));
		rig.server->PushVideo(sent.back().data(), sent.back().size());
		uint8_t opus[120];
		std::memset(opus, i, sizeof(opus));
		rig.server->PushAudio(opus, sizeof(opus));
		SleepMs(16);
	}
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return frames.size() >= 30;
	}, 5000));
	{
		std::lock_guard<std::mutex> lock(m);
		CHECK(frames.size() == 30);
		bool same = frames.size() == 30;
		for(size_t i = 0; same && i < 30; i++)
			same = frames[i].data == sent[i] && frames[i].frame_seq == i + 1;
		CHECK(same);
		CHECK(!frames.empty() && frames[0].key);
	}
	// Sound is not sent again: most of it arrives
	CHECK(audio.load() >= 20);
	CHECK(rig.server->GetStats().retransmitted > 0);

	// Four players' controllers reach the game computer, the app's own first
	std::vector<PadState> pads(4);
	pads[0].buttons = kButtonCross;
	pads[1].left_x = -32768;
	pads[2].r2 = 255;
	pads[3].buttons = kButtonPs | kButtonOptions;
	client.SetPads(pads);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return !rig.pads.empty() && rig.pads.back().size() == 4 && rig.pads.back()[3].buttons == (kButtonPs | kButtonOptions);
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		const auto &got = rig.pads.back();
		CHECK(got.size() == 4 && got[0].buttons == kButtonCross && got[1].left_x == -32768 && got[2].r2 == 255);
	}
	// The game's rumble on player 3 reaches the app
	rig.server->SetRumble(2, 200, 40);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return last_status.rumble_left[2] == 200 && last_status.rumble_right[2] == 40;
	}, 3000));
	// A key frame asked for reaches it
	const int before = rig.keyframes.load();
	client.RequestKeyframe();
	CHECK(WaitFor([&]() { return rig.keyframes.load() > before; }, 2000));
	// The app leaves: the game computer knows at once, and tells its service
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	CHECK(GcRigToldOfEnd(rig, ""));
}

TEST(gc_codec_is_what_both_can_do)
{
	const uint32_t hevc = kGcFeatureHevc, av1 = kGcFeatureAv1, hdr = kGcFeatureHdr;
	// An app or a game computer before 1.0.0 says nothing: H.264, as always
	CHECK(ChooseGcCodec(0, hevc | av1 | hdr, true) == VideoCodec::H264);
	CHECK(ChooseGcCodec(hevc | av1 | hdr, 0, true) == VideoCodec::H264);
	// HEVC before AV1 where both have both
	CHECK(ChooseGcCodec(hevc | av1, hevc | av1, false) == VideoCodec::H265);
	CHECK(ChooseGcCodec(av1, hevc | av1, false) == VideoCodec::Av1);
	CHECK(ChooseGcCodec(hevc | av1, av1, false) == VideoCodec::Av1);
	CHECK(ChooseGcCodec(av1, hevc, false) == VideoCodec::H264);
	// HDR only where both can and the screen gives it
	CHECK(ChooseGcCodec(hevc | hdr, hevc | hdr, true) == VideoCodec::H265Hdr);
	CHECK(ChooseGcCodec(hevc | hdr, hevc | hdr, false) == VideoCodec::H265);
	CHECK(ChooseGcCodec(hevc, hevc | hdr, true) == VideoCodec::H265);
	CHECK(ChooseGcCodec(hevc | hdr, hevc, true) == VideoCodec::H265);
	CHECK(ChooseGcCodec(av1 | hdr, av1 | hdr, true) == VideoCodec::Av1Hdr);
	// No HDR in H.264
	CHECK(ChooseGcCodec(hdr, hdr, true) == VideoCodec::H264);
}

TEST(gc_welcome_says_the_codec_older_apps_read_h264)
{
	for(uint8_t c = 0; c <= static_cast<uint8_t>(VideoCodec::Av1Hdr); c++)
	{
		GcWelcome w;
		w.conn_id = 7;
		w.codec = static_cast<VideoCodec>(c);
		w.name = "Steam Machine";
		std::vector<uint8_t> buf;
		ByteWriter writer(buf);
		WriteGcWelcome(writer, w);
		ByteReader r(buf.data(), buf.size());
		GcWelcome back;
		CHECK(ReadGcWelcome(r, back));
		CHECK(back.codec == w.codec && back.conn_id == 7 && back.name == "Steam Machine");
		// The byte sits after the version, both nonces and the connection: 1 + 2 * 16 + 4. An app
		// before 1.0.0 reads it as H.265 if 1, else H.264 (it never asks for more than H.264)
		CHECK(buf[1 + 2 * kHandshakeNonceSize + 4] == c);
	}
	// Something unknown is not taken for a codec
	GcWelcome w;
	std::vector<uint8_t> buf;
	ByteWriter writer(buf);
	WriteGcWelcome(writer, w);
	buf[1 + 2 * kHandshakeNonceSize + 4] = 9;
	ByteReader r(buf.data(), buf.size());
	GcWelcome back;
	CHECK(ReadGcWelcome(r, back) && back.codec == VideoCodec::H264);
}

TEST(gc_hdr_meta_round_trip)
{
	GcHdrMeta m;
	// Display P3 at 1000 cd/m², as a Mac's screen
	m.primary_x = { 34000, 13250, 7500 };
	m.primary_y = { 16000, 34500, 3000 };
	m.white_x = 15635;
	m.white_y = 16450;
	m.max_luminance = 10000000;
	m.min_luminance = 50;
	m.max_cll = 1000;
	m.max_fall = 400;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteGcHdrMeta(w, m);
	CHECK(buf.size() == 28);
	ByteReader r(buf.data(), buf.size());
	GcHdrMeta back;
	CHECK(ReadGcHdrMeta(r, back) && back == m);
	// Cut short: no metadata
	ByteReader cut(buf.data(), buf.size() - 1);
	GcHdrMeta none;
	CHECK(!ReadGcHdrMeta(cut, none));
}

TEST(gc_av1_key_frames_are_known_by_their_sequence_header)
{
	// OBUs with their sizes: a temporal delimiter, a sequence header, a frame
	const uint8_t td[] = { 0x12, 0x00 };
	const uint8_t seq[] = { 0x0a, 0x03, 0x00, 0x00, 0x00 };
	const uint8_t frame[] = { 0x32, 0x04, 0x10, 0x20, 0x30, 0x40 };
	std::vector<uint8_t> key(td, td + sizeof(td));
	key.insert(key.end(), seq, seq + sizeof(seq));
	key.insert(key.end(), frame, frame + sizeof(frame));
	CHECK(ClassifyFrame(VideoCodec::Av1, key.data(), key.size()) == FrameKind::Key);
	CHECK(ClassifyFrame(VideoCodec::Av1Hdr, key.data(), key.size()) == FrameKind::Key);
	std::vector<uint8_t> delta(td, td + sizeof(td));
	delta.insert(delta.end(), frame, frame + sizeof(frame));
	CHECK(ClassifyFrame(VideoCodec::Av1, delta.data(), delta.size()) == FrameKind::Delta);
	std::vector<uint8_t> config(seq, seq + sizeof(seq));
	CHECK(ClassifyFrame(VideoCodec::Av1, config.data(), config.size()) == FrameKind::Config);
	// A last OBU without its size runs to the end; one whose size runs past the end stops there
	const uint8_t no_size[] = { 0x0a, 0x03, 0x00, 0x00, 0x00, 0x30, 0x10, 0x20 };
	CHECK(ClassifyFrame(VideoCodec::Av1, no_size, sizeof(no_size)) == FrameKind::Key);
	const uint8_t too_long[] = { 0x32, 0x7f, 0x10 };
	CHECK(ClassifyFrame(VideoCodec::Av1, too_long, sizeof(too_long)) == FrameKind::Delta);
	// H.264 and H.265 as before
	const uint8_t idr265[] = { 0, 0, 0, 1, 0x26, 0x01, 0xaa };
	CHECK(ClassifyFrame(VideoCodec::H265Hdr, idr265, sizeof(idr265)) == FrameKind::Key);
}

/** A session with the rig: the app says `features`; the codec it got. */
static VideoCodec GcSessionCodec(GcRig &rig, uint32_t features, bool *accepted)
{
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = features;
	GameComputerClient client(c);
	std::string error;
	const bool connected = client.Connect(&error);
	CHECK(connected);
	const VideoCodec got = client.Welcome().codec;
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	std::lock_guard<std::mutex> lock(rig.mutex);
	*accepted = rig.accepted;
	return got;
}

TEST(gc_session_codec_both_ways)
{
	GcRig rig;
	rig.accept_after_ms = 0;
	rig.own_features = kGcFeatureHevc | kGcFeatureAv1 | kGcFeatureHdr;
	rig.hdr_picture = true;
	bool accepted = false;
	// An app of 1.0.0 that decodes HEVC and shows HDR: HEVC in HDR
	CHECK(GcSessionCodec(rig, kGcFeatureHevc | kGcFeatureHdr, &accepted) == VideoCodec::H265Hdr && accepted);
	// One that wants AV1 alone
	CHECK(GcSessionCodec(rig, kGcFeatureAv1, &accepted) == VideoCodec::Av1 && accepted);
	// An app before 1.0.0 says nothing: H.264
	CHECK(GcSessionCodec(rig, 0, &accepted) == VideoCodec::H264 && accepted);
	// A game computer before 1.0.0 (its encoders say nothing): H.264 for the newest app
	rig.own_features = 0;
	CHECK(GcSessionCodec(rig, kGcFeatureHevc | kGcFeatureAv1 | kGcFeatureHdr, &accepted) == VideoCodec::H264 && accepted);
	rig.server->Stop();
}

TEST(gc_session_refuses_a_codec_the_app_did_not_ask_for)
{
	GcRig rig;
	rig.accept_after_ms = -1;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcFeatureHevc;
	c.first_answer_timeout_ms = 3000;
	c.connect_timeout_ms = 3000;
	GameComputerClient client(c);
	std::thread accept([&]() {
		CHECK(WaitFor([&]() {
			std::lock_guard<std::mutex> lock(rig.mutex);
			return !rig.requests.empty();
		}, 2000));
		AudioHeader a;
		GcStatus s;
		// AV1 and HDR were not asked for: refused; HEVC was
		CHECK(!rig.server->AcceptSession(s, a, VideoCodec::Av1));
		CHECK(!rig.server->AcceptSession(s, a, VideoCodec::H265Hdr));
		CHECK(rig.server->AcceptSession(s, a, VideoCodec::H265));
	});
	std::string error;
	CHECK(client.Connect(&error));
	accept.join();
	CHECK(client.Welcome().codec == VideoCodec::H265);
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
}

TEST(gc_session_hdr_meta_comes_before_each_key_frame)
{
	GcRig rig;
	rig.accept_after_ms = 0;
	rig.own_features = kGcFeatureHevc | kGcFeatureHdr;
	rig.hdr_picture = true;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcFeatureHevc | kGcFeatureHdr;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	CHECK(client.Welcome().codec == VideoCodec::H265Hdr);
	std::mutex m;
	// What arrives, in order: 'm' for metadata, 'k' a key frame, 'd' a delta frame
	std::string order;
	GcHdrMeta got;
	GameComputerClientCallbacks cb;
	cb.on_hdr_meta = [&](const GcHdrMeta &meta) {
		std::lock_guard<std::mutex> lock(m);
		got = meta;
		order += 'm';
	};
	cb.on_video = [&](const AssembledFrame &f) {
		std::lock_guard<std::mutex> lock(m);
		order += f.key ? 'k' : 'd';
	};
	client.Start(cb);
	GcHdrMeta meta;
	meta.primary_x = { 35400, 8500, 6550 };
	meta.primary_y = { 14600, 39850, 2300 };
	meta.white_x = 15635;
	meta.white_y = 16450;
	meta.max_luminance = 6000000;
	meta.min_luminance = 1;
	meta.max_cll = 600;
	rig.server->SetHdrMeta(&meta);
	// H.265: VPS, SPS, PPS and an IDR; then a trailing picture
	const std::vector<uint8_t> key = { 0, 0, 0, 1, 0x40, 0x01, 1, 0, 0, 0, 1, 0x42, 0x01, 2, 0, 0, 0, 1, 0x44, 0x01, 3,
		0, 0, 0, 1, 0x26, 0x01, 0xaf, 0x10 };
	const std::vector<uint8_t> delta = { 0, 0, 0, 1, 0x02, 0x01, 0xd0, 0x20 };
	for(int round = 0; round < 2; round++)
	{
		rig.server->PushVideo(key.data(), key.size());
		SleepMs(30);
		rig.server->PushVideo(delta.data(), delta.size());
		SleepMs(30);
	}
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return order.size() >= 6;
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(m);
		CHECK(order == "mkdmkd");
		CHECK(got == meta);
	}
	CHECK(rig.server->GetStats().hdr_meta_sent == 2);
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
}

TEST(gc_session_no_hdr_meta_without_hdr)
{
	// The app did not ask for HDR: the picture is SDR, and no metadata comes even if there is some
	GcRig rig;
	rig.accept_after_ms = 0;
	rig.own_features = kGcFeatureHevc | kGcFeatureHdr;
	rig.hdr_picture = true;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcFeatureHevc;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	CHECK(client.Welcome().codec == VideoCodec::H265);
	std::atomic<int> metas{0}, frames{0};
	GameComputerClientCallbacks cb;
	cb.on_hdr_meta = [&](const GcHdrMeta &) { metas++; };
	cb.on_video = [&](const AssembledFrame &) { frames++; };
	client.Start(cb);
	GcHdrMeta meta;
	meta.max_luminance = 10000000;
	rig.server->SetHdrMeta(&meta);
	const std::vector<uint8_t> key = { 0, 0, 0, 1, 0x26, 0x01, 0xaf, 0x10 };
	rig.server->PushVideo(key.data(), key.size());
	CHECK(WaitFor([&]() { return frames.load() >= 1; }, 2000));
	SleepMs(50);
	CHECK(metas.load() == 0 && rig.server->GetStats().hdr_meta_sent == 0);
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
}

/** Sends three microphone frames from an app that says `app_features` to a rig that says `own`; what arrived there. */
static size_t GcMicFrames(uint32_t app_features, uint32_t own, bool *takes)
{
	GcRig rig;
	rig.accept_after_ms = 0;
	rig.own_features = own;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = app_features;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	client.Start(GameComputerClientCallbacks());
	*takes = client.TakesMic();
	for(uint8_t i = 1; i <= 3; i++)
	{
		const uint8_t opus[] = { 0x78, i, i, i };
		client.SendMic(opus, sizeof(opus));
	}
	if(*takes)
	{
		CHECK(WaitFor([&]() {
			std::lock_guard<std::mutex> lock(rig.mutex);
			return rig.mic.size() >= 3;
		}, 2000));
	}
	SleepMs(100);
	size_t count;
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		count = rig.mic.size();
		for(size_t i = 0; i < rig.mic.size(); i++)
			CHECK(rig.mic[i].size() == 4 && rig.mic[i][0] == 0x78 && rig.mic[i][1] == i + 1);
	}
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	rig.server->Stop();
	return count;
}

TEST(gc_session_mic_flows_only_where_both_say_so)
{
	bool takes = false;
	CHECK(GcMicFrames(kGcFeatureMic, kGcFeatureMic, &takes) == 3 && takes);
	// A game computer without a microphone to play it into (or before 1.0.0)
	CHECK(GcMicFrames(kGcFeatureMic, 0, &takes) == 0 && !takes);
	// An app that did not say it (its packets would be ignored even if it sent some)
	CHECK(GcMicFrames(0, kGcFeatureMic, &takes) == 0 && !takes);
}

TEST(gc_a_quiet_app_ends_the_session)
{
	GcRig rig;
	rig.config.app_timeout_ms = 500;
	rig.server.reset(new GameComputerServer(rig.config));
	std::string error;
	CHECK(rig.server->Start(&error));
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	GameComputerClient client(c);
	CHECK(client.Connect(&error));
	// Connected but never started: nothing more comes from it
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 3000));
	CHECK(GcRigToldOfEnd(rig, "went quiet"));
}

// ---------------------------------------------------------------- the host's own link to its game computer (1.0.0)

/** What every GcFeature of this library's own a 1.0.0 app says. */
static const uint32_t kGcLinkFeatures = kGcFeatureResume | kGcFeatureParity | kGcFeatureRate | kGcFeatureStats;

/** An H.264 access unit for a game computer's picture: a key frame (SPS, PPS, IDR) or a delta frame. */
static std::vector<uint8_t> GcTestFrame(bool key, uint8_t fill, size_t size)
{
	std::vector<uint8_t> f;
	if(key)
	{
		const uint8_t sps_pps[] = { 0, 0, 0, 1, 0x67, 1, 2, 3, 0, 0, 0, 1, 0x68, 4, 5 };
		f.insert(f.end(), sps_pps, sps_pps + sizeof(sps_pps));
	}
	const uint8_t start[] = { 0, 0, 0, 1, static_cast<uint8_t>(key ? 0x65 : 0x41) };
	f.insert(f.end(), start, start + sizeof(start));
	f.resize(size, fill);
	return f;
}

TEST(gc_rate_and_stats_round_trip)
{
	GcRate rate;
	rate.kbps = 42000;
	rate.loss_permille = 37;
	rate.rtt_ms = 12;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteGcRate(w, rate);
	CHECK(buf.size() == 8);
	buf.push_back(0x55); // what a later version adds is not read
	{
		ByteReader r(buf.data(), buf.size());
		GcRate back;
		CHECK(ReadGcRate(r, back));
		CHECK(back.kbps == 42000 && back.loss_permille == 37 && back.rtt_ms == 12);
	}
	{
		ByteReader r(buf.data(), 5);
		GcRate cut;
		CHECK(!ReadGcRate(r, cut));
	}
	// More than all of it is lost: all of it
	buf[4] = 0x27;
	buf[5] = 0x10;
	{
		ByteReader r(buf.data(), buf.size());
		GcRate back;
		CHECK(ReadGcRate(r, back) && back.loss_permille == 1000);
	}

	GcStats st;
	st.target_kbps = 25000;
	st.sent_kbps = 26400;
	st.fps = 119;
	st.encode_us = 4100;
	st.frames = 123456;
	st.resent = 77;
	st.parity_group = 4;
	buf.clear();
	ByteWriter w2(buf);
	WriteGcStats(w2, st);
	buf.push_back(0x01);
	{
		ByteReader r(buf.data(), buf.size());
		GcStats back;
		CHECK(ReadGcStats(r, back));
		CHECK(back.target_kbps == 25000 && back.sent_kbps == 26400 && back.fps == 119 && back.encode_us == 4100);
		CHECK(back.frames == 123456 && back.resent == 77 && back.parity_group == 4);
	}
	{
		ByteReader r(buf.data(), 10);
		GcStats cut;
		CHECK(!ReadGcStats(r, cut));
	}

	CHECK(ClampGcKbps(0) == 0);
	CHECK(ClampGcKbps(1) == kGcMinKbps && ClampGcKbps(500) == 1000);
	CHECK(ClampGcKbps(150000) == kGcMaxKbps && ClampGcKbps(40000) == 40000);
	// The parity a receiver gets for what it loses: none, then more for more, without flapping
	CHECK(VideoParityGroupFor(0, 0) == 0 && VideoParityGroupFor(4, 0) == 0 && VideoParityGroupFor(4, 8) == 8);
	CHECK(VideoParityGroupFor(10, 0) == 8 && VideoParityGroupFor(40, 0) == 4 && VideoParityGroupFor(200, 0) == 3);
}

/** The rate control on a link that carries what it is given, minute by minute in an instant. */
struct GcRateRun
{
	GcRateControl control;
	uint64_t now = 100000;
	uint32_t highest = 0;
	uint32_t lowest = 0xffffffffu;
	/** Whether each decision gets a loss measured anew (a still picture: no). */
	bool loss_fresh = true;

	explicit GcRateRun(const GcRateControl::Config &config) : control(config) {}

	/** `ms` of play, a decision every 500 ms; the encoder sends `use` of the rate (1: all of it). */
	void Play(uint64_t ms, uint16_t loss = 0, uint32_t delay_ms = 0, uint32_t dropped = 0, double use = 1.0)
	{
		for(uint64_t t = 0; t < ms; t += 50)
		{
			now += 50;
			// A frame every 50 ms: it left the game computer at `now` on its clock (an offset of its own)
			control.OnFrame(static_cast<uint32_t>(now + 777777 - 20), now + delay_ms);
			if(t % 500 == 450)
			{
				GcRateControl::Sample sample;
				sample.loss_permille = loss;
				sample.loss_fresh = loss_fresh;
				sample.received_kbps = static_cast<uint32_t>(control.TargetKbps() * use);
				sample.frames_dropped = dropped;
				control.Tick(now, sample);
				highest = std::max(highest, control.TargetKbps());
				lowest = std::min(lowest, control.TargetKbps());
			}
		}
	}
};

TEST(gc_rate_control_grows_on_a_clean_link_and_stays_within_bounds)
{
	GcRateControl::Config c;
	c.adaptive = true;
	c.min_kbps = 3000;
	c.max_kbps = 30000;
	c.start_kbps = 15000;
	GcRateRun run(c);
	CHECK(run.control.TargetKbps() == 15000);
	// The start settles first, then it grows, not at once
	run.Play(2500);
	CHECK(run.control.TargetKbps() == 15000);
	run.Play(3000);
	CHECK(run.control.TargetKbps() > 15000 && run.control.TargetKbps() < 22000);
	// A minute later: as much as allowed, never more
	run.Play(60000);
	CHECK(run.control.TargetKbps() == 30000 && run.highest == 30000);
	CHECK(run.control.Decreases() == 0);
	// Bounds of its own, whatever the settings say
	GcRateControl::Config wild;
	wild.adaptive = true;
	wild.min_kbps = 10;
	wild.max_kbps = 900000;
	wild.start_kbps = 2000000;
	GcRateControl bounded(wild);
	CHECK(bounded.TargetKbps() == kGcMaxKbps && bounded.MaxKbps() == kGcMaxKbps);
}

TEST(gc_rate_control_backs_off_on_loss_delay_and_given_up_frames)
{
	GcRateControl::Config c;
	c.adaptive = true;
	c.min_kbps = 3000;
	c.max_kbps = 40000;
	c.start_kbps = 20000;
	{
		// A tenth lost before repairs: down at once, at most once a second, never below the floor
		GcRateRun run(c);
		run.Play(1000);
		run.Play(500, 100);
		const uint32_t first = run.control.TargetKbps();
		CHECK(first <= 17000 && first >= 15000);
		CHECK(run.control.Decreases() == 1);
		run.Play(500, 100);
		CHECK(run.control.Decreases() == 1);
		run.Play(30000, 300);
		CHECK(run.control.TargetKbps() == 3000 && run.lowest == 3000);
		// Clean again: it holds a while, then grows back, carefully
		const uint32_t floor = run.control.TargetKbps();
		run.Play(1500);
		CHECK(run.control.TargetKbps() == floor);
		run.Play(20000);
		CHECK(run.control.TargetKbps() > floor);
	}
	{
		// A little loss is what the parity is for: it stays
		GcRateRun run(c);
		run.Play(1000);
		run.Play(5000, 30);
		CHECK(run.control.Decreases() == 0 && run.control.TargetKbps() == 20000);
	}
	{
		// The delay grows (a queue fills before anything is lost): down
		GcRateRun run(c);
		run.Play(12000);
		const uint32_t before = run.control.TargetKbps();
		CHECK(run.control.QueueDelayMs() == 0);
		run.Play(600, 0, 80);
		CHECK(run.control.QueueDelayMs() >= 70);
		CHECK(run.control.TargetKbps() < before && run.control.Decreases() == 1);
	}
	{
		// Frames given up on: down
		GcRateRun run(c);
		run.Play(1000);
		run.Play(500, 0, 0, 2);
		CHECK(run.control.TargetKbps() < 20000 && run.control.Decreases() == 1);
	}
}

TEST(gc_rate_control_an_old_loss_does_not_keep_lowering_the_rate)
{
	// A burst lost at the start (a key frame over a Wi-Fi repeater), then a quiet desktop that sends too
	// little to measure again: the old measurement stays, and must not take the rate down to the floor
	GcRateControl::Config c;
	c.adaptive = true;
	c.min_kbps = 3750;
	c.max_kbps = 30000;
	c.start_kbps = 15000;
	GcRateRun run(c);
	run.Play(1000);
	run.Play(500, 156);
	CHECK(run.control.Decreases() == 1);
	const uint32_t after_burst = run.control.TargetKbps();
	run.loss_fresh = false;
	run.Play(30000, 156, 0, 0, 0.05);
	CHECK(run.control.Decreases() == 1);
	CHECK(run.control.TargetKbps() == after_burst);
	// Measured anew and still lossy: down again
	run.loss_fresh = true;
	run.Play(500, 156);
	CHECK(run.control.Decreases() == 2 && run.control.TargetKbps() < after_burst);
}

TEST(gc_rate_control_a_still_picture_does_not_lift_the_rate)
{
	// The encoder sends a tenth of the rate (a menu that does not move): that says nothing about
	// the link, so the rate stays where it was instead of growing to the most
	GcRateControl::Config c;
	c.adaptive = true;
	c.min_kbps = 3000;
	c.max_kbps = 60000;
	c.start_kbps = 15000;
	GcRateRun run(c);
	run.Play(60000, 0, 0, 0, 0.1);
	CHECK(run.control.TargetKbps() == 15000);
	// Most of it used: it grows
	run.Play(10000, 0, 0, 0, 0.9);
	CHECK(run.control.TargetKbps() > 15000);
}

TEST(gc_rate_control_fixed_and_limited)
{
	GcRateControl::Config c;
	c.adaptive = false;
	c.max_kbps = 40000;
	GcRateRun fixed(c);
	CHECK(fixed.control.TargetKbps() == 40000);
	// Lost or not: the user's own rate
	fixed.Play(5000, 200);
	CHECK(fixed.control.TargetKbps() == 40000 && fixed.control.Decreases() == 0);
	// A relay with guests asks for less: at once, and back when they are gone
	fixed.control.SetMaxKbps(8000);
	CHECK(fixed.control.TargetKbps() == 8000);
	fixed.control.SetMaxKbps(0);
	CHECK(fixed.control.TargetKbps() == 40000);

	c.adaptive = true;
	c.min_kbps = 6000;
	c.start_kbps = 20000;
	GcRateRun adapting(c);
	adapting.control.SetMaxKbps(5000);
	CHECK(adapting.control.TargetKbps() == 5000);
	adapting.Play(60000);
	CHECK(adapting.highest == 5000);
	adapting.control.SetMaxKbps(0);
	adapting.Play(60000);
	CHECK(adapting.control.TargetKbps() == 40000);
}

TEST(gc_rate_control_the_host_chooses_another_rate_while_playing)
{
	// Fixed at 40 Mbit/s, then the host picks 12 in the room panel: at once, and it stays
	GcRateControl::Config c;
	c.adaptive = false;
	c.max_kbps = 40000;
	GcRateRun run(c);
	run.Play(3000);
	run.control.SetChosen(false, 0, 12000, 0);
	CHECK(run.control.TargetKbps() == 12000 && run.control.MaxKbps() == 12000);
	run.Play(30000);
	CHECK(run.control.TargetKbps() == 12000);
	// A relay's cap stays under a choice above it, and lets go of it again
	run.control.SetMaxKbps(8000);
	run.control.SetChosen(false, 0, 20000, 0);
	CHECK(run.control.TargetKbps() == 8000);
	run.control.SetMaxKbps(0);
	CHECK(run.control.TargetKbps() == 20000);
	// Back to Auto: from its start, settling first, then growing to its new most
	run.control.SetChosen(true, 3000, 30000, 15000);
	CHECK(run.control.TargetKbps() == 15000);
	run.Play(2500);
	CHECK(run.control.TargetKbps() == 15000);
	run.Play(60000);
	CHECK(run.control.TargetKbps() == 30000);
	// Out of bounds: its own bounds
	run.control.SetChosen(false, 0, 900000, 0);
	CHECK(run.control.TargetKbps() == kGcMaxKbps);
}

TEST(gc_session_comes_back_after_a_drop_and_keeps_the_controllers)
{
	GcRig rig;
	rig.config.app_timeout_ms = 600;
	rig.config.resume_grace_ms = 5000;
	rig.Restart();
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcLinkFeatures;
	c.hello.pads = 2;
	c.reconnect_after_ms = 400;
	c.reconnect_interval_ms = 200;
	c.reconnect_ms = 5000;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	CHECK(client.SharedFeatures() == kGcLinkFeatures);

	std::mutex m;
	std::vector<bool> reconnecting;
	std::vector<uint32_t> frames;
	std::atomic<int> statuses{0};
	std::atomic<bool> ended{false};
	GameComputerClientCallbacks cb;
	cb.on_video = [&](const AssembledFrame &f) {
		std::lock_guard<std::mutex> lock(m);
		frames.push_back(f.frame_seq);
	};
	cb.on_status = [&](const GcStatus &) { statuses++; };
	cb.on_reconnecting = [&](bool on) {
		std::lock_guard<std::mutex> lock(m);
		reconnecting.push_back(on);
	};
	cb.on_end = [&](GcEnd, GcByeReason, const std::string &) { ended = true; };
	client.Start(cb);

	// Two players, one holding Cross
	std::vector<PadState> pads(2);
	pads[0].buttons = kButtonCross;
	pads[1].left_x = 30000;
	client.SetPads(pads);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return !rig.pads.empty() && rig.pads.back().size() == 2 && rig.pads.back()[0].buttons == kButtonCross;
	}, 2000));
	auto first = GcTestFrame(true, 1, 9000);
	rig.server->PushVideo(first.data(), first.size());
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return frames.size() == 1;
	}, 2000));

	// The link drops for a second and a half (a Wi-Fi that goes away): the app tries to come back,
	// the game computer keeps the session and the controllers, with nothing pressed meanwhile
	client.SimulateDrop(1500);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return !reconnecting.empty() && reconnecting[0];
	}, 2000));
	CHECK(client.LinkStats().reconnecting);
	CHECK(WaitFor([&]() { return rig.server->GetStats().suspended == 1; }, 2000));
	CHECK(rig.server->InSession());
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.ended.empty());
		CHECK(!rig.pads.empty() && rig.pads.back().size() == 2);
		CHECK(!rig.pads.empty() && rig.pads.back()[0] == PadState() && rig.pads.back()[1] == PadState());
	}
	const int keyframes_before = rig.keyframes.load();
	// Back: the same session, no new request to play, a key frame to start the picture again
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return reconnecting.size() == 2 && !reconnecting[1];
	}, 4000));
	CHECK(!client.LinkStats().reconnecting && client.LinkStats().reconnects == 1);
	CHECK(rig.server->GetStats().resumed >= 1);
	CHECK(WaitFor([&]() { return rig.keyframes.load() > keyframes_before; }, 2000));
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.requests.size() == 1);
		CHECK(rig.ended.empty());
	}
	CHECK(!ended.load());
	// The controllers go on where they are
	pads[0].buttons = kButtonCircle;
	client.SetPads(pads);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return !rig.pads.empty() && rig.pads.back().size() == 2 && rig.pads.back()[0].buttons == kButtonCircle;
	}, 2000));
	// And the picture, from its next key frame
	auto key = GcTestFrame(true, 2, 9000);
	rig.server->PushVideo(key.data(), key.size());
	auto delta = GcTestFrame(false, 3, 3000);
	rig.server->PushVideo(delta.data(), delta.size());
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return frames.size() == 3;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(m);
		CHECK(frames.size() == 3 && frames[1] == 2 && frames[2] == 3);
	}
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	// on_session_end comes just after the session is over, on the game computer's thread
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return rig.ended.size() == 1;
	}, 2000));
}

TEST(gc_session_ends_when_the_app_does_not_come_back)
{
	GcRig rig;
	rig.config.app_timeout_ms = 400;
	rig.config.resume_grace_ms = 800;
	rig.Restart();
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcLinkFeatures;
	c.reconnect_after_ms = 300;
	c.reconnect_interval_ms = 200;
	c.reconnect_ms = 1500;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	std::atomic<int> how{-1};
	std::atomic<int> tries{0};
	GameComputerClientCallbacks cb;
	cb.on_reconnecting = [&](bool on) {
		if(on)
			tries++;
	};
	cb.on_end = [&](GcEnd end, GcByeReason, const std::string &) { how = static_cast<int>(end); };
	client.Start(cb);
	client.SimulateDrop(20000);
	// The game computer waits its grace time, then ends it; the app gives up after its own
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 4000));
	CHECK(GcRigToldOfEnd(rig, "did not come back"));
	CHECK(WaitFor([&]() { return how.load() >= 0; }, 4000));
	CHECK(how.load() == static_cast<int>(GcEnd::Timeout) && tries.load() == 1);
	client.Stop();
}

TEST(gc_new_app_and_old_game_computer_and_the_other_way_round)
{
	{
		// A game computer before 1.0.0: no features, so the app neither comes back nor sends the
		// rate, and a drop ends the session as before
		GcRig rig;
		rig.config.features = 0;
		rig.config.app_timeout_ms = 500;
		rig.Restart();
		const GameComputerId app = RandomGameComputerId();
		GcPairOutcome paired = rig.Pair(app);
		GameComputerClientConfig c;
		c.address = rig.Where();
		c.app_id = app;
		c.pair_key = paired.key;
		c.hello.features = kGcLinkFeatures;
		c.timeout_ms = 600;
		c.reconnect_after_ms = 200;
		c.rate.adaptive = true;
		c.rate.max_kbps = 30000;
		c.rate.start_kbps = 10000;
		GameComputerClient client(c);
		std::string error;
		CHECK(client.Connect(&error));
		CHECK(client.SharedFeatures() == 0);
		std::atomic<int> how{-1};
		std::atomic<int> tries{0};
		GameComputerClientCallbacks cb;
		cb.on_reconnecting = [&](bool) { tries++; };
		cb.on_end = [&](GcEnd end, GcByeReason, const std::string &) { how = static_cast<int>(end); };
		client.Start(cb);
		auto key = GcTestFrame(true, 1, 9000);
		for(int i = 0; i < 20; i++)
		{
			rig.server->PushVideo(key.data(), key.size());
			SleepMs(50);
		}
		CHECK(!client.LinkStats().have_gc);
		{
			std::lock_guard<std::mutex> lock(rig.mutex);
			CHECK(rig.rates.empty());
		}
		CHECK(rig.server->GetStats().parity_packets == 0 && rig.server->GetStats().stats_packets == 0);
		client.SimulateDrop(5000);
		CHECK(WaitFor([&]() { return how.load() >= 0; }, 3000));
		CHECK(how.load() == static_cast<int>(GcEnd::Timeout) && tries.load() == 0);
		CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 3000));
		CHECK(GcRigToldOfEnd(rig, "went quiet"));
		CHECK(rig.server->GetStats().suspended == 0);
	}
	{
		// An app before 1.0.0 (no features in its Hello) on a 1.0.0 game computer: it says what it
		// can do, but sends neither stats nor parity, and does not wait for the app to come back
		GcRig rig;
		rig.config.app_timeout_ms = 500;
		rig.Restart();
		const GameComputerId app = RandomGameComputerId();
		GcPairOutcome paired = rig.Pair(app);
		GameComputerClientConfig c;
		c.address = rig.Where();
		c.app_id = app;
		c.pair_key = paired.key;
		GameComputerClient client(c);
		std::string error;
		CHECK(client.Connect(&error));
		CHECK((client.Welcome().status.features & kGcLinkFeatures) == kGcLinkFeatures);
		CHECK(client.SharedFeatures() == 0);
		client.Start(GameComputerClientCallbacks());
		rig.server->SetEncoderStats(20000, 3000);
		auto key = GcTestFrame(true, 1, 9000);
		for(int i = 0; i < 30; i++)
		{
			rig.server->PushVideo(key.data(), key.size());
			SleepMs(50);
		}
		CHECK(rig.server->GetStats().stats_packets == 0 && rig.server->GetStats().parity_packets == 0);
		CHECK(!client.LinkStats().have_gc);
		client.SimulateDrop(5000);
		CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 3000));
		// on_session_end comes just after the session is over, on the game computer's thread
		CHECK(WaitFor([&]() {
			std::lock_guard<std::mutex> lock(rig.mutex);
			return rig.ended.size() == 1 && rig.ended[0].find("went quiet") != std::string::npos;
		}, 2000));
		CHECK(rig.server->GetStats().suspended == 0);
		client.Stop();
	}
}

TEST(gc_session_parity_rebuilds_lost_fragments_and_its_stats_arrive)
{
	// A tenth of what the game computer sends is lost: the app says so, and the game computer sends
	// parity with each picture, which makes lost fragments again without asking
	GcRig rig(0.1);
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcLinkFeatures;
	c.hello.kbps = 12000;
	c.rate.max_kbps = 12000;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	std::mutex m;
	std::vector<AssembledFrame> frames;
	GameComputerClientCallbacks cb;
	cb.on_video = [&](const AssembledFrame &f) {
		std::lock_guard<std::mutex> lock(m);
		frames.push_back(f);
	};
	client.Start(cb);
	rig.server->SetEncoderStats(12000, 4200);
	std::vector<std::vector<uint8_t>> sent;
	auto push = [&](int count) {
		for(int i = 0; i < count; i++)
		{
			const size_t n = sent.size();
			sent.push_back(GcTestFrame(n == 0, static_cast<uint8_t>(n), n == 0 ? 30000 : 6000 + 100 * (n % 7)));
			rig.server->PushVideo(sent.back().data(), sent.back().size());
			SleepMs(16);
		}
	};
	// The app measures its loss and says it: parity from then on
	push(60);
	CHECK(WaitFor([&]() { return rig.server->GetStats().parity_group > 0; }, 4000));
	push(120);
	CHECK(rig.server->GetStats().parity_packets > 0);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return frames.size() >= sent.size();
	}, 5000));
	{
		std::lock_guard<std::mutex> lock(m);
		bool same = frames.size() == sent.size();
		for(size_t i = 0; same && i < frames.size(); i++)
			same = frames[i].data == sent[i] && frames[i].frame_seq == i + 1;
		CHECK(same);
	}
	CHECK(client.LinkStats().parity_recovered > 0);
	// What its encoder and its sending see reaches the app, with the link's own numbers
	CHECK(WaitFor([&]() {
		const GcLinkStats s = client.LinkStats();
		return s.have_gc && s.gc.parity_group > 0 && s.gc.frames >= 100;
	}, 3000));
	const GcLinkStats s = client.LinkStats();
	CHECK(s.gc.target_kbps == 12000 && s.gc.encode_us == 4200 && s.gc.resent > 0);
	CHECK(s.loss_permille > 30 && s.loss_permille < 250);
	CHECK(s.target_kbps == 12000);
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
}

TEST(gc_session_rate_moves_the_encoder_within_bounds)
{
	GcRig rig;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = kGcLinkFeatures;
	c.hello.kbps = 20000;
	c.rate.adaptive = false;
	c.rate.max_kbps = 20000;
	c.rate.interval_ms = 100;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	client.Start(GameComputerClientCallbacks());
	auto last_rate = [&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return rig.rates.empty() ? 0u : rig.rates.back();
	};
	CHECK(WaitFor([&]() { return last_rate() == 20000; }, 2000));
	// Guests through a relay that asks for less: the encoder follows at once
	client.SetMaxKbps(6000);
	CHECK(WaitFor([&]() { return last_rate() == 6000; }, 2000));
	CHECK(rig.server->GetStats().rate_kbps == 6000);
	// Never below the floor
	client.SetMaxKbps(300);
	CHECK(WaitFor([&]() { return last_rate() == kGcMinKbps; }, 2000));
	// Alone again: the user's own rate
	client.SetMaxKbps(0);
	CHECK(WaitFor([&]() { return last_rate() == 20000; }, 2000));
	SleepMs(400);
	{
		// The same rate again and again is taken once
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.rates.size() == 4);
	}
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
}

// ---------------------------------------------------------------- game computer: PlayStation controllers, power, launch

/** A paired app connected to a rig, with what each side says it can do. */
struct GcSession
{
	GcRig rig;
	std::unique_ptr<GameComputerClient> client;
	std::mutex m;
	std::vector<std::pair<uint8_t, GcPadFeedback>> feedback;
	struct Answer { uint8_t what; bool ok; std::string text; };
	std::vector<Answer> power, launch;
	std::vector<std::vector<GcGame>> games;
	std::vector<std::string> games_problem;
	std::atomic<int> bye{-1};
	std::string bye_text;

	GcSession(uint32_t gc_features, uint32_t app_features)
	{
		rig.accept_after_ms = 0;
		rig.features = gc_features;
		// It says gc_features and nothing else: the link's own (Resume, Parity, Rate, Stats) only if asked
		rig.config.features = gc_features;
		rig.Restart();
		const GameComputerId app = RandomGameComputerId();
		GcPairOutcome paired = rig.Pair(app);
		CHECK(paired.result == GcPairResult::Paired);
		GameComputerClientConfig c;
		c.address = rig.Where();
		c.app_id = app;
		c.pair_key = paired.key;
		c.hello.features = app_features;
		client.reset(new GameComputerClient(c));
		std::string error;
		CHECK(client->Connect(&error));
		GameComputerClientCallbacks cb;
		cb.on_pad_feedback = [this](uint8_t pad, const GcPadFeedback &f) {
			std::lock_guard<std::mutex> lock(m);
			feedback.emplace_back(pad, f);
		};
		cb.on_power = [this](uint8_t action, bool doing, const std::string &text) {
			std::lock_guard<std::mutex> lock(m);
			power.push_back({ action, doing, text });
		};
		cb.on_launch = [this](uint8_t op, bool ok, const std::string &text) {
			std::lock_guard<std::mutex> lock(m);
			launch.push_back({ op, ok, text });
		};
		cb.on_games = [this](const std::vector<GcGame> &g, const std::string &problem) {
			std::lock_guard<std::mutex> lock(m);
			games.push_back(g);
			games_problem.push_back(problem);
		};
		cb.on_end = [this](GcEnd end, GcByeReason why, const std::string &text) {
			std::lock_guard<std::mutex> lock(m);
			bye_text = text;
			bye = end == GcEnd::Bye ? static_cast<int>(why) : 100;
		};
		client->Start(cb);
	}

	~GcSession()
	{
		client->Stop();
		rig.server->Stop();
	}
};

// ---------------------------------------------------------------- game computer: the controllers only

/** A new app paired with the rig, connected with `hello`. */
static std::unique_ptr<GameComputerClient> GcConnect(GcRig &rig, const GcHello &hello)
{
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello = hello;
	std::unique_ptr<GameComputerClient> client(new GameComputerClient(c));
	std::string error;
	CHECK(client->Connect(&error));
	return client;
}

TEST(gc_pads_only_hello)
{
	GcHello h;
	h.target.kind = "window";
	h.target.handle = 42;
	h.height = 1440;
	h.fps = 120;
	h.kbps = 40000;
	h.features = kGcFeatureResume;
	GcAskPadsOnly(h);
	// The bit, and the smallest picture of its whole screen for a game computer without it
	CHECK(h.features == (kGcFeatureResume | kGcFeaturePadsOnly));
	CHECK(h.target.kind.empty() && h.target.handle == 0);
	CHECK(h.height == kGcSmallestHeight && h.height == 360 && h.fps == 15 && h.kbps == 1000);
	// Both sides need it
	CHECK(GcPadsOnly(h, kGcFeaturePadsOnly | kGcFeatureHevc));
	CHECK(!GcPadsOnly(h, kGcFeatureHevc));
	GcHello old;
	CHECK(!GcPadsOnly(old, kGcFeaturePadsOnly));
	// What goes over the wire, and what a game computer before 1.0.0 reads of it (up to take_over)
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteGcHello(w, h);
	GcHello back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadGcHello(r, back) && back.features == h.features && back.height == 360 && back.fps == 15 && back.kbps == 1000);
	CHECK(GcPadsOnly(back, kGcFeaturePadsOnly));
	GcHello before;
	ByteReader cut(buf.data(), buf.size() - 4);
	CHECK(ReadGcHello(cut, before) && before.features == 0 && before.height == 360 && before.fps == 15);
}

TEST(gc_pads_only_session_starts_no_picture)
{
	GcRig rig;
	rig.config.app_timeout_ms = 600;
	rig.config.resume_grace_ms = 5000;
	rig.Restart();
	// A game computer of 1.0.0: it says so, and plugs in PlayStation controllers
	rig.features = kGcFeaturePadsOnly | kGcFeaturePadFeedback;
	GcHello hello;
	hello.features = kGcLinkFeatures | kGcFeaturePadFeedback;
	GcAskPadsOnly(hello);
	GameComputerClientConfig c;
	// Without a picture it hears from the game computer only about once a second (its status, the
	// Pong): it counts as gone after more than two seconds (three in the app), a busy machine too
	c.reconnect_after_ms = 2500;
	c.reconnect_interval_ms = 200;
	c.reconnect_ms = 5000;
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello = hello;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	// Welcome as always, a picture of nothing, and no capture was started
	CHECK(rig.captures.load() == 0);
	CHECK(client.Welcome().status.width == 0 && client.Welcome().status.height == 0);
	CHECK(!client.Welcome().audio.valid);
	CHECK((client.SharedFeatures() & kGcFeaturePadsOnly) != 0);
	CHECK((client.SharedFeatures() & kGcFeatureResume) != 0);

	std::mutex m;
	std::vector<GcStatus> statuses;
	std::vector<std::pair<uint8_t, GcPadFeedback>> feedback;
	std::vector<bool> reconnecting;
	std::atomic<int> frames{0};
	std::atomic<bool> ended{false};
	GameComputerClientCallbacks cb;
	cb.on_video = [&](const AssembledFrame &) { frames++; };
	cb.on_status = [&](const GcStatus &s) {
		std::lock_guard<std::mutex> lock(m);
		statuses.push_back(s);
	};
	cb.on_pad_feedback = [&](uint8_t pad, const GcPadFeedback &f) {
		std::lock_guard<std::mutex> lock(m);
		feedback.emplace_back(pad, f);
	};
	cb.on_reconnecting = [&](bool on) {
		std::lock_guard<std::mutex> lock(m);
		reconnecting.push_back(on);
	};
	cb.on_end = [&](GcEnd, GcByeReason, const std::string &) { ended = true; };
	client.Start(cb);

	// The controller arrives
	PadState pad;
	pad.buttons = kButtonCross;
	client.SetPads({ pad });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return !rig.pads.empty() && rig.pads.back().size() == 1 && rig.pads.back()[0].buttons == kButtonCross;
	}, 2000));
	// The motors and what the game sets on the controller come back
	rig.server->SetRumble(0, 180, 20);
	GcPadFeedback f;
	f.kind = kGcPadDualSense;
	f.set = kGcFeedbackLightBar;
	f.light_bar = { 0, 0, 255 };
	rig.server->SetPadFeedback(0, f);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return std::any_of(statuses.begin(), statuses.end(), [](const GcStatus &s) { return s.rumble_left[0] == 180 && s.rumble_right[0] == 20; })
			&& std::any_of(feedback.begin(), feedback.end(), [&](const std::pair<uint8_t, GcPadFeedback> &p) { return p.first == 0 && p.second == f; });
	}, 3000));
	// A picture or sound pushed all the same go nowhere; nobody asks for a key frame or a bit rate
	auto frame = GcTestFrame(true, 1, 9000);
	rig.server->PushVideo(frame.data(), frame.size());
	const uint8_t opus[] = { 0xfc, 0xff, 0xfe };
	rig.server->PushAudio(opus, sizeof(opus));
	const size_t statuses_before = [&]() { std::lock_guard<std::mutex> lock(m); return statuses.size(); }();
	SleepMs(1600);
	{
		const GameComputerServer::Stats st = rig.server->GetStats();
		CHECK(st.video_frames == 0 && st.audio_frames == 0);
		CHECK(st.keyframe_requests == 0 && rig.keyframes.load() == 0);
		CHECK(st.stats_packets == 0);
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.rates.empty());
	}
	CHECK(frames.load() == 0);
	// Its status every second all the same
	{
		std::lock_guard<std::mutex> lock(m);
		CHECK(statuses.size() > statuses_before);
	}
	CHECK(client.RttMs() < 1000);

	// Heard often enough: it never thought the link had dropped
	{
		std::lock_guard<std::mutex> lock(m);
		CHECK(reconnecting.empty());
	}
	// The link drops and comes back: the same session, the controller stays, still no picture
	client.SimulateDrop(3500);
	CHECK(WaitFor([&]() { return rig.server->GetStats().suspended == 1; }, 2000));
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return reconnecting.size() == 2 && !reconnecting[1];
	}, 8000));
	CHECK(rig.server->InSession());
	SleepMs(300);
	{
		std::lock_guard<std::mutex> lock(rig.mutex);
		CHECK(rig.requests.size() == 1);
		CHECK(rig.ended.empty());
	}
	CHECK(rig.captures.load() == 0);
	CHECK(rig.keyframes.load() == 0 && rig.server->GetStats().keyframe_requests == 0);
	pad.buttons = kButtonCircle;
	client.SetPads({ pad });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(rig.mutex);
		return !rig.pads.empty() && rig.pads.back().size() == 1 && rig.pads.back()[0].buttons == kButtonCircle;
	}, 2000));
	CHECK(!ended.load());
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
}

TEST(gc_pads_only_with_an_older_game_computer_or_app)
{
	// A game computer before 1.0.0 (no bit in its status): the smallest picture, as before, which comes
	{
		GcRig rig;
		GcHello hello;
		hello.features = kGcLinkFeatures;
		GcAskPadsOnly(hello);
		auto client = GcConnect(rig, hello);
		CHECK(rig.captures.load() == 1);
		{
			std::lock_guard<std::mutex> lock(rig.mutex);
			CHECK(rig.requests.size() == 1);
			const GcHello &h = rig.requests[0];
			CHECK(h.height == 360 && h.fps == 15 && h.kbps == 1000 && h.target.kind.empty());
			CHECK(!GcPadsOnly(h, rig.features | rig.own_features));
		}
		CHECK(client->Welcome().status.width == 1280);
		CHECK(!(client->SharedFeatures() & kGcFeaturePadsOnly));
		std::atomic<int> frames{0};
		GameComputerClientCallbacks cb;
		cb.on_video = [&](const AssembledFrame &) { frames++; };
		client->Start(cb);
		auto frame = GcTestFrame(true, 1, 3000);
		rig.server->PushVideo(frame.data(), frame.size());
		CHECK(WaitFor([&]() { return frames.load() == 1; }, 2000));
		client->Stop();
		CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	}
	// A game computer of 1.0.0 and an app that wants its picture (an app before 1.0.0, or the app
	// itself): it captures as before
	for(uint32_t app_features : { 0u, kGcLinkFeatures | kGcFeatureHevc })
	{
		GcRig rig;
		rig.features = kGcFeaturePadsOnly;
		GcHello hello;
		hello.features = app_features;
		auto client = GcConnect(rig, hello);
		CHECK(rig.captures.load() == 1);
		CHECK(client->Welcome().status.width == 1280);
		CHECK((client->Welcome().status.features & kGcFeaturePadsOnly) != 0);
		CHECK(!(client->SharedFeatures() & kGcFeaturePadsOnly));
		std::atomic<int> frames{0};
		GameComputerClientCallbacks cb;
		cb.on_video = [&](const AssembledFrame &) { frames++; };
		client->Start(cb);
		auto frame = GcTestFrame(true, 1, 3000);
		rig.server->PushVideo(frame.data(), frame.size());
		CHECK(WaitFor([&]() { return frames.load() == 1; }, 2000));
		CHECK(rig.server->GetStats().video_frames == 1);
		client->Stop();
		CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	}
}

TEST(gc_pad_feedback_round_trip)
{
	GcPadFeedback f;
	f.kind = kGcPadDualSense;
	f.set = kGcFeedbackLightBar | kGcFeedbackPlayerLights | kGcFeedbackTriggers;
	f.light_bar = { 255, 16, 0 };
	f.player_lights = 0x0a;
	f.trigger_left_mode = 0x21;
	f.trigger_left = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
	f.trigger_right_mode = 0x26;
	f.trigger_right[9] = 0xee;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteGcPadFeedback(w, 3, f);
	{
		ByteReader r(buf.data(), buf.size());
		uint8_t pad = 0;
		GcPadFeedback back;
		CHECK(ReadGcPadFeedback(r, pad, back));
		CHECK(pad == 3 && back == f);
	}
	// Cut short: nothing
	{
		ByteReader r(buf.data(), buf.size() - 1);
		uint8_t pad = 0;
		GcPadFeedback back;
		CHECK(!ReadGcPadFeedback(r, pad, back));
	}
	// A kind of a later version reads as the Xbox controller; a fifth player is none
	buf[1] = 9;
	{
		ByteReader r(buf.data(), buf.size());
		uint8_t pad = 0;
		GcPadFeedback back;
		CHECK(ReadGcPadFeedback(r, pad, back) && back.kind == kGcPadXbox360);
	}
	buf[0] = 4;
	{
		ByteReader r(buf.data(), buf.size());
		uint8_t pad = 0;
		GcPadFeedback back;
		CHECK(!ReadGcPadFeedback(r, pad, back));
	}
}

TEST(gc_session_pad_kinds_motion_and_touch_reach_the_game_computer)
{
	const uint32_t pads = kGcFeaturePadPlayStation | kGcFeaturePadMotion | kGcFeaturePadFeedback;
	GcSession s(pads, pads);
	std::vector<PadState> states(3);
	states[0].buttons = kButtonTouchpad;
	states[0].gyro[0] = 1.5f;
	states[0].accel[2] = -0.25f;
	states[0].touches[0] = { 1919, 1079, 5 };
	states[1].buttons = kButtonCross;
	states[2].touches[1] = { 10, 20, 7 };
	s.client->SetPads(states, { kGcPadDualSense, kGcPadXbox360, kGcPadDualShock4 });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return !s.rig.pads.empty() && !s.rig.kinds.empty();
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.kinds.size() == 1);
		CHECK(s.rig.kinds[0] == (std::vector<uint8_t>{ kGcPadDualSense, kGcPadXbox360, kGcPadDualShock4 }));
		const auto &got = s.rig.pads.back();
		CHECK(got.size() == 3);
		CHECK(got[0].buttons == kButtonTouchpad && got[0].gyro[0] == 1.5f && got[0].accel[2] == -0.25f);
		CHECK(got[0].touches[0].x == 1919 && got[0].touches[0].y == 1079 && got[0].touches[0].id == 5);
		CHECK(got[2].touches[1].id == 7 && got[2].touches[1].y == 20);
	}
	// The same kinds again, other buttons: no second word about the kinds
	states[1].buttons = kButtonCircle;
	s.client->SetPads(states, { kGcPadDualSense, kGcPadXbox360, kGcPadDualShock4 });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return s.rig.pads.back().size() == 3 && s.rig.pads.back()[1].buttons == kButtonCircle;
	}, 2000));
	// A fourth player comes, saying nothing of its kind: an Xbox controller
	states.resize(4);
	s.client->SetPads(states, { kGcPadDualSense, kGcPadXbox360, kGcPadDualShock4 });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return s.rig.kinds.size() >= 2;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.kinds.size() == 2);
		CHECK(s.rig.kinds[1] == (std::vector<uint8_t>{ kGcPadDualSense, kGcPadXbox360, kGcPadDualShock4, kGcPadXbox360 }));
	}

	// What the game sets on player 1's DualSense comes back, at once and every second
	GcPadFeedback f;
	f.kind = kGcPadDualSense;
	f.set = kGcFeedbackLightBar | kGcFeedbackTriggers;
	f.light_bar = { 0, 0, 255 };
	f.trigger_right_mode = 0x21;
	f.trigger_right[0] = 0x7f;
	s.rig.server->SetPadFeedback(0, f);
	GcPadFeedback ds4;
	ds4.kind = kGcPadDualShock4;
	s.rig.server->SetPadFeedback(2, ds4);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		size_t first = 0;
		for(const auto &e : s.feedback)
			first += e.first == 0 ? 1 : 0;
		return first >= 3;
	}, 4000));
	{
		std::lock_guard<std::mutex> lock(s.m);
		bool seen0 = false, seen2 = false, other = false;
		for(const auto &e : s.feedback)
		{
			if(e.first == 0)
				seen0 = seen0 || e.second == f;
			else if(e.first == 2)
				seen2 = seen2 || e.second.kind == kGcPadDualShock4;
			else
				other = true;
		}
		CHECK(seen0 && seen2 && !other);
	}
	// Unplugged: told no more
	s.rig.server->ClearPadFeedback(0);
	s.rig.server->ClearPadFeedback(2);
	SleepMs(100);
	size_t before;
	{
		std::lock_guard<std::mutex> lock(s.m);
		before = s.feedback.size();
	}
	SleepMs(1300);
	std::lock_guard<std::mutex> lock(s.m);
	CHECK(s.feedback.size() == before);
}

TEST(gc_pad_feedback_flows_after_coming_back_and_after_the_service_started_again)
{
	// Found on a Steam Machine: after its service was started again mid-session, the app came back to
	// the new one, but the light bar the game set never reached the app's DualSense again
	const uint32_t features = kGcLinkFeatures | kGcFeaturePadPlayStation | kGcFeaturePadFeedback;
	GcRig rig;
	rig.accept_after_ms = 0;
	rig.features = features;
	rig.config.features = features;
	rig.config.app_timeout_ms = 600;
	rig.config.resume_grace_ms = 5000;
	rig.Restart();
	const GameComputerId app = RandomGameComputerId();
	GcPairOutcome paired = rig.Pair(app);
	CHECK(paired.result == GcPairResult::Paired);
	GameComputerClientConfig c;
	c.address = rig.Where();
	c.app_id = app;
	c.pair_key = paired.key;
	c.hello.features = features;
	c.reconnect_after_ms = 400;
	c.reconnect_interval_ms = 200;
	c.reconnect_ms = 8000;
	GameComputerClient client(c);
	std::string error;
	CHECK(client.Connect(&error));
	std::mutex m;
	std::vector<GcPadFeedback> seen;
	std::vector<bool> reconnecting;
	std::atomic<bool> ended{false};
	GameComputerClientCallbacks cb;
	cb.on_pad_feedback = [&](uint8_t pad, const GcPadFeedback &f) {
		std::lock_guard<std::mutex> lock(m);
		if(pad == 0)
			seen.push_back(f);
	};
	cb.on_reconnecting = [&](bool on) {
		std::lock_guard<std::mutex> lock(m);
		reconnecting.push_back(on);
	};
	cb.on_end = [&](GcEnd, GcByeReason, const std::string &) { ended = true; };
	client.Start(cb);
	auto light = [](uint8_t r, uint8_t g, uint8_t b) {
		GcPadFeedback f;
		f.kind = kGcPadDualSense;
		f.set = kGcFeedbackLightBar;
		f.light_bar = { r, g, b };
		return f;
	};
	auto arrives = [&](const GcPadFeedback &f) {
		return WaitFor([&]() {
			std::lock_guard<std::mutex> lock(m);
			return !seen.empty() && seen.back() == f;
		}, 3000);
	};
	// A game that changes the light bar often: its counter goes well up
	for(uint8_t i = 1; i <= 40; i++)
		rig.server->SetPadFeedback(0, light(i, 0, 0));
	CHECK(arrives(light(40, 0, 0)));

	// The link drops for a moment, and the app comes back to the same session
	client.SimulateDrop(1500);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return reconnecting.size() >= 2 && !reconnecting.back();
	}, 5000));
	rig.server->SetPadFeedback(0, light(0, 255, 0));
	CHECK(arrives(light(0, 255, 0)));

	// The service starts again (as after an update or a crash: no Bye reaches the app), on the same port:
	// the app comes back to the new one, which counts its feedback from 1 again
	const uint16_t port = rig.server->Port();
	client.SimulateDrop(2500);
	SleepMs(100);
	rig.server.reset();
	rig.config.port = port;
	rig.Restart();
	CHECK(rig.server->Port() == port);
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(m);
		return reconnecting.size() >= 4 && !reconnecting.back();
	}, 8000));
	CHECK(!ended.load());
	CHECK(WaitFor([&]() { return rig.server->InSession(); }, 3000));
	rig.server->SetPadFeedback(0, light(255, 0, 0));
	CHECK(arrives(light(255, 0, 0)));
	// And what changes after it, too
	rig.server->SetPadFeedback(0, light(0, 0, 255));
	CHECK(arrives(light(0, 0, 255)));
	client.Stop();
	CHECK(WaitFor([&]() { return !rig.server->InSession(); }, 2000));
	// on_session_end comes just after the session is over, on the game computer's thread
	SleepMs(100);
}

TEST(gc_session_an_older_app_gets_no_pad_feedback_and_says_no_kinds)
{
	// A game computer of 1.0.0, an app before it (no features in its Hello)
	const uint32_t pads = kGcFeaturePadPlayStation | kGcFeaturePadMotion | kGcFeaturePadFeedback;
	GcSession s(pads, 0);
	std::vector<PadState> states(2);
	states[1].buttons = kButtonSquare;
	// Even said, the kinds of an app that did not say it can are not taken
	s.client->SetPads(states, { kGcPadDualSense, kGcPadDualSense });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return !s.rig.pads.empty() && s.rig.pads.back().size() == 2 && s.rig.pads.back()[1].buttons == kButtonSquare;
	}, 2000));
	GcPadFeedback f;
	f.kind = kGcPadDualSense;
	f.set = kGcFeedbackLightBar;
	s.rig.server->SetPadFeedback(0, f);
	SleepMs(1300);
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.kinds.empty());
	}
	std::lock_guard<std::mutex> lock(s.m);
	CHECK(s.feedback.empty());
}

TEST(gc_session_an_older_game_computer_gets_no_kinds_power_or_launch)
{
	// An app of 1.0.0, a game computer before it (no features in its status)
	GcSession s(0, kGcFeaturePadPlayStation | kGcFeaturePower | kGcFeatureLaunch);
	CHECK(s.client->Features() == 0);
	std::vector<PadState> states(1);
	states[0].buttons = kButtonTriangle;
	s.client->SetPads(states, { kGcPadDualSense });
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return !s.rig.pads.empty() && s.rig.pads.back()[0].buttons == kButtonTriangle;
	}, 2000));
	CHECK(!s.client->Power(kGcPowerSleep));
	CHECK(!s.client->ListGames());
	CHECK(!s.client->Launch(kGcLaunchBigPicture));
	SleepMs(200);
	std::lock_guard<std::mutex> lock(s.rig.mutex);
	CHECK(s.rig.kinds.empty() && s.rig.power.empty() && s.rig.launches.empty());
}

TEST(gc_session_power_from_the_app_that_can_once_per_ask)
{
	GcSession s(kGcFeaturePower, kGcFeaturePower);
	CHECK(s.client->Features() == kGcFeaturePower);
	CHECK(!s.client->Power(0));
	CHECK(!s.client->Power(9));
	CHECK(s.client->Power(kGcPowerSleep));
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return !s.rig.power.empty();
	}, 2000));
	SleepMs(150);
	uint32_t request;
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		// Sent three times, asked once
		CHECK(s.rig.power.size() == 1 && s.rig.power[0].what == kGcPowerSleep);
		request = s.rig.power[0].request;
	}
	s.rig.server->AnswerPower(request, kGcPowerSleep, false, "Another user is logged in.");
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		return !s.power.empty();
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(s.m);
		CHECK(s.power[0].what == kGcPowerSleep && !s.power[0].ok && s.power[0].text == "Another user is logged in.");
	}
	// A second ask is a new one
	CHECK(s.client->Power(kGcPowerShutDown));
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return s.rig.power.size() >= 2;
	}, 2000));
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.power.size() == 2 && s.rig.power[1].what == kGcPowerShutDown && s.rig.power[1].request != request);
	}
	// It does it
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		request = s.rig.power[1].request;
	}
	s.rig.server->AnswerPower(request, kGcPowerShutDown, true, std::string());
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		return s.power.size() >= 2;
	}, 2000));
	std::lock_guard<std::mutex> lock(s.m);
	CHECK(s.power.size() >= 2 && s.power[1].ok && s.power[1].what == kGcPowerShutDown);
}

TEST(gc_session_power_is_not_taken_from_an_app_that_did_not_say_it_can)
{
	// The game computer can; the app's Hello did not say Power: whatever it sends is not done
	GcSession s(kGcFeaturePower | kGcFeatureLaunch, 0);
	CHECK(s.client->Power(kGcPowerRestart));
	CHECK(s.client->Launch(kGcLaunchBigPicture));
	SleepMs(400);
	std::lock_guard<std::mutex> lock(s.rig.mutex);
	CHECK(s.rig.power.empty() && s.rig.launches.empty());
}

TEST(gc_session_power_ends_with_its_own_reason)
{
	// Doing what the app asked, the game computer ends the session with the reason of its own
	GcSession s(kGcFeaturePower, kGcFeaturePower);
	s.rig.server->EndSession(GcByeReason::Power, "It goes to sleep now.");
	CHECK(WaitFor([&]() { return s.bye.load() >= 0; }, 2000));
	CHECK(s.bye.load() == static_cast<int>(GcByeReason::Power));
	std::lock_guard<std::mutex> lock(s.m);
	CHECK(s.bye_text == "It goes to sleep now.");
}

TEST(gc_session_lists_steam_games_in_pieces_and_starts_one)
{
	GcSession s(kGcFeatureLaunch, kGcFeatureLaunch);
	CHECK(s.client->ListGames());
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return !s.rig.launches.empty();
	}, 2000));
	SleepMs(100);
	uint32_t request;
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.launches.size() == 1 && s.rig.launches[0].what == kGcLaunchList);
		request = s.rig.launches[0].request;
	}
	// More than one datagram holds, with long names and short
	std::vector<GcGame> games;
	for(uint32_t i = 0; i < 300; i++)
		games.push_back({ 1000 + i, std::string(i % 7 == 0 ? 110 : 12, static_cast<char>('a' + i % 26)) + std::to_string(i) });
	s.rig.server->SendGames(request, games, std::string());
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		return !s.games.empty();
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(s.m);
		CHECK(s.games.size() == 1 && s.games_problem[0].empty());
		bool same = s.games[0].size() == games.size();
		for(size_t i = 0; same && i < games.size(); i++)
			same = s.games[0][i].appid == games[i].appid && s.games[0][i].name == games[i].name;
		CHECK(same);
	}
	// No Steam there: an empty list and why
	CHECK(s.client->ListGames());
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return s.rig.launches.size() >= 2;
	}, 2000));
	SleepMs(100);
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		request = s.rig.launches.back().request;
	}
	s.rig.server->SendGames(request, {}, "Steam is not installed here.");
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		return s.games.size() >= 2;
	}, 3000));
	{
		std::lock_guard<std::mutex> lock(s.m);
		CHECK(s.games[1].empty() && s.games_problem[1] == "Steam is not installed here.");
	}
	// A game by its id, Big Picture; a game without an id is not asked
	CHECK(!s.client->Launch(kGcLaunchGame, 0));
	CHECK(!s.client->Launch(kGcLaunchList));
	CHECK(s.client->Launch(kGcLaunchGame, 1145360));
	CHECK(s.client->Launch(kGcLaunchBigPicture));
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		return s.rig.launches.size() >= 4;
	}, 2000));
	SleepMs(150);
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.launches.size() == 4);
		CHECK(s.rig.launches[2].what == kGcLaunchGame && s.rig.launches[2].appid == 1145360);
		CHECK(s.rig.launches[3].what == kGcLaunchBigPicture && s.rig.launches[3].appid == 0);
		request = s.rig.launches[2].request;
	}
	s.rig.server->AnswerLaunch(request, kGcLaunchGame, true, "Hades starts.");
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		return !s.launch.empty();
	}, 2000));
	std::lock_guard<std::mutex> lock(s.m);
	CHECK(s.launch[0].what == kGcLaunchGame && s.launch[0].ok && s.launch[0].text == "Hades starts.");
}

TEST(gc_session_a_list_that_never_comes_is_given_up)
{
	GcSession s(kGcFeatureLaunch, kGcFeatureLaunch);
	CHECK(s.client->ListGames());
	// Asked again twice, then the app is told
	CHECK(WaitFor([&]() {
		std::lock_guard<std::mutex> lock(s.m);
		return !s.games.empty();
	}, 7000));
	{
		std::lock_guard<std::mutex> lock(s.rig.mutex);
		CHECK(s.rig.launches.size() == 3);
	}
	std::lock_guard<std::mutex> lock(s.m);
	CHECK(s.games[0].empty() && !s.games_problem[0].empty());
}

// ---------------------------------------------------------------- the controllers' reports

TEST(gc_dualsense_input_report)
{
	PadState p;
	p.buttons = kButtonCross | kButtonTriangle | kButtonDpadUp | kButtonDpadRight | kButtonL1 | kButtonShare | kButtonR3
		| kButtonPs | kButtonTouchpad;
	p.left_x = -32768;
	p.left_y = 32767;
	p.right_x = 0;
	p.right_y = -32768;
	p.l2 = 0;
	p.r2 = 200;
	// 90°/s about x, 1 g down z
	p.gyro[0] = 3.14159265f / 2;
	p.accel[0] = 0;
	p.accel[1] = 0;
	p.accel[2] = -1.0f;
	p.touches[0] = { 1919, 1079, 3 };
	p.touches[1] = { 0, 0, -1 };
	std::array<uint8_t, kDualSenseInputReportSize> r{};
	BuildDualSenseInputReport(p, 42, 0x01020304, r);
	CHECK(r[0] == 0x01);
	CHECK(r[1] == 0 && r[2] == 255 && r[3] == 128 && r[4] == 0);
	CHECK(r[5] == 0 && r[6] == 200 && r[7] == 42);
	// Up and right: north-east (1); cross and triangle
	CHECK(r[8] == (1 | 0x20 | 0x80));
	// L1, R2's own button (it moved), Create, R3
	CHECK(r[9] == (0x01 | 0x08 | 0x10 | 0x80));
	// PS and the touchpad's click, each its own
	CHECK(r[10] == (0x01 | 0x02));
	auto le16 = [&](size_t at) { return static_cast<int16_t>(r[at] | (r[at + 1] << 8)); };
	CHECK(le16(16) == 1440 && le16(18) == 0 && le16(20) == 0);
	CHECK(le16(22) == 0 && le16(24) == 0 && le16(26) == -8192);
	CHECK(r[28] == 0x04 && r[29] == 0x03 && r[30] == 0x02 && r[31] == 0x01);
	// A touch at the far corner: id 3, x 1919, y 1079
	CHECK(r[33] == 3);
	CHECK((r[34] | ((r[35] & 0x0f) << 8)) == 1919);
	CHECK(((r[35] >> 4) | (r[36] << 4)) == 1079);
	// The second finger is up
	CHECK(r[37] & 0x80);
	// Nothing pressed: the hat says so
	BuildDualSenseInputReport(PadState(), 0, 0, r);
	CHECK(r[8] == 8 && r[9] == 0 && r[10] == 0 && le16(24) == 8192);
	CHECK(PadGyroRaw(1000.0f) == 32767 && PadGyroRaw(-1000.0f) == -32768 && PadGyroRaw(NAN) == 0);
}

TEST(gc_dualsense_feature_reports_answer_what_the_driver_asks)
{
	const std::array<uint8_t, 6> mac = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
	std::vector<uint8_t> f;
	CHECK(DualSenseFeatureReport(0x05, mac, f) && f.size() == 41 && f[0] == 0x05);
	auto le16 = [&](size_t at) { return static_cast<int16_t>(f[at] | (f[at + 1] << 8)); };
	// No bias; gyro: (speed+ + speed-) × 1024 / (plus - minus) = 64, as SDL and hid-playstation reckon
	CHECK(le16(1) == 0 && le16(3) == 0 && le16(5) == 0);
	CHECK((le16(19) + le16(21)) * 1024 / (le16(7) - le16(9)) == 64);
	CHECK(le16(11) - le16(13) == le16(7) - le16(9) && le16(15) - le16(17) == le16(7) - le16(9));
	// Accelerometer: ±1 g at ±8192, bias (plus - range/2) 0
	CHECK(le16(23) == 8192 && le16(25) == -8192 && le16(31) - le16(33) == 16384);
	CHECK(DualSenseFeatureReport(0x09, mac, f) && f.size() == 20 && f[0] == 0x09);
	// The address last byte first, as hid-playstation reads it
	CHECK(f[1] == 0x55 && f[6] == 0x02);
	CHECK(DualSenseFeatureReport(0x20, mac, f) && f.size() == 64 && f[0] == 0x20);
	CHECK(!DualSenseFeatureReport(0x22, mac, f));
	// The descriptor declares the reports with those sizes: input 1 of 63 bytes, feature 5 of 40
	const std::vector<uint8_t> &d = DualSenseReportDescriptor();
	CHECK(d.size() > 200 && d.front() == 0x05 && d.back() == 0xC0);
	const uint8_t feature5[] = { 0x85, 0x05, 0x09, 0x33, 0x95, 0x28, 0xB1, 0x02 };
	CHECK(std::search(d.begin(), d.end(), feature5, feature5 + sizeof(feature5)) != d.end());
}

TEST(gc_dualsense_output_report_sets_what_its_flags_say)
{
	// As hid-playstation sends it (USB, 63 bytes): motors, the right trigger, light bar, player lights
	std::vector<uint8_t> out(63, 0);
	out[0] = 0x02;
	uint8_t *c = &out[1];
	c[0] = 0x01 | 0x04;
	c[1] = 0x04 | 0x10;
	c[2] = 30;  // right (weak) motor
	c[3] = 200; // left (strong) motor
	c[10] = 0x26;
	for(int i = 0; i < 10; i++)
		c[11 + i] = static_cast<uint8_t>(i + 1);
	c[21] = 0x21; // the left trigger's bytes, but its flag is not set
	c[43] = 0x20 | 0x0a;
	c[44] = 255;
	c[45] = 128;
	c[46] = 0;
	DualSenseOutput o;
	CHECK(ParseDualSenseOutputReport(out.data(), out.size(), o));
	CHECK(o.rumble && o.rumble_left == 200 && o.rumble_right == 30);
	CHECK(o.right_trigger && !o.left_trigger);
	CHECK(o.feedback.set == (kGcFeedbackTriggers | kGcFeedbackLightBar | kGcFeedbackPlayerLights));
	CHECK(o.feedback.trigger_right_mode == 0x26 && o.feedback.trigger_right[9] == 10);
	CHECK(o.feedback.light_bar == (std::array<uint8_t, 3>{ 255, 128, 0 }));
	CHECK(o.feedback.player_lights == 0x0a);
	// What it did not set stays as it was
	GcPadFeedback kept;
	kept.kind = kGcPadDualSense;
	kept.trigger_left_mode = 0x02;
	kept.trigger_left[0] = 99;
	ApplyDualSenseOutput(o, kept);
	CHECK(kept.trigger_left_mode == 0x02 && kept.trigger_left[0] == 99);
	CHECK(kept.trigger_right_mode == 0x26 && kept.light_bar[0] == 255 && kept.player_lights == 0x0a);
	CHECK(kept.set == (kGcFeedbackTriggers | kGcFeedbackLightBar | kGcFeedbackPlayerLights));
	// Only the motors, the newer firmware's way (valid_flag2)
	std::vector<uint8_t> motors(63, 0);
	motors[0] = 0x02;
	motors[1 + 38] = 0x04;
	motors[1 + 3] = 77;
	CHECK(ParseDualSenseOutputReport(motors.data(), motors.size(), o));
	CHECK(o.rumble && o.rumble_left == 77 && o.feedback.set == 0);
	// Bluetooth's (0x31, its tag first) reads the same; others, or too short, are not read
	std::vector<uint8_t> bt(78, 0);
	bt[0] = 0x31;
	bt[2 + 1] = 0x04;
	bt[2 + 46] = 9;
	CHECK(ParseDualSenseOutputReport(bt.data(), bt.size(), o) && o.feedback.light_bar[2] == 9);
	CHECK(!ParseDualSenseOutputReport(out.data(), 20, o));
	out[0] = 0x05;
	CHECK(!ParseDualSenseOutputReport(out.data(), out.size(), o));
	CHECK(DualSensePlayerLights(1) == 0x04 && DualSensePlayerLights(2) == 0x0a && DualSensePlayerLights(4) == 0x1b);
	CHECK(DualSensePlayerLights(0) == 0 && DualSensePlayerLights(6) == 0);
}

TEST(gc_dualshock4_report)
{
	PadState p;
	p.buttons = kButtonSquare | kButtonOptions | kButtonL3 | kButtonDpadDown | kButtonDpadLeft | kButtonTouchpad;
	p.l2 = 255;
	p.left_y = -32768;
	p.gyro[1] = -3.14159265f / 2;
	p.touches[0] = { 960, 1079, 2 };
	std::array<uint8_t, kDualShock4ReportSize> r{};
	BuildDualShock4Report(p, 0x1234, 9, r);
	CHECK(r[0] == 128 && r[1] == 0);
	const uint16_t buttons = static_cast<uint16_t>(r[4] | (r[5] << 8));
	// South-west (5), square, L2's own button, Options, L3
	CHECK((buttons & 0x0f) == 5);
	CHECK(buttons == (5 | (1u << 4) | (1u << 10) | (1u << 13) | (1u << 14)));
	CHECK(r[6] == 0x02 && r[7] == 255 && r[8] == 0);
	CHECK(r[9] == 0x34 && r[10] == 0x12);
	auto le16 = [&](size_t at) { return static_cast<int16_t>(r[at] | (r[at + 1] << 8)); };
	CHECK(le16(14) == -1440 && le16(20) == 8192);
	CHECK(r[29] == 0x1b && r[32] == 1 && r[33] == 9);
	// The touchpad is lower: y 1079 is its 942
	CHECK(r[34] == 2);
	CHECK((r[35] | ((r[36] & 0x0f) << 8)) == 960);
	CHECK(((r[36] >> 4) | (r[37] << 4)) == 942);
	CHECK(r[38] & 0x80);
}

// ---------------------------------------------------------------- Steam's games

TEST(gc_steam_library_folders_both_forms)
{
	const std::string newer = R"("libraryfolders"
{
	"0"
	{
		"path"		"/home/deck/.local/share/Steam"
		"label"		""
		"apps"
		{
			"228980"		"123"
			"1145360"		"456"
		}
	}
	// a card
	"1"
	{
		"path"		"/run/media/mmcblk0p1"
	}
})";
	auto folders = SteamLibraryFolders(newer);
	CHECK(folders == (std::vector<std::string>{ "/home/deck/.local/share/Steam", "/run/media/mmcblk0p1" }));
	const std::string older = R"("LibraryFolders"
{
	"TimeNextStatsReport"		"1600000000"
	"ContentStatsID"		"-123"
	"1"		"D:\\SteamLibrary"
	"2"		"E:\\Games \"Steam\""
})";
	folders = SteamLibraryFolders(older);
	CHECK(folders == (std::vector<std::string>{ "D:\\SteamLibrary", "E:\\Games \"Steam\"" }));
	CHECK(SteamLibraryFolders("\"libraryfolders\" { \"0\" { \"path\" ").empty());
	VdfNode root;
	CHECK(!ParseVdf("\"a\" { \"b\" \"c\" ", root));
	CHECK(ParseVdf("\"a\" { \"B\" \"c\" }", root) && root.Find("A") && root.Find("A")->Get("b") == "c");
}

TEST(gc_steam_installed_games_without_steams_own_tools)
{
	auto manifest = [](const std::string &appid, const std::string &name, const std::string &flags) {
		return "\"AppState\"\n{\n\t\"appid\"\t\t\"" + appid + "\"\n\t\"Universe\"\t\t\"1\"\n\t\"name\"\t\t\"" + name
			+ "\"\n\t\"StateFlags\"\t\t\"" + flags + "\"\n}\n";
	};
	GcGame g;
	CHECK(SteamGameFromManifest(manifest("1145360", "Hades", "4"), g) && g.appid == 1145360 && g.name == "Hades");
	// Being updated still counts; being downloaded first does not
	CHECK(SteamGameFromManifest(manifest("367520", "Hollow Knight", "1030"), g));
	CHECK(!SteamGameFromManifest(manifest("570", "Dota 2", "1026"), g));
	CHECK(!SteamGameFromManifest(manifest("1493710", "Proton Experimental", "4"), g));
	CHECK(!SteamGameFromManifest(manifest("2805730", "Proton 9.0", "4"), g));
	CHECK(!SteamGameFromManifest(manifest("1628350", "Steam Linux Runtime 3.0 (sniper)", "4"), g));
	CHECK(!SteamGameFromManifest(manifest("228980", "Steamworks Common Redistributables", "4"), g));
	CHECK(!SteamGameFromManifest(manifest("abc", "Broken", "4"), g));
	CHECK(!SteamGameFromManifest("\"AppState\" { \"appid\" \"10\" ", g));
	// A game whose name only begins like Proton's is a game
	CHECK(SteamGameFromManifest(manifest("4242", "Protonopia", "4"), g));
	std::vector<GcGame> games = { { 3, "celeste" }, { 1, "Hades" }, { 2, "Balatro" }, { 1, "Hades" }, { 4, "Celeste 64" } };
	SortSteamGames(games);
	CHECK(games.size() == 4);
	CHECK(games[0].name == "Balatro" && games[1].name == "celeste" && games[2].name == "Celeste 64" && games[3].name == "Hades");
}

// ---------------------------------------------------------------- pictures: original and smaller

TEST(picture_messages_round_trip)
{
	PictureRequest req;
	req.choice = PictureChoice::Smaller;
	req.flags = kPictureCannotDecodeOriginal;
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WritePictureRequest(w, req);
	PictureRequest back;
	ByteReader r(buf.data(), buf.size());
	CHECK(ReadPictureRequest(r, back) && back.choice == PictureChoice::Smaller && back.flags == kPictureCannotDecodeOriginal);
	// a choice of a later version is not taken
	buf[0] = 9;
	ByteReader bad(buf.data(), buf.size());
	CHECK(!ReadPictureRequest(bad, back));

	PictureState st;
	st.choice = PictureChoice::Auto;
	st.step = PictureStep::Smaller;
	st.target = PictureStep::Original;
	st.reason = PictureReason::AutoTrying;
	st.flags = kPictureOffered;
	st.retry_ms = 41000;
	st.original = { VideoCodec::H265, 1920, 1080, 60, 0 };
	st.smaller = { VideoCodec::H264, 1280, 720, 60, 4500 };
	buf.clear();
	ByteWriter w2(buf);
	WritePictureState(w2, st);
	buf.push_back(0x77); // what a later version adds is not read
	PictureState got;
	ByteReader r2(buf.data(), buf.size());
	CHECK(ReadPictureState(r2, got) && got == st);
	// a reason of a later version reads as the one that says least
	buf[3] = 200;
	ByteReader r3(buf.data(), buf.size());
	CHECK(ReadPictureState(r3, got) && got.reason == PictureReason::Chosen);
	// a step that does not exist is refused
	buf[1] = 2;
	ByteReader r4(buf.data(), buf.size());
	CHECK(!ReadPictureState(r4, got));
}

TEST(picture_steps_number_apart)
{
	CHECK(FrameStep(1) == PictureStep::Original && FrameStep(kFrameSeqMask) == PictureStep::Original);
	CHECK(FrameStep((1u << kFrameStepShift) | 5) == PictureStep::Smaller);
	CHECK(ConfigStep(0x7fff) == PictureStep::Original && ConfigStep(0x8001) == PictureStep::Smaller);

	uint16_t w = 0, h = 0;
	SmallerPictureSize(1920, 1080, w, h);
	CHECK(w == 1280 && h == 720);
	SmallerPictureSize(3840, 2160, w, h);
	CHECK(w == 1280 && h == 720);
	SmallerPictureSize(1280, 720, w, h);
	CHECK(w == 960 && h == 540);
	SmallerPictureSize(0, 0, w, h);
	CHECK(w == 1280 && h == 720);
	SmallerPictureSize(2560, 1080, w, h); // wide: the same shape, width a multiple of 16
	CHECK(h == 720 && w % 16 == 0 && w >= 1696 && w <= 1712);
	CHECK(SmallerPictureKbps(1280, 720, 60) == 4500);
	CHECK(SmallerPictureKbps(1280, 720, 30) < 4500 && SmallerPictureKbps(1280, 720, 30) >= 1500);
	CHECK(SmallerPictureKbps(960, 540, 60) < 4500);

	auto h264 = H264Config();
	CHECK(CodecOfConfig(h264.data(), h264.size(), VideoCodec::H265) == VideoCodec::H264);
	std::vector<uint8_t> h265 = { 0, 0, 0, 1, 0x40, 0x01, 0x0c, 0, 0, 0, 1, 0x42, 0x01, 0x01 };
	CHECK(CodecOfConfig(h265.data(), h265.size(), VideoCodec::H264) == VideoCodec::H265);
	CHECK(CodecOfConfig(h265.data(), h265.size(), VideoCodec::H265Hdr) == VideoCodec::H265Hdr);
	CHECK(CodecOfConfig(nullptr, 0, VideoCodec::H265) == VideoCodec::H265);
}

TEST(assembler_takes_only_its_step)
{
	FrameAssembler a;
	a.SetStep(static_cast<int>(PictureStep::Original));
	auto feed = [&](uint32_t seq, bool key) {
		auto frame = key ? H264Key(100, seq) : H264Delta(100, seq);
		VideoFragmentHeader h;
		h.frame_seq = seq;
		h.frag_count = 1;
		h.total_size = static_cast<uint32_t>(frame.size());
		h.flags = key ? kVideoKey : 0;
		a.OnFragment(h, frame.data(), frame.size(), 0);
	};
	const uint32_t smaller = 1u << kFrameStepShift;
	feed(10, true);
	feed(11, false);
	// a frame of the other step, sent again late: not taken, nothing waits for the frames in between
	feed(smaller | 40, false);
	feed(12, false);
	AssembledFrame f;
	size_t n = 0;
	while(a.PopReady(f))
		n++;
	CHECK(n == 3 && !a.WaitingForKey());
	std::vector<NackEntry> nacks;
	bool need_key = false;
	a.Poll(1000, nacks, need_key);
	CHECK(nacks.empty() && !need_key);

	// switched: frames of the smaller step from its key frame on
	a.Reset();
	a.SetStep(static_cast<int>(PictureStep::Smaller));
	feed(13, false); // the original, late
	feed(smaller | 41, true);
	feed(smaller | 42, false);
	n = 0;
	while(a.PopReady(f))
	{
		CHECK(FrameStep(f.frame_seq) == PictureStep::Smaller);
		n++;
	}
	CHECK(n == 2);
}

TEST(assembler_asks_when_only_the_other_step_comes)
{
	FrameAssembler a;
	a.SetStep(static_cast<int>(PictureStep::Original));
	std::vector<NackEntry> nacks;
	bool need_key = false;
	auto feed = [&](uint32_t seq, bool key, uint64_t now) {
		auto frame = key ? H264Key(100, seq) : H264Delta(100, seq);
		VideoFragmentHeader h;
		h.frame_seq = seq;
		h.frag_count = 1;
		h.total_size = static_cast<uint32_t>(frame.size());
		h.flags = key ? kVideoKey : 0;
		h.capture_ms = static_cast<uint32_t>(now);
		a.OnFragment(h, frame.data(), frame.size(), now);
		a.Poll(now, nacks, need_key);
	};
	const uint32_t smaller = 1u << kFrameStepShift;
	uint64_t now = 1000;
	uint32_t seq = 10;
	feed(seq++, true, now);
	// Late ones of the step before between ours: nothing to ask for
	for(int i = 0; i < 40; i++)
	{
		feed(seq++, false, now += 16);
		CHECK(!need_key);
		feed(smaller | (100 + i), false, now += 1);
		CHECK(!need_key);
	}
	// Nothing at all for a while (a still picture), then one late one: neither
	feed(smaller | 200, false, now += 2000);
	CHECK(!need_key);
	a.Poll(now += 2000, nacks, need_key);
	CHECK(!need_key);
	feed(seq++, false, now);
	// Only the other step from here on: its parameter sets got lost, asked for until they are here
	int asked = 0;
	uint64_t first_ms = 0;
	const uint64_t switched = now;
	for(int i = 0; i < 125; i++)
	{
		feed(smaller | (300 + i), i == 0, now += 16);
		if(need_key && !asked++)
			first_ms = now - switched;
	}
	CHECK(first_ms >= 300 && first_ms <= 340);
	CHECK(asked == 4); // half a second apart
	// They are here: the key frame behind them starts the picture
	a.ResetForKeyOnItsWay(now);
	a.SetStep(static_cast<int>(PictureStep::Smaller));
	feed(smaller | 500, true, now += 5);
	CHECK(!need_key && !a.WaitingForKey());
}

TEST(assembler_waits_for_the_key_frame_of_a_switch)
{
	// Switched to another picture: its key frame comes right behind its parameter sets
	FrameAssembler a;
	a.ResetForKeyOnItsWay(1000);
	std::vector<NackEntry> nacks;
	bool need_key = true;
	a.Poll(1100, nacks, need_key);
	CHECK(!need_key && a.WaitingForKey());
	// It does not come: asked for after all
	a.Poll(1600, nacks, need_key);
	CHECK(need_key);
	// An ordinary start asks at once
	FrameAssembler b;
	b.Reset();
	b.Poll(1000, nacks, need_key);
	CHECK(need_key);
}

static AutoPicture::Config FastAuto()
{
	AutoPicture::Config c;
	c.settle_ms = 3000;
	return c;
}

TEST(auto_picture_one_hiccup_is_no_reason_to_move)
{
	AutoPicture a(FastAuto());
	uint64_t t = 1000000;
	a.Reset(t);
	CHECK(a.Want() == PictureStep::Original && a.Reason() == PictureReason::AutoSmooth);
	t += 5000;
	a.OnRestart(t);
	a.Tick(t);
	CHECK(a.Want() == PictureStep::Original);
	// the next one long after is another hiccup
	t += 25000;
	a.OnRestart(t);
	a.Tick(t);
	CHECK(a.Want() == PictureStep::Original);
	// but again within seconds: the connection cannot carry the original
	t += 4000;
	a.OnBehind(t);
	a.Tick(t);
	CHECK(a.Want() == PictureStep::Smaller && a.Reason() == PictureReason::AutoBehind && a.Moves() == 1);
}

TEST(auto_picture_ignores_trouble_while_it_settles)
{
	AutoPicture a(FastAuto());
	uint64_t t = 50000;
	a.Reset(t);
	// a start always takes a key frame or two
	a.OnRestart(t + 100);
	a.OnRestart(t + 900);
	a.OnRestart(t + 2500);
	a.Tick(t + 2600);
	CHECK(a.Want() == PictureStep::Original);
	// as does a switch
	t += 10000;
	a.OnSwitched(PictureStep::Original, t);
	a.OnRestart(t + 200);
	a.OnRestart(t + 1200);
	a.Tick(t + 1300);
	CHECK(a.Want() == PictureStep::Original);
}

TEST(auto_picture_tries_the_original_again_after_smooth_play)
{
	AutoPicture a(FastAuto());
	uint64_t t = 0;
	a.Reset(t);
	t = 10000;
	a.OnRestart(t);
	a.OnRestart(t + 1000);
	CHECK(a.Want() == PictureStep::Smaller);
	t += 1500;
	a.OnSwitched(PictureStep::Smaller, t);
	// trouble on the smaller picture too: the minute starts over
	a.OnRestart(t + 20000);
	a.Tick(t + 70000);
	CHECK(a.Want() == PictureStep::Smaller);
	CHECK(a.RetryInMs(t + 70000) > 0 && a.RetryInMs(t + 70000) <= 10000);
	a.Tick(t + 80000);
	CHECK(a.Want() == PictureStep::Original && a.Reason() == PictureReason::AutoTrying);
	CHECK(a.RetryInMs(t + 80000) == 0);
	// the original came; 45 seconds without trouble and the try has worked
	t += 80500;
	a.OnSwitched(PictureStep::Original, t);
	a.Tick(t + 44000);
	CHECK(a.Reason() == PictureReason::AutoTrying);
	a.Tick(t + 46000);
	CHECK(a.Want() == PictureStep::Original && a.Reason() == PictureReason::AutoSmooth);
	CHECK(a.RetryWaitMs() == 60000 && a.FailedTries() == 0);
}

TEST(auto_picture_waits_longer_after_each_failed_try)
{
	AutoPicture::Config c = FastAuto();
	AutoPicture a(c);
	uint64_t t = 0;
	a.Reset(t);
	t = 10000;
	a.OnRestart(t);
	a.OnRestart(t + 500);
	CHECK(a.Want() == PictureStep::Smaller);
	uint32_t expected = c.retry_ms;
	for(int round = 0; round < 8; round++)
	{
		// smooth on the smaller picture until the try
		a.OnSwitched(PictureStep::Smaller, t);
		CHECK(a.RetryWaitMs() == expected);
		t += expected;
		a.Tick(t);
		CHECK(a.Want() == PictureStep::Original);
		// the original fails again after a few seconds
		a.OnSwitched(PictureStep::Original, t);
		a.OnRestart(t + 5000);
		a.OnRestart(t + 8000);
		a.Tick(t + 8000);
		CHECK(a.Want() == PictureStep::Smaller && a.FailedTries() == static_cast<uint32_t>(round + 1));
		t += 8000;
		expected = std::min(c.max_retry_ms, expected * 2);
	}
	CHECK(a.RetryWaitMs() == c.max_retry_ms);
	// one try that holds starts the waiting over
	a.OnSwitched(PictureStep::Smaller, t);
	t += a.RetryWaitMs();
	a.Tick(t);
	a.OnSwitched(PictureStep::Original, t);
	a.Tick(t + c.trial_ms + 1);
	CHECK(a.Want() == PictureStep::Original && a.RetryWaitMs() == c.retry_ms);
}

TEST(auto_picture_does_not_flap_on_a_connection_that_cannot_carry_the_original)
{
	// Two hours of a connection that breaks the original every five seconds and carries the
	// smaller picture fine; the host switches as soon as Auto says (a key frame takes 100 ms)
	AutoPicture::Config c = FastAuto();
	AutoPicture a(c);
	uint64_t t = 0;
	a.Reset(t);
	PictureStep on = PictureStep::Original;
	uint64_t switch_at = 0;
	uint64_t last_switch = 0;
	uint64_t shortest_smaller = UINT64_MAX;
	int switches = 0;
	for(t = 100; t < 2ull * 3600 * 1000; t += 100)
	{
		if(on == PictureStep::Original && t % 5000 == 0)
			a.OnRestart(t);
		a.Tick(t);
		if(a.Want() != on && !switch_at)
			switch_at = t + 100;
		if(switch_at && t >= switch_at)
		{
			if(on == PictureStep::Smaller)
				shortest_smaller = std::min(shortest_smaller, t - last_switch);
			on = a.Want();
			a.OnSwitched(on, t);
			last_switch = t;
			switch_at = 0;
			switches++;
		}
	}
	std::printf("    %d switches in two hours, at least %llu s on the smaller picture each time\n", switches,
		static_cast<unsigned long long>(shortest_smaller / 1000));
	// down, up, down, ... with waits of 1, 2, 4, 8, 16, 16, ... minutes
	CHECK(switches >= 6 && switches <= 24);
	CHECK(shortest_smaller >= c.retry_ms);
	CHECK(a.RetryWaitMs() == c.max_retry_ms);
}

TEST(auto_picture_moves_on_steady_loss)
{
	AutoPicture::Config c = FastAuto();
	AutoPicture a(c);
	uint64_t t = 0;
	a.Reset(t);
	// 2 % lost: fine
	for(int i = 0; i < 10; i++)
	{
		a.OnSent(2000);
		a.OnNack(40);
		t += c.loss_window_ms;
		a.Tick(t);
	}
	CHECK(a.Want() == PictureStep::Original);
	// few fragments say nothing
	for(int i = 0; i < 3; i++)
	{
		a.OnSent(100);
		a.OnNack(50);
		t += c.loss_window_ms;
		a.Tick(t);
	}
	CHECK(a.Want() == PictureStep::Original);
	// 12 %, window after window
	a.OnSent(2000);
	a.OnNack(240);
	t += c.loss_window_ms;
	a.Tick(t);
	CHECK(a.Want() == PictureStep::Original);
	a.OnSent(2000);
	a.OnNack(240);
	t += c.loss_window_ms;
	a.Tick(t);
	CHECK(a.Want() == PictureStep::Smaller && a.Reason() == PictureReason::AutoLoss);
}

TEST(auto_picture_for_a_guest_that_cannot_decode_the_original)
{
	AutoPicture a(FastAuto());
	a.Reset(0);
	a.SetCannotDecode(true, 10);
	CHECK(a.Want() == PictureStep::Smaller && a.Reason() == PictureReason::AutoCannotDecode);
	a.Tick(3 * 3600 * 1000);
	CHECK(a.Want() == PictureStep::Smaller && a.RetryInMs(3 * 3600 * 1000) == 0);
	a.Reset(3 * 3600 * 1000); // and so it stays when it chooses Auto again
	CHECK(a.Want() == PictureStep::Smaller);
}

/** The host's own encoder of the smaller picture, as the app runs it. */
struct FakeSmaller
{
	TestHost &h;
	std::map<uint32_t, std::vector<uint8_t>> sent;
	uint32_t count = 0;
	int handled_keyframe_requests = 0;
	std::mt19937 rng{ 456 };
	bool config_sent = false;

	explicit FakeSmaller(TestHost &h) : h(h) {}

	static std::vector<uint8_t> Config() { return MakeNal({ 0x67 }, 16, 99); }

	void PushFrame()
	{
		if(h.smaller_wanted != 1)
		{
			config_sent = false;
			return;
		}
		// An encoder that starts gives its parameter sets first, then a key frame
		const bool key = !config_sent || h.smaller_keyframe_requests > handled_keyframe_requests;
		handled_keyframe_requests = h.smaller_keyframe_requests;
		if(!config_sent)
		{
			auto c = Config();
			h.host->PushSmallerVideo(c.data(), c.size());
			config_sent = true;
		}
		size_t size = key ? 8000 + rng() % 8000 : 500 + rng() % 3000;
		auto frame = key ? H264Key(size, rng()) : H264Delta(size, rng());
		sent[++count] = frame;
		h.host->PushSmallerVideo(frame.data(), frame.size());
	}
};

/** Which of two streams each frame a guest got came from: 'o' the console's, 's' the smaller one, '?' neither. */
static std::string FrameSources(TestGuest &g, FakeConsole &console, FakeSmaller &smaller)
{
	std::map<std::vector<uint8_t>, char> index;
	for(auto &e : console.sent)
		index[e.second] = 'o';
	for(auto &e : smaller.sent)
		index[e.second] = 's';
	std::lock_guard<std::mutex> lock(g.mutex);
	std::string out;
	for(const AssembledFrame &f : g.frames)
	{
		auto it = index.find(f.data);
		out.push_back(it == index.end() ? '?' : it->second);
	}
	return out;
}

static PictureState LastPicture(TestGuest &g)
{
	PictureState p;
	g.client->Picture(p);
	return p;
}

static std::function<void(ClientConfig &)> Choosing(PictureChoice choice)
{
	return [choice](ClientConfig &c) { c.picture.choice = choice; };
}

TEST(net_picture_each_guest_gets_the_step_it_chose)
{
	TestHost h(4, {}, [](HostConfig &c) { c.offer_smaller = true; });
	FakeConsole console(h);
	FakeSmaller smaller(h);
	console.PushConfig();
	TestGuest a(h.MakeInvite(), "Small", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Smaller));
	TestGuest b(h.MakeInvite(), "Big", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Original));
	TestGuest c(h.MakeInvite(), "Auto");
	CHECK(a.Connect() && b.Connect() && c.Connect());
	CHECK(WaitFor([&] { return h.smaller_wanted == 1; }, 3000));

	auto both = [&] {
		console.PushFrame();
		smaller.PushFrame();
	};
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
	auto enough = [&] {
		const std::string sa = FrameSources(a, console, smaller);
		return LastPicture(a).step == PictureStep::Smaller && std::count(sa.begin(), sa.end(), 's') >= 40
			&& b.FrameCount() >= 40 && c.FrameCount() >= 40;
	};
	while(!enough() && std::chrono::steady_clock::now() < deadline)
	{
		both();
		SleepMs(8);
	}
	CHECK(enough());
	const std::string sa = FrameSources(a, console, smaller);
	const std::string sb = FrameSources(b, console, smaller);
	const std::string sc = FrameSources(c, console, smaller);
	// The one who asked for the smaller picture: perhaps the console's at first, then the smaller one only
	const size_t first_small = sa.find('s');
	CHECK(first_small != std::string::npos && sa.find_first_not_of('s', first_small) == std::string::npos);
	CHECK(sa.find('?') == std::string::npos);
	{
		std::lock_guard<std::mutex> lock(a.mutex);
		CHECK(first_small < a.frames.size() && a.frames[first_small].key);
	}
	// The others: the console's own, all of it
	CHECK(sb.find_first_not_of('o') == std::string::npos && sc.find_first_not_of('o') == std::string::npos);
	CheckDecodable(b, console);
	CheckDecodable(c, console);
	// And each is told
	PictureState pa = LastPicture(a), pb = LastPicture(b), pc = LastPicture(c);
	CHECK(pa.step == PictureStep::Smaller && pa.reason == PictureReason::Chosen && (pa.flags & kPictureOffered));
	// The console's picture here is 1280x720: the smaller one has 540 lines
	CHECK(pa.smaller.width == 960 && pa.smaller.height == 540 && pa.smaller.codec == VideoCodec::H264 && pa.smaller.kbps > 0);
	CHECK(pb.step == PictureStep::Original && pb.reason == PictureReason::Chosen);
	CHECK(pc.step == PictureStep::Original && pc.reason == PictureReason::AutoSmooth && pc.choice == PictureChoice::Auto);
	std::vector<GuestInfo> guests = h.host->Guests();
	CHECK(guests.size() == 3 && guests[0].picture == PictureStep::Smaller && guests[0].picture_known
		&& guests[1].picture == PictureStep::Original);

	// Changing one's mind: back to the original at its next key frame; then nobody needs the encoder
	a.client->SetPicture(PictureRequest{ PictureChoice::Original, 0 });
	const auto back = std::chrono::steady_clock::now() + std::chrono::seconds(6);
	while(!(LastPicture(a).step == PictureStep::Original && h.smaller_wanted == 0) && std::chrono::steady_clock::now() < back)
	{
		both();
		SleepMs(8);
	}
	CHECK(LastPicture(a).step == PictureStep::Original && h.smaller_wanted == 0);
}

TEST(net_picture_lost_parameter_sets_are_asked_for)
{
	TestHost h(4, {}, [](HostConfig &c) { c.offer_smaller = true; });
	FakeConsole console(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Friend", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Original));
	CHECK(g.Connect());
	const auto stream = [&](const std::function<bool()> &done, int ms) { return KeepStreamingUntil({ &console }, done, ms); };
	CHECK(stream([&] { return g.FrameCount() >= 20; }, 5000));
	const auto configs = [&] {
		std::lock_guard<std::mutex> lock(g.mutex);
		return g.configs.size();
	};

	// The console's parameter sets change (another resolution), and neither they nor the key frame arrive. The key
	// frame is sent again, but the parameter sets come only with a new one
	const size_t before = configs();
	auto other = H264Config();
	other[5] ^= 0x01;
	h.host->SetSimulatedLoss(1.0);
	h.host->PushVideo(other.data(), other.size(), 0, false);
	console.PushFrame(true);
	h.host->SetSimulatedLoss(0.0);
	CHECK(stream([&] { return configs() > before; }, 4000));
	{
		std::lock_guard<std::mutex> lock(g.mutex);
		CHECK(g.configs.back() == other);
	}

	// Then nothing more is asked for
	SleepMs(300);
	stream([] { return false; }, 600);
	const int settled = h.keyframe_requests;
	stream([] { return false; }, 1500);
	CHECK(h.keyframe_requests == settled);
}

TEST(net_picture_a_switch_whose_parameter_sets_got_lost)
{
	TestHost h(4, {}, [](HostConfig &c) { c.offer_smaller = true; });
	FakeConsole console(h);
	FakeSmaller smaller(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Friend", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Original));
	CHECK(g.Connect());
	CHECK(KeepStreamingUntil({ &console }, [&] { return g.FrameCount() >= 20; }, 5000));

	// The host switches at the smaller picture's key frame, and that moment nothing arrives
	g.client->SetPicture(PictureRequest{ PictureChoice::Smaller, 0 });
	CHECK(KeepStreamingUntil({ &console }, [&] { return h.smaller_wanted == 1 && h.smaller_keyframe_requests > 0; }, 3000));
	h.host->SetSimulatedLoss(1.0);
	smaller.PushFrame();
	h.host->SetSimulatedLoss(0.0);
	const int asked = h.smaller_keyframe_requests;
	const auto shows_smaller = [&] { return FrameSources(g, console, smaller).find('s') != std::string::npos; };
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while(!shows_smaller() && std::chrono::steady_clock::now() < deadline)
	{
		console.PushFrame();
		smaller.PushFrame();
		SleepMs(16);
	}
	CHECK(shows_smaller());
	CHECK(h.smaller_keyframe_requests > asked);
	CHECK(h.smaller_keyframe_requests <= asked + 3);
}

TEST(net_a_key_frame_is_asked_for_until_it_is_here)
{
	TestHost h;
	FakeConsole console(h);
	console.PushConfig();
	TestGuest g(h.MakeInvite(), "Phone");
	CHECK(g.Connect());
	CHECK(KeepStreamingUntil({ &console }, [&] { return g.FrameCount() >= 20; }, 5000));
	const auto pictures = [&](int ms) {
		// The console goes on without a key frame, whatever is asked
		const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
		while(std::chrono::steady_clock::now() < end)
		{
			console.handled_keyframe_requests = h.keyframe_requests;
			console.PushFrame();
			SleepMs(16);
		}
	};
	// The decoder starts anew: its one request gets lost on the way
	pictures(1100);
	const int before = h.keyframe_requests;
	g.client->SetSimulatedLoss(1.0);
	g.client->RequestKeyframe();
	g.client->SetSimulatedLoss(0.0);
	pictures(1000);
	CHECK(h.keyframe_requests > before);
	// It is here: nobody asks any more
	console.PushFrame(true);
	SleepMs(100);
	const int after = h.keyframe_requests;
	pictures(1500);
	CHECK(h.keyframe_requests == after);
}

TEST(net_picture_browser_key_frames_come_from_its_own_step)
{
	WebTestHost t(4, JoinPolicy::Open, [](HostConfig &c) { c.offer_smaller = true; });
	Host &host = *t.h->host;
	t.Join(1, "Small");
	t.Join(2, "Big");
	t.Join(3, "Old"); // an app from before the choice: never says what it wants
	CHECK(WaitFor([&] { return host.Guests().size() == 3; }, 2000));
	auto choose = [&](uint64_t peer, PictureChoice choice) {
		std::vector<uint8_t> up{ static_cast<uint8_t>(PacketType::PictureUp) };
		ByteWriter w(up);
		WritePictureRequest(w, PictureRequest{ choice, 0 });
		t.FromBrowser(peer, up);
	};
	auto last_picture = [&](uint64_t peer) {
		PictureState p;
		auto sent = t.Sent(peer, PacketType::Picture);
		if(!sent.empty())
		{
			ByteReader r(sent.back().data() + 1, sent.back().size() - 1);
			ReadPictureState(r, p);
		}
		return p;
	};
	auto frames_of = [&](uint64_t peer, PictureStep step) {
		size_t n = 0;
		for(const auto &f : t.Sent(peer, PacketType::Video))
		{
			VideoFragmentHeader h;
			ByteReader r(f.data() + 1, f.size() - 1);
			if(ReadVideoFragmentHeader(r, h) && FrameStep(h.frame_seq) == step)
				n++;
		}
		return n;
	};
	auto configs_of = [&](uint64_t peer, PictureStep step) {
		size_t n = 0;
		for(const auto &f : t.Sent(peer, PacketType::VideoConfig))
		{
			ByteReader r(f.data() + 1, f.size() - 1);
			if(ConfigStep(r.U16()) == step)
				n++;
		}
		return n;
	};
	choose(1, PictureChoice::Smaller);
	choose(2, PictureChoice::Original);
	CHECK(WaitFor([&] { return t.h->smaller_wanted == 1; }, 2000));
	CHECK(last_picture(1).target == PictureStep::Smaller && last_picture(1).step == PictureStep::Original);
	CHECK(t.Count(3, PacketType::Picture) == 0);

	auto console_config = H264Config();
	auto key = H264Key(3000, 1);
	auto delta = H264Delta(1500, 2);
	auto small_config = FakeSmaller::Config();
	auto small_key = H264Key(2000, 3);
	auto small_delta = H264Delta(700, 4);
	host.PushVideo(console_config.data(), console_config.size(), 0, false);
	host.PushVideo(key.data(), key.size(), 0, false);
	// Until its first key frame, the smaller picture reaches nobody, and the one waiting for it keeps the console's
	host.PushSmallerVideo(small_config.data(), small_config.size());
	host.PushSmallerVideo(small_delta.data(), small_delta.size());
	CHECK(configs_of(1, PictureStep::Smaller) == 0 && frames_of(1, PictureStep::Smaller) == 0);
	CHECK(frames_of(1, PictureStep::Original) == VideoFragmentCount(key.size()));
	host.PushSmallerVideo(small_key.data(), small_key.size());
	CHECK(configs_of(1, PictureStep::Smaller) == 1 && frames_of(1, PictureStep::Smaller) == VideoFragmentCount(small_key.size()));
	host.PushSmallerVideo(small_delta.data(), small_delta.size());
	host.PushVideo(delta.data(), delta.size(), 0, false);
	CHECK(frames_of(1, PictureStep::Original) == VideoFragmentCount(key.size())); // no more of the console's
	CHECK(frames_of(1, PictureStep::Smaller) == VideoFragmentCount(small_key.size()) + VideoFragmentCount(small_delta.size()));
	for(uint64_t peer : { 2, 3 })
	{
		CHECK(frames_of(peer, PictureStep::Smaller) == 0 && configs_of(peer, PictureStep::Smaller) == 0);
		CHECK(frames_of(peer, PictureStep::Original) == VideoFragmentCount(key.size()) + VideoFragmentCount(delta.size()));
	}
	CHECK(WaitFor([&] { return last_picture(1).step == PictureStep::Smaller; }, 2000));

	// Its picture breaks: the key frame comes from the host's encoder, the console is not asked
	SleepMs(450);
	const int console_before = t.h->keyframe_requests;
	const int smaller_before = t.h->smaller_keyframe_requests;
	t.FromBrowser(1, { static_cast<uint8_t>(PacketType::KeyframeRequest) });
	CHECK(WaitFor([&] { return t.h->smaller_keyframe_requests > smaller_before; }, 2000));
	SleepMs(50);
	CHECK(t.h->keyframe_requests == console_before);
	// The others' go to the console
	t.FromBrowser(2, { static_cast<uint8_t>(PacketType::KeyframeRequest) });
	CHECK(WaitFor([&] { return t.h->keyframe_requests > console_before; }, 2000));

	// Back to the original: it waits for the console's key frame and keeps the smaller picture until then
	choose(1, PictureChoice::Original);
	CHECK(WaitFor([&] { return last_picture(1).target == PictureStep::Original; }, 2000));
	const size_t small_so_far = frames_of(1, PictureStep::Smaller);
	host.PushSmallerVideo(small_delta.data(), small_delta.size());
	CHECK(frames_of(1, PictureStep::Smaller) == small_so_far + VideoFragmentCount(small_delta.size()));
	const size_t original_so_far = frames_of(1, PictureStep::Original);
	host.PushVideo(delta.data(), delta.size(), 0, false);
	CHECK(frames_of(1, PictureStep::Original) == original_so_far);
	host.PushVideo(key.data(), key.size(), 0, false);
	CHECK(frames_of(1, PictureStep::Original) == original_so_far + VideoFragmentCount(key.size()));
	CHECK(configs_of(1, PictureStep::Original) >= 2);
	host.PushSmallerVideo(small_delta.data(), small_delta.size());
	CHECK(frames_of(1, PictureStep::Smaller) == small_so_far + VideoFragmentCount(small_delta.size()));
	CHECK(WaitFor([&] { return t.h->smaller_wanted == 0; }, 2000));
}

TEST(net_picture_not_offered_or_not_available)
{
	WebTestHost t;
	Host &host = *t.h->host;
	t.Join(1, "Small");
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));
	std::vector<uint8_t> up{ static_cast<uint8_t>(PacketType::PictureUp) };
	ByteWriter w(up);
	WritePictureRequest(w, PictureRequest{ PictureChoice::Smaller, 0 });
	t.FromBrowser(1, up);
	auto last_picture = [&] {
		PictureState p;
		auto sent = t.Sent(1, PacketType::Picture);
		if(!sent.empty())
		{
			ByteReader r(sent.back().data() + 1, sent.back().size() - 1);
			ReadPictureState(r, p);
		}
		return p;
	};
	// Off (the host's setting): the original, and it is told why
	CHECK(WaitFor([&] { return t.Count(1, PacketType::Picture) > 0; }, 2000));
	PictureState p = last_picture();
	CHECK(p.reason == PictureReason::NotOffered && p.target == PictureStep::Original && !(p.flags & kPictureOffered));
	CHECK(p.choice == PictureChoice::Smaller && p.smaller.width == 0);
	SleepMs(50);
	CHECK(t.h->smaller_wanted == -1 && t.h->smaller_keyframe_requests == 0);

	// On: wanted at once
	host.SetOfferSmaller(true);
	CHECK(WaitFor([&] { return t.h->smaller_wanted == 1; }, 2000));
	CHECK(WaitFor([&] { return last_picture().target == PictureStep::Smaller && (last_picture().flags & kPictureOffered); }, 2000));
	// The app cannot make it: the original, for now
	host.SmallerUnavailable("no encoder");
	CHECK(WaitFor([&] { return t.h->smaller_wanted == 0; }, 2000));
	p = last_picture();
	CHECK(p.reason == PictureReason::Unavailable && p.target == PictureStep::Original && (p.flags & kPictureOffered));
	// Switched off and on again: another chance
	host.SetOfferSmaller(false);
	host.SetOfferSmaller(true);
	CHECK(WaitFor([&] { return t.h->smaller_wanted == 1; }, 2000));
}

TEST(net_picture_auto_moves_a_browser_that_keeps_falling_behind)
{
	WebTestHost t(4, JoinPolicy::Open, [](HostConfig &c) {
		c.offer_smaller = true;
		c.auto_picture.settle_ms = 0;
	});
	Host &host = *t.h->host;
	const uint64_t peer = 4;
	t.Join(peer, "Slow");
	CHECK(WaitFor([&] { return host.Guests().size() == 1; }, 2000));
	std::vector<uint8_t> up{ static_cast<uint8_t>(PacketType::PictureUp) };
	ByteWriter w(up);
	WritePictureRequest(w, PictureRequest{ PictureChoice::Auto, 0 });
	t.FromBrowser(peer, up);
	auto config = H264Config();
	auto key = H264Key(3000, 1);
	auto delta = H264Delta(1500, 2);
	host.PushVideo(config.data(), config.size(), 0, false);
	host.PushVideo(key.data(), key.size(), 0, false);
	auto pile = [&](size_t bytes) {
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->buffered[peer] = bytes;
	};
	// Twice its connection cannot keep up, each time after the picture had started over
	for(int round = 0; round < 2; round++)
	{
		pile(50000);
		host.PushVideo(delta.data(), delta.size(), 0, false);
		SleepMs(320);
		host.PushVideo(delta.data(), delta.size(), 0, false); // held back from here on
		pile(0);
		SleepMs(30);
		host.PushVideo(key.data(), key.size(), 0, false);
	}
	CHECK(WaitFor([&] { return t.h->smaller_wanted == 1; }, 2000));
	PictureState p;
	CHECK(WaitFor([&] {
		auto sent = t.Sent(peer, PacketType::Picture);
		if(sent.empty())
			return false;
		ByteReader r(sent.back().data() + 1, sent.back().size() - 1);
		return ReadPictureState(r, p) && p.target == PictureStep::Smaller;
	}, 2000));
	CHECK(p.reason == PictureReason::AutoBehind && p.choice == PictureChoice::Auto);
}

TEST(net_relay_sends_each_picture_up_once)
{
	TestRelay r;
	auto hp = HostWithRelay(r, 4, [](HostConfig &c) { c.offer_smaller = true; });
	TestHost &h = *hp;
	FakeConsole console(h);
	FakeSmaller smaller(h);
	console.PushConfig();
	TestGuest a(r.InviteFor(h), "Ann", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Smaller));
	TestGuest b(r.InviteFor(h), "Ben", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Smaller));
	TestGuest c(r.InviteFor(h), "Cleo", kWantAll, 3000, {}, 0, 1500, Choosing(PictureChoice::Original));
	CHECK(a.Connect() && b.Connect() && c.Connect());
	// Both on the smaller picture first
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(6);
	while(!(LastPicture(a).step == PictureStep::Smaller && LastPicture(b).step == PictureStep::Smaller && c.FrameCount() > 0)
		&& std::chrono::steady_clock::now() < deadline)
	{
		console.PushFrame();
		smaller.PushFrame();
		SleepMs(8);
	}
	CHECK(LastPicture(a).step == PictureStep::Smaller && LastPicture(b).step == PictureStep::Smaller);
	SleepMs(100);
	const RelayStatus before = r.relay->Status();
	const size_t a0 = a.FrameCount(), b0 = b.FrameCount(), c0 = c.FrameCount();
	uint64_t original_bytes = 0, smaller_bytes = 0;
	const int total = 120;
	for(int i = 0; i < total; i++)
	{
		console.PushFrame();
		smaller.PushFrame();
		original_bytes += console.sent[console.count].size();
		smaller_bytes += smaller.sent[smaller.count].size();
		SleepMs(4);
	}
	CHECK(WaitFor([&] {
		return a.FrameCount() >= a0 + total && b.FrameCount() >= b0 + total && c.FrameCount() >= c0 + total;
	}, 4000));
	SleepMs(100);
	const RelayStatus after = r.relay->Status();
	const double up = static_cast<double>(after.bytes_from_host - before.bytes_from_host);
	const double down = static_cast<double>(after.bytes_to_guests - before.bytes_to_guests);
	std::printf("    pictures: %llu bytes original, %llu smaller; %.0f up the trunk, %.0f to the guests\n",
		static_cast<unsigned long long>(original_bytes), static_cast<unsigned long long>(smaller_bytes), up, down);
	// Up: each picture once (with headers, a little audio and state); down: the smaller one twice
	CHECK(up > 0.95 * static_cast<double>(original_bytes + smaller_bytes));
	CHECK(up < 1.25 * static_cast<double>(original_bytes + smaller_bytes));
	CHECK(down > 0.95 * static_cast<double>(original_bytes + 2 * smaller_bytes));
	const std::string sa = FrameSources(a, console, smaller);
	CHECK(sa.substr(a0).find_first_not_of('s') == std::string::npos);
	const std::string sc = FrameSources(c, console, smaller);
	CHECK(sc.find_first_not_of('o') == std::string::npos);
}


// ---------------------------------------------------------------- emotes

TEST(packs_come_as_data_with_their_names_and_feelings)
{
	using namespace coplay;
	const std::vector<std::string> names = { "first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth" };
	const std::vector<std::string> feelings = { "gg", "laugh", "cheer", "cheer", "surprise", "", "", "cheer" };
	// unknown until its file's data is told
	CHECK(EmoteName("test-look", 0).empty());
	CHECK(EmoteNightName("test-look", 0).empty());
	CHECK(SetEmotePackData("test-look", names, feelings));
	CHECK(EmoteName("test-look", 0) == "first");
	CHECK(EmoteName("test-look", 7) == "eighth");
	CHECK(EmoteName("test-look", 8).empty());
	// the game night reads the feeling where the pack names one, else the id
	CHECK(EmoteNightName("test-look", 1) == "laugh");
	CHECK(EmoteNightName("test-look", 5) == "sixth");
	CHECK(Highlights::Feeling(EmoteNightName("test-look", 2)) == Highlights::Kind::Cheer);
	CHECK(Highlights::Feeling(EmoteNightName("test-look", 4)) == Highlights::Kind::Surprise);
	CHECK(Highlights::Feeling(EmoteNightName("test-look", 0)) == Highlights::Kind::GG);
	// the free pack keeps its names and comes first; the others after it, once
	CHECK(EmoteNightName("free", 2) == "fire");
	std::vector<std::string> ids = EmotePackIds();
	CHECK(ids.front() == "free");
	CHECK(std::count(ids.begin(), ids.end(), "test-look") == 1);
	CHECK(SetEmotePackData("test-look", names, feelings));
	ids = EmotePackIds();
	CHECK(std::count(ids.begin(), ids.end(), "test-look") == 1);
	// the premium and earned packs come as data too (the app knows the free one only), never the free one again
	CHECK(kEmotePackCount == 1 && std::string(kEmotePacks[0].id) == "free");
	CHECK(EmoteName("test-earned", 0).empty());
	CHECK(SetEmotePackData("test-earned", names, feelings));
	CHECK(EmoteName("test-earned", 7) == "eighth");
	CHECK(!SetEmotePackData("free", names, feelings));
	CHECK(EmoteName("free", 0) == "gg");
	// your game night: the free pack's feelings by their ids, the others' by the word their file names
	CHECK(Highlights::Feeling("gg") == Highlights::Kind::GG && Highlights::Feeling("clap") == Highlights::Kind::Cheer
		&& Highlights::Feeling("shock") == Highlights::Kind::Surprise && Highlights::Feeling("sixth") == Highlights::Kind::Loud);
	CHECK(!SetEmotePackData("Bad Id", names, feelings));
	CHECK(!SetEmotePackData("short", { "a", "b" }, { "", "" }));
	std::vector<std::string> odd = feelings;
	odd[3] = "angry";
	CHECK(!SetEmotePackData("odd", names, odd));
	std::vector<std::string> spaced = names;
	spaced[0] = "with a space";
	CHECK(!SetEmotePackData("spaced", spaced, feelings));
}

TEST(emote_packets_round_trip)
{
	EmoteUp up;
	up.id = 0xBEEF;
	up.pack = "neon";
	up.index = 7;
	up.proof = "psrpt-o1.abc.def";
	for(size_t i = 0; i < up.sig.size(); i++)
		up.sig[i] = static_cast<uint8_t>(i * 3);
	std::vector<uint8_t> buf;
	ByteWriter w(buf);
	WriteEmoteUp(w, up);
	ByteReader r(buf.data(), buf.size());
	EmoteUp back;
	CHECK(ReadEmoteUp(r, back) && back.id == up.id && back.pack == "neon" && back.index == 7 && back.proof == up.proof
		&& back.sig == up.sig);

	// The free pack goes without proof and signature: small
	EmoteUp free_up;
	free_up.id = 1;
	free_up.pack = kFreeEmotePack;
	free_up.index = 0;
	std::vector<uint8_t> small;
	ByteWriter sw(small);
	WriteEmoteUp(sw, free_up);
	CHECK(small.size() == 2 + 1 + 4 + 1 + 2);
	ByteReader sr(small.data(), small.size());
	CHECK(ReadEmoteUp(sr, back) && back.proof.empty() && back.pack == "free");

	Emote e;
	e.slot = 3;
	e.id = 42;
	e.pack = "free";
	e.index = 5;
	std::vector<uint8_t> eb;
	ByteWriter ew(eb);
	WriteEmote(ew, e);
	// What a later version adds after it is not read
	eb.push_back(0x99);
	ByteReader er(eb.data(), eb.size());
	Emote eback;
	CHECK(ReadEmote(er, eback) && eback.slot == 3 && eback.id == 42 && eback.pack == "free" && eback.index == 5);

	// No such emote: a ninth, a pack's id that cannot be one, cut short
	auto reads = [](const std::string &pack, uint8_t index) {
		Emote x;
		x.pack = pack;
		x.index = index;
		std::vector<uint8_t> b;
		ByteWriter xw(b);
		WriteEmote(xw, x);
		ByteReader xr(b.data(), b.size());
		Emote y;
		return ReadEmote(xr, y);
	};
	CHECK(reads("neon-2", 7));
	CHECK(!reads("neon", kEmotesPerPack));
	CHECK(!reads("", 0) && !reads("Neon", 0) && !reads("ne on", 0) && !reads(std::string(kMaxEmotePack + 1, 'a'), 0));
	ByteReader cut(buf.data(), buf.size() - 10);
	CHECK(!ReadEmoteUp(cut, back));
}

TEST(emote_pack_proofs_are_for_one_pack_one_installation_one_session)
{
	std::array<uint8_t, 32> server_seed;
	InstallationPublicKey server_pub;
	InstallationPrivateKey ann_priv, ben_priv;
	InstallationPublicKey ann_pub, ben_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub) && GenerateInstallationKey(ann_priv, ann_pub)
		&& GenerateInstallationKey(ben_priv, ben_pub));
	const std::string pub_text = InstallationKeyToText(server_pub);
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	OwnershipProof p;
	p.installation = InstallationKeyToText(ann_pub);
	p.kind = "emote";
	p.id = "neon";
	p.issued = now - 10;
	p.expires = now + 3600;
	const std::string proof = IssueOwnershipProof(server_seed, p);
	OwnershipProof read;
	CHECK(CheckOwnershipProof(proof, pub_text, now, &read) == OwnershipCheck::Valid && read.kind == "emote" && read.id == "neon");

	std::array<uint8_t, 16> nonce{}, other_nonce{};
	RandomBytes(nonce.data(), nonce.size());
	RandomBytes(other_nonce.data(), other_nonce.size());
	InstallationSignature sig, ben_sig, other_pack_sig;
	CHECK(SignWithInstallation(ann_priv, EmoteChallenge(nonce, "neon"), sig));
	CHECK(SignWithInstallation(ben_priv, EmoteChallenge(nonce, "neon"), ben_sig));
	CHECK(SignWithInstallation(ann_priv, EmoteChallenge(nonce, "gold"), other_pack_sig));
	CHECK(CheckEmoteProof(proof, sig, nonce, "neon", pub_text, now));
	// Another pack, another session, another installation, too late, another kind of proof
	CHECK(!CheckEmoteProof(proof, sig, nonce, "gold", pub_text, now));
	CHECK(!CheckEmoteProof(proof, other_pack_sig, nonce, "gold", pub_text, now));
	CHECK(!CheckEmoteProof(proof, sig, other_nonce, "neon", pub_text, now));
	CHECK(!CheckEmoteProof(proof, ben_sig, nonce, "neon", pub_text, now));
	CHECK(!CheckEmoteProof(proof, sig, nonce, "neon", pub_text, now + 7200));
	p.kind = "skin";
	CHECK(!CheckEmoteProof(IssueOwnershipProof(server_seed, p), sig, nonce, "neon", pub_text, now));
	// Not the words of the other challenges
	CHECK(EmoteChallenge(nonce, "neon") != SupporterChallenge(nonce));
	CHECK(EmoteChallenge(nonce, "neon") != EmoteChallenge(nonce, "neon2"));
	CHECK(!CheckEmoteProof("", sig, nonce, "neon", pub_text, now));
}

/** How many of these emotes (slot, pack, index) there are. */
static size_t CountEmotes(const std::vector<Emote> &list, uint8_t slot, const std::string &pack, uint8_t index)
{
	size_t n = 0;
	for(const Emote &e : list)
		n += e.slot == slot && e.pack == pack && e.index == index;
	return n;
}

TEST(net_emotes_reach_everybody_once)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "Ann");
	TestGuest b(h.MakeInvite(), "Ben");
	CHECK(a.Connect() && b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t sa = a.client->Welcome().slot;

	// Ann's: at once on her own screen, then at Ben's and the host's, each once though sent twice
	CHECK(a.client->SendEmote(kFreeEmotePack, 2));
	CHECK(CountEmotes(a.Emotes(), sa, "free", 2) == 1);
	CHECK(WaitFor([&] { return CountEmotes(b.Emotes(), sa, "free", 2) == 1 && CountEmotes(h.Emotes(), sa, "free", 2) == 1; }, 1000));
	SleepMs(3 * kEmoteRepeatMs + 100);
	CHECK(CountEmotes(a.Emotes(), sa, "free", 2) == 1 && CountEmotes(b.Emotes(), sa, "free", 2) == 1);
	CHECK(CountEmotes(h.Emotes(), sa, "free", 2) == 1);

	// No more than one a second
	CHECK(!a.client->SendEmote(kFreeEmotePack, 3));
	CHECK(!a.client->SendEmote(kFreeEmotePack, 9));
	CHECK(!a.client->SendEmote("Not A Pack", 1));

	// The host's own, to everybody
	CHECK(h.host->SendEmote(kFreeEmotePack, 0));
	CHECK(!h.host->SendEmote(kFreeEmotePack, 1));
	CHECK(CountEmotes(h.Emotes(), 0, "free", 0) == 1);
	CHECK(WaitFor([&] { return CountEmotes(a.Emotes(), 0, "free", 0) == 1 && CountEmotes(b.Emotes(), 0, "free", 0) == 1; }, 1000));

	// A second later both may again; a pack this app may not know is passed on all the same
	SleepMs(kEmoteGapMs);
	CHECK(a.client->SendEmote(kFreeEmotePack, 3));
	CHECK(h.host->SendEmote("from-later", 1));
	CHECK(WaitFor([&] { return CountEmotes(b.Emotes(), sa, "free", 3) == 1 && CountEmotes(b.Emotes(), 0, "from-later", 1) == 1; }, 1000));
	SleepMs(300);
	CHECK(b.Emotes().size() == 4);
}

TEST(net_a_saved_clip_is_told_to_everybody_once)
{
	TestHost h;
	TestGuest a(h.MakeInvite(), "Ann");
	TestGuest b(h.MakeInvite(), "Ben");
	CHECK(a.Connect() && b.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t sa = a.client->Welcome().slot;
	const auto count = [](const std::vector<ClipNews> &clips, uint8_t slot, uint8_t seconds) {
		return std::count_if(clips.begin(), clips.end(), [=](const ClipNews &c) { return c.slot == slot && c.seconds == seconds; });
	};
	// Ann's: to Ben and the host, each once though sent twice; to herself it is no news
	a.client->TellClip(30);
	CHECK(WaitFor([&] { return count(b.Clips(), sa, 30) == 1 && count(h.Clips(), sa, 30) == 1; }, 1000));
	SleepMs(3 * kEmoteRepeatMs + 100);
	CHECK(count(b.Clips(), sa, 30) == 1 && count(h.Clips(), sa, 30) == 1 && a.Clips().empty());
	// The host's own, to everybody
	h.host->TellClip(12);
	CHECK(WaitFor([&] { return count(a.Clips(), 0, 12) == 1 && count(b.Clips(), 0, 12) == 1; }, 1000));
	SleepMs(3 * kEmoteRepeatMs + 100);
	CHECK(a.Clips().size() == 1 && b.Clips().size() == 2 && h.Clips().size() == 1);
	// Emotes go on as before beside it
	CHECK(a.client->SendEmote(kFreeEmotePack, 2));
	CHECK(WaitFor([&] { return CountEmotes(b.Emotes(), sa, "free", 2) == 1; }, 1000));
}

TEST(net_host_passes_one_emote_a_second_of_each_player_and_each_once)
{
	TestHost h;
	TestGuest watcher(h.MakeInvite(), "Watcher");
	CHECK(watcher.Connect());
	RawGuest m;
	CHECK(m.Join(h.MakeInvite()));
	CHECK(WaitFor([&] { return h.host->Guests().size() == 2; }, 2000));
	const uint8_t slot = m.welcome.slot;
	auto send = [&](uint16_t id, uint8_t index) {
		EmoteUp up;
		up.id = id;
		up.pack = kFreeEmotePack;
		up.index = index;
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		WriteEmoteUp(w, up);
		m.Send(PacketType::EmoteUp, payload);
	};
	// A guest that does not wait: of five in a row, one; the same one again counts once
	send(10, 1);
	send(10, 1);
	send(11, 2);
	send(12, 3);
	send(13, 4);
	CHECK(WaitFor([&] { return CountEmotes(watcher.Emotes(), slot, "free", 1) == 1; }, 1000));
	SleepMs(400);
	CHECK(watcher.Emotes().size() == 1 && h.Emotes().size() == 1);
	// It passes the one it takes on to the sender as well
	std::vector<uint8_t> payload;
	CHECK(m.Receive(PacketType::Emote, payload, 1000));
	ByteReader r(payload.data(), payload.size());
	Emote e;
	CHECK(ReadEmote(r, e) && e.slot == slot && e.id == 10 && e.index == 1);
	// A second on, the next
	SleepMs(kEmoteGapMs);
	send(14, 5);
	CHECK(WaitFor([&] { return CountEmotes(watcher.Emotes(), slot, "free", 5) == 1; }, 1000));
	// What is no emote, or a type this host does not know, changes nothing: the guest stays
	m.Send(PacketType::EmoteUp, { 0, 1, 4, 'f', 'r', 'e', 'e', 8, 0, 0 });
	m.Send(static_cast<PacketType>(0x3E), { 1, 2, 3 });
	SleepMs(300);
	CHECK(watcher.Emotes().size() == 2 && h.host->Guests().size() == 2);
}

TEST(net_emotes_of_a_pack_only_from_who_owns_it)
{
	std::array<uint8_t, 32> server_seed, other_seed;
	InstallationPublicKey server_pub, other_pub;
	CHECK(GenerateInstallationKey(server_seed, server_pub) && GenerateInstallationKey(other_seed, other_pub));
	InstallationPrivateKey ann_priv, ben_priv, cleo_priv, sue_priv;
	InstallationPublicKey ann_pub, ben_pub, cleo_pub, sue_pub;
	CHECK(GenerateInstallationKey(ann_priv, ann_pub) && GenerateInstallationKey(ben_priv, ben_pub)
		&& GenerateInstallationKey(cleo_priv, cleo_pub) && GenerateInstallationKey(sue_priv, sue_pub));
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	auto proof_for = [&](const InstallationPublicKey &inst, const std::string &kind, const std::string &id,
						 const std::array<uint8_t, 32> &seed) {
		OwnershipProof p;
		p.installation = InstallationKeyToText(inst);
		p.kind = kind;
		p.id = id;
		p.issued = now - 10;
		p.expires = now + 3600;
		return IssueOwnershipProof(seed, p);
	};
	const std::string ann_neon = proof_for(ann_pub, "emote", "neon", server_seed);
	auto with_key = [](const InstallationPrivateKey &key, const std::string &supporter_proof = std::string()) {
		return [key, supporter_proof](ClientConfig &c) {
			c.installation_key = key;
			c.has_installation_key = true;
			c.supporter_proof = supporter_proof;
		};
	};
	TestHost h(6, {}, [&](HostConfig &c) { c.proof_public_key = InstallationKeyToText(server_pub); });
	TestGuest ann(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, with_key(ann_priv));
	TestGuest ben(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 0, 1500, with_key(ben_priv));
	TestGuest cleo(h.MakeInvite(), "Cleo", kWantAll, 3000, {}, 0, 1500, with_key(cleo_priv));
	// A supporter has every pack: her Hello proved it, her emotes need no proof of their own
	TestGuest sue(h.MakeInvite(), "Sue", kWantAll, 3000, {}, 0, 1500,
		with_key(sue_priv, proof_for(sue_pub, "supporter", kSupporterProofId, server_seed)));
	TestGuest dan(h.MakeInvite(), "Dan");
	CHECK(ann.Connect() && ben.Connect() && cleo.Connect() && sue.Connect() && dan.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 5; }, 3000));
	auto slot_of = [](TestGuest &g) { return g.client->Welcome().slot; };

	// Ann owns Neon Nights: hers pass, twice in a row too (the proof is checked once a session)
	CHECK(ann.client->SendEmote("neon", 4, ann_neon));
	CHECK(WaitFor([&] { return CountEmotes(dan.Emotes(), slot_of(ann), "neon", 4) == 1; }, 1000));
	SleepMs(kEmoteGapMs);
	CHECK(ann.client->SendEmote("neon", 5, ann_neon));
	CHECK(WaitFor([&] { return CountEmotes(dan.Emotes(), slot_of(ann), "neon", 5) == 1; }, 1000));
	// Ben has no proof, Cleo has Ann's in her installation, Ann's proof is not for another pack:
	// they show only on their own screens
	CHECK(ben.client->SendEmote("neon", 1));
	CHECK(cleo.client->SendEmote("neon", 1, ann_neon));
	SleepMs(kEmoteGapMs);
	CHECK(ann.client->SendEmote("gold", 1, ann_neon));
	CHECK(CountEmotes(ben.Emotes(), slot_of(ben), "neon", 1) == 1);
	// Sue supports the project; and everybody's free ones pass
	CHECK(sue.client->SendEmote("neon", 6));
	CHECK(WaitFor([&] { return CountEmotes(dan.Emotes(), slot_of(sue), "neon", 6) == 1; }, 1000));
	SleepMs(kEmoteGapMs);
	// ...but not Kindred: it is earned (Bring your friends), never sold, and needs its proof from her too
	CHECK(EmotePackEarned("kindred") && !EmotePackEarned("neon") && !EmotePackEarned(kFreeEmotePack));
	CHECK(sue.client->SendEmote("kindred", 2));
	SleepMs(kEmoteGapMs);
	CHECK(CountEmotes(dan.Emotes(), slot_of(sue), "kindred", 2) == 0);
	CHECK(sue.client->SendEmote("kindred", 3, proof_for(sue_pub, "emote", "kindred", server_seed)));
	CHECK(WaitFor([&] { return CountEmotes(dan.Emotes(), slot_of(sue), "kindred", 3) == 1; }, 1000));
	SleepMs(kEmoteGapMs);
	CHECK(ben.client->SendEmote(kFreeEmotePack, 1));
	CHECK(WaitFor([&] { return CountEmotes(dan.Emotes(), slot_of(ben), "free", 1) == 1; }, 1000));
	SleepMs(300);
	CHECK(CountEmotes(dan.Emotes(), slot_of(ben), "neon", 1) == 0);
	CHECK(CountEmotes(dan.Emotes(), slot_of(cleo), "neon", 1) == 0);
	CHECK(CountEmotes(dan.Emotes(), slot_of(ann), "gold", 1) == 0);
	CHECK(dan.Emotes().size() == 5);

	// A host without the proofs' key passes no pack but the free one
	TestHost plain;
	TestGuest a2(plain.MakeInvite(), "Ann", kWantAll, 3000, {}, 0, 1500, with_key(ann_priv));
	TestGuest d2(plain.MakeInvite(), "Dan");
	CHECK(a2.Connect() && d2.Connect());
	CHECK(WaitFor([&] { return plain.host->Guests().size() == 2; }, 2000));
	CHECK(a2.client->SendEmote("neon", 4, ann_neon));
	SleepMs(400);
	CHECK(d2.Emotes().empty());
}

TEST(meet_tally_fields)
{
	MeetTally t;
	CHECK(MeetTallyFields(t) == "&again=0");
	t.again = true;
	t.friends_in = 2;
	t.first_friend = true;
	t.friends_out = 1;
	CHECK(MeetTallyFields(t) == "&again=1&in=2&first=1&out=1");
	t.friends_in = 0;
	CHECK(MeetTallyFields(t) == "&again=1&out=1"); // the first friend waits until one is in
}

TEST(net_host_tells_the_days_totals)
{
	FakeMeetingPoint point;
	std::optional<HostMemory> memory;
	Secret secret = GenerateSecret();
	{
		TestHost h(4, {}, [&](HostConfig &c) { c.meet = TestMeet(point, {}); c.secret = secret; });
		CHECK(WaitFor([&] { return point.Notes("h") == 1; }, 3000));
		{
			TestGuest a(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 11);
			CHECK(a.Connect());
			CHECK(WaitFor([&] { return point.Told("in") == 1; }, 3000));
		}
		// The same friend again is no second one; another is
		CHECK(WaitFor([&] { return h.host->Guests().empty(); }, 3000));
		TestGuest again(h.MakeInvite(), "Ann", kWantAll, 3000, {}, 11);
		CHECK(again.Connect());
		TestGuest b(h.MakeInvite(), "Ben", kWantAll, 3000, {}, 12);
		CHECK(b.Connect());
		CHECK(WaitFor([&] { return point.Told("in") == 2; }, 3000));
		SleepMs(300);
		CHECK(point.Told("in") == 2);
		CHECK(point.Told("first") == 1);
		CHECK(point.Told("new") == 1); // only the first note said it was new
		// Also while the meeting point does not answer, and after the host has stopped (a console that was lost)
		point.unreachable = true;
		CHECK(WaitFor([&] { return h.host->Reach().meet == MeetState::Failed; }, 3000));
		CHECK(h.host->Memory().counted);
		point.unreachable = false;
		h.host->StopForReconnect();
		memory = h.host->Memory();
	}
	CHECK(memory->counted && memory->had_friend && memory->counted_friends.size() == 2);
	// The room goes on (the console came back, the computer slept): no session more, no friend counted twice
	HostConfig c;
	c.port = 0;
	c.secret = secret;
	c.meet = TestMeet(point, {});
	Host next(c, HostCallbacks());
	next.Remember(*memory);
	CHECK(next.Start(nullptr));
	CHECK(WaitFor([&] { return point.Notes("h") == 1; }, 3000));
	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = next.Port();
	invite.secret = secret;
	TestGuest b(invite, "Ben", kWantAll, 3000, {}, 12);
	CHECK(b.Connect());
	SleepMs(300);
	CHECK(point.Told("new") == 1);
	CHECK(point.Told("in") == 2);
	CHECK(point.Told("guest") == 0);
	next.Stop();
}

TEST(reach_help_steps)
{
	ReachFacts f;
	f.web_port = 9411;
	std::vector<HelpStep> s = FriendUnreachedSteps(f);
	CHECK(s.size() == 3);
	CHECK(s[1].text == "UDP 9410 and 9411 to this computer.");
	CHECK(s[2].text.find("for supporters") != std::string::npos);
	f.router_did_not = true;
	f.device = true;
	f.supporter = true;
	s = FriendUnreachedSteps(f);
	CHECK(s[1].text == "UDP 9410 and 9411 to this device. Your router did not do it by itself.");
	CHECK(s[2].text.find("As a supporter") != std::string::npos);
	// No address of its own on the internet: a forwarded port would not help
	f.no_public_address = true;
	s = FriendUnreachedSteps(f);
	CHECK(s.size() == 2 && s[1].title == "Share through a relay");
	const std::string text = GuestUnreachedText(9410, false);
	CHECK(std::count(text.begin(), text.end(), '\n') == 3);
	CHECK(text.find("UDP port 9410") != std::string::npos);
	CHECK(GuestUnreachedText(9410, true).find("Your own router") != std::string::npos);
	CHECK(FriendUnreachedMessage("https://x/#k").find("https://x/#k") != std::string::npos);
}

// ------------------------------------------------------------------ clips (coplay/clip.h)

/** A picture as an encoder gives it: parameter sets before a whole one, and something to tell it by. */
static std::vector<uint8_t> ClipPicture(bool key, uint8_t mark, size_t size)
{
	std::vector<uint8_t> out;
	const auto nal = [&out](std::vector<uint8_t> body) {
		out.insert(out.end(), { 0, 0, 0, 1 });
		out.insert(out.end(), body.begin(), body.end());
	};
	if(key)
	{
		nal({ 0x67, 0x42, 0x00, 0x28, 0x95, 0xa0 });
		nal({ 0x68, 0xce, 0x3c, 0x80 });
	}
	std::vector<uint8_t> slice(size, 0xaa);
	slice[0] = key ? 0x65 : 0x41;
	slice[1] = mark;
	nal(slice);
	return out;
}

static std::vector<int16_t> Tone(size_t frames, uint32_t channels, int16_t value)
{
	return std::vector<int16_t>(frames * channels, value);
}

static void FeedClip(ClipBuffer &buffer, uint64_t from, uint64_t to, uint64_t key_every)
{
	const uint8_t config[] = { 0, 0, 0, 1, 0x67, 0x42, 0, 0x28, 0, 0, 0, 1, 0x68, 0xce };
	for(uint64_t ms = from; ms < to; ms += 20)
	{
		const bool key = (ms - from) % key_every == 0;
		if(key && ms == from)
			buffer.Config(VideoCodec::H264, 1920, 1080, config, sizeof(config), ms);
		const auto picture = ClipPicture(key, static_cast<uint8_t>(ms / 20), 1000);
		buffer.Video(VideoCodec::H264, key, picture.data(), picture.size(), ms);
		const auto game = Tone(960, 2, 1000);
		buffer.Audio(kClipGame, game.data(), 960, 2, 48000, ms);
	}
}

TEST(clip_buffer_keeps_whole_stretches)
{
	ClipBuffer buffer;
	const uint8_t jpeg[] = { 0xff, 0xd8, 0xff, 0xd9 };
	// Off, it keeps nothing
	FeedClip(buffer, 1000, 3000, 1000);
	CHECK(buffer.Bytes() == 0 && buffer.Ready(3000) == 0 && !buffer.Take("", 0, 3000));
	buffer.SetOn(true);
	// Nothing can be shown before the first whole picture
	const auto delta = ClipPicture(false, 1, 100);
	buffer.Video(VideoCodec::H264, false, delta.data(), delta.size(), 900);
	CHECK(!buffer.Take("", 0, 1000) && buffer.KeyAge(1000) == 0);
	ClipPerson me, nova, leo;
	me.name = "Alex";
	me.self = true;
	nova.slot = 1;
	nova.name = "Nova";
	leo.slot = 2;
	leo.name = "Leo";
	leo.left_out = true;
	buffer.People({ nova, me, leo }, 1000);
	buffer.Cam(1, jpeg, sizeof(jpeg), 1000);
	buffer.Cam(2, jpeg, sizeof(jpeg), 1000);
	FeedClip(buffer, 1000, 101000, 12000);
	CHECK(buffer.Ready(101000) == 30000);
	const auto clip = buffer.Take("Hollow Crown", 1234567, 101000);
	CHECK(clip != nullptr);
	if(!clip)
		return;
	// 30 seconds to show, and the pictures from the key frame before them
	CHECK(clip->Length() == 30000);
	CHECK(clip->start_ms > 0 && clip->start_ms <= 12000);
	bool first = true;
	uint32_t last = 0;
	size_t pictures = 0;
	bool in_order = true;
	for(const ClipPiece &p : clip->pieces)
	{
		in_order = in_order && p.ms >= last;
		last = static_cast<uint32_t>(p.ms);
		if(p.kind != ClipPieceKind::Video)
			continue;
		if(first)
			CHECK(p.flags & kClipKey);
		first = false;
		pictures++;
	}
	CHECK(in_order && pictures >= 1500 && pictures <= 2100);
	// What still held when it began came along: who was there, and Nova's webcam (Leo is left out of everything)
	const auto people = clip->People();
	CHECK(people.size() == 3 && people[0].name == "Alex" && people[0].self && people[2].left_out);
	CHECK(clip->Cams() == std::vector<uint8_t>{ 1 });
	// About 30 to 42 seconds of pictures are kept, not the whole 100
	CHECK(buffer.Bytes() < 45u * 50u * (1100u + 3840u));
	// Another size of picture: what was is of no use any more
	const uint8_t config[] = { 0, 0, 0, 1, 0x67 };
	buffer.Config(VideoCodec::H264, 1280, 720, config, sizeof(config), 101000);
	CHECK(buffer.Ready(101000) == 0);
	buffer.SetOn(false);
	CHECK(buffer.Bytes() == 0);
}

TEST(clip_buffer_without_key_frames)
{
	// A PlayStation may send no key frame for a long time: the stretch grows, up to the limit
	ClipBuffer::Limits limits;
	limits.max_bytes = 12 * 1024 * 1024;
	ClipBuffer buffer(limits);
	buffer.SetOn(true);
	FeedClip(buffer, 1000, 41000, 1000000);
	CHECK(buffer.Ready(41000) == 30000 && buffer.KeyAge(41000) == 40000);
	const auto clip = buffer.Take("", 0, 41000);
	CHECK(clip && clip->start_ms == 10000 && clip->Length() == 30000);
	// Over the limit it begins again with the next whole picture, rather than growing for ever
	const auto big = ClipPicture(false, 1, 11 * 1024 * 1024);
	buffer.Video(VideoCodec::H264, false, big.data(), big.size(), 41000);
	CHECK(buffer.Ready(41000) == 0 && buffer.Bytes() <= limits.max_bytes);
	const auto delta = ClipPicture(false, 1, 100);
	buffer.Video(VideoCodec::H264, false, delta.data(), delta.size(), 41020);
	CHECK(buffer.Ready(42000) == 0);
	const auto key = ClipPicture(true, 1, 100);
	buffer.Video(VideoCodec::H264, true, key.data(), key.size(), 42000);
	CHECK(buffer.Ready(43000) == 1000);
}

TEST(clip_length_can_change)
{
	// What is kept in the settings: one of the choices, or the usual one
	CHECK(ClipLength(15) == 15 && ClipLength(120) == 120 && ClipLength(47) == 30 && ClipLength(0) == 30 && ClipLength(-1) == 30);
	CHECK(ClipLength(120, kClipLongestOnPhone) == 30 && ClipLength(60, kClipLongestOnPhone) == 60);
	constexpr size_t mb = 1024 * 1024;
	CHECK(ClipMemory(15) == 200 * mb && ClipMemory(30) == 200 * mb && ClipMemory(60) == 350 * mb && ClipMemory(120) == 650 * mb);
	CHECK(ClipMemory(30, true) == 120 * mb && ClipMemory(60, true) == 200 * mb);
	// While one plays: longer, it goes on from what it has; shorter, the oldest goes
	ClipBuffer buffer;
	buffer.SetOn(true);
	FeedClip(buffer, 1000, 61000, 1000);
	CHECK(buffer.Ready(61000) == 30000);
	buffer.SetLimits({ 120, ClipMemory(120) });
	CHECK(buffer.On() && buffer.Ready(61000) >= 30000 && buffer.Ready(61000) <= 31000);
	FeedClip(buffer, 61000, 201000, 1000);
	CHECK(buffer.Ready(201000) == 120000);
	const auto clip = buffer.Take("", 0, 201000);
	CHECK(clip && clip->Length() == 120000);
	const size_t before = buffer.Bytes();
	buffer.SetLimits({ 15, ClipMemory(15) });
	FeedClip(buffer, 201000, 202000, 1000);
	CHECK(buffer.Ready(202000) == 15000 && buffer.Bytes() < before / 5);
	const auto shorter = buffer.Take("", 0, 202000);
	CHECK(shorter && shorter->Length() == 15000);
}

TEST(clip_file_round)
{
	ClipBuffer buffer;
	buffer.SetOn(true);
	ClipPerson me;
	me.slot = 3;
	me.name = "J\xc3\xb6rg";
	me.self = true;
	buffer.People({ me }, 1000);
	buffer.Talk(8, 1500);
	FeedClip(buffer, 1000, 4000, 1000);
	const auto clip = buffer.Take("Astral Drift", 1790000000123ull, 4000);
	CHECK(clip != nullptr);
	if(!clip)
		return;
	std::vector<uint8_t> file;
	CHECK(clip->Write([&file](const void *data, size_t size) {
		const uint8_t *p = static_cast<const uint8_t *>(data);
		file.insert(file.end(), p, p + size);
		return true;
	}));
	Clip back;
	std::string error;
	CHECK(Clip::Read(file.data(), file.size(), back, &error));
	CHECK(back.game == "Astral Drift" && back.made_ms == 1790000000123ull && back.start_ms == clip->start_ms && back.end_ms == clip->end_ms);
	CHECK(back.pieces.size() == clip->pieces.size());
	bool same = back.pieces.size() == clip->pieces.size();
	for(size_t i = 0; same && i < back.pieces.size(); i++)
		same = back.pieces[i].kind == clip->pieces[i].kind && back.pieces[i].ms == clip->pieces[i].ms && *back.pieces[i].data == *clip->pieces[i].data;
	CHECK(same);
	CHECK(back.People().size() == 1 && back.People()[0].name == "J\xc3\xb6rg");
	// Cut off anywhere, it says so and does not read on
	for(size_t cut : { size_t(0), size_t(5), size_t(20), size_t(40), file.size() / 2, file.size() - 1 })
		CHECK(!Clip::Read(file.data(), cut, back, &error) && !error.empty());
	// A disk that is full
	int left = 5;
	CHECK(!clip->Write([&left](const void *, size_t) { return left-- > 0; }));
}

TEST(clip_sound)
{
	Clip clip;
	clip.end_ms = 2000;
	const auto add = [&clip](uint8_t track, uint32_t ms, size_t frames, uint32_t channels, int16_t value) {
		ClipPiece p;
		p.kind = ClipPieceKind::Audio;
		p.track = track;
		p.width = static_cast<uint16_t>(channels);
		p.ms = ms;
		std::vector<uint8_t> bytes;
		for(size_t i = 0; i < frames * channels; i++)
		{
			bytes.push_back(static_cast<uint8_t>(value & 0xff));
			bytes.push_back(static_cast<uint8_t>((value >> 8) & 0xff));
		}
		p.data = std::make_shared<const std::vector<uint8_t>>(bytes);
		clip.pieces.push_back(p);
	};
	const auto at = [](const std::vector<int16_t> &mix, uint32_t ms) { return mix[static_cast<size_t>(ms) * 48 * 2]; };
	// 20 ms each, as they come over a network: a little early, a little late, and without a seam all the same
	for(uint32_t i = 0; i < 50; i++)
		add(kClipGame, i * 20 + (i % 3) * 7, 960, 2, 1000);
	// Nova talks from 1.2 s on, for a fifth of a second
	for(uint32_t i = 0; i < 10; i++)
		add(kClipVoice + 1, 1200 + i * 20, 960, 1, 2000);
	std::stable_sort(clip.pieces.begin(), clip.pieces.end(), [](const ClipPiece &a, const ClipPiece &b) { return a.ms < b.ms; });
	auto mix = MixClip(clip, 0, 2000, ClipSound());
	CHECK(mix.size() == 2000 * 48 * 2);
	bool whole = true;
	for(uint32_t i = 100; i < 990 * 48; i++)
		whole = whole && mix[i * 2] == 1000 && mix[i * 2 + 1] == 1000;
	CHECK(whole);
	CHECK(at(mix, 1100) == 0 && at(mix, 1250) == 2000 && at(mix, 1500) == 0);
	// Only a part of it, and without the voices or the game
	CHECK(at(MixClip(clip, 1000, 1400, ClipSound()), 250) == 2000);
	ClipSound quiet;
	quiet.voice = 0;
	CHECK(at(MixClip(clip, 0, 2000, quiet), 1250) == 0);
	quiet.voice = 100;
	quiet.game = 0;
	CHECK(at(MixClip(clip, 0, 2000, quiet), 500) == 0);
	// Whoever asked to be left out is not heard
	ClipPerson nova;
	nova.slot = 1;
	nova.left_out = true;
	ClipPiece people;
	people.kind = ClipPieceKind::People;
	people.data = std::make_shared<const std::vector<uint8_t>>(WriteClipPeople({ nova }));
	clip.pieces.push_back(people);
	CHECK(at(MixClip(clip, 0, 2000, ClipSound()), 1250) == 0);
	// Loud together is bent, never turned around
	clip.pieces.clear();
	add(kClipGame, 0, 4800, 2, 30000);
	add(kClipVoice, 0, 4800, 1, 30000);
	mix = MixClip(clip, 0, 100, ClipSound());
	CHECK(at(mix, 50) > 30000);
	// 32 kHz is made 48, and a heap after a stall is not stretched out
	ClipBuffer buffer;
	buffer.SetOn(true);
	const auto key = ClipPicture(true, 0, 10);
	buffer.Video(VideoCodec::H264, true, key.data(), key.size(), 1000);
	const auto tone = Tone(640, 1, 500);
	for(int i = 0; i < 100; i++)
		buffer.Audio(kClipGame, tone.data(), 640, 1, 32000, 1000);
	buffer.Audio(kClipGame, tone.data(), 640, 1, 32000, 3000);
	const auto heap = buffer.Take("", 0, 4000);
	CHECK(heap != nullptr);
	if(heap)
	{
		mix = MixClip(*heap, 0, 3000, ClipSound());
		CHECK(at(mix, 100) == 500 && at(mix, 1000) == 0 && at(mix, 2010) == 500);
	}
}

TEST(clip_keeps_presses_looks_and_emotes)
{
	ClipBuffer::Limits limits;
	limits.seconds = 2;
	ClipBuffer buffer(limits);
	PadState pad;
	pad.buttons = 5;
	pad.left_x = 32767;
	pad.left_y = -32768;
	pad.right_x = 200; // less than a step: at rest
	buffer.Pad(1, pad, 900); // off: nothing
	buffer.SetOn(true);
	FeedClip(buffer, 1000, 1020, 1000);
	ClipStyle style;
	style.shape = "xb";
	style.plate = "a\"b";
	buffer.Style(1, style, 1000);
	const uint8_t file[] = { 1, 2 };
	buffer.Own(ClipPieceKind::Skin, 1, file, 2, 1000);
	buffer.Own(ClipPieceKind::Skin, 1, nullptr, 0, 1000); // another look, without a skin
	buffer.Pad(2, PadState(), 1000); // never touched: nothing
	buffer.Pad(1, pad, 1010);
	buffer.Emote(1, "free", 3, 77, 1010);
	FeedClip(buffer, 1020, 6000, 1000);
	pad.right_x = 100;
	buffer.Pad(1, pad, 5000); // the same steps
	pad.buttons = 0;
	buffer.Pad(1, pad, 5500);
	buffer.Entrance(2, "hello", "Leo", 3, 5600);
	const auto clip = buffer.Take("", 0, 6000);
	CHECK(clip != nullptr);
	if(!clip)
		return;
	std::vector<const ClipPiece *> pads, emotes, entrances, styles, skins;
	for(const ClipPiece &p : clip->pieces)
	{
		(p.kind == ClipPieceKind::Pad ? pads : p.kind == ClipPieceKind::Emote ? emotes : p.kind == ClipPieceKind::Entrance ? entrances
			: p.kind == ClipPieceKind::Style ? styles : skins).push_back(&p);
	}
	// Held since before the clip began: there at its beginning; let go in it
	CHECK(pads.size() == 2 && pads[0]->ms == clip->start_ms && pads[0]->track == 1);
	if(pads.size() == 2)
		CHECK(*pads[0]->data == std::vector<uint8_t>({ 0, 0, 0, 5, 0, 0, 127, 0x81, 0, 0 }) && (*pads[1]->data)[3] == 0);
	CHECK(emotes.empty()); // thrown before it began
	CHECK(entrances.size() == 1 && entrances[0]->track == 2 && std::string(entrances[0]->data->begin(), entrances[0]->data->end()) == "{\"entrance\":\"hello\",\"name\":\"Leo\",\"seed\":3}");
	CHECK(styles.size() == 1 && std::string(styles[0]->data->begin(), styles[0]->data->end()) == "{\"shape\":\"xb\",\"colour\":\"\",\"own\":\"\",\"plate\":\"a\\\"b\"}");
	for(const ClipPiece *p : skins)
		CHECK(p->kind != ClipPieceKind::Skin);
}

TEST(clip_mp4_takes_the_pictures_own_parameter_sets)
{
	// As AMD's driver on Linux: other parameter sets in the stream than the encoder said, and filler to a constant rate
	const std::vector<uint8_t> said_sps = { 0x67, 0x64, 0, 0x2a, 0xaa }, said_pps = { 0x68, 0xbb };
	const std::vector<uint8_t> own_sps = { 0x67, 0x64, 0, 0x2a, 0xcc, 0xcd }, own_pps = { 0x68, 0xdd, 0xde };
	const auto picture = [&](const std::vector<uint8_t> &sps, const std::vector<uint8_t> &pps, uint8_t type) {
		std::vector<uint8_t> out;
		const auto add = [&out](const std::vector<uint8_t> &nal) {
			out.insert(out.end(), { 0, 0, 0, 1 });
			out.insert(out.end(), nal.begin(), nal.end());
		};
		if(!sps.empty())
		{
			add(sps);
			add(pps);
		}
		add({ type, 0x11, 0x22, 0x33 });
		add({ 0x0c, 0xff, 0xff, 0xff, 0xff, 0x80 });
		return out;
	};
	const auto holds = [](const std::vector<uint8_t> &file, const std::vector<uint8_t> &what) {
		return std::search(file.begin(), file.end(), what.begin(), what.end()) != file.end();
	};
	Mp4Writer writer;
	writer.SetVideo(1920, 1080, said_sps, said_pps);
	const auto first = picture(own_sps, own_pps, 0x65), second = picture({}, {}, 0x41), third = picture(said_sps, said_pps, 0x65);
	CHECK(writer.AddVideo(first.data(), first.size(), 0, 0, true));
	CHECK(writer.AddVideo(second.data(), second.size(), 16667, 16667, false));
	CHECK(writer.AddVideo(third.data(), third.size(), 33333, 33333, true));
	const std::vector<uint8_t> file = writer.Finish(50000);
	CHECK(holds(file, own_sps) && holds(file, own_pps) && !holds(file, said_sps));
	CHECK(!holds(file, { 0x0c, 0xff, 0xff, 0xff, 0xff }));
	// Without its own, what was said
	Mp4Writer plain;
	plain.SetVideo(1920, 1080, said_sps, said_pps);
	CHECK(plain.AddVideo(second.data(), second.size(), 0, 0, true));
	CHECK(holds(plain.Finish(16667), said_sps));
}

TEST(clip_mp4_shows_reordered_pictures_at_their_time)
{
	// I P B B P B B, decoding counted from zero as AMD's encoder on Windows does: shown 0 3 1 2 6 4 5
	const int shown[] = { 0, 3, 1, 2, 6, 4, 5 };
	Mp4Writer writer;
	writer.SetVideo(1280, 720, {}, {});
	for(int i = 0; i < 7; i++)
	{
		const auto picture = ClipPicture(i == 0, static_cast<uint8_t>(i), 60);
		CHECK(writer.AddVideo(picture.data(), picture.size(), shown[i] * 100000, i * 100000, i == 0));
	}
	const std::vector<uint8_t> file = writer.Finish(700000);
	const auto u32 = [&file](size_t at) { return static_cast<uint32_t>(file[at] << 24 | file[at + 1] << 16 | file[at + 2] << 8 | file[at + 3]); };
	const auto box = [&file](const std::string &type) {
		return static_cast<size_t>(std::search(file.begin(), file.end(), type.begin(), type.end()) - file.begin()) + 4;
	};
	// Each picture's time: the decoding steps and its offset, less where the edit list begins
	const auto runs = [&](const std::string &type) {
		std::vector<int64_t> out;
		const size_t at = box(type);
		for(uint32_t r = 0; r < u32(at + 4); r++)
			out.insert(out.end(), u32(at + 8 + r * 8), u32(at + 12 + r * 8));
		return out;
	};
	const std::vector<int64_t> steps = runs("stts"), offsets = runs("ctts");
	CHECK(steps.size() == 7 && offsets.size() == 7);
	const int64_t begins = u32(box("elst") + 12);
	CHECK(u32(box("elst") + 8) == 700); // as long as it is shown, in milliseconds
	int64_t decoded = 0;
	for(size_t i = 0; i < 7 && steps.size() == 7 && offsets.size() == 7; i++)
	{
		CHECK(decoded + offsets[i] - begins == shown[i] * 9000);
		decoded += steps[i];
	}
}

TEST(clip_mp4)
{
	Mp4Writer none;
	CHECK(none.Finish(1000).empty());
	Mp4Writer writer;
	writer.SetVideo(1080, 1920, {}, {});
	writer.SetAudio(48000, 2, { 0x11, 0x90 }, 1024);
	// Pictures at uneven times, with a hole of a second in them, and sound through all of it
	std::vector<int64_t> times;
	for(int64_t us = 0; us < 3000000; us += 33333)
	{
		if(us > 1000000 && us < 2000000)
			continue;
		times.push_back(us);
	}
	for(size_t i = 0; i < times.size(); i++)
	{
		const auto picture = ClipPicture(i % 30 == 0, static_cast<uint8_t>(i), 50 + i);
		CHECK(writer.AddVideo(picture.data(), picture.size(), times[i], times[i], i % 30 == 0));
	}
	for(int i = 0; i < 141; i++)
	{
		const std::vector<uint8_t> frame(20 + static_cast<size_t>(i % 7), static_cast<uint8_t>(i));
		writer.AddAudio(frame.data(), frame.size());
	}
	const std::vector<uint8_t> file = writer.Finish(3000000);
	const auto u32 = [&file](size_t at) { return static_cast<uint32_t>(file[at] << 24 | file[at + 1] << 16 | file[at + 2] << 8 | file[at + 3]); };
	// The boxes one after the other fill the file: ftyp, moov, mdat
	std::vector<std::string> names;
	for(size_t at = 0; at + 8 <= file.size(); at += u32(at))
	{
		names.emplace_back(file.begin() + static_cast<std::ptrdiff_t>(at) + 4, file.begin() + static_cast<std::ptrdiff_t>(at) + 8);
		if(u32(at) < 8)
			break;
	}
	CHECK((names == std::vector<std::string>{ "ftyp", "moov", "mdat" }));
	// Every sample is where the index says: read back through stsc, stsz and stco of each track
	const std::function<std::vector<size_t>(size_t, size_t, const std::string &)> find = [&](size_t from, size_t to, const std::string &type) {
		std::vector<size_t> out;
		for(size_t at = from; at + 8 <= to && u32(at) >= 8; at += u32(at))
		{
			const std::string name(file.begin() + static_cast<std::ptrdiff_t>(at) + 4, file.begin() + static_cast<std::ptrdiff_t>(at) + 8);
			if(name == type)
				out.push_back(at);
			if(name == "moov" || name == "trak" || name == "mdia" || name == "minf" || name == "stbl")
			{
				for(size_t inner : find(at + 8, at + u32(at), type))
					out.push_back(inner);
			}
		}
		return out;
	};
	const auto stsz = find(0, file.size(), "stsz"), stsc = find(0, file.size(), "stsc"), stco = find(0, file.size(), "stco"), stts = find(0, file.size(), "stts");
	CHECK(stsz.size() == 2 && stsc.size() == 2 && stco.size() == 2 && stts.size() == 2);
	if(stsz.size() != 2 || stsc.size() != 2 || stco.size() != 2 || stts.size() != 2)
		return;
	for(int track = 0; track < 2; track++)
	{
		const uint32_t samples = u32(stsz[track] + 16), chunks = u32(stco[track] + 12), runs = u32(stsc[track] + 12);
		CHECK(samples == (track ? 141u : times.size()));
		uint32_t sample = 0;
		bool right = true;
		for(uint32_t c = 0; c < chunks; c++)
		{
			uint32_t count = 0;
			for(uint32_t r = 0; r < runs; r++)
			{
				if(u32(stsc[track] + 16 + r * 12) <= c + 1)
					count = u32(stsc[track] + 20 + r * 12);
			}
			size_t at = u32(stco[track] + 16 + c * 4);
			for(uint32_t i = 0; i < count && sample < samples; i++, sample++)
			{
				const uint32_t size = u32(stsz[track] + 20 + sample * 4);
				if(at + size > file.size())
				{
					right = false;
					break;
				}
				// A picture: its length, then the slice with its mark; its parameter sets are in the index
				right = right && (track ? file[at] == static_cast<uint8_t>(sample) && size == 20 + sample % 7
					: u32(at) == size - 4 && (file[at + 4] == 0x65 || file[at + 4] == 0x41) && file[at + 5] == static_cast<uint8_t>(sample));
				at += size;
			}
		}
		CHECK(right && sample == samples);
		// The lengths add up to the whole: three seconds of pictures, the sound's frames
		uint64_t sum = 0;
		for(uint32_t r = 0; r < u32(stts[track] + 12); r++)
			sum += static_cast<uint64_t>(u32(stts[track] + 16 + r * 8)) * u32(stts[track] + 20 + r * 8);
		CHECK(sum == (track ? 141u * 1024u : 270000u));
	}
	CHECK(NalUnits(nullptr, 0).empty());
	const uint8_t odd[] = { 0, 0, 1, 5, 6, 0, 0, 0, 1, 7, 0, 0 };
	const auto units = NalUnits(odd, sizeof(odd));
	CHECK(units.size() == 2 && units[0].first == 3 && units[0].second == 2 && units[1].first == 9 && units[1].second == 1);
}

// ---------------------------------------------------------------- who the host is (hostproof.h)

static InviteKey FixedInviteKey()
{
	Key d{};
	for(size_t i = 0; i < d.size(); i++)
		d[i] = static_cast<uint8_t>(i + 1);
	InviteKey key;
	CHECK(InviteKey::FromPrivate(d, key));
	return key;
}

static Key Filled(uint8_t from)
{
	Key k{};
	for(size_t i = 0; i < k.size(); i++)
		k[i] = static_cast<uint8_t>(from + i);
	return k;
}

static std::string HexOf(const uint8_t *data, size_t size)
{
	static const char digits[] = "0123456789abcdef";
	std::string out;
	for(size_t i = 0; i < size; i++)
	{
		out += digits[data[i] >> 4];
		out += digits[data[i] & 15];
	}
	return out;
}

TEST(hostproof_an_invite_can_name_its_host)
{
	const InviteKey key = FixedInviteKey();
	CHECK(key.Provable() && ProvableSecret(key.Invite()) && SecretOfHost(key.Public()) == key.Invite());
	// The same values stand in test/web/hostproof.test.mjs
	CHECK(HexOf(key.Public().data(), key.Public().size()) == "02515c3d6eb9e396b904d3feca7f54fdcd0cc1e997bf375dca515ad0a6c3b4035f");
	CHECK(HexOf(key.Invite().data(), key.Invite().size()) == "3166b7f128fa60e8547a95888781a425");
	// From its private half it is the same again
	InviteKey again;
	CHECK(InviteKey::FromPrivate(key.PrivateHalf(), again) && again == key);
	friends::Pub point{};
	CHECK(ExpandHostPub(key.Public(), point) && point == key.PublicPoint() && CompressHostPub(point) == key.Public());

	// Each new one is another, and every bit of it counts
	InviteKey one, two;
	CHECK(InviteKey::Make(one) && InviteKey::Make(two) && one != two && one.Invite() != two.Invite());
	for(size_t bit = 0; bit < 128; bit++)
	{
		Secret other = key.Invite();
		other[bit / 8] ^= static_cast<uint8_t>(1 << (bit % 8));
		CHECK(!ProvableSecret(other));
	}
	// It is written and read as any other, and the mark is still there
	Secret back{};
	CHECK(SecretFromString(SecretToString(key.Invite()), back) && ProvableSecret(back));

	// One without a proof never looks like it, and proves nothing
	const InviteKey plain(GenerateSecret());
	HostSig sig{};
	CHECK(!plain.Provable() && !ProvableSecret(plain.Invite()) && !plain.Sign({ 1, 2, 3 }, sig));
	CHECK(InviteKey(plain.Invite()) == plain && InviteKey(key.Invite()) != key);

	// No scalars, no points
	CHECK(!InviteKey::FromPrivate(Key{}, again));
	Key large;
	large.fill(0xff);
	CHECK(!InviteKey::FromPrivate(large, again) && again == key);
	HostPub bad = key.Public();
	bad[0] = 4;
	CHECK(!ExpandHostPub(bad, point));
	bad[0] = 2;
	std::fill(bad.begin() + 1, bad.end(), static_cast<uint8_t>(0xff));
	CHECK(!ExpandHostPub(bad, point));
}

/** The mark of the Hello a guest with this key has sent. */
static Key MarkOf(const Key &guest, const std::string &name = "Ann")
{
	HelloPayload hello;
	hello.guest_nonce = NonceOfExchange(guest);
	hello.supporter_key = ExchangeField(guest);
	hello.name = name;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteHello(w, hello);
	return HelloMark(payload);
}

/** A Welcome's body as a host writes it: both nonces, the connection's number, then its own words. */
static std::vector<uint8_t> SampleAnswer(const Key &guest, PacketType type, const HandshakeNonce &host_nonce)
{
	const HandshakeNonce nonce = NonceOfExchange(guest);
	std::vector<uint8_t> body(nonce.begin(), nonce.end());
	if(type == PacketType::Welcome)
	{
		body.insert(body.end(), host_nonce.begin(), host_nonce.end());
		body.insert(body.end(), { 0, 0, 0, 7 });
	}
	const std::string own = type == PacketType::Waiting ? "" : "what the host says";
	body.insert(body.end(), own.begin(), own.end());
	return body;
}

TEST(hostproof_an_answer_is_this_hosts_to_this_guest_or_nothing)
{
	const InviteKey host = FixedInviteKey();
	ExchangeKey guest, own, strange;
	CHECK(MakeExchangeKey(guest) && MakeExchangeKey(own) && MakeExchangeKey(strange));
	HandshakeNonce host_nonce{};
	CHECK(RandomBytes(host_nonce.data(), host_nonce.size()));
	const HandshakeNonce nonce = NonceOfExchange(guest.pub);
	InviteKey other;
	CHECK(InviteKey::Make(other));
	const Secret plain = GenerateSecret();

	for(const PacketType type : { PacketType::Welcome, PacketType::Reject, PacketType::Waiting })
	{
		const std::vector<uint8_t> bare = SampleAnswer(guest.pub, type, host_nonce);
		// None there, and that is said
		CHECK(!ReadAnswerProof(bare, bare.size(), type, MarkOf(guest.pub), host.Invite()).there);
		for(int way = 1; way <= 3; way++)
		{
			const Secret &secret = way == 1 ? plain : host.Invite();
			std::vector<uint8_t> body = bare;
			CHECK(AppendAnswerProof(body, type, MarkOf(guest.pub), way & 1 ? &own.pub : nullptr, way & 2 ? &host : nullptr));
			CHECK(body.size() == bare.size() + 4 + (way & 1 ? 48 : 0) + (way & 2 ? 97 : 0));
			ExchangedKeys at_host, at_guest;
			if(way & 1)
			{
				CHECK(DeriveExchangedKeys(secret, own, guest.pub, own.pub, MarkOf(guest.pub), nonce, host_nonce, at_host) && ConfirmAnswer(body, at_host.confirm));
				CHECK(DeriveExchangedKeys(secret, guest, guest.pub, own.pub, MarkOf(guest.pub), nonce, host_nonce, at_guest));
				CHECK(at_host.session.guest_to_host == at_guest.session.guest_to_host && at_host.session.host_to_guest == at_guest.session.host_to_guest
					&& at_host.confirm == at_guest.confirm && at_host.session.guest_to_host != at_host.session.host_to_guest);
			}
			// Whether a guest would take it: signed by its host, and by whoever made the keys
			const auto good = [&](const std::vector<uint8_t> &b, size_t end, PacketType t, const ExchangeKey &g, const Secret &s,
				const std::string &name = "Ann") {
				const AnswerProof p = ReadAnswerProof(b, end, t, MarkOf(g.pub, name), s);
				CHECK(!p.good || p.there);
				if(!p.good || (ProvableSecret(s) && !p.HasHost()) || (p.HasHost() && p.host != host.Public()))
					return false;
				if(!p.HasExchange())
					return way == 2; // told as the weaker way: never
				ExchangedKeys k;
				HandshakeNonce hn = host_nonce;
				if(t == PacketType::Welcome)
					std::memcpy(hn.data(), b.data() + kHandshakeNonceSize, hn.size());
				return DeriveExchangedKeys(s, g, g.pub, p.exchange, MarkOf(g.pub, name), NonceOfExchange(g.pub), hn, k) && AnswerConfirmed(b, p, k.confirm);
			};
			CHECK(good(body, bare.size(), type, guest, secret));
			// What comes behind it, and behind its parts within its length, changes nothing
			std::vector<uint8_t> longer = body;
			longer.insert(longer.end(), { 9, 9, 9 });
			CHECK(good(longer, bare.size(), type, guest, secret));
			longer[bare.size() + 1] = static_cast<uint8_t>(longer[bare.size() + 1] + 3);
			CHECK(good(longer, bare.size(), type, guest, secret) || (way & 1)); // the length is confirmed with the rest

			// Every bit of it counts, and of what the host says
			const size_t first = type == PacketType::Welcome ? 36 : 16;
			for(size_t i = first * 8; i < body.size() * 8; i++)
			{
				std::vector<uint8_t> turned = body;
				turned[i / 8] ^= static_cast<uint8_t>(1 << (i % 8));
				if(good(turned, bare.size(), type, guest, secret))
				{
					CHECK(i / 8 < 0);
					std::printf("    way %d, type %d: byte %zu bit %zu\n", way, int(type), i / 8 - bare.size(), i % 8);
				}
			}
			for(size_t size = bare.size() + 1; size < body.size(); size++)
			{
				const std::vector<uint8_t> cut(body.begin(), body.begin() + static_cast<std::ptrdiff_t>(size));
				CHECK(ReadAnswerProof(cut, bare.size(), type, MarkOf(guest.pub), secret).there && !good(cut, bare.size(), type, guest, secret));
			}
			// For another guest, another invite, or as another answer it is none
			CHECK(!good(body, bare.size(), type, strange, secret));
			CHECK(!good(body, bare.size(), type, guest, secret, "Bob")); // nor for other words of the same guest
			CHECK(!good(body, bare.size(), type, guest, other.Invite()));
			if(way & 2)
			{
				CHECK(!good(body, bare.size(), type == PacketType::Reject ? PacketType::Waiting : PacketType::Reject, guest, secret));
				// An invite that names no host has none that could sign
				CHECK(!good(body, bare.size(), type, guest, plain));
			}
		}
	}
	// Somebody with the invite and a key of their own
	std::vector<uint8_t> forged = SampleAnswer(guest.pub, PacketType::Welcome, host_nonce);
	const size_t end = forged.size();
	CHECK(AppendAnswerProof(forged, PacketType::Welcome, MarkOf(guest.pub), &strange.pub, &other));
	CHECK(!ReadAnswerProof(forged, end, PacketType::Welcome, MarkOf(guest.pub), host.Invite()).good);
	// Nothing to put there
	std::vector<uint8_t> nothing = SampleAnswer(guest.pub, PacketType::Reject, host_nonce);
	const InviteKey plain_key(plain);
	CHECK(!AppendAnswerProof(nothing, PacketType::Reject, MarkOf(guest.pub), nullptr, &plain_key) && nothing.size() == end - 20);
	// Keys that give nothing secret
	ExchangedKeys k;
	CHECK(!DeriveExchangedKeys(plain, own, Key{}, own.pub, Key{}, nonce, host_nonce, k));
}

TEST(hostproof_values_every_side_gets)
{
	// The same values stand in test/web/hostproof.test.mjs, and never change: they are what goes over the line
	const InviteKey host = FixedInviteKey();
	const Key guest = Filled(0x20), exchange = Filled(0x60), hello = Filled(0x90);
	CHECK(HexOf(NonceOfExchange(guest).data(), 16) == "72dbb7336c76780023f83da4c355f2ee");
	const uint8_t own[] = { 'h', 'i' };
	const auto statement = AnswerStatement(PacketType::Welcome, AnswerWay::Both, hello, &exchange, own, 2);
	CHECK(HexOf(friends::Sha256(statement).data(), 32) == "ffb52e7948e8872826576a6712f469db35e195022d5962fa1040bdfd28a2e5e5");
	std::array<uint8_t, 32> a{}, b{};
	a.fill(0xaa);
	b.fill(0xbb);
	CHECK(HexOf(NonceOfBrowser(a, b).data(), 16) == "e6044abfc4bd08afdac104e436fa4373");
	HandshakeNonce nonce{};
	nonce.fill(0x11);
	Secret next{};
	next.fill(0x22);
	const auto new_key = NewKeyStatement(host.Invite(), next, 3, nonce);
	CHECK(HexOf(friends::Sha256(new_key).data(), 32) == "9e1e5dd435cc1839b415c6b1c9c6c504183e4e51f57afb33be5dc3b941e94da6");
	ExchangeKey one, two;
	one.priv = Filled(1);
	two.priv = Filled(2);
	CHECK(RelayPublicKey(one.priv, one.pub) && RelayPublicKey(two.priv, two.pub));
	ExchangedKeys keys;
	CHECK(DeriveExchangedKeys(next, one, one.pub, two.pub, hello, nonce, nonce, keys));
	CHECK(HexOf(keys.session.guest_to_host.data(), 32) == "6305ea0fadb67e5bd763916b69bac2bb9f34df5a62f5621b9f7759c90bc0093f");
	CHECK(HexOf(keys.session.host_to_guest.data(), 32) == "9332a158e61da85ee090966af04dd4602bb8be60a17d646083f03e662330f7ba");
	CHECK(HexOf(keys.confirm.data(), 32) == "fec5dbf87ce8ba9f0d1cec3dea975ce0016010b80803b91df2bb254f4fc77ecd");
}

TEST(hostproof_the_hello_brings_a_key)
{
	ExchangeKey key;
	CHECK(MakeExchangeKey(key));
	const HandshakeNonce nonce = NonceOfExchange(key.pub);
	Key back{};
	CHECK(ReadExchangeField(ExchangeField(key.pub), nonce, back) && back == key.pub);
	CHECK(ExchangeField(key.pub, 60).size() == 93 && ReadExchangeField(ExchangeField(key.pub, 60), nonce, back));
	CHECK(ExchangeField(key.pub, 5000).size() == 255 && ReadExchangeField(ExchangeField(key.pub, 5000), nonce, back));
	// The tag and the nonce say so, not the length: an old supporter key of any length is none
	std::string field = ExchangeField(key.pub);
	field[0] = 2;
	CHECK(!ReadExchangeField(field, nonce, back));
	HandshakeNonce other = nonce;
	other[3] ^= 1;
	CHECK(!ReadExchangeField(ExchangeField(key.pub), other, back));
	CHECK(!ReadExchangeField(ExchangeField(key.pub).substr(0, 32), nonce, back) && !ReadExchangeField("", nonce, back));
	for(size_t n = 0; n < 256; n += 5)
		CHECK(!ReadExchangeField(std::string(n, '\x01'), nonce, back));
	// It goes through the Hello as any key from before, with everything behind it
	HelloPayload hello, read;
	hello.guest_nonce = nonce;
	hello.supporter_key = ExchangeField(key.pub, 20);
	hello.name = "Ann";
	hello.ticket = "a-ticket";
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteHello(w, hello);
	ByteReader r(body.data(), body.size());
	CHECK(ReadHello(r, read) && ReadExchangeField(read.supporter_key, read.guest_nonce, back) && back == key.pub && read.ticket == "a-ticket");
}

/** Whether a note counts as its host's. */
template<typename... Args> static bool Shown(Args &&...args)
{
	return CheckNoteProof(std::forward<Args>(args)...) == NoteCheck::Proven;
}

TEST(hostproof_notes_say_whose_they_are)
{
	const InviteKey host = FixedInviteKey();
	InviteKey other;
	CHECK(InviteKey::Make(other));
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 5;
	note.candidates.push_back({ CandidateKind::Public, Address::FromBytes(std::array<uint8_t, 4>{ 203, 0, 113, 7 }.data(), 4, 9410) });
	std::string text;
	MeetNote back;
	CHECK(SealMeetNote(host, note, text) && OpenMeetNote(host.Invite(), text, back) && back.proven && back.SameAddresses(note));
	// Somebody with the invite writes one too, and it is not proven
	CHECK(SealMeetNote(host.Invite(), note, text) && OpenMeetNote(host.Invite(), text, back) && !back.proven);
	// A guest's says nothing of the kind, and one of an invite without a host cannot
	note.role = MeetRole::Guest;
	CHECK(SealMeetNote(host, note, text) && OpenMeetNote(host.Invite(), text, back) && !back.proven);
	const Secret plain = GenerateSecret();
	note.role = MeetRole::Host;
	CHECK(SealMeetNote(plain, note, text) && OpenMeetNote(plain, text, back) && !back.proven);

	// Yesterday's still counts, an hour of a clock that is ahead does too; what is older is known as the host's and no more
	const uint32_t now = NoteMinute();
	for(const auto &[minute, proven] : std::vector<std::pair<uint32_t, bool>>{ { now - 23 * 60, true }, { now + 23 * 60, true }, { now - 25 * 60, false },
			{ now + 25 * 60, false }, { 0, false }, { UINT32_MAX, false } })
	{
		CHECK(SealMeetNote(host, note, text, minute) && OpenMeetNote(host.Invite(), text, back) && back.proven == proven && back.other_day == !proven);
		WebAnswers old;
		CHECK(SealWebAnswers(host, WebAnswers(), text, minute) && OpenWebAnswers(host.Invite(), text, old) && old.proven == proven);
	}

	// The bodies themselves: every bit counts
	for(const NoteKind kind : { NoteKind::App, NoteKind::Browsers })
	{
		std::vector<uint8_t> body = { 1, 2, 3, 4, 5, 6, 7, 8 };
		const size_t end = body.size();
		CHECK(AppendNoteProof(body, kind, host, kNoteNoBrowsers));
		CHECK(body.size() == end + 2 + 6 + (kind == NoteKind::App ? 33 : 65) + 64);
		uint8_t flags = 0;
		CHECK(Shown(body, end, kind, host.Invite(), &flags) && flags == kNoteNoBrowsers);
		CHECK(!Shown(body, end, kind == NoteKind::App ? NoteKind::Browsers : NoteKind::App, host.Invite()));
		CHECK(!Shown(body, end, kind, other.Invite()) && !Shown(body, end, kind, plain));
		for(size_t i = 0; i < body.size() * 8; i++)
		{
			std::vector<uint8_t> turned = body;
			turned[i / 8] ^= static_cast<uint8_t>(1 << (i % 8));
			CHECK(!Shown(turned, end, kind, host.Invite()));
		}
		for(size_t size = 0; size < body.size(); size++)
			CHECK(!Shown(std::vector<uint8_t>(body.begin(), body.begin() + static_cast<std::ptrdiff_t>(size)), end, kind, host.Invite()));
		std::vector<uint8_t> by_other = { 1, 2, 3, 4, 5, 6, 7, 8 };
		CHECK(AppendNoteProof(by_other, kind, other) && !Shown(by_other, end, kind, host.Invite()));
	}

	// The note for browsers: also without an answer, and it says when nobody gets in that way
	WebAnswers answers, read;
	answers.protocol = kProtocolVersion;
	answers.fingerprint.fill(7);
	CHECK(SealWebAnswers(host, answers, text) && OpenWebAnswers(host.Invite(), text, read) && read.proven && !read.no_browsers);
	CHECK(text.size() == 270);
	answers.no_browsers = true;
	CHECK(SealWebAnswers(host, answers, text) && OpenWebAnswers(host.Invite(), text, read) && read.proven && read.no_browsers);
	CHECK(SealWebAnswers(host.Invite(), answers, text) && OpenWebAnswers(host.Invite(), text, read) && !read.proven && !read.no_browsers);
}

TEST(hostproof_a_new_invite_is_signed_for_one_guest)
{
	const InviteKey joined = FixedInviteKey();
	InviteKey next, other;
	CHECK(InviteKey::Make(next) && InviteKey::Make(other));
	HandshakeNonce nonce{};
	nonce.fill(9);
	NewKey k;
	k.number = 4;
	k.secret = next.Invite();
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteNewKey(w, k);
	CHECK(AppendNewKeyProof(body, joined, k.secret, k.number, nonce) && body.size() == 20 + 2 + 1 + 64);
	const auto good = [&](const std::vector<uint8_t> &b, const HostPub &pub, const Secret &secret, const HandshakeNonce &n) {
		ByteReader r(b.data(), b.size());
		NewKey got;
		return ReadNewKey(r, got) && CheckNewKeyProof(b, pub, secret, got.secret, got.number, n);
	};
	CHECK(good(body, joined.Public(), joined.Invite(), nonce));
	for(size_t i = 0; i < body.size() * 8; i++)
	{
		std::vector<uint8_t> turned = body;
		turned[i / 8] ^= static_cast<uint8_t>(1 << (i % 8));
		CHECK(!good(turned, joined.Public(), joined.Invite(), nonce));
	}
	for(size_t size = 0; size < body.size(); size++)
		CHECK(!good(std::vector<uint8_t>(body.begin(), body.begin() + static_cast<std::ptrdiff_t>(size)), joined.Public(), joined.Invite(), nonce));
	HandshakeNonce another = nonce;
	another[0]++;
	CHECK(!good(body, joined.Public(), joined.Invite(), another) && !good(body, other.Public(), joined.Invite(), nonce)
		&& !good(body, joined.Public(), other.Invite(), nonce));
	// An older app reads the first twenty bytes
	ByteReader r(body.data(), body.size());
	NewKey back;
	CHECK(ReadNewKey(r, back) && back.number == 4 && back.secret == next.Invite());
}

TEST(hostproof_budget_holds_for_each_network_and_for_all)
{
	ProofBudget budget;
	uint32_t taken = 0;
	for(int i = 0; i < 500; i++)
		taken += budget.Take("a", 1000);
	CHECK(taken == ProofBudget::kPerNetwork);
	CHECK(budget.Take("b", 1000) && !budget.Take("a", 1000));
	taken = 0;
	for(int i = 0; i < 500; i++)
		taken += budget.Take("a", 2000);
	CHECK(taken == ProofBudget::kPerNetworkEachSecond);
	// From everywhere at once: all together have a limit as well, and it is there again a moment later
	ProofBudget all;
	taken = 0;
	for(int i = 0; i < 5000; i++)
		taken += all.Take("net " + std::to_string(i), 1000);
	CHECK(taken == ProofBudget::kTotal);
	taken = 0;
	for(int i = 0; i < 5000; i++)
		taken += all.Take("net " + std::to_string(5000 + i), 2000);
	CHECK(taken <= ProofBudget::kTotalEachSecond);
	CHECK(all.Take("late", 60000));
}

/** A host whose invite names it, as the apps will make them. */
static std::unique_ptr<TestHost> NamedHost(const InviteKey &key, size_t max_guests = 4, const std::function<void(HostConfig &)> &tweak = nullptr)
{
	return std::make_unique<TestHost>(max_guests, std::vector<uint8_t>(), [&](HostConfig &c) {
		c.named_invite = key;
		c.secret = key.Invite();
		if(tweak)
			tweak(c);
	});
}

/** Somebody on the way between a guest and its host: everything goes through here, and may be changed, kept or added to. */
struct OnTheWay
{
	using Packet = std::vector<uint8_t>;
	UdpSocket front, back;
	Address host, guest;
	std::mutex mutex;
	/** Each packet before it goes on; false keeps it back. `also` goes before it. */
	std::function<bool(Packet &p, std::vector<Packet> &also)> to_host, to_guest;
	std::vector<Packet> seen;
	std::atomic<bool> stop{false};
	std::thread thread;

	explicit OnTheWay(uint16_t host_port)
	{
		std::vector<Address> addrs;
		CHECK(Resolve("127.0.0.1", host_port, addrs, nullptr));
		host = addrs[0];
		CHECK(front.Bind(0, nullptr) && back.OpenFor(host, nullptr));
		thread = std::thread([this] {
			uint8_t buf[2048];
			while(!stop)
			{
				Address from;
				int n = front.RecvFrom(buf, sizeof(buf), from, 2);
				if(n > 0)
				{
					guest = from;
					Pass(Packet(buf, buf + n), to_host, back, host);
				}
				n = back.RecvFrom(buf, sizeof(buf), from, 2);
				if(n > 0 && guest.IsValid())
					Pass(Packet(buf, buf + n), to_guest, front, guest);
			}
		});
	}
	~OnTheWay()
	{
		stop = true;
		thread.join();
	}

	void Pass(Packet p, const std::function<bool(Packet &, std::vector<Packet> &)> &change, UdpSocket &out, const Address &to)
	{
		std::lock_guard<std::mutex> lock(mutex);
		seen.push_back(p);
		std::vector<Packet> also;
		const bool on = !change || change(p, also);
		for(const Packet &a : also)
			out.SendTo(a.data(), a.size(), to);
		if(on)
			out.SendTo(p.data(), p.size(), to);
	}

	Invite InviteHere(const Secret &secret) const
	{
		Invite invite;
		invite.host = "127.0.0.1";
		invite.port = front.LocalPort();
		invite.secret = secret;
		return invite;
	}

	/** Of the sealed packets of the session that went by: how many there were, and how many the invite alone opens. */
	std::pair<size_t, size_t> OpenedWith(const Secret &secret)
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::vector<SessionKeys> keys;
		std::vector<uint8_t> payload;
		size_t sealed = 0, opened = 0;
		for(const Packet &p : seen)
		{
			PacketHeader header;
			if(!ParseHeader(p.data(), p.size(), header))
				continue;
			if(header.type == PacketType::Welcome && OpenPacket(DeriveWelcomeKey(secret), p.data(), p.size(), payload))
			{
				ByteReader r(payload.data(), payload.size());
				WelcomePayload w;
				CHECK(ReadWelcome(r, w));
				keys.push_back(DeriveSessionKeys(secret, w.guest_nonce, w.host_nonce));
			}
			else if(header.type != PacketType::Hello && header.type != PacketType::Waiting && header.type != PacketType::Reject)
			{
				sealed++;
				opened += std::any_of(keys.begin(), keys.end(), [&](const SessionKeys &k) {
					return OpenPacket(k.guest_to_host, p.data(), p.size(), payload) || OpenPacket(k.host_to_guest, p.data(), p.size(), payload);
				});
			}
		}
		return { sealed, opened };
	}
};

/** What somebody with the invite can do with a handshake packet: open it, change it, seal it again. */
static bool Resealed(const Key &key, std::vector<uint8_t> &packet, PacketType type, const std::function<bool(std::vector<uint8_t> &)> &change)
{
	PacketHeader header;
	std::vector<uint8_t> payload;
	return ParseHeader(packet.data(), packet.size(), header) && header.type == type && OpenPacket(key, packet.data(), packet.size(), payload)
		&& change(payload) && SealHandshakePacket(key, type, payload.data(), payload.size(), packet);
}

/** Takes the key out of a Hello and leaves the rest as it was, its nonce too. */
static bool WithoutKey(const Secret &secret, std::vector<uint8_t> &packet, const ExchangeKey *instead = nullptr)
{
	return Resealed(DeriveHelloKey(secret), packet, PacketType::Hello, [&](std::vector<uint8_t> &payload) {
		HelloPayload hello;
		ByteReader r(payload.data(), payload.size());
		if(!ReadHello(r, hello))
			return false;
		hello.supporter_key = instead ? ExchangeField(instead->pub, 40) : std::string();
		if(instead)
			hello.guest_nonce = NonceOfExchange(instead->pub);
		payload.clear();
		ByteWriter w(payload);
		WriteHello(w, hello);
		return true;
	});
}

TEST(net_session_keys_are_the_sessions_own)
{
	// Somebody with the invite who only listens opens nothing, whatever the invite is
	for(const bool named : { false, true })
	{
		InviteKey key(GenerateSecret());
		if(named)
			CHECK(InviteKey::Make(key));
		auto h = NamedHost(key, 4, [&](HostConfig &c) { c.secret = key.Invite(); });
		OnTheWay way(h->host->Port());
		TestGuest g(way.InviteHere(key.Invite()), "Ann");
		CHECK(g.Connect());
		CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
		CHECK(g.client->FreshKeys() && g.client->HostChecked() == (named ? HostCheck::Checked : HostCheck::NotPossible));
		CHECK(h->host->Guests()[0].line_certain);
		for(int i = 0; i < 10; i++)
		{
			h->host->SendChat("words " + std::to_string(i), ChatEmbed(), {});
			SleepMs(30);
		}
		CHECK(WaitFor([&] { return g.Chats().size() == 10; }, 2000));
		const auto count = way.OpenedWith(key.Invite());
		CHECK(count.first > 20 && count.second == 0);
	}
	// An older app on either side: as ever, with the keys the invite gives
	TestHost h;
	OnTheWay way(h.host->Port());
	const Secret secret = h.config.secret;
	way.to_host = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &) { WithoutKey(secret, p); return true; };
	TestGuest g(way.InviteHere(secret), "Older");
	CHECK(g.Connect() && !g.client->FreshKeys());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	CHECK(!h.host->Guests()[0].line_certain);
	SleepMs(300);
	const auto count = way.OpenedWith(secret);
	CHECK(count.first > 3 && count.second == count.first);
	TestHost again;
	RawGuest old;
	CHECK(old.Join(again.MakeInvite()));
	CHECK(WaitFor([&] { return again.host->Guests().size() == 1; }, 2000) && !again.host->Guests()[0].line_certain);
}

TEST(net_an_invite_that_names_its_host_leads_to_nobody_else)
{
	InviteKey key;
	CHECK(InviteKey::Make(key));
	// Somebody else who has the invite is there instead of the host, and lets in, refuses, asks or is full
	struct Case
	{
		JoinPolicy policy;
		bool locked;
		const char *error;
	};
	for(const Case &c : { Case{ JoinPolicy::Open, false, kUnprovenHostText }, Case{ JoinPolicy::Ask, false, nullptr },
			 Case{ JoinPolicy::Open, true, kUnprovenHostText } })
	{
		TestHost other(4, {}, [&](HostConfig &h) {
			h.secret = key.Invite();
			h.join_policy = c.policy;
		});
		other.host->SetLocked(c.locked);
		std::atomic<int> waiting{0}, looking{0};
		TestGuest g(other.MakeInvite(), "Ann", kWantAll, 700, {}, 0, 1500, [&](ClientConfig &cc) {
			cc.on_waiting = [&] { waiting++; };
			cc.on_looking = [&] { looking++; };
			cc.admission_timeout_ms = 1200;
		});
		std::string error;
		const uint64_t started = NowMs();
		CHECK(!g.Connect(&error));
		CHECK(NowMs() - started >= 700); // it went on looking for its host
		CHECK(waiting == 0 && looking == (c.policy == JoinPolicy::Ask ? 1 : 0));
		if(c.error)
			CHECK(error == c.error);
		CHECK(other.host->Guests().size() <= 1);
	}
	// The host itself is there, and everybody the invite leads to is let in
	auto h = NamedHost(key);
	TestGuest g(h->MakeInvite(), "Ann");
	CHECK(g.Connect() && g.client->HostChecked() == HostCheck::Checked && g.client->FreshKeys());
}

TEST(net_what_others_answer_neither_ends_nor_takes_over_a_join)
{
	InviteKey key, other;
	CHECK(InviteKey::Make(key) && InviteKey::Make(other));
	auto h = NamedHost(key, 30);
	const Secret secret = key.Invite();
	const Key welcome_key = DeriveWelcomeKey(secret);
	// From the first moment on every answer there is from somebody with the invite comes before the host's own
	OnTheWay way(h->host->Port());
	way.to_guest = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &also) {
		PacketHeader header;
		std::vector<uint8_t> payload;
		if(!ParseHeader(p.data(), p.size(), header) || header.type != PacketType::Welcome || !OpenPacket(welcome_key, p.data(), p.size(), payload))
			return true;
		for(const RejectReason reason : { RejectReason::Full, RejectReason::Version, RejectReason::Refused, RejectReason::Locked })
		{
			std::vector<uint8_t> body(payload.begin(), payload.begin() + 16), packet;
			body.push_back(static_cast<uint8_t>(reason));
			CHECK(SealHandshakePacket(welcome_key, PacketType::Reject, body.data(), body.size(), packet));
			also.push_back(packet);
		}
		std::vector<uint8_t> packet;
		CHECK(SealHandshakePacket(welcome_key, PacketType::Waiting, payload.data(), 16, packet));
		also.push_back(packet);
		packet[1]++; // another version's Welcome cannot be read at all
		also.push_back(packet);
		// A Welcome of theirs: without a block, and with one by a key of their own
		ByteReader r(payload.data(), payload.size());
		WelcomePayload w;
		CHECK(ReadWelcome(r, w));
		std::vector<uint8_t> bare(payload.begin(), payload.end() - static_cast<std::ptrdiff_t>(r.remaining()));
		CHECK(SealHandshakePacket(welcome_key, PacketType::Welcome, bare.data(), bare.size(), packet));
		also.push_back(packet);
		ExchangeKey x;
		CHECK(MakeExchangeKey(x) && AppendAnswerProof(bare, PacketType::Welcome, x.pub, &x.pub, &other));
		CHECK(SealHandshakePacket(welcome_key, PacketType::Welcome, bare.data(), bare.size(), packet));
		also.push_back(packet);
		return true;
	};
	for(int i = 0; i < 5; i++)
	{
		std::atomic<int> waiting{0}, looking{0};
		TestGuest g(way.InviteHere(secret), "Ann", kWantAll, 3000, {}, 0, 1500, [&](ClientConfig &c) {
			c.on_waiting = [&] { waiting++; };
			c.on_looking = [&] { looking++; };
		});
		std::string error;
		CHECK(g.Connect(&error) && g.client->HostChecked() == HostCheck::Checked);
		CHECK(waiting == 0 && looking == 1);
		if(!error.empty())
			std::printf("    %s\n", error.c_str());
	}

	// The host's own answer, changed anywhere, is none: not with a named host, nor with an exchange alone
	for(const bool named : { true, false })
	{
		const InviteKey own = named ? key : InviteKey(GenerateSecret());
		auto host = NamedHost(own, 30, [&](HostConfig &c) { c.secret = own.Invite(); });
		const Key seal = DeriveWelcomeKey(own.Invite());
		for(int change = 0; change < 8; change++)
		{
			OnTheWay m(host->host->Port());
			m.to_guest = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &) {
				Resealed(seal, p, PacketType::Welcome, [&](std::vector<uint8_t> &payload) {
					ByteReader r(payload.data(), payload.size());
					WelcomePayload w;
					CHECK(ReadWelcome(r, w));
					const size_t end = payload.size() - r.remaining();
					switch(change)
					{
						case 0: payload[end + 1]++; break;                      // longer than it is
						case 1: payload[end + 2] = 9; break;                    // a form nobody knows
						case 2: payload[end + 3] = named ? 2 : 0; break;        // the weaker way
						case 3: payload.resize(payload.size() - 1); break;      // cut
						case 4: payload[end + 4] ^= 1; break;                   // another key
						case 5: payload[end - 1] ^= 1; break;                   // another word of the host's
						case 6: payload.back() ^= 1; break;                     // another confirmation
						default: payload[20] ^= 1; break;                       // another nonce of the host's
					}
					return true;
				});
				return true;
			};
			TestGuest g(m.InviteHere(own.Invite()), "Ann", kWantAll, 500);
			CHECK(!g.Connect());
		}
	}
}

TEST(net_a_hello_changed_on_the_way_gives_nobody_a_way_in)
{
	InviteKey key;
	CHECK(InviteKey::Make(key));
	const Secret secret = key.Invite();
	ExchangeKey theirs;
	CHECK(MakeExchangeKey(theirs));
	for(const bool swapped : { false, true })
	{
		auto h = NamedHost(key);
		OnTheWay way(h->host->Port());
		way.to_host = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &) {
			WithoutKey(secret, p, swapped ? &theirs : nullptr);
			return true;
		};
		if(swapped)
		{
			// The guest would not know its own nonce in the answer
			way.to_guest = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &) {
				Resealed(DeriveWelcomeKey(secret), p, PacketType::Welcome, [&](std::vector<uint8_t> &payload) {
					std::lock_guard<std::mutex> lock(h->mutex);
					for(const auto &s : way.seen)
					{
						std::vector<uint8_t> hello;
						PacketHeader header;
						if(ParseHeader(s.data(), s.size(), header) && header.type == PacketType::Hello
							&& OpenPacket(DeriveHelloKey(secret), s.data(), s.size(), hello))
							std::copy(hello.begin(), hello.begin() + 16, payload.begin());
					}
					return true;
				});
				return true;
			};
		}
		TestGuest g(way.InviteHere(secret), "Ann", kWantAll, 700);
		std::string error;
		CHECK(!g.Connect(&error) && error == kUnprovenHostText);
	}
}

/** Another Hello around the same key and nonce. */
static bool OtherWords(const Secret &secret, std::vector<uint8_t> &packet, const std::function<void(HelloPayload &)> &change)
{
	return Resealed(DeriveHelloKey(secret), packet, PacketType::Hello, [&](std::vector<uint8_t> &payload) {
		HelloPayload hello;
		ByteReader r(payload.data(), payload.size());
		if(!ReadHello(r, hello))
			return false;
		change(hello);
		payload.clear();
		ByteWriter w(payload);
		WriteHello(w, hello);
		return true;
	});
}

TEST(net_the_host_answers_a_guests_own_words_or_not_at_all)
{
	struct Case
	{
		const char *what;
		bool named, locked;
		std::function<void(HelloPayload &)> change;
	};
	const auto as_bob = [](HelloPayload &h) {
		h.name = "Bob";
		h.player_id = 0x22;
	};
	const auto ticket = [](HelloPayload &h) { h.ticket = "junk"; };
	for(const Case &c : { Case{ "another player", true, false, as_bob }, Case{ "another player", false, false, as_bob },
			 Case{ "a ticket", true, false, ticket }, Case{ "another player, locked", true, true, as_bob } })
	{
		InviteKey key(GenerateSecret());
		if(c.named)
			CHECK(InviteKey::Make(key));
		const Secret secret = key.Invite();
		auto h = NamedHost(key);
		{
			TestGuest first(h->MakeInvite(), "Ann", kWantAll, 3000, {}, 0x77);
			CHECK(first.Connect());
			CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
		}
		CHECK(WaitFor([&] { return h->host->Guests().empty(); }, 4000));
		h->host->SetLocked(c.locked); // she was in, and may come back
		{
			// Only the other Hello arrives: she is not in under another name, and is told no reason that is not hers
			OnTheWay way(h->host->Port());
			way.to_host = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &) {
				OtherWords(secret, p, c.change);
				return true;
			};
			TestGuest g(way.InviteHere(secret), "Ann", kWantAll, 700, {}, 0x77);
			std::string error;
			const bool in = g.Connect(&error);
			CHECK(!in && (c.named ? error == kUnprovenHostText : error.find("did not let you in") == std::string::npos));
			if(in || (c.named && error != kUnprovenHostText))
				std::printf("    %s, named %d: in %d, \"%s\"\n", c.what, c.named, in, error.c_str());
		}
		// Both arrive, the other one first: the host lets her in with her own words
		OnTheWay way(h->host->Port());
		way.to_host = [&](std::vector<uint8_t> &p, std::vector<std::vector<uint8_t>> &also) {
			std::vector<uint8_t> other = p;
			if(OtherWords(secret, other, c.change))
				also.push_back(other);
			return true;
		};
		TestGuest g(way.InviteHere(secret), "Ann", kWantAll, 3000, {}, 0x77);
		const bool in = g.Connect() && g.client->FreshKeys();
		CHECK(in && WaitFor([&] {
			const auto guests = h->host->Guests();
			return guests.size() == 1 && guests[0].name == "Ann" && guests[0].line_certain;
		}, 2000));
		if(!in)
			std::printf("    %s, named %d: not in with both\n", c.what, c.named);
	}
}

/** A Hello with a key, as an app's. */
static void SayHello(UdpSocket &s, const Address &to, const Secret &secret, const ExchangeKey &k, uint64_t player, const std::string &name)
{
	HelloPayload hello;
	hello.guest_nonce = NonceOfExchange(k.pub);
	hello.supporter_key = ExchangeField(k.pub, 60);
	hello.name = name;
	hello.player_id = player;
	std::vector<uint8_t> body, packet;
	ByteWriter w(body);
	WriteHello(w, hello);
	CHECK(SealHandshakePacket(DeriveHelloKey(secret), PacketType::Hello, body.data(), body.size(), packet));
	s.SendTo(packet.data(), packet.size(), to);
}

TEST(net_many_who_are_not_let_in_keep_nobody_out)
{
	// The door is locked, and from the same network as a guest who was in come more Hellos than the host answers
	InviteKey key;
	CHECK(InviteKey::Make(key));
	auto h = NamedHost(key);
	{
		TestGuest first(h->MakeInvite(), "Ann", kWantAll, 3000, {}, 0x77);
		CHECK(first.Connect());
		CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
	}
	CHECK(WaitFor([&] { return h->host->Guests().empty(); }, 4000));
	h->host->SetLocked(true);
	std::atomic<bool> stop{false};
	std::atomic<uint64_t> said{0};
	std::thread many([&] {
		UdpSocket s;
		std::vector<Address> addrs;
		CHECK(Resolve("127.0.0.1", h->host->Port(), addrs, nullptr) && s.OpenFor(addrs[0], nullptr));
		while(!stop)
		{
			ExchangeKey k;
			CHECK(MakeExchangeKey(k));
			SayHello(s, addrs[0], key.Invite(), k, 1000 + said, "Many");
			said++;
			SleepMs(2);
		}
	});
	CHECK(WaitFor([&] { return said > 2 * ProofBudget::kPerNetwork; }, 5000));
	for(int i = 0; i < 3; i++)
	{
		TestGuest g(h->MakeInvite(), "Ann", kWantAll, 3000, {}, 0x77);
		std::string error;
		CHECK(g.Connect(&error) && error.empty());
	}
	stop = true;
	many.join();
}

TEST(net_who_comes_back_while_the_host_has_made_enough_keys_keeps_the_place)
{
	TestHost h(4);
	const Invite invite = h.MakeInvite();
	TestGuest ann(invite, "Ann", kWantAll, 3000, {}, 0x77);
	CHECK(ann.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	UdpSocket s;
	std::vector<Address> addrs;
	CHECK(Resolve("127.0.0.1", h.host->Port(), addrs, nullptr) && s.OpenFor(addrs[0], nullptr));
	for(uint32_t i = 0; i < 2 * ProofBudget::kPerNetwork; i++)
	{
		ExchangeKey k;
		CHECK(MakeExchangeKey(k));
		SayHello(s, addrs[0], invite.secret, k, 0x99, "Many"); // the same player each time: one place
		if(i % 10 == 9)
			SleepMs(1);
	}
	ExchangeKey k;
	CHECK(MakeExchangeKey(k));
	SayHello(s, addrs[0], invite.secret, k, 0x77, "Ann");
	SleepMs(50);
	// Either her next Hello's turn is still to come, or this one was answered: her place is hers
	const auto guests = h.host->Guests();
	CHECK(std::count_if(guests.begin(), guests.end(), [](const auto &g) { return g.name == "Ann"; }) == 1);
}

TEST(net_what_the_host_itself_answers_counts_at_once)
{
	InviteKey key;
	CHECK(InviteKey::Make(key));
	const auto try_it = [&](TestHost &h, const Invite &invite, std::string &error, std::atomic<int> &waiting) {
		TestGuest g(invite, "Ann", kWantAll, 4000, {}, 0x77, 1500, [&](ClientConfig &c) { c.on_waiting = [&] { waiting++; }; });
		const uint64_t started = NowMs();
		const bool in = g.Connect(&error);
		CHECK(NowMs() - started < 2500);
		(void)h;
		return in;
	};
	for(const bool relayed : { false, true })
	{
		TestRelay r;
		const auto with = [&](size_t most, JoinPolicy policy) {
			auto h = NamedHost(key, most, [&](HostConfig &c) {
				c.join_policy = policy;
				if(relayed)
					c.relay = r.Link();
			});
			if(relayed)
				CHECK(WaitFor([&] { return h->host->Reach().relay == RelayState::Ok; }, 3000));
			return h;
		};
		const auto invite = [&](TestHost &h) { return relayed ? r.InviteFor(h) : h.MakeInvite(); };
		std::string error;
		std::atomic<int> waiting{0};
		{
			auto h = with(4, JoinPolicy::Open);
			h->host->SetLocked(true);
			CHECK(!try_it(*h, invite(*h), error, waiting) && error.find("closed the session") != std::string::npos && waiting == 0);
		}
		{
			auto h = with(1, JoinPolicy::Open);
			TestGuest first(invite(*h), "First");
			CHECK(first.Connect() && first.client->HostChecked() == (relayed ? HostCheck::OlderRelay : HostCheck::Checked));
			CHECK(first.client->FreshKeys() == !relayed);
			CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
			CHECK(h->host->Guests()[0].line_certain == !relayed);
			CHECK(!try_it(*h, invite(*h), error, waiting) && error.find("full") != std::string::npos && waiting == 0);
		}
		{
			auto h = with(4, JoinPolicy::Ask);
			std::thread decides([&] {
				CHECK(WaitFor([&] { return h->host->Pending().size() == 1; }, 2000));
				SleepMs(400);
				for(const PendingGuest &p : h->host->Pending())
					h->host->Admit(p.id, true);
			});
			CHECK(try_it(*h, invite(*h), error, waiting) && waiting == 1);
			decides.join();
		}
		{
			waiting = 0;
			auto h = with(4, JoinPolicy::Ask);
			std::thread decides([&] {
				CHECK(WaitFor([&] { return h->host->Pending().size() == 1; }, 2000));
				SleepMs(300);
				for(const PendingGuest &p : h->host->Pending())
					h->host->Admit(p.id, false);
			});
			CHECK(!try_it(*h, invite(*h), error, waiting) && waiting == 1 && error.find("did not let you in") != std::string::npos);
			decides.join();
		}
	}
}

TEST(net_a_host_signs_so_much_and_no_more)
{
	InviteKey key;
	CHECK(InviteKey::Make(key));
	for(const char *answer : { "locked", "asks", "full" })
	{
		const std::string what = answer;
		auto h = NamedHost(key, what == "full" ? 1 : 4, [&](HostConfig &c) { c.join_policy = what == "asks" ? JoinPolicy::Ask : JoinPolicy::Open; });
		h->host->SetLocked(what == "locked");
		std::unique_ptr<TestGuest> inside;
		if(what == "full")
		{
			inside = std::make_unique<TestGuest>(h->MakeInvite(), "Inside");
			CHECK(inside->Connect());
		}
		UdpSocket s;
		std::vector<Address> addrs;
		CHECK(Resolve("127.0.0.1", h->host->Port(), addrs, nullptr) && s.OpenFor(addrs[0], nullptr));
		// Many Hellos, each with a key of its own, and one that is asked again and again
		std::vector<ExchangeKey> keys(301);
		for(ExchangeKey &k : keys)
			CHECK(MakeExchangeKey(k));
		const auto words = [&](const ExchangeKey &k) {
			HelloPayload hello;
			hello.guest_nonce = NonceOfExchange(k.pub);
			hello.supporter_key = ExchangeField(k.pub, 60);
			hello.name = "Many";
			std::vector<uint8_t> body;
			ByteWriter w(body);
			WriteHello(w, hello);
			return body;
		};
		const auto say = [&](const ExchangeKey &k) {
			const std::vector<uint8_t> body = words(k);
			std::vector<uint8_t> packet;
			CHECK(SealHandshakePacket(DeriveHelloKey(key.Invite()), PacketType::Hello, body.data(), body.size(), packet));
			CHECK(packet.size() >= kExchangeHelloSize);
			s.SendTo(packet.data(), packet.size(), addrs[0]);
		};
		size_t answers = 0, signed_ones = 0, for_first = 0, longest = 0;
		const auto listen = [&](int ms) {
			uint8_t buf[2048];
			Address from;
			int n;
			while((n = s.RecvFrom(buf, sizeof(buf), from, ms)) > 0)
			{
				std::vector<uint8_t> payload;
				PacketHeader header;
				if(!ParseHeader(buf, static_cast<size_t>(n), header) || !OpenPacket(DeriveWelcomeKey(key.Invite()), buf, static_cast<size_t>(n), payload))
					continue;
				answers++;
				longest = std::max(longest, static_cast<size_t>(n));
				for(const ExchangeKey &k : keys)
				{
					if(std::equal(payload.begin(), payload.begin() + 16, NonceOfExchange(k.pub).begin()))
					{
						signed_ones += ReadAnswerProof(payload, header.type == PacketType::Reject ? 17 : 16, header.type, HelloMark(words(k)), key.Invite()).HasHost();
						for_first += &k == &keys[0];
					}
				}
			}
		};
		const uint64_t started = NowMs();
		for(int i = 0; i < 20; i++)
		{
			say(keys[0]);
			listen(1);
		}
		for(size_t i = 1; i < keys.size(); i++)
		{
			say(keys[i]);
			if(i % 20 == 0)
				listen(1);
		}
		listen(100);
		const uint64_t took = NowMs() - started;
		// Never one without the signature, and asking again costs the host nothing
		CHECK(signed_ones == answers && for_first == 20);
		CHECK(answers <= 20 + ProofBudget::kPerNetwork + took * ProofBudget::kPerNetworkEachSecond / 1000 + 1 && answers >= 40);
		if(signed_ones != answers || for_first != 20 || answers < 40)
			std::printf("    %s: %zu answers, %zu signed, %zu to the first, %llu ms\n", answer, answers, signed_ones, for_first, static_cast<unsigned long long>(took));
		CHECK(longest <= 2 * kExchangeHelloSize);
		if(inside)
			CHECK(inside->disconnects == 0 && h->host->Guests().size() == 1);
	}
}

TEST(net_an_old_hello_sent_again_draws_nothing_once_its_guest_is_in)
{
	TestHost h;
	OnTheWay way(h.host->Port());
	TestGuest g(way.InviteHere(h.config.secret), "Ann");
	CHECK(g.Connect());
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	std::vector<uint8_t> hello;
	{
		std::lock_guard<std::mutex> lock(way.mutex);
		hello = way.seen.front();
	}
	UdpSocket s;
	CHECK(s.OpenFor(way.host, nullptr));
	uint8_t buf[2048];
	Address from;
	for(int i = 0; i < 3; i++)
	{
		s.SendTo(hello.data(), hello.size(), way.host);
		CHECK(s.RecvFrom(buf, sizeof(buf), from, 100) <= 0);
	}
	CHECK(g.disconnects == 0);
}

/** An older relay in one piece with the host behind it: signed by the host, sealed with the keys the invite gives. */
struct RawNamedHost
{
	InviteKey key;
	UdpSocket s;
	Address guest;
	SessionKeys keys;
	uint64_t counter = 0;
	HandshakeNonce guest_nonce{};

	explicit RawNamedHost(const InviteKey &key) : key(key) { CHECK(s.Bind(0, nullptr)); }

	/** Waits for a Hello and lets its guest in. */
	void LetIn()
	{
		uint8_t buf[2048];
		std::vector<uint8_t> payload;
		Key guest_key{};
		HelloPayload hello;
		for(;;)
		{
			const int n = s.RecvFrom(buf, sizeof(buf), guest, 3000);
			CHECK(n > 0);
			if(n <= 0)
				return;
			ByteReader r(payload.data(), 0);
			if(OpenPacket(DeriveHelloKey(key.Invite()), buf, static_cast<size_t>(n), payload))
				break;
		}
		ByteReader r(payload.data(), payload.size());
		CHECK(ReadHello(r, hello) && ReadExchangeField(hello.supporter_key, hello.guest_nonce, guest_key));
		guest_nonce = hello.guest_nonce;
		WelcomePayload w;
		w.guest_nonce = guest_nonce;
		RandomBytes(w.host_nonce.data(), w.host_nonce.size());
		w.conn_id = 5;
		w.slot = 1;
		w.host_name = "Host";
		std::vector<uint8_t> body, packet;
		ByteWriter bw(body);
		WriteWelcome(bw, w);
		CHECK(AppendAnswerProof(body, PacketType::Welcome, HelloMark(payload), nullptr, &key));
		keys = DeriveSessionKeys(key.Invite(), guest_nonce, w.host_nonce);
		CHECK(SealHandshakePacket(DeriveWelcomeKey(key.Invite()), PacketType::Welcome, body.data(), body.size(), packet));
		s.SendTo(packet.data(), packet.size(), guest);
	}

	/** Sends a new invite, with a signature by `by` (or none), and says whether the guest acknowledged it. */
	bool Tell(uint32_t number, const Secret &next, const InviteKey *by, const Secret *signed_for = nullptr)
	{
		NewKey k;
		k.number = number;
		k.secret = next;
		std::vector<uint8_t> body, packet;
		ByteWriter w(body);
		WriteNewKey(w, k);
		if(by)
			CHECK(AppendNewKeyProof(body, *by, signed_for ? *signed_for : next, number, guest_nonce));
		CHECK(SealPacket(keys.host_to_guest, PacketType::NewKey, 5, ++counter, body.data(), body.size(), packet));
		s.SendTo(packet.data(), packet.size(), guest);
		const uint64_t until = NowMs() + 250;
		uint8_t buf[2048];
		Address from;
		while(NowMs() < until)
		{
			const int n = s.RecvFrom(buf, sizeof(buf), from, 10);
			PacketHeader header;
			std::vector<uint8_t> payload;
			if(n > 0 && ParseHeader(buf, static_cast<size_t>(n), header) && header.type == PacketType::NewKeyAck
				&& OpenPacket(keys.guest_to_host, buf, static_cast<size_t>(n), payload))
			{
				ByteReader r(payload.data(), payload.size());
				if(r.U32() == number)
					return true;
			}
			// The guest hears something now and then, or it takes the session for lost
			const std::vector<uint8_t> none(3, 0);
			if(SealPacket(keys.host_to_guest, PacketType::Pong, 5, ++counter, none.data(), none.size(), packet))
				s.SendTo(packet.data(), packet.size(), guest);
		}
		return false;
	}
};

TEST(net_a_new_invite_is_taken_only_from_the_host_that_was_checked)
{
	InviteKey key, second, third, theirs;
	CHECK(InviteKey::Make(key) && InviteKey::Make(second) && InviteKey::Make(third) && InviteKey::Make(theirs));
	RawNamedHost h(key);
	Invite invite;
	invite.host = "127.0.0.1";
	invite.port = h.s.LocalPort();
	invite.secret = key.Invite();
	TestGuest g(invite, "Ann", kWantAll, 3000, {}, 0, 20000);
	std::thread lets([&] { h.LetIn(); });
	CHECK(g.Connect() && g.client->HostChecked() == HostCheck::OlderRelay);
	lets.join();
	// A relay that makes up an invite of its own: without a signature, with its own, or with the host's for another one
	CHECK(!h.Tell(1, theirs.Invite(), nullptr) && !h.Tell(1, theirs.Invite(), &theirs) && !h.Tell(1, theirs.Invite(), &key, &second.Invite()));
	// Nor is one taken from the host itself that names nobody
	CHECK(!h.Tell(1, GenerateSecret(), &key));
	CHECK(g.NewInvites().empty());
	// The host's own, and the same again when the word about it was lost; later ones with the same key as the first
	CHECK(h.Tell(1, second.Invite(), &key) && h.Tell(1, second.Invite(), &key) && h.Tell(1, second.Invite(), nullptr));
	CHECK(!h.Tell(2, third.Invite(), &second));
	CHECK(h.Tell(3, third.Invite(), &key));
	// An older one that comes late changes nothing, and neither does another one with a number that is taken
	CHECK(!h.Tell(1, second.Invite(), &key) && !h.Tell(3, second.Invite(), &key));
	const auto got = g.NewInvites();
	CHECK(got.size() == 2 && got.back().secret == third.Invite());
}

TEST(net_new_invites_of_a_named_host_bring_everybody_back)
{
	for(const bool relayed : { false, true })
	{
		InviteKey key, second, third;
		CHECK(InviteKey::Make(key) && InviteKey::Make(second) && InviteKey::Make(third));
		TestRelay r;
		auto h = NamedHost(key, 6, [&](HostConfig &c) {
			if(relayed)
				c.relay = r.Link();
		});
		if(relayed)
			CHECK(WaitFor([&] { return h->host->Reach().relay == RelayState::Ok; }, 3000));
		const Invite invite = relayed ? r.InviteFor(*h) : h->MakeInvite();
		auto ann = std::make_unique<TestGuest>(invite, "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
		CHECK(ann->Connect());
		CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
		// Two within one round trip, over a line that loses a lot: the first may never arrive
		h->host->SetSimulatedLoss(0.4, 7);
		ann->client->SetSimulatedLoss(0.4, 8);
		h->host->SetSecret(second, NewKeyFor::GuestsInside);
		h->host->SetSecret(third, NewKeyFor::GuestsInside);
		CHECK(WaitFor([&] { return ann->NewInvite().secret == third.Invite(); }, 6000));
		h->host->SetSimulatedLoss(0.0);
		ann->client->SetSimulatedLoss(0.0);
		const Invite handed = ann->NewInvite();
		ann.reset();
		ann = std::make_unique<TestGuest>(handed, "Ann", 0, 3000, std::vector<uint8_t>(), 0x1111);
		CHECK(ann->Connect() && ann->client->HostChecked() == (relayed ? HostCheck::OlderRelay : HostCheck::Checked));
		TestGuest late(invite, "Late", 0, 600, {}, 0x3333);
		CHECK(!late.Connect());
	}
	// Who came with an invite from before, which names nobody, takes one that does: the next join is checked
	TestHost h;
	InviteKey named, another;
	CHECK(InviteKey::Make(named) && InviteKey::Make(another));
	TestGuest g(h.MakeInvite(), "Ann", 0);
	CHECK(g.Connect() && g.client->HostChecked() == HostCheck::NotPossible);
	CHECK(WaitFor([&] { return h.host->Guests().size() == 1; }, 2000));
	h.host->SetSecret(named, NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return g.NewInvite().secret == named.Invite(); }, 3000));
	h.host->SetSecret(another, NewKeyFor::GuestsInside);
	CHECK(WaitFor([&] { return g.NewInvite().secret == another.Invite(); }, 3000));
	TestGuest next(g.NewInvite(), "Ben", 0);
	CHECK(next.Connect() && next.client->HostChecked() == HostCheck::Checked);
}

TEST(net_the_meeting_point_leads_to_the_host_the_invite_names)
{
	InviteKey key;
	CHECK(InviteKey::Make(key));
	FakeMeetingPoint point;
	EchoStunServer stun;
	const auto meet = TestMeet(point, { stun.port });
	Invite invite;
	invite.secret = key.Invite(); // no address: the meeting point alone
	// Somebody with the invite was there first and lets everybody in
	TestHost other(4, {}, [&](HostConfig &c) {
		c.secret = key.Invite();
		c.meet = meet;
	});
	CHECK(WaitFor([&] { return point.Notes("h") > 0; }, 3000));
	CHECK(LookForHost(meet.url, meet.post, key.Invite()) == HostLook::NotThere);
	{
		TestGuest g(invite, "Ann", kWantAll, 900, {}, 0, 1500, [&](ClientConfig &c) { c.meet = meet; });
		std::string error;
		std::atomic<bool> told{false};
		std::thread watches([&] {
			for(int i = 0; i < 80; i++)
			{
				told = told || point.Notes("g") > 0;
				SleepMs(10);
			}
		});
		CHECK(!g.Connect(&error) && error == kUnprovenHostText);
		watches.join();
		// Nothing of the guest's: neither its addresses at the meeting point, nor a word to the other one
		CHECK(!told && other.host->Guests().empty());
	}
	{
		std::lock_guard<std::mutex> lock(point.mutex);
		for(auto &room : point.rooms)
		{
			for(auto &e : room.second)
				e.token.clear(); // as two hosts can be there at an older meeting point
		}
	}
	auto h = NamedHost(key, 4, [&](HostConfig &c) { c.meet = meet; });
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(point.mutex);
		for(auto &room : point.rooms)
		{
			for(auto &e : room.second)
				e.token.clear();
		}
		MeetNote note;
		for(auto &room : point.rooms)
		{
			for(auto &e : room.second)
			{
				if(OpenMeetNote(key.Invite(), e.note, note) && note.proven)
					return true;
			}
		}
		return false;
	}, 3000));
	TestGuest g(invite, "Ann", kWantAll, 3000, {}, 0, 1500, [&](ClientConfig &c) { c.meet = meet; });
	CHECK(g.Connect() && g.client->HostChecked() == HostCheck::Checked);
	CHECK(WaitFor([&] { return h->host->Guests().size() == 1; }, 2000));
	CHECK(other.host->Guests().empty());
	CHECK(LookForHost(meet.url, meet.post, key.Invite()) == HostLook::There);
}

/** The note for browsers a named host has at the meeting point, if it is there. */
static bool BrowsersNote(FakeMeetingPoint &point, const Secret &secret, WebAnswers &out)
{
	std::lock_guard<std::mutex> lock(point.mutex);
	for(auto &room : point.rooms)
	{
		for(auto &e : room.second)
		{
			if(e.role == "h" && OpenWebAnswers(secret, e.note, out))
				return true;
		}
	}
	return false;
}

TEST(net_a_named_hosts_note_of_another_day_leads_nobody_anywhere)
{
	InviteKey key;
	CHECK(InviteKey::Make(key));
	FakeMeetingPoint point;
	// Somebody kept the host's own note and puts it back two days later: their socket hears nothing, their room gets no note
	UdpSocket theirs;
	CHECK(theirs.Bind(0, nullptr));
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 9;
	MeetCandidate c;
	c.kind = CandidateKind::Public;
	CHECK(ParseAddress("127.0.0.1", theirs.LocalPort(), c.address));
	note.candidates.push_back(c);
	std::string text;
	CHECK(SealMeetNote(key, note, text, NoteMinute() - 2 * 24 * 60));
	HttpRequest put;
	put.body = MeetRequestBody(MeetRoomId(key.Invite()), note.peer_id, MeetRole::Host, text);
	HttpResponse response;
	std::string error;
	CHECK(point.Post()(put, response, &error));
	Invite invite;
	invite.secret = key.Invite();
	TestGuest g(invite, "Ann", kWantAll, 700, {}, 0, 1500, [&](ClientConfig &cc) { cc.meet = TestMeet(point, {}); });
	CHECK(!g.Connect(&error) && error == kOtherDayText);
	{
		std::lock_guard<std::mutex> lock(point.mutex);
		for(const auto &room : point.rooms)
		{
			for(const auto &e : room.second)
				CHECK(e.role == "h");
		}
	}
	uint8_t buf[2048];
	Address from;
	CHECK(theirs.RecvFrom(buf, sizeof(buf), from, 50) <= 0);
	CHECK(LookForHost("https://meet.test/psrpt_meet.php", point.Post(), key.Invite()) == HostLook::NotThere);
}

TEST(net_meet_worker_keeps_no_extra_note_of_another_invite)
{
	FakeMeetingPoint point;
	InviteKey first, second;
	CHECK(InviteKey::Make(first) && InviteKey::Make(second));
	MeetWorker worker(TestMeet(point, {}), first, MeetRole::Host, nullptr);
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = 7;
	worker.SetNote(note);
	const auto there = [&](const Secret &secret) {
		WebAnswers answers;
		return BrowsersNote(point, secret, answers);
	};
	std::string old, now;
	CHECK(SealWebAnswers(first, WebAnswers(), old) && SealWebAnswers(second, WebAnswers(), now));
	const Secret one = first.Invite(), two = second.Invite();
	worker.SetExtraNote(old, &one);
	CHECK(WaitFor([&] { return there(one); }, 3000));
	// Sealed a moment before the new invite, handed on a moment after it
	worker.SetSecret(second);
	worker.SetExtraNote(now, &two);
	worker.SetExtraNote(old, &one);
	CHECK(WaitFor([&] { return there(two); }, 3000));
	SleepMs(150);
	CHECK(there(two) && !there(one)); // and the one in the old room is gone
}

TEST(net_a_named_host_signs_its_notes_again)
{
	// A session that goes on for days stays to be found: the notes are signed anew, with nothing else changed
	InviteKey key;
	CHECK(InviteKey::Make(key));
	FakeMeetingPoint point;
	auto h = NamedHost(key, 4, [&](HostConfig &c) {
		c.meet = TestMeet(point, {});
		c.meet.sign_again_ms = 120;
	});
	const auto notes = [&] {
		std::vector<std::string> out;
		std::lock_guard<std::mutex> lock(point.mutex);
		for(const auto &room : point.rooms)
		{
			for(const auto &e : room.second)
			{
				if(e.role == "h")
					out.push_back(e.note);
			}
		}
		std::sort(out.begin(), out.end());
		return out;
	};
	CHECK(WaitFor([&] { return notes().size() == 2; }, 3000));
	for(int i = 0; i < 3; i++)
	{
		const std::vector<std::string> before = notes();
		CHECK(WaitFor([&] {
			const std::vector<std::string> now = notes();
			return now.size() == 2 && std::find(now.begin(), now.end(), before[0]) == now.end() && std::find(now.begin(), now.end(), before[1]) == now.end();
		}, 3000));
		int app = 0, browsers = 0;
		for(const std::string &text : notes())
		{
			MeetNote note;
			WebAnswers answers;
			app += OpenMeetNote(key.Invite(), text, note) && note.proven ? 1 : 0;
			browsers += OpenWebAnswers(key.Invite(), text, answers) && answers.proven ? 1 : 0;
		}
		CHECK(app == 1 && browsers == 1);
	}
}

TEST(net_browsers_find_the_named_hosts_own_note)
{
	InviteKey key, next;
	CHECK(InviteKey::Make(key) && InviteKey::Make(next));
	WebAnswers note;
	{
		WebTestHost t(4, JoinPolicy::Open, [&](HostConfig &c) {
			c.named_invite = key;
			c.secret = key.Invite();
		});
		// Before anybody comes, with the certificate to expect, and for as long as the host shares
		CHECK(WaitFor([&] { return BrowsersNote(t.point, key.Invite(), note); }, 3000));
		CHECK(note.proven && !note.no_browsers && note.answers.empty() && note.protocol == kProtocolVersion);
		t.h->host->SetSecret(next);
		CHECK(WaitFor([&] { return BrowsersNote(t.point, next.Invite(), note); }, 3000) && note.proven && !note.no_browsers);
	}
	{
		// No browsers here: it says so
		FakeMeetingPoint point;
		auto h = NamedHost(key, 4, [&](HostConfig &c) { c.meet = TestMeet(point, {}); });
		CHECK(WaitFor([&] { return BrowsersNote(point, key.Invite(), note); }, 3000));
		CHECK(note.proven && note.no_browsers && note.answers.empty());
	}
	{
		// A host whose invite names nobody has none there
		WebTestHost t;
		CHECK(WaitFor([&] { return t.point.Notes("h") > 0; }, 3000));
		SleepMs(300);
		CHECK(!BrowsersNote(t.point, t.h->config.secret, note));
	}
	for(const bool browsers : { true, false })
	{
		// Behind a relay, which answers browsers and does not have the key: the host signs for it
		TestRelay r(browsers);
		FakeMeetingPoint point;
		auto h = NamedHost(key, 4, [&](HostConfig &c) {
			c.relay = r.Link();
			c.meet = TestMeet(point, {});
			c.web.enabled = true;
		});
		CHECK(WaitFor([&] { return h->host->Reach().relay == RelayState::Ok; }, 3000));
		CHECK(WaitFor([&] { return BrowsersNote(point, key.Invite(), note) && note.proven && note.no_browsers == !browsers; }, 3000));
		if(!browsers)
			continue;
		BrowserNote(point, key.Invite(), 500, true);
		CHECK(WaitFor([&] { return BrowsersNote(point, key.Invite(), note) && !note.answers.empty(); }, 4000));
		CHECK(note.proven && !note.no_browsers && note.answers.size() == 1 && note.answers[0].peer_id == 500);
	}
}

TEST(net_four_browsers_with_many_addresses_take_turns_in_a_named_hosts_note)
{
	// With the signature the answers to four browsers with eight addresses each (IPv4 and IPv6) are too long for one note: three are
	// answered, and the fourth, which nobody has forgotten, once one of them is in
	InviteKey key;
	CHECK(InviteKey::Make(key));
	WebTestHost t(8, JoinPolicy::Open, [&](HostConfig &c) {
		c.named_invite = key;
		c.secret = key.Invite();
	});
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		t.web->room = kWebMaxPending;
		t.web->own_addresses = 8;
	}
	for(uint64_t peer = 601; peer <= 604; peer++)
		BrowserNote(t.point, key.Invite(), peer, true);
	WebAnswers note;
	CHECK(WaitFor([&] { return BrowsersNote(t.point, key.Invite(), note) && note.answers.size() == 3; }, 5000));
	CHECK(WaitFor([&] {
		std::lock_guard<std::mutex> lock(t.web->mutex);
		return t.web->offers.size() == 4 && !t.web->turned_away;
	}, 3000));
	CHECK(note.proven);
	std::set<uint64_t> answered;
	for(const WebAnswer &a : note.answers)
	{
		CHECK(a.side.candidates.size() == 8);
		answered.insert(a.peer_id);
	}
	CHECK(answered.size() == 3);
	const uint64_t first = note.answers.front().peer_id;
	uint64_t left = 0;
	for(uint64_t peer = 601; peer <= 604; peer++)
		left = answered.count(peer) ? left : peer;
	t.Join(first, "First");
	WebGateway::Callbacks cb;
	{
		std::lock_guard<std::mutex> lock(t.web->mutex);
		cb = t.web->callbacks;
	}
	cb.on_answers_changed(); // as the real one does when a browser is connected
	CHECK(WaitFor([&] {
		if(!BrowsersNote(t.point, key.Invite(), note) || !note.proven || note.answers.size() != 3)
			return false;
		return std::any_of(note.answers.begin(), note.answers.end(), [&](const WebAnswer &a) { return a.peer_id == left; });
	}, 5000));
}

TEST(net_a_browsers_line_is_certain_by_both_certificates)
{
	WebTestHost t;
	Host &host = *t.h->host;
	FakeGateway gateway(t.web);
	const auto own = gateway.Answers().fingerprint, there = gateway.PeerFingerprint(70);
	const auto join = [&](uint64_t peer, const HandshakeNonce &nonce) {
		{
			std::lock_guard<std::mutex> lock(t.web->mutex);
			t.web->connected.push_back(peer);
		}
		HelloPayload hello;
		hello.guest_nonce = nonce;
		hello.name = "Peer " + std::to_string(peer);
		std::vector<uint8_t> frame = { static_cast<uint8_t>(PacketType::Hello), kProtocolVersion };
		ByteWriter w(frame);
		WriteHello(w, hello);
		t.FromBrowser(peer, frame);
	};
	const auto certain = [&](uint64_t peer) {
		for(const GuestInfo &g : host.Guests())
		{
			if(g.name == "Peer " + std::to_string(peer))
				return g.line_certain;
		}
		CHECK(false);
		return false;
	};
	auto between = own;
	between[0] ^= 1;
	HandshakeNonce random{};
	random.fill(3);
	join(70, NonceOfBrowser(own, there));
	join(71, NonceOfBrowser(between, gateway.PeerFingerprint(71))); // who the page talks to has another certificate
	join(72, random);                                               // an older page
	CHECK(WaitFor([&] { return host.Guests().size() == 3; }, 2000));
	CHECK(certain(70) && !certain(71) && !certain(72));
}

int main(int argc, char **argv)
{
	std::string filter = argc > 1 ? argv[1] : "";
	int ran = 0;
	int failed_tests = 0;
	for(const TestCase &t : Registry())
	{
		if(!filter.empty() && std::string(t.name).find(filter) == std::string::npos)
			continue;
		int before = g_failed;
		std::printf("%s\n", t.name);
		std::fflush(stdout);
		t.fn();
		ran++;
		if(g_failed != before)
			failed_tests++;
	}
	std::printf("\n%d tests, %d checks, %d failed checks in %d tests\n", ran, g_checks, g_failed, failed_tests);
	return g_failed ? 1 : 0;
}
