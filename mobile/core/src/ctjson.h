// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// JSON, as much as the core needs: a look's pack (ctlooks.cpp), what a companion says and is told
// (ctcompanion.cpp).

#ifndef CTJSON_H
#define CTJSON_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace ctjson {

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
	Json *Get(const char *key) { return const_cast<Json *>(static_cast<const Json *>(this)->Get(key)); }

	bool operator==(const Json &other) const
	{
		if(type != other.type)
			return false;
		switch(type)
		{
			case Null: return true;
			case Bool: return b == other.b;
			case Number: return n == other.n;
			case String: return s == other.s;
			case Array: return a == other.a;
			case Object: break;
		}
		// The names in any order
		if(o.size() != other.o.size())
			return false;
		for(const auto &kv : o)
		{
			const Json *v = other.Get(kv.first.c_str());
			if(!v || !(*v == kv.second))
				return false;
		}
		return true;
	}
	bool operator!=(const Json &other) const { return !(*this == other); }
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

inline void Quote(std::string &out, const std::string &s)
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

inline void Write(std::string &out, const Json &v)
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

// ---- to make and read some

inline Json Str(std::string s)
{
	Json j;
	j.type = Json::String;
	j.s = std::move(s);
	return j;
}

inline Json Num(double n)
{
	Json j;
	j.type = Json::Number;
	j.n = n;
	return j;
}

inline Json Bool(bool b)
{
	Json j;
	j.type = Json::Bool;
	j.b = b;
	return j;
}

inline Json Obj(std::vector<std::pair<std::string, Json>> o)
{
	Json j;
	j.type = Json::Object;
	j.o = std::move(o);
	return j;
}

inline Json Arr(std::vector<Json> a = {})
{
	Json j;
	j.type = Json::Array;
	j.a = std::move(a);
	return j;
}

inline bool Read(const std::string &text, Json &out) { return Parser(text.data(), text.size()).Document(out); }

inline std::string Text(const Json &j)
{
	std::string out;
	Write(out, j);
	return out;
}

inline std::string TextOf(const Json &j, const char *key)
{
	const Json *v = j.Get(key);
	return v && v->type == Json::String ? v->s : std::string();
}

} // namespace ctjson

#endif // CTJSON_H
