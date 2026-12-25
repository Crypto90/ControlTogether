// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_GAMECOMPUTER_H
#define COPLAY_GAMECOMPUTER_H

/*
 * A game computer (docs/game-computer.md): a computer that runs controltogether-host, the app's "This
 * computer" game source without the app, and lets a paired app play on it as on a console.
 * The app takes its picture and sound, passes them on to its guests like a console's, and
 * sends every player's controller back (player 1 the app's own, 2 to 4 its guests or, from
 * 1.0.0, more controllers at the app's side), with the kind each player holds (GcPadKind).
 *
 * Everything goes over one UDP port (kGameComputerPort) of the game computer.
 *
 * Finding it, the way a PS5 is found: the app sends the text
 *
 *     SRCH * HTTP/1.1
 *     device-discovery-protocol-version:PSRPT-GC-1
 *
 * to the network's broadcast address (or to an address added by hand), and the game computer
 * answers with "HTTP/1.1 200 Ok" and lines of "key:value" (GameComputerInfo). Nothing secret
 * is in it.
 *
 * Pairing, once per app, with the PIN the game computer shows (a notification on its screen,
 * or `controltogether-host pair` in a terminal). The PIN never travels: both sides run CPace, a
 * password-authenticated key exchange on X25519 (the generator is a point derived from the PIN,
 * the session id and both ids). Whoever does not know the PIN learns nothing from listening,
 * and an attacker in the middle gets one guess per PIN try (the game computer allows a few).
 *
 * After too many tries that went wrong the next PIN waits. PairWait then says 0 seconds left, and
 * PairRefuse "no tries left", each with a last u32 from 1.4.7: the seconds until a new PIN (older
 * apps read up to it). PairAsk and PairStart are answered only where an app may pair from
 * (GameComputerServerConfig::may_pair) and only so often (GcPairGate); an app that gets no answer
 * sends them again by itself.
 *
 *     PairAsk      app -> gc, plain: please show a PIN (app id, app name)
 *     PairWait     gc -> app, plain: a PIN is up (shown on the screen or not, seconds left)
 *     PairStart    app -> gc, plain: session id, app id, app name, Ya
 *     PairReply    gc -> app, plain: session id, Yb, the game computer's proof
 *     PairRefuse   gc -> app, plain: session id, why (no PIN up, no tries left)
 *     PairConfirm  app -> gc, plain: session id, the app's proof
 *     PairDone     gc -> app, plain: session id, its name, kind and id, a proof over them
 *
 * The pair key both keep comes out of the exchange; it never travels either.
 *
 * Playing: a Hello sealed with a key from the pair key (after the app's id in the clear, so
 * that the game computer knows which key), answered by a Welcome (or Waiting while it starts
 * the picture, or Reject), then the session's own keys from the pair key and both nonces, as
 * in protocol.h. The picture travels in the fragments of co-play's video (video.h, with the
 * same Nack and key frame requests), the sound as Opus frames.
 *
 * Updating (from 0.8.1): a game computer that can put a newer version in its own place says
 * "host-update:1" when it is looked for. A paired app may then ask it to (UpdateAsk, sealed like
 * a TargetsAsk); it answers at once (UpdateReply) and updates once nobody plays on it. Older
 * game computers neither say it nor know the packet (they leave packets they do not know
 * unanswered), and older apps pass over the line they do not know.
 *
 * An app that is open on a computer that is no game computer (from 0.8.1) answers the search
 * too, with "host-type:App" (GameComputerInfo::open_app, OpenAppAnswerer), so that the apps that
 * look can say where the app is open and how to make that computer a game computer. Apps of 0.8.0
 * take only "host-type:GameComputer" and pass over this answer. Such an app holds the port only
 * while no controltogether-host runs: controltogether-host asks for it from the same computer (GameComputerYieldText)
 * when it cannot take it, and the app gives it up at once.
 */

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "crypto.h"
#include "protocol.h"
#include "socket.h"
#include "video.h"

namespace coplay {

constexpr uint16_t kGameComputerPort = 9413;
/** The version of this protocol, in the discovery text and in every binary packet. */
constexpr uint8_t kGameComputerVersion = 1;
constexpr const char *kGameComputerDiscoveryVersion = "PSRPT-GC-1";
/** Players a game computer has controllers for: the app's own and three guests. */
constexpr size_t kGameComputerMaxPads = 4;
constexpr size_t kGameComputerIdSize = 16;
using GameComputerId = std::array<uint8_t, kGameComputerIdSize>;
/** Digits of a pairing PIN. */
constexpr size_t kGameComputerPinDigits = 8;

enum class GcPacket : uint8_t
{
	PairAsk = 0x80,
	PairWait = 0x81,
	PairStart = 0x82,
	PairReply = 0x83,
	PairConfirm = 0x84,
	PairRefuse = 0x85,
	PairDone = 0x86,

	/** app -> gc: the app's id, then sealed with the hello key. */
	Hello = 0x90,
	/** app -> gc, like Hello: which windows and screens there are to share. */
	TargetsAsk = 0x91,
	/** gc -> app, sealed with the welcome key. */
	Welcome = 0x92,
	/**
	 * gc -> app, sealed with the welcome key: the Hello arrived, the picture is being started.
	 * From 0.9.7 a last byte, a GcSwitching: kGcSwitchingWaitsForChoice while somebody at the game
	 * computer has to choose what to share, on its screen (older apps read up to the nonce).
	 */
	Waiting = 0x93,
	/** gc -> app: sealed with the welcome key; in the clear only NotPaired and Version. */
	Reject = 0x94,
	/** gc -> app, sealed with the welcome key: one window or screen each. */
	Targets = 0x95,
	/** app -> gc, like TargetsAsk (from 0.8.1): please update, once nobody plays on you. */
	UpdateAsk = 0x96,
	/** gc -> app, sealed with the welcome key: whether it will (GcUpdateAnswer). */
	UpdateReply = 0x97,

	// app -> gc, in a session
	/**
	 * u32 sequence, u8 count, the players' PadStates (motion and touch with them), the app's own
	 * first. From 1.0.0, to a game computer with kGcFeaturePadPlayStation: then u8 count and a
	 * GcPadKind for each player (older game computers read up to the PadStates).
	 */
	Pads = 0xA0,
	Nack = 0xA1,
	KeyframeRequest = 0xA2,
	Ping = 0xA3,
	Bye = 0xA4,
	/** From 0.9.7: switch to the other mode, a GcMode (SteamOS). Older game computers ignore it. */
	ModeSwitch = 0xA5,
	/**
	 * From 0.9.8, remote desktop (docs/remote-desktop.md): u32 sequence, u8 1 when it lets go of
	 * everything, then a KeyMouseState with the pointer over the shared picture (absolute) and the
	 * wheel's running totals. Older game computers ignore it.
	 */
	Desktop = 0xA6,
	/*
	 * Kept for what comes next (1.0.0, docs/game-computer.md "What each side can do"); each is
	 * sent only to a game computer whose GcStatus::features has its bit, older ones ignore it.
	 */
	/** The bit rate from now on, as the app's loss and delay ask (kGcFeatureRate). */
	Rate = 0xA7,
	/**
	 * Sleep, restart or shut down (kGcFeaturePower), the host's own app only: u32 request, u8
	 * GcPowerAction (sent three times, done once). The game computer answers with the same type:
	 * u32 request, u8 action, u8 1 when it does it (it then ends the session, GcByeReason::Power)
	 * or 0 when it cannot, Str16 why.
	 */
	Power = 0xA8,
	/**
	 * Start Steam's Big Picture or a game, or list Steam's games (kGcFeatureLaunch): u32 request,
	 * u8 GcLaunchOp, u32 Steam app id (kGcLaunchGame). Answered with the same type: u32 request,
	 * u8 op, u8 1 done or 0 not, Str16 why; for kGcLaunchList then u16 games in all, u16 the first
	 * one here, u8 how many here, and each a u32 app id and Str8 name (the list in pieces).
	 */
	Launch = 0xA9,
	/**
	 * The host's microphone into a microphone of the game computer's that its games and voice
	 * chats can choose (kGcFeatureMic): u32 sequence, then one Opus frame, 48 kHz, one channel,
	 * 20 ms (as the voice chat makes them). Quiet stretches are left out: none comes then.
	 */
	Mic = 0xAA,

