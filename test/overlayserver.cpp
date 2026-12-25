// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The OBS overlay's server (gui/src/overlayserver.cpp) over real sockets, with stand-ins for the session, the
// settings and the rest (test/overlay/): it answers at its own address only, no other web page, takes places from
// its own page only, brings a page everything over one connection, and has no webcam of whoever asked to be left out
// of streams.
//
//   build/gui/overlayserver-test
//   build/gui/overlayserver-test serve 9500    stays, to look at http://localhost:9500/ in a browser: eight friends
//                                              with webcams, one who comes and goes, alerts (test/overlaypages.mjs)

#include "livealerts.h"
#include "liveentrances.h"
#include "livescenes.h"
#include "overlayserver.h"
#include "settings.h"
#include "streamsession.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good, const QByteArray &detail = QByteArray())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
	if(!detail.isEmpty())
		std::printf("  got: %s\n", detail.left(300).constData());
}

static quint16 Port(const OverlayServer &server)
{
	return static_cast<quint16>(QUrl(server.Url()).port());
}

/** Sends a request and reads until `done` says so, the server closes, or two seconds are over. */
static QByteArray Ask(quint16 port, const QByteArray &method, const QByteArray &target, const QByteArray &headers,
	const std::function<bool(const QByteArray &)> &done = {})
{
	QTcpSocket socket;
	socket.connectToHost(QHostAddress::LocalHost, port);
	socket.write(method + " " + target + " HTTP/1.1\r\n" + headers + "\r\n");
	QByteArray in;
	QElapsedTimer since;
	since.start();
	while(since.elapsed() < 2000)
	{
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
		in += socket.readAll();
		if((done && done(in)) || socket.state() == QAbstractSocket::UnconnectedState)
			break;
	}
	return in;
}

static int Status(const QByteArray &answer)
{
	return answer.mid(9, 3).toInt();
}

static QByteArray Jpeg(const QColor &color)
{
	QImage image(64, 36, QImage::Format_RGB32);
	image.fill(color);
	QByteArray jpeg;
	QBuffer buffer(&jpeg);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, "JPG");
	return jpeg;
}

