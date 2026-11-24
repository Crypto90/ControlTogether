// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/relay.h>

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
/** The picture kept for answering requests for lost fragments: frames and bytes. */
static const size_t kMaxCachedFrames = 240;
static const size_t kMaxCachedBytes = 48 * 1024 * 1024;
static const size_t kMaxRetransmitFragmentsPerNack = 256;
/** A fragment asked of the host is not asked again for this long; the guests asking meanwhile wait for it. */
static const uint32_t kAskAgainMs = 250;
static const uint32_t kAskedForgetMs = 2000;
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

bool ValidRelayAccessKey(const std::string &text)
{
	if(text.size() < 16 || text.size() > 64)
		return false;
	for(char c : text)
	{
		if(!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
			return false;
	}
	return true;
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
	std::string s = text.substr(a, b - a);
	const size_t scheme_len = std::strlen(kRelayScheme);
	if(s.size() < scheme_len || s.compare(0, scheme_len, kRelayScheme) != 0)
		return fail("A relay's link starts with psrpt-relay://");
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

Relay::Relay(const RelayConfig &config_in, const RelayCallbacks &callbacks)
	: config(config_in), callbacks(callbacks)
{
	RelayPublicKey(config.identity, identity_public);
	open = config.open;
	for(const RelayAccessKey &k : config.access_keys)
		access[k.key] = k.name;
}

void Relay::SetAccess(bool open_now, const std::vector<RelayAccessKey> &keys)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		open = open_now;
		access.clear();
		for(const RelayAccessKey &k : keys)
			access[k.key] = k.name;
		auto allowed = [&](const std::string &key) { return open || (!key.empty() && access.count(key)); };
		pending_trunks.erase(std::remove_if(pending_trunks.begin(), pending_trunks.end(),
			[&](const PendingTrunk &p) { return !allowed(p.access); }), pending_trunks.end());
		if(trunk_id && !allowed(trunk_access))
		{
			// Its key was revoked: the session ends here, and the host is told why
			std::vector<uint8_t> m(1, static_cast<uint8_t>(TrunkMessage::Revoked));
			SendTrunk(m);
			SendTrunk(m);
			d.logs.push_back("The access key of the session was revoked: it ends");
			DropAllPeers(d, std::string());
			trunk_up = false;
			trunk_id = 0;
			have_secret = false;
			host_session = 0;
			trunk_down_ms = 0;
			answers_text.clear();
			answers_dirty = false;
		}
	}
	Fire(d);
}

std::string Relay::AccessName(const std::string &key) const
{
	if(key.empty())
		return std::string();
	auto it = access.find(key);
	return it == access.end() || it->second.empty() ? std::string("a key without a name") : "\"" + it->second + "\"";
}

Relay::~Relay()
{
	Stop();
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
		peers.clear();
		trunk_up = false;
	}
	running = false;
}

RelayStatus Relay::Status()
{
	std::lock_guard<std::mutex> lock(mutex);
	RelayStatus s;
	s.host = trunk_up;
	for(const auto &entry : peers)
	{
		const Peer &p = *entry.second;
		if(p.welcomed && !p.closing_ms)
		{
			s.guests++;
			s.browsers += p.web_peer != 0;
		}
	}
	Address seen = stun.Public();
	if(seen.IsValid())
		s.public_address = seen.ToString();
	s.stun_gave_up = stun.GaveUp();
	s.web = web != nullptr;
	s.bytes_from_host = bytes_from_host;
	s.bytes_to_guests = bytes_to_guests;
	s.fragments_from_cache = fragments_from_cache;
	s.fragments_asked = fragments_asked;
	return s;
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
			for(int drained = 0; n > 0 && drained < 64; drained++)
			{
				HandlePacket(buf, static_cast<size_t>(n), from, now, d);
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
			web->Offer(offer);
	}
	if(d.answers_changed)
		OnWebAnswers();
}

bool Relay::SendTrunk(const std::vector<uint8_t> &message)
{
	if(!trunk_up)
		return false;
	std::vector<uint8_t> packet;
	if(!SealPacket(trunk_keys.relay_to_host, kRelayData, trunk_id, ++trunk_counter, message.data(), message.size(), packet,
			kTrunkMaxPayload))
		return false;
	return socket.SendTo(packet.data(), packet.size(), host_addr);
}

