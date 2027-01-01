// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_HOST_H
#define COPLAY_HOST_H

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "blob.h"
#include "crypto.h"
#include "friends_crypto.h"
#include "hostproof.h"
#include "media.h"
#include "meet.h"
#include "mixer.h"
#include "picture.h"
#include "protocol.h"
#include "relay.h"
#include "socket.h"
#include "video.h"
#include "web.h"

namespace coplay {

/** Who gets in: what a host chooses for a session anybody can find (a public room). */
enum class JoinPolicy : uint8_t
{
	/** Everybody with the invite gets in and plays. */
	Open = 0,
	/** Everybody gets in, but watches until the host lets them play. */
	WatchFirst = 1,
	/** The host lets each newcomer in, or not (Host::Pending(), Host::Admit()). */
	Ask = 2,
};

/**
 * What a room remembers of its players, handed from one Host to the next when the host shares
 * another source and the room stays (the desktop's source switch): who was let in or turned away,
 * whom the host let play or made watch, who may use mouse and keyboard, and the place each had, so
 * that they come back to it.
 */
struct HostMemory
{
	std::set<uint64_t> admitted;
	std::set<uint64_t> refused;
	std::map<uint64_t, bool> control;
	/** Whom the host lets use mouse and keyboard (Host::SetGuestKeyMouse). */
	std::set<uint64_t> key_mouse;
	/** Each player's place (`slots` is a word Qt keeps for itself). */
	std::map<uint64_t, uint8_t> places;
	/** For the meeting point's totals (MeetTally): it counted this room, a friend was in, and who was counted. */
	bool counted = false;
	bool had_friend = false;
	std::set<uint64_t> counted_friends;
	/** The host's own key at the meeting point (MeetConfig::host_key): the room there stays its own. */
	Secret meet_host_key{};
	/** The invites' keys that strangers hold (Host::KeyWentToStrangers()): a room that goes on knows it too. */
	std::set<Secret> stranger_keys;
	/** The key a queue's viewers got (Host::SetQueueDoor()): who comes with it knocks in the next room, too. */
	Secret viewers_key{};
};

/** Who is told the key of a new invite (Host::SetSecret()). */
enum class NewKeyFor : uint8_t
{
	/** Nobody: whoever is in needs the new invite to come back once their connection breaks. */
	Nobody = 0,
	/**
	 * Every guest who is in, over their own connection, so that they come back by themselves. Never those
	 * of the viewer queue (HelloPayload::ticket): the queue lets them in, for one turn.
	 */
	GuestsInside = 1,
	/** Of those only who proved who they are on a friends list (GuestInfo::friend_proven). */
	ProvenInside = 2,
};

/** Somebody who knocked and waits for the host to let them in (JoinPolicy::Ask). */
struct PendingGuest
{
	uint64_t id = 0;
	std::string name;
	/** Knocked from a web browser. */
	bool web = false;
};

struct HostConfig
{
	uint16_t port = kDefaultPort;
	Secret secret{};
	/** An invite that names its host (hostproof.h): it takes the place of `secret`, and guests can check who answers them. */
	InviteKey named_invite;
	std::string name = "Host";
	/** The host's picture (an image file's bytes, at most kMaxAvatarSize), or empty. */
	std::vector<uint8_t> avatar;
	ControllerKind controller = ControllerKind::None;
	/** Charge of the host's controller: 0..100, kBatteryWired or kBatteryUnknown. */
	uint8_t battery = kBatteryUnknown;
	/** MediaFlags the host starts with; see Host::SetLocalMedia(). */
	uint8_t media = 0;
	size_t max_guests = 4;
	/** A guest that was silent this long is dropped. */
	uint32_t guest_timeout_ms = 6000;
	uint32_t state_interval_ms = 250;
	/** on_keyframe_needed fires at most this often. */
	uint32_t keyframe_min_interval_ms = 400;
	InputMixer::Config mixer;
	/** The last guest out may put the console to sleep when leaving; see Host::SetGuestsMaySleep(). */
	bool guests_may_sleep = false;
	/** The room stays while the console sleeps, and guests may wake it; see Host::SetGuestsMayWake(). */
	bool guests_may_wake = false;
	/** Who gets in; see Host::SetJoinPolicy(). */
	JoinPolicy join_policy = JoinPolicy::Open;
	/** A guest that knocked and stopped asking is forgotten after this long. */
	uint32_t pending_timeout_ms = 8000;
	/**
	 * The project's public key for supporter keys (supporter.h, base64url); empty: nobody is
	 * shown as a supporter. own_supporter_key is the host's own key (Host::SetOwnSupporterKey()).
	 */
	std::string supporter_public_key;
	std::string own_supporter_key;
	/**
	 * The project's content key for controller skins (skin.h, base64url); empty: nobody's skin is
	 * passed on, free colours still are. own_look is the host's own; for a skin, own_skin is its file.
	 */
	std::string skin_public_key;
	/**
	 * Ownership proofs (ownership.h, docs/controller-skins.md "Ownership"): the public key of the looks
	 * server's proof key, base64url. A guest's skin is shown with a valid supporter key, or with a valid
	 * proof of that skin which the guest's installation signed in its Hello. Empty: no proof is valid.
	 */
	std::string proof_public_key;
	/**
	 * From then on (Unix seconds) a guest's skin needs that; before it, a skin without one (from apps
	 * before 0.9.8) is shown as well. 0: never needed (tests, the simulator).
	 */
	int64_t proofs_required_from = 0;
	/** A skin file's id (the app reads it: skins::ReadSkinFile); "" when it cannot. Asked on the receiving thread. */
	std::function<std::string(const std::vector<uint8_t> &file)> skin_id_of;
	/**
	 * Whether a skin file is an earned one ("earned": true in it, such as Kindred of Bring your friends'
	 * set): never a supporter's by being a supporter, only by its proof. Unset: none is. Asked on the
	 * receiving thread.
	 */
	std::function<bool(const std::vector<uint8_t> &file)> skin_earned;
	PlayerLook own_look;
	std::vector<uint8_t> own_skin;
	/**
	 * What the host wears that everybody sees (protocol.h, Wear: "plate:<id>", "entrance:<id>"), as its
	 * app checked it owns it; Host::SetOwnWears() changes it.
	 */
	std::vector<std::string> own_wears;
	/** Turns: how long a player has to pick up before their turn passes on (Host::SetSkipAbsent()). */
	uint32_t turn_pick_up_ms = kTurnPickUpMs;
	/** Lets friends in without a forwarded port (meet.h). Off unless a URL and a way to ask it are given. */
	MeetConfig meet;
	/** Lets friends in who join from a web browser (web.h). Needs the meeting point. */
	WebConfig web;
	/** Makes the WebRTC side instead of CreateWebGateway(). For tests. */
	WebGatewayFactory web_factory;
	/**
	 * A relay of the host's own (relay.h): when set, every guest joins through it, also
	 * those in a web browser, and this computer sends what they all get only once, to the
	 * relay. The meeting point's note names the relay instead of this computer, and this
	 * computer's own port lets nobody in.
	 */
	RelayLink relay;
	/**
	 * When the relay turns the host away (its key, its version, no room) or does not answer at
	 * the start, the session goes on without it: guests join this computer as without a relay.
	 * For a relay the user does not run themselves (the project's); with their own, they want
	 * to see that it does not work instead. Where strangers hold the invite's key
	 * (Host::KeyWentToStrangers()), nobody learns this computer's address before the app has
	 * given the room a new one (HostReach::needs_new_key).
	 */
	bool relay_fallback = false;
	/** With relay_fallback: how long a relay that does not answer at the start is waited for. */
	uint32_t relay_fallback_ms = 10000;
	/**
	 * Guests may get a smaller picture that this computer encodes (PictureStep::Smaller), see
	 * Host::SetOfferSmaller(). Off: everybody gets the console's picture as it is.
	 */
	bool offer_smaller = false;
	/** Auto's thresholds for every guest that leaves the choice of picture to the host. */
	AutoPicture::Config auto_picture;
};

/** How friends elsewhere can reach this host, as far as the host can tell. */
struct HostReach
{
	/** Off when no meeting point is used. */
	MeetState meet = MeetState::Off;
	/** Why the meeting point could not be asked; empty unless meet is Failed. */
	std::string meet_error;
	/** Another host holds this invite's room at the meeting point: friends do not find this one (a new invite helps). */
	bool meet_taken = false;
	/** The session's address and port on the internet as a STUN server saw them ("203.0.113.7:9410"); empty until one has answered. */
	std::string public_address;
	/** No STUN server has answered although several were asked several times. */
	bool stun_silent = false;
	/**
	 * Stable: friends can be told where to send, hole punching can work.
	 * PerDestination: this router gives every connection a new port; only friends
	 * whose own router is easy-going get in without a forwarded port.
	 */
	PortMapping mapping = PortMapping::Unknown;
	/** Off when no relay is used; with one, public_address is the relay's. */
	RelayState relay = RelayState::Off;
	/** Why the relay cannot be used; empty unless relay is Failed. */
	std::string relay_error;
	/** When the relay turned the host away: why (TrunkRefusal), for the app's own words; else 0. */
	uint8_t relay_refusal = 0;
	/** The relay could not be used, and guests join this computer instead (HostConfig::relay_fallback). */
	bool relay_fallback = false;
	/**
	 * With relay_fallback: strangers hold the invite's key, so this computer keeps quiet (no note, no
	 * answer to anybody) until Host::SetSecret() gives it a new one. The app closes what brought the
	 * strangers first: the viewer queue, the list of public rooms, the room link.
	 */
	bool needs_new_key = false;
	/** The most the relay takes for each guest, in kbit/s (RelayConfig::max_kbps), once connected; 0: no limit. */
	uint32_t relay_max_kbps = 0;

