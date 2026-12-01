// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The app's session with a game computer (gamecomputer.h): the picture and the sound in, the
// players' controllers out.

#include <coplay/gamecomputer.h>

#include <algorithm>
#include <cstring>
#include <map>

namespace coplay {

namespace {

/** The players' controllers go out at least this often, also when nothing changes. */
constexpr uint64_t kPadsRefreshMs = 100;
constexpr uint64_t kPingIntervalMs = 1000;
/** A list of games not whole after this long is asked for again, a few times. */
constexpr uint64_t kGamesRetryMs = 1500;
constexpr int kGamesTries = 3;

} // namespace

struct GameComputerClient::Private
{
	GameComputerClientConfig config;
	UdpSocket socket;
	std::atomic<bool> cancel{false};
	std::atomic<bool> running{false};
	/** The Welcome has arrived: a Bye is owed when it stops. */
	std::atomic<bool> connected{false};
	std::thread thread;
	GcWelcome welcome;
	SessionKeys keys;
	ReplayWindow replay;
	GameComputerClientCallbacks callbacks;

	std::mutex mutex;
	uint64_t send_counter = 0; // with mutex
	std::vector<PadState> pads; // with mutex
	std::vector<uint8_t> pad_kinds; // with mutex
	/** What the game computer can do (GcStatus::features), from its Welcome and every status. */
	std::atomic<uint32_t> features{0};
	/** Power and Launch: the last request's number (with mutex). */
	uint32_t request_seq = 0;
	/** Feedback older than what was applied is skipped (network thread). */
	uint32_t last_feedback_seq = 0;
	/** Answers come twice: the request each answered last (network thread). */
	uint32_t power_answered = 0;
	uint32_t launch_answered = 0;
	// The list of games asked for, as its pieces come (with mutex)
	uint32_t games_request = 0;
	bool games_wanted = false;
	int games_tries = 0;
	uint64_t games_asked_ms = 0;
	size_t games_total = 0;
	std::map<uint16_t, std::vector<GcGame>> games_pieces;
	uint32_t pads_seq = 0; // with mutex
	uint32_t desktop_seq = 0; // with mutex
	bool pads_dirty = false; // with mutex
	bool keyframe_wanted = false; // with mutex
	std::atomic<uint32_t> rtt_ms{0};
	FrameAssembler assembler;
	FrameAssembler::Stats video_stats; // with mutex

	bool Send(GcPacket type, const std::vector<uint8_t> &payload)
	{
		std::vector<uint8_t> out;
		uint64_t counter;
		{
			std::lock_guard<std::mutex> lock(mutex);
			counter = ++send_counter;
		}
		if(!SealPacket(keys.guest_to_host, static_cast<PacketType>(type), welcome.conn_id, counter, payload.data(),
				payload.size(), out))
			return false;
		return socket.SendTo(out.data(), out.size(), config.address);
	}

	void SendPads()
	{
		std::vector<uint8_t> payload;
		{
			std::lock_guard<std::mutex> lock(mutex);
			ByteWriter w(payload);
			w.U32(++pads_seq);
			const size_t count = std::min(pads.size(), kGameComputerMaxPads);
			w.U8(static_cast<uint8_t>(count));
			for(size_t i = 0; i < count; i++)
				WritePadState(w, pads[i]);
			// Which controller each player holds, where the game computer plugs in the same kind
			if((features & kGcFeaturePadPlayStation) && !pad_kinds.empty())
			{
				w.U8(static_cast<uint8_t>(count));
				for(size_t i = 0; i < count; i++)
					w.U8(i < pad_kinds.size() ? pad_kinds[i] : kGcPadXbox360);
			}
			pads_dirty = false;
		}
		Send(GcPacket::Pads, payload);
	}

	/**
	 * A request of Power or Launch, three times: one is enough, the game computer does it once.
	 * `id` 0: the next number.
	 */
	void SendRequest(GcPacket type, uint8_t what, uint32_t appid, uint32_t id = 0)
	{
		if(id == 0)
		{
			std::lock_guard<std::mutex> lock(mutex);
			id = ++request_seq;
		}
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U32(id);
		w.U8(what);
		if(type == GcPacket::Launch)
			w.U32(appid);
		for(int i = 0; i < 3; i++)
			Send(type, payload);
	}

