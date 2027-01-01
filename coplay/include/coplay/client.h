// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_CLIENT_H
#define COPLAY_CLIENT_H

#include <set>
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "blob.h"
#include "crypto.h"
#include "friends_crypto.h"
#include "hostproof.h"
#include "invite.h"
#include "media.h"
#include "meet.h"
#include "protocol.h"
#include "socket.h"
#include "video.h"

namespace coplay {

struct ClientConfig
{
	Invite invite;
	std::string name;
	/** Our picture (an image file's bytes, at most kMaxAvatarSize), or empty. */
	std::vector<uint8_t> avatar;
	uint8_t want = kWantAll;
	ControllerKind controller = ControllerKind::None;
	uint8_t battery = kBatteryUnknown;
	/** Random and the same across reconnects; lets the host give us our place back. 0 = none. */
	uint64_t player_id = 0;
	/** MediaFlags we start with; see Client::SetMedia(). */
	uint8_t media = 0;
	/** What the Hello says this app can do (HelloAbilities). Less only to play an older app in tests. */
	uint8_t abilities = kAbilitiesOfThisVersion;
	/**
	 * Our supporter's proof (ownership.h, "supporter:project", from the looks server for our supporter
	 * key), or empty: signed for each Hello with installation_key, the host shows a heart next to our
	 * name. Never the supporter key itself: it opens the project's relay, room links and looks.
	 */
	std::string supporter_proof;
	/**
	 * How our controller looks to everybody (docs/controller-skins.md): a free colour, or a skin
	 * whose signed file (skin.h) is `skin`; the host fetches it from us and checks it.
	 */
	PlayerLook look;
	std::vector<uint8_t> skin;
	/**
	 * With a skin: the proof that this installation bought it (ownership.h), and the installation's
	 * own key, which signs the Hello for it and for supporter_proof. Without (a supporter, or none
	 * yet): sent as before.
	 */
	std::string ownership_proof;
	std::array<uint8_t, 32> installation_key{};
	bool has_installation_key = false;
	/**
	 * What we wear that everybody sees (protocol.h, Wear: "plate:<id>", "entrance:<id>"), each with its
	 * ownership proof (empty as a supporter: supporter_proof covers it); the Hello signs each proof with
	 * installation_key. What does not fit the Hello's one packet is left out, the last first: the
	 * nameplate goes before the entrance, which is seen only for a moment.
	 */
	std::vector<Wear> wears;
	/**
	 * The one-time ticket a streamer's viewer queue gave us (docs/viewer-queue.md), or empty: the host
	 * lets us in at once with it, and refuses us if it does not hold it (any more).
	 */
	std::string ticket;
	/**
	 * Our friends identity and our friends (their keys, from their cards), for a host that asks
	 * whether we are its friend (FriendAsk, docs/friends-protocol.md "Friends in a session"): we
	 * answer only a host on this list whose signature in the ask is good, and only it can read the
	 * answer. Without an identity (friends off) nobody is answered.
	 */
	bool has_friends_identity = false;
	friends::Identity friends_identity;
	std::vector<friends::KnownFriend> friends;
	uint32_t connect_timeout_ms = 5000;
	/** How long a guest waits for the host to let it in (JoinPolicy::Ask on the host). */
	uint32_t admission_timeout_ms = 120000;
	/**
	 * Called once, from the thread in Connect(), when the host says that it has to let this
	 * guest in first. Connect() goes on waiting.
	 */
	std::function<void()> on_waiting;
	/**
	 * Called once, as on_waiting, when somebody says so who does not show that they made this invite,
	 * which names its host (hostproof.h): a relay whose door is full, for one. Connect() goes on looking.
	 */
	std::function<void()> on_looking;
	/** The session counts as lost after this long without a packet from the host. */
	uint32_t host_timeout_ms = 6000;
	FrameAssembler::Config assembler;
	/** Which picture we want (PictureUp); see Client::SetPicture(). */
	PictureRequest picture;
	/**
	 * Finds a host that has no forwarded port (meet.h). Off unless a URL and a way to
	 * ask it are given. The address in the invite is always tried as well.
	 */
	MeetConfig meet;
};

enum class DisconnectReason
{
	HostEnded, // the host stopped sharing or its console session ended
	Kicked,
	Timeout,
	/** The host lost its console and is getting it back; joining again will work in a moment. */
	HostReconnecting,
	/** We came from the streamer's viewer queue and our turn is over (docs/viewer-queue.md). */
	TurnOver
};

/**
 * All callbacks are optional and are called from the client's network
 * thread, in the order the data arrived. Buffers are only valid during the
 * call.
 */
struct ClientCallbacks
{
	std::function<void(const SessionState &)> on_state;
	/** Parameter sets (SPS/PPS/VPS); always arrives before the first frame that needs it. */
	std::function<void(const uint8_t *, size_t)> on_video_config;
	std::function<void(const AssembledFrame &)> on_video_frame;
	std::function<void(const uint8_t *, size_t)> on_audio;
	/** One Opus frame of the room's music (stereo, 48 kHz). Needs kWantMusic. */
	std::function<void(const uint8_t *, size_t)> on_music;
	std::function<void(const uint8_t *, size_t)> on_haptics;
	/** Needs kWantInputs. */
	std::function<void(const InputsSnapshot &)> on_inputs;
	/** A player's picture has arrived; fetch it with Client::Avatar(). */
	std::function<void(const BlobRef &)> on_avatar;
	/** A player's controller skin has arrived; fetch it with Client::Avatar() as well. */
	std::function<void(const BlobRef &)> on_skin;
	/** What the room's music is now (from 0.9.8 hosts): every two seconds while there is music, and at each change. */
	std::function<void(const MusicNow &)> on_music_now;
	/** The cover of the room's music has arrived; fetch it with Client::Avatar(). */
	std::function<void(const BlobRef &)> on_music_cover;
	/** The host's list (MusicNow::list) has arrived; fetch it with Client::Avatar(), read it with ReadMusicList(). */
	std::function<void(const BlobRef &)> on_music_list;
	/**
	 * How the host's viewer queue is, while the host lets us run it (SessionState::queue_manager, from 1.4.2 hosts):
	 * every second and at each change. Its state (QueueNow::state) may still be on its way: on_queue_state.
	 */
	std::function<void(const QueueNow &)> on_queue_now;
	/** The viewer queue's state (QueueNow::state, QueueStateJson) has arrived; fetch it with Client::Avatar(). */
	std::function<void(const BlobRef &)> on_queue_state;
	/** One Opus frame of another player's microphone. Needs kWantVoice. */
	std::function<void(uint8_t slot, const uint8_t *, size_t)> on_voice;
	/** A complete picture of another player's webcam. Needs kWantCams. */
	std::function<void(uint8_t slot, const std::vector<uint8_t> &jpeg)> on_cam_frame;
	/** A chat message, ours included once the host has it (see ChatMessage::up_id). */
	std::function<void(const ChatMessage &)> on_chat;
	/** The picture of a link preview has arrived; fetch it with Client::ChatImage(). */
	std::function<void(const BlobRef &)> on_chat_image;
	/** Somebody read further or reacted to a message; see Client::GetChatMarks(). */
	std::function<void()> on_chat_marks;
	/**
	 * Somebody's emote (protocol.h, Emote), each once; ours right away from SendEmote(). Also
	 * of packs this app may not know: it is the app's to show only what it can draw.
	 */
	std::function<void(const Emote &)> on_emote;
	/** Somebody else saved a clip (protocol.h, ClipNews), each once. */
	std::function<void(const ClipNews &)> on_clip;
	/**
	 * The host made a new invite and handed it to us (from 1.4.6 hosts): ours with the new key. From now on
	 * only this one gets in, also when we join again after our connection broke: the app keeps it in place
	 * of the one it joined with.
	 */
	std::function<void(const Invite &)> on_new_invite;
	/** Which picture we get and why (only hosts that offer a choice say so); see Client::Picture(). */
	std::function<void(const PictureState &)> on_picture;
	/** Not called after Stop(). */
	std::function<void(DisconnectReason)> on_disconnected;
};

struct ClientStats
{
	uint32_t rtt_ms = 0;
	uint64_t packets_received = 0;
	uint64_t bytes_received = 0;
	uint64_t audio_frames = 0;
	uint64_t music_frames = 0;
	uint64_t haptics_frames = 0;
	uint64_t voice_frames = 0;
	uint64_t cam_frames = 0;
	FrameAssembler::Stats video;
};

/** The joining side of a co-play session. */
class Client
{
	public:
		explicit Client(const ClientConfig &config);
		~Client();
		Client(const Client &) = delete;
		Client &operator=(const Client &) = delete;

