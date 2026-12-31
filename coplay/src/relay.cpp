// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/relay.h>
#include <coplay/invite.h>
#include <coplay/supporter.h>

#include <set>

#include <coplay/video.h>

#include <openssl/evp.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

namespace coplay {

static const char kRelayScheme[] = "psrpt-relay://";
/** A guest that knocked and stopped asking before the host let it in is forgotten after this long. */
static const uint32_t kUnwelcomedTimeoutMs = 10000;
/** After the host is done with a guest, what it sent last still goes out for this long. */
static const uint32_t kCloseDelayMs = 400;
static const size_t kMaxSeenNonces = 512;
static const size_t kMaxWebSeen = 256;
/**
 * Hellos of one session that are on their way to its host and back at once, kMaxKnocksPerNetwork of
 * them from one network. Whom the host tells to wait stands at the door, and is not among them.
 */
static const size_t kMaxOnTheirWay = 16;
/**
 * With the door full, a newcomer is passed on to the host at most this often, and each of them once in
 * this long: it may know them, but need not hear all the time of everybody who waits without a place.
 * Often enough for a host that lists them: it lets somebody in with their next Hello, and forgets who
 * has not knocked for HostConfig::pending_timeout_ms.
 */
static const uint32_t kPastDoorMs = 100;
static const uint32_t kTurnedAwayMs = 5000;
static const size_t kMaxTurnedAway = 512;
static const size_t kMaxLetIn = 256;
/** The picture kept for answering requests for lost fragments: frames and bytes. */
static const size_t kMaxCachedFrames = 240;
static const size_t kMaxCachedBytes = 48 * 1024 * 1024;
/** A fragment asked of the host is not asked again for this long; the guests asking meanwhile wait for it. */
static const uint32_t kAskAgainMs = 250;
static const uint32_t kAskedForgetMs = 2000;
/** A key frame instead of what is beyond a guest's budget is asked of the host at most this often for it. */
static const uint32_t kKeyframeInsteadMs = 500;
/** Fragments asked of the host that are kept in mind at once; beyond that, requests go up as they are. */
static const size_t kMaxAsked = 16384;
/** Hosts answered whose first packet under the new keys has not come yet. */
static const size_t kMaxPendingTrunks = 8;
static const uint32_t kPendingTrunkMs = 10000;
/** Hosts' hellos worked on per second at most: each costs a key agreement, whoever sent it. */
static const uint32_t kMaxHandshakesPerSecond = 64;
/** What the host is to leave at the meeting point for browsers goes up again this often while there is any. */
static const uint32_t kAnswersRepeatMs = 2000;
// A browser whose connection cannot keep up, as in Host
static const uint32_t kWebBacklogMs = 250;
static const uint32_t kWebBehindCount = 3;
static const uint32_t kWebBehindWindowMs = 20000;

// ------------------------------------------------------------------ the link and the keys

std::string RelayKeyToString(const Key &key)
{
	return Base64UrlEncode(key.data(), key.size());
}

bool RelayKeyFromString(const std::string &text, Key &key)
{
	std::vector<uint8_t> raw;
	if(!Base64UrlDecode(text, raw) || raw.size() != kKeySize)
		return false;
	std::memcpy(key.data(), raw.data(), kKeySize);
	return true;
}

std::string MakeRelayAccessKey()
{
	uint8_t raw[16];
	if(!RandomBytes(raw, sizeof(raw)))
		return std::string();
	return Base64UrlEncode(raw, sizeof(raw));
}

static bool Base64UrlText(const std::string &text)
{
	for(char c : text)
	{
		if(!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
			return false;
	}
	return !text.empty();
}

// kSupporterKeyPrefix: supporter.h

bool IsSupporterKey(const std::string &text)
{
	// "psrpt-s1." payload "." signature: it has to fit the hello's access key (Str8)
	const size_t prefix = std::strlen(kSupporterKeyPrefix);
	if(text.size() <= prefix || text.size() > 250 || text.compare(0, prefix, kSupporterKeyPrefix) != 0)
		return false;
	const size_t dot = text.find('.', prefix);
	return dot != std::string::npos && Base64UrlText(text.substr(prefix, dot - prefix)) && Base64UrlText(text.substr(dot + 1));
}

bool ValidRelayAccessKey(const std::string &text)
{
	if(IsSupporterKey(text))
		return true;
	return text.size() >= 16 && text.size() <= 64 && Base64UrlText(text);
}

RelayKeyCheck CheckSupporterKey(const std::string &key, const Key &public_key, uint64_t now_unix)
{
	// The one place where a signed supporter key is checked: coplay's verifier of supporter keys
	// (supporter.h), as the app and the room links check them. Revoked ids are the relay's own list.
	RelayKeyCheck check;
	check.valid = false;
	check.refusal = TrunkRefusal::KeyRefused;
	if(!IsSupporterKey(key))
		return check;
	SupporterPublicKey pub;
	static_assert(sizeof(SupporterPublicKey) == sizeof(Key), "a relay's public key is a supporter public key");
	std::memcpy(pub.data(), public_key.data(), pub.size());
	SupporterKey k;
	const SupporterCheck c = CheckSupporterKey(key, pub, static_cast<int64_t>(now_unix), std::set<std::string>(), &k);
	check.id = k.id;
	check.valid = c == SupporterCheck::Valid;
	check.refusal = c == SupporterCheck::Expired ? TrunkRefusal::KeyExpired : TrunkRefusal::KeyRefused;
	return check;
}

std::string RelayAccessKeyHash(const std::string &key)
{
	uint8_t digest[32];
	unsigned int len = 0;
	if(EVP_Digest(key.data(), key.size(), digest, &len, EVP_sha256(), nullptr) != 1 || len != sizeof(digest))
		return std::string();
	return Base64UrlEncode(digest, sizeof(digest));
}

std::string EncodeRelayLink(const RelayLink &link)
{
	std::string host = link.host;
	if(host.find(':') != std::string::npos && host.front() != '[')
		host = "[" + host + "]";
	std::string text = kRelayScheme + host + ":" + std::to_string(link.port) + "/" + RelayKeyToString(link.identity);
	if(!link.access.empty())
		text += "?key=" + link.access;
	return text;
}

bool DecodeRelayLink(const std::string &text, RelayLink &link, std::string *error)
{
	auto fail = [error](const char *msg) {
		if(error)
			*error = msg;
		return false;
	};
	size_t a = 0;
	size_t b = text.size();
	auto is_space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	while(a < b && is_space(text[a]))
		a++;
	while(b > a && is_space(text[b - 1]))
		b--;
	// "controltogether-relay://…" since 0.9.0 (WithOldScheme)
	std::string s = WithOldScheme(text.substr(a, b - a));
	const size_t scheme_len = std::strlen(kRelayScheme);
	if(s.size() < scheme_len || s.compare(0, scheme_len, kRelayScheme) != 0)
		return fail("A relay's link starts with controltogether-relay://");
	s = s.substr(scheme_len);
	// What follows a "?": "name=value" joined by "&"; names this version does not know are skipped
	std::string access;
	const size_t question = s.find('?');
	if(question != std::string::npos)
	{
		const std::string extras = s.substr(question + 1);
		s = s.substr(0, question);
		size_t pos = 0;
		while(pos <= extras.size())
		{
			size_t end = extras.find('&', pos);
			if(end == std::string::npos)
				end = extras.size();
			const std::string pair = extras.substr(pos, end - pos);
			pos = end + 1;
			if(pair.compare(0, 4, "key=") == 0)
			{
				access = pair.substr(4);
				if(!ValidRelayAccessKey(access))
					return fail("The access key in the relay's link is malformed");
			}
		}
	}
	const size_t slash = s.rfind('/');
	if(slash == std::string::npos)
		return fail("The relay's link is incomplete");
	const std::string authority = s.substr(0, slash);
	std::string host;
	std::string port_text;
	if(!authority.empty() && authority.front() == '[')
	{
		const size_t close = authority.find(']');
		if(close == std::string::npos || (close + 1 < authority.size() && authority[close + 1] != ':'))
			return fail("The address in the relay's link is malformed");
		host = authority.substr(1, close - 1);
		if(close + 1 < authority.size())
			port_text = authority.substr(close + 2);
	}
	else
	{
		const size_t colon = authority.rfind(':');
		host = colon == std::string::npos ? authority : authority.substr(0, colon);
		if(colon != std::string::npos)
			port_text = authority.substr(colon + 1);
	}
	if(host.empty() || host == "-")
		return fail("The relay's link has no address");
	uint16_t port = kDefaultPort;
	if(!port_text.empty())
	{
		if(port_text.size() > 5 || port_text.find_first_not_of("0123456789") != std::string::npos)
			return fail("The port in the relay's link is not a number");
		const long v = std::strtol(port_text.c_str(), nullptr, 10);
		if(v < 1 || v > 65535)
			return fail("The port in the relay's link is out of range");
		port = static_cast<uint16_t>(v);
	}
	Key identity{};
	if(!RelayKeyFromString(s.substr(slash + 1), identity))
		return fail("The relay's link is damaged (its key part)");
	link.host = host;
	link.port = port;
	link.identity = identity;
	link.access = access;
	return true;
}

bool MakeRelayKeyPair(Key &private_key, Key &public_key)
{
	EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
	if(!ctx)
		return false;
	EVP_PKEY *pkey = nullptr;
	bool ok = EVP_PKEY_keygen_init(ctx) == 1 && EVP_PKEY_keygen(ctx, &pkey) == 1;
	size_t priv_len = private_key.size();
	size_t pub_len = public_key.size();
	ok = ok && EVP_PKEY_get_raw_private_key(pkey, private_key.data(), &priv_len) == 1 && priv_len == kKeySize
		&& EVP_PKEY_get_raw_public_key(pkey, public_key.data(), &pub_len) == 1 && pub_len == kKeySize;
	EVP_PKEY_free(pkey);
	EVP_PKEY_CTX_free(ctx);
	return ok;
}

bool RelayPublicKey(const Key &private_key, Key &public_key)
{
	EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, private_key.data(), private_key.size());
	if(!pkey)
		return false;
	size_t pub_len = public_key.size();
	const bool ok = EVP_PKEY_get_raw_public_key(pkey, public_key.data(), &pub_len) == 1 && pub_len == kKeySize;
	EVP_PKEY_free(pkey);
	return ok;
}

bool RelayAgree(const Key &own_private, const Key &other_public, Key &shared)
{
	EVP_PKEY *own = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr, own_private.data(), own_private.size());
	EVP_PKEY *other = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr, other_public.data(), other_public.size());
	EVP_PKEY_CTX *ctx = own ? EVP_PKEY_CTX_new(own, nullptr) : nullptr;
	size_t len = shared.size();
	bool ok = ctx && other && EVP_PKEY_derive_init(ctx) == 1 && EVP_PKEY_derive_set_peer(ctx, other) == 1
		&& EVP_PKEY_derive(ctx, shared.data(), &len) == 1 && len == kKeySize;
	EVP_PKEY_CTX_free(ctx);
	EVP_PKEY_free(other);
	EVP_PKEY_free(own);
	// A public key of small order gives all zeros: nothing secret about that
	uint8_t any = 0;
	for(uint8_t b : shared)
		any |= b;
	return ok && any != 0;
}

