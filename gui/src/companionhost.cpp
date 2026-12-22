// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "companionhost.h"

#include <coplay/invite.h>
#include <coplay/web.h>

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(companionLog, "chiaki.companion", QtInfoMsg)

using coplay::CompanionRights;

namespace {

/** A press is answered at once; what others change shows within this. */
constexpr int kLookMs = 250;
constexpr int kSoonMs = 30;
/** So long the room stays open after a last "no", for it to arrive. */
constexpr int kLastWordMs = 1500;
/** The next question comes where the one before stood: a second click meant for that one is no answer to this one. */
constexpr qint64 kNextMs = 700;
/** So long after an answer the next question says that it is about another device. */
constexpr qint64 kAnotherMs = 120000;
/** Pictures wait while this much is still on its way to a device, so that a press's answer never waits behind them. */
constexpr size_t kPicturesWaitAt = 96 * 1024;
constexpr size_t kPartsWaitAt = 1024 * 1024;
/** How far a clock may be off before it is told anew. */
constexpr double kClockOffMs = 1500;

qint64 Now()
{
	static QElapsedTimer clock = [] { QElapsedTimer c; c.start(); return c; }();
	return clock.elapsed();
}

/** The clocks in a part: how many of its units pass in a second. */
double ClockSpeed(const QString &key)
{
	if(key == QLatin1String("seconds"))
		return 1;
	if(key == QLatin1String("leftSeconds"))
		return -1;
	if(key == QLatin1String("roundLeft"))
		return -1000;
	return 0;
}

bool ObjectNew(const QJsonObject &sent, const QJsonObject &now, qint64 ms)
{
	if(sent.size() != now.size())
		return true;
	const bool paused = now.value(QLatin1String("paused")).toBool();
	for(auto it = now.begin(); it != now.end(); ++it)
	{
		const auto had = sent.constFind(it.key());
		if(had == sent.constEnd())
			return true;
		const QJsonValue a = had.value(), b = it.value();
		if(a == b)
		{
			// A clock that stands still although it should go: "paused" is another value then, and told with it
			continue;
		}
		const double speed = a.isDouble() && b.isDouble() ? ClockSpeed(it.key()) : 0;
		if(speed != 0 && !paused)
		{
			const double unit = std::abs(speed) / 1000.0; // of it, in a millisecond
			const double expected = std::max(0.0, a.toDouble() + speed * static_cast<double>(ms) / 1000.0);
			if(std::abs(expected - b.toDouble()) <= kClockOffMs * unit)
				continue;
			return true;
		}
		if(!a.isObject() || !b.isObject() || ObjectNew(a.toObject(), b.toObject(), ms))
			return true;
	}
	return false;
}

} // namespace

bool CompanionPartNew(const QJsonValue &sent, const QJsonValue &now, qint64 ms)
{
	if(sent == now)
		return false;
	if(!sent.isObject() || !now.isObject())
		return true;
	return ObjectNew(sent.toObject(), now.toObject(), ms);
}

CompanionHost::CompanionHost(Keep k, std::function<Way()> w, CompanionTarget *t, QObject *parent, coplay::WebGatewayFactory factory)
	: QObject(parent)
	, keep(std::move(k))
	, read_way(std::move(w))
	, target(t)
	, web_factory(std::move(factory))
{
	is_on = keep.read(QStringLiteral("companion/on"), true).toBool();
	const std::string kept = keep.read(QStringLiteral("companion/room"), QString()).toString().toStdString();
	if(kept.empty() || !coplay::SecretFromString(kept, secret))
	{
		secret = coplay::GenerateSecret();
		keep.write(QStringLiteral("companion/room"), QString::fromStdString(coplay::SecretToString(secret)));
	}
	const QJsonArray list = QJsonDocument::fromJson(keep.read(QStringLiteral("companion/devices"), QByteArray()).toByteArray()).array();
	for(const QJsonValue &v : list)
	{
		const QJsonObject o = v.toObject();
		coplay::CompanionDevice d;
		d.id = o.value(QLatin1String("id")).toString().toStdString();
		d.mark = o.value(QLatin1String("mark")).toString().toStdString();
		d.name = o.value(QLatin1String("name")).toString().toStdString();
		d.kind = o.value(QLatin1String("kind")).toString().toStdString();
		d.rights = static_cast<CompanionRights>(std::clamp(o.value(QLatin1String("rights")).toInt(1), 1, 3));
		if(!d.id.empty() && !d.mark.empty())
			known.push_back(d);
	}
	look_timer.setInterval(kLookMs);
	connect(&look_timer, &QTimer::timeout, this, &CompanionHost::Look);
	soon_timer.setSingleShot(true);
	soon_timer.setInterval(kSoonMs);
	connect(&soon_timer, &QTimer::timeout, this, &CompanionHost::Look);
	// A QR code that stays on the screen always works: a new one comes before the old one ends
	link_timer.setInterval(static_cast<int>(coplay::kCompanionCodeMs) - 30000);
	connect(&link_timer, &QTimer::timeout, this, &CompanionHost::NewLink);
	Follow();
}

