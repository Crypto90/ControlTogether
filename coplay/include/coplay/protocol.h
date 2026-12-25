// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_PROTOCOL_H
#define COPLAY_PROTOCOL_H

/*
 * Co-play wire protocol, version 4.
 *
 * One host is connected to the console through Remote Play. Guests connect to
 * the host over UDP, receive the console's video, audio and controller
 * feedback from it, and send their controller state back. The host merges all
 * controller states into the single Remote Play controller.
 *
 * Everybody can also talk to and see each other: each player's microphone
 * (Opus) and webcam (JPEG pictures) go to the host, which passes them on to
 * the other players. Text chat goes the same way, but every message is
 * acknowledged and sent again until it is.
 *
 * Every datagram is:
 *
 *     0        type        (PacketType)
 *     1        version     (kProtocolVersion)
 *     2..5     conn_id     big endian, assigned by the host in Welcome
 *     6..13    counter     big endian, strictly increasing per direction
 *     14..     ChaCha20-Poly1305 ciphertext, followed by the 16 byte tag
 *
 * The 14 header bytes are authenticated as additional data and bytes 2..13
 * are the AEAD nonce. Hello, Welcome and Reject are sealed with keys derived
 * from the invite secret alone and carry 12 random bytes in place of conn_id
 * and counter. Everything else uses per-connection, per-direction keys
 * derived from the invite secret and both handshake nonces.
 *
 * All integers inside payloads are big endian.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "bytes.h"

namespace coplay {

constexpr uint8_t kProtocolVersion = 5;
/** The longest Twitch login a guest may announce (see MediaFlags). */
constexpr size_t kMaxTwitchLogin = 25;
/** A Twitch login: 3 to kMaxTwitchLogin of a-z, 0-9 and _. */
bool ValidTwitchLogin(const std::string &login);
constexpr uint16_t kDefaultPort = 9410;

constexpr size_t kHeaderSize = 14;
constexpr size_t kTagSize = 16;
constexpr size_t kNonceSize = 12;
constexpr size_t kHandshakeNonceSize = 16;

/** Largest datagram ever sent. Fits the IPv6 minimum MTU (1280 - 40 - 8). */
constexpr size_t kMaxDatagram = 1232;
/** Video payload bytes per fragment; every fragment but the last is exactly this long. */
constexpr size_t kVideoFragmentSize = 1160;
constexpr size_t kVideoFragmentHeaderSize = 18;
/** Upper bound for a single encoded video frame. */
constexpr size_t kMaxVideoFrameSize = 2 * 1024 * 1024;
constexpr size_t kMaxPayload = kMaxDatagram - kHeaderSize - kTagSize;

constexpr size_t kMaxNameLength = 32;
/**
 * Guests in one room at most, and the highest place one can have. Apps before larger rooms
 * read no more than kMaxGuestsOlderApps (they turn away a state with more players and a place
 * above it); a guest whose Hello says kAbilityBigRooms reads up to kMaxGuests. A host lets a
 * room grow beyond kMaxGuestsOlderApps only while every guest in it can read that.
 */
constexpr size_t kMaxGuests = 16;
constexpr size_t kMaxGuestsOlderApps = 8;
/**
 * A room's size counts the host: 16 people at most with a relay, 8 without one and while an
 * app before larger rooms is in. So a host lets in one guest fewer, kRoomGuests and
 * kRoomGuestsDirect. What an app reads (kMaxGuests, kMaxGuestsOlderApps) stays larger, for the
 * rooms of hosts up to 0.8.0, which let in 16 and 8 guests.
 */
constexpr size_t kRoomSize = 16;
constexpr size_t kRoomSizeDirect = 8;
constexpr size_t kRoomGuests = kRoomSize - 1;
constexpr size_t kRoomGuestsDirect = kRoomSizeDirect - 1;
static_assert(kRoomGuests <= kMaxGuests && kRoomGuestsDirect <= kMaxGuestsOlderApps,
	"a room must fit what apps read");

/** Upper bound for one Opus frame of a player's microphone. */
constexpr size_t kMaxVoiceFrameSize = 1000;
/** Webcam picture bytes per fragment; every fragment but the last is exactly this long. */
constexpr size_t kCamFragmentSize = 1150;
constexpr size_t kCamFragmentHeaderSize = 12;
/** Upper bound for a single webcam picture. */
constexpr size_t kMaxCamFrameSize = 256 * 1024;

enum class PacketType : uint8_t
{
	Hello = 0x01,           // guest -> host
	Welcome = 0x02,         // host -> guest
	Reject = 0x03,          // host -> guest
	/**
	 * host -> an address a guest left at the meeting point. Sealed like Welcome; holds
	 * the 8 bytes of that guest's id. Sending it opens the host's router for the guest,
	 * and it shows the guest which address the host's packets come from. Versions that
	 * do not know it ignore it.
	 */
	Punch = 0x04,
	/** Never a datagram: the type in the header of a note left at the meeting point (meet.h). */
	MeetNote = 0x05,
	/**
	 * host -> guest, sealed like Welcome, holds the guest's nonce: the Hello arrived, and
	 * the host has to let this guest in first (JoinPolicy::Ask). The guest keeps sending
	 * its Hello and waits longer. Versions that do not know it ignore it.
	 */
	Waiting = 0x06,

	Input = 0x10,           // guest -> host
	Ping = 0x11,            // guest -> host
	Pong = 0x12,            // host -> guest
	VoiceUp = 0x13,         // guest -> host
	CamUp = 0x14,           // guest -> host
	ChatUp = 0x15,          // guest -> host, answered with ChatUpAck
	ChatAck = 0x16,         // guest -> host
	/** guest -> host: mouse and keyboard for a game on the host's computer (KeyMouseState). */
	KeyMouse = 0x17,
	/** guest -> host, empty: wake the sleeping console (kParticipantMayWake, StreamInfo::console_asleep). */
	WakeUp = 0x18,
	/** guest -> host: the chat is read up to a message (u32 seq, the host's numbering). */
	ChatSeen = 0x19,
	/** guest -> host: a reaction given or taken back (ChatReaction); sent again until a ChatMark shows it. */
	ChatReactUp = 0x1A,
	/** guest -> host: a ChatMark has arrived (u32 its mark number). */
	ChatMarkAck = 0x1B,
	/** guest -> host: delete an own message for everybody (u32 seq); sent again until a ChatMark shows it. */
	ChatDeleteUp = 0x1C,
	/**
	 * guest -> host: the player in control hands it on (ControlRequest). Sent a few times;
	 * the host acts on each number once. Versions that do not know it ignore it.
	 */
	ControlUp = 0x1D,
	/**
	 * guest -> host: which picture this guest wants (PictureRequest). Sent when it changes and
	 * again until a Picture shows it. Hosts that do not know it ignore it: the guest gets the
	 * original picture, as everybody did before there was a choice.
	 */
	PictureUp = 0x1E,
	/**
	 * guest -> host, from 0.9.7: switch the game computer to Game Mode or Desktop Mode (u8, a
	 * GcMode of gamecomputer.h). Only where StreamInfo::gc_mode_for_guests says guests may; hosts
	 * that do not know it ignore it.
	 */
	ModeSwitchUp = 0x1F,

	Video = 0x20,           // host -> guest
	Audio = 0x21,           // host -> guest
	Haptics = 0x22,         // host -> guest
	State = 0x23,           // host -> guest
	VideoConfig = 0x24,     // host -> guest
	Inputs = 0x25,          // host -> guest
	Voice = 0x26,           // host -> guest
	Cam = 0x27,             // host -> guest
	Chat = 0x28,            // host -> guest, answered with ChatAck
	ChatUpAck = 0x29,       // host -> guest
	/** host -> guest, answered with ChatMarkAck: how far somebody has read, a reaction, a message deleted (ChatMark). */
	ChatMark = 0x2A,
	/**
	 * host -> guest, only to guests that sent PictureUp: which picture it gets, and why
	 * (PictureState). Sent when that changes and every few seconds.
	 */
	Picture = 0x2B,
	/**
	 * host -> guest, only to guests with kAbilityVideoParity that lose some of the picture on the
	 * way (their Ping says how much): the XOR of a group of a frame's fragments (VideoParity), so
	 * that one fragment of the group that got lost is made again without asking for it, which
	 * from far away costs a whole round trip.
	 */
	VideoParity = 0x2C,
	/**
	 * host -> guest, only to guests that ask for it (kWantMusic): the room's music, a program
	 * on the host's computer it shares (kMediaMusic). u32 sequence, then one Opus frame:
	 * stereo, 48 kHz. Apps, pages and relays that do not know it pass it on or ignore it.
	 */
	Music = 0x2D,
	/**
	 * host -> guest, from 0.9.8: what the room's music is now (MusicNow): every two seconds while
	 * music plays and at each change, to every guest. Its cover comes as a blob. Apps, pages and
	 * relays that do not know it pass it on or ignore it.
	 */
	MusicNow = 0x2E,
	/**
	 * host -> guest, from 1.0.0, only while the host lets its friends control its computer: is
	 * this guest one of its friends? (friends::MakeFriendAsk, docs/friends-protocol.md "Friends in
	 * a session"). Sent every two seconds until the guest proves it. It names the host only to
	 * whoever knows its friends fingerprint already. Apps, pages and relays that do not know it
	 * pass it on or ignore it.
	 */
	FriendAsk = 0x2F,

