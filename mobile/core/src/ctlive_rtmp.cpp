// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The live stream's connection: FLV over RTMP, or over RTMPS (TLS by OpenSSL, the server's certificate
// and name checked), as FFmpeg's rtmp(s) output does it for the desktop app: the plain handshake,
// connect, releaseStream, FCPublish, createStream, publish, then the pictures and the sound as RTMP
// messages. The stream key is the publish name: it never goes into a word the player sees.

#include "ctlive_internal.h"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509_vfy.h>
#include <openssl/x509v3.h>

#include <algorithm>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace ctlive {

namespace {

constexpr int kConnectTimeoutMs = 10000;
constexpr int kAnswerTimeoutMs = 10000;
/** No progress sending for this long: the connection is lost (FFmpeg's rw_timeout on the desktop). */
constexpr int kSendTimeoutMs = 15000;
constexpr uint32_t kOutChunk = 4096;

constexpr int kCsidControl = 2;
constexpr int kCsidCommand = 3;
constexpr int kCsidAudio = 4;
constexpr int kCsidVideo = 6;
constexpr int kCsidData = 5;

uint64_t NowMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

void Be16(std::vector<uint8_t> &o, uint32_t v) { o.push_back(static_cast<uint8_t>(v >> 8)); o.push_back(static_cast<uint8_t>(v)); }
void Be24(std::vector<uint8_t> &o, uint32_t v) { o.push_back(static_cast<uint8_t>(v >> 16)); Be16(o, v); }
void Be32(std::vector<uint8_t> &o, uint32_t v) { o.push_back(static_cast<uint8_t>(v >> 24)); Be24(o, v); }
uint32_t ReadBe(const uint8_t *p, int n)
{
	uint32_t v = 0;
	for(int i = 0; i < n; i++)
		v = (v << 8) | p[i];
	return v;
}

// ---- AMF0, as much as publishing needs

void AmfNumber(std::vector<uint8_t> &o, double v)
{
	o.push_back(0x00);
	uint64_t bits;
	std::memcpy(&bits, &v, 8);
	for(int i = 7; i >= 0; i--)
		o.push_back(static_cast<uint8_t>(bits >> (i * 8)));
}
void AmfBool(std::vector<uint8_t> &o, bool v) { o.push_back(0x01); o.push_back(v ? 1 : 0); }
void AmfKey(std::vector<uint8_t> &o, const std::string &s)
{
	Be16(o, static_cast<uint32_t>(s.size()));
	o.insert(o.end(), s.begin(), s.end());
}
void AmfString(std::vector<uint8_t> &o, const std::string &s) { o.push_back(0x02); AmfKey(o, s); }
void AmfNull(std::vector<uint8_t> &o) { o.push_back(0x05); }
void AmfObjectEnd(std::vector<uint8_t> &o) { o.push_back(0); o.push_back(0); o.push_back(0x09); }

/** Reads one AMF0 value; strings of objects (one level deep is enough) go to `props`. */
bool AmfSkip(const uint8_t *&p, const uint8_t *end, std::vector<double> *numbers, std::map<std::string, std::string> *props,
	std::string *text, int depth)
{
	if(p >= end || depth > 8)
		return false;
	const uint8_t marker = *p++;
	auto read_key = [&](std::string &out) {
		if(end - p < 2)
			return false;
		const uint32_t n = ReadBe(p, 2);
		p += 2;
		if(static_cast<uint32_t>(end - p) < n)
			return false;
		out.assign(reinterpret_cast<const char *>(p), n);
		p += n;
		return true;
	};
	auto read_props = [&]() {
		for(;;)
		{
			if(end - p >= 3 && p[0] == 0 && p[1] == 0 && p[2] == 0x09)
			{
				p += 3;
				return true;
			}
			std::string k;
			if(!read_key(k))
				return false;
			std::string v;
			if(!AmfSkip(p, end, nullptr, props, &v, depth + 1))
				return false;
			if(props && !v.empty() && depth == 0)
				(*props)[k] = v;
		}
	};
	switch(marker)
	{
		case 0x00: {
			if(end - p < 8)
				return false;
			uint64_t bits = 0;
			for(int i = 0; i < 8; i++)
				bits = (bits << 8) | p[i];
			p += 8;
			double v;
			std::memcpy(&v, &bits, 8);
			if(numbers)
				numbers->push_back(v);
			return true;
		}
		case 0x01:
			if(p >= end)
				return false;
			p++;
			return true;
		case 0x02: {
			std::string s;
			if(!read_key(s))
				return false;
			if(text)
				*text = s;
			return true;
		}
		case 0x03:
			return read_props();
		case 0x05:
		case 0x06:
			return true;
		case 0x08:
			if(end - p < 4)
				return false;
			p += 4;
			return read_props();
		case 0x0a: {
			if(end - p < 4)
				return false;
			const uint32_t n = ReadBe(p, 4);
			p += 4;
			for(uint32_t i = 0; i < n; i++)
				if(!AmfSkip(p, end, nullptr, nullptr, nullptr, depth + 1))
					return false;
			return true;
		}
		case 0x0c: {
			if(end - p < 4)
				return false;
			const uint32_t n = ReadBe(p, 4);
			p += 4;
			if(static_cast<uint32_t>(end - p) < n)
				return false;
			if(text)
				text->assign(reinterpret_cast<const char *>(p), n);
			p += n;
			return true;
		}
		default:
			return false;
	}
}

std::string SslError()
{
	const unsigned long e = ERR_get_error();
	ERR_clear_error();
	if(!e)
		return "a TLS error";
	char buf[256];
	ERR_error_string_n(e, buf, sizeof(buf));
	return buf;
}

bool IsIpLiteral(const std::string &host)
{
	in6_addr a6;
	in_addr a4;
	return inet_pton(AF_INET, host.c_str(), &a4) == 1 || inet_pton(AF_INET6, host.c_str(), &a6) == 1;
}

} // namespace

