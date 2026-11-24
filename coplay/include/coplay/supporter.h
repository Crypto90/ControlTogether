// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_SUPPORTER_H
#define COPLAY_SUPPORTER_H

/*
 * Supporter keys: what somebody who supports the project gets (docs/supporters.md). One key
 * opens the project's relay, a room link of one's own and the extras, and shows a heart next
 * to the name. Whoever runs the project signs the keys with a key pair of its own; the app,
 * the relay and the servers check them with its public key alone, without asking anybody.
 *
 *     psrpt-s1.<base64url payload>.<base64url signature>
 *
 * The payload is exactly {"v":1,"id":"<16 hex>","exp":<Unix seconds>}, the signature is
 * Ed25519 (RFC 8032) over the payload's bytes. A key is valid while now < exp and its id is
 * not on the list of revoked ids. A renewed key keeps the id: a room link stays its owner's.
 * A build without a public key (a fork) knows no supporters.
 */

#include <array>
#include <cstdint>
#include <set>
#include <string>

namespace coplay {

using SupporterPublicKey = std::array<uint8_t, 32>;
using SupporterPrivateKey = std::array<uint8_t, 32>;

constexpr char kSupporterKeyPrefix[] = "psrpt-s1.";
/** The longest key text taken: the prefix, a payload of at most 64 bytes, a signature, dots. */
constexpr size_t kMaxSupporterKeyText = 200;

struct SupporterKey
{
	/** 16 lowercase hex digits: who it is, the same in every renewed key. */
	std::string id;
	/** Until when (Unix seconds, UTC). */
	int64_t expires = 0;
};

enum class SupporterCheck
{
	Valid,
	/** Not a supporter key at all, or damaged. */
	Malformed,
	/** Signed by somebody else, or changed. */
	BadSignature,
	Expired,
	Revoked,
	/** This build knows no supporters (no public key). */
	NoPublicKey,
};

/** The public key as written in settings and builds (base64url, 32 bytes); false if it is none. */
bool SupporterPublicKeyFromText(const std::string &text, SupporterPublicKey &out);
std::string SupporterPublicKeyToText(const SupporterPublicKey &key);

/**
 * Whether a key is a valid supporter key for this public key at `now` (Unix seconds).
 * `out` gets its id and expiry when it is well-formed and signed, also when it has expired
 * or was revoked (to say until when it was valid).
 */
SupporterCheck CheckSupporterKey(const std::string &text, const SupporterPublicKey &pub, int64_t now,
	const std::set<std::string> &revoked, SupporterKey *out = nullptr);
/** The same with the public key as text; NoPublicKey for an empty or broken one. */
SupporterCheck CheckSupporterKey(const std::string &text, const std::string &pub_text, int64_t now,
	const std::set<std::string> &revoked, SupporterKey *out = nullptr);
/** What a check means, in words for people. */
const char *SupporterCheckText(SupporterCheck check);

// For whoever runs the project (tools/supporter-keys.cpp)

bool GenerateSupporterKeyPair(SupporterPrivateKey &priv, SupporterPublicKey &pub);
bool SupporterPublicFromPrivate(const SupporterPrivateKey &priv, SupporterPublicKey &pub);
/** A new id: 8 random bytes as hex. */
std::string NewSupporterId();
/** A signed key for this id until `expires`; empty if the id is not 16 lowercase hex digits. */
std::string IssueSupporterKey(const SupporterPrivateKey &priv, const std::string &id, int64_t expires);

} // namespace coplay

#endif // COPLAY_SUPPORTER_H