	Nack = 0x30,            // guest -> host
	KeyframeRequest = 0x31, // guest -> host
	/**
	 * guest -> host, from 0.9.8: a guest presses a control of the room's music (MusicControl),
	 * where the host lets guests (MusicNow::guests_control). Older hosts ignore it.
	 */
	MusicControlUp = 0x32,
	/**
	 * guest -> host, from 0.9.8, where the host lets guests play music to the room
	 * (MusicNow::guests_play): u32 sequence, then one Opus frame of the guest's music, as Music.
	 * The host passes the last one who started on to everybody else. Older hosts ignore it.
	 */
	MusicUp = 0x33,
	/** guest -> host, from 0.9.8: what the guest's music is (MusicNow); kMusicNone when it stops. */
	MusicNowUp = 0x34,
	/**
	 * guest -> host, from 1.0.0: a friend's answer to FriendAsk (friends::AnswerFriendAsk), sealed
	 * so that only the host reads who it is. Only a guest that has the host on its friends list
	 * sends it. Older hosts ignore it.
	 */
	FriendProof = 0x35,
	/**
	 * guest -> host, from 1.0.1: how the picture arrives and plays at this guest (StatsReport), once a
	 * second while it gets the picture, for the host's statistics of its guests. Only guests whose
	 * Hello says kAbilityStats send it. Older hosts ignore it, relays pass it on.
	 */
	StatsUp = 0x36,
	/**
	 * guest -> host, from 1.3.0: an emote (EmoteUp): a reaction that plays at the player's name and
	 * over everybody's picture. Sent twice, a moment apart; the host acts on each `id` once, at most
	 * one a second for each player (kEmoteGapMs), and only from a pack the guest owns. Older hosts
	 * ignore it.
	 */
	EmoteUp = 0x37,
	/**
	 * host -> guest, from 1.3.0: somebody's emote, the host's own too (Emote), to everybody. Sent
	 * twice, a moment apart; a guest plays each (slot, id) once. Apps, pages and relays that do not
	 * know it pass it on or ignore it, and an emote of a pack an app does not know is not shown.
	 */
	Emote = 0x38,
	/**
	 * guest -> host, from 1.4.0: this player saved a clip of the last seconds (ClipNews without its slot),
	 * for the note everybody reads. Sent twice, a moment apart; the host acts on each `id` once. Nothing of
	 * the clip goes anywhere: it is on the player's own device. Older hosts ignore it.
	 */
	ClipUp = 0x39,
	/** host -> guest, from 1.4.0: somebody saved a clip, the host itself too (ClipNews), to everybody. Like Emote. */
	Clip = 0x3a,
	/**
	 * host -> the guest that runs the viewer queue (SessionState::queue_manager), from 1.4.2: how the queue
	 * is now (QueueNow), every second while that guest runs it and at each change. Older guests are never
	 * made to run it, and ignore it.
	 */
	QueueNow = 0x3b,
	/**
	 * guest -> host, from 1.4.2: the guest that runs the viewer queue presses something, or proves a viewer's
	 * "!join CODE" from its own Twitch chat (QueueControl). Sent a few times; the host acts on each `seq`
	 * once, and only from the guest it lets run the queue. Older hosts ignore it.
	 */
	QueueControlUp = 0x3c,
	/**
	 * host -> guest, from 1.4.6: the host made a new invite, and this is its key (NewKey), for a guest who
	 * is in: with it, it comes back when its connection breaks. Sent again until NewKeyAck says it is here.
	 * Not to guests of the viewer queue. Older guests ignore it: they stay in, and need the new invite once
	 * their connection breaks. Relays pass it on.
	 */
	NewKey = 0x3d,
	/** guest -> host, from 1.4.6: the new key is here (u32, NewKey::number). Only to a host that sent one. */
	NewKeyAck = 0x3e,

	Bye = 0x40,             // both directions
	BlobRequest = 0x41,     // both directions
	BlobChunk = 0x42,       // both directions
};

enum class RejectReason : uint8_t
{
	Full = 1,
	Version = 2,
	/** The host did not let this player in, or removed and blocked it. */
	Refused = 3,
	/** The host has closed the session to newcomers. */
	Locked = 4,
};

enum class ByeReason : uint8_t
{
	Quit = 0,     // the sender left on purpose
	Kicked = 1,   // host removed the guest
	HostEnded = 2, // the host's console session ended
	/** The host lost its console and is getting it back: keep trying to join again. */
	Reconnecting = 3,
	/**
	 * A guest left and asks the host to put the console to sleep. Only a guest whose
	 * entry in the session state has kParticipantMaySleep sends it (from 0.8.1 the host gives
	 * it only to the last guest in the room), and only a host that gave that flag acts on it;
	 * to every other host it is a guest that left.
	 */
	Sleep = 4,
	/**
	 * From 1.4.1: a guest from the streamer's viewer queue whose turn is over (docs/viewer-queue.md).
	 * Older guests read it as HostEnded.
	 */
	TurnOver = 5
};

/**
 * Charge of a player's controller: 0..100 percent, or one of these.
 */
constexpr uint8_t kBatteryUnknown = 0xff; // no controller, or it does not say
constexpr uint8_t kBatteryWired = 0xfe;   // on a cable

/** Streams a guest asks the host to send. Controller feedback is always sent. */
enum WantFlags : uint8_t
{
	kWantVideo = 1 << 0,
	kWantAudio = 1 << 1,
	kWantHaptics = 1 << 2,
	/** What every player is pressing right now, for a stream overlay. */
	kWantInputs = 1 << 3,
	/** The other players' microphones. */
	kWantVoice = 1 << 4,
	/** The other players' webcams. */
	kWantCams = 1 << 5,
	/** The room's music (PacketType::Music). Hosts that do not know it leave it out. */
	kWantMusic = 1 << 6,
	kWantAll = kWantVideo | kWantAudio | kWantHaptics,
	kWantMask = kWantAll | kWantInputs | kWantVoice | kWantCams | kWantMusic
};

/** What a player contributes to the conversation. */
enum MediaFlags : uint8_t
{
	kMediaVoice = 1 << 0,    // takes part in the voice chat (has a microphone open)
	kMediaMuted = 1 << 1,    // ... but has muted it
	kMediaCamera = 1 << 2,   // webcam is on
	/** Set by the host only: this player's microphone is not passed on to the others. */
	kMediaSilenced = 1 << 3,
	/**
	 * This player streams the session live (to Twitch, say) right now. Everybody sees it
	 * next to the name. Versions that do not know it ignore it, and hosts that do not
	 * know it leave it out of the session state.
	 */
	kMediaLive = 1 << 4,
	/**
	 * This player asks to be left out of everybody else's live streams: their voice,
	 * webcam and name do not go into them. Ignored like kMediaLive.
	 */
	kMediaNoStreams = 1 << 5,
	/**
	 * The host's own: it shares music with the room (PacketType::Music), the sound of a
	 * program on its computer. Guests show their music volume while it is set.
	 */
	kMediaMusic = 1 << 6,
	/**
	 * The host's own: its music may go into the players' live streams too. Without it, a
	 * player's live stream leaves the music out (most music may not be streamed).
	 */
	kMediaMusicInStreams = 1 << 7,
	// A guest that is live on Twitch and wants it shown in the public room list adds its
	// channel's login (Str8, a-z0-9_, at most kMaxTwitchLogin) after the battery in its
	// Ping. Hosts that do not know it never read that far.
	/** What a player may say about itself. */
	kMediaOwnMask = kMediaVoice | kMediaMuted | kMediaCamera | kMediaLive | kMediaNoStreams | kMediaMusic
		| kMediaMusicInStreams
};

/**
 * A player's picture is identified by the first bytes of its SHA-256 and
 * fetched in chunks by whoever does not have it yet.
 */
constexpr size_t kBlobHashSize = 8;
constexpr size_t kBlobChunkSize = 1024;
constexpr size_t kMaxAvatarSize = 48 * 1024;
using BlobHash = std::array<uint8_t, kBlobHashSize>;

struct BlobRef
{
	BlobHash hash{};
	uint16_t size = 0; // 0 = none

	bool Valid() const { return size != 0; }
	bool operator==(const BlobRef &o) const { return size == o.size && hash == o.hash; }
	bool operator!=(const BlobRef &o) const { return !(*this == o); }
};

/*
 * Text chat. Limits are bytes of UTF-8; longer text is cut at a character
 * boundary by the sender.
 */
constexpr size_t kMaxChatText = 400;
constexpr size_t kMaxChatUrl = 256;
constexpr size_t kMaxChatSite = 48;
constexpr size_t kMaxChatTitle = 100;
constexpr size_t kMaxChatDescription = 160;
/** The picture of a link preview travels like a player's picture, see BlobRef. */
constexpr size_t kMaxChatImageSize = kMaxAvatarSize;
/** Messages a player who joins gets from before. */
constexpr size_t kChatHistorySize = 30;

