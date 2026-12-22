// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVESCENES_H
#define CHIAKI_LIVESCENES_H

#include <QAtomicInteger>
#include <QByteArray>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQmlPropertyMap>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include "listcache.h"
#include "looksfetch.h"
#include "streampeople.h"

class QNetworkAccessManager;
class Settings;
class StreamSession;

/**
 * Stream scenes: full pictures for a live stream that are not the game. "Starting
 * soon" with a countdown, a lobby of webcams, "Be right back", "Play with us" with a
 * QR code to the room, "Technical difficulties" and "Thanks for watching".
 *
 * Each scene exists twice, after the same design: in QML (qml/scenes/), drawn into the
 * app's own live stream in place of the game picture (StreamView's live overlay), and
 * as a page of the overlay server for an OBS browser source (/scene/<id>). Both are
 * filled from here: the players with their pictures and who talks, the room and the
 * game, the countdown, the session's time and the state of the connection.
 *
 * Whoever asked to be left out of streams (MediaFlags::kMediaNoStreams) appears as
 * "Player N", without picture or webcam (streampeople.h). Scenes never show addresses or invites:
 * how to get in is the public page of public rooms, or "ask for an invite".
 *
 * What the player fills in once (channel, next stream, minutes, texts) is kept in
 * "scenes/<key>" of the configuration file, offered to QML as a property map like
 * Chiaki.hud: read with `values.channel`, change with `set()`.
 */
class LiveScenes : public QObject
{
	Q_OBJECT
	/** The scene chosen for the stream: "game" (none), "starting", "lobby", "brb", "play", "difficulties", "ending". */
	Q_PROPERTY(QString current READ current NOTIFY sceneChanged)
	/** What the stream shows right now: `current`, or "difficulties" by itself while the connection is lost. */
	Q_PROPERTY(QString shown READ shown NOTIFY sceneChanged)
	/** Every scene: {id, name}, "game" first. */
	Q_PROPERTY(QVariantList scenes READ scenes CONSTANT)
	Q_PROPERTY(QObject *values READ valuesObject CONSTANT)
	/** Everything the scenes show; see BuildData(). */
	Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
	/** A word about a scene's music that could not be played as chosen: scene -> text. */
	Q_PROPERTY(QVariantMap musicNotes READ musicNotes NOTIFY musicNotesChanged)
	/**
	 * The looks installed (scenepacks.h, Installed()); the app's own is not among them. Each with
	 * `locked`: it came with a membership and no valid supporter key is set (scenepacks::Usable()),
	 * so it is listed but cannot be chosen.
	 */
	Q_PROPERTY(QVariantList looks READ looks NOTIFY lookChanged)
	/**
	 * The project's looks released so far (server/looks/psrpt_looks.php), newest first: id, name,
	 * version, size, previewUrl, installed, update (a newer one than the installed), busy (being
	 * fetched), owned (a code redeemed here covers it), locked (the installed one is locked, as in
	 * looks), shopUrl (its item on Ko-fi, or the shop); and for the look of the week (weeklylook.h)
	 * from ("YYYY-MM-DD" or ""), day ("7 Dec" in the user's locale, or ""), isNew (out within the last
	 * 7 days, by UTC date), tried (chosen here at least once), noticed (its window was seen here), ribbon ("New this week": new, and not
	 * installed or never chosen), byItself (it came by itself to a supporter), accent (its colour:
	 * the list's or the installed pack's, or ""), showUrls (more of it for the shop, by name: lobby, brb,
	 * play, difficulties, ending, ground (its background without words), alerts (a picture) and music
	 * (a short piece, MP3); only what the server has).
	 */
	Q_PROPERTY(QVariantList storeLooks READ storeLooks NOTIFY storeChanged)
	/** Why the project's looks could not be listed or fetched; empty when all is well. */
	Q_PROPERTY(QString storeProblem READ storeProblem NOTIFY storeChanged)
	/**
	 * The next look as the project's list tells it ahead of its day: empty with none; else from
	 * ("YYYY-MM-DD"), day ("11 Dec"), date ("Friday, 11 December"), weekday ("Friday"), all in the
	 * user's locale, hint, tease (its picture, a data: URL, or ""), days (left, in calendar days
	 * where the user is) and when ("in 6 days", "tomorrow", "today"). Nothing that names the look:
	 * the server keeps that until its day.
	 */
	Q_PROPERTY(QVariantMap nextLook READ nextLook NOTIFY storeChanged)
	/** The look whose piece of music plays in the shop now (listen()), "" for none; listeningBusy while it comes. */
	Q_PROPERTY(QString listening READ listening NOTIFY listeningChanged)
	Q_PROPERTY(bool listeningBusy READ listeningBusy NOTIFY listeningChanged)
	/** What of it plays: "music" (a piece of its music) or "sounds" (its alerts' sounds, Hear its alerts). */
	Q_PROPERTY(QString listeningShow READ listeningShow NOTIFY listeningChanged)
	/**
	 * This week's look is due its notice in the main window (once per look, never during a session):
	 * id, name, previewUrl, accent, and the next look's hint and weekday ("" without); empty with none.
	 * Shown with weeklyNoticeShown().
	 */
	Q_PROPERTY(QVariantMap weeklyNotice READ weeklyNotice NOTIFY weeklyNoticeChanged)
	/**
	 * The look the scenes have: an installed pack's id, or "" for the app's own. Also "" while the
	 * chosen one is locked: it stays chosen (lockedLook) and comes back by itself with a valid key.
	 */
	Q_PROPERTY(QString look READ look NOTIFY lookChanged)
	/** The chosen look while it is locked, {id, name}; empty when the chosen look is in use. */
	Q_PROPERTY(QVariantMap lockedLook READ lockedLook NOTIFY lookChanged)
	/** What the scenes are drawn with: colors (every role), background (file URL or ""). */
	Q_PROPERTY(QVariantMap theme READ theme NOTIFY lookChanged)
	/**
	 * How the lobby lays out its people on this computer, and so in its own stream and in OBS:
	 * "grid" (all alike), "talker" (who talks is big, the others in a strip) or "one" (lobbyFocus
	 * is big). Grid and talker are kept (scenes/lobby_layout); one person lasts while they are there.
	 */
	Q_PROPERTY(QString lobbyLayout READ lobbyLayout NOTIFY lobbyChanged)
	/** With "one": the place (slot) of who is big; -1 otherwise. */
	Q_PROPERTY(int lobbyFocus READ lobbyFocus NOTIFY lobbyChanged)

