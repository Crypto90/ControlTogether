// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_ALERTLANES_H
#define CHIAKI_ALERTLANES_H

#include <cstddef>
#include <vector>

/**
 * Which pictures of the live stream an alert shows on, the wide one, the upright one or both, and which waiting
 * alerts come next (livealerts.h). Never two at once on a picture, and in the order they came there; an alert for
 * the one picture does not hold up the other's. One for both comes on both at the same moment.
 * The same rule for the phones: web/js/live/alerts.js, startNow().
 */
namespace alertlanes {

constexpr int kWide = 1;
constexpr int kUpright = 2;
constexpr int kBoth = kWide | kUpright;

/** The ones of `waiting` (the pictures of each, in the order they came) that start now, while `busy` pictures show one. */
inline std::vector<std::size_t> StartNow(const std::vector<int> &waiting, int busy)
{
	std::vector<std::size_t> start;
	int taken = busy;
	for(std::size_t i = 0; i < waiting.size() && taken != kBoth; i++)
	{
		if(!(waiting[i] & taken))
			start.push_back(i);
		// Also by one that has to wait: nobody passes it on its own picture
		taken |= waiting[i];
	}
	return start;
}

} // namespace alertlanes

#endif // CHIAKI_ALERTLANES_H
