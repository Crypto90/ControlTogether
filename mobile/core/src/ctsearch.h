// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Looking for consoles and game computers address by address, for a system that lets no app ask the whole
// network at once: iOS sends no broadcast of an app without an entitlement that Apple gives out one by one,
// but lets it ask each address of the own network (once the user allows the local network).

#ifndef CTMOBILE_CTSEARCH_H
#define CTMOBILE_CTSEARCH_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ctinternal
{

/**
 * The addresses to ask around `address` in its network (both as numbers, 192.168.1.5 is 0xc0a80105): the network's
 * others (253 in a network of 256 addresses; in a larger one the 255 around ours). None outside the private networks
 * (10.x, 172.16-31.x, 192.168.x): nobody at home is there.
 */
std::vector<uint32_t> AddressesAround(uint32_t address, uint32_t mask);

/** The same for every network this device is on by Wi-Fi or cable (not cellular, not a VPN), two at most. */
std::vector<uint32_t> AddressesAroundUs();

/** "192.168.1.5" for 0xc0a80105, and back (0 for none). */
std::string AddressText(uint32_t address);
uint32_t AddressNumber(const std::string &text);

/**
 * When whom to ask: who is known and who has answered every second, the rest of the own network one address
 * after the other within about two seconds, again after 20. Not thread-safe.
 */
class SearchEach
{
	public:
		static constexpr uint32_t kKnownMs = 1000, kGapMs = 8, kAroundMs = 20000;
		/** Refused by the system from the first address on, this many in a row: the rest would be too. */
		static constexpr size_t kRefusedMax = 8;

		/** `ask` sends one address the question: 0 when it went out, else the errno. */
		SearchEach(std::vector<uint32_t> known, std::function<std::vector<uint32_t>()> around, std::function<int(uint32_t)> ask);

		/** Asks who is due at `now_ms` (any steady clock); how long until the next is, in ms. */
		uint32_t Tick(uint64_t now_ms);
		/** Somebody answered from there: asked every second from now on, so that a change (on, rest mode) shows. */
		void Answered(uint32_t address);
		/** The system lets nothing out to the local network now ("no route to host", "not permitted"). */
		bool Blocked() const { return blocked; }

	private:
		void Ask(uint32_t address);

		std::vector<uint32_t> known;
		std::function<std::vector<uint32_t>()> around;
		std::function<int(uint32_t)> ask;
		std::vector<uint32_t> list; // this round's addresses, from `at` on still to ask
		size_t at = 0;
		uint64_t known_at = 0, around_at = 0, next_at = 0;
		size_t refused = 0; // in a row, since something last went out
		bool blocked = false;
};

} // namespace ctinternal

#endif