enum ChatFlags : uint8_t
{
	/** Written before the receiver joined. */
	kChatHistory = 1 << 0
};

/** A preview of the first link in a message, made by the sender. */
struct ChatEmbed
{
	std::string url;
	std::string site;
	std::string title;
	std::string description;
	BlobRef image;

	bool Valid() const { return !url.empty(); }
};

struct ChatMessage
{
	/** Chat: the host's numbering. ChatUp: the sender's own. */
	uint32_t seq = 0;
	/** Chat: the number the writer gave it in its ChatUp (0 for the host's own), so it knows its message. */
	uint32_t up_id = 0;
	/** Chat: who wrote it. */
	uint8_t slot = 0;
	uint8_t flags = 0; // ChatFlags
	/** Chat: when the host got it, milliseconds since 1970 by the host's clock. */
	uint64_t time_ms = 0;
	/** Chat: the writer's name at the time, which stays when they have left. */
	std::string name;
	std::string text;
	ChatEmbed embed;
	/**
	 * The message this one answers, by the host's numbering (0: none). At the end of Chat and
	 * ChatUp, after the embed: versions that do not know it read the packets as before.
	 */
	uint32_t reply = 0;
};

/*
 * Read marks and reactions in the chat. Versions that do not know them ignore their packets: the
 * chat works as before, without them.
 */
/** One reaction: an emoji, at most this many bytes of UTF-8 (with its modifiers). */
constexpr size_t kMaxReactionSize = 16;
/** Different reactions one player gives one message. */
constexpr size_t kMaxReactionsPerPlayer = 3;
/** Different reactions on one message. */
constexpr size_t kMaxReactionKinds = 12;

/** A reaction a guest gives or takes back (ChatReactUp). */
struct ChatReaction
{
	uint32_t seq = 0; // the message, by the host's numbering
	bool on = true;
	std::string emoji;
};

enum class ChatMarkKind : uint8_t
{
	/** How far a player has read: seq (0 when they left). */
	Read = 1,
	/** A reaction a player gave (on) or took back. */
	Reaction = 2,
	/** A message its writer (slot) deleted for everybody: seq. */
	Deleted = 3
};

/** What the host tells everybody about read marks, reactions and deleted messages, one change at a time. */
struct ChatMark
{
	uint32_t mark = 0; // the host's number of this mark; the guest acknowledges it
	ChatMarkKind kind = ChatMarkKind::Read;
	uint8_t slot = 0;
	uint32_t seq = 0;
	bool on = true;
	std::string emoji; // Reaction only
};

/** Who read how far and who reacted how, as the app shows it. */
struct ChatMarks
{
	std::map<uint8_t, uint32_t> read; // slot -> read up to this message
	std::map<uint32_t, std::map<std::string, std::vector<uint8_t>>> reactions; // message -> emoji -> slots
	std::set<uint32_t> deleted; // messages their writers deleted for everybody
};

/**
 * Whether text is one emoji: 1 to kMaxReactionSize bytes of UTF-8 made of emoji code points and
 * what joins them (no letters of any script, spaces or controls; digits, # and * only as keycaps).
 */
bool ValidReaction(const std::string &emoji);
void WriteChatReaction(ByteWriter &w, const ChatReaction &r);
bool ReadChatReaction(ByteReader &r, ChatReaction &out);
void WriteChatMark(ByteWriter &w, const ChatMark &m);
bool ReadChatMark(ByteReader &r, ChatMark &m);
/** Applies a mark to what a session knows; false if it changes nothing. */
bool ApplyChatMark(ChatMarks &marks, const ChatMark &m);

/** At most max bytes of s, never ending in the middle of a UTF-8 character. */
std::string TruncateUtf8(const std::string &s, size_t max);
/**
 * A player's name as it may be shown anywhere: no control characters, and ‹ and › for < and >, so that no app
 * and no page finds a tag in it. At most kMaxNameLength bytes.
 */
std::string PlainName(const std::string &name);

void WriteChatMessage(ByteWriter &w, const ChatMessage &m);
bool ReadChatMessage(ByteReader &r, ChatMessage &m);

enum class ControllerKind : uint8_t
{
	None = 0,
	DualSense = 1,
	Xbox = 2,
	Other = 3,
	DualShock4 = 4
};

/** Maps a byte from the wire to a known kind. */
inline ControllerKind ControllerKindFromWire(uint8_t v)
{
	return v > static_cast<uint8_t>(ControllerKind::DualShock4) ? ControllerKind::Other : static_cast<ControllerKind>(v);
}

/** Same values as ChiakiCodec. */
enum class VideoCodec : uint8_t
{
	H264 = 0,
	H265 = 1,
	H265Hdr = 2,
	/**
	 * From 1.0.0, only between a game computer and its app (GcWelcome::codec): a guest never
	 * gets AV1, StreamInfo and PictureState refuse it (co-play's guests decode H.264 and H.265).
	 */
	Av1 = 3,
	Av1Hdr = 4
};

/* Same bit values as ChiakiControllerButton. */
enum PadButton : uint32_t
{
	kButtonCross = 1u << 0,
	kButtonCircle = 1u << 1,
	kButtonSquare = 1u << 2,
	kButtonTriangle = 1u << 3,
	kButtonDpadLeft = 1u << 4,
	kButtonDpadRight = 1u << 5,
	kButtonDpadUp = 1u << 6,
	kButtonDpadDown = 1u << 7,
	kButtonL1 = 1u << 8,
	kButtonR1 = 1u << 9,
	kButtonL3 = 1u << 10,
	kButtonR3 = 1u << 11,
	kButtonOptions = 1u << 12,
	kButtonShare = 1u << 13,
	kButtonTouchpad = 1u << 14,
	kButtonPs = 1u << 15
};

struct PadTouch
{
	uint16_t x = 0;
	uint16_t y = 0;
	int8_t id = -1; // -1 = not touching

	bool operator==(const PadTouch &o) const { return x == o.x && y == o.y && id == o.id; }
};

/** A controller state. Mirrors ChiakiControllerState. */
struct PadState
{
	uint32_t buttons = 0;
	uint8_t l2 = 0;
	uint8_t r2 = 0;
	int16_t left_x = 0;
	int16_t left_y = 0;
	int16_t right_x = 0;
	int16_t right_y = 0;
	uint8_t touch_id_next = 0;
	PadTouch touches[2];
	float gyro[3] = { 0.0f, 0.0f, 0.0f };
	float accel[3] = { 0.0f, 1.0f, 0.0f };
	float orient[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

	bool operator==(const PadState &o) const;
	bool operator!=(const PadState &o) const { return !(*this == o); }
	/** True if gyro or accel differ from the resting defaults. */
	bool HasMotion() const;
};

void WritePadState(ByteWriter &w, const PadState &s);
bool ReadPadState(ByteReader &r, PadState &s);

/** Mouse buttons in KeyMouseState::buttons. */
enum MouseButton : uint8_t
{
	kMouseLeft = 1 << 0,
	kMouseRight = 1 << 1,
	kMouseMiddle = 1 << 2,
	kMouseBack = 1 << 3,
	kMouseForward = 1 << 4,
};

/**
 * A guest's mouse and keyboard. Movement and the wheel are running totals, so that a lost
 * packet loses nothing and a repeated one adds nothing; the host moves by the difference.
 */
struct KeyMouseState
{
	uint8_t buttons = 0; // MouseButton
	int32_t move_x = 0;
	int32_t move_y = 0;
	/** In steps of 1/120 of a notch, as Windows counts; up and right are positive. */
	int32_t wheel_y = 0;
	int32_t wheel_x = 0;
	/** The keys held down, as USB HID usages (keyboard page), at most kMaxKeys. */
	std::vector<uint8_t> keys;
	static constexpr size_t kMaxKeys = 16;
	/**
	 * Remote desktop (from 0.9.8, where the host lets this guest control its computer,
	 * SessionState::desktop): the pointer is where it is over the shared picture, 0..65535 each way
	 * from the top left. Last on the wire: older hosts never read it.
	 */
	bool absolute = false;
	uint16_t x = 0;
	uint16_t y = 0;
};

void WriteKeyMouseState(ByteWriter &w, const KeyMouseState &s);
bool ReadKeyMouseState(ByteReader &r, KeyMouseState &s);

struct AudioHeader
{
	bool valid = false;
	uint8_t channels = 0;
	uint8_t bits = 0;
	uint32_t rate = 0;
	uint32_t frame_size = 0;
	uint32_t unknown = 0;

