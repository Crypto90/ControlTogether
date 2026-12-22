// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The merged chat in the app for computers (gui/src/streamchat.cpp): chat.js in Qt's engine, Twitch's events, TikNova's
// feed from a server here that answers as TikNova does, what the picture gets, !join from both. What chat.js itself
// decides is tested in test/web/streamchat.test.mjs.

#include "chatvoice.h"
#include "streamchat.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>
#include <cstdio>
#include <cstring>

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

/** `--say <text> <file.wav>`: this computer's own voice, to be listened to. */
static int Say(const QString &text, const QString &path)
{
	const std::atomic<bool> cancel{ false };
	ChatVoice::Speech made;
	QString problem;
	QElapsedTimer timer;
	timer.start();
	if(!ChatVoice::System(text, cancel, &made, &problem))
	{
		std::printf("no voice: %s\n", qPrintable(problem));
		return 1;
	}
	int64_t loudest = 0;
	for(const int16_t v : made.pcm)
		loudest = std::max<int64_t>(loudest, std::abs(static_cast<int>(v)));
	std::printf("%.2f s at %d Hz, loudest %d of 32767, made in %d ms\n", static_cast<double>(made.pcm.size()) / 2 / made.rate, made.rate,
		static_cast<int>(loudest), static_cast<int>(timer.elapsed()));
	QFile file(path);
	if(!file.open(QIODevice::WriteOnly))
		return 1;
	const uint32_t bytes = static_cast<uint32_t>(made.pcm.size() * 2), rate = static_cast<uint32_t>(made.rate);
	struct { char riff[4]; uint32_t size; char wave[8]; uint32_t sixteen; uint16_t pcm, channels; uint32_t rate, second; uint16_t block, bits; char data[4]; uint32_t length; } head;
	std::memcpy(head.riff, "RIFF", 4);
	std::memcpy(head.wave, "WAVEfmt ", 8);
	std::memcpy(head.data, "data", 4);
	head.size = bytes + 36;
	head.sixteen = 16;
	head.pcm = 1;
	head.channels = 2;
	head.rate = rate;
	head.second = rate * 4;
	head.block = 4;
	head.bits = 16;
	head.length = bytes;
	static_assert(sizeof(head) == 44);
	file.write(reinterpret_cast<const char *>(&head), sizeof(head));
	file.write(reinterpret_cast<const char *>(made.pcm.data()), bytes);
	return loudest > 1000 ? 0 : 1;
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	if(argc == 4 && std::strcmp(argv[1], "--say") == 0)
		return Say(QString::fromUtf8(argv[2]), QString::fromUtf8(argv[3]));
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

	std::printf("read out loud\n");
	{
		QVariantMap mine;
		StreamChat read({ [&mine](const QString &key, const QVariant &unset) { return mine.value(key, unset); },
			[&mine](const QString &key, const QVariant &value) { mine.insert(key, value); } });
		read.set("tiknova", false);
		size_t frames = 0;
		float gain = 0;
		bool streamed = false;
		QStringList said;
		int makes_ms = 0;
		read.SetVoiceSink([&](const int16_t *pcm, size_t n, int rate, float level, bool stream) {
			CHECK(rate == 16000 && n > 0 && pcm[0] == 1000);
			frames += n;
			gain = level;
			streamed = stream;
		});
		read.Voice()->SetMaker([&](const QString &text, const std::atomic<bool> &cancel, ChatVoice::Speech *out, QString *problem) {
			QMetaObject::invokeMethod(&read, [&said, text]() { said << text; }, Qt::QueuedConnection);
			for(int i = 0; i < makes_ms && !cancel; i++)
				QThread::msleep(1);
			if(text.contains("nothing"))
			{
				*problem = "no voice";
				return false;
			}
			out->rate = 16000;
			out->pcm.assign(16000 / 5 * 2, 1000);
			return true;
		});
		read.OnTwitchEvent("channel.chat.message", Written("v1", "77", "before it was on"));
		read.set("voice", true);
		read.OnTwitchEvent("channel.chat.message", Written("v2", "77", "nobody streams"));
		CHECK(!WaitFor([&]() { return !said.isEmpty(); }, 100));
		read.SetWanted(true);
		read.OnTwitchEvent("channel.chat.message", Written("v3", "77", "one"));
		read.OnTwitchEvent("channel.chat.message", Written("v4", "77", "two"));
		CHECK(WaitFor([&]() { return frames == 6400; }, 3000));
		CHECK(said == QStringList({ "Luna: one", "Luna: two" }));
		CHECK(std::fabs(gain - 0.64f) < 0.001f && streamed);
		// At the pace it is heard, not at once; deleted in the middle, it stops there
		read.set("voice_stream", false);
		read.set("voice_volume", 50);
		CHECK(mine.value("chat/voice_volume").toInt() == 50 && mine.value("chat/voice").toBool());
		CHECK(WaitFor([&]() { return !read.Voice()->Busy(); }, 1000));
		frames = 0;
		read.OnTwitchEvent("channel.chat.message", Written("v5", "77", "three"));
		CHECK(WaitFor([&]() { return frames > 0; }, 3000) && frames < 3200 && !streamed && std::fabs(gain - 0.25f) < 0.001f);
		read.hide("twitch:v5", true);
		CHECK(!read.Voice()->Busy());
		const size_t then = frames;
		CHECK(!WaitFor([&]() { return frames != then; }, 300));
		// Switched off while it is still being made
		makes_ms = 300;
		read.OnTwitchEvent("channel.chat.message", Written("v6", "77", "four"));
		CHECK(WaitFor([&]() { return said.size() == 4; }, 3000));
		read.set("voice", false);
		CHECK(!WaitFor([&]() { return frames != then; }, 500));
		makes_ms = 0;
		read.set("voice", true);
		read.OnTwitchEvent("channel.chat.message", Written("v7", "77", "nothing"));
		CHECK(WaitFor([&]() { return read.voiceProblem() == "no voice"; }, 3000));
		read.OnTwitchEvent("channel.chat.message", Written("v8", "77", "again"));
		CHECK(WaitFor([&]() { return read.voiceProblem().isEmpty() && frames != then; }, 3000));
	}
	// A WAV that was written as the voice spoke: its length is not known in it
	{
		QByteArray wav("RIFF\xff\xff\xff\x7fWAVEfmt \x10\0\0\0\1\0\1\0\x22\x56\0\0\x44\xac\0\0\2\0\x10\0data\xff\xff\xff\x7f\1\0\2\0\3", 49);
		ChatVoice::Speech speech;
		CHECK(ChatVoice::ReadWav(wav, &speech) && speech.rate == 22050 && speech.pcm == std::vector<int16_t>({ 1, 1, 2, 2 }));
		CHECK(!ChatVoice::ReadWav(wav.left(40), &speech) && !ChatVoice::ReadWav("RIFF", &speech) && !ChatVoice::ReadWav(QByteArray(60, 'x'), &speech));
	}

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
