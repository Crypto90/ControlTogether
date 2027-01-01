// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/client.h>
#include <coplay/imagecheck.h>
#include <coplay/ownership.h>
#include <coplay/reachhelp.h>
#include <coplay/skin.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

namespace coplay {

static const uint32_t kHelloIntervalMs = 250;
/** The first note waits this long for the STUN answer, so that it is complete. */
static const uint32_t kFirstNoteWaitMs = 500;
/** More addresses than this are not tried for one host. */
static const size_t kMaxTargets = 24;
/** Next to them as many addresses a host's packets came from (Punch), the newest ones. */
static const size_t kMaxPunchedFrom = 8;
static const uint32_t kPingIntervalMs = 500;
/** Which picture we want: sent this often until the host says it has it, then this often. */
static const uint32_t kPictureUpIntervalMs = 300;
static const uint32_t kPictureUpRefreshMs = 5000;
static const uint32_t kFastPingIntervalMs = 100;
static const uint32_t kFastPings = 5;
/** Refresh of an unchanged controller state; must stay well below the host's stale time. */
static const uint32_t kInputRefreshMs = 40;
/** A changed state is sent this many times in quick succession to survive packet loss. */
static const int kInputBurst = 3;
static const uint32_t kInputBurstSpacingMs = 4;
/** How often a guest tells the host how the picture arrives and plays here (StatsUp). */
static const uint32_t kStatsIntervalMs = 1000;
/**
 * A key frame the decoder waits for is asked for again after this long (or two round trips), and only now and then
 * after a few tries: each one is made for everybody on that picture.
 */
static const uint32_t kKeyframeAgainMs = 500;
static const uint32_t kKeyframeAgainLaterMs = 2000;
static const uint32_t kKeyframeQuickAsks = 6;
/** The session states name other parameter sets than ours for this long: theirs got lost (on the way they are sooner). */
static const uint32_t kConfigMissingMs = 300;

Client::Client(const ClientConfig &config) : config(config), assembler(config.assembler), picture_request(config.picture)
{
	hello_key = DeriveHelloKey(config.invite.secret);
	welcome_key = DeriveWelcomeKey(config.invite.secret);
	want = static_cast<uint8_t>(config.want & kWantMask);
	controller = static_cast<uint8_t>(config.controller);
	battery = config.battery;
	media = static_cast<uint8_t>(config.media & kMediaOwnMask);
	own_avatar = blobs.Put(config.avatar);
	if(config.look.kind == LookKind::Skin && !config.skin.empty() && config.skin.size() <= kMaxSkinSize)
		own_skin = blobs.Put(config.skin);
}

Client::~Client()
{
	Stop();
}

void Client::SetSimulatedLoss(double probability, uint32_t seed)
{
	loss_probability = probability;
	loss_seed = seed;
	if(socket)
		socket->SetSimulatedLoss(probability, seed);
}

void Client::SetSimulatedDelay(uint32_t ms)
{
	delay_ms = ms;
	if(socket)
		socket->SetSimulatedDelay(ms);
}

std::string Client::HostAddress() const
{
	return host_addr.ToString();
}

bool Client::Connect(std::string *error)
{
	auto fail = [error](const std::string &msg) {
		if(error)
			*error = msg;
		return false;
	};
	if(connected)
		return true;

	const bool use_meet = config.meet.Enabled();
	const bool named = !config.invite.host.empty();
	if(!named && !use_meet)
		return fail("This invite names no address: the host is found through the meeting point, which is switched off here.");

	// Every address the host may answer under. The one in the invite comes first; the
	// meeting point, if there is one, adds what the host itself says.
	struct Target
	{
		Address address;
		bool from_invite;
	};
	std::vector<Target> targets;
	std::string lookup_error;
	if(named)
	{
		std::vector<Address> addresses;
		if(Resolve(config.invite.host, config.invite.port, addresses, &lookup_error))
		{
			for(const Address &a : addresses)
				targets.push_back({ a, true });
		}
		else if(!use_meet)
			return fail(lookup_error);
	}
	auto add_target = [&targets](const Address &a) {
		if(!a.IsValid() || targets.size() >= kMaxTargets)
			return false;
		for(const Target &t : targets)
		{
			if(t.address.SameEndpoint(a))
				return false;
		}
		targets.push_back({ a, false });
		return true;
	};

	// An invite that names its host: only who shows to be that one counts (hostproof.h)
	const bool provable = ProvableSecret(config.invite.secret);
	// A key for this one attempt: with the host's own it gives keys the invite does not
	ExchangeKey exchange;
	if(!MakeExchangeKey(exchange))
		return fail("No random numbers available");
	HelloPayload hello;
	hello.guest_nonce = NonceOfExchange(exchange.pub);
	hello.supporter_key = ExchangeField(exchange.pub);
	hello.want = want;
	hello.controller = ControllerKindFromWire(controller);
	hello.name = config.name;
	hello.avatar = own_avatar;
	hello.media = media;
	hello.battery = battery;
	hello.player_id = config.player_id;
	hello.abilities = config.abilities;
	if(config.ticket.size() <= kMaxTicketLength)
		hello.ticket = config.ticket;
	// That we support the project: the proof, signed for this Hello with the installation's key (never the key)
	if(!config.supporter_proof.empty() && config.has_installation_key
		&& SignWithInstallation(config.installation_key, SupporterChallenge(hello.guest_nonce), hello.supporter_sig))
		hello.supporter_proof = config.supporter_proof;
	if(config.look.kind == LookKind::Colour || config.look.kind == LookKind::Colours)
		hello.look = config.look;
	else if(config.look.kind == LookKind::Skin && own_skin.Valid())
	{
		hello.look.kind = LookKind::Skin;
		hello.look.skin = own_skin;
		// The proof that it is ours (ownership.h), signed for this Hello with the installation's key
		if(!config.ownership_proof.empty() && config.has_installation_key
			&& SignWithInstallation(config.installation_key, OwnershipChallenge(hello.guest_nonce, own_skin.hash), hello.ownership_sig))
			hello.ownership_proof = config.ownership_proof;
	}
	// What we wear, each proof signed for this Hello (a supporter's items go without one)
	for(const Wear &wear : config.wears)
	{
		if(hello.wears.size() >= kMaxWears || !ValidWearItem(wear.item))
			continue;
		Wear signed_wear;
		signed_wear.item = wear.item;
		if(!wear.proof.empty() && config.has_installation_key
			&& SignWithInstallation(config.installation_key, WearChallenge(hello.guest_nonce, wear.item), signed_wear.sig))
			signed_wear.proof = wear.proof;
		else if(hello.supporter_proof.empty() || WearNeedsProof(wear.item))
			continue;
		hello.wears.push_back(std::move(signed_wear));
	}
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteHello(w, hello);
	// The Hello is one packet: what we wear goes first if it does not fit, the last first
	while(body.size() > kMaxPayload && !hello.wears.empty())
	{
		hello.wears.pop_back();
		body.clear();
		ByteWriter again(body);
		WriteHello(again, hello);
	}
	// Not much shorter than the answer
	if(kHeaderSize + body.size() + kTagSize < kExchangeHelloSize)
	{
		hello.supporter_key = ExchangeField(exchange.pub, kExchangeHelloSize - kHeaderSize - body.size() - kTagSize);
		body.clear();
		ByteWriter again(body);
		WriteHello(again, hello);
	}
	const Key hello_mark = HelloMark(body);
	std::vector<uint8_t> hello_packet;
	if(!SealHandshakePacket(hello_key, PacketType::Hello, body.data(), body.size(), hello_packet))
		return fail("Cannot build the join request");

	// One socket for IPv4 and IPv6, on a port of its own: the address this socket
	// has on the internet is what the host is told to send to
	auto s = std::make_unique<UdpSocket>();
	if(!s->Bind(0, nullptr))
		return fail("Cannot open a network socket");
	s->SetSimulatedFilter(simulated_filter);

	// What the meeting point's thread finds; it goes away before these do
	std::mutex found_mutex;
	std::vector<MeetNote> found;
	StunResolver resolver;
	StunProbe stun;
	uint64_t my_id = 0;
	MeetNote my_note;
	bool have_note = false;
	uint32_t note_stun_generation = 0;
	bool host_found = false;
	// Of an invite that names its host: what came from who does not show to be that one
	bool other_day = false, unproven_note = false, unproven_answer = false, unproven_version = false;
	std::unique_ptr<MeetWorker> worker;
	if(use_meet)
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&my_id), sizeof(my_id));
		if(!config.meet.stun_servers.empty())
			resolver.Start(config.meet.stun_servers);
		worker = std::make_unique<MeetWorker>(config.meet, config.invite.secret, MeetRole::Guest,
			[&found_mutex, &found](const std::vector<MeetNote> &notes, const Secret &) {
				std::lock_guard<std::mutex> lock(found_mutex);
				found.insert(found.end(), notes.begin(), notes.end());
			});
		// Our addresses are for the host alone: first we see that it is there
		if(provable)
			worker->Look();
	}

	auto gave_up = [&]() {
		if(other_day && !host_found && !unproven_answer)
			return std::string(kOtherDayText);
		if(unproven_answer || (unproven_note && !host_found && !unproven_version))
			return std::string(kUnprovenHostText);
		if(unproven_version)
			return std::string("The host may run a different version of the app. Both sides need the same version.");
		if(!use_meet)
			return std::string("No answer from the host. Check the invite, and that the host is sharing and reachable on its port.");
		if(host_found)
		{
			// The same steps as on the page for browsers (web/js/session.js). An invite without an address
			// carries no port either
			return GuestUnreachedText(config.invite.host.empty() ? kDefaultPort : config.invite.port,
				stun.Mapping() == PortMapping::PerDestination);
		}
		std::string msg = targets.empty() && !lookup_error.empty() ? lookup_error + ". " : std::string();
		if(worker->State() == MeetState::Ok)
			return msg + "No answer from the host, and it is not at the meeting point either. Check the invite, and that the host is sharing right now.";
		std::string why = worker->Error();
		return msg + "No answer from the host. Check the invite, and that the host is sharing and reachable on its port. "
			"The meeting point could not be asked either" + (why.empty() ? std::string(".") : " (" + why + ").");
	};

	uint64_t start = NowMs();
	uint64_t last_hello = 0;
	bool hello_now = true;
	// The host has heard us and lets us in, or not, by hand: that may take a while
	uint64_t waiting_since = 0;
	bool told_waiting = false, told_looking = false;
	std::vector<Address> punched_from;
	uint8_t buf[2048];
	while(!cancel_connect)
	{
		uint64_t now = NowMs();
		// A host that was found at the meeting point looks for us only every few seconds
		uint64_t allowed = config.connect_timeout_ms;
		if(host_found && config.meet.connect_ms > allowed)
			allowed = config.meet.connect_ms;
		if(waiting_since)
		{
			if(ElapsedMs(now, waiting_since) >= config.admission_timeout_ms)
				return fail(provable && !told_waiting ? gave_up() : std::string("The host did not answer your request to join."));
		}
		else if(ElapsedMs(now, start) >= allowed)
			return fail(gave_up());

		if(use_meet)
		{
			std::vector<Address> servers;
			if(resolver.Take(servers))
				stun.SetServers(servers);
			stun.Tick(*s, now);

			bool first_due = !have_note && (!provable || host_found) && (stun.Public().IsValid() || config.meet.stun_servers.empty()
				|| ElapsedMs(now, start) >= kFirstNoteWaitMs);
			if(first_due || (have_note && stun.Generation() != note_stun_generation))
			{
				note_stun_generation = stun.Generation();
				MeetNote note;
				note.role = MeetRole::Guest;
				note.peer_id = my_id;
				note.candidates = GatherCandidates(stun, *s, config.meet.own_addresses);
				if(!have_note || !note.SameAddresses(my_note))
				{
					note.seq = my_note.seq + 1;
					my_note = note;
					have_note = true;
					worker->SetNote(note);
				}
			}

			std::vector<MeetNote> notes;
			{
				std::lock_guard<std::mutex> lock(found_mutex);
				notes.swap(found);
			}
			for(const MeetNote &note : notes)
			{
				if(provable && !note.proven)
				{
					(note.other_day ? other_day : unproven_note) = true;
					continue;
				}
				host_found = true;
				for(const MeetCandidate &c : note.candidates)
					hello_now = add_target(c.address) || hello_now;
			}
		}

		if(hello_now || now - last_hello >= kHelloIntervalMs)
		{
			hello_now = false;
			last_hello = now;
			for(const Target &t : targets)
				s->SendTo(hello_packet.data(), hello_packet.size(), t.address);
			for(const Address &a : punched_from)
				s->SendTo(hello_packet.data(), hello_packet.size(), a);
		}

		Address from;
		int n = s->RecvFrom(buf, sizeof(buf), from, 10);
		if(n < 0)
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		if(n <= 0)
			continue;
		if(use_meet && stun.Handle(buf, static_cast<size_t>(n), from, NowMs()))
			continue;
		PacketHeader header;
		if(!ParseHeader(buf, static_cast<size_t>(n), header))
			continue;
		if(header.type == PacketType::Punch)
		{
			std::vector<uint8_t> payload;
			if(!use_meet || !OpenPacket(welcome_key, buf, static_cast<size_t>(n), payload))
				continue;
			ByteReader r(payload.data(), payload.size());
			if(r.U64() != my_id || !r.ok())
				continue;
			// This is where the host's packets come from, whatever its note says: its
			// router may give every connection a new port. Answer right there.
			if(!provable)
				host_found = true;
			const auto there = [&from](const Address &a) { return a.SameEndpoint(from); };
			if(std::any_of(targets.begin(), targets.end(), [&](const Target &t) { return there(t.address); })
				|| std::any_of(punched_from.begin(), punched_from.end(), there))
				continue;
			punched_from.push_back(from);
			if(punched_from.size() > kMaxPunchedFrom)
				punched_from.erase(punched_from.begin());
			s->SendTo(hello_packet.data(), hello_packet.size(), from);
			continue;
		}
		if(header.type != PacketType::Welcome && header.type != PacketType::Reject && header.type != PacketType::Waiting)
			continue;
		std::vector<uint8_t> payload;
		if(!OpenPacket(welcome_key, buf, static_cast<size_t>(n), payload))
			continue;
		if(payload.size() < kHandshakeNonceSize
			|| std::memcmp(payload.data(), hello.guest_nonce.data(), kHandshakeNonceSize) != 0)
			continue; // answer to someone else's or an old request
		WelcomePayload p;
		size_t own_end = kHandshakeNonceSize;
		if(header.type == PacketType::Reject)
			own_end = std::min(payload.size(), kHandshakeNonceSize + 1);
		else if(header.type == PacketType::Welcome)
		{
			ByteReader r(payload.data(), payload.size());
			if(header.version != kProtocolVersion)
			{
				if(!provable)
					return fail("The host runs a different version of the app. Both sides need the same version.");
				unproven_version = true;
				continue;
			}
			if(!ReadWelcome(r, p) || p.conn_id == 0)
				continue;
			own_end = payload.size() - r.remaining();
		}
		const AnswerProof proof = ReadAnswerProof(payload, own_end, header.type, hello_mark, config.invite.secret);
		if(proof.there && !proof.good && !provable)
			continue;
		const bool from_host = !provable || proof.HasHost();
		if(header.type == PacketType::Waiting)
		{
			if(!waiting_since)
				waiting_since = NowMs();
			bool &told = from_host ? told_waiting : told_looking;
			const auto &tell = from_host ? config.on_waiting : config.on_looking;
			// What the host itself says is not taken back
			if(!told && (from_host || !told_waiting) && tell)
				tell();
			told = true;
			continue;
		}
		if(header.type == PacketType::Reject)
		{
			uint8_t reason = payload.size() > kHandshakeNonceSize ? payload[kHandshakeNonceSize] : 0;
			if(!from_host)
			{
				// Anybody with the invite can say no: the host may still say yes
				(reason == static_cast<uint8_t>(RejectReason::Version) ? unproven_version : unproven_answer) = true;
				continue;
			}
			if(reason == static_cast<uint8_t>(RejectReason::Full))
				return fail("The session is full.");
			if(reason == static_cast<uint8_t>(RejectReason::Version))
				return fail("The host runs a different version of the app. Both sides need the same version.");
			if(reason == static_cast<uint8_t>(RejectReason::Refused))
				return fail("The host did not let you in.");
			if(reason == static_cast<uint8_t>(RejectReason::Locked))
				return fail("The host has closed the session to newcomers.");
			return fail("The host declined the connection.");
		}
		if(!from_host)
		{
			unproven_answer = true;
			continue;
		}
		SessionKeys agreed = DeriveSessionKeys(config.invite.secret, hello.guest_nonce, p.host_nonce);
		if(proof.HasExchange())
		{
			ExchangedKeys fresh;
			if(!DeriveExchangedKeys(config.invite.secret, exchange, exchange.pub, proof.exchange, hello_mark, hello.guest_nonce, p.host_nonce, fresh)
				|| !AnswerConfirmed(payload, proof, fresh.confirm))
				continue;
			agreed = fresh.session;
		}
		welcome = p;
		keys = agreed;
		fresh_keys = proof.HasExchange();
		host_check = !proof.HasHost() ? HostCheck::NotPossible : fresh_keys ? HostCheck::Checked : HostCheck::OlderRelay;
		joined_host = proof.host;
		joined_secret = config.invite.secret;
		host_addr = from;
		via_meeting_point = true;
		for(const Target &t : targets)
		{
			if(t.from_invite && t.address.SameEndpoint(from))
				via_meeting_point = false;
		}
		socket = std::move(s);
		socket->SetSimulatedLoss(loss_probability, loss_seed);
		socket->SetSimulatedDelay(delay_ms);
		send_counter = 0;
		connected = true;
		// The host only counts us in once it has seen a packet sealed with the session
		// keys. Send one now, the caller may take a while before it calls Start().
		SendPing(NowMs());
		return true;
	}
	return fail("Cancelled");
}