// ------------------------------------------------------------------ the address

bool ParseUrl(const std::string &text, Url &out)
{
	out = Url();
	std::string rest;
	if(text.compare(0, 7, "rtmp://") == 0)
		rest = text.substr(7);
	else if(text.compare(0, 8, "rtmps://") == 0)
	{
		out.tls = true;
		rest = text.substr(8);
	}
	else
		return false;
	const size_t slash = rest.find('/');
	std::string authority = rest.substr(0, slash);
	std::string path = slash == std::string::npos ? std::string() : rest.substr(slash + 1);
	// user:password@ has no place here
	if(authority.empty() || authority.find('@') != std::string::npos)
		return false;
	std::string port_text;
	if(authority[0] == '[')
	{
		const size_t close = authority.find(']');
		if(close == std::string::npos)
			return false;
		out.host = authority.substr(1, close - 1);
		if(close + 1 < authority.size())
		{
			if(authority[close + 1] != ':')
				return false;
			port_text = authority.substr(close + 2);
		}
	}
	else
	{
		const size_t colon = authority.rfind(':');
		out.host = authority.substr(0, colon);
		if(colon != std::string::npos)
			port_text = authority.substr(colon + 1);
	}
	if(out.host.empty())
		return false;
	out.port = out.tls ? 443 : 1935;
	if(!port_text.empty())
	{
		if(port_text.size() > 5 || port_text.find_first_not_of("0123456789") != std::string::npos)
			return false;
		out.port = std::stoi(port_text);
		if(out.port < 1 || out.port > 65535)
			return false;
		out.port_given = true;
	}
	// The query belongs to the stream key (some services give keys with ?parameters)
	std::string query;
	const size_t q = path.find('?');
	if(q != std::string::npos)
	{
		query = path.substr(q);
		path = path.substr(0, q);
	}
	std::vector<std::string> parts;
	size_t at = 0;
	while(at <= path.size())
	{
		const size_t next = path.find('/', at);
		const std::string part = path.substr(at, next == std::string::npos ? std::string::npos : next - at);
		if(!part.empty())
			parts.push_back(part);
		if(next == std::string::npos)
			break;
		at = next + 1;
	}
	if(parts.size() < 2)
		return false;
	for(size_t i = 0; i + 1 < parts.size(); i++)
		out.app += (i ? "/" : "") + parts[i];
	out.playpath = parts.back() + query;
	const std::string host_part = out.host.find(':') != std::string::npos ? "[" + out.host + "]" : out.host;
	out.shown = std::string(out.tls ? "rtmps://" : "rtmp://") + host_part + (out.port_given ? ":" + std::to_string(out.port) : std::string());
	out.tc_url = std::string(out.tls ? "rtmps://" : "rtmp://") + host_part + ":" + std::to_string(out.port) + "/" + out.app;
	return true;
}