/** A page's own connection (/feed): its handshake, what it says, and what came, by kind. */
struct Feed
{
	explicit Feed(quint16 port, const QByteArray &query = QByteArray())
	{
		socket.connectToHost(QHostAddress::LocalHost, port);
		const QByteArray at = "localhost:" + QByteArray::number(port);
		socket.write("GET /feed" + query + " HTTP/1.1\r\nHost: " + at + "\r\nOrigin: http://" + at + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
			"Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
		Until([this] { return !head.isEmpty(); });
	}

	void Send(quint8 kind, const QByteArray &payload, bool masked = true)
	{
		QByteArray frame(1, static_cast<char>(0x80 | kind));
		const char mark = masked ? '\x80' : '\0';
		if(payload.size() < 126)
			frame.append(static_cast<char>(mark | payload.size()));
		else
			frame.append(static_cast<char>(mark | 126)).append(static_cast<char>(payload.size() >> 8)).append(static_cast<char>(payload.size() & 0xff));
		const QByteArray mask("\x11\x22\x33\x44");
		if(masked)
			frame.append(mask);
		for(int i = 0; i < payload.size(); i++)
			frame.append(static_cast<char>(masked ? payload[i] ^ mask[i % 4] : payload[i]));
		socket.write(frame);
	}
	void Say(const QByteArray &json) { Send(1, json); }

	void Read()
	{
		in += socket.readAll();
		if(head.isEmpty())
		{
			const int end = in.indexOf("\r\n\r\n");
			if(end < 0)
				return;
			head = in.left(end);
			in.remove(0, end + 4);
		}
		while(in.size() >= 2)
		{
			qint64 size = static_cast<quint8>(in[1]);
			const int more = size == 126 ? 2 : (size == 127 ? 8 : 0);
			if(in.size() < 2 + more)
				return;
			if(more)
				size = 0;
			for(int i = 0; i < more; i++)
				size = (size << 8) | static_cast<quint8>(in[2 + i]);
			if(in.size() < 2 + more + size)
				return;
			const int kind = in[0] & 0x0f;
			const QByteArray payload = in.mid(2 + more, size);
			in.remove(0, 2 + more + size);
			if(kind == 1 && payload.startsWith("there\n"))
				asked = true;
			else if(kind == 1)
				events[payload.left(payload.indexOf('\n'))].append(payload.mid(payload.indexOf('\n') + 1));
			else if(kind == 2 && payload[0] == 1)
				voice += payload.mid(2);
			else if(kind == 2)
				pictures.append({ static_cast<quint8>(payload[1]), payload.mid(2) });
			else
				others.append({ kind, payload });
		}
		if(asked && answers)
		{
			asked = false;
			Say(R"({"there":true})");
		}
	}

	/** Until `done` says so, the server closes, or `ms` are over. */
	bool Until(const std::function<bool()> &done, int ms = 2000)
	{
		QElapsedTimer since;
		since.start();
		while(!done() && since.elapsed() < ms && socket.state() != QAbstractSocket::UnconnectedState)
		{
			QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
			Read();
		}
		return done();
	}
	bool Gone() { return Until([this] { return socket.state() == QAbstractSocket::UnconnectedState; }); }
	void Wait(int ms) { Until([] { return false; }, ms); }

	QTcpSocket socket;
	bool asked = false, answers = true; // whether the page is there; one that is far behind does not say so
	QByteArray in, head, voice;
	QHash<QByteArray, QList<QByteArray>> events;
	QList<QPair<int, QByteArray>> pictures, others;
};

/** For `serve`: a session in which everything moves, and Twitch alerts. */
static void Play(OverlayServer &server, StreamSession &session, LiveAlerts &alerts, LiveScenes &scenes)
{
	// Each friend's webcam in a colour of their own, which gets lighter and darker, with the noise of a real one
	static QHash<int, QList<QByteArray>> films;
	std::mt19937 random(1);
	for(int slot = 1; slot <= 8; slot++)
	{
		for(int i = 0; i < 6; i++)
		{
			QImage image(640, 360, QImage::Format_RGB32);
			for(int y = 0; y < image.height(); y++)
			{
				for(int x = 0; x < image.width(); x++)
					image.setPixelColor(x, y, QColor::fromHsv(slot * 40, 255, 90 + i * 20 + static_cast<int>(random() % 40)));
			}
			QByteArray jpeg;
			QBuffer buffer(&jpeg);
			buffer.open(QIODevice::WriteOnly);
			image.save(&buffer, "JPG", 60);
			films[slot].append(jpeg);
		}
	}
	const auto players = [](bool ninth) {
		QJsonArray list { QJsonObject { { "slot", 0 }, { "name", "Nova" }, { "host", true }, { "you", true }, { "controller", 1 }, { "canControl", true },
			{ "pad", OverlayServer::DemoPad(0) } } };
		for(int slot = 1; slot <= (ninth ? 9 : 8); slot++)
			list.append(QJsonObject { { "slot", slot }, { "name", QString("Friend %1").arg(slot) }, { "controller", 1 + slot % 2 }, { "camera", slot <= 8 }, { "canControl", true },
				{ "camUrl", slot <= 8 ? QString("/cam/%1.mjpg").arg(slot) : QString() }, { "initial", "F" }, { "entrance", "hello" }, { "pad", OverlayServer::DemoPad(slot) } });
		return list;
	};
	auto *clock = new QTimer(&session);
	clock->setInterval(20);
	QObject::connect(clock, &QTimer::timeout, &session, [&session, &alerts, &scenes, players] {
		static QElapsedTimer since;
		if(!since.isValid())
			since.start();
		const qint64 ms = since.elapsed();
		// 15 pictures a second, sound without a gap (48 kHz, 16 bit)
		if(session.cam_serial != static_cast<quint64>(1 + ms / 66))
		{
			session.cam_serial = 1 + ms / 66;
			for(int slot = 1; slot <= 8; slot++)
				session.cams[slot] = films[slot][session.cam_serial % 6];
		}
		static qint64 heard = 0;
		for(; heard < ms * 48; heard++)
		{
			const qint16 sample = static_cast<qint16>(1000 * std::sin(heard * 0.05));
			if(session.tap)
				session.sound.append(static_cast<char>(sample & 0xff)).append(static_cast<char>(sample >> 8));
		}
		session.state = QJsonObject { { "active", true }, { "mixMode", 0 }, { "players", players(ms / 4000 % 2) }, { "combined", OverlayServer::DemoPad(ms / 1000.0) } };
		const int id = static_cast<int>(ms / 5000);
		alerts.page = QJsonDocument(QJsonObject { { "volume", 50 }, { "shownMs", 0 }, { "current", ms % 5000 > 3000 ? QJsonObject() : QJsonObject { { "id", id }, { "kind", "follow" },
			{ "name", QString("viewer_%1").arg(id) }, { "label", "New follower" }, { "initial", "V" }, { "color", "#8c52ff" }, { "icon", "follow-big" }, { "face", "follow-big" }, { "emblem", "follow-big" }, { "seconds", 3 } } } }).toJson(QJsonDocument::Compact);
		scenes.page = QJsonDocument(QJsonObject { { "scene", "lobby" }, { "players", players(false) }, { "texts", QJsonObject { { "lobby_title", "Lobby" } } }, { "inVoice", 9 } }).toJson(QJsonDocument::Compact);
	});
	clock->start();
	server.SetAlerts(&alerts);
	server.SetScenes(&scenes);
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	const bool serve = argc > 1 && QByteArray(argv[1]) == "serve";

	Settings settings;
	StreamSession session;
	const QByteArray webcam = Jpeg(Qt::green);
	session.cams[1] = webcam;
	session.state = QJsonObject { { "active", true }, { "mixMode", 0 }, { "players", QJsonArray {
		QJsonObject { { "slot", 0 }, { "name", "Nova" }, { "host", true }, { "you", true }, { "controller", 1 }, { "canControl", true } },
		QJsonObject { { "slot", 1 }, { "name", "Leo" }, { "controller", 2 }, { "camera", true }, { "cam", 1 }, { "canControl", true } } } } };
	settings.port = serve && argc > 2 ? QByteArray(argv[2]).toInt() : 19412;
	OverlayServer server(&settings);
	QVariantMap moved;
	QObject::connect(&server, &OverlayServer::LayoutEdited, [&moved](const QVariantMap &values) { moved = values; });
	LiveAlerts alerts;
	LiveScenes scenes;
	LiveEntrances entrances;
	server.SetEntrances(&entrances);
	server.SetSession(&session);
	server.ApplySettings();
	if(!server.IsRunning())
	{
		std::printf("port %d is in use\n", settings.port);
		return 1;
	}
	if(serve)
	{
		QObject::connect(&server, &OverlayServer::LayoutEdited, [](const QVariantMap &values) {
			for(auto it = values.begin(); it != values.end(); ++it)
				std::printf("%s %s\n", qPrintable(it.key()), qPrintable(it.value().toString()));
			std::fflush(stdout);
		});
		Play(server, session, alerts, scenes);
		std::printf("%s\n", qPrintable(server.Url()));
		std::fflush(stdout);
		return app.exec();
	}
	const quint16 port = Port(server);
	const QByteArray number = QByteArray::number(port);
	const QByteArray own = "Host: localhost:" + number + "\r\n";
	const auto head = [](const QByteArray &in) { return in.contains("\r\n\r\n"); };

	// ---- its own address, as OBS and the player's browser have it
	Check("the page at localhost", Status(Ask(port, "GET", "/", own)) == 200);
	Check("the page at 127.0.0.1", Status(Ask(port, "GET", "/?edit=1", "Host: 127.0.0.1:" + number + "\r\n")) == 200);
	Check("the state", Ask(port, "GET", "/state", own).contains("\"name\":\"Leo\""));
	Check("the events", Ask(port, "GET", "/events", own, [](const QByteArray &in) { return in.contains("event: state"); }).contains("event: state"));
	Check("its own page may say who it is", Status(Ask(port, "GET", "/state", own + "Origin: http://localhost:" + number + "\r\n")) == 200);

	// ---- its pages find every script and style they start with, and what those scripts import
	QStringList files = { "/", "/alerts", "/scene/current" };
	for(int i = 0; i < files.size(); i++)
	{
		const QByteArray answer = Ask(port, "GET", files[i].toUtf8(), own);
		Check("a file of its pages", Status(answer) == 200, files[i].toUtf8());
		static const QRegularExpression named(R"re((?:<script[^>]* src|<link[^>]* href)="([^"]+)"|^\s*import\b[^;]*'([^']+)';)re",
			QRegularExpression::MultilineOption);
		auto it = named.globalMatch(QString::fromUtf8(answer));
		while(it.hasNext())
		{
			const QRegularExpressionMatch m = it.next();
			const QString file = QUrl(files[i]).resolved(QUrl(m.captured(1) + m.captured(2))).path();
			if(!files.contains(file))
				files.append(file);
		}
	}
	Check("with the entrances' drawing", files.contains("/js/entrancedraw.js") && files.size() > 20, files.join(' ').toUtf8());

	// ---- another name that leads here, and other pages
	for(const char *target : { "/", "/state", "/events", "/voice", "/config", "/cam/1.jpg", "/cam/1.mjpg", "/scene/data", "/scene/current", "/alerts", "/feed" })
	{
		Check(target, Status(Ask(port, "GET", target, "Host: page.example:" + number + "\r\n", head)) == 403, target);
		Check(target, Status(Ask(port, "GET", target, own + "Origin: http://page.example\r\n", head)) == 403, target);
	}
	Check("no name at all", Status(Ask(port, "GET", "/state", "")) == 403);
	Check("another port", Status(Ask(port, "GET", "/state", "Host: localhost:1\r\n")) == 403);
	Check("a name that only begins so", Status(Ask(port, "GET", "/state", "Host: localhost.page.example:" + number + "\r\n")) == 403);
	Check("a page without an address", Status(Ask(port, "GET", "/state", own + "Origin: null\r\n")) == 403);
	Check("the same computer, another server", Status(Ask(port, "GET", "/state", own + "Origin: http://localhost:5000\r\n")) == 403);

	// ---- moving things
	const QByteArray place = "/layout?combined_x=0.25&combined_y=0.5&tw_goal_x=2&other=1";
	Check("an address alone moves nothing", Status(Ask(port, "GET", place, own)) == 405 && moved.isEmpty());
	Check("nor posted by nobody", Status(Ask(port, "POST", place, own)) == 405 && moved.isEmpty());
	Check("nor by another page", Status(Ask(port, "POST", place, own + "Origin: http://page.example\r\n")) == 403 && moved.isEmpty());
	Check("its own page does", Status(Ask(port, "POST", place, own + "Origin: http://localhost:" + number + "\r\nContent-Length: 0\r\n")) == 200
		&& moved == QVariantMap { { "combined_x", 0.25 }, { "combined_y", 0.5 } });
	Check("nothing else is posted", Status(Ask(port, "POST", "/state", own + "Origin: http://localhost:" + number + "\r\n")) == 405);

	// ---- a webcam, and its player asks to be left out of streams
	Check("a webcam's picture", Ask(port, "GET", "/cam/1.jpg", own).contains(webcam));
	const QByteArray stream = Ask(port, "GET", "/cam/1.mjpg", own, [&](const QByteArray &in) {
		if(in.contains(webcam))
			session.left_out = { 1 };
		return false;
	});
	Check("a webcam that runs ends at once", stream.contains(webcam) && stream.endsWith("--frame--\r\n"), stream.right(80));
	const int last = stream.lastIndexOf("\xff\xd8\xff");
	const QImage blank = QImage::fromData(stream.mid(last), "JPEG");
	Check("and leaves an empty picture", !blank.isNull() && blank.pixelColor(blank.width() / 2, blank.height() / 2).lightness() < 10);
	Check("no picture of theirs", Status(Ask(port, "GET", "/cam/1.jpg", own)) == 404);
	Check("no webcam of theirs", Status(Ask(port, "GET", "/cam/1.mjpg", own, head)) == 404);
	session.left_out.clear();
	Check("and back when they want", Ask(port, "GET", "/cam/1.jpg", own).contains(webcam));

	// ---- everything over one connection, for its own pages only
	Check("a page without a name", Status(Ask(port, "GET", "/feed", own + "Upgrade: websocket\r\nSec-WebSocket-Key: a\r\n", head)) == 403);
	Check("not a WebSocket", Status(Ask(port, "GET", "/feed", own + "Origin: http://localhost:" + number + "\r\n", head)) == 400);
	{
		Feed page(port);
		Check("the handshake", page.head.startsWith("HTTP/1.1 101")
			&& page.head.contains("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="), page.head);
		Check("the live data", page.Until([&] { return page.events.contains("chat"); }) && page.events.value("config").size() == 1
			&& page.events.value("state").value(0).contains("\"name\":\"Leo\""));
		session.sound = "early";
		page.Wait(100);
		Check("no webcam and no sound unasked", page.pictures.isEmpty() && page.voice.isEmpty() && !session.tap);
		session.sound.clear();

		// The conversation
		page.Say(R"({"voice":true,"cams":[]})");
		Check("the conversation is wanted", page.Until([&] { return session.tap; }));
		session.sound = "abcd";
		Check("and heard", page.Until([&] { return page.voice == "abcd"; }), page.voice);
		page.Say(R"({"voice":false})");
		Check("until it is not", page.Until([&] { return !session.tap; }));

		// Webcams: the next picture when the one before is shown
		page.Say(R"({"cams":[1,2,1,-4,900,"x"]})");
		Check("a webcam", page.Until([&] { return !page.pictures.isEmpty(); }) && page.pictures.value(0) == QPair<int, QByteArray>(1, webcam));
		page.Wait(100);
		Check("each picture once", page.pictures.size() == 1);
		session.cam_serial++;
		page.Wait(100);
		Check("none while the last is not shown yet", page.pictures.size() == 1);
		session.state["mixMode"] = 1;
		Check("the players go ahead", page.Until([&] { return page.events["state"].last().contains("\"mixMode\":1"); }));
		page.Say(R"({"seen":1})");
		Check("then the next", page.Until([&] { return page.pictures.size() == 2; }));
		session.cam_serial++;
		Check("a page that forgets to say so is not left behind", page.Until([&] { return page.pictures.size() == 3; }, 3000));

		// A page that is far behind: no backlog, and the last state once it has caught up
		page.answers = false;
		page.Say(R"({"voice":true})");
		page.Wait(700);
		page.events.clear();
		page.pictures.clear();
		page.voice.clear();
		session.state["mixMode"] = 2;
		session.cam_serial++;
		session.sound = "late";
		page.Wait(100);
		Check("nothing piles up", !page.events.contains("state") && page.pictures.isEmpty() && page.voice.isEmpty() && session.sound.isEmpty());
		page.answers = true;
		Check("then the last state", page.Until([&] { return page.events["state"].value(0).contains("\"mixMode\":2"); }));
		Check("and the webcam", page.Until([&] { return page.pictures.size() == 1; }));
		page.Say(R"({"voice":false})");

		// Leave me out of their streams
		page.pictures.clear();
		session.left_out = { 1 };
		Check("left out, at once", page.Until([&] { return !page.pictures.isEmpty(); }, 500));
		const QImage empty = QImage::fromData(page.pictures.value(0).second, "JPEG");
		Check("with an empty picture", !empty.isNull() && empty.pixelColor(empty.width() / 2, empty.height() / 2).lightness() < 10);
		session.cam_serial++;
		page.Say(R"({"seen":1})");
		page.Wait(200);
		Check("and nothing after it", page.pictures.size() == 1);
		{
			Feed late(port);
			late.Say(R"({"cams":[1]})");
			late.Wait(200);
			Check("nor for a page that comes later", late.events.contains("state") && late.pictures.isEmpty());
		}
		session.left_out.clear();
		Check("back when they want", page.Until([&] { return page.pictures.size() == 2; }) && page.pictures.last().second == webcam);

		page.Say(R"({"seen":1})");

		// Many large ones: everybody has a turn
		for(int slot = 1; slot <= 8; slot++)
			session.cams[slot] = QByteArray(200 * 1024, static_cast<char>('a' + slot));
		page.Say(R"({"cams":[1,2,3,4,5,6,7,8]})");
		QHash<int, int> turns;
		page.pictures.clear();
		for(int i = 0; i < 80; i++)
		{
			page.Until([&] { return !page.pictures.isEmpty(); });
			session.cam_serial++;
			const auto got = page.pictures.isEmpty() ? QPair<int, QByteArray>() : page.pictures.takeFirst();
			turns[got.first]++;
			page.Say("{\"seen\":" + QByteArray::number(got.first) + "}");
		}
		int least = 80;
		for(int slot = 1; slot <= 8; slot++)
			least = std::min(least, turns.value(slot));
		Check("every webcam moves", least >= 8, QByteArray::number(least));

		page.Say(R"({"voice":true})");
		page.Until([&] { return session.tap; });
		page.Send(9, "hello");
		Check("a ping is answered", page.Until([&] { return page.others.contains({ 10, "hello" }); }));
		page.Send(8, QByteArray("\x03\xe8", 2));
		Check("a goodbye too", page.Gone() && page.others.contains({ 8, QByteArray("\x03\xe8", 2) }));
		QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
		Check("and the sound stops with the last page", !session.tap);
	}
	{
		Feed plain(port), endless(port);
		plain.Send(1, "{}", false);
		Check("what is not masked is no page's", plain.Gone());
		endless.Send(1, QByteArray(9000, ' '));
		Check("nor what does not end", endless.Gone());
	}

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
