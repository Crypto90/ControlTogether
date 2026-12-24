// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "ctsearch.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>

namespace ctinternal
{

std::vector<uint32_t> AddressesAround(uint32_t address, uint32_t mask)
{
	std::vector<uint32_t> out;
	const bool home = address >> 24 == 10 || address >> 20 == 0xac1 || address >> 16 == 0xc0a8;
	if(!home || mask == 0xffffffff)
		return out;
	const uint32_t near = std::max(mask, 0xffffff00u);
	const uint32_t first = address & near, last = first | ~near;
	for(uint32_t a = first; a <= last; a++)
	{
		// Not ourselves, nor the network's own address and the one for everybody in it
		if(a != address && a != (address & mask) && a != (address | ~mask))
			out.push_back(a);
	}
	return out;
}

std::vector<uint32_t> AddressesAroundUs()
{
	std::vector<uint32_t> out;
	// The tests ask nobody but themselves
	if(std::getenv("CTMOBILE_SEARCH_KNOWN_ONLY"))
		return out;
	ifaddrs *all = nullptr;
	if(getifaddrs(&all) != 0)
		return out;
	int networks = 0;
	for(const ifaddrs *i = all; i && networks < 2; i = i->ifa_next)
	{
		if(!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET)
			continue;
		// A network with others in it, up: cellular and a VPN are lines to one other end
		if((i->ifa_flags & (IFF_UP | IFF_BROADCAST | IFF_LOOPBACK | IFF_POINTOPOINT)) != (IFF_UP | IFF_BROADCAST))
			continue;
		const uint32_t address = ntohl(reinterpret_cast<const sockaddr_in *>(i->ifa_addr)->sin_addr.s_addr);
		const uint32_t mask = ntohl(reinterpret_cast<const sockaddr_in *>(i->ifa_netmask)->sin_addr.s_addr);
		const std::vector<uint32_t> here = AddressesAround(address, mask);
		networks += here.empty() ? 0 : 1;
		for(uint32_t a : here)
		{
			if(std::find(out.begin(), out.end(), a) == out.end())
				out.push_back(a);
		}
	}
	freeifaddrs(all);
	return out;
}

std::string AddressText(uint32_t address)
{
	return std::to_string(address >> 24) + "." + std::to_string(address >> 16 & 255) + "." + std::to_string(address >> 8 & 255)
		+ "." + std::to_string(address & 255);
}

uint32_t AddressNumber(const std::string &text)
{
	in_addr a = {};
	return inet_pton(AF_INET, text.c_str(), &a) == 1 ? ntohl(a.s_addr) : 0;
}

SearchEach::SearchEach(std::vector<uint32_t> known, std::function<std::vector<uint32_t>()> around, std::function<int(uint32_t)> ask)
	: known(std::move(known)), around(std::move(around)), ask(std::move(ask))
{
}

void SearchEach::Answered(uint32_t address)
{
	if(address && known.size() < 32 && std::find(known.begin(), known.end(), address) == known.end())
		known.push_back(address);
}

void SearchEach::Ask(uint32_t address)
{
	const int error = ask(address);
	if(error == EHOSTUNREACH || error == EPERM || error == EACCES)
		refused++;
	else if(!error)
	{
		refused = 0;
		// Allowed now: the whole network at once, not in 20 seconds
		if(blocked)
			around_at = 0;
		blocked = false;
	}
}

uint32_t SearchEach::Tick(uint64_t now_ms)
{
	if(now_ms >= known_at)
	{
		known_at = now_ms + kKnownMs;
		for(size_t i = 0; i < known.size(); i++)
			Ask(known[i]);
		// Kept out: one address of the network tries whether that is still so
		if(blocked && !list.empty())
			Ask(list.front());
	}
	if(!blocked && now_ms >= around_at)
	{
		around_at = now_ms + kAroundMs;
		next_at = now_ms;
		list = around();
		at = 0;
	}
	if(!blocked && at < list.size() && now_ms >= next_at)
	{
		next_at = now_ms + kGapMs;
		Ask(list[at++]);
		// Nobody there is "no route to host" too, but never for everybody: the router at least answers
		if(refused >= std::min(kRefusedMax, list.size()) && refused >= at)
			blocked = true;
	}
	uint64_t next = known_at;
	if(!blocked)
		next = std::min(next, at < list.size() ? next_at : around_at);
	return next > now_ms ? static_cast<uint32_t>(next - now_ms) : 0;
}

} // namespace ctinternal
