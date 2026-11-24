// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/protocol.cpp) session states with and without who
// plays (ControlState), and the requests to hand control on (ControlRequest), as JSON. The
// browser page reads and writes the same in JavaScript (web/js/proto.js); test/web/control.test.mjs
// expects the same bytes and answers. Made again after a change to either side, with coplay
// built (build/coplay/libcoplay.a):
//
//   c++ -std=c++17 -Icoplay/include test/web/control-vectors.cpp build/coplay/libcoplay.a -o /tmp/control-vectors
//   /tmp/control-vectors > test/web/control-vectors.json
//
// (On macOS with the Command Line Tools, add the build's own flags if <array> is not found:
// -nostdinc++ -isystem /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1.)
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/protocol.h>
#include <coplay/bytes.h>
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

static std::string Order(const std::vector<uint8_t> &order)
{
	std::string out = "[";
	for(size_t i = 0; i < order.size(); i++)
		out += (i ? ", " : "") + std::to_string(order[i]);
	return out + "]";
}

int main()
{
	struct S { bool has; TurnPolicy policy; uint8_t flags; uint8_t holder; uint8_t next; uint32_t turn_ms; uint32_t left_ms; std::vector<uint8_t> order; };
	const std::vector<S> states = {
		{ false, TurnPolicy::PickUp, 0, kNoSlot, kNoSlot, 0, 0, {} },
		{ true, TurnPolicy::PickUp, kControlNoSystemButtons, kNoSlot, kNoSlot, 0, 0, {} },
		{ true, TurnPolicy::HostPicks, kControlMayPass, 2, kNoSlot, 0, 0, {} },
		{ true, TurnPolicy::Turns, kControlSkipAbsent, 0, 2, 600000, 412345, { 0, 2, 1 } },
		{ true, TurnPolicy::Turns, kControlPaused | kControlSkipAbsent | kControlNoSystemButtons, 1, 0, 0, 0, { 1, 0 } },
	};
	std::printf("{\n  \"states\": [\n");
	for(size_t i = 0; i < states.size(); i++)
	{
		const S &x = states[i];
		SessionState s;
		s.state_seq = 40 + static_cast<uint32_t>(i);
		s.mix_mode = MixMode::LastActive;
		s.your_slot = 1;
		s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nico" });
		s.participants.push_back({ 1, kParticipantCanControl, "Ann" });
		s.participants.push_back({ 2, kParticipantCanControl | kParticipantInControl, "Ben" });
		s.has_control = x.has;
		s.control.policy = x.policy;
		s.control.flags = x.flags;
		s.control.holder = x.holder;
		s.control.next = x.next;
		s.control.turn_ms = x.turn_ms;
		s.control.left_ms = x.left_ms;
		s.control.order = x.order;
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		WriteSessionState(w, s);
		std::printf("    {\"has\": %s, \"policy\": %u, \"flags\": %u, \"holder\": %u, \"next\": %u, \"turn_ms\": %u, \"left_ms\": %u, \"order\": %s, \"hex\": \"%s\"}%s\n",
			x.has ? "true" : "false", static_cast<unsigned>(x.policy), x.flags, x.holder, x.next, x.turn_ms, x.left_ms, Order(x.order).c_str(),
			Hex(payload).c_str(), i + 1 < states.size() ? "," : "");
	}
	struct C { uint16_t seq; ControlAction action; uint8_t slot; };
	const std::vector<C> requests = { { 1, ControlAction::PassTo, 0 }, { 0x1234, ControlAction::PassTo, 3 }, { 0xffff, ControlAction::EndTurn, 0 } };
	std::printf("  ],\n  \"requests\": [\n");
	for(size_t i = 0; i < requests.size(); i++)
	{
		ControlRequest c;
		c.seq = requests[i].seq;
		c.action = requests[i].action;
		c.slot = requests[i].slot;
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		WriteControlRequest(w, c);
		std::printf("    {\"seq\": %u, \"action\": %u, \"slot\": %u, \"hex\": \"%s\"}%s\n", c.seq, static_cast<unsigned>(c.action), c.slot,
			Hex(payload).c_str(), i + 1 < requests.size() ? "," : "");
	}
	std::printf("  ]\n}\n");
	return 0;
}