// ------------------------------------------------------------------ the connection

Rtmp::Rtmp() = default;

Rtmp::~Rtmp()
{
	Close(false);
}

std::string Rtmp::Scrub(const std::string &words) const
{
	std::string out = words;
	if(key.size() >= 3)
	{
		for(size_t at = out.find(key); at != std::string::npos; at = out.find(key, at))
			out.replace(at, key.size(), "…");
	}
	// The key without its query, too
	const std::string bare = key.substr(0, key.find('?'));
	if(bare.size() >= 3)
	{
		for(size_t at = out.find(bare); at != std::string::npos; at = out.find(bare, at))
			out.replace(at, bare.size(), "…");
	}
	if(out.size() > 200)
		out = out.substr(0, 200) + "…";
	return out;
}

bool Rtmp::Connect(const Url &url, std::string &why)
{
	addrinfo hints{};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	addrinfo *list = nullptr;
	const std::string port = std::to_string(url.port);
	if(getaddrinfo(url.host.c_str(), port.c_str(), &hints, &list) != 0 || !list)
	{
		why = "The server could not be found (" + url.host + "). Check the address and the connection.";
		return false;
	}
	bool refused = false;
	for(addrinfo *a = list; a && fd < 0; a = a->ai_next)
	{
		int s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
		if(s < 0)
			continue;
		fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
		int one = 1;
		setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
		int nodelay = 1;
		setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
		int r = connect(s, a->ai_addr, a->ai_addrlen);
		if(r < 0 && errno != EINPROGRESS)
		{
			refused = refused || errno == ECONNREFUSED;
			close(s);
			continue;
		}
		const uint64_t until = NowMs() + kConnectTimeoutMs;
		bool ok = r == 0;
		while(!ok && !stop->load() && NowMs() < until)
		{
			pollfd p{s, POLLOUT, 0};
			const int n = poll(&p, 1, 100);
			if(n < 0 && errno != EINTR)
				break;
			if(n > 0)
			{
				int err = 0;
				socklen_t len = sizeof(err);
				getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len);
				if(err == 0)
					ok = true;
				else
					refused = refused || err == ECONNREFUSED;
				break;
			}
		}
		if(ok)
			fd = s;
		else
			close(s);
	}
	freeaddrinfo(list);
	if(fd >= 0)
		return true;
	if(stop->load())
		why = "Stopped.";
	else if(refused)
		why = "The server refused the connection. Check the address.";
	else
		why = "The server did not answer. Check the address and the connection.";
	return false;
}

