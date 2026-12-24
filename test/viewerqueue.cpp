// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Waiting in a streamer's viewer queue in the desktop app (ViewerQueueGuest, gui/src/viewerqueuehost.cpp), against a
// stand-in for its server: a turn that cannot be taken yet is said again until it is, the queue's link opened again keeps
// the place, and in our turn it leads back in. The app's code reaches the stand-in as its proxy, at an address of its own.

#undef PSRPT_SERVER_BASE
#define PSRPT_SERVER_BASE "http://queue.test/"
#include "../gui/src/viewerqueuehost.cpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QUrlQuery>

#include <cstdio>
#include <functional>

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui", QtWarningMsg);

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

/** The queue server, as far as a viewer's side of it goes. */
class Server : public QTcpServer
{
	public:
		/** Everything asked, "join <entry>" and so on. */
		QStringList asked;
		/** What it says about us (JSON after "state"). */
		QByteArray you = "\"wait\"";
		/** It hangs up instead of answering. */
		bool down = false;

		explicit Server()
		{
			connect(this, &QTcpServer::newConnection, this, [this] {
				QTcpSocket *socket = nextPendingConnection();
				connect(socket, &QTcpSocket::readyRead, this, [this, socket] { Read(socket); });
				connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
			});
		}

		int Count(const QString &action) const
		{
			return static_cast<int>(asked.filter(action + QLatin1Char(' ')).size());
		}

	private:
		/** The places it has given. */
		QStringList places;

		void Read(QTcpSocket *socket)
		{
			QByteArray all = socket->property("all").toByteArray() + socket->readAll();
			socket->setProperty("all", all);
			const qsizetype head = all.indexOf("\r\n\r\n");
			const qsizetype length = all.toLower().indexOf("content-length:");
			if(head < 0 || length < 0 || all.size() < head + 4 + all.mid(length + 15, all.indexOf('\r', length) - length - 15).trimmed().toInt())
				return;
			const QUrlQuery form(QString::fromUtf8(all.mid(head + 4)));
			const QString action = form.queryItemValue(QStringLiteral("action"));
			asked << action + QLatin1Char(' ') + form.queryItemValue(QStringLiteral("entry"));
			if(down)
			{
				socket->abort();
				return;
			}
			if(action == QLatin1String("join"))
				places << form.queryItemValue(QStringLiteral("entry"));
			const QByteArray body = action == QLatin1String("join") ? QByteArray("{\"ok\":true,\"code\":\"K7P2\"}")
				: !places.contains(form.queryItemValue(QStringLiteral("entry"))) ? QByteArray("{\"ok\":false,\"code\":\"out\"}")
				: "{\"ok\":true,\"poll\":1000,\"you\":{\"state\":" + you + "}}";
			socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size())
				+ "\r\n\r\n" + body);
			socket->disconnectFromHost();
		}
};

