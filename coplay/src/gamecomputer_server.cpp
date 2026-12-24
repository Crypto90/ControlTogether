// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer's side (gamecomputer.h): answers searches, pairs apps with the PIN it shows,
// and lets one paired app at a time play: the picture and the sound out, the controllers in.

#include <coplay/gamecomputer.h>

#include <algorithm>
#include <cstring>
#include <map>

namespace coplay {

namespace {

/** A pairing in progress, by its session id. */
struct Pairing
{
	GameComputerId app_id{};
	std::string app_name;
	Key app_public{};
	std::vector<uint8_t> reply;
	GcPairKeys keys;
	/** PairDone, once the app's proof was right. */
	std::vector<uint8_t> done;
	/** A wrong proof came for it, and the log says so. */
	bool wrong_proof = false;
	uint64_t created_ms = 0;
};

enum class SessionPhase
{
	None,
	/** The Hello arrived, the picture is being started (on_session_request). */
	Starting,
	Active,
	/**
	 * The app went quiet, and it can come back (kGcFeatureResume on both sides): the session, the
	 * picture and the controllers stay for resume_grace_ms, the app's Hello takes it back.
	 */
	Suspended
};

constexpr size_t kMaxPairings = 32;
constexpr uint64_t kPairingLifeMs = 120000;
constexpr uint64_t kStatusIntervalMs = 1000;
/** Who may not pair is said in the log at most this often. */
constexpr uint64_t kOutsideLogMs = 3600000;

/** Whether a Hello asks for the same picture as the session's (an app that comes back sends its own again). */
bool SamePicture(const GcHello &a, const GcHello &b)
{
	return a.target.kind == b.target.kind && a.target.handle == b.target.handle && a.target.token == b.target.token
		&& a.height == b.height && a.fps == b.fps;
}

} // namespace

struct GameComputerServer::Private
{
	GameComputerServerConfig config;
	UdpSocket socket;
	std::thread thread;
	std::atomic<bool> running{false};
	// Remote desktop's last state from the app (with mutex): for the wheel's steps, and late ones
	bool have_desktop = false;
	uint32_t last_desktop_seq = 0;
	KeyMouseState last_desktop;

	std::mutex mutex;
	std::string game; // with mutex
	std::vector<std::string> wake; // with mutex
	std::map<std::array<uint8_t, 16>, Pairing> pairings; // network thread only
	GcPairGate pair_gate; // network thread only
	/** When the log last said that somebody asked who may not pair; 0: never. Network thread only. */
	uint64_t outside_logged_ms = 0;

	// The session, with mutex
	SessionPhase phase = SessionPhase::None;
	GcPairedApp app;
	GcHello hello;
	Address app_address;
	std::vector<uint8_t> welcome; // the sealed Welcome, sent again for a repeated Hello
	SessionKeys keys;
	uint32_t conn_id = 0;
	uint64_t send_counter = 0;
	ReplayWindow replay;
	uint64_t last_heard_ms = 0;
	uint64_t last_status_ms = 0;
	GcStatus status;
	uint8_t waiting_for = 0; // a GcSwitching, while the session starts
	FrameCache cache;
	/** Pieces sent again lately, how often (frame << 16 | fragment) and when: asked again, twice, as the host does. */
	std::map<uint64_t, std::pair<uint8_t, uint64_t>> resent;
	uint32_t frame_seq = 0;
	uint32_t audio_seq = 0;
	uint32_t last_pads_seq = 0;
	/** The players' controllers as the app says them (GcPadKind each), from 1.0.0. */
	std::vector<uint8_t> pad_kinds;
	/** What is plugged in for each player and what the game set on it (SetPadFeedback); bit i: pad i is told. */
	std::array<GcPadFeedback, kGameComputerMaxPads> feedback{};
	uint8_t feedback_pads = 0;
	uint32_t feedback_seq = 0;
	uint64_t last_feedback_ms = 0;
	/** The last Power and Launch asked for: each comes three times, and counts once. */
	bool have_power_request = false;
	uint32_t last_power_request = 0;
	bool have_launch_request = false;
	uint32_t last_launch_request = 0;
	/** The picture's codec, as the Welcome said. */
	VideoCodec codec = VideoCodec::H264;
	/** HDR10's metadata, sent before each key frame of an HDR picture (with mutex). */
	bool have_hdr_meta = false;
	GcHdrMeta hdr_meta;
	/** The app's microphone: the last frame's number, for leaving out late ones. */
	bool have_mic = false;
	uint32_t last_mic_seq = 0;
	Stats stats;
	/** What this library does for it (config.features, kGcFeatureRate only with on_rate). */
	uint32_t own_features = 0;
	// With mutex: what the session's app and this one both can do, and what comes of it
	uint32_t shared = 0;
	/** The controllers only (kGcFeaturePadsOnly on both sides): no picture, no sound, no Stats. */
	bool pads_only = false;
	uint64_t suspended_ms = 0;
	/** Controllers the app sent last: as many go back to nothing pressed when it goes quiet. */
	size_t pads_seen = 0;
	uint32_t parity_group = 0;
	uint32_t rate_kbps = 0;
	uint32_t encoder_kbps = 0;
	uint32_t encode_us = 0;
	// What went out since the last Stats, and since the session began
	uint64_t second_bytes = 0;
	uint32_t second_frames = 0;
	uint64_t second_started_ms = 0;
	uint32_t session_frames = 0;
	uint32_t session_resent = 0;

	void Log(const std::string &line)
	{
		if(config.on_log)
			config.on_log(line);
	}