	bool operator==(const AudioHeader &o) const
	{
		return valid == o.valid && channels == o.channels && bits == o.bits && rate == o.rate
			&& frame_size == o.frame_size && unknown == o.unknown;
	}
};

/** Where the game the guests see runs. */
enum class GameSource : uint8_t
{
	Console = 0,  // a PS4 or PS5 (StreamInfo::ps5 says which)
	Computer = 1, // the host's own computer: a window or a screen of it
	XboxApp = 2   // the Xbox app on the host's computer, with Remote Play or cloud gaming
};

struct StreamInfo
{
	VideoCodec codec = VideoCodec::H264;
	uint16_t width = 0;
	uint16_t height = 0;
	uint8_t fps = 0;
	bool ps5 = true;
	bool dualsense = false; // the console session has DualSense features enabled
	GameSource source = GameSource::Console;
	/** The console sleeps and the room stays: no picture until somebody wakes it. */
	bool console_asleep = false;
	/**
	 * From 0.9.7, a game computer as the game (SteamOS): it switches between Game Mode and Desktop
	 * Mode (a GcSwitching of gamecomputer.h: 1 to the desktop, 2 to Game Mode, 3 its desktop asks
	 * on its own screen what to share), the room stays and the picture comes back. And where the
	 * host lets guests switch it: the mode it is in (a GcMode: 1 Game Mode, 2 Desktop Mode), else 0.
	 * Both in the flags' last three bits (WriteStreamInfo): older apps do not read them.
	 */
	uint8_t gc_switching = 0;
	uint8_t gc_mode_for_guests = 0;

	/**
	 * Nobody shares a game: the players only talk, see each other and write ("Just talk").
	 * Said without a new kind of source, which older apps would not read: this computer as the
	 * source, with no picture size.
	 */
	bool TalkOnly() const { return source == GameSource::Computer && width == 0 && height == 0; }

	bool operator==(const StreamInfo &o) const
	{
		return codec == o.codec && width == o.width && height == o.height && fps == o.fps && ps5 == o.ps5
			&& dualsense == o.dualsense && source == o.source && console_asleep == o.console_asleep
			&& gc_switching == o.gc_switching && gc_mode_for_guests == o.gc_mode_for_guests;
	}
};

/**
 * Controller feedback coming from the console. Each group has a sequence
 * number that changes whenever the console sends a new value, so a receiver
 * applies a group only when its number differs from the last one it applied.
 * A sequence number of 0 means the console has not sent that group yet.
 */
struct Feedback
{
	uint16_t rumble_seq = 0;
	uint8_t rumble_left = 0;
	uint8_t rumble_right = 0;

	uint16_t trigger_seq = 0;
	uint8_t trigger_type_left = 0;
	uint8_t trigger_type_right = 0;
	std::array<uint8_t, 10> trigger_left{};
	std::array<uint8_t, 10> trigger_right{};

	uint16_t led_seq = 0;
	std::array<uint8_t, 3> led{};

	uint16_t player_index_seq = 0;
	uint8_t player_index = 0;

	uint16_t haptic_intensity_seq = 0;
	uint8_t haptic_intensity = 0;

	uint16_t trigger_intensity_seq = 0;
	uint8_t trigger_intensity = 0;

	uint16_t motion_reset_seq = 0;
};

enum ParticipantFlags : uint8_t
{
	kParticipantHost = 1 << 0,
	kParticipantCanControl = 1 << 1,
	kParticipantInControl = 1 << 2, // currently contributes input to the console
	/** May put the console to sleep when leaving (ByeReason::Sleep). The host always may. */
	kParticipantMaySleep = 1 << 3,
	/** The host lets this player use mouse and keyboard in the shared game (a game on its computer). */
	kParticipantKeyMouse = 1 << 4,
	/** The room stays while the console sleeps, and this player may wake it (PacketType::WakeUp). */
	kParticipantMayWake = 1 << 5,
	/** Joined from a web browser, without the app: everybody shows it on that player ("WEB"). */
	kParticipantWeb = 1 << 6,
	/** Supports the project: the host has checked the player's supporter key (supporter.h). A heart. */
	kParticipantSupporter = 1 << 7
};

/**
 * What a player's controller looks like to everybody (docs/controller-skins.md): one of the free
 * colours by its name, or a skin of the project's, which travels like a picture (skin.h).
 */
enum class LookKind : uint8_t
{
	None = 0,
	Colour = 1,
	Skin = 2,
	/**
	 * From 0.9.8: a free colour for each controller, the PS5's (`colour`) and the PS4's and the Xbox's
	 * of their own (`colour_ds4`, `colour_xb`; "" for the nearest of the PS5 one). Only sent when one
	 * of those is chosen: otherwise it goes as Colour, which every version reads. Older versions skip
	 * it (no colour).
	 */
	Colours = 3,
};

/** The longest name of a free colour ("PS5 (cosmic red)"). */
constexpr size_t kMaxLookColour = 32;

struct PlayerLook
{
	LookKind kind = LookKind::None;
	/** Colour, Colours: the free colour's name (the PS5 controller's), printable ASCII. */
	std::string colour;
	/** Colours: the PS4's and the Xbox controller's own colour ("PS4 (white)", "Xbox (blue)"); "" for the nearest of `colour`. */
	std::string colour_ds4;
	std::string colour_xb;
	/** Skin: the signed skin file. */
	BlobRef skin;

	bool operator==(const PlayerLook &o) const
	{
		return kind == o.kind && colour == o.colour && colour_ds4 == o.colour_ds4 && colour_xb == o.colour_xb && skin == o.skin;
	}
	bool operator!=(const PlayerLook &o) const { return !(*this == o); }
};

/** A free colour's name as a look carries it: printable ASCII, at most kMaxLookColour; empty if not. */
std::string CleanLookColour(const std::string &name);

/**
 * One look on the wire: kind, length, then the kind's bytes (the colour's name, or the skin's
 * BlobRef). A kind this version does not know is skipped by its length and read as none.
 */
void WriteLook(ByteWriter &w, const PlayerLook &look);
bool ReadLook(ByteReader &r, PlayerLook &look);

struct Participant
{
	uint8_t slot = 0; // 0 = host, guests start at 1
	uint8_t flags = 0;
	std::string name;
	BlobRef avatar;
	ControllerKind controller = ControllerKind::None;
	uint8_t media = 0; // MediaFlags
	uint8_t battery = kBatteryUnknown;
	/** MixMode::EachOwn: the player the game sees (1 the host, 2.. the guests); 0 if none (watching). */
	uint8_t player = 0;
	/**
	 * How their controller looks. Sent after the control state, for players with a look: older
	 * versions do not read it and draw everybody in their own one colour. A skin only once the
	 * host has it completely and has checked that it is the project's.
	 */
	PlayerLook look;
	/**
	 * From 1.3.0: what the player wears that everybody sees, each "kind:id" (Wear): their nameplate
	 * ("plate:<id>") and their entrance ("entrance:<id>"). Only what the host has checked; sent after
	 * whether one controls the host's computer, for players who wear something. Older versions do not
	 * read it.
	 */
	std::vector<std::string> wears;
};

/** Buttons, triggers and sticks of one player, without touch and motion. */
struct PlayerInput
{
	uint8_t slot = 0;
	uint32_t buttons = 0;
	uint8_t l2 = 0;
	uint8_t r2 = 0;
	int16_t left_x = 0;
	int16_t left_y = 0;
	int16_t right_x = 0;
	int16_t right_y = 0;

	bool operator==(const PlayerInput &o) const
	{
		return slot == o.slot && buttons == o.buttons && l2 == o.l2 && r2 == o.r2 && left_x == o.left_x
			&& left_y == o.left_y && right_x == o.right_x && right_y == o.right_y;
	}
};

PlayerInput ToPlayerInput(uint8_t slot, const PadState &state);

/** What everybody is pressing, and what the console gets out of it. */
struct InputsSnapshot
{
	uint32_t seq = 0;
	std::vector<PlayerInput> players;
	PlayerInput combined;

