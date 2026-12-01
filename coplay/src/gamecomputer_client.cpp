// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The app's session with a game computer (gamecomputer.h): the picture and the sound in, the
// players' controllers out.

#include <coplay/gamecomputer.h>

#include <algorithm>
#include <cstring>

namespace coplay {

namespace {

/** The players' controllers go out at least this often, also when nothing changes. */
constexpr uint64_t kPadsRefreshMs = 100;
constexpr uint64_t kPingIntervalMs = 1000;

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
	uint32_t pads_seq = 0; // with mutex
	uint32_t desktop_seq = 0; // with mutex
	/** Remote desktop's last state sent (its wheel totals); with mutex. */
	KeyMouseState desktop_sent;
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

	/**
	 * Remote desktop: `state` as it is, or with the wheel moved by wheel_y/wheel_x from the totals
	 * sent last (`steps`). Letting go keeps the totals: the game computer counts the wheel's next
	 * steps from what it got last, a let-go included.
	 */
	void SendDesktop(const KeyMouseState &state, bool gone, bool steps, int wheel_y, int wheel_x)
	{
		if(!running)
			return;
		KeyMouseState s = state;
		uint32_t seq;
		{
			std::lock_guard<std::mutex> lock(mutex);
			seq = ++desktop_seq;
			if(gone)
			{
				s = KeyMouseState();
				s.x = desktop_sent.x;
				s.y = desktop_sent.y;
				s.wheel_y = desktop_sent.wheel_y;
				s.wheel_x = desktop_sent.wheel_x;
			}
			else if(steps)
			{
				s.wheel_y = desktop_sent.wheel_y + wheel_y;
				s.wheel_x = desktop_sent.wheel_x + wheel_x;
			}
			s.absolute = true;
			desktop_sent = s;
		}
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U32(seq);
		w.U8(gone ? 1 : 0);
		WriteKeyMouseState(w, s);
		// Twice: a lost key-up would leave a key held
		for(int i = 0; i < 2; i++)
			Send(GcPacket::Desktop, payload);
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
			pads_dirty = false;
		}
		Send(GcPacket::Pads, payload);
	}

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
	bool changed;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		changed = pads.size() != d->pads.size()
			|| !std::equal(pads.begin(), pads.end(), d->pads.begin());
		d->pads = pads;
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
	d->SendDesktop(state, gone, false, 0, 0);
}

void GameComputerClient::MoveDesktop(const KeyMouseState &state, int wheel_y, int wheel_x)
{
	d->SendDesktop(state, false, true, wheel_y, wheel_x);
}

void GameComputerClient::LetGoDesktop()
{
	d->SendDesktop(KeyMouseState(), true, false, 0, 0);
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
				if(ReadGcStatus(r, s) && callbacks.on_status)
					callbacks.on_status(s);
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
