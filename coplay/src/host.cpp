// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/host.h>
#include <coplay/imagecheck.h>
#include <coplay/ownership.h>
#include <coplay/skin.h>
#include <coplay/supporter.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>

namespace coplay {

static const uint32_t kUnconfirmedTimeoutMs = 3000;
/** The first note waits this long for the STUN answer, so that it is complete. */
static const uint32_t kFirstNoteWaitMs = 600;
/** How often the addresses in the note are checked: a laptop changes networks. */
static const uint32_t kOwnAddressCheckMs = 10000;
static const uint32_t kPunchIntervalMs = 200;
/** The app hears of changes at the door at most this often, and the log of newcomers. */
static const uint32_t kKnocksTellMs = 250;
static const uint32_t kKnocksLogMs = 1000;
/** The notice of newcomers comes at most this often, less and less while they keep coming, and as at first after a pause. */
static const uint32_t kKnockNoticeMs = 3000;
static const uint32_t kKnockNoticeMostMs = 30000;
static const uint32_t kKnockNoticePauseMs = 60000;
static const size_t kMaxPunches = 64;
static const size_t kMaxPunchedGuests = 128;
static const uint32_t kReachCheckMs = 500;
static const uint64_t kFastStateWindowMs = 100;
static const uint32_t kFastStateIntervalMs = 30;
static const size_t kMaxSeenNonces = 256;
/** A guest that loses this much of the picture on the way (per thousand) gets every repair twice. */
static const uint16_t kLossyPermille = 30;

/** Live inputs go out at most this often, and at least every kInputsRefreshMs. */
/** A guest's frame times kept for the host's statistics: about four seconds at 120 frames a second. */
static const size_t kGuestFrameTimesKept = 480;
static const uint32_t kInputsMinIntervalMs = 16;
static const uint32_t kInputsRefreshMs = 500;
static const uint32_t kBlobPollIntervalMs = 50;
/** Friends may control this computer: a guest is asked again this often until it proves it is a friend. */
static const uint32_t kFriendAskIntervalMs = 2000;
/** A guest's proofs are checked at most this often (a check is a key agreement and a signature). */
static const uint32_t kFriendCheckMinIntervalMs = 250;
/** An unacknowledged chat message goes out again after this long, until this long has passed. */
static const uint32_t kChatResendMs = 400;
static const uint32_t kChatGiveUpMs = 20000;
/** A new invite's key goes to who is in once the meeting point has the new room for this host, or after this long. */
static const uint32_t kNewKeyWaitMs = 5000;
/** As many signed answers to guests that are not let in (yet) are kept. */
static const size_t kMaxSignedAnswers = 256;
static const size_t kChatLogSize = 100;
/** Link preview pictures kept for the guests to fetch. */
static const size_t kMaxChatImages = 24;
static const size_t kChatUpSeenSize = 64;
/** Packets for a guest in a browser that have been waiting this long mean its connection cannot keep up. */
static const uint32_t kWebBacklogMs = 250;
/** A browser whose picture had to start over this often within this long cannot carry the stream as it is. */
static const uint32_t kWebBehindCount = 3;
static const uint32_t kWebBehindWindowMs = 20000;
/** A connection to a browser stays open this long after the last packet for it (a Bye) went out. */
static const uint32_t kWebCloseDelayMs = 400;
static const size_t kMaxWebSeen = 256;

static uint64_t WallClockMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::system_clock::now().time_since_epoch()).count());
}
/** A requested key frame that has not shown up after this long is requested again. */
static const uint32_t kKeyframeOutstandingMs = 1000;
/** A guest that knows pictures is told which one it gets at least this often. */
static const uint32_t kPictureRefreshMs = 2000;
/** The smaller picture is wanted and none has come after this long: it cannot be made right now. */
static const uint32_t kSmallerStartMs = 6000;
/** And it is asked for again after this long. */
static const uint32_t kSmallerRetryMs = 60000;

/** The next VideoConfig id of a step: in the step's own range (kVideoConfigStepBit), never 0. */
static uint16_t NextConfigId(PictureStep step, uint16_t id)
{
	uint16_t n = static_cast<uint16_t>((id & ~kVideoConfigStepBit) + 1);
	if(n >= kVideoConfigStepBit)
		n = 1;
	return static_cast<uint16_t>(n | (step == PictureStep::Smaller ? kVideoConfigStepBit : 0));
}

static std::string CleanName(const std::string &name, uint8_t slot)
{
	std::string out = PlainName(name);
	if(out.empty())
		out = "Guest " + std::to_string(slot);
	return out;
}

namespace {

/** Items one wears: the known ones, one of each kind, at most kMaxWears. */
std::vector<std::string> OneOfEachKind(const std::vector<std::string> &items)
{
	std::vector<std::string> out;
	for(const std::string &item : items)
	{
		if(out.size() < kMaxWears && ValidWearItem(item) && WornOf(out, item.substr(0, item.find(':'))).empty())
			out.push_back(item);
	}
	return out;
}

} // namespace

Host::Host(const HostConfig &config_in, const HostCallbacks &callbacks)
	: config(config_in), callbacks(callbacks), mixer(config_in.mixer)
{
	if(config.max_guests > kRoomGuests)
		config.max_guests = kRoomGuests;
	config.name = PlainName(config.name);
	invite = config.named_invite.Provable() ? config.named_invite : InviteKey(config.secret);
	hello_key = DeriveHelloKey(invite.Invite());
	welcome_key = DeriveWelcomeKey(invite.Invite());
	mixer.SetSource(InputMixer::kHostSource, PadState(), NowMs());
	own_avatar = blobs.Put(config.avatar);
	own_supporter = SupporterValid(config.own_supporter_key);
	{
		config.own_wears = OneOfEachKind(config.own_wears);
	}
	// The host's own look: a skin only if its file is the project's
	if(config.own_look.kind == LookKind::Colour || config.own_look.kind == LookKind::Colours)
	{
		own_look.colour = CleanLookColour(config.own_look.colour);
		own_look.colour_ds4 = CleanLookColour(config.own_look.colour_ds4);
		own_look.colour_xb = CleanLookColour(config.own_look.colour_xb);
		own_look.kind = own_look.colour.empty() ? LookKind::None
			: own_look.colour_ds4.empty() && own_look.colour_xb.empty() ? LookKind::Colour : LookKind::Colours;
		if(own_look.kind == LookKind::None)
			own_look = PlayerLook();
	}
	else if(config.own_look.kind == LookKind::Skin && !config.own_skin.empty()
		&& CheckSkinFile(config.own_skin, config.skin_public_key) == SkinCheck::Valid)
	{
		own_look.kind = LookKind::Skin;
		own_look.skin = blobs.Put(config.own_skin);
		if(!own_look.skin.Valid())
			own_look = PlayerLook();
	}
	offer_smaller = config.offer_smaller;
}

Host::~Host()
{
	Stop();
}

bool Host::Start(std::string *error)
{
	if(running)
		return true;
	// With a relay this socket only talks to the relay: any free port does, nothing has to reach it.
	// Unless the session may go on without the relay: then guests may come to it after all.
	const bool own_port = !config.relay.Valid() || config.relay_fallback;
	if(!socket.Bind(own_port ? config.port : 0, error) && (!config.relay.Valid() || !socket.Bind(0, error)))
		return false;
	stop_requested = false;
	running = true;
	meet_on = config.meet.Enabled();
	relay_on = config.relay.Valid();
	relay_fell_back = false;
	holds_back = false;
	if(relay_on)
	{
		std::lock_guard<std::mutex> lock(mutex);
		reach = HostReach();
		StartRelay();
	}
	if(meet_on)
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			RandomBytes(reinterpret_cast<uint8_t *>(&meet_id), sizeof(meet_id));
			meet_started_ms = NowMs();
			have_note = false;
			last_note = MeetNote();
			stun = StunProbe();
			punches.clear();
			punched.clear();
			if(!relay_on)
				reach = HostReach();
			reach.meet = MeetState::Trying;
			// With a relay nobody needs this computer's address: its note names the relay
			if(!config.meet.stun_servers.empty() && !relay_on)
				stun_resolver.Start(config.meet.stun_servers);
		}
		// Friends in a web browser find the host through the meeting point as well; with a
		// relay they connect to the relay, which has a gateway of its own (and this one waits
		// for the session going on without the relay)
		if(config.web.enabled && (!relay_on || config.relay_fallback))
		{
			WebGateway::Callbacks wc;
			wc.on_message = [this](uint64_t peer, const uint8_t *data, size_t size) { OnWebMessage(peer, data, size); };
			wc.on_closed = [this](uint64_t peer) { OnWebClosed(peer); };
			wc.on_answers_changed = [this]() { OnWebAnswers(); };
			wc.on_log = callbacks.on_log;
			web = config.web_factory ? config.web_factory(config.web, wc) : CreateWebGateway(config.web, wc);
			web_on = web != nullptr && !relay_on;
		}
		// Before the network thread, which hands it the note; it asks nobody until it has one
		MeetConfig meet = config.meet;
		meet.continues = meet.continues || room_counted;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(meet_host_key == Secret{})
				meet_host_key = config.meet.host_key;
			if(meet_host_key == Secret{})
				RandomBytes(meet_host_key.data(), meet_host_key.size());
			meet.host_key = meet_host_key;
		}
		meet_worker = std::make_unique<MeetWorker>(meet, invite, MeetRole::Host,
			[this](const std::vector<MeetNote> &notes, const Secret &key) { OnMeetNotes(notes, key); },
			[this](const std::vector<std::string> &texts) { OnOtherNotes(texts); });
		// Pages that can check who the host is look for its note before they say anything of themselves
		if(invite.Provable())
			SetRelayAnswers(std::string());
	}
	thread = std::thread(&Host::ThreadMain, this);
	return true;
}

void Host::Stop()
{
	StopWith(ByeReason::HostEnded);
}

void Host::StopForReconnect()
{
	StopWith(ByeReason::Reconnecting);
}

HostMemory Host::Memory()
{
	std::lock_guard<std::mutex> lock(mutex);
	HostMemory m;
	m.admitted = admitted_players;
	m.refused = refused_players;
	m.control = control_choice;
	m.key_mouse = key_mouse_players;
	// Who is here keeps their place; who was remembered and is not back yet too
	m.places = remembered_slots;
	for(const auto &entry : guests)
	{
		if(entry.second->player_id)
			m.places[entry.second->player_id] = entry.second->slot;
	}
	m.counted = room_counted || (meet_worker && meet_worker->Counted());
	m.had_friend = had_friend;
	m.counted_friends = counted_friends;
	m.meet_host_key = meet_host_key;
	m.stranger_keys = stranger_keys;
	m.viewers_key = viewers_key;
	return m;
}

void Host::Remember(const HostMemory &m)
{
	std::lock_guard<std::mutex> lock(mutex);
	admitted_players.insert(m.admitted.begin(), m.admitted.end());
	refused_players.insert(m.refused.begin(), m.refused.end());
	for(const auto &c : m.control)
		control_choice[c.first] = c.second;
	key_mouse_players.insert(m.key_mouse.begin(), m.key_mouse.end());
	remembered_slots = m.places;
	room_counted = room_counted || m.counted;
	had_friend = had_friend || m.had_friend;
	counted_friends.insert(m.counted_friends.begin(), m.counted_friends.end());
	if(m.meet_host_key != Secret{})
		meet_host_key = m.meet_host_key;
	stranger_keys.insert(m.stranger_keys.begin(), m.stranger_keys.end());
	if(m.viewers_key != Secret{})
		viewers_key = m.viewers_key;
}

void Host::StopWith(ByeReason reason)
{
	if(!running)
		return;
	// First, and without the lock: what it finds is handed over under the lock
	if(meet_worker)
		meet_worker->Stop();
	bool browsers = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		for(auto &entry : guests)
		{
			if(entry.second->confirmed)
			{
				// It comes back with the new invite's key, which may not have arrived yet
				if(reason == ByeReason::Reconnecting && entry.second->new_key_since_ms)
					SendNewKey(*entry.second, NowMs());
				SendBye(*entry.second, reason);
				SendBye(*entry.second, reason);
				browsers = browsers || entry.second->web_peer != 0;
			}
		}
		if(relay_on)
		{
			// After the goodbyes: the relay lets go of everybody, and of this session
			std::vector<uint8_t> end(1, static_cast<uint8_t>(TrunkMessage::End));
			SendTrunk(end);
			SendTrunk(end);
		}
	}
	stop_requested = true;
	if(thread.joinable())
		thread.join();
	if(web)
	{
		// The goodbye has to be on its way before the connections are cut
		if(browsers)
			std::this_thread::sleep_for(std::chrono::milliseconds(150));
		// Whoever still pushes picture or sound finds no gateway any more from here on
		std::unique_ptr<WebGateway> gateway;
		{
			std::lock_guard<std::mutex> lock(mutex);
			web_on = false;
			gateway = std::move(web);
		}
		gateway.reset(); // its thread has ended when this returns: nothing calls back any more
	}
	socket.Close();
	meet_on = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		// Its thread has ended already. The room may go on (Memory()): it is the same one then
		if(meet_worker)
			room_counted = room_counted || meet_worker->Counted();
		meet_worker.reset();
		for(auto &entry : guests)
			mixer.RemoveSource(entry.second->slot);
		guests.clear();
		punches.clear();
		web_closing.clear();
		web_seen.clear();
		invite_changed = false;
		reach = HostReach();
		trunk = Trunk();
		web_on = false;
		// The console's parameter sets stay for the next start; the smaller picture starts over
		const uint16_t smaller_id = steps[static_cast<size_t>(PictureStep::Smaller)].config_id;
		steps[static_cast<size_t>(PictureStep::Smaller)] = StepVideo();
		steps[static_cast<size_t>(PictureStep::Smaller)].config_id = smaller_id;
		smaller_wanted = false;
		smaller_frames = false;
	}
	relay_on = false;
	running = false;
}

uint16_t Host::Port() const
{
	return socket.LocalPort();
}

void Host::ThreadMain()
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
			// Take what is already queued before doing the periodic work. At the limit nothing more is
			// read: whatever was read is handled, and the rest waits in the socket for the next round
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

void Host::Fire(Deferred &d)
{
	if(callbacks.on_log)
	{
		for(const std::string &line : d.logs)
			callbacks.on_log(line);
	}
	if(d.guests_changed && callbacks.on_guests_changed)
		callbacks.on_guests_changed();
	if(d.reach_changed && callbacks.on_reach_changed)
		callbacks.on_reach_changed();
	if(d.friend_unreached && callbacks.on_friend_unreached)
		callbacks.on_friend_unreached();
	if(d.sleep_requested && callbacks.on_sleep_requested)
		callbacks.on_sleep_requested(d.sleep_slot, d.sleep_name);
	if(d.wake_requested && callbacks.on_wake_requested)
		callbacks.on_wake_requested(d.wake_slot, d.wake_name);
	if(d.mode_switch && callbacks.on_mode_switch_requested)
		callbacks.on_mode_switch_requested(d.mode_switch_slot, d.mode_switch_name, d.mode_switch);
	if(callbacks.on_music_control)
	{
		for(const auto &press : d.music_controls)
			callbacks.on_music_control(std::get<0>(press), std::get<1>(press), std::get<2>(press));
	}
	if(callbacks.on_queue_control)
	{
		for(const auto &press : d.queue_controls)
			callbacks.on_queue_control(std::get<0>(press), std::get<1>(press), std::get<2>(press));
	}
	if(d.dj_changed && callbacks.on_dj_changed)
		callbacks.on_dj_changed(d.dj_slot, d.dj_name);
	if(d.dj_now_changed && callbacks.on_dj_now)
		callbacks.on_dj_now(d.dj_now);
	if(callbacks.on_dj_music)
	{
		for(const auto &frame : d.dj_frames)
			callbacks.on_dj_music(frame.data(), frame.size());
	}
	if(d.chat_marks_changed && callbacks.on_chat_marks)
		callbacks.on_chat_marks();
	if(callbacks.on_guest_behind)
	{
		for(const auto &who : d.behind)
			callbacks.on_guest_behind(who.first, who.second);
	}
	if(d.pending_changed && callbacks.on_pending_changed)
		callbacks.on_pending_changed();
	if(d.knock && callbacks.on_knock)
		callbacks.on_knock(d.knock_first, d.knock_more);
	if(callbacks.on_friend_proven)
	{
		for(const auto &proven : d.friends_proven)
			callbacks.on_friend_proven(std::get<0>(proven), std::get<1>(proven), std::get<2>(proven));
	}
	// Set before the network thread started and kept until it has ended
	if(d.relay_answers_set && meet_worker)
		SetRelayAnswers(d.relay_answers);
	if(callbacks.on_voice)
	{
		for(const auto &v : d.voice)
			callbacks.on_voice(v.first, v.second.data(), v.second.size());
	}
	if(callbacks.on_cam_frame)
	{
		for(const auto &c : d.cams)
			callbacks.on_cam_frame(c.first, c.second);
	}
	if(callbacks.on_chat)
	{
		for(const ChatMessage &m : d.chats)
			callbacks.on_chat(m);
	}
	if(callbacks.on_chat_image)
	{
		for(const BlobRef &ref : d.chat_images)
			callbacks.on_chat_image(ref);
	}
	if(callbacks.on_emote)
	{
		for(const Emote &e : d.emotes)
			callbacks.on_emote(e);
	}
	if(callbacks.on_clip)
	{
		for(const ClipNews &news : d.clips)
			callbacks.on_clip(news);
	}
	if(callbacks.on_key_mouse)
	{
		for(const KeyMouseUpdate &u : d.key_mouse)
			callbacks.on_key_mouse(u);
	}
	if(d.keyframe_needed && callbacks.on_keyframe_needed)
		callbacks.on_keyframe_needed();
	if(d.smaller_wanted_changed && callbacks.on_smaller_wanted)
		callbacks.on_smaller_wanted(d.smaller_wanted);
	if(d.smaller_keyframe_needed && callbacks.on_smaller_keyframe_needed)
		callbacks.on_smaller_keyframe_needed();
	if(d.input_changed && callbacks.on_input_changed)
		callbacks.on_input_changed();
}

bool Host::SendToGuest(Guest &g, PacketType type, const std::vector<uint8_t> &payload)
{
	if(g.relay_peer)
	{
		RelayFrame(g.relay_peer, type, payload.data(), payload.size());
		return true;
	}
	if(g.web_peer)
	{
		// A browser gets the packet without header and seal: its connection provides both
		if(!web || payload.size() > kMaxPayload)
			return false;
		uint8_t frame[1 + kMaxPayload];
		frame[0] = static_cast<uint8_t>(type);
		if(!payload.empty())
			std::memcpy(frame + 1, payload.data(), payload.size());
		return web->Send(g.web_peer, frame, 1 + payload.size());
	}
	std::vector<uint8_t> packet;
	if(!SealPacket(g.keys.host_to_guest, type, g.conn_id, ++g.send_counter, payload.data(), payload.size(), packet))
		return false;
	return socket.SendTo(packet.data(), packet.size(), g.addr);
}

void Host::SendToEach(const std::vector<Guest *> &to, PacketType type, const std::vector<uint8_t> &payload)
{
	uint64_t places = 0;
	for(Guest *g : to)
	{
		if(g->relay_peer && g->slot < 64)
			places |= static_cast<uint64_t>(1) << g->slot;
		else
			SendToGuest(*g, type, payload);
	}
	if(places)
		RelayFanout(places, type, payload);
}

void Host::SendBye(Guest &g, ByeReason reason)
{
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U8(static_cast<uint8_t>(reason));
	SendToGuest(g, PacketType::Bye, payload);
}

void Host::BumpSeq(uint16_t &seq)
{
	seq++;
	if(seq == 0)
		seq = 1; // 0 means "never set"
}

Host::Guest *Host::FindBySlot(uint8_t slot)
{
	for(auto &entry : guests)
	{
		if(entry.second->slot == slot)
			return entry.second.get();
	}
	return nullptr;
}

void Host::RequestKeyframe(PictureStep step, uint64_t now_ms, Deferred &d)
{
	StepVideo &s = steps[static_cast<size_t>(step)];
	// One is already on its way from the console (or the encoder); it serves this request as well
	if(s.keyframe_outstanding && now_ms - s.last_keyframe_request_ms < kKeyframeOutstandingMs)
		return;
	if(now_ms - s.last_keyframe_request_ms >= config.keyframe_min_interval_ms || s.last_keyframe_request_ms == 0)
	{
		s.last_keyframe_request_ms = now_ms;
		s.keyframe_pending = false;
		s.keyframe_outstanding = true;
		if(step == PictureStep::Original)
			d.keyframe_needed = true;
		else
			d.smaller_keyframe_needed = true;
	}
	else
		s.keyframe_pending = true;
}

void Host::RequestKeyframeFor(Guest &g, uint64_t now_ms, Deferred &d)
{
	// A guest on its way to another step starts there: a key frame of its own step would be of no use for long
	RequestKeyframe(g.target, now_ms, d);
}