static Key DeriveHandshakeKey(const Key &shared, const Key &ephemeral_public, const Key &identity, const char *info)
{
	uint8_t salt[2 * kKeySize];
	std::memcpy(salt, ephemeral_public.data(), kKeySize);
	std::memcpy(salt + kKeySize, identity.data(), kKeySize);
	return HkdfSha256(shared.data(), shared.size(), salt, sizeof(salt), info);
}

Key DeriveRelayHelloKey(const Key &shared, const Key &ephemeral_public, const Key &identity)
{
	return DeriveHandshakeKey(shared, ephemeral_public, identity, "psrpt relay hello");
}

Key DeriveRelayWelcomeKey(const Key &shared, const Key &ephemeral_public, const Key &identity)
{
	return DeriveHandshakeKey(shared, ephemeral_public, identity, "psrpt relay welcome");
}

RelaySessionKeys DeriveRelaySessionKeys(const Key &shared, const HandshakeNonce &host_nonce, const HandshakeNonce &relay_nonce)
{
	uint8_t salt[2 * kHandshakeNonceSize];
	std::memcpy(salt, host_nonce.data(), kHandshakeNonceSize);
	std::memcpy(salt + kHandshakeNonceSize, relay_nonce.data(), kHandshakeNonceSize);
	RelaySessionKeys k;
	k.host_to_relay = HkdfSha256(shared.data(), shared.size(), salt, sizeof(salt), "psrpt relay host to relay");
	k.relay_to_host = HkdfSha256(shared.data(), shared.size(), salt, sizeof(salt), "psrpt relay relay to host");
	return k;
}

bool SealRelayHello(const Key &hello_key, const Key &ephemeral_public, const std::vector<uint8_t> &payload, std::vector<uint8_t> &out)
{
	std::vector<uint8_t> sealed;
	if(!SealHandshakePacket(hello_key, kRelayHello, payload.data(), payload.size(), sealed))
		return false;
	// The key it was sealed with comes from the public key, which therefore goes in the clear;
	// changing it changes the key, and opening fails
	out.assign(sealed.begin(), sealed.begin() + kHeaderSize);
	out.insert(out.end(), ephemeral_public.begin(), ephemeral_public.end());
	out.insert(out.end(), sealed.begin() + kHeaderSize, sealed.end());
	return true;
}

bool RelayHelloEphemeral(const uint8_t *packet, size_t size, Key &ephemeral_public)
{
	if(size < kHeaderSize + kKeySize + kTagSize || size > kMaxDatagram)
		return false;
	std::memcpy(ephemeral_public.data(), packet + kHeaderSize, kKeySize);
	return true;
}

bool OpenRelayHello(const Key &hello_key, const uint8_t *packet, size_t size, std::vector<uint8_t> &payload)
{
	if(size < kHeaderSize + kKeySize + kTagSize || size > kMaxDatagram)
		return false;
	std::vector<uint8_t> sealed(packet, packet + kHeaderSize);
	sealed.insert(sealed.end(), packet + kHeaderSize + kKeySize, packet + size);
	return OpenPacket(hello_key, sealed.data(), sealed.size(), payload);
}

// ------------------------------------------------------------------ the relay

static uint64_t UnixSeconds()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(
		std::chrono::system_clock::now().time_since_epoch()).count());
}

uint32_t RelayMonthOf(uint64_t unix_seconds)
{
	// The civil date of a day since 1970 (proleptic Gregorian), without the C library's time zones
	const int64_t z = static_cast<int64_t>(unix_seconds / 86400) + 719468;
	const int64_t era = z / 146097;
	const unsigned doe = static_cast<unsigned>(z - era * 146097);
	const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const unsigned mp = (5 * doy + 2) / 153;
	const unsigned m = mp < 10 ? mp + 3 : mp - 9;
	const int64_t y = static_cast<int64_t>(yoe) + era * 400 + (m <= 2);
	return static_cast<uint32_t>(y * 100 + m);
}

Relay::Relay(const RelayConfig &config_in, const RelayCallbacks &callbacks)
	: config(config_in), callbacks(callbacks)
{
	RelayPublicKey(config.identity, identity_public);
	open = config.open;
	for(const RelayAccessKey &k : config.access_keys)
		access[k.hash] = k;
	revoked_ids = std::set<std::string>(config.revoked_supporter_ids.begin(), config.revoked_supporter_ids.end());
	// What the keys sent this month before this start: the share counts across restarts
	month_now = RelayMonthOf(WallClock());
	for(const RelayKeyUsage &before : config.month_before)
	{
		if(before.account.empty() || before.month != month_now)
			continue;
		RelayKeyUsage &u = usage[before.account];
		u.account = before.account;
		u.month = before.month;
		u.month_bytes_to_guests = before.month_bytes_to_guests;
	}
}

uint64_t Relay::WallClock() const
{
	return config.clock ? config.clock() : UnixSeconds();
}

uint64_t &Relay::MonthBytes(RelayKeyUsage &u)
{
	if(u.month != month_now)
	{
		u.month = month_now;
		u.month_bytes_to_guests = 0;
	}
	return u.month_bytes_to_guests;
}

bool Relay::OverShare(const std::string &account)
{
	if(!config.key_month_bytes || account.empty())
		return false;
	auto it = usage.find(account);
	return it != usage.end() && MonthBytes(it->second) >= config.key_month_bytes;
}

void Relay::EndSessionsOverShare(Deferred &d)
{
	if(!config.key_month_bytes)
		return;
	pending_trunks.erase(std::remove_if(pending_trunks.begin(), pending_trunks.end(),
		[&](const PendingTrunk &p) { return OverShare(p.access); }), pending_trunks.end());
	std::vector<Session *> ended;
	for(auto &s : sessions)
	{
		if(s->trunk_id && OverShare(s->access))
			ended.push_back(s.get());
	}
	for(Session *s : ended)
	{
		// As with a revoked key, and why: apps built before the share read no further than the type
		const std::vector<uint8_t> m = { static_cast<uint8_t>(TrunkMessage::Revoked),
			static_cast<uint8_t>(TrunkRefusal::KeyOverShare) };
		SendTrunk(*s, m);
		SendTrunk(*s, m);
		d.logs.push_back("An access key has sent its share for this month: the session that used it ends");
		EndSession(s);
	}
}

Relay::~Relay()
{
	Stop();
}

bool Relay::Admit(const std::string &key, uint64_t now_unix, std::string &account, TrunkRefusal &refusal) const
{
	account.clear();
	if(open)
		return true;
	if(key.empty())
	{
		refusal = TrunkRefusal::KeyNeeded;
		return false;
	}
	// A plain key of the relay's own list
	const std::string hash = RelayAccessKeyHash(key);
	auto it = access.find(hash);
	if(it != access.end())
	{
		if(it->second.expires && now_unix > it->second.expires)
		{
			refusal = TrunkRefusal::KeyExpired;
			return false;
		}
		account = hash;
		return true;
	}
	// A signed supporter key, where the relay takes them
	if(config.check_supporter_key && IsSupporterKey(key))
	{
		const RelayKeyCheck check = config.check_supporter_key(key);
		if(!check.valid || check.id.empty())
		{
			refusal = check.valid ? TrunkRefusal::KeyRefused : check.refusal;
			return false;
		}
		if(revoked_ids.count(check.id))
		{
			refusal = TrunkRefusal::KeyRefused;
			return false;
		}
		account = "id:" + check.id;
		return true;
	}
	refusal = TrunkRefusal::KeyRefused;
	return false;
}