	bool operator==(const HostReach &o) const
	{
		return meet == o.meet && meet_error == o.meet_error && meet_taken == o.meet_taken && public_address == o.public_address
			&& stun_silent == o.stun_silent && mapping == o.mapping && relay == o.relay && relay_error == o.relay_error
			&& relay_refusal == o.relay_refusal && relay_fallback == o.relay_fallback && needs_new_key == o.needs_new_key
			&& relay_max_kbps == o.relay_max_kbps;
	}
};

struct GuestInfo
{
	uint8_t slot = 0;
	std::string name;
	std::string address;
	uint8_t want = 0;
	ControllerKind controller = ControllerKind::None;
	bool can_control = true;
	bool in_control = false;
	uint32_t rtt_ms = 0;
	/** Valid once the guest's picture has arrived completely; see Host::Avatar(). */
	BlobRef avatar;
	/** MediaFlags: voice chat, muted, webcam, and kMediaSilenced if the host cut its microphone off. */
	uint8_t media = 0;
	/** 0..100, kBatteryWired or kBatteryUnknown. */
	uint8_t battery = kBatteryUnknown;
	/** Joined from a web browser. */
	bool web = false;
	/** The guest is live on Twitch and wants it shown in the public room list: its login, else empty. */
	std::string twitch;
	/** The host lets it use mouse and keyboard (a game on the host's computer). */
	bool key_mouse = false;
	/** The host lets it control the host's computer (remote desktop). */
	bool desktop = false;
	/**
	 * It proved who it is on the friends list (Host::SetFriendCheck): its fingerprint. Whether that
	 * one is a friend is the host's own list's to say.
	 */
	bool friend_proven = false;
	std::array<uint8_t, 16> friend_fp{};
	/**
	 * And its connection is its own: nobody who only has the invite can sit in between. What a friend is given
	 * without the host's own doing (Friends may control this computer) takes both. False for an older app or
	 * page, and behind a relay, until that one takes part in the exchange of keys.
	 */
	bool line_certain = false;
	/** Its supporter key is valid (supporter.h). */
	bool supporter = false;
	/** How its controller looks to everybody: a skin only once it is here and checked; see Host::Skin(). */
	PlayerLook look;
	/** What it wears that everybody sees, checked (protocol.h, Participant::wears). */
	std::vector<std::string> wears;
	/** The picture it gets, and why; picture_known: its app can choose (it sent PictureUp). */
	PictureStep picture = PictureStep::Original;
	PictureReason picture_reason = PictureReason::Chosen;
	bool picture_known = false;
	/** The host does not pass its webcam on (Host::SetGuestCamBlocked). */
	bool cam_blocked = false;
	/** The host does not pass on what it writes in the chat (Host::SetGuestChatBlocked). */
	bool chat_blocked = false;
	/** It came in with this ticket of the viewer queue (Host::AddTicket), else empty. */
	std::string ticket;
};

/** Who in a room is a friend the host removed or blocked (FindFriend()). */
struct FriendInRoom
{
	/** The guests who are: by the friends identity they proved, or without one by their name. */
	std::vector<GuestInfo> guests;
	/** Nobody is, as far as it can be told: who proved no friends identity may be them, under another name. */
	bool unsure = false;

	/** Who else gets the key of the new invite, once `guests` are out (Host::SetSecret()). */
	NewKeyFor NewKey() const { return unsure ? NewKeyFor::ProvenInside : NewKeyFor::GuestsInside; }
};

/** Looks for a friend in a room (Host::Guests()): `fp` is their fingerprint, `named` whether a guest's name is theirs. */
FriendInRoom FindFriend(const std::vector<GuestInfo> &guests, const friends::Id16 &fp, const std::function<bool(const std::string &name)> &named);

/** What a guest who comes in with a ticket of the viewer queue may use from its first moment (Host::AddTicket). */
struct TicketRights
{
	bool microphone = false;
	bool camera = false;
	bool chat = true;
};

/** How a guest reaches the host (GuestStatsInfo::route). */
enum class GuestRoute : uint8_t
{
	/** Straight to this host (in the same network or over the internet). */
	Direct = 0,
	/** Through the relay. */
	Relay = 1,
	/** In a web browser, straight to this host (WebRTC). */
	Browser = 2,
	/** In a web browser, through the relay. */
	BrowserRelay = 3,
};

/**
 * One guest's connection, for the host's statistics of its guests (Host::GuestStats()): what the
 * host knows itself, and what the guest's app or page reports (StatsUp).
 */
struct GuestStatsInfo
{
	uint8_t slot = 0;
	std::string name;
	GuestRoute route = GuestRoute::Direct;
	/** It gets the picture (kWantVideo), and which one. */
	bool video = false;
	PictureStep picture = PictureStep::Original;
	/** There and back, as the guest measures it (its Ping); 0 while not known. */
	uint32_t rtt_ms = 0;
	/** Its app or page reports (kAbilityStats); an older one says only its round trip and loss. */
	bool reports = false;
	/** Its last report, and how long ago it came; have_report false before the first. */
	bool have_report = false;
	uint64_t report_age_ms = 0;
	StatsReport report;
	/**
	 * The share of the picture it loses on the way, per thousand: its last report's, else its Ping's;
	 * kStatUnknown16 while it never said.
	 */
	uint16_t loss_permille = kStatUnknown16;
	/** Its pictures' frame times of the last few seconds, oldest first (kFrameTimeUnitUs each). */
	std::vector<uint8_t> frame_times;
	/** In a web browser: how often its connection could not keep up lately (its picture started over). */
	uint32_t fell_behind = 0;
};

/** What a guest's mouse and keyboard did since its last packet (Host::SetGuestKeyMouse). */
struct KeyMouseUpdate
{
	uint8_t slot = 0;
	/** Buttons and keys held now. */
	KeyMouseState state;
	/** Moved and scrolled since the last update. */
	int32_t dx = 0;
	int32_t dy = 0;
	int32_t wheel_y = 0;
	int32_t wheel_x = 0;
	/** The guest left, or may not any more: let go of everything it held. */
	bool gone = false;
	/** Remote desktop: the pointer is where state.x/state.y say over the shared picture, every key goes. */
	bool desktop = false;
};

/**
 * All callbacks are optional and are called from the host's own threads,
 * never while an internal lock is held. They must not block for long.
 */
struct HostCallbacks
{
	/** The combined controller state changed; fetch it with MixedInput(). */
	std::function<void()> on_input_changed;
	/** A guest cannot decode until the console sends a new key frame. */
	std::function<void()> on_keyframe_needed;
	/** Someone joined, left or changed; see Guests(). */
	std::function<void()> on_guests_changed;
	/** One Opus frame of a guest's microphone. */
	std::function<void(uint8_t slot, const uint8_t *data, size_t size)> on_voice;
	/** A complete picture of a guest's webcam. */
	std::function<void(uint8_t slot, const std::vector<uint8_t> &jpeg)> on_cam_frame;
	/** A guest wrote in the chat (the host's own messages come back from SendChat()). */
	std::function<void(const ChatMessage &)> on_chat;
	/** The picture of a link preview has arrived; fetch it with Host::ChatImage(). */
	std::function<void(const BlobRef &)> on_chat_image;
	/** Somebody read further or reacted to a message; see Host::GetChatMarks(). */
	std::function<void()> on_chat_marks;
	/** Somebody's emote, passed on to everybody; the host's own (SendEmote()) too. */
	std::function<void(const Emote &)> on_emote;
	/** A guest saved a clip (protocol.h, ClipNews): passed on to everybody. */
	std::function<void(const ClipNews &)> on_clip;
	/** What Host::Reach() says has changed. */
	std::function<void()> on_reach_changed;
	/**
	 * A friend found this host at the meeting point (an app or a browser), and no word of theirs
	 * arrived within MeetConfig::unreached_ms: the two routers could not connect. A relay gets such friends in
	 * (docs/relay.md); the app may say so. At most once in kUnreachedEveryMs; never with a relay on.
	 */
	std::function<void()> on_friend_unreached;
	/**
	 * A guest left and asked for the console to be put to sleep, and guests are allowed to.
	 * The guest is gone from Guests() by now; nothing else has happened yet.
	 */
	std::function<void(uint8_t slot, const std::string &name)> on_sleep_requested;
	/** A guest's mouse and keyboard, for a game on the host's computer; only guests the host lets, and who may play. */
	std::function<void(const KeyMouseUpdate &)> on_key_mouse;
	/** A guest asks to wake the sleeping console (StreamInfo::console_asleep, guests_may_wake). */
	std::function<void(uint8_t slot, const std::string &name)> on_wake_requested;
	/**
	 * A guest asks to switch the game computer to Game Mode or Desktop Mode (a GcMode), where
	 * StreamInfo::gc_mode_for_guests lets guests do it.
	 */
	std::function<void(uint8_t slot, const std::string &name, uint8_t mode)> on_mode_switch_requested;
	/** A guest presses a control of the room's music, where MusicNow::guests_control lets guests; once per press. */
	std::function<void(uint8_t slot, const std::string &name, const MusicControl &control)> on_music_control;
	/** The guest that runs the viewer queue (Host::SetQueueManager) pressed something; once per press. */
	std::function<void(uint8_t slot, const std::string &name, const QueueControl &control)> on_queue_control;
	/**
	 * Whose music the room hears changed: a guest started its own (SetGuestsPlayMusic), slot and
	 * name, or nobody's any more (slot 0). The host's own music stops when a guest's starts.
	 */
	std::function<void(uint8_t slot, const std::string &name)> on_dj_changed;
	/** What a guest's music is now, while it plays to the room (cover as the room gets it). */
	std::function<void(const MusicNow &now)> on_dj_now;
	/** One Opus frame of a guest's music, for the host to hear it too. */
	std::function<void(const uint8_t *data, size_t size)> on_dj_music;
	/** Somebody knocked, or stopped waiting; see Host::Pending(). A few times a second at most. */
	std::function<void()> on_pending_changed;
	/**
	 * For a notice: somebody new waits to be let in, and `more` others came since the last call. The
	 * first one at once, then at most every few seconds, and less often the longer they keep coming.
	 */
	std::function<void(const PendingGuest &who, size_t more)> on_knock;
	/**
	 * A guest proved who it is on the friends list (Host::SetFriendCheck): its fingerprint, checked
	 * to be signed for this host and this connection. Whether it is a friend is for the host's list.
	 */
	std::function<void(uint8_t slot, const std::string &name, const std::array<uint8_t, 16> &fp)> on_friend_proven;
	/**
	 * A guest in a web browser keeps falling behind: its connection cannot carry the picture
	 * the way the console sends it, so the picture has had to start over for it several times
	 * within seconds. Every such start is a key frame the console sends to everybody. Said once
	 * for each guest; a lower bitrate for the session is what helps.
	 */
	std::function<void(uint8_t slot, const std::string &name)> on_guest_behind;
	/**
	 * The smaller picture is wanted (a guest gets it, or is about to): start encoding it and hand
	 * it over with Host::PushSmallerVideo(), at Host::SmallerFormat(); or nobody wants it any more:
	 * stop. One encode for all guests that get it.
	 */
	std::function<void(bool wanted)> on_smaller_wanted;
	/** A guest needs a key frame of the smaller picture. */
	std::function<void()> on_smaller_keyframe_needed;
	std::function<void(const std::string &)> on_log;
};

/**
 * The sharing side of a co-play session. Feed it what the console sends
 * (video, audio, haptics, controller feedback) and the local controller
 * state; it relays the former to the guests and combines the latter with the
 * guests' controllers.
 */
class Host
{
	public:
		Host(const HostConfig &config, const HostCallbacks &callbacks);
		~Host();
		Host(const Host &) = delete;
		Host &operator=(const Host &) = delete;