	// gc -> app, in a session
	Video = 0xB0,
	Audio = 0xB1,
	Status = 0xB2,
	Pong = 0xB3,
	GcBye = 0xB4,
	/** Kept for what comes next, sent only to an app whose GcHello::features has the bit: */
	/** Parity of the picture's fragments, to rebuild a lost one without asking (kGcFeatureParity). */
	Parity = 0xB5,
	/**
	 * Adaptive triggers, the light bar and the player lights a game sets on a DualSense or DualShock 4
	 * plugged in there, and which kind each player has there (kGcFeaturePadFeedback): u32 sequence,
	 * u8 count, then WriteGcPadFeedback() for each. When something changes, and every second.
	 */
	PadFeedback = 0xB6,
	/** HDR10's mastering and light levels (GcHdrMeta), before each key frame in HDR (kGcFeatureHdr). */
	HdrMeta = 0xB7,
	/** What the encoder and the sender see (bit rate, frames sent, lost), now and then (kGcFeatureStats). */
	Stats = 0xB8,
};

/**
 * What each side can do (from 1.0.0): the app says it in GcHello::features, the game computer in
 * GcStatus::features. A feature is used only when both have its bit; older ones send none (0).
 */
enum GcFeature : uint32_t
{
	/** The app comes back after a drop with a Hello that takes over its own session (take_over). */
	kGcFeatureResume = 1u << 0,
	kGcFeatureParity = 1u << 1,
	kGcFeatureRate = 1u << 2,
	kGcFeatureStats = 1u << 3,
	/** Plugs in a DualSense (Linux: uhid) or a DualShock 4 (Windows: ViGEm) instead of an Xbox 360 pad. */
	kGcFeaturePadPlayStation = 1u << 4,
	/** Takes the pads' motion (gyro) and touchpad. */
	kGcFeaturePadMotion = 1u << 5,
	kGcFeaturePadFeedback = 1u << 6,
	kGcFeaturePower = 1u << 7,
	kGcFeatureLaunch = 1u << 8,
	/**
	 * The picture in HEVC, or AV1: the app can decode it (and wants it), the game computer has an
	 * encoder for it on its graphics card. It chooses (ChooseGcCodec()) and says so in GcWelcome::codec.
	 */
	kGcFeatureHevc = 1u << 9,
	kGcFeatureAv1 = 1u << 10,
	/** HDR10 in HEVC or AV1: the app shows it (and wants it), the game computer captures and encodes it. */
	kGcFeatureHdr = 1u << 11,
	/** The app sends its microphone (GcPacket::Mic), the game computer has a microphone to play it into. */
	kGcFeatureMic = 1u << 12,
	/**
	 * Sets its screen to the picture size and frame rate the app asks (and back after): the app
	 * asks for it in its Hello, the game computer says it can in its status.
	 */
	kGcFeatureDisplayMatch = 1u << 13,
	/** The host's own mouse and keyboard over the picture (GcPacket::Desktop from the host, too). */
	kGcFeatureHostDesktop = 1u << 14,
	/**
	 * The controllers only, no picture and no sound (controltogether-pad, an app whose host plays on
	 * the TV with no friends to pass the picture on to): the app asks for it in its Hello, together
	 * with the smallest picture (GcAskPadsOnly()) for a game computer without the bit, which starts
	 * its picture as before and the app throws it away. A game computer that says it in its status
	 * starts no capture, no encoder and no sound, never asks the system's screen sharing and leaves
	 * its screen as it is (no kGcFeatureDisplayMatch); its Welcome says a picture of 0 x 0 and none
	 * follows. The controllers, the status every second with the motors, PadFeedback, Power, Launch,
	 * Ping and coming back after a drop work as in every session (GcPadsOnly()).
	 */
	kGcFeaturePadsOnly = 1u << 15,
};

enum class GcRejectReason : uint8_t
{
	/** The game computer does not know this app (any more): pair again. */
	NotPaired = 1,
	/** A different version of this protocol. */
	Version = 2,
	/** Another app plays on it now (the text names it). */
	Busy = 3,
	/** The picture could not be started (the text says why). */
	CannotShare = 4,
};

enum class GcPairRefusal : uint8_t
{
	/** No PIN is up: ask for one first (PairAsk, or `controltogether-host pair` on the computer). */
	NoPin = 1,
	/** The PIN had its tries: a new one is needed (after it, from 1.4.7, u32 seconds until there can be one). */
	NoTriesLeft = 2,
};

/** What a game computer answers to an UpdateAsk. */
enum class GcUpdateAnswer : uint8_t
{
	/** It looks for a newer version now and puts it in place once nobody plays on it, then starts anew. */
	WillUpdate = 1,
	/** It came with the app there (Windows, a Mac, the app's AppImage): updating the app updates it. */
	WithTheApp = 2,
	/** It cannot now (the text says why). */
	Cannot = 3,
};

enum class GcByeReason : uint8_t
{
	Quit = 0,
	/** The game computer stops (the service ends, the computer goes to sleep). */
	Stopped = 1,
	/** The picture stopped for good (the shared window closed); the text says why. */
	SharingEnded = 2,
	/** This app was removed from the paired apps. */
	Unpaired = 3,
	/** Another app took over. */
	TakenOver = 4,
	/**
	 * From 1.0.0: the app asked it to sleep, restart or shut down (GcPacket::Power), and it does
	 * now; the text says which. Older apps show the text.
	 */
	Power = 5,
};

/**
 * The controller a game computer plugs in for a player (from 1.0.0, kGcFeaturePadPlayStation): the
 * app says which each player holds after the Pads (a byte each), the game computer plugs in the
 * same kind where it can (a DualSense on Linux through uhid, a DualShock 4 on Windows through
 * ViGEmBus), else an Xbox 360 controller as before. What it did plug in, it says in PadFeedback.
 */
enum GcPadKind : uint8_t
{
	kGcPadXbox360 = 0,
	kGcPadDualSense = 1,
	kGcPadDualShock4 = 2,
};

/** Which parts of a GcPadFeedback the game has set. */
enum GcPadFeedbackPart : uint8_t
{
	kGcFeedbackLightBar = 1 << 0,
	kGcFeedbackPlayerLights = 1 << 1,
	kGcFeedbackTriggers = 1 << 2,
};

/**
 * What the game sets on a DualSense or DualShock 4 the game computer plugged in for a player, for
 * the player's own controller (GcPacket::PadFeedback, kGcFeaturePadFeedback). The motors stay in
 * GcStatus' rumble, as for every controller; this is the rest.
 */
struct GcPadFeedback
{
	/** What is plugged in for this player there (GcPadKind): it may not be what the app asked for. */
	uint8_t kind = kGcPadXbox360;
	/** What the game has set (GcPadFeedbackPart bits); what it never set, the controller keeps its own. */
	uint8_t set = 0;
	std::array<uint8_t, 3> light_bar{};
	/** The DualSense's five player lights, bit 0 the leftmost. */
	uint8_t player_lights = 0;
	/** The adaptive triggers as a DualSense's output report has them: the mode, then ten parameters. */
	uint8_t trigger_left_mode = 0;
	std::array<uint8_t, 10> trigger_left{};
	uint8_t trigger_right_mode = 0;
	std::array<uint8_t, 10> trigger_right{};

