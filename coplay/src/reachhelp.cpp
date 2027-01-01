// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <coplay/reachhelp.h>
#include <coplay/relay.h>

namespace coplay {

std::vector<HelpStep> FriendUnreachedSteps(const ReachFacts &facts)
{
	std::vector<HelpStep> steps;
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

std::string RelayGoneText(const RelayGone &gone)
{
	const TrunkRefusal refusal = static_cast<TrunkRefusal>(gone.refusal);
	const std::string here = gone.device ? "this device" : "this computer";
	std::string why;
	if(refusal == TrunkRefusal::KeyOverShare)
		why = "Your key used its share of the project's relay for this month";
	else if(refusal == TrunkRefusal::KeyNeeded || refusal == TrunkRefusal::KeyRefused || refusal == TrunkRefusal::KeyExpired)
		why = "The project's relay did not take your key (it is not valid or has run out)";
	else
		why = "The project's relay cannot be used right now (" + gone.error + ")";
	if(!gone.new_invite)
		return why + ". Friends join " + here + " directly" + (refusal == TrunkRefusal::KeyOverShare ? " until the 1st" : "")
			+ " and so learn its internet address; your invites and room work as before" + (gone.link_off ? ", only your room link is off." : ".");
	std::vector<std::string> closed;
	if(gone.queue_ended)
		closed.push_back("the viewer queue has ended");
	if(gone.made_private)
		closed.push_back("your room is private now");
	if(gone.link_off)
		closed.push_back("your room link is off");
	std::string list;
	for(size_t i = 0; i < closed.size(); i++)
		list += (i ? ", " : "") + closed[i];
	// The new invite went to nobody: who was in through the relay does not come back by themselves
	return why + ", so " + list + (list.empty() ? "" : " and ") + "there is a new invite. Everybody who was in is out, and the old "
		"invites no longer work: send your friends the new one. Whoever joins with it connects to " + here + " and learns its internet address.";
}

std::string RoomTakenText()
{
	return "Another session uses your public room's invite, and whoever joined from the list would end up there. So your room is "
		"off the list now. Make a new invite, and it goes back on the list with that one.";
}

const char *const kUnprovenHostText = "Somebody answered who cannot show that they made this invite, so you were not connected. "
	"Ask your host for a new invite.";
const char *const kOtherDayText = "What the host left at the meeting point is from another day. Check that the date and time are right "
	"on both devices, and that the host is sharing right now.";

std::string GuestUnreachedText(uint16_t port, bool own_router)
{
	return std::string("The host is sharing, but your two routers could not connect. Try these, easiest first:\n")
		+ (own_router ? "1. Your own router gives every connection a new port, as mobile networks do: use your home Wi-Fi, or another connection.\n"
			: "1. Use your home Wi-Fi instead of mobile data.\n")
		+ "2. The host opens UDP port " + std::to_string(port) + " on their router to their computer.\n"
		"3. The host shares through a relay: then everybody gets in.";
}

} // namespace coplay
