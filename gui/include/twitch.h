// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_TWITCH_H
#define CHIAKI_TWITCH_H

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class Settings;
class WebSocketClient;

/**
 * The player's Twitch account (Chiaki.twitch): logging in with Twitch's device code
 * (the app shows a code, the player confirms it on twitch.tv/activate; the app never
 * sees a password), and what happens on the channel, as Twitch's EventSub sends it over
 * a WebSocket: follows, subs, bits, raids, channel points, hype trains, polls and more.
 * Alerts (livealerts.h) and, later, viewer actions are built on it.
 *
 * Nothing of it passes through a server of ours: the app talks to Twitch directly.
 * The tokens are kept in the system's password store (keystore.h); the settings only
 * note who is logged in. The app is a public client: its id is built in
 * (PSRPT_TWITCH_CLIENT_ID), there is no secret.
 *
 * For tests, PSRPT_TWITCH_ID_URL, PSRPT_TWITCH_API_URL and PSRPT_TWITCH_EVENTSUB_URL
 * point it elsewhere, and PSRPT_TWITCH_TEST_TOKEN / PSRPT_TWITCH_TEST_USER log in
 * without Twitch; PSRPT_TWITCH_CHECK_SECONDS checks the login more often than every hour.
 */
class TwitchClient : public QObject
{
	Q_OBJECT
	/** "no_app" (no client id in this build), "logged_out", "code" (waiting for the player), "logged_in". */
	Q_PROPERTY(QString state READ state NOTIFY changed)
	Q_PROPERTY(QString login READ login NOTIFY changed)
	Q_PROPERTY(QString userCode READ userCode NOTIFY changed)
	Q_PROPERTY(QString verifyUrl READ verifyUrl NOTIFY changed)
	/** "off", "connecting", "on" or "error": the event connection. */
	Q_PROPERTY(QString events READ events NOTIFY changed)
	Q_PROPERTY(QString error READ error NOTIFY changed)
	/** Each kind of event: {type, ok, problem, again}; again: missing for the moment, asked for again. */
	Q_PROPERTY(QVariantList subscriptions READ subscriptions NOTIFY changed)
	/** The channel is live on Twitch (stream.online / stream.offline). */
	Q_PROPERTY(bool channelLive READ channelLive NOTIFY changed)
	/** The app may write in the chat; false with a login from before 1.4.5: log in again for it. */
	Q_PROPERTY(bool canWrite READ canWrite NOTIFY changed)
	/** "Show my stream in the room list": public rooms say when the host is live on Twitch. */
	Q_PROPERTY(bool showInRooms READ showInRooms WRITE setShowInRooms NOTIFY changed)

	public:
		TwitchClient(Settings *settings, QObject *parent = nullptr);
		~TwitchClient() override;

		QString state() const;
		QString login() const { return user_login; }
		QString userCode() const { return user_code; }
		QString verifyUrl() const { return verify_url; }
		QString events() const { return events_state; }
		QString error() const { return last_error; }
		QVariantList subscriptions() const { return subs; }
		bool channelLive() const { return channel_live; }
		bool showInRooms() const;
		void setShowInRooms(bool show);
		/** The login to show in the public room list now: live, logged in and switched on; else empty. */
		QString RoomStream() const;
		QString UserId() const { return user_id; }
		QString ClientId() const { return client_id; }
		/** The login lets the app write in the channel's chat (since 1.4.5: an older login does not). */
		bool canWrite() const { return can_write; }
		/** Writes in the channel's chat as the player; `done` gets an empty text, or what went wrong. */
		void SendChat(const QString &text, std::function<void(const QString &problem)> done);

		/** Starts logging in: a code appears (userCode) for the player to confirm on Twitch. */
		Q_INVOKABLE void logIn();
		Q_INVOKABLE void cancelLogIn();
		Q_INVOKABLE void logOut();
		/** Opens twitch.tv/activate with the code filled in. */
		Q_INVOKABLE void openVerify();
		Q_INVOKABLE void copyCode();

		/** Connects to Twitch with the saved login, if there is one (reads the password store). */
		void Start();

		/** A call to Twitch's API (Helix): path like "/channel_points/custom_rewards". */
		void Helix(const QByteArray &method, const QString &path, const QJsonObject &body,
			std::function<void(int status, const QJsonObject &reply)> done);

	signals:
		void changed();
		/** An EventSub notification: its type ("channel.follow") and the event. */
		void Event(const QString &type, const QJsonObject &event);

	private:
		void Post(const QUrl &url, const QByteArray &form, std::function<void(int, const QJsonObject &)> done);
		void PollToken();
		/** Checks the login, then connects to the events if they are not there; `again`: with an access token just renewed. */
		void Validate(bool again = false);
		/** Twitch did not say whether the login holds: it stays, and is checked again soon. */
		void CheckLater(int status);
		enum class Renewal { Done, Refused, Later };
		/** A new access token in place of `used`, which got a 401; one request at a time, however many need it. */
		void Refresh(const QString &used, std::function<void(Renewal)> done);
		/** Helix(), `again` with an access token just renewed. */
		void Call(const QByteArray &method, const QString &path, const QJsonObject &body, bool again,
			std::function<void(int status, const QJsonObject &reply)> done);
		bool LoadTokens();
		void SaveTokens();
		void SetLoggedOut(const QString &error);
		void Connect();
		void ScheduleReconnect();
		void OnMessage(const QByteArray &utf8);
		/** Asks for every kind of event, or for `only` these once more. */
		void Subscribe(const QString &session, const QStringList &only = QStringList());
		void SetSubscription(const QString &type, bool ok, const QString &problem, bool again = false);
		void Fail(const QString &message);

		Settings *settings;
		QNetworkAccessManager *network;
		QString client_id;
		QString id_url;
		QString api_url;
		QString eventsub_url;
		bool test_login = false;

		QString access_token;
		QString refresh_token;
		/** Who waits for the renewal that is under way. */
		QList<std::function<void(Renewal)>> refresh_waiting;
		QTimer validate_timer;
		QString user_login;
		QString user_id;
		bool can_write = false;

		// logging in
		QString device_code;
		QString user_code;
		QString verify_url;
		QTimer poll_timer;
		qint64 code_expires_ms = 0;

		// events
		QPointer<WebSocketClient> socket;
		QString events_state = QStringLiteral("off");
		QString session_id;
		/** Twitch asked us to move to another address: its welcome keeps our subscriptions. */
		bool moving = false;
		QTimer keepalive_timer;
		QTimer reconnect_timer;
		int reconnect_tries = 0;
		QVariantList subs;
		/** The kinds of events to ask for again when the timer is up. */
		QStringList subscribe_again;
		QTimer subscribe_timer;
		int subscribe_tries = 0;
		bool channel_live = false;
		QString last_error;
};

#endif // CHIAKI_TWITCH_H
