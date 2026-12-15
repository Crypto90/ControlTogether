// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_ENTRANCES_H
#define COPLAY_ENTRANCES_H

/*
 * Entrances (docs/entrances.md): how a player arrives over the game picture when they come into a
 * session, which everybody already in it sees. How they look and move is the apps'
 * (web/js/entrancemotion.js, the app's controls/entrancemotion.js), their drawings and sounds come in
 * signed files (emotepack.h "PSEN"); here only their ids, the apps' own in the order of the motion
 * file's ENTRANCES (test/web/entrances.test.mjs holds the two together).
 *
 * Pop in ("hello") is everybody's and never worn: a player without an entrance arrives in it. The
 * others are worn as an item "entrance:<id>" (protocol.h, Wear) with their ownership proof.
 */

#include <cstddef>
#include <string>

namespace coplay {

/** The free entrance: everybody's, never worn (a player wearing none arrives in it). */
constexpr const char kFreeEntranceId[] = "hello";

/** The apps' own entrances one can wear: the premium ones, then Kindred, which is never sold. */
constexpr const char *kEntranceIds[] = {
	"spotlight", "warp", "royal", "thunder", "ninja", "pixel",
	// Never sold: Bring your friends' (docs/friends.md)
	"kindred",
};
constexpr size_t kEntranceCount = sizeof(kEntranceIds) / sizeof(kEntranceIds[0]);
/** The longest id. */
constexpr size_t kMaxEntranceId = 32;

/**
 * Whether an entrance is sold (Ko-fi; and so every supporter's). Kindred is not: it is earned with
 * Bring your friends, and shows only with its ownership proof, a supporter's too.
 */
inline bool EntranceSold(const std::string &id)
{
	return id != "kindred";
}

/**
 * Whether `id` can be the id of an entrance one wears: one of the apps' own above, or a look's own of
 * the looks server's list (its file names its look; server/looks/README.md "Entrances"): a-z, 0-9 and
 * -, at most kMaxEntranceId, never Pop in's. Which one it is, and whether one owns it, the apps and the
 * ownership proof tell.
 */
inline bool EntranceIdForm(const std::string &id)
{
	if(id.empty() || id.size() > kMaxEntranceId || id[0] == '-' || id == kFreeEntranceId)
		return false;
	for(char c : id)
	{
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
			return false;
	}
	return true;
}

/** Whether `id` is one of the apps' own entrances' ids (not a look's of the server's list). */
inline bool IsEntranceId(const std::string &id)
{
	for(const char *known : kEntranceIds)
	{
		if(id == known)
			return true;
	}
	return false;
}

} // namespace coplay

#endif // COPLAY_ENTRANCES_H
