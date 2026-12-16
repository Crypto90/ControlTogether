// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#ifndef COPLAY_NAMEPLATEART_H
#define COPLAY_NAMEPLATEART_H

/*
 * Nameplate pictures (docs/controller-skins.md "Nameplates"): what decorates a premium nameplate's
 * ring, drawn once by the project (the designs are not part of the open source) and handed out by the
 * looks server (server/looks/README.md "Nameplates") as two files a nameplate: "base" (a still picture
 * and a small sheet of the decoration moving, for lists and sessions) and "large" (a large sheet, for
 * the big views). The ring itself, its light and the name's colours are numbers the apps draw
 * (web/js/nameplates.js). Signed by the project with the same content key as the controller skins
 * (coplay/skin.h); the magic tells the kinds apart, so a skin or an emote pack is never a nameplate.
 *
 *     "PSPL"  1 (the format)  64 bytes Ed25519 signature  the body
 *
 * The body is the picture's JSON as Qt's qCompress() writes it: its length (4 bytes, big endian), then
 * the zlib stream. The signature is over "PSPL", the format byte and the body. What the JSON holds is
 * the apps' business (web/js/platesart.js, gui/src/liveskins.cpp); here only whether a file is the
 * project's. Who may wear a nameplate is the ownership proofs' (coplay/ownership.h).
 */
#include "skin.h"

#include <cstdint>
#include <string>
#include <vector>

namespace coplay {

constexpr char kPlateArtMagic[] = "PSPL";
constexpr uint8_t kPlateArtFormat = 1;
/** Magic, format, signature: where the body starts. */
constexpr size_t kPlateArtHeaderSize = 4 + 1 + kSkinSignatureSize;
/** A still picture and a sheet of the decoration moving (WebP). */
constexpr size_t kMaxPlateArtSize = 3 * 1024 * 1024;
/** The longest JSON a body may unpack to. */
constexpr size_t kMaxPlateArtBodySize = 5 * 1024 * 1024;

enum class PlateArtCheck
{
	Valid,
	/** Not a nameplate picture file, or damaged, or larger than kMaxPlateArtSize. */
	Malformed,
	/** Not signed with the project's content key, or changed since. */
	BadSignature,
	/** This build knows no content key. */
	NoPublicKey,
};

PlateArtCheck CheckPlateArtFile(const uint8_t *data, size_t size, const SkinPublicKey &pub);
PlateArtCheck CheckPlateArtFile(const std::vector<uint8_t> &file, const std::string &pub_text);
const char *PlateArtCheckText(PlateArtCheck check);

/** The body of a well-formed file (qCompress's form: length, then zlib), or an empty vector. */
std::vector<uint8_t> PlateArtFileBody(const std::vector<uint8_t> &file);

/** A signed file of a body in qCompress's form; empty if it cannot be signed or is too large. */
std::vector<uint8_t> SignPlateArtFile(const SkinPrivateKey &priv, const std::vector<uint8_t> &body);

} // namespace coplay

#endif // COPLAY_NAMEPLATEART_H
