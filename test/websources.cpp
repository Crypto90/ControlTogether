// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Browser sources (gui/src/websources.cpp): which addresses are taken, where a page lies on each picture, what is kept,
// whose sound goes where, and TikNova's overlays from a server here that answers as TikNova does.

#include "websources.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>

#include <cstdio>

static int checks = 0, failed = 0;
#define CHECK(x) Check(static_cast<bool>(x), #x, __LINE__)
static void Check(bool ok, const char *what, int line)
{
	checks++;
	if(!ok)
	{
		failed++;
		std::printf("    FAILED test/websources.cpp:%d: %s\n", line, what);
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

/** TikNova as this app sees it: the list, and what is posted to it. */
struct Tiknova : QTcpServer
{
	QByteArray list, last_path, last_body;
	int asked = 0;
	bool Listen()
	{
		// Not 5000: on a Mac AirPlay is there, and answers for it too
		for(int port = 5001; port < 5037; port++)
		{
			if(listen(QHostAddress::LocalHost, static_cast<quint16>(port)))
				return true;
		}
		return false;
	}
	Tiknova()
	{
		connect(this, &QTcpServer::newConnection, this, [this]() {
			QTcpSocket *s = nextPendingConnection();
			auto got = std::make_shared<QByteArray>();
			connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
			connect(s, &QTcpSocket::readyRead, this, [this, s, got]() {
				*got += s->readAll();
				const int head = got->indexOf("\r\n\r\n");
				if(head < 0)
					return;
				const int at = got->toLower().indexOf("content-length:");
				const int length = at < 0 || at > head ? 0 : got->mid(at + 15, got->indexOf('\r', at) - at - 15).trimmed().toInt();
				if(got->size() < head + 4 + length)
					return;
				last_path = got->split(' ').value(1);
				last_body = got->mid(head + 4, length);
				asked++;
				const QByteArray body = last_path == "/api/overlays" ? list : QByteArray("{\"ok\":true}");
				s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
				s->disconnectFromHost();
			});
		});
	}
};

static QString Piece(const char *tap, int rate, int frames, int16_t value)
{
	QByteArray pcm(frames * 4, 0);
	for(int i = 0; i < frames * 2; i++)
		reinterpret_cast<int16_t *>(pcm.data())[i] = value;
	return QStringLiteral("ctpage1|s|%1|%2|%3|%4").arg(QLatin1String(tap)).arg(rate).arg(frames).arg(QString::fromLatin1(pcm.toBase64()));
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);

	std::printf("addresses\n");
	CHECK(WebSources::Address("https://streamelements.com/overlay/abc/def") == "https://streamelements.com/overlay/abc/def");
	CHECK(WebSources::Address("  streamelements.com/overlay/abc?x=1#y ") == "https://streamelements.com/overlay/abc?x=1#y");
	CHECK(WebSources::Address("localhost:5000/overlay/chat") == "http://localhost:5000/overlay/chat");
	CHECK(WebSources::Address("127.0.0.1:8080") == "http://127.0.0.1:8080");
	CHECK(WebSources::Address("192.168.1.20/goal") == "http://192.168.1.20/goal");
	CHECK(WebSources::Address("nas.local:81/x") == "http://nas.local:81/x");
	CHECK(WebSources::Address("example.com:8443/x") == "https://example.com:8443/x");
	for(const char *bad : { "", "   ", "hello", "two words.com", "file:///etc/passwd", "javascript:alert(1)", "data:text/html,x", "about:blank",
			"chrome://settings", "https://", "http:///x", "ftp://example.com/x" })
		CHECK(WebSources::Address(QString::fromLatin1(bad)).isEmpty());

	std::printf("how old the web engine's security fixes are\n");
	CHECK(WebSources::FixesUntil("140.0.7339.207", QDate(2026, 12, 24)) == "September 2025");
	CHECK(WebSources::FixesUntil("140.0.7339.207", QDate(2026, 8, 1)).isEmpty());
	CHECK(WebSources::FixesUntil("155.0.8059.85", QDate(2026, 12, 24)).isEmpty());
	CHECK(WebSources::FixesUntil("155.0.8059.85", QDate(2027, 12, 24)) == "October 2026");
	CHECK(WebSources::FixesUntil("130.0.6723.192", QDate(2026, 12, 24)) == "November 2024");
	CHECK(WebSources::FixesUntil("", QDate(2026, 12, 24)).isEmpty() && WebSources::FixesUntil("unknown", QDate(2026, 12, 24)).isEmpty());

	QByteArray kept;
	int saves = 0;
	const WebSources::Keep keep{ [&] { return kept; }, [&](const QByteArray &now) { kept = now; saves++; } };
	std::vector<WebSources::Piece> pieces;
	std::vector<int16_t> first;
	auto sink = [&](const WebSources::Piece &p) { pieces.push_back(p); first.assign(p.pcm, p.pcm + p.frames * 2); };

	std::printf("a page, its places and its sound\n");
	QString id;
	{
		WebSources s(keep);
		s.SetSink(sink);
		CHECK(s.count() == 0 && !s.onWide() && !s.onUpright() && !s.onScreen());
		CHECK(s.add("not an address").isEmpty() && s.count() == 0);
		id = s.add("https://overlays.example.com/sub-train?token=secret");
		CHECK(!id.isEmpty() && s.count() == 1 && s.onWide() && !s.onUpright());
		// Its address is nowhere but where it is asked for
		CHECK(s.get(id).value("name") == "overlays.example.com");
		s.titled(id, "overlays.example.com/sub-train?token=secret");
		CHECK(s.get(id).value("name") == "overlays.example.com");
		s.titled(id, "Sub train");
		CHECK(s.get(id).value("name") == "Sub train");
		CHECK(s.set(id, "name", "  My   train "));
		CHECK(s.get(id).value("name") == "My train");
		CHECK(s.get(id).value("wide").toRectF() == QRectF(0, 0, 1920, 1080));

		s.place(id, "wide", 1700, -20, 960);
		CHECK(s.get(id).value("wide").toRectF() == QRectF(1700, -20, 960, 540));
		s.place(id, "wide", 5000, 5000, 960);
		QRectF r = s.get(id).value("wide").toRectF();
		CHECK(r.x() <= 1860 && r.y() <= 1020);
		s.place(id, "wide", -5000, -5000, 1);
		r = s.get(id).value("wide").toRectF();
		CHECK(r.width() == 40 && r.right() >= 40);
		s.place(id, "wide", qQNaN(), 0, qQNaN());
		CHECK(s.get(id).value("wide").toRectF().width() == 1920);

		// For the upright picture alone it takes that picture's shape, and goes back
		CHECK(s.set(id, "where", "upright"));
		CHECK(s.get(id).value("pageWidth") == 1080 && s.get(id).value("pageHeight") == 1920);
		CHECK(s.get(id).value("upright").toRectF() == QRectF(0, 0, 1080, 1920));
		CHECK(!s.onWide() && s.onUpright());
		CHECK(s.set(id, "where", "both") && s.onWide() && s.onUpright());
		CHECK(s.get(id).value("pageWidth") == 1920);
		CHECK(!s.set(id, "where", "nowhere") && !s.set(id, "colour", 1) && !s.set("other", "on", true));

		// One's own size stays, whatever it shows on
		CHECK(s.set(id, "width", 600) && s.set(id, "height", 300));
		CHECK(s.set(id, "where", "upright"));
		CHECK(s.get(id).value("pageWidth") == 600 && s.get(id).value("pageHeight") == 300);
		s.placeAgain(id, "upright");
		r = s.get(id).value("upright").toRectF();
		CHECK(qAbs(r.width() / r.height() - 2) < 0.01 && r.x() >= 0 && r.right() <= 1080 && r.y() >= 150 && r.bottom() <= 1180);

		CHECK(!s.heard(id, "something else on the console"));
		CHECK(s.heard(id, Piece("a1", 44100, 2048, 1000)));
		CHECK(pieces.size() == 1 && pieces[0].rate == 44100 && pieces[0].frames == 2048 && pieces[0].shapes == 2 && !pieces[0].here && first[7] == 1000);
		CHECK(s.set(id, "where", "both") && s.set(id, "screen", true) && s.set(id, "volume", 150) && s.onScreen());
		CHECK(s.heard(id, Piece("a2", 48000, 512, 5)));
		CHECK(pieces.size() == 2 && pieces[1].shapes == 3 && pieces[1].here && pieces[1].gain == 1.5f && pieces[1].tap != pieces[0].tap);
		CHECK(s.set(id, "where", "screen") && !s.onWide() && !s.onUpright() && s.onScreen());
		CHECK(s.heard(id, Piece("a2", 48000, 512, 5)) && pieces.size() == 3 && pieces[2].shapes == 0 && pieces[2].here);
		CHECK(s.heard(id, Piece("a2", 48000, 512, 5), true) && pieces.size() == 4 && pieces[3].shapes == 0 && pieces[3].here);
		pieces.pop_back();
		CHECK(s.set(id, "where", "wide"));

		// Nothing that is off, silent, broken, or behind a scene
		CHECK(s.set(id, "sound", false) && s.heard(id, Piece("a", 48000, 512, 5)) && pieces.size() == 3);
		CHECK(s.set(id, "sound", true) && s.set(id, "on", false) && s.heard(id, Piece("a", 48000, 512, 5)) && pieces.size() == 3 && !s.onScreen());
		CHECK(s.set(id, "on", true));
		s.SetSceneUp(true);
		CHECK(s.heard(id, Piece("a", 48000, 512, 5)) && pieces.size() == 3);
		CHECK(s.set(id, "scenes", true) && s.heard(id, Piece("a", 48000, 512, 5)) && pieces.size() == 4);
		s.SetSceneUp(false);
		for(const char *bad : { "ctpage1|", "ctpage1|s", "ctpage1|s|a|48000|512|AAAA", "ctpage1|s|a|1|1|AAAAAA==", "ctpage1|s||48000|1|AAAAAA==",
				"ctpage1|s|a|48000|-1|", "ctpage1|s|a|48000|99999999|AAAA", "ctpage1|x|1" })
			CHECK(s.heard(id, QString::fromLatin1(bad)));
		CHECK(pieces.size() == 4);
		CHECK(!s.get(id).value("deaf").toBool() && s.heard(id, "ctpage1|d|site") && s.get(id).value("deaf").toBool());

		s.tell(id, "failed", "No connection");
		CHECK(s.get(id).value("status") == "failed" && s.get(id).value("note") == "No connection");
		CHECK(!s.set(id, "address", "nonsense") && s.set(id, "address", "example.org/two"));
		CHECK(s.get(id).value("address") == "https://example.org/two" && s.get(id).value("status") == "" && !s.get(id).value("deaf").toBool());

		const QString two = s.add("example.com/2");
		s.move(two, 1);
		CHECK(s.data(s.index(1), WebSources::IdRole) == two);
		s.move(two, -1);
		CHECK(s.data(s.index(0), WebSources::IdRole) == two);
		s.remove(two);
		CHECK(s.count() == 1 && s.get(two).isEmpty());
	}
	CHECK(saves > 0);

	std::printf("kept, and read again\n");
	{
		WebSources s(keep);
		CHECK(s.count() == 1);
		const QVariantMap m = s.get(id);
		CHECK(m.value("name") == "My train" && m.value("address") == "https://example.org/two" && m.value("volume") == 150 && m.value("screen").toBool()
			&& m.value("scenes").toBool() && m.value("where") == "wide" && m.value("pageWidth") == 600);
		const QByteArray good = kept;
		for(const char *odd : { "", "nonsense", "{}", "[1, null, {}]", "[{\"id\":\"a\"}]", "[{\"id\":\"a\",\"address\":\"file:///x\"}]" })
		{
			kept = odd;
			WebSources broken(keep);
			CHECK(broken.count() == 0);
		}
		kept = "[{\"id\":\"a\",\"address\":\"https://a.example/\",\"page\":[0,-5],\"wide\":[1e300,0,-4,2],\"volume\":9000,\"where\":\"moon\"}]";
		WebSources odd(keep);
		CHECK(odd.count() == 1 && odd.get("a").value("volume") == 200 && odd.get("a").value("where") == "wide" && odd.get("a").value("pageWidth") == 50);
		CHECK(odd.get("a").value("wide").toRectF().width() >= 40);
		kept = good;
	}

	std::printf("TikNova's overlays\n");
	{
		kept.clear();
		Tiknova tiknova;
		tiknova.list = R"({"ok":true,"overlays":[
			{"id":"alerts","name":"Alerts, Sounds & Speech","group":"Essentials","width":1920,"height":1080,"path":"/overlay/alerts",
			 "description":"Shows the alerts. Add it once.","options":[
				{"key":"mode","label":"Style","type":"select","choices":[["smart","Smart"],["full","Big"]],"default":"smart"},
				{"key":"big","label":"Big from","type":"number","default":1000,"min":1,"max":1000000},
				{"key":"themes","label":"Themes","type":"checkbox","default":true},
				{"key":"title","label":"Title","type":"text","default":""}],
			 "tests":[{"label":"Follow","simulate":{"type":"follow"}},{"label":"Rose","post":"/api/overlays/alerts/test","payload":{"gift":"Rose"}}]},
			{"id":"titan","name":"Titan Raid","group":"Games","width":540,"height":960,"path":"/overlay/titan","description":"A game","options":[],"tests":[]},
			{"id":"bad","name":"Elsewhere","path":"//example.com/x"}, 7]})";
		WebSources s(keep);
		CHECK(!s.tiknova().value("found").toBool());
		// Nobody looks: nothing is asked
		WaitFor([] { return false; }, 200);
		CHECK(tiknova.asked == 0);
		s.setLooking(true);
		WaitFor([] { return false; }, 400);
		CHECK(!s.tiknova().value("found").toBool());
		CHECK(tiknova.Listen());
		CHECK(WaitFor([&] { return s.tiknova().value("found").toBool(); }, 8000));
		CHECK(s.tiknova().value("overlays").toList().size() == 2);
		const QVariantMap one = s.tiknova().value("overlays").toList().first().toMap();
		CHECK(one.value("name") == "Alerts, Sounds & Speech" && one.value("line") == "Shows the alerts" && one.value("source") == "");
		const QString at = QStringLiteral("http://127.0.0.1:%1").arg(tiknova.serverPort());

		s.tick("nothing", true);
		s.tick("alerts", true);
		s.tick("titan", true);
		CHECK(s.count() == 2 && s.onUpright() && !s.onWide());
		const QString alerts = s.data(s.index(0), WebSources::IdRole).toString(), titan = s.data(s.index(1), WebSources::IdRole).toString();
		CHECK(s.tiknova().value("overlays").toList().first().toMap().value("source") == alerts);
		CHECK(s.get(alerts).value("address") == at + "/overlay/alerts" && s.get(alerts).value("name") == "Alerts, Sounds & Speech");
		// The alerts are for a whole picture: on the upright one in its shape
		CHECK(s.get(alerts).value("pageWidth") == 1080 && s.get(alerts).value("upright").toRectF() == QRectF(0, 0, 1080, 1920));
		CHECK(s.get(titan).value("pageWidth") == 540 && s.get(titan).value("upright").toRectF().width() > 500);
		CHECK(!s.set(alerts, "address", "example.com"));

		const QVariantList options = s.overlayOptions(alerts);
		CHECK(options.size() == 4 && options[0].toMap().value("value") == "smart");
		CHECK(options[0].toMap().value("choices").toList()[1].toMap().value("label") == "Big");
		s.setOption(alerts, "mode", "full");
		s.setOption(alerts, "themes", false);
		s.setOption(alerts, "title", "Hi & bye #1 100%");
		CHECK(s.get(alerts).value("address") == at + "/overlay/alerts?mode=full&themes=0&title=Hi%20%26%20bye%20%231%20100%25");
		CHECK(s.overlayOptions(alerts)[0].toMap().value("value") == "full");
		s.setOption(alerts, "mode", "smart");
		s.setOption(alerts, "themes", true);
		s.setOption(alerts, "title", "");
		CHECK(s.get(alerts).value("address") == at + "/overlay/alerts");
		s.setOption(alerts, "big", 500);

		CHECK(s.overlayTests(alerts) == QStringList({ "Follow", "Rose" }));
		s.test(alerts, 0);
		CHECK(WaitFor([&] { return tiknova.last_path == "/api/simulate"; }, 3000) && tiknova.last_body == R"({"type":"follow"})");
		s.test(alerts, 1);
		CHECK(WaitFor([&] { return tiknova.last_path == "/api/overlays/alerts/test"; }, 3000) && tiknova.last_body == R"({"gift":"Rose"})");
		s.test(alerts, 9);
		s.test(titan, 0);

		// Off, it stays in its place for the next time
		s.place(titan, "upright", 100, 200, 400);
		s.tick("titan", false);
		CHECK(s.count() == 2 && !s.get(titan).value("on").toBool());
		s.tick("titan", true);
		CHECK(s.count() == 2 && s.get(titan).value("on").toBool() && s.get(titan).value("upright").toRectF().x() == 100);

		// It ends, and is found again elsewhere
		const quint16 port = tiknova.serverPort();
		tiknova.close();
		CHECK(WaitFor([&] { return !s.tiknova().value("found").toBool(); }, 15000));
		CHECK(s.get(alerts).value("address") == "" && s.get(alerts).value("status") == "waiting" && s.get(alerts).value("name") == "Alerts, Sounds & Speech");
		CHECK(tiknova.listen(QHostAddress::LocalHost, port + 1) || tiknova.Listen());
		CHECK(WaitFor([&] { return s.tiknova().value("found").toBool(); }, 8000));
		CHECK(s.get(alerts).value("address") == QStringLiteral("http://127.0.0.1:%1/overlay/alerts?big=500").arg(tiknova.serverPort()));
	}
	{
		WebSources s(keep);
		CHECK(s.count() == 2 && s.data(s.index(0), WebSources::NameRole) == "Alerts, Sounds & Speech" && s.data(s.index(0), WebSources::StateRole) == "waiting");
	}

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
