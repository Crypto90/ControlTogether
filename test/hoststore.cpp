// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What controltogether-host keeps (gui/host/hoststore.cpp, docs/game-computer.md): its id stays, a PIN
// has its tries and runs out, `controltogether-host pair` and the service share one PIN, paired apps are
// added, replaced and removed by number or name, and the files are the user's alone.
//
//   build/gui/hoststore-test

#include "hoststore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cstdio>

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

static HostStore::App MakeApp(const QString &name)
{
	HostStore::App a;
	a.id = coplay::RandomGameComputerId();
	a.name = name;
	coplay::RandomBytes(a.key.data(), a.key.size());
	a.paired = QDateTime::currentDateTimeUtc();
	return a;
}

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	QTemporaryDir dir;
	CHECK(dir.isValid());
	HostStore store(dir.path() + QStringLiteral("/psrpt-host"));

	// The id is made once and kept; the rest has its defaults
	const HostStore::Settings first = store.LoadSettings();
	const HostStore::Settings again = store.LoadSettings();
	CHECK(first.id == again.id);
	CHECK(first.port == coplay::kGameComputerPort && first.height == 1080 && first.fps == 60);
	HostStore::Settings set = first;
	set.name = QStringLiteral("Living room");
	set.kind = QStringLiteral("steamdeck");
	set.port = 9555;
	set.portal_token = QStringLiteral("token");
	CHECK(store.SaveSettings(set));
	const HostStore::Settings read = store.LoadSettings();
	CHECK(read.id == first.id && read.name == set.name && read.kind == set.kind && read.port == 9555 && read.portal_token == set.portal_token);

	// No PIN up: no try to take
	QString pin;
	bool no_tries = false;
	CHECK(!store.TakePinTry(pin, no_tries) && !no_tries);
	// One opened is the same until it is used up or runs out (the service and `controltogether-host pair` share it)
	bool opened = false;
	const HostStore::Pin a = store.OpenPin(300, &opened);
	CHECK(opened && coplay::ValidGameComputerPin(a.pin.toStdString()) && a.tries == HostStore::kPinTries);
	const HostStore::Pin b = store.OpenPin(300, &opened);
	CHECK(!opened && b.pin == a.pin);
	for(int i = 0; i < HostStore::kPinTries; i++)
	{
		CHECK(store.TakePinTry(pin, no_tries));
		CHECK(pin == a.pin);
	}
	CHECK(!store.TakePinTry(pin, no_tries) && no_tries);
	// Used up: the next opening makes a new one
	const HostStore::Pin c = store.OpenPin(300, &opened);
	CHECK(opened && c.tries == HostStore::kPinTries);
	store.ClearPin();
	HostStore::Pin none;
	CHECK(!store.LoadPin(none));
	// One that ran out counts as none
	store.OpenPin(-1, &opened);
	CHECK(!store.TakePinTry(pin, no_tries) && !no_tries);

	// Paired apps: added, the same app again replaces itself, removed by number or by name
	CHECK(store.LoadApps().isEmpty());
	HostStore::App deck = MakeApp(QStringLiteral("Steam Deck"));
	const HostStore::App mac = MakeApp(QStringLiteral("MacBook"));
	const HostStore::App pc = MakeApp(QStringLiteral("Living room PC"));
	CHECK(store.AddApp(deck) && store.AddApp(mac) && store.AddApp(pc));
	QList<HostStore::App> apps = store.LoadApps();
	CHECK(apps.size() == 3 && apps[0].name == QStringLiteral("Steam Deck") && apps[0].key == deck.key);
	coplay::RandomBytes(deck.key.data(), deck.key.size());
	CHECK(store.AddApp(deck));
	apps = store.LoadApps();
	CHECK(apps.size() == 3 && apps.last().id == deck.id && apps.last().key == deck.key);
	CHECK(store.RemoveApps(QStringLiteral("macbook")) == 1);
	CHECK(store.RemoveApps(QStringLiteral("1")) == 1);
	apps = store.LoadApps();
	CHECK(apps.size() == 1 && apps[0].id == deck.id);
	CHECK(store.RemoveApps(QStringLiteral("nobody")) == 0);
	store.Seen(deck.id);
	CHECK(store.LoadApps()[0].last_seen.isValid());

	// Nobody else may read the keys
	const QFileInfo apps_file(store.Dir() + QStringLiteral("/apps.json"));
	CHECK(apps_file.exists());
	CHECK(!(apps_file.permissions() & (QFileDevice::ReadOther | QFileDevice::ReadGroup)));

	// The process id of the running service; a gone one counts as none
	CHECK(store.RunningPid() == 0);
	store.WritePid();
	CHECK(store.RunningPid() == QCoreApplication::applicationPid());
	store.ClearPid();
	CHECK(store.RunningPid() == 0);

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