static bool Until(const std::function<bool()> &what, int ms = 8000)
{
	QElapsedTimer clock;
	for(clock.start(); !what() && clock.elapsed() < ms; QThread::msleep(5))
		QCoreApplication::processEvents();
	return what();
}

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	Server server;
	CHECK(server.listen(QHostAddress::LocalHost));
	QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), server.serverPort()));
	const QString line = QStringLiteral("0123456789abcdef");
	QStringList called;
	bool busy = true;
	bool link = false;
	{
		ViewerQueueGuest guest;
		QObject::connect(&guest, &ViewerQueueGuest::Called, &guest, [&](const QString &invite, const QString &ticket) {
			called << invite + QLatin1Char(' ') + ticket;
			if(busy)
				guest.NotYet();
			// Who hears it opens the line's link right then
			if(link && called.size() < 100)
				guest.Join(line, QStringLiteral("Tobi"), true);
		});
		const auto state = [&guest] { return guest.State().value(QStringLiteral("state")).toString(); };

		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(Until([&] { return state() == QLatin1String("wait") && server.Count(QStringLiteral("poll")) > 0; }));
		const QString entry = server.asked.value(0).section(QLatin1Char(' '), 1);
		CHECK(entry.size() == 16);

		// The same link again: the place stays
		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(server.Count(QStringLiteral("join")) == 1 && server.Count(QStringLiteral("leave")) == 0);
		CHECK(state() == QLatin1String("wait") && called.isEmpty());

		// Called while another session is on: said with every answer until it can be taken, then once
		server.you = "\"called\",\"ticket\":\"t1\",\"invite\":\"room\"";
		CHECK(Until([&] { return called.size() >= 2; }));
		busy = false;
		const qsizetype before = called.size();
		CHECK(Until([&] { return called.size() == before + 1; }));
		int polls = server.Count(QStringLiteral("poll"));
		CHECK(Until([&] { return server.Count(QStringLiteral("poll")) >= polls + 2; }));
		CHECK(called.size() == before + 1 && called.last() == QLatin1String("room t1"));

		// Out of the room while the turn goes on: the link leads back in, with the same place
		server.you = "\"playing\"";
		CHECK(Until([&] { return state() == QLatin1String("playing"); }));
		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(called.size() == before + 2 && called.last() == QLatin1String("room t1"));
		CHECK(server.Count(QStringLiteral("join")) == 1 && server.Count(QStringLiteral("leave")) == 0);

		// The turn is over: nothing more is asked, and the link gets in line anew
		server.you = "\"done\"";
		CHECK(Until([&] { return state() == QLatin1String("done"); }));
		polls = server.Count(QStringLiteral("poll"));
		CHECK(!Until([&] { return server.Count(QStringLiteral("poll")) > polls; }, 2500));
		CHECK(guest.Waiting() && state() == QLatin1String("done"));
		server.you = "\"wait\"";
		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(Until([&] { return server.Count(QStringLiteral("join")) == 2 && state() == QLatin1String("wait"); }));
		CHECK(called.size() == before + 2);
		CHECK(!server.asked.filter(QStringLiteral("join ")).last().endsWith(entry));

		// Called again: said once, also when who hears it opens the line's link right then
		link = true;
		server.you = "\"called\",\"ticket\":\"t2\",\"invite\":\"room\"";
		CHECK(Until([&] { return called.size() > before + 2; }));
		polls = server.Count(QStringLiteral("poll"));
		CHECK(Until([&] { return server.Count(QStringLiteral("poll")) >= polls + 2; }));
		CHECK(called.size() == before + 3 && called.last() == QLatin1String("room t2"));
		CHECK(server.Count(QStringLiteral("join")) == 2);
		link = false;

		// The host ends the turn: the link gets in line anew, before the queue has said so, too
		CHECK(state() == QLatin1String("called"));
		guest.TurnOver();
		server.you = "\"wait\"";
		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(Until([&] { return server.Count(QStringLiteral("join")) == 3 && state() == QLatin1String("wait"); }));
		CHECK(called.size() == before + 3);

		// Another line: out of this one
		guest.Join(QStringLiteral("fedcba9876543210"), QStringLiteral("Tobi"), true);
		CHECK(Until([&] { return server.Count(QStringLiteral("join")) == 4 && server.Count(QStringLiteral("leave")) >= 1; }));

		// No answer at first: in line once the queue can be reached, with one place, also when the link is opened again meanwhile
		server.down = true;
		server.asked.clear();
		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(Until([&] { return server.Count(QStringLiteral("join")) > 0 && !guest.State().value(QStringLiteral("error")).toString().isEmpty(); }));
		CHECK(state() == QLatin1String("joining"));
		const QString place = server.asked.filter(QStringLiteral("join ")).last();
		server.down = false;
		guest.Join(line, QStringLiteral("Tobi"), true);
		CHECK(Until([&] { return state() == QLatin1String("wait"); }));
		CHECK(server.asked.filter(QStringLiteral("join ")).last() == place);
	}
	std::printf("%s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