void Relay::SendRaw(Peer &p, const uint8_t *data, size_t size)
{
	bytes_to_guests += size;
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

Relay::Peer *Relay::FindByNonce(const HandshakeNonce &nonce)
{
	for(auto &entry : peers)
	{
		if(!entry.second->web_peer && entry.second->guest_nonce == nonce)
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

Relay::Peer *Relay::NewPeer(uint64_t now_ms)
{
	if(peers.size() >= config.max_peers)
		return nullptr;
	auto p = std::make_unique<Peer>();
	do
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&p->id), sizeof(p->id));
	} while(p->id == 0 || peers.count(p->id));
	p->created_ms = now_ms;
	p->last_rx_ms = now_ms;
	Peer *raw = p.get();
	peers[p->id] = std::move(p);
	return raw;
}

void Relay::TellHostGone(uint32_t peer)
{
	std::vector<uint8_t> m;
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Gone));
	w.U32(peer);
	SendTrunk(m);
}

void Relay::RemovePeer(uint32_t id)
{
	auto it = peers.find(id);
	if(it == peers.end())
		return;
	if(it->second->web_peer)
		web_closing.emplace_back(it->second->web_peer, NowMs() + kCloseDelayMs);
	for(auto &a : asked)
		a.second.peers.erase(std::remove(a.second.peers.begin(), a.second.peers.end(), id), a.second.peers.end());
	peers.erase(it);
}

void Relay::DropAllPeers(Deferred &d, const std::string &why)
{
	if(!peers.empty() && !why.empty())
		d.logs.push_back(why);
	std::vector<uint32_t> ids;
	for(const auto &entry : peers)
		ids.push_back(entry.first);
	for(uint32_t id : ids)
		RemovePeer(id);
	video.clear();
	video_order.clear();
	video_bytes = 0;
	asked.clear();
}