bool Relay::AccountRevoked(const std::string &account) const
{
	if(open)
		return false;
	if(account.compare(0, 3, "id:") == 0)
		return revoked_ids.count(account.substr(3)) > 0;
	return account.empty() || !access.count(account);
}

void Relay::EndRevokedSessions(Deferred &d)
{
	// Taken back: no new session with it, and the one with it ends. Run out: no new one.
	pending_trunks.erase(std::remove_if(pending_trunks.begin(), pending_trunks.end(),
		[&](const PendingTrunk &p) { return AccountRevoked(p.access); }), pending_trunks.end());
	std::vector<Session *> ended;
	for(auto &s : sessions)
	{
		if(s->trunk_id && AccountRevoked(s->access))
			ended.push_back(s.get());
	}
	for(Session *s : ended)
	{
		const std::vector<uint8_t> m = { static_cast<uint8_t>(TrunkMessage::Revoked),
			static_cast<uint8_t>(TrunkRefusal::KeyRefused) };
		SendTrunk(*s, m);
		SendTrunk(*s, m);
		d.logs.push_back("An access key was revoked: the session that used it ends");
		EndSession(s);
	}
}

void Relay::SetRevokedSupporterIds(const std::vector<std::string> &ids)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		revoked_ids = std::set<std::string>(ids.begin(), ids.end());
		EndRevokedSessions(d);
	}
	Fire(d);
}

void Relay::SetAccess(bool open_now, const std::vector<RelayAccessKey> &keys)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		open = open_now;
		access.clear();
		for(const RelayAccessKey &k : keys)
			access[k.hash] = k;
		EndRevokedSessions(d);
	}
	Fire(d);
}

std::vector<RelayKeyUsage> Relay::Usage()
{
	std::lock_guard<std::mutex> lock(mutex);
	const uint64_t now = NowMs();
	for(auto &s : sessions)
		CountTime(*s, now);
	std::vector<RelayKeyUsage> out;
	for(const auto &entry : usage)
		out.push_back(entry.second);
	return out;
}

void Relay::CountTime(Session &s, uint64_t now_ms)
{
	if(s.access.empty())
		return;
	RelayKeyUsage &u = usage[s.access];
	u.account = s.access;
	if(s.up && s.counted_ms)
	{
		const uint64_t ms = ElapsedMs(now_ms, s.counted_ms);
		u.seconds += ms / 1000;
		s.counted_ms += ms - ms % 1000;
		u.last_used = WallClock();
	}
	else
		s.counted_ms = now_ms;
}

bool Relay::Start(std::string *error)
{
	if(running)
		return true;
	if(!socket.Bind(config.port, error))
		return false;
	stop_requested = false;
	running = true;
	if(!config.stun_servers.empty())
		stun_resolver.Start(config.stun_servers);
	if(config.web.enabled)
	{
		WebGateway::Callbacks wc;
		wc.on_message = [this](uint64_t peer, const uint8_t *data, size_t size) { OnWebMessage(peer, data, size); };
		wc.on_closed = [this](uint64_t peer) { OnWebClosed(peer); };
		wc.on_answers_changed = [this]() { OnWebAnswers(); };
		wc.on_log = callbacks.on_log;
		web = config.web_factory ? config.web_factory(config.web, wc) : CreateWebGateway(config.web, wc);
	}
	thread = std::thread(&Relay::ThreadMain, this);
	return true;
}

void Relay::Stop()
{
	if(!running)
		return;
	stop_requested = true;
	if(thread.joinable())
		thread.join();
	std::unique_ptr<WebGateway> gateway;
	{
		std::lock_guard<std::mutex> lock(mutex);
		gateway = std::move(web);
	}
	gateway.reset(); // its thread has ended when this returns
	socket.Close();
	{
		std::lock_guard<std::mutex> lock(mutex);
		const uint64_t now = NowMs();
		for(auto &s : sessions)
			CountTime(*s, now);
		peers.clear();
		sessions.clear();
		web_sessions.clear();
	}
	running = false;
}

RelayStatus Relay::Status()
{
	std::lock_guard<std::mutex> lock(mutex);
	RelayStatus st;
	for(const auto &s : sessions)
	{
		if(s->up)
		{
			st.host = true;
			st.sessions++;
		}
	}
	for(const auto &entry : peers)
	{
		const Peer &p = *entry.second;
		if(p.welcomed && !p.closing_ms)
		{
			st.guests++;
			st.browsers += p.web_peer != 0;
		}
	}
	Address seen = stun.Public();
	if(seen.IsValid())
		st.public_address = seen.ToString();
	st.stun_gave_up = stun.GaveUp();
	st.web = web != nullptr;
	st.bytes_from_host = bytes_from_host;
	st.bytes_to_guests = bytes_to_guests;
	st.fragments_from_cache = fragments_from_cache;
	st.fragments_asked = fragments_asked;
	return st;
}