	public:
		LiveScenes(Settings *settings, QObject *parent = nullptr);

		QString current() const { return scene; }
		QString shown() const;
		QVariantList scenes() const;
		QObject *valuesObject() { return &map; }
		QVariantMap data() const { return qml_data; }

		/** Shows a scene in the stream ("game" for the game). Starting soon and Be right back start their clock. */
		Q_INVOKABLE void show(const QString &id);
		Q_INVOKABLE void set(const QString &key, const QVariant &value);
		/** The countdown of Starting soon, from the minutes set. */
		Q_INVOKABLE void restartCountdown();
		/** Scene texts with {game}, {host}, {me}, {players}, {channel}; empty when a placeholder has no value. */
		Q_INVOKABLE QString fill(const QString &text) const;
		/** Addresses of the scenes for OBS, by id, or empty while the overlay server is off. */
		Q_INVOKABLE QVariantMap obsUrls() const;
		QString lobbyLayout() const;
		int lobbyFocus() const { return lobbyLayout() == QLatin1String("one") ? lobby_focus : -1; }
		/**
		 * The lobby's layout: "grid" or "talker", kept; or "one", for who talks now, else the
		 * host, else the first.
		 */
		Q_INVOKABLE void setLobbyLayout(const QString &layout);
		/** One person big in the lobby; -1 back to the grid or "talker", whichever was chosen. */
		Q_INVOKABLE void focusLobby(int slot);
		/** Puts an address on the clipboard (for OBS). */
		Q_INVOKABLE void copy(const QString &text) const;
		/**
		 * Writes a scene collection for OBS (Scene Collection → Import): "Game with overlay"
		 * (this app's window, the overlay with the Twitch elements, the alerts) and every scene
		 * as a browser source of the overlay server, the alerts on each. Asks where to save it;
		 * gives the file, or nothing when cancelled or it could not be written.
		 */
		Q_INVOKABLE QString exportObs();
		/** Asks for music files of the player's own for a scene (MP3, Ogg, FLAC, WAV); adds them. */
		Q_INVOKABLE void chooseMusicFiles(const QString &scene);
		Q_INVOKABLE void removeMusicFile(const QString &scene, int index);

