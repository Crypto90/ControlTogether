// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The chat's extras (ctroom.h), as the desktop app's: emoji shortcodes and faces
// (gui/src/chattext.cpp, with the page's own list of shortcodes: web/js/friends/chattext.js, read
// when the core is built), link previews made by the writer's app (gui/src/coplaylinkpreview.cpp:
// the apps fetch, this reads), messages with a preview and its picture, the host's chat with them,
// and the stream statistics' compact line (gui/src/streamstats.cpp).

#include "ctroom_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace coplay;

namespace {

struct Shortcode
{
	const char *code;
	const char *emoji;
};

/** The page's :shortcodes: (web/js/friends/chattext.js), written into this list when the core is built. */
const Shortcode kShortcodes[] = {
#include "ct_shortcodes.inc"
};

size_t Out(const std::string &text, char *out, size_t size)
{
	if(out && size)
	{
		const size_t n = std::min(text.size(), size - 1);
		std::memcpy(out, text.data(), n);
		out[n] = '\0';
	}
	return text.size() + 1;
}

std::string Quote(const std::string &text)
{
	std::string out = "\"";
	for(unsigned char c : text)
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
					std::snprintf(b, sizeof(b), "\\u%04x", c);
					out += b;
				}
				else
					out += static_cast<char>(c);
		}
	}
	return out + "\"";
}

std::string Hex(const uint8_t *d, size_t n)
{
	static const char *digits = "0123456789abcdef";
	std::string s;
	for(size_t i = 0; i < n; i++)
	{
		s += digits[d[i] >> 4];
		s += digits[d[i] & 15];
	}
	return s;
}

char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool StartsWithNoCase(const std::string &s, size_t at, const char *prefix)
{
	for(size_t i = 0; prefix[i]; i++)
		if(at + i >= s.size() || Lower(s[at + i]) != Lower(prefix[i]))
			return false;
	return true;
}

