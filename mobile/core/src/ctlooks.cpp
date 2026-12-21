// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream scenes' look packs (include/ctlooks.h): the desktop's scenepacks::Read checks and
// Install, without Qt. A pack is JSON; its pictures are checked by their headers (a PNG's IHDR, a
// JPEG's frame) for kind and size, its sounds and fonts by their first bytes, its texts as UTF-8.

#include "ctlooks.h"
#include "ctmobile.h"

#include <coplay/ownership.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <map>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#ifndef CTMOBILE_PROOF_PUBKEY
#define CTMOBILE_PROOF_PUBKEY ""
#endif

namespace {

// ------------------------------------------------------------------ JSON, as much as a pack needs

struct Json
{
	enum Type { Null, Bool, Number, String, Array, Object } type = Null;
	bool b = false;
	double n = 0;
	std::string s;
	std::vector<Json> a;
	std::vector<std::pair<std::string, Json>> o;

	const Json *Get(const char *key) const
	{
		if(type != Object)
			return nullptr;
		for(const auto &kv : o)
		{
			if(kv.first == key)
				return &kv.second;
		}
		return nullptr;
	}
};

class Parser
{
	public:
		Parser(const char *p, size_t n) : at(p), end(p + n) {}

		bool Document(Json &out)
		{
			Space();
			if(!Value(out, 0))
				return false;
			Space();
			return at == end;
		}

	private:
		const char *at;
		const char *end;