	bool operator==(const GcPadFeedback &o) const
	{
		return kind == o.kind && set == o.set && light_bar == o.light_bar && player_lights == o.player_lights
			&& trigger_left_mode == o.trigger_left_mode && trigger_left == o.trigger_left
			&& trigger_right_mode == o.trigger_right_mode && trigger_right == o.trigger_right;
	}
	bool operator!=(const GcPadFeedback &o) const { return !(*this == o); }
};

/** One player's feedback in a PadFeedback packet: its index (0 is player 1), then the feedback. */
void WriteGcPadFeedback(ByteWriter &w, uint8_t pad, const GcPadFeedback &f);
bool ReadGcPadFeedback(ByteReader &r, uint8_t &pad, GcPadFeedback &f);

/** What GcPacket::Power asks for (kGcFeaturePower). */
enum GcPowerAction : uint8_t
{
	kGcPowerSleep = 1,
	kGcPowerRestart = 2,
	kGcPowerShutDown = 3,
};

/** What GcPacket::Launch asks for (kGcFeatureLaunch). */
enum GcLaunchOp : uint8_t
{
	/** Steam's installed games, for the app to show. */
	kGcLaunchList = 1,
	/** Steam's Big Picture (in Game Mode: Steam's library). */
	kGcLaunchBigPicture = 2,
	/** A Steam game by its app id (steam://rungameid/<id>). */
	kGcLaunchGame = 3,
};

/** A game Steam has installed on the game computer. */
struct GcGame
{
	uint32_t appid = 0;
	std::string name;
};

/** The most games one list says; the rest are left out (Steam's own tools are left out before). */
constexpr size_t kGcMaxGames = 2000;

/** What a game computer says about itself when it is looked for. */
struct GameComputerInfo
{
	GameComputerId id{};
	/** The computer's own name ("steamdeck"). */
	std::string name;
	/**
	 * What kind of computer, for its picture: "steamdeck", "steammachine", "tower", "minipc",
	 * "laptop", "macmini", "macbook", "imac", "macstudio", "pc" (unknown).
	 */
	std::string kind;
	/** "linux", "windows", "macos". */
	std::string system;
	uint16_t port = kGameComputerPort;
	/** The game it runs now, if it knows one. */
	std::string game;
	/** An app plays on it now. */
	bool busy = false;
	/** That app's name. */
	std::string busy_with;
	/** The app version of controltogether-host ("0.8.0"). */
	std::string version;
	/** It can put a newer version in its own place when a paired app asks (UpdateAsk); from 0.8.1. */
	bool updates = false;
	/**
	 * No game computer: the app is open on that computer, and controltogether-host does not run there
	 * (from 0.8.1, "host-type:App"; OpenAppAnswerer). Nothing can be paired or played on it.
	 */
	bool open_app = false;
	/** Its address, as the answer came from (filled in by the finder). */
	std::string address;
	/**
	 * From 0.9.7: its network adapters that wake it from sleep with a magic packet (Wake-on-LAN,
	 * Wi-Fi's WoWLAN), "aa:bb:cc:dd:ee:ff" each, at most kGameComputerMaxWake. Empty: it cannot be
	 * woken from afar (or does not say). "host-wake:" lines, which older apps pass over.
	 */
	std::vector<std::string> wake;
};

constexpr size_t kGameComputerMaxWake = 4;

/** "aa:bb:cc:dd:ee:ff" (or with "-") into its six bytes; false for anything else. */
bool ParseMacAddress(const std::string &text, std::array<uint8_t, 6> &mac);
/** The magic packet that wakes the adapter `mac`: six 0xFF, then the address sixteen times (102 bytes). */
std::vector<uint8_t> WakeOnLanPacket(const std::array<uint8_t, 6> &mac);
/**
 * Sends the magic packet for each of `macs` to each of `to` (broadcast addresses allowed, usually
 * port 9), from a socket of the right family; returns how many were sent. Asleep, the adapter
 * listens for it however it comes.
 */
size_t SendWakeOnLan(const std::vector<std::string> &macs, const std::vector<Address> &to);

/** The discovery request, as text. */
std::string GameComputerSearchText();
bool IsGameComputerSearch(const uint8_t *data, size_t size);
std::string GameComputerInfoText(const GameComputerInfo &info);
bool ParseGameComputerInfo(const uint8_t *data, size_t size, GameComputerInfo &out);
/**
 * What controltogether-host sends to the game computer port of its own computer when it cannot take the
 * port (0.8.1): an app answering searches there (OpenAppAnswerer) gives it up.
 */
std::string GameComputerYieldText();
bool IsGameComputerYield(const uint8_t *data, size_t size);
/** Whether an address is this computer's own (127.0.0.0/8, ::1). */
bool IsLoopbackAddress(const Address &address);
/**
 * Whether an address is one of a network of one's own and not of the internet: this computer's own,
 * link-local (169.254.0.0/16, fe80::/10), private (10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16,
 * fc00::/7) or a VPN's between one's own computers (100.64.0.0/10, Tailscale). An IPv4 address
 * counts the same when it is written as IPv6.
 */
bool IsHomeAddress(const Address &address);
/**
 * Where a game computer answers pairing if nothing else is set (GameComputerServerConfig::may_pair):
 * home addresses, and those of the IPv6 network this computer is in itself (the same /64, which an
 * app reaches it from at home when it was added by its name). Does not send anything.
 */
bool GcMayPairFrom(const Address &address);

/**
 * How often a game computer looks at what comes to pair it (a PairAsk, a PairStart), from one address
 * and from all together. What is over that gets no answer and costs nothing: an app sends it again
 * after a moment by itself.
 */
class GcPairGate
{
	public:
		enum Kind { Ask, Start };
		/** Whether this one is looked at; it counts then. */
		bool Take(Kind kind, const Address &from, uint64_t now_ms);

		/** So many at once, then one more every `every_ms`. */
		struct Pace
		{
			uint32_t at_once;
			uint32_t every_ms;
		};
		/** For each Kind. */
		static constexpr Pace kEach[2] = { { 5, 1000 }, { 5, 2000 } };
		static constexpr Pace kAll[2] = { { 20, 200 }, { 10, 500 } };

	private:
		/** For each Kind: until when what was taken fills the pace. */
		using Filled = std::array<uint64_t, 2>;
		Filled all{};
		std::map<std::array<uint8_t, 16>, Filled> each;
};

/** A wait in words, rounded up: "1 minute", "30 minutes", "21 hours". */
std::string GcWaitText(uint32_t seconds);

std::string GameComputerIdToString(const GameComputerId &id);
bool GameComputerIdFromString(const std::string &text, GameComputerId &id);
GameComputerId RandomGameComputerId();

/** Something on the game computer whose picture can be shared (PcSource::Target in the app). */
struct GameComputerTarget
{
	/** "" for the default (the whole main screen), else "window", "screen", "portal", "node", "test". */
	std::string kind;
	uint64_t handle = 0;
	std::string title;
	std::string app;
	uint32_t pid = 0;
	uint16_t width = 0;
	uint16_t height = 0;
	bool game = false;
	bool xbox = false;
	std::string token;
};

void WriteGameComputerTarget(ByteWriter &w, const GameComputerTarget &t);
bool ReadGameComputerTarget(ByteReader &r, GameComputerTarget &t);

// ------------------------------------------------------------------ pairing

/** A PIN of kGameComputerPinDigits digits. */
std::string RandomGameComputerPin();
bool ValidGameComputerPin(const std::string &pin);

/**
 * One side of CPace on X25519 (draft-irtf-cfrg-cpace): the generator is the point that
 * Elligator 2 maps a hash of the PIN and the ids to.
 */
struct GcPake
{
	Key scalar{};
	Key own_public{};
	Key generator{};

