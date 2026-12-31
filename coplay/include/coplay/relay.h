// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_RELAY_H
#define COPLAY_RELAY_H

/*
 * A relay: a small program that a host runs on a server of its own, for when
 * the upload at home cannot carry the session to every guest.
 *
 * Toward the guests the relay is the host. They send their Hello to it, and it
 * seals and opens their packets with the keys of their own connection, exactly
 * as a host does (protocol.h); guests in a web browser connect to it over WebRTC
 * (web.h). Toward the real host it keeps one connection, the trunk. What every
 * guest gets (picture, sound, controller feedback, voices, webcams) goes up the
 * trunk once and the relay hands it to each guest; what the guests send comes
 * down the trunk to the host, marked with who sent it. Whatever a host decides
 * (who gets in, at which place, the session state, the chat) stays with the
 * host: the relay passes packets on and keeps nothing but the connections, and a
 * few seconds of picture to send again what a guest has lost.
 *
 * A relay serves many sharing sessions at once, each through a trunk of its own;
 * a guest belongs to the session whose invite opens its Hello, and a host reaches
 * only the guests of its own session.
 *
 * The relay link. A relay has an identity, an X25519 key pair it makes on its first
 * start, and prints a link with its address and the public half:
 *
 *     psrpt-relay://203.0.113.7:9410/<public key, 32 bytes base64url>?key=<access key>
 *
 * A host pastes it into the app. Only the relay with that identity can answer a
 * host, and each connection is sealed with keys of its own: a relay that many hosts
 * use shows none of them another's session. The relay's side of the key agreement is
 * its identity, so those keys are as secret as the relay's private key (identity.key),
 * also those of earlier connections: there is no forward secrecy. The access key
 * is optional: a relay may take any host that has its link ("open"), or only hosts
 * with one of the access keys it keeps; whoever runs it makes and revokes those.
 * The access key goes to the relay inside the sealed hello and nowhere else. The
 * relay learns the invite's key of each session over the trunk, from the host: it
 * needs it to let guests in.
 *
 * The trunk. Datagrams like those of protocol.h, with types of their own:
 *
 *     RelayHello    host -> relay: the header, then the host's ephemeral X25519 public
 *                   key (32), then the payload sealed with HKDF(shared, "psrpt relay hello")
 *                   where shared = X25519(ephemeral, identity):
 *                   host nonce (16), kRelayVersion, kProtocolVersion, the host's sharing
 *                   session (u64), the access key (Str8, empty for none)
 *     RelayWelcome  relay -> host, sealed with HKDF(shared, "psrpt relay welcome"):
 *                   host nonce, relay nonce (16), trunk id (u32), kRelayVersion,
 *                   kProtocolVersion, flags (TrunkFlags), the relay's version (Str8)
 *     RelayRefuse   relay -> host, sealed like RelayWelcome:
 *                   host nonce, reason (TrunkRefusal), kRelayVersion, kProtocolVersion, the relay's version,
 *                   then the reason again in full (TrunkRefusal; earlier relays send none): where it
 *                   is newer than an app may know, `reason` is the nearest older one (OlderAppsRefusal())
 *     RelayData     both ways, sealed with keys for each direction derived from the
 *                   shared secret and both nonces; conn_id is the trunk id
 *
 * A hello carries nothing fresh: somebody who copied one off the network can send
 * it again. So answering it changes nothing yet; the connection becomes the trunk
 * (and replaces an earlier one) only with the host's first RelayData under the new
 * keys, which only the host that sent that hello can seal. Likewise a guest's Hello
 * is answered only until the guest has sent its first sealed packet.
 *
 * Every RelayData holds one message (TrunkMessage), whose first byte says what it
 * is. Its datagrams may be a little larger than those to the guests
 * (kTrunkMaxDatagram): a message carries a guest's packet with a few bytes in front.
 *
 * The relay understands as little of the guests' packets as it can: their header
 * and seal, the handshake (Hello, Welcome, Reject, Waiting; of a Hello the player's id
 * and whether it has a viewer queue's ticket, to know who goes first while many come),
 * video fragments and Nack (to answer the guests' requests for lost fragments itself),
 * and the numbers of webcam pictures (to pass on no more of them than the host takes).
 * Whatever else the host and its guests say to each other passes through as it is, so
 * that new packets and new fields need no new relay. A change to the parts it does
 * understand needs a new kRelayVersion.
 */

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "crypto.h"
#include "media.h"
#include "protocol.h"
#include "socket.h"
#include "stun.h"
#include "video.h"
#include "web.h"

