// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Twitch login and its events (gui/src/twitch.cpp) against a stand-in for Twitch on this computer, in the same
// process: access tokens run out, a refresh token works once, the network and Twitch fail for a while. The settings
// and the password store are the test's own (test/twitch/settings.h, keystore:: below).
//
//   build/gui/twitch-test

#include "keystore.h"
#include "settings.h"
#include "twitch.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

#include <cstdio>
#include <functional>
#include <memory>
#include <utility>

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui")

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good, const QString &detail = QString())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
	if(!detail.isEmpty())
		std::printf("  got: %s\n", qPrintable(detail));
}

static bool WaitFor(const std::function<bool()> &ok, int ms = 8000)
{
	QElapsedTimer since;
	since.start();
	while(!ok() && since.elapsed() < ms)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	return ok();
}

static void Wait(int ms)
{
	WaitFor([] { return false; }, ms);
}

// ---- the password store

static QHash<QString, QString> store;

namespace keystore {
bool Save(const QString &name, const QString &secret, QString *) { store.insert(name, secret); return true; }
QString Load(const QString &name) { return store.value(name); }
void Remove(const QString &name) { store.remove(name); }
QString StoreName() { return QString(); }
} // namespace keystore

static const QString kTokens = QStringLiteral("twitch-tokens");

static void Keep(const QString &access, const QString &refresh)
{
	store.insert(kTokens, QString::fromUtf8(QJsonDocument(QJsonObject { { "access", access }, { "refresh", refresh } }).toJson(QJsonDocument::Compact)));
}

static QString Kept(const char *which)
{
	return QJsonDocument::fromJson(store.value(kTokens).toUtf8()).object().value(QLatin1String(which)).toString();
}

// ---- Twitch

class StandIn : public QObject
{
	public:
		StandIn()
		{
			connect(&server, &QTcpServer::newConnection, this, [this] {
				while(QTcpSocket *s = server.nextPendingConnection())
				{
					connect(s, &QTcpSocket::readyRead, this, [this, s] { Read(s); });
					connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
				}
			});
			server.listen(QHostAddress::LocalHost);
			port = server.serverPort();
		}

		void Off() { server.close(); Drop(); }
		void On() { server.listen(QHostAddress::LocalHost, port); }
		/** The event connection drops. */
		void Drop()
		{
			if(events)
				events->abort();
		}
		/** The access token that counts runs out; only its refresh token brings another. */
		void RunOut() { access = QStringLiteral("gone"); }
		void Forget()
		{
			validates = renewals = renewals_refused = connections = 0;
			calls.clear();
			asked.clear();
		}

		quint16 port = 0;
		QString access = QStringLiteral("a0");
		QString refresh = QStringLiteral("r0");
		int number = 0;
		/** What the login's and the token's address answer instead, or 0: as they should. */
		int validate_status = 0;
		int token_status = 0;
		/** Kinds of events that get this status, once each or always. */
		QHash<QString, int> once, always;

		int validates = 0, renewals = 0, renewals_refused = 0, connections = 0;
		QStringList calls;
		QHash<QString, int> asked; // subscriptions, by kind
		QList<std::function<void()>> held; // answers to /slow