bool Rtmp::SendRaw(const uint8_t *data, size_t size)
{
	uint64_t last_progress = NowMs();
	while(size > 0)
	{
		// Asked to stop: no waiting while connecting, and at most two seconds of a stalled upload after
		if(stop && stop->load() && (!published || NowMs() - last_progress > 2000))
		{
			error = "stopped";
			return false;
		}
#ifdef MSG_NOSIGNAL
		const ssize_t n = send(fd, data, size, MSG_NOSIGNAL);
#else
		const ssize_t n = send(fd, data, size, 0);
#endif
		if(n > 0)
		{
			data += n;
			size -= static_cast<size_t>(n);
			bytes_sent += static_cast<uint64_t>(n);
			last_progress = NowMs();
			continue;
		}
		if(n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
		{
			error = std::strerror(errno);
			return false;
		}
		if(NowMs() - last_progress > static_cast<uint64_t>(closing ? 2000 : kSendTimeoutMs))
		{
			error = closing ? "nothing could be sent for 2 seconds" : "nothing could be sent for 15 seconds";
			return false;
		}
		pollfd p{fd, POLLOUT, 0};
		poll(&p, 1, 100);
	}
	return true;
}

int Rtmp::RecvRaw(uint8_t *data, size_t size, int timeout_ms)
{
	const uint64_t until = NowMs() + static_cast<uint64_t>(std::max(0, timeout_ms));
	for(;;)
	{
		const ssize_t n = recv(fd, data, size, 0);
		if(n > 0)
			return static_cast<int>(n);
		if(n == 0)
		{
			error = "the server closed the connection";
			return -1;
		}
		if(errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
		{
			error = std::strerror(errno);
			return -1;
		}
		const uint64_t now = NowMs();
		if(now >= until)
			return 0;
		if(stop && stop->load() && !published)
		{
			error = "stopped";
			return -1;
		}
		pollfd p{fd, POLLIN, 0};
		poll(&p, 1, static_cast<int>(std::min<uint64_t>(100, until - now)));
	}
}

bool Rtmp::FlushTls()
{
	uint8_t buf[16384];
	while(BIO_ctrl_pending(wbio) > 0)
	{
		const int n = BIO_read(wbio, buf, sizeof(buf));
		if(n <= 0)
			break;
		if(!SendRaw(buf, static_cast<size_t>(n)))
			return false;
	}
	return true;
}

bool Rtmp::StartTls(const Url &url, const std::string &ca_file, std::string &why)
{
	ctx = SSL_CTX_new(TLS_client_method());
	if(!ctx)
	{
		why = "TLS could not be set up (" + SslError() + ").";
		return false;
	}
	SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
	SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
	if(!ca_file.empty())
	{
		if(SSL_CTX_load_verify_locations(ctx, ca_file.c_str(), nullptr) != 1)
		{
			why = "The certificates to check the server with could not be read.";
			return false;
		}
	}
	else
		SSL_CTX_set_default_verify_paths(ctx);
	ssl = SSL_new(ctx);
	rbio = BIO_new(BIO_s_mem());
	wbio = BIO_new(BIO_s_mem());
	if(!ssl || !rbio || !wbio)
	{
		why = "TLS could not be set up (" + SslError() + ").";
		return false;
	}
	SSL_set_bio(ssl, rbio, wbio); // the connection owns them from here
	if(IsIpLiteral(url.host))
		X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl), url.host.c_str());
	else
	{
		SSL_set_tlsext_host_name(ssl, url.host.c_str());
		SSL_set1_host(ssl, url.host.c_str());
	}
	SSL_set_connect_state(ssl);
	const uint64_t until = NowMs() + kConnectTimeoutMs;
	for(;;)
	{
		const int r = SSL_do_handshake(ssl);
		if(!FlushTls())
		{
			why = "The server did not answer. Check the address and the connection.";
			return false;
		}
		if(r == 1)
			break;
		const int e = SSL_get_error(ssl, r);
		if(e == SSL_ERROR_WANT_READ)
		{
			const uint64_t now = NowMs();
			if(now >= until)
			{
				why = "The server did not answer. Check the address and the connection.";
				return false;
			}
			uint8_t buf[16384];
			const int n = RecvRaw(buf, sizeof(buf), static_cast<int>(until - now));
			if(n < 0)
			{
				why = stop->load() ? "Stopped." : "The server closed the connection while it was being made safe.";
				return false;
			}
			if(n > 0)
				BIO_write(rbio, buf, n);
			continue;
		}
		const long verify = SSL_get_verify_result(ssl);
		if(verify != X509_V_OK)
			why = std::string("The server's certificate could not be checked (") + X509_verify_cert_error_string(verify) + ").";
		else
			why = "The secure connection to the server failed (" + SslError() + ").";
		return false;
	}
	if(SSL_get_verify_result(ssl) != X509_V_OK)
	{
		why = std::string("The server's certificate could not be checked (") + X509_verify_cert_error_string(SSL_get_verify_result(ssl)) + ").";
		return false;
	}
	return true;
}

bool Rtmp::Write(const uint8_t *data, size_t size)
{
	if(!ssl)
		return SendRaw(data, size);
	while(size > 0)
	{
		const int chunk = static_cast<int>(std::min<size_t>(size, 1 << 20));
		const int n = SSL_write(ssl, data, chunk);
		if(n <= 0)
		{
			error = SslError();
			return false;
		}
		data += n;
		size -= static_cast<size_t>(n);
		if(!FlushTls())
			return false;
	}
	return true;
}