void Relay::SetSecret(const Secret &s)
{
	if(have_secret && s == secret)
		return;
	have_secret = true;
	secret = s;
	hello_key = DeriveHelloKey(s);
	welcome_key = DeriveWelcomeKey(s);
	// Browsers on their way in were answered under the old key
	web_seen.clear();
	answers_dirty = true;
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
		if(!trunk_id || header.conn_id != trunk_id)
		{
			// The first packet of a host that was answered: only the host with the relay key that
			// sent that very hello can seal it, so the connection is the trunk from now on
			auto pending = std::find_if(pending_trunks.begin(), pending_trunks.end(),
				[&](const PendingTrunk &p) { return p.id == header.conn_id; });
			if(pending == pending_trunks.end()
				|| !OpenPacket(pending->keys.host_to_relay, data, size, payload, kTrunkMaxDatagram))
				return;
			const PendingTrunk taken = *pending;
			TakeTrunk(taken, from, now_ms, d);
		}
		else if(!OpenPacket(trunk_keys.host_to_relay, data, size, payload, kTrunkMaxDatagram))
			return;
		if(!trunk_replay.Accept(header.counter))
			return;
		// Authenticated and fresh: follow the host if its address changed
		host_addr = from;
		trunk_rx_ms = now_ms;
		if(!trunk_up)
		{
			// It had gone quiet for a while (a network hiccup) and is back on the same connection
			trunk_up = true;
			trunk_down_ms = 0;
			d.logs.push_back("The host is back");
		}
		bytes_from_host += payload.size();
		HandleTrunkMessage(payload.data(), payload.size(), now_ms, d);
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
	const uint64_t session = r.U64();
	if(!r.ok())
		return;
	// The access key; a host of an earlier build of this version sends none
	const std::string key = r.remaining() ? r.Str8() : std::string();
	if(!r.ok())
		return;

	auto refuse = [&](TrunkRefusal reason) {
		std::vector<uint8_t> body;
		ByteWriter w(body);
		w.Bytes(nonce.data(), nonce.size());
		w.U8(static_cast<uint8_t>(reason));
		w.U8(kRelayVersion);
		w.U8(kProtocolVersion);
		w.Str8(config.version);
		std::vector<uint8_t> packet;
		if(SealHandshakePacket(welcome_key_here, kRelayRefuse, body.data(), body.size(), packet))
			socket.SendTo(packet.data(), packet.size(), from);
	};

	// The host repeats its hello until it has an answer. Nothing here changes anything: a hello
	// carries nothing fresh, so it may as well be an old one sent again by somebody else. The
	// connection becomes the trunk once the host sends under its keys (TakeTrunk()).
	if(trunk_id && nonce == host_nonce)
	{
		socket.SendTo(trunk_welcome.data(), trunk_welcome.size(), from);
		return;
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
		d.logs.push_back("A host with another version tried to use this relay (co-play protocol "
			+ std::to_string(protocol) + ", this relay speaks " + std::to_string(kProtocolVersion)
			+ "): one of the two needs updating");
		return;
	}
	// Only whom the owner let in: any host with the link, or one with an access key
	if(!open)
	{
		if(key.empty())
		{
			refuse(TrunkRefusal::KeyNeeded);
			return;
		}
		if(!access.count(key))
		{
			refuse(TrunkRefusal::KeyRefused);
			d.logs.push_back("A host came with an access key this relay does not have (any more)");
			return;
		}
	}
	// One sharing session at a time: another one waits until this one has gone quiet
	const bool alive = trunk_up && ElapsedMs(now_ms, trunk_rx_ms) < config.trunk_timeout_ms;
	if(alive && session != host_session)
	{
		refuse(TrunkRefusal::Busy);
		return;
	}

	PendingTrunk p;
	p.host_nonce = nonce;
	p.session = session;
	p.created_ms = now_ms;
	p.access = open ? std::string() : key;
	HandshakeNonce relay_nonce{};
	if(!RandomBytes(relay_nonce.data(), relay_nonce.size()))
		return;
	bool in_use = true;
	while(in_use)
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&p.id), sizeof(p.id));
		in_use = p.id == 0 || p.id == trunk_id;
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
	w.U8(web ? kTrunkWeb : 0);
	w.Str8(config.version);
	if(!SealHandshakePacket(welcome_key_here, kRelayWelcome, body.data(), body.size(), p.welcome))
		return;
	p.keys = DeriveRelaySessionKeys(shared, nonce, relay_nonce);
	// A few at once at most; the oldest goes first
	if(pending_trunks.size() >= kMaxPendingTrunks)
		pending_trunks.erase(pending_trunks.begin());
	pending_trunks.push_back(p);
	socket.SendTo(p.welcome.data(), p.welcome.size(), from);
}

void Relay::TakeTrunk(const PendingTrunk &p, const Address &from, uint64_t now_ms, Deferred &d)
{
	// The guests of another sharing session are of no use to this one; the same session coming
	// back after its connection broke keeps its guests
	const bool same_session = host_session != 0 && p.session == host_session;
	if(!same_session)
	{
		DropAllPeers(d, "A new sharing session: the guests of the one before are let go");
		have_secret = false;
	}
	d.logs.push_back(same_session ? std::string("The host is back")
		: "A host connected" + (p.access.empty() ? std::string() : " with the access key " + AccessName(p.access)));
	trunk_up = true;
	trunk_down_ms = 0;
	host_addr = from;
	host_nonce = p.host_nonce;
	host_session = p.session;
	trunk_id = p.id;
	trunk_keys = p.keys;
	trunk_counter = 0;
	trunk_replay = ReplayWindow();
	trunk_rx_ms = now_ms;
	trunk_welcome = p.welcome;
	trunk_access = p.access;
	answers_dirty = true;
	pending_trunks.clear();
}