void Host::RemoveGuest(uint32_t conn_id, Deferred &d, const std::string &why)
{
	auto it = guests.find(conn_id);
	if(it == guests.end())
		return;
	Guest &g = *it->second;
	bool was_confirmed = g.confirmed;
	if(was_confirmed)
		d.logs.push_back(g.name + " " + why);
	mixer.RemoveSource(g.slot);
	guest_feedback.erase(g.slot);
	// Nothing it held stays held on the host's computer
	if(KeyMouseGoes(g))
		LetGoKeyMouse(g, d);
	if(g.desktop_allowed && g.have_key_mouse)
	{
		KeyMouseUpdate gone;
		gone.slot = g.slot;
		gone.gone = true;
		gone.desktop = true;
		d.key_mouse.push_back(gone);
	}
	BlobRef avatar = g.avatar;
	const BlobRef skin = g.look.kind == LookKind::Skin ? g.look.skin : BlobRef();
	const uint8_t slot = g.slot;
	// Its music, if it played to the room, stops with it
	if(slot != 0 && slot == dj_slot)
		EndDj(d, NowMs());
	// The viewer queue it ran goes back to the host (everybody hears it with the state below)
	if(slot != 0 && slot == queue_manager)
		queue_manager = 0;
	if(g.web_peer)
		web_closing.emplace_back(g.web_peer, NowMs() + kWebCloseDelayMs);
	if(g.relay_peer)
		RelayClose(g.relay_peer);
	budgets_left.Keep(g.network, std::move(g.resend), NowMs());
	guests.erase(it);
	if(was_confirmed)
	{
		// Who played hands on: the next in turn, or the host
		if(control_holder == slot)
		{
			if(turn_policy == TurnPolicy::Turns)
			{
				uint8_t next = NextInTurn(slot);
				StartTurn(next == kNoSlot ? 0 : next, NowMs());
			}
			else
				control_holder = 0;
		}
		turn_order.erase(std::remove(turn_order.begin(), turn_order.end(), slot), turn_order.end());
	}
	// Their read mark and reactions go: the slot may be somebody else's next
	if(was_confirmed)
	{
		std::vector<ChatMark> gone;
		if(chat_marks.read.count(slot))
		{
			ChatMark m;
			m.kind = ChatMarkKind::Read;
			m.slot = slot;
			gone.push_back(m);
		}
		for(const auto &message : chat_marks.reactions)
		{
			for(const auto &kind : message.second)
			{
				if(std::find(kind.second.begin(), kind.second.end(), slot) == kind.second.end())
					continue;
				ChatMark m;
				m.kind = ChatMarkKind::Reaction;
				m.slot = slot;
				m.seq = message.first;
				m.on = false;
				m.emoji = kind.first;
				gone.push_back(m);
			}
		}
		for(const ChatMark &m : gone)
			ChangeMark(m, NowMs(), d);
	}
	if(avatar.Valid() && avatar != own_avatar)
	{
		bool still_used = false;
		for(auto &entry : guests)
			still_used = still_used || entry.second->avatar == avatar;
		if(!still_used)
			blobs.Forget(avatar.hash);
	}
	if(skin.Valid() && skin != own_look.skin)
	{
		bool still_used = false;
		for(auto &entry : guests)
			still_used = still_used || (entry.second->look.kind == LookKind::Skin && entry.second->look.skin == skin);
		if(!still_used)
			blobs.Forget(skin.hash);
	}
	if(was_confirmed)
	{
		d.guests_changed = true;
		state_seq++;
		BroadcastState(NowMs());
	}
}

void Host::HandleHello(const uint8_t *data, size_t size, const PacketHeader &header, const Address &from,
		uint64_t now_ms, Deferred &d)
{
	std::vector<uint8_t> payload;
	if(!OpenPacket(hello_key, data, size, payload))
		return; // not someone with our invite: stay silent
	if(payload.size() < kHandshakeNonceSize)
		return;

	// The guest's key, if its Hello brings one (hostproof.h)
	const Key mark = HelloMark(payload);
	Key guest_key{};
	bool has_key = false;
	// A Reject or a Waiting: the guest's nonce, and what the host has to say
	auto answer = [&](PacketType type, const uint8_t *guest_nonce, const uint8_t *own, size_t own_size) {
		std::vector<uint8_t> body(guest_nonce, guest_nonce + kHandshakeNonceSize);
		body.insert(body.end(), own, own + own_size);
		if(!SignAnswer(type, body, has_key ? &mark : nullptr, from.Network(), now_ms))
			return;
		std::vector<uint8_t> packet;
		if(SealHandshakePacket(welcome_key, type, body.data(), body.size(), packet))
			socket.SendTo(packet.data(), packet.size(), from);
	};
	auto reject = [&](const uint8_t *guest_nonce, RejectReason reason) {
		const uint8_t own = static_cast<uint8_t>(reason);
		answer(PacketType::Reject, guest_nonce, &own, 1);
	};

	if(header.version != kProtocolVersion)
	{
		reject(payload.data(), RejectReason::Version);
		return;
	}

	HelloPayload hello;
	ByteReader r(payload.data(), payload.size());
	if(!ReadHello(r, hello))
		return;
	has_key = ReadExchangeField(hello.supporter_key, hello.guest_nonce, guest_key);
	last_hello_ms = now_ms;

	// The guest repeats its Hello until it hears a Welcome
	uint8_t previous_slot = 0;
	bool other_words = false;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.guest_nonce == hello.guest_nonce)
		{
			// It has its Welcome: this is an old Hello, sent again by somebody
			if(g.confirmed)
				return;
			// Other words around the same key: one of the two was written on the way, and its guest takes
			// only the answer to its own. That one comes again
			if(has_key && g.hello_mark != mark)
			{
				if(!proof_budget.Left(from.Network(), now_ms))
					return;
				other_words = true;
				if(g.player_id == hello.player_id)
					previous_slot = g.slot;
				RemoveGuest(entry.first, d, "is joining again");
				break;
			}
			g.addr = from;
			socket.SendTo(g.welcome_packet.data(), g.welcome_packet.size(), from);
			return;
		}
	}

	// A Hello of a guest that is gone is a late duplicate or a replay
	if(!other_words && std::find(seen_nonces.begin(), seen_nonces.end(), hello.guest_nonce) != seen_nonces.end())
		return;

	KeepTicket(hello);
	switch(CheckAdmission(hello, false, false, from.Network(), now_ms, d))
	{
		case Admission::In:
			break;
		case Admission::Wait: {
			// It keeps asking; this tells it that somebody is deciding, so it waits longer
			answer(PacketType::Waiting, hello.guest_nonce.data(), nullptr, 0);
			return;
		}
		case Admission::Refused:
			reject(hello.guest_nonce.data(), RejectReason::Refused);
			return;
		case Admission::Locked:
			reject(hello.guest_nonce.data(), RejectReason::Locked);
			return;
	}
	// More keys than a host makes at once: this guest's turn comes with its next Hello. Until then it keeps its place
	if(has_key && !proof_budget.Left(from.Network(), now_ms))
		return;
	// The same player joining again (its connection broke, or the host came back):
	// it takes its old place over instead of sitting next to its own ghost
	if(hello.player_id)
	{
		for(auto &entry : guests)
		{
			if(entry.second->player_id == hello.player_id)
			{
				previous_slot = entry.second->slot;
				RemoveGuest(entry.first, d, "is joining again");
				break;
			}
		}
	}
	// Back from the room this one follows (another source, the room stayed): the place they had
	if(!previous_slot && hello.player_id)
	{
		auto remembered = remembered_slots.find(hello.player_id);
		if(remembered != remembered_slots.end())
			previous_slot = remembered->second;
	}

	uint8_t highest = 0;
	const Room room = RoomFor(hello, highest);
	if(room != Room::Fits)
	{
		if(room == Room::TooLargeForItsApp)
			d.logs.push_back(CleanName(hello.name, 1) + " could not join: their app is older and shows no room this large");
		reject(hello.guest_nonce.data(), RejectReason::Full);
		return;
	}

	if(has_key && !proof_budget.Take(from.Network(), now_ms))
		return;

	auto g = std::make_unique<Guest>();
	g->slot = FreeSlot(previous_slot, highest);
	if(g->slot == 0)
		return;
	g->big_rooms = (hello.abilities & kAbilityBigRooms) != 0;
	g->video_parity = (hello.abilities & kAbilityVideoParity) != 0;
	g->stats_ability = (hello.abilities & kAbilityStats) != 0;
	do
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&g->conn_id), sizeof(g->conn_id));
	} while(g->conn_id == 0 || guests.count(g->conn_id));

	HandshakeNonce host_nonce{};
	if(!RandomBytes(host_nonce.data(), host_nonce.size()))
		return;

	g->addr = from;
	g->name = CleanName(hello.name, g->slot);
	g->guest_nonce = hello.guest_nonce;
	g->joined = invite;
	// With a key of the guest's: one of ours for it alone, and keys out of both. Else out of the invite
	ExchangeKey own;
	ExchangedKeys fresh;
	if(has_key && (!MakeExchangeKey(own)
			|| !DeriveExchangedKeys(invite.Invite(), own, guest_key, own.pub, mark, hello.guest_nonce, host_nonce, fresh)))
		return;
	g->keys = has_key ? fresh.session : DeriveSessionKeys(invite.Invite(), hello.guest_nonce, host_nonce);
	g->line_certain = has_key;
	g->hello_mark = mark;
	g->created_ms = now_ms;
	g->last_rx_ms = now_ms;
	g->want = hello.want;
	g->controller = hello.controller;
	g->battery = hello.battery;
	g->player_id = hello.player_id;
	g->supporter = SupporterOf(hello);
	g->wears = WearsOf(hello, g->supporter);
	g->avatar = hello.avatar;
	g->look = hello.look;
	g->skin_ok = false;
	g->ownership_proof = hello.ownership_proof;
	g->ownership_sig = hello.ownership_sig;
	g->hello_nonce = hello.guest_nonce;
	g->media = hello.media & kMediaOwnMask;
	g->can_control = StartsInControl(hello.player_id);
	g->key_mouse_allowed = hello.player_id && key_mouse_players.count(hello.player_id);
	g->auto_picture = AutoPicture(config.auto_picture);
	g->network = from.Network();
	g->resend = budgets_left.Take(g->network, now_ms);
	ApplyTicket(*g, hello, now_ms);
	if(hello.player_id && g->ticket.empty())
		LetIn(hello.player_id);

	WelcomePayload welcome;
	welcome.guest_nonce = hello.guest_nonce;
	welcome.host_nonce = host_nonce;
	welcome.conn_id = g->conn_id;
	welcome.slot = g->slot;
	welcome.host_name = config.name;
	welcome.stream = stream;
	welcome.audio = audio;
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteWelcome(w, welcome);
	if(has_key && (!AppendAnswerProof(body, PacketType::Welcome, mark, &own.pub, &invite) || !ConfirmAnswer(body, fresh.confirm)))
		return;
	if(!SealHandshakePacket(welcome_key, PacketType::Welcome, body.data(), body.size(), g->welcome_packet))
		return;

	if(!other_words)
		seen_nonces.push_back(hello.guest_nonce);
	if(seen_nonces.size() > kMaxSeenNonces)
		seen_nonces.pop_front();

	socket.SendTo(g->welcome_packet.data(), g->welcome_packet.size(), from);
	uint32_t conn_id = g->conn_id;
	guests[conn_id] = std::move(g);
	(void)d;
}

bool Host::SignAnswer(PacketType type, std::vector<uint8_t> &body, const Key *hello,
		const std::string &network, uint64_t now_ms)
{
	// An older guest, or one that cannot check it: as ever
	if(!hello || !invite.Provable())
		return true;
	for(const SignedAnswer &a : signed_answers)
	{
		if(a.type == type && a.hello == *hello && a.body.size() > body.size() && std::equal(body.begin(), body.end(), a.body.begin()))
		{
			body = a.body;
			return true;
		}
	}
	if(!refusal_budget.Take(network, now_ms) || !AppendAnswerProof(body, type, *hello, nullptr, &invite))
		return false;
	signed_answers.push_back({ *hello, type, body });
	if(signed_answers.size() > kMaxSignedAnswers)
		signed_answers.pop_front();
	return true;
}

void Host::HandlePacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d)
{
	// With a relay, this socket only talks to the relay: guests reach the session there
	if(relay_on)
	{
		HandleRelayPacket(data, size, from, now_ms, d);
		return;
	}
	if(holds_back)
		return; // strangers hold the key: this computer is not here for them
	// A STUN server telling this socket's address on the internet
	if(meet_on && stun.Handle(data, size, from, now_ms))
		return;

	PacketHeader header;
	if(!ParseHeader(data, size, header))
		return;
	if(header.type == PacketType::Hello)
	{
		HandleHello(data, size, header, from, now_ms, d);
		return;
	}
	if(header.version != kProtocolVersion)
		return;
	auto it = guests.find(header.conn_id);
	if(it == guests.end())
		return;
	Guest &g = *it->second;
	if(g.web_peer || g.relay_peer)
		return; // a guest in a browser or behind the relay is not reached over this socket

	std::vector<uint8_t> payload;
	if(!OpenPacket(g.keys.guest_to_host, data, size, payload))
		return;
	if(!g.replay.Accept(header.counter))
		return;

	// Authenticated and fresh: follow the guest if its address changed (NAT rebinding, network switch)
	g.addr = from;
	g.last_rx_ms = now_ms;

	if(!g.confirmed)
		ConfirmGuest(g, now_ms, d);
	HandleGuestPacket(g, header.type, payload.data(), payload.size(), now_ms, d);
}

Host::Room Host::RoomFor(const HelloPayload &hello, uint8_t &highest)
{
	const bool big = (hello.abilities & kAbilityBigRooms) != 0;
	bool older_in = false;
	uint8_t top = 0;
	for(auto &entry : guests)
	{
		older_in = older_in || !entry.second->big_rooms;
		top = std::max(top, entry.second->slot);
	}
	size_t limit = config.max_guests;
	highest = static_cast<uint8_t>(std::min(config.max_guests, kRoomGuests));
	if(!big || older_in)
	{
		// A room of kRoomSizeDirect, the host with them, at places an older app reads
		limit = std::min(limit, kRoomGuestsDirect);
		highest = static_cast<uint8_t>(std::min<size_t>(highest, kRoomGuestsDirect));
		// It would not read who sits there, nor what they say
		if(!big && (guests.size() >= kRoomGuestsDirect || top > kRoomGuestsDirect) && config.max_guests > kRoomGuestsDirect)
			return Room::TooLargeForItsApp;
	}
	return guests.size() < limit ? Room::Fits : Room::Full;
}

uint8_t Host::FreeSlot(uint8_t preferred, uint8_t highest)
{
	if(preferred && preferred <= highest && !FindBySlot(preferred))
		return preferred;
	for(uint8_t slot = 1; slot <= highest; slot++)
	{
		if(!FindBySlot(slot))
			return slot;
	}
	return 0;
}

void Host::ConfirmGuest(Guest &g, uint64_t now_ms, Deferred &d)
{
	g.confirmed = true;
	g.awaiting_key = true;
	// For the meeting point's totals: each friend once per room, however often they come back
	const bool first_friend = !had_friend;
	had_friend = true;
	if((!g.player_id || counted_friends.insert(g.player_id).second) && meet_worker)
		meet_worker->Tell(1, first_friend, 0);
	mixer.SetSource(g.slot, PadState(), now_ms);
	mixer.SetMask(g.slot, GuestMask(g));
	if(std::find(turn_order.begin(), turn_order.end(), g.slot) == turn_order.end())
		turn_order.push_back(g.slot);
	d.guests_changed = true;
	if(g.browser)
		d.logs.push_back(g.name + " joined from a web browser" + (g.web_address.empty() ? std::string() : " at " + g.web_address)
			+ (g.relay_peer ? " through the relay" : ""));
	else if(g.relay_peer)
		d.logs.push_back(g.name + " joined through the relay" + (g.web_address.empty() ? std::string() : " from " + g.web_address));
	else
		d.logs.push_back(g.name + " joined from " + g.addr.ToString());
	blobs.Want(g.avatar);
	if(g.look.kind == LookKind::Skin)
	{
		// Another player may have brought the same skin already: then whether it is this one's
		if(blobs.Has(g.look.skin))
		{
			BlobData data = blobs.Get(g.look.skin.hash);
			g.skin_ok = data && SkinOwned(g, *data, static_cast<int64_t>(std::time(nullptr)));
			if(!g.skin_ok)
			{
				g.look = PlayerLook();
				d.logs.push_back(g.name + "'s controller skin is not theirs (no proof that it was bought): it is not shown");
			}
		}
		else if(config.skin_public_key.empty())
			g.look = PlayerLook();
		else
			blobs.Want(g.look.skin);
	}
	if(g.want & kWantVideo)
	{
		SendVideoConfig(g);
		RequestKeyframeFor(g, now_ms, d);
	}
	state_seq++;
	BroadcastState(now_ms);
	// What was said lately, so that the newcomer knows what the others are talking about
	size_t skip = chat_log.size() > kChatHistorySize ? chat_log.size() - kChatHistorySize : 0;
	for(size_t i = skip; i < chat_log.size(); i++)
		SendChatTo(g, chat_log[i].seq, now_ms, true);
	// And who read how far, and the reactions to it
	for(const auto &read : chat_marks.read)
	{
		ChatMark m;
		m.kind = ChatMarkKind::Read;
		m.slot = read.first;
		m.seq = read.second;
		SendMarkTo(g, m, now_ms);
	}
	for(const auto &message : chat_marks.reactions)
	{
		for(const auto &kind : message.second)
		{
			for(uint8_t slot : kind.second)
			{
				ChatMark m;
				m.kind = ChatMarkKind::Reaction;
				m.slot = slot;
				m.seq = message.first;
				m.emoji = kind.first;
				SendMarkTo(g, m, now_ms);
			}
		}
	}
}

