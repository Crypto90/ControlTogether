// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "hoststore.h"

#include <coplay/crypto.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <unistd.h>
#endif

namespace {

/** One writer at a time across the service and the commands. */
class StoreLock
{
	public:
		explicit StoreLock(const QString &dir) : lock(dir + QStringLiteral("/.lock"))
		{
			lock.setStaleLockTime(10000);
			lock.tryLock(3000);
		}

	private:
		QLockFile lock;
};

QString KeyText(const coplay::Key &key)
{
	return QString::fromStdString(coplay::Base64UrlEncode(key.data(), key.size()));
}

bool KeyFromText(const QString &text, coplay::Key &key)
{
	std::vector<uint8_t> bytes;
	if(!coplay::Base64UrlDecode(text.toStdString(), bytes) || bytes.size() != key.size())
		return false;
	std::copy(bytes.begin(), bytes.end(), key.begin());
	return true;
}

QString IdText(const coplay::GameComputerId &id)
{
	return QString::fromStdString(coplay::GameComputerIdToString(id));
}

bool IdFromText(const QString &text, coplay::GameComputerId &id)
{
	return coplay::GameComputerIdFromString(text.toStdString(), id);
}

QJsonObject ReadObject(const QString &path)
{
	QFile f(path);
	if(!f.open(QIODevice::ReadOnly))
		return QJsonObject();
	return QJsonDocument::fromJson(f.readAll()).object();
}

QJsonArray ReadArray(const QString &path)
{
	QFile f(path);
	if(!f.open(QIODevice::ReadOnly))
		return QJsonArray();
	return QJsonDocument::fromJson(f.readAll()).array();
}

} // namespace

QString HostStore::DefaultDir()
{
	const QString own = qEnvironmentVariable("PSRPT_HOST_DIR");
	if(!own.isEmpty())
		return own;
#if defined(_WIN32)
	QString base = qEnvironmentVariable("APPDATA");
	if(base.isEmpty())
		base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
#elif defined(__APPLE__)
	const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
#else
	const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
#endif
	// Its name before 0.9.0: the id, the settings and the paired apps of game computers of then are there
	return QDir(base).filePath(QStringLiteral("psrpt-host"));
}