void Relay::HandleTrunkMessage(const uint8_t *data, size_t size, uint64_t now_ms, Deferred &d)
{
	if(!size)
		return;
	ByteReader r(data + 1, size - 1);
	switch(static_cast<TrunkMessage>(data[0]))
	{
		case TrunkMessage::Keepalive: {
			const uint32_t seq = r.U32();
			Secret s{};
			r.Bytes(s.data(), s.size());
			if(!r.ok())
				break;
			SetSecret(s);
			uint16_t guests = 0;
			for(const auto &entry : peers)
				guests += entry.second->welcomed && !entry.second->closing_ms;
			std::vector<uint8_t> m;
			ByteWriter w(m);
			w.U8(static_cast<uint8_t>(TrunkMessage::KeepaliveAck));
			w.U32(seq);
			w.U16(guests);
			w.U8(web ? kTrunkWeb : 0);
			SendTrunk(m);
			break;
		}
		case TrunkMessage::Frame: {
			const uint32_t id = r.U32();
			const PacketType type = static_cast<PacketType>(r.U8());
			if(!r.ok())
				break;
			auto it = peers.find(id);
			if(it == peers.end())
				break;
			Peer &p = *it->second;
			if(type == PacketType::Reject || type == PacketType::Waiting)
			{
				// Answers to a Hello: sealed like a host seals them, with the guest's own nonce in front
				std::vector<uint8_t> body(r.cursor(), r.cursor() + r.remaining());
				if(p.web_peer)
				{
					body.insert(body.begin(), static_cast<uint8_t>(type));
					SendRaw(p, body.data(), body.size());
					break;
				}
				if(body.size() < kHandshakeNonceSize)
					break;
				std::memcpy(body.data(), p.guest_nonce.data(), kHandshakeNonceSize);
				std::vector<uint8_t> packet;
				if(SealHandshakePacket(welcome_key, type, body.data(), body.size(), packet))
					SendRaw(p, packet.data(), packet.size());
				break;
			}
			if(type == PacketType::Video)
				KeepFragment(r.cursor(), r.remaining(), p.id, now_ms);
			SendToPeer(p, type, r.cursor(), r.remaining(), now_ms);
			break;
		}
		case TrunkMessage::Fanout: {
			const uint64_t mask = r.U64();
			const PacketType type = static_cast<PacketType>(r.U8());
			if(!r.ok())
				break;
			if(type == PacketType::Video)
				KeepFragment(r.cursor(), r.remaining(), 0, now_ms);
			for(auto &entry : peers)
			{
				Peer &p = *entry.second;
				if(p.slot && p.slot < 64 && (mask >> p.slot) & 1)
					SendToPeer(p, type, r.cursor(), r.remaining(), now_ms);
			}
			break;
		}
		case TrunkMessage::Welcome: {
			const uint32_t id = r.U32();
			const uint8_t slot = r.U8();
			if(!r.ok() || !have_secret)
				break;
			auto it = peers.find(id);
			if(it == peers.end())
			{
				TellHostGone(id);
				break;
			}
			Peer &p = *it->second;
			// One guest per place: whoever had it before is gone, whether or not that was said
			for(auto &entry : peers)
			{
				if(entry.second.get() != &p && entry.second->slot == slot)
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
					p.keys = DeriveSessionKeys(secret, p.guest_nonce, p.host_nonce);
					if(!SealHandshakePacket(welcome_key, PacketType::Welcome, body.data(), body.size(), p.welcome_packet))
						break;
				}
				p.welcomed = true;
				p.last_rx_ms = now_ms;
			}
			SendRaw(p, p.welcome_packet.data(), p.welcome_packet.size());
			break;
		}
		case TrunkMessage::Close: {
			const uint32_t id = r.U32();
			auto it = peers.find(id);
			if(!r.ok() || it == peers.end())
				break;
			// Out of everything sent to all at once from now on; what was sent to it alone still goes
			it->second->slot = 0;
			if(!it->second->closing_ms)
				it->second->closing_ms = now_ms + kCloseDelayMs;
			break;
		}
		case TrunkMessage::WebOffer: {
			const std::string text = r.Str16();
			WebOffer offer;
			if(!r.ok() || !web || !have_secret || !OpenWebOffer(secret, text, offer))
				break;
			// A note stays at the meeting point for half a minute; the host hands it on each time it sees it
			if(std::find(web_seen.begin(), web_seen.end(), offer.peer_id) != web_seen.end())
				break;
			web_seen.push_back(offer.peer_id);
			if(web_seen.size() > kMaxWebSeen)
				web_seen.pop_front();
			d.logs.push_back("A guest is on the way in from a web browser");
			d.offers.push_back(offer);
			break;
		}
		case TrunkMessage::End:
			d.logs.push_back("The host stopped sharing");
			DropAllPeers(d, std::string());
			trunk_up = false;
			trunk_id = 0; // nothing more on this connection
			pending_trunks.clear();
			have_secret = false;
			host_session = 0;
			trunk_down_ms = 0;
			answers_text.clear();
			answers_dirty = false;
			break;
		default:
			break; // what a later host knows and this relay does not
	}
}

