// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/protocol.cpp) how players' controllers look
// (PlayerLook, docs/controller-skins.md): session states with and without looks, and Hellos with a
// look and a supporter's proof, as JSON. The browser page reads and writes the same in JavaScript
// (web/js/proto.js); test/web/looks.test.mjs expects the same bytes and answers. Made again after a
// change to either side, with coplay built (build/coplay/libcoplay.a):
//
//   c++ -std=c++17 -Icoplay/include test/web/look-vectors.cpp build/coplay/libcoplay.a -lcrypto -o /tmp/look-vectors
//   /tmp/look-vectors > test/web/look-vectors.json
//
// (On macOS, add the build's own flags as control-vectors.cpp says, and -L for OpenSSL.)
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

static SessionState State(bool looks)
{
	SessionState s;
	s.state_seq = 42;
	s.your_slot = 1;
	s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nico" });
	s.participants.push_back({ 1, kParticipantCanControl, "Ann" });
	s.participants.push_back({ 2, kParticipantCanControl, "Ben" });
	s.participants[0].controller = ControllerKind::DualSense;
	s.participants[1].controller = ControllerKind::Xbox;
	s.participants[2].controller = ControllerKind::DualShock4;
	s.has_control = true;
	if(looks)
	{
		s.participants[0].look.kind = LookKind::Skin;
		s.participants[0].look.skin.hash = { 0x10, 0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87 };
		s.participants[0].look.skin.size = 31000;
		s.participants[1].look.kind = LookKind::Colour;
		s.participants[1].look.colour = "PS5 (cosmic red)";
	}
	return s;
}

int main()
{
	std::vector<uint8_t> plain, looks;
	ByteWriter wp(plain);
	WriteSessionState(wp, State(false));
	ByteWriter wl(looks);
	WriteSessionState(wl, State(true));

	HelloPayload colour;
	colour.want = kWantAll;
	colour.controller = ControllerKind::DualSense;
	colour.name = "Ann";
	colour.battery = kBatteryUnknown;
	colour.player_id = 0x0102030405060708ull;
	// What the page says it can: the app's abilities but parity (kAbilitiesOfThisVersion has that too)
	colour.abilities = kAbilityBigRooms | kAbilityStats;
	colour.look.kind = LookKind::Colour;
	colour.look.colour = "PS5 (black)";
	HelloPayload skin = colour;
	skin.look.kind = LookKind::Skin;
	skin.look.colour.clear();
	skin.look.skin.hash = { 1, 2, 3, 4, 5, 6, 7, 8 };
	skin.look.skin.size = 0x7918;
	// A supporter's proof and its signature, never the key (docs/supporters.md): the key's place
	// and the skin's proof before it written empty
	skin.supporter_proof = "psrpt-o1.abc.def";
	skin.supporter_sig.fill(0x11);
	HelloPayload key_only = colour;
	key_only.look = PlayerLook();
	key_only.supporter_proof = "psrpt-o1.abc.def";
	key_only.supporter_sig.fill(0x11);
	std::vector<uint8_t> h1, h2, h3;
	ByteWriter w1(h1), w2(h2), w3(h3);
	WriteHello(w1, colour);
	WriteHello(w2, skin);
	WriteHello(w3, key_only);

	std::printf("{\n  \"comment\": \"Made by test/web/look-vectors.cpp with coplay's own code; read by test/web/looks.test.mjs.\",\n");
	std::printf("  \"statePlain\": \"%s\",\n", Hex(plain).c_str());
	std::printf("  \"stateLooks\": \"%s\",\n", Hex(looks).c_str());
	std::printf("  \"helloColour\": \"%s\",\n", Hex(h1).c_str());
	std::printf("  \"helloSkin\": \"%s\",\n", Hex(h2).c_str());
	std::printf("  \"helloProofOnly\": \"%s\"\n}\n", Hex(h3).c_str());
	return 0;
}