	private:
		void Answer(QTcpSocket *s, int status, const QJsonObject &body)
		{
			const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
			s->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json\r\nContent-Length: "
				+ QByteArray::number(json.size()) + "\r\nConnection: close\r\n\r\n" + json);
			s->disconnectFromHost();
		}

		void Read(QTcpSocket *s)
		{
			if(s == events)
			{
				s->readAll();
				return;
			}
			const QByteArray in = s->property("in").toByteArray() + s->readAll();
			s->setProperty("in", in);
			const int end = in.indexOf("\r\n\r\n");
			if(end < 0)
				return;
			QHash<QByteArray, QByteArray> headers;
			const QList<QByteArray> lines = in.left(end).split('\n');
			for(const QByteArray &line : lines)
				headers.insert(line.left(line.indexOf(':')).trimmed().toLower(), line.mid(line.indexOf(':') + 1).trimmed());
			const QByteArray body = in.mid(end + 4);
			if(body.size() < headers.value("content-length").toInt())
				return;
			Handle(s, QString::fromUtf8(lines[0].split(' ').value(1)), headers, body);
		}

		void Handle(QTcpSocket *s, const QString &path, const QHash<QByteArray, QByteArray> &headers, const QByteArray &body)
		{
			const QString token = QString::fromUtf8(headers.value("authorization")).section(' ', 1);
			if(path == "/ws")
			{
				connections++;
				events = s;
				s->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
					+ QCryptographicHash::hash(headers.value("sec-websocket-key") + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64() + "\r\n\r\n");
				const QByteArray json = QJsonDocument(QJsonObject { { "metadata", QJsonObject { { "message_type", "session_welcome" } } },
					{ "payload", QJsonObject { { "session", QJsonObject { { "id", QString("s%1").arg(connections) }, { "keepalive_timeout_seconds", 600 } } } } } }).toJson(QJsonDocument::Compact);
				QByteArray frame("\x81\x7e", 2);
				frame.append(static_cast<char>(json.size() >> 8)).append(static_cast<char>(json.size() & 0xff));
				s->write(frame + json);
			}
			else if(path == "/id/oauth2/validate")
			{
				validates++;
				if(validate_status)
					Answer(s, validate_status, { { "status", validate_status }, { "message", "not now" } });
				else if(token != access)
					Answer(s, 401, { { "status", 401 }, { "message", "invalid access token" } });
				else
					Answer(s, 200, { { "login", "nova" }, { "user_id", "42" }, { "scopes", QJsonArray { "user:read:chat", "user:write:chat" } } });
			}
			else if(path == "/id/oauth2/token")
			{
				const QUrlQuery form(QString::fromUtf8(body));
				const bool device = form.hasQueryItem("device_code");
				if(!device)
					renewals++;
				if(token_status)
					Answer(s, token_status, { { "status", token_status }, { "message", "not now" } });
				else if(!device && form.queryItemValue("refresh_token") != refresh)
				{
					renewals_refused++;
					Answer(s, 400, { { "status", 400 }, { "message", "Invalid refresh token" } });
				}
				else
				{
					number++;
					access = QString("a%1").arg(number);
					refresh = QString("r%1").arg(number);
					Answer(s, 200, { { "access_token", access }, { "refresh_token", refresh } });
				}
			}
			else if(path == "/id/oauth2/device")
				Answer(s, 200, { { "device_code", "d" }, { "user_code", "ABCD" }, { "verification_uri", "http://localhost/" }, { "interval", 1 }, { "expires_in", 600 } });
			else if(path == "/id/oauth2/revoke")
				Answer(s, 200, {});
			else
			{
				calls.append(path);
				const bool good = token == access;
				const QString type = QJsonDocument::fromJson(body).object().value("type").toString();
				if(!type.isEmpty())
					asked[type]++;
				const int instead = once.contains(type) ? once.take(type) : always.value(type);
				if(path == "/api/slow" && !good)
					held.append([this, s] { Answer(s, 401, {}); });
				else if(!good || path == "/api/never")
					Answer(s, 401, { { "message", "Invalid OAuth token" } });
				else if(instead)
					Answer(s, instead, { { "message", "no" } });
				else
					Answer(s, type.isEmpty() ? 200 : 202, { { "data", QJsonArray { path } } });
			}
		}

		QTcpServer server;
		QPointer<QTcpSocket> events;
};

static StandIn *twitch = nullptr;

/** The app with the login the password store has. */
struct App
{
	explicit App(const char *login = "nova")
	{
		settings.values = { { "twitch/client_id", "test" }, { "twitch/login", login }, { "twitch/user_id", *login ? "42" : "" } };
		client = std::make_unique<TwitchClient>(&settings);
		client->Start();
	}

	/** The kinds of events with that in `key`, or without it. */
	QStringList Kinds(const char *key, bool is = true) const
	{
		QStringList out;
		for(const QVariant &v : client->subscriptions())
		{
			if(v.toMap().value(QLatin1String(key)).toBool() == is)
				out.append(v.toMap().value("type").toString());
		}
		return out;
	}
	bool AllOn() const { return client->events() == "on" && Kinds("ok").size() == 33; }
	QString Now() const
	{
		return QString("%1, events %2, %3 on, %4 again, error \"%5\"; validates %6, renewals %7, refused %8").arg(client->state(), client->events())
			.arg(Kinds("ok").size()).arg(Kinds("again").size()).arg(client->error()).arg(twitch->validates).arg(twitch->renewals).arg(twitch->renewals_refused);
	}