	void Run();
	void Handle(const uint8_t *data, size_t size, const Address &from);
	void HandleSearch(const Address &from);
	/** Whether a PairAsk or PairStart from there is looked at: from who may pair, and not too often. */
	bool LetsPair(GcPairGate::Kind kind, const Address &from);
	void HandlePairAsk(const uint8_t *data, size_t size, const Address &from);
	void HandlePairStart(const uint8_t *data, size_t size, const Address &from);
	void HandlePairConfirm(const uint8_t *data, size_t size, const Address &from);
	void HandleHandshake(const uint8_t *data, size_t size, const Address &from);
	void HandleSession(const uint8_t *data, size_t size, const Address &from);
	void SendPlainReject(const Address &to, const GameComputerId &app_id, GcRejectReason reason, const std::string &text);
	void SendSealedReject(const Address &to, const Key &pair_key, const HandshakeNonce &nonce, GcRejectReason reason,
			const std::string &text);
	void SendTargets(const Address &to, const Key &pair_key, const HandshakeNonce &nonce);
	void SendUpdateReply(const Address &to, const GcPairedApp &app, const HandshakeNonce &nonce);
	/** With mutex held. */
	bool SendSessionLocked(GcPacket type, const std::vector<uint8_t> &payload);
	void SendStatusLocked();
	/** Once a second with the status, to an app that can read it (kGcFeatureStats). */
	void SendStatsLocked(uint64_t now_ms);
	/** With mutex held: the Welcome for the session (new keys, a new connection id), sealed; false if it cannot be. */
	bool MakeWelcomeLocked(const GcStatus &status, const AudioHeader &audio);
	/** With mutex held: the counters of a session that starts, or that the app takes back. */
	void ResetSessionLocked();
	AudioHeader audio_header;
	/** With mutex held: what is plugged in for the players and what the game set on them, if the app takes it. */
	void SendPadFeedbackLocked();
	/** With mutex held: whether the app said in its Hello that it can do this (a GcFeature). */
	bool AppCan(uint32_t feature) const { return (hello.features & feature) != 0; }
	/** With mutex held: ends the session and says so (on_session_end after the lock is let go). */
	std::string EndLocked(GcByeReason reason, const std::string &text, bool tell);
	void Tick();
};

GameComputerServer::GameComputerServer(const GameComputerServerConfig &config) : d(new Private)
{
	d->config = config;
	const uint32_t mine = kGcFeatureResume | kGcFeatureParity | kGcFeatureStats | (config.on_rate ? kGcFeatureRate : 0);
	d->own_features = config.features & mine;
}

GameComputerServer::~GameComputerServer()
{
	Stop();
}

bool GameComputerServer::Start(std::string *error)
{
	if(d->running)
		return true;
	if(!d->socket.Bind(d->config.port, error))
	{
		// The app may be open here and answer searches on the port (OpenAppAnswerer, 0.8.1): it
		// gives the port up when asked, and then it is ours
		if(d->config.port == 0 || !AskOpenAppForPort(d->config.port, 1500) || !d->socket.Bind(d->config.port, error))
			return false;
	}
	if(d->config.simulated_loss > 0)
		d->socket.SetSimulatedLoss(d->config.simulated_loss, 7);
	d->running = true;
	d->thread = std::thread([this]() { d->Run(); });
	return true;
}

void GameComputerServer::Stop()
{
	if(!d->running)
		return;
	EndSession(GcByeReason::Stopped, std::string());
	d->running = false;
	if(d->thread.joinable())
		d->thread.join();
	d->socket.Close();
}

uint16_t GameComputerServer::Port() const
{
	return d->socket.LocalPort();
}

void GameComputerServer::SetGame(const std::string &game)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	d->game = game;
}

void GameComputerServer::SetWake(const std::vector<std::string> &wake)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	d->wake = wake;
}

bool GameComputerServer::AcceptSession(const GcStatus &status, const AudioHeader &audio, VideoCodec codec)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Starting)
		return false;
	// Never a codec the app did not ask for: it could not decode it (an app before 1.0.0 asks for none)
	const bool asked = codec == VideoCodec::H264
		|| ((codec == VideoCodec::H265 || codec == VideoCodec::H265Hdr) && (d->hello.features & kGcFeatureHevc))
		|| ((codec == VideoCodec::Av1 || codec == VideoCodec::Av1Hdr) && (d->hello.features & kGcFeatureAv1));
	if(!asked || (IsHdr(codec) && !(d->hello.features & kGcFeatureHdr)))
	{
		d->Log("the picture's codec was not asked for by the app: refused");
		return false;
	}
	// The Welcome says it; a session taken back after a drop keeps it
	d->codec = codec;
	if(!d->MakeWelcomeLocked(status, audio))
		return false;
	d->status = status;
	d->audio_header = audio;
	d->frame_seq = 0;
	d->audio_seq = 0;
	d->ResetSessionLocked();
	d->session_frames = 0;
	d->session_resent = 0;
	d->parity_group = 0;
	d->rate_kbps = 0;
	d->pads_seen = 0;
	// The controllers' kinds and the requests answered belong to a new session; one taken back keeps them
	d->pad_kinds.clear();
	d->have_power_request = false;
	d->have_launch_request = false;
	d->have_mic = false;
	d->last_mic_seq = 0;
	d->phase = SessionPhase::Active;
	d->socket.SendTo(d->welcome.data(), d->welcome.size(), d->app_address);
	// The controllers plugged in while it started: what they are, at once
	if(d->feedback_pads)
		d->SendPadFeedbackLocked();
	d->Log("playing with \"" + d->app.name + "\" from " + d->app_address.ToString()
		+ (d->pads_only ? ", the controllers only" : "")
		+ ((d->shared & kGcFeatureResume) ? " (it can come back after a drop)" : ""));
	return true;
}

void GameComputerServer::RejectSession(GcRejectReason reason, const std::string &text)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Starting)
		return;
	d->SendSealedReject(d->app_address, d->app.key, d->hello.nonce, reason, text);
	d->phase = SessionPhase::None;
	d->Log("could not let \"" + d->app.name + "\" play: " + text);
}

void GameComputerServer::EndSession(GcByeReason reason, const std::string &text)
{
	std::string ended;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		ended = d->EndLocked(reason, text, true);
	}
	if(!ended.empty() && d->config.on_session_end)
		d->config.on_session_end(ended);
}

bool GameComputerServer::InSession() const
{
	std::lock_guard<std::mutex> lock(d->mutex);
	return d->phase != SessionPhase::None;
}

std::string GameComputerServer::SessionAppName() const
{
	std::lock_guard<std::mutex> lock(d->mutex);
	return d->phase != SessionPhase::None ? d->app.name : std::string();
}

void GameComputerServer::PushVideo(const uint8_t *data, size_t size)
{
	if(!data || size == 0 || size > kMaxVideoFrameSize)
		return;
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Active || d->pads_only)
		return;
	FrameCache::Entry entry;
	entry.frame_seq = ++d->frame_seq;
	entry.flags = ClassifyFrame(d->codec, data, size) == FrameKind::Delta ? 0 : kVideoKey;
	// HDR10's light levels before the key frame: an app that starts decoding there has them
	if((entry.flags & kVideoKey) && d->have_hdr_meta && IsHdr(d->codec) && (d->hello.features & kGcFeatureHdr))
	{
		std::vector<uint8_t> meta;
		ByteWriter w(meta);
		WriteGcHdrMeta(w, d->hdr_meta);
		d->SendSessionLocked(GcPacket::HdrMeta, meta);
		d->stats.hdr_meta_sent++;
	}
	entry.capture_ms = static_cast<uint32_t>(NowMs());
	entry.data = std::make_shared<const std::vector<uint8_t>>(data, data + size);
	d->cache.Put(entry);
	const uint32_t count = VideoFragmentCount(size);
	std::vector<uint8_t> payload;
	for(uint32_t i = 0; i < count; i++)
	{
		if(BuildVideoFragment(entry, i, false, payload))
			d->SendSessionLocked(GcPacket::Video, payload);
	}
	// Then its parity, as much as the app's loss asks for (kGcFeatureParity): a lost fragment is
	// made again at the app at once, without asking
	if(d->parity_group && (d->shared & kGcFeatureParity))
	{
		const uint32_t groups = VideoParityGroups(count, d->parity_group);
		for(uint32_t group = 0; group < groups; group++)
		{
			if(BuildVideoParity(entry, group, groups, payload))
			{
				d->SendSessionLocked(GcPacket::Parity, payload);
				d->stats.parity_packets++;
			}
		}
	}
	d->stats.video_frames++;
	d->stats.video_fragments += count;
	d->second_frames++;
	d->session_frames++;
}