bool Space(unsigned char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

void AppendUtf8(std::string &out, uint32_t cp)
{
	if(cp < 0x80)
		out += static_cast<char>(cp);
	else if(cp < 0x800)
	{
		out += static_cast<char>(0xc0 | (cp >> 6));
		out += static_cast<char>(0x80 | (cp & 0x3f));
	}
	else if(cp < 0x10000)
	{
		out += static_cast<char>(0xe0 | (cp >> 12));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
		out += static_cast<char>(0x80 | (cp & 0x3f));
	}
	else if(cp < 0x110000)
	{
		out += static_cast<char>(0xf0 | (cp >> 18));
		out += static_cast<char>(0x80 | ((cp >> 12) & 0x3f));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
		out += static_cast<char>(0x80 | (cp & 0x3f));
	}
}

/** Text that is not UTF-8 (an old page in Latin-1) read as Latin-1, so that it is UTF-8 everywhere. */
std::string Utf8(const std::string &s)
{
	std::string out;
	out.reserve(s.size());
	for(size_t i = 0; i < s.size();)
	{
		const unsigned char c = static_cast<unsigned char>(s[i]);
		size_t n = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0;
		bool ok = n > 0 && i + n <= s.size() && !(n == 2 && c < 0xc2);
		for(size_t k = 1; ok && k < n; k++)
			ok = (static_cast<unsigned char>(s[i + k]) & 0xc0) == 0x80;
		if(ok)
		{
			out.append(s, i, n);
			i += n;
		}
		else
		{
			AppendUtf8(out, c);
			i++;
		}
	}
	return out;
}

// ------------------------------------------------------------------ emoji

const char *Face(const std::string &word)
{
	static const struct { const char *face; const char *emoji; } faces[] = {
		{ ":)", "\xF0\x9F\x99\x82" }, { ":-)", "\xF0\x9F\x99\x82" },
		{ ":D", "\xF0\x9F\x98\x84" }, { ":-D", "\xF0\x9F\x98\x84" },
		{ ";)", "\xF0\x9F\x98\x89" }, { ";-)", "\xF0\x9F\x98\x89" },
		{ ":(", "\xF0\x9F\x99\x81" }, { ":-(", "\xF0\x9F\x99\x81" },
		{ ":p", "\xF0\x9F\x98\x9B" }, { ":P", "\xF0\x9F\x98\x9B" }, { ":-p", "\xF0\x9F\x98\x9B" }, { ":-P", "\xF0\x9F\x98\x9B" },
		{ "<3", "\xE2\x9D\xA4\xEF\xB8\x8F" },
		{ "xD", "\xF0\x9F\x98\x86" }, { "XD", "\xF0\x9F\x98\x86" },
	};
	for(const auto &f : faces)
		if(word == f.face)
			return f.emoji;
	return nullptr;
}

/** Without the whitespace at its ends. */
std::string Trimmed(const std::string &text)
{
	size_t a = 0, b = text.size();
	while(a < b && Space(static_cast<unsigned char>(text[a])))
		a++;
	while(b > a && Space(static_cast<unsigned char>(text[b - 1])))
		b--;
	return text.substr(a, b - a);
}

std::string WithEmoji(const std::string &text)
{
	// :shortcodes:, in any case
	std::string coded;
	coded.reserve(text.size());
	for(size_t i = 0; i < text.size();)
	{
		bool hit = false;
		if(text[i] == ':')
		{
			for(const Shortcode &c : kShortcodes)
			{
				if(StartsWithNoCase(text, i, c.code))
				{
					coded += c.emoji;
					i += std::strlen(c.code);
					hit = true;
					break;
				}
			}
		}
		if(!hit)
			coded += text[i++];
	}
	// Faces only where they stand on their own, so that links and times stay as they are
	std::string out;
	out.reserve(coded.size());
	for(size_t i = 0; i < coded.size();)
	{
		if(Space(static_cast<unsigned char>(coded[i])))
		{
			out += coded[i++];
			continue;
		}
		size_t end = i;
		while(end < coded.size() && !Space(static_cast<unsigned char>(coded[end])))
			end++;
		const std::string word = coded.substr(i, end - i);
		const char *face = Face(word);
		out += face ? std::string(face) : word;
		i = end;
	}
	return out;
}

// ------------------------------------------------------------------ links

bool LinkChar(unsigned char c) { return !Space(c) && c != '<' && c != '>' && c != '"' && c != '\''; }

std::string FirstLink(const std::string &text)
{
	for(size_t i = 0; i < text.size(); i++)
	{
		size_t start = std::string::npos;
		if(StartsWithNoCase(text, i, "https://"))
			start = i;
		else if(StartsWithNoCase(text, i, "http://"))
			start = i;
		if(start == std::string::npos)
			continue;
		size_t end = start;
		while(end < text.size() && LinkChar(static_cast<unsigned char>(text[end])))
			end++;
		std::string link = text.substr(start, end - start);
		// A full stop or bracket right after a link belongs to the sentence
		while(!link.empty() && std::strchr(".,;:!?)]}", link.back()))
			link.pop_back();
		const size_t scheme = link.find("://");
		if(scheme != std::string::npos && link.size() > scheme + 3 && link[scheme + 3] != '/')
			return link;
		i = end;
	}
	return std::string();
}

/** The link's host (lower case), or "" when it is no http(s) link. */
std::string HostOf(const std::string &link, std::string *scheme = nullptr)
{
	const size_t s = link.find("://");
	if(s == std::string::npos)
		return std::string();
	std::string sch;
	for(size_t i = 0; i < s; i++)
		sch += Lower(link[i]);
	if(sch != "http" && sch != "https")
		return std::string();
	size_t end = link.find_first_of("/?#", s + 3);
	std::string authority = link.substr(s + 3, end == std::string::npos ? std::string::npos : end - s - 3);
	const size_t at = authority.rfind('@');
	if(at != std::string::npos)
		authority = authority.substr(at + 1);
	if(!authority.empty() && authority[0] == '[')
	{
		const size_t close = authority.find(']');
		authority = authority.substr(0, close == std::string::npos ? authority.size() : close + 1);
	}
	else
	{
		const size_t colon = authority.find(':');
		if(colon != std::string::npos)
			authority = authority.substr(0, colon);
	}
	std::string host;
	for(char c : authority)
		host += Lower(c);
	if(scheme)
		*scheme = sch;
	return host;
}

bool IsYouTube(const std::string &host)
{
	const std::string yt = ".youtube.com";
	return host == "youtu.be" || host == "youtube.com" || (host.size() > yt.size() && host.compare(host.size() - yt.size(), yt.size(), yt) == 0);
}

std::string UrlEncode(const std::string &s)
{
	std::string out;
	for(unsigned char c : s)
	{
		if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
			out += static_cast<char>(c);
		else
		{
			char b[4];
			std::snprintf(b, sizeof(b), "%%%02X", c);
			out += b;
		}
	}
	return out;
}

/** `ref` from a page at `base` as a whole address; "" when it is none to fetch. */
std::string Resolve(const std::string &base, const std::string &ref)
{
	if(ref.empty())
		return std::string();
	std::string scheme;
	if(!HostOf(ref).empty())
		return ref;
	const std::string host = HostOf(base, &scheme);
	if(host.empty())
		return std::string();
	const size_t s = base.find("://") + 3;
	const size_t path_at = base.find_first_of("/?#", s);
	const std::string origin = base.substr(0, path_at == std::string::npos ? base.size() : path_at);
	if(ref.compare(0, 2, "//") == 0)
		return scheme + ":" + ref;
	if(ref[0] == '/')
		return origin + ref;
	if(ref.find("://") != std::string::npos || ref.compare(0, 5, "data:") == 0 || ref.compare(0, 11, "javascript:") == 0)
		return std::string();
	// Next to the page
	std::string dir = path_at == std::string::npos ? std::string("/") : base.substr(path_at);
	const size_t cut = dir.find_first_of("?#");
	if(cut != std::string::npos)
		dir = dir.substr(0, cut);
	const size_t slash = dir.rfind('/');
	dir = slash == std::string::npos ? std::string("/") : dir.substr(0, slash + 1);
	return origin + dir + ref;
}

// ------------------------------------------------------------------ reading a page

/** HTML's entities in an attribute or a title, and whitespace as one space. */
std::string PlainText(const std::string &html)
{
	std::string decoded;
	for(size_t i = 0; i < html.size(); i++)
	{
		const char c = html[i];
		if(c == '<')
		{
			// A tag inside: left out
			const size_t end = html.find('>', i);
			if(end == std::string::npos)
				break;
			i = end;
			continue;
		}
		if(c == '&')
		{
			const size_t semi = html.find(';', i);
			if(semi != std::string::npos && semi - i <= 10)
			{
				const std::string name = html.substr(i + 1, semi - i - 1);
				uint32_t cp = 0;
				if(!name.empty() && name[0] == '#')
				{
					const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
					cp = static_cast<uint32_t>(std::strtoul(name.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10));
				}
				else
				{
					static const struct { const char *name; uint32_t cp; } named[] = {
						{ "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", ' ' },
						{ "ndash", 0x2013 }, { "mdash", 0x2014 }, { "hellip", 0x2026 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 },
						{ "ldquo", 0x201c }, { "rdquo", 0x201d }, { "copy", 0xa9 }, { "reg", 0xae }, { "trade", 0x2122 },
						{ "middot", 0xb7 }, { "bull", 0x2022 }, { "euro", 0x20ac },
					};
					for(const auto &n : named)
						if(name == n.name)
							cp = n.cp;
				}
				if(cp)
				{
					AppendUtf8(decoded, cp);
					i = semi;
					continue;
				}
			}
		}
		decoded += c;
	}
	// Whitespace simplified, as Qt's simplified()
	std::string out;
	bool space = false;
	for(char c : decoded)
	{
		if(Space(static_cast<unsigned char>(c)))
		{
			space = !out.empty();
			continue;
		}
		if(space)
			out += ' ';
		space = false;
		out += c;
	}
	return out;
}

/** The value of an attribute of one HTML tag ("" when it has none). */
std::string Attribute(const std::string &tag, const char *name)
{
	const size_t n = std::strlen(name);
	for(size_t i = 0; i + n < tag.size(); i++)
	{
		if(!StartsWithNoCase(tag, i, name))
			continue;
		// A word of its own: not the end of another attribute's name
		if(i > 0 && !Space(static_cast<unsigned char>(tag[i - 1])) && tag[i - 1] != '<' && tag[i - 1] != '"' && tag[i - 1] != '\'')
			continue;
		size_t p = i + n;
		while(p < tag.size() && Space(static_cast<unsigned char>(tag[p])))
			p++;
		if(p >= tag.size() || tag[p] != '=')
			continue;
		p++;
		while(p < tag.size() && Space(static_cast<unsigned char>(tag[p])))
			p++;
		if(p >= tag.size())
			return std::string();
		std::string value;
		if(tag[p] == '"' || tag[p] == '\'')
		{
			const char q = tag[p];
			const size_t end = tag.find(q, p + 1);
			value = tag.substr(p + 1, end == std::string::npos ? std::string::npos : end - p - 1);
		}
		else
		{
			size_t end = p;
			while(end < tag.size() && !Space(static_cast<unsigned char>(tag[end])) && tag[end] != '>')
				end++;
			value = tag.substr(p, end - p);
		}
		return PlainText(value);
	}
	return std::string();
}

/** A string field at the top of a small JSON object (oEmbed's answer). */
std::string JsonString(const std::string &body, const std::string &key)
{
	const std::string quoted = "\"" + key + "\"";
	size_t at = body.find(quoted);
	while(at != std::string::npos)
	{
		size_t p = at + quoted.size();
		while(p < body.size() && Space(static_cast<unsigned char>(body[p])))
			p++;
		if(p < body.size() && body[p] == ':')
		{
			p++;
			while(p < body.size() && Space(static_cast<unsigned char>(body[p])))
				p++;
			if(p >= body.size() || body[p] != '"')
				return std::string();
			std::string out;
			for(p++; p < body.size() && body[p] != '"'; p++)
			{
				if(body[p] != '\\' || p + 1 >= body.size())
				{
					out += body[p];
					continue;
				}
				const char e = body[++p];
				if(e == 'n')
					out += '\n';
				else if(e == 't')
					out += '\t';
				else if(e == 'r')
					out += '\r';
				else if(e == 'u' && p + 4 < body.size())
				{
					uint32_t cp = static_cast<uint32_t>(std::strtoul(body.substr(p + 1, 4).c_str(), nullptr, 16));
					p += 4;
					// A pair of surrogates: one character
					if(cp >= 0xd800 && cp < 0xdc00 && p + 6 < body.size() && body[p + 1] == '\\' && body[p + 2] == 'u')
					{
						const uint32_t low = static_cast<uint32_t>(std::strtoul(body.substr(p + 3, 4).c_str(), nullptr, 16));
						if(low >= 0xdc00 && low < 0xe000)
						{
							cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
							p += 6;
						}
					}
					AppendUtf8(out, cp);
				}
				else
					out += e;
			}
			return out;
		}
		at = body.find(quoted, at + 1);
	}
	return std::string();
}

std::string EmbedJson(const std::string &url, const std::string &site, const std::string &title, const std::string &description,
	const std::string &image)
{
	return "{\"url\":" + Quote(url) + ",\"site\":" + Quote(Utf8(TruncateUtf8(Utf8(site), kMaxChatSite)))
		+ ",\"title\":" + Quote(TruncateUtf8(Utf8(title), kMaxChatTitle))
		+ ",\"description\":" + Quote(TruncateUtf8(Utf8(description), kMaxChatDescription)) + ",\"image\":" + Quote(image) + "}";
}

ChatEmbed MakeEmbed(const char *url, const char *site, const char *title, const char *description)
{
	ChatEmbed e;
	const std::string u = url ? url : "";
	if(u.empty() || u.size() > kMaxChatUrl || HostOf(u).empty())
		return e; // too long to pass on as it is (or none): no preview, the link stays in the text
	e.url = u;
	e.site = TruncateUtf8(site && *site ? site : HostOf(u), kMaxChatSite);
	e.title = TruncateUtf8(title ? title : "", kMaxChatTitle);
	e.description = TruncateUtf8(description ? description : "", kMaxChatDescription);
	return e;
}

// ------------------------------------------------------------------ the host's chat

std::string ChatJson(const ChatMessage &m, bool own)
{
	std::string j = "{\"seq\":" + std::to_string(m.seq) + ",\"up\":" + std::to_string(m.up_id) + ",\"slot\":" + std::to_string(m.slot);
	j += ",\"name\":" + Quote(m.name) + ",\"text\":" + Quote(m.text) + ",\"time\":" + std::to_string(m.time_ms);
	j += ",\"own\":" + std::string(own ? "true" : "false") + ",\"reply\":" + std::to_string(m.reply);
	if(m.embed.Valid())
	{
		j += ",\"embed\":{\"url\":" + Quote(m.embed.url) + ",\"site\":" + Quote(m.embed.site) + ",\"title\":" + Quote(m.embed.title);
		j += ",\"description\":" + Quote(m.embed.description) + ",\"image\":\"";
		j += m.embed.image.Valid() ? Hex(m.embed.image.hash.data(), m.embed.image.hash.size()) : std::string();
		j += "\"}";
	}
	return j + "}";
}

// ------------------------------------------------------------------ the stream statistics

std::string Fixed(double v, int decimals)
{
	char b[32];
	std::snprintf(b, sizeof(b), "%.*f", decimals, v);
	return b;
}

/** A number of milliseconds: whole ones, a tenth under ten. */
std::string Ms(double ms) { return ms < 9.95 ? Fixed(ms, 1) : std::to_string(std::lround(ms)); }

} // namespace