		bool Start(std::string *error);
		/** Tells the guests the session is over and stops. */
		void Stop();
		/**
		 * Stops like Stop(), but tells the guests that the host is getting its
		 * console back and will share again in a moment, so that they wait and
		 * join again instead of leaving.
		 */
		void StopForReconnect();
		/** What this room remembers of its players, for the room that follows it (HostMemory). */
		HostMemory Memory();
		/** Before Start(): the memory of the room this one follows; its players come back as they were. */
		void Remember(const HostMemory &memory);
		bool IsRunning() const { return running; }
		uint16_t Port() const;

		void SetStreamInfo(const StreamInfo &info);
		void SetAudioHeader(const AudioHeader &header);

		/** One buffer exactly as the console's video receiver delivers it. */
		void PushVideo(const uint8_t *data, size_t size, int32_t frames_lost, bool recovered);
		/**
		 * One access unit of the smaller picture (H.264, Annex B), as an encoder gives it: the
		 * parameter sets on their own first, as the console sends them, then the frames.
		 */
		void PushSmallerVideo(const uint8_t *data, size_t size);
		/**
		 * Whether guests may get the smaller picture. Off: everybody gets the original, and guests
		 * that asked for the smaller one are told that the host does not offer it.
		 */
		void SetOfferSmaller(bool offer);
		bool OfferSmaller();
		/**
		 * The smaller picture cannot be made (no encoder, no picture to encode): guests that want it
		 * get the original, and are told so. It is asked for again after a minute.
		 */
		void SmallerUnavailable(const std::string &why);
		/** The smaller picture as the guests get it: its size for this stream (SmallerPictureSize()), H.264. */
		PictureFormat SmallerFormat();
		/** Whether a guest gets the smaller picture or is about to (HostCallbacks::on_smaller_wanted). */
		bool SmallerWanted();
		/** One Opus frame. */
		void PushAudio(const uint8_t *data, size_t size);
		/** One Opus frame of the room's music (stereo, 48 kHz), for the guests that want it. */
		void PushMusic(const uint8_t *data, size_t size);
		/**
		 * What the room's music is now (MusicNow, its cover ignored): to every guest at once, and every
		 * two seconds while there is music, its position counted on while it plays. `cover`: a small
		 * JPEG (at most kMusicCoverMax), handed out as a blob; empty for none. kMusicNone when it
		 * stops. Any thread.
		 */
		void SetMusicNow(const MusicNow &now, const std::vector<uint8_t> &cover);
		/**
		 * Whether guests may play music of their own to the room (MusicUp, MusicNowUp); off at first.
		 * The last one who starts plays, until it stops, leaves, or the host plays its own (SetMusicNow).
		 * Switched off, a guest's music that plays stops. Any thread.
		 */
		void SetGuestsPlayMusic(bool on);
		/** The host's list for the room (WriteMusicList), handed out as a blob; empty for none. Any thread. */
		void SetMusicList(const std::vector<uint8_t> &list);
		/** A link to listen along elsewhere (MusicNow::jam: the host's Spotify Jam); empty for none. Any thread. */
		void SetMusicJam(const std::string &link);
		/** One frame of raw haptics PCM. */
		void PushHaptics(const uint8_t *data, size_t size);

		/** One Opus frame of the host's own microphone, for the guests. */
		void PushVoice(const uint8_t *data, size_t size);
		/** One picture of the host's own webcam, for the guests. */
		void PushCamFrame(const uint8_t *data, size_t size);
		/** What the host itself contributes: kMediaVoice, kMediaMuted, kMediaCamera. */
		void SetLocalMedia(uint8_t media);
		uint8_t LocalMedia();
		/** Stops (or resumes) passing a guest's microphone on to everybody else. */
		void SetGuestSilenced(uint8_t slot, bool silenced);
		/**
		 * Stops (or resumes) passing a guest's webcam on; the guest is told (SessionState::rights) and its
		 * app keeps the webcam off, and the others no longer see it as on.
		 */
		void SetGuestCamBlocked(uint8_t slot, bool blocked);
		/** Stops (or resumes) passing on what a guest writes in the chat; the guest is told (SessionState::rights). */
		void SetGuestChatBlocked(uint8_t slot, bool blocked);

		/**
		 * The viewer queue (docs/viewer-queue.md): a guest whose Hello carries `ticket` gets in at once,
		 * past "Ask to join" and a locked room, plays, and starts with `rights`. The ticket waits
		 * `valid_ms` for its guest; once used it stays that guest's (to come back after a lost connection)
		 * until DropTicket() or EndTurn(). A Hello with a ticket this host does not hold is refused. None is
		 * taken once the session has gone on without its relay (HostConfig::relay_fallback).
		 */
		void AddTicket(const std::string &ticket, const TicketRights &rights, uint32_t valid_ms);
		/** Forgets a ticket; a guest who came in with it stays until EndTurn(). */
		void DropTicket(const std::string &ticket);
		/**
		 * While a viewer queue runs: who comes without a ticket and was not in this session knocks, whatever
		 * the door (JoinPolicy) says; a viewer who got the room's invite with its ticket cannot come back
		 * on its own later. On also means KeyWentToStrangers(). Off, the turns of those still in end, and the
		 * door stays like that until there is a new key (SetSecret()), also in a later Host (Memory()).
		 */
		void SetQueueDoor(bool on);
		/** The tickets nobody has used yet. */
		std::vector<std::string> OpenTickets();
		/**
		 * A guest runs the viewer queue (docs/viewer-queue.md, "A guest runs the queue"): the guest in `slot`
		 * (0: nobody, the host runs it itself) gets how the queue is (SetQueueState, PacketType::QueueNow) and
		 * its presses come back (on_queue_control); everybody hears who it is (SessionState::queue_manager).
		 * Only a guest of an app, not of a web browser. It ends by itself when that guest leaves. Any thread.
		 */
		void SetQueueManager(uint8_t slot);
		uint8_t QueueManager();
		/**
		 * How the queue is, for the guest that runs it: on, allowed (a relay), `json` (QueueStateJson with its
		 * clocks) and `key` (the same without them): a new blob only when the key changed, else what goes on by
		 * itself is counted on from when the last one was made (QueueNow::age_ms). Any thread.
		 */
		void SetQueueState(bool on, bool allowed, const std::string &json, const std::string &key);
		/**
		 * A guest from the viewer queue whose turn is over leaves (Bye TurnOver): its ticket is
		 * dropped and it is forgotten, so that coming back without a new ticket is a knock.
		 */
		void EndTurn(uint8_t slot);

