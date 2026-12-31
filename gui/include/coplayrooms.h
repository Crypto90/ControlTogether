// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_COPLAYROOMS_H
#define CHIAKI_COPLAYROOMS_H

#include <QObject>
#include <QString>

#include <array>
#include <cstdint>
#include <functional>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class QNetworkAccessManager;

/*
 * Public rooms: sessions whose hosts want them to be found. A list on a server
 * (server/rooms/psrpt_rooms.php) says which there are, with a title, a language,
 * the game and how many play; joining one works like an invite. The list only
 * says how to find a room: nothing of a session passes through it, and a listed
 * invite names no address (the host is found through the meeting point).
 */
namespace CoPlayRooms
{

/** The built-in list. PSRPT_ROOMS_URL in the environment replaces it, for trying things out. */
QString DefaultUrl();

/**
 * The project's own list, next to its meeting point (PSRPT_SERVER_BASE), whatever the
 * environment or the settings say.
 */
QString ProjectUrl();

/**
 * Whether an address is the project's own list: the only one a supporter key goes to, as the
 * room links only ever go to the project's (supporter::LinksUrl). Another list could use the key
 * on the project's relay and room links.
 */
bool IsProjectList(const QString &url);

/**
 * The list a setting names: empty is the built-in one, "off" is none (an empty
 * result), "example.org/rooms.php" gets https:// in front. Empty as well for what
 * is no address.
 */
QString UrlFromSetting(const QString &setting);

/** The languages a room can say it speaks, as [code, name in that language]. */
QVariantList Languages();

/**
 * A picture of the game with this title id (CUSA12345, PPSA12345), from Sony's
 * public catalog, which needs no login: the square key art on Sony's image
 * server, as an address on https://image.api.playstation.com/, or empty when
 * the catalog has none. Asked once per title id while the app runs; done is
 * called later, and not at all once context is gone.
 */
void FindCover(const QString &title_id, QObject *context, std::function<void(const QString &cover)> done);

/** Whether an address is a picture on Sony's image server that a room may show. */
bool IsCover(const QString &address);

/** Whether a room's "console" is one the list knows: "ps5", "ps4", "pc" or "xbox". */
bool IsConsole(const QString &console);

/**
 * What a room code stands for (docs/room-codes.md), from the list at `url`: done(invite, web, error),
 * error empty when the code leads somewhere. The code's alias is worked out off the GUI thread
 * (PBKDF2), the list only ever sees the alias. An invite that has another code than `digits` is an
 * error too (coplay::RoomCodeFits). done is not called once context is gone.
 */
void ResolveCode(const QString &url, const QString &digits, QObject *context,
	std::function<void(const QString &invite, const QString &web, const QString &error)> done);

} // namespace CoPlayRooms

/** The list of public rooms, read when somebody looks at it. One for the whole app. */
class CoPlayRoomList : public QObject
{
	Q_OBJECT

	public:
		enum State { Idle = 0, Loading = 1, Loaded = 2, Failed = 3, Off = 4 };

		static CoPlayRoomList *Instance();

		/** Reads the list from the server the setting names. */
		void Refresh(const QString &setting);
		/**
		 * Each room: id, title, lang, game, host, players, max, policy, control, web, invite, proto, titleId, cover, since,
		 * full, compatible, supporter (its host supports the project: the list checked the key).
		 */
		QVariantList Rooms() const { return rooms; }
		int GetState() const { return state; }
		QString Error() const { return error; }
		/** How often the list asks to be read while somebody looks at it (its "poll"), 5 to 60 s; 15 s until it said. */
		int PollMs() const { return poll_ms; }

	signals:
		void Changed();

	private:
		explicit CoPlayRoomList(QObject *parent = nullptr);
		QNetworkAccessManager *network = nullptr;
		QVariantList rooms;
		int state = Idle;
		int poll_ms = 15000;
		QString error;
		quint64 generation = 0;
};

/**
 * A host's room on the list: announced now and then while the session runs, and
 * taken off when it ends (or when this object goes).
 */
class CoPlayRoomAnnouncer : public QObject
{
	Q_OBJECT

	public:
		struct Room
		{
			QString title;
			QString lang;
			QString game;
			QString host;
			/** "ask", "watch" or "open". */
			QString policy;
			/** Who controls: "all" at once, "turns" one at a time, or only the "host". */
			QString control = QStringLiteral("all");
			/** The game's title id as the console reports it (CUSA12345, PPSA12345); may be empty. */
			QString title_id;
			/** What the game runs on: "ps5", "ps4", "pc" (this computer) or "xbox" (the Xbox app on it). */
			QString console;
			/** A picture of the game on Sony's image server; may be empty. */
			QString cover;
			/** psrpt://-/KEY[?meet=...]: no address. */
			QString invite;
			/** One letter for each player, the host first ("?" without a name): only initials, no names. */
			QString initials;
			/** Everybody's Twitch login who streams there and wants it shown, host first, as "a,b", else empty. */
			QString twitch;
			int players = 1;
			int max = 5;
			bool web = false;
			/**
			 * The game runs on a game computer (docs/game-computer.md), which `console` calls "pc" (or
			 * "xbox"): counted apart in the list's numbers, nothing else. Lists that do not know it ignore it.
			 */
			bool game_computer = false;
			int proto = 0;