namespace ctinternal {

void HostChatHooks(ct_host *h, HostCallbacks &cb)
{
	// Guests' messages with their previews and answers, as a guest's chat has them
	cb.on_chat = [h](const ChatMessage &m) {
		const ct_callbacks &app = HostAppCallbacks(h);
		if(app.chat)
			app.chat(app.user, ChatJson(m, m.slot == 0).c_str());
	};
	cb.on_chat_image = [h](const BlobRef &ref) {
		const ct_callbacks &app = HostAppCallbacks(h);
		Host *host = HostCore(h);
		if(!app.blob || !host)
			return;
		BlobData data = host->ChatImage(ref.hash);
		if(data && !data->empty())
			app.blob(app.user, Hex(ref.hash.data(), ref.hash.size()).c_str(), data->data(), data->size());
	};
}

} // namespace ctinternal

extern "C" {

size_t ct_chat_emoji(const char *text, char *out, size_t size)
{
	return Out(WithEmoji(text ? text : ""), out, size);
}

size_t ct_chat_shortcodes(const char *before_caret, char *out, size_t size)
{
	const std::string text = before_caret ? before_caret : "";
	std::string query;
	const size_t colon = text.rfind(':');
	if(colon != std::string::npos && (colon == 0 || Space(static_cast<unsigned char>(text[colon - 1]))) && colon + 1 < text.size())
	{
		query = text.substr(colon);
		for(size_t i = 1; i < query.size(); i++)
		{
			const char c = query[i];
			if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '+' || c == '-'))
			{
				query.clear();
				break;
			}
		}
	}
	std::vector<const Shortcode *> starts, has;
	if(!query.empty())
	{
		std::string q;
		for(size_t i = 1; i < query.size(); i++)
			q += Lower(query[i]);
		for(const Shortcode &c : kShortcodes)
		{
			std::string name(c.code + 1, std::strlen(c.code) - 2);
			for(char &ch : name)
				ch = Lower(ch);
			if(name.compare(0, q.size(), q) == 0)
				starts.push_back(&c);
			else if(name.find(q) != std::string::npos)
				has.push_back(&c);
		}
	}
	starts.insert(starts.end(), has.begin(), has.end());
	if(starts.size() > 8)
		starts.resize(8);
	std::string j = "{\"query\":" + Quote(starts.empty() ? std::string() : query) + ",\"codes\":[";
	for(size_t i = 0; i < starts.size(); i++)
		j += std::string(i ? "," : "") + "{\"code\":" + Quote(starts[i]->code) + ",\"emoji\":" + Quote(starts[i]->emoji) + "}";
	return Out(j + "]}", out, size);
}