CompanionHost::~CompanionHost()
{
	Shutdown();
}

void CompanionHost::Shutdown()
{
	is_pairing = false;
	Stop();
}

bool CompanionHost::supported() const
{
	return web_factory || coplay::WebGuestsSupported();
}

QString CompanionHost::problem() const
{
	if(!supported())
		return tr("This version of the app was built without what the companion needs.");
	if(!way.meet.Enabled())
		return tr("The meeting point is switched off (Settings, Network & invites): the companion cannot find this app without it.");
	if(way.page.empty())
		return tr("The address of the web page (Settings, Network & invites) is none a browser can open.");
	return QString();
}

void CompanionHost::setOn(bool on)
{
	if(on == is_on)
		return;
	is_on = on;
	keep.write(QStringLiteral("companion/on"), on);
	Apply();
	emit changed();
}

QVariantMap CompanionHost::asking() const
{
	if(waiting.isEmpty())
		return QVariantMap();
	const Asking &a = waiting.first();
	return { { QStringLiteral("peer"), QString::number(a.peer) }, { QStringLiteral("name"), a.name }, { QStringLiteral("kind"), a.kind },
		{ QStringLiteral("number"), a.number }, { QStringLiteral("another"), a.another } };
}

QVariantList CompanionHost::devices() const
{
	QVariantList list;
	for(const coplay::CompanionDevice &d : known)
	{
		const QString id = QString::fromStdString(d.id);
		const bool in = std::any_of(peers.begin(), peers.end(), [&](const Peer &p) { return p.id == id; });
		list.append(QVariantMap { { QStringLiteral("id"), id }, { QStringLiteral("name"), QString::fromStdString(d.name) },
			{ QStringLiteral("kind"), QString::fromStdString(d.kind) }, { QStringLiteral("rights"), static_cast<int>(d.rights) },
			{ QStringLiteral("here"), in } });
	}
	return list;
}

bool CompanionHost::Way::Same(const Way &o) const
{
	const auto &a = meet.stun_servers, &b = o.meet.stun_servers;
	return meet.url == o.meet.url && page == o.page && invite_meet == o.invite_meet && invite_stun == o.invite_stun
		&& std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const coplay::StunServer &x, const coplay::StunServer &y) { return x.host == y.host && x.port == y.port; });
}

void CompanionHost::Follow()
{
	const Way fresh = read_way();
	const bool other = !fresh.Same(way);
	way = fresh;
	if(other)
		Stop();
	Apply();
	if(other)
		emit changed();
}

bool CompanionHost::Wanted() const
{
	return problem().isEmpty() && (is_pairing || (is_on && (!known.empty() || !waiting.isEmpty())));
}

void CompanionHost::ApplySoon()
{
	// Somebody was told no, maybe the last one: it still has to arrive
	if(companion && !Wanted())
		QTimer::singleShot(kLastWordMs, this, [this] { Apply(); });
	else
		Apply();
}