void GameComputerServer::SetHdrMeta(const GcHdrMeta *meta)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	d->have_hdr_meta = meta != nullptr;
	d->hdr_meta = meta ? *meta : GcHdrMeta();
}

void GameComputerServer::PushAudio(const uint8_t *data, size_t size)
{
	if(!data || size == 0 || size > kMaxPayload - 8)
		return;
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Active || d->pads_only)
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(++d->audio_seq);
	w.Bytes(data, size);
	d->SendSessionLocked(GcPacket::Audio, payload);
	d->stats.audio_frames++;
}

void GameComputerServer::SetRumble(size_t pad, uint8_t left, uint8_t right)
{
	if(pad >= kGameComputerMaxPads)
		return;
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->status.rumble_left[pad] == left && d->status.rumble_right[pad] == right)
		return;
	d->status.rumble_left[pad] = left;
	d->status.rumble_right[pad] = right;
	if(d->phase == SessionPhase::Active)
		d->SendStatusLocked();
}

void GameComputerServer::SetPadFeedback(size_t pad, const GcPadFeedback &feedback)
{
	if(pad >= kGameComputerMaxPads)
		return;
	std::lock_guard<std::mutex> lock(d->mutex);
	const uint8_t bit = static_cast<uint8_t>(1u << pad);
	if((d->feedback_pads & bit) && d->feedback[pad] == feedback)
		return;
	d->feedback[pad] = feedback;
	d->feedback_pads |= bit;
	if(d->phase == SessionPhase::Active)
		d->SendPadFeedbackLocked();
}

void GameComputerServer::ClearPadFeedback(size_t pad)
{
	if(pad >= kGameComputerMaxPads)
		return;
	std::lock_guard<std::mutex> lock(d->mutex);
	d->feedback_pads &= static_cast<uint8_t>(~(1u << pad));
	d->feedback[pad] = GcPadFeedback();
}

void GameComputerServer::AnswerPower(uint32_t request, uint8_t action, bool doing, const std::string &text)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Active)
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(request);
	w.U8(action);
	w.U8(doing ? 1 : 0);
	w.Str16(TruncateUtf8(text, 600));
	// Twice: a lost answer would leave the app waiting for nothing
	for(int i = 0; i < 2; i++)
		d->SendSessionLocked(GcPacket::Power, payload);
}

void GameComputerServer::AnswerLaunch(uint32_t request, uint8_t op, bool ok, const std::string &text)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Active)
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(request);
	w.U8(op);
	w.U8(ok ? 1 : 0);
	w.Str16(TruncateUtf8(text, 600));
	for(int i = 0; i < 2; i++)
		d->SendSessionLocked(GcPacket::Launch, payload);
}

void GameComputerServer::SendGames(uint32_t request, const std::vector<GcGame> &games, const std::string &problem)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase != SessionPhase::Active)
		return;
	const size_t total = std::min(games.size(), kGcMaxGames);
	const std::string why = TruncateUtf8(problem, 600);
	// In pieces that each fit a datagram; an empty list is one piece too
	size_t first = 0;
	do
	{
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U32(request);
		w.U8(kGcLaunchList);
		w.U8(total > 0 || why.empty() ? 1 : 0);
		w.Str16(why);
		w.U16(static_cast<uint16_t>(total));
		w.U16(static_cast<uint16_t>(first));
		const size_t count_at = payload.size();
		w.U8(0);
		uint8_t count = 0;
		size_t next = first;
		while(next < total && count < 255)
		{
			const std::string name = TruncateUtf8(games[next].name, 120);
			if(payload.size() + 4 + 1 + name.size() > kMaxPayload - 8)
				break;
			w.U32(games[next].appid);
			w.Str8(name);
			count++;
			next++;
		}
		payload[count_at] = count;
		d->SendSessionLocked(GcPacket::Launch, payload);
		first = next;
	} while(first < total);
}

void GameComputerServer::SetStatus(const GcStatus &status)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	// The motors are SetRumble()'s
	GcStatus s = status;
	s.rumble_left = d->status.rumble_left;
	s.rumble_right = d->status.rumble_right;
	d->status = s;
	if(d->phase == SessionPhase::Active)
		d->SendStatusLocked();
}

void GameComputerServer::SetWaitingFor(uint8_t switching)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	if(d->phase == SessionPhase::Starting)
		d->waiting_for = switching; // in the answer to the app's next Hello, within a second
}

void GameComputerServer::Unpaired(const GameComputerId &app)
{
	std::string ended;
	{
		std::lock_guard<std::mutex> lock(d->mutex);
		if(d->phase != SessionPhase::None && d->app.id == app)
			ended = d->EndLocked(GcByeReason::Unpaired, "This app was removed from the game computer's paired apps.", true);
	}
	if(!ended.empty() && d->config.on_session_end)
		d->config.on_session_end(ended);
}

void GameComputerServer::SetEncoderStats(uint32_t target_kbps, uint32_t encode_us)
{
	std::lock_guard<std::mutex> lock(d->mutex);
	d->encoder_kbps = target_kbps;
	d->encode_us = encode_us;
}

GameComputerServer::Stats GameComputerServer::GetStats() const
{
	std::lock_guard<std::mutex> lock(d->mutex);
	Stats s = d->stats;
	s.parity_group = d->parity_group;
	s.rate_kbps = d->rate_kbps;
	return s;
}

bool GameComputerServer::Private::MakeWelcomeLocked(const GcStatus &status, const AudioHeader &audio)
{
	GcWelcome w;
	w.app_nonce = hello.nonce;
	RandomBytes(w.gc_nonce.data(), w.gc_nonce.size());
	uint32_t id = 0;
	do
		RandomBytes(reinterpret_cast<uint8_t *>(&id), sizeof(id));
	while(id == 0 || id == conn_id);
	w.conn_id = id;
	w.codec = codec;
	w.audio = audio;
	w.status = status;
	w.status.features |= own_features;
	w.id = config.info.id;
	w.name = config.info.name;
	w.kind = config.info.kind;
	std::vector<uint8_t> payload;
	ByteWriter writer(payload);
	WriteGcWelcome(writer, w);
	std::vector<uint8_t> sealed;
	if(!SealHandshakePacket(DeriveGcWelcomeKey(app.key), static_cast<PacketType>(GcPacket::Welcome), payload.data(),
			payload.size(), sealed))
		return false;
	welcome = std::move(sealed);
	conn_id = id;
	keys = DeriveGcSessionKeys(app.key, w.app_nonce, w.gc_nonce);
	shared = hello.features & own_features;
	pads_only = GcPadsOnly(hello, w.status.features);
	return true;
}