size_t ct_chat_first_link(const char *text, char *out, size_t size)
{
	return Out(FirstLink(text ? text : ""), out, size);
}

int ct_link_preview_fetch(const char *link, char *fetch, size_t fetch_size)
{
	const std::string l = link ? link : "";
	const std::string host = HostOf(l);
	if(host.empty() || l.size() > kMaxChatUrl)
	{
		Out("", fetch, fetch_size);
		return 0;
	}
	// YouTube's own pages ask for consent first in many countries; its oEmbed answer does not
	if(IsYouTube(host))
		Out("https://www.youtube.com/oembed?url=" + UrlEncode(l) + "&format=json", fetch, fetch_size);
	else
		Out(l, fetch, fetch_size);
	return 1;
}

int ct_link_preview_read(const char *link, const char *content_type, const uint8_t *body, size_t body_size, char *out, size_t out_size)
{
	const std::string l = link ? link : "";
	const std::string host = HostOf(l);
	std::string type;
	for(const char *p = content_type ? content_type : ""; *p; p++)
		type += Lower(*p);
	const std::string page = body && body_size ? std::string(reinterpret_cast<const char *>(body), std::min<size_t>(body_size, 512 * 1024)) : std::string();
	auto nothing = [&] {
		Out("{}", out, out_size);
		return 0;
	};
	if(host.empty() || l.size() > kMaxChatUrl)
		return nothing();
	if(IsYouTube(host))
	{
		const std::string title = JsonString(page, "title");
		const std::string author = JsonString(page, "author_name");
		std::string image = JsonString(page, "thumbnail_url");
		if(HostOf(image).empty())
			image.clear();
		if(title.empty() && image.empty())
			return nothing();
		Out(EmbedJson(l, "YouTube", title, author, image), out, out_size);
		return 1;
	}
	if(type.compare(0, 6, "image/") == 0)
	{
		// A picture itself: it is the preview
		std::string path = l.substr(l.find("://") + 3);
		const size_t cut = path.find_first_of("?#");
		if(cut != std::string::npos)
			path = path.substr(0, cut);
		const size_t slash = path.rfind('/');
		const std::string name = slash == std::string::npos ? std::string() : path.substr(slash + 1);
		Out(EmbedJson(l, host, name, "", l), out, out_size);
		return 1;
	}
	if(page.empty() || (!type.empty() && type.find("html") == std::string::npos))
		return nothing();
	std::string title, description, site, image;
	std::string lower;
	lower.reserve(page.size());
	for(char c : page)
		lower += Lower(c);
	for(size_t at = lower.find("<meta"); at != std::string::npos; at = lower.find("<meta", at + 5))
	{
		const size_t end = page.find('>', at);
		if(end == std::string::npos)
			break;
		const std::string tag = page.substr(at, end - at + 1);
		std::string key = Attribute(tag, "property");
		if(key.empty())
			key = Attribute(tag, "name");
		for(char &c : key)
			c = Lower(c);
		const std::string content = Attribute(tag, "content");
		if(content.empty())
			continue;
		if(key == "og:title" || (key == "twitter:title" && title.empty()))
			title = content;
		else if(key == "og:description" || ((key == "twitter:description" || key == "description") && description.empty()))
			description = content;
		else if(key == "og:site_name")
			site = content;
		else if(key == "og:image" || key == "og:image:url" || (key == "twitter:image" && image.empty()))
			image = content;
	}
	if(title.empty())
	{
		const size_t t = lower.find("<title");
		const size_t open = t == std::string::npos ? std::string::npos : page.find('>', t);
		const size_t close = open == std::string::npos ? std::string::npos : lower.find("</title>", open);
		if(close != std::string::npos)
			title = PlainText(page.substr(open + 1, close - open - 1));
	}
	// Nothing worth a preview: the link in the text is enough
	if(title.empty() && description.empty() && image.empty())
		return nothing();
	Out(EmbedJson(l, site.empty() ? host : site, title, description, Resolve(l, image)), out, out_size);
	return 1;
}