void Client::Start(const ClientCallbacks &cb)
{
	if(!connected || started)
		return;
	callbacks = cb;
	stop_requested = false;
	started = true;
	thread = std::thread(&Client::ThreadMain, this);
}

void Client::Stop(bool sleep_console)
{
	if(connected && !lost)
	{
		std::vector<uint8_t> bye;
		ByteWriter w(bye);
		w.U8(static_cast<uint8_t>(sleep_console ? ByeReason::Sleep : ByeReason::Quit));
		Send(PacketType::Bye, bye);
		Send(PacketType::Bye, bye);
	}
	stop_requested = true;
	if(thread.joinable())
		thread.join();
	started = false;
	connected = false;
	if(socket)
		socket->Close();
}

bool Client::Send(PacketType type, const std::vector<uint8_t> &payload)
{
	std::lock_guard<std::mutex> lock(send_mutex);
	if(!socket || !socket->IsOpen())
		return false;
	std::vector<uint8_t> packet;
	if(!SealPacket(keys.guest_to_host, type, welcome.conn_id, ++send_counter, payload.data(), payload.size(), packet))
		return false;
	return socket->SendTo(packet.data(), packet.size(), host_addr);
}

void Client::SendInput(uint64_t now_ms)
{
	// input_mutex is held by the caller
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(++input_seq);
	WritePadState(w, input);
	last_input_send_ms = now_ms;
	Send(PacketType::Input, payload);
}

