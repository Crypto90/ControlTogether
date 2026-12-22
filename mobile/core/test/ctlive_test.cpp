// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live (ctlive.h) against an RTMP and an RTMPS server in the test (loopback): the handshake,
// the commands in their order, the metadata, the AVC and AAC headers, the pictures and the sound
// with their timestamps, a lost connection made again, an upload that cannot keep up (pictures wait
// for the next key frame), saying goodbye, a refused stream key that never shows in the words, a
// certificate that does not fit, a server that is not there; several places at once with a wide and an
// upright picture (joining, leaving, another key, one refused, one that is slow, a picture the device
// cannot make); the mix of the stream's sound; the sessions' taps; the room list's Twitch logins; the QR code.

#include "ctlive.h"
#include "ctlive_internal.h"

#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static int failures = 0;
#define CHECK(x) do { if(!(x)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

static const char *kKey = "live_831946_SeCrEtStReAmKeY";

using Clock = std::chrono::steady_clock;

static int64_t NowMs()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

static bool WaitFor(const std::function<bool()> &f, int ms)
{
	const int64_t until = NowMs() + ms;
	while(NowMs() < until)
	{
		if(f())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return f();
}

static bool Has(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

// Everything the engine said in words: the key must never be in it
static std::vector<std::string> said;

static std::string Stats()
{
	std::vector<char> buf(ct_live_stats_json(nullptr, 0) + 1024);
	ct_live_stats_json(buf.data(), buf.size());
	said.push_back(buf.data());
	return buf.data();
}

/** A field of the numbers: the text of a string, or the number as written. */
static std::string Field(const std::string &json, const char *name)
{
	const std::string k = std::string("\"") + name + "\":";
	size_t at = json.find(k);
	if(at == std::string::npos)
		return "?";
	at += k.size();
	if(json[at] == '"')
	{
		std::string out;
		for(size_t i = at + 1; i < json.size() && json[i] != '"'; i++)
		{
			if(json[i] == '\\' && i + 1 < json.size())
				i++;
			out += json[i];
		}
		return out;
	}
	size_t end = json.find_first_of(",}", at);
	return json.substr(at, end - at);
}

static long Number(const std::string &json, const char *name) { return std::atol(Field(json, name).c_str()); }

/** One place's numbers; empty if it is not there. */
static std::string Place(const std::string &json, const std::string &id)
{
	const size_t places = json.find("\"places\":");
	const size_t at = places == std::string::npos ? places : json.find("\"" + id + "\":{", places);
	return at == std::string::npos ? std::string() : json.substr(at, json.find('}', at) + 1 - at);
}

/** What a place does now ("?": it is not there). */
static std::string Of(const std::string &id) { return Field(Place(Stats(), id), "state"); }

// ------------------------------------------------------------------ synthetic H.264 and AAC

static std::vector<uint8_t> Cat(std::initializer_list<std::vector<uint8_t>> parts)
{
	std::vector<uint8_t> out;
	for(const auto &p : parts)
		out.insert(out.end(), p.begin(), p.end());
	return out;
}

static const std::vector<uint8_t> kSps1 = {0, 0, 0, 1, 0x67, 0x64, 0x00, 0x1f, 0xac, 0xd9, 0x40, 0x50, 0x05, 0xbb, 0x01, 0x10};
static const std::vector<uint8_t> kSps2 = {0, 0, 0, 1, 0x67, 0x4d, 0x40, 0x28, 0x95, 0xa0, 0x1e, 0x00, 0x89, 0xf9, 0x50};
static const std::vector<uint8_t> kPps = {0, 0, 1, 0x68, 0xeb, 0xe3, 0xcb, 0x22, 0xc0};
static const std::vector<uint8_t> kAud = {0, 0, 0, 1, 0x09, 0xf0};

/** A picture's slice carrying its number (never two zero bytes in a row). */
static std::vector<uint8_t> Slice(bool key, uint32_t id, size_t size)
{
	std::vector<uint8_t> o = {0, 0, 0, 1, static_cast<uint8_t>(key ? 0x65 : 0x41)};
	o.push_back(static_cast<uint8_t>(0x80 | ((id >> 21) & 0x7f)));
	o.push_back(static_cast<uint8_t>(0x80 | ((id >> 14) & 0x7f)));
	o.push_back(static_cast<uint8_t>(0x80 | ((id >> 7) & 0x7f)));
	o.push_back(static_cast<uint8_t>(0x80 | (id & 0x7f)));
	for(size_t i = 0; i < size; i++)
		o.push_back(static_cast<uint8_t>((i * 7 + id) | 1));
	return o;
}

static std::vector<uint8_t> Aac(uint32_t id)
{
	std::vector<uint8_t> o = {0x21, 0x1c, static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id)};
	for(int i = 0; i < 40; i++)
		o.push_back(static_cast<uint8_t>(i * 3 + 1));
	return o;
}

/** Without its start code. */
static std::vector<uint8_t> Bare(const std::vector<uint8_t> &nal)
{
	size_t at = nal[2] == 1 ? 3 : 4;
	return std::vector<uint8_t>(nal.begin() + static_cast<std::ptrdiff_t>(at), nal.end());
}

// ------------------------------------------------------------------ the test's RTMP(S) server

static void Be(std::vector<uint8_t> &o, uint32_t v, int bytes)
{
	for(int i = bytes - 1; i >= 0; i--)
		o.push_back(static_cast<uint8_t>(v >> (i * 8)));
}

static uint32_t ReadBe(const uint8_t *p, int bytes)
{
	uint32_t v = 0;
	for(int i = 0; i < bytes; i++)
		v = (v << 8) | p[i];
	return v;
}

static void AmfStr(std::vector<uint8_t> &o, const std::string &s)
{
	o.push_back(0x02);
	Be(o, static_cast<uint32_t>(s.size()), 2);
	o.insert(o.end(), s.begin(), s.end());
}

static void AmfNum(std::vector<uint8_t> &o, double d)
{
	o.push_back(0x00);
	uint64_t bits;
	std::memcpy(&bits, &d, 8);
	for(int i = 7; i >= 0; i--)
		o.push_back(static_cast<uint8_t>(bits >> (i * 8)));
}

static void AmfKey(std::vector<uint8_t> &o, const std::string &k)
{
	Be(o, static_cast<uint32_t>(k.size()), 2);
	o.insert(o.end(), k.begin(), k.end());
}

static void AmfEnd(std::vector<uint8_t> &o)
{
	o.push_back(0);
	o.push_back(0);
	o.push_back(9);
}

struct Amf
{
	std::vector<std::string> strings;
	std::vector<double> numbers;
	std::map<std::string, std::string> props;
};

static bool AmfValue(const uint8_t *&p, const uint8_t *end, Amf &out, const std::string &key)
{
	if(p >= end)
		return false;
	const uint8_t type = *p++;
	auto put = [&](const std::string &v) {
		if(key.empty())
			out.strings.push_back(v);
		else
			out.props[key] = v;
	};
	switch(type)
	{
		case 0x00: {
			if(end - p < 8)
				return false;
			uint64_t bits = 0;
			for(int i = 0; i < 8; i++)
				bits = (bits << 8) | p[i];
			p += 8;
			double d;
			std::memcpy(&d, &bits, 8);
			if(key.empty())
				out.numbers.push_back(d);
			else
			{
				char buf[64];
				std::snprintf(buf, sizeof(buf), "%g", d);
				out.props[key] = buf;
			}
			return true;
		}
		case 0x01:
			if(p >= end)
				return false;
			put(*p++ ? "true" : "false");
			return true;
		case 0x02:
		case 0x0c: {
			const int lb = type == 0x02 ? 2 : 4;
			if(end - p < lb)
				return false;
			const uint32_t n = ReadBe(p, lb);
			p += lb;
			if(static_cast<uint32_t>(end - p) < n)
				return false;
			put(std::string(reinterpret_cast<const char *>(p), n));
			p += n;
			return true;
		}
		case 0x03:
		case 0x08: {
			if(type == 0x08)
			{
				if(end - p < 4)
					return false;
				p += 4;
			}
			for(;;)
			{
				if(end - p < 3)
					return false;
				const uint32_t n = ReadBe(p, 2);
				if(n == 0 && p[2] == 9)
				{
					p += 3;
					return true;
				}
				p += 2;
				if(static_cast<uint32_t>(end - p) < n)
					return false;
				const std::string k(reinterpret_cast<const char *>(p), n);
				p += n;
				if(!AmfValue(p, end, out, k))
					return false;
			}
		}
		case 0x05:
		case 0x06:
			return true;
		default:
			return false;
	}
}

static Amf ParseAmf(const std::vector<uint8_t> &body)
{
	Amf a;
	const uint8_t *p = body.data();
	const uint8_t *end = p + body.size();
	while(p < end && AmfValue(p, end, a, std::string()))
		;
	return a;
}

struct Msg
{
	uint8_t type = 0;
	uint32_t ts = 0;
	uint32_t stream = 0;
	std::vector<uint8_t> body;
};

struct Cmd
{
	std::string name;
	double txn = 0;
	uint32_t stream = 0;
	Amf amf;
};

/** What the server saw of one connection. */
struct ConnLog
{
	int64_t accepted_ms = 0;
	int64_t closed_ms = 0;
	bool tls_failed = false;
	bool c2_matches = false;
	std::vector<Cmd> commands;
	std::vector<Msg> media; // sound (8) and pictures (9) in the order they came
	Amf meta;
	uint32_t meta_stream = 0;
	bool pong_ok = false;
	bool acked = false;
	uint32_t peer_window = 0;
	uint32_t client_chunk = 0;
	bool closed = false;
	bool broken = false; // not closed by the app but broken off (a reset)
	bool published = false;

	bool HasCommand(const std::string &name) const
	{
		for(const Cmd &c : commands)
			if(c.name == name)
				return true;
		return false;
	}
	size_t Pictures(bool headers = false) const
	{
		size_t n = 0;
		for(const Msg &m : media)
			if(m.type == 9 && m.body.size() > 1 && (headers || m.body[1] == 1))
				n++;
		return n;
	}
	size_t Sounds() const
	{
		size_t n = 0;
		for(const Msg &m : media)
			if(m.type == 8 && m.body.size() > 1 && m.body[1] == 1)
				n++;
		return n;
	}
};

class Server
{
	public:
		std::atomic<bool> quit{false};
		std::atomic<bool> pause{false};
		/** Closes the first connection after this many pictures (not headers). */
		int drop_after = -1;
		/** Answers publish with an error in these words. */
		std::string reject;
		int port = 0;
		std::mutex mutex;
		std::vector<std::shared_ptr<ConnLog>> conns;

		Server(SSL_CTX *tls_ctx, int rcvbuf = 0) : ctx(tls_ctx)
		{
			fd = socket(AF_INET, SOCK_STREAM, 0);
			int one = 1;
			setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
			if(rcvbuf > 0)
				setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));
			sockaddr_in a{};
			a.sin_family = AF_INET;
			a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
			bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof(a));
			listen(fd, 4);
			socklen_t len = sizeof(a);
			getsockname(fd, reinterpret_cast<sockaddr *>(&a), &len);
			port = ntohs(a.sin_port);
			thread = std::thread([this] { Run(); });
		}

		~Server()
		{
			quit = true;
			pause = false;
			thread.join();
			close(fd);
		}

		std::shared_ptr<ConnLog> Conn(size_t i)
		{
			std::lock_guard<std::mutex> lock(mutex);
			return i < conns.size() ? conns[i] : nullptr;
		}

		size_t Count()
		{
			std::lock_guard<std::mutex> lock(mutex);
			return conns.size();
		}

		/** A copy of what connection `i` saw so far. */
		ConnLog Snapshot(size_t i)
		{
			std::lock_guard<std::mutex> lock(mutex);
			return i < conns.size() ? *conns[i] : ConnLog();
		}

		std::string Url(bool tls = false, const char *host = "127.0.0.1")
		{
			return std::string(tls ? "rtmps://" : "rtmp://") + host + ":" + std::to_string(port) + "/live/" + kKey;
		}

	private:
		SSL_CTX *ctx = nullptr;
		int fd = -1;
		std::thread thread;

		struct Peer
		{
			int fd = -1;
			SSL *ssl = nullptr;
			std::vector<uint8_t> buf;
			size_t pos = 0;
			bool broken = false;
		};

		struct In
		{
			uint32_t ts = 0, delta = 0, length = 0, stream = 0;
			uint8_t type = 0;
			bool ext = false;
			std::vector<uint8_t> payload;
		};

		bool Fill(Peer &p)
		{
			for(;;)
			{
				if(quit)
					return false;
				if(pause)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
					continue;
				}
				if(!p.ssl || SSL_pending(p.ssl) == 0)
				{
					pollfd pf{p.fd, POLLIN, 0};
					if(poll(&pf, 1, 50) <= 0)
						continue;
				}
				uint8_t tmp[65536];
				const int n = p.ssl ? SSL_read(p.ssl, tmp, sizeof(tmp)) : static_cast<int>(recv(p.fd, tmp, sizeof(tmp), 0));
				if(n <= 0)
				{
					p.broken = !p.ssl && n < 0;
					return false;
				}
				p.buf.insert(p.buf.end(), tmp, tmp + n);
				return true;
			}
		}

		bool Read(Peer &p, uint8_t *out, size_t n)
		{
			while(p.buf.size() - p.pos < n)
			{
				if(p.pos > 0)
				{
					p.buf.erase(p.buf.begin(), p.buf.begin() + static_cast<std::ptrdiff_t>(p.pos));
					p.pos = 0;
				}
				if(!Fill(p))
					return false;
			}
			std::memcpy(out, p.buf.data() + p.pos, n);
			p.pos += n;
			return true;
		}

		bool Write(Peer &p, const std::vector<uint8_t> &d)
		{
			size_t at = 0;
			while(at < d.size())
			{
				const int n = p.ssl ? SSL_write(p.ssl, d.data() + at, static_cast<int>(d.size() - at))
					: static_cast<int>(send(p.fd, d.data() + at, d.size() - at, MSG_NOSIGNAL));
				if(n <= 0)
					return false;
				at += static_cast<size_t>(n);
			}
			return true;
		}

		bool Send(Peer &p, int csid, uint8_t type, uint32_t stream, const std::vector<uint8_t> &body, uint32_t chunk)
		{
			std::vector<uint8_t> o;
			o.push_back(static_cast<uint8_t>(csid));
			Be(o, 0, 3);
			Be(o, static_cast<uint32_t>(body.size()), 3);
			o.push_back(type);
			for(int i = 0; i < 4; i++)
				o.push_back(static_cast<uint8_t>(stream >> (i * 8)));
			for(size_t at = 0; at < body.size(); at += chunk)
			{
				if(at)
					o.push_back(static_cast<uint8_t>(0xc0 | csid));
				o.insert(o.end(), body.begin() + static_cast<std::ptrdiff_t>(at),
					body.begin() + static_cast<std::ptrdiff_t>(std::min<size_t>(body.size(), at + chunk)));
			}
			return Write(p, o);
		}

		void Run()
		{
			while(!quit)
			{
				pollfd pf{fd, POLLIN, 0};
				if(poll(&pf, 1, 50) <= 0)
					continue;
				const int c = accept(fd, nullptr, nullptr);
				if(c < 0)
					continue;
				auto log = std::make_shared<ConnLog>();
				log->accepted_ms = NowMs();
				bool first = false;
				{
					std::lock_guard<std::mutex> lock(mutex);
					first = conns.empty();
					conns.push_back(log);
				}
				Peer p;
				p.fd = c;
				bool ok = true;
				if(ctx)
				{
					p.ssl = SSL_new(ctx);
					SSL_set_fd(p.ssl, c);
					if(SSL_accept(p.ssl) != 1)
					{
						std::lock_guard<std::mutex> lock(mutex);
						log->tls_failed = true;
						ok = false;
					}
				}
				if(ok)
					Serve(p, *log, first);
				{
					std::lock_guard<std::mutex> lock(mutex);
					log->closed = true;
					log->broken = p.broken;
					log->closed_ms = NowMs();
				}
				if(p.ssl)
					SSL_free(p.ssl);
				shutdown(c, SHUT_RDWR);
				close(c);
			}
		}

		void Serve(Peer &p, ConnLog &log, bool first)
		{
			// The handshake: C0 C1 in, S0 S1 S2 out, C2 in (our S1 back)
			std::vector<uint8_t> c01(1537);
			if(!Read(p, c01.data(), c01.size()) || c01[0] != 3)
				return;
			std::vector<uint8_t> s1(1536, 0);
			RAND_bytes(s1.data() + 8, 1528);
			std::vector<uint8_t> s = {3};
			s.insert(s.end(), s1.begin(), s1.end());
			s.insert(s.end(), c01.begin() + 1, c01.end());
			if(!Write(p, s))
				return;
			std::vector<uint8_t> c2(1536);
			if(!Read(p, c2.data(), c2.size()))
				return;
			{
				std::lock_guard<std::mutex> lock(mutex);
				log.c2_matches = c2 == s1;
			}
			uint32_t in_chunk = 128, out_chunk = 128;
			std::map<uint32_t, In> st;
			int pictures = 0;
			for(;;)
			{
				uint8_t b0;
				if(!Read(p, &b0, 1))
					return;
				const int fmt = b0 >> 6;
				uint32_t csid = b0 & 0x3f;
				if(csid == 0)
				{
					uint8_t x;
					if(!Read(p, &x, 1))
						return;
					csid = 64 + x;
				}
				else if(csid == 1)
				{
					uint8_t x[2];
					if(!Read(p, x, 2))
						return;
					csid = 64 + x[0] + x[1] * 256u;
				}
				static const size_t sizes[4] = {11, 7, 3, 0};
				uint8_t h[11];
				if(sizes[fmt] && !Read(p, h, sizes[fmt]))
					return;
				In &m = st[csid];
				uint32_t ts = 0;
				if(fmt <= 2)
					ts = ReadBe(h, 3);
				if(fmt <= 1)
				{
					m.length = ReadBe(h + 3, 3);
					m.type = h[6];
				}
				if(fmt == 0)
					m.stream = h[7] | (h[8] << 8) | (h[9] << 16) | (static_cast<uint32_t>(h[10]) << 24);
				const bool ext = fmt <= 2 ? ts == 0xffffff : m.ext;
				if(ext)
				{
					uint8_t x[4];
					if(!Read(p, x, 4))
						return;
					ts = ReadBe(x, 4);
				}
				const bool starting = m.payload.empty();
				if(fmt <= 2)
					m.ext = ext;
				if(fmt == 0)
				{
					m.ts = ts;
					m.delta = 0;
				}
				else if(fmt == 1 || fmt == 2)
				{
					m.delta = ts;
					if(starting)
						m.ts += ts;
				}
				else if(starting)
					m.ts += m.delta;
				const size_t n = std::min<size_t>(in_chunk, m.length - m.payload.size());
				std::vector<uint8_t> part(n);
				if(n && !Read(p, part.data(), n))
					return;
				m.payload.insert(m.payload.end(), part.begin(), part.end());
				if(m.payload.size() < m.length)
					continue;
				Msg msg;
				msg.type = m.type;
				msg.ts = m.ts;
				msg.stream = m.stream;
				msg.body.swap(m.payload);
				m.payload.clear();
				// What it is
				const std::vector<uint8_t> &b = msg.body;
				std::lock_guard<std::mutex> lock(mutex);
				switch(msg.type)
				{
					case 1:
						if(b.size() >= 4)
							log.client_chunk = in_chunk = ReadBe(b.data(), 4) & 0x7fffffff;
						break;
					case 3:
						log.acked = true;
						break;
					case 4:
						if(b.size() >= 6 && ReadBe(b.data(), 2) == 7 && ReadBe(b.data() + 2, 4) == 0x01020304)
							log.pong_ok = true;
						break;
					case 5:
						if(b.size() >= 4)
							log.peer_window = ReadBe(b.data(), 4);
						break;
					case 18:
						log.meta = ParseAmf(b);
						log.meta_stream = msg.stream;
						break;
					case 8:
					case 9:
						if(msg.body.size() > 4096)
							msg.body.resize(64); // big pictures: their start is enough
						log.media.push_back(msg);
						if(msg.type == 9 && b.size() > 1 && b[1] == 1)
							pictures++;
						if(first && drop_after >= 0 && pictures >= drop_after)
							return; // gone, as a server's connection can be
						break;
					case 20: {
						Cmd c;
						c.amf = ParseAmf(b);
						c.name = c.amf.strings.empty() ? std::string() : c.amf.strings[0];
						c.txn = c.amf.numbers.empty() ? 0 : c.amf.numbers[0];
						c.stream = msg.stream;
						log.commands.push_back(c);
						std::vector<uint8_t> o;
						if(c.name == "connect")
						{
							std::vector<uint8_t> w, bw, cs;
							Be(w, 256, 4); // a small window: acknowledgements come soon
							Be(bw, 2500000, 4);
							bw.push_back(2);
							AmfStr(o, "_result");
							AmfNum(o, c.txn);
							o.push_back(0x03);
							AmfKey(o, "fmsVer");
							AmfStr(o, "FMS/3,0,1,123");
							AmfKey(o, "capabilities");
							AmfNum(o, 31);
							AmfEnd(o);
							o.push_back(0x03);
							AmfKey(o, "level");
							AmfStr(o, "status");
							AmfKey(o, "code");
							AmfStr(o, "NetConnection.Connect.Success");
							AmfKey(o, "description");
							AmfStr(o, "Connection succeeded.");
							AmfKey(o, "objectEncoding");
							AmfNum(o, 0);
							AmfEnd(o);
							Be(cs, 4096, 4);
							// The answer in 128-byte chunks, then bigger chunks from here
							if(!Send(p, 2, 5, 0, w, out_chunk) || !Send(p, 2, 6, 0, bw, out_chunk) || !Send(p, 3, 20, 0, o, out_chunk)
								|| !Send(p, 2, 1, 0, cs, out_chunk))
								return;
							out_chunk = 4096;
						}
						else if(c.name == "createStream")
						{
							AmfStr(o, "_result");
							AmfNum(o, c.txn);
							o.push_back(0x05);
							AmfNum(o, 1);
							if(!Send(p, 3, 20, 0, o, out_chunk))
								return;
						}
						else if(c.name == "deleteStream")
						{
							// The answer to the goodbye, as Twitch's servers have one: it must not break the connection off
							std::this_thread::sleep_for(std::chrono::milliseconds(60));
							AmfStr(o, "onStatus");
							AmfNum(o, 0);
							o.push_back(0x05);
							if(!Send(p, 5, 20, 1, o, out_chunk))
								return;
							std::this_thread::sleep_for(std::chrono::milliseconds(60));
						}
						else if(c.name == "publish")
						{
							AmfStr(o, "onStatus");
							AmfNum(o, 0);
							o.push_back(0x05);
							o.push_back(0x03);
							AmfKey(o, "level");
							AmfStr(o, reject.empty() ? "status" : "error");
							AmfKey(o, "code");
							AmfStr(o, reject.empty() ? "NetStream.Publish.Start" : "NetStream.Publish.BadName");
							AmfKey(o, "description");
							AmfStr(o, reject.empty() ? "Start publishing" : reject);
							AmfEnd(o);
							if(!Send(p, 5, 20, 1, o, out_chunk))
								return;
							if(reject.empty())
							{
								log.published = true;
								std::vector<uint8_t> ping;
								Be(ping, 6, 2);
								Be(ping, 0x01020304, 4);
								if(!Send(p, 2, 4, 0, ping, out_chunk))
									return;
							}
						}
						break;
					}
					default:
						break;
				}
			}
		}
};

