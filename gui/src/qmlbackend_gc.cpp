// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Game computers in the app (docs/game-computer.md): they stand among the consoles, are
// paired with the PIN they show, and played on like a console (streamsession_gc.cpp).

#include "qmlbackend.h"
#include "appupdate.h"
#include "discoverymanager.h"
#include "gamecomputersetup.h"
#include "gcdesktop.h"
#include "pcsource.h"
#include "qmlmainwindow.h"
#include "settings.h"
#include "streamsession.h"

#include <coplay/crypto.h>
#include <coplay/gamecomputer.h>

#include <QCoreApplication>
#include <QPointer>
#include <QSet>
#include <QSysInfo>

#include <algorithm>
#include <thread>

namespace {

QVariantMap FindById(const QVariantList &list, const QString &id)
{
	for(const QVariant &v : list)
	{
		const QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("id")).toString() == id)
			return m;
	}
	return QVariantMap();
}

QVariantMap FindById(const QList<QVariantMap> &list, const QString &id)
{
	for(const QVariantMap &m : list)
	{
		if(m.value(QStringLiteral("id")).toString() == id)
			return m;
	}
	return QVariantMap();
}

bool ResolveOne(const QString &address, quint16 port, coplay::Address &out)
{
	std::vector<coplay::Address> resolved;
	if(!coplay::Resolve(address.toStdString(), port, resolved, nullptr) || resolved.empty())
		return false;
	auto v4 = std::find_if(resolved.begin(), resolved.end(), [](const coplay::Address &a) { return !a.IsIPv6(); });
	out = v4 != resolved.end() ? *v4 : resolved.front();
	return true;
}

/** A game computer that does not answer when it is to pair, as the phones say it too (mobile/core/src/ctgc.cpp). */
QString SilentText(const QString &name, const coplay::Address &to)
{
	const QString text = QmlBackend::tr("%1 does not answer. Is controltogether-host running there?").arg(name);
	if(!to.IsValid() || coplay::IsHomeAddress(to))
		return text;
	return text + QLatin1Char(' ')
		+ QmlBackend::tr("From another network it pairs only where that is allowed: controltogether-host set pairing anywhere.");
}

/** One whose next PIN waits after too many tries that went wrong, as the phones say it too. */
QString WaitText(const QString &name, uint32_t seconds)
{
	return QmlBackend::tr("Too many tries to pair with %1 went wrong. It shows a new PIN in %2. On the computer itself you get one at once: Show a PIN in its app under Settings › Game computer, or controltogether-host pair.")
		.arg(name, QString::fromStdString(coplay::GcWaitText(seconds)));
}

QVariantMap TargetMap(const coplay::GameComputerTarget &t)
{
	QVariantMap m;
	m[QStringLiteral("kind")] = QString::fromStdString(t.kind);
	// As text: QML's numbers cannot hold every 64-bit handle
	m[QStringLiteral("handle")] = QString::number(t.handle);
	m[QStringLiteral("title")] = QString::fromStdString(t.title);
	m[QStringLiteral("app")] = QString::fromStdString(t.app);
	m[QStringLiteral("pid")] = t.pid;
	m[QStringLiteral("width")] = t.width;
	m[QStringLiteral("height")] = t.height;
	m[QStringLiteral("game")] = t.game;
	m[QStringLiteral("xbox")] = t.xbox;
	if(!t.token.empty())
		m[QStringLiteral("token")] = QString::fromStdString(t.token);
	return m;
}

} // namespace