void GameComputerServer::Private::ResetSessionLocked()
{
	send_counter = 0;
	replay = ReplayWindow();
	cache.Clear();
	resent.clear();
	last_pads_seq = 0;
	have_desktop = false;
	last_desktop_seq = 0;
	last_desktop = KeyMouseState();
	last_heard_ms = NowMs();
	last_status_ms = NowMs();
	second_started_ms = NowMs();
	second_bytes = 0;
	second_frames = 0;
}

// ------------------------------------------------------------------ the network thread

void GameComputerServer::Private::Run()
{
	std::vector<uint8_t> buf(4096);
	while(running)
	{
		Address from;
		const int n = socket.RecvFrom(buf.data(), buf.size(), from, 20);
		if(n > 0)
			Handle(buf.data(), static_cast<size_t>(n), from);
		Tick();
	}
}

void GameComputerServer::Private::Tick()
{
	const uint64_t now = NowMs();
	// Pairings nobody finished
	for(auto it = pairings.begin(); it != pairings.end();)
	{
		if(ElapsedMs(now, it->second.created_ms) > kPairingLifeMs)
			it = pairings.erase(it);
		else
			++it;
	}
	std::string ended;
	std::vector<PadState> released;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(phase == SessionPhase::Active)
		{
			if(ElapsedMs(now, last_heard_ms) > config.app_timeout_ms && (shared & kGcFeatureResume))
			{
				// It may come back (a Wi-Fi that drops, a network that changes): the session and the
				// controllers stay, with nothing pressed, so that the game keeps its players
				phase = SessionPhase::Suspended;
				suspended_ms = now;
				stats.suspended++;
				released.assign(pads_seen, PadState());
				Log("\"" + app.name + "\" went quiet: its session and controllers wait "
					+ std::to_string(config.resume_grace_ms / 1000) + " s for it to come back");
			}
			else if(ElapsedMs(now, last_heard_ms) > config.app_timeout_ms)
				ended = EndLocked(GcByeReason::Quit, "\"" + app.name + "\" went quiet", false);
			else
			{
				if(ElapsedMs(now, last_status_ms) >= kStatusIntervalMs)
				{
					SendStatusLocked();
					if((shared & kGcFeatureStats) && !pads_only)
						SendStatsLocked(now);
				}
				if(feedback_pads && ElapsedMs(now, last_feedback_ms) >= kStatusIntervalMs)
					SendPadFeedbackLocked();
			}
		}
		else if(phase == SessionPhase::Suspended && ElapsedMs(now, suspended_ms) > config.resume_grace_ms)
			ended = EndLocked(GcByeReason::Quit, "\"" + app.name + "\" went quiet and did not come back", false);
		else if(phase == SessionPhase::Starting && ElapsedMs(now, last_heard_ms) > config.app_timeout_ms * 4)
		{
			// The app gave up waiting
			phase = SessionPhase::None;
			ended = "\"" + app.name + "\" stopped waiting";
		}
	}
	if(!released.empty() && config.on_pads)
		config.on_pads(released);
	if(!ended.empty() && config.on_session_end)
		config.on_session_end(ended);
}

void GameComputerServer::Private::Handle(const uint8_t *data, size_t size, const Address &from)
{
	if(size >= 4 && data[0] == 'S' && IsGameComputerSearch(data, size))
	{
		HandleSearch(from);
		return;
	}
	if(size < 2)
		return;
	switch(static_cast<GcPacket>(data[0]))
	{
		case GcPacket::PairAsk:
			HandlePairAsk(data, size, from);
			return;
		case GcPacket::PairStart:
			HandlePairStart(data, size, from);
			return;
		case GcPacket::PairConfirm:
			HandlePairConfirm(data, size, from);
			return;
		case GcPacket::Hello:
		case GcPacket::TargetsAsk:
		case GcPacket::UpdateAsk:
			HandleHandshake(data, size, from);
			return;
		case GcPacket::Pads:
		case GcPacket::Nack:
		case GcPacket::KeyframeRequest:
		case GcPacket::Ping:
		case GcPacket::Bye:
		case GcPacket::ModeSwitch:
		case GcPacket::Desktop:
		case GcPacket::Rate:
		case GcPacket::Power:
		case GcPacket::Launch:
		case GcPacket::Mic:
			HandleSession(data, size, from);
			return;
		default:
			return;
	}
}

void GameComputerServer::Private::HandleSearch(const Address &from)
{
	GameComputerInfo info = config.info;
	{
		std::lock_guard<std::mutex> lock(mutex);
		info.game = game;
		if(!wake.empty())
			info.wake = wake;
		info.busy = phase != SessionPhase::None;
		info.busy_with = info.busy ? app.name : std::string();
	}
	info.port = socket.LocalPort();
	const std::string text = GameComputerInfoText(info);
	socket.SendTo(reinterpret_cast<const uint8_t *>(text.data()), text.size(), from);
}

bool GameComputerServer::Private::LetsPair(GcPairGate::Kind kind, const Address &from)
{
	const uint64_t now = NowMs();
	if(config.may_pair ? !config.may_pair(from) : !GcMayPairFrom(from))
	{
		if(!outside_logged_ms || ElapsedMs(now, outside_logged_ms) > kOutsideLogMs)
		{
			outside_logged_ms = now;
			Log("somebody at " + from.ToString() + " wants to pair and gets no answer: only apps in this network pair here"
				" (controltogether-host set pairing anywhere lets others)");
		}
		return false;
	}
	return pair_gate.Take(kind, from, now);
}

void GameComputerServer::Private::HandlePairAsk(const uint8_t *data, size_t size, const Address &from)
{
	ByteReader r(data, size);
	r.U8();
	if(r.U8() != kGameComputerVersion)
		return;
	GameComputerId app_id{};
	r.Bytes(app_id.data(), app_id.size());
	const std::string name = r.Str8();
	if(!r.ok() || !LetsPair(GcPairGate::Ask, from))
		return;
	bool shown = false;
	uint32_t seconds = 0;
	if(config.open_pin)
		config.open_pin(name, shown, seconds);
	const uint32_t wait = seconds == 0 && config.pin_wait ? config.pin_wait() : 0;
	std::vector<uint8_t> reply;
	ByteWriter w(reply);
	w.U8(static_cast<uint8_t>(GcPacket::PairWait));
	w.U8(kGameComputerVersion);
	w.Bytes(app_id.data(), app_id.size());
	w.U8(shown ? 1 : 0);
	w.U32(seconds);
	if(wait)
		w.U32(wait);
	socket.SendTo(reply.data(), reply.size(), from);
}