// ------------------------------------------------------------------ certificates

struct Cert
{
	EVP_PKEY *key = nullptr;
	X509 *x509 = nullptr;
	std::string file;
};

static Cert MakeCert(const char *name)
{
	Cert c;
	EVP_PKEY_CTX *pc = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
	EVP_PKEY_keygen_init(pc);
	EVP_PKEY_CTX_set_ec_paramgen_curve_nid(pc, NID_X9_62_prime256v1);
	EVP_PKEY_keygen(pc, &c.key);
	EVP_PKEY_CTX_free(pc);
	c.x509 = X509_new();
	X509_set_version(c.x509, 2);
	uint32_t serial = 0;
	RAND_bytes(reinterpret_cast<unsigned char *>(&serial), sizeof(serial));
	ASN1_INTEGER_set(X509_get_serialNumber(c.x509), serial & 0x7fffffff);
	X509_gmtime_adj(X509_getm_notBefore(c.x509), -3600);
	X509_gmtime_adj(X509_getm_notAfter(c.x509), 86400);
	X509_set_pubkey(c.x509, c.key);
	X509_NAME *n = X509_get_subject_name(c.x509);
	X509_NAME_add_entry_by_txt(n, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>(name), -1, -1, 0);
	X509_set_issuer_name(c.x509, n);
	X509V3_CTX v;
	X509V3_set_ctx_nodb(&v);
	X509V3_set_ctx(&v, c.x509, c.x509, nullptr, nullptr, 0);
	const std::pair<int, const char *> exts[] = {{NID_basic_constraints, "critical,CA:TRUE"},
		{NID_subject_alt_name, "IP:127.0.0.1,DNS:localhost"}};
	for(const auto &e : exts)
	{
		X509_EXTENSION *x = X509V3_EXT_conf_nid(nullptr, &v, e.first, const_cast<char *>(e.second));
		X509_add_ext(c.x509, x, -1);
		X509_EXTENSION_free(x);
	}
	X509_sign(c.x509, c.key, EVP_sha256());
	char path[] = "/tmp/ctlive-ca-XXXXXX";
	const int f = mkstemp(path);
	FILE *out = fdopen(f, "w");
	PEM_write_X509(out, c.x509);
	std::fclose(out);
	c.file = path;
	return c;
}

static SSL_CTX *ServerCtx(const Cert &c)
{
	SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
	SSL_CTX_use_certificate(ctx, c.x509);
	SSL_CTX_use_PrivateKey(ctx, c.key);
	return ctx;
}

// ------------------------------------------------------------------ the app's side

struct App
{
	std::mutex mutex;
	struct Block
	{
		uint64_t index;
		int64_t time_ms;
		std::vector<int16_t> pcm;
	};
	/** The wide picture's sound. */
	std::deque<Block> blocks;
	/** The upright one's newest block, and how often it came. */
	std::vector<int16_t> upright;
	int64_t upright_time = -1;
	int upright_blocks = 0;
	uint64_t block_count = 0;
	bool block_size_ok = true;
	bool block_times_ok = true;
	int64_t first_block_time = -1;
	int64_t last_block_time = -1;
	int configs = 0;
	int config_codec = -1, config_w = 0, config_h = 0;
	std::vector<uint8_t> config;
	int frames = 0, key_frames = 0;
	std::atomic<int> keyframe_asks{0};
};
static App app;