bool Host::HandleGuestPacket(Guest &g, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d)
{
	ByteReader r(payload, size);
	switch(type)
	{
		case PacketType::Input: {
			uint32_t seq = r.U32();
			PadState state;
			if(!r.ok() || !ReadPadState(r, state))
				break;
			if(g.have_input && static_cast<int32_t>(seq - g.last_input_seq) <= 0)
				break; // older than what we already have
			g.have_input = true;
			g.last_input_seq = seq;
			// Each on a controller of their own: a guest's input changes no mix, but its controller
			if(mixer.Mode() == MixMode::EachOwn && state != mixer.Raw(g.slot, now_ms))
				d.input_changed = true;
			mixer.SetSource(g.slot, state, now_ms);
			break;
		}
		case PacketType::ModeSwitchUp: {
			// Only where the host lets guests switch the game computer, and not while it goes from
			// one mode to the other (as the guests are told: WriteStreamInfo); asked a few times
			const uint8_t mode = r.U8();
			const bool going = stream.gc_switching == 1 || stream.gc_switching == 2;
			if(r.ok() && (mode == 1 || mode == 2) && stream.gc_mode_for_guests != 0 && !going && g.confirmed
				&& !d.mode_switch)
			{
				d.mode_switch = mode;
				d.mode_switch_slot = g.slot;
				d.mode_switch_name = g.name;
			}
			break;
		}
		case PacketType::MusicNowUp: {
			// A guest's own music, where the host lets guests play to the room: the last who starts plays
			MusicNow m;
			if(!ReadMusicNow(r, m) || !g.confirmed)
				break;
			if(m.kind == kMusicNone || !guests_play_music)
			{
				if(dj_slot == g.slot)
					EndDj(d, now_ms);
				break;
			}
			const bool started = dj_slot != g.slot;
			if(started)
			{
				dj_slot = g.slot;
				d.dj_changed = true;
				d.dj_slot = g.slot;
				d.dj_name = g.name;
			}
			// Its cover: asked for from it, handed out once it is here
			const bool cover_here = blobs.HasPicture(m.cover);
			if(m.cover.Valid() && !cover_here && !(g.dj_cover.hash == m.cover.hash && g.dj_cover.size == m.cover.size))
			{
				g.dj_cover = m.cover;
				blobs.Want(m.cover);
			}
			MusicNow now = m;
			now.dj = g.slot;
			now.cover = cover_here ? m.cover : BlobRef();
			now.guests_control = false;
			const bool changed = started || now.kind != music_now.kind || now.playing != music_now.playing
				|| now.track != music_now.track || now.title != music_now.title || now.artist != music_now.artist
				|| now.cover.hash != music_now.cover.hash || now.cover.size != music_now.cover.size;
			music_now = now;
			music_now_set_ms = now_ms;
			music_now_quiet_until_ms = 0;
			if(changed)
				SendMusicNow(now_ms);
			d.dj_now_changed = true;
			d.dj_now = now;
			break;
		}
		case PacketType::MusicUp: {
			// The music of the guest that plays to the room: on to everybody else who listens, and to the host
			const uint32_t seq = r.U32();
			if(!r.ok() || r.remaining() == 0 || r.remaining() > kMaxPayload - 4 || !g.confirmed || dj_slot == 0 || g.slot != dj_slot)
				break;
			if(g.music_up_any && static_cast<int32_t>(seq - g.music_up_seq) <= 0)
				break; // late or twice
			g.music_up_any = true;
			g.music_up_seq = seq;
			std::vector<uint8_t> payload;
			payload.reserve(r.remaining() + 4);
			ByteWriter w(payload);
			w.U32(++music_seq);
			w.Bytes(r.cursor(), r.remaining());
			std::vector<Guest *> to;
			for(auto &entry : guests)
			{
				Guest &other = *entry.second;
				if(other.confirmed && other.slot != g.slot && (other.want & kWantMusic))
					to.push_back(&other);
			}
			if(!to.empty())
				SendToEach(to, PacketType::Music, payload);
			d.dj_frames.emplace_back(r.cursor(), r.cursor() + r.remaining());
			break;
		}
		case PacketType::MusicControlUp: {
			// Only where the host lets guests, and each press once (it comes a few times)
			MusicControl c;
			if(!ReadMusicControl(r, c) || !g.confirmed || !music_now.guests_control || music_now.kind != kMusicFiles)
				break;
			if(g.music_control_any && c.seq == g.music_control_seq)
				break;
			g.music_control_any = true;
			g.music_control_seq = c.seq;
			d.music_controls.emplace_back(g.slot, g.name, c);
			break;
		}
		case PacketType::QueueControlUp: {
			// Only from the guest the host lets run the viewer queue, and each press once (it comes a few times)
			QueueControl c;
			if(!ReadQueueControl(r, c) || !g.confirmed || g.slot == 0 || g.slot != queue_manager)
				break;
			if(std::find(g.queue_seqs.begin(), g.queue_seqs.end(), c.seq) != g.queue_seqs.end())
				break;
			g.queue_seqs.push_back(c.seq);
			if(g.queue_seqs.size() > 32)
				g.queue_seqs.pop_front();
			d.queue_controls.emplace_back(g.slot, g.name, std::move(c));
			break;
		}
		case PacketType::WakeUp: {
			// Only while the console sleeps, and only where the host lets guests wake it
			if(config.guests_may_wake && stream.console_asleep && g.confirmed && !d.wake_requested)
			{
				d.wake_requested = true;
				d.wake_slot = g.slot;
				d.wake_name = g.name;
			}
			break;
		}
		case PacketType::KeyMouse: {
			uint32_t seq = r.U32();
			KeyMouseState state;
			if(!r.ok() || !ReadKeyMouseState(r, state))
				break;
			if(g.have_key_mouse && static_cast<int32_t>(seq - g.last_key_mouse_seq) <= 0)
				break; // older than what we already have, or the same again
			KeyMouseUpdate u;
			u.slot = g.slot;
			// The first one only says where its totals start
			if(g.have_key_mouse)
			{
				u.dx = state.move_x - g.key_mouse.move_x;
				u.dy = state.move_y - g.key_mouse.move_y;
				u.wheel_y = state.wheel_y - g.key_mouse.wheel_y;
				u.wheel_x = state.wheel_x - g.key_mouse.wheel_x;
			}
			const bool was_desktop = g.have_key_mouse && g.desktop_allowed && g.key_mouse.absolute;
			const bool had_game = g.have_key_mouse && !was_desktop;
			g.have_key_mouse = true;
			g.last_key_mouse_seq = seq;
			g.key_mouse = state;
			u.state = state;
			// The pointer over the picture only from a guest that may control this computer
			u.desktop = g.desktop_allowed && state.absolute;
			if(!g.desktop_allowed)
				u.state.absolute = false;
			// From the game to the computer or back: what one of them held is let go of there
			if(was_desktop != u.desktop && (was_desktop || had_game))
			{
				KeyMouseUpdate gone;
				gone.slot = g.slot;
				gone.gone = true;
				gone.desktop = was_desktop;
				d.key_mouse.push_back(gone);
			}
			if(KeyMouseGoes(g) || u.desktop)
				d.key_mouse.push_back(u);
			break;
		}
		case PacketType::Ping: {
			uint32_t ping_id = r.U32();
			uint64_t sent_us = r.U64();
			uint8_t want = r.U8() & kWantMask;
			uint16_t rtt = r.U16();
			if(!r.ok())
				break;
			ControllerKind kind = ControllerKindFromWire(r.U8());
			uint8_t media = r.U8() & kMediaOwnMask;
			uint8_t battery = r.U8();
			if(!r.ok())
				break;
			// Newer guests add their Twitch login; older ones end here
			std::string twitch;
			bool twitch_read = false;
			if(r.remaining() > 0)
			{
				twitch = r.Str8();
				twitch_read = r.ok();
				if(!r.ok() || !ValidTwitchLogin(twitch))
					twitch.clear();
			}
			// From 0.8.3 how much of the picture it loses on the way: parity for it, if it can use it
			if(twitch_read && r.remaining() >= 2)
			{
				const uint16_t loss = r.U16();
				if(r.ok() && loss <= 1000)
				{
					g.loss_permille = loss;
					g.parity_group = g.video_parity && !g.web_peer ? VideoParityGroupFor(loss, g.parity_group) : 0;
				}
			}
			if(twitch != g.twitch)
			{
				g.twitch = twitch;
				d.guests_changed = true;
			}
			g.rtt_ms = rtt;
			if(kind != g.controller || media != g.media || battery != g.battery)
			{
				g.battery = battery;
				if((g.media & kMediaCamera) && !(media & kMediaCamera))
				{
					g.cam.Reset();
					g.cam_rate.Reset();
				}
				g.controller = kind;
				g.media = media;
				d.guests_changed = true;
				state_seq++;
				BroadcastState(now_ms);
			}
			if(want != g.want)
			{
				bool video_turned_on = (want & kWantVideo) && !(g.want & kWantVideo);
				g.want = want;
				d.guests_changed = true;
				if(video_turned_on)
				{
					g.awaiting_key = true;
					SendVideoConfig(g);
					RequestKeyframeFor(g, now_ms, d);
				}
			}
			std::vector<uint8_t> pong;
			ByteWriter w(pong);
			w.U32(ping_id);
			w.U64(sent_us);
			SendToGuest(g, PacketType::Pong, pong);
			break;
		}
		case PacketType::VoiceUp: {
			uint32_t seq = r.U32();
			if(!r.ok() || r.remaining() == 0 || r.remaining() > kMaxVoiceFrameSize)
				break;
			if(g.silenced || !g.voice_seq.Accept(seq, now_ms))
				break;
			// To everybody else as it is, under the speaker's own numbering
			std::vector<uint8_t> out;
			out.reserve(5 + r.remaining());
			ByteWriter w(out);
			w.U8(g.slot);
			w.U32(seq);
			w.Bytes(r.cursor(), r.remaining());
			std::vector<Guest *> to;
			for(auto &entry : guests)
			{
				Guest &other = *entry.second;
				if(&other != &g && other.confirmed && (other.want & kWantVoice))
					to.push_back(&other);
			}
			SendToEach(to, PacketType::Voice, out);
			d.voice.emplace_back(g.slot, std::vector<uint8_t>(r.cursor(), r.cursor() + r.remaining()));
			break;
		}
		case PacketType::CamUp: {
			CamFragmentHeader h;
			// Only while it says that its webcam is on, and a few pictures a second; the host may not
			// pass this one's on at all
			if(g.cam_blocked || !(g.media & kMediaCamera) || !ReadCamFragmentHeader(r, h) || !g.cam_rate.Accept(h.frame_seq, now_ms))
				break;
			// Passed on whole, once it is known to be a picture
			if(!g.cam.OnFragment(h, r.cursor(), r.remaining(), now_ms))
				break;
			const std::vector<uint8_t> &frame = g.cam.Frame();
			if(!IsSaneImage(frame.data(), frame.size(), kMaxCamSide))
				break;
			std::vector<Guest *> to;
			for(auto &entry : guests)
			{
				Guest &other = *entry.second;
				if(&other != &g && other.confirmed && (other.want & kWantCams))
					to.push_back(&other);
			}
			SendCamFrame(to, g.slot, h.frame_seq, frame.data(), frame.size());
			d.cams.emplace_back(g.slot, frame);
			break;
		}
		case PacketType::Nack:
			HandleNack(g, payload, size, now_ms, d);
			break;
		case PacketType::ChatUp:
			HandleChatUp(g, r, now_ms, d);
			break;
		case PacketType::ChatAck: {
			uint32_t seq = r.U32();
			if(r.ok())
				g.chat_pending.erase(seq);
			break;
		}
		case PacketType::ChatSeen: {
			const uint32_t seq = r.U32();
			if(!r.ok() || !g.confirmed || seq == 0 || seq > chat_seq)
				break;
			const auto at = chat_marks.read.find(g.slot);
			if(at != chat_marks.read.end() && at->second >= seq)
				break;
			ChatMark m;
			m.kind = ChatMarkKind::Read;
			m.slot = g.slot;
			m.seq = seq;
			ChangeMark(m, now_ms, d);
			break;
		}
		case PacketType::ChatReactUp: {
			ChatReaction react;
			if(!ReadChatReaction(r, react) || !g.confirmed)
				break;
			// Only messages still in the log
			if(std::none_of(chat_log.begin(), chat_log.end(), [&](const ChatMessage &m) { return m.seq == react.seq; }))
				break;
			ChatMark m;
			m.kind = ChatMarkKind::Reaction;
			m.slot = g.slot;
			m.seq = react.seq;
			m.on = react.on && ReactionAllowed(react.seq, g.slot, react.emoji);
			m.emoji = react.emoji;
			// Nothing changed (it came again, or it is over the limits): this guest is told how it
			// stands, so that it stops sending it
			if(!ChangeMark(m, now_ms, d))
				SendMarkTo(g, m, now_ms);
			break;
		}
		case PacketType::ChatMarkAck: {
			const uint32_t mark = r.U32();
			if(r.ok())
				g.mark_pending.erase(mark);
			break;
		}
		case PacketType::NewKeyAck: {
			const uint32_t number = r.U32();
			if(r.ok() && number == new_key_number)
				g.new_key_since_ms = 0;
			break;
		}
		case PacketType::ChatDeleteUp: {
			const uint32_t seq = r.U32();
			if(!r.ok() || seq == 0 || !g.confirmed)
				break;
			DeleteFromLog(seq, g.slot, &g, now_ms, d);
			break;
		}
		case PacketType::ControlUp:
			HandleControlUp(g, r, now_ms, d);
			break;
		case PacketType::KeyframeRequest:
			if(g.want & kWantVideo)
				PictureBroke(g, now_ms, d);
			break;
		case PacketType::PictureUp: {
			PictureRequest request;
			if(!ReadPictureRequest(r, request) || !g.confirmed)
				break;
			const bool first = !g.picture_known;
			const bool auto_again = request.choice == PictureChoice::Auto
				&& (first || g.picture_request.choice != PictureChoice::Auto);
			g.picture_known = true;
			g.picture_request = request;
			if(auto_again)
				g.auto_picture.Reset(now_ms);
			g.auto_picture.SetCannotDecode((request.flags & kPictureCannotDecodeOriginal) != 0, now_ms);
			UpdatePicture(g, now_ms, d);
			// Answered at once, so that it stops asking
			g.picture_dirty = true;
			if(first)
				d.guests_changed = true;
			break;
		}
		case PacketType::BlobRequest: {
			BlobHash hash;
			uint16_t index;
			if(!ReadBlobRequest(r, hash, index))
				break;
			if(!g.resend.TakeBlobChunk(now_ms))
				break;
			BlobData data = blobs.Get(hash);
			if(!data)
				data = chat_blobs.Get(hash);
			std::vector<uint8_t> chunk;
			if(data && BuildBlobChunk(hash, *data, index, chunk))
				SendToGuest(g, PacketType::BlobChunk, chunk);
			break;
		}
		case PacketType::BlobChunk: {
			BlobChunkHeader chunk;
			if(!ReadBlobChunkHeader(r, chunk))
				break;
			// The cover of the music it plays to the room
			if(g.slot == dj_slot && g.dj_cover.Valid() && chunk.hash == g.dj_cover.hash)
			{
				if(blobs.OnChunk(chunk, r.cursor(), r.remaining()) && blobs.HasPicture(g.dj_cover))
				{
					music_now.cover = g.dj_cover;
					SendMusicNow(now_ms);
					d.dj_now_changed = true;
					d.dj_now = music_now;
					d.dj_now.dj = dj_slot;
				}
				break;
			}
			// A guest can only hand in its own picture, its own skin, or the preview picture of a message it wrote
			const bool own_skin = g.look.kind == LookKind::Skin && !g.skin_ok && chunk.hash == g.look.skin.hash;
			if(own_skin)
			{
				if(!blobs.OnChunk(chunk, r.cursor(), r.remaining()))
					break;
				// Complete: the others hear of it only if it is the project's, and only of those whose it is
				BlobData data = blobs.Get(chunk.hash);
				const bool good = data && CheckSkinFile(*data, config.skin_public_key) == SkinCheck::Valid;
				if(!good)
					blobs.Forget(chunk.hash);
				const int64_t now_s = static_cast<int64_t>(std::time(nullptr));
				for(auto &entry : guests)
				{
					Guest &other = *entry.second;
					if(other.look.kind == LookKind::Skin && other.look.skin.hash == chunk.hash)
					{
						const bool owned = good && SkinOwned(other, *data, now_s);
						other.skin_ok = owned;
						if(!owned)
							other.look = PlayerLook();
						if(good && !owned)
							d.logs.push_back(other.name + "'s controller skin is not theirs (no proof that it was bought): it is not shown");
					}
				}
				if(!good)
					d.logs.push_back(g.name + "'s controller skin is not one of the project's: it is not shown");
				d.guests_changed = true;
				state_seq++;
				BroadcastState(now_ms);
				break;
			}
			if(!g.avatar.Valid() || chunk.hash != g.avatar.hash)
			{
				auto from = chat_blob_from.find(chunk.hash);
				if(from == chat_blob_from.end() || from->second != g.conn_id || !chat_blobs.Wanted(chunk.hash))
					break;
				if(chat_blobs.OnChunk(chunk, r.cursor(), r.remaining()))
				{
					BlobRef ref;
					ref.hash = chunk.hash;
					ref.size = static_cast<uint16_t>(chunk.total_size);
					d.chat_images.push_back(ref);
				}
				break;
			}
			if(blobs.OnChunk(chunk, r.cursor(), r.remaining()))
			{
				if(!blobs.HasPicture(g.avatar))
				{
					d.logs.push_back(g.name + "'s picture is no JPEG, PNG or WebP of a usual size: it is not shown");
					break;
				}
				// Complete: from now on the others are told about it
				d.guests_changed = true;
				state_seq++;
				BroadcastState(now_ms);
			}
			break;
		}
		case PacketType::FriendProof:
			HandleFriendProof(g, payload, size, now_ms, d);
			break;
		case PacketType::EmoteUp: {
			EmoteUp up;
			if(!ReadEmoteUp(r, up) || !g.confirmed)
				break;
			// Each once (it comes twice), at most one a second (a little early for packets on the way)
			if(g.have_emote && (up.id == g.last_emote_id || now_ms - g.last_emote_ms + kEmoteGapSlackMs < kEmoteGapMs))
				break;
			// A pack of its own: free, every pack for a supporter (but an earned one: Kindred), or one it proves
			// it owns in this session
			if(up.pack != kFreeEmotePack && !(g.supporter && !EmotePackEarned(up.pack)) && !g.emote_packs.count(up.pack))
			{
				const int64_t now_s = static_cast<int64_t>(WallClockMs() / 1000);
				if(config.proof_public_key.empty()
					|| !CheckEmoteProof(up.proof, up.sig, g.guest_nonce, up.pack, config.proof_public_key, now_s))
					break;
				if(g.emote_packs.size() < 64)
					g.emote_packs.insert(up.pack);
			}
			g.have_emote = true;
			g.last_emote_id = up.id;
			g.last_emote_ms = now_ms;
			Emote e;
			e.slot = g.slot;
			e.id = up.id;
			e.pack = up.pack;
			e.index = up.index;
			PassEmote(e, now_ms, d);
			break;
		}
		case PacketType::ClipUp: {
			// A guest saved a clip: everybody is told, each once, and nobody is flooded with it
			ClipNews news;
			if(!ReadClipUp(r, news) || !g.confirmed)
				break;
			if(g.have_clip && (news.id == g.last_clip_id || now_ms - g.last_clip_ms < 2000))
				break;
			g.have_clip = true;
			g.last_clip_id = news.id;
			g.last_clip_ms = now_ms;
			news.slot = g.slot;
			std::vector<uint8_t> told;
			ByteWriter w(told);
			WriteClipNews(w, news);
			PassNews(PacketType::Clip, told, now_ms);
			d.clips.push_back(news);
			break;
		}
		case PacketType::StatsUp: {
			// How the picture arrives and plays there, for the host's statistics of its guests
			StatsReport report;
			if(!ReadStatsReport(r, report))
				break;
			for(uint8_t t : report.frame_times)
				g.frame_times.push_back(t);
			while(g.frame_times.size() > kGuestFrameTimesKept)
				g.frame_times.pop_front();
			g.report = std::move(report);
			g.report.frame_times.clear(); // kept in frame_times
			g.have_report = true;
			g.report_ms = now_ms;
			break;
		}
		case PacketType::Bye:
		{
			// Only what this host allowed and told the guest it may ask for: the last one out
			bool sleep = MaySleep(g) && size >= 1
				&& payload[0] == static_cast<uint8_t>(ByeReason::Sleep);
			if(sleep && !d.sleep_requested)
			{
				d.sleep_requested = true;
				d.sleep_slot = g.slot;
				d.sleep_name = g.name;
			}
			RemoveGuest(g.conn_id, d, sleep ? "left and asked for the console to sleep" : "left");
			return false; // g is gone
		}
		default:
			break;
	}
	return true;
}

void Host::HandleNack(Guest &g, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d)
{
	if(!(g.want & kWantVideo))
		return;
	std::vector<NackEntry> entries;
	ByteReader r(payload, size);
	if(!ReadNack(r, entries))
		return;
	size_t budget = kMaxRetransmitFragmentsPerNack;
	std::vector<uint8_t> fragment;
	// To a guest that says it loses a lot, every answer goes out twice: it costs only what is lost, again
	const bool lossy = g.loss_permille != 0xffff && g.loss_permille >= kLossyPermille;
	// What it lost, for Auto: a whole frame counts as its fragments where they are known
	uint32_t asked = 0;
	for(const NackEntry &e : entries)
	{
		const FrameCache::Entry *entry = steps[static_cast<size_t>(FrameStep(e.frame_seq))].cache.Find(e.frame_seq);
		asked += e.fragments.empty() ? (entry ? VideoFragmentCount(entry->data->size()) : 1)
			: static_cast<uint32_t>(e.fragments.size());
		if(!entry)
			continue; // too old; the guest will ask for a key frame
		// The second copies after all the first ones: a burst that takes one should not take both
		std::vector<uint16_t> again;
		auto one = [&](uint32_t i) {
			if(!budget || !BuildVideoFragment(*entry, i, true, fragment))
				return;
			const uint32_t copies = g.resend.Answer(e.frame_seq, static_cast<uint16_t>(i), fragment.size(), lossy, now_ms);
			if(!copies)
				return;
			budget -= std::min<size_t>(budget, copies);
			SendToGuest(g, PacketType::Video, fragment);
			if(copies == 2)
				again.push_back(static_cast<uint16_t>(i));
		};
		if(e.fragments.empty())
		{
			const uint32_t count = VideoFragmentCount(entry->data->size());
			for(uint32_t i = 0; i < count && budget; i++)
				one(i);
		}
		else
		{
			for(uint16_t i : e.fragments)
				one(i);
		}
		for(uint16_t i : again)
		{
			if(BuildVideoFragment(*entry, i, true, fragment))
				SendToGuest(g, PacketType::Video, fragment);
		}
		if(!budget)
			break;
	}
	g.auto_picture.OnNack(asked);
	if(g.resend.TakeRefused())
	{
		// More than can be sent again: a new start helps this guest sooner
		PictureBroke(g, now_ms, d);
		if(g.resend.KeepsAsking(now_ms))
			LogKeepsAsking(g, d);
	}
}

void Host::PictureBroke(Guest &g, uint64_t now_ms, Deferred &d)
{
	// Auto hears of it once, until a key frame has reached it again
	if(!g.restart_counted)
	{
		g.restart_counted = true;
		g.auto_picture.OnRestart(now_ms);
	}
	RequestKeyframeFor(g, now_ms, d);
}

void Host::LogKeepsAsking(Guest &g, Deferred &d)
{
	if(g.keeps_asking_logged)
		return;
	g.keeps_asking_logged = true;
	d.logs.push_back(g.name + " keeps asking for more of the picture again than their line can explain:"
		" they get a new key frame instead of the rest");
}

void Host::UpdateControl(uint64_t now_ms, Deferred &d)
{
	FixControl(now_ms);
	PadState mix = mixer.Mix(now_ms);
	if(mix != last_reported_mix)
	{
		last_reported_mix = mix;
		d.input_changed = true;
	}

	bool changed = false;
	bool host_control = mixer.InControl(InputMixer::kHostSource);
	if(host_control != host_in_control)
	{
		host_in_control = host_control;
		changed = true;
	}
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		bool control = g.confirmed && g.can_control && mixer.InControl(g.slot);
		if(control != g.in_control)
		{
			g.in_control = control;
			changed = true;
		}
	}
	if(changed)
	{
		state_seq++;
		BroadcastState(now_ms);
		d.guests_changed = true;
	}
}

void Host::Tick(uint64_t now_ms, Deferred &d)
{
	TickPending(now_ms, d);
	std::vector<uint32_t> timed_out;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.confirmed)
		{
			if(now_ms - g.created_ms > kUnconfirmedTimeoutMs)
				timed_out.push_back(entry.first);
		}
		else if(now_ms - g.last_rx_ms > config.guest_timeout_ms)
			timed_out.push_back(entry.first);
	}
	for(uint32_t conn_id : timed_out)
		RemoveGuest(conn_id, d, "timed out");

	for(size_t i = 0; i < kPictureSteps; i++)
	{
		StepVideo &s = steps[i];
		if(s.keyframe_pending && now_ms - s.last_keyframe_request_ms >= config.keyframe_min_interval_ms)
		{
			s.keyframe_pending = false;
			s.keyframe_outstanding = true;
			s.last_keyframe_request_ms = now_ms;
			if(i == static_cast<size_t>(PictureStep::Original))
				d.keyframe_needed = true;
			else
				d.smaller_keyframe_needed = true;
		}
	}
	TickPictures(now_ms, d);

	TickTurns(now_ms, d);
	UpdateControl(now_ms, d);
	SendInputs(now_ms);
	PollBlobs(now_ms);
	ResendChats(now_ms);
	TickNewKey(now_ms);
	RepeatEmotes(now_ms);
	// What the room's music is: again every two seconds, for those who came later or lost it (also
	// that guests may play their own, while nothing plays)
	if((music_now.kind != kMusicNone || !music_jam.empty() || guests_play_music || now_ms < music_now_quiet_until_ms)
		&& now_ms - music_now_sent_ms >= 2000)
		SendMusicNow(now_ms);
	TickFriendCheck(now_ms);
	// How the viewer queue is, to the guest that runs it: every second (its clocks go on)
	if(queue_manager != 0 && now_ms - queue_now_sent_ms >= 1000)
		SendQueueNow(now_ms);

	// Right after a change the state goes out a few times in quick succession, so that
	// a lost packet does not leave a controller rumbling for long
	uint32_t interval = now_ms < fast_state_until_ms ? kFastStateIntervalMs : config.state_interval_ms;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed && now_ms - g.last_state_ms >= interval)
			SendState(g, now_ms);
	}

	if(relay_on)
		TickRelay(now_ms, d);
	if(meet_on)
		TickMeet(now_ms, d);
	if(web)
		TickWeb(now_ms, d);
}