void GameComputerServer::Private::HandlePairStart(const uint8_t *data, size_t size, const Address &from)
{
	ByteReader r(data, size);
	r.U8();
	if(r.U8() != kGameComputerVersion)
		return;
	std::array<uint8_t, 16> sid{};
	r.Bytes(sid.data(), sid.size());
	GameComputerId app_id{};
	r.Bytes(app_id.data(), app_id.size());
	Key app_public{};
	r.Bytes(app_public.data(), app_public.size());
	const std::string name = r.Str8();
	if(!r.ok())
		return;
	// The same start again (its answer got lost): the same answer, no further try
	auto known = pairings.find(sid);
	if(known != pairings.end())
	{
		if(known->second.app_id == app_id && known->second.app_public == app_public)
			socket.SendTo(known->second.reply.data(), known->second.reply.size(), from);
		return;
	}
	// Before the PIN's file and the exchange: what comes too often costs neither
	if(!LetsPair(GcPairGate::Start, from))
		return;
	auto refuse = [&](GcPairRefusal why, uint32_t wait) {
		std::vector<uint8_t> out;
		ByteWriter w(out);
		w.U8(static_cast<uint8_t>(GcPacket::PairRefuse));
		w.U8(kGameComputerVersion);
		w.Bytes(sid.data(), sid.size());
		w.U8(static_cast<uint8_t>(why));
		if(wait)
			w.U32(wait);
		socket.SendTo(out.data(), out.size(), from);
	};
	std::string pin;
	bool no_tries = false;
	if(!config.take_pin_try || !config.take_pin_try(from, pin, no_tries) || !ValidGameComputerPin(pin))
	{
		if(no_tries)
			refuse(GcPairRefusal::NoTriesLeft, config.pin_wait ? config.pin_wait() : 0);
		else
			refuse(GcPairRefusal::NoPin, 0);
		return;
	}
	if(pairings.size() >= kMaxPairings)
	{
		// The oldest one goes
		auto oldest = std::min_element(pairings.begin(), pairings.end(),
			[](const auto &a, const auto &b) { return a.second.created_ms < b.second.created_ms; });
		pairings.erase(oldest);
	}
	GcPake pake;
	Key shared{};
	if(!pake.Start(pin, sid, app_id, config.info.id) || !pake.Finish(app_public, shared))
	{
		// A value of the app's that gives nothing secret: no pairing with that
		Log("a pairing with an unusable value was turned away");
		return;
	}
	Pairing p;
	p.app_id = app_id;
	p.app_name = name;
	p.app_public = app_public;
	p.keys = DeriveGcPairKeys(shared, sid, app_id, config.info.id, app_public, pake.own_public);
	p.created_ms = NowMs();
	ByteWriter w(p.reply);
	w.U8(static_cast<uint8_t>(GcPacket::PairReply));
	w.U8(kGameComputerVersion);
	w.Bytes(sid.data(), sid.size());
	w.Bytes(pake.own_public.data(), pake.own_public.size());
	const auto proof = GcProof(p.keys, "gc");
	w.Bytes(proof.data(), proof.size());
	socket.SendTo(p.reply.data(), p.reply.size(), from);
	Log("\"" + name + "\" tries the PIN");
	pairings[sid] = std::move(p);
}

void GameComputerServer::Private::HandlePairConfirm(const uint8_t *data, size_t size, const Address &from)
{
	ByteReader r(data, size);
	r.U8();
	if(r.U8() != kGameComputerVersion)
		return;
	std::array<uint8_t, 16> sid{};
	r.Bytes(sid.data(), sid.size());
	std::array<uint8_t, 32> proof{};
	r.Bytes(proof.data(), proof.size());
	if(!r.ok())
		return;
	auto it = pairings.find(sid);
	if(it == pairings.end())
		return;
	Pairing &p = it->second;
	if(!p.done.empty())
	{
		socket.SendTo(p.done.data(), p.done.size(), from);
		return;
	}
	const auto expected = GcProof(p.keys, "app");
	if(!SameBytes(expected.data(), proof.data(), proof.size()))
	{
		if(!p.wrong_proof)
			Log("a pairing's proof was wrong");
		p.wrong_proof = true;
		return;
	}
	GcPairedApp app_entry;
	app_entry.id = p.app_id;
	app_entry.name = p.app_name;
	app_entry.key = p.keys.pair;
	if(config.on_paired)
		config.on_paired(app_entry);
	Log("paired with \"" + p.app_name + "\"");

	const GameComputerInfo &info = config.info;
	std::vector<uint8_t> extra(info.id.begin(), info.id.end());
	const std::string name = TruncateUtf8(info.name, 64);
	const std::string kind = TruncateUtf8(info.kind, 24);
	extra.insert(extra.end(), name.begin(), name.end());
	extra.push_back(0);
	extra.insert(extra.end(), kind.begin(), kind.end());
	ByteWriter w(p.done);
	w.U8(static_cast<uint8_t>(GcPacket::PairDone));
	w.U8(kGameComputerVersion);
	w.Bytes(sid.data(), sid.size());
	w.Bytes(info.id.data(), info.id.size());
	w.Str8(name);
	w.Str8(kind);
	const auto done = GcProof(p.keys, "done", extra);
	w.Bytes(done.data(), done.size());
	socket.SendTo(p.done.data(), p.done.size(), from);
}

void GameComputerServer::Private::SendPlainReject(const Address &to, const GameComputerId &app_id, GcRejectReason reason,
		const std::string &text)
{
	std::vector<uint8_t> out;
	ByteWriter w(out);
	w.U8(static_cast<uint8_t>(GcPacket::Reject));
	w.U8(kGameComputerVersion);
	w.Bytes(app_id.data(), app_id.size());
	w.U8(static_cast<uint8_t>(reason));
	w.Str16(TruncateUtf8(text, 300));
	socket.SendTo(out.data(), out.size(), to);
}

void GameComputerServer::Private::SendSealedReject(const Address &to, const Key &pair_key, const HandshakeNonce &nonce,
		GcRejectReason reason, const std::string &text)
{
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U8(kGameComputerVersion);
	w.Bytes(nonce.data(), nonce.size());
	w.U8(static_cast<uint8_t>(reason));
	w.Str16(TruncateUtf8(text, 600));
	std::vector<uint8_t> out;
	if(SealHandshakePacket(DeriveGcWelcomeKey(pair_key), static_cast<PacketType>(GcPacket::Reject), payload.data(),
			payload.size(), out))
		socket.SendTo(out.data(), out.size(), to);
}