namespace coplay {

/** What the trunk speaks; a relay and a host have to agree on it, and on kProtocolVersion. */
constexpr uint8_t kRelayVersion = 1;
/** The largest datagram on the trunk: a guest's largest packet, with room for a few bytes in front. */
constexpr size_t kTrunkMaxDatagram = 1300;
constexpr size_t kTrunkMaxPayload = kTrunkMaxDatagram - kHeaderSize - kTagSize;
/** A relay's port for guests in a web browser, when nothing else is said: the one after its own. */
constexpr uint16_t kRelayWebPortOffset = 1;

constexpr PacketType kRelayHello = static_cast<PacketType>(0x60);
constexpr PacketType kRelayWelcome = static_cast<PacketType>(0x61);
constexpr PacketType kRelayRefuse = static_cast<PacketType>(0x62);
constexpr PacketType kRelayData = static_cast<PacketType>(0x63);

enum TrunkFlags : uint8_t
{
	/** The relay takes guests in a web browser. */
	kTrunkWeb = 1 << 0,
	/** And only while the invite is the one their connection was opened with: a browser's Hello names no key. */
	kTrunkWebByInvite = 1 << 1
};

enum class TrunkRefusal : uint8_t
{
	/** The relay speaks another kRelayVersion or kProtocolVersion: one of the two needs updating. */
	Version = 1,
	/** Another sharing session uses the relay right now. */
	Busy = 2,
	/** The relay takes only hosts with an access key, and none came. */
	KeyNeeded = 3,
	/** The access key is not (or no longer) one of the relay's. */
	KeyRefused = 4,
	/** The access key has run out (RelayAccessKey::expires). */
	KeyExpired = 5,
	/** The relay serves as many sessions as it takes right now. */
	Full = 6,
	/**
	 * The sessions of this access key sent their share for this month to their guests
	 * (RelayConfig::key_month_bytes): no relay for it until the 1st of the next month (UTC).
	 * Apps built before it came do not know it; they get KeyExpired (OlderAppsRefusal()).
	 */
	KeyOverShare = 7
};

/**
 * What a refusal is for an app that does not know it yet: the nearest older reason, which goes in
 * the first reason byte of a RelayRefuse. A reason an app does not know reads as "another version".
 */
constexpr TrunkRefusal OlderAppsRefusal(TrunkRefusal reason)
{
	return reason == TrunkRefusal::KeyOverShare ? TrunkRefusal::KeyExpired : reason;
}

enum class TrunkMessage : uint8_t
{
	// host -> relay
	/** u32 number, the invite's key (16): sent twice a second; answered with KeepaliveAck. */
	Keepalive = 0x01,
	/** u32 peer, then a guest's packet: type (u8) and payload. */
	Frame = 0x02,
	/** u64 places (bit n: the guest at place n), then type and payload: for every guest named. */
	Fanout = 0x03,
	/**
	 * u32 peer, u8 place, then a Welcome's payload as a browser gets it (no nonces). The relay
	 * puts in the nonces and the connection's id of a guest in the app, and seals it.
	 */
	Welcome = 0x04,
	/** u32 peer: the host is done with this guest (after the goodbye it sent). */
	Close = 0x05,
	/** Str16: a note a browser left at the meeting point (web.h), as it is. */
	WebOffer = 0x06,
	/** The host stops sharing; its goodbyes to the guests went out before. */
	End = 0x07,

