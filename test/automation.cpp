// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The local automation interface (gui/src/automation.cpp) over real sockets, with a stand-in
// for the session: only with the key, never for web pages or other host names, JSON in and
// out, the errors, the event stream, a new key, a port that is taken.
//
//   build/gui/automation-test

#include "automation.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QTcpSocket>
#include <QThread>

#include <atomic>
#include <cstdio>
#include <functional>
#include <thread>

static std::atomic<int> checks{0};
static std::atomic<int> failed{0};

static void Check(const char *what, bool good, const QByteArray &detail = QByteArray())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
	if(!detail.isEmpty())
		std::printf("  got: %s\n", detail.constData());
}

/** The session, as far as the server can tell: counts what it is asked to do. */
class StandIn : public AutomationTarget
{
	public:
		std::atomic<int> locks{0};
		std::atomic<bool> locked{false};

		QJsonObject Status() override
		{
			QJsonObject o;
			o.insert(QStringLiteral("hosting"), true);
			o.insert(QStringLiteral("locked"), locked.load());
			o.insert(QStringLiteral("locks"), locks.load());
			return o;
		}

		QString Act(const QString &action, const QJsonObject &args, QJsonObject &result) override
		{
			if(action == QStringLiteral("lock"))
			{
				if(!args.value(QStringLiteral("locked")).isBool())
					return QStringLiteral("\"locked\" must be true or false");
				locked = args.value(QStringLiteral("locked")).toBool();
				locks++;
				result.insert(QStringLiteral("locked"), locked.load());
				return QString();
			}
			return QStringLiteral("unknown action");
		}
};

struct Answer
{
	int status = 0;
	QByteArray head;
	QJsonObject json;
	QByteArray body;
};

static Answer Parse(const QByteArray &raw)
{
	Answer a;
	const int end = raw.indexOf("\r\n\r\n");
	a.head = end >= 0 ? raw.left(end) : raw;
	a.body = end >= 0 ? raw.mid(end + 4) : QByteArray();
	const QList<QByteArray> first = a.head.split('\n').value(0).split(' ');
	a.status = first.value(1).toInt();
	a.json = QJsonDocument::fromJson(a.body).object();
	return a;
}

/** One request as raw bytes, the whole answer until the server closes. */
static Answer Raw(quint16 port, const QByteArray &request, int pause_after = -1)
{
	QTcpSocket s;
	s.connectToHost(QHostAddress::LocalHost, port);
	if(!s.waitForConnected(2000))
		return Answer();
	if(pause_after > 0)
	{
		// In two pieces, as a slow program might send it
		s.write(request.left(pause_after));
		s.flush();
		s.waitForBytesWritten(1000);
		QThread::msleep(100);
		s.write(request.mid(pause_after));
	}
	else
		s.write(request);
	s.flush();
	QByteArray in;
	while(s.state() == QAbstractSocket::ConnectedState && s.waitForReadyRead(3000))
		in += s.readAll();
	in += s.readAll();
	return Parse(in);
}

static Answer Request(quint16 port, const QByteArray &method, const QByteArray &path, const QByteArray &key,
	const QByteArray &body = QByteArray(), const QList<QByteArray> &extra = {}, const QByteArray &host = "127.0.0.1")
{
	QByteArray r = method + " " + path + " HTTP/1.1\r\nHost: " + host + ":" + QByteArray::number(port) + "\r\n";
	if(!key.isEmpty())
		r += "Authorization: Bearer " + key + "\r\n";
	for(const QByteArray &h : extra)
		r += h + "\r\n";
	if(!body.isEmpty() || method == "POST")
		r += "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
	r += "\r\n" + body;
	return Raw(port, r);
}

/** An event stream: what came by the time the condition holds (or 3 s are over). */
struct Stream
{
	QTcpSocket s;
	QByteArray in;

	bool Open(quint16 port, const QByteArray &key)
	{
		s.connectToHost(QHostAddress::LocalHost, port);
		if(!s.waitForConnected(2000))
			return false;
		s.write("GET /v1/events HTTP/1.1\r\nHost: localhost:" + QByteArray::number(port) + "\r\nAuthorization: Bearer " + key + "\r\n\r\n");
		s.flush();
		return true;
	}