void Client::SetInput(const PadState &state)
{
	if(!connected || lost)
		return;
	std::lock_guard<std::mutex> lock(input_mutex);
	if(state == input && input_seq != 0)
		return;
	input = state;
	input_burst = kInputBurst - 1;
	SendInput(NowMs());
}

void Client::SendKeyMouse(uint64_t now_ms)
{
	// input_mutex is held by the caller
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(++key_mouse_seq);
	WriteKeyMouseState(w, key_mouse);
	last_key_mouse_send_ms = now_ms;
	Send(PacketType::KeyMouse, payload);
}

void Client::RequestKeyframe()
{
	const uint64_t now_ms = NowMs();
	if(!connected || (keyframe_wanted && ElapsedMs(now_ms, keyframe_asked_ms) < kKeyframeAgainMs))
		return;
	keyframe_asks = 1;
	keyframe_asked_ms = now_ms;
	keyframe_wanted = true;
	Send(PacketType::KeyframeRequest, std::vector<uint8_t>());
}

void Client::NoteConfigId(uint16_t id, uint64_t now_ms)
{
	if(!id || !(want & kWantVideo) || (have_video_config && id == video_config_id))
	{
		missing_config_id = 0;
		return;
	}
	if(id != missing_config_id)
	{
		missing_config_id = id;
		missing_config_since_ms = now_ms;
		return;
	}
	if(ElapsedMs(now_ms, missing_config_since_ms) >= kConfigMissingMs)
		keyframe_wanted = true;
}

bool Client::KeyframeDue(uint64_t now_ms) const
{
	if(!keyframe_wanted)
		return false;
	const uint32_t asks = keyframe_asks;
	const uint32_t wait = asks < kKeyframeQuickAsks ? std::max(kKeyframeAgainMs, rtt_ms * 2) : kKeyframeAgainLaterMs;
	return asks == 0 || ElapsedMs(now_ms, keyframe_asked_ms) >= wait;
}

void Client::RequestWake()
{
	if(!connected || lost)
		return;
	// The host acts on the first that arrives
	for(int i = 0; i < 3; i++)
		Send(PacketType::WakeUp, {});
}

void Client::RequestModeSwitch(uint8_t mode)
{
	if(!connected || lost)
		return;
	std::vector<uint8_t> payload{ mode };
	// The host acts on the first that arrives
	for(int i = 0; i < 3; i++)
		Send(PacketType::ModeSwitchUp, payload);
}

void Client::SendMusicControl(uint8_t action, uint32_t track, uint32_t position_ms)
{
	if(!connected || lost)
		return;
	MusicControl c;
	c.seq = ++music_control_seq;
	c.action = action;
	c.track = track;
	c.position_ms = position_ms;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteMusicControl(w, c);
	// The host acts on it once, whichever arrives first
	for(int i = 0; i < 3; i++)
		Send(PacketType::MusicControlUp, payload);
}

void Client::SendQueueControl(const QueueControl &control)
{
	if(!connected || lost)
		return;
	QueueControl c = control;
	c.seq = ++queue_control_seq;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteQueueControl(w, c);
	// The host acts on it once, whichever arrives first
	for(int i = 0; i < 3; i++)
		Send(PacketType::QueueControlUp, payload);
}

void Client::SendMusicUp(const uint8_t *data, size_t size)
{
	if(!connected || lost || !data || !size || size > kMaxPayload - 4)
		return;
	std::vector<uint8_t> payload;
	payload.reserve(size + 4);
	ByteWriter w(payload);
	w.U32(++music_up_seq);
	w.Bytes(data, size);
	Send(PacketType::MusicUp, payload);
}

void Client::SendMusicNowUp(const MusicNow &now)
{
	if(!connected || lost)
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteMusicNow(w, now);
	Send(PacketType::MusicNowUp, payload);
}

BlobRef Client::SetMusicCover(const std::vector<uint8_t> &jpeg)
{
	if(jpeg.empty() || jpeg.size() > kMusicCoverMax)
		return BlobRef();
	std::lock_guard<std::mutex> lock(blob_mutex);
	// Served from the store the host asks for what we wrote in: it asks only for what we named
	return chat_blobs.Put(jpeg);
}

void Client::SetKeyMouse(const KeyMouseState &state)
{
	if(!connected || lost)
		return;
	std::lock_guard<std::mutex> lock(input_mutex);
	if(key_mouse_used && state.buttons == key_mouse.buttons && state.move_x == key_mouse.move_x
		&& state.move_y == key_mouse.move_y && state.wheel_y == key_mouse.wheel_y && state.wheel_x == key_mouse.wheel_x
		&& state.keys == key_mouse.keys && state.absolute == key_mouse.absolute && state.x == key_mouse.x && state.y == key_mouse.y)
		return;
	key_mouse = state;
	key_mouse_used = true;
	// Sent now and twice more a moment later, like the controller: a lost packet costs nothing
	key_mouse_burst = kInputBurst - 1;
	SendKeyMouse(NowMs());
}

void Client::SetWant(uint8_t new_want)
{
	new_want &= kWantMask;
	if(want.exchange(new_want) == new_want)
		return;
	// The next ping carries it; make that one come soon
	ping_now = true;
}

void Client::SetController(ControllerKind kind)
{
	if(controller.exchange(static_cast<uint8_t>(kind)) != static_cast<uint8_t>(kind))
		ping_now = true;
}

void Client::SetBattery(uint8_t level)
{
	if(battery.exchange(level) != level)
		ping_now = true;
}

void Client::SetMedia(uint8_t new_media)
{
	new_media &= kMediaOwnMask;
	if(media.exchange(new_media) != new_media)
		ping_now = true;
}

void Client::SetTwitch(const std::string &login)
{
	const std::string value = ValidTwitchLogin(login) ? login : std::string();
	std::lock_guard<std::mutex> lock(twitch_mutex);
	if(twitch != value)
	{
		twitch = value;
		ping_now = true;
	}
}

void Client::SendVoice(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxVoiceFrameSize || !connected || lost)
		return;
	std::vector<uint8_t> payload;
	payload.reserve(size + 4);
	ByteWriter w(payload);
	w.U32(++voice_seq);
	w.Bytes(data, size);
	Send(PacketType::VoiceUp, payload);
}

// ------------------------------------------------------------------ chat

static const uint32_t kChatResendMs = 400;
/** A request to hand control on goes out again after this long, a few times. */
static const uint32_t kControlResendMs = 120;
static const uint32_t kChatGiveUpMs = 20000;
static const size_t kChatSeenSize = 256;
static const size_t kMaxChatImages = 24;