// ------------------------------------------------------------------ joining without a forwarded port

void Host::AwaitFriend(uint64_t peer_id, uint64_t now_ms)
{
	if(waiting_since.size() >= kMaxWaiting)
		waiting_since.erase(waiting_since.begin());
	waiting_since.emplace(peer_id, now_ms);
}

void Host::TickUnreached(uint64_t now_ms, Deferred &d)
{
	for(auto it = waiting_since.begin(); it != waiting_since.end();)
	{
		// A Hello since then: they got through (whether let in or not)
		if(last_hello_ms >= it->second)
		{
			it = waiting_since.erase(it);
			continue;
		}
		if(ElapsedMs(now_ms, it->second) < config.meet.unreached_ms)
		{
			++it;
			continue;
		}
		it = waiting_since.erase(it);
		if(last_unreached_ms == 0 || ElapsedMs(now_ms, last_unreached_ms) >= kUnreachedEveryMs)
		{
			last_unreached_ms = now_ms;
			d.friend_unreached = true;
			if(meet_worker)
				meet_worker->Tell(0, false, 1);
			d.logs.push_back("A friend found this host at the meeting point, but nothing of theirs arrived: the two routers could not connect");
		}
	}
}

void Host::TickMeet(uint64_t now_ms, Deferred &d)
{
	if(relay_on)
	{
		waiting_since.clear();
		TickMeetRelay(now_ms, d);
		return;
	}
	if(holds_back)
		return; // the note that is there names the relay, and stays until there is a new key
	TickUnreached(now_ms, d);
	std::vector<Address> servers;
	if(stun_resolver.Take(servers))
	{
		if(servers.empty())
			d.logs.push_back("The STUN server could not be found: friends are not told this computer's address on the internet");
		stun.SetServers(servers);
	}
	stun.Tick(socket, now_ms);

	// The note says where friends should send to. It is written again when an address in it changes.
	bool first_due = !have_note && (stun.Public().IsValid() || config.meet.stun_servers.empty()
		|| ElapsedMs(now_ms, meet_started_ms) >= kFirstNoteWaitMs);
	bool check_due = have_note && (stun.Generation() != note_stun_generation
		|| ElapsedMs(now_ms, note_checked_ms) >= kOwnAddressCheckMs);
	if(first_due || check_due)
	{
		note_stun_generation = stun.Generation();
		note_checked_ms = now_ms;
		MeetNote note;
		note.role = MeetRole::Host;
		note.peer_id = meet_id;
		note.candidates = GatherCandidates(stun, socket, config.meet.own_addresses);
		if(!have_note || !note.SameAddresses(last_note))
		{
			note.seq = last_note.seq + 1;
			last_note = note;
			have_note = true;
			meet_worker->SetNote(note);
		}
	}

	// Sending to a guest's addresses makes this side's router let the guest's packets in
	for(auto it = punches.begin(); it != punches.end();)
	{
		if(now_ms >= it->until_ms)
		{
			it = punches.erase(it);
			continue;
		}
		if(now_ms >= it->next_ms)
		{
			it->next_ms = now_ms + kPunchIntervalMs;
			std::vector<uint8_t> body;
			ByteWriter w(body);
			w.U64(it->peer_id);
			std::vector<uint8_t> packet;
			if(SealHandshakePacket(welcome_key, PacketType::Punch, body.data(), body.size(), packet))
				socket.SendTo(packet.data(), packet.size(), it->to);
		}
		++it;
	}

	if(ElapsedMs(now_ms, reach_checked_ms) >= kReachCheckMs)
	{
		reach_checked_ms = now_ms;
		HostReach current = BuildReach();
		if(!(current == reach))
		{
			// Addresses stay out of the log: logs get passed around
			if(current.meet != reach.meet || current.meet_error != reach.meet_error)
			{
				if(current.meet == MeetState::Ok)
					d.logs.push_back("The meeting point answers: friends can find this session without a forwarded port");
				else if(current.meet == MeetState::Failed)
					d.logs.push_back("The meeting point cannot be asked (" + current.meet_error + "): friends need the forwarded port");
			}
			if(current.meet_taken && !reach.meet_taken)
				d.logs.push_back("Another host shares with this invite at the meeting point: friends do not find this one without a new invite");
			if(current.mapping != reach.mapping && current.mapping == PortMapping::PerDestination)
				d.logs.push_back("This router gives every connection a new port (symmetric NAT): only some friends get in without a forwarded port");
			if(current.mapping != reach.mapping && current.mapping == PortMapping::Stable)
				d.logs.push_back("This router keeps one port for the session: hole punching can work");
			reach = current;
			d.reach_changed = true;
		}
	}
}

HostReach Host::BuildReach()
{
	HostReach r;
	// Gone on without the relay: the app says why
	if(config.relay.Valid())
	{
		r.relay = trunk.state;
		r.relay_error = trunk.error;
		r.relay_refusal = trunk.refusal;
		r.relay_fallback = relay_fell_back;
		r.needs_new_key = holds_back;
		r.relay_max_kbps = trunk.state == RelayState::Ok ? trunk.max_kbps : 0;
	}
	r.meet = meet_worker ? meet_worker->State() : MeetState::Off;
	if(r.meet == MeetState::Failed)
		r.meet_error = meet_worker->Error();
	r.meet_taken = meet_worker && meet_worker->Taken();
	Address seen = stun.Public();
	if(seen.IsValid())
		r.public_address = seen.ToString();
	r.stun_silent = stun.GaveUp();
	r.mapping = stun.Mapping();
	return r;
}

HostReach Host::Reach()
{
	std::lock_guard<std::mutex> lock(mutex);
	return reach;
}

void Host::OnMeetNotes(const std::vector<MeetNote> &notes, const Secret &key)
{
	// With a relay the guests send to it, which nothing stands in front of
	if(relay_on)
		return;
	bool newcomer = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(holds_back)
			return; // a packet to them would show them this computer
		if(key != invite.Invite())
			return; // read in the room of an earlier invite, whose guests are not met any more
		uint64_t now_ms = NowMs();
		for(const MeetNote &note : notes)
		{
			if(note.role != MeetRole::Guest)
				continue;
			auto known = punched.find(note.peer_id);
			if(known != punched.end() && known->second == note.seq)
				continue; // this note has been acted on
			if(known == punched.end())
			{
				if(punched.size() >= kMaxPunchedGuests)
					punched.clear();
				newcomer = true;
				AwaitFriend(note.peer_id, now_ms);
			}
			punched[note.peer_id] = note.seq;
			for(const MeetCandidate &c : note.candidates)
			{
				bool running_already = false;
				for(Punching &p : punches)
				{
					if(p.peer_id == note.peer_id && p.to.SameEndpoint(c.address))
					{
						p.until_ms = now_ms + config.meet.punch_ms;
						running_already = true;
					}
				}
				if(running_already || punches.size() >= kMaxPunches)
					continue;
				Punching p;
				p.to = c.address;
				p.peer_id = note.peer_id;
				p.until_ms = now_ms + config.meet.punch_ms;
				p.next_ms = now_ms;
				punches.push_back(p);
			}
		}
	}
	if(newcomer && callbacks.on_log)
		callbacks.on_log("A friend is on the way in through the meeting point");
}

void Host::SendState(Guest &g, uint64_t now_ms)
{
	SessionState s;
	s.state_seq = state_seq;
	s.stream = stream;
	s.audio = audio;
	s.video_config_id = steps[static_cast<size_t>(g.step)].config_id;
	s.feedback = feedback;
	s.mix_mode = mixer.Mode();
	s.your_slot = g.slot;
	// A controller of its own: its own rumble and player number. The numbers count on from
	// the shared ones, so that a guest notices every change either way.
	auto own = guest_feedback.find(g.slot);
	if(s.mix_mode == MixMode::EachOwn && own != guest_feedback.end())
	{
		if(own->second.rumble)
		{
			s.feedback.rumble_seq = own->second.rumble_seq;
			s.feedback.rumble_left = own->second.rumble_left;
			s.feedback.rumble_right = own->second.rumble_right;
		}
		if(own->second.player_index)
		{
			s.feedback.player_index_seq = own->second.player_index_seq;
			s.feedback.player_index = own->second.index;
		}
	}

	Participant host;
	host.slot = 0;
	host.flags = static_cast<uint8_t>(kParticipantHost | kParticipantCanControl | kParticipantMaySleep
		| (host_in_control ? kParticipantInControl : 0) | (own_supporter ? kParticipantSupporter : 0));
	host.name = config.name;
	host.avatar = own_avatar;
	host.look = own_look;
	host.wears = config.own_wears;
	host.controller = config.controller;
	host.battery = config.battery;
	host.media = config.media;
	host.player = s.mix_mode == MixMode::EachOwn ? 1 : 0;
	s.participants.push_back(host);
	for(auto &entry : guests)
	{
		const Guest &other = *entry.second;
		if(!other.confirmed)
			continue;
		Participant p;
		p.slot = other.slot;
		p.flags = static_cast<uint8_t>((other.can_control ? kParticipantCanControl : 0) | (other.in_control ? kParticipantInControl : 0)
			| (MaySleep(other) ? kParticipantMaySleep : 0) | (KeyMouseGoes(other) ? kParticipantKeyMouse : 0)
			| (config.guests_may_wake ? kParticipantMayWake : 0) | (other.browser ? kParticipantWeb : 0)
			| (other.supporter ? kParticipantSupporter : 0));
		p.name = other.name;
		p.controller = other.controller;
		p.battery = other.battery;
		p.media = static_cast<uint8_t>(ShownMedia(other));
		if(s.mix_mode == MixMode::EachOwn)
		{
			auto player = guest_feedback.find(other.slot);
			if(player != guest_feedback.end() && player->second.player_index)
				p.player = static_cast<uint8_t>(player->second.index + 1);
		}
		// Only once it is here completely, or the others would ask for it in vain; and only a picture
		if(blobs.HasPicture(other.avatar))
			p.avatar = other.avatar;
		p.look = ShownLook(other);
		p.wears = other.wears;
		s.participants.push_back(p);
	}
	std::sort(s.participants.begin(), s.participants.end(),
		[](const Participant &a, const Participant &b) { return a.slot < b.slot; });
	s.has_control = true;
	s.control = BuildControl(now_ms);
	s.desktop = g.desktop_allowed;
	s.rights = static_cast<uint8_t>((g.cam_blocked ? kRightNoCamera : 0) | (g.chat_blocked ? kRightNoChat : 0)
		| (!g.ticket.empty() ? kRightFromQueue : 0));
	s.queue_manager = queue_manager;

	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteSessionState(w, s);
	SendToGuest(g, PacketType::State, payload);
	g.last_state_ms = now_ms;
}

void Host::BroadcastState(uint64_t now_ms)
{
	fast_state_until_ms = now_ms + kFastStateWindowMs;
	for(auto &entry : guests)
	{
		if(entry.second->confirmed)
			SendState(*entry.second, now_ms);
	}
}

void Host::SendVideoConfig(Guest &g)
{
	const StepVideo &s = steps[static_cast<size_t>(g.step)];
	if(!s.config_id)
		return;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	w.U16(s.config_id);
	w.Bytes(s.config.data(), s.config.size());
	SendToGuest(g, PacketType::VideoConfig, payload);
}

void Host::SetStreamInfo(const StreamInfo &info)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(stream == info)
		return;
	stream = info;
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetAudioHeader(const AudioHeader &header)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(audio == header)
		return;
	audio = header;
	state_seq++;
	BroadcastState(NowMs());
}

void Host::PushVideo(const uint8_t *data, size_t size, int32_t frames_lost, bool recovered)
{
	// Also while not running: the parameter sets usually arrive before sharing starts
	if(!data || !size || size > kMaxVideoFrameSize)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	PushStepVideo(PictureStep::Original, data, size, frames_lost, recovered);
}

void Host::PushSmallerVideo(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxVideoFrameSize)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	// What an encoder still had on its way after nobody wanted it any more
	if(!smaller_wanted)
		return;
	smaller_frames = true;
	PushStepVideo(PictureStep::Smaller, data, size, 0, false);
}

void Host::PushStepVideo(PictureStep step, const uint8_t *data, size_t size, int32_t frames_lost, bool recovered)
{
	StepVideo &s = steps[static_cast<size_t>(step)];
	const VideoCodec codec = step == PictureStep::Original ? stream.codec : VideoCodec::H264;
	FrameKind kind = ClassifyFrame(codec, data, size);

	if(kind == FrameKind::Config)
	{
		if(size > kMaxPayload - 2)
			return; // cannot happen with real parameter sets
		if(s.config.size() != size || std::memcmp(s.config.data(), data, size) != 0 || !s.config_id)
		{
			s.config.assign(data, data + size);
			s.config_id = NextConfigId(step, s.config_id);
			state_seq++;
		}
		std::vector<Guest *> to;
		for(auto &entry : guests)
		{
			Guest &g = *entry.second;
			if(g.confirmed && (g.want & kWantVideo) && g.step == step)
			{
				to.push_back(&g);
				g.awaiting_key = true; // nothing decodes across a parameter set change
			}
		}
		if(!to.empty())
		{
			std::vector<uint8_t> payload;
			ByteWriter w(payload);
			w.U16(s.config_id);
			w.Bytes(s.config.data(), s.config.size());
			SendToEach(to, PacketType::VideoConfig, payload);
		}
		return;
	}

	if(kind == FrameKind::Key)
		s.keyframe_outstanding = false;

	bool any = false;
	for(auto &entry : guests)
	{
		const Guest &g = *entry.second;
		if(g.confirmed && (g.want & kWantVideo) && (g.step == step || g.target == step))
		{
			any = true;
			break;
		}
	}
	if(!any)
		return;

	const uint64_t now = NowMs();
	FrameCache::Entry e;
	// Each step in a range of its own: a relay's cache and the guests tell them apart
	e.frame_seq = (static_cast<uint32_t>(step) << kFrameStepShift) | (s.next_seq & kFrameSeqMask);
	s.next_seq = (s.next_seq + 1) & kFrameSeqMask;
	if(!s.next_seq)
		s.next_seq = 1;
	e.flags = static_cast<uint8_t>((kind == FrameKind::Key ? kVideoKey : 0) | (recovered ? kVideoRecovered : 0));
	e.frames_lost = static_cast<uint8_t>(frames_lost < 0 ? 0 : (frames_lost > 255 ? 255 : frames_lost));
	e.capture_ms = static_cast<uint32_t>(now);
	e.data = std::make_shared<const std::vector<uint8_t>>(data, data + size);
	s.cache.Put(e);

	const uint32_t count = VideoFragmentCount(e.data->size());
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.confirmed || !(g.want & kWantVideo))
			continue;
		const bool switching = g.step != step && g.target == step;
		if(g.step != step && !switching)
			continue;
		if(g.web_peer && WebHoldVideo(g, now))
			continue; // more would only make the pile in front of its connection higher
		if(switching)
		{
			// Another step from here on: at a key frame, with its parameter sets in front
			if(kind != FrameKind::Key || !s.config_id)
				continue;
			g.step = step;
			g.picture_dirty = true;
			g.auto_picture.OnSwitched(step, now);
		}
		if(kind == FrameKind::Key)
		{
			g.awaiting_key = false;
			g.restart_counted = false;
		}
		else if(g.awaiting_key)
			continue; // of no use to this guest yet
		g.auto_picture.OnSent(count);
		g.resend.OnSent(size, kind == FrameKind::Key, size);
		to.push_back(&g);
	}
	if(to.empty())
		return;
	if(kind == FrameKind::Key && s.config_id)
	{
		// Costs a few bytes and makes sure every guest can always start decoding here
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		w.U16(s.config_id);
		w.Bytes(s.config.data(), s.config.size());
		SendToEach(to, PacketType::VideoConfig, payload);
	}
	// Fragment by fragment to everybody on this step: a guest behind the relay costs nothing more here
	std::vector<uint8_t> fragment;
	for(uint32_t i = 0; i < count; i++)
	{
		if(BuildVideoFragment(e, i, false, fragment))
			SendToEach(to, PacketType::Video, fragment);
	}
	// Then the parity for those who lose some of it on the way, each as much as it needs
	std::map<uint32_t, std::vector<Guest *>> by_group;
	for(Guest *g : to)
	{
		if(g->parity_group)
			by_group[g->parity_group].push_back(g);
	}
	for(const auto &entry : by_group)
	{
		const uint32_t groups = VideoParityGroups(count, entry.first);
		for(uint32_t group = 0; group < groups; group++)
		{
			if(BuildVideoParity(e, group, groups, fragment))
				SendToEach(entry.second, PacketType::VideoParity, fragment);
		}
	}
}

// ------------------------------------------------------------------ pictures

void Host::SetOfferSmaller(bool offer)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(offer == offer_smaller)
		return;
	offer_smaller = offer;
	// Switched on again: the encoder is given another chance at once
	if(offer)
		smaller_unavailable_until_ms = 0;
	for(auto &entry : guests)
		entry.second->picture_dirty = true;
}

bool Host::OfferSmaller()
{
	std::lock_guard<std::mutex> lock(mutex);
	return offer_smaller;
}

void Host::SmallerUnavailable(const std::string &why)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		smaller_unavailable_until_ms = NowMs() + kSmallerRetryMs;
		for(auto &entry : guests)
			entry.second->picture_dirty = true;
	}
	if(callbacks.on_log)
		callbacks.on_log("The smaller picture cannot be made (" + why + "): guests get the original");
}

static PictureFormat SmallerFormatOf(const StreamInfo &stream)
{
	PictureFormat f;
	f.codec = VideoCodec::H264;
	SmallerPictureSize(stream.width, stream.height, f.width, f.height);
	f.fps = stream.fps ? stream.fps : 60;
	f.kbps = SmallerPictureKbps(f.width, f.height, f.fps);
	return f;
}

PictureFormat Host::SmallerFormat()
{
	std::lock_guard<std::mutex> lock(mutex);
	return SmallerFormatOf(stream);
}

bool Host::SmallerWanted()
{
	std::lock_guard<std::mutex> lock(mutex);
	return smaller_wanted;
}

void Host::UpdatePicture(Guest &g, uint64_t now_ms, Deferred &d)
{
	if(!g.picture_known)
		return; // an older app: the original, always
	if(g.picture_request.choice == PictureChoice::Auto)
		g.auto_picture.Tick(now_ms);
	const bool available = now_ms >= smaller_unavailable_until_ms && !stream.TalkOnly();
	PictureStep want = PictureStep::Original;
	PictureReason why = PictureReason::Chosen;
	if(!offer_smaller)
		why = PictureReason::NotOffered;
	else if(g.picture_request.choice == PictureChoice::Original)
		why = PictureReason::Chosen;
	else if(!available)
		why = PictureReason::Unavailable;
	else if(g.picture_request.choice == PictureChoice::Smaller)
		want = PictureStep::Smaller;
	else
	{
		want = g.auto_picture.Want();
		why = g.auto_picture.Reason();
	}
	if(why != g.picture_reason)
	{
		g.picture_reason = why;
		g.picture_dirty = true;
	}
	if(want == g.target)
		return;
	g.target = want;
	g.picture_dirty = true;
	// The switch happens at the next key frame of that step: one is asked for. Back to the step it
	// has before that came, it simply stays.
	if(want != g.step && (g.want & kWantVideo))
		RequestKeyframe(want, now_ms, d);
	d.logs.push_back(g.name + (want == PictureStep::Smaller ? " gets the smaller picture" : " gets the original picture")
		+ (g.picture_request.choice == PictureChoice::Auto ? " (Auto)" : ""));
}

PictureState Host::BuildPicture(Guest &g, uint64_t now_ms)
{
	PictureState p;
	p.choice = g.picture_request.choice;
	p.step = g.step;
	p.target = g.target;
	p.reason = g.picture_reason;
	p.flags = offer_smaller ? kPictureOffered : 0;
	if(p.choice == PictureChoice::Auto && g.step == PictureStep::Smaller && g.target == PictureStep::Smaller)
		p.retry_ms = g.auto_picture.RetryInMs(now_ms);
	p.original.codec = stream.codec;
	p.original.width = stream.width;
	p.original.height = stream.height;
	p.original.fps = stream.fps;
	if(offer_smaller)
		p.smaller = SmallerFormatOf(stream);
	return p;
}

void Host::TickPictures(uint64_t now_ms, Deferred &d)
{
	bool wanted = false;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.confirmed || !g.picture_known)
			continue;
		UpdatePicture(g, now_ms, d);
		if((g.want & kWantVideo) && (g.step == PictureStep::Smaller || g.target == PictureStep::Smaller))
			wanted = true;
		PictureState now_state = BuildPicture(g, now_ms);
		// The time left until a try changes all the time: it goes out with the next refresh
		PictureState a = now_state;
		PictureState b = g.picture_sent;
		a.retry_ms = b.retry_ms = 0;
		const bool changed = a != b;
		if(changed || g.picture_dirty || now_ms - g.picture_sent_ms >= kPictureRefreshMs)
		{
			std::vector<uint8_t> payload;
			ByteWriter w(payload);
			WritePictureState(w, now_state);
			SendToGuest(g, PacketType::Picture, payload);
			if(changed && (a.step != b.step || a.reason != b.reason))
				d.guests_changed = true;
			g.picture_sent = now_state;
			g.picture_sent_ms = now_ms;
			g.picture_dirty = false;
		}
	}
	if(wanted != smaller_wanted)
	{
		smaller_wanted = wanted;
		d.smaller_wanted_changed = true;
		d.smaller_wanted = wanted;
		if(wanted)
		{
			smaller_wanted_ms = now_ms;
			smaller_frames = false;
		}
		else
		{
			// Started again later, it begins with new parameter sets and a key frame
			StepVideo &s = steps[static_cast<size_t>(PictureStep::Smaller)];
			const uint16_t id = s.config_id;
			s = StepVideo();
			s.config_id = id;
		}
	}
	// Wanted, but nothing comes (no encoder, no picture to encode): the original for everybody for now
	if(smaller_wanted && !smaller_frames && now_ms - smaller_wanted_ms > kSmallerStartMs
		&& now_ms >= smaller_unavailable_until_ms)
	{
		smaller_unavailable_until_ms = now_ms + kSmallerRetryMs;
		d.logs.push_back("The smaller picture did not come: guests get the original for now");
	}
}