void Relay::HandleGuestHello(const uint8_t *data, size_t size, const PacketHeader &header, const Address &from, uint64_t now_ms)
{
	if(!trunk_up || !have_secret)
		return; // nobody to let it in: silence, as from a host that is not there
	std::vector<uint8_t> payload;
	if(!OpenPacket(hello_key, data, size, payload) || payload.size() < kHandshakeNonceSize)
		return;
	HandshakeNonce nonce{};
	std::memcpy(nonce.data(), payload.data(), nonce.size());

	Peer *p = FindByNonce(nonce);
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
		p = NewPeer(now_ms);
		if(!p)
			return;
		p->guest_nonce = nonce;
		seen_nonces.push_back(nonce);
		if(seen_nonces.size() > kMaxSeenNonces)
			seen_nonces.pop_front();
	}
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
	SendTrunk(m);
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
	std::vector<uint8_t> m;
	m.reserve(size + 6);
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Packet));
	w.U32(p.id);
	w.U8(static_cast<uint8_t>(type));
	w.Bytes(payload, size);
	SendTrunk(m);
}

void Relay::KeepFragment(const uint8_t *payload, size_t size, uint32_t skip_peer, uint64_t now_ms)
{
	ByteReader r(payload, size);
	VideoFragmentHeader h;
	if(!ReadVideoFragmentHeader(r, h) || h.frag_count == 0 || h.frag_index >= h.frag_count)
		return;
	auto it = video.find(h.frame_seq);
	if(it == video.end() || it->second.count != h.frag_count)
	{
		if(it == video.end())
			video_order.push_back(h.frame_seq);
		CachedFrame &f = video[h.frame_seq];
		for(const auto &frag : f.fragments)
			video_bytes -= frag ? frag->size() : 0;
		f.count = h.frag_count;
		f.fragments.assign(h.frag_count, nullptr);
		it = video.find(h.frame_seq);
	}
	CachedFrame &f = it->second;
	if(!f.fragments[h.frag_index])
	{
		auto kept = std::make_shared<std::vector<uint8_t>>(payload, payload + size);
		// Whatever goes out of the cache is sent again: say so, as the host would
		(*kept)[8] = static_cast<uint8_t>((*kept)[8] | kVideoRetransmit);
		f.fragments[h.frag_index] = kept;
		video_bytes += size;
	}
	// Guests that asked for it while it was missing
	const uint64_t keys[2] = { (static_cast<uint64_t>(h.frame_seq) << 16) | h.frag_index,
		(static_cast<uint64_t>(h.frame_seq) << 16) | kNackWholeFrame };
	for(uint64_t key : keys)
	{
		auto waiting = asked.find(key);
		if(waiting == asked.end())
			continue;
		const auto &frag = f.fragments[h.frag_index];
		for(uint32_t id : waiting->second.peers)
		{
			auto peer = peers.find(id);
			if(id != skip_peer && peer != peers.end())
				SendToPeer(*peer->second, PacketType::Video, frag->data(), frag->size(), now_ms);
		}
		if(key != keys[1])
			asked.erase(waiting);
	}
	// Only now that nothing points into the cache any more: room for what comes next
	while(video_order.size() > kMaxCachedFrames || (video_bytes > kMaxCachedBytes && video_order.size() > 1))
	{
		auto old = video.find(video_order.front());
		if(old != video.end())
		{
			for(const auto &frag : old->second.fragments)
				video_bytes -= frag ? frag->size() : 0;
			video.erase(old);
		}
		video_order.pop_front();
	}
}