bool Client::SendEmote(const std::string &pack, uint8_t index, const std::string &proof)
{
	if(!connected || lost || !ValidEmotePack(pack) || index >= kEmotesPerPack)
		return false;
	const uint64_t now_ms = NowMs();
	EmoteUp up;
	std::vector<uint8_t> payload;
	{
		std::lock_guard<std::mutex> lock(emote_mutex);
		if(emote_sent && now_ms - emote_ms < kEmoteGapMs)
			return false;
		if(!emote_sent)
			RandomBytes(reinterpret_cast<uint8_t *>(&emote_id), sizeof(emote_id));
		emote_sent = true;
		emote_ms = now_ms;
		up.id = ++emote_id;
		up.pack = pack;
		up.index = index;
		// A pack we own, signed for this session (a supporter needs none: the host knows it from our Hello)
		if(pack != kFreeEmotePack && !proof.empty() && config.has_installation_key
			&& SignWithInstallation(config.installation_key, EmoteChallenge(welcome.guest_nonce, pack), up.sig))
			up.proof = proof;
		ByteWriter w(payload);
		WriteEmoteUp(w, up);
		emote_repeats.push_back({ now_ms + kEmoteRepeatMs, PacketType::EmoteUp, payload });
		while(emote_repeats.size() > 8)
			emote_repeats.erase(emote_repeats.begin());
	}
	Send(PacketType::EmoteUp, payload);
	// Ours shows at once; when the host passes it back it is not new any more
	Emote e;
	e.slot = welcome.slot;
	e.id = up.id;
	e.pack = pack;
	e.index = index;
	EmoteIsNew(e.slot, e.id, now_ms);
	if(callbacks.on_emote)
		callbacks.on_emote(e);
	return true;
}

void Client::RepeatEmotes(uint64_t now_ms)
{
	std::vector<RepeatedNews> due;
	{
		std::lock_guard<std::mutex> lock(emote_mutex);
		for(auto it = emote_repeats.begin(); it != emote_repeats.end();)
		{
			if(now_ms >= it->at_ms)
			{
				due.push_back(std::move(*it));
				it = emote_repeats.erase(it);
			}
			else
				++it;
		}
	}
	for(const RepeatedNews &news : due)
		Send(news.type, news.payload);
}

void Client::TellClip(uint8_t seconds)
{
	if(!connected || lost)
		return;
	std::vector<uint8_t> payload;
	{
		std::lock_guard<std::mutex> lock(emote_mutex);
		if(!clip_id)
			RandomBytes(reinterpret_cast<uint8_t *>(&clip_id), sizeof(clip_id));
		ClipNews news;
		news.id = ++clip_id;
		news.seconds = seconds;
		// The host tells everybody, us too: our own is no news to us
		clips_seen[welcome.slot] = news.id;
		ByteWriter w(payload);
		WriteClipUp(w, news);
		emote_repeats.push_back({ NowMs() + kEmoteRepeatMs, PacketType::ClipUp, payload });
	}
	Send(PacketType::ClipUp, payload);
}

bool Client::EmoteIsNew(uint8_t slot, uint16_t id, uint64_t now_ms)
{
	std::lock_guard<std::mutex> lock(emote_mutex);
	// Long enough for both copies; a player who comes back starts counting elsewhere
	while(!emotes_seen.empty() && now_ms - emotes_seen.front().ms > 10000)
		emotes_seen.pop_front();
	for(const SeenEmote &seen : emotes_seen)
	{
		if(seen.slot == slot && seen.id == id)
			return false;
	}
	emotes_seen.push_back({ slot, id, now_ms });
	while(emotes_seen.size() > 64)
		emotes_seen.pop_front();
	return true;
}

uint32_t Client::SendChat(const std::string &text, const ChatEmbed &embed, const std::vector<uint8_t> &image, uint32_t reply)
{
	if(!connected || lost)
		return 0;
	ChatMessage m;
	m.text = TruncateUtf8(text, kMaxChatText);
	m.embed = embed;
	m.reply = reply;
	if(m.text.empty() && !m.embed.Valid())
		return 0;
	m.embed.image = BlobRef();
	if(m.embed.Valid() && !image.empty() && image.size() <= kMaxChatImageSize)
	{
		// The host asks us for it, see HandlePacket
		std::lock_guard<std::mutex> lock(blob_mutex);
		m.embed.image = chat_blobs.Put(image);
		if(m.embed.image.Valid())
		{
			chat_blob_order.push_back(m.embed.image.hash);
			while(chat_blob_order.size() > kMaxChatImages)
			{
				chat_blobs.Forget(chat_blob_order.front());
				chat_blob_order.pop_front();
			}
		}
	}
	PendingChat pending;
	uint32_t id;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		id = ++chat_up_seq;
		m.seq = id;
		ByteWriter w(pending.payload);
		WriteChatMessage(w, m);
		pending.first_ms = pending.last_ms = NowMs();
		chat_out[id] = pending;
	}
	Send(PacketType::ChatUp, pending.payload);
	return id;
}

BlobData Client::ChatImage(const BlobHash &hash)
{
	std::lock_guard<std::mutex> lock(blob_mutex);
	return chat_blobs.Get(hash);
}

void Client::SetChatRead(uint32_t seq)
{
	if(!connected || lost || seq == 0)
		return;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		if(seq <= read_wanted)
			return;
		read_wanted = seq;
		read_sent_ms = read_first_ms = NowMs();
	}
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(seq);
	Send(PacketType::ChatSeen, payload);
}

void Client::React(uint32_t seq, const std::string &emoji, bool on)
{
	if(!connected || lost || seq == 0 || !ValidReaction(emoji))
		return;
	PendingReaction p;
	p.reaction.seq = seq;
	p.reaction.on = on;
	p.reaction.emoji = emoji;
	p.first_ms = p.last_ms = NowMs();
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		// The newest wish for that reaction is the one that counts
		reactions_out.erase(std::remove_if(reactions_out.begin(), reactions_out.end(),
			[&](const PendingReaction &o) { return o.reaction.seq == seq && o.reaction.emoji == emoji; }), reactions_out.end());
		reactions_out.push_back(p);
	}
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteChatReaction(w, p.reaction);
	Send(PacketType::ChatReactUp, payload);
}

void Client::DeleteChat(uint32_t seq)
{
	if(!connected || lost || seq == 0)
		return;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		if(marks.deleted.count(seq))
			return;
		PendingDelete p;
		p.seq = seq;
		p.first_ms = p.last_ms = NowMs();
		deletes_out.erase(std::remove_if(deletes_out.begin(), deletes_out.end(), [seq](const PendingDelete &o) { return o.seq == seq; }),
			deletes_out.end());
		deletes_out.push_back(p);
	}
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(seq);
	Send(PacketType::ChatDeleteUp, payload);
}

void Client::PassControl(uint8_t slot)
{
	SendControl(ControlAction::PassTo, slot);
}

void Client::EndTurn()
{
	SendControl(ControlAction::EndTurn, 0);
}

void Client::SendControl(ControlAction action, uint8_t slot)
{
	if(!connected || lost)
		return;
	std::vector<uint8_t> payload;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		control_out.seq++;
		control_out.action = action;
		control_out.slot = slot;
		control_sends_left = 3;
		control_sent_ms = NowMs();
		ByteWriter w(payload);
		WriteControlRequest(w, control_out);
	}
	Send(PacketType::ControlUp, payload);
}

ChatMarks Client::GetChatMarks()
{
	std::lock_guard<std::mutex> lock(chat_mutex);
	return marks;
}