		/**
		 * Finds the host and performs the handshake. Blocks for up to
		 * connect_timeout_ms, or up to meet.connect_ms once the host has been found at
		 * the meeting point; CancelConnect() from another thread ends it early.
		 */
		bool Connect(std::string *error);
		/** Whether the host answered under an address that was not in the invite. Valid after Connect() succeeded. */
		bool ViaMeetingPoint() const { return via_meeting_point; }
		/** What we know of who the host is (hostproof.h), once connected. */
		HostCheck HostChecked() const { return host_check; }
		/** The session's keys are its own: the invite alone does not open what goes over the line. */
		bool FreshKeys() const { return fresh_keys; }
		void CancelConnect() { cancel_connect = true; }
		bool IsConnected() const { return connected; }
		/** What the host said about the session. Valid after Connect() succeeded. */
		const WelcomePayload &Welcome() const { return welcome; }
		std::string HostAddress() const;

		/** Starts receiving. Call once, after Connect(). */
		void Start(const ClientCallbacks &callbacks);
		/**
		 * Says goodbye to the host and stops.
		 * @param sleep_console also asks the host to put the console to sleep. Only for a guest
		 *        whose entry in the session state has kParticipantMaySleep; a host that has not
		 *        allowed it takes this as an ordinary goodbye.
		 */
		void Stop(bool sleep_console = false);