QVariantList QmlBackend::gameComputerHosts() const
{
	QVariantList out;
	const QList<QVariantMap> found = discovery_manager.GetGameComputers();
	const QVariantList stored = settings->GetGameComputers();
	QSet<QString> listed;
	auto entry = [&](const QString &id, const QVariantMap &f, const QVariantMap &s) {
		QVariantMap m;
		const bool discovered = !f.isEmpty();
		const bool paired = !s.value(QStringLiteral("key")).toString().isEmpty();
		m[QStringLiteral("gameComputer")] = true;
		m[QStringLiteral("gcId")] = id;
		QString name = (discovered ? f.value(QStringLiteral("name")) : s.value(QStringLiteral("name"))).toString();
		const QString kind = (discovered ? f.value(QStringLiteral("kind")) : s.value(QStringLiteral("kind"))).toString();
		// SteamOS names every computer "steamdeck", a Steam Machine too; game computers say what they
		// are themselves since 0.9.7, older ones by their kind where they know it
		if(name == QLatin1String("steamdeck") && kind == QLatin1String("steammachine"))
			name = QStringLiteral("Steam Machine");
		m[QStringLiteral("name")] = name;
		m[QStringLiteral("kind")] = kind;
		m[QStringLiteral("system")] = discovered ? f.value(QStringLiteral("system")) : s.value(QStringLiteral("system"));
		m[QStringLiteral("address")] = discovered ? f.value(QStringLiteral("address")) : s.value(QStringLiteral("address"));
		m[QStringLiteral("discovered")] = discovered;
		m[QStringLiteral("manual")] = s.value(QStringLiteral("manual")).toBool() || !f.value(QStringLiteral("asked")).toString().isEmpty();
		// "Registered" is what a console's card and the Host page ask: here, paired
		m[QStringLiteral("registered")] = paired;
		m[QStringLiteral("paired")] = paired;
		const bool busy = discovered && f.value(QStringLiteral("busy")).toBool();
		// Not found, but it said which adapters wake it: asleep, as far as the app can tell, and
		// Play wakes it first ("standby", as a console in rest mode)
		const QStringList wake = (discovered ? f : s).value(QStringLiteral("wake")).toStringList();
		m[QStringLiteral("wake")] = wake;
		const bool asleep = !discovered && paired && !wake.isEmpty();
		m[QStringLiteral("state")] = discovered ? (busy ? QStringLiteral("busy") : QStringLiteral("ready"))
			: asleep ? QStringLiteral("standby") : QStringLiteral("unknown");
		m[QStringLiteral("busyWith")] = f.value(QStringLiteral("busyWith"));
		m[QStringLiteral("app")] = f.value(QStringLiteral("game"));
		m[QStringLiteral("version")] = f.value(QStringLiteral("version"));
		// Older than this app: its card offers Update where it updates itself, and says how where not
		m[QStringLiteral("outdated")] = discovered && appupdate::NewerVersion(QCoreApplication::applicationVersion().toStdString(),
			f.value(QStringLiteral("version")).toString().toStdString());
		m[QStringLiteral("updates")] = discovered && f.value(QStringLiteral("updates")).toBool();
		m[QStringLiteral("target")] = s.value(QStringLiteral("target")).toMap();
		m[QStringLiteral("display")] = true;
		m[QStringLiteral("ps5")] = false;
		m[QStringLiteral("duid")] = QString();
		m[QStringLiteral("mac")] = QString();
		m[QStringLiteral("titleId")] = QString();
		return m;
	};
	for(const QVariantMap &f : found)
	{
		// An app open on a computer that is no game computer (0.8.1): openApps(), not a card of its own
		if(f.value(QStringLiteral("openApp")).toBool())
			continue;
		const QString id = f.value(QStringLiteral("id")).toString();
		listed.insert(id);
		out.append(entry(id, f, FindById(stored, id)));
	}
	// Paired, or added by hand, but not found right now: shown as not reachable, like a console that is off
	for(const QVariant &v : stored)
	{
		const QVariantMap s = v.toMap();
		const QString id = s.value(QStringLiteral("id")).toString();
		if(listed.contains(id))
			continue;
		if(s.value(QStringLiteral("key")).toString().isEmpty() && !s.value(QStringLiteral("manual")).toBool())
			continue;
		out.append(entry(id, QVariantMap(), s));
	}
	return out;
}