	/** @return false if the generator is unusable (practically never) */
	bool Start(const std::string &pin, const std::array<uint8_t, 16> &sid, const GameComputerId &app_id,
			const GameComputerId &host_id);
	/** The shared secret from the other side's public value; false if that value is unusable. */
	bool Finish(const Key &other_public, Key &shared) const;
};

/** Elligator 2 on Curve25519 (RFC 9380, map_to_curve_elligator2_curve25519): the u-coordinate for 32 bytes. */
bool GcElligator2(const uint8_t in[32], Key &u);

/** What both sides derive from the CPace secret: their proofs and the pair key. */
struct GcPairKeys
{
	Key confirm{};
	Key pair{};
	std::array<uint8_t, 32> transcript{};
};

GcPairKeys DeriveGcPairKeys(const Key &shared, const std::array<uint8_t, 16> &sid, const GameComputerId &app_id,
		const GameComputerId &host_id, const Key &app_public, const Key &host_public);
/** HMAC-SHA256 of a label, the transcript and `extra`, with the confirm key. */
std::array<uint8_t, 32> GcProof(const GcPairKeys &keys, const std::string &label, const std::vector<uint8_t> &extra = {});
bool SameBytes(const uint8_t *a, const uint8_t *b, size_t size);

Key DeriveGcHelloKey(const Key &pair_key);
Key DeriveGcWelcomeKey(const Key &pair_key);
SessionKeys DeriveGcSessionKeys(const Key &pair_key, const HandshakeNonce &app_nonce, const HandshakeNonce &gc_nonce);

// ------------------------------------------------------------------ the session's messages

struct GcHello
{
	HandshakeNonce nonce{};
	std::string app_name;
	std::string app_version;
	GameComputerTarget target;
	/** The picture's height (its width follows the shape), frames a second, bit rate (0: its own choice). */
	uint16_t height = 1080;
	uint8_t fps = 60;
	uint32_t kbps = 0;
	/** Controllers to plug in (1 to kGameComputerMaxPads); 0: watch only. */
	uint8_t pads = 1;
	/** Take over from another app that plays on it now. */
	bool take_over = false;
	/** From 1.0.0: what this app can do (GcFeature bits). Last: game computers before it do not read it. */
	uint32_t features = 0;
};

void WriteGcHello(ByteWriter &w, const GcHello &h);
bool ReadGcHello(ByteReader &r, GcHello &h);

/** What the game computer tells the app now and then, and in its Welcome. */
struct GcStatus
{
	uint16_t width = 0;
	uint16_t height = 0;
	uint8_t fps = 0;
	/** The window or screen shared. */
	std::string title;
	/** The game, if found. */
	std::string game;
	/** How many controllers are plugged in for the players; 0 with the reason below. */
	uint8_t pads = 0;
	/** Why there are no controllers (a driver missing, no access to uinput), in words. */
	std::string pads_problem;
	std::string encoder;
	/** Whether the sound is the game's alone, or everything but this. */
	std::string sound;
	/** What each controller's motors do now (0..255), left and right. */
	std::array<uint8_t, kGameComputerMaxPads> rumble_left{};
	std::array<uint8_t, kGameComputerMaxPads> rumble_right{};
	/**
	 * GcSwitching: the game computer switches between Game Mode and Desktop Mode and the session
	 * stays meanwhile; the app shows a screen of its own until the picture is back. Last in the
	 * message: apps before it do not read it.
	 */
	uint8_t switching = 0;
	/**
	 * GcMode: the mode it is in, where the app may switch it to the other one (SteamOS with its
	 * switch command); kGcModeNone where it cannot. After `switching`: apps before 0.9.7 do not
	 * read it, game computers before it do not send it.
	 */
	uint8_t mode = 0;
	/**
	 * From 0.9.8: 1 while Steam's own screens have the input in Game Mode (its home and library,
	 * or its menu, Quick Access or power menu over a game: gamescope's GAMESCOPE_FOCUSED_APP is
	 * Steam's 769), else 0. The app then holds the guests' controllers where the host keeps
	 * switching modes to itself. Last: apps before it do not read it, game computers before it
	 * do not send it.
	 */
	uint8_t steam_menu = 0;
	/**
	 * Read, never sent: the game computer takes remote desktop (GcPacket::Desktop), which came
	 * with steam_menu in 0.9.8. Its status carries that byte; older ones neither (they ignore
	 * Desktop packets). Apps say so instead of sending into nothing.
	 */
	bool takes_desktop = false;
	/**
	 * From 1.0.0: what this game computer can do (GcFeature bits). Last: apps before it do not
	 * read it, game computers before it do not send it (0).
	 */
	uint32_t features = 0;
};

/** What GcStatus::mode says, and what GcPacket::ModeSwitch asks for. */
enum GcMode : uint8_t
{
	kGcModeNone = 0,
	kGcModeGame = 1,
	kGcModeDesktop = 2,
};

/**
 * How long the app and the game computer wait while somebody at the game computer chooses on its
 * screen what to share (kGcSwitchingWaitsForChoice): enough to walk over to it.
 */
constexpr uint32_t kGcChoiceWaitMs = 180000;

/** What GcStatus::switching says. */
enum GcSwitching : uint8_t
{
	kGcNotSwitching = 0,
	kGcSwitchingToDesktop = 1,
	kGcSwitchingToGameMode = 2,
	/** In Desktop Mode, its screen sharing asks on its own screen what to share: somebody there chooses. */
	kGcSwitchingWaitsForChoice = 3,
	/** Switching, the mode it goes to not known yet. */
	kGcSwitchingModes = 4,
	/**
	 * Never sent by a game computer (1.0.0): the app's own while it comes back after a drop
	 * (kGcFeatureResume), told to its guests in the room's StreamInfo::gc_switching. Guests before it
	 * show their screen for switching modes meanwhile.
	 */
	kGcSwitchingReconnecting = 5,
};

void WriteGcStatus(ByteWriter &w, const GcStatus &s);
bool ReadGcStatus(ByteReader &r, GcStatus &s);

/**
 * HDR10's static metadata (SMPTE ST 2086 and the content light levels), as HEVC's SEI and
 * DXGI_HDR_METADATA_HDR10 have it. On the wire (GcPacket::HdrMeta) in this order: u16 x and y of
 * red, green, blue and the white point (0.00002 each), u32 the mastering display's most and
 * least light (0.0001 cd/m² each), u16 MaxCLL and MaxFALL (cd/m², 0: not known); 28 bytes.
 */
struct GcHdrMeta
{
	/** Red, green, blue. */
	std::array<uint16_t, 3> primary_x{};
	std::array<uint16_t, 3> primary_y{};
	uint16_t white_x = 0;
	uint16_t white_y = 0;
	uint32_t max_luminance = 0;
	uint32_t min_luminance = 0;
	uint16_t max_cll = 0;
	uint16_t max_fall = 0;