void Relay::HandleNack(Peer &p, const uint8_t *payload, size_t size, uint64_t now_ms)
{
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
		const uint64_t key = (static_cast<uint64_t>(frame) << 16) | fragment;
		if(asked.size() >= kMaxAsked && !asked.count(key))
			return true; // asked of the host as it is, as without a relay
		Asked &a = asked[key];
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
		auto it = video.find(e.frame_seq);
		if(it == video.end())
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
					budget--;
					fragments_from_cache++;
					SendToPeer(p, PacketType::Video, f.fragments[i]->data(), f.fragments[i]->size(), now_ms);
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
		}
		if(!missing.fragments.empty())
			up.push_back(missing);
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
		SendTrunk(m);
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

	if(trunk_up && ElapsedMs(now_ms, trunk_rx_ms) >= config.trunk_timeout_ms)
	{
		trunk_up = false;
		trunk_down_ms = now_ms;
		d.logs.push_back("The host has gone quiet");
	}
	if(!trunk_up && trunk_down_ms && ElapsedMs(now_ms, trunk_down_ms) >= config.guests_without_host_ms)
	{
		trunk_down_ms = 0;
		DropAllPeers(d, "The host did not come back: its guests are let go");
		trunk_id = 0;
		have_secret = false;
		host_session = 0;
		answers_text.clear();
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
		TellHostGone(id);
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
			std::vector<uint8_t> m;
			ByteWriter w(m);
			if(p.starved_count >= kWebBehindCount && !p.behind_told)
			{
				p.behind_told = true;
				w.U8(static_cast<uint8_t>(TrunkMessage::Behind));
				w.U32(p.id);
				SendTrunk(m);
				m.clear();
			}
			w.U8(static_cast<uint8_t>(TrunkMessage::Packet));
			w.U32(p.id);
			w.U8(static_cast<uint8_t>(PacketType::KeyframeRequest));
			SendTrunk(m);
		}
		for(auto it = web_closing.begin(); it != web_closing.end();)
		{
			if(now_ms < it->second)
			{
				++it;
				continue;
			}
			if(!FindByWebPeer(it->first))
				web->Close(it->first);
			it = web_closing.erase(it);
		}
	}

	if(ElapsedMs(now_ms, asked_cleaned_ms) >= 100)
	{
		asked_cleaned_ms = now_ms;
		for(auto it = asked.begin(); it != asked.end();)
		{
			if(ElapsedMs(now_ms, it->second.at_ms) > kAskedForgetMs)
				it = asked.erase(it);
			else
				++it;
		}
	}
	// Hosts that never sent anything under the keys they were given
	pending_trunks.erase(std::remove_if(pending_trunks.begin(), pending_trunks.end(), [&](const PendingTrunk &p) {
		return ElapsedMs(now_ms, p.created_ms) > kPendingTrunkMs;
	}), pending_trunks.end());

	if(trunk_up && (answers_dirty || (!answers_text.empty() && ElapsedMs(now_ms, answers_sent_ms) >= kAnswersRepeatMs)))
	{
		if(answers_dirty)
			d.answers_changed = true; // sealed again outside the lock, with the key it has now
		else
		{
			answers_sent_ms = now_ms;
			std::vector<uint8_t> m;
			ByteWriter w(m);
			w.U8(static_cast<uint8_t>(TrunkMessage::WebAnswers));
			w.Str16(answers_text);
			SendTrunk(m);
		}
		answers_dirty = false;
	}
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
		if(size < 2 || !trunk_up || !have_secret)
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
			p = NewPeer(now);
			if(!p)
				return;
			p->web_peer = web_peer;
			p->where = web->PeerAddress(web_peer);
		}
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
		SendTrunk(m);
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
		return;
	if(p->welcomed && !p->closing_ms)
		TellHostGone(p->id);
	RemovePeer(p->id);
}

void Relay::OnWebAnswers()
{
	WebGateway *gateway;
	Secret key{};
	{
		std::lock_guard<std::mutex> lock(mutex);
		gateway = web.get();
		if(!gateway || !have_secret)
			return;
		key = secret;
	}
	// On the gateway's own thread, or the relay's without its lock
	WebAnswers answers = gateway->Answers();
	std::string text;
	while(!answers.answers.empty() && !SealWebAnswers(key, answers, text))
		answers.answers.pop_back();
	if(answers.answers.empty())
		text.clear();
	std::lock_guard<std::mutex> lock(mutex);
	if(!have_secret || key != secret)
	{
		answers_dirty = true; // sealed with a key that changed meanwhile
		return;
	}
	answers_text = text;
	answers_sent_ms = NowMs();
	std::vector<uint8_t> m;
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::WebAnswers));
	w.Str16(text);
	SendTrunk(m);
}

} // namespace coplay