	// relay -> host
	/** u32 number of the keepalive, u16 guests, flags (TrunkFlags). */
	KeepaliveAck = 0x81,
	/**
	 * u32 peer, u8 flags (1: in a web browser), Str8 where it is ("203.0.113.7:54321"),
	 * u8 the protocol version it speaks, then its Hello's payload. Sent for every Hello
	 * until the host has answered with a Welcome.
	 */
	Hello = 0x82,
	/** u32 peer, then the guest's packet: type and payload. */
	Packet = 0x83,
	/** u32 peer: the guest is gone (its browser's connection ended, or it went silent). */
	Gone = 0x84,
	/** Str16: what the host is to leave at the meeting point for browsers on their way in; empty for nothing. */
	WebAnswers = 0x85,
	/** u32 peer: this guest's browser keeps falling behind the picture (HostCallbacks::on_guest_behind). */
	Behind = 0x86,
	/**
	 * The access key of this session may no longer be used: the trunk is gone, and its guests with
	 * it. Then u8 why (TrunkRefusal): KeyRefused (revoked; also when nothing follows, from earlier
	 * relays) or KeyOverShare (its share for the month is used up). Earlier apps read no further: revoked.
	 */
	Revoked = 0x87,
	/** u32 peer: this guest keeps asking for more of the picture again than its budget (ResendBudget); for the host's log. */
	KeepsAsking = 0x88,
};

/** What a host needs to use a relay: its link (the header of this file). */
struct RelayLink
{
	/** A name or an address, as guests and the host reach the relay. Empty: no relay. */
	std::string host;
	uint16_t port = kDefaultPort;
	/** The relay's identity, the public half: only that relay can answer. */
	Key identity{};
	/** An access key the relay's owner gave; empty for an open relay. */
	std::string access;

