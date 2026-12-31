// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Room codes in the app (gui/src/coplayrooms.cpp, docs/room-codes.md): a host's code kept on the
// list, looked up, made new with a new invite and taken back, against a stand-in for the list of
// rooms that speaks server/rooms/psrpt_rooms.php's room code part. Run: build/gui/roomcode-test

#include "coplayrooms.h"

#include <coplay/friends_crypto.h>
#include <coplay/roomcode.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <cstdio>
#include <functional>

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

/** The room code part of the list: what psrpt_rooms.php answers, kept in memory. */
class StandIn : public QObject
{
	public:
		struct Entry { QString token; QString data; };
		QHash<QString, Entry> codes;
		/** A list from before room codes: a POST is malformed, a GET gives the rooms. */
		bool old = false;
		/** Every code is somebody else's. */
		bool taken = false;
		int puts = 0;
		int lookups = 0;

		StandIn()
		{
			server.listen(QHostAddress::LocalHost);
			connect(&server, &QTcpServer::newConnection, this, [this]() {
				while(QTcpSocket *socket = server.nextPendingConnection())
				{
					auto *buffer = new QByteArray;
					connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer]() {
						buffer->append(socket->readAll());
						const qsizetype end = buffer->indexOf("\r\n\r\n");
						if(end < 0)
							return;
						const QByteArray head = buffer->left(end);
						qsizetype length = 0;
						for(const QByteArray &line : head.split('\n'))
							if(line.trimmed().toLower().startsWith("content-length:"))
								length = line.mid(15).trimmed().toLongLong();
						if(buffer->size() < end + 4 + length)
							return;
						const QByteArray body = buffer->mid(end + 4, length);
						const QList<QByteArray> first = head.split('\n').value(0).trimmed().split(' ');
						Answer(socket, first.value(0), QUrl(QString::fromLatin1(first.value(1))), body);
						delete buffer;
					});
					connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
				}
			});
		}

		QString Url() const { return QStringLiteral("http://127.0.0.1:%1/psrpt_rooms.php").arg(server.serverPort()); }

	private:
		QTcpServer server;

		static void Send(QTcpSocket *socket, int status, const QJsonObject &body)
		{
			QJsonObject full = body;
			full.insert(QStringLiteral("v"), 1);
			const QByteArray json = QJsonDocument(full).toJson(QJsonDocument::Compact);
			socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json\r\nContent-Length: "
				+ QByteArray::number(json.size()) + "\r\nConnection: close\r\n\r\n" + json);
			socket->disconnectFromHost();
		}

		void Answer(QTcpSocket *socket, const QByteArray &method, const QUrl &url, const QByteArray &body)
		{
			if(method == "GET")
			{
				const QUrlQuery query(url);
				if(old || !query.hasQueryItem(QStringLiteral("code")))
				{
					Send(socket, 200, { { "ok", true }, { "poll", 15000 }, { "rooms", QJsonArray() } });
					return;
				}
				lookups++;
				const QString alias = query.queryItemValue(QStringLiteral("code"));
				if(!codes.contains(alias))
					Send(socket, 404, { { "ok", false }, { "error", "no room has this code" } });
				else
					Send(socket, 200, { { "ok", true }, { "data", codes.value(alias).data } });
				return;
			}
			const QUrlQuery form(QString::fromUtf8(body));
			const QString action = form.queryItemValue(QStringLiteral("action"));
			const QString alias = form.queryItemValue(QStringLiteral("alias"));
			const QString token = form.queryItemValue(QStringLiteral("token"));
			if(old || (action != QLatin1String("code") && action != QLatin1String("uncode")) || alias.size() != 64 || token.size() != 32)
			{
				Send(socket, 400, { { "ok", false }, { "error", "malformed request" } });
				return;
			}
			if(taken || (codes.contains(alias) && codes.value(alias).token != token))
			{
				Send(socket, 403, { { "ok", false }, { "error", "this code belongs to somebody else" } });
				return;
			}
			if(action == QLatin1String("uncode"))
				codes.remove(alias);
			else
			{
				puts++;
				codes.insert(alias, { token, form.queryItemValue(QStringLiteral("data"), QUrl::FullyDecoded) });
			}
			Send(socket, 200, { { "ok", true }, { "refresh", 60000 } });
		}
};