QVariantList QmlBackend::openApps() const
{
	QVariantList out;
	const QString own = GameComputerSetup::OpenAppId();
	for(const QVariantMap &f : discovery_manager.GetGameComputers())
	{
		// Not this app itself, answering on this computer
		if(!f.value(QStringLiteral("openApp")).toBool() || f.value(QStringLiteral("id")).toString() == own)
			continue;
		QVariantMap m;
		for(const char *key : { "id", "name", "kind", "system", "address", "version" })
			m[QString::fromLatin1(key)] = f.value(QString::fromLatin1(key));
		out.append(m);
	}
	return out;
}

bool QmlBackend::isGameComputerAddress(const QString &address) const
{
	for(const QVariantMap &f : discovery_manager.GetGameComputers())
	{
		if(f.value(QStringLiteral("openApp")).toBool())
			continue;
		if(f.value(QStringLiteral("address")).toString() == address || f.value(QStringLiteral("asked")).toString() == address)
			return true;
	}
	return false;
}

QString QmlBackend::gameComputerAt(int index) const
{
	const QVariantList all = hosts();
	if(index < 0 || index >= all.size())
		return QString();
	const QVariantMap m = all.at(index).toMap();
	return m.value(QStringLiteral("gameComputer")).toBool() ? m.value(QStringLiteral("gcId")).toString() : QString();
}

QVariantMap QmlBackend::gameComputerEntry(const QString &id) const
{
	for(const QVariant &v : gameComputerHosts())
	{
		const QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("gcId")).toString() == id)
			return m;
	}
	return QVariantMap();
}

QString QmlBackend::gameComputerAppName() const
{
	// How the game computer names this app: the player and the computer ("Alex on MacBook")
	QString computer = QSysInfo::machineHostName();
	if(computer.endsWith(QLatin1String(".local")))
		computer.chop(6);
	const QString player = settings->GetCoPlayName().trimmed();
	if(player.isEmpty())
		return computer.isEmpty() ? QStringLiteral("ControlTogether") : computer;
	return computer.isEmpty() ? player : tr("%1 on %2").arg(player, computer).left(static_cast<int>(coplay::kMaxNameLength));
}

void QmlBackend::pairGameComputer(const QString &id)
{
	const QVariantMap e = gameComputerEntry(id);
	if(e.isEmpty())
		return;
	const QString name = e.value(QStringLiteral("name")).toString();
	const QString address = e.value(QStringLiteral("address")).toString();
	const QVariantMap f = FindById(discovery_manager.GetGameComputers(), id);
	const quint16 port = static_cast<quint16>(f.value(QStringLiteral("port"), coplay::kGameComputerPort).toUInt());
	coplay::GameComputerId app_id{};
	coplay::GameComputerIdFromString(settings->GetGameComputerAppId().toStdString(), app_id);
	const std::string app_name = gameComputerAppName().toStdString();
	QPointer<QmlBackend> self(this);
	std::thread([self, id, name, address, port, app_id, app_name]() {
		coplay::Address to;
		coplay::GcPinAsk ask;
		if(ResolveOne(address, port, to))
			ask = coplay::AskGameComputerForPin(to, app_id, app_name, 3000);
		QMetaObject::invokeMethod(self, [self, id, name, ask, to]() {
			if(!self)
				return;
			if(!ask.answered)
				emit self->gameComputerPairFailed(id, SilentText(name, to));
			else if(ask.wait_seconds > 0)
				emit self->gameComputerPairFailed(id, WaitText(name, ask.wait_seconds));
			else
				emit self->gameComputerPinShown(id, name, ask.shown, static_cast<int>(ask.seconds_left));
		}, Qt::QueuedConnection);
	}).detach();
}