	bool WaitFor(const std::function<bool(const QByteArray &)> &done)
	{
		for(int i = 0; i < 30 && !done(in); i++)
		{
			if(s.waitForReadyRead(100))
				in += s.readAll();
		}
		return done(in);
	}
};

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	StandIn session;
	AutomationServer server;
	server.SetAppVersion(QStringLiteral("9.9.9"));
	const QString key = AutomationServer::NewToken();
	const QByteArray k = key.toUtf8();

	QString error;
	Check("a key that is too short is refused", !server.Start(0, QStringLiteral("short"), &error) && !error.isEmpty());
	// Port 0: whichever is free
	Check("the server starts", server.Start(0, key, &error), error.toUtf8());
	server.SetTarget(&session);
	const quint16 port = server.Port();
	Check("keys are long and differ", key.size() >= 30 && key != AutomationServer::NewToken());

	// The checks talk to the server from another thread; the server runs on this one
	std::thread client([&] {
		Answer a = Request(port, "GET", "/v1/status", "");
		Check("without the key: 401", a.status == 401 && a.head.contains("WWW-Authenticate: Bearer") && a.json.value("ok") == false, a.head);
		a = Request(port, "GET", "/v1/status", "wrong-key-wrong-key-wrong-key-xx");
		Check("with another key: 401", a.status == 401, a.head);
		a = Request(port, "GET", "/v1/status", k.left(k.size() - 1));
		Check("with most of the key: 401", a.status == 401, a.head);
		a = Request(port, "GET", "/v1/status", k, QByteArray(), { "Origin: https://evil.example" });
		Check("a web page is refused, key or not", a.status == 403, a.body);
		a = Request(port, "POST", "/v1/lock", k, R"({"locked":true})", { "Origin: null" });
		Check("... also a page without an origin of its own", a.status == 403 && session.locks == 0, a.body);
		a = Request(port, "GET", "/v1/status", k, QByteArray(), {}, "evil.example");
		Check("another host name is refused (a rebinding domain)", a.status == 403, a.body);

		a = Request(port, "GET", "/v1/status", k);
		const QJsonObject s = a.json.value("session").toObject();
		Check("the status", a.status == 200 && a.json.value("ok") == true && a.json.value("api").toInt() == 1
			&& a.json.value("version").toString() == "9.9.9" && s.value("hosting") == true, a.body);
		Check("it is not kept anywhere", a.head.contains("Cache-Control: no-store"), a.head);
		a = Request(port, "GET", "/v1/status?x=1", k, QByteArray(), {}, "localhost");
		Check("by name too, and with a query", a.status == 200, a.head);

		a = Request(port, "POST", "/v1/lock", k, R"({"locked":true})");
		Check("an action", a.status == 200 && a.json.value("ok") == true && a.json.value("locked") == true && session.locks == 1 && session.locked, a.body);
		a = Raw(port, "POST /v1/lock HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + k
			+ "\r\nContent-Length: 16\r\n\r\n{\"locked\":false}", 30);
		Check("a request in two pieces", a.status == 200 && !session.locked && session.locks == 2, a.body);
		a = Request(port, "POST", "/v1/lock", k, R"({"locked":"yes"})");
		Check("what it cannot do: 400 and why", a.status == 400 && a.json.value("error").toString().contains("locked"), a.body);
		a = Request(port, "POST", "/v1/lock", k, "{not json");
		Check("a body that is not JSON: 400", a.status == 400, a.body);
		a = Request(port, "POST", "/v1/lock", k, "[1,2]");
		Check("a body that is not an object: 400", a.status == 400, a.body);
		a = Request(port, "POST", "/v1/fly", k, "{}");
		Check("an unknown action: 404", a.status == 404, a.body);
		a = Request(port, "POST", "/v1/lock/more", k, "{}");
		Check("a longer path: 404", a.status == 404, a.body);
		a = Request(port, "GET", "/", k);
		Check("the root: 404", a.status == 404, a.body);
		a = Request(port, "GET", "/v1/lock", k);
		Check("an action by GET: 405", a.status == 405, a.body);
		a = Request(port, "POST", "/v1/status", k, "{}");
		Check("the status by POST: 405", a.status == 405, a.body);
		a = Request(port, "POST", "/v1/lock", k, QByteArray(AutomationServer::kMaxBody + 1, ' '));
		Check("a body too large: 413", a.status == 413, a.head);
		a = Raw(port, "GARBAGE\r\n\r\n");
		Check("not HTTP: 400", a.status == 400, a.head);
		a = Raw(port, "GET /v1/status HTTP/1.1\r\nX-Long: " + QByteArray(9000, 'a') + "\r\n");
		Check("a head too long: 431", a.status == 431, a.head);

		// The event stream: the status at once, and again after a change
		Stream e;
		Check("an event stream opens", e.Open(port, k));
		Check("... with the status first", e.WaitFor([](const QByteArray &in) { return in.contains("event: status\ndata: {"); }), e.in);
		Check("... as server-sent events", e.in.startsWith("HTTP/1.1 200") && e.in.contains("Content-Type: text/event-stream"), e.in.left(200));
		a = Request(port, "POST", "/v1/lock", k, R"({"locked":true})");
		Check("... and again after an action", e.WaitFor([](const QByteArray &in) { return in.contains("\"locks\":3"); }), e.in);
		// Not more than eight at once
		std::vector<std::unique_ptr<Stream>> more;
		for(int i = 0; i < 7; i++)
		{
			more.push_back(std::make_unique<Stream>());
			more.back()->Open(port, k);
			more.back()->WaitFor([](const QByteArray &in) { return in.contains("event: status"); });
		}
		a = Request(port, "GET", "/v1/events", k);
		Check("a ninth stream: 503", a.status == 503, a.head);
		more.clear();

		// No session: the status says so, actions are refused
		QMetaObject::invokeMethod(&server, [&] { server.SetTarget(nullptr); }, Qt::BlockingQueuedConnection);
		a = Request(port, "GET", "/v1/status", k);
		Check("without a session the status says null", a.status == 200 && a.json.value("session").isNull(), a.body);
		a = Request(port, "POST", "/v1/lock", k, R"({"locked":true})");
		Check("... and actions get 409", a.status == 409, a.body);
		QMetaObject::invokeMethod(&server, [&] { server.SetTarget(&session); }, Qt::BlockingQueuedConnection);

		// A new key: the old one is refused from then on
		const QByteArray fresh = AutomationServer::NewToken().toUtf8();
		bool restarted = false;
		QMetaObject::invokeMethod(&server, [&] { restarted = server.Start(port, QString::fromUtf8(fresh), nullptr); }, Qt::BlockingQueuedConnection);
		Check("started again with a new key on the same port", restarted);
		Check("the old key: 401", Request(port, "GET", "/v1/status", k).status == 401);
		Check("the new key: 200", Request(port, "GET", "/v1/status", fresh).status == 200);

		// Another program has the port
		bool second = true;
		QString why;
		QMetaObject::invokeMethod(&server, [&] {
			AutomationServer other;
			second = other.Start(port, key, &why);
		}, Qt::BlockingQueuedConnection);
		Check("a port that is taken: not started, and why", !second && why.contains(QString::number(port)), why.toUtf8());

		// Never on an address other computers can reach
		for(const QHostAddress &address : QNetworkInterface::allAddresses())
		{
			if(address.isLoopback() || address.protocol() != QAbstractSocket::IPv4Protocol)
				continue;
			QTcpSocket s;
			s.connectToHost(address, port);
			Check("not reachable from the network", !s.waitForConnected(500), address.toString().toUtf8());
			break;
		}

		QMetaObject::invokeMethod(&app, [] { QCoreApplication::quit(); }, Qt::QueuedConnection);
	});
	app.exec();
	client.join();
	std::printf("%d checks, %d failed\n", checks.load(), failed.load());
	return failed == 0 ? 0 : 1;
}