void Host::PushAudio(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxPayload - 4 || !running)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(guests.empty())
		return;
	std::vector<uint8_t> payload;
	payload.reserve(size + 4);
	ByteWriter w(payload);
	w.U32(++audio_seq);
	w.Bytes(data, size);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed && (g.want & kWantAudio))
			to.push_back(&g);
	}
	SendToEach(to, PacketType::Audio, payload);
}

void Host::PushMusic(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxPayload - 4 || !running)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(guests.empty())
		return;
	std::vector<uint8_t> payload;
	payload.reserve(size + 4);
	ByteWriter w(payload);
	w.U32(++music_seq);
	w.Bytes(data, size);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed && (g.want & kWantMusic))
			to.push_back(&g);
	}
	SendToEach(to, PacketType::Music, payload);
}

void Host::SetMusicNow(const MusicNow &now, const std::vector<uint8_t> &cover)
{
	if(!running)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	// A guest's music plays: the host's "nothing" leaves it be; the host's own takes over
	if(dj_slot != 0)
	{
		if(now.kind == kMusicNone)
			return;
		dj_slot = 0;
	}
	const BlobHash old_cover = music_now.cover.hash;
	const bool had_cover = music_now.cover.Valid();
	music_now = now;
	music_now.cover = BlobRef();
	if(!cover.empty() && cover.size() <= kMusicCoverMax)
		music_now.cover = blobs.Put(cover);
	// The cover before goes, unless it is the same (another track of the album)
	if(had_cover && (!music_now.cover.Valid() || music_now.cover.hash != old_cover))
		blobs.Forget(old_cover);
	const uint64_t now_ms = NowMs();
	music_now_set_ms = now_ms;
	music_now_quiet_until_ms = now.kind == kMusicNone ? now_ms + 6000 : 0;
	SendMusicNow(now_ms);
}

void Host::SetGuestsPlayMusic(bool on)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(guests_play_music == on)
		return;
	guests_play_music = on;
	const uint64_t now_ms = NowMs();
	// Switched off: a guest's music that plays stops
	if(!on && dj_slot != 0)
	{
		dj_slot = 0;
		music_now = MusicNow();
		music_now_set_ms = now_ms;
		music_now_quiet_until_ms = now_ms + 6000;
	}
	// Everybody hears of it: their Music menu offers their own music, or no longer
	if(music_now.kind == kMusicNone)
		music_now_quiet_until_ms = std::max(music_now_quiet_until_ms, now_ms + 6000);
	SendMusicNow(now_ms);
}

void Host::SetMusicList(const std::vector<uint8_t> &list)
{
	std::lock_guard<std::mutex> lock(mutex);
	const BlobRef old = music_list;
	music_list = list.empty() || list.size() > kMusicListMax ? BlobRef() : blobs.Put(list);
	if(old.Valid() && (!music_list.Valid() || old.hash != music_list.hash))
		blobs.Forget(old.hash);
	if(music_list.hash != old.hash || music_list.size != old.size)
		SendMusicNow(NowMs());
}

void Host::SetMusicJam(const std::string &link)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(music_jam == link)
		return;
	music_jam = link;
	const uint64_t now_ms = NowMs();
	music_now_quiet_until_ms = std::max(music_now_quiet_until_ms, now_ms + 6000);
	SendMusicNow(now_ms);
}

void Host::EndDj(Deferred &d, uint64_t now_ms)
{
	dj_slot = 0;
	music_now = MusicNow();
	music_now_set_ms = now_ms;
	music_now_quiet_until_ms = now_ms + 6000;
	SendMusicNow(now_ms);
	d.dj_changed = true;
	d.dj_slot = 0;
	d.dj_name.clear();
}

void Host::SendMusicNow(uint64_t now_ms)
{
	MusicNow m = music_now;
	m.guests_play = guests_play_music;
	m.dj = dj_slot;
	if(dj_slot != 0)
		m.guests_control = false;
	// The host's list goes with the host's music; the jam link with anything
	m.list = dj_slot == 0 && music_now.kind == kMusicFiles ? music_list : BlobRef();
	m.jam = music_jam;
	// Where the track is now, counted on from when it was said
	if(m.playing && now_ms > music_now_set_ms)
	{
		const uint64_t at = static_cast<uint64_t>(m.position_ms) + (now_ms - music_now_set_ms);
		m.position_ms = static_cast<uint32_t>(m.duration_ms ? std::min<uint64_t>(at, m.duration_ms) : std::min<uint64_t>(at, UINT32_MAX));
	}
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteMusicNow(w, m);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		if(entry.second->confirmed)
			to.push_back(entry.second.get());
	}
	if(!to.empty())
		SendToEach(to, PacketType::MusicNow, payload);
	music_now_sent_ms = now_ms;
}

void Host::PushHaptics(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxPayload - 4 || !running)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(guests.empty())
		return;
	std::vector<uint8_t> payload;
	payload.reserve(size + 4);
	ByteWriter w(payload);
	w.U32(++haptics_seq);
	w.Bytes(data, size);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed && (g.want & kWantHaptics))
			to.push_back(&g);
	}
	SendToEach(to, PacketType::Haptics, payload);
}

void Host::PushVoice(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxVoiceFrameSize || !running)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(guests.empty())
		return;
	std::vector<uint8_t> payload;
	payload.reserve(size + 5);
	ByteWriter w(payload);
	w.U8(0); // the host's slot
	w.U32(++voice_seq);
	w.Bytes(data, size);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed && (g.want & kWantVoice))
			to.push_back(&g);
	}
	SendToEach(to, PacketType::Voice, payload);
}

void Host::PushCamFrame(const uint8_t *data, size_t size)
{
	if(!data || !size || size > kMaxCamFrameSize || !running)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		if(entry.second->confirmed && (entry.second->want & kWantCams))
			to.push_back(entry.second.get());
	}
	if(to.empty())
		return;
	SendCamFrame(to, 0, ++cam_seq, data, size);
}

void Host::SendCamFrame(const std::vector<Guest *> &to, uint8_t slot, uint32_t seq, const uint8_t *data, size_t size)
{
	uint32_t count = CamFragmentCount(size);
	std::vector<uint8_t> fragment;
	std::vector<uint8_t> payload;
	for(uint32_t i = 0; i < count; i++)
	{
		if(!BuildCamFragment(seq, data, size, i, fragment))
			return;
		payload.clear();
		payload.push_back(slot);
		payload.insert(payload.end(), fragment.begin(), fragment.end());
		SendToEach(to, PacketType::Cam, payload);
	}
}

void Host::SetLocalMedia(uint8_t media)
{
	media &= kMediaOwnMask;
	std::lock_guard<std::mutex> lock(mutex);
	if(config.media == media)
		return;
	config.media = media;
	state_seq++;
	BroadcastState(NowMs());
}

uint8_t Host::LocalMedia()
{
	std::lock_guard<std::mutex> lock(mutex);
	return config.media;
}

void Host::SetGuestSilenced(uint8_t slot, bool silenced)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g || g->silenced == silenced)
			return;
		g->silenced = silenced;
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

void Host::SetGuestCamBlocked(uint8_t slot, bool blocked)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g || g->cam_blocked == blocked)
			return;
		g->cam_blocked = blocked;
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

void Host::SetGuestChatBlocked(uint8_t slot, bool blocked)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g || g->chat_blocked == blocked)
			return;
		g->chat_blocked = blocked;
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

// ------------------------------------------------------------------ the viewer queue's tickets

static uint64_t KnockKey(const HelloPayload &hello);

void Host::AddTicket(const std::string &ticket, const TicketRights &rights, uint32_t valid_ms)
{
	if(ticket.empty() || ticket.size() > kMaxTicketLength)
		return;
	std::lock_guard<std::mutex> lock(mutex);
	if(relay_fell_back)
		return; // a viewer would come to this computer itself
	Ticket &t = tickets[ticket];
	t.rights = rights;
	t.expires_ms = NowMs() + valid_ms;
}

void Host::DropTicket(const std::string &ticket)
{
	std::lock_guard<std::mutex> lock(mutex);
	tickets.erase(ticket);
}

void Host::SetQueueDoor(bool on)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		queue_door = on;
		// (without the relay it calls nobody)
		if(on && !relay_fell_back)
		{
			stranger_keys.insert(invite.Invite());
			viewers_key = invite.Invite();
		}
		// Somebody it called may have come in this very moment, unseen by the queue
		std::vector<Guest *> viewers;
		for(auto &entry : guests)
		{
			if(!on && !entry.second->ticket.empty())
				viewers.push_back(entry.second.get());
		}
		for(Guest *g : viewers)
			TurnOver(*g, d);
	}
	Fire(d);
}

void Host::KeyWentToStrangers(const Secret &key)
{
	std::lock_guard<std::mutex> lock(mutex);
	stranger_keys.insert(key);
}

std::vector<std::string> Host::OpenTickets()
{
	std::lock_guard<std::mutex> lock(mutex);
	const uint64_t now_ms = NowMs();
	std::vector<std::string> out;
	for(const auto &entry : tickets)
	{
		if(entry.second.player == 0 && entry.second.expires_ms > now_ms)
			out.push_back(entry.first);
	}
	return out;
}

const Host::Ticket *Host::TicketOf(const HelloPayload &hello, uint64_t now_ms) const
{
	if(hello.ticket.empty())
		return nullptr;
	auto it = tickets.find(hello.ticket);
	if(it == tickets.end())
		return nullptr;
	const uint64_t player = KnockKey(hello);
	if(it->second.player != 0)
		return it->second.player == player ? &it->second : nullptr;
	return it->second.expires_ms > now_ms ? &it->second : nullptr;
}

void Host::KeepTicket(HelloPayload &hello) const
{
	if(!hello.ticket.empty() || !hello.player_id)
		return;
	for(const auto &entry : tickets)
	{
		if(entry.second.player == hello.player_id)
			hello.ticket = entry.first;
	}
}

void Host::ApplyTicket(Guest &g, const HelloPayload &hello, uint64_t now_ms)
{
	const Ticket *t = TicketOf(hello, now_ms);
	if(!t)
		return;
	g.ticket = hello.ticket;
	g.can_control = true;
	g.silenced = !t->rights.microphone;
	g.cam_blocked = !t->rights.camera;
	g.chat_blocked = !t->rights.chat;
}

void Host::EndTurn(uint8_t slot)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g)
			return;
		TurnOver(*g, d);
	}
	Fire(d);
}

void Host::TurnOver(Guest &g, Deferred &d)
{
	if(!g.ticket.empty())
		tickets.erase(g.ticket);
	if(g.player_id)
	{
		admitted_players.erase(g.player_id);
		key_mouse_players.erase(g.player_id);
	}
	SendBye(g, ByeReason::TurnOver);
	SendBye(g, ByeReason::TurnOver);
	RemoveGuest(g.conn_id, d, "'s turn is over");
}

void Host::SetRumble(uint8_t left, uint8_t right)
{
	std::lock_guard<std::mutex> lock(mutex);
	feedback.rumble_left = left;
	feedback.rumble_right = right;
	BumpSeq(feedback.rumble_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetGuestRumble(uint8_t slot, uint8_t left, uint8_t right)
{
	std::lock_guard<std::mutex> lock(mutex);
	GuestFeedback &f = guest_feedback[slot];
	if(f.rumble && f.rumble_left == left && f.rumble_right == right)
		return;
	f.rumble = true;
	f.rumble_left = left;
	f.rumble_right = right;
	// One counter for both, so that the guest sees a change whichever it got before
	BumpSeq(feedback.rumble_seq);
	f.rumble_seq = feedback.rumble_seq;
	state_seq++;
	Guest *g = FindBySlot(slot);
	if(g && g->confirmed)
		SendState(*g, NowMs());
}

void Host::SetGuestPlayerIndex(uint8_t slot, uint8_t index)
{
	std::lock_guard<std::mutex> lock(mutex);
	GuestFeedback &f = guest_feedback[slot];
	const bool has = index != kNoPlayer;
	if(f.player_index == has && (!has || f.index == index))
		return;
	f.player_index = has;
	f.index = has ? index : 0;
	BumpSeq(feedback.player_index_seq);
	f.player_index_seq = feedback.player_index_seq;
	state_seq++;
	// Everybody's list of players says who is which
	BroadcastState(NowMs());
}

void Host::SetTriggerEffects(uint8_t type_left, uint8_t type_right, const uint8_t left[10], const uint8_t right[10])
{
	std::lock_guard<std::mutex> lock(mutex);
	feedback.trigger_type_left = type_left;
	feedback.trigger_type_right = type_right;
	std::memcpy(feedback.trigger_left.data(), left, feedback.trigger_left.size());
	std::memcpy(feedback.trigger_right.data(), right, feedback.trigger_right.size());
	BumpSeq(feedback.trigger_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetLed(const uint8_t rgb[3])
{
	std::lock_guard<std::mutex> lock(mutex);
	std::memcpy(feedback.led.data(), rgb, feedback.led.size());
	BumpSeq(feedback.led_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetPlayerIndex(uint8_t index)
{
	std::lock_guard<std::mutex> lock(mutex);
	feedback.player_index = index;
	BumpSeq(feedback.player_index_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetHapticIntensity(uint8_t intensity)
{
	std::lock_guard<std::mutex> lock(mutex);
	feedback.haptic_intensity = intensity;
	BumpSeq(feedback.haptic_intensity_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetTriggerIntensity(uint8_t intensity)
{
	std::lock_guard<std::mutex> lock(mutex);
	feedback.trigger_intensity = intensity;
	BumpSeq(feedback.trigger_intensity_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::NotifyMotionReset()
{
	std::lock_guard<std::mutex> lock(mutex);
	BumpSeq(feedback.motion_reset_seq);
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetLocalInput(const PadState &state)
{
	std::lock_guard<std::mutex> lock(mutex);
	mixer.SetSource(InputMixer::kHostSource, state, NowMs());
}

PadState Host::MixedInput()
{
	std::lock_guard<std::mutex> lock(mutex);
	PadState mix = mixer.Mix(NowMs());
	last_reported_mix = mix;
	return mix;
}

PadState Host::GuestsInput()
{
	std::lock_guard<std::mutex> lock(mutex);
	uint64_t now = NowMs();
	mixer.Mix(now); // who is in control right now
	return mixer.MixWithout(InputMixer::kHostSource, now);
}

PadState Host::GuestInput(uint8_t slot)
{
	std::lock_guard<std::mutex> lock(mutex);
	Guest *g = FindBySlot(slot);
	if(!g || !g->confirmed || !g->can_control)
		return PadState();
	return mixer.Player(slot, NowMs());
}

ControllerKind Host::OwnController()
{
	std::lock_guard<std::mutex> lock(mutex);
	return config.controller;
}

void Host::SetController(ControllerKind kind)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(config.controller == kind)
		return;
	config.controller = kind;
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetBattery(uint8_t battery)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(config.battery == battery)
		return;
	config.battery = battery;
	state_seq++;
	BroadcastState(NowMs());
}

void Host::SetGuestsMayWake(bool allowed)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(config.guests_may_wake == allowed)
		return;
	config.guests_may_wake = allowed;
	state_seq++;
	BroadcastState(NowMs());
}

size_t Host::AdmittedGuests() const
{
	size_t n = 0;
	for(const auto &entry : guests)
		if(entry.second->confirmed)
			n++;
	return n;
}

bool Host::MaySleep(const Guest &g) const
{
	return config.guests_may_sleep && g.confirmed && AdmittedGuests() == 1;
}

void Host::SetGuestsMaySleep(bool allowed)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(config.guests_may_sleep == allowed)
		return;
	config.guests_may_sleep = allowed;
	state_seq++;
	BroadcastState(NowMs());
}

bool Host::GuestsMaySleep()
{
	std::lock_guard<std::mutex> lock(mutex);
	return config.guests_may_sleep;
}

void Host::SetMaxGuests(size_t max_guests)
{
	std::lock_guard<std::mutex> lock(mutex);
	config.max_guests = std::max<size_t>(1, std::min(max_guests, kRoomGuests));
}

size_t Host::MaxGuests()
{
	std::lock_guard<std::mutex> lock(mutex);
	return config.max_guests;
}

FriendInRoom FindFriend(const std::vector<GuestInfo> &guests, const friends::Id16 &fp, const std::function<bool(const std::string &name)> &named)
{
	FriendInRoom found;
	for(const GuestInfo &g : guests)
	{
		if(g.friend_proven ? g.friend_fp == fp : named(g.name))
			found.guests.push_back(g);
		else if(!g.friend_proven)
			found.unsure = true;
	}
	found.unsure = found.unsure && found.guests.empty();
	return found;
}

void Host::SetSecret(const InviteKey &secret, NewKeyFor tell)
{
	Deferred d;
	std::set<uint32_t> to_tell;
	uint32_t number = 0;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(secret.Invite() == invite.Invite())
			return;
		const bool strangers_had_it = stranger_keys.count(invite.Invite()) > 0;
		invite = secret;
		hello_key = DeriveHelloKey(secret.Invite());
		welcome_key = DeriveWelcomeKey(secret.Invite());
		// Who knocks with the old invite does not get in with it; who is in stays
		if(!knocks.empty())
		{
			knocks.clear();
			d.pending_changed = true;
		}
		web_seen.clear();
		invite_changed = true;
		admitted_before = admitted_players;
		// Addresses met through the old room are not sent to any more
		punches.clear();
		d.logs.push_back("New invite: the ones handed out before do not get in any more");
		if(relay_on && web_on && !trunk.web_by_invite)
			d.logs.push_back("The relay is older than this app: who joins in a web browser from now on asks to be let in");
		// The next viewers of a queue get this one (without the relay there are none)
		if(queue_door && !relay_fell_back)
		{
			stranger_keys.insert(secret.Invite());
			viewers_key = secret.Invite();
		}
		// The relay lets guests in with the invite's key: it gets the new one at once
		const uint64_t now = NowMs();
		if(relay_on)
		{
			trunk.new_key_seq = trunk.keepalive_seq + 1;
			SendTrunkKeepalive(now);
		}
		// Who is in keeps coming back by themselves, with the new key; one still on its way is of no use now
		number = ++new_key_number;
		for(auto &entry : guests)
		{
			Guest &g = *entry.second;
			const bool told = g.ticket.empty() && (tell == NewKeyFor::GuestsInside || (tell == NewKeyFor::ProvenInside && g.friend_proven));
			g.new_key_since_ms = 0;
			g.new_key_sent_ms = 0;
			if(told)
			{
				to_tell.insert(entry.first);
				admitted_before.erase(g.player_id);
			}
			// Strangers may have come in with the key before: then this one is theirs, too
			if(told && strangers_had_it)
				stranger_keys.insert(secret.Invite());
		}
	}
	// Set before the network thread started and kept until it has ended
	if(meet_worker)
		meet_worker->SetSecret(secret);
	{
		// Only now, with the note's room and seal changed too: from here on nothing goes to the old key
		std::lock_guard<std::mutex> lock(mutex);
		// Nor is what the meeting point said of the old room true of the new one
		if(meet_worker)
		{
			reach.meet = meet_worker->State();
			reach.meet_taken = meet_worker->Taken();
			d.reach_changed = true;
		}
		// Unless another key was made meanwhile, which says itself who is told
		if(number == new_key_number)
		{
			const uint64_t now = NowMs();
			for(auto &entry : guests)
			{
				if(to_tell.count(entry.first))
					entry.second->new_key_since_ms = now;
			}
			TickNewKey(now);
		}
		if(holds_back && !stranger_keys.count(secret.Invite()))
		{
			holds_back = false;
			d.logs.push_back("Guests with the new invite join this computer directly");
			StartDirect(NowMs(), d);
		}
	}
	Fire(d);
	// Browsers on their way in had their answers sealed with the old key
	OnWebAnswers();
	if(relay_on && secret.Provable())
	{
		std::string answers;
		{
			std::lock_guard<std::mutex> lock(mutex);
			answers = trunk.answers;
		}
		SetRelayAnswers(answers);
	}
}

void Host::StartOver(const InviteKey &secret)
{
	// First the new key: nobody gets back in with the old one
	SetSecret(secret);
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::vector<uint32_t> everybody;
		for(auto &entry : guests)
			everybody.push_back(entry.first);
		for(uint32_t conn_id : everybody)
		{
			Guest &g = *guests[conn_id];
			SendBye(g, ByeReason::HostEnded);
			SendBye(g, ByeReason::HostEnded);
			RemoveGuest(conn_id, d, "left: the session starts over");
		}
		admitted_players.clear();
		control_choice.clear();
		key_mouse_players.clear();
		if(!knocks.empty())
		{
			knocks.clear();
			d.pending_changed = true;
		}
		// What the group before said is not the next group's to read
		chat_log.clear();
		chat_marks = ChatMarks();
		chat_deleted_by.clear();
		d.chat_marks_changed = true;
		turn_order.assign(1, 0);
		control_holder = 0;
		uint64_t now = NowMs();
		if(turn_policy == TurnPolicy::Turns)
			StartTurn(0, now);
		d.logs.push_back("Started over: everybody left, only the new invite gets in");
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::SetMixMode(MixMode mode)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(mixer.Mode() == mode)
			return;
		std::vector<Guest *> with_key_mouse;
		for(auto &entry : guests)
		{
			if(KeyMouseGoes(*entry.second))
				with_key_mouse.push_back(entry.second.get());
		}
		mixer.SetMode(mode);
		// Only the host plays: everybody else watches, with these too
		for(Guest *g : with_key_mouse)
		{
			if(!KeyMouseGoes(*g))
				LetGoKeyMouse(*g, d);
		}
		uint64_t now = NowMs();
		if(mode == MixMode::LastActive && turn_policy == TurnPolicy::Turns)
			StartTurn(control_holder, now);
		state_seq++;
		BroadcastState(now);
		UpdateControl(now, d);
		d.guests_changed = true;
	}
	Fire(d);
}

MixMode Host::GetMixMode()
{
	std::lock_guard<std::mutex> lock(mutex);
	return mixer.Mode();
}

bool Host::KeyMouseGoes(const Guest &g) const
{
	return key_mouse_on && g.key_mouse_allowed && g.can_control && mixer.Mode() != MixMode::HostOnly;
}

void Host::LetGoKeyMouse(const Guest &g, Deferred &d)
{
	if(!g.have_key_mouse)
		return;
	KeyMouseUpdate gone;
	gone.slot = g.slot;
	gone.gone = true;
	d.key_mouse.push_back(gone);
}

void Host::SetKeyMouseOn(bool on)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(key_mouse_on == on)
			return;
		for(auto &entry : guests)
		{
			if(!on && KeyMouseGoes(*entry.second))
				LetGoKeyMouse(*entry.second, d);
		}
		key_mouse_on = on;
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

void Host::SetGuestKeyMouse(uint8_t slot, bool allowed)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g || g->key_mouse_allowed == allowed)
			return;
		if(!allowed && KeyMouseGoes(*g))
			LetGoKeyMouse(*g, d);
		g->key_mouse_allowed = allowed;
		// Holds when the player comes back
		if(g->player_id && allowed)
			key_mouse_players.insert(g->player_id);
		else if(g->player_id)
			key_mouse_players.erase(g->player_id);
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

void Host::SetQueueManager(uint8_t slot)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		// Only a guest of an app that is here: a web browser cannot run it (nor go live)
		if(slot != 0)
		{
			Guest *g = FindBySlot(slot);
			if(!g || !g->confirmed || g->web_peer)
				return;
		}
		if(queue_manager == slot)
			return;
		queue_manager = slot;
		if(Guest *g = FindBySlot(slot))
			g->queue_seqs.clear();
		state_seq++;
		const uint64_t now_ms = NowMs();
		BroadcastState(now_ms);
		if(slot != 0)
			SendQueueNow(now_ms);
		d.guests_changed = true;
	}
	Fire(d);
}

uint8_t Host::QueueManager()
{
	std::lock_guard<std::mutex> lock(mutex);
	return queue_manager;
}

void Host::SetQueueState(bool on, bool allowed, const std::string &json, const std::string &key)
{
	std::lock_guard<std::mutex> lock(mutex);
	const uint64_t now_ms = NowMs();
	const bool news = on != queue_on || allowed != queue_allowed || key != queue_key || !queue_state.Valid();
	queue_on = on;
	queue_allowed = allowed;
	if(key != queue_key || !queue_state.Valid())
	{
		const BlobRef old = queue_state;
		queue_state = json.empty() || json.size() > kQueueStateMax
			? BlobRef() : blobs.Put(std::vector<uint8_t>(json.begin(), json.end()));
		if(old.Valid() && (!queue_state.Valid() || old.hash != queue_state.hash))
			blobs.Forget(old.hash);
		queue_key = key;
		queue_made_ms = now_ms;
	}
	// A change goes to the guest that runs it at once
	if(news && queue_manager != 0)
		SendQueueNow(now_ms);
}

void Host::SendQueueNow(uint64_t now_ms)
{
	queue_now_sent_ms = now_ms;
	Guest *g = FindBySlot(queue_manager);
	if(!g || !g->confirmed)
		return;
	QueueNow q;
	q.on = queue_on;
	q.allowed = queue_allowed;
	q.age_ms = static_cast<uint32_t>(std::min<uint64_t>(now_ms > queue_made_ms ? now_ms - queue_made_ms : 0, UINT32_MAX));
	q.state = queue_state;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteQueueNow(w, q);
	SendToGuest(*g, PacketType::QueueNow, payload);
}

void Host::SetGuestDesktop(uint8_t slot, bool allowed)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g || g->desktop_allowed == allowed)
			return;
		g->desktop_allowed = allowed;
		if(!allowed && g->have_key_mouse)
		{
			KeyMouseUpdate gone;
			gone.slot = slot;
			gone.gone = true;
			gone.desktop = true;
			d.key_mouse.push_back(gone);
		}
		state_seq++;
		SendState(*g, NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

void Host::SetFriendCheck(const friends::Identity *identity)
{
	std::lock_guard<std::mutex> lock(mutex);
	const bool other = !identity || !friend_check || identity->fp != friend_identity.fp;
	friend_check = identity != nullptr;
	// Off: the keys are not kept a moment longer than needed
	friend_identity = identity ? *identity : friends::Identity();
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		// Signed with this identity, at once; who proved it already stays proved
		if(other)
			g.friend_ask.clear();
		g.friend_ask_next_ms = 0;
	}
}

void Host::TickFriendCheck(uint64_t now_ms)
{
	if(!friend_check)
		return;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.confirmed || g.friend_proven || now_ms < g.friend_ask_next_ms)
			continue;
		g.friend_ask_next_ms = now_ms + kFriendAskIntervalMs;
		// One challenge for the whole connection: a proof for an ask that crossed a newer one still counts
		if(!g.friend_challenge_set)
		{
			if(!RandomBytes(g.friend_challenge.data(), g.friend_challenge.size()))
				continue;
			g.friend_challenge_set = true;
		}
		if(g.friend_ask.empty() && !friends::MakeFriendAsk(friend_identity, g.friend_challenge, g.hello_nonce, g.friend_ask))
		{
			g.friend_ask.clear();
			continue;
		}
		SendToGuest(g, PacketType::FriendAsk, g.friend_ask);
	}
}

void Host::HandleFriendProof(Guest &g, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d)
{
	// Only an answer to this host's own ask on this connection, once; checked a few times a second at most
	if(!friend_check || g.friend_proven || !g.friend_challenge_set || now_ms < g.friend_check_next_ms)
		return;
	g.friend_check_next_ms = now_ms + kFriendCheckMinIntervalMs;
	std::array<uint8_t, 16> fp{};
	if(!friends::CheckFriendProof(friend_identity, g.friend_challenge, g.hello_nonce, std::vector<uint8_t>(payload, payload + size), fp))
	{
		// Made for another connection or another host, or broken on the way: said once
		if(!g.friend_proof_refused)
			d.logs.push_back(g.name + " sent an answer to whether they are your friend that is not good for this session");
		g.friend_proof_refused = true;
		return;
	}
	g.friend_proven = true;
	g.friend_fp = fp;
	d.friends_proven.emplace_back(g.slot, g.name, fp);
	d.guests_changed = true;
}

void Host::SetGuestCanControl(uint8_t slot, bool allowed)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g || g->can_control == allowed)
			return;
		// Who only watches does not use the mouse and keyboard either
		if(!allowed && KeyMouseGoes(*g))
			LetGoKeyMouse(*g, d);
		g->can_control = allowed;
		// Holds when the player comes back, whatever the join policy says
		if(g->player_id)
			control_choice[g->player_id] = allowed;
		mixer.SetMask(slot, GuestMask(*g));
		uint64_t now = NowMs();
		state_seq++;
		BroadcastState(now);
		UpdateControl(now, d);
		d.guests_changed = true;
	}
	Fire(d);
}