	void HandleLaunch(ByteReader &r);
	void Run();
};

GameComputerClient::GameComputerClient(const GameComputerClientConfig &config) : d(new Private)
{
	d->config = config;
	d->assembler = FrameAssembler(config.assembler);
}

GameComputerClient::~GameComputerClient()
{
	Stop();
}

bool GameComputerClient::Connect(std::string *error, GcRejectReason *reject, std::function<void(uint8_t)> on_waiting)
{
	auto fail = [&](const std::string &why) {
		if(error)
			*error = why;
		return false;
	};
	if(!d->socket.OpenFor(d->config.address, error))
		return false;
	GcHello hello = d->config.hello;
	RandomBytes(hello.nonce.data(), hello.nonce.size());
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteGcHello(w, hello);
	std::vector<uint8_t> packet;
	if(!SealGcHandshake(GcPacket::Hello, d->config.app_id, DeriveGcHelloKey(d->config.pair_key), payload, packet))
		return fail("The request to play does not fit.");
	const Key welcome_key = DeriveGcWelcomeKey(d->config.pair_key);

	const uint64_t start = NowMs();
	uint64_t last_send = 0;
	bool waiting = false;
	uint8_t waiting_for = 0;
	uint8_t buf[2048];
	while(!d->cancel)
	{
		const uint64_t now = NowMs();
		const uint64_t elapsed = ElapsedMs(now, start);
		// Somebody at the game computer chooses on its screen what to share: time to walk over
		const bool choosing = waiting_for == kGcSwitchingWaitsForChoice;
		if(elapsed > (choosing ? std::max<uint64_t>(d->config.connect_timeout_ms, kGcChoiceWaitMs) : d->config.connect_timeout_ms))
			return fail(choosing ? "Nobody chose on the game computer's screen what to share." : "The game computer did not start in time.");
		if(!waiting && elapsed > d->config.first_answer_timeout_ms)
			return fail("The game computer does not answer. Is controltogether-host running there, and is this the right address?");
		// Asked again regularly: while it waits, so that it knows that we still do
		if(last_send == 0 || ElapsedMs(now, last_send) >= (waiting ? 1000u : 250u))
		{
			d->socket.SendTo(packet.data(), packet.size(), d->config.address);
			last_send = now;
		}
		Address from;
		const int n = d->socket.RecvFrom(buf, sizeof(buf), from, 20);
		if(n < 2 || !from.SameEndpoint(d->config.address))
			continue;
		const GcPacket type = static_cast<GcPacket>(buf[0]);
		if(type == GcPacket::Reject && buf[1] == kGameComputerVersion)
		{
			// In the clear, only these two (a sealed one has random bytes where our id would be)
			ByteReader r(buf + 2, static_cast<size_t>(n) - 2);
			GameComputerId id{};
			r.Bytes(id.data(), id.size());
			const auto reason = static_cast<GcRejectReason>(r.U8());
			if(r.ok() && id == d->config.app_id
				&& (reason == GcRejectReason::NotPaired || reason == GcRejectReason::Version))
			{
				if(reject)
					*reject = reason;
				return fail(reason == GcRejectReason::NotPaired
					? "The game computer does not know this app (any more): pair again."
					: "The game computer has another version of ControlTogether. Update both.");
			}
		}
		std::vector<uint8_t> plain;
		if(!OpenPacket(welcome_key, buf, static_cast<size_t>(n), plain))
			continue;
		ByteReader r(plain.data(), plain.size());
		if(type == GcPacket::Welcome)
		{
			GcWelcome welcome;
			if(!ReadGcWelcome(r, welcome) || welcome.app_nonce != hello.nonce)
				continue;
			d->welcome = welcome;
			d->features = welcome.status.features;
			d->keys = DeriveGcSessionKeys(d->config.pair_key, hello.nonce, welcome.gc_nonce);
			d->connected = true;
			return true;
		}
		HandshakeNonce echo{};
		if(r.U8() != kGameComputerVersion || !r.Bytes(echo.data(), echo.size()) || echo != hello.nonce)
			continue;
		if(type == GcPacket::Waiting)
		{
			// What it waits for: from 0.9.7 (older game computers end at the nonce)
			const uint8_t now_for = r.remaining() > 0 ? r.U8() : 0;
			if((!waiting || now_for != waiting_for) && on_waiting)
				on_waiting(now_for);
			waiting = true;
			waiting_for = now_for;
		}
		else if(type == GcPacket::Reject)
		{
			const auto reason = static_cast<GcRejectReason>(r.U8());
			const std::string text = r.Str16();
			if(reject)
				*reject = reason;
			if(reason == GcRejectReason::Busy)
				return fail(text.empty() ? "Another app plays on the game computer now."
					: "\"" + text + "\" plays on the game computer now.");
			return fail(text.empty() ? "The game computer cannot share its picture." : text);
		}
	}
	return fail("Cancelled.");
}

void GameComputerClient::CancelConnect()
{
	d->cancel = true;
}

const GcWelcome &GameComputerClient::Welcome() const
{
	return d->welcome;
}

void GameComputerClient::Start(const GameComputerClientCallbacks &callbacks)
{
	if(d->running)
		return;
	d->callbacks = callbacks;
	d->running = true;
	d->thread = std::thread([this]() { d->Run(); });
}

void GameComputerClient::Stop()
{
	// From its own thread (a callback): only stop; whoever owns it joins it later
	if(d->thread.joinable() && std::this_thread::get_id() == d->thread.get_id())
	{
		d->running = false;
		return;
	}
	d->running = false;
	if(d->thread.joinable())
		d->thread.join();
	if(d->connected.exchange(false))
	{
		// Said a few times: it is the last word
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U8(static_cast<uint8_t>(GcByeReason::Quit));
		for(int i = 0; i < 3; i++)
			d->Send(GcPacket::Bye, payload);
	}
	d->socket.Close();
}

void GameComputerClient::SetPads(const std::vector<PadState> &pads)
{
	std::vector<uint8_t> kinds;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		kinds = d->pad_kinds;
	}
	SetPads(pads, kinds);
}