void Client::ResendMarks(uint64_t now_ms)
{
	std::vector<std::vector<uint8_t>> reactions;
	std::vector<uint32_t> deletes;
	uint32_t read = 0;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		// Deleting, until the host's mark shows it (or given up like a message)
		for(auto it = deletes_out.begin(); it != deletes_out.end();)
		{
			if(ElapsedMs(now_ms, it->first_ms) > kChatGiveUpMs)
			{
				it = deletes_out.erase(it);
				continue;
			}
			if(ElapsedMs(now_ms, it->last_ms) >= kChatResendMs)
			{
				it->last_ms = now_ms;
				deletes.push_back(it->seq);
			}
			++it;
		}
		for(auto it = reactions_out.begin(); it != reactions_out.end();)
		{
			if(ElapsedMs(now_ms, it->first_ms) > kChatGiveUpMs)
			{
				it = reactions_out.erase(it);
				continue;
			}
			if(ElapsedMs(now_ms, it->last_ms) >= kChatResendMs)
			{
				it->last_ms = now_ms;
				std::vector<uint8_t> payload;
				ByteWriter w(payload);
				WriteChatReaction(w, it->reaction);
				reactions.push_back(payload);
			}
			++it;
		}
		// Our read mark, until the host's marks show it (a host without read marks never does:
		// given up like a message, and told again with the next one read)
		const auto at = marks.read.find(welcome.slot);
		const bool shown = at != marks.read.end() && at->second >= read_wanted;
		if(read_wanted && !shown && ElapsedMs(now_ms, read_first_ms) <= kChatGiveUpMs
			&& ElapsedMs(now_ms, read_sent_ms) >= kChatResendMs * 3)
		{
			read_sent_ms = now_ms;
			read = read_wanted;
		}
	}
	std::vector<uint8_t> control;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		// Handing control on, a few times: the host acts on it once
		if(control_sends_left > 0 && ElapsedMs(now_ms, control_sent_ms) >= kControlResendMs)
		{
			control_sends_left--;
			control_sent_ms = now_ms;
			ByteWriter w(control);
			WriteControlRequest(w, control_out);
		}
	}
	if(!control.empty())
		Send(PacketType::ControlUp, control);
	for(const auto &payload : reactions)
		Send(PacketType::ChatReactUp, payload);
	for(uint32_t seq : deletes)
	{
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U32(seq);
		Send(PacketType::ChatDeleteUp, payload);
	}
	if(read)
	{
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U32(read);
		Send(PacketType::ChatSeen, payload);
	}
}

void Client::ResendChats(uint64_t now_ms)
{
	if(now_ms - last_chat_resend_ms < kChatResendMs / 4)
		return;
	last_chat_resend_ms = now_ms;
	std::vector<std::vector<uint8_t>> due;
	{
		std::lock_guard<std::mutex> lock(chat_mutex);
		for(auto it = chat_out.begin(); it != chat_out.end();)
		{
			// first_ms is from the thread that wrote the message and can be newer than now_ms
			if(ElapsedMs(now_ms, it->second.first_ms) > kChatGiveUpMs)
			{
				it = chat_out.erase(it);
				continue;
			}
			if(ElapsedMs(now_ms, it->second.last_ms) >= kChatResendMs)
			{
				it->second.last_ms = now_ms;
				due.push_back(it->second.payload);
			}
			++it;
		}
	}
	for(const auto &payload : due)
		Send(PacketType::ChatUp, payload);
	ResendMarks(now_ms);
}

void Client::SendCamFrame(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxCamFrameSize || !connected || lost)
		return;
	uint32_t seq = ++cam_seq;
	uint32_t count = CamFragmentCount(size);
	std::vector<uint8_t> fragment;
	for(uint32_t i = 0; i < count; i++)
	{
		if(!BuildCamFragment(seq, data, size, i, fragment))
			return;
		Send(PacketType::CamUp, fragment);
	}
}

void Client::SendPing(uint64_t now_ms)
{
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(++ping_id);
	w.U64(NowUs());
	w.U8(want);
	uint32_t rtt = rtt_ms;
	w.U16(static_cast<uint16_t>(rtt > 0xffff ? 0xffff : rtt));
	w.U8(controller);
	w.U8(media);
	w.U8(battery);
	{
		std::lock_guard<std::mutex> lock(twitch_mutex);
		w.Str8(twitch);
	}
	// How much of the picture gets lost on the way (kAbilityVideoParity): hosts before 0.8.3 stop
	// reading before it, newer ones send parity for it
	w.U16(assembler.LossPermille());
	Send(PacketType::Ping, payload);
	(void)now_ms;
}

void Client::SetPicture(const PictureRequest &request)
{
	std::lock_guard<std::mutex> lock(picture_mutex);
	if(request.choice == picture_request.choice && request.flags == picture_request.flags)
		return;
	picture_request = request;
	picture_due = true;
	picture_up_ms = 0;
}

PictureRequest Client::PictureWanted()
{
	std::lock_guard<std::mutex> lock(picture_mutex);
	return picture_request;
}

bool Client::Picture(PictureState &out)
{
	std::lock_guard<std::mutex> lock(picture_mutex);
	out = picture;
	return have_picture;
}

void Client::SendPicture(uint64_t now_ms)
{
	std::vector<uint8_t> payload;
	{
		std::lock_guard<std::mutex> lock(picture_mutex);
		// Until the host has it, often; after that now and then, so that a lost change still arrives
		const uint32_t interval = picture_due ? kPictureUpIntervalMs : kPictureUpRefreshMs;
		if(picture_up_ms && now_ms - picture_up_ms < interval)
			return;
		picture_up_ms = now_ms;
		ByteWriter w(payload);
		WritePictureRequest(w, picture_request);
	}
	Send(PacketType::PictureUp, payload);
}

BlobData Client::Avatar(const BlobHash &hash)
{
	std::lock_guard<std::mutex> lock(blob_mutex);
	return blobs.Get(hash);
}

ClientStats Client::Stats()
{
	std::lock_guard<std::mutex> lock(stats_mutex);
	ClientStats s = stats;
	s.rtt_ms = rtt_ms;
	return s;
}