		void Space()
		{
			while(at < end && (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r'))
				at++;
		}

		bool Literal(const char *word)
		{
			const size_t n = strlen(word);
			if(static_cast<size_t>(end - at) < n || memcmp(at, word, n) != 0)
				return false;
			at += n;
			return true;
		}

		static void Utf8(std::string &out, uint32_t c)
		{
			if(c < 0x80)
				out += static_cast<char>(c);
			else if(c < 0x800)
			{
				out += static_cast<char>(0xc0 | (c >> 6));
				out += static_cast<char>(0x80 | (c & 0x3f));
			}
			else if(c < 0x10000)
			{
				out += static_cast<char>(0xe0 | (c >> 12));
				out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
				out += static_cast<char>(0x80 | (c & 0x3f));
			}
			else
			{
				out += static_cast<char>(0xf0 | (c >> 18));
				out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
				out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
				out += static_cast<char>(0x80 | (c & 0x3f));
			}
		}

		bool Hex4(uint32_t &v)
		{
			if(end - at < 4)
				return false;
			v = 0;
			for(int i = 0; i < 4; i++)
			{
				const char c = *at++;
				v <<= 4;
				if(c >= '0' && c <= '9') v |= c - '0';
				else if(c >= 'a' && c <= 'f') v |= c - 'a' + 10;
				else if(c >= 'A' && c <= 'F') v |= c - 'A' + 10;
				else return false;
			}
			return true;
		}

		bool Str(std::string &out)
		{
			if(at >= end || *at != '"')
				return false;
			at++;
			// The long ones (a file's base64) have no escapes: take them whole
			const char *quote = static_cast<const char *>(memchr(at, '"', end - at));
			const char *slash = static_cast<const char *>(memchr(at, '\\', end - at));
			if(quote && (!slash || slash > quote))
			{
				out.assign(at, quote);
				at = quote + 1;
				return true;
			}
			while(at < end)
			{
				const char c = *at++;
				if(c == '"')
					return true;
				if(static_cast<unsigned char>(c) < 0x20)
					return false;
				if(c != '\\')
				{
					out += c;
					continue;
				}
				if(at >= end)
					return false;
				const char e = *at++;
				switch(e)
				{
					case '"': out += '"'; break;
					case '\\': out += '\\'; break;
					case '/': out += '/'; break;
					case 'b': out += '\b'; break;
					case 'f': out += '\f'; break;
					case 'n': out += '\n'; break;
					case 'r': out += '\r'; break;
					case 't': out += '\t'; break;
					case 'u':
					{
						uint32_t c1;
						if(!Hex4(c1))
							return false;
						if(c1 >= 0xd800 && c1 < 0xdc00 && end - at >= 6 && at[0] == '\\' && at[1] == 'u')
						{
							at += 2;
							uint32_t c2;
							if(!Hex4(c2))
								return false;
							if(c2 >= 0xdc00 && c2 < 0xe000)
								c1 = 0x10000 + ((c1 - 0xd800) << 10) + (c2 - 0xdc00);
							else
								c1 = 0xfffd;
						}
						else if(c1 >= 0xd800 && c1 < 0xe000)
							c1 = 0xfffd;
						Utf8(out, c1);
						break;
					}
					default:
						return false;
				}
			}
			return false;
		}

		bool Value(Json &out, int depth)
		{
			if(depth > 64 || at >= end)
				return false;
			const char c = *at;
			if(c == '{')
			{
				at++;
				out.type = Json::Object;
				Space();
				if(at < end && *at == '}')
				{
					at++;
					return true;
				}
				for(;;)
				{
					Space();
					std::string key;
					if(!Str(key))
						return false;
					Space();
					if(at >= end || *at != ':')
						return false;
					at++;
					Space();
					Json v;
					if(!Value(v, depth + 1))
						return false;
					// The last of a name that comes twice, as Qt takes it
					auto same = std::find_if(out.o.begin(), out.o.end(), [&key](const auto &kv) { return kv.first == key; });
					if(same != out.o.end())
						same->second = std::move(v);
					else
						out.o.emplace_back(std::move(key), std::move(v));
					Space();
					if(at < end && *at == ',')
					{
						at++;
						continue;
					}
					if(at < end && *at == '}')
					{
						at++;
						return true;
					}
					return false;
				}
			}
			if(c == '[')
			{
				at++;
				out.type = Json::Array;
				Space();
				if(at < end && *at == ']')
				{
					at++;
					return true;
				}
				for(;;)
				{
					Space();
					Json v;
					if(!Value(v, depth + 1))
						return false;
					out.a.push_back(std::move(v));
					Space();
					if(at < end && *at == ',')
					{
						at++;
						continue;
					}
					if(at < end && *at == ']')
					{
						at++;
						return true;
					}
					return false;
				}
			}
			if(c == '"')
			{
				out.type = Json::String;
				return Str(out.s);
			}
			if(Literal("true")) { out.type = Json::Bool; out.b = true; return true; }
			if(Literal("false")) { out.type = Json::Bool; out.b = false; return true; }
			if(Literal("null")) { out.type = Json::Null; return true; }
			// A number
			const char *start = at;
			if(at < end && *at == '-')
				at++;
			bool digits = false;
			while(at < end && ((*at >= '0' && *at <= '9') || *at == '.' || *at == 'e' || *at == 'E' || *at == '+' || *at == '-'))
			{
				digits = true;
				at++;
			}
			if(!digits)
				return false;
			out.type = Json::Number;
			out.n = strtod(std::string(start, at).c_str(), nullptr);
			return true;
		}
};

void Quote(std::string &out, const std::string &s)
{
	out += '"';
	for(unsigned char c : s)
	{
		switch(c)
		{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if(c < 0x20)
				{
					char b[8];
					snprintf(b, sizeof(b), "\\u%04x", c);
					out += b;
				}
				else
					out += static_cast<char>(c);
		}
	}
	out += '"';
}

void Write(std::string &out, const Json &v)
{
	switch(v.type)
	{
		case Json::Null: out += "null"; break;
		case Json::Bool: out += v.b ? "true" : "false"; break;
		case Json::Number:
		{
			char b[32];
			if(v.n == static_cast<double>(static_cast<long long>(v.n)) && v.n > -1e15 && v.n < 1e15)
				snprintf(b, sizeof(b), "%lld", static_cast<long long>(v.n));
			else
				snprintf(b, sizeof(b), "%.17g", v.n);
			out += b;
			break;
		}
		case Json::String: Quote(out, v.s); break;
		case Json::Array:
			out += '[';
			for(size_t i = 0; i < v.a.size(); i++)
			{
				if(i)
					out += ',';
				Write(out, v.a[i]);
			}
			out += ']';
			break;
		case Json::Object:
			out += '{';
			for(size_t i = 0; i < v.o.size(); i++)
			{
				if(i)
					out += ',';
				Quote(out, v.o[i].first);
				out += ':';
				Write(out, v.o[i].second);
			}
			out += '}';
			break;
	}
}

// ------------------------------------------------------------------ what a pack may hold

constexpr size_t kMaxPackFile = CT_LOOK_MAX_PACK;
constexpr size_t kMaxBackground = 6 * 1024 * 1024;
constexpr size_t kMaxPreview = 512 * 1024;
constexpr size_t kMaxMusic = 12 * 1024 * 1024;
constexpr size_t kMaxAlertSound = 2 * 1024 * 1024;
constexpr size_t kMaxLicence = 500;
constexpr size_t kMaxSkinFrame = 1536 * 1024;
constexpr int kMaxSkinFrameSide = 2560;
constexpr size_t kMaxSkinMedal = 600 * 1024;
constexpr int kMaxSkinMedalSide = 1024;
constexpr size_t kMaxSkinTexture = 512 * 1024;
constexpr int kMaxSkinTextureSide = 512;
constexpr size_t kMaxSkinIcon = 300 * 1024;
constexpr int kMaxSkinIconSide = 512;
constexpr size_t kMaxSkinDecor = 600 * 1024;
constexpr int kMaxSkinDecorSide = 2048;
constexpr size_t kMaxSkinFont = 1536 * 1024;
constexpr size_t kMaxSkinFontLicence = 8 * 1024;
/** supporter::kProofsNeededFrom (gui/include/supporterlinks.h) */
constexpr int64_t kProofsNeededFrom = 1803859200;

const char *const kRoles[] = { "ground", "groundDeep", "groundRaised", "panel", "shade", "ink", "inkSoft", "body", "lilac",
	"soft", "dim", "label", "brandText", "accent", "accentDeep", "accent2", "gradA", "gradB", "highlight", "highlightText" };
const char *const kAlertSounds[] = { "follow", "subscribe", "resub", "giftsubs", "bits", "raid", "channelpoints", "hypetrain",
	"poll", "prediction", "goal", "charity", "shoutout", "adbreak", "chat" };
const char *const kAlertKinds[] = { "follow", "sub", "resub", "gift", "bits", "raid", "points", "hype", "poll", "prediction",
	"goal", "charity", "shoutout", "ad" };

const std::vector<std::string> &FileNames()
{
	static const std::vector<std::string> names = [] {
		std::vector<std::string> n = { "background.jpg", "background.png", "preview.jpg", "preview.png" };
		for(const char *scene : { "starting", "brb", "ending" })
			for(const char *ext : { "ogg", "flac", "mp3" })
				n.push_back(std::string("music-") + scene + "." + ext);
		for(const char *sound : kAlertSounds)
			for(const char *ext : { "ogg", "flac", "mp3" })
				n.push_back(std::string("alert-") + sound + "." + ext);
		for(const char *f : { "skin-frame.png", "skin-medal.png", "skin-texture.png", "skin-texture.jpg", "skin-font.ttf",
				 "skin-font.otf", "skin-font-licence.txt" })
			n.push_back(f);
		for(const char *kind : kAlertKinds)
			n.push_back(std::string("skin-icon-") + kind + ".png");
		for(int i = 1; i <= 8; i++)
			n.push_back("skin-decor-" + std::to_string(i) + ".png");
		return n;
	}();
	return names;
}

bool KnownFile(const std::string &name)
{
	const auto &n = FileNames();
	return std::find(n.begin(), n.end(), name) != n.end();
}

bool StartsWith(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }
bool EndsWith(const std::string &s, const char *p)
{
	const size_t n = strlen(p);
	return s.size() >= n && s.compare(s.size() - n, n, p) == 0;
}

bool Base64(const std::string &in, std::vector<uint8_t> &out)
{
	static int8_t table[256];
	static bool made = false;
	if(!made)
	{
		memset(table, -1, sizeof(table));
		const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		for(int i = 0; i < 64; i++)
			table[static_cast<unsigned char>(alphabet[i])] = static_cast<int8_t>(i);
		made = true;
	}
	size_t len = in.size();
	while(len > 0 && in[len - 1] == '=')
		len--;
	if(in.size() - len > 2 || len % 4 == 1)
		return false;
	out.clear();
	out.reserve(len * 3 / 4);
	uint32_t acc = 0;
	int bits = 0;
	for(size_t i = 0; i < len; i++)
	{
		const int8_t v = table[static_cast<unsigned char>(in[i])];
		if(v < 0)
			return false;
		acc = (acc << 6) | static_cast<uint32_t>(v);
		bits += 6;
		if(bits >= 8)
		{
			bits -= 8;
			out.push_back(static_cast<uint8_t>((acc >> bits) & 0xff));
		}
	}
	return true;
}

/** A PNG's or a JPEG's size from its header; false when it is not one. */
bool PictureSize(const std::vector<uint8_t> &d, bool png, int &w, int &h)
{
	if(png)
	{
		static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
		if(d.size() < 33 || memcmp(d.data(), sig, 8) != 0 || memcmp(d.data() + 12, "IHDR", 4) != 0)
			return false;
		w = static_cast<int>((d[16] << 24) | (d[17] << 16) | (d[18] << 8) | d[19]);
		h = static_cast<int>((d[20] << 24) | (d[21] << 16) | (d[22] << 8) | d[23]);
		return w > 0 && h > 0;
	}
	if(d.size() < 4 || d[0] != 0xff || d[1] != 0xd8 || d[2] != 0xff)
		return false;
	size_t i = 2;
	while(i + 9 < d.size())
	{
		if(d[i] != 0xff)
			return false;
		const uint8_t m = d[i + 1];
		if(m == 0xff)
		{
			i++;
			continue;
		}
		if(m == 0xd8 || m == 0x01 || (m >= 0xd0 && m <= 0xd7))
		{
			i += 2;
			continue;
		}
		const size_t len = (d[i + 2] << 8) | d[i + 3];
		if(len < 2)
			return false;
		// A frame's header: any SOF but the tables (DHT C4, JPG C8, DAC CC)
		if(m >= 0xc0 && m <= 0xcf && m != 0xc4 && m != 0xc8 && m != 0xcc)
		{
			h = (d[i + 5] << 8) | d[i + 6];
			w = (d[i + 7] << 8) | d[i + 8];
			return w > 0 && h > 0;
		}
		if(m == 0xda || m == 0xd9)
			return false;
		i += 2 + len;
	}
	return false;
}

bool ValidUtf8(const std::vector<uint8_t> &d)
{
	size_t i = 0;
	while(i < d.size())
	{
		const uint8_t c = d[i];
		int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
		if(more < 0 || (more == 1 && c < 0xc2) || i + static_cast<size_t>(more) >= d.size() + (more ? 0 : 1))
			return false;
		uint32_t cp = more == 0 ? c : more == 1 ? (c & 0x1f) : more == 2 ? (c & 0x0f) : (c & 0x07);
		for(int k = 1; k <= more; k++)
		{
			if(i + k >= d.size() || (d[i + k] & 0xc0) != 0x80)
				return false;
			cp = (cp << 6) | (d[i + k] & 0x3f);
		}
		if((more == 2 && cp < 0x800) || (more == 3 && (cp < 0x10000 || cp > 0x10ffff)) || (cp >= 0xd800 && cp < 0xe000))
			return false;
		i += more + 1;
	}
	return true;
}

/** Code points of UTF-8 text (counted as Qt counts a QString's length near enough: one each). */
std::vector<uint32_t> Decode(const std::string &s)
{
	std::vector<uint32_t> out;
	size_t i = 0;
	while(i < s.size())
	{
		const uint8_t c = static_cast<uint8_t>(s[i]);
		int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : 0;
		uint32_t cp = more == 0 ? c : more == 1 ? (c & 0x1f) : more == 2 ? (c & 0x0f) : (c & 0x07);
		for(int k = 1; k <= more && i + k < s.size(); k++)
			cp = (cp << 6) | (static_cast<uint8_t>(s[i + k]) & 0x3f);
		out.push_back(cp);
		i += more + 1;
	}
	return out;
}

std::string Encode(const std::vector<uint32_t> &cps)
{
	std::string out;
	for(uint32_t c : cps)
	{
		if(c < 0x80)
			out += static_cast<char>(c);
		else if(c < 0x800)
		{
			out += static_cast<char>(0xc0 | (c >> 6));
			out += static_cast<char>(0x80 | (c & 0x3f));
		}
		else if(c < 0x10000)
		{
			out += static_cast<char>(0xe0 | (c >> 12));
			out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
			out += static_cast<char>(0x80 | (c & 0x3f));
		}
		else
		{
			out += static_cast<char>(0xf0 | (c >> 18));
			out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
			out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
			out += static_cast<char>(0x80 | (c & 0x3f));
		}
	}
	return out;
}

bool IsSpace(uint32_t c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f' || c == 0x85 || c == 0xa0 || c == 0x1680
		|| (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}

/** QString::simplified(): whitespace at the ends gone, every run inside one space. */
std::vector<uint32_t> Simplified(const std::vector<uint32_t> &in)
{
	std::vector<uint32_t> out;
	bool space = false;
	for(uint32_t c : in)
	{
		if(IsSpace(c))
		{
			space = !out.empty();
			continue;
		}
		if(space)
			out.push_back(' ');
		space = false;
		out.push_back(c);
	}
	return out;
}

bool IsControlOrFormat(uint32_t c)
{
	return c < 0x20 || (c >= 0x7f && c < 0xa0) || c == 0xad || (c >= 0x600 && c <= 0x605) || c == 0x61c || c == 0x6dd
		|| c == 0x70f || c == 0x180e || (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e)
		|| (c >= 0x2060 && c <= 0x2064) || (c >= 0x2066 && c <= 0x206f) || c == 0xfeff || (c >= 0xfff9 && c <= 0xfffb);
}

std::string Licence(const Json *v)
{
	if(!v || v->type != Json::String)
		return std::string();
	std::vector<uint32_t> kept;
	for(uint32_t c : Decode(v->s))
	{
		if(c == '\n' || !IsControlOrFormat(c))
			kept.push_back(c);
	}
	// trimmed(), then at most kMaxLicence characters
	size_t a = 0, b = kept.size();
	while(a < b && IsSpace(kept[a]))
		a++;
	while(b > a && IsSpace(kept[b - 1]))
		b--;
	std::vector<uint32_t> out(kept.begin() + static_cast<long>(a), kept.begin() + static_cast<long>(b));
	if(out.size() > kMaxLicence)
		out.resize(kMaxLicence);
	return Encode(out);
}

std::string Licensee(const Json *v)
{
	if(!v || v->type != Json::String)
		return std::string();
	std::string s = v->s;
	std::string hex = StartsWith(s, "o-") ? s.substr(2) : s;
	if(hex.size() != 16)
		return std::string();
	for(char c : hex)
	{
		if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return std::string();
	}
	return s;
}

bool IsColor(const Json *v)
{
	if(!v || v->type != Json::String || v->s.size() != 7 || v->s[0] != '#')
		return false;
	for(size_t i = 1; i < 7; i++)
	{
		if(!isxdigit(static_cast<unsigned char>(v->s[i])))
			return false;
	}
	return true;
}

bool ValidId(const std::string &id)
{
	if(id.size() < 3 || id.size() > 32 || id.find("--") != std::string::npos)
		return false;
	auto ok = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
	if(!ok(id.front()) || !ok(id.back()))
		return false;
	return std::all_of(id.begin(), id.end(), [&ok](char c) { return ok(c) || c == '-'; });
}

std::string Replace(std::string text, const std::string &with)
{
	const size_t at = text.find("%1");
	if(at != std::string::npos)
		text.replace(at, 2, with);
	return text;
}

std::string Left(const std::string &s, size_t n)
{
	std::vector<uint32_t> cps = Decode(s);
	if(cps.size() > n)
		cps.resize(n);
	return Encode(cps);
}

/** A file of the alerts' skin: within its size, of its kind. Why not, or "". */
std::string SkinFileProblem(const std::string &name, const std::vector<uint8_t> &data, int &w, int &h)
{
	size_t most = kMaxSkinDecor;
	int side = kMaxSkinDecorSide;
	if(name == "skin-frame.png") { most = kMaxSkinFrame; side = kMaxSkinFrameSide; }
	else if(name == "skin-medal.png") { most = kMaxSkinMedal; side = kMaxSkinMedalSide; }
	else if(StartsWith(name, "skin-texture.")) { most = kMaxSkinTexture; side = kMaxSkinTextureSide; }
	else if(StartsWith(name, "skin-icon-")) { most = kMaxSkinIcon; side = kMaxSkinIconSide; }
	else if(StartsWith(name, "skin-font.")) most = kMaxSkinFont;
	else if(name == "skin-font-licence.txt") most = kMaxSkinFontLicence;
	if(data.size() > most)
		return Replace("The pack's file %1 is too large.", name);
	if(EndsWith(name, ".ttf"))
	{
		const bool ok = data.size() >= 4 && ((data[0] == 0 && data[1] == 1 && data[2] == 0 && data[3] == 0) || memcmp(data.data(), "true", 4) == 0);
		return ok ? std::string() : Replace("The pack's font %1 is not a font.", name);
	}
	if(EndsWith(name, ".otf"))
		return data.size() >= 4 && memcmp(data.data(), "OTTO", 4) == 0 ? std::string() : Replace("The pack's font %1 is not a font.", name);
	if(EndsWith(name, ".txt"))
		return ValidUtf8(data) ? std::string() : Replace("The pack's file %1 is not text.", name);
	const bool png = EndsWith(name, ".png");
	const bool starts = png ? (data.size() >= 8 && memcmp(data.data(), "\x89PNG\r\n\x1a\n", 8) == 0)
		: (data.size() >= 3 && data[0] == 0xff && data[1] == 0xd8 && data[2] == 0xff);
	if(!starts)
		return Replace("The pack's picture %1 is not what its name says.", name);
	if(!PictureSize(data, png, w, h) || w > side || h > side)
	{
		std::string why = Replace("The pack's picture %1 cannot be shown, or is larger than %2 × %2.", name);
		for(size_t at; (at = why.find("%2")) != std::string::npos;)
			why.replace(at, 2, std::to_string(side));
		return why;
	}
	return std::string();
}

bool SoundLooksLike(const std::string &name, const std::vector<uint8_t> &d)
{
	if(EndsWith(name, ".ogg"))
		return d.size() >= 4 && memcmp(d.data(), "OggS", 4) == 0;
	if(EndsWith(name, ".flac"))
		return d.size() >= 4 && memcmp(d.data(), "fLaC", 4) == 0;
	if(EndsWith(name, ".mp3"))
		return (d.size() >= 3 && memcmp(d.data(), "ID3", 3) == 0) || (d.size() >= 2 && d[0] == 0xff && (d[1] & 0xe0) == 0xe0);
	return false;
}

struct File
{
	std::string name;
	std::vector<uint8_t> data;
	int w = 0, h = 0;
};

struct Pack
{
	std::string id, name, author, version, description, licensee, licence;
	Json colors; // object, the roles set
	const Json *alerts = nullptr;
	const Json *typeface = nullptr;
	/** Which part of its picture stands in a live stream's upright one (the desktop's UprightSpot()); empty: not said. */
	Json upright;
	std::vector<File> files;
};

bool Text(const Json &o, const char *key, size_t most, bool needed, std::string &out, std::string &error)
{
	const Json *v = o.Get(key);
	if(!v && !needed)
		return true;
	std::vector<uint32_t> s = v && v->type == Json::String ? Simplified(Decode(v->s)) : std::vector<uint32_t>();
	if(!v || v->type != Json::String || s.size() > most || (needed && s.empty()))
	{
		error = Replace("The pack's \"%1\" is missing or too long.", key);
		return false;
	}
	out = Encode(s);
	return true;
}

bool Read(const uint8_t *bytes, size_t size, Json &doc, Pack &p, std::string &error)
{
	if(size > kMaxPackFile)
	{
		error = "This file is too large to be a pack.";
		return false;
	}
	Parser parser(reinterpret_cast<const char *>(bytes), size);
	if(!bytes || !parser.Document(doc) || doc.type != Json::Object || !doc.Get("psrptpack"))
	{
		error = "This is not a ControlTogether pack (.psrptpack).";
		return false;
	}
	const Json *version = doc.Get("psrptpack");
	if(version->type != Json::Number || version->n != 1)
	{
		error = "This pack is for a newer version of the app.";
		return false;
	}
	const Json *id = doc.Get("id");
	p.id = id && id->type == Json::String ? id->s : std::string();
	if(!ValidId(p.id))
	{
		error = "The pack has no valid id.";
		return false;
	}
	if(!Text(doc, "name", 40, true, p.name, error) || !Text(doc, "author", 60, false, p.author, error)
		|| !Text(doc, "version", 16, false, p.version, error) || !Text(doc, "description", 300, false, p.description, error))
		return false;
	p.colors.type = Json::Object;
	if(const Json *colors = doc.Get("colors"); colors && colors->type == Json::Object)
	{
		for(const auto &kv : colors->o)
		{
			if(std::find_if(std::begin(kRoles), std::end(kRoles), [&kv](const char *r) { return kv.first == r; }) == std::end(kRoles))
				continue; // a role of a later version
			if(!IsColor(&kv.second))
			{
				error = Replace("The pack's colour \"%1\" is not #rrggbb.", kv.first);
				return false;
			}
			Json c;
			c.type = Json::String;
			c.s = kv.second.s;
			std::transform(c.s.begin(), c.s.end(), c.s.begin(), [](char ch) { return static_cast<char>(tolower(static_cast<unsigned char>(ch))); });
			p.colors.o.emplace_back(kv.first, c);
		}
	}
	// The alerts' look and the face: never a reason to refuse a pack (the pages clean them)
	if(const Json *a = doc.Get("alerts"); a && a->type == Json::Object)
		p.alerts = a;
	if(const Json *t = doc.Get("typeface"); t && t->type == Json::Object)
		p.typeface = t;
	if(const Json *u = doc.Get("upright"); u && u->type == Json::Object)
	{
		const Json *x = u->Get("x");
		const Json *top = u->Get("top");
		if(x && x->type == Json::Number)
		{
			Json at, hangs;
			at.type = Json::Number;
			at.n = std::min(1.0, std::max(0.0, x->n));
			hangs.type = Json::Bool;
			hangs.b = top && top->type == Json::Bool && top->b;
			p.upright.type = Json::Object;
			p.upright.o.emplace_back("x", at);
			p.upright.o.emplace_back("top", hangs);
		}
	}
	p.licensee = Licensee(doc.Get("licensee"));
	p.licence = Licence(doc.Get("licence"));

	if(const Json *files = doc.Get("files"); files && files->type == Json::Object)
	{
		for(const auto &kv : files->o)
		{
			const std::string &name = kv.first;
			if(!KnownFile(name))
			{
				error = Replace("The pack has a file it may not have: %1", Left(name, 40));
				return false;
			}
			File f;
			f.name = name;
			if(kv.second.type != Json::String || !Base64(kv.second.s, f.data) || f.data.empty())
			{
				error = Replace("The pack's file %1 is damaged.", name);
				return false;
			}
			const bool picture = StartsWith(name, "background.") || StartsWith(name, "preview.");
			const bool alert_sound = StartsWith(name, "alert-");
			const size_t most = StartsWith(name, "background.") ? kMaxBackground
				: StartsWith(name, "preview.") ? kMaxPreview : alert_sound ? kMaxAlertSound : kMaxMusic;
			if(f.data.size() > most)
			{
				error = Replace("The pack's file %1 is too large.", name);
				return false;
			}
			if(alert_sound && !SoundLooksLike(name, f.data))
			{
				error = Replace("The pack's sound %1 is not that kind of file.", name);
				return false;
			}
			if(StartsWith(name, "skin-"))
			{
				std::string problem = SkinFileProblem(name, f.data, f.w, f.h);
				if(!problem.empty())
				{
					error = problem;
					return false;
				}
			}
			if(picture)
			{
				if(!PictureSize(f.data, EndsWith(name, ".png"), f.w, f.h) || f.w < 320 || f.h < 180 || f.w > 3840 || f.h > 2160)
				{
					error = Replace("The pack's picture %1 cannot be shown.", name);
					return false;
				}
			}
			// One background, one preview, one track per scene, one sound per alert sound
			const std::string base = name.substr(0, name.find('.'));
			for(const File &other : p.files)
			{
				if(other.name.substr(0, other.name.find('.')) == base)
				{
					error = Replace("The pack has %1 twice.", base);
					return false;
				}
			}
			p.files.push_back(std::move(f));
		}
	}
	// A skin's font only together with its licence text: else neither is taken
	auto has = [&p](const char *n) { return std::any_of(p.files.begin(), p.files.end(), [n](const File &f) { return f.name == n; }); };
	if(!(has("skin-font.ttf") || has("skin-font.otf")) || !has("skin-font-licence.txt"))
	{
		p.files.erase(std::remove_if(p.files.begin(), p.files.end(), [](const File &f) { return StartsWith(f.name, "skin-font"); }),
			p.files.end());
	}
	return true;
}

std::string Meta(const Pack &p)
{
	std::string m = "{\"psrptpack\":1,\"id\":";
	Quote(m, p.id);
	m += ",\"name\":";
	Quote(m, p.name);
	m += ",\"author\":";
	Quote(m, p.author);
	m += ",\"version\":";
	Quote(m, p.version);
	m += ",\"description\":";
	Quote(m, p.description);
	m += ",\"colors\":";
	Write(m, p.colors);
	if(p.alerts)
	{
		m += ",\"alerts\":";
		Write(m, *p.alerts);
	}
	if(p.typeface)
	{
		m += ",\"typeface\":";
		Write(m, *p.typeface);
	}
	if(p.upright.type == Json::Object)
	{
		m += ",\"upright\":";
		Write(m, p.upright);
	}
	if(!p.licensee.empty())
	{
		m += ",\"licensee\":";
		Quote(m, p.licensee);
	}
	if(!p.licence.empty())
	{
		m += ",\"licence\":";
		Quote(m, p.licence);
	}
	m += ",\"files\":{";
	for(size_t i = 0; i < p.files.size(); i++)
	{
		const File &f = p.files[i];
		if(i)
			m += ',';
		Quote(m, f.name);
		m += ":{\"size\":" + std::to_string(f.data.size());
		if(f.w > 0 && f.h > 0)
			m += ",\"w\":" + std::to_string(f.w) + ",\"h\":" + std::to_string(f.h);
		m += '}';
	}
	m += "}}";
	return m;
}

size_t Copy(const std::string &s, char *out, size_t size)
{
	if(out && size)
	{
		const size_t n = std::min(s.size(), size - 1);
		memcpy(out, s.data(), n);
		out[n] = 0;
	}
	return s.size();
}

void RemoveTree(const std::string &dir)
{
	DIR *d = opendir(dir.c_str());
	if(d)
	{
		while(dirent *e = readdir(d))
		{
			const std::string name = e->d_name;
			if(name == "." || name == "..")
				continue;
			const std::string path = dir + "/" + name;
			struct stat st;
			if(lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
				RemoveTree(path);
			else
				unlink(path.c_str());
		}
		closedir(d);
	}
	rmdir(dir.c_str());
}

bool WriteFile(const std::string &path, const void *data, size_t size)
{
	FILE *f = fopen(path.c_str(), "wb");
	if(!f)
		return false;
	const bool ok = fwrite(data, 1, size, f) == size;
	return fclose(f) == 0 && ok;
}

bool ReadFile(const std::string &path, std::string &out, size_t most)
{
	FILE *f = fopen(path.c_str(), "rb");
	if(!f)
		return false;
	char buf[8192];
	size_t n;
	out.clear();
	while((n = fread(buf, 1, sizeof(buf), f)) > 0)
	{
		out.append(buf, n);
		if(out.size() > most)
		{
			fclose(f);
			return false;
		}
	}
	fclose(f);
	return true;
}

} // namespace

extern "C" {

int ct_look_check(const uint8_t *pack, size_t size, char *error, size_t error_size)
{
	Json doc;
	Pack p;
	std::string why;
	const bool ok = Read(pack, size, doc, p, why);
	Copy(why, error, error_size);
	return ok ? 1 : 0;
}

int ct_look_install(const uint8_t *pack, size_t size, const char *folder, const char *expect_id, char *meta, size_t meta_size,
	char *error, size_t error_size)
{
	Json doc;
	Pack p;
	std::string why;
	if(!folder || !*folder)
	{
		Copy("The pack could not be saved.", error, error_size);
		return 0;
	}
	if(!Read(pack, size, doc, p, why))
	{
		Copy(why, error, error_size);
		return 0;
	}
	// The project's look asked for by its id: another one never takes its place
	if(expect_id && *expect_id && p.id != expect_id)
	{
		Copy("The look that came is not the one asked for.", error, error_size);
		return 0;
	}
	const std::string base = folder;
	mkdir(base.c_str(), 0700);
	// Written aside first, then put in the old one's place
	const std::string work = base + "/." + p.id + ".new";
	RemoveTree(work);
	bool ok = mkdir(work.c_str(), 0700) == 0;
	const std::string m = Meta(p);
	ok = ok && WriteFile(work + "/pack.json", m.data(), m.size());
	for(const File &f : p.files)
		ok = ok && KnownFile(f.name) && WriteFile(work + "/" + f.name, f.data.data(), f.data.size());
	const std::string dir = base + "/" + p.id;
	if(ok)
	{
		RemoveTree(dir);
		ok = rename(work.c_str(), dir.c_str()) == 0;
	}
	if(!ok)
	{
		RemoveTree(work);
		Copy("The pack could not be saved.", error, error_size);
		return 0;
	}
	Copy(m, meta, meta_size);
	Copy("", error, error_size);
	return 1;
}

int ct_look_remove(const char *folder, const char *id)
{
	if(!folder || !id || !ValidId(id))
		return 0;
	const std::string dir = std::string(folder) + "/" + id;
	struct stat st;
	if(stat(dir.c_str(), &st) != 0)
		return 0;
	RemoveTree(dir);
	return 1;
}

size_t ct_looks_installed(const char *folder, char *out, size_t size)
{
	std::string all = "{";
	bool first = true;
	if(DIR *d = folder ? opendir(folder) : nullptr)
	{
		std::vector<std::string> ids;
		while(dirent *e = readdir(d))
		{
			if(ValidId(e->d_name))
				ids.push_back(e->d_name);
		}
		closedir(d);
		std::sort(ids.begin(), ids.end());
		for(const std::string &id : ids)
		{
			std::string text;
			if(!ReadFile(std::string(folder) + "/" + id + "/pack.json", text, 256 * 1024))
				continue;
			// Only what we wrote: its id must be its folder's
			Json meta;
			Parser parser(text.data(), text.size());
			const Json *mid = nullptr;
			if(!parser.Document(meta) || meta.type != Json::Object || !(mid = meta.Get("id")) || mid->type != Json::String || mid->s != id)
				continue;
			if(!first)
				all += ',';
			first = false;
			Quote(all, id);
			all += ':';
			all += text;
		}
	}
	all += '}';
	if(out && size > all.size())
		Copy(all, out, size);
	else if(out && size)
		out[0] = 0;
	return all.size();
}

size_t ct_looks_proven(const char *proofs, const uint8_t seed[32], char *out, size_t size)
{
	std::string ids;
	char mine[64] = "";
	const std::string pub = CTMOBILE_PROOF_PUBKEY;
	if(proofs && seed && !pub.empty() && ct_installation_public(seed, mine, sizeof(mine)))
	{
		const std::string all = proofs;
		const int64_t now = static_cast<int64_t>(std::time(nullptr));
		size_t at = 0;
		while(at <= all.size())
		{
			size_t end = all.find('\n', at);
			if(end == std::string::npos)
				end = all.size();
			std::string line = all.substr(at, end - at);
			while(!line.empty() && (line.back() == '\r' || line.back() == ' '))
				line.pop_back();
			coplay::OwnershipProof proof;
			if(!line.empty() && coplay::CheckOwnershipProof(line, pub, now, &proof) == coplay::OwnershipCheck::Valid
				&& proof.installation == mine && proof.kind == "look" && ValidId(proof.id))
			{
				if((',' + ids + ',').find(',' + proof.id + ',') == std::string::npos)
					ids += (ids.empty() ? "" : ",") + proof.id;
			}
			at = end + 1;
		}
	}
	return Copy(ids, out, size);
}

int ct_looks_proofs_needed(void)
{
	return std::string(CTMOBILE_PROOF_PUBKEY).empty() ? 0 : static_cast<int64_t>(std::time(nullptr)) >= kProofsNeededFrom ? 1 : 0;
}

} // extern "C"
