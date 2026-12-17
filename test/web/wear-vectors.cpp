// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/protocol.cpp) what players wear that everybody sees
// (Participant::wears, docs/controller-skins.md "Nameplates", docs/entrances.md): session states with
// nameplates, with and without looks and the desktop, with entrances, and with an item the page does not
// know, as JSON; and a supporter's Hello with the entrance they arrive in. The browser page reads and
// writes the same in JavaScript (web/js/proto.js readState, helloFrame); test/web/nameplates.test.mjs and
// test/web/entrance-choice.test.mjs expect the same answers. Made again after a change to either side,
// with coplay built:
//
//   c++ -std=c++17 -Icoplay/include test/web/wear-vectors.cpp build/coplay/libcoplay.a -lcrypto -o /tmp/wear-vectors
//   /tmp/wear-vectors > test/web/wear-vectors.json
//
// (On macOS with the Command Line Tools, add -nostdinc++ -isystem
// /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1 and -L for OpenSSL.)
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

static SessionState State(bool looks, bool desktop)
{
	SessionState s;
	s.state_seq = 7;
	s.your_slot = 2;
	s.participants.push_back({ 0, kParticipantHost | kParticipantCanControl, "Nico" });
	s.participants.push_back({ 1, kParticipantCanControl, "Ann" });
	s.participants.push_back({ 2, kParticipantCanControl, "Ben" });
	s.has_control = true;
	s.desktop = desktop;
	s.participants[0].wears = { "plate:royal" };
	s.participants[2].wears = { "plate:sakura" };
	if(looks)
	{
		s.participants[1].look.kind = LookKind::Colour;
		s.participants[1].look.colour = "PS5 (cosmic red)";
	}
	return s;
}

int main()
{
	std::printf("{\n  \"states\": [\n");
	const bool cases[][2] = { { false, false }, { true, false }, { true, true }, { false, true } };
	for(size_t i = 0; i < 4; i++)
	{
		std::vector<uint8_t> out;
		ByteWriter w(out);
		WriteSessionState(w, State(cases[i][0], cases[i][1]));
		std::printf("    {\"looks\": %s, \"desktop\": %s, \"plates\": [\"royal\", \"\", \"sakura\"], \"hex\": \"%s\"},\n",
			cases[i][0] ? "true" : "false", cases[i][1] ? "true" : "false", Hex(out).c_str());
	}
	// Nobody wears anything: the state as before 1.3.0
	SessionState none = State(true, false);
	for(Participant &p : none.participants)
		p.wears.clear();
	std::vector<uint8_t> plain;
	ByteWriter pw(plain);
	WriteSessionState(pw, none);
	std::printf("    {\"looks\": true, \"desktop\": false, \"plates\": [\"\", \"\", \"\"], \"hex\": \"%s\"}\n  ],\n", Hex(plain).c_str());
	// An item the page does not know, by hand after a known one: "hat:top" is left out, "plate:imp" read
	SessionState odd = State(false, false);
	odd.participants[0].wears.clear();
	odd.participants[2].wears.clear();
	std::vector<uint8_t> bytes;
	ByteWriter ow(bytes);
	WriteSessionState(ow, odd);
	// Nothing after the control state was written: no looks, the desktop byte, then one player
	// (slot 1) wearing two items
	ow.U8(0);
	ow.U8(0);
	ow.U8(1);
	ow.U8(1);
	ow.U8(2);
	ow.Str8("hat:top");
	ow.Str8("plate:imp");
	std::printf("  \"unknown\": {\"plates\": [\"\", \"imp\", \"\"], \"hex\": \"%s\"},\n", Hex(bytes).c_str());
	// Entrances (docs/entrances.md): the host's with its nameplate, a look's own, and none (Pop in)
	SessionState arriving = State(false, false);
	arriving.participants[0].wears = { "plate:royal", "entrance:warp" };
	arriving.participants[1].wears = { "entrance:coffee-house" };
	std::vector<uint8_t> abytes;
	ByteWriter aw(abytes);
	WriteSessionState(aw, arriving);
	std::printf("  \"entrances\": {\"plates\": [\"royal\", \"\", \"sakura\"], \"entrances\": [\"warp\", \"coffee-house\", \"\"], \"hex\": \"%s\"},\n",
		Hex(abytes).c_str());
	// A supporter's Hello as the page writes it (as look-vectors.cpp's helloProofOnly), with the entrance
	// they arrive in after the supporter's proof: no proof of its own, so no signature either
	HelloPayload hello;
	hello.want = kWantAll;
	hello.controller = ControllerKind::DualSense;
	hello.name = "Ann";
	hello.battery = kBatteryUnknown;
	hello.player_id = 0x0102030405060708ull;
	hello.abilities = kAbilityBigRooms | kAbilityStats;
	hello.supporter_proof = "psrpt-o1.abc.def";
	hello.supporter_sig.fill(0x11);
	Wear royal;
	royal.item = "entrance:royal";
	hello.wears = { royal };
	std::vector<uint8_t> hbytes;
	ByteWriter hw(hbytes);
	WriteHello(hw, hello);
	HelloPayload back;
	ByteReader hr(hbytes.data(), hbytes.size());
	if(!ReadHello(hr, back) || back.wears.size() != 1 || back.wears[0].item != "entrance:royal")
		return 1;
	std::printf("  \"helloEntrance\": \"%s\"\n}\n", Hex(hbytes).c_str());
	return 0;
}
