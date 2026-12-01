// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "padproto.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- JSON in -------------------------------------------------------------------------------

typedef struct
{
	PadJsonDoc *doc;
	const char *p;
	const char *end;
	const char *error;
} JsonParser;

static void json_skip_space(JsonParser *ps)
{
	while(ps->p < ps->end && (*ps->p == ' ' || *ps->p == '\t' || *ps->p == '\n' || *ps->p == '\r'))
		ps->p++;
}

static int json_new_node(JsonParser *ps, PadJsonType type)
{
	if(ps->doc->node_count >= PAD_JSON_NODES_MAX)
	{
		ps->error = "the line has too many values";
		return -1;
	}
	int i = ps->doc->node_count++;
	PadJsonNode *n = &ps->doc->nodes[i];
	memset(n, 0, sizeof(*n));
	n->type = type;
	n->first = -1;
	n->next = -1;
	return i;
}

static int json_hex4(const char *p, const char *end)
{
	if(end - p < 4)
		return -1;
	int v = 0;
	for(int i = 0; i < 4; i++)
	{
		char c = p[i];
		v <<= 4;
		if(c >= '0' && c <= '9')
			v |= c - '0';
		else if(c >= 'a' && c <= 'f')
			v |= c - 'a' + 10;
		else if(c >= 'A' && c <= 'F')
			v |= c - 'A' + 10;
		else
			return -1;
	}
	return v;
}

