// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The looks server's requests, a few at a time (gui/include/looksfetch.h), against a stand-in server here: never
// more than kAtOnce at once (a new installation asked for some eighty at once, and many were turned away), one
// turned away (503) asked again after a wait and then had, a missing one (404) never asked again, nothing told to
// a requester that is gone.
//
//   build/gui/looksfetch-test

#include "looksfetch.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <cstdio>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good)
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
}

// The stand-in: /slow answers after 300 ms, /busy with 503 the first time and 200 then, /missing with 404
class StandIn : public QTcpServer
{
	public:
		int open = 0;
		int most = 0;
		QHash<QString, int> asked;

		StandIn()
		{
			connect(this, &QTcpServer::newConnection, this, [this] {
				while(QTcpSocket *s = nextPendingConnection())
				{
					connect(s, &QTcpSocket::readyRead, s, [this, s] {
						const QByteArray head = s->readAll();
						const QString path = QString::fromLatin1(head.split(' ').value(1));
						const int n = ++asked[path];
						open++;
						most = std::max(most, open);
						const auto answer = [this, s](int status, const QByteArray &body) {
							open--;
							s->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Length: " + QByteArray::number(body.size())
								+ "\r\nConnection: close\r\n\r\n" + body);
							s->disconnectFromHost();
						};
						if(path.startsWith(QStringLiteral("/slow")))
							QTimer::singleShot(300, s, [answer] { answer(200, "ok"); });
						else if(path.startsWith(QStringLiteral("/busy")))
							answer(n == 1 ? 503 : 200, n == 1 ? "busy" : "ok");
						else
							answer(404, "no");
					});
				}
			});
		}
};

static bool WaitFor(const std::function<bool()> &done, int ms)
{
	QElapsedTimer t;
	t.start();
	while(!done() && t.elapsed() < ms)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	return done();
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	StandIn server;
	if(!server.listen(QHostAddress::LocalHost))
	{
		std::printf("FAILED: no stand-in server\n");
		return 1;
	}
	const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
	QNetworkAccessManager net;
	QObject owner;

	// Eight at once: never more than kAtOnce at the server, every one answered
	int got = 0;
	for(int i = 0; i < 8; i++)
		looksfetch::Get(&net, QNetworkRequest(QUrl(base + QStringLiteral("/slow?%1").arg(i))), &owner, [&got](QNetworkReply *reply) {
			if(reply->error() == QNetworkReply::NoError && reply->readAll() == "ok")
				got++;
			reply->deleteLater();
		});
	Check("some wait their turn", looksfetch::Waiting() == 8 - looksfetch::kAtOnce);
	Check("all eight answered", WaitFor([&got] { return got == 8; }, 10000));
	Check("never more than kAtOnce at once", server.most <= looksfetch::kAtOnce && server.most >= 2);
	std::printf("at most %d at once\n", server.most);

	// Turned away (503): asked again after a wait, and had
	QByteArray busy;
	int busy_status = 0;
	looksfetch::Get(&net, QNetworkRequest(QUrl(base + QStringLiteral("/busy"))), &owner, [&](QNetworkReply *reply) {
		busy_status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		busy = reply->readAll();
		reply->deleteLater();
	});
	Check("the turned-away one comes the second time", WaitFor([&busy_status] { return busy_status != 0; }, looksfetch::kRetryMs[0] + 5000));
	Check("as asked again", busy_status == 200 && busy == "ok" && server.asked.value(QStringLiteral("/busy")) == 2);

	// Missing (404): told at once, never asked again
	int missing_status = 0;
	looksfetch::Get(&net, QNetworkRequest(QUrl(base + QStringLiteral("/missing"))), &owner, [&](QNetworkReply *reply) {
		missing_status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		reply->deleteLater();
	});
	Check("the missing one told", WaitFor([&missing_status] { return missing_status != 0; }, 5000) && missing_status == 404);
	Check("and asked once", server.asked.value(QStringLiteral("/missing")) == 1);

	// A requester gone before its answer: nothing told
	bool told = false;
	{
		QObject gone;
		looksfetch::Get(&net, QNetworkRequest(QUrl(base + QStringLiteral("/slow?gone"))), &gone, [&told](QNetworkReply *reply) {
			told = true;
			reply->deleteLater();
		});
	}
	WaitFor([] { return looksfetch::Running() == 0 && looksfetch::Waiting() == 0; }, 5000);
	QCoreApplication::processEvents();
	Check("nothing told to one that is gone", !told);
	Check("the queue empty at the end", looksfetch::Running() == 0 && looksfetch::Waiting() == 0);

	std::printf("looksfetch: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