	bool Valid() const { return !host.empty(); }
};

std::string EncodeRelayLink(const RelayLink &link);
bool DecodeRelayLink(const std::string &text, RelayLink &link, std::string *error);
/** A 32-byte key in text form, as in a link and the relay's files: base64url. */
std::string RelayKeyToString(const Key &key);
bool RelayKeyFromString(const std::string &text, Key &key);

/** A relay's identity, or a host's key for one hello: an X25519 key pair. */
bool MakeRelayKeyPair(Key &private_key, Key &public_key);
bool RelayPublicKey(const Key &private_key, Key &public_key);
/** X25519; false for a public key that gives nothing secret. */
bool RelayAgree(const Key &own_private, const Key &other_public, Key &shared);

/** A new access key: 16 random bytes, base64url. */
std::string MakeRelayAccessKey();
/**
 * What may be an access key: a plain one of the relay's own list (16 to 64 characters of
 * base64url), or a signed supporter key ("psrpt-s1." payload "." signature, base64url).
 */
bool ValidRelayAccessKey(const std::string &text);
/** Whether a key is in the form of a signed supporter key (it says nothing about its signature). */
bool IsSupporterKey(const std::string &text);

/**
 * What the check of a signed supporter key says. Signed keys are the project's: one key a
 * supporter uses everywhere, made with the project's key tool and checked with its public key,
 * so that a relay needs no list of them (only of the ones revoked).
 */
struct RelayKeyCheck
{
	bool valid = false;
	/** Why not: KeyRefused (malformed, wrong signature, unknown version) or KeyExpired. */
	TrunkRefusal refusal = TrunkRefusal::KeyRefused;
	/** The key's id (16 hex digits): what its use is counted under, and what a revocation names. */
	std::string id;
};
/** Checks a signed supporter key; see RelayConfig::check_supporter_key. */
using RelayKeyChecker = std::function<RelayKeyCheck(const std::string &key)>;
/**
 * The check with the project's public key (Ed25519, 32 bytes): the place where coplay's verifier
 * of supporter keys (supporter.h) comes in. Until it does, it reads the key's form only and lets no
 * key in ("not checked").
 */
RelayKeyCheck CheckSupporterKey(const std::string &key, const Key &public_key, uint64_t now_unix);
/** What a relay keeps of an access key: SHA-256 of it, base64url. The key itself is not needed. */
std::string RelayAccessKeyHash(const std::string &key);
struct RelayAccessKey
{
	/** RelayAccessKeyHash() of the key. */
	std::string hash;
	/** Whom it is for, as its owner wrote it ("Ko-fi: Ann"). */
	std::string name;
	/** Seconds since 1970 after which it lets no new session in; 0: never. */
	uint64_t expires = 0;
};
/** What sessions with one access key used (since the relay started): for its owner, not for a log. */
struct RelayKeyUsage
{
	/** Whose: a plain key's hash, or "id:" and the id of a signed supporter key. */
	std::string account;
	uint64_t sessions = 0;
	/** Connected, in seconds. */
	uint64_t seconds = 0;
	uint64_t bytes_from_host = 0;
	uint64_t bytes_to_guests = 0;
	/** Seconds since 1970 of the last time a session with it was connected; 0: not yet. */
	uint64_t last_used = 0;
	/**
	 * The calendar month (UTC) that month_bytes_to_guests is of, as year * 100 + month (202611);
	 * 0: none yet. Unlike the counts above, these two include what came before the relay started
	 * (RelayConfig::month_before): they are what the share (RelayConfig::key_month_bytes) counts.
	 */
	uint32_t month = 0;
	uint64_t month_bytes_to_guests = 0;
};

/** The calendar month (UTC) of a time in Unix seconds, as year * 100 + month (202611). */
uint32_t RelayMonthOf(uint64_t unix_seconds);

struct RelaySessionKeys
{
	Key host_to_relay;
	Key relay_to_host;
};
/** The keys of one hello and its answer, from the secret the two sides share and both public keys. */
Key DeriveRelayHelloKey(const Key &shared, const Key &ephemeral_public, const Key &identity);
Key DeriveRelayWelcomeKey(const Key &shared, const Key &ephemeral_public, const Key &identity);
RelaySessionKeys DeriveRelaySessionKeys(const Key &shared, const HandshakeNonce &host_nonce, const HandshakeNonce &relay_nonce);
/** A RelayHello: the header, the host's ephemeral public key, then the payload sealed. */
bool SealRelayHello(const Key &hello_key, const Key &ephemeral_public, const std::vector<uint8_t> &payload, std::vector<uint8_t> &out);
bool RelayHelloEphemeral(const uint8_t *packet, size_t size, Key &ephemeral_public);
bool OpenRelayHello(const Key &hello_key, const uint8_t *packet, size_t size, std::vector<uint8_t> &payload);

/** How far a host has got with its relay (HostReach). */
enum class RelayState
{
	Off,
	/** Not answered yet, or the connection was lost and is being made again. */
	Connecting,
	Ok,
	/** The relay turned the host away, or its name cannot be found; see HostReach::relay_error. */
	Failed
};

struct RelayConfig
{
	uint16_t port = kDefaultPort;
	/** The relay's identity, the private half (MakeRelayKeyPair()). */
	Key identity{};
	/** Any host that has the link gets in, access key or not. */
	bool open = false;
	/** Otherwise only hosts with one of these; see Relay::SetAccess(). */
	std::vector<RelayAccessKey> access_keys;
	/**
	 * And hosts with a signed supporter key this says is valid (CheckSupporterKey() with the
	 * project's public key); empty: no signed keys are taken. Called on the relay's thread, at
	 * most a few dozen times a second.
	 */
	RelayKeyChecker check_supporter_key;
	/** Ids of signed supporter keys that were revoked; see Relay::SetRevokedSupporterIds(). */
	std::vector<std::string> revoked_supporter_ids;
	/**
	 * A fair-use share per access key (a plain key, or a signed key's id): once its sessions have
	 * sent this many bytes to their guests in a calendar month (UTC), no new session with it gets
	 * in, and the one that runs ends; its host is told (TrunkRefusal::KeyOverShare) and goes on
	 * without the relay. From the 1st of the next month it is let in again. 0: no share. Sessions
	 * without a key (an open relay) are not counted, and have none.
	 */
	uint64_t key_month_bytes = 0;
	/**
	 * The most each host may send for each guest, in kbit/s: told to every host in the welcome
	 * (after everything else in it, so that apps before 0.9.5 read past it), and the app keeps
	 * its picture within it (the project's relay: 10 Mbit/s, so that a full room stays within
	 * what one server carries). 0: no limit. A relay cannot make a picture smaller, so it relies
	 * on the app for this; the share per key above is what it counts itself.
	 */
	uint32_t max_kbps = 0;
	/** What each key sent to its guests in a month before the relay started (RelayKeyUsage::month, month_bytes_to_guests). */
	std::vector<RelayKeyUsage> month_before;
	/** The wall clock in Unix seconds (expiry, months); empty: the system's. For tests. */
	std::function<uint64_t()> clock;
	/** Guests in a web browser: enabled, the port they share (0: one of their own each), STUN servers. */
	WebConfig web;
	/** Makes the WebRTC side instead of CreateWebGateway(). For tests. */
	WebGatewayFactory web_factory;
	/** Asked for this relay's address on the internet (RelayStatus::public_address). Empty: nobody. */
	std::vector<StunServer> stun_servers;
	/** The host has been silent this long: the trunk is down, and another session may use the relay. */
	uint32_t trunk_timeout_ms = 5000;
	/** The trunk has been down this long: its guests are let go. */
	uint32_t guests_without_host_ms = 20000;
	/** A guest that has been silent this long is let go, and the host is told. */
	uint32_t guest_timeout_ms = 20000;
	/** At most this many guests at once, on their way in or in, of all sessions together. */
	size_t max_peers = 64;
	/** At most this many sharing sessions at once. */
	size_t max_sessions = 32;
	/** What the relay says it is, for the host's log. */
	std::string version;
};

struct RelayStatus
{
	/** Some host is connected; how many sharing sessions are. */
	bool host = false;
	size_t sessions = 0;
	/** Guests that are in, and those of them in a web browser. */
	size_t guests = 0;
	size_t browsers = 0;
	/** "203.0.113.7:9410" as a STUN server saw this relay; empty until one has answered. */
	std::string public_address;
	bool stun_gave_up = false;
	bool web = false;
	/** Payload bytes since the start: from the host, and to all guests together. */
	uint64_t bytes_from_host = 0;
	uint64_t bytes_to_guests = 0;
	/** Video fragments that guests lost and the relay sent again itself, and those it asked the host for. */
	uint64_t fragments_from_cache = 0;
	uint64_t fragments_asked = 0;
};

struct RelayCallbacks
{
	/** Called on the relay's threads, never while a lock is held. */
	std::function<void(const std::string &)> on_log;
};

class Relay
{
	public:
		Relay(const RelayConfig &config, const RelayCallbacks &callbacks);
		~Relay();
		Relay(const Relay &) = delete;
		Relay &operator=(const Relay &) = delete;