void QmlBackend::submitGameComputerPin(const QString &id, const QString &pin_text)
{
	const QVariantMap e = gameComputerEntry(id);
	if(e.isEmpty())
		return;
	QString pin = pin_text;
	pin.remove(QLatin1Char(' '));
	const QString name = e.value(QStringLiteral("name")).toString();
	if(!coplay::ValidGameComputerPin(pin.toStdString()))
	{
		emit gameComputerPairFailed(id, tr("The PIN has 8 digits."));
		return;
	}
	const QVariantMap f = FindById(discovery_manager.GetGameComputers(), id);
	const quint16 port = static_cast<quint16>(f.value(QStringLiteral("port"), coplay::kGameComputerPort).toUInt());
	// Where it is reached from now on: the name it was added by, else where it answered
	const QString asked = f.value(QStringLiteral("asked")).toString();
	const QString address = !asked.isEmpty() ? asked : e.value(QStringLiteral("address")).toString();
	coplay::GameComputerId app_id{}, host_id{};
	coplay::GameComputerIdFromString(settings->GetGameComputerAppId().toStdString(), app_id);
	coplay::GameComputerIdFromString(id.toStdString(), host_id);
	const std::string app_name = gameComputerAppName().toStdString();
	const bool manual = e.value(QStringLiteral("manual")).toBool();
	QPointer<QmlBackend> self(this);
	std::thread([self, id, name, address, port, app_id, host_id, app_name, pin, manual]() {
		coplay::Address to;
		coplay::GcPairOutcome outcome;
		outcome.result = coplay::GcPairResult::NoAnswer;
		if(ResolveOne(address, port, to))
			outcome = coplay::PairWithGameComputer(to, app_id, app_name, host_id, pin.toStdString(), 6000);
		QMetaObject::invokeMethod(self, [self, id, name, address, port, outcome, manual, to]() {
			if(!self)
				return;
			switch(outcome.result)
			{
				case coplay::GcPairResult::Paired:
				{
					QVariantList stored = self->settings->GetGameComputers();
					QVariantMap m = FindById(stored, id);
					for(int i = stored.size() - 1; i >= 0; i--)
					{
						if(stored.at(i).toMap().value(QStringLiteral("id")).toString() == id)
							stored.removeAt(i);
					}
					m[QStringLiteral("id")] = id;
					m[QStringLiteral("name")] = outcome.name.empty() ? name : QString::fromStdString(outcome.name);
					m[QStringLiteral("kind")] = QString::fromStdString(outcome.kind);
					m[QStringLiteral("key")] = QString::fromStdString(coplay::Base64UrlEncode(outcome.key.data(), outcome.key.size()));
					m[QStringLiteral("address")] = address;
					m[QStringLiteral("port")] = port;
					m[QStringLiteral("manual")] = manual;
					stored.append(m);
					self->settings->SetGameComputers(stored);
					emit self->gameComputerPaired(id, m.value(QStringLiteral("name")).toString());
					return;
				}
				case coplay::GcPairResult::WrongPin:
					emit self->gameComputerPairFailed(id, tr("That is not the PIN %1 shows. Try again.").arg(name));
					return;
				case coplay::GcPairResult::NoPin:
					emit self->gameComputerPairFailed(id, tr("The PIN ran out on %1. Ask for a new one.").arg(name));
					return;
				case coplay::GcPairResult::NoTriesLeft:
					emit self->gameComputerPairFailed(id, outcome.wait_seconds > 0 ? WaitText(name, outcome.wait_seconds)
						: tr("The PIN was typed wrong too often. Ask %1 for a new one.").arg(name));
					return;
				case coplay::GcPairResult::NoAnswer:
				case coplay::GcPairResult::Failed:
				default:
					emit self->gameComputerPairFailed(id, SilentText(name, to));
					return;
			}
		}, Qt::QueuedConnection);
	}).detach();
}

void QmlBackend::forgetGameComputer(const QString &id)
{
	const QVariantMap e = gameComputerEntry(id);
	QVariantList stored = settings->GetGameComputers();
	QString address;
	for(int i = stored.size() - 1; i >= 0; i--)
	{
		const QVariantMap m = stored.at(i).toMap();
		if(m.value(QStringLiteral("id")).toString() == id)
		{
			address = m.value(QStringLiteral("address")).toString();
			stored.removeAt(i);
		}
	}
	settings->SetGameComputers(stored);
	// Added by hand as an address: that goes too
	const QString asked = FindById(discovery_manager.GetGameComputers(), id).value(QStringLiteral("asked")).toString();
	for(const ManualHost &h : settings->GetManualHosts())
	{
		if(!h.GetHost().isEmpty() && (h.GetHost() == address || h.GetHost() == asked
			|| h.GetHost() == e.value(QStringLiteral("address")).toString()))
			settings->RemoveManualHost(h.GetID());
	}
	emit hostsChanged();
}