		/**
		 * Writes in the chat as the host. image is the preview picture of the
		 * embed (JPEG, at most kMaxChatImageSize) or empty; reply is the message it
		 * answers (0: none). @return the message as everybody gets it; seq is 0 if it
		 * could not be sent
		 */
		ChatMessage SendChat(const std::string &text, const ChatEmbed &embed, const std::vector<uint8_t> &image, uint32_t reply = 0);
		/**
		 * The host's own emote (protocol.h, EmoteUp): to everybody, and back through on_emote. Whether
		 * the host owns the pack is its app's to know. @return false if it came sooner than kEmoteGapMs
		 * after the last one, or is no emote
		 */
		bool SendEmote(const std::string &pack, uint8_t index);
		/** The host saved a clip of the last `seconds`: every guest is told. */
		void TellClip(uint8_t seconds);
		/** The picture of a link preview, or null if it is not (yet) here. */
		BlobData ChatImage(const BlobHash &hash);
		/** The host has read the chat up to this message. */
		void SetChatRead(uint32_t seq);
		/** The host's own reaction to a message, given or taken back. */
		void React(uint32_t seq, const std::string &emoji, bool on);
		/** Deletes one of the host's own messages for everybody. */
		void DeleteChat(uint32_t seq);
		/** Who read how far, and the reactions. */
		ChatMarks GetChatMarks();

		void SetRumble(uint8_t left, uint8_t right);
		void SetTriggerEffects(uint8_t type_left, uint8_t type_right, const uint8_t left[10], const uint8_t right[10]);
		void SetLed(const uint8_t rgb[3]);
		void SetPlayerIndex(uint8_t index);
		void SetHapticIntensity(uint8_t intensity);
		void SetTriggerIntensity(uint8_t intensity);
		void NotifyMotionReset();

		/** The host's own (already combined) local controllers. */
		void SetLocalInput(const PadState &state);
		/** What to send to the console right now (MixMode::EachOwn: player 1, the host). */
		PadState MixedInput();
		/**
		 * MixMode::EachOwn: what a guest's own controller gets right now (idle for a guest that
		 * may not play or went quiet). on_input_changed also fires when only this changes.
		 */
		PadState GuestInput(uint8_t slot);
		/**
		 * What the guests play on the one controller they share, without the host's own input:
		 * for a game on the host's computer, which the host's own controller reaches directly.
		 */
		PadState GuestsInput();

		/**
		 * MixMode::EachOwn: rumble for one guest only, from the game's controller of that
		 * player; the others keep what SetRumble() says.
		 */
		void SetGuestRumble(uint8_t slot, uint8_t left, uint8_t right);
		/**
		 * MixMode::EachOwn: the player a guest is in the game (0 is player 1, the host), which its
		 * controller's lights show and everybody's list of players; kNoPlayer: none, it watches.
		 */
		void SetGuestPlayerIndex(uint8_t slot, uint8_t index);
		static constexpr uint8_t kNoPlayer = 0xff;

		/** The kind of controller the host itself holds. */
		void SetController(ControllerKind kind);
		ControllerKind OwnController();
		/** Charge of the host's own controller: 0..100, kBatteryWired or kBatteryUnknown. */
		void SetBattery(uint8_t battery);
		void SetMixMode(MixMode mode);
		MixMode GetMixMode();
		/**
		 * How many guests may be in at once, while the session runs (1 to kRoomGuests: the room's
		 * size counts the host). Fewer than
		 * are in removes nobody: newcomers are turned away ("full") until there is room again.
		 */
		void SetMaxGuests(size_t max_guests);
		size_t MaxGuests();
		/**
		 * A new invite, while the session runs: from now on only the new key gets in, through
		 * the address and through the meeting point (whose note moves to the new key's room).
		 * Who is in stays, with the keys of their own connection; who knocks with the old invite
		 * is forgotten, and in a web browser turned away. A guest whose connection breaks needs the new
		 * key to come back: `tell` says whether those who are in get it (NewKey). Apps before 1.4.6 cannot take it.
		 * Before Start() and after Stop() nobody is in, and Start() goes by the new key; not while one of them runs.
		 */
		void SetSecret(const InviteKey &secret, NewKeyFor tell = NewKeyFor::Nobody);
		/**
		 * This invite's key goes to people the host does not know: the list of public rooms, a called
		 * viewer, a room link anybody may have. Said before it does. While a relay stands in front of
		 * this computer that is no harm; should the session have to go on without it, it waits for a
		 * new key first (HostReach::needs_new_key). Holds for this key, also in a later Host (Memory()),
		 * and for one that SetSecret() hands to guests who may have come in with it.
		 */
		void KeyWentToStrangers(const Secret &key);
		/**
		 * Starts over with a new group, while the game goes on: from now on only the new key
		 * gets in (SetSecret(), and nobody is handed it), every guest is told the session has ended (ByeReason::HostEnded)
		 * and is gone, the chat starts empty, and nobody is remembered as let in. Who is blocked
		 * stays blocked. For a host who has one group after another.
		 */
		void StartOver(const InviteKey &secret);
		void SetGuestCanControl(uint8_t slot, bool allowed);

		/*
		 * Who plays in MixMode::LastActive (one at a time); everybody is told (ControlState).
		 * Slot 0 is the host. A guest who may not play (SetGuestCanControl) never gets control.
		 */
		/** HostPicks and Turns start with whoever is in control right now. */
		void SetTurnPolicy(TurnPolicy policy);
		/** HostPicks: this player plays now. Turns: it is this player's turn now (a new turn). */
		void GiveControl(uint8_t slot);
		/** HostPicks: whether the player in control may hand it on, or back to the host. */
		void SetMayPass(bool allowed);
		/** Turns: how long a turn is (0: until it is passed on); the current turn starts over with it. */
		void SetTurnLength(uint32_t ms);
		/** Turns: whether the host takes turns too, or only the guests do. */
		void SetHostTakesTurns(bool takes);
		/** Turns: whether who does not pick up within kTurnPickUpMs of their turn is skipped. */
		void SetSkipAbsent(bool skip);
		/** Turns: stops the clock, or starts it again. */
		void PauseTurns(bool paused);
		/** Turns: the next player's turn begins now. */
		void NextTurn();
		/** Turns: more time for the current turn (its clock). */
		void ExtendTurn(uint32_t ms);
		/** Turns: the order, by slot; players it leaves out keep their order after the ones it names. */
		void SetTurnOrder(const std::vector<uint8_t> &slots);
		/** Whether the guests' PS and Share (Create) buttons reach the console. */
		void SetGuestSystemButtons(bool allowed);
		/** Who plays and where the turns stand, as the guests are told. */
		ControlState Control();
		/** The host's own supporter key (empty: none); everybody sees the heart while it is valid. */
		void SetOwnSupporterKey(const std::string &key);
		/** What the host wears that everybody sees ("plate:<id>", "entrance:<id>"; HostConfig::own_wears), told to everybody. */
		void SetOwnWears(const std::vector<std::string> &wears);
		/**
		 * Whether what is shared takes guests' mouse and keyboard at all (off at first; a console does
		 * not). On, nobody has them by coming in: the host lets each one (SetGuestKeyMouse).
		 */
		void SetKeyMouseOn(bool on);
		/**
		 * Lets a guest use mouse and keyboard (on_key_mouse), or not; everybody's list says so. Off for
		 * every newcomer, and only while the guest may play: who watches cannot. Holds when the player
		 * comes back, until they are removed, their turn of the viewer queue ends or the host starts over.
		 */
		void SetGuestKeyMouse(uint8_t slot, bool allowed);
		/**
		 * Lets a guest control this computer (remote desktop: its pointer over the shared picture,
		 * every key), or not; only that guest hears of it (SessionState::desktop). Off for every
		 * newcomer. Taken back, everything it held is let go.
		 */
		void SetGuestDesktop(uint8_t slot, bool allowed);
		/**
		 * Friends may control this computer (docs/remote-desktop.md): with the host's friends
		 * identity, every guest is asked whether it is a friend of it (FriendAsk, again every two
		 * seconds until it proves it), and on_friend_proven says who proved it; null stops asking.
		 * What was proved stays (GuestInfo::friend_fp). Any thread.
		 */
		void SetFriendCheck(const friends::Identity *identity);
		/**
		 * Whether the last guest out may ask for the console to be put to sleep when leaving:
		 * only a guest alone in the room (no other admitted guest) gets kParticipantMaySleep, and
		 * only such a guest's request is acted on, so that nobody ends the session for others who
		 * still play. Guests are told, so that their app only offers it when it will work.
		 */
		void SetGuestsMaySleep(bool allowed);
		/** Whether guests may wake the console while it sleeps and the room stays; everybody is told. */
		void SetGuestsMayWake(bool allowed);
		bool GuestsMaySleep();
		/**
		 * Who gets in from now on. Players who are in stay in; a player who was let in or
		 * refused once keeps that answer for the rest of the session.
		 */
		void SetJoinPolicy(JoinPolicy policy);
		JoinPolicy GetJoinPolicy();
		/** Who waits to be let in (JoinPolicy::Ask). */
		std::vector<PendingGuest> Pending();
		/** Lets a waiting player in, or not; it is told at its next Hello. */
		void Admit(uint64_t pending_id, bool allow);
		/** Closed: nobody new gets in, but players who are in, or were, may come back. */
		void SetLocked(bool locked);
		bool Locked();
		/** @param block also refuses this player for the rest of the session */
		void KickGuest(uint8_t slot, bool block = false);
		std::vector<GuestInfo> Guests();
		/** Each guest's connection, for the statistics (by place); cheap enough to ask every second. */
		std::vector<GuestStatsInfo> GuestStats();
		/** Whether the host's own controllers currently reach the console (see MixMode). */
		bool HostInControl();
		bool AnyGuestWantsVideo();