	bool SameInputs(const InputsSnapshot &o) const { return players == o.players && combined == o.combined; }
};

void WriteInputs(ByteWriter &w, const InputsSnapshot &s);
bool ReadInputs(ByteReader &r, InputsSnapshot &s);

struct BlobChunkHeader
{
	BlobHash hash{};
	uint16_t index = 0;
	uint16_t count = 0;
	uint32_t total_size = 0;
};

inline uint32_t BlobChunkCount(size_t size)
{
	return size == 0 ? 0 : static_cast<uint32_t>((size + kBlobChunkSize - 1) / kBlobChunkSize);
}

/** How the host combines everyone's controllers. */
enum class MixMode : uint8_t
{
	Together = 0,   // everyone controls at the same time
	LastActive = 1, // one player at a time, control passes to whoever plays while the others rest
	HostOnly = 2,   // guests watch
	/**
	 * Every player on a controller of their own: the host is player 1, the guests 2, 3, 4.
	 * Only for a game on the host's computer (GameSource::Computer), which takes several
	 * controllers; a console takes one.
	 */
	EachOwn = 3
};

/** No player: nobody in control, nobody next. */
constexpr uint8_t kNoSlot = 0xff;

/** Who plays in MixMode::LastActive (one at a time). */
enum class TurnPolicy : uint8_t
{
	/** Whoever picks up while the player in control rests (as before there was a choice). */
	PickUp = 0,
	/** The host says who plays; with kControlMayPass that player may hand it on. */
	HostPicks = 1,
	/** Everybody in turn (ControlState::order), each for turn_ms, or until they pass it on. */
	Turns = 2,
};

enum ControlFlags : uint8_t
{
	/** HostPicks: the player in control may hand it to somebody else, or back to the host. */
	kControlMayPass = 1 << 0,
	/** Turns: the clock stands still. */
	kControlPaused = 1 << 1,
	/** The guests' PS and Share (Create) buttons do not reach the console. */
	kControlNoSystemButtons = 1 << 2,
	/** Turns: who does not pick up within kTurnPickUpMs of their turn is skipped. */
	kControlSkipAbsent = 1 << 3,
};

/** Turns: how long a player has to pick up before their turn passes on (kControlSkipAbsent). */
constexpr uint32_t kTurnPickUpMs = 60000;
/** Turns: the next player is told this long before their turn. */
constexpr uint32_t kTurnNoticeMs = 30000;
/** The longest turn a host may set, and how far it may be extended. */
constexpr uint32_t kMaxTurnMs = 4 * 60 * 60 * 1000;

/**
 * Who plays and how control moves on. Sent after the participants of the session state:
 * older versions do not read it and only see who is in control (kParticipantInControl).
 */
struct ControlState
{
	TurnPolicy policy = TurnPolicy::PickUp;
	uint8_t flags = 0; // ControlFlags
	/** HostPicks and Turns: who plays (0 the host); kNoSlot if the mode is another. */
	uint8_t holder = kNoSlot;
	/** Turns: whose turn comes next; kNoSlot if nobody else can play. */
	uint8_t next = kNoSlot;
	/** Turns: how long a turn is; 0: until it is passed on. */
	uint32_t turn_ms = 0;
	/** Turns with a clock: what is left of the current turn as this is sent. */
	uint32_t left_ms = 0;
	/** Turns: the order, by slot. */
	std::vector<uint8_t> order;