		bool Start(std::string *error);
		void Stop();
		uint16_t Port() const { return socket.LocalPort(); }
		RelayStatus Status();
		/** The relay's identity, the public half: what links name. */
		const Key &Identity() const { return identity_public; }
		/**
		 * Who may use the relay from now on. A session whose access key is no longer among
		 * them ends at once: its host is told, and its guests are let go. A key that has run
		 * out lets no new session in; the one that runs goes on until it ends.
		 */
		void SetAccess(bool open, const std::vector<RelayAccessKey> &keys);
		/**
		 * Signed supporter keys that were revoked, by id: no new session with them, and the one
		 * that runs ends at once.
		 */
		void SetRevokedSupporterIds(const std::vector<std::string> &ids);
		/** What the sessions of each access key used since the start, and in this month (RelayKeyUsage::month). */
		std::vector<RelayKeyUsage> Usage();

		/** Outgoing packet loss for tests: to the host and to the guests alike. */
		void SetSimulatedLoss(double probability, uint32_t seed = 1) { socket.SetSimulatedLoss(probability, seed); }

	private:
		struct Session;

		/** What a Hello says for the host letting its guest in at once: more goes before less where there is no room for all. */
		enum class Claim : uint8_t
		{
			/** The relay cannot read it. */
			None,
			Newcomer,
			/** It has a viewer queue's ticket. */
			Ticket,
			/** The host let this player in before. */
			LetInBefore
		};