void QmlBackend::requestGameComputerTargets(const QString &id)
{
	const QVariantMap e = gameComputerEntry(id);
	const QVariantMap s = FindById(settings->GetGameComputers(), id);
	std::vector<uint8_t> key;
	if(e.isEmpty() || !coplay::Base64UrlDecode(s.value(QStringLiteral("key")).toString().toStdString(), key) || key.size() != coplay::kKeySize)
	{
		emit gameComputerTargets(id, QVariantList(), tr("Pair it first."));
		return;
	}
	coplay::Key pair_key{};
	std::copy(key.begin(), key.end(), pair_key.begin());
	const QString address = e.value(QStringLiteral("address")).toString();
	const QVariantMap f = FindById(discovery_manager.GetGameComputers(), id);
	const quint16 port = static_cast<quint16>(f.value(QStringLiteral("port"), s.value(QStringLiteral("port"), coplay::kGameComputerPort)).toUInt());
	coplay::GameComputerId app_id{};
	coplay::GameComputerIdFromString(settings->GetGameComputerAppId().toStdString(), app_id);
	const QString name = e.value(QStringLiteral("name")).toString();
	QPointer<QmlBackend> self(this);
	std::thread([self, id, name, address, port, app_id, pair_key]() {
		coplay::Address to;
		std::vector<coplay::GameComputerTarget> list;
		std::string error = "no answer";
		const bool ok = ResolveOne(address, port, to) && coplay::ListGameComputerTargets(to, app_id, pair_key, list, 3000, &error);
		QVariantList targets;
		for(const coplay::GameComputerTarget &t : list)
			targets.append(TargetMap(t));
		const QString why = ok ? QString()
			: error == "not paired" ? tr("%1 does not know this app any more: pair again.").arg(name)
			: tr("%1 does not answer.").arg(name);
		QMetaObject::invokeMethod(self, [self, id, targets, why]() {
			if(self)
				emit self->gameComputerTargets(id, targets, why);
		}, Qt::QueuedConnection);
	}).detach();
}

void QmlBackend::setGameComputerTarget(const QString &id, const QVariantMap &target)
{
	QVariantList stored = settings->GetGameComputers();
	for(QVariant &v : stored)
	{
		QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("id")).toString() != id)
			continue;
		if(target.value(QStringLiteral("kind")).toString().isEmpty())
			m.remove(QStringLiteral("target"));
		else
			m[QStringLiteral("target")] = target;
		v = m;
	}
	settings->SetGameComputers(stored);
}

void QmlBackend::updateGameComputer(const QString &id)
{
	const QVariantMap e = gameComputerEntry(id);
	const QVariantMap s = FindById(settings->GetGameComputers(), id);
	if(e.isEmpty())
		return;
	const QString name = e.value(QStringLiteral("name")).toString();
	std::vector<uint8_t> key;
	if(!coplay::Base64UrlDecode(s.value(QStringLiteral("key")).toString().toStdString(), key) || key.size() != coplay::kKeySize)
	{
		emit gameComputerUpdateAnswer(id, name, -1, QString());
		return;
	}
	coplay::Key pair_key{};
	std::copy(key.begin(), key.end(), pair_key.begin());
	const QString address = e.value(QStringLiteral("address")).toString();
	const QVariantMap f = FindById(discovery_manager.GetGameComputers(), id);
	const quint16 port = static_cast<quint16>(f.value(QStringLiteral("port"), s.value(QStringLiteral("port"), coplay::kGameComputerPort)).toUInt());
	coplay::GameComputerId app_id{};
	coplay::GameComputerIdFromString(settings->GetGameComputerAppId().toStdString(), app_id);
	QPointer<QmlBackend> self(this);
	std::thread([self, id, name, address, port, app_id, pair_key]() {
		coplay::Address to;
		coplay::GcUpdateAnswer answer = coplay::GcUpdateAnswer::Cannot;
		std::string text, error = "no answer";
		const bool ok = ResolveOne(address, port, to) && coplay::AskGameComputerToUpdate(to, app_id, pair_key, answer, text, 3000, &error);
		const int said = ok ? static_cast<int>(answer) : error == "not paired" ? -1 : 0;
		const QString words = QString::fromStdString(text);
		QMetaObject::invokeMethod(self, [self, id, name, said, words]() {
			if(!self)
				return;
			// It has forgotten this app: the key here is no use any more
			if(said == -1)
				self->gameComputerNotPaired(id);
			emit self->gameComputerUpdateAnswer(id, name, said, words);
		}, Qt::QueuedConnection);
	}).detach();
}

