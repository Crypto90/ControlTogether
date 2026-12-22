// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The merged chat in the app for computers (gui/src/streamchat.cpp): chat.js in Qt's engine, Twitch's events, TikNova's
// feed from a server here that answers as TikNova does, what the picture gets, !join from both. What chat.js itself
// decides is tested in test/web/streamchat.test.mjs.

#include "streamchat.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

#include <cstdio>

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui", QtInfoMsg);

static int checks = 0, failed = 0;
#define CHECK(x) Check(static_cast<bool>(x), #x, __LINE__)
static void Check(bool ok, const char *what, int line)
{
	checks++;
	if(!ok)
	{
		failed++;
		std::printf("    FAILED test/streamchat.cpp:%d: %s\n", line, what);
	}
}

template<typename F> static bool WaitFor(F &&done, int ms)
{
	QElapsedTimer timer;
	timer.start();
	while(!done() && timer.elapsed() < ms)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	return done();
}

/** TikNova as this class sees it: its list of overlays, and its feed, which stays open. */
struct Tiknova : QTcpServer
{
	QPointer<QTcpSocket> feed;
	int feeds = 0;
	Tiknova()
	{
		connect(this, &QTcpServer::newConnection, this, [this]() {
			QTcpSocket *s = nextPendingConnection();
			connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
			connect(s, &QTcpSocket::readyRead, this, [this, s]() {
				const QByteArray path = s->readAll().split(' ').value(1);
				if(path == "/events")
				{
					s->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\n\r\n");
					feed = s;
					feeds++;
					return;
				}
				const QByteArray body = path == "/api/overlays" ? R"({"overlays":[{"id":"chat","path":"/overlay/chat"}]})" : "{}";
				s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
				s->disconnectFromHost();
			});
		});
	}
	void Say(const char *event, const QJsonObject &data)
	{
		const QByteArray line = QJsonDocument(QJsonObject{ { "event", QLatin1String(event) }, { "data", data } }).toJson(QJsonDocument::Compact);
		// In two pieces, as a network may bring it
		feed->write("data: " + line.left(9));
		feed->flush();
		feed->write(line.mid(9) + "\n\n");
		feed->flush();
	}
};