	bool operator==(const GcHdrMeta &o) const
	{
		return primary_x == o.primary_x && primary_y == o.primary_y && white_x == o.white_x && white_y == o.white_y
			&& max_luminance == o.max_luminance && min_luminance == o.min_luminance && max_cll == o.max_cll
			&& max_fall == o.max_fall;
	}
	bool operator!=(const GcHdrMeta &o) const { return !(*this == o); }
};

void WriteGcHdrMeta(ByteWriter &w, const GcHdrMeta &m);
bool ReadGcHdrMeta(ByteReader &r, GcHdrMeta &m);

/**
 * The picture's codec a game computer chooses: `app` is what the app can decode and wants
 * (GcHello::features), `own` what the game computer's encoders can do (kGcFeatureHevc,
 * kGcFeatureAv1, kGcFeatureHdr), `hdr_picture` whether its screen gives HDR now. HEVC before
 * AV1 (decoded on the graphics card nearly everywhere), H.264 where they share neither; HDR
 * only where both can and the screen is in HDR.
 */
VideoCodec ChooseGcCodec(uint32_t app, uint32_t own, bool hdr_picture);

/**
 * The smallest picture a game computer makes (its capture takes 360 lines at the least, 15 frames
 * a second is the least the app asks for, 1 Mbit/s): what an app that wants the controllers only
 * asks of a game computer that does not know kGcFeaturePadsOnly.
 */
constexpr uint16_t kGcSmallestHeight = 360;
constexpr uint8_t kGcSmallestFps = 15;
constexpr uint32_t kGcSmallestKbps = 1000;

/**
 * A Hello for the controllers only (kGcFeaturePadsOnly): the bit, and the smallest picture
 * (its whole screen) for a game computer without it.
 */
void GcAskPadsOnly(GcHello &hello);
/**
 * Whether a session is the controllers only: the app's Hello asks for it and the game computer
 * can (`gc_features`, what its status says). Then it starts no picture and no sound.
 */
bool GcPadsOnly(const GcHello &hello, uint32_t gc_features);

struct GcWelcome
{
	HandshakeNonce app_nonce{};
	HandshakeNonce gc_nonce{};
	uint32_t conn_id = 0;
	/**
	 * The picture's codec (from 1.0.0, ChooseGcCodec()): H.264, H.265, H.265 HDR, AV1 or AV1 HDR,
	 * a byte of VideoCodec's values. Apps before it read 1 as H.265 and anything else as H.264;
	 * they never get anything but H.264, since they say no kGcFeatureHevc or kGcFeatureAv1.
	 */
	VideoCodec codec = VideoCodec::H264;
	AudioHeader audio;
	GcStatus status;
	/** The game computer itself, as it is found (for an app that added it by hand). */
	GameComputerId id{};
	std::string name;
	std::string kind;
};

void WriteGcWelcome(ByteWriter &w, const GcWelcome &p);
bool ReadGcWelcome(ByteReader &r, GcWelcome &p);

/** A game computer's bit rate in kbit/s: what GcRate may ask for, and the app's own settings for it. */
constexpr uint32_t kGcMinKbps = 1000;
constexpr uint32_t kGcMaxKbps = 100000;
/** A bit rate an app asks for, within kGcMinKbps..kGcMaxKbps; 0 stays 0 (leave it as it is). */
uint32_t ClampGcKbps(uint32_t kbps);

/**
 * How long a game computer keeps a session whose app went quiet, for it to come back with a Hello
 * of its own (kGcFeatureResume): the controllers stay plugged in meanwhile. A little longer than
 * the app tries (kGcReconnectMs), counted from when it notices.
 */
constexpr uint32_t kGcResumeGraceMs = 65000;
/** How long the app tries to come back after a drop (kGcFeatureResume). */
constexpr uint32_t kGcReconnectMs = 60000;

/**
 * GcPacket::Rate (app -> gc, from 1.0.0), about twice a second to a game computer with kGcFeatureRate
 * or kGcFeatureParity: u32 the bit rate from now on (kbit/s, 0: leave the encoder as it is), u16 how
 * much of the picture got lost on the way lately (per thousand, before anything was sent again or
 * made from parity: FrameAssembler::LossPermille), u16 the round trip (ms). Later versions may add
 * to the end. The kbit/s count only with kGcFeatureRate on both sides, the loss is for the parity.
 */
struct GcRate
{
	uint32_t kbps = 0;
	uint16_t loss_permille = 0;
	uint16_t rtt_ms = 0;
};

void WriteGcRate(ByteWriter &w, const GcRate &rate);
bool ReadGcRate(ByteReader &r, GcRate &rate);

/**
 * GcPacket::Stats (gc -> app, from 1.0.0, kGcFeatureStats on both sides): what the encoder and the
 * sender see, once a second with the status. u32 target_kbps, u32 sent_kbps, u16 fps, u32 encode_us,
 * u32 frames, u32 resent, u8 parity_group; later versions may add to the end.
 */
struct GcStats
{
	/** The encoder's bit rate now (kbit/s). */
	uint32_t target_kbps = 0;
	/** What went out in the last second: the picture, its parity and what was sent again (kbit/s). */
	uint32_t sent_kbps = 0;
	/** Pictures sent in the last second. */
	uint16_t fps = 0;
	/** A picture's time in the encoder, on average lately (microseconds; 0: not known). */
	uint32_t encode_us = 0;
	/** Pictures sent since the session began. */
	uint32_t frames = 0;
	/** Fragments sent again since the session began. */
	uint32_t resent = 0;
	/** One parity packet for so many of a picture's fragments now; 0: none. */
	uint8_t parity_group = 0;
};

void WriteGcStats(ByteWriter &w, const GcStats &stats);
bool ReadGcStats(ByteReader &r, GcStats &stats);

/**
 * The bit rate the app asks its game computer for (kGcFeatureRate), from what it sees of the
 * picture on the way, in the manner of WebRTC's congestion control: it goes down at once when too
 * much gets lost before repairs, frames have to be given up, or the delay grows (a queue fills
 * somewhere before anything is lost); it grows slowly once the link has been clean for a while,
 * quickly far below where it went wrong last and carefully near it, and never past what the encoder
 * actually sends by more than half (a still picture tells nothing about the link). Fixed (not
 * adaptive): the chosen rate, only ever lowered by SetMaxKbps().
 *
 * Nothing here knows the time by itself: every call takes the app's clock, so that the tests can
 * play minutes in an instant.
 */
class GcRateControl
{
	public:
		struct Config
		{
			/** Adapts between min_kbps and max_kbps; else stays at max_kbps (the user's own rate). */
			bool adaptive = false;
			uint32_t min_kbps = 3000;
			uint32_t max_kbps = 15000;
			/** Where it starts (within min..max; 0: max). */
			uint32_t start_kbps = 0;
			/** How often it decides. */
			uint32_t interval_ms = 500;
			/** Lost on the way before repairs (per thousand): this much is too much, below clean_loss it may grow. */
			uint16_t overuse_loss_permille = 60;
			uint16_t clean_loss_permille = 20;
			/** Delay (ms) beyond the lowest of the last delay_window_ms: this much is a queue filling up. */
			uint32_t overuse_delay_ms = 40;
			uint32_t clean_delay_ms = 15;
			uint32_t delay_window_ms = 10000;
			/** After it went down, it does not grow for this long, and goes down again at most this often. */
			uint32_t hold_ms = 3000;
			uint32_t down_interval_ms = 1000;
			/** Down to this share (more when much is lost: 1 - loss / 2 at most). */
			double decrease = 0.85;
			/** Up by this share a second: far below where it went wrong last, and near it. */
			double fast_increase = 0.08;
			double slow_increase = 0.02;
		};

		/** What the app saw of the picture since the last Tick(). */
		struct Sample
		{
			/** Lost on the way before repairs, per thousand (FrameAssembler::LossPermille). */
			uint16_t loss_permille = 0;
			/**
			 * Whether loss_permille was measured anew since the last Tick(). A still picture sends too
			 * little to measure it, and an old measurement says nothing about now: only a fresh one
			 * lowers the rate (else a burst at the start kept it going down to the floor on a quiet
			 * desktop, starting the encoder anew each time).
			 */
			bool loss_fresh = true;
			/** What arrived (kbit/s). */
			uint32_t received_kbps = 0;
			/** Frames that had to be given up. */
			uint32_t frames_dropped = 0;
		};

		GcRateControl();
		explicit GcRateControl(const Config &config);

		/**
		 * A whole frame arrived at `arrival_ms` (the app's clock) that left the game computer at
		 * `capture_ms` (its own, AssembledFrame::capture_ms): for the delay. Frames that had to be
		 * repaired are left out (their delay is the repair's).
		 */
		void OnFrame(uint32_t capture_ms, uint64_t arrival_ms);
		/** Call regularly; true when the rate changed (then send it). */
		bool Tick(uint64_t now_ms, const Sample &sample);
		/** At most this from now on (a relay, guests); 0: the configured max again. Lowered at once. */
		void SetMaxKbps(uint32_t kbps);
		/**
		 * The host chose another bit rate while playing (the room panel): adapting between `min_kbps`
		 * and `max_kbps` from `start_kbps` (0: max), or fixed at `max_kbps`. Taken at once; a cap from
		 * SetMaxKbps() stays.
		 */
		void SetChosen(bool adaptive, uint32_t min_kbps, uint32_t max_kbps, uint32_t start_kbps);

		uint32_t TargetKbps() const { return target_kbps; }
		uint32_t MaxKbps() const;
		/** The delay beyond the lowest lately (ms): a queue on the way. */
		uint32_t QueueDelayMs() const { return queue_delay_ms; }
		uint32_t Decreases() const { return decreases; }