int Rtmp::ReadSome(uint8_t *data, size_t size, int timeout_ms)
{
	if(!ssl)
		return RecvRaw(data, size, timeout_ms);
	const uint64_t until = NowMs() + static_cast<uint64_t>(std::max(0, timeout_ms));
	for(;;)
	{
		const int n = SSL_read(ssl, data, static_cast<int>(size));
		if(n > 0)
			return n;
		const int e = SSL_get_error(ssl, n);
		if(e == SSL_ERROR_ZERO_RETURN)
		{
			error = "the server closed the connection";
			return -1;
		}
		if(e != SSL_ERROR_WANT_READ)
		{
			error = SslError();
			return -1;
		}
		if(!FlushTls())
			return -1;
		const uint64_t now = NowMs();
		uint8_t buf[16384];
		const int got = RecvRaw(buf, sizeof(buf), now >= until ? 0 : static_cast<int>(until - now));
		if(got < 0)
			return -1;
		if(got == 0)
			return 0;
		BIO_write(rbio, buf, got);
	}
}

bool Rtmp::ReadExact(uint8_t *data, size_t size, int timeout_ms)
{
	const uint64_t until = NowMs() + static_cast<uint64_t>(timeout_ms);
	while(size > 0)
	{
		const uint64_t now = NowMs();
		if(now >= until)
		{
			error = "the server did not answer";
			return false;
		}
		const int n = ReadSome(data, size, static_cast<int>(until - now));
		if(n < 0)
			return false;
		data += n;
		size -= static_cast<size_t>(n);
	}
	return true;
}

bool Rtmp::Handshake()
{
	// C0 and C1: version 3, our time, zeros, random
	std::vector<uint8_t> c(1 + 1536, 0);
	c[0] = 3;
	RAND_bytes(c.data() + 9, 1536 - 8);
	if(!Write(c.data(), c.size()))
		return false;
	std::vector<uint8_t> s(1 + 1536 + 1536);
	if(!ReadExact(s.data(), s.size(), kAnswerTimeoutMs))
		return false;
	if(s[0] != 3)
	{
		error = "the server does not speak RTMP";
		return false;
	}
	// C2: the server's S1 back
	return Write(s.data() + 1, 1536);
}

void Rtmp::WriteMessage(int csid, uint8_t type, uint32_t timestamp, uint32_t stream, const uint8_t *data, size_t size, std::vector<uint8_t> &o)
{
	const bool ext = timestamp >= 0xffffff;
	o.push_back(static_cast<uint8_t>(csid & 0x3f));
	Be24(o, ext ? 0xffffff : timestamp);
	Be24(o, static_cast<uint32_t>(size));
	o.push_back(type);
	for(int i = 0; i < 4; i++)
		o.push_back(static_cast<uint8_t>(stream >> (i * 8)));
	if(ext)
		Be32(o, timestamp);
	size_t at = 0;
	for(;;)
	{
		const size_t n = std::min<size_t>(size - at, out_chunk);
		o.insert(o.end(), data + at, data + at + n);
		at += n;
		if(at >= size)
			break;
		o.push_back(static_cast<uint8_t>(0xc0 | (csid & 0x3f)));
		if(ext)
			Be32(o, timestamp);
	}
}

bool Rtmp::SendMessage(int csid, uint8_t type, uint32_t timestamp, uint32_t stream, const std::vector<uint8_t> &body)
{
	std::vector<uint8_t> o;
	o.reserve(body.size() + body.size() / out_chunk + 32);
	WriteMessage(csid, type, timestamp, stream, body.data(), body.size(), o);
	return Write(o.data(), o.size());
}

bool Rtmp::HandleMessage(InChunk &m, std::vector<Command> *commands)
{
	const std::vector<uint8_t> &p = m.payload;
	switch(m.type)
	{
		case 1: // Set Chunk Size
			if(p.size() >= 4)
				in_chunk = std::max<uint32_t>(1, std::min<uint32_t>(ReadBe(p.data(), 4) & 0x7fffffff, 1 << 24));
			break;
		case 5: // Window Acknowledgement Size
			if(p.size() >= 4)
				window = ReadBe(p.data(), 4);
			break;
		case 6: { // Set Peer Bandwidth: we say what we acknowledge, as FFmpeg does
			std::vector<uint8_t> b;
			Be32(b, 2500000);
			if(!SendMessage(kCsidControl, 5, 0, 0, b))
				return false;
			break;
		}
		case 4: // User Control: a ping wants its pong
			if(p.size() >= 6 && ReadBe(p.data(), 2) == 6)
			{
				std::vector<uint8_t> b;
				Be16(b, 7);
				b.insert(b.end(), p.begin() + 2, p.begin() + 6);
				if(!SendMessage(kCsidControl, 4, 0, 0, b))
					return false;
			}
			break;
		case 20: { // a command (AMF0)
			if(!commands)
				break;
			Command c;
			const uint8_t *at = p.data();
			const uint8_t *end = p.data() + p.size();
			std::string name;
			if(!AmfSkip(at, end, nullptr, nullptr, &name, 0))
				break;
			c.name = name;
			std::vector<double> txn;
			if(!AmfSkip(at, end, &txn, nullptr, nullptr, 0))
				break;
			c.txn = txn.empty() ? 0 : txn[0];
			while(at < end)
			{
				std::string ignored;
				if(!AmfSkip(at, end, &c.numbers, &c.props, &ignored, 0))
					break;
			}
			commands->push_back(std::move(c));
			break;
		}
		default:
			break;
	}
	return true;
}