void GameComputerServer::Private::SendUpdateReply(const Address &to, const GcPairedApp &app, const HandshakeNonce &nonce)
{
	std::string text;
	GcUpdateAnswer answer = GcUpdateAnswer::Cannot;
	if(config.on_update_request)
		answer = config.on_update_request(app, text);
	else
		text = "This game computer does not update itself.";
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U8(kGameComputerVersion);
	w.Bytes(nonce.data(), nonce.size());
	w.U8(static_cast<uint8_t>(answer));
	w.Str16(TruncateUtf8(text, 600));
	std::vector<uint8_t> out;
	if(SealHandshakePacket(DeriveGcWelcomeKey(app.key), static_cast<PacketType>(GcPacket::UpdateReply), payload.data(),
			payload.size(), out))
		socket.SendTo(out.data(), out.size(), to);
}

void GameComputerServer::Private::SendTargets(const Address &to, const Key &pair_key, const HandshakeNonce &nonce)
{
	std::vector<GameComputerTarget> targets;
	if(config.list_targets)
		targets = config.list_targets();
	if(targets.size() > 200)
		targets.resize(200);
	const Key key = DeriveGcWelcomeKey(pair_key);
	auto send = [&](uint8_t index, const GameComputerTarget *t) {
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U8(kGameComputerVersion);
		w.Bytes(nonce.data(), nonce.size());
		w.U8(index);
		w.U8(static_cast<uint8_t>(targets.size()));
		if(t)
			WriteGameComputerTarget(w, *t);
		std::vector<uint8_t> out;
		if(SealHandshakePacket(key, static_cast<PacketType>(GcPacket::Targets), payload.data(), payload.size(), out))
			socket.SendTo(out.data(), out.size(), to);
	};
	if(targets.empty())
		send(0, nullptr);
	for(size_t i = 0; i < targets.size(); i++)
		send(static_cast<uint8_t>(i), &targets[i]);
}

void GameComputerServer::Private::HandleHandshake(const uint8_t *data, size_t size, const Address &from)
{
	GcPacket type;
	uint8_t version = 0;
	GameComputerId app_id{};
	if(!PeekGcHandshake(data, size, type, version, app_id))
		return;
	if(version != kGameComputerVersion)
	{
		SendPlainReject(from, app_id, GcRejectReason::Version, "This game computer has another version of ControlTogether.");
		return;
	}
	GcPairedApp paired;
	std::vector<uint8_t> payload;
	if(!config.find_app || !config.find_app(app_id, paired)
		|| !OpenGcHandshake(DeriveGcHelloKey(paired.key), data, size, payload))
	{
		// Unknown, or paired again since with another key
		SendPlainReject(from, app_id, GcRejectReason::NotPaired, std::string());
		return;
	}
	ByteReader r(payload.data(), payload.size());
	if(type == GcPacket::TargetsAsk)
	{
		HandshakeNonce nonce{};
		if(r.U8() != kGameComputerVersion || !r.Bytes(nonce.data(), nonce.size()))
			return;
		SendTargets(from, paired.key, nonce);
		return;
	}
	if(type == GcPacket::UpdateAsk)
	{
		HandshakeNonce nonce{};
		if(r.U8() != kGameComputerVersion || !r.Bytes(nonce.data(), nonce.size()))
			return;
		SendUpdateReply(from, paired, nonce);
		return;
	}
	GcHello h;
	if(!ReadGcHello(r, h))
		return;

	std::string ended;
	bool request = false;
	bool resumed = false;
	bool picture = true;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const bool same_app = phase != SessionPhase::None && app.id == app_id;
		if(same_app && hello.nonce == h.nonce)
		{
			// Its Hello again: the answer it is waiting for
			last_heard_ms = NowMs();
			app_address = from;
			if(phase == SessionPhase::Active || phase == SessionPhase::Suspended)
				socket.SendTo(welcome.data(), welcome.size(), from);
			else
			{
				std::vector<uint8_t> wait_payload;
				ByteWriter w(wait_payload);
				w.U8(kGameComputerVersion);
				w.Bytes(h.nonce.data(), h.nonce.size());
				w.U8(waiting_for);
				std::vector<uint8_t> out;
				if(SealHandshakePacket(DeriveGcWelcomeKey(app.key), static_cast<PacketType>(GcPacket::Waiting),
						wait_payload.data(), wait_payload.size(), out))
					socket.SendTo(out.data(), out.size(), from);
			}
			return;
		}
		// The app comes back after a drop (kGcFeatureResume on both sides): its own session again, with
		// new keys; the picture and the controllers have stayed, the next picture is a key frame
		if(same_app && h.take_over && (phase == SessionPhase::Active || phase == SessionPhase::Suspended)
			&& (h.features & own_features & kGcFeatureResume) && (hello.features & kGcFeatureResume) && SamePicture(hello, h))
		{
			const GcHello before = hello;
			hello = h;
			if(!MakeWelcomeLocked(status, audio_header))
			{
				hello = before;
				return;
			}
			app_address = from;
			ResetSessionLocked();
			phase = SessionPhase::Active;
			stats.resumed++;
			resumed = true;
			picture = !pads_only;
			socket.SendTo(welcome.data(), welcome.size(), from);
			Log("\"" + app.name + "\" came back from " + from.ToString());
		}
		else
		{
			if(phase != SessionPhase::None && !same_app && !h.take_over)
			{
				SendSealedReject(from, paired.key, h.nonce, GcRejectReason::Busy, app.name);
				return;
			}
			if(phase != SessionPhase::None)
			{
				// The same app starts afresh, or another takes over
				ended = EndLocked(same_app ? GcByeReason::Quit : GcByeReason::TakenOver,
					same_app ? std::string() : "\"" + paired.name + "\" took over", !same_app);
			}
			phase = SessionPhase::Starting;
			// What the controllers of a session before were is not this one's
			feedback_pads = 0;
			feedback_seq = 0;
			last_feedback_ms = 0;
			app = paired;
			if(!h.app_name.empty())
				app.name = h.app_name;
			hello = h;
			app_address = from;
			last_heard_ms = NowMs();
			welcome.clear();
			waiting_for = 0;
			request = true;
			// It waits
			std::vector<uint8_t> wait_payload;
			ByteWriter w(wait_payload);
			w.U8(kGameComputerVersion);
			w.Bytes(h.nonce.data(), h.nonce.size());
			w.U8(waiting_for);
			std::vector<uint8_t> out;
			if(SealHandshakePacket(DeriveGcWelcomeKey(app.key), static_cast<PacketType>(GcPacket::Waiting), wait_payload.data(),
					wait_payload.size(), out))
				socket.SendTo(out.data(), out.size(), from);
		}
	}
	if(resumed)
	{
		if(picture && config.on_keyframe_request)
			config.on_keyframe_request();
		return;
	}
	if(!ended.empty() && config.on_session_end)
		config.on_session_end(ended);
	if(request)
	{
		Log("\"" + (h.app_name.empty() ? paired.name : h.app_name) + "\" wants to play");
		if(config.on_session_request)
			config.on_session_request(paired, h);
		else
		{
			std::lock_guard<std::mutex> lock(mutex);
			SendSealedReject(from, paired.key, h.nonce, GcRejectReason::CannotShare, "nothing to share");
			phase = SessionPhase::None;
		}
	}
}