uint32_t ct_session_chat_embed(ct_session *s, const char *text, uint32_t reply_seq, const char *url, const char *site,
	const char *title, const char *description, const uint8_t *jpeg, size_t jpeg_size)
{
	Client *c = s ? ctinternal::SessionClient(s) : nullptr;
	const std::string said = Trimmed(WithEmoji(text ? text : ""));
	if(!c || said.empty())
		return 0;
	const ChatEmbed embed = MakeEmbed(url, site, title, description);
	std::vector<uint8_t> image;
	if(embed.Valid() && jpeg && jpeg_size && jpeg_size <= kMaxChatImageSize)
		image.assign(jpeg, jpeg + jpeg_size);
	const uint32_t id = c->SendChat(TruncateUtf8(said, kMaxChatText), embed, image, reply_seq);
	// Our own picture: the message names it when it comes back, but it never arrives (it is ours)
	const ct_callbacks &app = ctinternal::SessionAppCallbacks(s);
	const BlobRef ref = image.empty() ? BlobRef() : MakeBlobRef(image);
	if(id && ref.Valid() && app.blob)
		app.blob(app.user, Hex(ref.hash.data(), ref.hash.size()).c_str(), image.data(), image.size());
	return id;
}

uint32_t ct_host_chat_embed(ct_host *h, const char *text, uint32_t reply_seq, const char *url, const char *site,
	const char *title, const char *description, const uint8_t *jpeg, size_t jpeg_size)
{
	Host *host = h ? ctinternal::HostCore(h) : nullptr;
	const std::string said = Trimmed(WithEmoji(text ? text : ""));
	if(!host || said.empty())
		return 0;
	const ChatEmbed embed = MakeEmbed(url, site, title, description);
	std::vector<uint8_t> image;
	if(embed.Valid() && jpeg && jpeg_size && jpeg_size <= kMaxChatImageSize)
		image.assign(jpeg, jpeg + jpeg_size);
	const ChatMessage m = host->SendChat(TruncateUtf8(said, kMaxChatText), embed, image, reply_seq);
	if(!m.seq)
		return 0;
	const ct_callbacks &app = ctinternal::HostAppCallbacks(h);
	// Our own picture first, so that the message finds it
	if(app.blob && m.embed.image.Valid() && !image.empty())
		app.blob(app.user, Hex(m.embed.image.hash.data(), m.embed.image.hash.size()).c_str(), image.data(), image.size());
	if(app.chat)
	{
		ChatMessage shown = m;
		if(shown.name.empty())
			shown.name = ctinternal::HostName(h);
		app.chat(app.user, ChatJson(shown, true).c_str());
	}
	return m.seq;
}