/** At the opening quote; the decoded string goes into the document's text */
static const char *json_parse_string(JsonParser *ps, size_t *len_out)
{
	PadJsonDoc *doc = ps->doc;
	char *start = doc->text + doc->text_used;
	char *dst = start;
	char *dst_end = doc->text + sizeof(doc->text) - 1; // room for the NUL
	ps->p++;
	while(true)
	{
		if(ps->p >= ps->end)
		{
			ps->error = "a string is not closed";
			return NULL;
		}
		unsigned char c = (unsigned char)*ps->p++;
		if(c == '"')
			break;
		if(c < 0x20)
		{
			ps->error = "a string has a control character in it";
			return NULL;
		}
		if(c != '\\')
		{
			if(dst >= dst_end)
				goto too_long;
			*dst++ = (char)c;
			continue;
		}
		if(ps->p >= ps->end)
		{
			ps->error = "a string is not closed";
			return NULL;
		}
		char e = *ps->p++;
		uint32_t cp;
		switch(e)
		{
			case '"': cp = '"'; break;
			case '\\': cp = '\\'; break;
			case '/': cp = '/'; break;
			case 'b': cp = '\b'; break;
			case 'f': cp = '\f'; break;
			case 'n': cp = '\n'; break;
			case 'r': cp = '\r'; break;
			case 't': cp = '\t'; break;
			case 'u':
			{
				int v = json_hex4(ps->p, ps->end);
				if(v < 0)
				{
					ps->error = "a \\u escape is not four hex digits";
					return NULL;
				}
				ps->p += 4;
				cp = (uint32_t)v;
				if(cp >= 0xd800 && cp <= 0xdbff)
				{
					int lo = -1;
					if(ps->end - ps->p >= 6 && ps->p[0] == '\\' && ps->p[1] == 'u')
						lo = json_hex4(ps->p + 2, ps->end);
					if(lo < 0xdc00 || lo > 0xdfff)
					{
						ps->error = "a string has half of a surrogate pair";
						return NULL;
					}
					ps->p += 6;
					cp = 0x10000 + ((cp - 0xd800) << 10) + ((uint32_t)lo - 0xdc00);
				}
				else if(cp >= 0xdc00 && cp <= 0xdfff)
				{
					ps->error = "a string has half of a surrogate pair";
					return NULL;
				}
				if(cp == 0)
				{
					ps->error = "a string has \\u0000 in it";
					return NULL;
				}
				break;
			}
			default:
				ps->error = "a string has an unknown escape";
				return NULL;
		}
		// UTF-8
		char u[4];
		size_t n;
		if(cp < 0x80)
		{
			u[0] = (char)cp;
			n = 1;
		}
		else if(cp < 0x800)
		{
			u[0] = (char)(0xc0 | (cp >> 6));
			u[1] = (char)(0x80 | (cp & 0x3f));
			n = 2;
		}
		else if(cp < 0x10000)
		{
			u[0] = (char)(0xe0 | (cp >> 12));
			u[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
			u[2] = (char)(0x80 | (cp & 0x3f));
			n = 3;
		}
		else
		{
			u[0] = (char)(0xf0 | (cp >> 18));
			u[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
			u[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
			u[3] = (char)(0x80 | (cp & 0x3f));
			n = 4;
		}
		if((size_t)(dst_end - dst) < n)
			goto too_long;
		memcpy(dst, u, n);
		dst += n;
	}
	*dst = '\0';
	*len_out = (size_t)(dst - start);
	doc->text_used += (size_t)(dst - start) + 1;
	return start;
too_long:
	ps->error = "the line has too much text";
	return NULL;
}

static bool json_is_digit(char c)
{
	return c >= '0' && c <= '9';
}

static bool json_parse_number(JsonParser *ps, double *out)
{
	const char *s = ps->p;
	const char *p = s;
	const char *end = ps->end;
	if(p < end && *p == '-')
		p++;
	if(p >= end)
		goto bad;
	if(*p == '0')
		p++;
	else if(*p >= '1' && *p <= '9')
	{
		while(p < end && json_is_digit(*p))
			p++;
	}
	else
		goto bad;
	if(p < end && *p == '.')
	{
		p++;
		if(p >= end || !json_is_digit(*p))
			goto bad;
		while(p < end && json_is_digit(*p))
			p++;
	}
	if(p < end && (*p == 'e' || *p == 'E'))
	{
		p++;
		if(p < end && (*p == '+' || *p == '-'))
			p++;
		if(p >= end || !json_is_digit(*p))
			goto bad;
		while(p < end && json_is_digit(*p))
			p++;
	}
	char buf[64];
	size_t n = (size_t)(p - s);
	if(n >= sizeof(buf))
	{
		ps->error = "a number is too long";
		return false;
	}
	memcpy(buf, s, n);
	buf[n] = '\0';
	// No setlocale() anywhere in the program: strtod reads a '.' as the decimal point
	*out = strtod(buf, NULL);
	ps->p = p;
	return true;
bad:
	ps->error = "a value is not valid JSON";
	return false;
}

static bool json_literal(JsonParser *ps, const char *word)
{
	size_t n = strlen(word);
	if((size_t)(ps->end - ps->p) < n || memcmp(ps->p, word, n) != 0)
	{
		ps->error = "a value is not valid JSON";
		return false;
	}
	ps->p += n;
	return true;
}

static int json_parse_value(JsonParser *ps, int depth)
{
	json_skip_space(ps);
	if(ps->p >= ps->end)
	{
		ps->error = "a value is missing";
		return -1;
	}
	char c = *ps->p;
	if(c == '{' || c == '[')
	{
		bool object = c == '{';
		char close = object ? '}' : ']';
		if(depth >= PAD_JSON_DEPTH_MAX)
		{
			ps->error = "the line is nested too deeply";
			return -1;
		}
		int idx = json_new_node(ps, object ? PAD_JSON_OBJECT : PAD_JSON_ARRAY);
		if(idx < 0)
			return -1;
		ps->p++;
		json_skip_space(ps);
		if(ps->p < ps->end && *ps->p == close)
		{
			ps->p++;
			return idx;
		}
		int last = -1;
		while(true)
		{
			const char *key = NULL;
			if(object)
			{
				json_skip_space(ps);
				if(ps->p >= ps->end || *ps->p != '"')
				{
					ps->error = "an object member has no name in quotes";
					return -1;
				}
				size_t key_len;
				key = json_parse_string(ps, &key_len);
				if(!key)
					return -1;
				json_skip_space(ps);
				if(ps->p >= ps->end || *ps->p != ':')
				{
					ps->error = "an object member has no ':' after its name";
					return -1;
				}
				ps->p++;
			}
			int child = json_parse_value(ps, depth + 1);
			if(child < 0)
				return -1;
			ps->doc->nodes[child].key = key;
			if(last < 0)
				ps->doc->nodes[idx].first = child;
			else
				ps->doc->nodes[last].next = child;
			last = child;
			ps->doc->nodes[idx].count++;
			json_skip_space(ps);
			if(ps->p < ps->end && *ps->p == ',')
			{
				ps->p++;
				continue;
			}
			if(ps->p < ps->end && *ps->p == close)
			{
				ps->p++;
				return idx;
			}
			ps->error = object ? "an object is not closed with '}'" : "an array is not closed with ']'";
			return -1;
		}
	}
	if(c == '"')
	{
		int idx = json_new_node(ps, PAD_JSON_STRING);
		if(idx < 0)
			return -1;
		size_t len;
		const char *s = json_parse_string(ps, &len);
		if(!s)
			return -1;
		ps->doc->nodes[idx].str = s;
		ps->doc->nodes[idx].str_len = len;
		return idx;
	}
	if(c == 't' || c == 'f')
	{
		if(!json_literal(ps, c == 't' ? "true" : "false"))
			return -1;
		int idx = json_new_node(ps, PAD_JSON_BOOL);
		if(idx >= 0)
			ps->doc->nodes[idx].boolean = c == 't';
		return idx;
	}
	if(c == 'n')
	{
		if(!json_literal(ps, "null"))
			return -1;
		return json_new_node(ps, PAD_JSON_NULL);
	}
	if(c == '-' || json_is_digit(c))
	{
		double v;
		if(!json_parse_number(ps, &v))
			return -1;
		int idx = json_new_node(ps, PAD_JSON_NUMBER);
		if(idx >= 0)
			ps->doc->nodes[idx].num = v;
		return idx;
	}
	ps->error = "a value is not valid JSON";
	return -1;
}

bool pad_json_parse(PadJsonDoc *doc, const char *src, size_t len, const char **error)
{
	doc->node_count = 0;
	doc->text_used = 0;
	if(len > PAD_LINE_MAX)
	{
		if(error)
			*error = "the line is longer than 4096 bytes";
		return false;
	}
	JsonParser ps = { doc, src, src + len, NULL };
	int root = json_parse_value(&ps, 0);
	if(root >= 0)
	{
		json_skip_space(&ps);
		if(ps.p != ps.end)
		{
			ps.error = "there is more after the JSON value";
			root = -1;
		}
	}
	if(root < 0)
	{
		doc->node_count = 0;
		if(error)
			*error = ps.error ? ps.error : "the line is not valid JSON";
		return false;
	}
	return true;
}

const PadJsonNode *pad_json_root(const PadJsonDoc *doc)
{
	return doc->node_count > 0 ? &doc->nodes[0] : NULL;
}

const PadJsonNode *pad_json_member(const PadJsonDoc *doc, const PadJsonNode *object, const char *key)
{
	if(!object || object->type != PAD_JSON_OBJECT)
		return NULL;
	const PadJsonNode *found = NULL;
	for(int i = object->first; i >= 0; i = doc->nodes[i].next)
	{
		if(doc->nodes[i].key && strcmp(doc->nodes[i].key, key) == 0)
			found = &doc->nodes[i];
	}
	return found;
}

const PadJsonNode *pad_json_first(const PadJsonDoc *doc, const PadJsonNode *node)
{
	return node && node->first >= 0 ? &doc->nodes[node->first] : NULL;
}

const PadJsonNode *pad_json_next(const PadJsonDoc *doc, const PadJsonNode *node)
{
	return node && node->next >= 0 ? &doc->nodes[node->next] : NULL;
}

// ---- JSON out ------------------------------------------------------------------------------

static void out_raw(PadOut *out, const char *s, size_t n)
{
	if(out->overflow)
		return;
	// Room is kept for the closing brace and the NUL
	if(out->len + n + 2 > sizeof(out->buf))
	{
		out->overflow = true;
		return;
	}
	memcpy(out->buf + out->len, s, n);
	out->len += n;
	out->buf[out->len] = '\0';
}

/** The length of the valid UTF-8 sequence at s (not ASCII), or 0 */
static size_t utf8_sequence(const unsigned char *s, size_t n)
{
	unsigned char c = s[0];
	size_t len;
	unsigned char lo = 0x80, hi = 0xbf; // the second byte's range
	if(c >= 0xc2 && c <= 0xdf)
		len = 2;
	else if(c >= 0xe0 && c <= 0xef)
	{
		len = 3;
		if(c == 0xe0)
			lo = 0xa0; // no overlong forms
		else if(c == 0xed)
			hi = 0x9f; // no surrogates
	}
	else if(c >= 0xf0 && c <= 0xf4)
	{
		len = 4;
		if(c == 0xf0)
			lo = 0x90;
		else if(c == 0xf4)
			hi = 0x8f; // nothing above U+10FFFF
	}
	else
		return 0;
	if(n < len)
		return 0;
	if(s[1] < lo || s[1] > hi)
		return 0;
	for(size_t i = 2; i < len; i++)
	{
		if(s[i] < 0x80 || s[i] > 0xbf)
			return 0;
	}
	return len;
}

static void out_string(PadOut *out, const char *str, size_t n)
{
	const unsigned char *s = (const unsigned char *)str;
	out_raw(out, "\"", 1);
	size_t i = 0;
	while(i < n)
	{
		unsigned char c = s[i];
		if(c < 0x80)
		{
			char esc[8];
			switch(c)
			{
				case '"': out_raw(out, "\\\"", 2); break;
				case '\\': out_raw(out, "\\\\", 2); break;
				case '\n': out_raw(out, "\\n", 2); break;
				case '\r': out_raw(out, "\\r", 2); break;
				case '\t': out_raw(out, "\\t", 2); break;
				case '\b': out_raw(out, "\\b", 2); break;
				case '\f': out_raw(out, "\\f", 2); break;
				default:
					if(c < 0x20 || c == 0x7f)
					{
						snprintf(esc, sizeof(esc), "\\u%04x", c);
						out_raw(out, esc, 6);
					}
					else
						out_raw(out, (const char *)&s[i], 1);
					break;
			}
			i++;
			continue;
		}
		size_t len = utf8_sequence(s + i, n - i);
		if(!len)
		{
			out_raw(out, "\\ufffd", 6);
			i++;
			continue;
		}
		out_raw(out, (const char *)&s[i], len);
		i += len;
	}
	out_raw(out, "\"", 1);
}

static void out_key(PadOut *out, const char *key)
{
	out_raw(out, ",", 1);
	out_string(out, key, strlen(key));
	out_raw(out, ":", 1);
}

void pad_out_begin(PadOut *out, const char *event)
{
	out->len = 0;
	out->overflow = false;
	out->buf[0] = '\0';
	out_raw(out, "{\"event\":", 9);
	out_string(out, event, strlen(event));
}

void pad_out_str(PadOut *out, const char *key, const char *value)
{
	pad_out_strn(out, key, value ? value : "", value ? strlen(value) : 0);
}

void pad_out_strn(PadOut *out, const char *key, const char *value, size_t len)
{
	out_key(out, key);
	out_string(out, value, len);
}

void pad_out_int(PadOut *out, const char *key, long long value)
{
	char num[32];
	int n = snprintf(num, sizeof(num), "%lld", value);
	out_key(out, key);
	out_raw(out, num, (size_t)n);
}

void pad_out_bool(PadOut *out, const char *key, bool value)
{
	out_key(out, key);
	if(value)
		out_raw(out, "true", 4);
	else
		out_raw(out, "false", 5);
}

void pad_out_bytes(PadOut *out, const char *key, const uint8_t *bytes, size_t len)
{
	out_key(out, key);
	out_raw(out, "[", 1);
	for(size_t i = 0; i < len; i++)
	{
		char num[8];
		int n = snprintf(num, sizeof(num), i ? ",%u" : "%u", (unsigned int)bytes[i]);
		out_raw(out, num, (size_t)n);
	}
	out_raw(out, "]", 1);
}

void pad_out_str_list(PadOut *out, const char *key, const char *const *values, size_t count)
{
	out_key(out, key);
	out_raw(out, "[", 1);
	for(size_t i = 0; i < count; i++)
	{
		if(i)
			out_raw(out, ",", 1);
		out_string(out, values[i] ? values[i] : "", values[i] ? strlen(values[i]) : 0);
	}
	out_raw(out, "]", 1);
}

bool pad_warns_local_network(void)
{
#ifdef __APPLE__
	return true;
#else
	return false;
#endif
}

void pad_out_local_network_warning(PadOut *out, bool search)
{
	pad_out_begin(out, "warning");
	pad_out_str(out, "code", "local_network");
	pad_out_str(out, "message", search
		? "Nothing answered. On a Mac, allow CryptoPad under System Settings \xe2\x80\xba Privacy & Security \xe2\x80\xba Local Network, then search again."
		: "Nothing answered. On a Mac, allow CryptoPad under System Settings \xe2\x80\xba Privacy & Security \xe2\x80\xba Local Network, then try again.");
}

const char *pad_out_end(PadOut *out)
{
	if(out->overflow)
	{
		static const char too_long[] = "{\"event\":\"error\",\"code\":\"internal\",\"message\":\"A line of output was too long to write.\"}";
		memcpy(out->buf, too_long, sizeof(too_long));
		out->len = sizeof(too_long) - 1;
		out->overflow = false;
		return out->buf;
	}
	// out_raw always leaves room for this
	out->buf[out->len++] = '}';
	out->buf[out->len] = '\0';
	return out->buf;
}

// ---- Values --------------------------------------------------------------------------------

static int hex_value(char c)
{
	if(c >= '0' && c <= '9')
		return c - '0';
	if(c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if(c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

bool pad_hex_decode(const char *hex, size_t hex_len, uint8_t *out, size_t out_size)
{
	if(hex_len != out_size * 2)
		return false;
	for(size_t i = 0; i < out_size; i++)
	{
		int hi = hex_value(hex[2 * i]);
		int lo = hex_value(hex[2 * i + 1]);
		if(hi < 0 || lo < 0)
			return false;
		out[i] = (uint8_t)((hi << 4) | lo);
	}
	return true;
}

void pad_hex_encode(const uint8_t *in, size_t len, char *out)
{
	static const char digits[] = "0123456789abcdef";
	for(size_t i = 0; i < len; i++)
	{
		out[2 * i] = digits[in[i] >> 4];
		out[2 * i + 1] = digits[in[i] & 0xf];
	}
	out[2 * len] = '\0';
}

bool pad_regist_key_credential(const uint8_t regist_key[CHIAKI_SESSION_AUTH_SIZE], uint64_t *credential)
{
	// The key is text: up to 8 hex digits, the rest of its 16 bytes zero (as the app reads it)
	size_t n = 0;
	while(n < CHIAKI_SESSION_AUTH_SIZE && regist_key[n])
		n++;
	if(n == 0 || n > 8)
		return false;
	uint64_t v = 0;
	for(size_t i = 0; i < n; i++)
	{
		int d = hex_value((char)regist_key[i]);
		if(d < 0)
			return false;
		v = (v << 4) | (uint64_t)d;
	}
	*credential = v;
	return true;
}

bool pad_mac_parse(const char *text, uint8_t mac[6])
{
	if(!text || strlen(text) != 17)
		return false;
	char sep = text[2];
	if(sep != ':' && sep != '-')
		return false;
	for(size_t i = 0; i < 6; i++)
	{
		const char *p = text + 3 * i;
		if(i < 5 && p[2] != sep)
			return false;
		int hi = hex_value(p[0]), lo = hex_value(p[1]);
		if(hi < 0 || lo < 0)
			return false;
		mac[i] = (uint8_t)(hi << 4 | lo);
	}
	return true;
}

void pad_mac_format(const uint8_t mac[6], char *out)
{
	static const char digits[] = "0123456789abcdef";
	for(size_t i = 0; i < 6; i++)
	{
		out[3 * i] = digits[mac[i] >> 4];
		out[3 * i + 1] = digits[mac[i] & 15];
		out[3 * i + 2] = i < 5 ? ':' : '\0';
	}
}

void pad_error_set(PadError *err, const char *code, const char *fmt, ...)
{
	if(!err)
		return;
	err->code = code;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(err->message, sizeof(err->message), fmt, ap);
	va_end(ap);
}

/** An integer from a JSON number: false when it is not one or outside min..max */
static bool json_integer(const PadJsonNode *n, double min, double max, int64_t *out)
{
	if(!n || n->type != PAD_JSON_NUMBER)
		return false;
	if(n->num < min || n->num > max)
		return false;
	int64_t v = (int64_t)n->num;
	if((double)v != n->num)
		return false;
	*out = v;
	return true;
}

/** A number, clamped to min..max and cut to an integer */
static bool json_clamped(const PadJsonNode *n, int64_t min, int64_t max, int64_t *out)
{
	if(!n || n->type != PAD_JSON_NUMBER)
		return false;
	double v = n->num;
	if(v < (double)min)
		*out = min;
	else if(v > (double)max)
		*out = max;
	else
		*out = (int64_t)v;
	return true;
}

static bool all_digits(const char *s, size_t n)
{
	if(n == 0)
		return false;
	for(size_t i = 0; i < n; i++)
	{
		if(!json_is_digit(s[i]))
			return false;
	}
	return true;
}

static int base64_value(char c)
{
	if(c >= 'A' && c <= 'Z')
		return c - 'A';
	if(c >= 'a' && c <= 'z')
		return c - 'a' + 26;
	if(c >= '0' && c <= '9')
		return c - '0' + 52;
	if(c == '+' || c == '-')
		return 62;
	if(c == '/' || c == '_')
		return 63;
	return -1;
}

/** Base64 (standard or URL alphabet, padding optional) of exactly out_size bytes */
static bool base64_exact(const char *s, size_t n, uint8_t *out, size_t out_size)
{
	while(n > 0 && s[n - 1] == '=')
		n--;
	if(n != (out_size * 8 + 5) / 6)
		return false;
	uint32_t acc = 0;
	int bits = 0;
	size_t o = 0;
	for(size_t i = 0; i < n; i++)
	{
		int v = base64_value(s[i]);
		if(v < 0)
			return false;
		acc = (acc << 6) | (uint32_t)v;
		bits += 6;
		if(bits >= 8)
		{
			bits -= 8;
			if(o >= out_size)
				return false;
			out[o++] = (uint8_t)(acc >> bits);
			acc &= (1u << bits) - 1;
		}
	}
	return o == out_size && acc == 0;
}

static bool parse_secrets_line(PadJsonDoc *doc, const char *line, size_t len, PadError *err)
{
	const char *why = NULL;
	if(!pad_json_parse(doc, line, len, &why))
	{
		pad_error_set(err, "bad_input", "The first line on stdin is not JSON: %s.", why);
		return false;
	}
	if(pad_json_root(doc)->type != PAD_JSON_OBJECT)
	{
		pad_error_set(err, "bad_input", "The first line on stdin has to be a JSON object.");
		return false;
	}
	return true;
}

/** A member with 2 * size hex digits */
static bool member_hex(const PadJsonDoc *doc, const char *key, uint8_t *out, size_t size, bool required, bool *present, PadError *err)
{
	const PadJsonNode *n = pad_json_member(doc, pad_json_root(doc), key);
	if(present)
		*present = n != NULL;
	if(!n)
	{
		if(required)
			pad_error_set(err, "bad_input", "The first line on stdin needs \"%s\" (%u hex digits).", key, (unsigned int)(size * 2));
		return !required;
	}
	// The value itself is never repeated in a message: it is a secret
	if(n->type != PAD_JSON_STRING || !pad_hex_decode(n->str, n->str_len, out, size))
	{
		pad_error_set(err, "bad_input", "\"%s\" on stdin has to be %u hex digits.", key, (unsigned int)(size * 2));
		return false;
	}
	return true;
}

bool pad_parse_register_input(const char *line, size_t len, PadRegisterInput *in, PadError *err)
{
	PadJsonDoc doc;
	memset(in, 0, sizeof(*in));
	if(!parse_secrets_line(&doc, line, len, err))
		return false;
	const PadJsonNode *root = pad_json_root(&doc);

	const PadJsonNode *pin = pad_json_member(&doc, root, "pin");
	int64_t pin_value = -1;
	if(pin && pin->type == PAD_JSON_STRING && pin->str_len == 8 && all_digits(pin->str, pin->str_len))
		pin_value = strtol(pin->str, NULL, 10);
	else if(pin && pin->type == PAD_JSON_NUMBER)
	{
		if(!json_integer(pin, 0, 99999999, &pin_value))
			pin_value = -1;
	}
	if(pin_value < 0)
	{
		pad_error_set(err, "bad_input", "The first line on stdin needs \"pin\": the 8 digits the console shows.");
		return false;
	}
	in->pin = (uint32_t)pin_value;

	const PadJsonNode *account = pad_json_member(&doc, root, "account_id");
	if(!account || account->type != PAD_JSON_STRING
		|| !base64_exact(account->str, account->str_len, in->account_id, sizeof(in->account_id)))
	{
		pad_error_set(err, "bad_input", "The first line on stdin needs \"account_id\": the 8 bytes of the PSN account id in base64.");
		return false;
	}
	return true;
}

bool pad_parse_wake_input(const char *line, size_t len, PadWakeInput *in, PadError *err)
{
	PadJsonDoc doc;
	memset(in, 0, sizeof(*in));
	if(!parse_secrets_line(&doc, line, len, err))
		return false;
	if(!member_hex(&doc, "regist_key", in->regist_key, sizeof(in->regist_key), true, NULL, err))
		return false;
	if(!pad_regist_key_credential(in->regist_key, &in->credential))
	{
		pad_error_set(err, "bad_input", "\"regist_key\" on stdin is not a registration key of a console (register it again).");
		return false;
	}
	return true;
}

bool pad_parse_play_input(const char *line, size_t len, PadPlayInput *in, PadError *err)
{
	PadJsonDoc doc;
	memset(in, 0, sizeof(*in));
	if(!parse_secrets_line(&doc, line, len, err))
		return false;
	if(!member_hex(&doc, "regist_key", in->regist_key, sizeof(in->regist_key), true, NULL, err))
		return false;
	if(!member_hex(&doc, "rp_key", in->rp_key, sizeof(in->rp_key), true, NULL, err))
		return false;
	// What register printed besides: not needed to play in the same network, checked when given
	if(!member_hex(&doc, "server_mac", in->server_mac, sizeof(in->server_mac), false, &in->have_server_mac, err))
		return false;
	const PadJsonNode *type = pad_json_member(&doc, pad_json_root(&doc), "rp_key_type");
	if(type)
	{
		int64_t v;
		if(!json_integer(type, 0, 4294967295.0, &v))
		{
			pad_error_set(err, "bad_input", "\"rp_key_type\" on stdin has to be a whole number.");
			return false;
		}
		in->have_rp_key_type = true;
		in->rp_key_type = (uint32_t)v;
	}
	return true;
}

bool pad_parse_pin_input(const char *line, size_t len, PadPinInput *in, PadError *err)
{
	PadJsonDoc doc;
	memset(in, 0, sizeof(*in));
	const char *why = NULL;
	if(!pad_json_parse(&doc, line, len, &why))
	{
		pad_error_set(err, "bad_input", "The line with the PIN is not JSON: %s.", why);
		return false;
	}
	const PadJsonNode *root = pad_json_root(&doc);
	if(root->type != PAD_JSON_OBJECT)
	{
		pad_error_set(err, "bad_input", "The line with the PIN has to be a JSON object.");
		return false;
	}
	const PadJsonNode *cmd = pad_json_member(&doc, root, "cmd");
	if(cmd && cmd->type == PAD_JSON_STRING && strcmp(cmd->str, "stop") == 0)
	{
		in->stop = true;
		return true;
	}
	// As the game computer shows it, also with spaces ("1234 5678"); a number has lost its
	// leading zeros, which are put back
	const PadJsonNode *pin = pad_json_member(&doc, root, "pin");
	size_t digits = 0;
	bool ok = false;
	if(pin && pin->type == PAD_JSON_STRING)
	{
		ok = true;
		for(size_t i = 0; i < pin->str_len && ok; i++)
		{
			char c = pin->str[i];
			if(c == ' ' || c == '-')
				continue;
			if(!json_is_digit(c) || digits >= 8)
				ok = false;
			else
				in->pin[digits++] = c;
		}
		ok = ok && digits == 8;
	}
	else if(pin && pin->type == PAD_JSON_NUMBER)
	{
		int64_t v;
		if(json_integer(pin, 0, 99999999, &v))
		{
			snprintf(in->pin, sizeof(in->pin), "%08lld", (long long)v);
			ok = true;
		}
	}
	if(!ok)
	{
		memset(in, 0, sizeof(*in));
		pad_error_set(err, "bad_input", "The line on stdin needs \"pin\": the 8 digits the game computer shows.");
		return false;
	}
	in->pin[8] = '\0';
	return true;
}

bool pad_parse_gc_play_input(const char *line, size_t len, PadGcPlayInput *in, PadError *err)
{
	PadJsonDoc doc;
	memset(in, 0, sizeof(*in));
	if(!parse_secrets_line(&doc, line, len, err))
		return false;
	if(!member_hex(&doc, "app_id", in->app_id, sizeof(in->app_id), true, NULL, err)
		|| !member_hex(&doc, "pair_key", in->pair_key, sizeof(in->pair_key), true, NULL, err)
		|| !member_hex(&doc, "id", in->id, sizeof(in->id), false, &in->have_id, err))
	{
		memset(in, 0, sizeof(*in));
		return false;
	}
	return true;
}

// ---- Command line --------------------------------------------------------------------------

static bool parse_uint(const char *s, unsigned int max, unsigned int *out)
{
	size_t n = strlen(s);
	if(n == 0 || n > 9 || !all_digits(s, n))
		return false;
	unsigned long v = strtoul(s, NULL, 10);
	if(v > max)
		return false;
	*out = (unsigned int)v;
	return true;
}

static const char *command_name(PadCommand cmd)
{
	switch(cmd)
	{
		case PAD_CMD_DISCOVER: return "discover";
		case PAD_CMD_REGISTER: return "register";
		case PAD_CMD_PAIR: return "pair";
		case PAD_CMD_WAKE: return "wake";
		case PAD_CMD_PLAY: return "play";
		default: return "this command";
	}
}

bool pad_args_parse(int argc, char **argv, PadArgs *args, PadError *err)
{
	memset(args, 0, sizeof(*args));
	args->timeout_ms = PAD_DISCOVER_TIMEOUT_DEFAULT_MS;
	args->retry_seconds = PAD_RETRY_SECONDS_DEFAULT;
	args->port = PAD_GC_PORT_DEFAULT;
	if(argc < 2 || !argv[1])
	{
		pad_error_set(err, "bad_arguments", "No command given: discover, register, pair, wake or play.");
		return false;
	}
	const char *c = argv[1];
	if(strcmp(c, "discover") == 0)
		args->cmd = PAD_CMD_DISCOVER;
	else if(strcmp(c, "register") == 0)
		args->cmd = PAD_CMD_REGISTER;
	else if(strcmp(c, "pair") == 0)
		args->cmd = PAD_CMD_PAIR;
	else if(strcmp(c, "wake") == 0)
		args->cmd = PAD_CMD_WAKE;
	else if(strcmp(c, "play") == 0)
		args->cmd = PAD_CMD_PLAY;
	else if(strcmp(c, "--version") == 0 || strcmp(c, "version") == 0)
		args->cmd = PAD_CMD_VERSION;
	else if(strcmp(c, "--help") == 0 || strcmp(c, "-h") == 0 || strcmp(c, "help") == 0)
		args->cmd = PAD_CMD_HELP;
	else
	{
		pad_error_set(err, "bad_arguments", "Unknown command \"%.40s\": discover, register, pair, wake or play.", c);
		return false;
	}
	if(args->cmd == PAD_CMD_VERSION || args->cmd == PAD_CMD_HELP)
	{
		if(argc > 2)
		{
			pad_error_set(err, "bad_arguments", "\"%s\" takes no options.", c);
			return false;
		}
		return true;
	}

	const char *cmd_name = command_name(args->cmd);
	for(int i = 2; i < argc; i++)
	{
		const char *a = argv[i];
		if(strncmp(a, "--", 2) != 0)
		{
			pad_error_set(err, "bad_arguments", "Unexpected argument \"%.40s\".", a);
			return false;
		}
		char name[32];
		const char *value = NULL;
		const char *eq = strchr(a, '=');
		size_t name_len = eq ? (size_t)(eq - a - 2) : strlen(a + 2);
		if(name_len == 0 || name_len >= sizeof(name))
		{
			pad_error_set(err, "bad_arguments", "Unknown option \"%.40s\".", a);
			return false;
		}
		memcpy(name, a + 2, name_len);
		name[name_len] = '\0';
		if(eq)
			value = eq + 1;

		bool takes_value = strcmp(name, "host") == 0 || strcmp(name, "target") == 0
			|| strcmp(name, "timeout-ms") == 0 || strcmp(name, "retry-seconds") == 0
			|| strcmp(name, "port") == 0 || strcmp(name, "app-id") == 0 || strcmp(name, "mac") == 0;
		bool is_flag = strcmp(name, "dualsense") == 0 || strcmp(name, "verbose") == 0;
		if(!takes_value && !is_flag)
		{
			pad_error_set(err, "bad_arguments", "Unknown option \"--%s\".", name);
			return false;
		}
		if(is_flag && value)
		{
			pad_error_set(err, "bad_arguments", "\"--%s\" takes no value.", name);
			return false;
		}
		if(takes_value && !value)
		{
			if(i + 1 >= argc)
			{
				pad_error_set(err, "bad_arguments", "\"--%s\" needs a value.", name);
				return false;
			}
			value = argv[++i];
		}

		bool allowed;
		if(strcmp(name, "host") == 0 || strcmp(name, "verbose") == 0)
			allowed = true;
		else if(strcmp(name, "target") == 0)
			allowed = args->cmd != PAD_CMD_DISCOVER;
		else if(strcmp(name, "timeout-ms") == 0)
			allowed = args->cmd == PAD_CMD_DISCOVER;
		else if(strcmp(name, "port") == 0)
			allowed = args->cmd == PAD_CMD_DISCOVER || args->cmd == PAD_CMD_PAIR || args->cmd == PAD_CMD_PLAY;
		else if(strcmp(name, "app-id") == 0)
			allowed = args->cmd == PAD_CMD_PAIR;
		else if(strcmp(name, "mac") == 0)
			allowed = args->cmd == PAD_CMD_WAKE;
		else // retry-seconds, dualsense
			allowed = args->cmd == PAD_CMD_PLAY;
		if(!allowed)
		{
			pad_error_set(err, "bad_arguments", "\"--%s\" is not an option of %s.", name, cmd_name);
			return false;
		}

		if(strcmp(name, "host") == 0)
		{
			size_t n = strlen(value);
			bool ok = n > 0 && n < 256;
			for(size_t k = 0; ok && k < n; k++)
			{
				if((unsigned char)value[k] <= 0x20 || value[k] == 0x7f)
					ok = false;
			}
			if(!ok)
			{
				pad_error_set(err, "bad_arguments", "\"--host\" has to be an address such as 192.168.1.20.");
				return false;
			}
			args->host = value;
		}
		else if(strcmp(name, "target") == 0)
		{
			args->ps5 = false;
			args->gc = false;
			if(strcmp(value, "ps5") == 0)
				args->ps5 = true;
			else if(strcmp(value, "gc") == 0)
				args->gc = true;
			else if(strcmp(value, "ps4") != 0)
			{
				pad_error_set(err, "bad_arguments", "\"--target\" has to be ps5, ps4 or gc (a game computer).");
				return false;
			}
			args->target_set = true;
		}
		else if(strcmp(name, "port") == 0)
		{
			unsigned int port;
			if(!parse_uint(value, 65535, &port) || port == 0)
			{
				pad_error_set(err, "bad_arguments", "\"--port\" has to be a port from 1 to 65535.");
				return false;
			}
			args->port = (uint16_t)port;
			args->port_set = true;
		}
		else if(strcmp(name, "app-id") == 0)
		{
			if(!pad_hex_decode(value, strlen(value), args->app_id, sizeof(args->app_id)))
			{
				pad_error_set(err, "bad_arguments", "\"--app-id\" has to be %u hex digits, the app_id that pair printed.",
					(unsigned int)(2 * sizeof(args->app_id)));
				return false;
			}
			args->app_id_set = true;
		}
		else if(strcmp(name, "mac") == 0)
		{
			uint8_t mac[6];
			if(!pad_mac_parse(value, mac))
			{
				pad_error_set(err, "bad_arguments", "\"--mac\" has to be a network adapter's address such as aa:bb:cc:dd:ee:ff.");
				return false;
			}
			if(args->mac_count >= PAD_MACS_MAX)
			{
				pad_error_set(err, "bad_arguments", "At most %u \"--mac\".", (unsigned int)PAD_MACS_MAX);
				return false;
			}
			args->macs[args->mac_count++] = value;
		}
		else if(strcmp(name, "timeout-ms") == 0)
		{
			if(!parse_uint(value, 600000, &args->timeout_ms) || args->timeout_ms == 0)
			{
				pad_error_set(err, "bad_arguments", "\"--timeout-ms\" has to be a number of milliseconds from 1 to 600000.");
				return false;
			}
		}
		else if(strcmp(name, "retry-seconds") == 0)
		{
			if(!parse_uint(value, 600, &args->retry_seconds))
			{
				pad_error_set(err, "bad_arguments", "\"--retry-seconds\" has to be a number of seconds from 0 to 600.");
				return false;
			}
		}
		else if(strcmp(name, "dualsense") == 0)
			args->dualsense = true;
		else if(strcmp(name, "verbose") == 0)
			args->verbose = true;
	}

	if(args->cmd == PAD_CMD_PAIR)
	{
		// Only a game computer pairs; a console registers
		if(args->target_set && !args->gc)
		{
			pad_error_set(err, "bad_arguments", "pair is for a game computer; a PS5 or PS4 registers (register).");
			return false;
		}
		args->target_set = true;
		args->gc = true;
	}
	if(args->cmd != PAD_CMD_DISCOVER)
	{
		if(!args->host)
		{
			pad_error_set(err, "bad_arguments", "%s needs --host, the address of the console or game computer.", cmd_name);
			return false;
		}
		if(!args->target_set)
		{
			pad_error_set(err, "bad_arguments", "%s needs --target ps5, ps4 or gc.", cmd_name);
			return false;
		}
	}
	if(args->cmd == PAD_CMD_REGISTER && args->gc)
	{
		pad_error_set(err, "bad_arguments", "A game computer is paired, not registered: pair --host IP.");
		return false;
	}
	if(args->cmd == PAD_CMD_WAKE && args->gc && args->mac_count == 0)
	{
		pad_error_set(err, "bad_arguments", "wake --target gc needs --mac: the adapters that discover listed under \"wake\".");
		return false;
	}
	if(args->mac_count && !args->gc)
	{
		pad_error_set(err, "bad_arguments", "\"--mac\" is for a game computer (--target gc).");
		return false;
	}
	if(args->port_set && args->cmd == PAD_CMD_PLAY && !args->gc)
	{
		pad_error_set(err, "bad_arguments", "\"--port\" is for a game computer (--target gc).");
		return false;
	}
	return true;
}

// ---- Controller lines ----------------------------------------------------------------------

void pad_input_init(PadInputState *s, bool ps5)
{
	memset(s, 0, sizeof(*s));
	chiaki_controller_state_set_idle(&s->state);
	for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
		s->finger[i] = -1;
	s->touch_max_x = ps5 ? PAD_PS5_TOUCH_MAX_X : PAD_PS4_TOUCH_MAX_X;
	s->touch_max_y = ps5 ? PAD_PS5_TOUCH_MAX_Y : PAD_PS4_TOUCH_MAX_Y;
}

static bool apply_touches(PadInputState *s, const PadJsonDoc *doc, const PadJsonNode *touch, PadError *err)
{
	int64_t ids[CHIAKI_CONTROLLER_TOUCHES_MAX];
	uint16_t xs[CHIAKI_CONTROLLER_TOUCHES_MAX];
	uint16_t ys[CHIAKI_CONTROLLER_TOUCHES_MAX];
	size_t count = 0;
	if(touch->type != PAD_JSON_NULL)
	{
		if(touch->type != PAD_JSON_ARRAY)
		{
			pad_error_set(err, "bad_input", "\"touch\" has to be a list of fingers.");
			return false;
		}
		int index = 0;
		for(const PadJsonNode *f = pad_json_first(doc, touch); f; f = pad_json_next(doc, f), index++)
		{
			if(f->type != PAD_JSON_OBJECT)
			{
				pad_error_set(err, "bad_input", "Each finger in \"touch\" has to be an object with x and y.");
				return false;
			}
			int64_t id = index, x, y;
			const PadJsonNode *idn = pad_json_member(doc, f, "id");
			if(idn && !json_integer(idn, 0, 2147483647.0, &id))
			{
				pad_error_set(err, "bad_input", "A finger's \"id\" has to be a whole number from 0.");
				return false;
			}
			if(!json_clamped(pad_json_member(doc, f, "x"), 0, s->touch_max_x, &x)
				|| !json_clamped(pad_json_member(doc, f, "y"), 0, s->touch_max_y, &y))
			{
				pad_error_set(err, "bad_input", "Each finger in \"touch\" needs \"x\" and \"y\" as numbers.");
				return false;
			}
			bool seen = false;
			for(size_t k = 0; k < count; k++)
			{
				if(ids[k] == id)
					seen = true;
			}
			// The touchpad tells two fingers apart; a third is left out, as the console would
			if(seen || count >= CHIAKI_CONTROLLER_TOUCHES_MAX)
				continue;
			ids[count] = id;
			xs[count] = (uint16_t)x;
			ys[count] = (uint16_t)y;
			count++;
		}
	}

	// Fingers that are gone are lifted first
	for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
	{
		if(s->finger[i] < 0)
			continue;
		bool still = false;
		for(size_t k = 0; k < count; k++)
		{
			if(ids[k] == s->finger[i])
				still = true;
		}
		if(!still)
		{
			chiaki_controller_state_stop_touch(&s->state, (uint8_t)s->state.touches[i].id);
			s->finger[i] = -1;
		}
	}
	// Then the others move, or are put down
	for(size_t k = 0; k < count; k++)
	{
		size_t slot = CHIAKI_CONTROLLER_TOUCHES_MAX;
		for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
		{
			if(s->finger[i] == ids[k])
				slot = i;
		}
		if(slot < CHIAKI_CONTROLLER_TOUCHES_MAX)
		{
			s->state.touches[slot].x = xs[k];
			s->state.touches[slot].y = ys[k];
			continue;
		}
		int8_t tid = chiaki_controller_state_start_touch(&s->state, xs[k], ys[k]);
		if(tid < 0)
			continue;
		for(size_t i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX; i++)
		{
			if(s->state.touches[i].id == tid)
				s->finger[i] = ids[k];
		}
	}
	return true;
}

bool pad_input_apply_line(PadInputState *s, const char *line, size_t len, PadLineResult *res, PadError *err)
{
	PadJsonDoc doc;
	const char *why = NULL;
	memset(res, 0, sizeof(*res));
	res->kind = PAD_LINE_STATE;
	if(!pad_json_parse(&doc, line, len, &why))
	{
		pad_error_set(err, "bad_input", "A line on stdin is not JSON: %s.", why);
		return false;
	}
	const PadJsonNode *root = pad_json_root(&doc);
	if(root->type != PAD_JSON_OBJECT)
	{
		pad_error_set(err, "bad_input", "A line on stdin has to be a JSON object.");
		return false;
	}

	const PadJsonNode *cmd = pad_json_member(&doc, root, "cmd");
	if(cmd)
	{
		if(cmd->type == PAD_JSON_STRING && strcmp(cmd->str, "stop") == 0)
			res->kind = PAD_LINE_STOP;
		else if(cmd->type == PAD_JSON_STRING && strcmp(cmd->str, "standby") == 0)
			res->kind = PAD_LINE_STANDBY;
		else if(cmd->type == PAD_JSON_STRING && strcmp(cmd->str, "take_over") == 0)
			res->kind = PAD_LINE_TAKE_OVER;
		else
		{
			pad_error_set(err, "bad_input", "\"cmd\" has to be \"stop\", \"standby\" or \"take_over\".");
			return false;
		}
		return true;
	}

	const PadJsonNode *pin = pad_json_member(&doc, root, "login_pin");
	if(pin)
	{
		if(pin->type != PAD_JSON_STRING || pin->str_len >= sizeof(res->login_pin) || !all_digits(pin->str, pin->str_len))
		{
			pad_error_set(err, "bad_input", "\"login_pin\" has to be the console's passcode as a string of digits.");
			return false;
		}
		res->kind = PAD_LINE_LOGIN_PIN;
		memcpy(res->login_pin, pin->str, pin->str_len);
		res->login_pin_len = pin->str_len;
		return true;
	}

	// The state: what the line leaves out stays as it was. Worked out on a copy, so that a
	// line with a mistake in it changes nothing.
	PadInputState next = *s;
	static const struct
	{
		const char *key;
		int64_t min, max;
	} axes[] = {
		{ "l2", 0, 255 },
		{ "r2", 0, 255 },
		{ "lx", -32768, 32767 },
		{ "ly", -32768, 32767 },
		{ "rx", -32768, 32767 },
		{ "ry", -32768, 32767 },
	};
	const PadJsonNode *buttons = pad_json_member(&doc, root, "buttons");
	if(buttons)
	{
		int64_t v;
		if(!json_integer(buttons, 0, 4294967295.0, &v))
		{
			pad_error_set(err, "bad_input", "\"buttons\" has to be a whole number (a bit for each button).");
			return false;
		}
		next.state.buttons = (uint32_t)v & PAD_BUTTONS_MASK;
	}
	for(size_t i = 0; i < sizeof(axes) / sizeof(axes[0]); i++)
	{
		const PadJsonNode *n = pad_json_member(&doc, root, axes[i].key);
		if(!n)
			continue;
		int64_t v;
		if(!json_clamped(n, axes[i].min, axes[i].max, &v))
		{
			pad_error_set(err, "bad_input", "\"%s\" has to be a number.", axes[i].key);
			return false;
		}
		switch(i)
		{
			case 0: next.state.l2_state = (uint8_t)v; break;
			case 1: next.state.r2_state = (uint8_t)v; break;
			case 2: next.state.left_x = (int16_t)v; break;
			case 3: next.state.left_y = (int16_t)v; break;
			case 4: next.state.right_x = (int16_t)v; break;
			default: next.state.right_y = (int16_t)v; break;
		}
	}
	const PadJsonNode *touch = pad_json_member(&doc, root, "touch");
	if(touch && !apply_touches(&next, &doc, touch, err))
		return false;
	*s = next;
	return true;
}

void pad_filter_init(PadFilter *f)
{
	memset(f, 0, sizeof(*f));
}

bool pad_filter_changed(PadFilter *f, const ChiakiControllerState *now)
{
	ChiakiControllerState copy = *now;
	if(f->have_last && chiaki_controller_state_equals(&f->last, &copy))
		return false;
	f->last = copy;
	f->have_last = true;
	return true;
}

// ---- What the console sends back -----------------------------------------------------------

const char *pad_quit_code(ChiakiQuitReason reason)
{
	switch(reason)
	{
		case CHIAKI_QUIT_REASON_STOPPED: return "stopped";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_UNKNOWN: return "session_request_failed";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_CONNECTION_REFUSED: return "connection_refused";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE: return "in_use";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_CRASH: return "remote_play_crashed";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH: return "version_mismatch";
		case CHIAKI_QUIT_REASON_CTRL_UNKNOWN: return "ctrl_failed";
		case CHIAKI_QUIT_REASON_CTRL_CONNECT_FAILED: return "connect_failed";
		case CHIAKI_QUIT_REASON_CTRL_CONNECTION_REFUSED: return "ctrl_refused";
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN: return "connection_lost";
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_DISCONNECTED: return "console_disconnected";
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN: return "console_shutdown";
		case CHIAKI_QUIT_REASON_PSN_REGIST_FAILED: return "regist_failed";
		case CHIAKI_QUIT_REASON_NONE:
		default:
			return "unknown";
	}
}

const char *pad_quit_text(ChiakiQuitReason reason)
{
	switch(reason)
	{
		case CHIAKI_QUIT_REASON_STOPPED:
			return "The session was stopped.";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_UNKNOWN:
			return "The console did not answer the session request. Check its address, that it is on or in rest mode, and that Remote Play is on in its settings.";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_CONNECTION_REFUSED:
			return "The console refused the connection. Check that Remote Play is turned on in its settings.";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_IN_USE:
			return "Another device is already using Remote Play on this console.";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_CRASH:
			return "Remote Play stopped working on the console. Restart the console, then try again.";
		case CHIAKI_QUIT_REASON_SESSION_REQUEST_RP_VERSION_MISMATCH:
			return "The console speaks another version of Remote Play. Check that --target is right for it.";
		case CHIAKI_QUIT_REASON_CTRL_UNKNOWN:
			return "The connection to the console failed.";
		case CHIAKI_QUIT_REASON_CTRL_CONNECT_FAILED:
			return "Could not reach the console. Check its address, and that it is on or in rest mode in this network.";
		case CHIAKI_QUIT_REASON_CTRL_CONNECTION_REFUSED:
			return "The console refused this computer. Register it again.";
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_UNKNOWN:
			return "The connection to the console was lost.";
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_DISCONNECTED:
			return "The console ended the session.";
		case CHIAKI_QUIT_REASON_STREAM_CONNECTION_REMOTE_SHUTDOWN:
			return "The console went to rest mode or was turned off.";
		case CHIAKI_QUIT_REASON_PSN_REGIST_FAILED:
			return "The console did not accept the registration.";
		case CHIAKI_QUIT_REASON_NONE:
		default:
			return "The session ended.";
	}
}

const char *pad_intensity_name(ChiakiDualSenseEffectIntensity intensity)
{
	switch(intensity)
	{
		case Off: return "off";
		case Weak: return "weak";
		case Medium: return "medium";
		case Strong: return "strong";
		default: return "unknown";
	}
}

void pad_haptics_init(PadHaptics *h)
{
	memset(h, 0, sizeof(*h));
}

bool pad_haptics_frame(PadHaptics *h, const uint8_t *buf, size_t size, uint64_t now_ms)
{
	const size_t sample = 2 * sizeof(int16_t); // stereo, 16 bit, little endian
	if(size < sample || size % sample != 0)
		return false;
	size_t count = size / sample;
	uint64_t sum[2] = { 0, 0 };
	for(size_t i = 0; i < count; i++)
	{
		for(int ch = 0; ch < 2; ch++)
		{
			const uint8_t *p = buf + i * sample + ch * 2;
			int32_t v = (int16_t)(uint16_t)(p[0] | (p[1] << 8));
			sum[ch] += (uint64_t)(v < 0 ? -v : v) * 2;
		}
	}
	uint8_t strength[2];
	for(int ch = 0; ch < 2; ch++)
	{
		uint64_t v = sum[ch] / count;
		if(v <= 100) // the app's HAPTIC_RUMBLE_MIN_STRENGTH: noise, not a vibration
			v = 0;
		if(v > 0xffff)
			v = 0xffff;
		strength[ch] = (uint8_t)(v >> 8);
		if(v && !strength[ch])
			strength[ch] = 1;
	}
	bool changed = strength[0] != h->left || strength[1] != h->right;
	bool again = (strength[0] || strength[1]) && now_ms - h->last_ms >= PAD_HAPTICS_REPEAT_MS;
	if(!changed && !again)
		return false;
	h->left = strength[0];
	h->right = strength[1];
	h->last_ms = now_ms;
	h->sent = true;
	return true;
}