	private:
		Config config;
		uint32_t target_kbps = 0;
		uint32_t cap_kbps = 0;
		uint64_t last_tick_ms = 0;
		bool ticked = false;
		uint64_t hold_until_ms = 0;
		uint64_t next_down_ms = 0;
		/** Where it went wrong last (kbit/s), 0: never. */
		uint32_t last_overuse_kbps = 0;
		uint32_t decreases = 0;
		// The delay: the lowest one-way difference of each second, and of the frames since the last tick
		struct Lowest
		{
			uint64_t second = 0;
			uint32_t diff = 0;
		};
		std::vector<Lowest> lowest;
		bool tick_have = false;
		uint32_t tick_lowest = 0;
		uint32_t queue_delay_ms = 0;
};

/**
 * The datagram that carries a Hello or a TargetsAsk: type, version, the app's id in the clear,
 * then a handshake packet sealed with the hello key.
 */
bool SealGcHandshake(GcPacket type, const GameComputerId &app_id, const Key &hello_key, const std::vector<uint8_t> &payload,
		std::vector<uint8_t> &out);
/** Reads the app's id of such a datagram; then OpenGcHandshake() with that app's key. */
bool PeekGcHandshake(const uint8_t *data, size_t size, GcPacket &type, uint8_t &version, GameComputerId &app_id);
bool OpenGcHandshake(const Key &hello_key, const uint8_t *data, size_t size, std::vector<uint8_t> &payload);

// ------------------------------------------------------------------ the game computer's side

/** What the service keeps about one paired app. */
struct GcPairedApp
{
	GameComputerId id{};
	std::string name;
	Key key{};
};

struct GameComputerServerConfig
{
	uint16_t port = kGameComputerPort;
	/** What it answers to a search; id, name, kind and system stay, game and busy are filled in. */
	GameComputerInfo info;
	/** The paired app with this id, if there is one. Called on the network thread. */
	std::function<bool(const GameComputerId &app, GcPairedApp &out)> find_app;
	/**
	 * An app asks to pair: show a PIN (opening one if none is up). Returns whether it was shown
	 * on the screen, and how many seconds it has left (0: none could be opened).
	 */
	std::function<void(const std::string &app_name, bool &shown, uint32_t &seconds_left)> open_pin;
	/**
	 * The PIN that is up, taking one of its tries for an app at `from`; false if none is up.
	 * `no_tries` says that one was up but has used all of them.
	 */
	std::function<bool(const Address &from, std::string &pin, bool &no_tries)> take_pin_try;
	/**
	 * After open_pin opened none, or take_pin_try had no tries: how many seconds until a new PIN can
	 * open (0: at once). The app says it. Unset: at once.
	 */
	std::function<uint32_t()> pin_wait;
	/** Whether what comes from this address may pair; what may not gets no answer. Unset: GcMayPairFrom(). */
	std::function<bool(const Address &from)> may_pair;
	/** An app has paired: keep it. The PIN is used up. */
	std::function<void(const GcPairedApp &app)> on_paired;
	/** The windows and screens there are to share. */
	std::function<std::vector<GameComputerTarget>()> list_targets;
	/**
	 * A paired app wants to play: start the picture, then call AcceptSession() or RejectSession()
	 * (from any thread). Until then the app hears that it is waiting.
	 */
	std::function<void(const GcPairedApp &app, const GcHello &hello)> on_session_request;
	/** The players' controllers (one per plugged controller, the app's own first). */
	std::function<void(const std::vector<PadState> &pads)> on_pads;
	/**
	 * Which controller each player holds (a GcPadKind each, players in order), when the app says it
	 * first and whenever it changes; before on_pads with the same packet. Only for an app whose
	 * Hello has kGcFeaturePadPlayStation. On the network thread.
	 */
	std::function<void(const std::vector<uint8_t> &kinds)> on_pad_kinds;
	/**
	 * The app asks it to sleep, restart or shut down (a GcPowerAction), once per request; answer with
	 * AnswerPower(). Only for an app whose Hello has kGcFeaturePower; unset: it is never asked.
	 * On the network thread.
	 */
	std::function<void(uint32_t request, uint8_t action)> on_power;
	/**
	 * The app asks for Steam's games or to start something (a GcLaunchOp; `appid` for a game), once
	 * per request; answer with SendGames() or AnswerLaunch(). Only for an app whose Hello has
	 * kGcFeatureLaunch. On the network thread.
	 */
	std::function<void(uint32_t request, uint8_t op, uint32_t appid)> on_launch;
	/** A key frame, for the app to start decoding again. */
	std::function<void()> on_keyframe_request;
	/** The app asks to switch to Game Mode or Desktop Mode (a GcMode). On the network thread. */
	std::function<void(uint8_t mode)> on_mode_switch;
	/**
	 * One Opus frame of the app's microphone (GcPacket::Mic), in order (late ones are left out);
	 * only while the app's Hello and the status both have kGcFeatureMic. On the network thread.
	 */
	std::function<void(const uint8_t *data, size_t size)> on_mic;
	/**
	 * Remote desktop: the pointer to state.x/state.y over the shared picture, these buttons and
	 * keys held, scrolled by wheel_y/wheel_x since the last; `gone`: let go of everything. On the
	 * network thread.
	 */
	std::function<void(const KeyMouseState &state, int wheel_y, int wheel_x, bool gone)> on_desktop;
	/**
	 * The app asks for another bit rate (kGcFeatureRate), within kGcMinKbps..kGcMaxKbps: the encoder
	 * takes it from now on. Only when it changed. With what the app lost of the picture lately (‰,
	 * GcRate::loss_permille): a lower rate because of loss is wanted at once, one because of delay
	 * or a higher one can wait (an encoder that starts anew for it costs a key frame). On the network
	 * thread. Without it, the game computer does not say kGcFeatureRate.
	 */
	std::function<void(uint32_t kbps, uint16_t loss_permille)> on_rate;
	/** The session ended (the app left, went quiet, or another took over). */
	std::function<void(const std::string &why)> on_session_end;
	/**
	 * A paired app asks it to update (UpdateAsk). Answers at once, on the network thread; the
	 * update itself happens elsewhere. Without it the answer is Cannot.
	 */
	std::function<GcUpdateAnswer(const GcPairedApp &app, std::string &text)> on_update_request;
	std::function<void(const std::string &line)> on_log;
	/** The app counts as gone after this long without a packet. */
	uint32_t app_timeout_ms = 6000;
	/**
	 * An app that can come back (kGcFeatureResume on both sides) is waited for this long once it went
	 * quiet: the session stays, the controllers stay plugged in (with nothing pressed), the picture
	 * waits; its Hello with take_over and the same picture takes the session back.
	 */
	uint32_t resume_grace_ms = kGcResumeGraceMs;
	/**
	 * What this library does for it of the GcFeature bits (said in every GcStatus, together with
	 * what the status itself says): coming back, parity, its stats, and the rate where on_rate is
	 * set. The tests leave bits out to play an older game computer.
	 */
	uint32_t features = kGcFeatureResume | kGcFeatureParity | kGcFeatureRate | kGcFeatureStats;
	/** Simulated loss of what it sends, for the tests. */
	double simulated_loss = 0.0;
};

class GameComputerServer
{
	public:
		explicit GameComputerServer(const GameComputerServerConfig &config);
		~GameComputerServer();
		GameComputerServer(const GameComputerServer &) = delete;
		GameComputerServer &operator=(const GameComputerServer &) = delete;

		bool Start(std::string *error);
		void Stop();
		uint16_t Port() const;

		/** The game it runs now, for the search answers. */
		void SetGame(const std::string &game);
		/** Its adapters that wake it (GameComputerInfo::wake), for the search answers. */
		void SetWake(const std::vector<std::string> &wake);