		QVariantMap musicNotes() const { return music_notes; }
		QVariantList looks() const;
		QString look() const;
		QVariantMap lockedLook() const;
		QVariantMap theme() const;
		/**
		 * Checks again whether the looks of a membership may be used (a valid supporter key, and
		 * which looks were bought here): at start, when the key changes or a code brings looks, and
		 * every hour, so that a key that runs out while the app is open takes effect.
		 */
		void CheckSupporter();
		/** Gives the scenes a look ("" for the app's own). */
		Q_INVOKABLE void setLook(const QString &id);
		/** Asks for a .psrptpack file and installs it; gives why not, or "" when it worked (or was cancelled). */
		Q_INVOKABLE QString installLook();
		/** Installs a .psrptpack file; gives why not, or "". */
		Q_INVOKABLE QString installLookFile(const QString &path);
		Q_INVOKABLE void removeLook(const QString &id);
		QVariantList storeLooks() const;
		QString storeProblem() const { return store_problem; }
		/** Asks the project for its looks again. */
		Q_INVOKABLE void refreshStore();
		/**
		 * Fetches one of the project's looks, installs it and uses it: as this installation when a
		 * code redeemed here covers it, with the supporter key otherwise.
		 */
		Q_INVOKABLE void installStoreLook(const QString &id);
		/** The same without using it: it waits among the looks until it is chosen (the notice's Install). */
		Q_INVOKABLE void addStoreLook(const QString &id);
		QVariantMap nextLook() const;
		QString listening() const { return listening_look; }
		bool listeningBusy() const { return listening_busy; }
		QString listeningShow() const { return listening_show; }
		/**
		 * The shop: a short piece of a look's music (its showUrls' music), or its alerts' sounds one after another
		 * (show "sounds", Hear its alerts), on this computer only, never in the stream; again for the same, or
		 * another, stops it first. One at a time.
		 */
		Q_INVOKABLE void listen(const QString &look, const QString &show = QStringLiteral("music"));
		Q_INVOKABLE void stopListening();
		QVariantMap weeklyNotice() const { return weekly_notice; }
		/** The notice of this look is on the screen: never again for it. */
		Q_INVOKABLE void weeklyNoticeShown(const QString &id);
		/** Tell me on Friday or installing by themselves was switched (QmlSettings::looksWeeklyChanged). */
		void WeeklySettingsChanged();
		/** The look's background for the OBS pages; empty with none. */
		QByteArray LookBackground(QByteArray *type) const;
		/** The look's face for the scenes' headings, for the OBS pages; empty when it has none for them. */
		QByteArray LookFont(QByteArray *type) const;
		/** A scene's own track: the look's, or the app's ("builtin"); type: its media type. */
		QByteArray BuiltinMusic(const QString &scene, QByteArray *type) const;
		/** A setting, for SceneMusic. */
		QVariant Value(const QString &key) const { return map.value(key); }
		/** Said once in the app (the Stream scenes page), never on the stream. */
		void SetMusicNote(const QString &scene, const QString &note);
		/**
		 * A scene's music for the OBS pages: "builtin" (the app's own) or the number of one of
		 * the player's files, never a path; type: its media type. Empty when there is none.
		 */
		QByteArray MusicFile(const QString &scene, const QString &which, QByteArray *type) const;

		void SetSession(StreamSession *session);
		/** The game on the console, as the console's own list says (empty: unknown). */
		void SetGame(const QString &name);
		/** The console connection is being made again (Chiaki.reconnecting). */
		void SetReconnecting(bool reconnecting);
		/** Where the overlay server is, for obsUrls(); empty while it is off. */
		void SetOverlayUrl(const QString &url);
		/** How many scene pages are open in OBS: they need the data even without a stream. */
		void SetPageClients(int count);

		/** A picture of the game (JPEG, 640x360) is wanted: the decoder thread asks, at most every few seconds. */
		bool TakeGamePictureRequest() { return picture_wanted.fetchAndStoreRelaxed(0) != 0; }
		void SetGamePicture(const QByteArray &jpeg);
		QByteArray GamePicture() const { return game_picture; }

		/** The data for the scene pages: pictures as addresses of the overlay server. */
		QByteArray PageJson() const { return page_json; }
		/** The QR code to the room's page as SVG; empty when there is none to show. */
		QByteArray QrSvg() const { return qr_svg; }
		/** The QR code to the public page, for the scene pages' demo (?demo=1). */
		static QByteArray DemoQrSvg();
		/** The QR code of any address as rows of modules ("0101..."), as the scenes draw it in QML (qrRows). */
		static QVariantList QrRows(const QString &url);

	signals:
		void sceneChanged();
		void dataChanged();
		void valuesChanged();
		void musicNotesChanged();
		void lookChanged();
		void storeChanged();
		/** A store list brought a look the one before did not have: the lists of its pieces are asked again (QmlBackend). */
		void looksReleased();
		void weeklyNoticeChanged();
		void lobbyChanged();
		void listeningChanged();