		/** What every player is pressing right now, and the combined result. */
		InputsSnapshot Inputs();
		BlobRef OwnAvatar();
		/** A player's picture or controller skin (skin.h), or null if it is not (yet) here. */
		BlobData Avatar(const BlobHash &hash);
		/** The host's own look as everybody sees it: a skin only if its file was the project's. */
		PlayerLook OwnLook();
		/** What the host wears that everybody sees (SetOwnWears()). */
		std::vector<std::string> OwnWears();

		/** How friends elsewhere can reach this host; see HostCallbacks::on_reach_changed. */
		HostReach Reach();
		/** Whether friends can join from a web browser right now. */
		bool WebGuestsOn() const { return web_on; }

		/** Outgoing packet loss for tests and the simulator. */
		void SetSimulatedLoss(double probability, uint32_t seed = 1) { socket.SetSimulatedLoss(probability, seed); }
		/** Holds what the host sends this long (half a long path's round trip), for tests and the simulator. */
		void SetSimulatedDelay(uint32_t ms) { socket.SetSimulatedDelay(ms); }
		/** A router without a forwarded port in front of this host, for tests and the simulator. */
		void SetSimulatedFilter(UdpSocket::Filter filter) { socket.SetSimulatedFilter(filter); }

	private:
		struct Guest
		{
			uint32_t conn_id = 0;
			uint8_t slot = 0;
			/** Its own music's cover, while it plays to the room (MusicNowUp): asked for, then handed out. */
			BlobRef dj_cover;
			/** The last of its music frames (MusicUp::seq), to drop late ones. */
			uint32_t music_up_seq = 0;
			bool music_up_any = false;
			/** The last of its presses of the room's music's controls acted on (MusicControl::seq). */
			uint32_t music_control_seq = 0;
			bool music_control_any = false;
			/** Its last presses of the viewer queue acted on (QueueControl::seq): each comes a few times. */
			std::deque<uint32_t> queue_seqs;
			Address addr;
			std::string name;
			HandshakeNonce guest_nonce{};
			SessionKeys keys;
			uint64_t send_counter = 0;
			ReplayWindow replay;
			bool confirmed = false;
			uint64_t created_ms = 0;
			uint64_t last_rx_ms = 0;
			uint64_t last_state_ms = 0;
			uint8_t want = kWantAll;
			ControllerKind controller = ControllerKind::None;
			uint8_t battery = kBatteryUnknown;
			uint64_t player_id = 0;
			bool can_control = true;
			bool in_control = false;
			bool awaiting_key = true;
			bool have_input = false;
			uint32_t last_input_seq = 0;
			bool key_mouse_allowed = false;
			bool desktop_allowed = false;
			bool have_key_mouse = false;
			uint32_t last_key_mouse_seq = 0;
			KeyMouseState key_mouse;
			uint32_t rtt_ms = 0;
			BlobRef avatar;
			/** The look its hello says; a skin counts once skin_ok (here completely, and the project's). */
			PlayerLook look;
			bool skin_ok = false;
			/** Its skin's ownership proof and its installation's signature of its Hello (ownership.h). */
			std::string ownership_proof;
			std::array<uint8_t, 64> ownership_sig{};
			std::array<uint8_t, 16> hello_nonce{};
			/** GuestInfo::line_certain */
			bool line_certain = false;
			/** The Hello its Welcome answers (HelloMark()). */
			Key hello_mark{};
			/** The invite it joined with: a new one is signed with that one's key. What was signed, and for which number. */
			InviteKey joined;
			std::vector<uint8_t> new_key_payload;
			uint32_t new_key_signed = 0;
			/** What its Hello says it wears, checked (WearsOf()). */
			std::vector<std::string> wears;
			/**
			 * Friends may control this computer: the challenge of the asks on this connection (made
			 * once), the ask itself, when the next one goes and when a proof may be checked next;
			 * and who it proved to be.
			 */
			bool friend_challenge_set = false;
			std::array<uint8_t, 16> friend_challenge{};
			std::vector<uint8_t> friend_ask;
			uint64_t friend_ask_next_ms = 0;
			uint64_t friend_check_next_ms = 0;
			bool friend_proven = false;
			std::array<uint8_t, 16> friend_fp{};
			bool friend_proof_refused = false;
			std::vector<uint8_t> welcome_packet;
			uint8_t media = 0;
			bool silenced = false;
			bool cam_blocked = false;
			bool chat_blocked = false;
			/** The viewer queue's ticket it came in with (AddTicket), else empty. */
			std::string ticket;
			/** The guest's Twitch login for the public room list, or empty. */
			std::string twitch;
			VoiceSequence voice_seq;
			CamRate cam_rate;
			CamAssembler cam;
			/** Chat messages it has not acknowledged yet. */
			struct PendingChat
			{
				uint64_t first_ms = 0;
				uint64_t last_ms = 0;
				bool history = false;
			};
			std::map<uint32_t, PendingChat> chat_pending; // by seq
			/** Read marks and reactions it has not acknowledged yet, by mark number. */
			struct PendingMark
			{
				std::vector<uint8_t> payload;
				uint64_t first_ms = 0;
				uint64_t last_ms = 0;
			};
			std::map<uint32_t, PendingMark> mark_pending;
			/** The invite's new key is on its way to it since then (NewKey), and was last sent then; 0: it is not. */
			uint64_t new_key_since_ms = 0;
			uint64_t new_key_sent_ms = 0;
			std::deque<uint32_t> chat_up_seen; // its own numbers of what it wrote lately
			/** Not 0: a guest in a web browser, reached through the WebRTC gateway under this id. */
			uint64_t web_peer = 0;
			/** Not 0: a guest reached through the relay, under this id there. */
			uint32_t relay_peer = 0;
			/** In a web browser: through this host's gateway, or through the relay's. */
			bool browser = false;
			/** Its app reads rooms of more than kMaxGuestsOlderApps guests (kAbilityBigRooms). */
			bool big_rooms = false;
			/** Where a guest is that is not reached over this host's socket, for Guests(). */
			std::string web_address;
			/** Since when packets for it have been piling up; 0 = they are not. */
			uint64_t web_backlog_ms = 0;
			/** Its connection cannot keep up: video is held back until the pile is gone. */
			bool web_starved = false;
			/** How often that has happened lately, and since when that is counted. */
			uint32_t web_starved_count = 0;
			uint64_t web_starved_since_ms = 0;
			/** The host has been told that this guest keeps falling behind. */
			bool web_behind_told = false;
			/** Its supporter key was valid when it joined. */
			bool supporter = false;
			/** Its last emote passed on: its number and when; the packs it has proven it owns. */
			bool have_emote = false;
			uint16_t last_emote_id = 0;
			uint64_t last_emote_ms = 0;
			/** Its last ClipUp: told twice, and passed on at most once in two seconds. */
			bool have_clip = false;
			uint16_t last_clip_id = 0;
			uint64_t last_clip_ms = 0;
			std::set<std::string> emote_packs;
			/** The number of the last ControlUp acted on. */
			bool have_control_seq = false;
			uint16_t last_control_seq = 0;
			// Its picture. Older apps never say what they want: the original, always.
			bool picture_known = false;
			PictureRequest picture_request;
			/** What it gets now, and what it gets from the next key frame of that step on. */
			PictureStep step = PictureStep::Original;
			PictureStep target = PictureStep::Original;
			PictureReason picture_reason = PictureReason::Chosen;
			AutoPicture auto_picture;
			/** What it was told last (Picture), and when. */
			PictureState picture_sent;
			uint64_t picture_sent_ms = 0;
			bool picture_dirty = false;
			/** Its picture started over and Auto has heard of it; again only after a key frame reached it. */
			bool restart_counted = true;
			/** Where it came from (Address::Network()), and what it may be sent again of its picture (Nack). */
			std::string network;
			ResendBudget resend;
			/** The log has said that it keeps asking for more than that. */
			bool keeps_asking_logged = false;
			/** The share of the picture it loses on the way, per thousand, as its app measures it (Ping); 0xffff: never said. */
			uint16_t loss_permille = 0xffff;
			/** Its app recovers lost pieces from parity packets (kAbilityVideoParity). */
			bool video_parity = false;
			/** Parity for every this many pieces of a frame it gets now; 0: none. Follows loss_permille. */
			uint32_t parity_group = 0;
			/** Its app reports how the picture arrives there (kAbilityStats), its last report and when it came. */
			bool stats_ability = false;
			bool have_report = false;
			uint64_t report_ms = 0;
			StatsReport report;
			/** Its frame times of the last few seconds, oldest first, from its reports. */
			std::deque<uint8_t> frame_times;
		};