static QJsonObject Written(const char *id, const char *who, const char *text)
{
	return QJsonObject{ { "message_id", QLatin1String(id) }, { "chatter_user_id", QLatin1String(who) }, { "chatter_user_login", "luna" },
		{ "chatter_user_name", "Luna" }, { "color", "#1E90FF" }, { "message", QJsonObject{ { "text", QString::fromUtf8(text) } } },
		{ "badges", QJsonArray{ QJsonObject{ { "set_id", "subscriber" } } } } };
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	QVariantMap kept;
	StreamChat::Keep keep{ [&kept](const QString &key, const QVariant &unset) { return kept.value(key, unset); },
		[&kept](const QString &key, const QVariant &value) { kept.insert(key, value); } };

	std::printf("Twitch's events in Qt's engine\n");
	StreamChat chat(keep);
	std::vector<StreamChat::Join> joins;
	int wrote = 0, told = 0;
	QObject::connect(&chat, &StreamChat::Joined, &chat, [&](const StreamChat::Join &j) { joins.push_back(j); });
	QObject::connect(&chat, &StreamChat::Wrote, &chat, [&]() { wrote++; });
	QObject::connect(&chat, &StreamChat::messagesChanged, &chat, [&]() { told++; });
	chat.OnTwitchEvent("channel.chat.message", Written("m1", "77", "hello \xF0\x9F\x91\x8B there"));
	chat.OnTwitchEvent("channel.chat.message", Written("m2", "77", "!join k7p2"));
	chat.OnTwitchEvent("channel.follow", QJsonObject{ { "user_id", "5" }, { "user_login", "ben" }, { "user_name", "Ben" } });
	chat.OnTwitchEvent("channel.poll.begin", QJsonObject());
	CHECK(chat.messages().size() == 3);
	const QVariantMap first = chat.messages().value(0).toMap();
	CHECK(first.value("name").toString() == "Luna" && first.value("text").toString() == QString::fromUtf8("hello \xF0\x9F\x91\x8B there"));
	CHECK(first.value("from").toString() == "twitch" && first.value("color").toString() == "#1E90FF");
	CHECK(first.value("badges").toStringList() == QStringList{ "sub" });
	CHECK(joins.size() == 1 && joins[0].code == "K7P2" && joins[0].account == "77" && joins[0].login == "luna" && joins[0].badges == QStringList{ "sub" });
	CHECK(wrote == 2);
	// A busy chat is told of once in a while, not with every message
	CHECK(told == 0 && WaitFor([&]() { return told > 0; }, 2000) && told == 1);

	std::printf("what the picture shows\n");
	CHECK(chat.Picture(6).size() == 2);
	CHECK(chat.Picture(1).value(0).toMap().value("what").toString() == "follows you");
	chat.set("events", false);
	CHECK(chat.Picture(6).size() == 1 && kept.value("chat/events") == false);
	chat.set("nonsense", true);
	CHECK(!kept.contains("chat/nonsense"));
	chat.SetBlocked("hello, x");
	CHECK(chat.Picture(6).value(0).toMap().value("text").toString().startsWith("*****"));
	CHECK(chat.big().isEmpty());
	chat.showBig("twitch:m1");
	CHECK(chat.big().value("name").toString() == "Luna" && chat.big().value("text").toString().startsWith("*****"));
	chat.hide("twitch:m1", true);
	// Nothing is left of it on the stream ("!join" is a command: never shown there), all of it in the window
	CHECK(chat.big().isEmpty() && chat.Picture(6).isEmpty() && chat.messages().size() == 3);
	chat.hide("twitch:m1", false);
	CHECK(chat.Picture(6).size() == 1);
	chat.OnTwitchEvent("channel.chat.clear_user_messages", QJsonObject{ { "target_user_id", "77" } });
	CHECK(chat.messages().size() == 1);

	std::printf("TikNova's feed\n");
	CHECK(chat.platforms().value(1).toMap().value("state").toString() == "off");
	Tiknova tiknova;
	CHECK(tiknova.listen(QHostAddress::LocalHost));
	const int port = tiknova.serverPort();
	chat.SetTiknovaPort(port, 1);
	const auto state = [&chat]() { return chat.platforms().value(1).toMap().value("state").toString(); };
	WaitFor([]() { return false; }, 200);
	CHECK(tiknova.feeds == 0); // nobody wants it yet: nothing is asked
	chat.SetWanted(true);
	CHECK(WaitFor([&]() { return state() == "on" && tiknova.feed; }, 5000));
	if(tiknova.feed)
	{
		tiknova.Say("chat", QJsonObject{ { "username", "kiki" }, { "nickname", "Kiki" }, { "message", "!join ZZ99" }, { "simulated", false } });
		tiknova.Say("join", QJsonObject{ { "username", "kiki" } });
		tiknova.Say("gift", QJsonObject{ { "username", "sam" }, { "nickname", "Sam" }, { "gift", "Rose" }, { "count", 5 } });
		CHECK(WaitFor([&]() { return chat.counts().value("tiktok").toInt() == 2; }, 3000));
		CHECK(joins.size() == 2 && joins.back().code == "ZZ99" && joins.back().account == "tkiki");
		chat.setFrom("tiktok");
		CHECK(chat.messages().size() == 2 && chat.messages().value(1).toMap().value("what").toString() == "sent a Rose x5");
		// Closed and opened again
		tiknova.feed->disconnectFromHost();
		CHECK(WaitFor([&]() { return state() == "off"; }, 3000));
		CHECK(WaitFor([&]() { return state() == "on" && tiknova.feeds == 2; }, 9000));
	}
	chat.set("tiknova", false);
	CHECK(state() == "off");

	std::printf("writing, and trying it\n");
	chat.send("hi");
	CHECK(!chat.problem().isEmpty());
	QString sent;
	chat.SetTwitch(true, false, "nova", [&sent](const QString &text, std::function<void(const QString &)> done) { sent = text; done(QString()); });
	chat.send("  hi\n all  ");
	CHECK(sent == "hi all" && chat.problem().isEmpty());
	CHECK(chat.platforms().value(0).toMap().value("writes").toBool());
	chat.clear();
	chat.setFrom("all");
	CHECK(chat.messages().isEmpty());
	chat.test();
	CHECK(WaitFor([&]() { return chat.counts().value("all").toInt() == 6; }, 9000));

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