/** The app's encoder, as the stream sends it on: pictures every 33 ms, sound every 21 ms. */
struct Feeder
{
	int shape = CT_LIVE_WIDE;
	std::atomic<bool> quit{false};
	std::atomic<bool> allow_key{true};
	std::atomic<bool> want_key{true};
	std::atomic<uint32_t> next_id{0};
	size_t frame_size = 400;
	std::thread thread;

	void Start(size_t size)
	{
		frame_size = size;
		quit = false;
		thread = std::thread([this] { Run(); });
	}

	void Stop()
	{
		quit = true;
		if(thread.joinable())
			thread.join();
	}

	void Run()
	{
		auto next_video = Clock::now();
		auto next_audio = Clock::now();
		uint32_t audio_id = shape == CT_LIVE_UPRIGHT ? 0x8000 : 0; // told apart in Whole()
		const std::vector<uint8_t> &sps = shape == CT_LIVE_UPRIGHT ? kSps2 : kSps1;
		while(!quit)
		{
			const auto now = Clock::now();
			if(now >= next_audio)
			{
				const std::vector<uint8_t> a = Aac(audio_id++);
				ct_live_audio(shape, a.data(), a.size(), ct_live_clock_ms());
				next_audio += std::chrono::milliseconds(21);
			}
			if(now >= next_video)
			{
				const uint32_t id = next_id++;
				bool key = false;
				if(allow_key && (want_key.exchange(false) || id % 60 == 0))
					key = true;
				const std::vector<uint8_t> f = key ? Cat({kAud, sps, kPps, Slice(true, id, frame_size)}) : Cat({kAud, Slice(false, id, frame_size)});
				ct_live_video(shape, f.data(), f.size(), ct_live_clock_ms(), key ? 1 : 0);
				next_video += std::chrono::milliseconds(33);
			}
			std::this_thread::sleep_until(std::min(next_audio, next_video));
		}
	}
};
static Feeder feeder, upright_feeder;

static void OnAudio(void *, int shape, const int16_t *pcm, size_t frames, int64_t time_ms)
{
	std::lock_guard<std::mutex> lock(app.mutex);
	if(frames != 1024)
		app.block_size_ok = false;
	if(shape == CT_LIVE_UPRIGHT)
	{
		app.upright.assign(pcm, pcm + frames * 2);
		app.upright_time = time_ms;
		app.upright_blocks++;
		return;
	}
	if(app.first_block_time < 0)
		app.first_block_time = time_ms;
	if(app.last_block_time >= 0)
	{
		const int64_t d = time_ms - app.last_block_time;
		if(d != 21 && d != 22)
			app.block_times_ok = false;
	}
	app.last_block_time = time_ms;
	app.blocks.push_back({++app.block_count, time_ms, std::vector<int16_t>(pcm, pcm + frames * 2)});
	while(app.blocks.size() > 200)
		app.blocks.pop_front();
}

static void OnKeyframe(void *, int shape)
{
	app.keyframe_asks++;
	(shape == CT_LIVE_UPRIGHT ? upright_feeder : feeder).want_key = true;
}

static void OnVideoConfig(void *, int codec, int w, int h, const uint8_t *data, size_t size)
{
	std::lock_guard<std::mutex> lock(app.mutex);
	app.configs++;
	app.config_codec = codec;
	app.config_w = w;
	app.config_h = h;
	app.config.assign(data, data + size);
}

static void OnVideoFrame(void *, const uint8_t *, size_t, int key)
{
	std::lock_guard<std::mutex> lock(app.mutex);
	app.frames++;
	if(key)
		app.key_frames++;
}

/** `run` blocks in a row, newer than now, all of whose samples are (l, r). */
static bool MixIs(int l, int r, int run = 3, int ms = 2500)
{
	uint64_t from;
	{
		std::lock_guard<std::mutex> lock(app.mutex);
		from = app.block_count;
	}
	return WaitFor([&] {
		std::lock_guard<std::mutex> lock(app.mutex);
		int in_a_row = 0;
		for(const App::Block &b : app.blocks)
		{
			if(b.index <= from)
				continue;
			bool all = true;
			for(size_t i = 0; i + 1 < b.pcm.size() && all; i += 2)
				all = std::abs(b.pcm[i] - l) <= 16 && std::abs(b.pcm[i + 1] - r) <= 16;
			in_a_row = all ? in_a_row + 1 : 0;
			if(in_a_row >= run)
				return true;
		}
		return false;
	}, ms);
}

/** The sound the sessions hand over, in real time: 10 ms at a time. */
struct SoundFeed
{
	std::atomic<int> game_l{0}, game_r{0}, game_rate{48000}, game_channels{2};
	std::atomic<int> voice{0}, voice_slot{3}, mic{0}, room{0};
	std::atomic<bool> quit{false};
	std::thread thread;

	void Start()
	{
		quit = false;
		thread = std::thread([this] {
			auto next = Clock::now();
			while(!quit)
			{
				next += std::chrono::milliseconds(10);
				const int rate = game_rate, ch = game_channels;
				const size_t n = static_cast<size_t>(rate / 100);
				if(game_l || game_r)
				{
					std::vector<int16_t> b(n * static_cast<size_t>(ch));
					for(size_t i = 0; i < n; i++)
					{
						b[i * ch] = static_cast<int16_t>(game_l.load());
						if(ch > 1)
							b[i * ch + 1] = static_cast<int16_t>(game_r.load());
					}
					ct_live_pcm(CT_LIVE_GAME, 0, b.data(), n, ch, rate);
				}
				if(voice)
				{
					std::vector<int16_t> b(480, static_cast<int16_t>(voice.load()));
					ctlive::Sound(CT_LIVE_VOICE, voice_slot, b.data(), 480, 1, 48000);
				}
				if(mic)
				{
					std::vector<int16_t> b(480, static_cast<int16_t>(mic.load()));
					ctlive::Sound(CT_LIVE_MIC, 0, b.data(), 480, 1, 48000);
				}
				if(room)
				{
					std::vector<int16_t> b(960, static_cast<int16_t>(room.load()));
					ctlive::Sound(CT_LIVE_ROOM_MUSIC, 0, b.data(), 480, 2, 48000);
				}
				std::this_thread::sleep_until(next);
			}
		});
	}

	void Stop()
	{
		quit = true;
		if(thread.joinable())
			thread.join();
	}
};

static std::atomic<int> asks_a{0}, asks_device{0};
static int source_a, device_source;

static void Off()
{
	ct_live_shutdown();
	CHECK(ct_live_state() != CT_LIVE_LIVE);
	CHECK(!ct_live_running());
}

struct To
{
	const char *id;
	std::string url;
	int shape;
};

static int StartAt(const std::vector<To> &to, const char *ca, std::string &error, int video_kbps = 2500)
{
	const ct_live_picture pictures[CT_LIVE_SHAPES] = {{1280, 720, 30, video_kbps}, {1080, 1920, 60, 4000}};
	std::vector<ct_live_place> places;
	for(const To &t : to)
		places.push_back({t.id, t.url.c_str(), t.shape});
	char buf[512];
	const int ok = ct_live_start(pictures, 160, ca, places.data(), places.size(), buf, sizeof(buf));
	error = buf;
	said.push_back(error);
	return ok;
}

static int Start(const std::string &url, const char *ca, std::string &error, int video_kbps = 2500)
{
	return StartAt({{"twitch", url, CT_LIVE_WIDE}}, ca, error, video_kbps);
}

/** Pictures (not headers) of one connection in order: their numbers and whether each was a key frame. */
static std::vector<std::pair<uint32_t, bool>> Pictures(const ConnLog &log)
{
	std::vector<std::pair<uint32_t, bool>> out;
	for(const Msg &m : log.media)
	{
		if(m.type != 9 || m.body.size() < 14 || m.body[1] != 1)
			continue;
		const uint8_t *id = m.body.data() + 10; // 5 bytes of FLV, 4 of length, the NAL header
		const uint32_t v = ((id[0] & 0x7fu) << 21) | ((id[1] & 0x7fu) << 14) | ((id[2] & 0x7fu) << 7) | (id[3] & 0x7fu);
		out.push_back({v, m.body[0] == 0x17});
	}
	return out;
}

static bool TimesInOrder(const ConnLog &log)
{
	uint32_t last = 0;
	for(const Msg &m : log.media)
	{
		if(m.ts < last)
			return false;
		last = m.ts;
	}
	return true;
}

// ------------------------------------------------------------------ the parts

static void TestWords()
{
	ctlive::Url u;
	CHECK(ctlive::ParseUrl("rtmp://live.twitch.tv/app/live_123_abc", u));
	CHECK(!u.tls && u.host == "live.twitch.tv" && u.port == 1935 && !u.port_given);
	CHECK(u.app == "app" && u.playpath == "live_123_abc");
	CHECK(u.tc_url == "rtmp://live.twitch.tv:1935/app" && u.shown == "rtmp://live.twitch.tv");
	CHECK(ctlive::ParseUrl("rtmps://a.rtmp.youtube.com:443/live2/x-y-z?backup=1", u));
	CHECK(u.tls && u.port == 443 && u.port_given && u.app == "live2" && u.playpath == "x-y-z?backup=1");
	CHECK(u.shown == "rtmps://a.rtmp.youtube.com:443");
	CHECK(ctlive::ParseUrl("rtmps://live.twitch.tv/app/k", u) && u.port == 443 && u.tc_url == "rtmps://live.twitch.tv:443/app");
	CHECK(ctlive::ParseUrl("rtmp://[::1]:1936/a/b/key", u));
	CHECK(u.host == "::1" && u.port == 1936 && u.app == "a/b" && u.playpath == "key" && u.shown == "rtmp://[::1]:1936");
	for(const char *bad : {"http://x/a/b", "rtmp://host/onlyone", "rtmp://user:pw@host/a/b", "rtmp://host:99999/a/b",
			"rtmp:///a/b", "rtmp://host:12a/a/b", "rtmp://host", ""})
		CHECK(!ctlive::ParseUrl(bad, u));

	CHECK(ctlive::TwitchLogin("abc") && ctlive::TwitchLogin("a_b_9") && ctlive::TwitchLogin(std::string(25, 'x')));
	CHECK(!ctlive::TwitchLogin("ab") && !ctlive::TwitchLogin(std::string(26, 'x')) && !ctlive::TwitchLogin("Abc")
		&& !ctlive::TwitchLogin("a-bc") && !ctlive::TwitchLogin(""));
	struct G
	{
		std::string twitch;
	};
	CHECK(ctlive::RoomTwitch("host_x", std::vector<G>{{"g_one"}, {""}, {"host_x"}, {"Bad"}, {"g_two"}}) == "host_x,g_one,g_two");
	CHECK(ctlive::RoomTwitch("", std::vector<G>{{"g_one"}}) == "g_one");
	CHECK(ctlive::RoomTwitch("", std::vector<G>{}).empty());
	std::vector<G> many;
	for(int i = 0; i < 12; i++)
		many.push_back({"guest" + std::to_string(i)});
	const std::string nine = ctlive::RoomTwitch("me_live", many);
	CHECK(nine.compare(0, 8, "me_live,") == 0);
	CHECK(std::count(nine.begin(), nine.end(), ',') == 8);

	std::vector<char> svg(65536);
	const size_t n = ct_qr_svg("https://www.twitch.tv/ctlive_test", svg.data(), svg.size());
	const std::string s(svg.data(), n);
	CHECK(n > 0 && n == std::strlen(svg.data()));
	CHECK(s.compare(0, 4, "<svg") == 0 && Has(s, "fill=\"#f3f1ff\"") && Has(s, "fill=\"#15122b\"") && Has(s, "crispEdges"));
	int side = 0;
	CHECK(std::sscanf(s.c_str() + s.find("viewBox=\"0 0 ") + 13, "%d", &side) == 1);
	CHECK(side >= 25 && (side - 4 - 17) % 4 == 0); // a QR code's size with two modules around it
	char tiny[16];
	CHECK(ct_qr_svg("https://www.twitch.tv/ctlive_test", tiny, sizeof(tiny)) == 0);

	const std::string off = Stats();
	CHECK(Field(off, "state") == "off" && ct_live_state() == CT_LIVE_OFF && !ct_live_running() && ct_live_clock_ms() == 0);
	std::string error;
	CHECK(!Start("http://example.com/live/key", nullptr, error));
	CHECK(Has(error, "The address is not one the app can use"));
	CHECK(!Start(std::string("rtmp://example.com/") + kKey, nullptr, error)); // no app
	CHECK(ct_live_state() == CT_LIVE_OFF);
	// Sound while nothing runs goes nowhere
	std::vector<int16_t> music(960 * 2, 1000);
	ct_live_pcm(CT_LIVE_MUSIC, 0, music.data(), 960, 2, 48000);
	CHECK(ct_live_music_queued() == 0);
	std::printf("words, addresses, logins, QR code: done\n");
}