void CompanionHost::Apply()
{
	if(!Wanted())
	{
		Stop();
		return;
	}
	if(!companion)
	{
		const int mine = ++run;
		coplay::CompanionConfig config;
		config.secret = secret;
		config.meet = way.meet;
		// It asks as long as the app runs, not only while a game is shared: at half a host's pace
		config.meet.host_poll_ms *= 2;
		config.web.enabled = true;
		config.web.stun_servers = way.meet.stun_servers;
		config.web_factory = web_factory;
		config.devices = known;
		// All of these come on threads of the companion's
		auto here = [this, mine](auto what) {
			QMetaObject::invokeMethod(this, [this, mine, what] {
				if(mine == run && companion)
					what();
			}, Qt::QueuedConnection);
		};
		coplay::CompanionCallbacks callbacks;
		callbacks.on_ask = [this, here](uint64_t peer, const std::string &name, const std::string &kind, const std::string &number) {
			here([this, peer, n = QString::fromStdString(name), k = QString::fromStdString(kind), z = QString::fromStdString(number)] { OnAsk(peer, n, k, z); });
		};
		callbacks.on_open = [this, here](uint64_t peer, const coplay::CompanionDevice &) { here([this, peer] { OnOpen(peer); }); };
		callbacks.on_message = [this, here](uint64_t peer, const std::string &text) {
			here([this, peer, t = QByteArray::fromStdString(text)] { OnMessage(peer, t); });
		};
		callbacks.on_closed = [this, here](uint64_t peer) { here([this, peer] { OnClosed(peer); }); };
		callbacks.on_devices = [this, here] { here([this] { KeepDevices(); }); };
		callbacks.on_log = [](const std::string &text) { qCDebug(companionLog).noquote() << QString::fromStdString(text); };
		companion = std::make_unique<coplay::Companion>(config, callbacks);
	}
	if(is_pairing && pair_link.isEmpty())
		NewLink();
}

void CompanionHost::Stop()
{
	run++;
	// Its threads end here; what they still said is of an older run
	companion.reset();
	look_timer.stop();
	soon_timer.stop();
	link_timer.stop();
	const bool some = !peers.isEmpty();
	peers.clear();
	if(!waiting.isEmpty())
	{
		waiting.clear();
		emit askingChanged();
	}
	if(!pair_link.isEmpty())
	{
		pair_link.clear();
		emit linkChanged();
	}
	if(some)
	{
		TellSeen();
		emit changed();
	}
}

void CompanionHost::pairing(bool on)
{
	if(on == is_pairing)
		return;
	is_pairing = on;
	if(on && !is_on)
		setOn(true); // whoever shows the code wants it
	if(!on)
	{
		link_timer.stop();
		if(companion)
			companion->EndCode();
		if(!pair_link.isEmpty())
		{
			pair_link.clear();
			emit linkChanged();
		}
	}
	Apply(); // who still waits for a word gets one: it stays open until then
}

void CompanionHost::NewLink()
{
	if(!companion || !is_pairing)
		return;
	pair_link = QString::fromStdString(companion->Link(way.page, companion->NewCode(), way.invite_meet, way.invite_stun));
	link_timer.start();
	emit linkChanged();
}

void CompanionHost::OnAsk(quint64 peer, const QString &name, const QString &kind, const QString &number)
{
	waiting.append({ peer, name, kind, number, asked_at >= 0 && Now() < asked_at + kAnotherMs });
	// The code was used: a fresh one for the next device
	if(is_pairing)
		NewLink();
	emit askingChanged();
	emit asked(name);
}

void CompanionHost::NextQuestion()
{
	asked_at = Now();
	if(!waiting.isEmpty())
		waiting.first().another = true;
	emit askingChanged();
}

bool CompanionHost::Answered(const QString &peer)
{
	if(waiting.isEmpty() || !companion || QString::number(waiting.first().peer) != peer || (asked_at >= 0 && Now() < asked_at + kNextMs))
		return false;
	waiting.removeFirst();
	return true;
}

void CompanionHost::allow(const QString &peer, int rights)
{
	if(!Answered(peer))
		return;
	companion->Allow(peer.toULongLong(), static_cast<CompanionRights>(std::clamp(rights, 1, 3)));
	NextQuestion();
}

void CompanionHost::deny(const QString &peer)
{
	if(!Answered(peer))
		return;
	companion->Deny(peer.toULongLong());
	NextQuestion();
	ApplySoon();
}

void CompanionHost::setRights(const QString &id, int rights)
{
	const CompanionRights r = static_cast<CompanionRights>(std::clamp(rights, 1, 3));
	for(coplay::CompanionDevice &d : known)
	{
		if(QString::fromStdString(d.id) == id)
			d.rights = r;
	}
	// It takes effect at once, also for one that is in: the next look tells it what it can do now
	for(Peer &p : peers)
	{
		if(p.id == id)
		{
			p.rights = r;
			p.sent.clear();
		}
	}
	if(companion)
		companion->SetRights(id.toStdString(), r); // comes back with KeepDevices()
	KeepDevices();
	Soon();
}

void CompanionHost::rename(const QString &id, const QString &name)
{
	const std::string clean = coplay::TruncateUtf8(name.trimmed().toStdString(), coplay::kCompanionMaxName);
	if(clean.empty())
		return;
	for(coplay::CompanionDevice &d : known)
	{
		if(QString::fromStdString(d.id) == id)
			d.name = clean;
	}
	if(companion)
		companion->Rename(id.toStdString(), clean);
	KeepDevices();
}