		/** Things to do once the lock is released. */
		struct Deferred
		{
			bool input_changed = false;
			bool keyframe_needed = false;
			bool guests_changed = false;
			bool reach_changed = false;
			bool friend_unreached = false;
			/** A guest asked for the console to be put to sleep: its slot and name. */
			bool sleep_requested = false;
			bool pending_changed = false;
			/** Somebody new waits: the first of them, and how many more (on_knock). */
			bool knock = false;
			PendingGuest knock_first;
			size_t knock_more = 0;
			/** A guest asked to wake the console: its slot and name. */
			bool wake_requested = false;
			uint8_t wake_slot = 0;
			uint8_t mode_switch = 0; // a guest's ModeSwitchUp: the GcMode asked for
			// Guests' presses of the room's music's controls: slot, name, what
			std::vector<std::tuple<uint8_t, std::string, MusicControl>> music_controls;
			// Presses of the guest that runs the viewer queue: slot, name, what
			std::vector<std::tuple<uint8_t, std::string, QueueControl>> queue_controls;
			// Whose music plays changed (a guest's): slot, name; and what it is now, and its frames
			bool dj_changed = false;
			uint8_t dj_slot = 0;
			std::string dj_name;
			bool dj_now_changed = false;
			MusicNow dj_now;
			std::vector<std::vector<uint8_t>> dj_frames;
			uint8_t mode_switch_slot = 0;
			std::string mode_switch_name;
			std::string wake_name;
			uint8_t sleep_slot = 0;
			std::string sleep_name;
			std::vector<std::string> logs;
			/** A key frame of the smaller picture is needed; the smaller picture is wanted, or no longer. */
			bool smaller_keyframe_needed = false;
			bool smaller_wanted_changed = false;
			bool smaller_wanted = false;
			/** Guests in a browser that keep falling behind: slot and name. */
			std::vector<std::pair<uint8_t, std::string>> behind;
			std::vector<std::pair<uint8_t, std::vector<uint8_t>>> voice; // slot, Opus frame
			std::vector<std::pair<uint8_t, std::vector<uint8_t>>> cams;  // slot, picture
			std::vector<ChatMessage> chats;
			std::vector<Emote> emotes;
			std::vector<ClipNews> clips;
			std::vector<BlobRef> chat_images;
			bool chat_marks_changed = false;
			std::vector<KeyMouseUpdate> key_mouse;
			/** Guests that proved who they are on the friends list: slot, name, fingerprint. */
			std::vector<std::tuple<uint8_t, std::string, std::array<uint8_t, 16>>> friends_proven;
			/** What the relay asks to leave at the meeting point for browsers (relay_answers_set). */
			bool relay_answers_set = false;
			std::string relay_answers;
		};

		/** Whether a Hello gets a Welcome; see CheckAdmission(). */
		enum class Admission { In, Wait, Refused, Locked };
		/**
		 * What the join policy, the lock and the host's answers say about this Hello. A
		 * player is told apart by its player id, or by its nonce if it sends none.
		 * @param ask it may have come with an earlier invite: it knocks also at an open door, and as one of admitted_before
		 * @param network where it comes from (Address::Network())
		 */
		Admission CheckAdmission(const HelloPayload &hello, bool web, bool ask, const std::string &network, uint64_t now_ms, Deferred &d);
		/** This player gets in from now on. */
		void LetIn(uint64_t player);
		/** Whether a newcomer starts out with control, by the host's earlier choice or the policy. */
		bool StartsInControl(uint64_t player_id) const;
		/** Whether this guest's mouse and keyboard go to the game now (SetKeyMouseOn, SetGuestKeyMouse, may play). */
		bool KeyMouseGoes(const Guest &g) const;
		/** They do not any more: what the guest held is let go of. */
		void LetGoKeyMouse(const Guest &g, Deferred &d);
		void TickPending(uint64_t now_ms, Deferred &d);
		struct Knock
		{
			uint64_t id = 0;
			uint64_t player = 0; // player id, or a value made from the nonce
			std::string name;
			bool web = false;
			bool ask = false; // the host alone lets it in, whatever the door says (CheckAdmission())
			std::string network; // where it comes from (Address::Network())
			uint64_t last_ms = 0;
			bool noticed = false; // on_knock told of it
		};
		/** Who waits at the door, in the order they came; kMaxKnocks at most. */
		std::vector<Knock> knocks;
		uint64_t next_knock_id = 1;
		/** Who waits has changed and the app has not heard of it yet; when it last did. */
		bool knocks_changed = false;
		uint64_t knocks_told_ms = 0;
		/** When on_knock was last called, and how long the next call waits after that. */
		uint64_t knock_notice_ms = 0;
		uint32_t knock_notice_wait_ms = 0;
		/** Newcomers the log has not named yet, the first one's line, and when it last named any. */
		size_t knocks_unlogged = 0;
		std::string knock_line;
		uint64_t knocks_logged_ms = 0;
		/** Players the host let in (or who were in) and refused or blocked, for this session. */
		std::set<uint64_t> admitted_players;
		std::set<uint64_t> refused_players;
		/** Of the admitted ones, those who were not here for the invite's last change, or did not get the new key. */
		std::set<uint64_t> admitted_before;
		/** The viewer queue's tickets (AddTicket): who may come in at once, with what. */
		struct Ticket
		{
			TicketRights rights;
			/** Until when it waits for its guest (unused). */
			uint64_t expires_ms = 0;
			/** Who used it (KnockKey), 0 while unused. */
			uint64_t player = 0;
		};
		std::map<std::string, Ticket> tickets;
		bool queue_door = false;
		/** The invite's key as a queue's viewers got it (all zero: none did). */
		Secret viewers_key{};
		/** Whoever has the invite may be a viewer of a queue, on now or before: newcomers knock, whatever the door says. */
		bool ViewersDoor() const { return queue_door || viewers_key == invite.Invite(); }
		/** The ticket of a Hello this host holds for that player, or null. */
		const Ticket *TicketOf(const HelloPayload &hello, uint64_t now_ms) const;
		/** Who plays with a ticket and comes back without it (a page whose connection broke) comes back with it. */
		void KeepTicket(HelloPayload &hello) const;
		/** EndTurn() with the mutex held; `g` is gone after it. */
		void TurnOver(Guest &g, Deferred &d);
		/** A guest who came in with a ticket gets its rights and plays. */
		void ApplyTicket(Guest &g, const HelloPayload &hello, uint64_t now_ms);
		/** The host's own choice of who plays and who watches, so that it holds when they come back. */
		std::map<uint64_t, bool> control_choice;
		/** Players the host lets use mouse and keyboard, so that it holds when they come back. */
		std::set<uint64_t> key_mouse_players;
		/** The places players had in the room this one follows (Remember()): theirs again when they come back. */
		std::map<uint64_t, uint8_t> remembered_slots;
		bool locked = false;
		/** Whether a supporter key is valid now, with the project's public key. */
		/** Whether a guest's skin (this file) is theirs to show: a supporter, a valid proof of it, or before proofs are needed. */
		bool SkinOwned(const Guest &g, const std::vector<uint8_t> &file, int64_t now) const;
		bool SupporterValid(const std::string &key) const;
		/** Whether a guest's Hello proves a supporter: its supporter's proof, or the key of an older app. */
		bool SupporterOf(const HelloPayload &hello) const;
		/** Of what a Hello says the guest wears, what it owns (by its proof, or as a supporter): one of each kind. */
		std::vector<std::string> WearsOf(const HelloPayload &hello, bool supporter) const;
		bool own_supporter = false;

		/** Friends may control this computer: the host's identity while it asks (SetFriendCheck). */
		bool friend_check = false;
		friends::Identity friend_identity;
		/** Asks every guest that has not proved it yet whether it is a friend, every two seconds. */
		void TickFriendCheck(uint64_t now_ms);
		/** A guest's FriendProof: checked against the ask it got; under the lock. */
		void HandleFriendProof(Guest &g, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d);

		void StopWith(ByeReason reason);
		void ThreadMain();
		void HandlePacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d);
		void HandleHello(const uint8_t *data, size_t size, const PacketHeader &header, const Address &from, uint64_t now_ms, Deferred &d);
		/** A packet of a guest that is known to come from it. @return false if the guest is gone afterwards */
		bool HandleGuestPacket(Guest &g, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d);
		/** The guest is in: it counts from now on. */
		void ConfirmGuest(Guest &g, uint64_t now_ms, Deferred &d);
		/** The guests let in (confirmed); under the lock. */
		size_t AdmittedGuests() const;
		/** The last guest out may put the console to sleep: allowed, and nobody else is let in; under the lock. */
		bool MaySleep(const Guest &g) const;
		/** The lowest free place, or the one asked for if it is free; 0 if there is none. */
		uint8_t FreeSlot(uint8_t preferred, uint8_t highest);
		/** Whether a newcomer fits (RoomFor()). */
		enum class Room { Fits, Full, TooLargeForItsApp };
		/**
		 * Whether a newcomer fits, and up to which place it may sit. An app that reads no rooms
		 * beyond kMaxGuestsOlderApps never gets one: while one of them is in, or comes, the room
		 * holds kRoomSizeDirect with the host (kRoomGuestsDirect guests) and no place above it.
		 */
		Room RoomFor(const HelloPayload &hello, uint8_t &highest);
		void HandleNack(Guest &g, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d);
		/** The guest needs a new start of its picture: a key frame, and Auto counts it. */
		void PictureBroke(Guest &g, uint64_t now_ms, Deferred &d);
		/** Names a guest that keeps asking for more of the picture again than its budget in the log, once. */
		void LogKeepsAsking(Guest &g, Deferred &d);
		// Guests in a web browser. The three On... are called on the gateway's thread.
		void OnWebMessage(uint64_t peer_id, const uint8_t *data, size_t size);
		void OnWebClosed(uint64_t peer_id);
		void OnWebAnswers();
		/** How a guest is reached that does not use this host's socket: its browser, or the relay. */
		struct Gate
		{
			uint64_t web_peer = 0;
			uint32_t relay_peer = 0;
			bool browser = false;
			std::string address;
		};
		/** A Hello that came through a gateway: this host's own for browsers, or the relay. */
		void HandleGateHello(const Gate &gate, uint8_t version, const uint8_t *payload, size_t size, uint64_t now_ms, Deferred &d);
		void SendGateFrame(const Gate &gate, PacketType type, const uint8_t *payload, size_t size);
		/** The gateway is to let go of this guest a moment after what was sent last. */
		void CloseGate(const Gate &gate, uint64_t now_ms);
		/** On the meeting point's thread: notes that are not the app's own. */
		void OnOtherNotes(const std::vector<std::string> &texts);
		Guest *FindByWebPeer(uint64_t peer_id);
		/** Whether video should be held back from this browser guest right now. */
		bool WebHoldVideo(Guest &g, uint64_t now_ms);
		void TickWeb(uint64_t now_ms, Deferred &d);
		void Tick(uint64_t now_ms, Deferred &d);
		void Fire(Deferred &d);