void GameComputerServer::Private::HandleSession(const uint8_t *data, size_t size, const Address &from)
{
	PacketHeader header;
	if(!ParseHeader(data, size, header))
		return;
	std::vector<uint8_t> payload;
	std::vector<PadState> pads;
	std::vector<uint8_t> kinds;
	bool kinds_changed = false;
	bool power = false, launch = false;
	uint32_t request = 0, appid = 0;
	uint8_t power_action = 0, launch_op = 0;
	bool keyframe = false;
	uint8_t mode_switch = kGcModeNone;
	bool desktop = false, desktop_gone = false;
	std::vector<uint8_t> mic;
	KeyMouseState desktop_state;
	int desktop_wheel_y = 0, desktop_wheel_x = 0;
	uint32_t new_rate = 0;
	uint16_t new_rate_loss = 0;
	std::string ended;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if((phase != SessionPhase::Active && phase != SessionPhase::Suspended) || header.conn_id != conn_id)
			return;
		if(!OpenPacket(keys.guest_to_host, data, size, payload) || !replay.Accept(header.counter))
			return;
		if(phase == SessionPhase::Suspended)
		{
			// Heard again before it asked anew (the way back to it had dropped): the session as it was
			phase = SessionPhase::Active;
			stats.resumed++;
			keyframe = !pads_only;
			Log("\"" + app.name + "\" is back");
		}
		last_heard_ms = NowMs();
		// It may move (another network, a new port): what it seals is what counts
		app_address = from;
		ByteReader r(payload.data(), payload.size());
		switch(static_cast<GcPacket>(data[0]))
		{
			case GcPacket::Pads:
			{
				const uint32_t seq = r.U32();
				const uint8_t count = r.U8();
				if(!r.ok() || count > kGameComputerMaxPads)
					return;
				// Older than what was applied: skip (they come often)
				if(seq != 0 && last_pads_seq != 0 && static_cast<int32_t>(seq - last_pads_seq) <= 0)
					return;
				pads.resize(count);
				for(PadState &p : pads)
				{
					if(!ReadPadState(r, p))
						return;
				}
				// From 1.0.0: which controller each player holds, for an app that says it can
				if(AppCan(kGcFeaturePadPlayStation) && r.remaining() > 0)
				{
					const uint8_t said = r.U8();
					for(uint8_t i = 0; i < said && i < count && r.ok(); i++)
					{
						const uint8_t kind = r.U8();
						kinds.push_back(kind <= kGcPadDualShock4 ? kind : kGcPadXbox360);
					}
					if(!r.ok())
						kinds.clear();
					// Players the app said nothing of hold an Xbox controller, as before
					kinds.resize(count, kGcPadXbox360);
					kinds_changed = kinds != pad_kinds;
					pad_kinds = kinds;
				}
				last_pads_seq = seq;
				pads_seen = pads.size();
				stats.pads_packets++;
				break;
			}
			case GcPacket::Nack:
			{
				std::vector<NackEntry> entries;
				if(!ReadNack(r, entries))
					return;
				std::vector<uint8_t> frag;
				// Asked for again: that copy got lost too. The second answer goes out twice, after
				// all the first ones, so that one burst of loss does not take both
				const uint64_t now_ms = NowMs();
				auto twice = [&](uint32_t frame, uint32_t piece) {
					auto &r = resent[(static_cast<uint64_t>(frame) << 16) | piece];
					if(r.first < 255)
						r.first++;
					r.second = now_ms;
					return r.first >= 2;
				};
				for(const NackEntry &e : entries)
				{
					const FrameCache::Entry *entry = cache.Find(e.frame_seq);
					if(!entry)
						continue;
					const uint32_t count = VideoFragmentCount(entry->data->size());
					if(e.fragments.empty())
					{
						const int times = twice(e.frame_seq, 0xffff) ? 2 : 1;
						for(int t = 0; t < times; t++)
						{
							for(uint32_t i = 0; i < count; i++)
							{
								if(BuildVideoFragment(*entry, i, true, frag))
									SendSessionLocked(GcPacket::Video, frag);
							}
							stats.retransmitted += count;
						}
					}
					std::vector<uint16_t> again;
					for(uint16_t index : e.fragments)
					{
						if(BuildVideoFragment(*entry, index, true, frag))
						{
							SendSessionLocked(GcPacket::Video, frag);
							stats.retransmitted++;
							if(twice(e.frame_seq, index))
								again.push_back(index);
						}
					}
					for(uint16_t index : again)
					{
						if(BuildVideoFragment(*entry, index, true, frag))
						{
							SendSessionLocked(GcPacket::Video, frag);
							stats.retransmitted++;
						}
					}
				}
				session_resent = static_cast<uint32_t>(stats.retransmitted);
				if(resent.size() > 512)
				{
					for(auto it = resent.begin(); it != resent.end();)
						it = ElapsedMs(now_ms, it->second.second) > 5000 ? resent.erase(it) : std::next(it);
				}
				return;
			}
			case GcPacket::KeyframeRequest:
				// No picture in a session of the controllers only
				if(pads_only)
					return;
				keyframe = true;
				stats.keyframe_requests++;
				break;
			case GcPacket::Ping:
			{
				const uint64_t t = r.U64();
				if(!r.ok())
					return;
				std::vector<uint8_t> pong;
				ByteWriter w(pong);
				w.U64(t);
				SendSessionLocked(GcPacket::Pong, pong);
				return;
			}
			case GcPacket::Bye:
				ended = EndLocked(GcByeReason::Quit, "\"" + app.name + "\" left", false);
				break;
			case GcPacket::ModeSwitch:
				mode_switch = r.U8();
				if(!r.ok() || (mode_switch != kGcModeGame && mode_switch != kGcModeDesktop))
					return;
				break;
			case GcPacket::Power:
			{
				request = r.U32();
				power_action = r.U8();
				// Only from an app that says it can, and to a service that does it; asked three times, done once
				if(!r.ok() || !AppCan(kGcFeaturePower) || !config.on_power
					|| power_action < kGcPowerSleep || power_action > kGcPowerShutDown
					|| (have_power_request && request == last_power_request))
					return;
				have_power_request = true;
				last_power_request = request;
				power = true;
				break;
			}
			case GcPacket::Launch:
			{
				request = r.U32();
				launch_op = r.U8();
				appid = r.U32();
				if(!r.ok() || !AppCan(kGcFeatureLaunch) || !config.on_launch
					|| launch_op < kGcLaunchList || launch_op > kGcLaunchGame
					|| (launch_op == kGcLaunchGame && appid == 0)
					|| (have_launch_request && request == last_launch_request))
					return;
				have_launch_request = true;
				last_launch_request = request;
				launch = true;
				break;
			}
			case GcPacket::Mic:
			{
				// Only where both said so: the app in its Hello, this one in its status
				if(!(hello.features & kGcFeatureMic) || !(status.features & kGcFeatureMic))
					return;
				const uint32_t seq = r.U32();
				if(!r.ok() || r.remaining() == 0)
					return;
				// A late one would sound out of place: left out
				if(have_mic && static_cast<int32_t>(seq - last_mic_seq) <= 0)
					return;
				have_mic = true;
				last_mic_seq = seq;
				mic.assign(r.cursor(), r.cursor() + r.remaining());
				stats.mic_frames++;
				break;
			}
			case GcPacket::Desktop:
			{
				const uint32_t seq = r.U32();
				desktop_gone = (r.U8() & 1) != 0;
				if(!r.ok() || !ReadKeyMouseState(r, desktop_state))
					return;
				// Sent twice, and older ones may come late
				if(have_desktop && static_cast<int32_t>(seq - last_desktop_seq) <= 0)
					return;
				if(have_desktop)
				{
					desktop_wheel_y = desktop_state.wheel_y - last_desktop.wheel_y;
					desktop_wheel_x = desktop_state.wheel_x - last_desktop.wheel_x;
				}
				have_desktop = true;
				last_desktop_seq = seq;
				last_desktop = desktop_state;
				desktop = true;
				break;
			}
			case GcPacket::Rate:
			{
				// From 1.0.0: what the app loses (the parity follows it) and the bit rate it asks for;
				// nothing to say about it without a picture
				GcRate rate;
				if(!ReadGcRate(r, rate) || pads_only)
					return;
				if(shared & kGcFeatureParity)
				{
					const uint32_t group = VideoParityGroupFor(rate.loss_permille, parity_group);
					if(group != parity_group)
						Log(group ? "the app loses " + std::to_string(rate.loss_permille / 10) + "." + std::to_string(rate.loss_permille % 10)
								+ " % of the picture on the way: one parity packet for every " + std::to_string(group) + " fragments"
							: "the app loses next to nothing on the way: no more parity");
					parity_group = group;
				}
				const uint32_t kbps = ClampGcKbps(rate.kbps);
				if((shared & kGcFeatureRate) && kbps && kbps != rate_kbps)
				{
					rate_kbps = kbps;
					new_rate = kbps;
					new_rate_loss = rate.loss_permille;
				}
				break;
			}
			default:
				return;
		}
	}
	if(new_rate && config.on_rate)
		config.on_rate(new_rate, new_rate_loss);
	if(desktop && config.on_desktop)
		config.on_desktop(desktop_state, desktop_wheel_y, desktop_wheel_x, desktop_gone);
	if(!mic.empty() && config.on_mic)
		config.on_mic(mic.data(), mic.size());
	if(!ended.empty())
	{
		if(config.on_session_end)
			config.on_session_end(ended);
		return;
	}
	if(kinds_changed && config.on_pad_kinds)
		config.on_pad_kinds(kinds);
	if(!pads.empty() && config.on_pads)
		config.on_pads(pads);
	if(power)
		config.on_power(request, power_action);
	if(launch)
		config.on_launch(request, launch_op, appid);
	if(keyframe && config.on_keyframe_request)
		config.on_keyframe_request();
	if(mode_switch != kGcModeNone && config.on_mode_switch)
		config.on_mode_switch(mode_switch);
}

