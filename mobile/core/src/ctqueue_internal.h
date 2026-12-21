// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Inside the core: a streamer's viewer queue while sharing from this device (ctqueue.cpp, ctroom.h
// "a streamer's viewer queue"), the desktop's ViewerQueueHost (gui/src/viewerqueuehost.cpp) without Qt:
// coplay's ViewerQueue decides, a thread of its own syncs it with the queue server, and what it asks
// for is done to the room (tickets, turns that end, who may use what).

#ifndef CTQUEUE_INTERNAL_H
#define CTQUEUE_INTERNAL_H

#include "ctmobile.h"

#include <coplay/viewerqueue.h>

#include <memory>
#include <string>
#include <vector>

namespace ctqueue {

/** What the room tells the queue about itself now (cthost.cpp, ctinternal::HostQueueRoom). */
struct Room
{
	/** Sharing runs (the co-play host is there). */
	bool hosting = false;
	/** Through a relay that holds: only then may the queue be on (nobody in it learns this device's address). */
	bool relay = false;
	/** The streamer's name, its Twitch login while live there, what it plays. */
	std::string host_name;
	std::string twitch;
	std::string title;
	/** The room link while it leads here ("https://play.controltogether.com/r/nova"), else empty. */
	std::string room_link;
	/** The invite a called viewer joins with: the link for web browsers, else the app's ("" none). */
	std::string invite;
	/** The page friends without the app open: the queue's own link is its address with "#q=<id>". */
	std::string page;
	/** Viewers at once at most: the room's size (7, 15 with a relay). */
	int seats_most = 1;

	bool SameWord(const Room &o) const
	{
		return host_name == o.host_name && twitch == o.twitch && title == o.title && room_link == o.room_link && invite == o.invite;
	}
};

struct Queue;
std::shared_ptr<Queue> NewQueue(ct_host *h);
/** The host state's part: ",\"queue\":{…}" (ctroom.h). Takes only the queue's own lock. */
std::string StateJson(Queue &q, const Room &room);
/** The queue's id while it is on, else "": the room link leads to it then. Takes only the queue's own lock. */
std::string Id(Queue &q);
/** Who is in the room changed: only a poke for the queue's thread (any thread, the host's too). */
void GuestsChanged(Queue &q);
/**
 * Sharing ends: everybody from the queue leaves (their turn is over), the server forgets it, the thread
 * ends. Before the room goes (ct_host_free).
 */
void Stop(Queue &q);

/** The queue server's answer's "entries" (open, sync): a flat array of flat objects; any order of keys. */
std::vector<coplay::QueueSeen> ScanEntries(const std::string &answer);
/** The queue server: psrpt_queue.php next to the meeting point. */
std::string ServerUrl();
/** For the core's test, which has no relay: the queue may be on without one. */
void AllowWithoutRelay(Queue &q);

} // namespace ctqueue

namespace ctinternal {

/** What the queue needs to know of the room now (cthost.cpp); takes the host's locks, never the queue's. */
ctqueue::Room HostQueueRoom(ct_host *h);
/** This host's queue (cthost.cpp). */
ctqueue::Queue &HostQueue(ct_host *h);
/** The host's state to the app again (cthost.cpp). */
void HostSendState(ct_host *h);
/** The room link's thread hears that the queue went on or off: the link leads to the queue, or back to the room. */
void HostPokeLink(ct_host *h);

} // namespace ctinternal

#endif