		struct Peer
		{
			uint32_t id = 0;
			/** The sharing session it belongs to; it goes when that does. */
			Session *session = nullptr;
			/** Not 0: a guest in a web browser, under this id at the gateway. */
			uint64_t web_peer = 0;
			Address addr;
			std::string where;
			std::string network; // Address::Network(), when it came
			HandshakeNonce guest_nonce{};
			HandshakeNonce host_nonce{};
			/** As its Hello says (0: none), and what that is worth. */
			uint64_t player_id = 0;
			std::string ticket;
			Claim claim = Claim::None;
			/** The host has told it to wait: it has a place at the door here (MayWait()). */
			bool waits = false;
			/** The host has let it in: welcome_packet is what it gets for every further Hello. */
			bool welcomed = false;
			/** A guest in the app has sent a sealed packet: it has the Welcome, and Hellos are no longer answered. */
			bool confirmed = false;
			std::vector<uint8_t> welcome_packet;
			SessionKeys keys;
			uint64_t send_counter = 0;
			ReplayWindow replay;
			/** Its place in the session; 0 before the Welcome and once the host is done with it. */
			uint8_t slot = 0;
			uint64_t created_ms = 0;
			uint64_t last_rx_ms = 0;
			/** Not 0: the host is done with it, and it goes at this time. */
			uint64_t closing_ms = 0;
			// A browser whose connection cannot keep up with the picture, as in Host
			uint64_t backlog_ms = 0;
			bool starved = false;
			bool awaiting_key = false;
			uint32_t starved_count = 0;
			uint64_t starved_since_ms = 0;
			bool behind_told = false;
			/** What it may be sent again of the picture (Nack), and when the host was last asked for a key frame instead. */
			ResendBudget resend;
			uint64_t key_instead_ms = 0;
			CamRate cam_rate;
		};

		/** The last few seconds of a session's picture, to send again what a guest lost. */
		struct CachedFrame
		{
			uint16_t count = 0;
			std::vector<std::shared_ptr<const std::vector<uint8_t>>> fragments;
		};
		/** Fragments asked of the host that the relay did not have, and the guests that wait for them. */
		struct Asked
		{
			uint64_t at_ms = 0;
			std::vector<uint32_t> peers;
		};

		/** One sharing session: its trunk to the host, and what the relay keeps for it. */
		struct Session
		{
			/** The trunk: RelayData carries it as conn_id. A host that comes back gets a new one. */
			uint32_t trunk_id = 0;
			/** The host's own number of its sharing session (RelayHello). */
			uint64_t host_session = 0;
			Address host_addr;
			HandshakeNonce host_nonce{};
			RelaySessionKeys keys;
			uint64_t counter = 0;
			ReplayWindow replay;
			std::vector<uint8_t> welcome;
			bool up = false;
			uint64_t rx_ms = 0;
			/** When the trunk went quiet, for letting the guests go; 0 while it is up. */
			uint64_t down_ms = 0;
			/** Whose key it came with (RelayKeyUsage::account); empty: none (an open relay). */
			std::string access;
			uint64_t counted_ms = 0;
			// The invite's key, from the host's keepalives
			bool have_secret = false;
			Secret secret{};
			Key hello_key{};
			Key welcome_key{};
			std::map<uint32_t, CachedFrame> video;
			std::deque<uint32_t> video_order;
			size_t video_bytes = 0;
			std::map<uint64_t, Asked> asked; // frame << 16 | fragment
			uint64_t asked_cleaned_ms = 0;
			/** Players the host let in, the latest last. */
			std::deque<uint64_t> let_in;
			/** Newcomers the host told to wait while the door here was full, by their nonces, and when. */
			std::deque<std::pair<HandshakeNonce, uint64_t>> turned_away;
			/** When the last newcomer was passed on to the host although the door is full. */
			uint64_t past_door_ms = 0;
			/** The host looks at tickets; one from before viewer queues tells a guest with one to wait. */
			bool knows_tickets = true;
			ResendBudgets budgets_left; // of guests that left
			// Browsers whose notes came through this session's host
			std::deque<uint64_t> web_seen;
			std::string answers_text;
			bool answers_dirty = false;
			uint64_t answers_sent_ms = 0;
		};

