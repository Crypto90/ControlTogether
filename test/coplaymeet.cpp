// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The app's requests to the meeting point (gui/src/coplaymeet.cpp), against one that never answers: a session that ends
// gives up its own, and the app that ends gives up all of them, so that nothing keeps it from going: joining a session,
// and the looks for the sessions joined before, also those that wait for a free thread. Run: build/gui/coplaymeet-test

#include "coplaymeet.h"

#include <coplay/client.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QTcpServer>
#include <QThread>
#include <QThreadPool>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui", QtWarningMsg);

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

/** Lets the server take connections until this many have come. */
static bool Reached(QTcpServer &server, int connections)
{
	QElapsedTimer clock;
	int come = 0;
	for(clock.start(); clock.elapsed() < 5000 && come < connections; QThread::msleep(5))
	{
		QCoreApplication::processEvents();
		for(; server.nextPendingConnection(); come++) {}
	}
	return come >= connections;
}

int main(int argc, char *argv[])
{
	auto app = std::make_unique<QCoreApplication>(argc, argv);
	auto server = std::make_unique<QTcpServer>();
	CHECK(server->listen(QHostAddress::LocalHost));
	const std::string url = QStringLiteral("http://127.0.0.1:%1/meet").arg(server->serverPort()).toStdString();
	QThreadPool *pool = QThreadPool::globalInstance();
	pool->setMaxThreadCount(3);
	QElapsedTimer clock;

	// One request, of a session that ends
	{
		std::atomic<bool> cancel{false};
		std::string error;
		pool->start([&]() {
			coplay::HttpRequest request;
			request.url = url;
			request.cancel = &cancel;
			coplay::HttpResponse response;
			CHECK(!CoPlayMeet::Post(request, response, &error));
		});
		CHECK(Reached(*server, 1));
		cancel = true;
		CHECK(pool->waitForDone(1000));
		CHECK(error == "given up");
	}

	// Somebody joins where nobody hosts, and the start page looks for more sessions than there are threads
	coplay::ClientConfig config;
	config.invite.secret = coplay::GenerateSecret();
	config.meet.url = url;
	config.meet.post = &CoPlayMeet::Post;
	coplay::Client client(config);
	std::atomic<int> looks{0};
	pool->start([&client]() {
		std::string error;
		CHECK(!client.Connect(&error));
		CHECK(error == "Cancelled");
	});
	for(int i = 0; i < 12; i++)
	{
		pool->start([&url, &looks]() {
			if(coplay::LookForHost(url, &CoPlayMeet::Post, coplay::GenerateSecret()) == coplay::HostLook::Unknown)
				looks++;
		});
	}
	CHECK(Reached(*server, 3));
	// As QmlBackend goes
	clock.start();
	client.CancelConnect();
	CoPlayMeet::GiveUp();
	const bool done = pool->waitForDone(3000);
	std::printf("everybody gave up after %lld ms\n", static_cast<long long>(clock.elapsed()));
	CHECK(done && clock.elapsed() < 2000);
	CHECK(looks == 12);
	std::printf("%s\n", failures ? "FAILED" : "ok");
	std::fflush(stdout);
	// The application would wait for whoever is left without an end
	if(!done)
		std::_Exit(1);
	server.reset();
	app.reset();
	CHECK(clock.elapsed() < 3000);
	return failures ? 1 : 0;
}