void Relay::ThreadMain()
{
	uint8_t buf[2048];
	while(!stop_requested)
	{
		Address from;
		int n = socket.RecvFrom(buf, sizeof(buf), from, 5);
		Deferred d;
		{
			std::lock_guard<std::mutex> lock(mutex);
			uint64_t now = NowMs();
			// At the limit nothing more is read, as in Host: whatever was read is handled
			for(int drained = 0; n > 0;)
			{
				HandlePacket(buf, static_cast<size_t>(n), from, now, d);
				if(++drained >= 64)
					break;
				n = socket.RecvFrom(buf, sizeof(buf), from, 0);
			}
			Tick(now, d);
		}
		Fire(d);
		if(n < 0)
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
}

void Relay::Fire(Deferred &d)
{
	if(callbacks.on_log)
	{
		for(const std::string &line : d.logs)
			callbacks.on_log(line);
	}
	// Without the lock: a gateway may tell of new answers from within Offer()
	if(web)
	{
		for(const WebOffer &offer : d.offers)
		{
			if(web->Offer(offer))
				continue;
			// As many as can be are on their way in: its turn comes when its host hands the note on again
			std::lock_guard<std::mutex> lock(mutex);
			auto it = web_sessions.find(offer.peer_id);
			if(it == web_sessions.end())
				continue;
			if(Session *s = it->second)
				s->web_seen.erase(std::remove(s->web_seen.begin(), s->web_seen.end(), offer.peer_id), s->web_seen.end());
			web_sessions.erase(it);
		}
	}
	if(d.answers_changed)
		OnWebAnswers();
}

Relay::Session *Relay::FindSession(uint32_t trunk_id)
{
	if(!trunk_id)
		return nullptr;
	for(auto &s : sessions)
	{
		if(s->trunk_id == trunk_id)
			return s.get();
	}
	return nullptr;
}

bool Relay::SendTrunk(Session &s, const std::vector<uint8_t> &message)
{
	if(!s.up || !s.trunk_id)
		return false;
	std::vector<uint8_t> packet;
	if(!SealPacket(s.keys.relay_to_host, kRelayData, s.trunk_id, ++s.counter, message.data(), message.size(), packet,
			kTrunkMaxPayload))
		return false;
	return socket.SendTo(packet.data(), packet.size(), s.host_addr);
}

void Relay::SendRaw(Peer &p, const uint8_t *data, size_t size)
{
	bytes_to_guests += size;
	if(p.session && !p.session->access.empty())
	{
		RelayKeyUsage &u = usage[p.session->access];
		u.bytes_to_guests += size;
		MonthBytes(u) += size;
	}
	if(p.web_peer)
	{
		if(web)
			web->Send(p.web_peer, data, size);
	}
	else
		socket.SendTo(data, size, p.addr);
}

void Relay::SendToPeer(Peer &p, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms)
{
	if(!p.welcomed || size > kMaxPayload)
		return;
	if((type == PacketType::Video || type == PacketType::VideoConfig) && !VideoFor(p, type, payload, size, now_ms))
		return;
	if(type == PacketType::Video)
	{
		ByteReader r(payload, size);
		VideoFragmentHeader h;
		if(ReadVideoFragmentHeader(r, h) && !(h.flags & kVideoRetransmit))
			p.resend.OnSent(size, (h.flags & kVideoKey) != 0, h.total_size);
	}
	if(p.web_peer)
	{
		// A browser gets the packet without header and seal: its connection provides both
		uint8_t frame[1 + kMaxPayload];
		frame[0] = static_cast<uint8_t>(type);
		if(size)
			std::memcpy(frame + 1, payload, size);
		SendRaw(p, frame, 1 + size);
		return;
	}
	std::vector<uint8_t> packet;
	if(SealPacket(p.keys.host_to_guest, type, p.id, ++p.send_counter, payload, size, packet))
		SendRaw(p, packet.data(), packet.size());
}

bool Relay::VideoFor(Peer &p, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms)
{
	if(!p.web_peer)
		return true;
	if(!web)
		return false;
	// The same as the host does for a browser of its own: while what waits for its connection
	// piles up, more would only make the pile higher. Then the picture starts over with a key frame.
	if(!web->Buffered(p.web_peer))
		p.backlog_ms = 0;
	else if(!p.backlog_ms)
		p.backlog_ms = now_ms;
	if(!p.starved && p.backlog_ms && ElapsedMs(now_ms, p.backlog_ms) > kWebBacklogMs)
	{
		p.starved = true;
		p.awaiting_key = true;
	}
	if(p.starved)
		return false;
	if(type != PacketType::Video || !p.awaiting_key)
		return true;
	ByteReader r(payload, size);
	VideoFragmentHeader h;
	if(!ReadVideoFragmentHeader(r, h) || !(h.flags & kVideoKey))
		return false; // of no use to it before the next key frame
	p.awaiting_key = false;
	return true;
}

Relay::Peer *Relay::FindByNonce(const Session &s, const HandshakeNonce &nonce)
{
	for(auto &entry : peers)
	{
		if(entry.second->session == &s && !entry.second->web_peer && entry.second->guest_nonce == nonce)
			return entry.second.get();
	}
	return nullptr;
}

Relay::Peer *Relay::FindByWebPeer(uint64_t web_peer)
{
	for(auto &entry : peers)
	{
		if(entry.second->web_peer == web_peer)
			return entry.second.get();
	}
	return nullptr;
}

bool Relay::DoorOpen(const Session &s, const std::string &network, uint64_t now_ms, Peer *&goes)
{
	std::vector<AtTheDoor> waiting;
	std::vector<Peer *> who;
	for(auto &entry : peers)
	{
		Peer &p = *entry.second;
		if(p.session != &s || !p.waits || p.welcomed)
			continue;
		waiting.push_back({ p.network, p.last_rx_ms });
		who.push_back(&p);
	}
	size_t index = 0;
	const bool open = RoomAtTheDoor(waiting, network, now_ms, index);
	goes = open && index < who.size() ? who[index] : nullptr;
	return open;
}

bool Relay::SamePlayer(const Peer &p, const uint8_t *hello, size_t hello_size)
{
	HelloPayload h;
	ByteReader r(hello, hello_size);
	return !ReadHello(r, h) || (h.guest_nonce == p.guest_nonce && h.player_id == p.player_id && h.ticket == p.ticket);
}

void Relay::MakeRoom(const Peer &p, uint64_t now_ms)
{
	if(p.web_peer && (p.closing_ms || ElapsedMs(now_ms, p.last_rx_ms) >= kKnockQuietMs))
	{
		RemovePeer(p.id);
		return;
	}
	// Not seen for good: it may only have been cut off for a moment, and asks again with the same
	if(!p.web_peer)
		seen_nonces.erase(std::remove(seen_nonces.begin(), seen_nonces.end(), p.guest_nonce), seen_nonces.end());
	peers.erase(p.id);
}

void Relay::MayWait(Peer &p, uint64_t now_ms)
{
	if(p.waits || p.welcomed)
		return;
	Session &s = *p.session;
	if(p.claim == Claim::Ticket)
		s.knows_tickets = false;
	Peer *goes = nullptr;
	if(!DoorOpen(s, p.network, now_ms, goes))
	{
		s.turned_away.emplace_back(p.guest_nonce, now_ms);
		if(s.turned_away.size() > kMaxTurnedAway)
			s.turned_away.pop_front();
		MakeRoom(p, now_ms);
		return;
	}
	if(goes)
		MakeRoom(*goes, now_ms);
	p.waits = true;
}

Relay::Peer *Relay::NewPeer(Session &s, const std::string &where, const uint8_t *hello, size_t hello_size, uint64_t now_ms)
{
	auto p = std::make_unique<Peer>();
	p->session = &s;
	p->where = where;
	p->network = NetworkOf(where);
	p->created_ms = now_ms;
	p->last_rx_ms = now_ms;
	HelloPayload h;
	ByteReader r(hello, hello_size);
	if(ReadHello(r, h))
	{
		p->guest_nonce = h.guest_nonce;
		p->player_id = h.player_id;
		p->ticket = h.ticket;
		if(h.player_id && std::find(s.let_in.begin(), s.let_in.end(), h.player_id) != s.let_in.end())
			p->claim = Claim::LetInBefore;
		else
			p->claim = !h.ticket.empty() && s.knows_tickets ? Claim::Ticket : Claim::Newcomer;
	}
	// A full door keeps out nobody whom the host lets in at once. It is asked about everybody, but about
	// newcomers one by one then, and not again and again about those it told to wait already.
	Peer *goes = nullptr;
	if(p->claim <= Claim::Newcomer)
	{
		const bool door_open = DoorOpen(s, p->network, now_ms, goes);
		if(!door_open || goes)
		{
			if(s.past_door_ms && ElapsedMs(now_ms, s.past_door_ms) < kPastDoorMs)
				return nullptr;
			while(!s.turned_away.empty() && ElapsedMs(now_ms, s.turned_away.front().second) > kTurnedAwayMs)
				s.turned_away.pop_front();
			if(!door_open && std::any_of(s.turned_away.begin(), s.turned_away.end(),
				[&](const std::pair<HandshakeNonce, uint64_t> &t) { return t.first == p->guest_nonce; }))
				return nullptr;
			s.past_door_ms = now_ms;
		}
	}
	size_t on_their_way = 0, own = 0;
	for(const auto &entry : peers)
	{
		const Peer &o = *entry.second;
		if(o.session != &s || o.welcomed || o.waits)
			continue;
		on_their_way++;
		own += o.network == p->network;
	}
	const bool own_full = own >= kMaxKnocksPerNetwork;
	const bool session_full = on_their_way >= kMaxOnTheirWay;
	if(own_full || session_full || peers.size() >= config.max_peers)
	{
		// One that the host is done with or that has stopped asking makes room, else one that waits (it asks
		// again soon), else one with less of a claim; of those the one not heard of for the longest
		goes = nullptr;
		int goes_first = 0;
		for(auto &entry : peers)
		{
			Peer &o = *entry.second;
			if(o.welcomed || ((own_full || session_full) && (o.session != &s || o.waits || (own_full && o.network != p->network))))
				continue;
			const int first = o.closing_ms || ElapsedMs(now_ms, o.last_rx_ms) >= kKnockQuietMs ? 3
				: o.waits ? 2 : o.claim < p->claim ? 1 : 0;
			if(first > goes_first || (first && first == goes_first && o.last_rx_ms < goes->last_rx_ms))
			{
				goes = &o;
				goes_first = first;
			}
		}
		if(!goes)
			return nullptr;
		MakeRoom(*goes, now_ms);
	}
	do
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&p->id), sizeof(p->id));
	} while(p->id == 0 || peers.count(p->id));
	Peer *raw = p.get();
	peers[p->id] = std::move(p);
	return raw;
}

void Relay::TellHostGone(Peer &p)
{
	std::vector<uint8_t> m;
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Gone));
	w.U32(p.id);
	SendTrunk(*p.session, m);
}

void Relay::AskForKeyframe(Peer &p)
{
	std::vector<uint8_t> m;
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Packet));
	w.U32(p.id);
	w.U8(static_cast<uint8_t>(PacketType::KeyframeRequest));
	SendTrunk(*p.session, m);
}

void Relay::RemovePeer(uint32_t id)
{
	auto it = peers.find(id);
	if(it == peers.end())
		return;
	Peer &p = *it->second;
	if(p.welcomed && !p.closing_ms)
		p.session->budgets_left.Keep(p.network, std::move(p.resend), NowMs());
	if(p.web_peer)
	{
		web_closing.emplace_back(p.web_peer, NowMs() + kCloseDelayMs);
		web_sessions.erase(p.web_peer);
	}
	for(auto &a : p.session->asked)
		a.second.peers.erase(std::remove(a.second.peers.begin(), a.second.peers.end(), id), a.second.peers.end());
	peers.erase(it);
}

void Relay::DropPeers(Session &s)
{
	std::vector<uint32_t> ids;
	for(const auto &entry : peers)
	{
		if(entry.second->session == &s)
			ids.push_back(entry.first);
	}
	for(uint32_t id : ids)
		RemovePeer(id);
	s.video.clear();
	s.video_order.clear();
	s.video_bytes = 0;
	s.asked.clear();
}

void Relay::EndSession(Session *s)
{
	CountTime(*s, NowMs());
	DropPeers(*s);
	for(auto it = web_sessions.begin(); it != web_sessions.end();)
	{
		if(it->second == s)
		{
			// One the host told to wait may have no place here (MayWait()): it hears of the end all the same
			web_closing.emplace_back(it->first, NowMs() + kCloseDelayMs);
			it = web_sessions.erase(it);
		}
		else
			++it;
	}
	sessions.erase(std::remove_if(sessions.begin(), sessions.end(),
		[s](const std::unique_ptr<Session> &x) { return x.get() == s; }), sessions.end());
}

void Relay::SetSecret(Session &s, const Secret &secret)
{
	if(s.have_secret && secret == s.secret)
		return;
	s.have_secret = true;
	s.secret = secret;
	s.hello_key = DeriveHelloKey(secret);
	s.welcome_key = DeriveWelcomeKey(secret);
	// Browsers on their way in were answered under the old key
	s.web_seen.clear();
	s.answers_dirty = true;
	// And who is not in yet does not get in over a connection opened with that key
	const uint64_t close_ms = NowMs() + config.web.connect_timeout_ms;
	for(auto &entry : web_sessions)
	{
		const Peer *p = entry.second == &s ? FindByWebPeer(entry.first) : nullptr;
		if(entry.second != &s || (p && p->welcomed))
			continue;
		if(p)
			peers.erase(p->id);
		entry.second = nullptr;
		web_closing.emplace_back(entry.first, close_ms); // at the latest: one may still be connecting
	}
}