void QmlBackend::gameComputerNotPaired(const QString &id)
{
	// It has forgotten this app (removed there, or paired anew): the key here is no use any more
	QVariantList stored = settings->GetGameComputers();
	for(QVariant &v : stored)
	{
		QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("id")).toString() == id)
		{
			m.remove(QStringLiteral("key"));
			// Kept in the list where it was added by hand
			m[QStringLiteral("manual")] = true;
			v = m;
		}
	}
	settings->SetGameComputers(stored);
}

QVariantMap QmlBackend::gameComputerPicture(int height, int fps, int kbps) const
{
	const int h = std::clamp(height, 360, 2160);
	const int width = (h * 16 / 9 + 1) & ~1;
	const int rate = std::clamp(fps, 15, 120);
	QVariantMap m;
	m[QStringLiteral("width")] = width;
	m[QStringLiteral("height")] = h;
	m[QStringLiteral("fps")] = rate;
	m[QStringLiteral("auto")] = kbps <= 0;
	m[QStringLiteral("startMbps")] = qRound(PcSource::BitrateFor(width, h, rate) / 1000.0);
	m[QStringLiteral("maxMbps")] = qRound(PcSource::AutoMaxBitrateFor(width, h, rate) / 1000.0);
	m[QStringLiteral("mbps")] = kbps > 0 ? qRound(kbps / 1000.0) : 0;
	// As the session keeps it while friends are there (streamsession_gc.cpp, kGcGuestMaxKbps)
	m[QStringLiteral("friendsMbps")] = 40;
	return m;
}

