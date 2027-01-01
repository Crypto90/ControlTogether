// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The host's side of a relay (relay.h): one connection to it, the trunk, that
// carries everything between this host and all of its guests.

#include <coplay/host.h>

#include <algorithm>

namespace coplay {

/** The relay is asked this often until it answers. */
static const uint32_t kTrunkHelloMs = 500;
/** An address of the relay that has not answered after this long gives way to the next one it has. */
static const uint32_t kTrunkAddressMs = 3000;
static const uint32_t kTrunkKeepaliveMs = 500;
/** Nothing from the relay for this long: the connection is made again. */
static const uint32_t kTrunkLostMs = 5000;
/** A relay that turned the host away is asked again after this long; a busy one sooner. */
static const uint32_t kTrunkRefusedRetryMs = 15000;
static const uint32_t kTrunkBusyRetryMs = 2000;
/** A relay whose name was not found is looked up again after this long. */
static const uint32_t kTrunkLookupRetryMs = 10000;
static const uint32_t kTrunkReachCheckMs = 500;
/** Browsers' notes handed on to the relay per look at the meeting point. */
static const size_t kMaxWebNotesForwarded = 8;

struct Host::Trunk::Lookup
{
	std::mutex mutex;
	bool done = false;
	std::vector<Address> addresses;
	std::string error;
};

static std::string RelayText(const RelayLink &key)
{
	std::string host = key.host;
	if(host.find(':') != std::string::npos && host.front() != '[')
		host = "[" + host + "]";
	return host + ":" + std::to_string(key.port);
}

void Host::StartRelay()
{
	trunk = Trunk();
	trunk.state = RelayState::Connecting;
	RandomBytes(reinterpret_cast<uint8_t *>(&trunk.session), sizeof(trunk.session));
	if(!trunk.session)
		trunk.session = 1;
	trunk.started_ms = NowMs();
	NewTrunkAttempt(trunk.started_ms);
	// From the start: the app shows the relay, not this computer
	reach.relay = trunk.state;
	reach.public_address = RelayText(config.relay);
	reach.mapping = PortMapping::Stable;
}

void Host::NewTrunkAttempt(uint64_t now_ms)
{
	// A key pair for this attempt alone: what the relay answers is sealed for it, and a hello
	// copied off the network gives nobody else the keys
	RandomBytes(trunk.nonce.data(), trunk.nonce.size());
	trunk.shared = Key{};
	if(MakeRelayKeyPair(trunk.ephemeral_private, trunk.ephemeral_public)
		&& RelayAgree(trunk.ephemeral_private, config.relay.identity, trunk.shared))
	{
		trunk.hello_key = DeriveRelayHelloKey(trunk.shared, trunk.ephemeral_public, config.relay.identity);
		trunk.welcome_key = DeriveRelayWelcomeKey(trunk.shared, trunk.ephemeral_public, config.relay.identity);
	}
	trunk.attempt_ms = now_ms;
	trunk.hello_ms = 0;
}

Host::Guest *Host::FindByRelayPeer(uint32_t peer)
{
	for(auto &entry : guests)
	{
		if(entry.second->relay_peer == peer)
			return entry.second.get();
	}
	return nullptr;
}

bool Host::SendTrunk(const std::vector<uint8_t> &message)
{
	if(trunk.state != RelayState::Ok || trunk.addresses.empty())
		return false;
	std::vector<uint8_t> packet;
	if(!SealPacket(trunk.keys.host_to_relay, kRelayData, trunk.id, ++trunk.counter, message.data(), message.size(), packet,
			kTrunkMaxPayload))
		return false;
	return socket.SendTo(packet.data(), packet.size(), trunk.addresses[trunk.address_index]);
}

void Host::SendTrunkKeepalive(uint64_t now_ms)
{
	trunk.keepalive_ms = now_ms;
	std::vector<uint8_t> m;
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Keepalive));
	w.U32(++trunk.keepalive_seq);
	// The invite's key, every time: a lost one is made up for half a second later
	w.Bytes(invite.Invite().data(), invite.Invite().size());
	SendTrunk(m);
}

