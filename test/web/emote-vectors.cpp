// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/protocol.cpp, ownership.cpp) emotes as they go on the
// wire (EmoteUp, Emote) and what a guest signs for a pack it owns (EmoteChallenge), as JSON. The
// browser page writes and reads the same in JavaScript (web/js/proto.js); test/web/emotes.test.mjs
// expects the same bytes. Made again after a change to either side, with coplay built
// (build/coplay-standalone/libcoplay.a):
//
//   c++ -std=c++17 -Icoplay/include test/web/emote-vectors.cpp build/coplay-standalone/libcoplay.a \
//     -L/opt/homebrew/opt/openssl@3/lib -lcrypto -o /tmp/emote-vectors
//   /tmp/emote-vectors > test/web/emote-vectors.json
//
// (On macOS with the Command Line Tools, add the build's own flags if <array> is not found:
// -nostdinc++ -isystem /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1.)
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/bytes.h>
#include <coplay/ownership.h>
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

int main()
{
	std::printf("{\n  \"ups\": [\n");
	struct Up { uint16_t id; const char *pack; uint8_t index; const char *proof; };
	const Up ups[] = { { 1, "free", 0, "" }, { 0xBEEF, "free", 7, "" }, { 513, "neon", 3, "psrpt-o1.e30.c2ln" }, { 65535, "a-b-9", 4, "" } };
	for(size_t i = 0; i < sizeof(ups) / sizeof(ups[0]); i++)
	{
		EmoteUp e;
		e.id = ups[i].id;
		e.pack = ups[i].pack;
		e.index = ups[i].index;
		e.proof = ups[i].proof;
		for(size_t k = 0; k < e.sig.size(); k++)
			e.sig[k] = static_cast<uint8_t>(k * 7 + 1);
		std::vector<uint8_t> b;
		ByteWriter w(b);
		WriteEmoteUp(w, e);
		std::printf("    {\"id\": %u, \"pack\": \"%s\", \"index\": %u, \"proof\": \"%s\", \"hex\": \"%s\"}%s\n", e.id, ups[i].pack, e.index,
			ups[i].proof, Hex(b).c_str(), i + 1 < sizeof(ups) / sizeof(ups[0]) ? "," : "");
	}
	std::printf("  ],\n  \"emotes\": [\n");
	struct Down { uint8_t slot; uint16_t id; const char *pack; uint8_t index; };
	const Down downs[] = { { 0, 1, "free", 2 }, { 3, 40000, "neon", 7 }, { 15, 9, "x", 0 } };
	for(size_t i = 0; i < sizeof(downs) / sizeof(downs[0]); i++)
	{
		Emote e;
		e.slot = downs[i].slot;
		e.id = downs[i].id;
		e.pack = downs[i].pack;
		e.index = downs[i].index;
		std::vector<uint8_t> b;
		ByteWriter w(b);
		WriteEmote(w, e);
		std::printf("    {\"slot\": %u, \"id\": %u, \"pack\": \"%s\", \"index\": %u, \"hex\": \"%s\"}%s\n", e.slot, e.id, downs[i].pack, e.index,
			Hex(b).c_str(), i + 1 < sizeof(downs) / sizeof(downs[0]) ? "," : "");
	}
	std::array<uint8_t, 16> nonce{};
	for(size_t k = 0; k < nonce.size(); k++)
		nonce[k] = static_cast<uint8_t>(0xA0 + k);
	std::printf("  ],\n  \"challenge\": {\"nonce\": \"%s\", \"pack\": \"neon\", \"hex\": \"%s\"}\n}\n",
		Hex(std::vector<uint8_t>(nonce.begin(), nonce.end())).c_str(), Hex(EmoteChallenge(nonce, "neon")).c_str());
	return 0;
}