size_t ct_stats_line(const ct_stats_values *v, uint32_t items, char *out, size_t size)
{
	std::vector<std::string> parts;
	if(v)
	{
		if((items & CT_STATS_SHOWN_FPS) && v->shown_fps >= 0)
			parts.push_back(std::to_string(std::lround(v->shown_fps)) + " fps");
		if((items & CT_STATS_ARRIVING_FPS) && v->arriving_fps >= 0)
			parts.push_back(std::to_string(std::lround(v->arriving_fps)) + " fps in");
		if((items & CT_STATS_ROUND_TRIP) && v->rtt_ms >= 0)
			parts.push_back(Ms(v->rtt_ms) + " ms");
		if((items & CT_STATS_BITRATE) && v->mbps >= 0)
			parts.push_back((v->mbps < 9.95 ? Fixed(v->mbps, 1) : std::to_string(std::lround(v->mbps))) + " Mbps");
		if((items & CT_STATS_LOSS) && v->loss_percent >= 0)
			parts.push_back(Fixed(v->loss_percent, 1) + " % loss");
		if(items & CT_STATS_FRAMES)
		{
			if(v->frames_lost >= 0)
				parts.push_back(std::to_string(v->frames_lost) + " lost");
			// Dropped here only when some were: it is mostly none
			if(v->frames_dropped > 0)
				parts.push_back(std::to_string(v->frames_dropped) + " dropped");
		}
		if((items & CT_STATS_DECODE) && v->decode_ms >= 0)
			parts.push_back(Ms(v->decode_ms) + " ms decode");
		if((items & CT_STATS_ENCODER) && v->encode_ms >= 0)
			parts.push_back(Ms(v->encode_ms) + " ms encode");
	}
	std::string line;
	for(size_t i = 0; i < parts.size(); i++)
		line += (i ? " \xC2\xB7 " : "") + parts[i];
	return Out(line, out, size);
}

