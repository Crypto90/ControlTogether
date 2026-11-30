// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_OWNERSHIP_H
#define COPLAY_OWNERSHIP_H

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace coplay {

/*
 * Ownership proofs (docs/controller-skins.md, "Ownership"): that an installation of the app owns a
 * skin or a look bought on Ko-fi, signed by the looks server (server/looks, action=proof and with
 * every redeem, choose and move) with a key of its own that signs nothing else.
 *
 *   psrpt-o1.<payload, base64url>.<Ed25519 signature of the payload, base64url>
 *   payload: {"v":1,"inst":"<installation key>","item":"skin:<id>"|"look:<id>","iat":<unix>,"exp":<unix>}
 *
 * One proof for each thing owned, so that the one for the skin in use fits a guest's Hello. Bound
 * to the installation's own Ed25519 key, made by the app and never leaving it: in a session the
 * guest signs the Hello with it (OwnershipChallenge), so that a proof copied into another
 * installation proves nothing. Checked offline, by the public key built into the apps
 * (PSRPT_PROOF_PUBKEY); CryptoPad reads the same proofs.
 */

using OwnershipPublicKey = std::array<uint8_t, 32>;
using InstallationPrivateKey = std::array<uint8_t, 32>;
using InstallationPublicKey = std::array<uint8_t, 32>;
using InstallationSignature = std::array<uint8_t, 64>;

constexpr char kOwnershipProofPrefix[] = "psrpt-o1.";
/** The longest proof text taken: its payload is at most 200 bytes. */
constexpr size_t kMaxOwnershipProofText = 400;
/** The longest id of a skin or a look in a proof (the server's ids: a-z, 0-9 and -). */
constexpr size_t kMaxOwnedId = 64;

struct OwnershipProof
{
	/** The installation's public key, base64url (43 characters). */
	std::string installation;
	/** "skin" or "look". */
	std::string kind;
	std::string id;
	int64_t issued = 0;
	int64_t expires = 0;
};

enum class OwnershipCheck
{
	Valid,
	/** Not a proof, or damaged. */
	Malformed,
	/** Signed by somebody else, or changed. */
	BadSignature,
	Expired,
	/** This build knows no proofs (no public key). */
	NoPublicKey,
};

/**
 * Whether a proof is valid for this public key at `now` (Unix seconds). `out` gets what it says when
 * it is well-formed and signed, also when it has run out.
 */
OwnershipCheck CheckOwnershipProof(const std::string &text, const OwnershipPublicKey &pub, int64_t now, OwnershipProof *out = nullptr);
/** The same with the public key as text (base64url); NoPublicKey for an empty or broken one. */
OwnershipCheck CheckOwnershipProof(const std::string &text, const std::string &pub_text, int64_t now, OwnershipProof *out = nullptr);
const char *OwnershipCheckText(OwnershipCheck check);

/** An installation's own key pair, made once (the app keeps it in its settings). */
bool GenerateInstallationKey(InstallationPrivateKey &priv, InstallationPublicKey &pub);
bool InstallationPublicFromPrivate(const InstallationPrivateKey &priv, InstallationPublicKey &pub);
std::string InstallationKeyToText(const InstallationPublicKey &key);
bool InstallationKeyFromText(const std::string &text, InstallationPublicKey &out);

/**
 * What a guest signs with its installation key in its Hello, for the proof of its skin: the words,
 * its Hello's nonce and its skin's hash, so that the signature is of this Hello and this skin.
 */
std::vector<uint8_t> OwnershipChallenge(const std::array<uint8_t, 16> &guest_nonce, const std::array<uint8_t, 8> &skin_hash);
bool SignWithInstallation(const InstallationPrivateKey &priv, const std::vector<uint8_t> &message, InstallationSignature &sig);
bool CheckInstallationSignature(const std::string &installation, const std::vector<uint8_t> &message, const InstallationSignature &sig);

// For tests, and whoever checks the server's work: a proof signed with the secret seed of the proof key

std::string IssueOwnershipProof(const std::array<uint8_t, 32> &seed, const OwnershipProof &proof);

} // namespace coplay

#endif // COPLAY_OWNERSHIP_H
