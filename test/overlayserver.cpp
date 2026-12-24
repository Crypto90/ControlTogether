// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The OBS overlay's server (gui/src/overlayserver.cpp) over real sockets, with stand-ins for the session, the
// settings and the rest (test/overlay/): it answers at its own address only, no other web page, takes places from
// its own page only, and has no webcam of whoever asked to be left out of streams.
//
//   build/gui/overlayserver-test
//   build/gui/overlayserver-test serve 9500    stays, to look at http://localhost:9500/ in a browser

#include "overlayserver.h"
#include "settings.h"
#include "streamsession.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTcpSocket>

#include <cstdio>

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
	for(const char *target : { "/", "/state", "/events", "/voice", "/config", "/cam/1.jpg", "/cam/1.mjpg", "/scene/data", "/scene/current", "/alerts" })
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

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
