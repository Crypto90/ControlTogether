// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_HOSTPROOF_H
#define COPLAY_HOSTPROOF_H

/*
 * Who the host is, and fresh keys for each session (docs/host-proof.md).
 *
 * An invite can name its host: its 16 bytes are then made from the public half of a P-256 key
 * that belongs to this one invite and that only its host has (SecretOfHost). The last three bytes
 * say of the first thirteen that they are (ProvableSecret), so the mark goes wherever the invite
 * goes, and nobody can take it off. A guest with such an invite takes only what its host signed:
 * the answer to its Hello, the notes at the meeting point and a new invite. The apps make no such
 * invite yet; they check one they get.
 *
 * Apart from that, with any invite, a guest in an app sends a throwaway X25519 key with its Hello,
 * and the host answers with one of its own: the session's keys come from both, and whoever only
 * has the invite and listens cannot work them out.
 *
 * The host's public key gives the invite away. It stands only in what is sealed with the invite,
 * never in a log, on a page or in the clear.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "crypto.h"
#include "friends_crypto.h"
#include "protocol.h"

namespace coplay {

/** The host's public key as a compressed point (SEC 1). */
using HostPub = std::array<uint8_t, 33>;
using HostSig = std::array<uint8_t, 64>;

/** The 16 bytes of the invite that names the host with this key. */
Secret SecretOfHost(const HostPub &host);
/** Whether an invite names its host: only who can prove to be it is taken for the host. */
bool ProvableSecret(const Secret &secret);
/** A random invite, as the apps make them: never one that looks as if it named its host. @return false without random numbers */
bool RandomInvite(Secret &secret);
HostPub CompressHostPub(const friends::Pub &pub);
/** @return false if it is no point on P-256 */
bool ExpandHostPub(const HostPub &host, friends::Pub &pub);

/**
 * What a host has of its invite: the 16 bytes, and the key they are made from if it can prove that
 * the invite is its own. There is no way to the private half but PrivateHalf(), which only signing and
 * the settings have a use for.
 */
class InviteKey
{
	public:
		InviteKey() = default;
		/** An invite without a proof. */
		InviteKey(const Secret &secret) : secret(secret) {}

		/** A new invite that names its host. false (and an invite without a proof) if this computer cannot make one. */
		static bool Make(InviteKey &out);
		/** From the private half (the settings). */
		static bool FromPrivate(const Key &d, InviteKey &out);

		/** The invite itself, as everybody who gets it has it. */
		const Secret &Invite() const { return secret; }
		bool Provable() const { return provable; }
		const HostPub &Public() const { return pub; }
		const friends::Pub &PublicPoint() const { return pair.pub; }
		const Key &PrivateHalf() const { return pair.d; }
		bool Sign(const std::vector<uint8_t> &message, HostSig &sig) const;

		bool operator==(const InviteKey &o) const { return secret == o.secret && provable == o.provable && pair == o.pair; }
		bool operator!=(const InviteKey &o) const { return !(*this == o); }

	private:
		Secret secret{};
		bool provable = false;
		friends::KeyPair pair;
		HostPub pub{};
};

// ------------------------------------------------------------------ the guest's key in the Hello

/** A throwaway X25519 key pair: a guest's for one attempt to join, a host's for one guest. */
struct ExchangeKey
{
	Key priv{};
	Key pub{};
};
bool MakeExchangeKey(ExchangeKey &out);

/** A Hello that brings a key is at least this long as a datagram: the answer to it is longer than without one. */
constexpr size_t kExchangeHelloSize = 160;

/** The Hello's nonce when it brings a key: the first 16 bytes of the key's SHA-256. */
HandshakeNonce NonceOfExchange(const Key &pub);
/** The field of the Hello (HelloPayload::supporter_key) with the key in it, filled up with `fill` zero bytes. */
std::string ExchangeField(const Key &pub, size_t fill = 0);
/** @return false if the field holds no key, or another one than the nonce says */
bool ReadExchangeField(const std::string &field, const HandshakeNonce &nonce, Key &pub);
/**
 * The guest's whole Hello in 32 bytes, its key with it: the SHA-256 of what is sealed in it. The host's answer
 * is one to exactly this Hello, and the guest takes no other.
 */
