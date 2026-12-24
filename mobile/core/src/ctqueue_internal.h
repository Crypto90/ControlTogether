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
	/** Through a relay that is there now: only then the queue is turned on and calls anybody in (nobody in it learns this device's address). */
	bool relay = false;
	/** One is chosen, and there or not. */
	bool relay_chosen = false;
	/** The streamer's name, its Twitch login while live there, what it plays. */
	std::string host_name;
	std::string twitch;
	/** One of the stream's chats is read for "!join" on this device (ct_host_queue_chat). */
	bool chat = false;
	std::string title;
	/** The room link while it leads here ("https://play.controltogether.com/r/nova"), else empty. */
	std::string room_link;
	/** The invite a called viewer joins with: the link for web browsers, else the app's ("" none). */
	std::string invite;
	/** The page friends without the app open: the queue's own link is its address with "#q=<id>". */
	std::string page;
	/** Viewers at once at most: the room's size (7, 15 with a relay). */
	int seats_most = 1;
	/**
	 * A guest runs the queue for its stream (ct_host_queue_manager): its slot (0: nobody, the host itself), its
	 * name, its Twitch login ("" none), and whether it reads a chat for "!join", on whichever platform.
	 */
	uint8_t manager = 0;
	std::string manager_name;
	std::string manager_twitch;
	bool manager_chat = false;

	bool SameWord(const Room &o) const
	{
		return relay == o.relay && host_name == o.host_name && twitch == o.twitch && chat == o.chat && title == o.title && room_link == o.room_link && invite == o.invite
			&& manager == o.manager && manager_name == o.manager_name && manager_twitch == o.manager_twitch
			&& manager_chat == o.manager_chat;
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

// ------------------------------------------------------------------ a guest runs the queue (ctroom.h ct_host_queue_manager)

/** A guest runs the queue now, or nobody any more: meanwhile the queue's thread shares its state every second. */
void ManagerChanged(Queue &q, bool managed);
/**
 * How the queue is, for the guest that runs it (Host::SetQueueState, coplay's QueueStateJson): after every
 * change and every second while one does; nothing without one. Takes the queue's locks, then the host's.
 */
void Share(Queue &q, const Room &room);
/** "!join CODE" in a chat of the stream, ours or of the guest that runs it (QueueAction::Proven): that place gets that account's name (ViewerQueue::Proven). */
void Proven(Queue &q, const std::string &code, const std::string &id, const std::string &login, const std::string &name, uint8_t badges);
/** What a chat's "!join CODE" says (live.html's queue-join), as QueueAction::Proven; false when it is none. */
bool JoinControl(const std::string &json, coplay::QueueControl &c);
/** A press of Settings as the host's queue takes it (ct_host_queue_set's JSON). */
std::string SettingsJson(const coplay::QueueControl &c);

/**
 * The guest's side: the host's queue as the window shows it, from QueueNow's state (QueueStateJson): "on" and
 * "allowed" as QueueNow says, its clocks counted on by `age_ms` (roundStartedAgo and each entry's since up,
 * roundLeft down, each only where it runs), "remote": true and "hostName" added. An object also without a state.
 */
std::string RemoteJson(const std::string &state, bool on, bool allowed, uint64_t age_ms, const std::string &host_name);
/** The guest's press of Settings: every setting as `state` (RemoteJson's) says it, changed by `choices` (JSON). */
coplay::QueueControl SettingsControl(const std::string &state, const std::string &choices);
/**
 * The host's state (QueueStateJson) with the settings of a press of Settings written in: shown at once, and what the
 * next press starts from, until the host's answer replaces it (a second press before it would send the first's old
 * value back otherwise). An object also from none.
 */
std::string WithSettings(const std::string &state, const coplay::QueueControl &c);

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
/** The queue is off and the room goes on: it gets a new invite, which its viewers do not have, and the host is told. */
void HostQueueOver(ct_host *h);
/** Whether this host has a room link. */
bool HostHasLink(ct_host *h);
/** For the core's test, before the start: the relay set counts as the project's, which the session may go on without. */
void HostRelayAsProjects(ct_host *h);

} // namespace ctinternal

#endif
