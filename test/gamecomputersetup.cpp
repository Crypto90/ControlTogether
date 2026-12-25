// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Show a PIN in Settings › Game computer (gui/src/gamecomputersetup.cpp), with controltogether-host itself, which the
// build puts next to this program: the PIN shows, and what is said once it is over goes by the button, not a terminal.
//
//   QT_QPA_PLATFORM=offscreen build/gui/gamecomputersetup-test

#include "gamecomputersetup.h"
#include "hoststore.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cstdio>
#include <functional>

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

static bool WaitFor(const std::function<bool()> &done, int ms = 20000)
{
	QElapsedTimer t;
	t.start();
	while(!done() && t.elapsed() < ms)
		QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 50);
	return done();
}

/** Changes one number of the PIN that is up. */
static void SetInPin(const HostStore &store, const QString &name, double value)
{
	QFile f(store.Dir() + QStringLiteral("/pin.json"));
	CHECK(f.open(QIODevice::ReadOnly));
	QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	f.close();
	o[name] = value;
	CHECK(f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0);
}

int main(int argc, char *argv[])
{
	QTemporaryDir dir;
	CHECK(dir.isValid());
	// controltogether-host's folder and the app's settings, both the test's own
	qputenv("PSRPT_HOST_DIR", dir.path().toUtf8());
	qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
	// Without UTF-8 Qt has a few lines to say in every program: none of them is the page's to show
	qputenv("LC_ALL", "C");
	QGuiApplication app(argc, argv);
	QCoreApplication::setOrganizationName(QStringLiteral("ControlTogether test"));
	QCoreApplication::setApplicationName(QStringLiteral("gamecomputersetup"));

	const HostStore store(dir.path());
	GameComputerSetup setup;
	setup.setAnswerSearches(false);
	CHECK(setup.available());

	const struct { std::function<void()> end; const char *said; } ends[] = {
		{ [&] { SetInPin(store, QStringLiteral("expires"), 1); }, "The PIN ran out. Press Show a PIN again for a new one." },
		{ [&] { SetInPin(store, QStringLiteral("tries"), 0); }, "The PIN was typed wrong too often. Press Show a PIN again for a new one." },
		{ [&] { store.ClearPin(); }, "The PIN is no longer up (a new one was made, or it was used). Press Show a PIN again." },
	};
	for(const auto &one : ends)
	{
		setup.showPin();
		CHECK(setup.pinUp());
		CHECK(WaitFor([&] { return setup.pinText().contains(QStringLiteral("PIN for pairing:")); }));
		one.end();
		CHECK(WaitFor([&] { return !setup.pinUp(); }));
		if(setup.pinText() != QLatin1String(one.said))
			std::printf("  it says: %s\n", qPrintable(setup.pinText()));
		CHECK(setup.pinText() == QLatin1String(one.said));
	}

	// Used: by whom
	setup.showPin();
	CHECK(WaitFor([&] { return setup.pinText().contains(QStringLiteral("PIN for pairing:")); }));
	HostStore::App paired;
	paired.id = coplay::RandomGameComputerId();
	paired.name = QStringLiteral("MacBook");
	paired.paired = QDateTime::currentDateTimeUtc();
	CHECK(store.AddApp(paired));
	CHECK(WaitFor([&] { return !setup.pinUp(); }));
	CHECK(setup.pinText() == QLatin1String("Paired with \"MacBook\"."));
	CHECK(WaitFor([&] { return !setup.busy(); }));

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