// ------------------------------------------------------------------ who plays, one at a time

InputMask Host::GuestMask(const Guest &g) const
{
	if(!g.can_control)
		return InputMask::None();
	InputMask mask = InputMask::All();
	if(!guests_system_buttons)
		mask.buttons &= ~static_cast<uint32_t>(kButtonPs | kButtonShare);
	return mask;
}

bool Host::MayHold(uint8_t slot)
{
	if(slot == 0)
		return true;
	Guest *g = FindBySlot(slot);
	return g && g->confirmed && g->can_control;
}

bool Host::TakesTurns(uint8_t slot)
{
	return slot == 0 ? host_takes_turns : MayHold(slot);
}

uint8_t Host::NextInTurn(uint8_t after)
{
	const size_t n = turn_order.size();
	size_t start = 0;
	auto it = std::find(turn_order.begin(), turn_order.end(), after);
	if(it != turn_order.end())
		start = static_cast<size_t>(it - turn_order.begin()) + 1;
	for(size_t i = 0; i < n; i++)
	{
		uint8_t slot = turn_order[(start + i) % n];
		if(slot != after && TakesTurns(slot))
			return slot;
	}
	return kNoSlot;
}

void Host::StartTurn(uint8_t slot, uint64_t now_ms)
{
	control_holder = slot;
	turn_started_ms = now_ms;
	turn_picked_up = false;
	turn_left_ms = turn_ms;
	turn_ends_ms = now_ms + turn_ms;
}

std::string Host::SlotName(uint8_t slot)
{
	if(slot == 0)
		return config.name;
	Guest *g = FindBySlot(slot);
	return g ? g->name : std::string("Somebody");
}

void Host::ControlChanged(uint64_t now_ms, Deferred &d)
{
	UpdateControl(now_ms, d);
	state_seq++;
	BroadcastState(now_ms);
	d.guests_changed = true;
}

void Host::AdvanceTurn(uint64_t now_ms, Deferred &d, const std::string &why)
{
	uint8_t next = NextInTurn(control_holder);
	if(next == kNoSlot)
	{
		// Nobody else can play: the same player's turn begins again
		StartTurn(control_holder, now_ms);
		if(!TakesTurns(control_holder))
			control_holder = 0;
	}
	else
	{
		StartTurn(next, now_ms);
		d.logs.push_back(why + SlotName(next) + "'s turn");
	}
	ControlChanged(now_ms, d);
}

void Host::FixControl(uint64_t now_ms)
{
	if(mixer.Mode() != MixMode::LastActive || turn_policy == TurnPolicy::PickUp)
	{
		mixer.UnfixHolder();
		return;
	}
	bool changed = false;
	if(!MayHold(control_holder))
	{
		// Who played may not any more (or is gone): the next in turn, or the host
		if(turn_policy == TurnPolicy::Turns)
		{
			uint8_t next = NextInTurn(control_holder);
			StartTurn(next == kNoSlot ? 0 : next, now_ms);
		}
		else
			control_holder = 0;
		changed = true;
	}
	else if(turn_policy == TurnPolicy::Turns && control_holder == 0 && !host_takes_turns)
	{
		// The host plays only while no guest can
		uint8_t next = NextInTurn(0);
		if(next != kNoSlot)
		{
			StartTurn(next, now_ms);
			changed = true;
		}
	}
	mixer.FixHolder(control_holder);
	if(changed)
	{
		state_seq++;
		BroadcastState(now_ms);
	}
}

void Host::TickTurns(uint64_t now_ms, Deferred &d)
{
	if(mixer.Mode() != MixMode::LastActive || turn_policy != TurnPolicy::Turns || turns_paused)
		return;
	if(!turn_picked_up && mixer.LastActiveMs(control_holder) >= turn_started_ms && mixer.LastActiveMs(control_holder) != 0)
		turn_picked_up = true;
	if(turn_ms && now_ms >= turn_ends_ms)
	{
		AdvanceTurn(now_ms, d, "Time is up for " + SlotName(control_holder) + ": ");
		return;
	}
	if(skip_absent && !turn_picked_up && now_ms - turn_started_ms >= config.turn_pick_up_ms && NextInTurn(control_holder) != kNoSlot)
		AdvanceTurn(now_ms, d, SlotName(control_holder) + " did not pick up: ");
}

void Host::HandleControlUp(Guest &g, ByteReader &r, uint64_t now_ms, Deferred &d)
{
	ControlRequest c;
	if(!ReadControlRequest(r, c) || !g.confirmed)
		return;
	if(g.have_control_seq && static_cast<int16_t>(c.seq - g.last_control_seq) <= 0)
		return; // acted on already
	g.have_control_seq = true;
	g.last_control_seq = c.seq;
	// Only the player in control hands it on
	if(mixer.Mode() != MixMode::LastActive || control_holder != g.slot || !g.can_control)
		return;
	if(c.action == ControlAction::PassTo && turn_policy == TurnPolicy::HostPicks && may_pass)
	{
		if(c.slot == g.slot || !MayHold(c.slot))
			return;
		control_holder = c.slot;
		d.logs.push_back(g.name + (c.slot == 0 ? " gave control back" : " handed control to " + SlotName(c.slot)));
		ControlChanged(now_ms, d);
	}
	else if(c.action == ControlAction::EndTurn && turn_policy == TurnPolicy::Turns)
		AdvanceTurn(now_ms, d, g.name + " ended their turn: ");
}

ControlState Host::BuildControl(uint64_t now_ms)
{
	ControlState c;
	c.policy = turn_policy;
	c.flags = static_cast<uint8_t>((may_pass ? kControlMayPass : 0) | (turns_paused ? kControlPaused : 0)
		| (guests_system_buttons ? 0 : kControlNoSystemButtons) | (skip_absent ? kControlSkipAbsent : 0));
	const bool one = mixer.Mode() == MixMode::LastActive && turn_policy != TurnPolicy::PickUp;
	c.holder = one ? control_holder : kNoSlot;
	if(turn_policy == TurnPolicy::Turns)
	{
		c.turn_ms = turn_ms;
		if(one)
		{
			c.next = NextInTurn(control_holder);
			if(turn_ms)
				c.left_ms = turns_paused ? turn_left_ms : (turn_ends_ms > now_ms ? static_cast<uint32_t>(turn_ends_ms - now_ms) : 0);
		}
		for(uint8_t slot : turn_order)
		{
			if(TakesTurns(slot))
				c.order.push_back(slot);
		}
	}
	return c;
}

void Host::SetTurnPolicy(TurnPolicy policy)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(turn_policy == policy)
			return;
		uint64_t now = NowMs();
		// Who plays right now goes on playing
		uint8_t current = 0;
		if(mixer.Mode() == MixMode::LastActive)
		{
			if(turn_policy != TurnPolicy::PickUp)
				current = control_holder;
			else
			{
				for(auto &entry : guests)
				{
					if(entry.second->in_control)
						current = entry.second->slot;
				}
			}
		}
		turn_policy = policy;
		turns_paused = false;
		if(policy == TurnPolicy::Turns)
			StartTurn(current, now);
		else
			control_holder = current;
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::GiveControl(uint8_t slot)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(turn_policy == TurnPolicy::PickUp || !MayHold(slot))
			return;
		uint64_t now = NowMs();
		if(turn_policy == TurnPolicy::Turns)
			StartTurn(slot, now);
		else if(control_holder == slot)
			return;
		else
			control_holder = slot;
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::SetMayPass(bool allowed)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(may_pass == allowed)
			return;
		may_pass = allowed;
		ControlChanged(NowMs(), d);
	}
	Fire(d);
}

void Host::SetTurnLength(uint32_t ms)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		ms = ms > kMaxTurnMs ? kMaxTurnMs : ms;
		if(turn_ms == ms)
			return;
		turn_ms = ms;
		uint64_t now = NowMs();
		if(turn_policy == TurnPolicy::Turns)
		{
			// The current turn starts over, with the new length
			bool picked_up = turn_picked_up;
			StartTurn(control_holder, now);
			turn_picked_up = picked_up;
		}
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::SetHostTakesTurns(bool takes)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(host_takes_turns == takes)
			return;
		host_takes_turns = takes;
		uint64_t now = NowMs();
		if(!takes && turn_policy == TurnPolicy::Turns && control_holder == 0 && mixer.Mode() == MixMode::LastActive)
		{
			uint8_t next = NextInTurn(0);
			if(next != kNoSlot)
				StartTurn(next, now);
		}
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::SetSkipAbsent(bool skip)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(skip_absent == skip)
			return;
		skip_absent = skip;
		// Counted from now: who had a minute to pick up had it without knowing
		turn_started_ms = NowMs();
		ControlChanged(NowMs(), d);
	}
	Fire(d);
}

void Host::PauseTurns(bool paused)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(turns_paused == paused)
			return;
		uint64_t now = NowMs();
		if(paused)
			turn_left_ms = turn_ends_ms > now ? static_cast<uint32_t>(turn_ends_ms - now) : 0;
		else
		{
			turn_ends_ms = now + turn_left_ms;
			// The time to pick up starts over too
			turn_started_ms = now;
		}
		turns_paused = paused;
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::NextTurn()
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(turn_policy != TurnPolicy::Turns)
			return;
		AdvanceTurn(NowMs(), d, "");
	}
	Fire(d);
}

void Host::ExtendTurn(uint32_t ms)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(turn_policy != TurnPolicy::Turns || !turn_ms || !ms)
			return;
		uint64_t now = NowMs();
		uint64_t left = turns_paused ? turn_left_ms : (turn_ends_ms > now ? turn_ends_ms - now : 0);
		left += ms;
		if(left > kMaxTurnMs)
			left = kMaxTurnMs;
		turn_left_ms = static_cast<uint32_t>(left);
		turn_ends_ms = now + left;
		ControlChanged(now, d);
	}
	Fire(d);
}

void Host::SetTurnOrder(const std::vector<uint8_t> &slots)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::vector<uint8_t> order;
		for(uint8_t slot : slots)
		{
			bool known = std::find(turn_order.begin(), turn_order.end(), slot) != turn_order.end();
			if(known && std::find(order.begin(), order.end(), slot) == order.end())
				order.push_back(slot);
		}
		for(uint8_t slot : turn_order)
		{
			if(std::find(order.begin(), order.end(), slot) == order.end())
				order.push_back(slot);
		}
		if(order == turn_order)
			return;
		turn_order = order;
		ControlChanged(NowMs(), d);
	}
	Fire(d);
}

void Host::SetGuestSystemButtons(bool allowed)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(guests_system_buttons == allowed)
			return;
		guests_system_buttons = allowed;
		for(auto &entry : guests)
		{
			if(entry.second->confirmed)
				mixer.SetMask(entry.second->slot, GuestMask(*entry.second));
		}
		d.logs.push_back(allowed ? "Guests may press PS and Share again" : "The PS and Share buttons of guests do not reach the console");
		ControlChanged(NowMs(), d);
	}
	Fire(d);
}

bool Host::SkinOwned(const Guest &g, const std::vector<uint8_t> &file, int64_t now) const
{
	// A supporter has every skin, but an earned one only by its proof as anybody else
	if(g.supporter && !(config.skin_earned && config.skin_earned(file)))
		return true;
	// Before proofs are needed, also apps that send none (before 0.9.8)
	const bool before = config.proofs_required_from == 0 || now < config.proofs_required_from;
	if(g.ownership_proof.empty())
		return before;
	OwnershipProof proof;
	if(CheckOwnershipProof(g.ownership_proof, config.proof_public_key, now, &proof) != OwnershipCheck::Valid || proof.kind != "skin")
		return before;
	// The proof is this guest's installation's, for this Hello and this skin
	if(!CheckInstallationSignature(proof.installation, OwnershipChallenge(g.hello_nonce, g.look.skin.hash), g.ownership_sig))
		return before;
	const std::string id = config.skin_id_of ? config.skin_id_of(file) : std::string();
	return (!id.empty() && id == proof.id) || before;
}

bool Host::SupporterOf(const HelloPayload &hello) const
{
	// The proof of 1.2.3 on, then the key older apps send (the heart is all it gives here)
	const int64_t now = static_cast<int64_t>(WallClockMs() / 1000);
	return (!config.proof_public_key.empty()
			   && CheckSupporterProof(hello.supporter_proof, hello.supporter_sig, hello.guest_nonce, config.proof_public_key, now))
		|| SupporterValid(hello.supporter_key);
}

std::vector<std::string> Host::WearsOf(const HelloPayload &hello, bool supporter) const
{
	std::vector<std::string> out;
	const int64_t now = static_cast<int64_t>(WallClockMs() / 1000);
	for(const Wear &wear : hello.wears)
	{
		if(out.size() >= kMaxWears || !ValidWearItem(wear.item))
			continue;
		const std::string kind = wear.item.substr(0, wear.item.find(':'));
		if(!WornOf(out, kind).empty())
			continue;
		if((supporter && !WearNeedsProof(wear.item))
			|| (!config.proof_public_key.empty()
				&& CheckWearProof(wear.proof, wear.sig, hello.guest_nonce, wear.item, config.proof_public_key, now)))
			out.push_back(wear.item);
	}
	return out;
}

void Host::SetOwnWears(const std::vector<std::string> &wears)
{
	const std::vector<std::string> clean = OneOfEachKind(wears);
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(clean == config.own_wears)
			return;
		config.own_wears = clean;
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

bool Host::SupporterValid(const std::string &key) const
{
	if(key.empty() || config.supporter_public_key.empty())
		return false;
	const int64_t now = static_cast<int64_t>(WallClockMs() / 1000);
	return CheckSupporterKey(key, config.supporter_public_key, now, {}) == SupporterCheck::Valid;
}

void Host::SetOwnSupporterKey(const std::string &key)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		config.own_supporter_key = key;
		const bool valid = SupporterValid(key);
		if(valid == own_supporter)
			return;
		own_supporter = valid;
		state_seq++;
		BroadcastState(NowMs());
		d.guests_changed = true;
	}
	Fire(d);
}

ControlState Host::Control()
{
	std::lock_guard<std::mutex> lock(mutex);
	return BuildControl(NowMs());
}

void Host::KickGuest(uint8_t slot, bool block)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Guest *g = FindBySlot(slot);
		if(!g)
			return;
		if(block && g->player_id)
		{
			refused_players.insert(g->player_id);
			admitted_players.erase(g->player_id);
		}
		// Let in again, they come without the host's mouse and keyboard
		if(g->player_id)
			key_mouse_players.erase(g->player_id);
		SendBye(*g, ByeReason::Kicked);
		SendBye(*g, ByeReason::Kicked);
		RemoveGuest(g->conn_id, d, block ? "was removed and blocked" : "was removed");
	}
	Fire(d);
}

// ------------------------------------------------------------------ who gets in