void Client::ThreadMain()
{
	uint8_t buf[2048];
	last_rx_ms = NowMs();
	applied_want = want;
	while(!stop_requested && !lost)
	{
		Address from;
		int n = socket->RecvFrom(buf, sizeof(buf), from, 2);
		uint64_t now = NowMs();
		// At the limit nothing more is read, as in Host: whatever was read is handled
		for(int drained = 0; n > 0 && !lost;)
		{
			HandlePacket(buf, static_cast<size_t>(n), from, now);
			if(++drained >= 256)
				break;
			n = socket->RecvFrom(buf, sizeof(buf), from, 0);
		}
		if(lost)
			break;
		Tick(now);
		if(n < 0)
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
}

void Client::HandOutFrames()
{
	AssembledFrame frame;
	while(assembler.PopReady(frame))
	{
		if(!have_video_config)
		{
			// Cannot decode without parameter sets; they come with the next key frame
			assembler.Reset();
			break;
		}
		if(frame.key)
		{
			keyframe_wanted = false;
			if(!missing_config_id)
				keyframe_asks = 0;
		}
		NoteFrameArrived(frame, NowUs());
		if(callbacks.on_video_frame)
			callbacks.on_video_frame(frame);
	}
}

void Client::NoteFrameArrived(const AssembledFrame &frame, uint64_t now_us)
{
	report_frames++;
	if(have_last_frame && now_us >= last_frame_us)
	{
		const uint64_t gap_us = now_us - last_frame_us;
		report_time_sum_us += gap_us;
		report_time_count++;
		// The newest ones, where more arrive than a report carries
		if(report_times.size() >= kMaxReportFrameTimes)
			report_times.erase(report_times.begin());
		report_times.push_back(FrameTimeStep(gap_us));
		// RFC 3550's interarrival jitter on the capture times (the host's clock, which wraps): how
		// much later or sooner this one came than the time between their captures says
		const int32_t captured_ms = static_cast<int32_t>(frame.capture_ms - last_frame_capture_ms);
		const double d = std::fabs(gap_us / 1000.0 - captured_ms);
		// A jump of seconds is a pause of the picture (a menu, another picture), no jitter
		if(d < 1000.0)
			jitter_ms += (d - jitter_ms) / 16.0;
	}
	have_last_frame = true;
	last_frame_us = now_us;
	last_frame_capture_ms = frame.capture_ms;
}

void Client::SetShownStats(double shown_fps, double decode_ms, int64_t frames_dropped)
{
	shown_fps_x100 = shown_fps >= 0 && shown_fps < 1e6 ? static_cast<int32_t>(shown_fps * 100.0 + 0.5) : -1;
	decode_x100 = decode_ms >= 0 && decode_ms < 1e6 ? static_cast<int32_t>(decode_ms * 100.0 + 0.5) : -1;
	shown_dropped = frames_dropped;
}

bool Client::LastStatsReport(StatsReport &out)
{
	std::lock_guard<std::mutex> lock(stats_mutex);
	if(have_report)
		out = last_report;
	return have_report;
}

void Client::SendStats(uint64_t now_ms)
{
	uint64_t bytes = 0;
	uint64_t lost = 0;
	{
		std::lock_guard<std::mutex> lock(stats_mutex);
		bytes = stats.bytes_received;
		lost = stats.video.frames_dropped;
	}
	if(report_ms == 0 || now_ms < report_ms)
	{
		// The first second starts now
		report_ms = now_ms;
		report_bytes = bytes;
		report_frames = 0;
		report_time_sum_us = 0;
		report_time_count = 0;
		report_times.clear();
		return;
	}
	const uint64_t elapsed_ms = now_ms - report_ms;
	if(elapsed_ms < kStatsIntervalMs)
		return;
	auto clamp16 = [](double v) { return static_cast<uint16_t>(v < 0 ? 0 : v > 0xfffe ? 0xfffe : v + 0.5); };
	StatsReport report;
	report.fps_x10 = clamp16(report_frames * 10000.0 / elapsed_ms);
	report.kbps = static_cast<uint32_t>(std::min<uint64_t>((bytes - report_bytes) * 8 / elapsed_ms, 0xfffffffe));
	report.loss_permille = assembler.LossPermille();
	if(report_time_count > 0)
		report.frame_time_x10 = clamp16(report_time_sum_us / 100.0 / report_time_count);
	if(have_last_frame)
		report.jitter_x10 = clamp16(jitter_ms * 10.0);
	const int32_t shown = shown_fps_x100;
	if(shown >= 0)
		report.shown_fps_x10 = clamp16(shown / 10.0);
	const int32_t decode = decode_x100;
	if(decode >= 0)
		report.decode_x10 = clamp16(decode / 10.0);
	report.frames_lost = static_cast<uint32_t>(std::min<uint64_t>(lost, 0xfffffffe));
	const int64_t dropped = shown_dropped;
	if(dropped >= 0)
		report.frames_dropped = static_cast<uint32_t>(std::min<int64_t>(dropped, 0xfffffffe));
	report.frame_times = report_times;

	report_ms = now_ms;
	report_bytes = bytes;
	report_frames = 0;
	report_time_sum_us = 0;
	report_time_count = 0;
	report_times.clear();

	if(config.abilities & kAbilityStats)
	{
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		WriteStatsReport(w, report);
		Send(PacketType::StatsUp, payload);
	}
	std::lock_guard<std::mutex> lock(stats_mutex);
	have_report = true;
	last_report = std::move(report);
}

void Client::HandlePacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms)
{
	PacketHeader header;
	if(!ParseHeader(data, size, header))
		return;
	if(header.version != kProtocolVersion || header.conn_id != welcome.conn_id)
		return;
	if(header.type == PacketType::Welcome || header.type == PacketType::Reject)
		return; // late duplicates of the handshake
	std::vector<uint8_t> payload;
	if(!OpenPacket(keys.host_to_guest, data, size, payload))
		return;
	if(!replay.Accept(header.counter))
		return;

	last_rx_ms = now_ms;
	if(from != host_addr)
	{
		// Authenticated, so this is the host on a new address
		std::lock_guard<std::mutex> lock(send_mutex);
		host_addr = from;
	}
	{
		std::lock_guard<std::mutex> lock(stats_mutex);
		stats.packets_received++;
		stats.bytes_received += size;
	}

	ByteReader r(payload.data(), payload.size());
	switch(header.type)
	{
		case PacketType::Pong: {
			r.U32();
			uint64_t sent_us = r.U64();
			if(!r.ok())
				break;
			uint64_t now_us = NowUs();
			if(now_us < sent_us)
				break;
			uint32_t sample = static_cast<uint32_t>((now_us - sent_us + 500) / 1000);
			uint32_t old = rtt_ms;
			// Up quickly, down slowly: a round trip taken for shorter than it is makes the picture
			// give up on frames whose repair is still on its way (and ask everybody's console for a
			// key frame). With pings every half second, 7/8 took about eight seconds to follow a
			// slower way; now two or three pings.
			uint32_t smoothed = !old ? sample
				: sample > old ? (old + sample * 3 + 2) / 4
				: (old * 7 + sample + 4) / 8;
			rtt_ms = smoothed;
			assembler.SetRttMs(smoothed);
			break;
		}
		case PacketType::State: {
			SessionState s;
			if(!ReadSessionState(r, s))
				break;
			const int32_t newer = have_state ? static_cast<int32_t>(s.state_seq - last_state_seq) : 1;
			// A switch to the other picture is no new state, but the state names its parameter sets
			if(newer >= 0)
				NoteConfigId(s.video_config_id, now_ms);
			if(newer <= 0)
				break;
			have_state = true;
			last_state_seq = s.state_seq;
			if(s.has_control && s.control.holder != welcome.slot)
			{
				// Handed on: nothing more to ask
				std::lock_guard<std::mutex> lock(chat_mutex);
				control_sends_left = 0;
			}
			const uint32_t cams_before = cams_on;
			cams_on = 0;
			for(const Participant &p : s.participants)
			{
				if(p.slot <= kMaxGuests && (p.media & kMediaCamera))
					cams_on |= 1u << p.slot;
			}
			// Off, or somebody else's place now: the next pictures there may start with any number
			for(size_t slot = 0; slot <= kMaxGuests; slot++)
			{
				if(((cams_before & ~cams_on) >> slot) & 1)
				{
					cam_in[slot].Reset();
					cam_rate[slot].Reset();
				}
			}
			{
				// Fetch the pictures we do not have yet
				std::lock_guard<std::mutex> lock(blob_mutex);
				for(Participant &p : s.participants)
				{
					blobs.WantPicture(p.avatar);
					// Here already as something else that is no picture: nobody draws it as one
					if(blobs.Has(p.avatar) && !blobs.HasPicture(p.avatar))
						p.avatar = BlobRef();
					if(p.look.kind == LookKind::Skin)
					{
						skin_hashes.insert(p.look.skin.hash);
						blobs.Want(p.look.skin);
					}
				}
			}
			if(callbacks.on_state)
				callbacks.on_state(s);
			break;
		}
		case PacketType::Inputs: {
			InputsSnapshot s;
			if(!ReadInputs(r, s))
				break;
			if(have_inputs && static_cast<int32_t>(s.seq - last_inputs_seq) <= 0)
				break;
			have_inputs = true;
			last_inputs_seq = s.seq;
			if(callbacks.on_inputs)
				callbacks.on_inputs(s);
			break;
		}
		case PacketType::BlobRequest: {
			// The host asks for our picture, or for the preview picture of something we wrote
			BlobHash hash;
			uint16_t index;
			if(!ReadBlobRequest(r, hash, index))
				break;
			std::vector<uint8_t> chunk;
			if(own_avatar.Valid() && hash == own_avatar.hash)
			{
				if(BuildBlobChunk(hash, config.avatar, index, chunk))
					Send(PacketType::BlobChunk, chunk);
				break;
			}
			if(own_skin.Valid() && hash == own_skin.hash)
			{
				if(BuildBlobChunk(hash, config.skin, index, chunk))
					Send(PacketType::BlobChunk, chunk);
				break;
			}
			BlobData data;
			{
				std::lock_guard<std::mutex> lock(blob_mutex);
				data = chat_blobs.Get(hash);
			}
			if(data && BuildBlobChunk(hash, *data, index, chunk))
				Send(PacketType::BlobChunk, chunk);
			break;
		}
		case PacketType::BlobChunk: {
			BlobChunkHeader chunk;
			if(!ReadBlobChunkHeader(r, chunk))
				break;
			bool complete;
			bool chat_image;
			bool skin = false;
			bool cover = false;
			bool list = false;
			bool queue = false;
			BlobRef ref;
			{
				std::lock_guard<std::mutex> lock(blob_mutex);
				chat_image = chat_blobs.Wanted(chunk.hash);
				skin = skin_hashes.count(chunk.hash) != 0;
				cover = music_cover_hashes.count(chunk.hash) != 0;
				list = music_list_wanted.Valid() && chunk.hash == music_list_wanted.hash;
				queue = queue_state_wanted.Valid() && chunk.hash == queue_state_wanted.hash;
				complete = (chat_image ? chat_blobs : blobs).OnChunk(chunk, r.cursor(), r.remaining());
				if(complete)
				{
					ref.hash = chunk.hash;
					ref.size = static_cast<uint16_t>(chunk.total_size);
					// Only what starts as a skin does passes as one
					const BlobData data = skin && !chat_image ? blobs.Get(ref.hash) : nullptr;
					if(data && (data->size() < kSkinHeaderSize || std::memcmp(data->data(), kSkinMagic, 4) != 0))
						complete = false;
				}
			}
			if(complete && chat_image && callbacks.on_chat_image)
				callbacks.on_chat_image(ref);
			else if(complete && !chat_image && skin && callbacks.on_skin)
				callbacks.on_skin(ref);
			else if(complete && !chat_image && cover)
			{
				if(callbacks.on_music_cover)
					callbacks.on_music_cover(ref);
			}
			else if(complete && !chat_image && list)
			{
				if(callbacks.on_music_list)
					callbacks.on_music_list(ref);
			}
			else if(complete && !chat_image && queue)
			{
				if(callbacks.on_queue_state)
					callbacks.on_queue_state(ref);
			}
			else if(complete && !chat_image && callbacks.on_avatar)
				callbacks.on_avatar(ref);
			break;
		}
		case PacketType::ChatMark: {
			ChatMark m;
			if(!ReadChatMark(r, m))
				break;
			// Always acknowledged: the earlier answer may have been lost
			std::vector<uint8_t> ack;
			ByteWriter w(ack);
			w.U32(m.mark);
			Send(PacketType::ChatMarkAck, ack);
			bool changed = false;
			{
				std::lock_guard<std::mutex> lock(chat_mutex);
				// A mark older than one applied for the same thing changes nothing
				const std::string key = m.kind == ChatMarkKind::Read ? "r" + std::to_string(m.slot)
					: m.kind == ChatMarkKind::Deleted ? "d" + std::to_string(m.seq)
					: "x" + std::to_string(m.slot) + ":" + std::to_string(m.seq) + ":" + m.emoji;
				uint32_t &applied = mark_applied[key];
				if(m.mark > applied)
				{
					applied = m.mark;
					changed = ApplyChatMark(marks, m);
				}
				// Our own reaction, as the host has it now as we want it: no need to send it again.
				// A mark the other way is an older wish (taking it back got lost) or a refusal over
				// the limits: sent again, until it shows or is given up
				// Deleted: no need to ask again
				if(m.kind == ChatMarkKind::Deleted)
					deletes_out.erase(std::remove_if(deletes_out.begin(), deletes_out.end(),
						[&](const PendingDelete &o) { return o.seq == m.seq; }), deletes_out.end());
				if(m.kind == ChatMarkKind::Reaction && m.slot == welcome.slot)
				{
					reactions_out.erase(std::remove_if(reactions_out.begin(), reactions_out.end(),
						[&](const PendingReaction &o) {
							return o.reaction.seq == m.seq && o.reaction.emoji == m.emoji && o.reaction.on == m.on;
						}), reactions_out.end());
				}
			}
			if(changed && callbacks.on_chat_marks)
				callbacks.on_chat_marks();
			break;
		}
		case PacketType::Chat: {
			ChatMessage m;
			if(!ReadChatMessage(r, m))
				break;
			// Always acknowledged: the earlier answer may have been lost
			std::vector<uint8_t> ack;
			ByteWriter w(ack);
			w.U32(m.seq);
			Send(PacketType::ChatAck, ack);
			if(std::find(chat_seen.begin(), chat_seen.end(), m.seq) != chat_seen.end())
				break;
			chat_seen.push_back(m.seq);
			if(chat_seen.size() > kChatSeenSize)
				chat_seen.pop_front();
			if(m.embed.image.Valid())
			{
				std::lock_guard<std::mutex> lock(blob_mutex);
				if(!chat_blobs.Has(m.embed.image))
				{
					chat_blobs.WantPicture(m.embed.image);
					chat_blob_order.push_back(m.embed.image.hash);
					while(chat_blob_order.size() > kMaxChatImages)
					{
						chat_blobs.Forget(chat_blob_order.front());
						chat_blob_order.pop_front();
					}
				}
			}
			if(callbacks.on_chat)
				callbacks.on_chat(m);
			break;
		}
		case PacketType::ChatUpAck: {
			uint32_t id = r.U32();
			if(!r.ok())
				break;
			std::lock_guard<std::mutex> lock(chat_mutex);
			chat_out.erase(id);
			break;
		}
		case PacketType::VideoConfig: {
			uint16_t id = r.U16();
			if(!r.ok() || id == 0 || r.remaining() == 0)
				break;
			if(have_video_config && id == video_config_id)
				break;
			const bool other_step = have_video_config && ConfigStep(id) != ConfigStep(video_config_id);
			have_video_config = true;
			video_config_id = id;
			missing_config_id = 0;
			{
				std::lock_guard<std::mutex> lock(picture_mutex);
				// Frames encoded against the old parameter sets are of no use any more. Switched to
				// another picture: its key frame comes right behind, nobody needs to ask for one.
				if(have_picture && other_step)
					assembler.ResetForKeyOnItsWay(now_ms);
				else
					assembler.Reset();
				// A host that has pictures numbers each one apart: what still comes of the other is dropped
				if(have_picture)
					assembler.SetStep(static_cast<int>(ConfigStep(id)));
			}
			if(callbacks.on_video_config)
				callbacks.on_video_config(r.cursor(), r.remaining());
			break;
		}
		case PacketType::Video: {
			if(!(want & kWantVideo))
				break;
			VideoFragmentHeader h;
			if(!ReadVideoFragmentHeader(r, h))
				break;
			if(!assembler.OnFragment(h, r.cursor(), r.remaining(), now_ms))
				break;
			HandOutFrames();
			break;
		}
		case PacketType::VideoParity: {
			if(!(want & kWantVideo))
				break;
			VideoFragmentHeader h;
			if(!ReadVideoFragmentHeader(r, h))
				break;
			const uint16_t groups = r.U16();
			if(!r.ok() || !assembler.OnParity(h, groups, r.cursor(), r.remaining(), now_ms))
				break;
			HandOutFrames();
			break;
		}
		case PacketType::Audio: {
			uint32_t seq = r.U32();
			if(!r.ok() || r.remaining() == 0)
				break;
			if(have_audio && static_cast<int32_t>(seq - last_audio_seq) <= 0)
				break; // late or duplicate: playing it now would only add a glitch
			have_audio = true;
			last_audio_seq = seq;
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				stats.audio_frames++;
			}
			if(callbacks.on_audio && (want & kWantAudio))
				callbacks.on_audio(r.cursor(), r.remaining());
			break;
		}
		case PacketType::MusicNow: {
			MusicNow m;
			if(!ReadMusicNow(r, m))
				break;
			if(m.cover.Valid())
			{
				{
					std::lock_guard<std::mutex> lock(blob_mutex);
					if(!blobs.Has(m.cover) && music_cover_hashes.count(m.cover.hash) == 0)
					{
						// One cover at a time: the one before is the app's to keep, not ours
						for(const BlobHash &old : music_cover_hashes)
							blobs.Forget(old);
						music_cover_hashes.clear();
						music_cover_hashes.insert(m.cover.hash);
						blobs.WantPicture(m.cover);
					}
					else if(blobs.Has(m.cover) && !blobs.HasPicture(m.cover))
						m.cover = BlobRef();
				}
			}
			// The host's list: fetched once each time it changes
			if(m.list.Valid())
			{
				std::lock_guard<std::mutex> lock(blob_mutex);
				if(!(m.list.hash == music_list_wanted.hash && m.list.size == music_list_wanted.size))
				{
					if(music_list_wanted.Valid())
						blobs.Forget(music_list_wanted.hash);
					music_list_wanted = m.list;
					if(!blobs.Has(m.list))
						blobs.Want(m.list);
				}
			}
			if(callbacks.on_music_now)
				callbacks.on_music_now(m);
			break;
		}
		case PacketType::QueueNow: {
			QueueNow q;
			if(!ReadQueueNow(r, q))
				break;
			// Its state: fetched once each time it changes (the one before is forgotten)
			bool have = false;
			if(q.state.Valid())
			{
				std::lock_guard<std::mutex> lock(blob_mutex);
				if(!(q.state.hash == queue_state_wanted.hash && q.state.size == queue_state_wanted.size))
				{
					if(queue_state_wanted.Valid())
						blobs.Forget(queue_state_wanted.hash);
					queue_state_wanted = q.state;
					if(!blobs.Has(q.state))
						blobs.Want(q.state);
					else
						have = true;
				}
			}
			if(callbacks.on_queue_now)
				callbacks.on_queue_now(q);
			if(have && callbacks.on_queue_state)
				callbacks.on_queue_state(q.state);
			break;
		}
		case PacketType::Music: {
			uint32_t seq = r.U32();
			if(!r.ok() || r.remaining() == 0)
				break;
			if(have_music && static_cast<int32_t>(seq - last_music_seq) <= 0)
				break; // late or duplicate
			have_music = true;
			last_music_seq = seq;
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				stats.music_frames++;
			}
			if(callbacks.on_music && (want & kWantMusic))
				callbacks.on_music(r.cursor(), r.remaining());
			break;
		}
		case PacketType::Haptics: {
			uint32_t seq = r.U32();
			if(!r.ok() || r.remaining() == 0)
				break;
			if(have_haptics && static_cast<int32_t>(seq - last_haptics_seq) <= 0)
				break;
			have_haptics = true;
			last_haptics_seq = seq;
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				stats.haptics_frames++;
			}
			if(callbacks.on_haptics && (want & kWantHaptics))
				callbacks.on_haptics(r.cursor(), r.remaining());
			break;
		}
		case PacketType::Voice: {
			uint8_t slot = r.U8();
			uint32_t seq = r.U32();
			if(!r.ok() || slot > kMaxGuests || r.remaining() == 0 || r.remaining() > kMaxVoiceFrameSize)
				break;
			if(!(want & kWantVoice) || !voice_in[slot].Accept(seq, now_ms))
				break;
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				stats.voice_frames++;
			}
			if(callbacks.on_voice)
				callbacks.on_voice(slot, r.cursor(), r.remaining());
			break;
		}
		case PacketType::Cam: {
			uint8_t slot = r.U8();
			CamFragmentHeader h;
			if(!r.ok() || slot > kMaxGuests || !ReadCamFragmentHeader(r, h))
				break;
			// Only of players whose webcam is on, and a few pictures a second of each
			if(!(want & kWantCams) || !((cams_on >> slot) & 1) || !cam_rate[slot].Accept(h.frame_seq, now_ms))
				break;
			if(!cam_in[slot].OnFragment(h, r.cursor(), r.remaining(), now_ms))
				break;
			if(!IsSaneImage(cam_in[slot].Frame().data(), cam_in[slot].Frame().size(), kMaxCamSide))
				break;
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				stats.cam_frames++;
			}
			if(callbacks.on_cam_frame)
				callbacks.on_cam_frame(slot, cam_in[slot].Frame());
			break;
		}
		case PacketType::Picture: {
			PictureState state;
			if(!ReadPictureState(r, state))
				break;
			bool changed;
			{
				std::lock_guard<std::mutex> lock(picture_mutex);
				changed = !have_picture || state != picture;
				if(!have_picture && have_video_config)
					assembler.SetStep(static_cast<int>(ConfigStep(video_config_id)));
				have_picture = true;
				picture = state;
				if(state.choice == picture_request.choice)
					picture_due = false;
			}
			if(changed && callbacks.on_picture)
				callbacks.on_picture(state);
			break;
		}
		case PacketType::Emote: {
			// Somebody's emote (it comes twice): each once
			Emote e;
			if(!ReadEmote(r, e) || !EmoteIsNew(e.slot, e.id, now_ms))
				break;
			if(callbacks.on_emote)
				callbacks.on_emote(e);
			break;
		}
		case PacketType::Clip: {
			// Somebody saved a clip (it comes twice): each once
			ClipNews news;
			if(!ReadClipNews(r, news))
				break;
			{
				std::lock_guard<std::mutex> lock(emote_mutex);
				const auto last = clips_seen.find(news.slot);
				if(last != clips_seen.end() && last->second == news.id)
					break;
				clips_seen[news.slot] = news.id;
			}
			if(callbacks.on_clip)
				callbacks.on_clip(news);
			break;
		}
		case PacketType::NewKey: {
			NewKey k;
			if(!ReadNewKey(r, k))
				break;
			// Of a host that showed who it is, a new invite counts only if it says so itself, and it has to
			// name its host again
			if(host_check != HostCheck::NotPossible && !(k.number == new_key_number && k.secret == config.invite.secret)
				&& (k.number <= new_key_number || !ProvableSecret(k.secret)
					|| !CheckNewKeyProof(payload, joined_host, joined_secret, k.secret, k.number, welcome.guest_nonce)))
				break;
			// Always acknowledged: the earlier answer may have been lost
			std::vector<uint8_t> ack;
			ByteWriter w(ack);
			w.U32(k.number);
			Send(PacketType::NewKeyAck, ack);
			if(k.number <= new_key_number)
				break; // the same again, or an older one that comes late
			new_key_number = k.number;
			// This connection goes on with the keys it has
			config.invite.secret = k.secret;
			if(callbacks.on_new_invite)
				callbacks.on_new_invite(config.invite);
			break;
		}
		case PacketType::FriendAsk: {
			// The host asks whether we are its friend (it lets its friends control its computer).
			// Worked on once a second at most; the same ask again gets the same answer.
			if(!config.has_friends_identity || config.friends.empty() || now_ms < friend_answer_next_ms)
				break;
			if(payload != friend_ask_seen)
			{
				friend_ask_seen = payload;
				friend_proof.clear();
				friends::Bytes proof;
				if(friends::AnswerFriendAsk(config.friends_identity, config.friends, welcome.guest_nonce, payload, proof))
					friend_proof = proof;
				friend_answer_next_ms = now_ms + 1000;
			}
			else
				friend_answer_next_ms = now_ms + 500;
			if(!friend_proof.empty())
				Send(PacketType::FriendProof, friend_proof);
			break;
		}
		case PacketType::Bye: {
			uint8_t reason = r.U8();
			lost = true;
			if(callbacks.on_disconnected)
			{
				DisconnectReason why = DisconnectReason::HostEnded;
				if(reason == static_cast<uint8_t>(ByeReason::Kicked))
					why = DisconnectReason::Kicked;
				else if(reason == static_cast<uint8_t>(ByeReason::Reconnecting))
					why = DisconnectReason::HostReconnecting;
				else if(reason == static_cast<uint8_t>(ByeReason::TurnOver))
					why = DisconnectReason::TurnOver;
				callbacks.on_disconnected(why);
			}
			break;
		}
		default:
			break;
	}
}