static void TestPlain()
{
	Server server(nullptr);
	// A session's picture before going live: replayed to the app at the start, with a key frame asked for
	const std::vector<uint8_t> h265 = {0, 0, 0, 1, 0x40, 0x01, 0x0c, 0x01, 0, 0, 0, 1, 0x42, 0x01, 0x01};
	ctlive::VideoConfig(&source_a, [](void *) { asks_a++; }, CT_CODEC_H265, 1920, 1080, h265.data(), h265.size());
	const std::vector<uint8_t> a_frame = Cat({kAud, Slice(true, 1, 50)});
	ctlive::VideoFrame(&source_a, [](void *) { asks_a++; }, a_frame.data(), a_frame.size(), true);
	CHECK(app.configs == 0 && app.frames == 0); // nothing goes to the app while not live
	// The encoder's parameter sets may come before the stream runs
	const std::vector<uint8_t> sets = Cat({kSps1, kPps});
	ct_live_video(CT_LIVE_WIDE, sets.data(), sets.size(), 0, 0);
	ct_live_set_encoder("test encoder");

	std::string error;
	CHECK(Start(server.Url(), nullptr, error));
	CHECK(error.empty());
	{
		std::lock_guard<std::mutex> lock(app.mutex);
		CHECK(app.configs == 1 && app.config_codec == CT_CODEC_H265 && app.config_w == 1920 && app.config_h == 1080 && app.config == h265);
	}
	CHECK(asks_a >= 1);
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
	CHECK(ct_live_running());
	CHECK(Start(server.Url(), nullptr, error)); // live already: fine, nothing new
	CHECK(app.keyframe_asks >= 1); // the app's encoder starts with a key frame
	const std::string live = Stats();
	CHECK(Field(live, "state") == "live" && Field(live, "server") == "rtmp://127.0.0.1:" + std::to_string(server.port));
	CHECK(Field(live, "encoder") == "test encoder" && Field(live, "error").empty());

	// Three seconds of pictures and sound, all at once, in the order of their times
	const int64_t base = ct_live_clock_ms();
	CHECK(base >= 0);
	int a = 0;
	for(int i = 0; i < 90; i++)
	{
		const int64_t t = base + i * 33;
		for(; base + a * 21 < t; a++)
		{
			const std::vector<uint8_t> s = Aac(static_cast<uint32_t>(a));
			ct_live_audio(CT_LIVE_WIDE, s.data(), s.size(), base + a * 21);
		}
		const bool key = i % 30 == 0;
		const std::vector<uint8_t> f = i == 60 ? Cat({kAud, kSps2, kPps, Slice(true, static_cast<uint32_t>(i), 300)})
			: Cat({kAud, Slice(key, static_cast<uint32_t>(i), 300)});
		ct_live_video(CT_LIVE_WIDE, f.data(), f.size(), t, key ? 1 : 0);
	}
	CHECK(WaitFor([&] { const ConnLog l = server.Snapshot(0); return l.Pictures() == 90 && l.Sounds() == static_cast<size_t>(a); }, 5000));
	ConnLog log = server.Snapshot(0);
	CHECK(server.Count() == 1);
	CHECK(log.c2_matches);
	// The commands, in their order
	std::vector<std::string> names;
	for(const Cmd &c : log.commands)
		names.push_back(c.name);
	CHECK((names == std::vector<std::string>{"connect", "releaseStream", "FCPublish", "createStream", "publish"}));
	if(names.size() == 5)
	{
		std::map<std::string, std::string> cp = log.commands[0].amf.props;
		CHECK(log.commands[0].txn == 1 && cp["app"] == "live" && cp["type"] == "nonprivate");
		CHECK(cp["tcUrl"] == "rtmp://127.0.0.1:" + std::to_string(server.port) + "/live");
		CHECK(log.commands[1].amf.strings.size() == 2 && log.commands[1].amf.strings[1] == kKey);
		CHECK(log.commands[2].amf.strings.size() == 2 && log.commands[2].amf.strings[1] == kKey);
		const Cmd &publish = log.commands[4];
		CHECK(publish.stream == 1 && publish.amf.strings.size() == 3 && publish.amf.strings[1] == kKey && publish.amf.strings[2] == "live");
		CHECK(log.commands[1].txn < log.commands[2].txn && log.commands[2].txn < log.commands[3].txn && log.commands[3].txn < publish.txn);
	}
	CHECK(log.client_chunk == 4096 && log.peer_window == 2500000 && log.acked && log.pong_ok);
	// The metadata
	CHECK(log.meta.strings.size() == 2 && log.meta.strings[0] == "@setDataFrame" && log.meta.strings[1] == "onMetaData");
	CHECK(log.meta_stream == 1);
	std::map<std::string, std::string> m = log.meta.props;
	CHECK(m["width"] == "1280" && m["height"] == "720" && m["framerate"] == "30" && m["videodatarate"] == "2500");
	CHECK(m["audiodatarate"] == "160" && m["videocodecid"] == "7" && m["audiocodecid"] == "10" && m["audiosamplerate"] == "48000");
	CHECK(m["audiosamplesize"] == "16" && m["stereo"] == "true" && m["encoder"] == "ControlTogether" && m["duration"] == "0");
	// The headers first: AAC, then AVC with the parameter sets from before the start
	CHECK(log.media.size() >= 2);
	if(log.media.size() >= 2)
	{
		CHECK(log.media[0].type == 8 && log.media[0].ts == 0 && log.media[0].body == (std::vector<uint8_t>{0xaf, 0x00, 0x11, 0x90}));
		const std::vector<uint8_t> sps = Bare(kSps1), pps = Bare(kPps);
		std::vector<uint8_t> avc = {0x17, 0x00, 0, 0, 0, 1, sps[1], sps[2], sps[3], 0xff, 0xe1, 0, static_cast<uint8_t>(sps.size())};
		avc.insert(avc.end(), sps.begin(), sps.end());
		avc.insert(avc.end(), {1, 0, static_cast<uint8_t>(pps.size())});
		avc.insert(avc.end(), pps.begin(), pps.end());
		CHECK(log.media[1].type == 9 && log.media[1].ts == 0 && log.media[1].body == avc);
	}
	for(const Msg &msg : log.media)
		CHECK(msg.stream == 1);
	CHECK(TimesInOrder(log));
	// The times count from the moment of the connection: the first picture has the few milliseconds until it was made
	const uint32_t first_ts = log.media.size() > 2 ? log.media[2].ts : 0;
	CHECK(first_ts < 1000);
	// Every picture as it was made, without the delimiters, at its time; a new header before the one with new parameter sets
	int seen = 0, headers = 0;
	bool second_header_before_60 = false;
	for(const Msg &msg : log.media)
	{
		if(msg.type == 8)
		{
			if(msg.body[1] == 1)
				CHECK(msg.body.size() == 2 + Aac(0).size() && msg.body[0] == 0xaf);
			continue;
		}
		if(msg.body[1] == 0)
		{
			headers++;
			if(headers == 2)
			{
				const std::vector<uint8_t> sps = Bare(kSps2);
				CHECK(msg.body.size() > 13 + sps.size() && std::equal(sps.begin(), sps.end(), msg.body.begin() + 13));
				second_header_before_60 = seen == 60;
				CHECK(msg.ts == first_ts + 60 * 33);
			}
			continue;
		}
		const bool key = seen % 30 == 0;
		const std::vector<uint8_t> nal = Bare(Slice(key, static_cast<uint32_t>(seen), 300));
		std::vector<uint8_t> want = {static_cast<uint8_t>(key ? 0x17 : 0x27), 0x01, 0, 0, 0};
		Be(want, static_cast<uint32_t>(nal.size()), 4);
		want.insert(want.end(), nal.begin(), nal.end());
		CHECK(msg.body == want);
		CHECK(msg.ts == first_ts + static_cast<uint32_t>(seen * 33));
		seen++;
	}
	CHECK(seen == 90 && headers == 2 && second_header_before_60);
	int sound = 0;
	for(const Msg &msg : log.media)
	{
		if(msg.type == 8 && msg.body[1] == 1)
		{
			CHECK(msg.ts == first_ts + static_cast<uint32_t>(sound * 21));
			const std::vector<uint8_t> want = Aac(static_cast<uint32_t>(sound));
			CHECK(std::equal(want.begin(), want.end(), msg.body.begin() + 2));
			sound++;
		}
	}
	const std::string after = Stats();
	CHECK(Number(after, "frames") == 90 && Number(after, "dropped") == 0 && Number(after, "reconnects") == 0);
	std::printf("plain RTMP: handshake, commands, metadata, headers, %d pictures and %d sounds in order\n", seen, sound);

	// ---- the mix, while live
	// The first block is due 21 ms after the start: all of the above can be through before it
	CHECK(WaitFor([&] { std::lock_guard<std::mutex> lock(app.mutex); return app.first_block_time == 0; }, 2000));
	SoundFeed feed;
	feed.game_l = 8000;
	feed.game_r = -8000;
	feed.Start();
	CHECK(MixIs(8000, -8000));
	ct_live_set_levels(50, 100, 100);
	CHECK(MixIs(4000, -4000));
	ct_live_set_levels(100, 100, 100);
	feed.voice = 1000;
	CHECK(MixIs(9000, -7000));
	ct_live_set_levels(100, 200, 100);
	CHECK(MixIs(10000, -6000));
	ct_live_set_left_out(1ull << 3); // they asked to be left out, or are muted here
	CHECK(MixIs(8000, -8000, 8));
	ct_live_set_left_out(1ull << 5);
	CHECK(MixIs(10000, -6000));
	ct_live_set_parts(0, 1); // the voices stay out
	CHECK(MixIs(8000, -8000, 8));
	ct_live_set_parts(1, 1);
	ct_live_set_levels(100, 100, 100);
	CHECK(MixIs(9000, -7000));
	feed.mic = 500;
	CHECK(MixIs(9500, -6500));
	ct_live_set_levels(100, 100, 40);
	CHECK(MixIs(9200, -6800));
	ct_live_set_parts(1, 0); // one's own microphone stays out
	CHECK(MixIs(9000, -7000, 8));
	feed.room = 700;
	CHECK(MixIs(9000, -7000, 8)); // the host does not let its music into streams
	ct_live_set_room_music(1);
	CHECK(MixIs(9700, -6300));
	ct_live_set_levels(50, 100, 100);
	CHECK(MixIs(4000 + 1000 + 350, -4000 + 1000 + 350));
	ct_live_set_levels(100, 100, 100);
	// The game's sound at another rate and in mono
	feed.game_rate = 24000;
	feed.game_channels = 1;
	CHECK(MixIs(9700, 9700));
	// An alert, played out whole
	{
		std::vector<int16_t> alert(14400 * 2, 2000);
		ct_live_pcm(CT_LIVE_EFFECT, 0, alert.data(), 14400, 2, 48000);
		CHECK(MixIs(11700, 11700));
		CHECK(MixIs(9700, 9700, 8, 3000));
	}
	// The others' controller presses (the display's pieces with sound in them): played as they come, at their level
	{
		std::vector<int16_t> click(9600 * 2, 1500);
		ct_live_pcm(CT_LIVE_PRESSES, 0, click.data(), 9600, 2, 48000);
		CHECK(MixIs(11200, 11200));
		CHECK(MixIs(9700, 9700, 8, 3000));
	}
	// The scene's music: what waits is told
	{
		std::vector<int16_t> loop(9600 * 2, 300);
		ct_live_pcm(CT_LIVE_MUSIC, 0, loop.data(), 9600, 2, 48000);
		const size_t queued = ct_live_music_queued();
		CHECK(queued > 4000 && queued <= 9600);
		CHECK(MixIs(10000, 10000));
		CHECK(WaitFor([] { return ct_live_music_queued() == 0; }, 2000));
	}
	ct_live_set_room_music(0);
	CHECK(MixIs(9000, 9000, 8));
	feed.Stop();
	{
		std::lock_guard<std::mutex> lock(app.mutex);
		CHECK(app.block_size_ok && app.block_times_ok);
	}
	std::printf("the mix: game, voices, left out, microphone, room music, other rates, alerts, presses, music: done\n");

	// ---- this device's own screen while hosting it: parameter sets in band
	{
		int configs, frames;
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			configs = app.configs;
			frames = app.frames;
		}
		auto ask = [](void *) { asks_device++; };
		ctlive::DeviceSize(&device_source, 720, 1280);
		const std::vector<uint8_t> key = Cat({kSps2, kPps, Slice(true, 500, 100)});
		const std::vector<uint8_t> delta = Slice(false, 501, 100);
		ctlive::DeviceVideo(&device_source, ask, key.data(), key.size());
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			CHECK(app.configs == configs + 1 && app.config_codec == CT_CODEC_H264 && app.config_w == 720 && app.config_h == 1280);
			const std::vector<uint8_t> sets = {0, 0, 0, 1};
			std::vector<uint8_t> want = Cat({sets, Bare(kSps2), sets, Bare(kPps)});
			CHECK(app.config == want);
			CHECK(app.frames == frames + 1);
		}
		ctlive::DeviceVideo(&device_source, ask, key.data(), key.size()); // the same sets: no new config
		ctlive::DeviceVideo(&device_source, ask, delta.data(), delta.size());
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			CHECK(app.configs == configs + 1 && app.frames == frames + 3);
		}
		ct_live_want_game_keyframe();
		CHECK(asks_device == 1);
		// Going away: never asked again, what still comes is ignored
		ctlive::SourceGone(&device_source);
		ct_live_want_game_keyframe();
		CHECK(asks_device == 1);
		ctlive::DeviceVideo(&device_source, ask, key.data(), key.size());
		ctlive::VideoFrame(&device_source, ask, delta.data(), delta.size(), false);
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			CHECK(app.configs == configs + 1 && app.frames == frames + 3);
		}
		// Freed: the address may be a new session's
		ctlive::SourceFreed(&device_source);
		ctlive::DeviceSize(&device_source, 640, 360);
		ctlive::DeviceVideo(&device_source, ask, key.data(), key.size());
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			CHECK(app.configs == configs + 2 && app.config_w == 640 && app.frames == frames + 4);
		}
		ctlive::SourceGone(&device_source);
		ctlive::SourceFreed(&device_source);
		// The session's sound taps reach the mix only while live; a session's frames reach the app
		ctlive::VideoFrame(&source_a, [](void *) { asks_a++; }, a_frame.data(), a_frame.size(), true);
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			CHECK(app.frames == frames + 5 && app.key_frames >= 1);
		}
		const int before = asks_a;
		ct_live_want_game_keyframe();
		CHECK(asks_a == before + 1);
		ctlive::SourceGone(&source_a);
		ctlive::SourceFreed(&source_a);
	}
	std::printf("the sessions' taps: config, frames, key frames asked, gone and freed: done\n");

	// ---- goodbye
	ct_live_stop();
	CHECK(!ct_live_running());
	ct_live_shutdown();
	CHECK(ct_live_state() == CT_LIVE_OFF);
	CHECK(WaitFor([&] { const ConnLog l = server.Snapshot(0); return l.HasCommand("deleteStream") && l.closed; }, 3000));
	log = server.Snapshot(0);
	names.clear();
	for(const Cmd &c : log.commands)
		names.push_back(c.name);
	CHECK(names.size() == 7 && names[5] == "FCUnpublish" && names[6] == "deleteStream");
	CHECK(!log.broken);
	if(names.size() == 7)
	{
		CHECK(log.commands[5].amf.strings.size() == 2 && log.commands[5].amf.strings[1] == kKey);
		CHECK(log.commands[6].amf.numbers.size() == 2 && log.commands[6].amf.numbers[1] == 1);
	}
	ctlive::Sound(CT_LIVE_GAME, 0, std::vector<int16_t>(960, 1).data(), 480, 2, 48000); // nothing runs: ignored
	std::printf("plain RTMP: goodbye (FCUnpublish, deleteStream): done\n");
}