void GameComputerClient::SetPads(const std::vector<PadState> &pads, const std::vector<uint8_t> &kinds)
{
	bool changed;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		changed = pads.size() != d->pads.size()
			|| !std::equal(pads.begin(), pads.end(), d->pads.begin()) || kinds != d->pad_kinds;
		d->pads = pads;
		d->pad_kinds = kinds;
		d->pads_dirty = d->pads_dirty || changed;
	}
	// At once: a button is pressed now, not with the next round of the network thread
	if(changed && d->running)
		d->SendPads();
}

void GameComputerClient::RequestKeyframe()
{
	std::lock_guard<std::mutex> lock(d->mutex);
	d->keyframe_wanted = true;
}

void GameComputerClient::SwitchMode(uint8_t mode)
{
	if(!d->running)
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U8(mode);
	// Three times: one is enough, the game computer switches once while it switches
	for(int i = 0; i < 3; i++)
		d->Send(GcPacket::ModeSwitch, payload);
}

void GameComputerClient::SetDesktop(const KeyMouseState &state, bool gone)
{
	if(!d->running)
		return;
	uint32_t seq;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		seq = ++d->desktop_seq;
	}
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(seq);
	w.U8(gone ? 1 : 0);
	KeyMouseState s = state;
	s.absolute = true;
	WriteKeyMouseState(w, s);
	// Twice: a lost key-up would leave a key held
	for(int i = 0; i < 2; i++)
		d->Send(GcPacket::Desktop, payload);
}

uint32_t GameComputerClient::Features() const
{
	return d->features;
}

bool GameComputerClient::Power(uint8_t action)
{
	if(!d->running || !(d->features & kGcFeaturePower) || action < kGcPowerSleep || action > kGcPowerShutDown)
		return false;
	d->SendRequest(GcPacket::Power, action, 0);
	return true;
}

bool GameComputerClient::ListGames()
{
	if(!d->running || !(d->features & kGcFeatureLaunch))
		return false;
	uint32_t id;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		d->games_wanted = true;
		d->games_tries = 1;
		d->games_asked_ms = NowMs();
		d->games_total = 0;
		d->games_pieces.clear();
		// Known before it goes: its answer may come before SendRequest() returns
		id = d->games_request = ++d->request_seq;
	}
	d->SendRequest(GcPacket::Launch, kGcLaunchList, 0, id);
	return true;
}