void CompanionHost::forget(const QString &id)
{
	known.erase(std::remove_if(known.begin(), known.end(), [&](const coplay::CompanionDevice &d) { return QString::fromStdString(d.id) == id; }), known.end());
	if(companion)
		companion->Forget(id.toStdString());
	KeepDevices();
	ApplySoon();
}

void CompanionHost::KeepDevices()
{
	if(companion)
		known = companion->Devices();
	QJsonArray list;
	for(const coplay::CompanionDevice &d : known)
	{
		list.append(QJsonObject { { QStringLiteral("id"), QString::fromStdString(d.id) }, { QStringLiteral("mark"), QString::fromStdString(d.mark) },
			{ QStringLiteral("name"), QString::fromStdString(d.name) }, { QStringLiteral("kind"), QString::fromStdString(d.kind) },
			{ QStringLiteral("rights"), static_cast<int>(d.rights) } });
	}
	keep.write(QStringLiteral("companion/devices"), QJsonDocument(list).toJson(QJsonDocument::Compact));
	emit changed();
}

void CompanionHost::OnOpen(quint64 peer)
{
	// As it is by now: it may have gone, been forgotten or got other rights on the way here
	coplay::CompanionDevice d;
	if(!companion->Who(peer, d))
		return;
	Peer p;
	p.id = QString::fromStdString(d.id);
	p.rights = d.rights;
	peers.insert(peer, p);
	look_timer.start();
	Look();
	emit changed();
}

void CompanionHost::OnClosed(quint64 peer)
{
	const auto asks = std::find_if(waiting.begin(), waiting.end(), [&](const Asking &a) { return a.peer == peer; });
	if(asks != waiting.end())
	{
		const bool first = asks == waiting.begin();
		waiting.erase(asks);
		if(first)
			NextQuestion();
		if(!is_pairing)
			Apply();
		return;
	}
	if(!peers.remove(peer))
		return;
	if(peers.isEmpty())
		look_timer.stop();
	TellSeen();
	emit changed();
}

CompanionRights CompanionHost::Needs(const QString &what)
{
	// What the viewers see, both chats and the queue. Everything else is about the room or this computer
	static const QStringList kStream = { QStringLiteral("scene"), QStringLiteral("countdown"), QStringLiteral("place"), QStringLiteral("live-start"),
		QStringLiteral("live-stop"), QStringLiteral("chat-big"), QStringLiteral("chat-hide"), QStringLiteral("chat-send"), QStringLiteral("chat-test"),
		QStringLiteral("alert-skip"), QStringLiteral("alert-pause"), QStringLiteral("alert-clear"), QStringLiteral("alert-test"), QStringLiteral("overlay"), QStringLiteral("display"),
		QStringLiteral("look"), QStringLiteral("clip"), QStringLiteral("say"), QStringLiteral("round-over"), QStringLiteral("queue-on"),
		QStringLiteral("queue-set"), QStringLiteral("queue-keep"), QStringLiteral("queue-remove") };
	return kStream.contains(what) ? CompanionRights::Stream : CompanionRights::Everything;
}

void CompanionHost::OnMessage(quint64 peer, const QByteArray &text)
{
	const auto it = peers.find(peer);
	if(it == peers.end())
		return;
	const QJsonObject m = QJsonDocument::fromJson(text).object();
	const QString t = m.value(QLatin1String("t")).toString();
	if(t == QLatin1String("see"))
	{
		QStringList see;
		for(const QJsonValue &v : m.value(QLatin1String("parts")).toArray())
		{
			if(see.size() < 16)
				see.append(v.toString().left(40));
		}
		it->see = see;
		TellSeen();
		Soon();
		return;
	}
	if(t != QLatin1String("do"))
		return;
	const QJsonValue id = m.value(QLatin1String("id"));
	const QString what = m.value(QLatin1String("what")).toString();
	const int mine = run;
	auto done = [this, mine, peer, id](const QString &error) {
		if(mine != run || !companion)
			return;
		Send(peer, { { QStringLiteral("t"), QStringLiteral("done") }, { QStringLiteral("id"), id }, { QStringLiteral("error"), error } });
		Soon();
	};
	if(!target->Can().contains(what))
		return done(tr("That is not possible right now."));
	if(it->rights < Needs(what))
		return done(tr("This device may not do that. The app under Settings, Companion changes it."));
	target->Act(what, m.value(QLatin1String("with")).toObject(), done);
}