		void SetInput(const PadState &state);
		/**
		 * Asks the host for a key frame: for a decoder that starts anew (a phone app back from the
		 * background), which cannot use the frames before the next one. Asked again until one is here.
		 */
		void RequestKeyframe();
		/**
		 * Mouse and keyboard for a game on the host's computer, with running totals of movement
		 * and wheel (KeyMouseState). Only a host that lets this player (kParticipantKeyMouse) acts on it.
		 */
		void SetKeyMouse(const KeyMouseState &state);
		/** Asks the host to wake its sleeping console (only a host that lets this player does it). */
		void RequestWake();
		/**
		 * Asks the host to switch its game computer to Game Mode or Desktop Mode (a GcMode); only a
		 * host whose StreamInfo::gc_mode_for_guests lets guests do it.
		 */
		void RequestModeSwitch(uint8_t mode);
		/**
		 * Presses a control of the room's music (a MusicAction), where the host lets guests
		 * (MusicNow::guests_control); `track` is MusicNow::track of what plays, `position_ms` where to (kMusicSeek).
		 */
		void SendMusicControl(uint8_t action, uint32_t track, uint32_t position_ms = 0);
		/**
		 * Presses something of the host's viewer queue, while the host lets us run it (SessionState::queue_manager):
		 * QueueControl without its seq, which this numbers. Sent a few times; the host acts on it once.
		 */
		void SendQueueControl(const QueueControl &control);
		/**
		 * Our own music to the room, where the host lets guests (MusicNow::guests_play): one Opus
		 * frame (stereo, 48 kHz), and what it is (MusicNow, kMusicNone when it stops; send it again
		 * every two seconds while it plays). The host passes the last who started on to everybody.
		 */
		void SendMusicUp(const uint8_t *data, size_t size);
		void SendMusicNowUp(const MusicNow &now);
		/** Our music's cover (a small JPEG), which the host may ask for: its reference for MusicNow::cover. */
		BlobRef SetMusicCover(const std::vector<uint8_t> &jpeg);
		/** Changes which streams the host sends, for example to switch to controller-only. */
		void SetWant(uint8_t want);
		uint8_t Want() const { return want; }
		/** Tells the others which kind of controller we hold (it can change during a session). */
		void SetController(ControllerKind kind);
		/** Charge of our controller: 0..100, kBatteryWired or kBatteryUnknown. */
		void SetBattery(uint8_t battery);
		/** What we contribute: kMediaVoice, kMediaMuted, kMediaCamera. */
		void SetMedia(uint8_t media);
		/** The Twitch login to show in the host's public room list, or empty; see MediaFlags. */
		void SetTwitch(const std::string &login);
		/** Which picture we want: told to the host until it says it has it. */
		void SetPicture(const PictureRequest &request);
		PictureRequest PictureWanted();
		/** Which picture we get; false while the host has not said (an older host: the original). */
		bool Picture(PictureState &out);
		uint8_t Media() const { return media; }
		/** One Opus frame of our microphone. */
		void SendVoice(const uint8_t *data, size_t size);
		/** One picture of our webcam. */
		void SendCamFrame(const uint8_t *data, size_t size);
		/**
		 * Writes in the chat. It is sent again until the host has it. image is the
		 * preview picture of the embed (JPEG, at most kMaxChatImageSize) or empty;
		 * reply is the message it answers (the host's numbering, 0: none).
		 * @return our number for it (the up_id of the message when it comes back), 0 if not sent
		 */
		uint32_t SendChat(const std::string &text, const ChatEmbed &embed, const std::vector<uint8_t> &image, uint32_t reply = 0);
		/** The picture of a link preview, or null if it is not (yet) here. */
		BlobData ChatImage(const BlobHash &hash);
		/** We have read the chat up to this message (the host's numbering); told until the host has it. */
		void SetChatRead(uint32_t seq);
		/** Our reaction to a message, given or taken back; sent again until the host shows it. */
		void React(uint32_t seq, const std::string &emoji, bool on);
		/** Deletes one of our messages for everybody; asked again until the host's marks show it. */
		void DeleteChat(uint32_t seq);
		/**
		 * Our emote (protocol.h, EmoteUp), to everybody through the host, and to on_emote right away.
		 * `proof` is our ownership proof of the pack ("emote:<pack>"), for one other than the free pack
		 * when we are no supporter; it is signed for this session with the installation's key.
		 * @return false if it came sooner than kEmoteGapMs after the last one, or we are not in a session
		 */
		bool SendEmote(const std::string &pack, uint8_t index, const std::string &proof = std::string());
		/** We saved a clip of the last `seconds`: everybody is told, through the host. */
		void TellClip(uint8_t seconds);
		/** Who read how far, and the reactions, as the host told us. */
		ChatMarks GetChatMarks();
		/**
		 * While we are in control (ControlState::holder): hand it to another player (0: back
		 * to the host), where the host lets us (TurnPolicy::HostPicks, kControlMayPass).
		 */
		void PassControl(uint8_t slot);
		/** While it is our turn (TurnPolicy::Turns): end it, the next player's begins. */
		void EndTurn();
		/**
		 * What only the app that shows the picture knows, for the report to the host (StatsUp,
		 * kAbilityStats): pictures shown a second, a picture's time in the decoder, pictures that
		 * arrived but were not shown since we joined. A negative one is not known.
		 */
		void SetShownStats(double shown_fps, double decode_ms, int64_t frames_dropped);
		/** The last report sent to the host (for tests and the simulator); false before the first. */
		bool LastStatsReport(StatsReport &out);
		ClientStats Stats();
		BlobRef OwnAvatar() const { return own_avatar; }
		/** A player's picture, or null if it is not (yet) here. */
		BlobData Avatar(const BlobHash &hash);