void Client::Tick(uint64_t now_ms)
{
	if(now_ms - last_rx_ms > config.host_timeout_ms)
	{
		lost = true;
		if(callbacks.on_disconnected)
			callbacks.on_disconnected(DisconnectReason::Timeout);
		return;
	}

	uint8_t current_want = want;
	if((current_want & kWantVideo) && !(applied_want & kWantVideo))
	{
		assembler.Reset(); // video was off: what we knew about the stream is outdated
		have_last_frame = false;
		report_ms = 0;
	}
	applied_want = current_want;

	uint32_t ping_interval = pings_sent < kFastPings ? kFastPingIntervalMs : kPingIntervalMs;
	if(ping_now.exchange(false) || last_ping_ms == 0 || now_ms - last_ping_ms >= ping_interval)
	{
		last_ping_ms = now_ms;
		pings_sent++;
		SendPing(now_ms);
	}

	{
		std::lock_guard<std::mutex> lock(input_mutex);
		if(input_burst > 0)
		{
			if(now_ms - last_input_send_ms >= kInputBurstSpacingMs)
			{
				input_burst--;
				SendInput(now_ms);
			}
		}
		else if(now_ms - last_input_send_ms >= kInputRefreshMs)
			SendInput(now_ms);
		if(key_mouse_used)
		{
			if(key_mouse_burst > 0)
			{
				if(now_ms - last_key_mouse_send_ms >= kInputBurstSpacingMs)
				{
					key_mouse_burst--;
					SendKeyMouse(now_ms);
				}
			}
			else if(now_ms - last_key_mouse_send_ms >= kInputRefreshMs)
				SendKeyMouse(now_ms);
		}
	}

	ResendChats(now_ms);
	RepeatEmotes(now_ms);
	SendPicture(now_ms);

	if(now_ms - last_blob_poll_ms >= 50)
	{
		last_blob_poll_ms = now_ms;
		std::vector<BlobStore::Request> requests;
		{
			std::lock_guard<std::mutex> lock(blob_mutex);
			blobs.Poll(now_ms, requests);
			std::vector<BlobStore::Request> more;
			chat_blobs.Poll(now_ms, more, 4);
			requests.insert(requests.end(), more.begin(), more.end());
		}
		for(const BlobStore::Request &request : requests)
		{
			std::vector<uint8_t> payload;
			ByteWriter w(payload);
			WriteBlobRequest(w, request.hash, request.index);
			Send(PacketType::BlobRequest, payload);
		}
	}

	if(current_want & kWantVideo)
	{
		std::vector<NackEntry> nacks;
		bool need_keyframe = false;
		assembler.Poll(now_ms, nacks, need_keyframe);
		size_t first = 0;
		while(first < nacks.size())
		{
			std::vector<uint8_t> payload;
			ByteWriter w(payload);
			size_t written = WriteNack(w, nacks, first, kMaxPayload);
			if(!written)
				break;
			first += written;
			Send(PacketType::Nack, payload);
		}
		// The assembler asks as long as it waits for one itself
		if(!need_keyframe && !assembler.WaitingForKey())
			need_keyframe = KeyframeDue(now_ms);
		if(need_keyframe)
		{
			keyframe_asks++;
			keyframe_asked_ms = now_ms;
			Send(PacketType::KeyframeRequest, std::vector<uint8_t>());
		}
		{
			std::lock_guard<std::mutex> lock(stats_mutex);
			stats.video = assembler.GetStats();
		}
		SendStats(now_ms);
	}
}

} // namespace coplay