bool Rtmp::TakeIncoming(std::vector<Command> *commands)
{
	size_t pos = 0;
	for(;;)
	{
		const size_t avail = inbuf.size() - pos;
		if(avail < 1)
			break;
		const uint8_t *b = inbuf.data() + pos;
		const int fmt = b[0] >> 6;
		uint32_t csid = b[0] & 0x3f;
		size_t h = 1;
		if(csid == 0)
		{
			if(avail < 2)
				break;
			csid = 64 + b[1];
			h = 2;
		}
		else if(csid == 1)
		{
			if(avail < 3)
				break;
			csid = 64 + b[1] + b[2] * 256u;
			h = 3;
		}
		static const size_t sizes[4] = {11, 7, 3, 0};
		if(avail < h + sizes[fmt])
			break;
		InChunk &st = chunks[csid];
		const uint8_t *m = b + h;
		uint32_t ts_field = 0, length = st.length, stream = st.stream;
		uint8_t type = st.type;
		if(fmt <= 2)
			ts_field = ReadBe(m, 3);
		if(fmt <= 1)
		{
			length = ReadBe(m + 3, 3);
			type = m[6];
		}
		if(fmt == 0)
			stream = m[7] | (m[8] << 8) | (m[9] << 16) | (static_cast<uint32_t>(m[10]) << 24);
		const bool ext = fmt <= 2 ? ts_field == 0xffffff : st.extended;
		size_t header = h + sizes[fmt] + (ext ? 4 : 0);
		if(avail < header)
			break;
		if(ext)
			ts_field = ReadBe(b + h + sizes[fmt], 4);
		const bool starting = st.payload.empty();
		const uint32_t total = fmt <= 1 ? length : st.length;
		const size_t got = st.payload.size();
		const size_t n = std::min<size_t>(in_chunk, total > got ? total - got : 0);
		if(avail < header + n)
			break;
		// Only now is the chunk whole: take its header
		if(fmt <= 2)
			st.extended = ext;
		if(fmt == 0)
		{
			st.timestamp = ts_field;
			st.delta = 0;
		}
		else if(fmt == 1 || fmt == 2)
		{
			st.delta = ts_field;
			if(starting)
				st.timestamp += ts_field;
		}
		else if(starting)
			st.timestamp += st.delta;
		st.length = length;
		st.type = type;
		st.stream = stream;
		st.payload.insert(st.payload.end(), b + header, b + header + n);
		pos += header + n;
		if(st.payload.size() >= st.length)
		{
			const bool ok = HandleMessage(st, commands);
			st.payload.clear();
			if(!ok)
			{
				inbuf.erase(inbuf.begin(), inbuf.begin() + static_cast<std::ptrdiff_t>(pos));
				return false;
			}
		}
	}
	inbuf.erase(inbuf.begin(), inbuf.begin() + static_cast<std::ptrdiff_t>(pos));
	// Acknowledge what came, as the server asked
	if(window > 0 && received - acked >= window)
	{
		acked = received;
		std::vector<uint8_t> b;
		Be32(b, static_cast<uint32_t>(received));
		if(!SendMessage(kCsidControl, 3, 0, 0, b))
			return false;
	}
	return true;
}