void CompanionHost::TellSeen()
{
	QStringList all;
	for(const Peer &p : std::as_const(peers))
	{
		for(const QString &s : p.see)
		{
			if(!all.contains(s))
				all.append(s);
		}
	}
	all.sort();
	if(all == seen_now)
		return;
	seen_now = all;
	target->Seen(all);
}

void CompanionHost::Soon()
{
	if(!peers.isEmpty() && !soon_timer.isActive())
		soon_timer.start();
}

QJsonValue CompanionHost::For(CompanionRights rights, const QString &name, const QJsonValue &value)
{
	// Whoever may not let people in does not get what lets them in either
	if(rights == CompanionRights::Everything || name != QLatin1String("room") || !value.isObject())
		return value;
	QJsonObject o = value.toObject();
	o.remove(QLatin1String("link"));
	o.remove(QLatin1String("code"));
	return o;
}

void CompanionHost::Look()
{
	if(peers.isEmpty() || !companion)
		return;
	const qint64 now = Now();
	parts_now.clear();
	for(const QString &name : target->Parts())
		parts_now.insert(name, target->Part(name));
	chat_now = target->Chat();
	for(auto it = peers.begin(); it != peers.end(); ++it)
		SendTo(it.key(), it.value(), now);
	parts_now.clear();
	chat_now = QJsonValue();
}

void CompanionHost::SendTo(quint64 peer, Peer &p, qint64 now)
{
	if(companion->Waiting(peer) > kPartsWaitAt)
		return; // a slow way: it gets the newest once there is room
	auto send = [&](const QString &name, const QJsonValue &value) {
		const auto had = p.sent.constFind(name);
		if(had == p.sent.constEnd() ? value.isNull() && !p.sent_at.contains(name) : !CompanionPartNew(had.value(), value, now - p.sent_at.value(name)))
			return;
		Send(peer, { { QStringLiteral("t"), QStringLiteral("set") }, { QStringLiteral("name"), name }, { QStringLiteral("value"), value } });
		p.sent.insert(name, value);
		p.sent_at.insert(name, now);
	};
	QJsonObject app = target->App();
	QJsonArray can;
	for(const QString &what : target->Can())
	{
		if(p.rights >= Needs(what))
			can.append(what);
	}
	app.insert(QStringLiteral("can"), can);
	app.insert(QStringLiteral("rights"), static_cast<int>(p.rights));
	send(QStringLiteral("app"), app);
	for(const QString &name : target->Parts())
		send(name, For(p.rights, name, parts_now.value(name)));
	SendChat(peer, p);
	for(const QString &see : p.see)
	{
		for(const QString &name : target->Pictures(see))
		{
			if(companion->Waiting(peer) > kPicturesWaitAt)
				return;
			const QString picture = target->Picture(name);
			send(name, picture.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(picture));
		}
	}
}

void CompanionHost::SendChat(quint64 peer, Peer &p)
{
	const QJsonArray lines = chat_now.toArray();
	QJsonArray add, drop;
	QHash<QString, QJsonValue> have;
	have.reserve(lines.size());
	for(const QJsonValue &v : lines)
	{
		const QString key = v.toObject().value(QLatin1String("key")).toString();
		const auto had = p.lines.constFind(key);
		if(had == p.lines.constEnd() || had.value() != v)
			add.append(v);
		have.insert(key, v);
	}
	for(auto it = p.lines.constBegin(); it != p.lines.constEnd(); ++it)
	{
		if(!have.contains(it.key()))
			drop.append(it.key());
	}
	const bool all = !p.chat_sent;
	if(add.isEmpty() && drop.isEmpty() && !all)
		return;
	p.lines = have;
	p.chat_sent = true;
	Send(peer, { { QStringLiteral("t"), QStringLiteral("chat") }, { QStringLiteral("add"), add }, { QStringLiteral("drop"), drop },
		{ QStringLiteral("all"), all } });
}

void CompanionHost::Send(quint64 peer, const QJsonObject &message)
{
	if(!companion)
		return;
	const QByteArray text = QJsonDocument(message).toJson(QJsonDocument::Compact);
	if(!companion->Send(peer, std::string(text.constData(), static_cast<size_t>(text.size()))))
		qCDebug(companionLog) << "not sent:" << text.size() << "bytes";
}
