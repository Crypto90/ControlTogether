// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/invite.h>
#include <coplay/roomcode.h>

#include <cstring>

namespace coplay {

using friends::Bytes;

std::string RoomCode(const Secret &secret)
{
	return friends::TwelveDigits(friends::Hkdf(Bytes(), Bytes(secret.begin(), secret.end()), "psrpt room code", 60));
}

friends::CodeAlias RoomCodeAlias(const std::string &digits, uint32_t iterations)
{
	// Another salt than friend codes': the same twelve digits never lead to a friend's link
	static const char salt[] = "psrpt room code";
	const friends::Key32 k = friends::Pbkdf2(digits, reinterpret_cast<const uint8_t *>(salt), sizeof(salt) - 1, iterations);
	const Bytes x = friends::Hkdf(Bytes(), Bytes(k.begin(), k.end()), "psrpt code alias", 64);
	friends::CodeAlias out;
	std::memcpy(out.id.data(), x.data(), 32);
	std::memcpy(out.key.data(), x.data() + 32, 32);
	return out;
}

bool SealRoomCode(const friends::CodeAlias &alias, const std::string &invite, const std::string &web, Bytes &out,
	const friends::RandomSource &rnd)
{
	if(invite.empty() || invite.find('\n') != std::string::npos || web.find('\n') != std::string::npos)
		return false;
	std::string plain = invite;
	if(!web.empty())
		plain += "\n" + web;
	if(plain.size() > kRoomCodeMaxPlain)
		return false;
	uint8_t nonce[12];
	if(rnd ? !rnd(nonce, sizeof(nonce)) : !RandomBytes(nonce, sizeof(nonce)))
		return false;
	Bytes sealed;
	if(!friends::Seal(alias.key.data(), nonce, Bytes(alias.id.begin(), alias.id.end()), Bytes(plain.begin(), plain.end()), sealed))
		return false;
	out.assign(nonce, nonce + 12);
	out.insert(out.end(), sealed.begin(), sealed.end());
	return true;
}

bool OpenRoomCode(const friends::CodeAlias &alias, const Bytes &data, std::string &invite, std::string &web)
{
	invite.clear();
	web.clear();
	if(data.size() < 12 + 16)
		return false;
	Bytes plain;
	if(!friends::Open(alias.key.data(), data.data(), Bytes(alias.id.begin(), alias.id.end()), Bytes(data.begin() + 12, data.end()), plain))
		return false;
	const std::string text(plain.begin(), plain.end());
	const size_t line = text.find('\n');
	invite = text.substr(0, line);
	if(line != std::string::npos)
		web = text.substr(line + 1);
	return !invite.empty();
}

bool RoomCodeFits(const std::string &digits, const std::string &text)
{
	Invite read;
	return DecodeInvite(text, read, nullptr) && RoomCode(read.secret) == digits;
}

bool RoomCodeFits(const std::string &digits, const std::string &invite, const std::string &web)
{
	return RoomCodeFits(digits, invite) && (web.empty() || RoomCodeFits(digits, web));
}

} // namespace coplay
