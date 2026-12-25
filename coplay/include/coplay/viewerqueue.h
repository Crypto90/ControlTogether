// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A streamer's viewer queue (docs/viewer-queue.md): who waits, who is next, who plays, rounds, missed
// calls and what each may use. Only the logic: the streamer's app feeds it what the queue server and the
// room say and does what it asks (QueueActions), the desktop app and the phone apps alike. Not thread-safe.

#ifndef COPLAY_VIEWERQUEUE_H
#define COPLAY_VIEWERQUEUE_H

#include <coplay/host.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace coplay
{

/** Twitch badges that count for the line (proven by !join in Twitch chat). */
enum QueueBadges : uint8_t
{
	kBadgeSubscriber = 1 << 0,
	kBadgeVip = 1 << 1,
	kBadgeModerator = 1 << 2,
};

enum class QueueState : uint8_t
{
	/** In line. */
	Waiting = 0,
	/** In line, and plays in the next round. */
	Next = 1,
	/** Its turn: it has a ticket and comes in. */
	Called = 2,
	/** In the room. */
	Playing = 3,
	/** Called and did not come in time: its turn went to the next one. */
	Missed = 4,
	/** Its turn is over. */
	Done = 5,
	/** The streamer took it out of the line. */
	Removed = 6,
};

/** How long a called viewer has to come in before the next one is called (with skip_absent). */
constexpr uint32_t kQueueCallMs = 60000;
/** How long a player may be away (its connection lost) before its turn counts as over. */
constexpr uint32_t kQueueAwayMs = 60000;
/** At most this many in line. */
constexpr size_t kQueueMaxEntries = 300;

struct QueueSettings
{
	/** Viewers at once: how many play in each round. */
	int seats = 1;
	/** How long a round lasts; 0: until the streamer says the round is over. */
	uint32_t turn_ms = 0;
	/** Subscribers, VIPs and moderators go ahead of the others. */
	bool subscribers_first = true;
	/** A called viewer who does not come in within kQueueCallMs loses the turn. */
	bool skip_absent = true;
	/** Only viewers with a Twitch name (proven by !join) are called. */
	bool twitch_only = false;
	/** Newcomers may get in line ("Nobody new in line" is false). */
	bool open = true;
	/** What each viewer may use (microphone, webcam, chat), unless changed for that one. */
	TicketRights everybody;
};

/** What one viewer may use, changed for that one: -1 follows QueueSettings::everybody. */
struct QueueOwnRights
{
	int8_t microphone = -1;
	int8_t camera = -1;
	int8_t chat = -1;
};

enum class QueueRight : uint8_t
{
	Microphone = 0,
	Camera = 1,
	Chat = 2,
};

struct QueueEntry
{
	/** The viewer's place on the queue server, and the code it types after !join. */
	std::string id;
	std::string code;
	/** The name it typed (when it has no Twitch name), how it joins ("browser", "app", "phone"). */
	std::string name;
	std::string kind;
	/** Its controller is there. */
	bool ready = false;
	/** When it got in line (this clock). */
	uint64_t joined_ms = 0;
	/** Proven by "!join <code>" in a chat of the stream: the account (QueueAccountFrom), its login, its name as shown, QueueBadges. */
	std::string twitch_id;
	std::string twitch_login;
	std::string twitch_name;
	uint8_t badges = 0;
	QueueOwnRights own;
	QueueState state = QueueState::Waiting;
	/** While called or playing. */
	std::string ticket;
	uint64_t called_ms = 0;
	/** While in the room, else 0; away_ms: since when it is not (a lost connection). */
	uint8_t slot = 0;
	uint64_t away_ms = 0;
	/** The round it plays (played) in. */
	int round = 0;

	/** The name to show: the Twitch one, else the typed one, else "Viewer". */
	std::string Shown() const;
	/** Without its name from the chat, and its badges. */
	void Unname();
	bool InLine() const { return state == QueueState::Waiting || state == QueueState::Next; }
	bool Plays() const { return state == QueueState::Called || state == QueueState::Playing; }
};

/** A viewer called: its ticket goes to the host (Host::AddTicket) and to the queue server. */
struct QueueCall
{
	std::string entry;
	std::string ticket;
	TicketRights rights;
};

/** What the streamer's app has to do after a step of the queue. */
struct QueueActions
{
	std::vector<QueueCall> calls;
	/** Tickets nobody may use any more (Host::DropTicket). */
	std::vector<std::string> drop_tickets;
	/** Players whose turn is over (Host::EndTurn). */
	std::vector<uint8_t> end_turns;
	/** Players whose rights changed (Host::SetGuestSilenced, SetGuestCamBlocked, SetGuestChatBlocked). */
	struct Rights
	{
		uint8_t slot;
		TicketRights rights;
	};
	std::vector<Rights> rights;
	/** Something the queue server should hear changed. */
	bool changed = false;
};

/** One entry of the line as the queue server has it (ViewerQueue::Seen). */
struct QueueSeen
{
	std::string id;
	std::string code;
	std::string name;
	std::string kind;
	bool ready = false;
	/** It left the line itself. */
	bool left = false;
};

class ViewerQueue
{
	public:
		/** new_ticket makes a ticket; by default 16 random bytes as hex. */
		explicit ViewerQueue(std::function<std::string()> new_ticket = {});

		const QueueSettings &Settings() const { return settings; }
		/**
		 * Changes how the queue works. More seats call more viewers at once while a round runs, fewer let
		 * who plays finish the round. A right changed for everybody replaces what was changed for each
		 * one of that kind, and goes to everybody playing.
		 */
		void SetSettings(const QueueSettings &s, uint64_t now_ms, QueueActions &a);

		/**
		 * The line as the queue server has it now: newcomers get in line, who left or is gone leaves it. A place
		 * with another code than before (its device asked for one) keeps its place and loses its name from the chat.
		 */
		void Seen(const std::vector<QueueSeen> &line, uint64_t now_ms, QueueActions &a);
		/**
		 * "!join <code>" from a chat by an account (its id, login, name as shown, QueueBadges): the place with
		 * that code gets that name and those badges. The place itself is its device's (the queue server's token):
		 * the first account names it, another one after it changes nothing. A name is on one place in line: an
		 * older one of that account stays in line without it. False when nothing is proven.
		 */
		bool Proven(const std::string &code, const std::string &id, const std::string &login, const std::string &name,
			uint8_t badges, uint64_t now_ms, QueueActions &a);
		/** Who of the queue is in the room now (Host::Guests: GuestInfo::ticket and slot). */
		void InRoom(const std::vector<std::pair<std::string, uint8_t>> &tickets, uint64_t now_ms, QueueActions &a);
		/** The round is over: everybody from the queue leaves, the next ones are called. */
		void RoundOver(uint64_t now_ms, QueueActions &a);
		/** The round starts again with the same players (its clock too). */
		void KeepRound(uint64_t now_ms, QueueActions &a);
		/** Calls when nobody plays, ends a round whose time is up, skips who did not come. Often (every second). */
		void Tick(uint64_t now_ms, QueueActions &a);
		/** The streamer takes a viewer out of the line, or ends its turn. */
		void Remove(const std::string &id, QueueActions &a);
		/** What one viewer may use, changed for that one. */
		void SetOwn(const std::string &id, QueueRight right, bool on, QueueActions &a);
		/** Ends everything: who plays leaves, every ticket is dropped. */
		void Close(QueueActions &a);

		/** Everybody the queue knows, in no order. */
		const std::vector<QueueEntry> &Entries() const { return entries; }
		const QueueEntry *Find(const std::string &id) const;
		/** Who waits, in the order they will play (the first Settings().seats are Next). */
		std::vector<const QueueEntry *> Line() const;
		/** Who plays this round (called or in the room). */
		std::vector<const QueueEntry *> Players() const;
		/** What a viewer may use. */
		TicketRights RightsOf(const QueueEntry &e) const;
		/** Its place in line from 1, 0 when it is not in line. */
		int PlaceOf(const QueueEntry &e) const;
		int Round() const { return round; }
		uint64_t RoundStartedMs() const { return round_started_ms; }
		/** When the round ends by itself, 0 without a time limit. */
		uint64_t RoundEndsMs() const { return round_ends_ms; }

	private:
		QueueEntry *FindMutable(const std::string &id);
		bool Eligible(const QueueEntry &e) const;
		void Order(std::vector<QueueEntry *> &line) const;
		void MarkNext();
		/** Calls viewers until `seats` play. */
		void Fill(uint64_t now_ms, QueueActions &a);
		void Call(QueueEntry &e, uint64_t now_ms, QueueActions &a);
		/** Its turn ends (Done, Missed or Removed): its ticket is dropped, and it leaves the room. */
		void Finish(QueueEntry &e, QueueState to, QueueActions &a);
		void SendRights(const QueueEntry &e, QueueActions &a);
		/** Forgets old entries that are over and gone from the server. */
		void Trim();

		std::function<std::string()> new_ticket;
		QueueSettings settings;
		std::vector<QueueEntry> entries;
		int round = 0;
		uint64_t round_started_ms = 0;
		uint64_t round_ends_ms = 0;
};

/** For the host, once its queue is off and the room has the new invite: why there is one, and where its room link leads. */
std::string QueueOffText(bool room_link);

/** The code after "!join" in a chat message ("!join k7p2" -> "K7P2"), or "" when it is not one. */
std::string JoinCommandCode(const std::string &text);

/**
 * Whose account a place's twitch_id is: "twitch", "youtube", "tiktok", or "" for none. All three are in that one field
 * since the chat is read from every platform (1.4.5): YouTube's begin with UC, TikTok's have a t put before them, both
 * by web/js/live/chat.js (accountOf). An app from before takes them all for Twitch's: proven is proven.
 */
const char *QueueAccountFrom(const std::string &account);

/** QueueState as the queue server and the viewers' pages say it ("wait", "next", "called", ...). */
const char *QueueStateName(QueueState state);

// ------------------------------------------------------------------ a guest runs the queue (1.4.2)

/** At most this many of the line go to the guest that runs the queue (QueueStateJson's lineCount says how many wait). */
constexpr size_t kQueueSharedLine = 100;

/** What the guest that runs a host's queue is told besides the queue itself (QueueStateJson). */
struct QueueShared
{
	bool on = false;
	/** The queue's id while on, where viewers get in line (the room link, or the page's "#q=<id>"). */
	std::string id;
	std::string link;
	bool room_link = false;
	/** What the queue server said last ("" fine), and whether it was reached yet. */
	std::string error;
	bool reached = false;
	/** The room can have a queue (it shares through a relay); else why_not says why. */
	bool allowed = false;
	std::string why_not;
	/** The most viewers at once the room has places for. */
	int seats_most = 1;
	/** Whose Twitch chat is read for "!join" (its login), "" none. */
	std::string chat_of;
	/** A chat of the stream is read for "!join", on whichever platform it is (from 1.4.5; before: chat_of alone). */
	bool chat_read = false;
};

/**
 * The queue as JSON for the guest that runs it (QueueNow::state): the keys of the streamer's own queue window
 * (on, id, link, roomLink, error, reached, the settings, round, roundStartedAgo, roundLeft, playing, line, allowed,
 * why, seatsMost) and lineCount, chatOf, chatRead, timed (the round has a time limit), roundMark (another number each time the
 * round's clock starts, also for the same players again). `settings` while the queue is off. With clocks, roundStartedAgo,
 * roundLeft and each entry's since are as at now_ms; without, they are 0: two without clocks are equal when nothing
 * but time changed. At most kQueueSharedLine of the line, and never longer than kQueueStateMax.
 */
std::string QueueStateJson(const ViewerQueue &q, const QueueSettings &settings, const QueueShared &shared,
	uint64_t now_ms, bool clocks = true);

/** A string as JSON ("\"...\""), for the queue's words. */
std::string QueueJsonString(const std::string &s);

} // namespace coplay

#endif // COPLAY_VIEWERQUEUE_H
