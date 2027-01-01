// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/hostproof.h>
#include <coplay/invite.h>

#include <coplay/meet.h>

#include <cstdlib>
#include <cstring>
#include <utility>

namespace coplay {

static const char kScheme[] = "psrpt://";

/** Each `from` where a link starts replaced by its `to`; longest first in `schemes`. */
static std::string SwapSchemes(const std::string &text, const std::pair<const char *, const char *> (&schemes)[2])
{
	std::string out = text;
	for(const auto &scheme : schemes)
	{
		const std::string from = scheme.first, to = scheme.second;
		for(size_t at = out.find(from); at != std::string::npos; at = out.find(from, at + 1))
		{
			// Only where a link starts: not the end of a longer name ("abcontroltogether://")
			const char before = at == 0 ? ' ' : out[at - 1];
			if(before != ' ' && before != '\t' && before != '\n' && before != '\r' && before != '"' && before != '\'' && before != '#' && before != '<' && before != '(')
				continue;
			out.replace(at, from.size(), to);
			at += to.size() - 1;
		}
	}
	return out;
}

std::string WithOldScheme(const std::string &text)
{
	// Longest first: "controltogether-relay://" is not "controltogether://" with something before it
	static const std::pair<const char *, const char *> kSchemes[] = {
		{ "controltogether-relay://", "psrpt-relay://" },
		{ "controltogether://", "psrpt://" },
	};
	return SwapSchemes(text, kSchemes);
}

std::string WithNewScheme(const std::string &text)
{
	static const std::pair<const char *, const char *> kSchemes[] = {
		{ "psrpt-relay://", "controltogether-relay://" },
		{ "psrpt://", "controltogether://" },
	};
	return SwapSchemes(text, kSchemes);
}

Secret GenerateSecret()
{
	Secret s{};
	RandomInvite(s);
	return s;
}

std::string SecretToString(const Secret &secret)
{
	return Base64UrlEncode(secret.data(), secret.size());
}

bool SecretFromString(const std::string &text, Secret &secret)
{
	std::vector<uint8_t> raw;
	if(!Base64UrlDecode(text, raw) || raw.size() != kSecretSize)
		return false;
	std::memcpy(secret.data(), raw.data(), kSecretSize);
	return true;
}

std::string EncodeInvite(const Invite &invite)
{
	std::string text = kScheme;
	if(invite.host.empty())
		text += "-";
	else
	{
		std::string host = invite.host;
		if(host.find(':') != std::string::npos && host.front() != '[')
			host = "[" + host + "]";
		text += host + ":" + std::to_string(invite.port);
	}
	text += "/" + SecretToString(invite.secret);
	if(!invite.meet.empty())
		text += "?meet=" + invite.meet;
	return text;
}

static std::string Trim(const std::string &s)
{
	size_t a = 0;
	size_t b = s.size();
	auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	while(a < b && is_space(s[a]))
		a++;
	while(b > a && is_space(s[b - 1]))
		b--;
	return s.substr(a, b - a);
}

/** "%41" as "A", as a browser's address bar may have written it; what is no such pair stays as it is. */
static std::string PercentDecoded(const std::string &s)
{
	auto hex = [](char c) -> int {
		if(c >= '0' && c <= '9')
			return c - '0';
		if(c >= 'a' && c <= 'f')
			return c - 'a' + 10;
		if(c >= 'A' && c <= 'F')
			return c - 'A' + 10;
		return -1;
	};
	std::string out;
	out.reserve(s.size());
	for(size_t i = 0; i < s.size(); i++)
	{
		if(s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0)
		{
			out += static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2]));
			i += 2;
		}
		else
			out += s[i];
	}
	return out;
}

/** The length of the UTF-8 sequence that starts at s[i], or 0 where none starts. */
static size_t Utf8Length(const std::string &s, size_t i)
{
	const unsigned char c = static_cast<unsigned char>(s[i]);
	size_t n = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0;
	if(n == 0 || i + n > s.size())
		return 0;
	uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1f) : n == 3 ? (c & 0x0f) : (c & 0x07);
	for(size_t k = 1; k < n; k++)
	{
		const unsigned char t = static_cast<unsigned char>(s[i + k]);
		if((t & 0xc0) != 0x80)
			return 0;
		cp = (cp << 6) | (t & 0x3f);
	}
	// The shortest form only, no halves of a pair, nothing past the last character
	static const uint32_t kLeast[] = { 0, 0, 0x80, 0x800, 0x10000 };
	if(cp < kLeast[n] || (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff)
		return 0;
	return n;
}

/** The character that starts at s[i] (Utf8Length() bytes long). */
static uint32_t Utf8At(const std::string &s, size_t i, size_t n)
{
	const unsigned char c = static_cast<unsigned char>(s[i]);
	uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1f) : n == 3 ? (c & 0x0f) : (c & 0x07);
	for(size_t k = 1; k < n; k++)
		cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3f);
	return cp;
}

std::string CleanInviteName(const std::string &text)
{
	std::string out;
	size_t count = 0;
	bool gap = false;
	for(size_t i = 0; i < text.size() && count < kInviteNameMax;)
	{
		const size_t n = Utf8Length(text, i);
		if(n == 0)
		{
			i++; // not UTF-8: left out
			continue;
		}
		const uint32_t cp = Utf8At(text, i, n);
		const size_t at = i;
		i += n;
		// Spaces of any kind count as one
		if(cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0xa0 || cp == 0x3000 || (cp >= 0x2000 && cp <= 0x200a))
		{
			gap = !out.empty();
			continue;
		}
		// Control characters, and marks that turn the writing direction around what follows
		if(cp < 0x20 || (cp >= 0x7f && cp <= 0x9f) || cp == 0x200e || cp == 0x200f || (cp >= 0x202a && cp <= 0x202e)
			|| (cp >= 0x2066 && cp <= 0x2069) || cp == 0x061c || cp == 0xfeff)
			continue;
		if(gap)
		{
			if(count + 1 >= kInviteNameMax)
				break;
			out += ' ';
			count++;
			gap = false;
		}
		out.append(text, at, n);
		count++;
	}
	return out;
}