		/** Outgoing packet loss for tests and the simulator. */
		void SetSimulatedLoss(double probability, uint32_t seed = 1);
		/** Holds what this guest sends this long (half a long path's round trip), for tests and the simulator. */
		void SetSimulatedDelay(uint32_t ms);
		/** A router without a forwarded port in front of us, for tests and the simulator. Before Connect(). */
		void SetSimulatedFilter(UdpSocket::Filter filter) { simulated_filter = filter; }

	private:
		void ThreadMain();
		void HandlePacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms);
		/**
		 * What the session state says the host's parameter sets are: others than ours for a while, and
		 * theirs got lost. They come with the next key frame.
		 */
		void NoteConfigId(uint16_t id, uint64_t now_ms);
		/** Whether to ask (again) for a key frame that the assembler does not wait for (RequestKeyframe(), NoteConfigId()). */
		bool KeyframeDue(uint64_t now_ms) const;
		/** Hands the frames the assembler has ready to on_video_frame. */
		void HandOutFrames();
		void Tick(uint64_t now_ms);
		bool Send(PacketType type, const std::vector<uint8_t> &payload);
		void SendInput(uint64_t now_ms);
		void SendPing(uint64_t now_ms);
		/** The report of how the picture arrives and plays here (StatsUp), once a second. */
		void SendStats(uint64_t now_ms);
		void SendPicture(uint64_t now_ms);
		void ResendChats(uint64_t now_ms);
		void ResendMarks(uint64_t now_ms);
		/** Our emotes once more (kEmoteRepeatMs), and whether an emote (slot, id) is new to us. */
		void RepeatEmotes(uint64_t now_ms);
		bool EmoteIsNew(uint8_t slot, uint16_t id, uint64_t now_ms);