void Relay::HandlePacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d)
{
	// A STUN server telling this relay's address on the internet
	if(stun.Handle(data, size, from, now_ms))
		return;
	PacketHeader header;
	if(!ParseHeader(data, size, header))
		return;
	if(header.type == kRelayHello)
	{
		HandleTrunkHello(data, size, from, now_ms, d);
		return;
	}
	if(header.type == kRelayData)
	{
		std::vector<uint8_t> payload;
		Session *s = FindSession(header.conn_id);
		if(!s)
		{
			// The first packet of a host that was answered: only the host with the relay's link that
			// sent that very hello can seal it, so the connection is a trunk from now on
			auto pending = std::find_if(pending_trunks.begin(), pending_trunks.end(),
				[&](const PendingTrunk &p) { return p.id == header.conn_id; });
			if(pending == pending_trunks.end()
				|| !OpenPacket(pending->keys.host_to_relay, data, size, payload, kTrunkMaxDatagram))
				return;
			const PendingTrunk taken = *pending;
			pending_trunks.erase(pending);
			s = TakeTrunk(taken, from, now_ms, d);
			if(!s)
				return;
		}
		else if(!OpenPacket(s->keys.host_to_relay, data, size, payload, kTrunkMaxDatagram))
			return;
		if(!s->replay.Accept(header.counter))
			return;
		// Authenticated and fresh: follow the host if its address changed
		s->host_addr = from;
		s->rx_ms = now_ms;
		if(!s->up)
		{
			// It had gone quiet for a while (a network hiccup) and is back on the same connection
			s->up = true;
			s->down_ms = 0;
			s->counted_ms = now_ms;
			d.logs.push_back("A host is back");
		}
		bytes_from_host += payload.size();
		if(!s->access.empty())
			usage[s->access].bytes_from_host += payload.size();
		HandleTrunkMessage(*s, payload.data(), payload.size(), now_ms, d);
		return;
	}
	if(header.type == PacketType::Hello)
	{
		HandleGuestHello(data, size, header, from, now_ms);
		return;
	}
	if(header.version != kProtocolVersion)
		return;
	auto it = peers.find(header.conn_id);
	if(it == peers.end())
		return;
	Peer &p = *it->second;
	if(p.web_peer || !p.welcomed)
		return;
	std::vector<uint8_t> payload;
	if(!OpenPacket(p.keys.guest_to_host, data, size, payload) || !p.replay.Accept(header.counter))
		return;
	p.addr = from; // NAT rebinding, a network switch
	p.last_rx_ms = now_ms;
	p.confirmed = true;
	FromGuest(p, header.type, payload.data(), payload.size(), now_ms);
}

void Relay::HandleTrunkHello(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d)
{
	Key ephemeral{};
	if(!RelayHelloEphemeral(data, size, ephemeral))
		return;
	if(now_ms / 1000 != handshakes_second)
	{
		handshakes_second = now_ms / 1000;
		handshakes = 0;
	}
	if(++handshakes > kMaxHandshakesPerSecond)
		return; // a flood: the host that means it asks again in half a second
	Key shared{};
	if(!RelayAgree(config.identity, ephemeral, shared))
		return;
	const Key hello_key_here = DeriveRelayHelloKey(shared, ephemeral, identity_public);
	const Key welcome_key_here = DeriveRelayWelcomeKey(shared, ephemeral, identity_public);
	std::vector<uint8_t> payload;
	if(!OpenRelayHello(hello_key_here, data, size, payload))
		return; // not a host with this relay's link: stay silent
	ByteReader r(payload.data(), payload.size());
	HandshakeNonce nonce{};
	r.Bytes(nonce.data(), nonce.size());
	const uint8_t relay_version = r.U8();
	const uint8_t protocol = r.U8();
	const uint64_t host_session = r.U64();
	if(!r.ok())
		return;
	const std::string key = r.remaining() ? r.Str8() : std::string();
	if(!r.ok())
		return;
	// The key itself goes no further than Admit(): what is kept is whose it is (a hash or an id)

	auto refuse = [&](TrunkRefusal reason) {
		std::vector<uint8_t> body;
		ByteWriter w(body);
		w.Bytes(nonce.data(), nonce.size());
		w.U8(static_cast<uint8_t>(OlderAppsRefusal(reason)));
		w.U8(kRelayVersion);
		w.U8(kProtocolVersion);
		w.Str8(config.version);
		w.U8(static_cast<uint8_t>(reason)); // in full, for the apps that know it
		std::vector<uint8_t> packet;
		if(SealHandshakePacket(welcome_key_here, kRelayRefuse, body.data(), body.size(), packet))
			socket.SendTo(packet.data(), packet.size(), from);
	};

	// The host repeats its hello until it has an answer. Nothing here changes anything: a hello
	// carries nothing fresh, so it may as well be an old one sent again by somebody else. The
	// connection becomes a trunk once the host sends under its keys (TakeTrunk()).
	for(auto &s : sessions)
	{
		if(s->trunk_id && s->host_nonce == nonce)
		{
			socket.SendTo(s->welcome.data(), s->welcome.size(), from);
			return;
		}
	}
	for(const PendingTrunk &p : pending_trunks)
	{
		if(p.host_nonce == nonce)
		{
			socket.SendTo(p.welcome.data(), p.welcome.size(), from);
			return;
		}
	}
	if(relay_version != kRelayVersion || protocol != kProtocolVersion)
	{
		refuse(TrunkRefusal::Version);
		return;
	}
	// Only whom the owner lets in: every host with the link, or one with a key that is valid now
	TrunkRefusal refusal = TrunkRefusal::KeyNeeded;
	std::string account;
	if(!Admit(key, WallClock(), account, refusal))
	{
		refuse(refusal);
		return;
	}
	// A key that has sent its share for this month waits for the next one: the month as of now, since
	// a round may not have read the clock yet since the month changed (a host coming in its first moment)
	month_now = RelayMonthOf(WallClock());
	if(OverShare(account))
	{
		refuse(TrunkRefusal::KeyOverShare);
		return;
	}
	// One sharing session per key at a time; the same session coming back keeps its place
	const Session *same = nullptr;
	size_t alive = 0;
	for(const auto &s : sessions)
	{
		const bool s_alive = s->up && ElapsedMs(now_ms, s->rx_ms) < config.trunk_timeout_ms;
		alive += s_alive;
		if(s->host_session == host_session && s->access == account)
			same = s.get();
		else if(s_alive && !account.empty() && s->access == account)
		{
			refuse(TrunkRefusal::Busy);
			return;
		}
	}
	if(!same && alive >= config.max_sessions)
	{
		refuse(TrunkRefusal::Full);
		return;
	}

	PendingTrunk p;
	p.host_nonce = nonce;
	p.session = host_session;
	p.created_ms = now_ms;
	p.access = account;
	HandshakeNonce relay_nonce{};
	if(!RandomBytes(relay_nonce.data(), relay_nonce.size()))
		return;
	bool in_use = true;
	while(in_use)
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&p.id), sizeof(p.id));
		in_use = p.id == 0 || FindSession(p.id) != nullptr;
		for(const PendingTrunk &other : pending_trunks)
			in_use = in_use || other.id == p.id;
	}
	std::vector<uint8_t> body;
	ByteWriter w(body);
	w.Bytes(nonce.data(), nonce.size());
	w.Bytes(relay_nonce.data(), relay_nonce.size());
	w.U32(p.id);
	w.U8(kRelayVersion);
	w.U8(kProtocolVersion);
	w.U8(web ? kTrunkWeb | kTrunkWebByInvite : 0);
	w.Str8(config.version);
	// Since 0.9.5: the most to send for each guest (RelayConfig::max_kbps). At the end: apps
	// before read only up to the version; relays before send none, which is no limit
	w.U32(config.max_kbps);
	if(!SealHandshakePacket(welcome_key_here, kRelayWelcome, body.data(), body.size(), p.welcome))
		return;
	p.keys = DeriveRelaySessionKeys(shared, nonce, relay_nonce);
	// A few at once at most; the oldest goes first
	if(pending_trunks.size() >= kMaxPendingTrunks)
		pending_trunks.erase(pending_trunks.begin());
	pending_trunks.push_back(p);
	socket.SendTo(p.welcome.data(), p.welcome.size(), from);
	(void)d;
}

Relay::Session *Relay::TakeTrunk(const PendingTrunk &p, const Address &from, uint64_t now_ms, Deferred &d)
{
	// The same sharing session coming back after its connection broke keeps its guests. Another
	// session of the same key (its app was started again) replaces the one that went quiet.
	Session *s = nullptr;
	std::vector<Session *> replaced;
	for(auto &x : sessions)
	{
		if(x->host_session == p.session && x->access == p.access)
			s = x.get();
		else if(!p.access.empty() && x->access == p.access)
			replaced.push_back(x.get());
	}
	for(Session *x : replaced)
		EndSession(x);
	if(!s)
	{
		size_t alive = 0;
		for(const auto &x : sessions)
			alive += x->up && ElapsedMs(now_ms, x->rx_ms) < config.trunk_timeout_ms;
		if(alive >= config.max_sessions)
			return nullptr;
		sessions.push_back(std::make_unique<Session>());
		s = sessions.back().get();
		s->host_session = p.session;
		s->access = p.access;
		d.logs.push_back("A host connected (" + std::to_string(sessions.size())
			+ (sessions.size() == 1 ? " session)" : " sessions)"));
		if(!p.access.empty())
			usage[p.access].sessions++;
	}
	else
		d.logs.push_back("A host is back");
	s->up = true;
	s->down_ms = 0;
	s->host_addr = from;
	s->host_nonce = p.host_nonce;
	s->trunk_id = p.id;
	s->keys = p.keys;
	s->counter = 0;
	s->replay = ReplayWindow();
	s->rx_ms = now_ms;
	s->counted_ms = now_ms;
	s->welcome = p.welcome;
	s->answers_dirty = true;
	if(!p.access.empty())
	{
		RelayKeyUsage &u = usage[p.access];
		u.account = p.access;
		u.last_used = WallClock();
	}
	// What else this host asked for is of no use now
	pending_trunks.erase(std::remove_if(pending_trunks.begin(), pending_trunks.end(),
		[&](const PendingTrunk &x) { return x.session == p.session && x.access == p.access; }), pending_trunks.end());
	return s;
}

