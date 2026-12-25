// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer (gamecomputer.h): what both sides share. The messages, the discovery text,
// the pairing's CPace, and the app's short exchanges (finding, pairing, listing what there is
// to share). The service's side is gamecomputer_server.cpp, the app's session
// gamecomputer_client.cpp.

#include <coplay/gamecomputer.h>
#include <coplay/relay.h>

#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>
// Some builds of OpenSSL define U64(C) as C##ULL in these headers, which takes the name of
// ByteWriter's and ByteReader's own U64 (Linux x86_64 in CI)
#ifdef U64
#undef U64
#endif

#include <algorithm>
#include <chrono>
#include <cstring>
#include <sstream>

namespace coplay {

// ------------------------------------------------------------------ finding

std::string GameComputerSearchText()
{
	return std::string("SRCH * HTTP/1.1\ndevice-discovery-protocol-version:") + kGameComputerDiscoveryVersion + "\n";
}

bool IsGameComputerSearch(const uint8_t *data, size_t size)
{
	const std::string text(reinterpret_cast<const char *>(data), std::min<size_t>(size, 200));
	return text.rfind("SRCH * HTTP/1.1", 0) == 0
		&& text.find(std::string("device-discovery-protocol-version:") + kGameComputerDiscoveryVersion) != std::string::npos;
}

/** One line's value: no line breaks, at most `max` bytes, not cut inside a character. */
static std::string LineValue(const std::string &value, size_t max)
{
	std::string v;
	for(char c : value)
		v.push_back(c == '\n' || c == '\r' ? ' ' : c);
	return TruncateUtf8(v, max);
}

std::string GameComputerInfoText(const GameComputerInfo &info)
{
	std::ostringstream s;
	s << "HTTP/1.1 " << (info.busy ? "620 Server Busy" : "200 Ok") << "\n";
	s << "host-id:" << GameComputerIdToString(info.id) << "\n";
	// An app open on a computer that is no game computer (0.8.1): apps of 0.8.0 take only GameComputer
	s << (info.open_app ? "host-type:App\n" : "host-type:GameComputer\n");
	s << "host-name:" << LineValue(info.name, 64) << "\n";
	s << "host-kind:" << LineValue(info.kind, 24) << "\n";
	s << "host-system:" << LineValue(info.system, 16) << "\n";
	s << "host-request-port:" << info.port << "\n";
	s << "device-discovery-protocol-version:" << kGameComputerDiscoveryVersion << "\n";
	s << "system-version:" << LineValue(info.version, 24) << "\n";
	if(!info.game.empty())
		s << "running-app-name:" << LineValue(info.game, 120) << "\n";
	if(info.busy && !info.busy_with.empty())
		s << "busy-with:" << LineValue(info.busy_with, 64) << "\n";
	if(info.updates)
		s << "host-update:1\n";
	size_t wake = 0;
	for(const std::string &mac : info.wake)
	{
		std::array<uint8_t, 6> bytes{};
		if(wake < kGameComputerMaxWake && ParseMacAddress(mac, bytes))
		{
			s << "host-wake:" << mac << "\n";
			wake++;
		}
	}
	return s.str();
}

bool ParseMacAddress(const std::string &text, std::array<uint8_t, 6> &mac)
{
	if(text.size() != 17)
		return false;
	std::array<uint8_t, 6> out{};
	for(size_t i = 0; i < 6; i++)
	{
		if(i > 0 && text[i * 3 - 1] != ':' && text[i * 3 - 1] != '-')
			return false;
		int value = 0;
		for(size_t j = 0; j < 2; j++)
		{
			const char c = text[i * 3 + j];
			int digit;
			if(c >= '0' && c <= '9')
				digit = c - '0';
			else if(c >= 'a' && c <= 'f')
				digit = c - 'a' + 10;
			else if(c >= 'A' && c <= 'F')
				digit = c - 'A' + 10;
			else
				return false;
			value = value * 16 + digit;
		}
		out[i] = static_cast<uint8_t>(value);
	}
	// No address of nobody, and none for everybody
	const bool zero = std::all_of(out.begin(), out.end(), [](uint8_t b) { return b == 0; });
	const bool all = std::all_of(out.begin(), out.end(), [](uint8_t b) { return b == 0xff; });
	if(zero || all)
		return false;
	mac = out;
	return true;
}

std::vector<uint8_t> WakeOnLanPacket(const std::array<uint8_t, 6> &mac)
{
	std::vector<uint8_t> packet(6, 0xff);
	for(int i = 0; i < 16; i++)
		packet.insert(packet.end(), mac.begin(), mac.end());
	return packet;
}

size_t SendWakeOnLan(const std::vector<std::string> &macs, const std::vector<Address> &to)
{
	UdpSocket v4, v6;
	size_t sent = 0;
	for(const std::string &text : macs)
	{
		std::array<uint8_t, 6> mac{};
		if(!ParseMacAddress(text, mac))
			continue;
		const std::vector<uint8_t> packet = WakeOnLanPacket(mac);
		for(const Address &a : to)
		{
			UdpSocket &s = a.IsIPv6() ? v6 : v4;
			if(!s.IsOpen())
			{
				if(!s.OpenFor(a, nullptr))
					continue;
				s.EnableBroadcast();
			}
			if(s.SendTo(packet.data(), packet.size(), a))
				sent++;
		}
	}
	return sent;
}

/**
 * SteamOS names every computer it is installed on "steamdeck", a Steam Machine too. A game computer
 * of before 0.9.7 says so as its name (newer ones say what they are, gui/host/hostsystem.cpp): its
 * kind says which it is.
 */
static std::string ShownName(const std::string &name, const std::string &kind)
{
	if(name != "steamdeck")
		return name;
	if(kind == "steammachine")
		return "Steam Machine";
	if(kind == "steamdeck")
		return "Steam Deck";
	return name;
}

bool ParseGameComputerInfo(const uint8_t *data, size_t size, GameComputerInfo &out)
{
	if(size > 2000)
		return false;
	const std::string text(reinterpret_cast<const char *>(data), size);
	std::istringstream lines(text);
	std::string line;
	if(!std::getline(lines, line) || line.rfind("HTTP/1.1 ", 0) != 0)
		return false;
	GameComputerInfo info;
	info.busy = line.find(" 620") != std::string::npos;
	bool ours = false, has_id = false;
	while(std::getline(lines, line))
	{
		if(!line.empty() && line.back() == '\r')
			line.pop_back();
		const size_t colon = line.find(':');
		if(colon == std::string::npos)
			continue;
		const std::string key = line.substr(0, colon);
		const std::string value = line.substr(colon + 1);
		if(key == "host-type")
		{
			ours = ours || value == "GameComputer" || value == "App";
			info.open_app = value == "App";
		}
		else if(key == "device-discovery-protocol-version")
			ours = ours && value == kGameComputerDiscoveryVersion;
		else if(key == "host-id")
			has_id = GameComputerIdFromString(value, info.id);
		else if(key == "host-name")
			info.name = value;
		else if(key == "host-kind")
			info.kind = value;
		else if(key == "host-system")
			info.system = value;
		else if(key == "host-request-port")
		{
			const long port = std::strtol(value.c_str(), nullptr, 10);
			if(port > 0 && port < 65536)
				info.port = static_cast<uint16_t>(port);
		}
		else if(key == "system-version")
			info.version = value;
		else if(key == "running-app-name")
			info.game = value;
		else if(key == "busy-with")
			info.busy_with = value;
		else if(key == "host-update")
			info.updates = value == "1";
		else if(key == "host-wake")
		{
			std::array<uint8_t, 6> mac{};
			if(info.wake.size() < kGameComputerMaxWake && ParseMacAddress(value, mac))
				info.wake.push_back(value);
		}
		// Any other key is one of a newer version: passed over
	}
	if(!ours || !has_id)
		return false;
	info.name = ShownName(info.name, info.kind);
	out = info;
	return true;
}

std::string GameComputerYieldText()
{
	return std::string("YIELD * HTTP/1.1\ndevice-discovery-protocol-version:") + kGameComputerDiscoveryVersion + "\n";
}

bool IsGameComputerYield(const uint8_t *data, size_t size)
{
	const std::string text(reinterpret_cast<const char *>(data), std::min<size_t>(size, 200));
	return text.rfind("YIELD * HTTP/1.1", 0) == 0
		&& text.find(std::string("device-discovery-protocol-version:") + kGameComputerDiscoveryVersion) != std::string::npos;
}

bool IsLoopbackAddress(const Address &address)
{
	uint8_t bytes[16];
	const size_t n = address.Bytes(bytes);
	if(n == 4)
		return bytes[0] == 127;
	if(n == 16)
	{
		for(int i = 0; i < 15; i++)
		{
			if(bytes[i] != 0)
				return false;
		}
		return bytes[15] == 1;
	}
	return false;
}

bool IsHomeAddress(const Address &address)
{
	uint8_t b[16];
	const size_t n = address.Bytes(b);
	if(n == 4)
	{
		return b[0] == 127 || b[0] == 10 || (b[0] == 172 && (b[1] & 0xf0) == 16) || (b[0] == 192 && b[1] == 168)
			|| (b[0] == 169 && b[1] == 254) || (b[0] == 100 && (b[1] & 0xc0) == 64);
	}
	if(n == 16)
		return IsLoopbackAddress(address) || (b[0] & 0xfe) == 0xfc || (b[0] == 0xfe && (b[1] & 0xc0) == 0x80);
	return false;
}

bool GcMayPairFrom(const Address &address)
{
	return IsHomeAddress(address) || InOwnIPv6Network(address);
}

bool GcPairGate::Take(Kind kind, const Address &from, uint64_t now_ms)
{
	std::array<uint8_t, 16> sender{};
	// An IPv6 network of the internet counts as one: who has one address of it has them all
	if(from.Bytes(sender.data()) == 16 && !IsHomeAddress(from))
		std::fill(sender.begin() + 8, sender.end(), static_cast<uint8_t>(0));
	auto room = [now_ms](uint64_t filled, const Pace &pace) {
		return filled <= now_ms + static_cast<uint64_t>(pace.at_once - 1) * pace.every_ms;
	};
	const auto known = each.find(sender);
	if(!room(all[kind], kAll[kind]) || (known != each.end() && !room(known->second[kind], kEach[kind])))
		return false;
	// Who has not come for a while is forgotten, so that this stays as small as kAll lets it get
	for(auto it = each.begin(); it != each.end();)
	{
		if(it->second[Ask] <= now_ms && it->second[Start] <= now_ms)
			it = each.erase(it);
		else
			++it;
	}
	uint64_t &one = each[sender][kind];
	one = std::max(one, now_ms) + kEach[kind].every_ms;
	all[kind] = std::max(all[kind], now_ms) + kAll[kind].every_ms;
	return true;
}

std::string GcWaitText(uint32_t seconds)
{
	// A day at most, whatever a packet says
	const uint32_t minutes = std::clamp<uint32_t>(seconds / 60 + (seconds % 60 ? 1 : 0), 1, 24 * 60);
	if(minutes == 1)
		return "1 minute";
	if(minutes < 120)
		return std::to_string(minutes) + " minutes";
	return std::to_string(minutes / 60 + (minutes % 60 ? 1 : 0)) + " hours";
}

OpenAppAnswerer::~OpenAppAnswerer()
{
	Stop();
}

bool OpenAppAnswerer::Start(const GameComputerInfo &answer, uint16_t port, std::string *error)
{
	if(running)
		return true;
	if(thread.joinable())
		thread.join();
	if(!socket.Bind(port, error))
		return false;
	info = answer;
	info.open_app = true;
	info.busy = false;
	info.updates = false;
	info.port = socket.LocalPort();
	running = true;
	thread = std::thread([this]() { Run(); });
	return true;
}

void OpenAppAnswerer::Stop()
{
	running = false;
	if(thread.joinable() && thread.get_id() != std::this_thread::get_id())
		thread.join();
	socket.Close();
}

void OpenAppAnswerer::Run()
{
	const std::string text = GameComputerInfoText(info);
	uint8_t buf[512];
	while(running)
	{
		Address from;
		const int n = socket.RecvFrom(buf, sizeof(buf), from, 200);
		if(n <= 0)
			continue;
		// controltogether-host of this computer wants the port: give it up at once, and say so
		if(IsGameComputerYield(buf, static_cast<size_t>(n)) && IsLoopbackAddress(from))
		{
			running = false;
			socket.Close();
			if(on_yield)
				on_yield();
			return;
		}
		if(IsGameComputerSearch(buf, static_cast<size_t>(n)))
			socket.SendTo(reinterpret_cast<const uint8_t *>(text.data()), text.size(), from);
	}
}

bool AskOpenAppForPort(uint16_t port, uint32_t wait_ms)
{
	const std::string text = GameComputerYieldText();
	for(const char *literal : { "127.0.0.1", "::1" })
	{
		Address to;
		if(!ParseAddress(literal, port, to))
			continue;
		UdpSocket s;
		std::string error;
		if(s.OpenFor(to, &error))
			s.SendTo(reinterpret_cast<const uint8_t *>(text.data()), text.size(), to);
	}
	// Free once a socket can take it (and let it go again for the caller)
	const uint64_t start = NowMs();
	while(ElapsedMs(NowMs(), start) < wait_ms)
	{
		UdpSocket probe;
		std::string error;
		if(probe.Bind(port, &error))
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}
	return false;
}

std::string GameComputerIdToString(const GameComputerId &id)
{
	static const char hex[] = "0123456789abcdef";
	std::string s;
	for(uint8_t b : id)
	{
		s.push_back(hex[b >> 4]);
		s.push_back(hex[b & 15]);
	}
	return s;
}

bool GameComputerIdFromString(const std::string &text, GameComputerId &id)
{
	if(text.size() != 2 * kGameComputerIdSize)
		return false;
	auto nibble = [](char c) -> int {
		if(c >= '0' && c <= '9')
			return c - '0';
		if(c >= 'a' && c <= 'f')
			return c - 'a' + 10;
		if(c >= 'A' && c <= 'F')
			return c - 'A' + 10;
		return -1;
	};
	for(size_t i = 0; i < kGameComputerIdSize; i++)
	{
		const int hi = nibble(text[2 * i]), lo = nibble(text[2 * i + 1]);
		if(hi < 0 || lo < 0)
			return false;
		id[i] = static_cast<uint8_t>(hi << 4 | lo);
	}
	return true;
}

GameComputerId RandomGameComputerId()
{
	GameComputerId id{};
	RandomBytes(id.data(), id.size());
	return id;
}

void WriteGameComputerTarget(ByteWriter &w, const GameComputerTarget &t)
{
	w.Str8(TruncateUtf8(t.kind, 32));
	w.U64(t.handle);
	w.Str16(TruncateUtf8(t.title, 300));
	w.Str8(TruncateUtf8(t.app, 200));
	w.U32(t.pid);
	w.U16(t.width);
	w.U16(t.height);
	w.U8(static_cast<uint8_t>((t.game ? 1 : 0) | (t.xbox ? 2 : 0)));
	w.Str16(TruncateUtf8(t.token, 300));
}

bool ReadGameComputerTarget(ByteReader &r, GameComputerTarget &t)
{
	t.kind = r.Str8();
	t.handle = r.U64();
	t.title = r.Str16();
	t.app = r.Str8();
	t.pid = r.U32();
	t.width = r.U16();
	t.height = r.U16();
	const uint8_t flags = r.U8();
	t.game = (flags & 1) != 0;
	t.xbox = (flags & 2) != 0;
	t.token = r.Str16();
	return r.ok();
}

// ------------------------------------------------------------------ pairing

std::string RandomGameComputerPin()
{
	std::string pin;
	while(pin.size() < kGameComputerPinDigits)
	{
		uint8_t b = 0;
		if(!RandomBytes(&b, 1))
			return std::string();
		// 250 is the largest multiple of 10 below 256: every digit equally likely
		if(b < 250)
			pin.push_back(static_cast<char>('0' + b % 10));
	}
	return pin;
}

bool ValidGameComputerPin(const std::string &pin)
{
	return pin.size() == kGameComputerPinDigits
		&& std::all_of(pin.begin(), pin.end(), [](char c) { return c >= '0' && c <= '9'; });
}

namespace {

struct BnCtx
{
	BN_CTX *ctx = BN_CTX_new();
	~BnCtx() { BN_CTX_free(ctx); }
};

struct Bn
{
	BIGNUM *n = BN_new();
	~Bn() { BN_free(n); }
	Bn() = default;
	Bn(const Bn &) = delete;
	Bn &operator=(const Bn &) = delete;
};

/** Little-endian bytes, as Curve25519 writes field elements. */
bool BnFromLe(const uint8_t *in, size_t size, BIGNUM *out)
{
	return BN_lebin2bn(in, static_cast<int>(size), out) != nullptr;
}

bool BnToLe32(const BIGNUM *in, uint8_t out[32])
{
	return BN_bn2lebinpad(in, out, 32) == 32;
}

} // namespace

bool GcElligator2(const uint8_t in[32], Key &u)
{
	// p = 2^255 - 19, J = 486662 (the Montgomery curve's A), Z = 2
	BnCtx c;
	Bn p, J, Z, one, r, tv1, x1, gx1, x2, t, e, x;
	if(!c.ctx || !p.n || !J.n || !Z.n || !one.n || !r.n || !tv1.n || !x1.n || !gx1.n || !x2.n || !t.n || !e.n || !x.n)
		return false;
	bool ok = BN_set_word(p.n, 1) && BN_lshift(p.n, p.n, 255) && BN_sub_word(p.n, 19)
		&& BN_set_word(J.n, 486662) && BN_set_word(Z.n, 2) && BN_one(one.n);
	// The field element: 255 bits of the input, reduced
	uint8_t masked[32];
	std::memcpy(masked, in, 32);
	masked[31] &= 0x7f;
	ok = ok && BnFromLe(masked, 32, r.n) && BN_nnmod(r.n, r.n, p.n, c.ctx);
	// tv1 = Z * r^2; x1 = -J / (1 + tv1), or -J where 1 + tv1 is 0
	ok = ok && BN_mod_sqr(tv1.n, r.n, p.n, c.ctx) && BN_mod_mul(tv1.n, tv1.n, Z.n, p.n, c.ctx)
		&& BN_mod_add(t.n, tv1.n, one.n, p.n, c.ctx);
	if(!ok)
		return false;
	if(BN_is_zero(t.n))
		ok = BN_one(x1.n);
	else
		ok = BN_mod_inverse(x1.n, t.n, p.n, c.ctx) != nullptr;
	ok = ok && BN_mod_mul(x1.n, x1.n, J.n, p.n, c.ctx) && BN_mod_sub(x1.n, p.n, x1.n, p.n, c.ctx);
	// gx1 = x1^3 + J x1^2 + x1 = x1 (x1 (x1 + J) + 1)
	ok = ok && BN_mod_add(gx1.n, x1.n, J.n, p.n, c.ctx) && BN_mod_mul(gx1.n, gx1.n, x1.n, p.n, c.ctx)
		&& BN_mod_add(gx1.n, gx1.n, one.n, p.n, c.ctx) && BN_mod_mul(gx1.n, gx1.n, x1.n, p.n, c.ctx);
	// x2 = -x1 - J
	ok = ok && BN_mod_add(x2.n, x1.n, J.n, p.n, c.ctx) && BN_mod_sub(x2.n, p.n, x2.n, p.n, c.ctx);
	// gx1 a square (Euler's criterion: gx1^((p-1)/2) is 0 or 1): x1, else x2
	ok = ok && BN_copy(e.n, p.n) && BN_sub_word(e.n, 1) && BN_rshift1(e.n, e.n)
		&& BN_mod_exp(t.n, gx1.n, e.n, p.n, c.ctx);
	if(!ok)
		return false;
	const bool square = BN_is_zero(t.n) || BN_is_one(t.n);
	if(!BN_copy(x.n, square ? x1.n : x2.n))
		return false;
	return BnToLe32(x.n, u.data());
}

bool GcPake::Start(const std::string &pin, const std::array<uint8_t, 16> &sid, const GameComputerId &app_id,
		const GameComputerId &host_id)
{
	// The generator from everything both sides know: the PIN, this exchange and who takes part
	std::vector<uint8_t> in;
	const std::string label = "PSRPT-GC CPace v1";
	in.insert(in.end(), label.begin(), label.end());
	in.push_back(static_cast<uint8_t>(pin.size()));
	in.insert(in.end(), pin.begin(), pin.end());
	in.insert(in.end(), sid.begin(), sid.end());
	in.insert(in.end(), app_id.begin(), app_id.end());
	in.insert(in.end(), host_id.begin(), host_id.end());
	uint8_t hash[64];
	unsigned int hash_len = 0;
	if(EVP_Digest(in.data(), in.size(), hash, &hash_len, EVP_sha512(), nullptr) != 1 || hash_len != 64)
		return false;
	if(!GcElligator2(hash, generator))
		return false;
	// A scalar of our own; our value is the generator times it (X25519 takes any point)
	Key unused{};
	if(!MakeRelayKeyPair(scalar, unused))
		return false;
	return RelayAgree(scalar, generator, own_public);
}

bool GcPake::Finish(const Key &other_public, Key &shared) const
{
	return RelayAgree(scalar, other_public, shared);
}

GcPairKeys DeriveGcPairKeys(const Key &shared, const std::array<uint8_t, 16> &sid, const GameComputerId &app_id,
		const GameComputerId &host_id, const Key &app_public, const Key &host_public)
{
	std::vector<uint8_t> t;
	const std::string label = "PSRPT-GC pair v1";
	t.insert(t.end(), label.begin(), label.end());
	t.insert(t.end(), sid.begin(), sid.end());
	t.insert(t.end(), app_id.begin(), app_id.end());
	t.insert(t.end(), host_id.begin(), host_id.end());
	t.insert(t.end(), app_public.begin(), app_public.end());
	t.insert(t.end(), host_public.begin(), host_public.end());
	GcPairKeys keys;
	SHA256(t.data(), t.size(), keys.transcript.data());
	keys.confirm = HkdfSha256(shared.data(), shared.size(), keys.transcript.data(), keys.transcript.size(), "psrpt-gc confirm");
	keys.pair = HkdfSha256(shared.data(), shared.size(), keys.transcript.data(), keys.transcript.size(), "psrpt-gc pair key");
	return keys;
}

std::array<uint8_t, 32> GcProof(const GcPairKeys &keys, const std::string &label, const std::vector<uint8_t> &extra)
{
	std::vector<uint8_t> data(label.begin(), label.end());
	data.insert(data.end(), keys.transcript.begin(), keys.transcript.end());
	data.insert(data.end(), extra.begin(), extra.end());
	std::array<uint8_t, 32> out{};
	unsigned int len = 0;
	HMAC(EVP_sha256(), keys.confirm.data(), static_cast<int>(keys.confirm.size()), data.data(), data.size(), out.data(), &len);
	return out;
}

bool SameBytes(const uint8_t *a, const uint8_t *b, size_t size)
{
	uint8_t diff = 0;
	for(size_t i = 0; i < size; i++)
		diff |= static_cast<uint8_t>(a[i] ^ b[i]);
	return diff == 0;
}

Key DeriveGcHelloKey(const Key &pair_key)
{
	return HkdfSha256(pair_key.data(), pair_key.size(), nullptr, 0, "psrpt-gc hello");
}

Key DeriveGcWelcomeKey(const Key &pair_key)
{
	return HkdfSha256(pair_key.data(), pair_key.size(), nullptr, 0, "psrpt-gc welcome");
}

SessionKeys DeriveGcSessionKeys(const Key &pair_key, const HandshakeNonce &app_nonce, const HandshakeNonce &gc_nonce)
{
	uint8_t salt[2 * kHandshakeNonceSize];
	std::memcpy(salt, app_nonce.data(), kHandshakeNonceSize);
	std::memcpy(salt + kHandshakeNonceSize, gc_nonce.data(), kHandshakeNonceSize);
	SessionKeys keys;
	keys.guest_to_host = HkdfSha256(pair_key.data(), pair_key.size(), salt, sizeof(salt), "psrpt-gc app to gc");
	keys.host_to_guest = HkdfSha256(pair_key.data(), pair_key.size(), salt, sizeof(salt), "psrpt-gc gc to app");
	return keys;
}

// ------------------------------------------------------------------ the session's messages

void WriteGcHello(ByteWriter &w, const GcHello &h)
{
	w.U8(kGameComputerVersion);
	w.Bytes(h.nonce.data(), h.nonce.size());
	w.Str8(TruncateUtf8(h.app_name, kMaxNameLength));
	w.Str8(TruncateUtf8(h.app_version, 24));
	WriteGameComputerTarget(w, h.target);
	w.U16(h.height);
	w.U8(h.fps);
	w.U32(h.kbps);
	w.U8(h.pads);
	w.U8(h.take_over ? 1 : 0);
	// Last: game computers before 1.0.0 do not read it
	w.U32(h.features);
}

bool ReadGcHello(ByteReader &r, GcHello &h)
{
	if(r.U8() != kGameComputerVersion)
		return false;
	r.Bytes(h.nonce.data(), h.nonce.size());
	h.app_name = r.Str8();
	h.app_version = r.Str8();
	if(!ReadGameComputerTarget(r, h.target))
		return false;
	h.height = r.U16();
	h.fps = r.U8();
	h.kbps = r.U32();
	h.pads = std::min<uint8_t>(r.U8(), kGameComputerMaxPads);
	h.take_over = (r.U8() & 1) != 0;
	// Apps before 1.0.0 do not send it
	h.features = r.ok() && r.remaining() >= 4 ? r.U32() : 0;
	return r.ok();
}

void WriteGcStatus(ByteWriter &w, const GcStatus &s)
{
	w.U16(s.width);
	w.U16(s.height);
	w.U8(s.fps);
	w.Str16(TruncateUtf8(s.title, 200));
	w.Str16(TruncateUtf8(s.game, 120));
	w.U8(s.pads);
	w.Str16(TruncateUtf8(s.pads_problem, 400));
	w.Str8(TruncateUtf8(s.encoder, 40));
	w.Str8(TruncateUtf8(s.sound, 120));
	for(size_t i = 0; i < kGameComputerMaxPads; i++)
	{
		w.U8(s.rumble_left[i]);
		w.U8(s.rumble_right[i]);
	}
	// Last: what apps before it do not know they do not read
	w.U8(s.switching);
	w.U8(s.mode);
	w.U8(s.steam_menu ? 1 : 0);
	w.U32(s.features);
}

bool ReadGcStatus(ByteReader &r, GcStatus &s)
{
	s.width = r.U16();
	s.height = r.U16();
	s.fps = r.U8();
	s.title = r.Str16();
	s.game = r.Str16();
	s.pads = std::min<uint8_t>(r.U8(), kGameComputerMaxPads);
	s.pads_problem = r.Str16();
	s.encoder = r.Str8();
	s.sound = r.Str8();
	for(size_t i = 0; i < kGameComputerMaxPads; i++)
	{
		s.rumble_left[i] = r.U8();
		s.rumble_right[i] = r.U8();
	}
	// Game computers before it do not send it
	s.switching = r.ok() && r.remaining() > 0 ? r.U8() : 0;
	s.mode = r.ok() && r.remaining() > 0 ? r.U8() : 0;
	// It came with remote desktop (0.9.8): whoever sends it takes Desktop packets
	s.takes_desktop = r.ok() && r.remaining() > 0;
	s.steam_menu = s.takes_desktop ? (r.U8() & 1) : 0;
	s.features = r.ok() && r.remaining() >= 4 ? r.U32() : 0;
	return r.ok();
}

void WriteGcPadFeedback(ByteWriter &w, uint8_t pad, const GcPadFeedback &f)
{
	w.U8(pad);
	w.U8(f.kind);
	w.U8(f.set);
	w.Bytes(f.light_bar.data(), f.light_bar.size());
	w.U8(f.player_lights);
	w.U8(f.trigger_left_mode);
	w.Bytes(f.trigger_left.data(), f.trigger_left.size());
	w.U8(f.trigger_right_mode);
	w.Bytes(f.trigger_right.data(), f.trigger_right.size());
}

bool ReadGcPadFeedback(ByteReader &r, uint8_t &pad, GcPadFeedback &f)
{
	f = GcPadFeedback();
	pad = r.U8();
	f.kind = r.U8();
	f.set = r.U8();
	r.Bytes(f.light_bar.data(), f.light_bar.size());
	f.player_lights = r.U8();
	f.trigger_left_mode = r.U8();
	r.Bytes(f.trigger_left.data(), f.trigger_left.size());
	f.trigger_right_mode = r.U8();
	r.Bytes(f.trigger_right.data(), f.trigger_right.size());
	// A kind this app does not know yet counts as the Xbox controller it can always handle
	if(f.kind > kGcPadDualShock4)
		f.kind = kGcPadXbox360;
	return r.ok() && pad < kGameComputerMaxPads;
}

void WriteGcHdrMeta(ByteWriter &w, const GcHdrMeta &m)
{
	for(size_t i = 0; i < 3; i++)
	{
		w.U16(m.primary_x[i]);
		w.U16(m.primary_y[i]);
	}
	w.U16(m.white_x);
	w.U16(m.white_y);
	w.U32(m.max_luminance);
	w.U32(m.min_luminance);
	w.U16(m.max_cll);
	w.U16(m.max_fall);
}

bool ReadGcHdrMeta(ByteReader &r, GcHdrMeta &m)
{
	for(size_t i = 0; i < 3; i++)
	{
		m.primary_x[i] = r.U16();
		m.primary_y[i] = r.U16();
	}
	m.white_x = r.U16();
	m.white_y = r.U16();
	m.max_luminance = r.U32();
	m.min_luminance = r.U32();
	m.max_cll = r.U16();
	m.max_fall = r.U16();
	return r.ok();
}

VideoCodec ChooseGcCodec(uint32_t app, uint32_t own, bool hdr_picture)
{
	const uint32_t both = app & own;
	const bool hdr = hdr_picture && (both & kGcFeatureHdr);
	if(both & kGcFeatureHevc)
		return hdr ? VideoCodec::H265Hdr : VideoCodec::H265;
	if(both & kGcFeatureAv1)
		return hdr ? VideoCodec::Av1Hdr : VideoCodec::Av1;
	return VideoCodec::H264;
}

void GcAskPadsOnly(GcHello &hello)
{
	hello.features |= kGcFeaturePadsOnly;
	// A game computer before 1.0.0 starts its picture all the same: the smallest, of its whole screen
	hello.target = GameComputerTarget();
	hello.height = kGcSmallestHeight;
	hello.fps = kGcSmallestFps;
	hello.kbps = kGcSmallestKbps;
}

bool GcPadsOnly(const GcHello &hello, uint32_t gc_features)
{
	return (hello.features & gc_features & kGcFeaturePadsOnly) != 0;
}

void WriteGcWelcome(ByteWriter &w, const GcWelcome &p)
{
	w.U8(kGameComputerVersion);
	w.Bytes(p.app_nonce.data(), p.app_nonce.size());
	w.Bytes(p.gc_nonce.data(), p.gc_nonce.size());
	w.U32(p.conn_id);
	w.U8(static_cast<uint8_t>(p.codec));
	w.U8(p.audio.valid ? 1 : 0);
	w.U8(p.audio.channels);
	w.U8(p.audio.bits);
	w.U32(p.audio.rate);
	w.U32(p.audio.frame_size);
	w.U32(p.audio.unknown);
	w.Bytes(p.id.data(), p.id.size());
	w.Str8(TruncateUtf8(p.name, 64));
	w.Str8(TruncateUtf8(p.kind, 24));
	WriteGcStatus(w, p.status);
}

bool ReadGcWelcome(ByteReader &r, GcWelcome &p)
{
	if(r.U8() != kGameComputerVersion)
		return false;
	r.Bytes(p.app_nonce.data(), p.app_nonce.size());
	r.Bytes(p.gc_nonce.data(), p.gc_nonce.size());
	p.conn_id = r.U32();
	// Game computers before 1.0.0 always say 0; something unknown is not decoded as something else
	const uint8_t codec = r.U8();
	p.codec = codec <= static_cast<uint8_t>(VideoCodec::Av1Hdr) ? static_cast<VideoCodec>(codec) : VideoCodec::H264;
	p.audio.valid = r.U8() != 0;
	p.audio.channels = r.U8();
	p.audio.bits = r.U8();
	p.audio.rate = r.U32();
	p.audio.frame_size = r.U32();
	p.audio.unknown = r.U32();
	r.Bytes(p.id.data(), p.id.size());
	p.name = r.Str8();
	p.kind = r.Str8();
	p.name = ShownName(p.name, p.kind);
	return ReadGcStatus(r, p.status) && r.ok();
}

bool SealGcHandshake(GcPacket type, const GameComputerId &app_id, const Key &hello_key, const std::vector<uint8_t> &payload,
		std::vector<uint8_t> &out)
{
	std::vector<uint8_t> sealed;
	if(!SealHandshakePacket(hello_key, static_cast<PacketType>(type), payload.data(), payload.size(), sealed))
		return false;
	out.clear();
	out.push_back(static_cast<uint8_t>(type));
	out.push_back(kGameComputerVersion);
	out.insert(out.end(), app_id.begin(), app_id.end());
	out.insert(out.end(), sealed.begin(), sealed.end());
	return out.size() <= kMaxDatagram;
}

bool PeekGcHandshake(const uint8_t *data, size_t size, GcPacket &type, uint8_t &version, GameComputerId &app_id)
{
	if(size < 2 + kGameComputerIdSize + kHeaderSize + kTagSize)
		return false;
	type = static_cast<GcPacket>(data[0]);
	version = data[1];
	std::memcpy(app_id.data(), data + 2, kGameComputerIdSize);
	// The sealed part says the same type, so that one cannot be passed off as the other
	return data[2 + kGameComputerIdSize] == data[0];
}

bool OpenGcHandshake(const Key &hello_key, const uint8_t *data, size_t size, std::vector<uint8_t> &payload)
{
	const size_t skip = 2 + kGameComputerIdSize;
	if(size < skip)
		return false;
	return OpenPacket(hello_key, data + skip, size - skip, payload);
}

// ------------------------------------------------------------------ the app's short exchanges

std::vector<GameComputerInfo> FindGameComputers(const std::vector<Address> &to, uint32_t timeout_ms, uint32_t gap_ms)
{
	std::vector<GameComputerInfo> found;
	if(to.empty())
		return found;
	// One socket per family that is asked
	UdpSocket v4, v6;
	const std::string search = GameComputerSearchText();
	auto socket_for = [&](const Address &a) -> UdpSocket * {
		UdpSocket &s = a.IsIPv6() ? v6 : v4;
		if(!s.IsOpen())
		{
			std::string error;
			if(!s.OpenFor(a, &error))
				return nullptr;
			s.EnableBroadcast();
		}
		return &s;
	};
	auto ask = [&](const Address &a) {
		if(UdpSocket *s = socket_for(a))
			s->SendTo(reinterpret_cast<const uint8_t *>(search.data()), search.size(), a);
	};
	auto send_all = [&]() {
		for(const Address &a : to)
			ask(a);
	};
	const uint64_t start = NowMs();
	size_t asked = 0; // with a gap
	if(!gap_ms)
		send_all();
	uint64_t last_send = start;
	uint8_t buf[2048];
	while(ElapsedMs(NowMs(), start) < timeout_ms + static_cast<uint64_t>(gap_ms) * to.size())
	{
		while(gap_ms && asked < to.size() && ElapsedMs(NowMs(), start) >= static_cast<uint64_t>(gap_ms) * asked)
			ask(to[asked++]);
		// A lost search is asked again halfway
		if(!gap_ms && ElapsedMs(NowMs(), last_send) > std::max<uint32_t>(timeout_ms / 2, 100) && last_send == start)
		{
			send_all();
			last_send = NowMs();
		}
		for(UdpSocket *s : { &v4, &v6 })
		{
			if(!s->IsOpen())
				continue;
			Address from;
			const int n = s->RecvFrom(buf, sizeof(buf), from, v4.IsOpen() && v6.IsOpen() ? 10 : 20);
			if(n <= 0)
				continue;
			GameComputerInfo info;
			if(!ParseGameComputerInfo(buf, static_cast<size_t>(n), info))
				continue;
			const bool known = std::any_of(found.begin(), found.end(), [&](const GameComputerInfo &f) { return f.id == info.id; });
			if(known)
				continue;
			std::string address = from.ToString();
			// "1.2.3.4:9413" -> "1.2.3.4", "[::1]:9413" -> "::1"
			const size_t colon = address.rfind(':');
			if(colon != std::string::npos)
				address = address.substr(0, colon);
			if(address.size() > 2 && address.front() == '[' && address.back() == ']')
				address = address.substr(1, address.size() - 2);
			info.address = address;
			found.push_back(info);
		}
	}
	return found;
}

namespace {

/** Sends `packet` every `interval_ms` until `answer` takes what arrives (true) or the time is up. */
bool Exchange(UdpSocket &socket, const Address &to, const std::vector<uint8_t> &packet, uint32_t timeout_ms,
		uint32_t interval_ms, const std::function<bool(const uint8_t *, size_t)> &answer)
{
	const uint64_t start = NowMs();
	uint64_t last = 0;
	uint8_t buf[2048];
	while(ElapsedMs(NowMs(), start) < timeout_ms)
	{
		if(last == 0 || ElapsedMs(NowMs(), last) >= interval_ms)
		{
			socket.SendTo(packet.data(), packet.size(), to);
			last = NowMs();
		}
		Address from;
		const int n = socket.RecvFrom(buf, sizeof(buf), from, 20);
		if(n > 0 && from.SameEndpoint(to) && answer(buf, static_cast<size_t>(n)))
			return true;
	}
	return false;
}

} // namespace

GcPinAsk AskGameComputerForPin(const Address &to, const GameComputerId &app_id, const std::string &app_name,
		uint32_t timeout_ms)
{
	GcPinAsk result;
	UdpSocket socket;
	if(!socket.OpenFor(to, nullptr))
		return result;
	std::vector<uint8_t> packet;
	ByteWriter w(packet);
	w.U8(static_cast<uint8_t>(GcPacket::PairAsk));
	w.U8(kGameComputerVersion);
	w.Bytes(app_id.data(), app_id.size());
	w.Str8(TruncateUtf8(app_name, kMaxNameLength));
	Exchange(socket, to, packet, timeout_ms, 400, [&](const uint8_t *data, size_t size) {
		ByteReader r(data, size);
		if(static_cast<GcPacket>(r.U8()) != GcPacket::PairWait || r.U8() != kGameComputerVersion)
			return false;
		GameComputerId id{};
		r.Bytes(id.data(), id.size());
		const uint8_t shown = r.U8();
		const uint32_t seconds = r.U32();
		if(!r.ok() || id != app_id)
			return false;
		result.answered = true;
		result.shown = shown != 0;
		result.seconds_left = seconds;
		result.wait_seconds = seconds == 0 && r.remaining() >= 4 ? r.U32() : 0;
		return true;
	});
	return result;
}

GcPairOutcome PairWithGameComputer(const Address &to, const GameComputerId &app_id, const std::string &app_name,
		const GameComputerId &host_id, const std::string &pin, uint32_t timeout_ms)
{
	GcPairOutcome outcome;
	UdpSocket socket;
	if(!ValidGameComputerPin(pin) || !socket.OpenFor(to, nullptr))
		return outcome;
	std::array<uint8_t, 16> sid{};
	GcPake pake;
	if(!RandomBytes(sid.data(), sid.size()) || !pake.Start(pin, sid, app_id, host_id))
		return outcome;

	std::vector<uint8_t> start;
	{
		ByteWriter w(start);
		w.U8(static_cast<uint8_t>(GcPacket::PairStart));
		w.U8(kGameComputerVersion);
		w.Bytes(sid.data(), sid.size());
		w.Bytes(app_id.data(), app_id.size());
		w.Bytes(pake.own_public.data(), pake.own_public.size());
		w.Str8(TruncateUtf8(app_name, kMaxNameLength));
	}
	const uint64_t begun = NowMs();
	auto left = [&]() -> uint32_t {
		const uint64_t spent = ElapsedMs(NowMs(), begun);
		return spent >= timeout_ms ? 0 : static_cast<uint32_t>(timeout_ms - spent);
	};

	// Its value and its proof, or why not
	Key host_public{};
	std::array<uint8_t, 32> host_proof{};
	bool replied = false;
	outcome.result = GcPairResult::NoAnswer;
	Exchange(socket, to, start, left(), 500, [&](const uint8_t *data, size_t size) {
		ByteReader r(data, size);
		const GcPacket type = static_cast<GcPacket>(r.U8());
		if(r.U8() != kGameComputerVersion)
			return false;
		std::array<uint8_t, 16> got_sid{};
		r.Bytes(got_sid.data(), got_sid.size());
		if(!r.ok() || got_sid != sid)
			return false;
		if(type == GcPacket::PairRefuse)
		{
			const auto why = static_cast<GcPairRefusal>(r.U8());
			if(!r.ok())
				return false;
			outcome.result = why == GcPairRefusal::NoTriesLeft ? GcPairResult::NoTriesLeft : GcPairResult::NoPin;
			outcome.wait_seconds = why == GcPairRefusal::NoTriesLeft && r.remaining() >= 4 ? r.U32() : 0;
			return true;
		}
		if(type != GcPacket::PairReply)
			return false;
		r.Bytes(host_public.data(), host_public.size());
		r.Bytes(host_proof.data(), host_proof.size());
		if(!r.ok())
			return false;
		replied = true;
		return true;
	});
	if(!replied)
		return outcome;

	Key shared{};
	if(!pake.Finish(host_public, shared))
	{
		outcome.result = GcPairResult::WrongPin;
		return outcome;
	}
	const GcPairKeys keys = DeriveGcPairKeys(shared, sid, app_id, host_id, pake.own_public, host_public);
	const auto expected = GcProof(keys, "gc");
	if(!SameBytes(expected.data(), host_proof.data(), expected.size()))
	{
		// Another PIN than the one it shows (or somebody else answered)
		outcome.result = GcPairResult::WrongPin;
		return outcome;
	}

	std::vector<uint8_t> confirm;
	{
		ByteWriter w(confirm);
		w.U8(static_cast<uint8_t>(GcPacket::PairConfirm));
		w.U8(kGameComputerVersion);
		w.Bytes(sid.data(), sid.size());
		const auto proof = GcProof(keys, "app");
		w.Bytes(proof.data(), proof.size());
	}
	outcome.result = GcPairResult::NoAnswer;
	Exchange(socket, to, confirm, std::max<uint32_t>(left(), 2000), 400, [&](const uint8_t *data, size_t size) {
		ByteReader r(data, size);
		if(static_cast<GcPacket>(r.U8()) != GcPacket::PairDone || r.U8() != kGameComputerVersion)
			return false;
		std::array<uint8_t, 16> got_sid{};
		r.Bytes(got_sid.data(), got_sid.size());
		GameComputerId id{};
		r.Bytes(id.data(), id.size());
		const std::string name = r.Str8();
		const std::string kind = r.Str8();
		std::array<uint8_t, 32> proof{};
		r.Bytes(proof.data(), proof.size());
		if(!r.ok() || got_sid != sid)
			return false;
		std::vector<uint8_t> extra(id.begin(), id.end());
		extra.insert(extra.end(), name.begin(), name.end());
		extra.push_back(0);
		extra.insert(extra.end(), kind.begin(), kind.end());
		const auto done = GcProof(keys, "done", extra);
		if(!SameBytes(done.data(), proof.data(), proof.size()))
			return false;
		outcome.result = GcPairResult::Paired;
		outcome.key = keys.pair;
		outcome.host_id = id;
		outcome.name = ShownName(name, kind);
		outcome.kind = kind;
		return true;
	});
	return outcome;
}

bool ListGameComputerTargets(const Address &to, const GameComputerId &app_id, const Key &pair_key,
		std::vector<GameComputerTarget> &out, uint32_t timeout_ms, std::string *error)
{
	out.clear();
	UdpSocket socket;
	if(!socket.OpenFor(to, error))
		return false;
	HandshakeNonce nonce{};
	RandomBytes(nonce.data(), nonce.size());
	std::vector<uint8_t> payload;
	{
		ByteWriter w(payload);
		w.U8(kGameComputerVersion);
		w.Bytes(nonce.data(), nonce.size());
	}
	std::vector<uint8_t> packet;
	if(!SealGcHandshake(GcPacket::TargetsAsk, app_id, DeriveGcHelloKey(pair_key), payload, packet))
		return false;
	const Key welcome_key = DeriveGcWelcomeKey(pair_key);
	std::map<uint8_t, GameComputerTarget> got;
	int count = -1;
	bool not_paired = false;
	const bool done = Exchange(socket, to, packet, timeout_ms, 600, [&](const uint8_t *data, size_t size) {
		if(size >= 2 && static_cast<GcPacket>(data[0]) == GcPacket::Reject && data[1] == kGameComputerVersion)
		{
			// In the clear: this app is not (any more) one it knows
			ByteReader r(data + 2, size - 2);
			GameComputerId id{};
			r.Bytes(id.data(), id.size());
			if(r.ok() && id == app_id && static_cast<GcRejectReason>(r.U8()) == GcRejectReason::NotPaired && r.ok())
			{
				not_paired = true;
				return true;
			}
			return false;
		}
		std::vector<uint8_t> plain;
		if(size < 1 || static_cast<GcPacket>(data[0]) != GcPacket::Targets || !OpenPacket(welcome_key, data, size, plain))
			return false;
		ByteReader r(plain.data(), plain.size());
		HandshakeNonce echo{};
		if(r.U8() != kGameComputerVersion || !r.Bytes(echo.data(), echo.size()) || echo != nonce)
			return false;
		const uint8_t index = r.U8();
		const uint8_t total = r.U8();
		if(!r.ok())
			return false;
		count = total;
		if(total > 0)
		{
			GameComputerTarget t;
			if(!ReadGameComputerTarget(r, t) || index >= total)
				return false;
			got[index] = t;
		}
		return static_cast<int>(got.size()) >= count;
	});
	if(not_paired)
	{
		if(error)
			*error = "not paired";
		return false;
	}
	if(!done)
	{
		if(error)
			*error = count < 0 ? "no answer" : "only part of the list arrived";
		return false;
	}
	for(auto &e : got)
		out.push_back(e.second);
	return true;
}

bool AskGameComputerToUpdate(const Address &to, const GameComputerId &app_id, const Key &pair_key,
		GcUpdateAnswer &answer, std::string &text, uint32_t timeout_ms, std::string *error)
{
	UdpSocket socket;
	if(!socket.OpenFor(to, error))
		return false;
	HandshakeNonce nonce{};
	RandomBytes(nonce.data(), nonce.size());
	std::vector<uint8_t> payload;
	{
		ByteWriter w(payload);
		w.U8(kGameComputerVersion);
		w.Bytes(nonce.data(), nonce.size());
	}
	std::vector<uint8_t> packet;
	if(!SealGcHandshake(GcPacket::UpdateAsk, app_id, DeriveGcHelloKey(pair_key), payload, packet))
		return false;
	const Key welcome_key = DeriveGcWelcomeKey(pair_key);
	bool not_paired = false;
	const bool done = Exchange(socket, to, packet, timeout_ms, 600, [&](const uint8_t *data, size_t size) {
		if(size >= 2 && static_cast<GcPacket>(data[0]) == GcPacket::Reject && data[1] == kGameComputerVersion)
		{
			// In the clear: this app is not (any more) one it knows
			ByteReader r(data + 2, size - 2);
			GameComputerId id{};
			r.Bytes(id.data(), id.size());
			if(r.ok() && id == app_id && static_cast<GcRejectReason>(r.U8()) == GcRejectReason::NotPaired && r.ok())
			{
				not_paired = true;
				return true;
			}
			return false;
		}
		std::vector<uint8_t> plain;
		if(size < 1 || static_cast<GcPacket>(data[0]) != GcPacket::UpdateReply || !OpenPacket(welcome_key, data, size, plain))
			return false;
		ByteReader r(plain.data(), plain.size());
		HandshakeNonce echo{};
		if(r.U8() != kGameComputerVersion || !r.Bytes(echo.data(), echo.size()) || echo != nonce)
			return false;
		const uint8_t said = r.U8();
		const std::string words = r.Str16();
		if(!r.ok())
			return false;
		answer = said == static_cast<uint8_t>(GcUpdateAnswer::WillUpdate) ? GcUpdateAnswer::WillUpdate
			: said == static_cast<uint8_t>(GcUpdateAnswer::WithTheApp) ? GcUpdateAnswer::WithTheApp : GcUpdateAnswer::Cannot;
		text = words;
		return true;
	});
	if(not_paired)
	{
		if(error)
			*error = "not paired";
		return false;
	}
	if(!done)
	{
		if(error)
			*error = "no answer";
		return false;
	}
	return true;
}

} // namespace coplay
