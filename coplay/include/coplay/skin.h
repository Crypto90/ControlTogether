// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_SKIN_H
#define COPLAY_SKIN_H

/*
 * Controller skins (docs/controller-skins.md): a player's own drawing of their controller, which
 * everybody in the session sees. A skin travels like a player's picture (a BlobRef, fetched in
 * chunks), so that nobody needs a server while playing, and it is signed by the project with a
 * content key of its own: apps and pages draw only the project's skins, whoever sends them.
 *
 *     "PSKN"  1 (the format)  64 bytes Ed25519 signature  the body
 *
 * The body is the skin's JSON as Qt's qCompress() writes it: its length (4 bytes, big endian),
 * then the zlib stream. The signature is over "PSKN", the format byte and the body, so that a
 * file is checked without unpacking it. What the JSON holds is the app's and the page's business
 * (gui/src/skins.cpp, web/js/skinrender.js); here only whether a file is the project's.
 */

#include "supporter.h"

#include <cstdint>
#include <string>
#include <vector>

namespace coplay {

constexpr char kSkinMagic[] = "PSKN";
constexpr uint8_t kSkinFormat = 1;
constexpr size_t kSkinSignatureSize = 64;
/** Magic, format, signature: where the body starts. */
constexpr size_t kSkinHeaderSize = 4 + 1 + kSkinSignatureSize;
/** A skin travels like a player's picture, so it is no larger than one may be. */
constexpr size_t kMaxSkinSize = 48 * 1024;
/** The longest JSON a body may unpack to: no small file unpacks into a large one. */
constexpr size_t kMaxSkinBodySize = 1024 * 1024;

/** The content key is a key pair of its own, of the same kind as the supporter keys'. */
using SkinPublicKey = SupporterPublicKey;
using SkinPrivateKey = SupporterPrivateKey;

enum class SkinCheck
{
	Valid,
	/** Not a skin file, or damaged, or larger than kMaxSkinSize. */
	Malformed,
	/** Not signed with the project's content key, or changed since. */
	BadSignature,
	/** This build knows no skins (no content key). */
	NoPublicKey,
};

SkinCheck CheckSkinFile(const uint8_t *data, size_t size, const SkinPublicKey &pub);
SkinCheck CheckSkinFile(const std::vector<uint8_t> &file, const std::string &pub_text);
const char *SkinCheckText(SkinCheck check);

/** The body of a well-formed file (qCompress's form: length, then zlib), or an empty vector. */
std::vector<uint8_t> SkinFileBody(const std::vector<uint8_t> &file);

/** A signed file of a body in qCompress's form; empty if it cannot be signed or is too large. */
std::vector<uint8_t> SignSkinFile(const SkinPrivateKey &priv, const std::vector<uint8_t> &body);

} // namespace coplay

#endif // COPLAY_SKIN_H