		/** Things to do once the lock is released. */
		struct Deferred
		{
			std::vector<std::string> logs;
			std::vector<WebOffer> offers;
			bool answers_changed = false;
		};

		/**
		 * Hellos that were answered and whose host has not yet sent anything under the new keys.
		 * Only that makes the connection a trunk: a hello copied off the network and sent again
		 * (it carries nothing fresh) gets an answer, but changes nothing.
		 */
		struct PendingTrunk
		{
			HandshakeNonce host_nonce{};
			uint32_t id = 0;
			uint64_t session = 0;
			RelaySessionKeys keys;
			std::vector<uint8_t> welcome;
			uint64_t created_ms = 0;
			std::string access;
		};

		void ThreadMain();
		void Fire(Deferred &d);
		void HandlePacket(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d);
		void HandleTrunkHello(const uint8_t *data, size_t size, const Address &from, uint64_t now_ms, Deferred &d);
		/** The connection is a session's trunk from now on: the same session's again, or a new one. */
		Session *TakeTrunk(const PendingTrunk &p, const Address &from, uint64_t now_ms, Deferred &d);
		void HandleTrunkMessage(Session &s, const uint8_t *data, size_t size, uint64_t now_ms, Deferred &d);
		void HandleGuestHello(const uint8_t *data, size_t size, const PacketHeader &header, const Address &from, uint64_t now_ms);
		/** A packet of a guest that is known to come from it, at most kMaxPayload. */
		void FromGuest(Peer &p, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms);
		void HandleNack(Peer &p, const uint8_t *payload, size_t size, uint64_t now_ms);
		void Tick(uint64_t now_ms, Deferred &d);
		void TickSession(Session &s, uint64_t now_ms, Deferred &d);