		ClientConfig config;
		ClientCallbacks callbacks;
		std::unique_ptr<UdpSocket> socket;
		Address host_addr;
		std::thread thread;
		std::atomic<bool> connected{false};
		std::atomic<bool> started{false};
		std::atomic<bool> stop_requested{false};
		std::atomic<bool> cancel_connect{false};
		std::atomic<bool> lost{false};

		Key hello_key;
		Key welcome_key;
		WelcomePayload welcome;
		SessionKeys keys;
		ReplayWindow replay;

		std::mutex send_mutex; // send_counter and host_addr
		uint64_t send_counter = 0;

		std::mutex input_mutex;
		PadState input;
		uint32_t input_seq = 0;
		int input_burst = 0;
		uint64_t last_input_send_ms = 0;
		KeyMouseState key_mouse;
		bool key_mouse_used = false;
		uint32_t key_mouse_seq = 0;
		int key_mouse_burst = 0;
		uint64_t last_key_mouse_send_ms = 0;
		void SendKeyMouse(uint64_t now_ms);

		std::atomic<uint8_t> want{kWantAll};
		std::atomic<bool> ping_now{false};
		/** A key frame is wanted until one is here; when it was asked for last, and how often. */
		std::atomic<bool> keyframe_wanted{false};
		std::atomic<uint64_t> keyframe_asked_ms{0};
		std::atomic<uint32_t> keyframe_asks{0};
		std::atomic<uint8_t> controller{0};
		std::atomic<uint8_t> battery{kBatteryUnknown};
		std::atomic<uint8_t> media{0};
		std::mutex twitch_mutex;
		std::string twitch;
		std::atomic<uint32_t> voice_seq{0};
		std::atomic<uint32_t> cam_seq{0};
		std::atomic<uint32_t> rtt_ms{0};
		// The picture we want and the one we get, with picture_mutex
		std::mutex picture_mutex;
		PictureRequest picture_request;
		bool picture_due = true;
		uint64_t picture_up_ms = 0;
		bool have_picture = false;
		PictureState picture;
		double loss_probability = 0.0;
		uint32_t loss_seed = 1;
		uint32_t delay_ms = 0;
		UdpSocket::Filter simulated_filter = UdpSocket::Filter::None;
		bool via_meeting_point = false;
		// Who the host is, as it showed when we joined: a new invite has to come from the same one
		HostCheck host_check = HostCheck::NotPossible;
		bool fresh_keys = false;
		HostPub joined_host{};
		Secret joined_secret{};

		// Network thread only
		FrameAssembler assembler;
		uint8_t applied_want = 0;
		bool have_video_config = false;
		uint16_t video_config_id = 0;
		/** Another VideoConfig than ours that the session states name, and since when (NoteConfigId()). */
		uint16_t missing_config_id = 0;
		uint64_t missing_config_since_ms = 0;
		bool have_state = false;
		uint32_t last_state_seq = 0;
		bool have_audio = false;
		uint32_t last_audio_seq = 0;
		bool have_music = false;
		uint32_t last_music_seq = 0;
		bool have_haptics = false;
		uint32_t last_haptics_seq = 0;
		/** The host's last FriendAsk and our answer to it (empty: none), and when the next may be worked on. */
		std::vector<uint8_t> friend_ask_seen;
		std::vector<uint8_t> friend_proof;
		uint64_t friend_answer_next_ms = 0;
		uint64_t last_rx_ms = 0;
		uint64_t last_ping_ms = 0;
		uint32_t ping_id = 0;
		uint32_t pings_sent = 0;

		std::mutex stats_mutex;
		ClientStats stats;

