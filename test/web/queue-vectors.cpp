// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/protocol.cpp) what a streamer's viewer queue adds to the
// protocol (docs/viewer-queue.md): a Hello with the queue's one-time ticket, alone and after a supporter's
// proof and what they wear, and session states with the guest's own rights, with and without what
// players wear and the desktop before them, and who runs the host's queue (from 1.4.2), as JSON. The browser page writes and reads the same in
// JavaScript (web/js/proto.js helloFrame, readState); test/web/queue.test.mjs expects the same answers.
// Made again after a change to either side, with coplay built:
//
//   c++ -std=c++17 -Icoplay/include test/web/queue-vectors.cpp build/coplay/libcoplay.a -lcrypto -o /tmp/queue-vectors
//   /tmp/queue-vectors > test/web/queue-vectors.json
//
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/bytes.h>
#include <coplay/protocol.h>

#include <cstdio>
#include <string>
#include <vector>
using namespace coplay;

static std::string Hex(const std::vector<uint8_t> &b)
{
	std::string out;
	char buf[3];
	for(uint8_t c : b)
	{
		std::snprintf(buf, sizeof(buf), "%02x", c);
		out += buf;
	}
	return out;
}

/** The page's Hello as helloFrame writes it for "Ann" (as wear-vectors.cpp's). */
static HelloPayload Hello()
{
	HelloPayload hello;
	hello.want = kWantAll;
	hello.controller = ControllerKind::DualSense;
	hello.name = "Ann";
	hello.battery = kBatteryUnknown;
	hello.player_id = 0x0102030405060708ull;
	hello.abilities = kAbilityBigRooms | kAbilityStats;
	return hello;
}

static std::string HelloHex(const HelloPayload &h)
{
	std::vector<uint8_t> out;
	ByteWriter w(out);
	WriteHello(w, h);
	return Hex(out);
}

static SessionState State(bool wears, bool desktop, uint8_t rights, uint8_t queue_manager)
{
	SessionState s;
	s.state_seq = 7;
	s.your_slot = 2;
	s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nova" });
	s.participants.push_back({ 1, kParticipantCanControl, "kirobyte" });
	s.participants.push_back({ 2, kParticipantCanControl, "luna_plays" });
	s.has_control = true;
	s.desktop = desktop;
	if(wears)
		s.participants[0].wears = { "plate:royal" };
	s.rights = rights;
	s.queue_manager = queue_manager;
	return s;
}

int main()
{
	const std::string ticket = "0123456789abcdef0123456789abcdef";
	HelloPayload only = Hello();
	only.ticket = ticket;
	HelloPayload supporter = Hello();
	supporter.supporter_proof = "psrpt-o1.abc.def";
	supporter.supporter_sig.fill(0x11);
	Wear royal;
	royal.item = "entrance:royal";
	supporter.wears = { royal };
	supporter.ticket = ticket;
	std::printf("{\n  \"ticket\": \"%s\",\n", ticket.c_str());
	std::printf("  \"helloTicket\": \"%s\",\n", HelloHex(only).c_str());
	std::printf("  \"helloSupporterTicket\": \"%s\",\n", HelloHex(supporter).c_str());
	std::printf("  \"helloPlain\": \"%s\",\n", HelloHex(Hello()).c_str());
	std::printf("  \"states\": [\n");
	struct Case { bool wears; bool desktop; uint8_t rights; uint8_t queue_manager; };
	const Case cases[] = { { false, false, kRightNoCamera | kRightFromQueue, 0 }, { true, true, kRightNoChat, 0 },
		{ true, false, kRightNoCamera | kRightNoChat | kRightFromQueue, 0 }, { false, false, 0, 0 },
		{ false, false, 0, 1 }, { true, true, kRightNoChat, 2 } };
	const size_t count = sizeof(cases) / sizeof(cases[0]);
	for(size_t i = 0; i < count; i++)
	{
		std::vector<uint8_t> out;
		ByteWriter w(out);
		WriteSessionState(w, State(cases[i].wears, cases[i].desktop, cases[i].rights, cases[i].queue_manager));
		std::printf("    {\"rights\": %u, \"desktop\": %s, \"plate\": \"%s\", \"queueManager\": %u, \"hex\": \"%s\"}%s\n",
			cases[i].rights, cases[i].desktop ? "true" : "false", cases[i].wears ? "royal" : "", cases[i].queue_manager,
			Hex(out).c_str(), i + 1 < count ? "," : "");
	}
	std::printf("  ]\n}\n");
	return 0;
}
