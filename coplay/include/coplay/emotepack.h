// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#ifndef COPLAY_EMOTEPACK_H
#define COPLAY_EMOTEPACK_H

/*
 * Premium emote packs (docs/emotes.md): the pictures and sounds of a pack's eight emotes, in one file
 * the looks server hands out (server/looks/README.md "Emote packs") and the apps keep. Signed by the
 * project with the same content key as the controller skins (coplay/skin.h), so that apps and pages
 * draw only the project's packs; the magic tells the two kinds apart, so a skin is never a pack.
 *
 *     "PSEM"  1 (the format)  64 bytes Ed25519 signature  the body
 *
 * The body is the pack's JSON as Qt's qCompress() writes it: its length (4 bytes, big endian), then
 * the zlib stream. The signature is over "PSEM", the format byte and the body. What the JSON holds is
 * the apps' business (gui/src/liveemotes.cpp, web/js/emotepacks.js); here only whether a file is
 * the project's. Who may send a pack's emotes in a session is the ownership proofs' (coplay/ownership.h).
 */

#include "skin.h"

#include <cstdint>
#include <string>
#include <vector>

namespace coplay {

constexpr char kEmotePackMagic[] = "PSEM";
constexpr uint8_t kEmotePackFormat = 1;
/** Magic, format, signature: where the body starts. */
constexpr size_t kEmotePackHeaderSize = 4 + 1 + kSkinSignatureSize;
/** Eight pictures and eight short sounds. */
constexpr size_t kMaxEmotePackSize = 768 * 1024;
/** The longest JSON a body may unpack to. */
constexpr size_t kMaxEmotePackBodySize = 2 * 1024 * 1024;

enum class EmotePackCheck
{
	Valid,
	/** Not an emote pack file, or damaged, or larger than kMaxEmotePackSize. */
	Malformed,
	/** Not signed with the project's content key, or changed since. */
	BadSignature,
	/** This build knows no content key. */
	NoPublicKey,
};

EmotePackCheck CheckEmotePackFile(const uint8_t *data, size_t size, const SkinPublicKey &pub);
EmotePackCheck CheckEmotePackFile(const std::vector<uint8_t> &file, const std::string &pub_text);
const char *EmotePackCheckText(EmotePackCheck check);

/** The body of a well-formed file (qCompress's form: length, then zlib), or an empty vector. */
std::vector<uint8_t> EmotePackFileBody(const std::vector<uint8_t> &file);

/** A signed file of a body in qCompress's form; empty if it cannot be signed or is too large. */
std::vector<uint8_t> SignEmotePackFile(const SkinPrivateKey &priv, const std::vector<uint8_t> &body);

/*
 * Premium entrances (docs/entrances.md): an entrance's drawings and its sound, in the same kind of file
 * with a magic of its own, so that a pack is never an entrance nor an entrance a pack or a skin:
 *
 *     "PSEN"  1 (the format)  64 bytes Ed25519 signature  the body (qCompress's form of its JSON)
 */
constexpr char kEntranceMagic[] = "PSEN";
constexpr uint8_t kEntranceFormat = 1;
/** An entrance's dozen drawings and one sound of four seconds. */
constexpr size_t kMaxEntranceFileSize = 512 * 1024;
constexpr size_t kMaxEntranceBodySize = 2 * 1024 * 1024;

EmotePackCheck CheckEntranceFile(const uint8_t *data, size_t size, const SkinPublicKey &pub);
EmotePackCheck CheckEntranceFile(const std::vector<uint8_t> &file, const std::string &pub_text);
const char *EntranceCheckText(EmotePackCheck check);
std::vector<uint8_t> EntranceFileBody(const std::vector<uint8_t> &file);
std::vector<uint8_t> SignEntranceFile(const SkinPrivateKey &priv, const std::vector<uint8_t> &body);

} // namespace coplay

#endif // COPLAY_EMOTEPACK_H