static void TestReconnect()
{
	Server server(nullptr);
	server.drop_after = 20;
	std::string error;
	CHECK(Start(server.Url(), nullptr, error));
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
	feeder.next_id = 0;
	feeder.want_key = true;
	feeder.Start(400);
	bool saw_reconnecting = false;
	std::string lost_words;
	CHECK(WaitFor([&] {
		if(ct_live_state() == CT_LIVE_RECONNECTING)
		{
			saw_reconnecting = true;
			const std::string s = Stats();
			if(!Field(s, "error").empty())
				lost_words = Field(s, "error");
		}
		const auto c = server.Conn(1);
		return c && server.Snapshot(1).Pictures() >= 30;
	}, 15000));
	CHECK(saw_reconnecting);
	CHECK(Has(lost_words, "The connection to the server was lost"));
	const ConnLog first = server.Snapshot(0), second = server.Snapshot(1);
	CHECK(first.closed && first.Pictures() == 20);
	// Made again after two seconds
	const int64_t gap = second.accepted_ms - first.closed_ms;
	CHECK(gap >= 1500 && gap <= 4500);
	CHECK(second.c2_matches && second.published && second.HasCommand("connect") && second.HasCommand("publish"));
	// From the start again: the headers, then a key frame first, the times from the new connection on
	CHECK(second.media.size() > 3);
	if(second.media.size() > 3)
	{
		CHECK(second.media[0].type == 8 && second.media[0].body[1] == 0 && second.media[0].ts == 0);
		CHECK(second.media[1].type == 9 && second.media[1].body[1] == 0 && second.media[1].ts == 0);
		CHECK(second.media[2].ts < 1000);
	}
	const auto pics = Pictures(second);
	CHECK(!pics.empty() && pics[0].second);
	for(size_t i = 1; i < pics.size(); i++)
		CHECK(pics[i].first == pics[i - 1].first + 1);
	CHECK(TimesInOrder(second));
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 1000));
	std::this_thread::sleep_for(std::chrono::milliseconds(2300));
	const std::string s = Stats();
	CHECK(Number(s, "reconnects") == 1 && Field(s, "state") == "live" && Field(s, "error").empty());
	CHECK(Number(s, "kbps") > 50 && Number(s, "seconds") >= 2);
	feeder.Stop();
	Off();
	std::printf("a lost connection: made again after %lld ms, from a key frame: done\n", static_cast<long long>(gap));
}

// An encoder far behind (a very slow phone): when the stream is on, it still hands over pictures and sound taken before the
// connection. Until 1.3.9 all of those went out with the time 0, the stream began with a jump; now it begins with the first
// key frame taken after the connection, and picture and sound keep their distance
static void TestLateEncoder()
{
	Server server(nullptr);
	std::string error;
	CHECK(Start(server.Url(), nullptr, error));
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
	const int64_t now = ct_live_clock_ms();
	const int asks_before = app.keyframe_asks;
	const auto sound = [&](uint32_t id, int64_t at) { const std::vector<uint8_t> s = Aac(id); ct_live_audio(CT_LIVE_WIDE, s.data(), s.size(), now + at); };
	const auto picture = [&](uint32_t id, int64_t at, bool key) {
		const std::vector<uint8_t> f = key ? Cat({kAud, kSps1, kPps, Slice(true, id, 300)}) : Cat({kAud, Slice(false, id, 300)});
		ct_live_video(CT_LIVE_WIDE, f.data(), f.size(), now + at, key ? 1 : 0);
	};
	sound(0, -1021); // taken a second before the connection
	sound(1, 0);
	for(uint32_t id = 0; id < 9; id++) // a key frame and eight more, all from before it
		picture(id, -1000 + static_cast<int64_t>(id) * 33, id == 0);
	picture(9, 33, false); // after it, but nothing to decode it from: a key frame is asked for
	CHECK(app.keyframe_asks > asks_before);
	sound(2, 64);
	for(uint32_t id = 10; id < 30; id++)
		picture(id, static_cast<int64_t>(id - 8) * 33, id == 10);
	sound(3, 750);
	CHECK(WaitFor([&] { const ConnLog l = server.Snapshot(0); return l.Pictures() >= 20 && l.Sounds() >= 3; }, 5000));
	const ConnLog log = server.Snapshot(0);
	const auto pics = Pictures(log);
	CHECK(pics.size() == 20 && pics[0].first == 10 && pics[0].second);
	CHECK(log.Sounds() == 3);
	std::vector<uint32_t> picture_times, sound_times;
	for(const Msg &m : log.media)
		if(m.body.size() > 1 && m.body[1] == 1)
			(m.type == 9 ? picture_times : sound_times).push_back(m.ts);
	CHECK(picture_times.size() == 20 && sound_times.size() == 3);
	for(size_t i = 1; i < picture_times.size(); i++)
		CHECK(picture_times[i] - picture_times[i - 1] == 33);
	if(!picture_times.empty() && sound_times.size() == 3)
	{
		CHECK(sound_times[0] < 1000);
		CHECK(sound_times[1] - sound_times[0] == 64 && sound_times[2] - sound_times[0] == 750);
		CHECK(picture_times[0] - sound_times[0] == 66); // in time with each other
	}
	Off();
	std::printf("an encoder far behind: the stream begins with picture %u at %u ms, its sound at %u ms\n", pics.empty() ? 0 : pics[0].first,
		picture_times.empty() ? 0 : picture_times[0], sound_times.empty() ? 0 : sound_times[0]);
}

// Stopped while the upload is behind: what was taken for the stream still arrives (until 1.3.7 the phones threw it
// away, the desktop app did not)
static void TestStopSendsTheRest()
{
	Server server(nullptr, 4096);
	std::string error;
	CHECK(Start(server.Url(), nullptr, error));
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
	feeder.next_id = 0;
	feeder.want_key = true;
	feeder.allow_key = true;
	feeder.Start(60000);
	CHECK(WaitFor([&] { return server.Snapshot(0).Pictures() >= 10; }, 5000));
	// The upload stops until the queue is full: then pictures are left out, which says it is
	server.pause = true;
	CHECK(WaitFor([] { return Number(Stats(), "dropped") > 0; }, 12000));
	feeder.Stop();
	const long taken = Number(Stats(), "frames");
	const long arrived = static_cast<long>(server.Snapshot(0).Pictures());
	ct_live_stop();
	server.pause = false;
	ct_live_shutdown();
	WaitFor([&] { return static_cast<long>(server.Snapshot(0).Pictures()) >= taken; }, 3000);
	const ConnLog log = server.Snapshot(0);
	std::printf("stopped with the upload behind: %ld of %ld pictures had arrived, %ld in the end\n", arrived, taken,
		static_cast<long>(log.Pictures()));
	CHECK(arrived < taken);
	CHECK(static_cast<long>(log.Pictures()) == taken);
	CHECK(TimesInOrder(log));
}

static void TestBacklog()
{
	Server server(nullptr, 4096);
	std::string error;
	CHECK(Start(server.Url(), nullptr, error));
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
	feeder.next_id = 0;
	feeder.want_key = true;
	feeder.allow_key = true;
	feeder.Start(60000); // 14 Mbit/s against a stream said to be 2.6
	CHECK(WaitFor([&] { return server.Snapshot(0).Pictures() >= 10; }, 5000));
	// The upload stops: pictures pile up, then wait for a key frame (the sound goes on)
	feeder.allow_key = false;
	server.pause = true;
	CHECK(WaitFor([] { return Number(Stats(), "dropped") > 0; }, 12000));
	const int asks_before = app.keyframe_asks;
	server.pause = false;
	std::this_thread::sleep_for(std::chrono::milliseconds(1500));
	CHECK(app.keyframe_asks > asks_before); // asked for a key frame, at most once a second
	CHECK(app.keyframe_asks - asks_before <= 3);
	const uint32_t allowed_from = feeder.next_id;
	feeder.allow_key = true;
	CHECK(WaitFor([&] {
		for(const auto &p : Pictures(server.Snapshot(0)))
			if(p.second && p.first >= allowed_from)
				return true;
		return false;
	}, 6000));
	std::this_thread::sleep_for(std::chrono::milliseconds(500));
	const ConnLog log = server.Snapshot(0);
	const auto pics = Pictures(log);
	int gaps = 0;
	for(size_t i = 1; i < pics.size(); i++)
	{
		CHECK(pics[i].first > pics[i - 1].first);
		if(pics[i].first != pics[i - 1].first + 1)
		{
			gaps++;
			CHECK(pics[i].second); // after a hole, only ever a key frame
		}
	}
	CHECK(gaps >= 1);
	CHECK(TimesInOrder(log));
	CHECK(server.Count() == 1); // the connection held
	std::printf("an upload that cannot keep up: %d hole(s), each followed by a key frame; %s dropped\n", gaps,
		Field(Stats(), "dropped").c_str());

	// ---- stopping while the upload is stuck: the next start waits for the goodbye
	server.pause = true;
	const long dropped = Number(Stats(), "dropped");
	CHECK(WaitFor([&] { return Number(Stats(), "dropped") > dropped; }, 12000));
	ct_live_stop();
	CHECK(!Start(server.Url(), nullptr, error));
	CHECK(error == "The last stream is still ending. Try again in a moment.");
	const int64_t t0 = NowMs();
	ct_live_shutdown();
	const int64_t took = NowMs() - t0;
	CHECK(took < 7000);
	CHECK(ct_live_state() == CT_LIVE_OFF && !ct_live_running());
	feeder.Stop();
	server.pause = false;
	std::printf("stopping a stuck upload: \"still ending\" meanwhile, ended after %lld ms: done\n", static_cast<long long>(took));
}

static void TestRefusedKey()
{
	Server server(nullptr);
	server.reject = std::string("Stream key ") + kKey + " is not valid";
	std::string error;
	CHECK(Start(server.Url(), nullptr, error));
	std::string words;
	CHECK(WaitFor([&] { words = Field(Stats(), "error"); return !words.empty(); }, 5000));
	CHECK(Has(words, "The server did not take the stream (Stream key \xe2\x80\xa6 is not valid)"));
	CHECK(Has(words, "Check the address and the stream key."));
	CHECK(!Has(words, kKey));
	CHECK(ct_live_state() == CT_LIVE_CONNECTING); // tries again
	Off();
	std::printf("a refused key: \"%s\"\n", words.c_str());
}

static void TestTls()
{
	Cert good = MakeCert("ctlive test"), other = MakeCert("someone else");
	SSL_CTX *ctx = ServerCtx(good);
	{
		Server server(ctx);
		std::string error;
		CHECK(Start(server.Url(true), good.file.c_str(), error));
		CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
		CHECK(Field(Stats(), "server") == "rtmps://127.0.0.1:" + std::to_string(server.port));
		feeder.next_id = 0;
		feeder.want_key = true;
		feeder.Start(2000);
		CHECK(WaitFor([&] { return server.Snapshot(0).Pictures() >= 15 && server.Snapshot(0).Sounds() >= 15; }, 5000));
		feeder.Stop();
		ConnLog l = server.Snapshot(0);
		CHECK(l.c2_matches && l.pong_ok && l.acked && l.meta.props["width"] == "1280");
		CHECK(TimesInOrder(l));
		Off();
		CHECK(WaitFor([&] { return server.Snapshot(0).HasCommand("deleteStream"); }, 3000));

		// By name: the name is checked (and asked for by SNI)
		CHECK(Start(server.Url(true, "localhost"), good.file.c_str(), error));
		CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 5000));
		Off();

		// A certificate the app does not trust
		CHECK(Start(server.Url(true), other.file.c_str(), error));
		std::string words;
		CHECK(WaitFor([&] { words = Field(Stats(), "error"); return !words.empty(); }, 5000));
		CHECK(Has(words, "The server's certificate could not be checked ("));
		CHECK(ct_live_state() != CT_LIVE_LIVE);
		CHECK(WaitFor([&] { const auto c = server.Conn(server.Count() - 1); return c && server.Snapshot(server.Count() - 1).tls_failed; }, 3000));
		Off();
		std::printf("RTMPS: live over TLS (address and name), a certificate that does not fit: \"%s\"\n", words.c_str());

		// No such file of certificates
		CHECK(Start(server.Url(true), "/nonexistent/ca.pem", error));
		CHECK(WaitFor([&] { words = Field(Stats(), "error"); return !words.empty(); }, 5000));
		CHECK(Has(words, "certificates to check the server with could not be read"));
		Off();
	}
	SSL_CTX_free(ctx);
	for(Cert *c : {&good, &other})
	{
		std::remove(c->file.c_str());
		X509_free(c->x509);
		EVP_PKEY_free(c->key);
	}
}