		/**
		 * The session asked for (on_session_request) can start: this is what it gets, the picture
		 * in `codec` (ChooseGcCodec(): never one the app did not ask for). False if nobody waits
		 * for it any more (the app gave up): then stop what was started for it.
		 */
		bool AcceptSession(const GcStatus &status, const AudioHeader &audio, VideoCodec codec = VideoCodec::H264);
		void RejectSession(GcRejectReason reason, const std::string &text);
		/** Ends the session, telling the app why. */
		void EndSession(GcByeReason reason, const std::string &text);
		bool InSession() const;
		/** The app that plays now (empty if none). */
		std::string SessionAppName() const;

		/**
		 * One access unit, Annex B (AV1: its OBUs, a key frame with the sequence header in front).
		 * Before each key frame of an HDR picture the HdrMeta goes out, where SetHdrMeta() gave one.
		 * From any thread.
		 */
		void PushVideo(const uint8_t *data, size_t size);
		/** HDR10's metadata of the picture from now on (null: none), for an app that asked for HDR. From any thread. */
		void SetHdrMeta(const GcHdrMeta *meta);
		/** One Opus frame. From any thread. */
		void PushAudio(const uint8_t *data, size_t size);
		/** What the game makes controller `pad` do (0..255). From any thread. */
		void SetRumble(size_t pad, uint8_t left, uint8_t right);
		/**
		 * What is plugged in for player `pad` and what the game sets on it (PadFeedback): sent at
		 * once when it changes, and every second, to an app with kGcFeaturePadFeedback. Pads not
		 * set since the session started are not told. From any thread.
		 */
		void SetPadFeedback(size_t pad, const GcPadFeedback &feedback);
		/** Player `pad` is unplugged: it is told no more. */
		void ClearPadFeedback(size_t pad);
		/** The answer to on_power: `doing` it now (then end the session, GcByeReason::Power), or why not. */
		void AnswerPower(uint32_t request, uint8_t action, bool doing, const std::string &text);
		/** The answer to on_launch for kGcLaunchBigPicture and kGcLaunchGame. */
		void AnswerLaunch(uint32_t request, uint8_t op, bool ok, const std::string &text);
		/** The answer to on_launch for kGcLaunchList: Steam's games, or why there are none (`problem`). */
		void SendGames(uint32_t request, const std::vector<GcGame> &games, const std::string &problem);
		/** The picture's size, the game, the controllers: sent to the app now and every second. */
		void SetStatus(const GcStatus &status);
		/**
		 * While the session starts: what it waits for (a GcSwitching, 0 for the picture), told to
		 * the app in its Waiting answers. Back to 0 with the next session.
		 */
		void SetWaitingFor(uint8_t switching);
		/** A paired app was removed: if it is the one playing, its session ends. */
		void Unpaired(const GameComputerId &app);
		/**
		 * What the encoder does now, for the app's Stats (kGcFeatureStats): its bit rate (kbit/s) and a
		 * picture's time in it (microseconds, 0: not known). From any thread.
		 */
		void SetEncoderStats(uint32_t target_kbps, uint32_t encode_us);

		struct Stats
		{
			uint64_t video_frames = 0;
			uint64_t video_fragments = 0;
			uint64_t retransmitted = 0;
			uint64_t audio_frames = 0;
			uint64_t keyframe_requests = 0;
			uint64_t pads_packets = 0;
			/** Parity packets sent (kGcFeatureParity), and the group they are for now (0: none). */
			uint64_t parity_packets = 0;
			uint32_t parity_group = 0;
			/** The bit rate the app asked for last (kGcFeatureRate; 0: none). */
			uint32_t rate_kbps = 0;
			/** Stats packets sent (kGcFeatureStats). */
			uint64_t stats_packets = 0;
			/** Times the app went quiet and the session waited for it, and times it came back. */
			uint64_t suspended = 0;
			uint64_t resumed = 0;
			uint64_t hdr_meta_sent = 0;
			uint64_t mic_frames = 0;
		};
		Stats GetStats() const;

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

// ------------------------------------------------------------------ the app's side

/**
 * Asks the given addresses (broadcast addresses too: the app lists its networks' own) who is a
 * game computer, for `timeout_ms`. Answers from the same game computer under several addresses
 * count once (the first). With `gap_ms` they are asked one after the other, that far apart and once
 * each (a phone's search address by address), and `timeout_ms` counts from the last.
 */
std::vector<GameComputerInfo> FindGameComputers(const std::vector<Address> &to, uint32_t timeout_ms, uint32_t gap_ms = 0);

/**
 * The app's answer to a search while its computer is no game computer (0.8.1): it holds the game
 * computer port and answers "the app is open here" (GameComputerInfo::open_app). When controltogether-host
 * of this computer asks for the port (GameComputerYieldText, from a loopback address only), it
 * gives the port up at once and calls on_yield; it answers nothing else.
 */
class OpenAppAnswerer
{
	public:
		OpenAppAnswerer() = default;
		~OpenAppAnswerer();
		OpenAppAnswerer(const OpenAppAnswerer &) = delete;
		OpenAppAnswerer &operator=(const OpenAppAnswerer &) = delete;

		/** Takes the port and answers from now on; false when the port is taken (controltogether-host runs). */
		bool Start(const GameComputerInfo &info, uint16_t port, std::string *error);
		void Stop();
		bool Running() const { return running; }
		uint16_t Port() const { return socket.LocalPort(); }
		/** Called on its own thread when it gave the port up to controltogether-host. Set before Start. */
		std::function<void()> on_yield;

