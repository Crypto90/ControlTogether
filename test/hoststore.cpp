// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What controltogether-host keeps (gui/host/hoststore.cpp, docs/game-computer.md): its id stays, a PIN
// has its tries and runs out, after them the next one waits (not for who sits at the computer),
// `controltogether-host pair` and the service share one PIN, paired apps are
// added, replaced and removed by number or name, and the files are the user's alone.
//
//   build/gui/hoststore-test

#include "hoststore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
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

static qint64 Now()
{
	return QDateTime::currentSecsSinceEpoch();
}

/** Lets time go by for the PIN: everything in pin.json happened `seconds` earlier. */
static void TimeGoesBy(const HostStore &store, qint64 seconds)
{
	QFile f(store.Dir() + QStringLiteral("/pin.json"));
	CHECK(f.open(QIODevice::ReadOnly));
	QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	f.close();
	o[QStringLiteral("expires")] = o[QStringLiteral("expires")].toDouble() - static_cast<double>(seconds);
	for(const QString &name : { QStringLiteral("taken"), QStringLiteral("untried") })
	{
		QJsonArray times;
		for(const QJsonValue &t : o[name].toArray())
			times.append(t.toDouble() - static_cast<double>(seconds));
		o[name] = times;
	}
	CHECK(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
	f.write(QJsonDocument(o).toJson());
}

/** Takes tries of the PIN that is up until there are none; how many there were. */
static int UseUp(const HostStore &store, const QString &who)
{
	QString pin;
	bool no_tries = false;
	int n = 0;
	while(n < 100 && store.TakePinTry(who, pin, no_tries))
		n++;
	return n;
}

static void TestPins(const HostStore &store)
{
	const QString app = QStringLiteral("192.168.1.20");
	// No PIN up: no try to take
	QString pin;
	bool no_tries = false;
	CHECK(!store.TakePinTry(app, pin, no_tries) && !no_tries);
	// One opened is the same until it is used up or runs out (the service and `controltogether-host pair` share it)
	bool opened = false;
	const HostStore::Pin a = store.OpenPin(300, &opened);
	CHECK(opened && coplay::ValidGameComputerPin(a.pin.toStdString()) && a.tries == HostStore::kPinTries);
	const HostStore::Pin b = store.OpenPin(300, &opened);
	CHECK(!opened && b.pin == a.pin);
	int wrong = -1;
	CHECK(store.OpenPinHere(300, &wrong).pin == a.pin && wrong == 0);
	store.ClearPin();
	HostStore::Pin none;
	CHECK(!store.LoadPin(none));
	// One that ran out counts as none, and the next opens at once
	store.OpenPin(-1, &opened);
	CHECK(!store.TakePinTry(app, pin, no_tries) && !no_tries);
	const HostStore::Pin c = store.OpenPin(300, &opened);
	CHECK(opened && c.Valid(Now()));

	// Its tries, however many ask: then no new one for a minute, whatever is asked
	for(int i = 0; i < HostStore::kPinTries; i++)
	{
		HostStore::Pin now_up;
		CHECK(store.TakePinTry(app, pin, no_tries, &now_up));
		CHECK(pin == c.pin && now_up.tries == HostStore::kPinTries - 1 - i);
	}
	const QFileInfo file(store.Dir() + QStringLiteral("/pin.json"));
	const QDateTime written = file.lastModified();
	for(int i = 0; i < 100; i++)
	{
		const HostStore::Pin d = store.OpenPin(300, &opened);
		CHECK(!opened && !d.Valid(Now()) && d.Wait(Now()) > 50 && d.Wait(Now()) <= 60);
		no_tries = false;
		CHECK(!store.TakePinTry(app, pin, no_tries) && no_tries);
	}
	// ... which writes nothing
	CHECK(QFileInfo(file.filePath()).lastModified() == written);

	// The waits get longer, and a day has its number of tries over all PINs
	const qint64 waits[] = { 60, 5 * 60, 30 * 60, 60 * 60, 60 * 60 };
	int tries = HostStore::kPinTries;
	qint64 spent = 0;
	for(const qint64 wait : waits)
	{
		TimeGoesBy(store, wait - 10);
		CHECK(!store.OpenPin(300, &opened).Valid(Now()) && !opened);
		TimeGoesBy(store, 11);
		spent += wait + 1;
		CHECK(store.OpenPin(300, &opened).Valid(Now()) && opened);
		tries += UseUp(store, app);
	}
	CHECK(tries == HostStore::kPinTriesDay);
	TimeGoesBy(store, 3 * 3600);
	CHECK(!store.OpenPin(300, &opened).Valid(Now()));
	CHECK(store.OpenPin(300, &opened).Wait(Now()) > 24 * 3600 - 3 * 3600 - spent - 60);
	TimeGoesBy(store, 24 * 3600 - 3 * 3600 - spent + 5);
	CHECK(store.OpenPin(300, &opened).Valid(Now()) && opened);
	CHECK(UseUp(store, app) == HostStore::kPinTries);
	CHECK(!store.OpenPin(300, &opened).Valid(Now()));

	// PINs that run out with a try left do not get around it
	store.ClearPin();
	tries = 0;
	for(int minutes = 0; minutes < 23 * 60; minutes++)
	{
		if(store.OpenPin(300, &opened).Valid(Now()))
		{
			for(int i = 0; i < HostStore::kPinTries - 1; i++)
				tries += store.TakePinTry(app, pin, no_tries) ? 1 : 0;
			TimeGoesBy(store, 300);
			minutes += 4;
		}
		else
			TimeGoesBy(store, 60);
	}
	CHECK(tries >= HostStore::kPinTries && tries <= HostStore::kPinTriesDay);

	// Nor does the screen show PINs for good that nobody types: a few, then one an hour
	store.ClearPin();
	int shown = 0;
	for(int minutes = 0; minutes < 12 * 60; minutes += 5)
	{
		store.OpenPin(300, &opened);
		shown += opened ? 1 : 0;
		TimeGoesBy(store, 301);
	}
	CHECK(shown > HostStore::kPinsUntried + 9 && shown <= HostStore::kPinsUntried + 12);
	no_tries = false;
	CHECK(!store.OpenPin(300, &opened).Valid(Now()));
	CHECK(!store.TakePinTry(app, pin, no_tries) && no_tries);
	CHECK(store.OpenPinHere(300, &wrong).Valid(Now()) && wrong == 0);
	store.ClearPin();
	CHECK(store.OpenPin(300, &opened).Valid(Now()) && UseUp(store, app) == HostStore::kPinTries);

	// Who sits at the computer never waits: a new PIN at once, and the wrong tries are forgotten
	CHECK(!store.OpenPin(300, &opened).Valid(Now()));
	const HostStore::Pin here = store.OpenPinHere(300, &wrong);
	CHECK(here.Valid(Now()) && wrong >= HostStore::kPinTries);
	CHECK(store.OpenPin(300, &opened).pin == here.pin && !opened);
	// ... and a stranger who uses up their tries of it leaves the owner's app its own
	const QString stranger = QStringLiteral("192.168.1.66");
	CHECK(UseUp(store, stranger) == HostStore::kPinTries);
	no_tries = false;
	CHECK(!store.TakePinTry(stranger, pin, no_tries) && no_tries);
	CHECK(store.TakePinTry(app, pin, no_tries) && pin == here.pin);
	// A pairing (ClearPin) starts it anew as well
	store.ClearPin();
	CHECK(store.OpenPin(300, &opened).Valid(Now()) && opened);
	// Many strangers use it up all the same: again at once for who sits there, with another PIN
	const HostStore::Pin first = store.OpenPinHere(300);
	int all = 0;
	for(int i = 0; i < 20; i++)
		all += UseUp(store, QStringLiteral("10.0.0.%1").arg(i));
	CHECK(all == HostStore::kPinTriesHere);
	CHECK(!store.OpenPin(300, &opened).Valid(Now()));
	const HostStore::Pin second = store.OpenPinHere(300, &wrong);
	CHECK(second.Valid(Now()) && second.pin != first.pin && wrong == HostStore::kPinTriesHere);

	// The clock set back: tries from later than now do not count for good
	CHECK(UseUp(store, app) == HostStore::kPinTries);
	TimeGoesBy(store, -7200);
	HostStore::Pin later;
	CHECK(store.LoadPin(later) && later.taken.isEmpty() && later.Wait(Now()) == 0);
	store.ClearPin();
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

	// Where apps may pair from stays as it was set
	CHECK(!read.pair_anywhere);
	set.pair_anywhere = true;
	CHECK(store.SaveSettings(set) && store.LoadSettings().pair_anywhere);

	TestPins(store);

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