static void TestNobodyThere()
{
	// A port nobody listens on
	int s = socket(AF_INET, SOCK_STREAM, 0);
	sockaddr_in a{};
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	bind(s, reinterpret_cast<sockaddr *>(&a), sizeof(a));
	socklen_t len = sizeof(a);
	getsockname(s, reinterpret_cast<sockaddr *>(&a), &len);
	const int port = ntohs(a.sin_port);
	close(s);
	std::string error;
	const int64_t t0 = NowMs();
	CHECK(Start("rtmp://127.0.0.1:" + std::to_string(port) + "/live/" + kKey, nullptr, error));
	// Three tries (after 4 and 8 seconds), then it gives up
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_FAILED; }, 20000));
	const int64_t took = NowMs() - t0;
	CHECK(took >= 11000 && took <= 16000);
	const std::string s1 = Stats();
	CHECK(Field(s1, "error") == "The server refused the connection. Check the address.");
	CHECK(!ct_live_running());
	ct_live_shutdown();
	CHECK(ct_live_state() == CT_LIVE_FAILED); // stays said until the next start
	std::printf("nobody there: failed after three tries in %lld ms: done\n", static_cast<long long>(took));
}

// ---- the game in the upright picture

/** Where the game goes, with the numbers of the desktop's test (test/uprightpicture.cpp): a 640 x 360 game in 540 x 960. */
static void TestGameCut()
{
	const int gw = 640, gh = 360, W = 540, H = 960;
	// What the desktop's test sees there: how far right (red) and down (green) in the game, 0 to 255; -1 outside of its place
	auto at = [&](const ct_live_game &g, double x, double y) {
		ct_live_cut c;
		ct_live_game_cut(&g, W, H, gw, gh, &c);
		const double u = (x - c.x) / c.w, v = (y - c.y) / c.h;
		if(u < 0 || u > 1 || v < 0 || v > 1)
			return std::pair<double, double>(-1, -1);
		return std::pair<double, double>((c.sx + u * c.sw) * 255, (c.sy + v * c.sh) * 255);
	};
	auto near = [](std::pair<double, double> p, double r, double g) {
		const bool ok = std::abs(p.first - r) <= 1.5 && std::abs(p.second - g) <= 1.5;
		if(!ok)
			std::printf("    is %.1f %.1f, not %.1f %.1f\n", p.first, p.second, r, g);
		return ok;
	};
	ct_live_game g;
	ct_live_game_behind(&g); // fills it, cut around the middle
	CHECK(near(at(g, 0.5, 0.5), 128, 128));
	CHECK(near(at(g, 0.01, 0.01), 88, 3) && near(at(g, 0.99, 0.99), 167, 252));
	g.fx = 0; // held inside the game
	CHECK(near(at(g, 0.01, 0.5), 1, 128) && near(at(g, 0.99, 0.5), 80, 128));
	g.fx = g.fy = 1;
	g.zoom = 2;
	CHECK(near(at(g, 0.99, 0.99), 254, 254) && near(at(g, 0.01, 0.01), 215, 129));
	// Below the webcams
	ct_live_game_behind(&g);
	g.y = 0.4f;
	g.h = 0.6f;
	CHECK(at(g, 0.5, 0.38).first < 0 && near(at(g, 0.01, 0.41), 62, 5) && near(at(g, 0.99, 0.99), 194, 252));
	// All of it, in the middle of its place: 540 x 303.75
	g.h = 0.35f;
	g.whole = 1;
	CHECK(near(at(g, 0.01, 0.575), 3, 128) && near(at(g, 0.99, 0.575), 252, 128));
	ct_live_cut c;
	ct_live_game_cut(&g, W, H, gw, gh, &c);
	CHECK(std::abs(c.h * H - 303.75) < 0.1 && std::abs(c.y * H - (384 + (336 - 303.75) / 2)) < 0.1 && c.sw == 1 && c.sh == 1);
	// The wide picture: all of a 4:3 game between black bars; a zoom under 1 is none
	ct_live_game_wide(&g);
	ct_live_game_cut(&g, 1280, 720, 1024, 768, &c);
	CHECK(std::abs(c.x * 1280 - 160) < 0.1 && std::abs(c.w * 1280 - 960) < 0.1 && c.y == 0 && c.h == 1);
	ct_live_game_behind(&g);
	g.zoom = 0;
	ct_live_game_cut(&g, W, H, gw, gh, &c);
	CHECK(std::abs(c.sw * gw - 202.5) < 0.1 && c.sh == 1);
	std::printf("the game in the upright picture: filling it, another part, closer, below the webcams, whole: done\n");
}

// ---- several places at once

/** Every picture of this connection follows the one before it, the first is a key frame; pictures and sounds are this shape's (`upright`: from 100000 and 0x8000). */
static bool Whole(const ConnLog &log, bool upright)
{
	const auto pics = Pictures(log);
	if(pics.empty() || !pics[0].second)
		return false;
	for(size_t i = 0; i < pics.size(); i++)
	{
		if((pics[i].first >= 100000) != upright || (i && pics[i].first != pics[i - 1].first + 1))
			return false;
	}
	for(const Msg &m : log.media)
	{
		if(m.type == 8 && m.body.size() > 5 && m.body[1] == 1 && ((m.body[4] & 0x80) != 0) != upright)
			return false;
	}
	return TimesInOrder(log) && log.media.size() > 2 && log.media[2].ts < 1000;
}

/** The parameter sets in the connection's first AVC header are these. */
static bool HeaderIs(const ConnLog &log, const std::vector<uint8_t> &with)
{
	const std::vector<uint8_t> sps = Bare(with);
	for(const Msg &m : log.media)
		if(m.type == 9 && m.body.size() > 13 + sps.size() && m.body[1] == 0)
			return std::equal(sps.begin(), sps.end(), m.body.begin() + 13);
	return false;
}

static void Feed(bool on, size_t size = 400)
{
	if(!on)
	{
		feeder.Stop();
		upright_feeder.Stop();
		return;
	}
	feeder.next_id = 0;
	feeder.allow_key = feeder.want_key = true;
	upright_feeder.shape = CT_LIVE_UPRIGHT;
	upright_feeder.next_id = 100000;
	upright_feeder.want_key = true;
	feeder.Start(size);
	upright_feeder.Start(size);
}

static std::string Base64(const std::vector<int16_t> &pcm)
{
	static const char *kChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const uint8_t *data = reinterpret_cast<const uint8_t *>(pcm.data());
	const size_t size = pcm.size() * 2;
	std::string out;
	for(size_t i = 0; i < size; i += 3)
	{
		const uint32_t v = static_cast<uint32_t>(data[i] << 16 | (i + 1 < size ? data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0));
		out += {kChars[v >> 18], kChars[v >> 12 & 63], i + 1 < size ? kChars[v >> 6 & 63] : '=', i + 2 < size ? kChars[v & 63] : '='};
	}
	return out;
}

/** A piece of a page's sound as web/js/live/pagesound.js says it. */
static std::string Piece(const std::string &tap, int rate, const std::vector<int16_t> &pcm)
{
	return "ctpage1|s|" + tap + "|" + std::to_string(rate) + "|" + std::to_string(pcm.size() / 2) + "|" + Base64(pcm);
}

static int Say(const char *source, const std::string &message, float gain = 1.0f, unsigned shapes = 3, bool here = false)
{
	return ct_live_page(source, message.data(), message.size(), gain, shapes, here);
}

/** How strong a tone is in stereo sound at 48 kHz, 0..1 of full (one bin of a Fourier transform). */
static double Tone(const std::vector<int16_t> &pcm, double hz)
{
	double re = 0, im = 0;
	const size_t n = pcm.size() / 2;
	for(size_t i = 0; i < n; i++)
	{
		const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / n), v = pcm[i * 2] / 32768.0 * w;
		re += v * std::cos(2 * M_PI * hz * i / 48000);
		im += v * std::sin(2 * M_PI * hz * i / 48000);
	}
	return n ? std::sqrt(re * re + im * im) / n * 4 : 0;
}

/** What a page says that is not a piece of its sound: the cases of the desktop's test/websources.cpp. */
static void TestPageWords()
{
	const std::vector<int16_t> pcm(512 * 2, 5);
	CHECK(Say("p", "something else on the console") == CT_LIVE_PAGE_NONE);
	CHECK(Say("p", Piece("a", 48000, pcm)) == CT_LIVE_PAGE_SOUND);
	CHECK(Say("p", Piece("a", 48000, pcm), 0) == CT_LIVE_PAGE_SOUND);
	CHECK(Say("", Piece("a", 48000, pcm)) == CT_LIVE_PAGE_NONE);
	CHECK(Say("p", Piece("abcdefghijklmnopqrstuvwxyz", 48000, pcm)) == CT_LIVE_PAGE_NONE);
	CHECK(Say("p", Piece("a", 48000, std::vector<int16_t>(16385 * 2, 1))) == CT_LIVE_PAGE_NONE);
	for(const char *bad : {"", "ctpage1", "ctpage1|", "ctpage1|s", "ctpage1|s|a|48000|512|AAAA", "ctpage1|s|a|1|1|AAAAAA==", "ctpage1|s||48000|1|AAAAAA==",
			"ctpage1|s|a|48000|-1|", "ctpage1|s|a|48000|99999999|AAAA", "ctpage1|x|1", "ctpage1|s|a|48000|1|AAAAAA=A", "ctpage1|s|a|48000|1|AAAAAAAA",
			"ctpage1|s|a|48000|1|AA*AAA==", "ctpage1|s|a|48000|1|AAAAAA==|x", "ctpage1|s|a|48000|1|AAAAA|=="})
		CHECK(Say("p", bad) == CT_LIVE_PAGE_NONE);
	CHECK(Say("p", "ctpage1|s|a|48000|1|AAAAAA==") == CT_LIVE_PAGE_SOUND);
	CHECK(Say("p", "ctpage1|d|site") == CT_LIVE_PAGE_DEAF);
	CHECK(ct_live_page(nullptr, "ctpage1|d|site", 14, 1, 3, 0) == CT_LIVE_PAGE_NONE && ct_live_page("p", nullptr, 14, 1, 3, 0) == CT_LIVE_PAGE_NONE);

	// On this device, without a stream: what comes, at its level; then quiet, and the app may close its output
	std::vector<int16_t> out(480 * 2);
	auto pull = [&] { std::fill(out.begin(), out.end(), static_cast<int16_t>(77)); return ct_live_pages_here(out.data(), 480); };
	CHECK(pull() == 0 && std::all_of(out.begin(), out.end(), [](int16_t v) { return v == 0; }));
	for(int i = 0; i < 4; i++)
		CHECK(Say("p", Piece("b", 48000, std::vector<int16_t>(2048 * 2, 4000)), 1.5f, 0, true) == CT_LIVE_PAGE_SOUND);
	for(int i = 0; i < 17; i++)
		CHECK(pull() == 1 && std::all_of(out.begin(), out.end(), [](int16_t v) { return std::abs(v - 6000) <= 2; }));
	for(int i = 0; i < 4; i++)
		pull();
	CHECK(pull() == 1 && std::all_of(out.begin(), out.end(), [](int16_t v) { return v == 0; }));
	CHECK(ct_live_pages_here(nullptr, 10) == 0);
	// The chat's voice comes out with them: one channel, at a rate of its own
	const std::vector<int16_t> voice(960, 4000);
	for(int i = 0; i < 4; i++)
		ct_live_voice(voice.data(), voice.size(), 1, 24000, 0.5f, 0, 1);
	pull();
	for(int i = 0; i < 12; i++)
		CHECK(pull() == 1 && std::all_of(out.begin(), out.end(), [](int16_t v) { return std::abs(v - 2000) <= 2; }));
	ct_live_voice(nullptr, 10, 1, 24000, 1, 0, 1);
	ct_live_voice(voice.data(), voice.size(), 3, 24000, 1, 0, 1);
	ct_live_voice(voice.data(), voice.size(), 1, 0, 1, 0, 1);
	std::printf("what a web page says of its sound: done\n");
}