			bool operator==(const Room &o) const
			{
				return title == o.title && lang == o.lang && game == o.game && host == o.host && policy == o.policy
					&& control == o.control && title_id == o.title_id && console == o.console && cover == o.cover
					&& invite == o.invite && initials == o.initials && twitch == o.twitch && players == o.players && max == o.max
					&& web == o.web && proto == o.proto;
			}
		};

		CoPlayRoomAnnouncer(const QString &url, QObject *parent = nullptr);
		~CoPlayRoomAnnouncer();

		/** What the list says about the room; announced at once if something changed. */
		void Update(const Room &room);
		/** Off the list (closed to newcomers, for one), or back on. */
		void SetListed(bool listed);
		/** Empty while the list takes the room; otherwise why not. */
		QString Problem() const { return problem; }
		/**
		 * Pictures of the game for the list: when the list takes them, PictureWanted()
		 * asks for one now and then, as often as the list says (every 45 seconds by default).
		 */
		void SetPictures(bool on);
		/** A small JPEG of the game (at most 640x360, the list takes up to 48 KB). */
		void SendPicture(const QByteArray &jpeg);
		/**
		 * The players' pictures, in the order of Room::initials: a small JPEG (64x64) for each,
		 * or an empty one for a player without a picture. Sent when they change.
		 */
		void SetFaces(const QList<QByteArray> &faces);
		/**
		 * The host's supporter key (docs/supporters.md): sent with each announcement while it is
		 * valid, and only to the project's own list (IsProjectList), which then shows a heart next
		 * to the room and lists it first. Any other list never gets it.
		 */
		void SetSupporterKey(const QString &key);
		/**
		 * The host's controller as the list shows it (LiveSkins::OwnPad; empty for none). A skin
		 * bought goes with its ownership proof and this installation's signature over the room and
		 * the skin (docs/controller-skins.md "Where friends see it"), only to the project's own list;
		 * a supporter's room needs neither.
		 */
		void SetPad(const QVariantMap &pad, const QString &proof, const std::array<uint8_t, 32> &installation, bool has_installation);

	signals:
		void Changed();
		void PictureWanted();

	private:
		void Announce();
		void Remove();
		void UpdatePictureTimer();
		void SendFaces();
		QNetworkAccessManager *network = nullptr;
		QString url;
		QString id;
		QString token;
		/** Empty unless the list is the project's own. */
		QString supporter_key;
		QVariantMap pad;
		QString pad_proof;
		std::array<uint8_t, 32> pad_installation{};
		bool pad_signed = false;
		Room room;
		bool have_room = false;
		bool listed = true;
		bool announced = false;
		QTimer timer;
		QTimer soon;
		QString problem;
		/** How often the list takes a picture, in ms; 0 for never (or a list that does not know pictures). */
		int picture_ms = 0;
		bool pictures = false;
		bool picture_asked = false;
		QTimer picture_timer;
		QList<QByteArray> faces;
		/** The list has the faces as they are; false again after the room left the list. */
		bool faces_sent = true;
		/** Some player had a picture once: from then on, also "none" is worth telling the list. */
		bool faces_ever = false;
		QTimer faces_soon;
};

/**
 * A host's room code (docs/room-codes.md): twelve digits from the session's secret that a friend
 * can type instead of the invite. The list keeps the invite sealed under the code's alias while the
 * session is shared, for any session, listed or not: sent again as often as the list says (once a
 * minute) and taken back when it ends, or when this object goes.
 */
class CoPlayRoomCode : public QObject
{
	Q_OBJECT

	public:
		explicit CoPlayRoomCode(const QString &url, QObject *parent = nullptr);
		~CoPlayRoomCode();

		/**
		 * What the code leads to: the invite that works from anywhere and the link for web browsers
		 * (may be empty). A new secret is a new code: the old one is taken back first.
		 */
		void Set(const std::array<uint8_t, 16> &secret, const QString &invite, const QString &web);
		/** "1234 5678 9012" while the list keeps it; empty before, and when it cannot. */
		QString Code() const { return kept ? shown : QString(); }
		/** Empty while the list keeps the code; otherwise why not. */
		QString Problem() const { return problem; }

	signals:
		void Changed();

	private:
		void Send();
		void TakeBack();
		QString url;
		std::array<uint8_t, 16> secret{};
		bool have_secret = false;
		QString shown;
		QString invite;
		QString web;
		/** The alias's id (hex) and key, once worked out for this secret; empty id before. */
		QString alias_id;
		QByteArray alias_key;
		QString token;
		/** Which secret an alias that is still being worked out belongs to. */
		quint64 generation = 0;
		bool kept = false;
		bool sent = false;
		/** The list said the code is somebody else's: not sent again for this secret. */
		bool refused = false;
		QString problem;
		QTimer timer;
};

#endif // CHIAKI_COPLAYROOMS_H
