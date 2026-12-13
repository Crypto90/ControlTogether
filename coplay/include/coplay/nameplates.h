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
};
constexpr size_t kNameplateCount = sizeof(kNameplateIds) / sizeof(kNameplateIds[0]);
/** The longest id. */
constexpr size_t kMaxNameplateId = 16;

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
