// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_ROOMCODE_H
#define COPLAY_ROOMCODE_H

/*
 * Room codes: twelve digits for the session one hosts, easier to say or type than an invite
 * (docs/room-codes.md). They work like friend codes (friends_crypto.h): the code comes from the
 * invite's secret, the list of public rooms (server/rooms/psrpt_rooms.php) keeps the invite
 * sealed under an alias worked out from the code, and never sees the code or the invite.
 * Byte for byte what web/js/roomcode.js does; both are held to test/web/friends-vectors.json ("room_code").
 */

#include <cstdint>
#include <string>

#include "crypto.h"
#include "friends_crypto.h"

namespace coplay {

/** PBKDF2 rounds from a room code to its alias, as for friend codes: a browser takes a fraction of a second. */
constexpr uint32_t kRoomCodeIterations = 200000;
/** The most a sealed room code holds: an invite and a link for web browsers, with room to spare. */
constexpr size_t kRoomCodeMaxPlain = 2048;

/**
 * The room code of a session: twelve digits (no spaces) from its secret, so that every new
 * invite has a new one. x = HKDF(-, secret, "psrpt room code", 60), drawn as friends::TwelveDigits().
 * Shown and read as friend codes are (friends::FormatFriendCode, friends::ParseFriendCode).
 */
std::string RoomCode(const Secret &secret);

/** K = PBKDF2(digits, "psrpt room code", iterations, 32); x = HKDF(-, K, "psrpt code alias", 64): id x[0..32], key x[32..64]. */
friends::CodeAlias RoomCodeAlias(const std::string &digits, uint32_t iterations = kRoomCodeIterations);

/**
 * What the list keeps under the alias: nonce || Seal(key, nonce, id, invite [|| "\n" || web]).
 * `invite` is the app's ("psrpt://…"), `web` the link for web browsers ("https://…#…"), may be empty.
 */
bool SealRoomCode(const friends::CodeAlias &alias, const std::string &invite, const std::string &web, friends::Bytes &out,
	const friends::RandomSource &rnd = nullptr);
/** Opens what SealRoomCode() made; false if it is not for this alias. Whether it belongs to the code: RoomCodeFits(). */
bool OpenRoomCode(const friends::CodeAlias &alias, const friends::Bytes &data, std::string &invite, std::string &web);

/**
 * Whether `text`, an invite or a link for web browsers, has this room code: the digits come from an
 * invite's secret, so whoever looks a code up works them out again from what came back, and joins
 * only if they are the ones that were typed. False as well for what is no invite.
 */
bool RoomCodeFits(const std::string &digits, const std::string &text);
/** The same for both of what OpenRoomCode() gave: the invite has the code, and so has the link where there is one. */
bool RoomCodeFits(const std::string &digits, const std::string &invite, const std::string &web);

} // namespace coplay

#endif // COPLAY_ROOMCODE_H
