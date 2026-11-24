// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "automation.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>

/** A request whose head does not end within this many bytes is refused. */
static const int kMaxHead = 8 * 1024;
/** A connection that has not sent a whole request by then is closed. */
static const int kRequestTimeoutMs = 10000;
/** Event streams get a line this often, so that a stream that broke is noticed. */
static const int kKeepAliveMs = 15000;
/** Changes within this time go out as one event. */
static const int kChangeDelayMs = 150;

static const char *Reason(int status)
{
	switch(status)
	{
		case 200: return "OK";
		case 400: return "Bad Request";
		case 401: return "Unauthorized";
		case 403: return "Forbidden";
		case 404: return "Not Found";
		case 405: return "Method Not Allowed";
		case 409: return "Conflict";
		case 413: return "Payload Too Large";
		case 431: return "Request Header Fields Too Large";
		case 503: return "Service Unavailable";
	}
	return "Error";
}

/** The same whatever how much of it matches, so that the key cannot be guessed by timing. */
static bool SameKey(const QByteArray &a, const QByteArray &b)
{
	if(a.size() != b.size() || a.isEmpty())
		return false;
	unsigned char diff = 0;
	for(int i = 0; i < a.size(); i++)
		diff |= static_cast<unsigned char>(a[i] ^ b[i]);
	return diff == 0;
}

AutomationServer::AutomationServer(QObject *parent) : QObject(parent)
{
	change_timer.setSingleShot(true);
	change_timer.setInterval(kChangeDelayMs);
	connect(&change_timer, &QTimer::timeout, this, &AutomationServer::SendEvents);
	keepalive_timer.setInterval(kKeepAliveMs);
	connect(&keepalive_timer, &QTimer::timeout, this, [this] {
		for(const QPointer<QTcpSocket> &s : std::as_const(streams))
		{
			if(s)
				s->write(": still here\n\n");
		}
	});
}

AutomationServer::~AutomationServer()
{
	Stop();
}

QString AutomationServer::NewToken()
{
	QByteArray raw(24, Qt::Uninitialized);
	for(int i = 0; i < raw.size(); i++)
		raw[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
	return QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

bool AutomationServer::Start(quint16 port, const QString &key, QString *error)
{
	Stop();
	token = key.trimmed().toUtf8();
	if(token.size() < 16)
	{
		if(error)
			*error = tr("The key is too short.");
		return false;
	}
	server = new QTcpServer(this);
	// Only this computer: never an address others can reach
	if(!server->listen(QHostAddress::LocalHost, port))
	{
		if(error)
			*error = tr("Port %1 on this computer is in use by another program.").arg(port);
		delete server;
		server = nullptr;
		return false;
	}
	connect(server, &QTcpServer::newConnection, this, &AutomationServer::OnNewConnection);
	keepalive_timer.start();
	return true;
}

void AutomationServer::Stop()
{
	keepalive_timer.stop();
	change_timer.stop();
	for(QTcpSocket *s : connections.keys())
	{
		s->disconnect(this);
		s->abort();
		s->deleteLater();
	}
	connections.clear();
	streams.clear();
	if(server)
	{
		server->close();
		delete server;
		server = nullptr;
	}
}

bool AutomationServer::IsRunning() const
{
	return server && server->isListening();
}

quint16 AutomationServer::Port() const
{
	return server ? server->serverPort() : 0;
}

void AutomationServer::SetTarget(AutomationTarget *t)
{
	if(target == t)
		return;
	target = t;
	Changed();
}

void AutomationServer::Changed()
{
	if(!streams.isEmpty() && !change_timer.isActive())
		change_timer.start();
}

void AutomationServer::OnNewConnection()
{
	while(QTcpSocket *socket = server->nextPendingConnection())
	{
		connections.insert(socket, Connection());
		connect(socket, &QTcpSocket::readyRead, this, [this, socket] { OnReadyRead(socket); });
		connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
			connections.remove(socket);
			streams.removeAll(QPointer<QTcpSocket>(socket));
			socket->deleteLater();
		});
		QPointer<QTcpSocket> guard(socket);
		QTimer::singleShot(kRequestTimeoutMs, this, [this, guard] {
			if(guard && connections.contains(guard) && !connections[guard].streaming && guard->state() == QAbstractSocket::ConnectedState)
				guard->abort();
		});
	}
}

void AutomationServer::OnReadyRead(QTcpSocket *socket)
{
	auto it = connections.find(socket);
	if(it == connections.end())
		return;
	Connection &c = it.value();
	if(c.streaming)
	{
		socket->readAll(); // a stream only sends
		return;
	}
	c.in += socket->readAll();
	const int end = c.in.indexOf("\r\n\r\n");
	if(end < 0)
	{
		if(c.in.size() > kMaxHead)
			ReplyError(socket, 431, QStringLiteral("the request's head is too long"));
		return;
	}
	const QList<QByteArray> lines = c.in.left(end).split('\n');
	const QList<QByteArray> request = lines.value(0).trimmed().split(' ');
	if(request.size() != 3 || !request[2].startsWith("HTTP/1."))
	{
		ReplyError(socket, 400, QStringLiteral("not an HTTP request"));
		return;
	}
	QHash<QByteArray, QByteArray> headers;
	for(int i = 1; i < lines.size(); i++)
	{
		const int colon = lines[i].indexOf(':');
		if(colon > 0)
			headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
	}
	bool length_ok = true;
	const qint64 length = headers.contains("content-length") ? headers.value("content-length").toLongLong(&length_ok) : 0;
	if(!length_ok || length < 0)
	{
		ReplyError(socket, 400, QStringLiteral("Content-Length is not a number"));
		return;
	}
	if(length > kMaxBody)
	{
		ReplyError(socket, 413, QStringLiteral("the body is too large"));
		return;
	}
	if(c.in.size() < end + 4 + length)
		return; // more to come
	const QByteArray body = c.in.mid(end + 4, static_cast<int>(length));
	c.in.clear();
	Handle(socket, request[0], request[1], headers, body);
}