HostStore::HostStore(const QString &dir) : dir(dir)
{
	QDir().mkpath(dir);
	// Its keys are nobody else's business
	QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

QString HostStore::PathOf(const char *name) const
{
	return QDir(dir).filePath(QString::fromLatin1(name));
}

bool HostStore::WriteJson(const char *name, const QByteArray &json) const
{
	QSaveFile f(PathOf(name));
	if(!f.open(QIODevice::WriteOnly))
		return false;
	f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	f.write(json);
	return f.commit();
}

HostStore::Settings HostStore::LoadSettings() const
{
	StoreLock lock(dir);
	const QJsonObject o = ReadObject(PathOf("host.json"));
	Settings s;
	if(!IdFromText(o.value(QStringLiteral("id")).toString(), s.id))
	{
		// The first start: an id of its own, kept for good (the apps know it by that)
		s.id = coplay::RandomGameComputerId();
	}
	s.name = o.value(QStringLiteral("name")).toString();
	s.kind = o.value(QStringLiteral("kind")).toString();
	const int port = o.value(QStringLiteral("port")).toInt(coplay::kGameComputerPort);
	s.port = port > 0 && port < 65536 ? static_cast<quint16>(port) : coplay::kGameComputerPort;
	s.portal_token = o.value(QStringLiteral("portal_token")).toString();
	s.height = std::clamp(o.value(QStringLiteral("height")).toInt(1080), 360, 2160);
	s.fps = std::clamp(o.value(QStringLiteral("fps")).toInt(60), 15, 120);
	s.updates = o.value(QStringLiteral("updates")).toBool(true);
	s.pair_anywhere = o.value(QStringLiteral("pair_anywhere")).toBool(false);
	if(!o.contains(QStringLiteral("id")))
	{
		QJsonObject n = o;
		n[QStringLiteral("id")] = IdText(s.id);
		WriteJson("host.json", QJsonDocument(n).toJson());
	}
	return s;
}

bool HostStore::SaveSettings(const Settings &s) const
{
	StoreLock lock(dir);
	QJsonObject o;
	o[QStringLiteral("id")] = IdText(s.id);
	if(!s.name.isEmpty())
		o[QStringLiteral("name")] = s.name;
	if(!s.kind.isEmpty())
		o[QStringLiteral("kind")] = s.kind;
	if(s.port != coplay::kGameComputerPort)
		o[QStringLiteral("port")] = s.port;
	if(!s.portal_token.isEmpty())
		o[QStringLiteral("portal_token")] = s.portal_token;
	if(s.height != 1080)
		o[QStringLiteral("height")] = s.height;
	if(s.fps != 60)
		o[QStringLiteral("fps")] = s.fps;
	if(!s.updates)
		o[QStringLiteral("updates")] = false;
	if(s.pair_anywhere)
		o[QStringLiteral("pair_anywhere")] = true;
	return WriteJson("host.json", QJsonDocument(o).toJson());
}

QList<HostStore::App> HostStore::LoadApps() const
{
	QList<App> apps;
	for(const QJsonValue &v : ReadArray(PathOf("apps.json")))
	{
		const QJsonObject o = v.toObject();
		App a;
		if(!IdFromText(o.value(QStringLiteral("id")).toString(), a.id)
			|| !KeyFromText(o.value(QStringLiteral("key")).toString(), a.key))
			continue;
		a.name = o.value(QStringLiteral("name")).toString();
		a.paired = QDateTime::fromString(o.value(QStringLiteral("paired")).toString(), Qt::ISODate);
		a.last_seen = QDateTime::fromString(o.value(QStringLiteral("last_seen")).toString(), Qt::ISODate);
		apps.append(a);
	}
	return apps;
}

bool HostStore::SaveApps(const QList<App> &apps) const
{
	QJsonArray list;
	for(const App &a : apps)
	{
		QJsonObject o;
		o[QStringLiteral("id")] = IdText(a.id);
		o[QStringLiteral("name")] = a.name;
		o[QStringLiteral("key")] = KeyText(a.key);
		if(a.paired.isValid())
			o[QStringLiteral("paired")] = a.paired.toUTC().toString(Qt::ISODate);
		if(a.last_seen.isValid())
			o[QStringLiteral("last_seen")] = a.last_seen.toUTC().toString(Qt::ISODate);
		list.append(o);
	}
	return WriteJson("apps.json", QJsonDocument(list).toJson());
}

bool HostStore::AddApp(const App &app) const
{
	StoreLock lock(dir);
	QList<App> apps = LoadApps();
	apps.erase(std::remove_if(apps.begin(), apps.end(), [&](const App &a) { return a.id == app.id; }), apps.end());
	apps.append(app);
	return SaveApps(apps);
}

int HostStore::RemoveApps(const QString &which) const
{
	StoreLock lock(dir);
	QList<App> apps = LoadApps();
	bool number = false;
	const int index = which.toInt(&number);
	const int before = apps.size();
	if(number && index >= 1 && index <= apps.size())
		apps.removeAt(index - 1);
	else
	{
		apps.erase(std::remove_if(apps.begin(), apps.end(), [&](const App &a) {
			return a.name.compare(which, Qt::CaseInsensitive) == 0 || IdText(a.id) == which;
		}), apps.end());
	}
	const int gone = before - apps.size();
	if(gone > 0)
		SaveApps(apps);
	return gone;
}

void HostStore::Seen(const coplay::GameComputerId &id) const
{
	StoreLock lock(dir);
	QList<App> apps = LoadApps();
	for(App &a : apps)
	{
		if(a.id == id)
		{
			a.last_seen = QDateTime::currentDateTimeUtc();
			SaveApps(apps);
			return;
		}
	}
}

QDateTime HostStore::AppsChanged() const
{
	return QFileInfo(PathOf("apps.json")).lastModified();
}

/** A day, in seconds: how long a try counts, and a PIN. */
constexpr qint64 kDay = 24 * 3600;

qint64 HostStore::Pin::Wait(qint64 now) const
{
	// Longer after each PIN's worth of tries
	static constexpr qint64 kWaits[] = { 60, 5 * 60, 30 * 60, 60 * 60 };
	const int n = taken.size();
	qint64 until = untried.size() >= kPinsUntried ? untried.last() + 60 * 60 : 0;
	if(n >= kPinTries)
		until = qMax(until, taken.last() + kWaits[qMin(n / kPinTries, 4) - 1]);
	// And the day's: until there is room for another PIN's
	const int over = n + kPinTries - kPinTriesDay;
	if(over > 0)
		until = qMax(until, taken.at(over - 1) + kDay);
	return qMax<qint64>(0, until - now);
}

bool HostStore::LoadPin(Pin &pin) const
{
	const QJsonObject o = ReadObject(PathOf("pin.json"));
	pin.pin = o.value(QStringLiteral("pin")).toString();
	pin.expires = static_cast<qint64>(o.value(QStringLiteral("expires")).toDouble());
	pin.tries = o.value(QStringLiteral("tries")).toInt();
	pin.by.clear();
	const QJsonObject by = o.value(QStringLiteral("by")).toObject();
	for(auto it = by.begin(); it != by.end(); ++it)
		pin.by[it.key()] = it.value().toInt();
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	auto last_day = [&](const QString &name) {
		QList<qint64> times;
		for(const QJsonValue &v : o.value(name).toArray())
		{
			// Not one from later than now: the clock was set back, and it would count for good
			const qint64 t = static_cast<qint64>(v.toDouble());
			if(t > now - kDay && t <= now + 60)
				times.append(t);
		}
		return times;
	};
	pin.taken = last_day(QStringLiteral("taken"));
	pin.untried = last_day(QStringLiteral("untried"));
	if(coplay::ValidGameComputerPin(pin.pin.toStdString()))
		return true;
	pin.pin.clear();
	return false;
}

static QByteArray PinJson(const HostStore::Pin &pin)
{
	QJsonObject o;
	o[QStringLiteral("pin")] = pin.pin;
	o[QStringLiteral("expires")] = static_cast<double>(pin.expires);
	o[QStringLiteral("tries")] = pin.tries;
	if(!pin.by.isEmpty())
	{
		QJsonObject by;
		for(auto it = pin.by.begin(); it != pin.by.end(); ++it)
			by[it.key()] = it.value();
		o[QStringLiteral("by")] = by;
	}
	auto times = [&](const QString &name, const QList<qint64> &list) {
		QJsonArray a;
		for(const qint64 t : list)
			a.append(static_cast<double>(t));
		if(!a.isEmpty())
			o[name] = a;
	};
	times(QStringLiteral("taken"), pin.taken);
	times(QStringLiteral("untried"), pin.untried);
	return QJsonDocument(o).toJson();
}

void HostStore::NewPin(Pin &pin, int seconds, int tries) const
{
	pin.pin = QString::fromStdString(coplay::RandomGameComputerPin());
	pin.expires = QDateTime::currentSecsSinceEpoch() + seconds;
	pin.tries = tries;
	pin.by.clear();
	if(!WriteJson("pin.json", PinJson(pin)))
		pin.pin.clear();
}

HostStore::Pin HostStore::OpenPin(int seconds, bool *opened) const
{
	if(opened)
		*opened = false;
	Pin pin;
	auto stays = [&]() {
		LoadPin(pin);
		const qint64 now = QDateTime::currentSecsSinceEpoch();
		return pin.Valid(now) || pin.Wait(now) > 0;
	};
	// Looked at without the lock first: an app that asks again costs no write
	if(stays())
		return pin;
	StoreLock lock(dir);
	if(stays())
		return pin;
	pin.untried.append(QDateTime::currentSecsSinceEpoch());
	NewPin(pin, seconds, kPinTries);
	if(opened)
		*opened = !pin.pin.isEmpty();
	return pin;
}

HostStore::Pin HostStore::OpenPinHere(int seconds, int *wrong) const
{
	StoreLock lock(dir);
	Pin pin;
	LoadPin(pin);
	if(wrong)
		*wrong = pin.taken.size();
	// One that is up and was not tried yet stays: it may be on the screen, for an app that asked
	const bool stays = pin.Valid(QDateTime::currentSecsSinceEpoch()) && pin.by.isEmpty();
	pin.taken.clear();
	pin.untried.clear();
	if(!stays)
		NewPin(pin, seconds, kPinTriesHere);
	else
	{
		pin.tries = kPinTriesHere;
		WriteJson("pin.json", PinJson(pin));
	}
	return pin;
}

bool HostStore::HasPinTry(const QString &who, Pin &pin, bool &no_tries) const
{
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	const bool up = LoadPin(pin) && now < pin.expires;
	if(up && pin.tries > 0 && pin.by.value(who) < kPinTries)
		return true;
	no_tries = up || pin.Wait(now) > 0;
	return false;
}

bool HostStore::TakePinTry(const QString &who, QString &out, bool &no_tries, Pin *now_up) const
{
	Pin pin;
	no_tries = false;
	// Looked at without the lock first: a try there is none for costs no write
	if(!HasPinTry(who, pin, no_tries))
		return false;
	StoreLock lock(dir);
	if(!HasPinTry(who, pin, no_tries))
		return false;
	pin.tries--;
	if(pin.by.isEmpty() && !pin.untried.isEmpty())
		pin.untried.removeLast();
	pin.by[who]++;
	pin.taken.append(QDateTime::currentSecsSinceEpoch());
	// One that cannot be counted is none
	if(!WriteJson("pin.json", PinJson(pin)))
		return false;
	out = pin.pin;
	if(now_up)
		*now_up = pin;
	return true;
}

void HostStore::ClearPin() const
{
	StoreLock lock(dir);
	QFile::remove(PathOf("pin.json"));
}

qint64 HostStore::RunningPid() const
{
	QFile f(PathOf("host.pid"));
	if(!f.open(QIODevice::ReadOnly))
		return 0;
	const qint64 pid = f.readAll().trimmed().toLongLong();
	if(pid <= 0)
		return 0;
#ifdef _WIN32
	HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
	if(!h)
		return 0;
	const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
	CloseHandle(h);
	return alive ? pid : 0;
#else
	return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM ? pid : 0;
#endif
}

void HostStore::WritePid() const
{
	QSaveFile f(PathOf("host.pid"));
	if(f.open(QIODevice::WriteOnly))
	{
		f.write(QByteArray::number(QCoreApplication::applicationPid()));
		f.commit();
	}
}

void HostStore::ClearPid() const
{
	QFile::remove(PathOf("host.pid"));
}