size_t ct_stats_items(uint32_t skip, char *out, size_t size)
{
	// The desktop's words (Settings › Sound & Wi-Fi › Stream statistics while playing)
	static const struct { uint32_t bit; const char *title; const char *text; } items[] = {
		{ CT_STATS_SHOWN_FPS, "Shown frame rate", "Pictures your screen shows a second." },
		{ CT_STATS_ARRIVING_FPS, "Arriving frame rate", "Pictures that arrive a second, before they are shown." },
		{ CT_STATS_ROUND_TRIP, "Round trip", "There and back to the console, the host or the game computer." },
		{ CT_STATS_BITRATE, "Bit rate", "How much of the picture and sound arrives a second." },
		{ CT_STATS_LOSS, "Loss", "What gets lost on the way, before it is repaired." },
		{ CT_STATS_FRAMES, "Lost and dropped frames", "Pictures lost on the way, and the ones dropped here." },
		{ CT_STATS_DECODE, "Decode time", "A picture's time in this computer's decoder." },
		{ CT_STATS_ENCODER, "Encoder", "A game computer's time to encode a picture." },
	};
	std::string j = "[";
	bool first = true;
	for(const auto &i : items)
	{
		if(i.bit & skip)
			continue;
		j += std::string(first ? "" : ",") + "{\"bit\":" + std::to_string(i.bit) + ",\"title\":" + Quote(i.title) + ",\"text\":" + Quote(i.text) + "}";
		first = false;
	}
	return Out(j + "]", out, size);
}

} // extern "C"