void Relay::HandleTrunkMessage(Session &s, const uint8_t *data, size_t size, uint64_t now_ms, Deferred &d)
{
	if(!size)
		return;
	ByteReader r(data + 1, size - 1);
	// A peer of this session: a host reaches no other session's guests
	auto own_peer = [&](uint32_t id) -> Peer * {
		auto it = peers.find(id);
		return it != peers.end() && it->second->session == &s ? it->second.get() : nullptr;
	};
	switch(static_cast<TrunkMessage>(data[0]))
	{
		case TrunkMessage::Keepalive: {
			const uint32_t seq = r.U32();
			Secret secret{};
			r.Bytes(secret.data(), secret.size());
			if(!r.ok())
				break;
			SetSecret(s, secret);
			uint16_t guests = 0;
			for(const auto &entry : peers)
				guests += entry.second->session == &s && entry.second->welcomed && !entry.second->closing_ms;
			std::vector<uint8_t> m;
			ByteWriter w(m);
			w.U8(static_cast<uint8_t>(TrunkMessage::KeepaliveAck));
			w.U32(seq);
			w.U16(guests);
			w.U8(web ? kTrunkWeb | kTrunkWebByInvite : 0);
			SendTrunk(s, m);
			break;
		}
		case TrunkMessage::Frame: {
			const uint32_t id = r.U32();
			const PacketType type = static_cast<PacketType>(r.U8());
			Peer *p = r.ok() ? own_peer(id) : nullptr;
			if(!p)
				break;
			if(type == PacketType::Reject || type == PacketType::Waiting)
			{
				// Answers to a Hello: sealed like a host seals them, with the guest's own nonce in front
				std::vector<uint8_t> body(r.cursor(), r.cursor() + r.remaining());
				if(p->web_peer)
				{
					body.insert(body.begin(), static_cast<uint8_t>(type));
					SendRaw(*p, body.data(), body.size());
				}
				else if(body.size() >= kHandshakeNonceSize && s.have_secret)
				{
					std::memcpy(body.data(), p->guest_nonce.data(), kHandshakeNonceSize);
					std::vector<uint8_t> packet;
					if(SealHandshakePacket(s.welcome_key, type, body.data(), body.size(), packet))
						SendRaw(*p, packet.data(), packet.size());
				}
				// Its host does not let it in at once, whatever it did before
				s.let_in.erase(std::remove(s.let_in.begin(), s.let_in.end(), p->player_id), s.let_in.end());
				if(type == PacketType::Waiting)
					MayWait(*p, now_ms);
				break;
			}
			if(type == PacketType::Video)
			{
				KeepFragment(s, r.cursor(), r.remaining(), p->id, now_ms);
				// The host's answer to its Nack: within what the relay sends it again itself
				ByteReader vr(r.cursor(), r.remaining());
				VideoFragmentHeader h;
				if(ReadVideoFragmentHeader(vr, h) && (h.flags & kVideoRetransmit))
					p->resend.Charge(r.remaining());
			}
			SendToPeer(*p, type, r.cursor(), r.remaining(), now_ms);
			break;
		}
		case TrunkMessage::Fanout: {
			const uint64_t mask = r.U64();
			const PacketType type = static_cast<PacketType>(r.U8());
			if(!r.ok())
				break;
			if(type == PacketType::Video)
				KeepFragment(s, r.cursor(), r.remaining(), 0, now_ms);
			for(auto &entry : peers)
			{
				Peer &p = *entry.second;
				if(p.session == &s && p.slot && p.slot < 64 && (mask >> p.slot) & 1)
					SendToPeer(p, type, r.cursor(), r.remaining(), now_ms);
			}
			break;
		}
		case TrunkMessage::Welcome: {
			const uint32_t id = r.U32();
			const uint8_t slot = r.U8();
			if(!r.ok() || !s.have_secret)
				break;
			Peer *pp = own_peer(id);
			if(!pp)
			{
				std::vector<uint8_t> m;
				ByteWriter w(m);
				w.U8(static_cast<uint8_t>(TrunkMessage::Gone));
				w.U32(id);
				SendTrunk(s, m);
				break;
			}
			Peer &p = *pp;
			// One guest per place: whoever had it before is gone, whether or not that was said
			for(auto &entry : peers)
			{
				if(entry.second.get() != &p && entry.second->session == &s && entry.second->slot == slot)
					entry.second->slot = 0;
			}
			p.slot = slot;
			p.closing_ms = 0;
			if(!p.welcomed)
			{
				std::vector<uint8_t> body(r.cursor(), r.cursor() + r.remaining());
				if(p.web_peer)
				{
					body.insert(body.begin(), static_cast<uint8_t>(PacketType::Welcome));
					p.welcome_packet = body;
				}
				else
				{
					if(body.size() < 2 * kHandshakeNonceSize + 4 || !RandomBytes(p.host_nonce.data(), p.host_nonce.size()))
						break;
					std::memcpy(body.data(), p.guest_nonce.data(), kHandshakeNonceSize);
					std::memcpy(body.data() + kHandshakeNonceSize, p.host_nonce.data(), kHandshakeNonceSize);
					uint8_t *conn = body.data() + 2 * kHandshakeNonceSize;
					conn[0] = static_cast<uint8_t>(p.id >> 24);
					conn[1] = static_cast<uint8_t>(p.id >> 16);
					conn[2] = static_cast<uint8_t>(p.id >> 8);
					conn[3] = static_cast<uint8_t>(p.id);
					p.keys = DeriveSessionKeys(s.secret, p.guest_nonce, p.host_nonce);
					if(!SealHandshakePacket(s.welcome_key, PacketType::Welcome, body.data(), body.size(), p.welcome_packet))
						break;
				}
				p.welcomed = true;
				p.last_rx_ms = now_ms;
				p.resend = s.budgets_left.Take(p.network, now_ms);
				if(p.player_id)
				{
					s.let_in.erase(std::remove(s.let_in.begin(), s.let_in.end(), p.player_id), s.let_in.end());
					s.let_in.push_back(p.player_id);
					if(s.let_in.size() > kMaxLetIn)
						s.let_in.pop_front();
				}
			}
			SendRaw(p, p.welcome_packet.data(), p.welcome_packet.size());
			break;
		}
		case TrunkMessage::Close: {
			const uint32_t id = r.U32();
			Peer *p = r.ok() ? own_peer(id) : nullptr;
			if(!p)
				break;
			// Out of everything sent to all at once from now on; what was sent to it alone still goes
			p->slot = 0;
			if(!p->closing_ms)
			{
				if(p->welcomed)
					s.budgets_left.Keep(p->network, std::move(p->resend), now_ms);
				p->closing_ms = now_ms + kCloseDelayMs;
			}
			break;
		}
		case TrunkMessage::WebOffer: {
			const std::string text = r.Str16();
			WebOffer offer;
			if(!r.ok() || !web || !s.have_secret || !OpenWebOffer(s.secret, text, offer))
				break;
			// A note stays at the meeting point for half a minute; the host hands it on each time it sees it
			if(std::find(s.web_seen.begin(), s.web_seen.end(), offer.peer_id) != s.web_seen.end())
				break;
			// The same browser id through two sessions: the first one keeps it
			auto taken = web_sessions.find(offer.peer_id);
			if(taken != web_sessions.end() && taken->second != &s)
				break;
			s.web_seen.push_back(offer.peer_id);
			if(s.web_seen.size() > kMaxWebSeen)
				s.web_seen.pop_front();
			web_sessions[offer.peer_id] = &s;
			d.offers.push_back(offer);
			break;
		}
		case TrunkMessage::End:
			d.logs.push_back("A host stopped sharing (" + std::to_string(sessions.size() - 1)
				+ (sessions.size() - 1 == 1 ? " session left)" : " sessions left)"));
			EndSession(&s);
			return; // s is gone
		default:
			break; // what a later host knows and this relay does not
	}
}