bool Rtmp::WaitFor(double txn, const char *status_name, Command &out, int timeout_ms)
{
	const uint64_t until = NowMs() + static_cast<uint64_t>(timeout_ms);
	for(;;)
	{
		std::vector<Command> commands;
		if(!TakeIncoming(&commands))
			return false;
		for(Command &c : commands)
		{
			if(txn >= 0 && (c.name == "_result" || c.name == "_error") && c.txn == txn)
			{
				out = std::move(c);
				return true;
			}
			if(status_name && c.name == status_name)
			{
				out = std::move(c);
				return true;
			}
		}
		const uint64_t now = NowMs();
		if(now >= until)
		{
			error = "the server did not answer";
			return false;
		}
		uint8_t buf[8192];
		const int n = ReadSome(buf, sizeof(buf), static_cast<int>(std::min<uint64_t>(until - now, 200)));
		if(n < 0)
			return false;
		if(n > 0)
		{
			received += static_cast<uint64_t>(n);
			inbuf.insert(inbuf.end(), buf, buf + n);
		}
		if(stop->load())
		{
			error = "stopped";
			return false;
		}
	}
}

bool Rtmp::Open(const Url &url, const std::string &ca_file, const std::atomic<bool> &stop_flag, std::string &why)
{
	stop = &stop_flag;
	key = url.playpath;
	if(!Connect(url, why))
		return false;
	if(url.tls && !StartTls(url, ca_file, why))
		return false;
	auto failed = [&](const std::string &what) {
		if(stop->load())
			why = "Stopped.";
		else
			why = "The server did not take the stream (" + Scrub(what.empty() ? error : what) + "). Check the address and the stream key.";
		return false;
	};
	if(!Handshake())
		return failed(error);

	// Bigger chunks from here
	{
		std::vector<uint8_t> b;
		Be32(b, kOutChunk);
		if(!SendMessage(kCsidControl, 1, 0, 0, b))
			return failed(error);
		out_chunk = kOutChunk;
	}
	// connect
	{
		std::vector<uint8_t> b;
		AmfString(b, "connect");
		AmfNumber(b, next_txn);
		b.push_back(0x03);
		AmfKey(b, "app");
		AmfString(b, url.app);
		AmfKey(b, "type");
		AmfString(b, "nonprivate");
		AmfKey(b, "flashVer");
		AmfString(b, "FMLE/3.0 (compatible; FMSc/1.0)");
		AmfKey(b, "swfUrl");
		AmfString(b, url.tc_url);
		AmfKey(b, "tcUrl");
		AmfString(b, url.tc_url);
		AmfObjectEnd(b);
		if(!SendMessage(kCsidCommand, 20, 0, 0, b))
			return failed(error);
		Command answer;
		if(!WaitFor(next_txn, nullptr, answer, kAnswerTimeoutMs))
			return failed(error);
		if(answer.name != "_result")
			return failed(answer.props.count("description") ? answer.props["description"] : answer.props["code"]);
		next_txn++;
	}
	// releaseStream and FCPublish (answers, if any, do not matter), then createStream
	auto simple = [&](const char *name, bool with_key) {
		std::vector<uint8_t> b;
		AmfString(b, name);
		AmfNumber(b, next_txn++);
		AmfNull(b);
		if(with_key)
			AmfString(b, url.playpath);
		return SendMessage(kCsidCommand, 20, 0, 0, b);
	};
	if(!simple("releaseStream", true) || !simple("FCPublish", true))
		return failed(error);
	const double create_txn = next_txn;
	if(!simple("createStream", false))
		return failed(error);
	{
		Command answer;
		if(!WaitFor(create_txn, nullptr, answer, kAnswerTimeoutMs))
			return failed(error);
		if(answer.name != "_result" || answer.numbers.empty())
			return failed(answer.props.count("description") ? answer.props["description"] : "createStream was refused");
		stream_id = static_cast<uint32_t>(answer.numbers.back());
	}
	// publish, and the server's word on it
	{
		std::vector<uint8_t> b;
		AmfString(b, "publish");
		AmfNumber(b, next_txn++);
		AmfNull(b);
		AmfString(b, url.playpath);
		AmfString(b, "live");
		if(!SendMessage(kCsidCommand, 20, 0, stream_id, b))
			return failed(error);
		for(;;)
		{
			Command status;
			if(!WaitFor(-1, "onStatus", status, kAnswerTimeoutMs))
				return failed(error);
			const std::string code = status.props["code"];
			if(code == "NetStream.Publish.Start")
				break;
			if(status.props["level"] == "error" || code.find("Failed") != std::string::npos || code.find("BadName") != std::string::npos
				|| code.find("Rejected") != std::string::npos)
			{
				const std::string words = status.props.count("description") && !status.props["description"].empty()
					? status.props["description"] : code;
				return failed(words);
			}
		}
	}
	published = true;
	return true;
}