void AutomationServer::Handle(QTcpSocket *socket, const QByteArray &method, const QByteArray &target_path,
	const QHash<QByteArray, QByteArray> &headers, const QByteArray &body)
{
	// A web page could make the browser send this; programs on this computer do not send an Origin
	if(headers.contains("origin"))
	{
		ReplyError(socket, 403, QStringLiteral("requests from web pages are not taken"));
		return;
	}
	// Only the loopback address by name or number: no other name that a web page could point here
	QByteArray host = headers.value("host").toLower();
	const QByteArray port = QByteArray::number(Port());
	if(host.endsWith(":" + port))
		host.chop(port.size() + 1);
	if(host != "127.0.0.1" && host != "localhost")
	{
		ReplyError(socket, 403, QStringLiteral("only http://127.0.0.1 is answered"));
		return;
	}
	const QByteArray auth = headers.value("authorization");
	if(!auth.startsWith("Bearer ") || !SameKey(auth.mid(7).trimmed(), token))
	{
		ReplyError(socket, 401, QStringLiteral("the key is missing or wrong (Authorization: Bearer ...)"));
		return;
	}

	QByteArray path = target_path;
	const int query = path.indexOf('?');
	if(query >= 0)
		path.truncate(query);
	if(path == "/v1/status")
	{
		if(method != "GET")
			ReplyError(socket, 405, QStringLiteral("use GET"));
		else
			Reply(socket, 200, StatusBody());
		return;
	}
	if(path == "/v1/events")
	{
		if(method != "GET")
			ReplyError(socket, 405, QStringLiteral("use GET"));
		else if(streams.size() >= kMaxStreams)
			ReplyError(socket, 503, QStringLiteral("too many event streams are open"));
		else
			StartStream(socket);
		return;
	}
	if(!path.startsWith("/v1/") || path.size() <= 4 || path.indexOf('/', 4) >= 0)
	{
		ReplyError(socket, 404, QStringLiteral("no such thing: see docs/automation.md"));
		return;
	}
	if(method != "POST")
	{
		ReplyError(socket, 405, QStringLiteral("use POST"));
		return;
	}
	QJsonObject args;
	if(!body.trimmed().isEmpty())
	{
		QJsonParseError parse_error;
		const QJsonDocument doc = QJsonDocument::fromJson(body, &parse_error);
		if(parse_error.error != QJsonParseError::NoError || !doc.isObject())
		{
			ReplyError(socket, 400, QStringLiteral("the body is not a JSON object"));
			return;
		}
		args = doc.object();
	}
	if(!target)
	{
		ReplyError(socket, 409, QStringLiteral("no session is shared right now"));
		return;
	}
	const QString action = QString::fromLatin1(path.mid(4));
	QJsonObject result;
	const QString why = target->Act(action, args, result);
	if(!why.isEmpty())
	{
		ReplyError(socket, why == QStringLiteral("unknown action") ? 404 : 400, why);
		return;
	}
	result.insert(QStringLiteral("ok"), true);
	Reply(socket, 200, result);
	Changed();
}

QJsonObject AutomationServer::StatusBody()
{
	QJsonObject o;
	o.insert(QStringLiteral("ok"), true);
	o.insert(QStringLiteral("api"), kApiVersion);
	o.insert(QStringLiteral("app"), QStringLiteral("PSRemotePlayTogether"));
	o.insert(QStringLiteral("version"), app_version);
	o.insert(QStringLiteral("session"), target ? QJsonValue(target->Status()) : QJsonValue(QJsonValue::Null));
	return o;
}

void AutomationServer::Reply(QTcpSocket *socket, int status, const QJsonObject &body)
{
	const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
	QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + " " + Reason(status) + "\r\n";
	out += "Content-Type: application/json; charset=utf-8\r\n";
	out += "Content-Length: " + QByteArray::number(json.size()) + "\r\n";
	out += "Cache-Control: no-store\r\n";
	if(status == 401)
		out += "WWW-Authenticate: Bearer\r\n";
	out += "Connection: close\r\n\r\n";
	out += json;
	socket->write(out);
	socket->disconnectFromHost();
}

void AutomationServer::ReplyError(QTcpSocket *socket, int status, const QString &error)
{
	QJsonObject o;
	o.insert(QStringLiteral("ok"), false);
	o.insert(QStringLiteral("error"), error);
	Reply(socket, status, o);
}

void AutomationServer::StartStream(QTcpSocket *socket)
{
	connections[socket].streaming = true;
	streams.append(QPointer<QTcpSocket>(socket));
	QByteArray out = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\nConnection: keep-alive\r\n\r\n";
	out += "event: status\ndata: " + QJsonDocument(StatusBody()).toJson(QJsonDocument::Compact) + "\n\n";
	socket->write(out);
}

void AutomationServer::SendEvents()
{
	if(streams.isEmpty())
		return;
	const QByteArray event = "event: status\ndata: " + QJsonDocument(StatusBody()).toJson(QJsonDocument::Compact) + "\n\n";
	for(const QPointer<QTcpSocket> &s : std::as_const(streams))
	{
		if(s)
			s->write(event);
	}
}
