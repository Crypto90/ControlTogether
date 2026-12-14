// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_NAMEPLATES_H
#define COPLAY_NAMEPLATES_H

/*
 * Nameplates (docs/controller-skins.md "Nameplates"): a frame round a player's picture and their
 * name in its colours, which friends and everybody in a session see. What they look like and how
 * they move is the apps' (web/js/nameplates.js, the app's controls/nameplates.mjs); here only their
 * ids, the same list in the same order (test/web/nameplates.test.mjs holds the two together).
 */

#include <cstddef>
#include <cstring>
#include <string>

namespace coplay {

constexpr const char *kNameplateIds[] = {
	"aurora", "laurel", "neon", "ember", "frost", "pixel", "galaxy", "sweetheart",
	"sakura", "deepsea", "thunder", "royal", "orbit", "slime", "jungle", "turbo",
	"rhythm", "jewel", "winter", "kitty", "imp", "angel", "glitch", "sunburst",
	// Never sold: Bring your friends' (docs/friends.md)
	"kindred",
	// The looks' own, each of its look's full set (promo/looks/RULES.md "Full set")
	"coffee-house", "spectrum", "quest-map", "crystal-cave", "midnight-circuit", "carnaval",
};
constexpr size_t kNameplateCount = sizeof(kNameplateIds) / sizeof(kNameplateIds[0]);
/** The longest id. */
constexpr size_t kMaxNameplateId = 32;

/**
 * Whether a nameplate is sold (Ko-fi; and so every supporter's). Kindred is not: it is earned with
 * Bring your friends, and shows only with its ownership proof, a supporter's too.
 */
inline bool NameplateSold(const std::string &id)
{
	return id != "kindred";
}

/** From this place in kNameplateIds on, each nameplate is a stream look's own, its id the look's. */
constexpr size_t kNameplatesOfLooksFrom = 25;

/**
 * The look whose own a nameplate is ("" for the others): shown and chosen only once that look is out,
 * never before it (as a look's controller skin).
 */
inline std::string NameplateLook(const std::string &id)
{
	for(size_t i = kNameplatesOfLooksFrom; i < kNameplateCount; i++)
	{
		if(id == kNameplateIds[i])
			return id;
	}
	return std::string();
}

/** Whether `id` is a nameplate's id. */
inline bool IsNameplateId(const std::string &id)
{
	if(id.empty() || id.size() > kMaxNameplateId)
		return false;
	for(const char *known : kNameplateIds)
	{
		if(id == known)
			return true;
	}
	return false;
}

} // namespace coplay

#endif // COPLAY_NAMEPLATES_H
