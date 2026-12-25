// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The streamer's side of the viewer queue (docs/viewer-queue.md) in the desktop app: keeps the queue
// on the queue server (psrpt_queue.php), lets coplay::ViewerQueue decide, and does what it says to
// the room (tickets, turns that end, who may use what). Reads "!join CODE" from Twitch chat. GUI thread.

#ifndef CHIAKI_GUI_VIEWERQUEUEHOST_H
#define CHIAKI_GUI_VIEWERQUEUEHOST_H

#include <coplay/viewerqueue.h>

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include <functional>

class QNetworkAccessManager;
class QTimer;
class Settings;

class ViewerQueueHost : public QObject
{
	Q_OBJECT

	public:
		/** What the session tells the queue about itself. */
		struct Room
		{
			/** The streamer's name, its Twitch login, what it plays. */
			QString host_name;
			QString twitch;
			/** The app reads a chat for "!join CODE" (chat.js: Twitch, YouTube, TikTok): the pages show the code. */
			bool chat = false;
			QString title;
			/** The room link while it leads here ("https://play.controltogether.com/r/nova"), else empty. */
			QString room_link;
			/** The invite a called viewer joins with (through the relay); empty: none can come now. */
			QString invite;
		};

		ViewerQueueHost(Settings *settings, QObject *parent = nullptr);
		~ViewerQueueHost() override;

		/** The queue server's address (PSRPT_SERVER_BASE "psrpt_queue.php"). */
		static QString ServerUrl();
		/** The page's link to a queue without a room link. */
		static QString QueueLink(const QString &queue);

		/** Starts the queue for this room (it needs a relay: the session checks). */
		void Start(coplay::Host *host);
		/** Ends it: everybody from the queue leaves, the server forgets it. */
		void Stop();
		bool On() const { return host != nullptr; }
		/** The queue's id while on ("<16 hex>"), for the room link. */
		QString Id() const { return On() ? id : QString(); }
		void SetRoom(const Room &room);

		/** What the queue window shows (docs/viewer-queue.md). */
		QVariantMap State() const;
		/** The same while there is no queue: how it would work, from the settings. */
		static QVariantMap SavedState(Settings *settings);
		/** Changes the saved settings while there is no queue (the keys of Set()). */
		static void SaveChoices(Settings *settings, const QVariantMap &choices);
		/** Changes how it works: seats, turnMinutes, subscribersFirst, skipAbsent, twitchOnly, open, mic, camera, chat. */
		void Set(const QVariantMap &choices);
		void RoundOver();
		void KeepRound();
		void Remove(const QString &entry);
		/** which: 0 microphone, 1 webcam, 2 chat. */
		void SetOwn(const QString &entry, int which, bool on);

		/** "!join CODE" in one of the chats, by whom (StreamChat::Joined); twitch_id: the account, of any platform (chat.js, accountOf). */
		struct JoinProof
		{
			std::string code;
			std::string twitch_id;
			std::string login;
			std::string name;
			uint8_t badges = 0;
		};
		/** A viewer proved its code in a chat read elsewhere: by the guest that runs the queue (QueueAction::Proven). */
		void Proven(const JoinProof &proof);

		/**
		 * The queue for the guest that runs it (coplay::QueueStateJson): `shared` gets the queue's own part (on,
		 * id, link, error, reached), the caller the room's (allowed, why_not, seats_most, chat_of). Also while
		 * there is no queue, from the settings (`settings` may then be null for the defaults).
		 */
		static std::string ShareJson(const ViewerQueueHost *queue, Settings *settings, coplay::QueueShared shared, bool clocks);
		/** Who is in the room changed (Host::Guests). */
		void GuestsChanged();

	signals:
		void Changed();
		void Notice(const QString &text);

	private:
		void Sync();
		void Tick();
		void Apply(const coplay::QueueActions &a);
		void SyncSoon();
		QByteArray Word() const;
		static coplay::QueueSettings Saved(Settings *settings);
		static void Save(Settings *settings, const coplay::QueueSettings &s);
		static coplay::QueueSettings Chosen(coplay::QueueSettings s, const QVariantMap &choices);
		static void PutSettings(QVariantMap &m, const coplay::QueueSettings &s);
		uint64_t Now() const;

		Settings *settings;
		QNetworkAccessManager *network;
		QTimer *sync_timer;
		QTimer *tick_timer;
		QTimer *soon_timer;
		coplay::Host *host = nullptr;
		coplay::ViewerQueue queue;
		Room room;
		QString id;
		QString token;
		bool syncing = false;
		bool again = false;
		int sync_ms = 2000;
		QString error;
		bool server_reached = false;
};

/**
 * A viewer's side of a streamer's viewer queue in the desktop app: holds a place in line on the queue
 * server, says where it is, and when the turn comes hands over the invite and the one-time ticket to
 * join with (Called). GUI thread.
 */
class ViewerQueueGuest : public QObject
{
	Q_OBJECT

	public:
		explicit ViewerQueueGuest(QObject *parent = nullptr);
		~ViewerQueueGuest() override;

		/**
		 * Gets in line in queue `queue` (16 hex) as `name`; ready: a controller is there. In that line already the
		 * place stays, and in our turn the way in is said again (Called).
		 */
		void Join(const QString &queue, const QString &name, bool ready);
		/** Leaves the line (or forgets a turn that is over). */
		void Leave();
		void SetReady(bool ready);
		/** Said by who hears Called and cannot join yet, for another session is on or being joined: said again with the next answer. */
		void NotYet() { called_ticket.clear(); }
		/** The host ended our turn: the line's link makes a new place from now on, also before the queue has said so. */
		void TurnOver() { turn_over = true; }
		/** The name from the chat on our place is not ours: a new code to type, and the place stays ("newCode" in State()). */
		void NewCode();
		bool Waiting() const { return !queue.isEmpty(); }
		/**
		 * What the waiting card shows: code, state ("wait", "next", "called", "playing", "missed",
		 * "done", "removed", "closed", "gone"), place, name, twitch (proven), newCode (NewCode() works),
		 * host, title, seats, round, endsMs, playing, next, count, error.
		 */
		QVariantMap State() const { return state; }

	signals:
		void Changed();
		/** Our turn: join this invite with this ticket. */
		void Called(const QString &invite, const QString &ticket);

	private:
		void Post(const QString &action, bool first);
		/** Says Called with the way in; not again while it is being said. */
		void Call();
		QNetworkAccessManager *network;
		QTimer *timer;
		QString queue;
		QString entry;
		QString token;
		QString name;
		bool ready = false;
		bool asking = false;
		/** Counts the places: an answer about one we have left says nothing any more. */
		int places = 0;
		bool want_code = false;
		/** The ticket Called was said with, and the way in for as long as our turn lasts. */
		QString called_ticket;
		QString turn_invite;
		QString turn_ticket;
		bool calling = false;
		bool turn_over = false;
		QVariantMap state;
};

#endif // CHIAKI_GUI_VIEWERQUEUEHOST_H
