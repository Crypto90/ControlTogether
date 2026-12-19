// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/reachhelp.h>

namespace coplay {

std::vector<HelpStep> FriendUnreachedSteps(const ReachFacts &facts)
{
	std::vector<HelpStep> steps;
	// One's own phone was asked to use mobile data: that is the point of trying it
	if(!facts.own_phone)
		steps.push_back({ "Are they on mobile data?", "Home Wi-Fi usually works." });
	if(!facts.no_public_address)
	{
		std::string text = facts.web_port
			? "UDP " + std::to_string(facts.port) + " and " + std::to_string(facts.web_port)
			: "UDP " + std::to_string(facts.port);
		text += facts.device ? " to this device." : " to this computer.";
		if(facts.router_did_not)
			text += " Your router did not do it by itself.";
		steps.push_back({ facts.web_port ? "Open two ports on your router" : "Open a port on your router", text });
	}
	steps.push_back({ "Share through a relay", facts.supporter
		? "Then everybody gets in, whatever the routers do. As a supporter you have the project's: switch it on on the Host page."
		: "Then everybody gets in, whatever the routers do. The project's is for supporters." });
	return steps;
}

std::string FriendUnreachedMessage(const std::string &link)
{
	return "You found my room, but our two routers could not connect. If you are on mobile data, switch to your home Wi-Fi "
		"and open the link again: " + link;
}

std::string GuestUnreachedText(uint16_t port, bool own_router)
{
	return std::string("The host is sharing, but your two routers could not connect. Try these, easiest first:\n")
		+ (own_router ? "1. Your own router gives every connection a new port, as mobile networks do: use your home Wi-Fi, or another connection.\n"
			: "1. Use your home Wi-Fi instead of mobile data.\n")
		+ "2. The host opens UDP port " + std::to_string(port) + " on their router to their computer.\n"
		"3. The host shares through a relay: then everybody gets in.";
}

} // namespace coplay