bool GameComputerClient::Launch(uint8_t op, uint32_t appid)
{
	if(!d->running || !(d->features & kGcFeatureLaunch) || (op != kGcLaunchBigPicture && op != kGcLaunchGame)
		|| (op == kGcLaunchGame && appid == 0))
		return false;
	d->SendRequest(GcPacket::Launch, op, op == kGcLaunchGame ? appid : 0);
	return true;
}

void GameComputerClient::Private::HandleLaunch(ByteReader &r)
{
	const uint32_t id = r.U32();
	const uint8_t op = r.U8();
	const bool ok = r.U8() != 0;
	const std::string text = r.Str16();
	if(!r.ok())
		return;
	if(op != kGcLaunchList)
	{
		if(id == launch_answered)
			return;
		launch_answered = id;
		if(callbacks.on_launch)
			callbacks.on_launch(op, ok, text);
		return;
	}
	const size_t total = r.U16();
	const uint16_t first = r.U16();
	const uint8_t count = r.U8();
	std::vector<GcGame> piece;
	for(uint8_t i = 0; i < count && r.ok(); i++)
	{
		GcGame g;
		g.appid = r.U32();
		g.name = r.Str8();
		piece.push_back(g);
	}
	if(!r.ok())
		return;
	std::vector<GcGame> games;
	{
		std::lock_guard<std::mutex> lock(mutex);
		// An answer to a list asked for before, or to one already whole: nothing to do
		if(!games_wanted || id != games_request || total > kGcMaxGames)
			return;
		games_total = total;
		games_pieces[first] = std::move(piece);
		size_t have = 0;
		for(const auto &e : games_pieces)
			have += e.second.size();
		if(have < total)
			return;
		games_wanted = false;
		for(const auto &e : games_pieces)
			games.insert(games.end(), e.second.begin(), e.second.end());
		games.resize(std::min(games.size(), total));
		games_pieces.clear();
	}
	if(callbacks.on_games)
		callbacks.on_games(games, ok ? std::string() : text);
}

uint32_t GameComputerClient::RttMs() const
{
	return d->rtt_ms;
}

FrameAssembler::Stats GameComputerClient::VideoStats() const
{
	std::lock_guard<std::mutex> lock(d->mutex);
	return d->video_stats;
}