/** A player that sends no id is told apart by its nonce, which stays the same while it knocks. */
static uint64_t KnockKey(const HelloPayload &hello)
{
	if(hello.player_id)
		return hello.player_id;
	uint64_t key = 0;
	std::memcpy(&key, hello.guest_nonce.data(), sizeof(key));
	return key | 1;
}

void Host::LetIn(uint64_t player)
{
	admitted_players.insert(player);
	admitted_before.erase(player);
}

Host::Admission Host::CheckAdmission(const HelloPayload &hello, bool web_guest, bool ask, const std::string &network,
		uint64_t now_ms, Deferred &d)
{
	const uint64_t player = KnockKey(hello);
	if(refused_players.count(player))
		return Admission::Refused;
	// A ticket of the viewer queue: in at once if this host holds it for this player, else not at all
	if(!hello.ticket.empty())
	{
		auto it = tickets.find(hello.ticket);
		if(TicketOf(hello, now_ms) == nullptr || it == tickets.end())
			return Admission::Refused;
		if(it->second.player == 0)
		{
			it->second.player = player;
			d.logs.push_back((hello.name.empty() ? std::string("Somebody") : CleanName(hello.name, 1)) + " comes in from the viewer queue");
		}
		return Admission::In;
	}
	// Who is in, or was in this session, comes back without being asked again. Not a viewer whose turn is over
	bool known = admitted_players.count(player) > 0 && !(ask && admitted_before.count(player));
	for(auto &entry : guests)
		known = known || (hello.player_id && entry.second->player_id == hello.player_id && entry.second->ticket.empty());
	if(known)
		return Admission::In;
	if(locked)
		return Admission::Locked;
	if(config.join_policy != JoinPolicy::Ask && !ViewersDoor() && !ask)
		return Admission::In;

	for(Knock &k : knocks)
	{
		if(k.player == player)
		{
			k.last_ms = now_ms;
			k.ask = ask;
			return Admission::Wait;
		}
	}
	std::vector<AtTheDoor> waiting;
	for(const Knock &k : knocks)
		waiting.push_back({ k.network, k.last_ms });
	size_t goes = 0;
	if(!RoomAtTheDoor(waiting, network, now_ms, goes))
		return Admission::Wait;
	if(goes < knocks.size())
		knocks.erase(knocks.begin() + static_cast<std::ptrdiff_t>(goes));
	Knock k;
	k.id = next_knock_id++;
	k.player = player;
	k.name = hello.name.empty() ? std::string("Somebody") : CleanName(hello.name, 1);
	k.web = web_guest;
	k.ask = ask;
	k.network = network;
	k.last_ms = now_ms;
	if(!knocks_unlogged++)
		knock_line = k.name + (web_guest ? " asks to join from a web browser" : " asks to join");
	knocks.push_back(k);
	knocks_changed = true; // TickPending() tells
	return Admission::Wait;
}

bool Host::StartsInControl(uint64_t player_id) const
{
	if(player_id)
	{
		auto choice = control_choice.find(player_id);
		if(choice != control_choice.end())
			return choice->second;
	}
	return config.join_policy != JoinPolicy::WatchFirst;
}

void Host::TickPending(uint64_t now_ms, Deferred &d)
{
	// Who stopped knocking has given up, or its app is gone
	size_t before = knocks.size();
	knocks.erase(std::remove_if(knocks.begin(), knocks.end(), [&](const Knock &k) {
		return now_ms - k.last_ms > config.pending_timeout_ms;
	}), knocks.end());
	knocks_changed = knocks_changed || knocks.size() != before;
	// One word to the app and one line in the log for many
	if(knocks_changed && ElapsedMs(now_ms, knocks_told_ms) >= kKnocksTellMs)
	{
		knocks_changed = false;
		knocks_told_ms = now_ms;
		d.pending_changed = true;
	}
	if(knocks_unlogged && ElapsedMs(now_ms, knocks_logged_ms) >= kKnocksLogMs)
	{
		d.logs.push_back(knock_line + (knocks_unlogged > 1 ? ", and " + std::to_string(knocks_unlogged - 1) + " more" : std::string()));
		knocks_unlogged = 0;
		knocks_logged_ms = now_ms;
	}
	if(ElapsedMs(now_ms, knock_notice_ms) >= knock_notice_wait_ms)
	{
		for(Knock &k : knocks)
		{
			if(k.noticed)
				continue;
			k.noticed = true;
			if(d.knock)
				d.knock_more++;
			else
			{
				d.knock = true;
				d.knock_first.id = k.id;
				d.knock_first.name = k.name;
				d.knock_first.web = k.web;
			}
		}
		if(d.knock)
		{
			const bool pause = !knock_notice_wait_ms || ElapsedMs(now_ms, knock_notice_ms) >= kKnockNoticePauseMs;
			knock_notice_wait_ms = pause ? kKnockNoticeMs : std::min(knock_notice_wait_ms * 2, kKnockNoticeMostMs);
			knock_notice_ms = now_ms;
		}
	}
	// A ticket nobody came with in time is gone (the queue calls the next one)
	for(auto it = tickets.begin(); it != tickets.end();)
	{
		if(it->second.player == 0 && it->second.expires_ms <= now_ms)
			it = tickets.erase(it);
		else
			++it;
	}
}

void Host::SetJoinPolicy(JoinPolicy policy)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(config.join_policy == policy)
			return;
		config.join_policy = policy;
		// Nobody is asked any more: who waits gets in at its next Hello. Not who may have come with an
		// earlier invite: they are asked about at every door
		if(policy != JoinPolicy::Ask && !ViewersDoor() && !knocks.empty())
		{
			for(const Knock &k : knocks)
			{
				if(!k.ask)
					LetIn(k.player);
			}
			knocks.erase(std::remove_if(knocks.begin(), knocks.end(), [](const Knock &k) { return !k.ask; }), knocks.end());
			d.pending_changed = true;
		}
	}
	Fire(d);
}

JoinPolicy Host::GetJoinPolicy()
{
	std::lock_guard<std::mutex> lock(mutex);
	return config.join_policy;
}

std::vector<PendingGuest> Host::Pending()
{
	std::lock_guard<std::mutex> lock(mutex);
	std::vector<PendingGuest> out;
	for(const Knock &k : knocks)
	{
		PendingGuest p;
		p.id = k.id;
		p.name = k.name;
		p.web = k.web;
		out.push_back(p);
	}
	return out;
}

void Host::Admit(uint64_t pending_id, bool allow)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = std::find_if(knocks.begin(), knocks.end(), [&](const Knock &k) { return k.id == pending_id; });
		if(it == knocks.end())
			return;
		if(allow)
			LetIn(it->player);
		else
			refused_players.insert(it->player);
		d.logs.push_back(it->name + (allow ? " was let in" : " was not let in"));
		knocks.erase(it);
		d.pending_changed = true;
	}
	Fire(d);
}

void Host::SetLocked(bool closed)
{
	std::lock_guard<std::mutex> lock(mutex);
	locked = closed;
}

bool Host::Locked()
{
	std::lock_guard<std::mutex> lock(mutex);
	return locked;
}

std::vector<GuestInfo> Host::Guests()
{
	std::lock_guard<std::mutex> lock(mutex);
	std::vector<GuestInfo> out;
	for(auto &entry : guests)
	{
		const Guest &g = *entry.second;
		if(!g.confirmed)
			continue;
		GuestInfo info;
		info.slot = g.slot;
		info.name = g.name;
		info.address = g.web_peer || g.relay_peer ? g.web_address : g.addr.ToString();
		info.web = g.browser;
		info.want = g.want;
		info.controller = g.controller;
		info.battery = g.battery;
		info.twitch = g.twitch;
		info.can_control = g.can_control;
		info.in_control = g.in_control;
		info.key_mouse = KeyMouseGoes(g);
		info.desktop = g.desktop_allowed;
		info.friend_proven = g.friend_proven;
		info.friend_fp = g.friend_fp;
		info.line_certain = g.line_certain;
		info.supporter = g.supporter;
		info.picture = g.step;
		info.picture_reason = g.picture_reason;
		info.picture_known = g.picture_known;
		info.rtt_ms = g.rtt_ms;
		info.media = ShownMedia(g);
		info.cam_blocked = g.cam_blocked;
		info.chat_blocked = g.chat_blocked;
		info.ticket = g.ticket;
		if(blobs.HasPicture(g.avatar))
			info.avatar = g.avatar;
		info.look = ShownLook(g);
		info.wears = g.wears;
		out.push_back(info);
	}
	std::sort(out.begin(), out.end(), [](const GuestInfo &a, const GuestInfo &b) { return a.slot < b.slot; });
	return out;
}

std::vector<GuestStatsInfo> Host::GuestStats()
{
	const uint64_t now_ms = NowMs();
	std::lock_guard<std::mutex> lock(mutex);
	std::vector<GuestStatsInfo> out;
	for(auto &entry : guests)
	{
		const Guest &g = *entry.second;
		if(!g.confirmed)
			continue;
		GuestStatsInfo info;
		info.slot = g.slot;
		info.name = g.name;
		info.route = g.browser ? (g.relay_peer ? GuestRoute::BrowserRelay : GuestRoute::Browser)
		           : g.relay_peer ? GuestRoute::Relay : GuestRoute::Direct;
		info.video = (g.want & kWantVideo) != 0;
		info.picture = g.step;
		info.rtt_ms = g.rtt_ms;
		info.reports = g.stats_ability;
		info.have_report = g.have_report;
		if(g.have_report)
		{
			info.report = g.report;
			info.report_age_ms = now_ms >= g.report_ms ? now_ms - g.report_ms : 0;
		}
		// The report's loss where it says one (a page has no Ping that does), else the Ping's
		info.loss_permille = g.have_report && g.report.loss_permille != kStatUnknown16 ? g.report.loss_permille
		                   : g.loss_permille != 0xffff ? g.loss_permille : kStatUnknown16;
		info.frame_times.assign(g.frame_times.begin(), g.frame_times.end());
		info.fell_behind = g.browser ? g.web_starved_count : 0;
		out.push_back(std::move(info));
	}
	std::sort(out.begin(), out.end(), [](const GuestStatsInfo &a, const GuestStatsInfo &b) { return a.slot < b.slot; });
	return out;
}

void Host::BuildInputs(uint64_t now_ms, InputsSnapshot &s)
{
	s.players.clear();
	s.players.push_back(ToPlayerInput(0, mixer.Raw(InputMixer::kHostSource, now_ms)));
	for(auto &entry : guests)
	{
		const Guest &g = *entry.second;
		if(g.confirmed)
			s.players.push_back(ToPlayerInput(g.slot, mixer.Raw(g.slot, now_ms)));
	}
	std::sort(s.players.begin(), s.players.end(),
		[](const PlayerInput &a, const PlayerInput &b) { return a.slot < b.slot; });
	s.combined = ToPlayerInput(0, mixer.Mix(now_ms));
}

void Host::SendInputs(uint64_t now_ms)
{
	bool wanted = false;
	for(auto &entry : guests)
	{
		if(entry.second->confirmed && (entry.second->want & kWantInputs))
		{
			wanted = true;
			break;
		}
	}
	if(!wanted || now_ms - last_inputs_ms < kInputsMinIntervalMs)
		return;
	InputsSnapshot s;
	BuildInputs(now_ms, s);
	if(s.SameInputs(last_inputs) && now_ms - last_inputs_ms < kInputsRefreshMs)
		return;
	s.seq = last_inputs.seq + 1;
	last_inputs = s;
	last_inputs_ms = now_ms;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteInputs(w, s);
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed && (g.want & kWantInputs))
			to.push_back(&g);
	}
	SendToEach(to, PacketType::Inputs, payload);
}

void Host::PollBlobs(uint64_t now_ms)
{
	if(now_ms - last_blob_poll_ms < kBlobPollIntervalMs)
		return;
	last_blob_poll_ms = now_ms;
	std::vector<BlobStore::Request> requests;
	chat_blobs.Poll(now_ms, requests, 4);
	for(const BlobStore::Request &request : requests)
	{
		// Ask the guest whose message it came with
		auto from = chat_blob_from.find(request.hash);
		auto it = from == chat_blob_from.end() ? guests.end() : guests.find(from->second);
		if(it == guests.end() || !it->second->confirmed)
			continue;
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		WriteBlobRequest(w, request.hash, request.index);
		SendToGuest(*it->second, PacketType::BlobRequest, payload);
	}
	blobs.Poll(now_ms, requests);
	for(const BlobStore::Request &request : requests)
	{
		// Ask the guest whose picture it is
		for(auto &entry : guests)
		{
			Guest &g = *entry.second;
			const bool its_skin = g.look.kind == LookKind::Skin && !g.skin_ok && g.look.skin.hash == request.hash;
			const bool its_cover = g.slot == dj_slot && g.dj_cover.Valid() && g.dj_cover.hash == request.hash;
			if(g.confirmed && ((g.avatar.Valid() && g.avatar.hash == request.hash) || its_skin || its_cover))
			{
				std::vector<uint8_t> payload;
				ByteWriter w(payload);
				WriteBlobRequest(w, request.hash, request.index);
				SendToGuest(g, PacketType::BlobRequest, payload);
				break;
			}
		}
	}
}

// ------------------------------------------------------------------ guests in a web browser

Host::Guest *Host::FindByWebPeer(uint64_t peer_id)
{
	for(auto &entry : guests)
	{
		if(entry.second->web_peer == peer_id)
			return entry.second.get();
	}
	return nullptr;
}

void Host::OnOtherNotes(const std::vector<std::string> &texts)
{
	// With a relay, browsers connect to the relay: it answers their notes
	if(relay_on)
	{
		ForwardWebNotes(texts);
		return;
	}
	if(!web || holds_back)
		return;
	for(const std::string &text : texts)
	{
		WebOffer offer;
		Secret secret;
		{
			std::lock_guard<std::mutex> lock(mutex);
			secret = invite.Invite(); // SetSecret() may change it
		}
		if(!OpenWebOffer(secret, text, offer))
			continue;
		const uint64_t now_ms = NowMs();
		{
			// A note stays at the meeting point for half a minute and is seen again and again
			std::lock_guard<std::mutex> lock(mutex);
			if(secret != invite.Invite() || std::find(web_seen.begin(), web_seen.end(), offer.peer_id) != web_seen.end())
				continue;
			// Before the offer: once it is taken the browser may be there at any moment (HandleGateHello)
			web_seen.push_back(offer.peer_id);
			if(web_seen.size() > kMaxWebSeen)
				web_seen.pop_front();
		}
		const bool taken = web->Offer(offer);
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(taken)
				AwaitFriend(offer.peer_id, now_ms);
			else // as many as can be are on their way in: its turn comes when the note is seen again
				web_seen.erase(std::remove(web_seen.begin(), web_seen.end(), offer.peer_id), web_seen.end());
		}
		if(taken && callbacks.on_log)
			callbacks.on_log("A friend is on the way in from a web browser");
	}
}

void Host::OnWebAnswers()
{
	// With a relay, the relay answers browsers (this gateway only waits for going on without it)
	if(relay_on || holds_back)
		return;
	// On the gateway's own thread, which outlives this call: the gateway does too
	WebGateway *gateway;
	{
		std::lock_guard<std::mutex> lock(mutex);
		gateway = web.get();
	}
	// One after the other, each with the answers as they are by then
	std::lock_guard<std::mutex> one(web_note_mutex);
	if(gateway)
	{
		SetWebNote(gateway->Answers());
		return;
	}
	WebAnswers none;
	none.protocol = kProtocolVersion;
	none.no_browsers = true;
	SetWebNote(none);
}

void Host::SetRelayAnswers(const std::string &text)
{
	if(!meet_worker)
		return;
	if(!relay_on && !holds_back)
	{
		OnWebAnswers();
		return;
	}
	InviteKey key;
	WebAnswers answers;
	{
		std::lock_guard<std::mutex> lock(mutex);
		key = invite;
		answers.no_browsers = !config.web.enabled || (trunk.state == RelayState::Ok && !trunk.web);
	}
	if(!key.Provable() || holds_back)
	{
		meet_worker->SetExtraNote(text);
		return;
	}
	// The relay does not have the invite's key: its answers go out with this host's signature
	WebAnswers from_relay;
	if(OpenWebAnswers(key.Invite(), text, from_relay))
		answers = from_relay;
	answers.protocol = kProtocolVersion;
	SetWebNote(answers);
}

void Host::SetWebNote(WebAnswers answers)
{
	if(!meet_worker)
		return;
	InviteKey key;
	{
		std::lock_guard<std::mutex> lock(mutex);
		key = invite; // SetSecret() may change it
	}
	// As many as fit into one note; the others' turn comes when these are in
	std::string text;
	while(!SealWebAnswers(key, answers, text) && !answers.answers.empty())
		answers.answers.pop_back();
	// Nobody on the way in: no note. But pages look for the host itself first where the invite names it
	if(answers.answers.empty() && !key.Provable())
		text.clear();
	meet_worker->SetExtraNote(text, &key.Invite(), key.Provable() ? [key, answers] {
		std::string again;
		return SealWebAnswers(key, answers, again) ? again : std::string();
	} : std::function<std::string()>());
}

void Host::OnWebMessage(uint64_t peer_id, const uint8_t *data, size_t size)
{
	if(!size)
		return;
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(stop_requested || !running || !web)
			return;
		uint64_t now = NowMs();
		PacketType type = static_cast<PacketType>(data[0]);
		if(type == PacketType::Hello)
		{
			if(size < 2)
				return;
			Gate gate;
			gate.web_peer = peer_id;
			gate.browser = true;
			gate.address = web->PeerAddress(peer_id);
			HandleGateHello(gate, data[1], data + 2, size - 2, now, d);
		}
		else if(Guest *g = FindByWebPeer(peer_id))
		{
			g->last_rx_ms = now;
			HandleGuestPacket(*g, type, data + 1, size - 1, now, d);
		}
	}
	Fire(d);
}

void Host::OnWebClosed(uint64_t peer_id)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(Guest *g = FindByWebPeer(peer_id))
			RemoveGuest(g->conn_id, d, "left (the browser's connection ended)");
	}
	Fire(d);
}

void Host::SendGateFrame(const Gate &gate, PacketType type, const uint8_t *payload, size_t size)
{
	if(gate.relay_peer)
	{
		RelayFrame(gate.relay_peer, type, payload, size);
		return;
	}
	// A browser gets the packet without header and seal: its connection provides both
	if(!web || size > kMaxPayload)
		return;
	uint8_t frame[1 + kMaxPayload];
	frame[0] = static_cast<uint8_t>(type);
	if(size)
		std::memcpy(frame + 1, payload, size);
	web->Send(gate.web_peer, frame, 1 + size);
}

void Host::CloseGate(const Gate &gate, uint64_t now_ms)
{
	if(gate.relay_peer)
		RelayClose(gate.relay_peer); // the relay waits a moment itself
	// Once for each, however often it goes on saying Hello
	else if(std::none_of(web_closing.begin(), web_closing.end(),
		[&](const std::pair<uint64_t, uint64_t> &c) { return c.first == gate.web_peer; }))
		web_closing.emplace_back(gate.web_peer, now_ms + kWebCloseDelayMs);
}