	private:
		void Run();
		UdpSocket socket;
		GameComputerInfo info;
		std::thread thread;
		std::atomic<bool> running{false};
};

/**
 * Asks an app that answers searches on this computer's `port` (OpenAppAnswerer) to give the port up:
 * for controltogether-host, when it cannot take it. Waits up to `wait_ms` for the port to be free.
 */
bool AskOpenAppForPort(uint16_t port, uint32_t wait_ms);

struct GcPinAsk
{
	bool answered = false;
	bool shown = false;
	/** 0: no PIN is up, and none can be opened now. */
	uint32_t seconds_left = 0;
	/** Too many tries to pair with it went wrong: a new PIN opens after this long (from 1.4.7; 0 from older ones). */
	uint32_t wait_seconds = 0;
};

/** Asks the game computer to show a PIN (PairAsk). */
GcPinAsk AskGameComputerForPin(const Address &to, const GameComputerId &app_id, const std::string &app_name,
		uint32_t timeout_ms);

enum class GcPairResult
{
	Paired,
	WrongPin,
	NoPin,
	NoTriesLeft,
	NoAnswer,
	Failed
};

struct GcPairOutcome
{
	GcPairResult result = GcPairResult::Failed;
	Key key{};
	/** The game computer, as it says in PairDone. */
	GameComputerId host_id{};
	std::string name;
	std::string kind;
	/** With NoTriesLeft: a new PIN opens after this long (as GcPinAsk::wait_seconds). */
	uint32_t wait_seconds = 0;
};

/** Pairs with the PIN the game computer shows. `host_id` as it was found. */
GcPairOutcome PairWithGameComputer(const Address &to, const GameComputerId &app_id, const std::string &app_name,
		const GameComputerId &host_id, const std::string &pin, uint32_t timeout_ms);

/** The windows and screens a paired game computer can share; false without an answer. */
bool ListGameComputerTargets(const Address &to, const GameComputerId &app_id, const Key &pair_key,
		std::vector<GameComputerTarget> &out, uint32_t timeout_ms, std::string *error);

/**
 * Asks a paired game computer that says it can (GameComputerInfo::updates) to update once
 * nobody plays on it. False without an answer (`error`: "not paired", "no answer").
 */
bool AskGameComputerToUpdate(const Address &to, const GameComputerId &app_id, const Key &pair_key,
		GcUpdateAnswer &answer, std::string &text, uint32_t timeout_ms, std::string *error);

struct GameComputerClientConfig
{
	Address address;
	GameComputerId app_id{};
	Key pair_key{};
	GcHello hello;
	/** How long to wait for the Welcome (a computer may first ask its user what to share). */
	uint32_t connect_timeout_ms = 90000;
	/** Gives up when it does not even hear a Waiting for this long. */
	uint32_t first_answer_timeout_ms = 4000;
	uint32_t timeout_ms = 6000;
	FrameAssembler::Config assembler;
	/**
	 * Coming back after a drop, where both sides can (kGcFeatureResume in hello.features and in the
	 * game computer's status): after reconnect_after_ms without a packet it asks again with its Hello
	 * (take_over, the same picture) every reconnect_interval_ms, for up to reconnect_ms; only then
	 * the session ends (GcEnd::Timeout). With an older game computer timeout_ms ends it, as before.
	 */
	uint32_t reconnect_after_ms = 3000;
	uint32_t reconnect_interval_ms = 1500;
	uint32_t reconnect_ms = kGcReconnectMs;
	/**
	 * The bit rate it asks for (kGcFeatureRate on both sides): adaptive between min and max, or the
	 * user's own (max). hello.kbps is where it starts.
	 */
	GcRateControl::Config rate;
};

enum class GcEnd
{
	/** The game computer ended it (GcByeReason in the text's place, see `bye`). */
	Bye,
	/** Nothing arrived for a while. */
	Timeout,
};

struct GameComputerClientCallbacks
{
	/** One whole frame, in order (FrameAssembler), from the network thread. */
	std::function<void(const AssembledFrame &frame)> on_video;
	/** One Opus frame. */
	std::function<void(const uint8_t *data, size_t size)> on_audio;
	/** The picture's size changed, the game, the controllers, the motors. */
	std::function<void(const GcStatus &status)> on_status;
	/**
	 * What is plugged in for a player there and what the game sets on it (kGcFeaturePadFeedback):
	 * on every PadFeedback, for each player it describes (0 is player 1).
	 */
	std::function<void(uint8_t pad, const GcPadFeedback &feedback)> on_pad_feedback;
	/** The answer to Power(): it does it now (the session ends with GcByeReason::Power), or why not. */
	std::function<void(uint8_t action, bool doing, const std::string &text)> on_power;
	/** The answer to Launch() for Big Picture or a game. */
	std::function<void(uint8_t op, bool ok, const std::string &text)> on_launch;
	/** The answer to ListGames(), once it is whole: Steam's games, or why there are none. */
	std::function<void(const std::vector<GcGame> &games, const std::string &problem)> on_games;
	/** HDR10's metadata, before each key frame of an HDR picture (GcPacket::HdrMeta). */
	std::function<void(const GcHdrMeta &meta)> on_hdr_meta;
	std::function<void(GcEnd end, GcByeReason bye, const std::string &text)> on_end;
	/**
	 * The link dropped and it tries to come back (true), or it is back (false; on_status follows with
	 * what the game computer says now). kGcFeatureResume on both sides only.
	 */
	std::function<void(bool reconnecting)> on_reconnecting;
};

/** What the app sees of the link to its game computer (GameComputerClient::LinkStats()). */
struct GcLinkStats
{
	uint32_t rtt_ms = 0;
	/** All that arrived of the picture in the last second (kbit/s). */
	uint32_t received_kbps = 0;
	/** Lost on the way before repairs, per thousand (FrameAssembler::LossPermille). */
	uint16_t loss_permille = 0;
	/** Whole pictures handed out in the last second. */
	uint16_t fps = 0;
	/** Frames given up on, fragments made from parity, fragments asked for again: since the start. */
	uint64_t frames_dropped = 0;
	uint64_t parity_recovered = 0;
	uint64_t nacked = 0;
	/** What it asks the game computer for (kbit/s; 0: the game computer's own choice). */
	uint32_t target_kbps = 0;
	uint32_t queue_delay_ms = 0;
	bool reconnecting = false;
	uint32_t reconnects = 0;
	/** The game computer's own Stats (kGcFeatureStats), once one came. */
	bool have_gc = false;
	GcStats gc;
};

class GameComputerClient
{
	public:
		explicit GameComputerClient(const GameComputerClientConfig &config);
		~GameComputerClient();
		GameComputerClient(const GameComputerClient &) = delete;
		GameComputerClient &operator=(const GameComputerClient &) = delete;

		/**
		 * The handshake; blocks until the Welcome, a Reject or the time is up. `on_waiting` is
		 * called when the game computer says it is starting the picture, and again when what it
		 * waits for changes (a GcSwitching: 0 for the picture, kGcSwitchingWaitsForChoice while
		 * somebody there has to choose what to share).
		 */
		bool Connect(std::string *error, GcRejectReason *reject = nullptr,
			std::function<void(uint8_t waiting_for)> on_waiting = {});
		void CancelConnect();
		const GcWelcome &Welcome() const;
		void Start(const GameComputerClientCallbacks &callbacks);
		void Stop();

		/** Every player's controller, the app's own first; sent at once and again regularly. */
		void SetPads(const std::vector<PadState> &pads);
		/**
		 * As SetPads(), with the controller each player holds (a GcPadKind each), which a game
		 * computer with kGcFeaturePadPlayStation plugs in for them.
		 */
		void SetPads(const std::vector<PadState> &pads, const std::vector<uint8_t> &kinds);
		/** What the game computer can do: GcStatus::features of its Welcome, and of every status since. */
		uint32_t Features() const;
		/**
		 * Asks it to sleep, restart or shut down (a GcPowerAction); on_power answers. False, and
		 * nothing sent, where it cannot (no kGcFeaturePower) or the session has not started.
		 */
		bool Power(uint8_t action);
		/** Asks for Steam's games there; on_games answers. False where it cannot (kGcFeatureLaunch). */
		bool ListGames();
		/** Starts Big Picture or a game (kGcLaunchBigPicture, kGcLaunchGame with its app id); on_launch answers. */
		bool Launch(uint8_t op, uint32_t appid = 0);
		/** Asks for a key frame (a guest starts decoding). */
		void RequestKeyframe();
		/** Asks the game computer to switch to Game Mode or Desktop Mode (a GcMode; see GcStatus::mode). */
		void SwitchMode(uint8_t mode);
		/**
		 * Remote desktop: what controls the game computer holds and where its pointer is
		 * (KeyMouseState::absolute; the wheel as running totals), or `gone` to let go (the wheel's
		 * totals stay as they were, so that the next steps count from them).
		 */
		void SetDesktop(const KeyMouseState &state, bool gone);
		/**
		 * The same, as a DesktopPointer gives it (desktop.h): the wheel moved by wheel_y/wheel_x
		 * since the last, the client keeping the totals.
		 */
		void MoveDesktop(const KeyMouseState &state, int wheel_y, int wheel_x);
		/** Remote desktop: lets go of every key and button there. */
		void LetGoDesktop();
		/**
		 * Whether the game computer takes this app's microphone: both said kGcFeatureMic (the
		 * Hello, its latest status).
		 */
		bool TakesMic() const;
		/** One Opus frame of the host's microphone (48 kHz, one channel, 20 ms); only where TakesMic(). Any thread. */
		void SendMic(const uint8_t *data, size_t size);
		uint32_t RttMs() const;
		FrameAssembler::Stats VideoStats() const;
		/** The bit rate, loss, round trip and frame rate as they are now, and the game computer's Stats. */
		GcLinkStats LinkStats() const;
		/** At most this bit rate from now on (a relay or guests); 0: the user's own again. */
		void SetMaxKbps(uint32_t kbps);
		/** The host chose another bit rate while playing (GcRateControl::SetChosen); the game computer hears it at once (kGcFeatureRate). */
		void SetChosenKbps(bool adaptive, uint32_t min_kbps, uint32_t max_kbps, uint32_t start_kbps);
		/** The GcFeature bits both sides have (from the Welcome and each status). */
		uint32_t SharedFeatures() const;
		/** For the tests: nothing goes out and nothing that comes is taken for this long, as on a link that drops. */
		void SimulateDrop(uint32_t ms);

	private:
		struct Private;
		std::unique_ptr<Private> d;
};

} // namespace coplay

#endif // COPLAY_GAMECOMPUTER_H