void Host::RelayFrame(uint32_t peer, PacketType type, const uint8_t *payload, size_t size)
{
	std::vector<uint8_t> m;
	m.reserve(size + 6);
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Frame));
	w.U32(peer);
	w.U8(static_cast<uint8_t>(type));
	w.Bytes(payload, size);
	SendTrunk(m);
}

void Host::RelayFanout(uint64_t places, PacketType type, const std::vector<uint8_t> &payload)
{
	std::vector<uint8_t> m;
	m.reserve(payload.size() + 10);
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Fanout));
	w.U64(places);
	w.U8(static_cast<uint8_t>(type));
	w.Bytes(payload.data(), payload.size());
	SendTrunk(m);
}

void Host::RelayClose(uint32_t peer)
{
	std::vector<uint8_t> m;
	ByteWriter w(m);
	w.U8(static_cast<uint8_t>(TrunkMessage::Close));
	w.U32(peer);
	SendTrunk(m);
}

void Host::TickRelay(uint64_t now_ms, Deferred &d)
{
	// Where the relay is. A name is looked up on a thread of its own, an address is read at once.
	if(trunk.addresses.empty() && now_ms >= trunk.retry_ms)
	{
		Address literal;
		if(ParseAddress(config.relay.host, config.relay.port, literal))
		{
			trunk.addresses.push_back(literal);
			trunk.resolved_ms = now_ms;
		}
		else if(!trunk.lookup)
		{
			auto lookup = std::make_shared<Trunk::Lookup>();
			trunk.lookup = lookup;
			const std::string host = config.relay.host;
			const uint16_t port = config.relay.port;
			// Detached: nobody has to wait for a name server that does not answer
			std::thread([lookup, host, port] {
				std::vector<Address> found;
				std::string error;
				Resolve(host, port, found, &error);
				std::lock_guard<std::mutex> lock(lookup->mutex);
				lookup->addresses = std::move(found);
				lookup->error = error;
				lookup->done = true;
			}).detach();
		}
		else
		{
			bool done = false;
			std::vector<Address> found;
			std::string error;
			{
				std::lock_guard<std::mutex> lock(trunk.lookup->mutex);
				done = trunk.lookup->done;
				found = trunk.lookup->addresses;
				error = trunk.lookup->error;
			}
			if(done)
			{
				trunk.lookup.reset();
				trunk.resolved_ms = now_ms;
				// Only what this socket can send to
				for(const Address &a : found)
				{
					if((!a.IsIPv6() || socket.HasIPv6()) && trunk.addresses.size() < kMeetMaxCandidates)
						trunk.addresses.push_back(a);
				}
				if(trunk.addresses.empty())
				{
					trunk.state = RelayState::Failed;
					trunk.error = "its name " + config.relay.host + " cannot be found"
						+ (error.empty() ? std::string() : " (" + error + ")");
					trunk.retry_ms = now_ms + kTrunkLookupRetryMs;
				}
			}
		}
		if(!trunk.addresses.empty())
		{
			trunk.address_index = 0;
			trunk.attempt_ms = now_ms;
			trunk.hello_ms = 0;
			trunk.retry_ms = 0;
			trunk.state = RelayState::Connecting;
			trunk.error.clear();
		}
	}

	if(!trunk.addresses.empty())
	{
		if(trunk.state == RelayState::Ok && ElapsedMs(now_ms, trunk.rx_ms) >= kTrunkLostMs)
		{
			trunk.state = RelayState::Connecting;
			trunk.error.clear();
			NewTrunkAttempt(now_ms);
			web_on = false;
			d.logs.push_back("The relay does not answer any more: connecting to it again");
		}
		if(trunk.state == RelayState::Failed && trunk.retry_ms && now_ms >= trunk.retry_ms)
		{
			// Asked again: maybe it has been updated, or the other session has ended
			trunk.state = RelayState::Connecting;
			trunk.retry_ms = 0;
			trunk.refusal = 0;
			NewTrunkAttempt(now_ms);
		}
		if(trunk.state == RelayState::Connecting && config.relay_fallback && !trunk.was_up
			&& ElapsedMs(now_ms, trunk.started_ms) >= config.relay_fallback_ms)
		{
			trunk.error = "it does not answer";
			FallBackFromRelay(now_ms, d, trunk.error);
			return;
		}
		if(trunk.state == RelayState::Connecting)
		{
			if(ElapsedMs(now_ms, trunk.attempt_ms) >= kTrunkAddressMs && trunk.addresses.size() > 1)
			{
				trunk.address_index = (trunk.address_index + 1) % trunk.addresses.size();
				trunk.attempt_ms = now_ms;
			}
			if(!trunk.hello_ms || ElapsedMs(now_ms, trunk.hello_ms) >= kTrunkHelloMs)
			{
				trunk.hello_ms = now_ms;
				std::vector<uint8_t> body;
				ByteWriter w(body);
				w.Bytes(trunk.nonce.data(), trunk.nonce.size());
				w.U8(kRelayVersion);
				w.U8(kProtocolVersion);
				w.U64(trunk.session);
				// The access key, inside the seal: only the relay of the link reads it
				w.Str8(config.relay.access);
				std::vector<uint8_t> packet;
				if(SealRelayHello(trunk.hello_key, trunk.ephemeral_public, body, packet))
					socket.SendTo(packet.data(), packet.size(), trunk.addresses[trunk.address_index]);
			}
		}
		if(trunk.state == RelayState::Ok && ElapsedMs(now_ms, trunk.keepalive_ms) >= kTrunkKeepaliveMs)
			SendTrunkKeepalive(now_ms);
	}

	// What the app shows: the relay's address stands where this computer's would
	if(ElapsedMs(now_ms, reach_checked_ms) >= kTrunkReachCheckMs)
	{
		reach_checked_ms = now_ms;
		HostReach current;
		current.meet = meet_worker ? meet_worker->State() : MeetState::Off;
		if(current.meet == MeetState::Failed)
			current.meet_error = meet_worker->Error();
		current.meet_taken = meet_worker && meet_worker->Taken();
		current.public_address = RelayText(config.relay);
		current.mapping = PortMapping::Stable;
		current.relay = trunk.state;
		current.relay_error = trunk.error;
		current.relay_refusal = trunk.state == RelayState::Failed ? trunk.refusal : 0;
		current.relay_max_kbps = trunk.state == RelayState::Ok ? trunk.max_kbps : 0;
		if(!(current == reach))
		{
			if(current.meet != reach.meet || current.meet_error != reach.meet_error)
			{
				if(current.meet == MeetState::Ok)
					d.logs.push_back("The meeting point answers: friends find this session at the relay");
				else if(current.meet == MeetState::Failed)
					d.logs.push_back("The meeting point cannot be asked (" + current.meet_error + "): friends need an invite with the relay's address");
			}
			if(current.meet_taken && !reach.meet_taken)
				d.logs.push_back("Another host shares with this invite at the meeting point: friends do not find this one without a new invite");
			if(current.relay_error != reach.relay_error && !current.relay_error.empty())
				d.logs.push_back("The relay cannot be used: " + current.relay_error);
			reach = current;
			d.reach_changed = true;
		}
	}
}