	Settings settings;
	std::unique_ptr<TwitchClient> client;
};

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	StandIn stand_in;
	twitch = &stand_in;
	const QByteArray at = "127.0.0.1:" + QByteArray::number(stand_in.port);
	qputenv("PSRPT_TWITCH_ID_URL", "http://" + at + "/id");
	qputenv("PSRPT_TWITCH_API_URL", "http://" + at + "/api");
	qputenv("PSRPT_TWITCH_EVENTSUB_URL", "ws://" + at + "/ws");
	QLoggingCategory::setFilterRules(QStringLiteral("chiaki.gui.warning=false\nchiaki.gui.info=false"));
	Keep("a0", "r0");

	{
		App a;
		TwitchClient &client = *a.client;
		Check("a saved login gets every event", WaitFor([&] { return a.AllOn(); }), a.Now());
		Check("without a renewal it does not need", stand_in.validates == 1 && stand_in.renewals == 0, a.Now());
		Check("and may write", client.canWrite());

		// ---- the access token runs out, and the event connection drops
		stand_in.Forget();
		stand_in.RunOut();
		stand_in.Drop();
		Check("the connection is lost for a moment", WaitFor([&] { return client.events() == "error"; }), a.Now());
		Check("then every event is there again", WaitFor([&] { return a.AllOn(); }), a.Now());
		Check("the login was checked first, and renewed once", stand_in.validates == 2 && stand_in.renewals == 1 && stand_in.renewals_refused == 0
			&& stand_in.calls.size() == 33, a.Now());
		Check("the new tokens are kept", Kept("access") == stand_in.access && Kept("refresh") == stand_in.refresh);

		// ---- several calls find it run out at the same time
		stand_in.Forget();
		stand_in.RunOut();
		QList<int> got;
		for(int i = 0; i < 12; i++)
			client.Helix("GET", QString("/thing%1").arg(i), QJsonObject(), [&got](int status, const QJsonObject &) { got.append(status); });
		Check("every call is answered", WaitFor([&] { return got.size() == 12; }) && got == QList<int>(12, 200));
		Check("with one renewal for all", stand_in.renewals == 1 && stand_in.renewals_refused == 0 && stand_in.calls.size() == 24, a.Now());

		// ---- one whose 401 comes only after another call has brought the new token
		stand_in.Forget();
		stand_in.RunOut();
		got.clear();
		client.Helix("GET", "/slow", QJsonObject(), [&got](int status, const QJsonObject &) { got.append(status); });
		WaitFor([&] { return !stand_in.held.isEmpty(); });
		client.Helix("GET", "/fast", QJsonObject(), [&got](int status, const QJsonObject &) { got.append(status); });
		Check("the later call is done first", WaitFor([&] { return got == QList<int> { 200 }; }));
		for(const auto &answer : std::exchange(stand_in.held, {}))
			answer();
		Check("the late one is repeated with the new token", WaitFor([&] { return got == QList<int> { 200, 200 }; }));
		Check("without another renewal", stand_in.renewals == 1 && stand_in.calls.count("/api/slow") == 2, a.Now());

		// ---- a 401 that has nothing to do with the token's age
		stand_in.Forget();
		got.clear();
		client.Helix("GET", "/never", QJsonObject(), [&got](int status, const QJsonObject &) { got.append(status); });
		Check("a call that is refused anyway is repeated once", WaitFor([&] { return !got.isEmpty(); }) && got == QList<int> { 401 }
			&& stand_in.calls.size() == 2 && stand_in.renewals == 1, a.Now());

		// ---- Twitch cannot renew it right now
		for(const int status : { 503, 429, 500 })
		{
			stand_in.Forget();
			stand_in.RunOut();
			stand_in.token_status = status;
			got.clear();
			client.Helix("GET", "/thing", QJsonObject(), [&got](int s, const QJsonObject &) { got.append(s); });
			Check("the call says that there was no answer", WaitFor([&] { return !got.isEmpty(); }) && got == QList<int> { 0 }, a.Now());
			Check("the login stays", client.state() == "logged_in" && client.events() == "on" && Kept("refresh") == stand_in.refresh, a.Now());
			stand_in.token_status = 0;
			client.Helix("GET", "/thing", QJsonObject(), [&got](int s, const QJsonObject &) { got.append(s); });
			Check("and the next call renews it", WaitFor([&] { return got.size() == 2; }) && got.last() == 200, a.Now());
		}
	}

	// ---- events Twitch cannot give at the moment, and one it does not give this channel
	stand_in.Forget();
	stand_in.once = { { "channel.follow", 503 }, { "channel.cheer", 429 }, { "channel.raid", 500 } };
	stand_in.always = { { "channel.poll.begin", 403 } };
	{
		App a;
		Check("some events are missing", WaitFor([&] { return a.client->subscriptions().size() == 33; })
			&& a.Kinds("again") == QStringList({ "channel.follow", "channel.cheer", "channel.raid" }), a.Kinds("again").join(' '));
		Check("they are there soon", WaitFor([&] { return a.Kinds("ok").size() == 32; }) && a.Kinds("again").isEmpty(), a.Now());
		Check("the one that is refused stays so", a.Kinds("ok", false) == QStringList { "channel.poll.begin" });
		Wait(2500);
		Check("nothing is asked for without need", stand_in.asked.value("channel.follow") == 2 && stand_in.asked.value("channel.poll.begin") == 1
			&& stand_in.asked.value("stream.online") == 1);
	}
	stand_in.always.clear();

	// ---- Twitch's login service fails at the start
	for(const int status : { 503, 429, 404 })
	{
		stand_in.Forget();
		stand_in.validate_status = status;
		App a;
		Check("a problem of Twitch's is said", WaitFor([&] { return a.client->error().contains(QString::number(status)); }), a.Now());
		Check("the saved login stays", a.client->state() == "logged_in" && Kept("access") == stand_in.access && a.settings.GetValue("twitch/login") == "nova", a.Now());
		stand_in.validate_status = 0;
		Check("and is used once Twitch answers", WaitFor([&] { return a.AllOn(); }) && a.client->canWrite() && a.client->error().isEmpty(), a.Now());
	}

	// ---- the network is not there yet at the start, and the access token has run out
	stand_in.Forget();
	stand_in.RunOut();
	stand_in.Off();
	{
		App a;
		Check("no network at the start", WaitFor([&] { return !a.client->error().isEmpty(); }) && a.client->state() == "logged_in", a.Now());
		stand_in.On();
		Check("every event once it is there", WaitFor([&] { return a.AllOn(); }) && a.client->canWrite(), a.Now());
		Check("with one renewal", stand_in.renewals == 1 && stand_in.renewals_refused == 0, a.Now());
	}

	// ---- the regular check
	stand_in.Forget();
	qputenv("PSRPT_TWITCH_CHECK_SECONDS", "1");
	{
		App a;
		WaitFor([&] { return a.AllOn(); });
		stand_in.RunOut();
		Check("the login is checked while the events run, and renewed", WaitFor([&] { return stand_in.renewals == 1 && stand_in.validates >= 4; }), a.Now());
		stand_in.validate_status = 503;
		const int before = stand_in.validates;
		Check("a check without an answer changes nothing", WaitFor([&] { return stand_in.validates >= before + 2; }) && a.AllOn(), a.Now());
		stand_in.validate_status = 0;
		Check("all on the same connection", stand_in.connections == 1 && stand_in.asked.value("channel.follow") == 1, a.Now());
	}
	qunsetenv("PSRPT_TWITCH_CHECK_SECONDS");

	// ---- another window of the app renewed the login: its tokens are taken
	stand_in.Forget();
	{
		App a;
		WaitFor([&] { return a.AllOn(); });
		stand_in.access = "other";
		stand_in.refresh = "other-refresh";
		Keep("other", "other-refresh");
		QList<int> got;
		a.client->Helix("GET", "/thing", QJsonObject(), [&got](int status, const QJsonObject &) { got.append(status); });
		Check("another window's new login counts here too", WaitFor([&] { return !got.isEmpty(); }) && got == QList<int> { 200 }
			&& a.client->state() == "logged_in" && Kept("refresh") == "other-refresh", a.Now());

		// ---- Twitch refuses the login for good
		stand_in.Forget();
		stand_in.RunOut();
		stand_in.refresh = "gone";
		got.clear();
		for(int i = 0; i < 3; i++)
			a.client->Helix("GET", "/thing", QJsonObject(), [&got](int status, const QJsonObject &) { got.append(status); });
		Check("a refused login is over, for every call", WaitFor([&] { return got.size() == 3; }) && got == QList<int>(3, 401) && stand_in.renewals == 1, a.Now());
		Check("and gone from the password store", a.client->state() == "logged_out" && !store.contains(kTokens) && !a.client->error().isEmpty()
			&& a.settings.GetValue("twitch/login").toString().isEmpty(), a.Now());
		stand_in.Forget();
		Wait(2500);
		Check("nothing is asked of Twitch after that", stand_in.validates == 0 && stand_in.renewals == 0 && stand_in.connections == 0, a.Now());
	}

	// ---- logging in with a code, while Twitch has a problem in between
	stand_in.Forget();
	stand_in.token_status = 503;
	{
		App a("");
		a.client->logIn();
		Check("a code to confirm", WaitFor([&] { return a.client->state() == "code"; }), a.Now());
		Wait(2500);
		Check("it counts on while Twitch does not answer", a.client->state() == "code" && a.client->userCode() == "ABCD", a.Now());
		stand_in.token_status = 0;
		stand_in.validate_status = 503;
		Check("the login is kept as soon as it is there", WaitFor([&] { return a.client->state() == "logged_in"; }) && Kept("access") == stand_in.access, a.Now());
		stand_in.validate_status = 0;
		Check("and gets the events", WaitFor([&] { return a.AllOn(); }) && a.client->login() == "nova", a.Now());

		// ---- logging out while a check is under way
		a.client->logOut();
		Check("logged out", a.client->state() == "logged_out" && !store.contains(kTokens));
	}

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