bool GameComputerServer::Private::SendSessionLocked(GcPacket type, const std::vector<uint8_t> &payload)
{
	std::vector<uint8_t> out;
	if(!SealPacket(keys.host_to_guest, static_cast<PacketType>(type), conn_id, ++send_counter, payload.data(),
			payload.size(), out))
		return false;
	second_bytes += out.size();
	return socket.SendTo(out.data(), out.size(), app_address);
}

void GameComputerServer::Private::SendStatusLocked()
{
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	GcStatus s = status;
	s.features |= own_features;
	WriteGcStatus(w, s);
	SendSessionLocked(GcPacket::Status, payload);
	last_status_ms = NowMs();
}

void GameComputerServer::Private::SendStatsLocked(uint64_t now_ms)
{
	const uint64_t span = std::max<uint64_t>(1, ElapsedMs(now_ms, second_started_ms));
	GcStats st;
	st.target_kbps = encoder_kbps;
	st.sent_kbps = static_cast<uint32_t>(std::min<uint64_t>(second_bytes * 8 / span, 0xffffffffu));
	st.fps = static_cast<uint16_t>(std::min<uint64_t>((second_frames * 1000ull + span / 2) / span, 0xffff));
	st.encode_us = encode_us;
	st.frames = session_frames;
	st.resent = session_resent;
	st.parity_group = static_cast<uint8_t>(std::min<uint32_t>(parity_group, 255));
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteGcStats(w, st);
	SendSessionLocked(GcPacket::Stats, payload);
	stats.stats_packets++;
	second_started_ms = now_ms;
	second_bytes = 0;
	second_frames = 0;
}

void GameComputerServer::Private::SendPadFeedbackLocked()
{
	last_feedback_ms = NowMs();
	if(!feedback_pads || !AppCan(kGcFeaturePadFeedback))
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U32(++feedback_seq);
	uint8_t count = 0;
	for(size_t i = 0; i < kGameComputerMaxPads; i++)
		count += (feedback_pads >> i) & 1;
	w.U8(count);
	for(size_t i = 0; i < kGameComputerMaxPads; i++)
	{
		if(feedback_pads & (1u << i))
			WriteGcPadFeedback(w, static_cast<uint8_t>(i), feedback[i]);
	}
	SendSessionLocked(GcPacket::PadFeedback, payload);
}

std::string GameComputerServer::Private::EndLocked(GcByeReason reason, const std::string &text, bool tell)
{
	if(phase == SessionPhase::None)
		return std::string();
	if(tell && phase == SessionPhase::Active)
	{
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U8(static_cast<uint8_t>(reason));
		w.Str16(TruncateUtf8(text, 600));
		// A few times: it is the last word
		for(int i = 0; i < 3; i++)
			SendSessionLocked(GcPacket::GcBye, payload);
	}
	else if(tell && phase == SessionPhase::Starting)
		SendSealedReject(app_address, app.key, hello.nonce, GcRejectReason::CannotShare, text);
	phase = SessionPhase::None;
	cache.Clear();
	resent.clear();
	welcome.clear();
	const std::string name = app.name;
	return text.empty() ? "\"" + name + "\" stopped playing" : text;
}

} // namespace coplay
