// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_REACHHELP_H
#define COPLAY_REACHHELP_H

/*
 * What to do when a friend found a session and could not get in: the two routers
 * could not connect (docs/nat-traversal.md). A few steps, the easiest first, in the
 * same words in every app; the page for browsers says them too (web/js/session.js).
 */

#include <cstdint>
#include <string>
#include <vector>

#include "protocol.h"

namespace coplay {

struct HelpStep
{
	std::string title;
	std::string text;
};

/** What the host's app knows about its way to the internet. */
struct ReachFacts
{
	/** "this device" instead of "this computer" (phones, tablets, TVs). */
	bool device = false;
	/**
	 * Its router has no address of its own on the internet (carrier-grade NAT, DS-Lite, a router
	 * behind another): a forwarded port cannot help, so that step is left out.
	 */
	bool no_public_address = false;
	/** The router was asked to open the ports by itself (UPnP) and did not. */
	bool router_did_not = false;
	/** The sharing port, and the one for browsers (0: none of its own). */
	uint16_t port = kDefaultPort;
	uint16_t web_port = 0;
	/** The host has a supporter key: the project's relay is theirs to switch on. */
	bool supporter = false;
};

/** For the host: what gets that friend in. */
std::vector<HelpStep> FriendUnreachedSteps(const ReachFacts &facts);

/** For the host to send on: what the friend can do, with the link to try again. */
std::string FriendUnreachedMessage(const std::string &link);

/**
 * For the friend: why the join did not work, as one text with a line for each step.
 * @param port the host's port as far as the friend knows it
 * @param own_router the friend's own router gives every connection a new port
 */
std::string GuestUnreachedText(uint16_t port, bool own_router);

/** For a guest whose invite names its host (hostproof.h), when somebody else answered: no way around it is offered. */
extern const char *const kUnprovenHostText;
/** The same place, where the host's own note is from another day (hostproof.h). */
extern const char *const kOtherDayText;

/** The project's relay turned a session away, which goes on without it (HostReach::relay_fallback). */
struct RelayGone
{
	/** "this device" instead of "this computer" (phones, tablets, TVs). */
	bool device = false;
	/** HostReach::relay_refusal and relay_error. */
	uint8_t refusal = 0;
	std::string error;
	/** HostReach::needs_new_key: there is a new invite, and what the app closed before it made it. */
	bool new_invite = false;
	bool queue_ended = false;
	bool made_private = false;
	/** The host has a room link: it leads nowhere while this session lasts. */
	bool link_off = false;
};

/** For the host, in two or three sentences: what happened, who needs the new invite, and that whoever joins from now on learns the host's address. */
std::string RelayGoneText(const RelayGone &gone);

/** For the host of a public room, once (ListedRoom::TellTaken()): why it is off the list, and what brings it back. */
std::string RoomTakenText();

} // namespace coplay

#endif // COPLAY_REACHHELP_H