void Host::FallBackFromRelay(uint64_t now_ms, Deferred &d, const std::string &why)
{
	if(!relay_on)
		return;
	// First, for who looks without the lock: strangers who hold the key get nothing of this computer's
	holds_back = stranger_keys.count(invite.Invite()) > 0;
	relay_on = false;
	relay_fell_back = true;
	trunk.state = RelayState::Failed;
	if(trunk.error.empty())
		trunk.error = why;
	web_on = false;
	// Guests it had through the relay are gone with it
	std::vector<uint32_t> gone;
	for(auto &entry : guests)
	{
		if(entry.second->relay_peer)
			gone.push_back(entry.first);
	}
	for(uint32_t conn_id : gone)
		RemoveGuest(conn_id, d, "left (the relay is no longer used)");
	// Viewers of a queue came through the relay or not at all
	tickets.clear();
	if(meet_on)
	{
		d.relay_answers_set = true; // the relay's answers to browsers are of no use now
		d.relay_answers.clear();
	}
	if(holds_back)
	{
		d.logs.push_back("The relay cannot be used (" + why + "), and strangers hold this invite: nobody joins until there is a new one");
		reach = BuildReach();
		d.reach_changed = true;
		return;
	}
	d.logs.push_back("The relay cannot be used (" + why + "): guests join this computer directly");
	StartDirect(now_ms, d);
}