		bool SendToGuest(Guest &g, PacketType type, const std::vector<uint8_t> &payload);
		/** One payload to several guests: those behind the relay get it with a single packet up the trunk. */
		void SendToEach(const std::vector<Guest *> &to, PacketType type, const std::vector<uint8_t> &payload);
		/** One webcam picture of the player at `slot`, in its fragments. */
		void SendCamFrame(const std::vector<Guest *> &to, uint8_t slot, uint32_t seq, const uint8_t *data, size_t size);
		void SendState(Guest &g, uint64_t now_ms);
		void BroadcastState(uint64_t now_ms);
		void SendVideoConfig(Guest &g);
		/** One buffer of a step's picture, to the guests that get that step (and those switching to it at a key frame). */
		void PushStepVideo(PictureStep step, const uint8_t *data, size_t size, int32_t frames_lost, bool recovered);
		/** Which picture a guest is to get, by its choice, Auto and what the host offers; asks for the key frame a switch needs. */
		void UpdatePicture(Guest &g, uint64_t now_ms, Deferred &d);
		PictureState BuildPicture(Guest &g, uint64_t now_ms);
		void TickPictures(uint64_t now_ms, Deferred &d);
		void SendBye(Guest &g, ByeReason reason);
		void RemoveGuest(uint32_t conn_id, Deferred &d, const std::string &why);
		/** A key frame of one step: the console's, or the host's own encoder's. */
		void RequestKeyframe(PictureStep step, uint64_t now_ms, Deferred &d);
		/** The key frame this guest needs: of the step it is switching to, else of its own. */
		void RequestKeyframeFor(Guest &g, uint64_t now_ms, Deferred &d);
		void UpdateControl(uint64_t now_ms, Deferred &d);
		/** What a guest may press: everything, nothing, or everything but PS and Share. */
		InputMask GuestMask(const Guest &g) const;
		/** Whether this player may get control (0: the host). */
		bool MayHold(uint8_t slot);
		/** Turns: whether this player takes turns. */
		bool TakesTurns(uint8_t slot);
		/** Turns: who comes after this player; kNoSlot if nobody else can. */
		uint8_t NextInTurn(uint8_t after);
		void StartTurn(uint8_t slot, uint64_t now_ms);
		/** Turns: the next player's turn, or the same player's again if there is nobody else. */
		void AdvanceTurn(uint64_t now_ms, Deferred &d, const std::string &why);
		/** Gives the mixer the player in control, after it has changed what it may: the host, the turns. */
		void FixControl(uint64_t now_ms);
		void TickTurns(uint64_t now_ms, Deferred &d);
		void HandleControlUp(Guest &g, ByteReader &r, uint64_t now_ms, Deferred &d);
		ControlState BuildControl(uint64_t now_ms);
		std::string SlotName(uint8_t slot);
		void ControlChanged(uint64_t now_ms, Deferred &d);
		void BuildInputs(uint64_t now_ms, InputsSnapshot &s);
		void SendInputs(uint64_t now_ms);
		void PollBlobs(uint64_t now_ms);
		void HandleChatUp(Guest &g, ByteReader &r, uint64_t now_ms, Deferred &d);
		/** Adds a message to the log and sends it to every guest. */
		void PostChat(ChatMessage &m, uint64_t now_ms);
		void SendChatTo(Guest &g, uint32_t seq, uint64_t now_ms, bool history);
		/** An emote to everybody (now and once more in kEmoteRepeatMs) and to the host's app. */
		void PassEmote(const Emote &e, uint64_t now_ms, Deferred &d);
		/** Small news to every guest (an emote, a saved clip), once more in a moment for whoever lost it. */
		void SendNewsToAll(PacketType type, const std::vector<uint8_t> &payload);
		void PassNews(PacketType type, const std::vector<uint8_t> &payload, uint64_t now_ms);
		void RepeatEmotes(uint64_t now_ms);
		void ResendChats(uint64_t now_ms);
		/** The invite's new key to the guests who are to have it, until they say it is there (or never do). */
		void TickNewKey(uint64_t now_ms);
		void SendNewKey(Guest &g, uint64_t now_ms);
		uint32_t new_key_number = 0;
		/** Keeps the pictures of link previews to a few. */
		void TrackChatImage(const BlobHash &hash);
		/** Applies a read mark or reaction and tells every guest; false if it changed nothing. */
		bool ChangeMark(ChatMark m, uint64_t now_ms, Deferred &d);
		void SendMarkTo(Guest &g, ChatMark m, uint64_t now_ms);
		/** Whether a player may give this reaction to this message (the limits per message). */
		bool ReactionAllowed(uint32_t seq, uint8_t slot, const std::string &emoji) const;
		/** A writer deletes their message: out of the log, and a mark to everybody. */
		void DeleteFromLog(uint32_t seq, uint8_t slot, Guest *asking, uint64_t now_ms, Deferred &d);
		/** A message still in the log, by number (0 or gone: none). */
		bool InChatLog(uint32_t seq) const;
		void BumpSeq(uint16_t &seq);
		Guest *FindBySlot(uint8_t slot);
		void TickMeet(uint64_t now_ms, Deferred &d);
		/** On the meeting point's thread: guests that want in. */
		void OnMeetNotes(const std::vector<MeetNote> &notes, const Secret &key);
		HostReach BuildReach();

		HostConfig config;
		/** The invite there is now (SetSecret()). */
		InviteKey invite;
		HostCallbacks callbacks;
		UdpSocket socket;
		std::thread thread;
		std::atomic<bool> running{false};
		std::atomic<bool> stop_requested{false};

		std::mutex mutex;
		Key hello_key;
		Key welcome_key;
		std::map<uint32_t, std::unique_ptr<Guest>> guests; // by conn_id
		ResendBudgets budgets_left; // of guests that left
		std::deque<HandshakeNonce> seen_nonces;
		/** Signatures and key agreements others can have this host make: for who is let in... */
		ProofBudget proof_budget;
		/** ...and for who is not, or not yet: those leave the others theirs. */
		ProofBudget refusal_budget;
		/** What was signed for somebody who is not let in (yet): the same again costs nothing. */
		struct SignedAnswer
		{
			Key hello{};
			PacketType type = PacketType::Reject;
			std::vector<uint8_t> body;
		};
		std::deque<SignedAnswer> signed_answers;
		/**
		 * Puts the host's signature behind a Reject or a Waiting for a guest that sent a key, if the invite names
		 * its host. @param hello HelloMark() of its Hello; null without a key
		 * @return false if the host has signed enough for now: then no answer goes out
		 */
		bool SignAnswer(PacketType type, std::vector<uint8_t> &body, const Key *hello,
			const std::string &network, uint64_t now_ms);
		InputMixer mixer;
		PadState last_reported_mix;
		bool host_in_control = true;

		// Who plays in MixMode::LastActive (SetTurnPolicy())
		TurnPolicy turn_policy = TurnPolicy::PickUp;
		bool may_pass = false;
		bool host_takes_turns = true;
		bool skip_absent = true;
		bool guests_system_buttons = true;
		uint32_t turn_ms = 10 * 60 * 1000;
		/** By slot, 0 the host; everybody who is in, whether or not they may play. */
		std::vector<uint8_t> turn_order{0};
		/** HostPicks and Turns: who plays. */
		uint8_t control_holder = 0;
		bool turns_paused = false;
		/** When the current turn ends while the clock runs, and what is left of it while it stands. */
		uint64_t turn_ends_ms = 0;
		uint32_t turn_left_ms = 0;
		/** When the current turn began, and whether its player has pressed anything since. */
		uint64_t turn_started_ms = 0;
		bool turn_picked_up = false;

		StreamInfo stream;
		AudioHeader audio;
		Feedback feedback;
		/** What one guest gets instead of feedback's rumble and player number (MixMode::EachOwn). */
		struct GuestFeedback
		{
			bool rumble = false;
			uint16_t rumble_seq = 0;
			uint8_t rumble_left = 0;
			uint8_t rumble_right = 0;
			bool player_index = false;
			uint16_t player_index_seq = 0;
			uint8_t index = 0;
		};
		std::map<uint8_t, GuestFeedback> guest_feedback; // by slot
		/** What is shared takes guests' mouse and keyboard (SetKeyMouseOn). */
		bool key_mouse_on = false;
		uint32_t state_seq = 1;
		uint64_t fast_state_until_ms = 0;