/** Runs the event loop until `done` says so, at most `ms`. */
static bool WaitFor(const std::function<bool()> &done, int ms = 10000)
{
	QElapsedTimer clock;
	clock.start();
	while(!done() && clock.elapsed() < ms)
	{
		QEventLoop loop;
		QTimer::singleShot(10, &loop, &QEventLoop::quit);
		loop.exec();
	}
	return done();
}

struct Looked
{
	bool done = false;
	QString invite;
	QString web;
	QString error;
};

static Looked Resolve(const QString &url, const QString &digits)
{
	Looked out;
	QObject context;
	CoPlayRooms::ResolveCode(url, digits, &context, [&out](const QString &invite, const QString &web, const QString &error) {
		out.done = true;
		out.invite = invite;
		out.web = web;
		out.error = error;
	});
	WaitFor([&out] { return out.done; });
	return out;
}

static std::array<uint8_t, 16> SecretOf(uint8_t fill)
{
	std::array<uint8_t, 16> s{};
	s.fill(fill);
	return s;
}

static QString DigitsOf(const std::array<uint8_t, 16> &secret)
{
	coplay::Secret s{};
	std::copy(secret.begin(), secret.end(), s.begin());
	return QString::fromStdString(coplay::RoomCode(s));
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	StandIn list;
	const auto a = SecretOf(1), b = SecretOf(2);
	const QString invite_a = QStringLiteral("psrpt://-/AQEBAQEBAQEBAQEBAQEBAQ");
	const QString web_a = QStringLiteral("https://play.controltogether.com/#AQEBAQEBAQEBAQEBAQEBAQ?n=Host");

	std::printf("a host's code is kept and leads to its invite\n");
	{
		auto *code = new CoPlayRoomCode(list.Url());
		CHECK(code->Code().isEmpty());
		code->Set(a, invite_a, web_a);
		CHECK(WaitFor([&] { return !code->Code().isEmpty(); }));
		CHECK(code->Code() == QString::fromStdString(coplay::friends::FormatFriendCode(DigitsOf(a).toStdString())));
		CHECK(code->Problem().isEmpty());
		CHECK(list.codes.size() == 1);
		// The list never sees the code or the invite
		for(const auto &entry : list.codes)
			CHECK(!entry.data.contains(DigitsOf(a)) && !entry.data.contains(QStringLiteral("psrpt")));
		Looked r = Resolve(list.Url(), DigitsOf(a));
		CHECK(r.error.isEmpty() && r.invite == invite_a && r.web == web_a);

		std::printf("another code leads nowhere\n");
		r = Resolve(list.Url(), QStringLiteral("123456789012"));
		CHECK(r.invite.isEmpty() && r.error.contains(QStringLiteral("No room has this code")));

		std::printf("the same code leading somewhere new is sent again at once\n");
		const int puts = list.puts;
		code->Set(a, invite_a + QStringLiteral("?meet=example.org/meet.php"), QString());
		CHECK(WaitFor([&] { return list.puts > puts; }));
		r = Resolve(list.Url(), DigitsOf(a));
		CHECK(r.invite == invite_a + QStringLiteral("?meet=example.org/meet.php") && r.web.isEmpty());
		// Nothing new: nothing sent
		const int after = list.puts;
		code->Set(a, invite_a + QStringLiteral("?meet=example.org/meet.php"), QString());
		WaitFor([] { return false; }, 300);
		CHECK(list.puts == after);

		std::printf("a new invite makes a new code, and the old one stops leading anywhere\n");
		code->Set(b, QStringLiteral("psrpt://-/AgICAgICAgICAgICAgICAg"), QString());
		CHECK(code->Code().isEmpty()); // until the list keeps the new one
		CHECK(WaitFor([&] { return !code->Code().isEmpty(); }));
		CHECK(code->Code() == QString::fromStdString(coplay::friends::FormatFriendCode(DigitsOf(b).toStdString())));
		CHECK(WaitFor([&] { return list.codes.size() == 1; }));
		CHECK(Resolve(list.Url(), DigitsOf(a)).error.contains(QStringLiteral("No room has this code")));
		CHECK(Resolve(list.Url(), DigitsOf(b)).invite == QStringLiteral("psrpt://-/AgICAgICAgICAgICAgICAg"));

		std::printf("the code is taken back when sharing ends\n");
		delete code;
		CHECK(WaitFor([&] { return list.codes.isEmpty(); }));
		CHECK(Resolve(list.Url(), DigitsOf(b)).error.contains(QStringLiteral("No room has this code")));
	}

	std::printf("what a code leads to has to have that code\n");
	{
		const coplay::friends::CodeAlias alias = coplay::RoomCodeAlias(DigitsOf(a).toStdString());
		const QString id = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(alias.id.data()), 32).toHex());
		const auto keep = [&](const QString &invite, const QString &web) {
			coplay::friends::Bytes sealed;
			CHECK(coplay::SealRoomCode(alias, invite.toStdString(), web.toStdString(), sealed));
			list.codes.insert(id, { QString(), QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(sealed.data()), static_cast<qsizetype>(sealed.size()))
				.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)) });
		};
		const QString invite_b = QStringLiteral("psrpt://-/AgICAgICAgICAgICAgICAg");
		keep(invite_a, web_a);
		CHECK(Resolve(list.Url(), DigitsOf(a)).invite == invite_a);
		for(const auto &other : { std::make_pair(invite_b, QString()), std::make_pair(invite_b, web_a),
			std::make_pair(invite_a, QStringLiteral("https://play.controltogether.com/#AgICAgICAgICAgICAgICAg")), std::make_pair(QStringLiteral("nothing"), QString()) })
		{
			keep(other.first, other.second);
			const Looked r = Resolve(list.Url(), DigitsOf(a));
			CHECK(r.done && r.invite.isEmpty() && r.web.isEmpty() && r.error.contains(QStringLiteral("does not belong to it")));
		}
		list.codes.clear();
	}

	std::printf("a code the list says is somebody else's is not shown\n");
	{
		list.taken = true;
		CoPlayRoomCode code(list.Url());
		code.Set(a, invite_a, QString());
		CHECK(WaitFor([&] { return !code.Problem().isEmpty(); }));
		CHECK(code.Code().isEmpty() && code.Problem().contains(QStringLiteral("same room code")));
		list.taken = false;
	}

	std::printf("a list from before room codes\n");
	{
		list.old = true;
		CoPlayRoomCode code(list.Url());
		code.Set(a, invite_a, QString());
		CHECK(WaitFor([&] { return !code.Problem().isEmpty(); }));
		CHECK(code.Code().isEmpty() && code.Problem().contains(QStringLiteral("does not know room codes")));
		CHECK(Resolve(list.Url(), DigitsOf(a)).error.contains(QStringLiteral("does not know room codes")));
		list.old = false;
	}

	std::printf("no list, no codes\n");
	{
		CHECK(Resolve(QString(), DigitsOf(a)).error.contains(QStringLiteral("switched off")));
		CoPlayRoomCode code{QString()};
		code.Set(a, invite_a, QString());
		WaitFor([] { return false; }, 200);
		CHECK(code.Code().isEmpty());
	}

	std::printf("a list that cannot be reached\n");
	{
		CHECK(!Resolve(QStringLiteral("http://127.0.0.1:1/psrpt_rooms.php"), DigitsOf(a)).error.isEmpty());
	}

	// The real list too, when one is named (php -S with server/rooms/psrpt_rooms.php)
	const QString real = qEnvironmentVariable("ROOMCODE_TEST_LIST");
	if(!real.isEmpty())
	{
		std::printf("against %s\n", qPrintable(real));
		auto *code = new CoPlayRoomCode(real);
		code->Set(a, invite_a, web_a);
		CHECK(WaitFor([&] { return !code->Code().isEmpty() || !code->Problem().isEmpty(); }));
		CHECK(!code->Code().isEmpty() && code->Problem().isEmpty());
		const Looked r = Resolve(real, DigitsOf(a));
		CHECK(r.error.isEmpty() && r.invite == invite_a && r.web == web_a);
		delete code;
		WaitFor([] { return false; }, 500);
		CHECK(Resolve(real, DigitsOf(a)).error.contains(QStringLiteral("No room has this code")));
	}

	std::printf("%s\n", failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