Key HelloMark(const std::vector<uint8_t> &payload);

// ------------------------------------------------------------------ the host's answer

/**
 * What stands behind a Welcome, a Reject or a Waiting for a guest that sent a key:
 *
 *     u16 length of what follows
 *     u8  form           1
 *     u8  way            AnswerWay
 *     32  exchange key   ways 1 and 3: the host's, or that of the relay the host signs for
 *     33  host key       ways 2 and 3
 *     64  signature      ways 2 and 3: by the host key, over AnswerStatement()
 *     16  confirmation   ways 1 and 3: made with the session's own keys, over everything before it
 *
 * Every part is found by counting from the front. What follows the block, and what a later form adds
 * behind these parts within its length, is skipped. An answer with a block that cannot be read, or
 * that is wrong, is no answer.
 */
enum class AnswerWay : uint8_t
{
	Exchange = 1,
	Signed = 2, // the keys come from the invite alone: a relay that knows no exchange is between
	Both = 3
};

constexpr uint8_t kProofForm = 1;
constexpr size_t kConfirmationSize = 16;

/** Where in an answer's body the part starts that the host itself wrote: before it stands what a relay puts in. */
size_t AnswerOwnPart(PacketType type);

/** What the host signs for the guest with this Hello (HelloMark()). */
std::vector<uint8_t> AnswerStatement(PacketType type, AnswerWay way, const Key &hello, const Key *exchange,
	const uint8_t *own, size_t own_size);

/**
 * Puts the block behind an answer's body.
 * @param exchange the answering side's key, null for none
 * @param host null, or without a key of its own, for an answer that is not signed
 * With an exchange the confirmation is left empty: ConfirmAnswer() fills it in once the body is complete.
 * @return false if there is nothing to put there, or signing failed
 */
bool AppendAnswerProof(std::vector<uint8_t> &body, PacketType type, const Key &hello, const Key *exchange, const InviteKey *host);

/** The session's keys with an exchange, and the key that confirms them. */
struct ExchangedKeys
{
	SessionKeys session;
	Key confirm{};
};
/**
 * @param guest, host the public halves of both sides, `own` being one of them
 * @param hello HelloMark() of the guest's Hello
 * @return false for a key of the other side's that gives nothing secret
 */
bool DeriveExchangedKeys(const Secret &secret, const ExchangeKey &own, const Key &guest, const Key &host, const Key &hello,
	const HandshakeNonce &guest_nonce, const HandshakeNonce &host_nonce, ExchangedKeys &out);
/** Fills in the confirmation of a body that ends with its block. */
bool ConfirmAnswer(std::vector<uint8_t> &body, const Key &confirm);

struct AnswerProof
{
	bool there = false;     // a block stands behind the answer
	bool good = false;      // and it can be read, and its signature, if any, is the invite's host's
	AnswerWay way = AnswerWay::Exchange;
	Key exchange{};
	HostPub host{};
	size_t confirmation_at = 0;

	bool HasExchange() const { return good && way != AnswerWay::Signed; }
	bool HasHost() const { return good && way != AnswerWay::Exchange; }
};
/** @param end where the answer's own fields end in the body */
AnswerProof ReadAnswerProof(const std::vector<uint8_t> &body, size_t end, PacketType type, const Key &hello, const Secret &secret);
bool AnswerConfirmed(const std::vector<uint8_t> &body, const AnswerProof &proof, const Key &confirm);

/** What a guest knows of its host. */
enum class HostCheck : uint8_t
{
	NotPossible = 0,  // the invite names no host
	Checked = 1,      // it is who made the invite, and the keys are this session's alone
	OlderRelay = 2    // it is who made the invite; the relay between still takes its keys from the invite
};