		// The report to the host (StatsUp). What the app tells us: shown fps and decode time in
		// hundredths, dropped pictures; negative while not known
		std::atomic<int32_t> shown_fps_x100{-1};
		std::atomic<int32_t> decode_x100{-1};
		std::atomic<int64_t> shown_dropped{-1};
		// Network thread only: the pictures that arrived since the last report, when the last one
		// did (microseconds) and its capture time (the host's clock), and the jitter so far
		uint64_t report_ms = 0;
		uint64_t report_bytes = 0;
		uint32_t report_frames = 0;
		uint64_t report_time_sum_us = 0;
		uint32_t report_time_count = 0;
		std::vector<uint8_t> report_times;
		bool have_last_frame = false;
		uint64_t last_frame_us = 0;
		uint32_t last_frame_capture_ms = 0;
		double jitter_ms = 0.0;
		/** The last report sent, with stats_mutex. */
		bool have_report = false;
		StatsReport last_report;
		/** A whole picture arrived now: what the report says about the pictures. */
		void NoteFrameArrived(const AssembledFrame &frame, uint64_t now_us);

		std::mutex blob_mutex;
		BlobStore blobs;
		BlobRef own_avatar;
		BlobRef own_skin;
		/** The skins the host told us of (with blob_mutex): their arrival goes to on_skin. */
		std::set<BlobHash> skin_hashes;
		/** The covers of the room's music asked for (with blob_mutex): their arrival goes to on_music_cover. */
		std::set<BlobHash> music_cover_hashes;
		/** The host's list asked for (with blob_mutex): its arrival goes to on_music_list. */
		BlobRef music_list_wanted;
		/** The viewer queue's state asked for (with blob_mutex): its arrival goes to on_queue_state. */
		BlobRef queue_state_wanted;
		std::atomic<uint32_t> music_control_seq{0};
		std::atomic<uint32_t> queue_control_seq{0};
		std::atomic<uint32_t> music_up_seq{0};
		BlobStore chat_blobs; // with blob_mutex
		std::deque<BlobHash> chat_blob_order; // with blob_mutex

		struct PendingChat
		{
			std::vector<uint8_t> payload;
			uint64_t first_ms = 0;
			uint64_t last_ms = 0;
		};
		std::mutex emote_mutex;
		uint16_t emote_id = 0;
		bool emote_sent = false;
		uint64_t emote_ms = 0;
		std::vector<RepeatedNews> emote_repeats;
		uint16_t clip_id = 0;
		/** The last clip heard of from each player: it is told twice. */
		std::map<uint8_t, uint16_t> clips_seen;
		struct SeenEmote
		{
			uint8_t slot = 0;
			uint16_t id = 0;
			uint64_t ms = 0;
		};
		std::deque<SeenEmote> emotes_seen;

		std::mutex chat_mutex;
		std::map<uint32_t, PendingChat> chat_out; // what the host has not confirmed yet
		uint32_t chat_up_seq = 0;
		// Read marks and reactions, with chat_mutex
		ChatMarks marks;
		/** The newest mark number applied for each read mark and reaction, so an older one changes nothing. */
		std::map<std::string, uint32_t> mark_applied;
		uint32_t read_wanted = 0;
		uint64_t read_sent_ms = 0;
		uint64_t read_first_ms = 0;
		struct PendingReaction
		{
			ChatReaction reaction;
			uint64_t first_ms = 0;
			uint64_t last_ms = 0;
		};
		std::vector<PendingReaction> reactions_out;
		struct PendingDelete
		{
			uint32_t seq = 0;
			uint64_t first_ms = 0;
			uint64_t last_ms = 0;
		};
		std::vector<PendingDelete> deletes_out;
		/** A request to hand control on: sent a few times, until the state shows it is done. */
		void SendControl(ControlAction action, uint8_t slot);
		ControlRequest control_out;
		int control_sends_left = 0;
		uint64_t control_sent_ms = 0;
		// Network thread only
		std::deque<uint32_t> chat_seen;
		uint64_t last_chat_resend_ms = 0;
		bool have_inputs = false;
		uint32_t last_inputs_seq = 0;
		uint64_t last_blob_poll_ms = 0;
		uint32_t new_key_number = 0; // of the last NewKey applied

		// Network thread only; one entry per slot
		VoiceSequence voice_in[kMaxGuests + 1];
		CamAssembler cam_in[kMaxGuests + 1];
		CamRate cam_rate[kMaxGuests + 1];
		/** Whose webcam is on, as the session's state says it (bit n: place n). */
		uint32_t cams_on = 0;
};

} // namespace coplay

#endif // COPLAY_CLIENT_H