void Host::StartDirect(uint64_t now_ms, Deferred &d)
{
	// From now on as without a relay: this computer's addresses at the meeting point, its own
	// gateway for browsers
	if(meet_on)
	{
		have_note = false;
		meet_started_ms = now_ms;
		stun = StunProbe();
		if(!config.meet.stun_servers.empty())
			stun_resolver.Start(config.meet.stun_servers);
	}
	web_on = web != nullptr;
	reach = BuildReach();
	d.reach_changed = true;
}

void Host::TickMeetRelay(uint64_t now_ms, Deferred &d)
{
	(void)d;
	if(trunk.addresses.empty())
		return;
	if(have_note && ElapsedMs(now_ms, note_checked_ms) < kTrunkReachCheckMs)
		return;
	note_checked_ms = now_ms;
	MeetNote note;
	note.role = MeetRole::Host;
	note.peer_id = meet_id;
	for(const Address &a : trunk.addresses)
	{
		MeetCandidate c;
		uint8_t bytes[16];
		c.kind = a.Bytes(bytes) == 16 ? CandidateKind::IPv6 : CandidateKind::Public;
		c.address = a;
		note.candidates.push_back(c);
	}
	if(!have_note || !note.SameAddresses(last_note))
	{
		note.seq = last_note.seq + 1;
		last_note = note;
		have_note = true;
		meet_worker->SetNote(note);
	}
}

void Host::ForwardWebNotes(const std::vector<std::string> &texts)
{
	if(!config.web.enabled)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(trunk.state != RelayState::Ok)
		return;
	// As they stand at the meeting point, every time: the relay knows which it has answered
	size_t sent = 0;
	for(const std::string &text : texts)
	{
		if(text.empty() || text.size() > kMeetMaxNoteText || sent >= kMaxWebNotesForwarded)
			continue;
		std::vector<uint8_t> m;
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(TrunkMessage::WebOffer));
		w.Str16(text);
		SendTrunk(m);
		sent++;
	}
}