		/** One picture the guests can get (PictureStep): its parameter sets, frames and key frame requests. */
		struct StepVideo
		{
			std::vector<uint8_t> config;
			uint16_t config_id = 0;
			FrameCache cache;
			uint32_t next_seq = 1;
			uint64_t last_keyframe_request_ms = 0;
			bool keyframe_pending = false;
			bool keyframe_outstanding = false;
		};
		StepVideo steps[kPictureSteps];
		bool offer_smaller = false;
		/** Somebody gets the smaller picture or is about to; since when, and whether a frame of it came since. */
		bool smaller_wanted = false;
		uint64_t smaller_wanted_ms = 0;
		bool smaller_frames = false;
		/** Not 0: the smaller picture cannot be made; asked for again from then on. */
		uint64_t smaller_unavailable_until_ms = 0;
		uint32_t audio_seq = 0;
		uint32_t music_seq = 0;
		/** What the room's music is (SetMusicNow), when that was said, and when it was last sent. */
		MusicNow music_now;
		uint64_t music_now_set_ms = 0;
		uint64_t music_now_sent_ms = 0;
		/** After the music stopped, "none" goes out a few more times until then. */
		uint64_t music_now_quiet_until_ms = 0;
		void SendMusicNow(uint64_t now_ms);
		bool guests_play_music = false;
		/** The guest that runs the viewer queue (0: the host itself), how the queue is for it, and when that was sent. */
		uint8_t queue_manager = 0;
		bool queue_on = false;
		bool queue_allowed = false;
		BlobRef queue_state;
		std::string queue_key;
		uint64_t queue_made_ms = 0;
		uint64_t queue_now_sent_ms = 0;
		void SendQueueNow(uint64_t now_ms);
		BlobRef music_list;
		std::string music_jam;
		/** Whose music plays: a guest's slot, 0 none or the host's own. */
		uint8_t dj_slot = 0;
		/** A guest's music stops (it stopped, left, or the host's starts): "none" goes out. */
		void EndDj(Deferred &d, uint64_t now_ms);
		uint32_t haptics_seq = 0;
		uint32_t voice_seq = 0;
		uint32_t cam_seq = 0;

		BlobStore blobs;
		BlobRef own_avatar;
		/** The host's own look, as everybody sees it (a skin only if its file is the project's). */
		PlayerLook own_look;
		/** The look the others are told of: a skin only once it is checked. */
		PlayerLook ShownLook(const Guest &g) const;
		/** A guest's media as everybody sees it: silenced marked, a blocked webcam as off. */
		uint8_t ShownMedia(const Guest &g) const;

		std::deque<ChatMessage> chat_log;
		uint32_t chat_seq = 0;
		ChatMarks chat_marks;
		/** Who deleted which message (its writer), while it would still be in the log. */
		std::map<uint32_t, uint8_t> chat_deleted_by;
		uint32_t chat_mark_seq = 0;
		/** The host's own emotes: their count, when the last one went; emotes to send once more, when. */
		uint16_t own_emote_id = 0;
		uint64_t own_emote_ms = 0;
		bool own_emote_sent = false;
		std::vector<RepeatedNews> emote_repeats;
		uint16_t own_clip_id = 0;
		BlobStore chat_blobs;
		std::deque<BlobHash> chat_blob_order;
		std::map<BlobHash, uint32_t> chat_blob_from; // picture -> conn_id of the guest that has it
		uint64_t last_chat_resend_ms = 0;
		InputsSnapshot last_inputs;
		uint64_t last_inputs_ms = 0;
		uint64_t last_blob_poll_ms = 0;

		// Joining without a forwarded port. All of it with the mutex, but meet_on and
		// meet_worker, which are set before the network thread starts.
		bool meet_on = false;
		std::unique_ptr<MeetWorker> meet_worker;
		StunResolver stun_resolver;
		StunProbe stun;
		uint64_t meet_id = 0;
		/** Ours at the meeting point (MeetConfig::host_key), from the app, the room before or the first Start(). */
		Secret meet_host_key{};
		uint64_t meet_started_ms = 0;
		bool have_note = false;
		MeetNote last_note;
		uint32_t note_stun_generation = 0;
		uint64_t note_checked_ms = 0;
		/** An address of a guest that is being sent to, so that this host's router lets the guest in. */
		struct Punching
		{
			Address to;
			uint64_t peer_id = 0;
			uint64_t until_ms = 0;
			uint64_t next_ms = 0;
		};
		std::vector<Punching> punches;
		std::map<uint64_t, uint32_t> punched; // guest's id -> the counter of its note that was acted on
		/** Friends seen at the meeting point (an app's note, a browser's offer) and when, until a word of theirs arrives. */
		std::map<uint64_t, uint64_t> waiting_since;
		/** When the last Hello arrived, from anybody (admitted or not: it came through); when on_friend_unreached last fired. */
		uint64_t last_hello_ms = 0;
		uint64_t last_unreached_ms = 0;
		/** The meeting point's totals: what was told of this room (HostMemory has the same from the one before). */
		bool room_counted = false;
		bool had_friend = false;
		std::set<uint64_t> counted_friends;
		static constexpr uint64_t kUnreachedEveryMs = 10 * 60 * 1000;
		static constexpr size_t kMaxWaiting = 32;
		/** Under the lock: a friend seen at the meeting point, from now on waited for. */
		void AwaitFriend(uint64_t peer_id, uint64_t now_ms);
		void TickUnreached(uint64_t now_ms, Deferred &d);
		HostReach reach;
		uint64_t reach_checked_ms = 0;

		// Guests in a web browser. web is set before the network thread starts and
		// lives until it has ended; the rest is with the mutex.
		std::unique_ptr<WebGateway> web;
		std::atomic<bool> web_on{false};
		/** Connections that are closed a moment after the last packet for them went out. */
		std::vector<std::pair<uint64_t, uint64_t>> web_closing; // peer, when
		/** Browsers whose note has been acted on, under this invite: a note stays at the meeting point for a while. */
		std::deque<uint64_t> web_seen;
		/** The answers to browsers as a note: signed, and there all the time, with an invite that names its host. */
		/** Held from reading the answers to handing them on; `mutex` may be taken inside it, never the other way round. */
		std::mutex web_note_mutex;
		void SetWebNote(WebAnswers answers);
		/** The same with a relay, which answers browsers itself. @param text its note, or empty */
		void SetRelayAnswers(const std::string &text);
		/**
		 * The invite has changed since the start. A browser's Hello names no key: from then on it matters which
		 * one its connection was opened with (HandleGateHello()).
		 */
		bool invite_changed = false;

		// The relay (host_relay.cpp). relay_on is set before the network thread starts, and only
		// ever switched off after that (FallBackFromRelay()); the rest is with the mutex.
		std::atomic<bool> relay_on{false};
		bool relay_fell_back = false;
		/** The keys strangers hold (KeyWentToStrangers()). */
		std::set<Secret> stranger_keys;
		/** Without the relay, and strangers hold the key: nothing of this computer's goes out until it has a new one. */
		std::atomic<bool> holds_back{false};
		/** The session goes on without the relay: guests join this computer from now on, or once it has a new key. */
		void FallBackFromRelay(uint64_t now_ms, Deferred &d, const std::string &why);
		/** What FallBackFromRelay() ends with, at once or after the new key: this computer's own addresses, its own gateway. */
		void StartDirect(uint64_t now_ms, Deferred &d);
		struct Trunk
		{
			RelayState state = RelayState::Off;
			/** From its welcome: the most it takes for each guest, in kbit/s; 0: no limit. */
			uint32_t max_kbps = 0;
			std::string error;
			/** The relay's name looked up on a thread of its own: a name server may take seconds. */
			struct Lookup;
			std::shared_ptr<Lookup> lookup;
			std::vector<Address> addresses;
			size_t address_index = 0;
			uint64_t resolved_ms = 0;
			// One attempt at the relay: a nonce, a key pair of its own, and what they give
			HandshakeNonce nonce{};
			Key ephemeral_private{};
			Key ephemeral_public{};
			Key shared{};
			Key hello_key{};
			Key welcome_key{};
			uint8_t refusal = 0;
			uint64_t session = 0;
			RelaySessionKeys keys;
			uint32_t id = 0;
			uint64_t counter = 0;
			ReplayWindow replay;
			uint64_t hello_ms = 0;
			uint64_t attempt_ms = 0;
			uint64_t started_ms = 0;
			uint64_t rx_ms = 0;
			uint64_t keepalive_ms = 0;
			uint32_t keepalive_seq = 0;
			/** Not 0: the first keepalive with the new invite's key. Until it is answered the relay has the old one. */
			uint32_t new_key_seq = 0;
			/** Not 0: wait until then before asking again (it refused, or the name was not found). */
			uint64_t retry_ms = 0;
			bool web = false;
			/** It turns away browsers whose connection was opened with an earlier invite (kTrunkWebByInvite). */
			bool web_by_invite = false;
			bool was_up = false;
			std::string version;
			std::string answers;
		};
		Trunk trunk;
		void StartRelay();
		/** A new attempt at the relay: a new nonce and key pair; what was answered to the old one is ignored. */
		void NewTrunkAttempt(uint64_t now_ms);
		void TickRelay(uint64_t now_ms, Deferred &d);
		/** @return true if the datagram came from the relay's address (whatever it held) */
		bool HandleRelayPacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d);
		void HandleTrunkMessage(const uint8_t *data, size_t size, uint64_t now_ms, Deferred &d);
		bool SendTrunk(const std::vector<uint8_t> &message);
		void SendTrunkKeepalive(uint64_t now_ms);
		void RelayFrame(uint32_t peer, PacketType type, const uint8_t *payload, size_t size);
		void RelayFanout(uint64_t places, PacketType type, const std::vector<uint8_t> &payload);
		void RelayClose(uint32_t peer);
		/** What the meeting point's note says while a relay is used: the relay's addresses. */
		void TickMeetRelay(uint64_t now_ms, Deferred &d);
		void ForwardWebNotes(const std::vector<std::string> &texts);
		Guest *FindByRelayPeer(uint32_t peer);
};

} // namespace coplay

#endif // COPLAY_HOST_H