std::string CleanInviteConsole(const std::string &text)
{
	return text == "ps5" || text == "ps4" || text == "pc" || text == "xbox" ? text : std::string();
}

/**
 * Takes the host's name and console ("n=", "c=") out of what follows the key, before the
 * rest is percent-decoded, so that a name may hold an encoded "&", "?" or "=". The other
 * additions stay as they were, behind a "?" (a link may start them with "&" after the key).
 */
static std::string TakeHostParts(const std::string &s, std::string &name, std::string &console)
{
	const size_t start = s.find_first_of("?&");
	if(start == std::string::npos)
		return s;
	std::string kept;
	size_t pos = start + 1;
	while(pos <= s.size())
	{
		size_t end = s.find('&', pos);
		if(end == std::string::npos)
			end = s.size();
		const std::string part = s.substr(pos, end - pos);
		pos = end + 1;
		if(part.compare(0, 2, "n=") == 0)
			name = CleanInviteName(PercentDecoded(part.substr(2)));
		else if(part.compare(0, 2, "c=") == 0)
			console = CleanInviteConsole(PercentDecoded(part.substr(2)));
		else if(!part.empty())
			kept += (kept.empty() ? "?" : "&") + part;
	}
	return s.substr(0, start) + kept;
}

bool DecodeInvite(const std::string &text, Invite &invite, std::string *error)
{
	auto fail = [error](const char *msg) {
		if(error)
			*error = msg;
		return false;
	};
	static const char kNoInvite[] = "That is not a link or invite of ControlTogether. Copy the whole link your friend sent you.";

	std::string s = Trim(WithOldScheme(text));
	// The page for web browsers' link ("https://…/#KEY?n=…&c=…&meet=…&stun=…"), as the page
	// reads it (web/js/meet.js parseInvite): what stands behind the last "#"
	const size_t hash = s.rfind('#');
	std::string host_name;
	std::string console;
	if(hash != std::string::npos)
		s = PercentDecoded(TakeHostParts(s.substr(hash + 1), host_name, console));
	const size_t scheme_len = std::strlen(kScheme);
	const size_t scheme = s.find(kScheme);
	if(scheme != std::string::npos)
		s = s.substr(scheme + scheme_len);
	else
	{
		// The key alone, maybe with additions: it names no address, the host is found at the
		// meeting point, as with a public room's invite. Anything else is no invite at all.
		const std::string key = s.substr(0, s.find('?'));
		Secret probe{};
		if(key.empty() || !SecretFromString(key, probe))
			return fail(kNoInvite);
		s = "-/" + s;
	}

	// What follows a "?" are additions, "name=value" joined by "&". Names that this
	// version does not know are skipped, so that a later one can add more.
	std::string meet;
	size_t question = s.find('?');
	if(question != std::string::npos)
	{
		std::string extras = s.substr(question + 1);
		s = s.substr(0, question);
		size_t pos = 0;
		while(pos <= extras.size())
		{
			size_t end = extras.find('&', pos);
			if(end == std::string::npos)
				end = extras.size();
			std::string pair = extras.substr(pos, end - pos);
			pos = end + 1;
			if(pair.compare(0, 5, "meet=") == 0)
			{
				meet = pair.substr(5);
				// A page's link may name the meeting point with its scheme; an invite never does
				if(meet.compare(0, 8, "https://") == 0)
					meet = meet.substr(8);
				if(!IsInviteMeetAddress(meet))
					return fail("The meeting point in the invite is malformed");
			}
		}
	}

	size_t slash = s.rfind('/');
	if(slash == std::string::npos)
		return fail("The invite is incomplete");
	std::string authority = s.substr(0, slash);
	std::string secret_text = s.substr(slash + 1);

	std::string host;
	std::string port_text;
	if(!authority.empty() && authority.front() == '[')
	{
		size_t close = authority.find(']');
		if(close == std::string::npos)
			return fail("The address in the invite is malformed");
		host = authority.substr(1, close - 1);
		if(close + 1 < authority.size())
		{
			if(authority[close + 1] != ':')
				return fail("The address in the invite is malformed");
			port_text = authority.substr(close + 2);
		}
	}
	else
	{
		size_t colon = authority.rfind(':');
		if(colon == std::string::npos)
			host = authority;
		else
		{
			host = authority.substr(0, colon);
			port_text = authority.substr(colon + 1);
		}
	}
	if(host.empty())
		return fail("The invite has no address");
	// "-" stands for "no address": the host is found through the meeting point
	if(host == "-")
	{
		if(!port_text.empty())
			return fail("The address in the invite is malformed");
		host.clear();
	}

	uint16_t port = kDefaultPort;
	if(!port_text.empty())
	{
		if(port_text.size() > 5 || port_text.find_first_not_of("0123456789") != std::string::npos)
			return fail("The port in the invite is not a number");
		long v = std::strtol(port_text.c_str(), nullptr, 10);
		if(v < 1 || v > 65535)
			return fail("The port in the invite is out of range");
		port = static_cast<uint16_t>(v);
	}

	Secret secret{};
	if(!SecretFromString(secret_text, secret))
		return fail("The invite's key is malformed");

	invite.host = host;
	invite.port = port;
	invite.secret = secret;
	invite.meet = meet;
	invite.host_name = host_name;
	invite.console = console;
	return true;
}

} // namespace coplay