bool Host::HandleRelayPacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d)
{
	size_t index = trunk.addresses.size();
	for(size_t i = 0; i < trunk.addresses.size(); i++)
	{
		if(trunk.addresses[i].SameEndpoint(from))
			index = i;
	}
	if(index == trunk.addresses.size())
		return false; // with a relay, nobody else gets an answer on this socket
	PacketHeader header;
	if(!ParseHeader(data, size, header))
		return true;

	if(header.type == kRelayWelcome || header.type == kRelayRefuse)
	{
		std::vector<uint8_t> payload;
		if(!OpenPacket(trunk.welcome_key, data, size, payload))
			return true;
		ByteReader r(payload.data(), payload.size());
		HandshakeNonce nonce{};
		r.Bytes(nonce.data(), nonce.size());
		if(!r.ok() || nonce != trunk.nonce || trunk.state == RelayState::Ok)
			return true; // an answer to an earlier hello, or once more to this one
		if(header.type == kRelayRefuse)
		{
			uint8_t reason = r.U8();
			const uint8_t relay_version = r.U8();
			const uint8_t protocol = r.U8();
			const std::string version = r.Str8();
			// The reason in full, from relays that send it: the first one is for apps that may not know it
			if(r.ok() && r.remaining())
			{
				const uint8_t full = r.U8();
				// One this app does not know (from a later relay) leaves the nearest older one
				if(r.ok() && full >= static_cast<uint8_t>(TrunkRefusal::Version)
					&& full <= static_cast<uint8_t>(TrunkRefusal::KeyOverShare))
					reason = full;
			}
			if(trunk.state == RelayState::Failed)
				return true;
			trunk.state = RelayState::Failed;
			trunk.refusal = reason;
			if(reason == static_cast<uint8_t>(TrunkRefusal::Busy))
			{
				trunk.error = "it serves another sharing session right now";
				trunk.retry_ms = now_ms + kTrunkBusyRetryMs;
			}
			else if(reason == static_cast<uint8_t>(TrunkRefusal::KeyNeeded))
			{
				// Its owner may add keys while it runs: asked again now and then
				trunk.error = "it needs an access key, and its link has none";
				trunk.retry_ms = now_ms + kTrunkRefusedRetryMs;
			}
			else if(reason == static_cast<uint8_t>(TrunkRefusal::KeyRefused))
			{
				trunk.error = "it did not accept the access key in its link";
				trunk.retry_ms = now_ms + kTrunkRefusedRetryMs;
			}
			else if(reason == static_cast<uint8_t>(TrunkRefusal::KeyExpired))
			{
				trunk.error = "the access key in its link has run out";
				trunk.retry_ms = now_ms + kTrunkRefusedRetryMs;
			}
			else if(reason == static_cast<uint8_t>(TrunkRefusal::Full))
			{
				trunk.error = "it serves as many sessions as it takes right now";
				trunk.retry_ms = now_ms + kTrunkBusyRetryMs;
			}
			else if(reason == static_cast<uint8_t>(TrunkRefusal::KeyOverShare))
			{
				trunk.error = "the access key in its link has used its share for this month";
				trunk.retry_ms = now_ms + kTrunkRefusedRetryMs;
			}
			else
			{
				trunk.error = "it is of another version" + (version.empty() ? std::string() : " (" + version + ")")
					+ " that speaks co-play protocol " + std::to_string(protocol) + " and relay protocol "
					+ std::to_string(relay_version) + ", this app " + std::to_string(kProtocolVersion) + " and "
					+ std::to_string(kRelayVersion) + ": update the relay to the app's version";
				trunk.retry_ms = now_ms + kTrunkRefusedRetryMs;
			}
			// Where that is allowed, the session goes on without the relay
			if(config.relay_fallback)
				FallBackFromRelay(now_ms, d, trunk.error);
			return true;
		}
		HandshakeNonce relay_nonce{};
		r.Bytes(relay_nonce.data(), relay_nonce.size());
		const uint32_t id = r.U32();
		r.U8(); // its kRelayVersion, the same as ours or it would have refused
		r.U8();
		const uint8_t flags = r.U8();
		const std::string version = r.Str8();
		if(!r.ok() || id == 0)
			return true;
		// Since 0.9.5: the most it takes for each guest; a relay before sends nothing, no limit
		uint32_t max_kbps = 0;
		if(r.remaining() >= 4)
		{
			max_kbps = r.U32();
			if(!r.ok())
				max_kbps = 0;
		}
		trunk.max_kbps = max_kbps;
		trunk.keys = DeriveRelaySessionKeys(trunk.shared, trunk.nonce, relay_nonce);
		trunk.id = id;
		trunk.counter = 0;
		trunk.replay = ReplayWindow();
		trunk.state = RelayState::Ok;
		trunk.error.clear();
		trunk.refusal = 0;
		trunk.rx_ms = now_ms;
		trunk.address_index = index;
		trunk.web = (flags & kTrunkWeb) != 0;
		trunk.web_by_invite = (flags & kTrunkWebByInvite) != 0;
		trunk.version = version;
		web_on = config.web.enabled && trunk.web;
		if(invite.Provable())
		{
			d.relay_answers_set = true; // whether it takes browsers is known now
			d.relay_answers = trunk.answers;
		}
		d.logs.push_back(trunk.was_up ? std::string("Connected to the relay again")
			: "Connected to the relay" + (version.empty() ? std::string() : " (" + version + ")")
				+ (config.web.enabled && !trunk.web ? ": it takes no guests in a web browser" : "")
				+ (max_kbps ? ", at most " + std::to_string(max_kbps) + " kbit/s for each guest" : ""));
		trunk.was_up = true;
		SendTrunkKeepalive(now_ms);
		return true;
	}

	if(header.type != kRelayData || trunk.state != RelayState::Ok || header.conn_id != trunk.id)
		return true;
	std::vector<uint8_t> payload;
	if(!OpenPacket(trunk.keys.relay_to_host, data, size, payload, kTrunkMaxDatagram) || !trunk.replay.Accept(header.counter))
		return true;
	trunk.rx_ms = now_ms;
	HandleTrunkMessage(payload.data(), payload.size(), now_ms, d);
	return true;
}

