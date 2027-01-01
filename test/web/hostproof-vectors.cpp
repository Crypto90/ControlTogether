// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/hostproof.cpp, web.cpp) what a page checks of its host
// (docs/host-proof.md): an invite that names its host, that host's notes for browsers with no answer
// and with one, new invites signed for one guest, and the nonce of two certificates, as JSON. The
// page reads the same in JavaScript (web/js/hostproof.js); test/web/hostproof.test.mjs expects the
// same answers. Signatures come out different each time. Made again after a change to either side,
// with coplay built:
//
//   c++ -std=c++17 -Icoplay/include test/web/hostproof-vectors.cpp build/coplay/libcoplay.a \
//     $(find build -name 'lib*-static.a' -o -name libusrsctp.a) -lssl -lcrypto -o /tmp/hostproof-vectors
//   /tmp/hostproof-vectors > test/web/hostproof-vectors.json
//
// (See emote-vectors.cpp for macOS.) Not part of the build: the JSON it writes is in the repository.

#include <coplay/bytes.h>
#include <coplay/hostproof.h>
#include <coplay/invite.h>
#include <coplay/protocol.h>
#include <coplay/web.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace coplay;

template<typename T>
static std::string Hex(const T &b)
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
	Key d{};
	for(size_t i = 0; i < d.size(); i++)
		d[i] = static_cast<uint8_t>(i + 1);
	InviteKey host, next;
	if(!InviteKey::FromPrivate(d, host))
		return 1;
	for(uint8_t &b : d)
		b = static_cast<uint8_t>(b + 64);
	if(!InviteKey::FromPrivate(d, next))
		return 1;
	std::printf("{\n");
	std::printf("  \"point\": \"%s\",\n  \"secret\": \"%s\",\n  \"next\": \"%s\",\n", Hex(host.PublicPoint()).c_str(), Hex(host.Invite()).c_str(),
		Hex(next.Invite()).c_str());

	const uint32_t minute = 30000000; // in January 2027
	std::printf("  \"minute\": %u,\n", minute);
	WebAnswers answers;
	answers.protocol = kProtocolVersion;
	for(size_t i = 0; i < answers.fingerprint.size(); i++)
		answers.fingerprint[i] = static_cast<uint8_t>(0xa0 + i);
	std::string text;
	if(!SealWebAnswers(host, answers, text, minute))
		return 1;
	std::printf("  \"fingerprint\": \"%s\",\n  \"empty\": \"%s\",\n", Hex(answers.fingerprint).c_str(), text.c_str());
	answers.no_browsers = true;
	if(!SealWebAnswers(host, answers, text, minute))
		return 1;
	std::printf("  \"no_browsers\": \"%s\",\n", text.c_str());
	answers.no_browsers = false;
	WebAnswer a;
	a.peer_id = 0x0102030405060708ull;
	a.active = true;
	a.side.ufrag = "abcd";
	a.side.pwd = "abcdefghijklmnopqrstuvwx";
	a.side.candidates.push_back({ WebCandidateType::Reflexive, Address::FromBytes(std::array<uint8_t, 4>{ 203, 0, 113, 7 }.data(), 4, 9411) });
	answers.answers.push_back(a);
	if(!SealWebAnswers(host, answers, text, minute))
		return 1;
	std::printf("  \"answer\": \"%s\",\n", text.c_str());
	if(!SealWebAnswers(host.Invite(), answers, text, minute))
		return 1;
	std::printf("  \"unsigned\": \"%s\",\n", text.c_str());

	HandshakeNonce nonce{};
	nonce.fill(0x11);
	NewKey k;
	k.number = 3;
	k.secret = next.Invite();
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteNewKey(w, k);
	if(!AppendNewKeyProof(body, host, k.secret, k.number, nonce))
		return 1;
	std::printf("  \"nonce\": \"%s\",\n  \"new_key\": \"%s\",\n", Hex(nonce).c_str(), Hex(body).c_str());
	std::array<uint8_t, 32> there{}, here{};
	there.fill(0xaa);
	here.fill(0xbb);
	std::printf("  \"browser_nonce\": \"%s\"\n}\n", Hex(NonceOfBrowser(there, here)).c_str());
	return 0;
}