void GameComputerClient::Private::Run()
{
	std::vector<uint8_t> buf(4096);
	uint64_t last_heard = NowMs();
	uint64_t last_pads = 0, last_ping = 0, last_keyframe = 0;
	std::vector<uint8_t> payload;
	std::vector<NackEntry> nacks;
	while(running)
	{
		const uint64_t now = NowMs();
		if(ElapsedMs(now, last_heard) > config.timeout_ms)
		{
			running = false;
			connected = false;
			if(callbacks.on_end)
				callbacks.on_end(GcEnd::Timeout, GcByeReason::Quit, std::string());
			return;
		}
		bool send_pads = false, keyframe = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			send_pads = pads_dirty || ElapsedMs(now, last_pads) >= kPadsRefreshMs;
			keyframe = keyframe_wanted;
			keyframe_wanted = false;
		}
		if(send_pads)
		{
			SendPads();
			last_pads = now;
		}
		if(ElapsedMs(now, last_ping) >= kPingIntervalMs)
		{
			std::vector<uint8_t> ping;
			ByteWriter w(ping);
			w.U64(now);
			Send(GcPacket::Ping, ping);
			last_ping = now;
		}
		// The assembler's own wishes: parts to send again, a key frame after a loss
		bool need_key = false;
		nacks.clear();
		assembler.Poll(now, nacks, need_key);
		if(!nacks.empty())
		{
			for(size_t first = 0; first < nacks.size();)
			{
				std::vector<uint8_t> nack;
				ByteWriter w(nack);
				const size_t written = WriteNack(w, nacks, first, kMaxPayload);
				if(written == 0)
					break;
				Send(GcPacket::Nack, nack);
				first += written;
			}
		}
		// A list of games that has not come whole: asked again, a few times, then given up
		bool ask_games = false, games_failed = false;
		uint32_t games_id = 0;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(games_wanted && ElapsedMs(now, games_asked_ms) >= kGamesRetryMs)
			{
				if(games_tries >= kGamesTries)
				{
					games_wanted = false;
					games_failed = true;
				}
				else
				{
					ask_games = true;
					games_tries++;
					games_asked_ms = now;
					games_pieces.clear();
					games_id = games_request = ++request_seq;
				}
			}
		}
		if(ask_games)
			SendRequest(GcPacket::Launch, kGcLaunchList, 0, games_id);
		if(games_failed && callbacks.on_games)
			callbacks.on_games({}, "The game computer did not send its list of games.");
		if((keyframe || need_key) && ElapsedMs(now, last_keyframe) >= 200)
		{
			Send(GcPacket::KeyframeRequest, std::vector<uint8_t>());
			last_keyframe = now;
		}

		Address from;
		const int n = socket.RecvFrom(buf.data(), buf.size(), from, 5);
		if(n <= 0 || !from.SameEndpoint(config.address))
			continue;
		PacketHeader header;
		if(!ParseHeader(buf.data(), static_cast<size_t>(n), header) || header.conn_id != welcome.conn_id)
			continue;
		if(!OpenPacket(keys.host_to_guest, buf.data(), static_cast<size_t>(n), payload) || !replay.Accept(header.counter))
			continue;
		last_heard = NowMs();
		ByteReader r(payload.data(), payload.size());
		switch(static_cast<GcPacket>(buf[0]))
		{
			case GcPacket::Video:
			{
				VideoFragmentHeader h;
				if(!ReadVideoFragmentHeader(r, h))
					break;
				assembler.OnFragment(h, r.cursor(), r.remaining(), last_heard);
				AssembledFrame frame;
				while(assembler.PopReady(frame))
				{
					if(callbacks.on_video)
						callbacks.on_video(frame);
				}
				std::lock_guard<std::mutex> lock(mutex);
				video_stats = assembler.GetStats();
				break;
			}
			case GcPacket::Audio:
			{
				r.U32();
				if(r.ok() && r.remaining() > 0 && callbacks.on_audio)
					callbacks.on_audio(r.cursor(), r.remaining());
				break;
			}
			case GcPacket::Status:
			{
				GcStatus s;
				if(!ReadGcStatus(r, s))
					break;
				features = s.features;
				if(callbacks.on_status)
					callbacks.on_status(s);
				break;
			}
			case GcPacket::PadFeedback:
			{
				const uint32_t seq = r.U32();
				const uint8_t count = r.U8();
				if(!r.ok() || count > kGameComputerMaxPads)
					break;
				// Older than what was applied: skipped
				if(last_feedback_seq != 0 && static_cast<int32_t>(seq - last_feedback_seq) <= 0)
					break;
				std::vector<std::pair<uint8_t, GcPadFeedback>> pads_said;
				for(uint8_t i = 0; i < count; i++)
				{
					uint8_t pad = 0;
					GcPadFeedback f;
					if(!ReadGcPadFeedback(r, pad, f))
						break;
					pads_said.emplace_back(pad, f);
				}
				if(pads_said.size() != count)
					break;
				last_feedback_seq = seq;
				if(callbacks.on_pad_feedback)
				{
					for(const auto &e : pads_said)
						callbacks.on_pad_feedback(e.first, e.second);
				}
				break;
			}
			case GcPacket::Power:
			{
				const uint32_t id = r.U32();
				const uint8_t action = r.U8();
				const bool doing = r.U8() != 0;
				const std::string text = r.Str16();
				if(!r.ok() || id == power_answered)
					break;
				power_answered = id;
				if(callbacks.on_power)
					callbacks.on_power(action, doing, text);
				break;
			}
			case GcPacket::Launch:
			{
				HandleLaunch(r);
				break;
			}
			case GcPacket::Pong:
			{
				const uint64_t sent = r.U64();
				if(r.ok())
				{
					const uint64_t rtt = ElapsedMs(NowMs(), sent);
					rtt_ms = static_cast<uint32_t>(std::min<uint64_t>(rtt, 60000));
					assembler.SetRttMs(rtt_ms);
				}
				break;
			}
			case GcPacket::GcBye:
			{
				const auto reason = static_cast<GcByeReason>(r.U8());
				const std::string text = r.Str16();
				running = false;
				// It has ended it: no Bye owed
				connected = false;
				if(callbacks.on_end)
					callbacks.on_end(GcEnd::Bye, reason, text);
				return;
			}
			default:
				break;
		}
	}
}

} // namespace coplay