/** While live to a wide and an upright place: a page's sound goes where it shows, at its pitch and its own rate. */
static void TestPages()
{
	std::atomic<bool> quit{false};
	auto page = [&](const char *source, int rate, double hz, float gain, unsigned shapes, bool here) {
		double at = 0;
		std::vector<int16_t> pcm(2048 * 2);
		auto next = Clock::now();
		for(size_t n = 1; !quit; n++)
		{
			for(size_t i = 0; i < 2048; i++, at += hz / rate)
				pcm[i * 2] = pcm[i * 2 + 1] = static_cast<int16_t>(8000 * std::sin(2 * M_PI * at));
			CHECK(Say(source, Piece("t1", rate, pcm), gain, shapes, here) == CT_LIVE_PAGE_SOUND);
			std::this_thread::sleep_until(next + std::chrono::microseconds(static_cast<int64_t>(n * 2048 * 1e6 / rate)));
		}
	};
	auto last = [&](bool upright) {
		std::lock_guard<std::mutex> lock(app.mutex);
		if(upright)
			return app.upright;
		return app.blocks.empty() ? std::vector<int16_t>() : app.blocks.back().pcm;
	};
	// 440 Hz from a page at 44.1 kHz on the upright picture alone, twice as loud; 1000 Hz at 48 kHz on both, here too
	std::thread one([&] { page("goal", 44100, 440, 2.0f, 1u << CT_LIVE_UPRIGHT, false); });
	std::thread two([&] { page("alerts", 48000, 1000, 1.0f, 3, true); });
	const double loud = 16000 / 32768.0, plain = 8000 / 32768.0;
	int good = 0, good_here = 0;
	const auto from = Clock::now();
	for(int i = 0; i < 150; i++)
	{
		std::this_thread::sleep_until(from + std::chrono::milliseconds(20 * (i + 1)));
		std::vector<int16_t> out(960 * 2);
		ct_live_pages_here(out.data(), 960);
		if(i < 25)
			continue;
		good_here += std::abs(Tone(out, 1000) - plain) < 0.05 && Tone(out, 440) < 0.02 ? 1 : 0;
		const std::vector<int16_t> wide = last(false), upright = last(true);
		const bool is = std::abs(Tone(wide, 1000) - plain) < 0.05 && Tone(wide, 440) < 0.02 && std::abs(Tone(upright, 1000) - plain) < 0.05
			&& std::abs(Tone(upright, 440) - loud) < 0.05;
		good += is ? 1 : 0;
	}
	CHECK(good > 115 && good_here > 115);
	quit = true;
	one.join();
	two.join();
	CHECK(WaitFor([&] { return Tone(last(true), 440) < 0.001 && Tone(last(false), 1000) < 0.001; }, 3000));
	std::printf("web pages in the mix, %d and here %d of 125 blocks as they should be: done\n", good, good_here);

	// A busy device hands the pieces on in bunches, 300 ms apart: at first the sound has gaps, then it waits for as long
	std::this_thread::sleep_for(std::chrono::milliseconds(700)); // (an own pause, not lateness)
	quit = false;
	std::thread bunches([&] {
		double at = 0;
		const auto from = Clock::now();
		for(size_t sent = 0; !quit;)
		{
			const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count();
			for(; sent * 2048 * 1000 / 48000 < static_cast<size_t>(now); sent++)
			{
				std::vector<int16_t> pcm(2048 * 2);
				for(size_t i = 0; i < 2048; i++, at += 1000.0 / 48000)
					pcm[i * 2] = pcm[i * 2 + 1] = static_cast<int16_t>(8000 * std::sin(2 * M_PI * at));
				Say("late", Piece("b", 48000, pcm), 1, 3, true);
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(300));
		}
	});
	good = good_here = 0;
	const auto start = Clock::now();
	for(int i = 0; i < 200; i++)
	{
		std::this_thread::sleep_until(start + std::chrono::milliseconds(20 * (i + 1)));
		std::vector<int16_t> out(960 * 2);
		ct_live_pages_here(out.data(), 960);
		if(i < 100)
			continue;
		good_here += std::abs(Tone(out, 1000) - plain) < 0.05 ? 1 : 0;
		good += std::abs(Tone(last(false), 1000) - plain) < 0.05 && std::abs(Tone(last(true), 1000) - plain) < 0.05 ? 1 : 0;
	}
	quit = true;
	bunches.join();
	CHECK(good > 92 && good_here > 92);
	std::printf("a page whose sound comes in bunches, %d and here %d of 100 blocks without a gap: done\n", good, good_here);
	// A sound shorter than what is kept by now is not swallowed
	CHECK(WaitFor([&] { return Tone(last(false), 1000) < 0.001; }, 3000));
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	{
		std::vector<int16_t> pcm(2048 * 2);
		for(size_t i = 0; i < 2048; i++)
			pcm[i * 2] = pcm[i * 2 + 1] = static_cast<int16_t>(8000 * std::sin(2 * M_PI * i / 48.0));
		Say("late", Piece("b", 48000, pcm), 1, 3, false);
	}
	CHECK(WaitFor([&] { return Tone(last(false), 1000) > 0.1; }, 1000));
	// A page that makes ever new sounds does no harm (the last here: they take every place)
	for(int i = 0; i < 200; i++)
		Say("many", Piece(std::to_string(i), 48000, std::vector<int16_t>(4096, 0)), 1, 3, true);
}