bool Rtmp::SendMetadata(const Metadata &meta)
{
	std::vector<uint8_t> b;
	AmfString(b, "@setDataFrame");
	AmfString(b, "onMetaData");
	b.push_back(0x08);
	Be32(b, 12);
	auto num = [&](const char *k, double v) { AmfKey(b, k); AmfNumber(b, v); };
	num("duration", 0);
	num("width", meta.width);
	num("height", meta.height);
	num("videodatarate", meta.video_kbps);
	num("framerate", meta.fps);
	num("videocodecid", 7);
	num("audiodatarate", meta.audio_kbps);
	num("audiosamplerate", 48000);
	num("audiosamplesize", 16);
	AmfKey(b, "stereo");
	AmfBool(b, true);
	num("audiocodecid", 10);
	AmfKey(b, "encoder");
	AmfString(b, "ControlTogether");
	AmfObjectEnd(b);
	return SendMessage(kCsidData, 18, 0, stream_id, b);
}

bool Rtmp::Send(uint8_t type, uint32_t timestamp, const uint8_t *data, size_t size)
{
	std::vector<uint8_t> o;
	o.reserve(size + size / out_chunk + 32);
	WriteMessage(type == 8 ? kCsidAudio : kCsidVideo, type, timestamp, stream_id, data, size, o);
	return Write(o.data(), o.size());
}

bool Rtmp::Poll()
{
	for(;;)
	{
		uint8_t buf[8192];
		const int n = ReadSome(buf, sizeof(buf), 0);
		if(n < 0)
			return false;
		if(n == 0)
			break;
		received += static_cast<uint64_t>(n);
		inbuf.insert(inbuf.end(), buf, buf + n);
	}
	std::vector<Command> commands;
	if(!TakeIncoming(&commands))
		return false;
	for(Command &c : commands)
	{
		// The server stopped taking the stream
		if(c.name == "onStatus" && c.props["level"] == "error")
		{
			error = Scrub(c.props.count("description") ? c.props["description"] : c.props["code"]);
			return false;
		}
	}
	return true;
}

void Rtmp::Close(bool graceful)
{
	// Saying goodbye is not cut short by the stop that asked for it, but never waits long on a stalled upload
	stop = nullptr;
	closing = true;
	if(fd >= 0 && graceful && published)
	{
		std::vector<uint8_t> b;
		AmfString(b, "FCUnpublish");
		AmfNumber(b, next_txn++);
		AmfNull(b);
		AmfString(b, key);
		std::vector<uint8_t> d;
		AmfString(d, "deleteStream");
		AmfNumber(d, next_txn++);
		AmfNull(d);
		AmfNumber(d, stream_id);
		if(SendMessage(kCsidCommand, 20, 0, stream_id, b))
			SendMessage(kCsidCommand, 20, 0, 0, d);
	}
	if(ssl)
	{
		if(fd >= 0 && graceful)
		{
			SSL_shutdown(ssl);
			FlushTls();
		}
		SSL_free(ssl); // and its two BIOs
		ssl = nullptr;
		rbio = wbio = nullptr;
	}
	if(ctx)
	{
		SSL_CTX_free(ctx);
		ctx = nullptr;
	}
	if(fd >= 0)
	{
		if(graceful)
		{
			// Closed with an answer of the server still unread, the system would break the connection off (a reset),
			// and what was sent last could get lost on the way: say that nothing more comes, then read until the
			// server is done too, for at most a second
			shutdown(fd, SHUT_WR);
			uint8_t rest[4096];
			const uint64_t until = NowMs() + 1000;
			for(uint64_t now = NowMs(); now < until; now = NowMs())
				if(RecvRaw(rest, sizeof(rest), static_cast<int>(until - now)) < 0)
					break;
		}
		close(fd);
		fd = -1;
	}
	published = false;
}

} // namespace ctlive