	private:
		/** Its list asked for again soon after a failure (looksfetch.h). */
		looksfetch::ListRetry list_retry { this, [this] { RefreshDue(); } };
		/** The lists QML reads element by element, built once per change (listcache.h) */
		ListCache<QVariantList> looks_cache, store_cache;
		QVariantList BuildLooks() const;
		QVariantList BuildStoreLooks() const;
		QString listening_look;
		QString listening_show;
		bool listening_busy = false;
		quint64 listening_serial = 0;
		/** The QAudioSink playing it, with its buffer as its child (only with Qt Multimedia). */
		QObject *listening_sink = nullptr;
		/**
		 * Who the lobby shows big with "talker": who talks; on to another one who talks only after
		 * a moment, so that two talking at once do not make it jump back and forth, and kept while
		 * nobody talks. -1 until somebody talked.
		 */
		struct Speaker
		{
			int slot = -1;
			qint64 since_ms = 0;
			void Update(const QList<int> &talking, const QList<int> &present, qint64 now_ms);
		};
		void Store(const QString &key, const QVariant &value);
		void Refresh();
		void UpdateTimer();
		void BuildQr(const QString &url);
		/** The chosen look as Installed() lists it, or empty (none chosen, or gone). */
		QVariantMap ChosenLook() const;
		/** Fetches and installs one of the project's looks; uses it when `use`; `by_itself`: a supporter's new look, quietly. */
		void InstallStore(const QString &id, bool use, bool by_itself);
		/**
		 * The look of the week after the list came, the settings changed or a session ended: a
		 * supporter's new looks by themselves, then the notice; both wait while a session runs.
		 */
		void AfterStore();
		void InstallNextByItself();
		/**
		 * Whether this installation uses stream scenes, as far as its settings tell: a look chosen now
		 * or ever, one installed, the overlay for OBS on, or live streaming set up (a stream key
		 * saved, or Twitch signed in).
		 */
		bool UsesScenes() const;
		/** At the start, every 6 hours and when a session ends: the project's list, unless a session runs. */
		void RefreshDue();
		/** Every hour: a new day (UTC or where the user is) changes what is new and the days left. */
		void CheckDay();
		/** Arms release_timer for the next moment a look may come out (releaseday::MsToNextRelease()). */
		void ArmReleaseTimer();
		/** Adds an id to a list of the settings (looks/tried, ...). */
		void Remember(QStringList (Settings::*get)() const, void (Settings::*set)(const QStringList &), const QString &id);

		Settings *settings;
		/** As CheckSupporter() last found them: a valid supporter key is set, the looks bought here. */
		bool supporter_valid = false;
		QStringList looks_redeemed;
		/** The looks this installation has a valid ownership proof for (supporter::Proven()). */
		QStringList looks_proven;
		QTimer supporter_timer;
		/** Fires right after the next moment a look may come out (ArmReleaseTimer()). */
		QTimer release_timer;
		QQmlPropertyMap map;
		QNetworkAccessManager *store_net = nullptr;
		QVariantList store_list;
		QString store_problem;
		QSet<QString> store_busy;
		/** The next look as the list told it: from, hint, tease (a data: URL or ""); empty with none. */
		QVariantMap store_next;
		/** Every 6 hours (first shortly after the start): RefreshDue(). */
		QTimer store_timer;
		/** A refresh, or what follows one (AfterStore()), waits for the session to end. */
		bool store_due = false;
		bool weekly_due = false;
		/** A supporter's new looks to install by themselves, one after the other. */
		QStringList by_itself_queue;
		QVariantMap weekly_notice;
		/** The days CheckDay() last saw: UTC and where the user is. */
		QDate day_utc;
		QDate day_local;
		QVariantMap music_notes;
		class SceneMusic *music = nullptr;
		QPointer<StreamSession> session;
		QString scene = QStringLiteral("game");
		/** Just talk (no game shared): the lobby came up by itself once in this session. */
		bool talk_lobby_done = false;
		/** "One person" is chosen: who; -1 shows the layout of scenes/lobby_layout. */
		int lobby_focus = -1;
		/** Who talks for everybody's eyes (streams), and leaving oneself out (one's own screen). */
		Speaker speaker_all;
		Speaker speaker_others;
		bool reconnecting = false;
		QString game;
		QString overlay_url;
		int page_clients = 0;
		QTimer timer;
		QAtomicInteger<int> picture_wanted = 0;
		qint64 picture_asked_ms = 0;
		QByteArray game_picture;
		int picture_serial = 0;
		qint64 countdown_end_ms = 0;
		qint64 break_end_ms = 0;
		qint64 session_start_ms = 0;
		qint64 session_end_ms = 0;
		/** Everybody who was in the session (as streams may show them), for Thanks for watching. */
		streampeople::Seen seen;
		QString qr_url;
		QByteArray qr_svg;
		QVariantList qr_rows;
		QVariantMap qml_data;
		QByteArray page_json;
		/** The look's face on the headings (theme()): its font, loaded once; -1 with none. */
		mutable QString face_key;
		mutable QString face_family;
		mutable int face_font_id = -1;
};

#endif // CHIAKI_LIVESCENES_H