	bool operator==(const ControlState &o) const
	{
		return policy == o.policy && flags == o.flags && holder == o.holder && next == o.next && turn_ms == o.turn_ms
			&& left_ms == o.left_ms && order == o.order;
	}
	bool operator!=(const ControlState &o) const { return !(*this == o); }
};

/** What a guest asks for with PacketType::ControlUp. */
enum class ControlAction : uint8_t
{
	/** HostPicks with kControlMayPass: hand control to `slot` (0: back to the host). */
	PassTo = 1,
	/** Turns: end the own turn now; the next player's begins. */
	EndTurn = 2,
};

struct ControlRequest
{
	/** Counts up with every request of this guest; the host acts on each number once. */
	uint16_t seq = 0;
	ControlAction action = ControlAction::PassTo;
	uint8_t slot = 0;
};

void WriteControlRequest(ByteWriter &w, const ControlRequest &c);
bool ReadControlRequest(ByteReader &r, ControlRequest &c);

/** Snapshot the host sends to each guest on change and periodically. */
struct SessionState
{
	uint32_t state_seq = 0;
	StreamInfo stream;
	AudioHeader audio;
	uint16_t video_config_id = 0; // 0 = none yet
	Feedback feedback;
	MixMode mix_mode = MixMode::Together;
	uint8_t your_slot = 0;
	std::vector<Participant> participants;
	/** Sent by hosts that know it (has_control); before that, whoever picks up plays. */
	bool has_control = false;
	ControlState control;
	/** The participants' looks (Participant::look) came, read after the control state. */
	bool has_looks = false;
	/**
	 * From 0.9.8: the host lets this guest control its computer (remote desktop, KeyMouseState::absolute).
	 * After the looks: older guests never read it.
	 */
	bool desktop = false;
	/**
	 * From 1.4.1: what the host does not let this guest do (GuestRights), after the wears, which are then
	 * written also when nobody wears anything. Older guests never read it. The microphone is
	 * kMediaSilenced in the guest's own participant entry, as before.
	 */
	uint8_t rights = 0;
	/**
	 * From 1.4.2: the slot of the guest the host lets run its viewer queue (docs/viewer-queue.md, "A guest
	 * runs the queue"), 0 for none: the host runs it itself. To everybody, after the rights, which are
	 * then written also when there are none. Older guests never read it.
	 */
	uint8_t queue_manager = 0;
};

/** What the host does not let one guest do (SessionState::rights); the host drops it itself. */
enum GuestRights : uint8_t
{
	/** Its webcam's pictures go to nobody: the app keeps the webcam off. */
	kRightNoCamera = 1 << 0,
	/** What it writes in the chat goes to nobody: the app keeps the chat closed to it. */
	kRightNoChat = 1 << 1,
	/** It came from the streamer's viewer queue and plays until its turn is over. */
	kRightFromQueue = 1 << 2,
};

void WriteSessionState(ByteWriter &w, const SessionState &s);
bool ReadSessionState(ByteReader &r, SessionState &s);

/*
 * What a player wears that everybody in the session sees (docs/controller-skins.md "Nameplates"): an
 * item "kind:id" — "plate:<id>", a nameplate (nameplates.h), and "entrance:<id>", how they arrive
 * (entrances.h; Pop in, everybody's, is never worn). A guest's Hello carries it with its ownership
 * proof (ownership.h, the proof's own item), signed for that Hello with the installation's key
 * (WearChallenge); a supporter's needs none, its supporter's proof covers every item but one never
 * sold. The host passes on only what it checked (Participant::wears), and a kind it does not know
 * never: a version that does not know a kind reads past its items and leaves them out.
 */

/** At most this many items in a Hello and for each player. */
constexpr size_t kMaxWears = 4;
/** The longest item ("kind:id"). */
constexpr size_t kMaxWearItem = 48;

struct Wear
{
	std::string item;
	/** Its ownership proof; empty for a supporter's (or a host's own). */
	std::string proof;
	/** The signature of WearChallenge(the Hello's guest_nonce, item); only with a proof. */
	std::array<uint8_t, 64> sig{};
};

/** Whether `item` is one this version knows: "plate:<a nameplate's id>" or "entrance:<an entrance's id>". */
bool ValidWearItem(const std::string &item);
/** Whether an item needs its ownership proof also from a supporter: one never sold (Kindred). */
bool WearNeedsProof(const std::string &item);
/** Of the items worn, the id of the one of `kind` ("plate", "entrance"); "" for none. */
std::string WornOf(const std::vector<std::string> &wears, const std::string &kind);

struct HelloPayload
{
	std::array<uint8_t, kHandshakeNonceSize> guest_nonce{};
	uint8_t want = kWantAll;
	ControllerKind controller = ControllerKind::None;
	std::string name;
	BlobRef avatar;
	uint8_t media = 0; // MediaFlags the guest starts with
	uint8_t battery = kBatteryUnknown;
	/**
	 * Random, the same for as long as the app runs. A guest that joins again
	 * (after a connection loss, say) takes the place it had instead of
	 * appearing twice until the old one times out. 0 = none.
	 */
	uint64_t player_id = 0;
	/**
	 * What this guest's app can do (HelloAbilities). At the end of the Hello: hosts that do not
	 * know it never read that far, and a guest that does not send it can do none of it.
	 */
	uint8_t abilities = 0;
	/**
	 * The player's supporter key (supporter.h), or empty. After the abilities: hosts that do
	 * not know it never read it. The host checks it and only says whether it is valid.
	 * Apps before 1.2.3 sent it; it opens the project's relay, room links and looks, and a host is
	 * just another player, so this version sends it empty (supporter_proof instead) and only reads it.
	 */
	std::string supporter_key;
	/**
	 * How this guest's controller looks to everybody (docs/controller-skins.md), after the
	 * supporter key (which is then written also when empty). A skin is fetched from the guest
	 * and checked by the host before the others hear of it.
	 */
	PlayerLook look;
	/**
	 * From 0.9.8, with a skin: the ownership proof of that skin (ownership.h), and the signature of
	 * OwnershipChallenge(guest_nonce, the skin's hash) with the installation's own key, which proves
	 * that the proof is this installation's. After the look; empty for none (a supporter key, a free
	 * colour, or an older app).
	 */
	std::string ownership_proof;
	std::array<uint8_t, 64> ownership_sig{};
	/**
	 * From 1.2.3: the proof that this player supports the project (ownership.h, "supporter:project",
	 * from the looks server for a valid supporter key), and the signature of SupporterChallenge(guest_nonce)
	 * with the installation's own key. After the skin's proof, which is then written also when empty
	 * (and the key and the look before it); hosts before 1.2.3 stop reading there. Empty for none.
	 */
	std::string supporter_proof;
	std::array<uint8_t, 64> supporter_sig{};
	/**
	 * From 1.3.0: what the guest wears that everybody sees (Wear). After the supporter's proof, which
	 * is then written also when empty; hosts before 1.3.0 stop reading there. At most kMaxWears.
	 */
	std::vector<Wear> wears;
	/**
	 * From 1.4.1: the one-time ticket a streamer's viewer queue gave this guest (docs/viewer-queue.md),
	 * at most kMaxTicketLength. After the wears, which are then written also when there are none; hosts
	 * before 1.4.1 stop reading there. A host holding the ticket lets its guest in at once, with the
	 * rights that came with it; a host that does not hold it refuses the guest.
	 */
	std::string ticket;
};

/** The longest ticket of a viewer queue (HelloPayload::ticket). */
constexpr size_t kMaxTicketLength = 64;

enum HelloAbilities : uint8_t
{
	/** Reads rooms of up to kMaxGuests guests (otherwise kMaxGuestsOlderApps). */
	kAbilityBigRooms = 1 << 0,
	/**
	 * Makes lost fragments of the picture again from VideoParity packets, and its Ping ends with
	 * how much of the picture it loses (from 0.8.3; hosts before ignore both).
	 */
	kAbilityVideoParity = 1 << 1,
	/** Says how the picture arrives and plays here (StatsUp), once a second (from 1.0.1; hosts before ignore it). */
	kAbilityStats = 1 << 2,
	/** What this version of the app can do, and sends. */
	kAbilitiesOfThisVersion = kAbilityBigRooms | kAbilityVideoParity | kAbilityStats
};

void WriteHello(ByteWriter &w, const HelloPayload &h);
bool ReadHello(ByteReader &r, HelloPayload &h);

/*
 * A guest's statistics (PacketType::StatsUp), for the host's statistics of its guests: what its app
 * or page measures and only it can, the host adds what it knows itself (the round trip, the route).
 * Every number may be unknown (kStatUnknown16, kStatUnknown32): a page that does not count it.
 *
 *     u8   version (kStatsReportVersion; a newer one starts with the same fields and adds at the end)
 *     u16  fps_x10, u16 shown_fps_x10, u32 kbps, u16 loss_permille, u16 frame_time_x10,
 *     u16  jitter_x10, u16 decode_x10, u32 frames_lost, u32 frames_dropped,
 *     u8   n, then n frame times (u8 each, kFrameTimeUnitUs; 255: that long or longer)
 */
constexpr uint8_t kStatsReportVersion = 1;
constexpr uint16_t kStatUnknown16 = 0xffff;
constexpr uint32_t kStatUnknown32 = 0xffffffff;
/** Frame times in one report at most (a second at 240 frames a second). */
constexpr size_t kMaxReportFrameTimes = 240;
/** One step of a reported frame time: half a millisecond, so 255 steps are 127.5 ms. */
constexpr uint32_t kFrameTimeUnitUs = 500;

struct StatsReport
{
	/** Whole pictures that arrived in the last second, in tenths (600: 60 a second). */
	uint16_t fps_x10 = kStatUnknown16;
	/** Pictures its screen showed in the last second, in tenths. */
	uint16_t shown_fps_x10 = kStatUnknown16;
	/** What arrived from the host in the last second, everything together, in kbit/s. */
	uint32_t kbps = kStatUnknown32;
	/** The share of the picture lost on the way, per thousand, before parity or asking again made it up. */
	uint16_t loss_permille = kStatUnknown16;
	/** The time from one picture's arrival to the next, on average, in tenths of a millisecond. */
	uint16_t frame_time_x10 = kStatUnknown16;
	/**
	 * How unevenly the pictures arrive against when the host sent them (RFC 3550's interarrival jitter,
	 * on the frames' capture times), in tenths of a millisecond.
	 */
	uint16_t jitter_x10 = kStatUnknown16;
	/** A picture's time in the decoder, in tenths of a millisecond. */
	uint16_t decode_x10 = kStatUnknown16;
	/** Since it joined: pictures that never arrived whole, and pictures that arrived but were not shown. */
	uint32_t frames_lost = kStatUnknown32;
	uint32_t frames_dropped = kStatUnknown32;
	/** Each picture's time since the one before as it arrived, oldest first (kFrameTimeUnitUs), at most kMaxReportFrameTimes. */
	std::vector<uint8_t> frame_times;
};

void WriteStatsReport(ByteWriter &w, const StatsReport &s);
/** false for no report (a version 0, cut short); what a newer version adds at the end is skipped. */
bool ReadStatsReport(ByteReader &r, StatsReport &s);
/** A frame time in microseconds as a report carries it. */
uint8_t FrameTimeStep(uint64_t us);

struct WelcomePayload
{
	std::array<uint8_t, kHandshakeNonceSize> guest_nonce{};
	std::array<uint8_t, kHandshakeNonceSize> host_nonce{};
	uint32_t conn_id = 0;
	uint8_t slot = 0;
	std::string host_name;
	StreamInfo stream;
	AudioHeader audio;
};

void WriteWelcome(ByteWriter &w, const WelcomePayload &p);
bool ReadWelcome(ByteReader &r, WelcomePayload &p);

enum VideoFragmentFlags : uint8_t
{
	kVideoKey = 1 << 0,        // frame can be decoded without earlier frames
	kVideoRecovered = 1 << 1,  // host's own stream recovered from loss at this frame
	kVideoRetransmit = 1 << 2  // sent in answer to a Nack
};

struct VideoFragmentHeader
{
	uint32_t frame_seq = 0;
	uint16_t frag_index = 0;
	uint16_t frag_count = 0;
	uint8_t flags = 0;
	uint8_t frames_lost = 0; // frames the host itself lost right before this one
	uint32_t total_size = 0;
	/** Host clock (milliseconds, wraps) when the frame came from the console. */
	uint32_t capture_ms = 0;
};

void WriteVideoFragmentHeader(ByteWriter &w, const VideoFragmentHeader &h);
bool ReadVideoFragmentHeader(ByteReader &r, VideoFragmentHeader &h);

/** Number of fragments a frame of the given size is split into. */
inline uint32_t VideoFragmentCount(size_t total_size)
{
	return total_size == 0 ? 0 : static_cast<uint32_t>((total_size + kVideoFragmentSize - 1) / kVideoFragmentSize);
}

/*
 * Pictures. The console's picture goes to the guests as it is: the original. A host can also
 * offer a smaller picture that it encodes itself from what it decodes (H.264, at most 720 lines,
 * about a third of the bit rate), for guests whose connection cannot carry the original. Each
 * picture is a step; a step is encoded once, however many guests get it.
 *
 * Each step numbers its frames in a range of its own (the top two bits of frame_seq) and its
 * parameter sets too (the top bit of the VideoConfig id): a relay's cache keeps them apart, and a
 * guest knows from a VideoConfig which step the frames after it belong to. A guest that switches
 * gets the new step's VideoConfig and key frame and nothing more of the old one. Guests that do
 * not know steps only ever get the original, whose numbers stay where they always were.
 */
enum class PictureStep : uint8_t
{
	Original = 0,
	Smaller = 1
};
constexpr size_t kPictureSteps = 2;
constexpr unsigned kFrameStepShift = 30;
constexpr uint32_t kFrameSeqMask = (1u << kFrameStepShift) - 1;
constexpr uint16_t kVideoConfigStepBit = 0x8000;

inline PictureStep FrameStep(uint32_t frame_seq)
{
	return (frame_seq >> kFrameStepShift) == 1 ? PictureStep::Smaller : PictureStep::Original;
}

inline PictureStep ConfigStep(uint16_t config_id)
{
	return (config_id & kVideoConfigStepBit) ? PictureStep::Smaller : PictureStep::Original;
}

/** What a guest asks for (PictureUp). */
enum class PictureChoice : uint8_t
{
	/** The host decides: the original while the connection carries it, else the smaller one. */
	Auto = 0,
	Original = 1,
	Smaller = 2
};

enum PictureRequestFlags : uint8_t
{
	/** This guest cannot decode the original picture (a browser without H.265): Auto gives it the smaller one. */
	kPictureCannotDecodeOriginal = 1 << 0
};

struct PictureRequest
{
	PictureChoice choice = PictureChoice::Auto;
	uint8_t flags = 0; // PictureRequestFlags
};

void WritePictureRequest(ByteWriter &w, const PictureRequest &p);
bool ReadPictureRequest(ByteReader &r, PictureRequest &p);

/** Why a guest gets the picture it gets (PictureState::reason). */
enum class PictureReason : uint8_t
{
	/** The guest asked for this one. */
	Chosen = 0,
	/** Auto: the connection carries the original. */
	AutoSmooth = 1,
	/** Auto: the guest fell behind the original again and again (its picture had to start over). */
	AutoBehind = 2,
	/** Auto: too much of the original got lost on the way. */
	AutoLoss = 3,
	/** Auto: the guest cannot decode the original (kPictureCannotDecodeOriginal). */
	AutoCannotDecode = 4,
	/** The host offers only the original. */
	NotOffered = 5,
	/** The host offers the smaller picture, but cannot make it right now (no encoder, no picture). */
	Unavailable = 6,
	/** Auto: after a while of smooth play, the original is tried again. */
	AutoTrying = 7
};
constexpr uint8_t kPictureReasonLast = static_cast<uint8_t>(PictureReason::AutoTrying);

enum PictureStateFlags : uint8_t
{
	/** The host offers the smaller picture (its setting), whether or not it can make it right now. */
	kPictureOffered = 1 << 0
};

/** One step as a guest gets it. */
struct PictureFormat
{
	VideoCodec codec = VideoCodec::H264;
	uint16_t width = 0;
	uint16_t height = 0;
	uint8_t fps = 0;
	/** The bit rate the host aims at; 0: the console's own, not known. */
	uint32_t kbps = 0;