static void TestPlaces()
{
	Server twitch(nullptr), youtube(nullptr), tiktok(nullptr);
	std::string error;
	CHECK(StartAt({{"twitch", twitch.Url(), CT_LIVE_WIDE}, {"youtube", youtube.Url(), CT_LIVE_WIDE}, {"tiktok", tiktok.Url(), CT_LIVE_UPRIGHT}}, nullptr, error));
	CHECK(ct_live_uses(CT_LIVE_WIDE) && ct_live_uses(CT_LIVE_UPRIGHT) && !ct_live_uses(2) && !ct_live_uses(-1));
	Feed(true);
	auto pictures = [](Server &s, size_t conn) { return s.Snapshot(conn).Pictures(); };
	CHECK(WaitFor([&] { return pictures(twitch, 0) > 80 && pictures(youtube, 0) > 80 && pictures(tiktok, 0) > 80; }, 15000));
	std::string s = Stats();
	CHECK(Field(s, "state") == "live" && ct_live_state() == CT_LIVE_LIVE && Field(s, "error").empty());
	CHECK(Field(s, "server") == "rtmp://127.0.0.1:" + std::to_string(twitch.port));
	for(const char *id : {"twitch", "youtube", "tiktok"})
	{
		const std::string p = Place(s, id);
		CHECK(Field(p, "state") == "live" && Field(p, "error").empty() && Number(p, "dropped") == 0 && Number(p, "reconnects") == 0);
		CHECK(Field(p, "shape") == (std::string(id) == "tiktok" ? "upright" : "wide"));
		CHECK(Number(p, "kbps") > 50 && Number(p, "seconds") >= 1);
	}
	CHECK(Number(s, "kbps") >= Number(Place(s, "twitch"), "kbps") + Number(Place(s, "tiktok"), "kbps"));
	// Both wide places take the same pictures: counted once
	CHECK(Number(s, "frames") <= static_cast<long>(feeder.next_id + upright_feeder.next_id - 100000));
	// Each place gets its shape's pictures only, with their own parameter sets and size, and all of the sound
	{
		const ConnLog t = twitch.Snapshot(0), y = youtube.Snapshot(0), k = tiktok.Snapshot(0);
		CHECK(Whole(t, false) && Whole(y, false) && Whole(k, true));
		CHECK(HeaderIs(t, kSps1) && HeaderIs(y, kSps1) && HeaderIs(k, kSps2));
		CHECK(t.Sounds() > 80 && y.Sounds() > 80 && k.Sounds() > 80);
		std::map<std::string, std::string> mt = t.meta.props, mk = k.meta.props;
		CHECK(mt["width"] == "1280" && mt["height"] == "720" && mt["framerate"] == "30" && mt["videodatarate"] == "2500");
		CHECK(mk["width"] == "1080" && mk["height"] == "1920" && mk["framerate"] == "60" && mk["videodatarate"] == "4000" && mk["audiodatarate"] == "160");
	}

	// An alert that shows on one picture is heard there alone; the rest of the sound is in both
	{
		SoundFeed feed;
		feed.game_l = feed.game_r = 4000;
		feed.Start();
		auto upright_is = [](int value, int ms = 2500) {
			return WaitFor([&] {
				std::lock_guard<std::mutex> lock(app.mutex);
				return !app.upright.empty() && std::all_of(app.upright.begin(), app.upright.end(), [&](int16_t v) { return std::abs(v - value) <= 16; });
			}, ms);
		};
		CHECK(MixIs(4000, 4000) && upright_is(4000));
		std::vector<int16_t> alert(14400 * 2, 2000);
		ct_live_pcm(CT_LIVE_EFFECT, 1 << CT_LIVE_UPRIGHT, alert.data(), 14400, 2, 48000);
		CHECK(upright_is(6000));
		CHECK(!MixIs(6000, 6000, 1, 500) && upright_is(4000));
		ct_live_pcm(CT_LIVE_EFFECT, 1 << CT_LIVE_WIDE, alert.data(), 14400, 2, 48000);
		CHECK(MixIs(6000, 6000));
		CHECK(!upright_is(6000, 500) && MixIs(4000, 4000));
		ct_live_pcm(CT_LIVE_EFFECT, 3, alert.data(), 14400, 2, 48000);
		CHECK(upright_is(6000) && MixIs(6000, 6000, 1));
		CHECK(MixIs(4000, 4000));
		feed.Stop();
	}
	TestPages();

	// The upright one is taken away: it hears a goodbye, the others do not notice
	ct_live_remove_place("tiktok");
	CHECK(!ct_live_uses(CT_LIVE_UPRIGHT) && ct_live_uses(CT_LIVE_WIDE)); // no more upright pictures are drawn for it
	CHECK(WaitFor([&] { const ConnLog l = tiktok.Snapshot(0); return l.closed && l.HasCommand("FCUnpublish") && l.HasCommand("deleteStream"); }, 5000));
	CHECK(!tiktok.Snapshot(0).broken);
	CHECK(WaitFor([] { return Of("tiktok") == "?"; }, 3000));
	{
		int before;
		{
			std::lock_guard<std::mutex> lock(app.mutex);
			before = app.upright_blocks;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		std::lock_guard<std::mutex> lock(app.mutex);
		CHECK(app.upright_blocks == before); // no sound is made for it either
	}
	const size_t then = pictures(twitch, 0);
	CHECK(WaitFor([&] { return pictures(twitch, 0) > then + 30; }, 4000));

	// It comes back while live, with a key frame first
	CHECK(ct_live_set_place("tiktok", tiktok.Url().c_str(), CT_LIVE_UPRIGHT));
	CHECK(ct_live_uses(CT_LIVE_UPRIGHT));
	CHECK(WaitFor([&] { return pictures(tiktok, 1) > 20; }, 5000));
	CHECK(Whole(tiktok.Snapshot(1), true) && Of("tiktok") == "live");

	// Switched off and on again while the goodbye is still being said
	ct_live_remove_place("tiktok");
	CHECK(ct_live_set_place("tiktok", tiktok.Url().c_str(), CT_LIVE_UPRIGHT));
	CHECK(WaitFor([&] { return pictures(tiktok, 2) > 20; }, 8000));
	CHECK(Whole(tiktok.Snapshot(2), true) && tiktok.Snapshot(1).HasCommand("deleteStream"));

	// Set as it is: nothing happens. Another key: this place connects anew at once
	CHECK(ct_live_set_place("youtube", youtube.Url().c_str(), CT_LIVE_WIDE));
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(youtube.Count() == 1);
	const int64_t t0 = NowMs();
	const std::string other = youtube.Url() + "_new";
	CHECK(ct_live_set_place("youtube", other.c_str(), CT_LIVE_WIDE));
	CHECK(WaitFor([&] { return pictures(youtube, 1) > 10; }, 4000));
	CHECK(youtube.Snapshot(1).accepted_ms - t0 < 1500);
	CHECK(youtube.Snapshot(1).commands.back().amf.strings.size() > 1 && youtube.Snapshot(1).commands.back().amf.strings[1] == std::string(kKey) + "_new");
	CHECK(Whole(youtube.Snapshot(1), false));

	// The other shape: the wide connection ends, an upright one begins
	CHECK(ct_live_set_place("youtube", other.c_str(), CT_LIVE_UPRIGHT));
	CHECK(WaitFor([&] { return pictures(youtube, 2) > 20; }, 8000));
	CHECK(Whole(youtube.Snapshot(2), true) && HeaderIs(youtube.Snapshot(2), kSps2));
	CHECK(Field(Place(Stats(), "youtube"), "shape") == "upright");

	// Twitch never noticed any of it
	CHECK(twitch.Count() == 1 && Whole(twitch.Snapshot(0), false) && Number(Place(Stats(), "twitch"), "dropped") == 0);

	// One after the other leaves; with the last one the stream is over, and nothing is wrong
	ct_live_remove_place("twitch");
	CHECK(WaitFor([] { return Of("twitch") == "?"; }, 5000));
	CHECK(ct_live_state() == CT_LIVE_LIVE && !ct_live_uses(CT_LIVE_WIDE));
	ct_live_remove_place("tiktok");
	ct_live_remove_place("youtube");
	CHECK(WaitFor([] { return ct_live_state() == CT_LIVE_OFF; }, 5000));
	CHECK(!ct_live_running() && Field(Stats(), "error").empty() && !Has(Stats(), "tiktok"));
	CHECK(!ct_live_set_place("twitch", twitch.Url().c_str(), CT_LIVE_WIDE)); // nothing runs any more
	CHECK(WaitFor([&] { return youtube.Snapshot(2).HasCommand("deleteStream") && tiktok.Snapshot(2).HasCommand("deleteStream"); }, 3000));
	Off();
	Feed(false);
	std::printf("several places: each its shape's pictures, joining, leaving, another key, another shape, the last one ends it: done\n");
}

static void TestPlaceRefused()
{
	Server twitch(nullptr), tiktok(nullptr);
	tiktok.reject = std::string("Stream key ") + kKey + " is not valid";
	std::string error;
	CHECK(!StartAt({{"a", "nonsense", CT_LIVE_WIDE}, {"b", "", CT_LIVE_UPRIGHT}}, nullptr, error)); // none can be used
	CHECK(Has(error, "The address is not one the app can use"));
	CHECK(!StartAt({}, nullptr, error));
	CHECK(StartAt({{"mine", std::string("http://example.com/live/") + kKey, CT_LIVE_WIDE}, {"twitch", twitch.Url(), CT_LIVE_WIDE},
		{"tiktok", tiktok.Url(), CT_LIVE_UPRIGHT}}, nullptr, error));
	Feed(true);
	// The one whose address is none has failed at once and says why, the others go on
	CHECK(WaitFor([] { return Of("mine") == "failed" && Of("twitch") == "live"; }, 5000));
	CHECK(Has(Field(Place(Stats(), "mine"), "error"), "The address is not one the app can use"));
	// The refused key is given up after three tries (4 and 8 seconds apart)
	CHECK(WaitFor([] { return Of("tiktok") == "failed"; }, 20000));
	CHECK(tiktok.Count() == 3);
	const std::string s = Stats();
	CHECK(Field(s, "state") == "live" && ct_live_running());
	CHECK(Has(Field(Place(s, "tiktok"), "error"), "is not valid") && !Has(s, kKey));
	CHECK(Has(Field(s, "error"), "is not valid"));
	CHECK(!ct_live_uses(CT_LIVE_UPRIGHT) && ct_live_uses(CT_LIVE_WIDE)); // nobody left who takes the upright picture
	CHECK(twitch.Count() == 1 && Whole(twitch.Snapshot(0), false));
	// Tried again with the same key, which works now
	{
		std::lock_guard<std::mutex> lock(tiktok.mutex);
		tiktok.reject.clear();
	}
	CHECK(ct_live_set_place("tiktok", tiktok.Url().c_str(), CT_LIVE_UPRIGHT));
	CHECK(ct_live_uses(CT_LIVE_UPRIGHT)); // at once
	CHECK(WaitFor([&] { return tiktok.Snapshot(3).Pictures() > 20; }, 5000));
	CHECK(Whole(tiktok.Snapshot(3), true) && Field(Place(Stats(), "tiktok"), "error").empty());

	// This device cannot make the upright picture: those places say so, the others go on
	const char *none = "This device's video encoder cannot make a second picture.";
	ct_live_no_picture(CT_LIVE_UPRIGHT, none);
	CHECK(Of("tiktok") == "failed" && Field(Place(Stats(), "tiktok"), "error") == none);
	CHECK(!ct_live_uses(CT_LIVE_UPRIGHT) && ct_live_state() == CT_LIVE_LIVE);
	CHECK(WaitFor([&] { return tiktok.Snapshot(3).HasCommand("deleteStream"); }, 3000)); // it says goodbye there
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	CHECK(Of("tiktok") == "failed" && tiktok.Count() == 4);
	CHECK(ct_live_set_place("tiktok", tiktok.Url().c_str(), CT_LIVE_UPRIGHT)); // "Try again"
	CHECK(WaitFor([&] { return tiktok.Snapshot(4).Pictures() > 10; }, 5000));
	CHECK(twitch.Count() == 1 && Whole(twitch.Snapshot(0), false));

	// Nobody is left who can: the stream has failed, and says each one's reason until the next start
	ct_live_no_picture(CT_LIVE_UPRIGHT, none);
	ct_live_no_picture(CT_LIVE_WIDE, "This device's video encoder (H.264) could not start.");
	CHECK(ct_live_state() == CT_LIVE_FAILED && !ct_live_running());
	ct_live_shutdown();
	const std::string end = Stats();
	CHECK(Field(end, "state") == "failed" && !Field(end, "error").empty());
	CHECK(Field(Place(end, "tiktok"), "error") == none && Field(Place(end, "twitch"), "state") == "failed");
	Feed(false);
	std::printf("a place refused, an address that is none, a picture the device cannot make: the others go on: done\n");
}

static void TestPlaceSlow()
{
	Server twitch(nullptr), slow(nullptr, 4096);
	std::string error;
	CHECK(StartAt({{"twitch", twitch.Url(), CT_LIVE_WIDE}, {"slow", slow.Url(), CT_LIVE_WIDE}}, nullptr, error));
	CHECK(WaitFor([] { return Of("twitch") == "live" && Of("slow") == "live"; }, 5000));
	Feed(true, 60000);
	CHECK(WaitFor([&] { return twitch.Snapshot(0).Pictures() > 10 && slow.Snapshot(0).Pictures() > 10; }, 8000));
	slow.pause = true;
	CHECK(WaitFor([] { return Number(Place(Stats(), "slow"), "dropped") > 10; }, 20000));
	const size_t then = twitch.Snapshot(0).Pictures();
	CHECK(WaitFor([&] { return twitch.Snapshot(0).Pictures() > then + 60; }, 6000));
	std::string s = Stats();
	CHECK(Number(Place(s, "twitch"), "dropped") == 0 && Number(s, "dropped") == Number(Place(s, "slow"), "dropped"));
	CHECK(Whole(twitch.Snapshot(0), false));
	// It reads again: on from a key frame, without a hole a viewer would see
	slow.pause = false;
	const uint32_t from = feeder.next_id;
	CHECK(WaitFor([&] { const auto p = Pictures(slow.Snapshot(0)); return !p.empty() && p.back().first > from + 5; }, 15000));
	const auto pics = Pictures(slow.Snapshot(0));
	for(size_t i = 1; i < pics.size(); i++)
		CHECK(pics[i].first == pics[i - 1].first + 1 || pics[i].second);
	CHECK(slow.Count() == 1);
	slow.pause = true;
	const long dropped = Number(Place(Stats(), "slow"), "dropped");
	CHECK(WaitFor([&] { return Number(Place(Stats(), "slow"), "dropped") > dropped; }, 20000));
	// Stopped with one stuck: no longer than for one alone
	const int64_t t0 = NowMs();
	ct_live_stop();
	CHECK(WaitFor([&] { return twitch.Snapshot(0).HasCommand("deleteStream"); }, 3000));
	ct_live_shutdown();
	const int64_t took = NowMs() - t0;
	CHECK(took < 7000);
	Feed(false);
	slow.pause = false;
	Off();
	std::printf("a slow place drops alone; ended with it stuck after %lld ms: done\n", static_cast<long long>(took));
}

static void TestPlaceLost()
{
	Server twitch(nullptr), youtube(nullptr);
	youtube.drop_after = 20;
	std::string error;
	CHECK(StartAt({{"twitch", twitch.Url(), CT_LIVE_WIDE}, {"youtube", youtube.Url(), CT_LIVE_WIDE}}, nullptr, error));
	Feed(true);
	bool other_live = true;
	CHECK(WaitFor([&] {
		if(Of("youtube") == "reconnecting")
			other_live = other_live && Of("twitch") == "live" && ct_live_state() == CT_LIVE_LIVE;
		return youtube.Snapshot(1).Pictures() > 20;
	}, 12000));
	CHECK(other_live && Whole(youtube.Snapshot(1), false));
	CHECK(twitch.Count() == 1 && Whole(twitch.Snapshot(0), false));
	const std::string s = Stats();
	CHECK(Number(Place(s, "youtube"), "reconnects") == 1 && Number(Place(s, "twitch"), "reconnects") == 0 && Number(s, "reconnects") == 1);
	CHECK(Number(s, "seconds") >= Number(Place(s, "youtube"), "seconds") + 2); // since the first place was live
	Off();
	Feed(false);
	std::printf("one place's lost connection is made again, the other's holds: done\n");
}

// ---- To a real server: ctlive-test --to <rtmp url> <file.h264> <file.aac>
// Streams a real H.264 elementary stream (Annex B, an access unit delimiter before each picture, no
// B-frames) and real AAC-LC (ADTS, 48 kHz stereo) in real time to `url`, as an app would: CI makes both
// with ffmpeg, lets ffmpeg listen and decodes what it received.

static std::vector<uint8_t> ReadFile(const char *path)
{
	std::vector<uint8_t> data;
	if(FILE *f = std::fopen(path, "rb"))
	{
		uint8_t buf[65536];
		size_t n;
		while((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
			data.insert(data.end(), buf, buf + n);
		std::fclose(f);
	}
	return data;
}

/** Access units of an Annex B stream, each starting at its delimiter (NAL type 9). */
static std::vector<std::vector<uint8_t>> AccessUnits(const std::vector<uint8_t> &es)
{
	std::vector<size_t> starts; // where each start code begins
	for(size_t i = 0; i + 3 < es.size(); i++)
	{
		if(es[i] == 0 && es[i + 1] == 0 && es[i + 2] == 1)
		{
			const size_t at = i > 0 && es[i - 1] == 0 ? i - 1 : i;
			if((es[i + 3] & 0x1f) == 9)
				starts.push_back(at);
			i += 2;
		}
	}
	std::vector<std::vector<uint8_t>> units;
	for(size_t k = 0; k < starts.size(); k++)
	{
		const size_t end = k + 1 < starts.size() ? starts[k + 1] : es.size();
		units.emplace_back(es.begin() + starts[k], es.begin() + end);
	}
	return units;
}

static bool HasIdr(const std::vector<uint8_t> &au)
{
	for(size_t i = 0; i + 3 < au.size(); i++)
	{
		if(au[i] == 0 && au[i + 1] == 0 && au[i + 2] == 1 && (au[i + 3] & 0x1f) == 5)
			return true;
	}
	return false;
}

/** Raw AAC frames of an ADTS stream. */
static std::vector<std::vector<uint8_t>> AdtsFrames(const std::vector<uint8_t> &adts)
{
	std::vector<std::vector<uint8_t>> frames;
	size_t i = 0;
	while(i + 7 <= adts.size() && adts[i] == 0xff && (adts[i + 1] & 0xf0) == 0xf0)
	{
		const size_t header = (adts[i + 1] & 1) ? 7 : 9;
		const size_t length = ((adts[i + 3] & 3) << 11) | (adts[i + 4] << 3) | (adts[i + 5] >> 5);
		if(length < header || i + length > adts.size())
			break;
		frames.emplace_back(adts.begin() + i + header, adts.begin() + i + length);
		i += length;
	}
	return frames;
}

static int StreamTo(const char *url, const char *h264_path, const char *aac_path)
{
	const auto units = AccessUnits(ReadFile(h264_path));
	const auto sounds = AdtsFrames(ReadFile(aac_path));
	std::printf("to a real server: %zu pictures, %zu AAC frames\n", units.size(), sounds.size());
	if(units.empty() || sounds.empty() || !HasIdr(units[0]))
	{
		std::printf("FAILED: the files are not what the test needs\n");
		return 1;
	}
	char error[256] = {};
	const ct_live_picture pictures[CT_LIVE_SHAPES] = {{1280, 720, 30, 3000}, {1080, 1920, 30, 4000}};
	const ct_live_place place = {"test", url, CT_LIVE_WIDE};
	if(!ct_live_start(pictures, 160, nullptr, &place, 1, error, sizeof(error)))
	{
		std::printf("FAILED to start: %s\n", error);
		return 1;
	}
	if(!WaitFor([] { return ct_live_state() == CT_LIVE_LIVE; }, 10000))
	{
		char stats[2048];
		ct_live_stats_json(stats, sizeof(stats));
		std::printf("FAILED: not on air: %s\n", stats);
		ct_live_shutdown();
		return 1;
	}
	// In real time on the stream's clock, as an app hands them over
	const int64_t t0 = ct_live_clock_ms();
	size_t v = 0, a = 0;
	while(v < units.size() || a < sounds.size())
	{
		const int64_t video_at = static_cast<int64_t>(v) * 1000 / 30;
		const int64_t audio_at = static_cast<int64_t>(a) * 1024 * 1000 / 48000;
		const bool video_next = v < units.size() && (a >= sounds.size() || video_at <= audio_at);
		const int64_t due = video_next ? video_at : audio_at;
		while(ct_live_clock_ms() - t0 < due)
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		if(video_next)
		{
			ct_live_video(CT_LIVE_WIDE, units[v].data(), units[v].size(), t0 + video_at, HasIdr(units[v]) ? 1 : 0);
			v++;
		}
		else
		{
			ct_live_audio(CT_LIVE_WIDE, sounds[a].data(), sounds[a].size(), t0 + audio_at);
			a++;
		}
	}
	char stats[2048];
	ct_live_stats_json(stats, sizeof(stats));
	std::printf("sent: %s\n", stats);
	const bool none_dropped = Number(stats, "dropped") == 0;
	ct_live_shutdown();
	if(!none_dropped)
	{
		std::printf("FAILED: pictures were left out\n");
		return 1;
	}
	std::printf("ctlive-test --to: done\n");
	return 0;
}

int main(int argc, char **argv)
{
	signal(SIGPIPE, SIG_IGN);
	if(argc == 5 && std::strcmp(argv[1], "--to") == 0)
		return StreamTo(argv[2], argv[3], argv[4]);
	ct_live_callbacks cb{};
	cb.audio = OnAudio;
	cb.keyframe = OnKeyframe;
	cb.video_config = OnVideoConfig;
	cb.video_frame = OnVideoFrame;
	ct_live_set_callbacks(&cb);

	TestWords();
	TestPageWords();
	TestPlain();
	TestReconnect();
	TestLateEncoder();
	TestStopSendsTheRest();
	TestBacklog();
	TestRefusedKey();
	TestTls();
	TestNobodyThere();
	TestGameCut();
	TestPlaces();
	TestPlaceRefused();
	TestPlaceSlow();
	TestPlaceLost();

	for(const std::string &s : said)
		CHECK(!Has(s, kKey));
	std::printf("the key never in the words: %zu checked\n", said.size());

	if(failures)
	{
		std::printf("%d check(s) FAILED\n", failures);
		return 1;
	}
	std::printf("ctlive-test: all passed\n");
	return 0;
}