void Host::HandleGateHello(const Gate &gate, uint8_t version, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d)
{
	// Answers as a browser gets them, without the guest's nonce, which the relay puts in for a
	// guest in the app. That one's key, if it sent one: the relay is no part of the exchange, but the
	// host's signature goes through it as it is (hostproof.h). A browser has the connection's certificates
	const Key mark = HelloMark(std::vector<uint8_t>(payload, payload + size));
	Key guest_key{};
	bool has_key = false;
	HelloPayload hello;
	auto answer = [&](PacketType type, std::vector<uint8_t> body) {
		if(SignAnswer(type, body, has_key ? &mark : nullptr, NetworkOf(gate.address), now_ms))
			SendGateFrame(gate, type, body.data(), body.size());
	};
	auto reject = [&](RejectReason reason) {
		std::vector<uint8_t> body(kHandshakeNonceSize, 0);
		body.push_back(static_cast<uint8_t>(reason));
		answer(PacketType::Reject, std::move(body));
		CloseGate(gate, now_ms);
	};
	auto send_welcome = [&](const Guest &g) {
		if(!g.relay_peer)
		{
			web->Send(g.web_peer, g.welcome_packet.data(), g.welcome_packet.size());
			return;
		}
		std::vector<uint8_t> m;
		ByteWriter w(m);
		w.U8(static_cast<uint8_t>(TrunkMessage::Welcome));
		w.U32(g.relay_peer);
		w.U8(g.slot);
		w.Bytes(g.welcome_packet.data(), g.welcome_packet.size());
		SendTrunk(m);
	};

	if(version != kProtocolVersion)
	{
		reject(RejectReason::Version);
		return;
	}
	ByteReader r(payload, size);
	if(!ReadHello(r, hello))
		return;
	has_key = !gate.browser && ReadExchangeField(hello.supporter_key, hello.guest_nonce, guest_key);
	last_hello_ms = now_ms;

	// The guest repeats its Hello until it hears a Welcome
	if(Guest *known = gate.relay_peer ? FindByRelayPeer(gate.relay_peer) : FindByWebPeer(gate.web_peer))
	{
		send_welcome(*known);
		return;
	}

	// What counts is the invite a browser's connection was opened with. The relay sees to that for its own;
	// behind one that does not nobody can tell, and whoever comes is asked about
	bool ask = false;
	if(gate.browser && invite_changed)
	{
		if(gate.relay_peer)
			ask = !trunk.web_by_invite;
		else if(std::find(web_seen.begin(), web_seen.end(), gate.web_peer) == web_seen.end())
		{
			reject(RejectReason::Refused);
			return;
		}
	}

	KeepTicket(hello);
	switch(CheckAdmission(hello, gate.browser, ask, NetworkOf(gate.address), now_ms, d))
	{
		case Admission::In:
			break;
		case Admission::Wait:
			answer(PacketType::Waiting, std::vector<uint8_t>(kHandshakeNonceSize, 0));
			return;
		case Admission::Refused:
			reject(RejectReason::Refused);
			return;
		case Admission::Locked:
			reject(RejectReason::Locked);
			return;
	}
	// More signatures than a host makes at once: this guest's turn comes with its next Hello. Until then it keeps its place
	const bool signs = has_key && invite.Provable();
	if(signs && !proof_budget.Left(NetworkOf(gate.address), now_ms))
		return;
	// The same player joining again takes its old place over, as in HandleHello()
	uint8_t previous_slot = 0;
	if(hello.player_id)
	{
		for(auto &entry : guests)
		{
			if(entry.second->player_id == hello.player_id)
			{
				previous_slot = entry.second->slot;
				RemoveGuest(entry.first, d, "is joining again");
				break;
			}
		}
	}
	if(!previous_slot && hello.player_id)
	{
		auto remembered = remembered_slots.find(hello.player_id);
		if(remembered != remembered_slots.end())
			previous_slot = remembered->second;
	}
	uint8_t highest = 0;
	const Room room = RoomFor(hello, highest);
	if(room != Room::Fits)
	{
		if(room == Room::TooLargeForItsApp)
			d.logs.push_back(CleanName(hello.name, 1) + " could not join: their " + (gate.browser ? "page" : "app")
				+ " is older and shows no room this large");
		reject(RejectReason::Full);
		return;
	}

	auto g = std::make_unique<Guest>();
	g->slot = FreeSlot(previous_slot, highest);
	if(g->slot == 0)
	{
		reject(RejectReason::Full);
		return;
	}
	if(signs && !proof_budget.Take(NetworkOf(gate.address), now_ms))
		return;
	g->big_rooms = (hello.abilities & kAbilityBigRooms) != 0;
	g->video_parity = (hello.abilities & kAbilityVideoParity) != 0;
	g->stats_ability = (hello.abilities & kAbilityStats) != 0;
	do
	{
		RandomBytes(reinterpret_cast<uint8_t *>(&g->conn_id), sizeof(g->conn_id));
	} while(g->conn_id == 0 || guests.count(g->conn_id));
	g->web_peer = gate.web_peer;
	g->relay_peer = gate.relay_peer;
	g->browser = gate.browser;
	g->web_address = gate.address;
	g->name = CleanName(hello.name, g->slot);
	g->created_ms = now_ms;
	g->last_rx_ms = now_ms;
	g->want = hello.want;
	g->controller = hello.controller;
	g->battery = hello.battery;
	g->player_id = hello.player_id;
	g->supporter = SupporterOf(hello);
	g->wears = WearsOf(hello, g->supporter);
	g->avatar = hello.avatar;
	g->look = hello.look;
	g->skin_ok = false;
	g->ownership_proof = hello.ownership_proof;
	g->ownership_sig = hello.ownership_sig;
	g->hello_nonce = hello.guest_nonce;
	g->joined = invite;
	// A page says with its nonce which two certificates its connection has: somebody in between has another
	if(gate.web_peer && web)
	{
		const std::array<uint8_t, kWebFingerprintSize> there = web->PeerFingerprint(gate.web_peer);
		g->line_certain = there != std::array<uint8_t, kWebFingerprintSize>{}
			&& hello.guest_nonce == NonceOfBrowser(web->Answers().fingerprint, there);
	}
	g->media = hello.media & kMediaOwnMask;
	g->can_control = StartsInControl(hello.player_id);
	g->key_mouse_allowed = hello.player_id && key_mouse_players.count(hello.player_id);
	g->auto_picture = AutoPicture(config.auto_picture);
	g->network = NetworkOf(gate.address);
	g->resend = budgets_left.Take(g->network, now_ms);
	ApplyTicket(*g, hello, now_ms);
	if(hello.player_id && g->ticket.empty())
		LetIn(hello.player_id);

	WelcomePayload welcome;
	welcome.conn_id = g->conn_id;
	welcome.slot = g->slot;
	welcome.host_name = config.name;
	welcome.stream = stream;
	welcome.audio = audio;
	// For the relay without the type in front: it seals it for a guest in the app
	if(!g->relay_peer)
		g->welcome_packet.push_back(static_cast<uint8_t>(PacketType::Welcome));
	std::vector<uint8_t> body;
	ByteWriter w(body);
	WriteWelcome(w, welcome);
	if(signs && !AppendAnswerProof(body, PacketType::Welcome, mark, nullptr, &invite))
		return;
	g->welcome_packet.insert(g->welcome_packet.end(), body.begin(), body.end());
	send_welcome(*g);

	Guest &added = *g;
	guests[added.conn_id] = std::move(g);
	// Nobody but a holder of the invite gets this far. A browser counts at once; a guest in the
	// app, as on this host's own socket, once its first sealed packet shows it has the Welcome.
	if(added.browser)
		ConfirmGuest(added, now_ms, d);
}

bool Host::WebHoldVideo(Guest &g, uint64_t now_ms)
{
	if(!web)
		return true; // sharing is ending
	if(!web->Buffered(g.web_peer))
		g.web_backlog_ms = 0;
	else if(!g.web_backlog_ms)
		g.web_backlog_ms = now_ms;
	if(!g.web_starved && g.web_backlog_ms && ElapsedMs(now_ms, g.web_backlog_ms) > kWebBacklogMs)
	{
		// Nothing more until what waits has gone out; then the stream starts over with a key frame
		g.web_starved = true;
		g.awaiting_key = true;
		if(!g.restart_counted)
		{
			g.restart_counted = true;
			g.auto_picture.OnBehind(now_ms);
		}
	}
	return g.web_starved;
}

void Host::TickWeb(uint64_t now_ms, Deferred &d)
{
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.web_peer || !g.web_starved || web->Buffered(g.web_peer))
			continue;
		g.web_starved = false;
		g.web_backlog_ms = 0;
		// Once is a hiccup. Again and again within seconds, its connection cannot carry the picture
		// as the console sends it, and each new start is a key frame for everybody: the host
		// should know, because only a lower bitrate for the session changes that
		if(!g.web_starved_since_ms || ElapsedMs(now_ms, g.web_starved_since_ms) > kWebBehindWindowMs)
		{
			g.web_starved_since_ms = now_ms;
			g.web_starved_count = 0;
		}
		g.web_starved_count++;
		if(g.web_starved_count >= kWebBehindCount && !g.web_behind_told)
		{
			g.web_behind_told = true;
			d.behind.emplace_back(g.slot, g.name);
			d.logs.push_back(g.name + "'s browser cannot keep up with the picture: it had to start over "
				+ std::to_string(g.web_starved_count) + " times within " + std::to_string(kWebBehindWindowMs / 1000) + " s");
		}
		if(g.want & kWantVideo)
			RequestKeyframeFor(g, now_ms, d);
	}
	for(auto it = web_closing.begin(); it != web_closing.end();)
	{
		if(now_ms < it->second)
		{
			++it;
			continue;
		}
		// Not if a player has come back under the same connection in the meantime
		if(!FindByWebPeer(it->first))
			web->Close(it->first);
		it = web_closing.erase(it);
	}
}

// ------------------------------------------------------------------ chat

void Host::HandleChatUp(Guest &g, ByteReader &r, uint64_t now_ms, Deferred &d)
{
	ChatMessage m;
	if(!ReadChatMessage(r, m))
		return;
	// Always acknowledged: the earlier answer may have been lost
	std::vector<uint8_t> ack;
	ByteWriter w(ack);
	w.U32(m.seq);
	SendToGuest(g, PacketType::ChatUpAck, ack);
	if(std::find(g.chat_up_seen.begin(), g.chat_up_seen.end(), m.seq) != g.chat_up_seen.end())
		return;
	g.chat_up_seen.push_back(m.seq);
	if(g.chat_up_seen.size() > kChatUpSeenSize)
		g.chat_up_seen.pop_front();
	// The host does not pass on what this one writes (acknowledged all the same, or it would send it again)
	if(g.chat_blocked)
		return;

	m.up_id = m.seq;
	m.slot = g.slot;
	m.name = g.name;
	m.flags = 0;
	// An answer only to a message everybody can still see
	if(!InChatLog(m.reply))
		m.reply = 0;
	if(m.embed.image.Valid())
	{
		// The others will ask us for it, and we ask the writer
		chat_blob_from[m.embed.image.hash] = g.conn_id;
		chat_blobs.WantPicture(m.embed.image);
		TrackChatImage(m.embed.image.hash);
	}
	PostChat(m, now_ms);
	d.chats.push_back(m);
}

void Host::PostChat(ChatMessage &m, uint64_t now_ms)
{
	m.seq = ++chat_seq;
	m.time_ms = WallClockMs();
	chat_log.push_back(m);
	if(chat_log.size() > kChatLogSize)
		chat_log.pop_front();
	while(!chat_marks.reactions.empty() && chat_marks.reactions.begin()->first < chat_log.front().seq)
		chat_marks.reactions.erase(chat_marks.reactions.begin());
	// And what was deleted that long ago
	while(!chat_marks.deleted.empty() && *chat_marks.deleted.begin() < chat_log.front().seq)
		chat_marks.deleted.erase(chat_marks.deleted.begin());
	while(!chat_deleted_by.empty() && chat_deleted_by.begin()->first < chat_log.front().seq)
		chat_deleted_by.erase(chat_deleted_by.begin());
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(g.confirmed)
			SendChatTo(g, m.seq, now_ms, false);
	}
}

void Host::SendChatTo(Guest &g, uint32_t seq, uint64_t now_ms, bool history)
{
	auto it = std::find_if(chat_log.begin(), chat_log.end(), [seq](const ChatMessage &m) { return m.seq == seq; });
	if(it == chat_log.end())
	{
		g.chat_pending.erase(seq); // too old by now
		return;
	}
	ChatMessage m = *it;
	if(history)
		m.flags |= kChatHistory;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteChatMessage(w, m);
	SendToGuest(g, PacketType::Chat, payload);
	Guest::PendingChat &p = g.chat_pending[seq];
	if(!p.first_ms)
		p.first_ms = now_ms;
	p.last_ms = now_ms;
	p.history = history;
}

void Host::ResendChats(uint64_t now_ms)
{
	if(now_ms - last_chat_resend_ms < kChatResendMs / 4)
		return;
	last_chat_resend_ms = now_ms;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.confirmed)
			continue;
		std::vector<std::pair<uint32_t, bool>> due;
		for(auto it = g.chat_pending.begin(); it != g.chat_pending.end();)
		{
			// A message the host itself wrote carries the time of the thread that wrote it,
			// which can be newer than now_ms
			if(ElapsedMs(now_ms, it->second.first_ms) > kChatGiveUpMs)
				it = g.chat_pending.erase(it);
			else
			{
				if(ElapsedMs(now_ms, it->second.last_ms) >= kChatResendMs)
					due.emplace_back(it->first, it->second.history);
				++it;
			}
		}
		for(const auto &item : due)
			SendChatTo(g, item.first, now_ms, item.second);
		for(auto it = g.mark_pending.begin(); it != g.mark_pending.end();)
		{
			if(ElapsedMs(now_ms, it->second.first_ms) > kChatGiveUpMs)
			{
				it = g.mark_pending.erase(it);
				continue;
			}
			if(ElapsedMs(now_ms, it->second.last_ms) >= kChatResendMs)
			{
				it->second.last_ms = now_ms;
				SendToGuest(g, PacketType::ChatMark, it->second.payload);
			}
			++it;
		}
	}
}

void Host::SendNewKey(Guest &g, uint64_t now_ms)
{
	NewKey k;
	k.number = new_key_number;
	k.secret = invite.Invite();
	if(g.new_key_signed != new_key_number)
	{
		g.new_key_payload.clear();
		ByteWriter w(g.new_key_payload);
		WriteNewKey(w, k);
		// A guest that saw who its host is takes it only from that one: signed with the key it checked then,
		// whatever invites came after. Older apps and pages do not read that far
		if(g.joined.Provable())
			AppendNewKeyProof(g.new_key_payload, g.joined, k.secret, k.number, g.hello_nonce);
		g.new_key_signed = new_key_number;
	}
	g.new_key_sent_ms = now_ms;
	SendToGuest(g, PacketType::NewKey, g.new_key_payload);
}

void Host::TickNewKey(uint64_t now_ms)
{
	// First the new room at the meeting point is this host's. One that does not answer holds nobody up for long
	const bool waits = meet_worker && meet_worker->State() != MeetState::Ok;
	for(auto &entry : guests)
	{
		Guest &g = *entry.second;
		if(!g.new_key_since_ms || !g.confirmed)
			continue;
		if(ElapsedMs(now_ms, g.new_key_since_ms) > kChatGiveUpMs)
			g.new_key_since_ms = 0; // an app from before: it never answers
		else if(waits && ElapsedMs(now_ms, g.new_key_since_ms) < kNewKeyWaitMs)
			continue;
		else if(!g.new_key_sent_ms || ElapsedMs(now_ms, g.new_key_sent_ms) >= kChatResendMs)
			SendNewKey(g, now_ms);
	}
}

bool Host::ChangeMark(ChatMark m, uint64_t now_ms, Deferred &d)
{
	if(!ApplyChatMark(chat_marks, m))
		return false;
	for(auto &entry : guests)
	{
		if(entry.second->confirmed)
			SendMarkTo(*entry.second, m, now_ms);
	}
	d.chat_marks_changed = true;
	return true;
}

void Host::SendMarkTo(Guest &g, ChatMark m, uint64_t now_ms)
{
	// Every mark a number of its own: the guest applies them in that order
	m.mark = ++chat_mark_seq;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteChatMark(w, m);
	SendToGuest(g, PacketType::ChatMark, payload);
	Guest::PendingMark &p = g.mark_pending[m.mark];
	p.payload = payload;
	p.first_ms = now_ms;
	p.last_ms = now_ms;
}

bool Host::ReactionAllowed(uint32_t seq, uint8_t slot, const std::string &emoji) const
{
	const auto message = chat_marks.reactions.find(seq);
	if(message == chat_marks.reactions.end())
		return true;
	if(message->second.count(emoji))
		return true;
	if(message->second.size() >= kMaxReactionKinds)
		return false;
	size_t own = 0;
	for(const auto &kind : message->second)
		own += std::count(kind.second.begin(), kind.second.end(), slot) > 0 ? 1 : 0;
	return own < kMaxReactionsPerPlayer;
}

void Host::SetChatRead(uint32_t seq)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const auto at = chat_marks.read.find(0);
		if(!running || seq == 0 || seq > chat_seq || (at != chat_marks.read.end() && at->second >= seq))
			return;
		ChatMark m;
		m.kind = ChatMarkKind::Read;
		m.slot = 0;
		m.seq = seq;
		ChangeMark(m, NowMs(), d);
	}
	Fire(d);
}

void Host::React(uint32_t seq, const std::string &emoji, bool on)
{
	if(!ValidReaction(emoji))
		return;
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(!running || std::none_of(chat_log.begin(), chat_log.end(), [seq](const ChatMessage &m) { return m.seq == seq; }))
			return;
		ChatMark m;
		m.kind = ChatMarkKind::Reaction;
		m.slot = 0;
		m.seq = seq;
		m.on = on && ReactionAllowed(seq, 0, emoji);
		m.emoji = emoji;
		ChangeMark(m, NowMs(), d);
	}
	Fire(d);
}

void Host::DeleteChat(uint32_t seq)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if(!running || seq == 0)
			return;
		DeleteFromLog(seq, 0, nullptr, NowMs(), d);
	}
	Fire(d);
}

bool Host::InChatLog(uint32_t seq) const
{
	return seq != 0 && std::any_of(chat_log.begin(), chat_log.end(), [seq](const ChatMessage &m) { return m.seq == seq; });
}

void Host::DeleteFromLog(uint32_t seq, uint8_t slot, Guest *asking, uint64_t now_ms, Deferred &d)
{
	ChatMark m;
	m.kind = ChatMarkKind::Deleted;
	m.slot = slot;
	m.seq = seq;
	// Deleted already (the asking came again): the writer is told, so that it stops asking
	const auto done = chat_deleted_by.find(seq);
	if(done != chat_deleted_by.end())
	{
		if(asking && done->second == slot)
			SendMarkTo(*asking, m, now_ms);
		return;
	}
	// Only the writer's own, and only while everybody can still see it
	auto it = std::find_if(chat_log.begin(), chat_log.end(), [seq](const ChatMessage &c) { return c.seq == seq; });
	if(it == chat_log.end() || it->slot != slot)
		return;
	chat_log.erase(it);
	chat_deleted_by[seq] = slot;
	// Not sent to anybody any more (a newcomer's history, a guest still waiting for it)
	for(auto &entry : guests)
		entry.second->chat_pending.erase(seq);
	ChangeMark(m, now_ms, d);
}

ChatMarks Host::GetChatMarks()
{
	std::lock_guard<std::mutex> lock(mutex);
	return chat_marks;
}

void Host::TrackChatImage(const BlobHash &hash)
{
	if(std::find(chat_blob_order.begin(), chat_blob_order.end(), hash) != chat_blob_order.end())
		return;
	chat_blob_order.push_back(hash);
	while(chat_blob_order.size() > kMaxChatImages)
	{
		chat_blobs.Forget(chat_blob_order.front());
		chat_blob_from.erase(chat_blob_order.front());
		chat_blob_order.pop_front();
	}
}

bool Host::SendEmote(const std::string &pack, uint8_t index)
{
	Deferred d;
	{
		std::lock_guard<std::mutex> lock(mutex);
		const uint64_t now_ms = NowMs();
		if(!ValidEmotePack(pack) || index >= kEmotesPerPack || (own_emote_sent && now_ms - own_emote_ms < kEmoteGapMs))
			return false;
		own_emote_sent = true;
		own_emote_ms = now_ms;
		Emote e;
		e.slot = 0;
		e.id = ++own_emote_id;
		e.pack = pack;
		e.index = index;
		PassEmote(e, now_ms, d);
	}
	Fire(d);
	return true;
}

void Host::PassEmote(const Emote &e, uint64_t now_ms, Deferred &d)
{
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteEmote(w, e);
	PassNews(PacketType::Emote, payload, now_ms);
	d.emotes.push_back(e);
}

void Host::TellClip(uint8_t seconds)
{
	std::lock_guard<std::mutex> lock(mutex);
	ClipNews news;
	news.id = ++own_clip_id;
	news.seconds = seconds;
	std::vector<uint8_t> payload;
	ByteWriter w(payload);
	WriteClipNews(w, news);
	PassNews(PacketType::Clip, payload, NowMs());
}

void Host::PassNews(PacketType type, const std::vector<uint8_t> &payload, uint64_t now_ms)
{
	SendNewsToAll(type, payload);
	// Once more in a moment, for whoever lost it: they act on each (slot, id) once
	if(emote_repeats.size() < 64)
		emote_repeats.push_back({ now_ms + kEmoteRepeatMs, type, payload });
}

void Host::SendNewsToAll(PacketType type, const std::vector<uint8_t> &payload)
{
	std::vector<Guest *> to;
	for(auto &entry : guests)
	{
		if(entry.second->confirmed)
			to.push_back(entry.second.get());
	}
	SendToEach(to, type, payload);
}

void Host::RepeatEmotes(uint64_t now_ms)
{
	for(auto it = emote_repeats.begin(); it != emote_repeats.end();)
	{
		if(now_ms >= it->at_ms)
		{
			SendNewsToAll(it->type, it->payload);
			it = emote_repeats.erase(it);
		}
		else
			++it;
	}
}

ChatMessage Host::SendChat(const std::string &text, const ChatEmbed &embed, const std::vector<uint8_t> &image, uint32_t reply)
{
	ChatMessage m;
	m.text = TruncateUtf8(text, kMaxChatText);
	m.embed = embed;
	if(m.text.empty() && !m.embed.Valid())
		return m;
	m.name = config.name;
	m.slot = 0;
	std::lock_guard<std::mutex> lock(mutex);
	if(!running)
		return m;
	m.reply = InChatLog(reply) ? reply : 0;
	if(m.embed.Valid() && !image.empty() && image.size() <= kMaxChatImageSize)
	{
		m.embed.image = chat_blobs.Put(image);
		TrackChatImage(m.embed.image.hash);
	}
	else
		m.embed.image = BlobRef();
	PostChat(m, NowMs());
	return m;
}

BlobData Host::ChatImage(const BlobHash &hash)
{
	std::lock_guard<std::mutex> lock(mutex);
	return chat_blobs.Get(hash);
}

InputsSnapshot Host::Inputs()
{
	std::lock_guard<std::mutex> lock(mutex);
	InputsSnapshot s;
	BuildInputs(NowMs(), s);
	return s;
}

BlobRef Host::OwnAvatar()
{
	std::lock_guard<std::mutex> lock(mutex);
	return own_avatar;
}

BlobData Host::Avatar(const BlobHash &hash)
{
	std::lock_guard<std::mutex> lock(mutex);
	return blobs.Get(hash);
}

PlayerLook Host::OwnLook()
{
	std::lock_guard<std::mutex> lock(mutex);
	return own_look;
}

std::vector<std::string> Host::OwnWears()
{
	std::lock_guard<std::mutex> lock(mutex);
	return config.own_wears;
}

uint8_t Host::ShownMedia(const Guest &g) const
{
	uint8_t media = static_cast<uint8_t>(g.media | (g.silenced ? kMediaSilenced : 0));
	if(g.cam_blocked)
		media = static_cast<uint8_t>(media & ~kMediaCamera);
	return media;
}

PlayerLook Host::ShownLook(const Guest &g) const
{
	if(g.look.kind == LookKind::Skin)
		return g.skin_ok && blobs.Has(g.look.skin) ? g.look : PlayerLook();
	return g.look;
}

bool Host::HostInControl()
{
	std::lock_guard<std::mutex> lock(mutex);
	return host_in_control;
}

bool Host::AnyGuestWantsVideo()
{
	std::lock_guard<std::mutex> lock(mutex);
	for(auto &entry : guests)
	{
		if(entry.second->confirmed && (entry.second->want & kWantVideo))
			return true;
	}
	return false;
}

} // namespace coplay