	bool operator==(const PictureFormat &o) const
	{
		return codec == o.codec && width == o.width && height == o.height && fps == o.fps && kbps == o.kbps;
	}
};

/** What a guest gets (Picture). */
struct PictureState
{
	/** What the guest asked for, as the host has it. */
	PictureChoice choice = PictureChoice::Auto;
	/** What it gets now. */
	PictureStep step = PictureStep::Original;
	/** What it gets from the next key frame of that step on; step when nothing changes. */
	PictureStep target = PictureStep::Original;
	PictureReason reason = PictureReason::AutoSmooth;
	uint8_t flags = 0; // PictureStateFlags
	/** Auto on the smaller picture: the original is tried again in about this long; 0: not planned. */
	uint32_t retry_ms = 0;
	PictureFormat original;
	/** Zeros while the host does not offer it. */
	PictureFormat smaller;

	bool operator==(const PictureState &o) const
	{
		return choice == o.choice && step == o.step && target == o.target && reason == o.reason && flags == o.flags
			&& retry_ms == o.retry_ms && original == o.original && smaller == o.smaller;
	}
	bool operator!=(const PictureState &o) const { return !(*this == o); }
};

void WritePictureState(ByteWriter &w, const PictureState &s);
bool ReadPictureState(ByteReader &r, PictureState &s);

/**
 * The size of the smaller picture for a picture of this size: 720 lines (540 for a picture of 720
 * lines or fewer), the same shape, even numbers, the width a multiple of 16.
 */
void SmallerPictureSize(uint16_t width, uint16_t height, uint16_t &out_width, uint16_t &out_height);
/** The bit rate the smaller picture aims at, in kbit/s: 4500 at 720p60, less for fewer pixels. */
uint32_t SmallerPictureKbps(uint16_t width, uint16_t height, uint8_t fps);

/** The codec of parameter sets (a VideoConfig): an H.264 SPS or PPS, or an H.265 VPS; fallback if neither. */
VideoCodec CodecOfConfig(const uint8_t *data, size_t size, VideoCodec fallback);

/**
 * Who may wait at a host's door at once (JoinPolicy::Ask, the viewer queue), and how many of them from
 * one network (Address::Network()); a relay takes as many of each session's. Whoever waits knocks
 * four times a second: silent for kKnockQuietMs, it makes room for the next one.
 */
constexpr size_t kMaxKnocks = 32;
constexpr size_t kMaxKnocksPerNetwork = 4;
constexpr uint32_t kKnockQuietMs = 3000;
/** One who waits there: where they come from, and when they last knocked. */
struct AtTheDoor
{
	std::string network;
	uint64_t last_ms = 0;
};
/**
 * Whether one more from this network may wait with those who do, the same for a host and its relay.
 * goes: who of them makes room for it; waiting.size() where there is a free place.
 */
bool RoomAtTheDoor(const std::vector<AtTheDoor> &waiting, const std::string &network, uint64_t now_ms, size_t &goes);

/** One entry of a Nack packet. An empty list of fragments asks for the whole frame. */
struct NackEntry
{
	uint32_t frame_seq = 0;
	std::vector<uint16_t> fragments;
};

constexpr uint16_t kNackWholeFrame = 0xffff;

/** Appends as many entries as fit into one packet; returns how many were written. */
size_t WriteNack(ByteWriter &w, const std::vector<NackEntry> &entries, size_t first, size_t max_payload);
bool ReadNack(ByteReader &r, std::vector<NackEntry> &entries);

/** What MusicNow::kind says plays. */
enum MusicKind : uint8_t
{
	kMusicNone = 0,
	/** The sound of a program on the host's computer (Spotify, a player): only its name is known. */
	kMusicProgram = 1,
	/** The host's own music files, from the app's music player: title, artist, cover, time. */
	kMusicFiles = 2,
};

/** At most this many bytes (UTF-8) of a title, an artist or an album travel. */
constexpr size_t kMusicTextMax = 120;

/**
 * What the room's music is now (PacketType::MusicNow): shown to everybody in the room, whether
 * they listen or not. The position is where the track was when this was sent; the others count on
 * from there while it plays.
 */
struct MusicNow
{
	uint8_t kind = kMusicNone;
	bool playing = false;
	/** Another number for each track the host starts (also the same track again). */
	uint32_t track = 0;
	uint32_t position_ms = 0;
	/** 0 where it is not known (a program). */
	uint32_t duration_ms = 0;
	/** A program: its name ("Spotify"). Files: the track's title, or its file name without one. */
	std::string title;
	std::string artist;
	std::string album;
	/** The cover, a small JPEG (MusicCoverMax), as a blob; invalid for none. */
	BlobRef cover;
	/** Where in the host's list the track is (from 1), and how many there are; 0 where not known. */
	uint16_t index = 0;
	uint16_t count = 0;
	/** The host lets the others play, pause, skip and seek (MusicControl); off at first. */
	bool guests_control = false;
	/** The host lets the others play music of their own to the room (MusicUp); off at first. */
	bool guests_play = false;
	/** Whose music it is: a guest's slot, 0 the host's. */
	uint8_t dj = 0;
	/**
	 * The host's list as a blob (WriteMusicList), where guests may control the music: they choose
	 * a song from it or put one next. Invalid for none. Changes only when the list does.
	 */
	BlobRef list;
	/**
	 * A link to listen along elsewhere: the host's Spotify Jam (https://open.spotify.com/… or
	 * https://spotify.link/…), empty for none. Also with no music of the room's own.
	 */
	std::string jam;

