// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_OVERLAYSERVER_H
#define CHIAKI_OVERLAYSERVER_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTimer>
#include <QVariantMap>

class QTcpSocket;
class Settings;
class StreamSession;
class LiveScenes;
class LiveAlerts;
class TwitchElements;

/**
 * Serves the stream overlay: a web page for an OBS browser source that shows
 * the players of a session, who is in control and everybody's controller,
 * their webcams, and plays their conversation.
 *
 * A very small HTTP server on this computer only, which answers at its own address
 * and not other web pages (localhttp.h). The page and the controller
 * skins come out of the application's resources; the live data, the webcams'
 * pictures and the conversation's raw audio are pushed to the page over one
 * WebSocket (/feed, res/overlay/feed.js). One, because a browser opens only six
 * ordinary connections at a time to one address, for all of its pages together:
 * several sources with webcams in one OBS would wait for each other for ever.
 */
class OverlayServer : public QObject
{
	Q_OBJECT

	public:
		explicit OverlayServer(Settings *settings, QObject *parent = nullptr);
		~OverlayServer();

		/** Starts, stops or moves the server to match the settings, and tells open pages about new options. */
		void ApplySettings();
		void SetSession(StreamSession *session);
		/** Somebody's emote (StreamSession::coplayEmote): an "emote" event to the overlay pages. */
		void OnEmote(const QVariantMap &emote);
		/** Where the premium emote packs' pictures are, for the overlay's emotes. */
		void SetEmotes(class LiveEmotes *e) { emotes = e; }
		/** Where the entrances' drawings are (Pop in's from the resources, premium ones kept by LiveEntrances). */
		void SetEntrances(class LiveEntrances *e) { entrances = e; }
		/** The stream scenes, for the scene pages (/scene/<id>). */
		void SetScenes(LiveScenes *scenes);
		/** The Twitch alerts, for the alerts page (/alerts). */
		void SetAlerts(LiveAlerts *alerts);
		/** The Twitch elements, for the overlay page (event "twitch"). */
		void SetTwitchElements(TwitchElements *elements);
		/**
		 * Demo (Settings › Controller skins, as in CryptoPad): while no session runs, the page shows
		 * one player, `player` (the overlay's fields: name, controller, look, lookColour, …), whose
		 * controller plays by itself (DemoPad), for setting up a scene without a controller.
		 */
		void SetDemo(bool on, const QJsonObject &player);
		/** The demo's controller at `t` seconds: CryptoPad's demo_state, as padshapes.js demoPad(). */
		static QJsonObject DemoPad(double t);

		bool IsRunning() const { return server.isListening(); }
		QString Url() const;
		QString LastError() const { return last_error; }

		/** Names of the controller skins that can be used. */
		static QStringList Skins();

	signals:
		void StateChanged();
		/** The overlay page was arranged in a browser: setting names and their new values. */
		void LayoutEdited(const QVariantMap &values);

	private:
		class LiveEmotes *emotes = nullptr;
		class LiveEntrances *entrances = nullptr;
		void OnNewConnection();
		void OnReadyRead(QTcpSocket *socket);
		/** own_page: the page of this server that is asked sent it (localhttp.h). */
		void Handle(QTcpSocket *socket, const QByteArray &method, const QString &path, const QString &query, bool own_page);
		void Respond(QTcpSocket *socket, int status, const QByteArray &content_type, const QByteArray &body, bool cacheable = false);
		void ServeResource(QTcpSocket *socket, const QString &resource, bool cacheable);
		void ServePad(QTcpSocket *socket, const QString &skin);
		/** The live data for a page ("scene=1", "alerts=1": for one of those); `key`: over its WebSocket, which asked with it. */
		void StartEvents(QTcpSocket *socket, const QString &query, const QByteArray &key = QByteArray());
		void ServeFile(QTcpSocket *socket, const QString &path, const QByteArray &type);
		void SendEvent(QTcpSocket *socket, const QByteArray &event, const QByteArray &json);
		void StartCam(QTcpSocket *socket, int slot);
		void SendPicture(QTcpSocket *socket, const QByteArray &jpeg);
		void StartVoice(QTcpSocket *socket);
		struct Page;
		void SendFrame(QTcpSocket *socket, quint8 kind, const QByteArray &payload);
		/** What a page has not taken yet, without its webcams' pictures: those wait for each other. */
		qint64 Behind(QTcpSocket *socket) const;
		void OnPageData(QTcpSocket *socket);
		/**
		 * {"voice": true, "cams": [1, 3]}: what the page plays and shows; {"seen": 1}: that player's picture is shown;
		 * {"there": true}: the answer to a "there" event.
		 */
		void OnPageText(QTcpSocket *socket, const QByteArray &json);
		void SendPictures(QTcpSocket *socket, Page &page);
		void UpdateVoiceTap();
		void UpdateTimer();
		void Tick();
		QByteArray ConfigJson() const;
		QByteArray StateJson() const;
		QByteArray ChatJson() const;

		Settings *settings;
		QTcpServer server;
		QPointer<StreamSession> session;
		bool demo_on = false;
		QJsonObject demo_player;
		QHash<QTcpSocket *, QByteArray> pending; // request bytes received so far
		QList<QTcpSocket *> event_clients;
		/** Event clients that are scene pages: they also get the scenes' data. */
		QList<QTcpSocket *> scene_clients;
		QPointer<LiveScenes> scenes;
		/** Event clients that are alert pages. */
		QList<QTcpSocket *> alert_clients;
		QPointer<LiveAlerts> alerts;
		QByteArray last_alert;
		QPointer<TwitchElements> twitch_elements;
		QByteArray last_twitch;
		QByteArray last_scene;
		int scene_tick = 0;
		struct CamClient
		{
			int slot = 0;
			quint64 serial = 0; // of the picture sent last
		};
		QHash<QTcpSocket *, CamClient> cam_clients;
		/** An event client that came with a WebSocket, which carries its webcams and, as a voice client, the sound too. */
		struct Page
		{
			struct Cam
			{
				int slot = 0;
				quint64 serial = 0; // of the picture sent last
				int waiting = 0; // its size, until the page has shown it
				qint64 sent_ms = 0;
			};
			QByteArray in; // the part of a message that is there
			QList<Cam> cams;
			bool state_due = false; // it was too far behind for the last state
			qint64 asked_ms = 0; // when the "there" event went that it has not answered yet
			qint64 answered_ms = 0;
			/** For how long it has not answered. */
			qint64 Late(qint64 now) const { return asked_ms ? now - asked_ms : 0; }
		};
		QHash<QTcpSocket *, Page> pages;
		QList<QTcpSocket *> voice_clients;
		bool tap_on = false;
		bool tap_own = false;
		QPointer<StreamSession> tap_session;
		QTimer timer;
		QByteArray last_state;
		QByteArray last_chat;
		QByteArray last_config;
		qint64 last_keepalive_ms = 0;
		QString last_error;
};

#endif // CHIAKI_OVERLAYSERVER_H
