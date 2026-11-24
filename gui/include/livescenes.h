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
 * "Player N", without picture or webcam. Scenes never show addresses or invites:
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
	/** The looks installed (scenepacks.h, Installed()); the app's own is not among them. */
	Q_PROPERTY(QVariantList looks READ looks NOTIFY lookChanged)
	/** The look the scenes have: an installed pack's id, or "" for the app's own. */
	Q_PROPERTY(QString look READ look NOTIFY lookChanged)
	/** What the scenes are drawn with: colors (every role), background (file URL or ""). */
	Q_PROPERTY(QVariantMap theme READ theme NOTIFY lookChanged)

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
		QVariantMap theme() const;
		/** Gives the scenes a look ("" for the app's own). */
		Q_INVOKABLE void setLook(const QString &id);
		/** Asks for a .psrptpack file and installs it; gives why not, or "" when it worked (or was cancelled). */
		Q_INVOKABLE QString installLook();
		/** Installs a .psrptpack file; gives why not, or "". */
		Q_INVOKABLE QString installLookFile(const QString &path);
		Q_INVOKABLE void removeLook(const QString &id);
		/** The look's background for the OBS pages; empty with none. */
		QByteArray LookBackground(QByteArray *type) const;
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

	signals:
		void sceneChanged();
		void dataChanged();
		void valuesChanged();
		void musicNotesChanged();
		void lookChanged();

	private:
		void Store(const QString &key, const QVariant &value);
		void Refresh();
		void UpdateTimer();
		void BuildQr(const QString &url);

		Settings *settings;
		QQmlPropertyMap map;
		QVariantMap music_notes;
		class SceneMusic *music = nullptr;
		QPointer<StreamSession> session;
		QString scene = QStringLiteral("game");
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
		QStringList seen_names;
		QSet<int> seen_slots;
		QString qr_url;
		QByteArray qr_svg;
		QVariantList qr_rows;
		QVariantMap qml_data;
		QByteArray page_json;
};

#endif // CHIAKI_LIVESCENES_H