void Host::HandleTrunkMessage(const uint8_t *data, size_t size, uint64_t now_ms, Deferred &d)
{
	if(!size)
		return;
	ByteReader r(data + 1, size - 1);
	switch(static_cast<TrunkMessage>(data[0]))
	{
		case TrunkMessage::KeepaliveAck: {
			const uint32_t seq = r.U32();
			r.U16();
			const uint8_t flags = r.U8();
			if(!r.ok())
				break;
			if(seq >= trunk.new_key_seq)
				trunk.new_key_seq = 0;
			trunk.web = (flags & kTrunkWeb) != 0;
			trunk.web_by_invite = (flags & kTrunkWebByInvite) != 0;
			web_on = config.web.enabled && trunk.web;
			break;
		}
		case TrunkMessage::Hello: {
			Gate gate;
			gate.relay_peer = r.U32();
			gate.browser = (r.U8() & 1) != 0;
			gate.address = r.Str8();
			const uint8_t version = r.U8();
			if(!r.ok() || !gate.relay_peer)
				break;
			// The relay let it through with the invite from before: it asks again
			if(trunk.new_key_seq)
				break;
			// A browser only where the host lets browsers in
			if(gate.browser && !config.web.enabled)
				break;
			HandleGateHello(gate, version, r.cursor(), r.remaining(), now_ms, d);
			break;
		}
		case TrunkMessage::Packet: {
			const uint32_t peer = r.U32();
			const PacketType type = static_cast<PacketType>(r.U8());
			if(!r.ok())
				break;
			Guest *g = FindByRelayPeer(peer);
			if(!g)
			{
				// A guest this host is done with: the relay is to let go of it, too
				RelayClose(peer);
				break;
			}
			g->last_rx_ms = now_ms;
			// A guest in the app counts once its first sealed packet shows it has the Welcome
			if(!g->confirmed)
				ConfirmGuest(*g, now_ms, d);
			HandleGuestPacket(*g, type, r.cursor(), r.remaining(), now_ms, d);
			break;
		}
		case TrunkMessage::Gone: {
			const uint32_t peer = r.U32();
			if(!r.ok())
				break;
			if(Guest *g = FindByRelayPeer(peer))
				RemoveGuest(g->conn_id, d, g->browser ? "left (the browser's connection ended)" : "left (it went silent at the relay)");
			break;
		}
		case TrunkMessage::WebAnswers: {
			const std::string text = r.Str16();
			if(!r.ok() || text == trunk.answers)
				break;
			trunk.answers = text;
			d.relay_answers_set = true;
			d.relay_answers = text;
			break;
		}
		case TrunkMessage::Behind: {
			const uint32_t peer = r.U32();
			Guest *g = r.ok() ? FindByRelayPeer(peer) : nullptr;
			if(!g || g->web_behind_told)
				break;
			g->web_behind_told = true;
			d.behind.emplace_back(g->slot, g->name);
			d.logs.push_back(g->name + "'s browser cannot keep up with the picture: it had to start over several times within seconds");
			break;
		}
		case TrunkMessage::KeepsAsking: {
			const uint32_t peer = r.U32();
			if(Guest *g = r.ok() ? FindByRelayPeer(peer) : nullptr)
				LogKeepsAsking(*g, d);
			break;
		}
		case TrunkMessage::Revoked: {
			// The relay's owner revoked the key, or it has sent its share for the month (later relays
			// say which): the relay has let go of the guests already
			const uint8_t why = r.remaining() ? r.U8() : static_cast<uint8_t>(TrunkRefusal::KeyRefused);
			const bool share = why == static_cast<uint8_t>(TrunkRefusal::KeyOverShare);
			trunk.state = RelayState::Failed;
			trunk.refusal = static_cast<uint8_t>(share ? TrunkRefusal::KeyOverShare : TrunkRefusal::KeyRefused);
			trunk.error = share ? "the access key in its link has used its share for this month"
				: "its owner revoked the access key in its link";
			trunk.retry_ms = now_ms + kTrunkRefusedRetryMs;
			web_on = false;
			std::vector<uint32_t> gone;
			for(auto &entry : guests)
			{
				if(entry.second->relay_peer)
					gone.push_back(entry.first);
			}
			for(uint32_t conn_id : gone)
				RemoveGuest(conn_id, d, share ? "left (the relay's access key used its share for this month)"
					: "left (the relay's access key was revoked)");
			if(config.relay_fallback)
				FallBackFromRelay(now_ms, d, trunk.error);
			break;
		}
		default:
			break; // what a later relay knows and this host does not
	}
}

} // namespace coplay