	bool operator==(const MusicNow &o) const
	{
		return kind == o.kind && playing == o.playing && track == o.track && position_ms == o.position_ms
			&& duration_ms == o.duration_ms && title == o.title && artist == o.artist && album == o.album
			&& cover.hash == o.cover.hash && cover.size == o.cover.size && index == o.index && count == o.count
			&& guests_control == o.guests_control && guests_play == o.guests_play && dj == o.dj
			&& list.hash == o.list.hash && list.size == o.list.size && jam == o.jam;
	}
	bool operator!=(const MusicNow &o) const { return !(*this == o); }
};

/** The largest cover that travels, in bytes (a 320x320 JPEG is about 20 to 30 KB). */
constexpr size_t kMusicCoverMax = kMaxAvatarSize;

void WriteMusicNow(ByteWriter &w, const MusicNow &m);
bool ReadMusicNow(ByteReader &r, MusicNow &m);

/** What a guest presses (MusicControl::action). */
enum MusicAction : uint8_t
{
	kMusicPlay = 1,
	kMusicPause = 2,
	kMusicNext = 3,
	kMusicPrevious = 4,
	kMusicSeek = 5,
	/** A song of the host's list now (position_ms: its place in the list, track: MusicListId of the list). */
	kMusicPlayIndex = 6,
	/** A song of the host's list after the one that plays (as kMusicPlayIndex). */
	kMusicPlayNext = 7,
};

/** One song of the host's list, as the room gets it. */
struct MusicListEntry
{
	std::string title;
	std::string artist;
	uint32_t duration_ms = 0;
};

/** At most this many bytes of the list travel (a blob); the songs that do not fit stay out. */
constexpr size_t kMusicListMax = kMaxAvatarSize;

/**
 * The host's list for MusicNow::list: u16 how many songs it has, u16 how many follow here (from
 * the first), each str8 title, str8 artist, u32 length in ms. As many as fit into kMusicListMax.
 */
std::vector<uint8_t> WriteMusicList(const std::vector<MusicListEntry> &entries);
bool ReadMusicList(const uint8_t *data, size_t size, std::vector<MusicListEntry> &entries, uint16_t &total);
/** The name a choice from a list gives it (MusicControl::track): its first four hash bytes. */
uint32_t MusicListId(const BlobRef &list);

/**
 * A guest presses a control of the room's music (PacketType::MusicControlUp). Sent a few times;
 * the host acts on each `seq` once. Next, Previous and Seek name the track they were pressed on
 * (MusicNow::track): two guests who press Next at once skip one track, not two.
 */
struct MusicControl
{
	uint32_t seq = 0;
	uint8_t action = 0;
	uint32_t track = 0;
	uint32_t position_ms = 0;
};

void WriteMusicControl(ByteWriter &w, const MusicControl &c);
bool ReadMusicControl(ByteReader &r, MusicControl &c);

/*
 * Emotes (PacketType::EmoteUp, Emote): eight to a pack, "free" for everybody, the others for whoever
 * owns them (an ownership proof "emote:<pack>", ownership.h) or supports the project. What they look
 * like and how they move is the apps' (web/js/emotemotion.js); on the wire they are a pack's id and
 * a number.
 */

/** The pack everybody has. */
constexpr char kFreeEmotePack[] = "free";
/** The longest id of a pack (the looks server's ids: a-z, 0-9 and -). */
constexpr size_t kMaxEmotePack = 32;
/** How many emotes a pack has: the keys 1 to 8. */
constexpr uint8_t kEmotesPerPack = 8;
/** A player sends no more than one emote in this long; the host drops what comes faster. */
constexpr uint32_t kEmoteGapMs = 1000;
/** What the host lets through a little early, for packets on the way that came closer together. */
constexpr uint32_t kEmoteGapSlackMs = 100;
/** Each emote is sent twice (lost packets), this long apart. */
constexpr uint32_t kEmoteRepeatMs = 120;

/** Whether `pack` can be a pack's id: 1 to kMaxEmotePack of a-z, 0-9 and -. */
bool ValidEmotePack(const std::string &pack);

/**
 * A pack that is earned and never sold (Kindred, earned with Bring your friends): a supporter does not have
 * it by being one, and needs its ownership proof like anybody else.
 */
bool EmotePackEarned(const std::string &pack);

/**
 * A pack and its emotes in their order, as web/js/emotemotion.js has them (test/web/emotes.test.mjs keeps the
 * two alike): the desktop's and the phones' list of packs and the names your game night reads
 * (coplay/highlights.h). Only the free pack (web/img/emotes/free/<id>.svg); every other comes as data, in its
 * signed file (SetEmotePackData).
 */
struct EmotePackNames
{
	const char *id;
	const char *emotes[kEmotesPerPack];
};
/** The packs this version knows of its own: the free one. */
extern const EmotePackNames kEmotePacks[];
extern const size_t kEmotePackCount;
/** The id of a pack's emote ("fire"), or "" for one this version does not know. */
std::string EmoteName(const std::string &pack, uint8_t index);
/**
 * The packs that come as data (every pack but the free one: its signed file names its emotes and their feelings),
 * told by the app once it has a pack's file (gui/src/liveemotes.cpp, the phone apps' ct_emote_pack_data), so
 * that EmoteName, EmoteNightName and EmotePackIds know them too. A pack of the table above is never replaced.
 * emotes: kEmotesPerPack ids; feelings: "gg", "laugh", "cheer", "surprise" or "" for each. Thread safe.
 * Returns whether the pack was taken.
 */
bool SetEmotePackData(const std::string &pack, const std::vector<std::string> &emotes, const std::vector<std::string> &feelings);
/** Every pack's id this app knows: the table's, then those that came as data (in the order they came). */
std::vector<std::string> EmotePackIds();
/** What your game night reads of an emote (coplay/highlights.h): its feeling where its pack names one ("cheer"), else its id. */
std::string EmoteNightName(const std::string &pack, uint8_t index);

struct EmoteUp
{
	/** Counts up with each emote of this guest; the host acts on each once. */
	uint16_t id = 0;
	std::string pack;
	/** 0 to kEmotesPerPack - 1. */
	uint8_t index = 0;
	/**
	 * A pack other than the free one, from a player who is no supporter (whose Hello proved that):
	 * its ownership proof, and the signature of EmoteChallenge(the Hello's guest_nonce, pack) with the
	 * installation's own key. Empty for none.
	 */
	std::string proof;
	std::array<uint8_t, 64> sig{};
};

void WriteEmoteUp(ByteWriter &w, const EmoteUp &e);
bool ReadEmoteUp(ByteReader &r, EmoteUp &e);

struct Emote
{
	/** Whose: 0 the host. */
	uint8_t slot = 0;
	/** The sender's own count (EmoteUp::id; the host's own for its own). */
	uint16_t id = 0;
	std::string pack;
	uint8_t index = 0;
};

void WriteEmote(ByteWriter &w, const Emote &e);
bool ReadEmote(ByteReader &r, Emote &e);

/** Somebody saved a clip (docs/clips.md): so that everybody in it knows. */
struct ClipNews
{
	/** Who: 0 the host. A guest's own ClipUp leaves it out. */
	uint8_t slot = 0;
	/** The sender's own count. */
	uint16_t id = 0;
	/** How long it is. */
	uint8_t seconds = 0;
};

void WriteClipUp(ByteWriter &w, const ClipNews &c);
bool ReadClipUp(ByteReader &r, ClipNews &c);
void WriteClipNews(ByteWriter &w, const ClipNews &c);
bool ReadClipNews(ByteReader &r, ClipNews &c);

/** One of the small news that are sent twice (an emote, a saved clip): the second one waits for its time. */
struct RepeatedNews
{
	uint64_t at_ms = 0;
	PacketType type = PacketType::Emote;
	std::vector<uint8_t> payload;
};

/**
 * One piece of a webcam picture. Pictures do not depend on each other, so a
 * lost one is simply skipped; nothing is sent again.
 */
struct CamFragmentHeader
{
	uint32_t frame_seq = 0;
	uint16_t frag_index = 0;
	uint16_t frag_count = 0;
	uint32_t total_size = 0;
};

void WriteCamFragmentHeader(ByteWriter &w, const CamFragmentHeader &h);
bool ReadCamFragmentHeader(ByteReader &r, CamFragmentHeader &h);

inline uint32_t CamFragmentCount(size_t total_size)
{
	return total_size == 0 ? 0 : static_cast<uint32_t>((total_size + kCamFragmentSize - 1) / kCamFragmentSize);
}

// ------------------------------------------------------------------ a guest runs the viewer queue (1.4.2)

/** The largest queue state that travels to the guest that runs the queue (QueueNow::state), in bytes. */
constexpr size_t kQueueStateMax = 48 * 1024;
/** A Twitch display name in QueueControl, in bytes: 25 characters, of three or four bytes each in some scripts. */
constexpr size_t kQueueNameMax = 100;

/**
 * How the viewer queue is now, to the guest the host lets run it (PacketType::QueueNow). The queue itself
 * (who plays, who waits, how it works) is a blob of JSON (QueueStateJson in viewerqueue.h), fetched like a
 * picture, and made anew only when something in it changes; what goes on by itself (the round's clock,
 * how long a called viewer has been called) is counted on from `age_ms`.
 */
struct QueueNow
{
	/** The queue runs. */
	bool on = false;
	/** The host's room can have one: it shares through a relay (else `state` says why not). */
	bool allowed = false;
	/** How long ago `state` was made: its roundLeft counts down by this, its roundStartedAgo and since up. */
	uint32_t age_ms = 0;
	/** QueueStateJson; also while off, for the settings and why it cannot run. */
	BlobRef state;

	bool operator==(const QueueNow &o) const
	{
		return on == o.on && allowed == o.allowed && age_ms == o.age_ms && state.hash == o.state.hash && state.size == o.state.size;
	}
	bool operator!=(const QueueNow &o) const { return !(*this == o); }
};

void WriteQueueNow(ByteWriter &w, const QueueNow &q);
bool ReadQueueNow(ByteReader &r, QueueNow &q);

/** What the guest that runs the viewer queue presses (QueueControl::action). */
enum class QueueAction : uint8_t
{
	/** The queue on (`on`) or off. */
	Switch = 1,
	/** How it works: every field of the settings below at once. */
	Settings = 2,
	/** Everybody from the queue leaves, the next ones come in. */
	RoundOver = 3,
	/** The same players go on for another round. */
	KeepRound = 4,
	/** `entry` leaves the line (or its turn ends). */
	Remove = 5,
	/** `entry`'s own microphone (which 0), webcam (1) or chat (2), `on` or not. */
	Own = 6,
	/** A viewer typed "!join `entry`" in this guest's Twitch chat: twitch_id, login, name, badges. */
	Proven = 7,
	/** This guest reads its Twitch chat for "!join" (`on`) as `login` (its channel), or no longer. */
	Chat = 8,
};

/** One press of the guest that runs the viewer queue (PacketType::QueueControlUp). */
struct QueueControl
{
	/** Counts up with each press; the host acts on each number once. */
	uint32_t seq = 0;
	QueueAction action = QueueAction::RoundOver;
	bool on = false;
	/** Remove, Own: the entry's id; Proven: the code; Chat: the Twitch login. At most 32 bytes. */
	std::string entry;
	/** Own: 0 microphone, 1 webcam, 2 chat. */
	uint8_t which = 0;
	/** Settings: viewers at once (1 to kRoomGuests) and the length of a turn in minutes (0: no limit, at most 240). */
	uint8_t seats = 1;
	uint16_t turn_minutes = 0;
	bool subscribers_first = true;
	bool skip_absent = true;
	bool twitch_only = false;
	bool open = true;
	bool microphone = false;
	bool camera = false;
	bool chat = true;
	/** Proven: the viewer's Twitch account (id and login, at most 25 bytes each, the name kQueueNameMax) and its kBadge* bits. */
	std::string twitch_id;
	std::string login;
	std::string name;
	uint8_t badges = 0;
};

void WriteQueueControl(ByteWriter &w, const QueueControl &c);
bool ReadQueueControl(ByteReader &r, QueueControl &c);

/** The invite's new key for a guest who is in (PacketType::NewKey). Whatever follows it is for later versions. */
struct NewKey
{
	/** Counts up with each new key of this host, from 1: an older one that comes late changes nothing. */
	uint32_t number = 0;
	std::array<uint8_t, 16> secret{}; // a Secret (crypto.h)
};

void WriteNewKey(ByteWriter &w, const NewKey &k);
bool ReadNewKey(ByteReader &r, NewKey &k);

} // namespace coplay

#endif // COPLAY_PROTOCOL_H