void Relay::HandleGuestHello(const uint8_t *data, size_t size, const PacketHeader &header, const Address &from, uint64_t now_ms)
{
	// Which session's invite opens it: that is the session the guest wants to join
	std::vector<uint8_t> payload;
	Session *s = nullptr;
	for(auto &x : sessions)
	{
		if(x->up && x->have_secret && OpenPacket(x->hello_key, data, size, payload))
		{
			s = x.get();
			break;
		}
	}
	if(!s || payload.size() < kHandshakeNonceSize)
		return; // no host to let it in: silence, as from a host that is not there
	HandshakeNonce nonce{};
	std::memcpy(nonce.data(), payload.data(), nonce.size());

	Peer *p = FindByNonce(*s, nonce);
	if(p && p->welcomed)
	{
		// It has not seen the Welcome yet: answer it here, the host has said all there is. Once
		// a sealed packet has come from it, a Hello with its nonce is an old one sent again by
		// somebody else, who must not be able to draw its stream somewhere else.
		if(!p->closing_ms && !p->confirmed)
		{
			p->addr = from;
			p->last_rx_ms = now_ms;
			SendRaw(*p, p->welcome_packet.data(), p->welcome_packet.size());
		}
		return;
	}
	if(!p)
	{
		// A Hello of a guest that is gone is a late duplicate or a replay
		if(std::find(seen_nonces.begin(), seen_nonces.end(), nonce) != seen_nonces.end())
			return;
		p = NewPeer(*s, from.ToString(), payload.data(), payload.size(), now_ms);
		if(!p)
		{
			// As the host tells one it has no place at the door for: it goes on asking
			std::vector<uint8_t> packet;
			if(peers.size() < config.max_peers
				&& SealHandshakePacket(s->welcome_key, PacketType::Waiting, nonce.data(), kHandshakeNonceSize, packet))
				socket.SendTo(packet.data(), packet.size(), from);
			return;
		}
		p->guest_nonce = nonce;
		seen_nonces.push_back(nonce);
		if(seen_nonces.size() > kMaxSeenNonces)
			seen_nonces.pop_front();
	}
	else if(!SamePlayer(*p, payload.data(), payload.size()))
		return;
	p->addr = from;
	p->where = from.ToString();
	p->last_rx_ms = now_ms;
	// To the host every time: a guest that waits to be let in keeps knocking
	std::vector<uint8_t> m;
	m.reserve(payload.size() + 64);
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Hello));
	w.U32(p->id);
	w.U8(0);
	w.Str8(p->where);
	w.U8(header.version);
	w.Bytes(payload.data(), payload.size());
	SendTrunk(*s, m);
}

void Relay::FromGuest(Peer &p, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms)
{
	// No packet of protocol.h is larger; a browser's data channel would carry more
	if(p.closing_ms || size > kMaxPayload)
		return;
	if(type == PacketType::Nack)
	{
		HandleNack(p, payload, size, now_ms);
		return;
	}
	if(type == PacketType::CamUp)
	{
		// As many webcam pictures as the host takes; whether the webcam is on is the host's to look at
		ByteReader r(payload, size);
		CamFragmentHeader h;
		if(ReadCamFragmentHeader(r, h) && !p.cam_rate.Accept(h.frame_seq, now_ms))
			return;
	}
	std::vector<uint8_t> m;
	m.reserve(size + 6);
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Packet));
	w.U32(p.id);
	w.U8(static_cast<uint8_t>(type));
	w.Bytes(payload, size);
	SendTrunk(*p.session, m);
}

void Relay::KeepFragment(Session &s, const uint8_t *payload, size_t size, uint32_t skip_peer, uint64_t now_ms)
{
	ByteReader r(payload, size);
	VideoFragmentHeader h;
	if(!ReadVideoFragmentHeader(r, h) || h.frag_count == 0 || h.frag_index >= h.frag_count)
		return;
	auto it = s.video.find(h.frame_seq);
	if(it == s.video.end() || it->second.count != h.frag_count)
	{
		if(it == s.video.end())
			s.video_order.push_back(h.frame_seq);
		CachedFrame &f = s.video[h.frame_seq];
		for(const auto &frag : f.fragments)
			s.video_bytes -= frag ? frag->size() : 0;
		f.count = h.frag_count;
		f.fragments.assign(h.frag_count, nullptr);
		it = s.video.find(h.frame_seq);
	}
	CachedFrame &f = it->second;
	if(!f.fragments[h.frag_index])
	{
		auto kept = std::make_shared<std::vector<uint8_t>>(payload, payload + size);
		// Whatever goes out of the cache is sent again: say so, as the host would
		(*kept)[8] = static_cast<uint8_t>((*kept)[8] | kVideoRetransmit);
		f.fragments[h.frag_index] = kept;
		s.video_bytes += size;
	}
	// Guests that asked for it while it was missing
	const uint64_t keys[2] = { (static_cast<uint64_t>(h.frame_seq) << 16) | h.frag_index,
		(static_cast<uint64_t>(h.frame_seq) << 16) | kNackWholeFrame };
	for(uint64_t key : keys)
	{
		auto waiting = s.asked.find(key);
		if(waiting == s.asked.end())
			continue;
		const auto &frag = f.fragments[h.frag_index];
		for(uint32_t id : waiting->second.peers)
		{
			auto peer = peers.find(id);
			if(id == skip_peer || peer == peers.end() || peer->second->session != &s || peer->second->resend.Empty())
				continue;
			peer->second->resend.Charge(frag->size());
			SendToPeer(*peer->second, PacketType::Video, frag->data(), frag->size(), now_ms);
		}
		if(key != keys[1])
			s.asked.erase(waiting);
	}
	// Only now that nothing points into the cache any more: room for what comes next. Each
	// session keeps its own; together they stay within what one would keep times a few.
	while(s.video_order.size() > kMaxCachedFrames || (s.video_bytes > kMaxCachedBytes && s.video_order.size() > 1))
	{
		auto old = s.video.find(s.video_order.front());
		if(old != s.video.end())
		{
			for(const auto &frag : old->second.fragments)
				s.video_bytes -= frag ? frag->size() : 0;
			s.video.erase(old);
		}
		s.video_order.pop_front();
	}
}

void Relay::HandleNack(Peer &p, const uint8_t *payload, size_t size, uint64_t now_ms)
{
	Session &s = *p.session;
	std::vector<NackEntry> entries;
	ByteReader r(payload, size);
	if(!ReadNack(r, entries))
		return;
	// Notes that this guest waits for a fragment the relay does not have; true if the host is to be
	// asked for it now. Not when another guest asked for the same a moment ago: what was lost on
	// the way up is missing for all of them at once, and one answer serves everybody. A guest that
	// asks again did not get the answer in its own time, though: that goes up at once.
	size_t asks = 0;
	auto need = [&](uint32_t frame, uint16_t fragment) {
		// No more per request than the host would send again for one
		if(++asks > kMaxRetransmitFragmentsPerNack)
			return false;
		// Its answer counts once it comes; asked for as often as what the relay has, and within the budget
		if(!p.resend.Answer(frame, fragment, 0, false, now_ms))
			return false;
		const uint64_t key = (static_cast<uint64_t>(frame) << 16) | fragment;
		if(s.asked.size() >= kMaxAsked && !s.asked.count(key))
			return true; // asked of the host as it is, as without a relay
		Asked &a = s.asked[key];
		const bool again = std::find(a.peers.begin(), a.peers.end(), p.id) != a.peers.end();
		if(!again)
			a.peers.push_back(p.id);
		if(!again && a.at_ms && ElapsedMs(now_ms, a.at_ms) < kAskAgainMs)
			return false;
		a.at_ms = now_ms;
		return true;
	};
	size_t budget = kMaxRetransmitFragmentsPerNack;
	std::vector<NackEntry> up; // what only the host has
	for(const NackEntry &e : entries)
	{
		NackEntry missing;
		missing.frame_seq = e.frame_seq;
		auto it = s.video.find(e.frame_seq);
		if(it == s.video.end())
		{
			// Nothing of it here: lost on the way up, or too old for this relay
			if(e.fragments.empty())
			{
				if(need(e.frame_seq, kNackWholeFrame))
					up.push_back(missing); // no fragments: the whole frame
				continue;
			}
			for(uint16_t i : e.fragments)
			{
				if(need(e.frame_seq, i))
					missing.fragments.push_back(i);
			}
		}
		else
		{
			const CachedFrame &f = it->second;
			// As the host does: the second copies after all the first ones (a burst that takes one
			// should not take both)
			std::vector<uint16_t> again;
			auto one = [&](uint16_t i) {
				if(i >= f.count)
					return;
				if(!f.fragments[i])
				{
					if(need(e.frame_seq, i))
						missing.fragments.push_back(i);
				}
				else if(budget)
				{
					const uint32_t copies = p.resend.Answer(e.frame_seq, i, f.fragments[i]->size(), false, now_ms);
					if(!copies)
						return;
					budget -= std::min<size_t>(budget, copies);
					fragments_from_cache += copies;
					SendToPeer(p, PacketType::Video, f.fragments[i]->data(), f.fragments[i]->size(), now_ms);
					if(copies == 2)
						again.push_back(i);
				}
			};
			if(e.fragments.empty())
			{
				for(uint16_t i = 0; i < f.count; i++)
					one(i);
			}
			else
			{
				for(uint16_t i : e.fragments)
					one(i);
			}
			for(uint16_t i : again)
				SendToPeer(p, PacketType::Video, f.fragments[i]->data(), f.fragments[i]->size(), now_ms);
		}
		if(!missing.fragments.empty())
			up.push_back(missing);
	}
	if(p.resend.TakeRefused())
	{
		// More than can be sent again: a new start helps this guest sooner, asked of the host for it
		if(!p.key_instead_ms || ElapsedMs(now_ms, p.key_instead_ms) >= kKeyframeInsteadMs)
		{
			p.key_instead_ms = now_ms;
			AskForKeyframe(p);
		}
		if(p.resend.KeepsAsking(now_ms))
		{
			std::vector<uint8_t> m;
			ByteWriter w(m);
			w.U8(static_cast<uint8_t>(TrunkMessage::KeepsAsking));
			w.U32(p.id);
			SendTrunk(s, m);
		}
	}
	// Asked of the host as this guest's own request: the host sends what it still has to it, and
	// the relay keeps it and hands it to the others who wait for it
	for(const NackEntry &e : up)
		fragments_asked += e.fragments.empty() ? 1 : e.fragments.size();
	for(size_t first = 0; first < up.size();)
	{
		std::vector<uint8_t> m;
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(TrunkMessage::Packet));
		w.U32(p.id);
		w.U8(static_cast<uint8_t>(PacketType::Nack));
		const size_t written = WriteNack(w, up, first, kMaxPayload);
		if(!written)
			break;
		first += written;
		SendTrunk(s, m);
	}
}