void QmlBackend::startGameComputer(const QString &id)
{
	const QVariantMap e = gameComputerEntry(id);
	if(e.isEmpty())
		return;
	if(!e.value(QStringLiteral("paired")).toBool())
	{
		pairGameComputer(id);
		return;
	}
	const QVariantMap s = FindById(settings->GetGameComputers(), id);
	const QVariantMap f = FindById(discovery_manager.GetGameComputers(), id);
	std::vector<uint8_t> key;
	coplay::Base64UrlDecode(s.value(QStringLiteral("key")).toString().toStdString(), key);

	window->setWindowAdjustable(false);
	// Fills the window as a console's picture does (the window type of the settings)
	const bool picture_off = (settings->GetAudioVideoDisabled() & CHIAKI_VIDEO_DISABLED) != 0;
	bool fullscreen = false, zoom = false, stretch = false;
	if (!picture_off) {
		const WindowType type = settings->GetWindowType();
		fullscreen = type == WindowType::Fullscreen;
		zoom = type == WindowType::Zoom;
		stretch = type == WindowType::Stretch;
		emit windowTypeUpdated(type);
	}
	resume_session = false;
	// Its name stands where a console's address would
	const QString address = !f.isEmpty() ? f.value(QStringLiteral("address")).toString() : s.value(QStringLiteral("address")).toString();
	StreamSessionConnectInfo info(
			settings,
			CHIAKI_TARGET_PS5_1,
			address,
			QString(),
			QByteArray(),
			QByteArray(),
			QString(),
			QString(),
			false,
			fullscreen,
			zoom,
			stretch);
	info.pc_source = true;
	info.gc_remote = true;
	info.gc_address = address;
	info.gc_port = static_cast<quint16>((!f.isEmpty() ? f.value(QStringLiteral("port")) : s.value(QStringLiteral("port"), coplay::kGameComputerPort)).toUInt());
	if(info.gc_port == 0)
		info.gc_port = coplay::kGameComputerPort;
	info.gc_id = id;
	info.gc_app_id = settings->GetGameComputerAppId();
	info.gc_key = QByteArray(reinterpret_cast<const char *>(key.data()), static_cast<int>(key.size()));
	info.gc_name = e.value(QStringLiteral("name")).toString();
	info.gc_kind = e.value(QStringLiteral("kind")).toString();
	// Not found, and it said which adapters wake it: woken first ("Wake up & play")
	if(f.isEmpty())
		info.gc_wake = s.value(QStringLiteral("wake")).toStringList();
	// Control the game computer: as the host chose it for its desktop and for Game Mode, else by the
	// mode it is in (on its desktop, off in Game Mode: gcdesktop.h)
	info.gc_desktop = GcDesktop::FromEntry(s, GcDesktop::KeyFor(coplay::kGcModeDesktop));
	info.gc_desktop_game = GcDesktop::FromEntry(s, GcDesktop::KeyFor(coplay::kGcModeGame));
	info.gc_can_wake = !s.value(QStringLiteral("wake")).toStringList().isEmpty();
	// What it shares: a window or a screen of it chosen in the app, else its whole screen
	info.pc_target = s.value(QStringLiteral("target")).toMap();
	if(info.pc_target.value(QStringLiteral("kind")).toString().isEmpty())
	{
		info.pc_target.clear();
		info.pc_target[QStringLiteral("title")] = info.gc_name;
	}
	// Its own picture (Settings, Stream quality, from 1.0.0): as high as chosen there (the width follows
	// its shape there), 30, 60 or 120 frames a second, and its bit rate (0: Auto, adapting to the network)
	const int height = settings->GetGameComputerHeight();
	info.video_profile.height = static_cast<unsigned int>(height);
	info.video_profile.width = static_cast<unsigned int>((height * 16 / 9 + 1) & ~1);
	info.video_profile.max_fps = static_cast<unsigned int>(std::clamp(settings->GetGameComputerFps(), 30, 120));
	info.pc_video_kbps = settings->GetGameComputerBitrate();
	// The decoder starts with H.264; the Welcome says the codec it chose from what this app asks for
	info.video_profile.codec = CHIAKI_CODEC_H264;
	info.gc_codec = settings->GetGameComputerCodec();
	// HDR needs the Vulkan renderer, as a console's
	info.gc_hdr = settings->GetGameComputerHdr() && settings->GetRenderBackend() != RenderBackend::OpenGL;
	info.gc_match_screen = settings->GetGameComputerMatchScreen();
	info.enable_dualsense = false;
	info.coplay_room_game = e.value(QStringLiteral("app")).toString();
	info.coplay_room_title_id = QString();
	createSession(info);
	if (session)
	{
		connect(session, &StreamSession::GameComputerNotPaired, this, &QmlBackend::gameComputerNotPaired);
		connect(session, &StreamSession::GameComputerDesktopRemembered, this, &QmlBackend::rememberGameComputerDesktop);
	}
}

void QmlBackend::rememberGameComputerDesktop(const QString &id, int mode, int choice)
{
	// For that mode only: "desktop" for its desktop (and a game computer without modes), "desktop_game"
	// for Game Mode; none: by the mode again
	const QString key = GcDesktop::KeyFor(mode);
	QVariantList stored = settings->GetGameComputers();
	bool changed = false;
	for(QVariant &v : stored)
	{
		QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("id")).toString() != id || GcDesktop::FromEntry(m, key) == choice)
			continue;
		if(choice == GcDesktop::kAutomatic)
			m.remove(key);
		else
			m[key] = choice == GcDesktop::kOn;
		v = m;
		changed = true;
	}
	if(changed)
		settings->SetGameComputers(stored);
}