		bool SendTrunk(Session &s, const std::vector<uint8_t> &message);
		/** A packet to a guest that the host has let in. */
		void SendToPeer(Peer &p, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms);
		void SendRaw(Peer &p, const uint8_t *data, size_t size);
		/** What a guest's place is to get of the picture: false while a browser cannot keep up. */
		bool VideoFor(Peer &p, PacketType type, const uint8_t *payload, size_t size, uint64_t now_ms);
		void KeepFragment(Session &s, const uint8_t *payload, size_t size, uint32_t skip_peer, uint64_t now_ms);
		void TellHostGone(Peer &p);
		/** Asks the host for a key frame as this guest would. */
		void AskForKeyframe(Peer &p);
		void RemovePeer(uint32_t id);
		void DropPeers(Session &s);
		/** The session ends here: its guests go, and nothing more is taken from its host. */
		void EndSession(Session *s);
		Session *FindSession(uint32_t trunk_id);
		Peer *FindByNonce(const Session &s, const HandshakeNonce &nonce);
		Peer *FindByWebPeer(uint64_t web_peer);
		/** A guest on its way in with this Hello, or null while there is no room for it: it asks again soon. */
		Peer *NewPeer(Session &s, const std::string &where, const uint8_t *hello, size_t hello_size, uint64_t now_ms);
		/** Whether a further Hello of a guest on its way in still names the same player and the same ticket. */
		static bool SamePlayer(const Peer &p, const uint8_t *hello, size_t hello_size);
		/**
		 * Whether one more from this network has a place among those the host told to wait, as at the host's
		 * own door. goes: who makes room for it, if anybody has to.
		 */
		bool DoorOpen(const Session &s, const std::string &network, uint64_t now_ms, Peer *&goes);
		/** The host told it to wait: it gets a place at the door, or `p` is gone after this. */
		void MayWait(Peer &p, uint64_t now_ms);
		/**
		 * Somebody else takes the place of a guest that is not in. It may ask again with the same Hello, and a
		 * browser that still does keeps its connection.
		 */
		void MakeRoom(const Peer &p, uint64_t now_ms);
		void SetSecret(Session &s, const Secret &secret);
		/**
		 * Whether a host's access key lets a new session in now, and why not. account: whose use
		 * it is counted as (a plain key's hash, "id:" and a signed key's id; empty on an open relay).
		 */
		bool Admit(const std::string &key, uint64_t now_unix, std::string &account, TrunkRefusal &refusal) const;
		/** Whether the session of this account may no longer run (its key was revoked). */
		bool AccountRevoked(const std::string &account) const;
		/** Ends every session whose key was revoked, and tells its host. */
		void EndRevokedSessions(Deferred &d);
		/** Counts a session's connected time to its key. */
		void CountTime(Session &s, uint64_t now_ms);
		/** Unix seconds, from RelayConfig::clock or the system. */
		uint64_t WallClock() const;
		/** An account's bytes to the guests this month; a count of an earlier month starts over. */
		uint64_t &MonthBytes(RelayKeyUsage &u);
		/** Whether an account's sessions have sent their share for this month (RelayConfig::key_month_bytes). */
		bool OverShare(const std::string &account);
		/** Ends every session whose key has sent its share, and tells its host. */
		void EndSessionsOverShare(Deferred &d);

		// The gateway's thread
		void OnWebMessage(uint64_t web_peer, const uint8_t *data, size_t size);
		void OnWebClosed(uint64_t web_peer);
		void OnWebAnswers();

		RelayConfig config;
		RelayCallbacks callbacks;
		UdpSocket socket;
		std::thread thread;
		std::atomic<bool> running{false};
		std::atomic<bool> stop_requested{false};
		/** The identity: what hosts seal their hello for. */
		Key identity_public{};

		std::mutex mutex;
		// Everything below with the mutex
		std::vector<std::unique_ptr<Session>> sessions;
		std::vector<PendingTrunk> pending_trunks;
		// Who may use the relay (SetAccess())
		bool open = false;
		std::map<std::string, RelayAccessKey> access; // by hash
		std::set<std::string> revoked_ids;
		std::map<std::string, RelayKeyUsage> usage;   // by hash
		/** The calendar month now (RelayMonthOf()), read from the clock once per round. */
		uint32_t month_now = 0;
		/** Hellos of hosts worked on in the current second: each costs a key agreement. */
		uint32_t handshakes = 0;
		uint64_t handshakes_second = 0;

		std::map<uint32_t, std::unique_ptr<Peer>> peers;
		std::deque<HandshakeNonce> seen_nonces;

		// Guests in a web browser: web is set before the thread starts and lives until it has ended
		std::unique_ptr<WebGateway> web;
		/**
		 * Which session a browser's note came through: the browser joins that one. Null: that session has a new
		 * invite since (SetSecret()), and the browser is told so when it says Hello.
		 */
		std::map<uint64_t, Session *> web_sessions;
		std::vector<std::pair<uint64_t, uint64_t>> web_closing; // gateway id, when

		StunResolver stun_resolver;
		StunProbe stun;

		uint64_t bytes_from_host = 0;
		uint64_t bytes_to_guests = 0;
		uint64_t fragments_from_cache = 0;
		uint64_t fragments_asked = 0;
};

} // namespace coplay

#endif // COPLAY_RELAY_H