void Relay::TickSession(Session &s, uint64_t now_ms, Deferred &d)
{
	CountTime(s, now_ms);
	if(s.up && ElapsedMs(now_ms, s.rx_ms) >= config.trunk_timeout_ms)
	{
		s.up = false;
		s.down_ms = now_ms;
		d.logs.push_back("A host has gone quiet");
	}
	if(ElapsedMs(now_ms, s.asked_cleaned_ms) >= 100)
	{
		s.asked_cleaned_ms = now_ms;
		for(auto it = s.asked.begin(); it != s.asked.end();)
		{
			if(ElapsedMs(now_ms, it->second.at_ms) > kAskedForgetMs)
				it = s.asked.erase(it);
			else
				++it;
		}
	}
	if(s.up && (s.answers_dirty || (!s.answers_text.empty() && ElapsedMs(now_ms, s.answers_sent_ms) >= kAnswersRepeatMs)))
	{
		if(s.answers_dirty)
			d.answers_changed = true; // sealed again outside the lock, with the key it has now
		else
		{
			s.answers_sent_ms = now_ms;
			std::vector<uint8_t> m;
			ByteWriter w(m);
			w.U8(static_cast<uint8_t>(TrunkMessage::WebAnswers));
			w.Str16(s.answers_text);
			SendTrunk(s, m);
		}
		s.answers_dirty = false;
	}
}

void Relay::Tick(uint64_t now_ms, Deferred &d)
{
	std::vector<Address> servers;
	if(stun_resolver.Take(servers))
	{
		if(servers.empty())
			d.logs.push_back("The STUN server could not be found: this relay's address on the internet stays unknown");
		stun.SetServers(servers);
	}
	stun.Tick(socket, now_ms);

	// A new month gives every key its share again; a session that sent its share ends
	month_now = RelayMonthOf(WallClock());
	EndSessionsOverShare(d);

	std::vector<Session *> gone_sessions;
	for(auto &s : sessions)
	{
		TickSession(*s, now_ms, d);
		if(!s->up && s->down_ms && ElapsedMs(now_ms, s->down_ms) >= config.guests_without_host_ms)
			gone_sessions.push_back(s.get());
	}
	for(Session *s : gone_sessions)
	{
		d.logs.push_back("A host did not come back: its guests are let go");
		EndSession(s);
	}

	std::vector<uint32_t> gone;
	std::vector<uint32_t> silent;
	for(auto &entry : peers)
	{
		Peer &p = *entry.second;
		if(p.closing_ms)
		{
			if(now_ms >= p.closing_ms)
				gone.push_back(p.id);
		}
		else if(!p.welcomed)
		{
			if(ElapsedMs(now_ms, p.last_rx_ms) > kUnwelcomedTimeoutMs)
				gone.push_back(p.id);
		}
		else if(!p.web_peer && ElapsedMs(now_ms, p.last_rx_ms) > config.guest_timeout_ms)
			silent.push_back(p.id);
	}
	for(uint32_t id : silent)
	{
		TellHostGone(*peers[id]);
		gone.push_back(id);
	}
	for(uint32_t id : gone)
		RemovePeer(id);

	// Browsers whose connection has caught up again start over with a key frame
	if(web)
	{
		for(auto &entry : peers)
		{
			Peer &p = *entry.second;
			if(!p.web_peer || !p.starved || web->Buffered(p.web_peer))
				continue;
			p.starved = false;
			p.backlog_ms = 0;
			if(!p.starved_since_ms || ElapsedMs(now_ms, p.starved_since_ms) > kWebBehindWindowMs)
			{
				p.starved_since_ms = now_ms;
				p.starved_count = 0;
			}
			p.starved_count++;
			if(p.starved_count >= kWebBehindCount && !p.behind_told)
			{
				p.behind_told = true;
				std::vector<uint8_t> m;
				ByteWriter w(m);
				w.U8(static_cast<uint8_t>(TrunkMessage::Behind));
				w.U32(p.id);
				SendTrunk(*p.session, m);
			}
			AskForKeyframe(p);
		}
		for(auto it = web_closing.begin(); it != web_closing.end();)
		{
			if(now_ms < it->second)
			{
				++it;
				continue;
			}
			if(!FindByWebPeer(it->first))
			{
				web->Close(it->first);
				web_sessions.erase(it->first);
			}
			it = web_closing.erase(it);
		}
	}

	// Hosts that never sent anything under the keys they were given
	pending_trunks.erase(std::remove_if(pending_trunks.begin(), pending_trunks.end(), [&](const PendingTrunk &p) {
		return ElapsedMs(now_ms, p.created_ms) > kPendingTrunkMs;
	}), pending_trunks.end());
}

// ------------------------------------------------------------------ guests in a web browser

void Relay::OnWebMessage(uint64_t web_peer, const uint8_t *data, size_t size)
{
	if(!size)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(stop_requested || !web)
		return;
	const uint64_t now = NowMs();
	const PacketType type = static_cast<PacketType>(data[0]);
	Peer *p = FindByWebPeer(web_peer);
	if(type == PacketType::Hello)
	{
		if(size < 2)
			return;
		if(p && p->welcomed)
		{
			// The page repeats its Hello until it hears a Welcome (its connection is already its own)
			if(!p->closing_ms)
				SendRaw(*p, p->welcome_packet.data(), p->welcome_packet.size());
			return;
		}
		if(!p)
		{
			// It joins the session whose host handed its note on
			auto session = web_sessions.find(web_peer);
			if(session != web_sessions.end() && !session->second)
			{
				uint8_t frame[2 + kHandshakeNonceSize] = { static_cast<uint8_t>(PacketType::Reject) };
				frame[1 + kHandshakeNonceSize] = static_cast<uint8_t>(RejectReason::Refused);
				web->Send(web_peer, frame, sizeof(frame));
				// SetSecret() has put it among those to close, once: that comes sooner now
				for(auto &c : web_closing)
				{
					if(c.first == web_peer)
						c.second = std::min(c.second, now + kCloseDelayMs);
				}
				return;
			}
			if(session == web_sessions.end() || !session->second->up || !session->second->have_secret)
				return;
			p = NewPeer(*session->second, web->PeerAddress(web_peer), data + 2, size - 2, now);
			if(!p)
			{
				uint8_t frame[1 + kHandshakeNonceSize] = { static_cast<uint8_t>(PacketType::Waiting) };
				if(peers.size() < config.max_peers)
					web->Send(web_peer, frame, sizeof(frame));
				return;
			}
			p->web_peer = web_peer;
		}
		else if(!SamePlayer(*p, data + 2, size - 2))
			return;
		p->last_rx_ms = now;
		std::vector<uint8_t> m;
		m.reserve(size + 64);
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(TrunkMessage::Hello));
		w.U32(p->id);
		w.U8(1);
		w.Str8(p->where);
		w.U8(data[1]);
		w.Bytes(data + 2, size - 2);
		SendTrunk(*p->session, m);
		return;
	}
	if(!p || !p->welcomed)
		return;
	p->last_rx_ms = now;
	FromGuest(*p, type, data + 1, size - 1, now);
}

void Relay::OnWebClosed(uint64_t web_peer)
{
	std::lock_guard<std::mutex> lock(mutex);
	Peer *p = FindByWebPeer(web_peer);
	if(!p)
	{
		web_sessions.erase(web_peer);
		return;
	}
	if(p->welcomed && !p->closing_ms)
		TellHostGone(*p);
	RemovePeer(p->id);
}

void Relay::OnWebAnswers()
{
	WebGateway *gateway;
	{
		std::lock_guard<std::mutex> lock(mutex);
		gateway = web.get();
	}
	if(!gateway)
		return;
	// On the gateway's own thread, or the relay's without its lock. The gateway answers the
	// browsers of every session; each host gets those of its own, sealed with its invite's key.
	const WebAnswers all = gateway->Answers();
	std::lock_guard<std::mutex> lock(mutex);
	for(auto &s : sessions)
	{
		if(!s->have_secret)
			continue;
		WebAnswers own;
		own.protocol = all.protocol;
		own.fingerprint = all.fingerprint;
		for(const WebAnswer &a : all.answers)
		{
			auto session = web_sessions.find(a.peer_id);
			if(session != web_sessions.end() && session->second == s.get())
				own.answers.push_back(a);
		}
		std::string text;
		while(!own.answers.empty() && !SealWebAnswers(s->secret, own, text))
			own.answers.pop_back();
		if(own.answers.empty())
			text.clear();
		if(text == s->answers_text && !s->answers_dirty)
			continue;
		s->answers_text = text;
		s->answers_sent_ms = NowMs();
		s->answers_dirty = false;
		std::vector<uint8_t> m;
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(TrunkMessage::WebAnswers));
		w.Str16(text);
		SendTrunk(*s, m);
	}
}

} // namespace coplay