/** That in words, for a session's details; the page says the same (web/js/hostproof.js hostCheckText). */
const char *HostCheckText(HostCheck check);

// ------------------------------------------------------------------ notes at the meeting point

/**
 * What stands behind a host's note (SealMeetNote, SealWebAnswers):
 *
 *     u16 length of what follows
 *     u8  form           1
 *     u8  flags          NoteFlags
 *     u32 minute         when it was signed: minutes since 1970 (UTC)
 *     33  host key       in the app's note; 65 in the one for browsers, as an uncompressed point
 *     64  signature      by it, over the label of the note, the flags, the minute and the whole note before the block
 *
 * A note counts for a day: who kept one cannot put it back once the host is long gone. A day, because the
 * clocks of two devices may be hours apart. The host signs its notes again every hour (MeetWorker).
 */
constexpr uint32_t kNoteCountsMinutes = 24 * 60;
/** This computer's clock, as it stands in a note. */
uint32_t NoteMinute();
enum NoteFlags : uint8_t
{
	/** The note for browsers: this host lets nobody in from a browser. */
	kNoteNoBrowsers = 1 << 0
};
enum class NoteKind
{
	App,
	Browsers
};
bool AppendNoteProof(std::vector<uint8_t> &body, NoteKind kind, const InviteKey &host, uint8_t flags = 0, uint32_t minute = NoteMinute());

enum class NoteCheck
{
	Unproven = 0, // nothing shows that the invite's host made it
	OtherDay = 1, // that host made it, and not today: one of the clocks is wrong, or somebody put an old one back
	Proven = 2
};
/** Whether the note was made by the host its invite names. @param end where the note's own fields end */
NoteCheck CheckNoteProof(const std::vector<uint8_t> &body, size_t end, NoteKind kind, const Secret &secret, uint8_t *flags = nullptr,
	uint32_t now = NoteMinute());

// ------------------------------------------------------------------ a new invite

/** What the host signs when it tells a guest the new invite: with the key of the invite this guest joined with. */
std::vector<uint8_t> NewKeyStatement(const Secret &joined, const Secret &next, uint32_t number, const HandshakeNonce &guest_nonce);
/** Behind a NewKey's 20 bytes: u16 length, u8 form, 64 signature. */
bool AppendNewKeyProof(std::vector<uint8_t> &body, const InviteKey &joined, const Secret &next, uint32_t number,
	const HandshakeNonce &guest_nonce);
bool CheckNewKeyProof(const std::vector<uint8_t> &body, const HostPub &host, const Secret &joined, const Secret &next, uint32_t number,
	const HandshakeNonce &guest_nonce);

// ------------------------------------------------------------------ browsers

/** The nonce of a browser's Hello: bound to the connection by the certificates of both its ends. */
HandshakeNonce NonceOfBrowser(const std::array<uint8_t, 32> &host_fingerprint, const std::array<uint8_t, 32> &browser_fingerprint);

// ------------------------------------------------------------------ how much of it a host does

/**
 * How many signatures and key agreements strangers can have a host make: some for each network they
 * come from, and a much higher number for all of them together. Who is above that hears nothing.
 */
class ProofBudget
{
	public:
		static constexpr uint32_t kPerNetwork = 40, kPerNetworkEachSecond = 10;
		static constexpr uint32_t kTotal = 400, kTotalEachSecond = 200;
		bool Take(const std::string &network, uint64_t now_ms);
		/** Whether Take() would give one now. */
		bool Left(const std::string &network, uint64_t now_ms);

	private:
		struct Bucket
		{
			double left = 0;
			uint64_t at_ms = 0;
		};
		static bool Refill(Bucket &b, uint32_t most, uint32_t each_second, uint64_t now_ms);
		static constexpr size_t kMaxNetworks = 1024;
		std::map<std::string, Bucket> networks;
		Bucket total;
		bool started = false;
};

} // namespace coplay

#endif // COPLAY_HOSTPROOF_H
