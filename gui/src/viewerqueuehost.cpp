// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "viewerqueuehost.h"

#include "settings.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrlQuery>

#ifndef PSRPT_SERVER_BASE
#define PSRPT_SERVER_BASE "https://gamernova.net/api/"
#endif
#ifndef PSRPT_PAGE_URL
#define PSRPT_PAGE_URL "https://play.controltogether.com/"
#endif

namespace
{

/** A called viewer's ticket waits this long in the room for its viewer (a little longer than the queue waits). */
constexpr uint32_t kTicketWaitMs = coplay::kQueueCallMs + 15000;

QString RandomHex(int bytes)
{
	QString out;
	for(int i = 0; i < bytes; i++)
		out += QStringLiteral("%1").arg(QRandomGenerator::system()->bounded(256), 2, 16, QLatin1Char('0'));
	return out;
}

/** "mch": microphone, webcam, chat, each "-" when not. */
QString RightsWord(const coplay::TicketRights &r)
{
	return QString(r.microphone ? QLatin1Char('m') : QLatin1Char('-')) + (r.camera ? QLatin1Char('c') : QLatin1Char('-'))
		+ (r.chat ? QLatin1Char('h') : QLatin1Char('-'));
}

QVariantMap EntryMap(const coplay::ViewerQueue &q, const coplay::QueueEntry &e, uint64_t now_ms)
{
	const coplay::TicketRights r = q.RightsOf(e);
	QVariantMap m;
	m[QStringLiteral("id")] = QString::fromStdString(e.id);
	m[QStringLiteral("name")] = QString::fromStdString(e.Shown());
	m[QStringLiteral("code")] = QString::fromStdString(e.code);
	m[QStringLiteral("kind")] = QString::fromStdString(e.kind);
	m[QStringLiteral("ready")] = e.ready;
	m[QStringLiteral("twitch")] = !e.twitch_id.empty();
	m[QStringLiteral("from")] = QString::fromLatin1(coplay::QueueAccountFrom(e.twitch_id));
	m[QStringLiteral("sub")] = (e.badges & coplay::kBadgeSubscriber) != 0;
	m[QStringLiteral("vip")] = (e.badges & coplay::kBadgeVip) != 0;
	m[QStringLiteral("mod")] = (e.badges & coplay::kBadgeModerator) != 0;
	m[QStringLiteral("state")] = QString::fromLatin1(coplay::QueueStateName(e.state));
	m[QStringLiteral("place")] = q.PlaceOf(e);
	m[QStringLiteral("slot")] = e.slot;
	m[QStringLiteral("away")] = e.state == coplay::QueueState::Playing && e.slot == 0;
	m[QStringLiteral("since")] = static_cast<qint64>(e.called_ms ? (now_ms - e.called_ms) : 0);
	m[QStringLiteral("mic")] = r.microphone;
	m[QStringLiteral("camera")] = r.camera;
	m[QStringLiteral("chat")] = r.chat;
	m[QStringLiteral("ownMic")] = e.own.microphone >= 0;
	m[QStringLiteral("ownCamera")] = e.own.camera >= 0;
	m[QStringLiteral("ownChat")] = e.own.chat >= 0;
	return m;
}

} // namespace

ViewerQueueHost::ViewerQueueHost(Settings *settings, QObject *parent)
	: QObject(parent)
	, settings(settings)
	, network(new QNetworkAccessManager(this))
	, sync_timer(new QTimer(this))
	, tick_timer(new QTimer(this))
	, soon_timer(new QTimer(this))
{
	sync_timer->setSingleShot(true);
	connect(sync_timer, &QTimer::timeout, this, &ViewerQueueHost::Sync);
	tick_timer->setInterval(1000);
	connect(tick_timer, &QTimer::timeout, this, &ViewerQueueHost::Tick);
	soon_timer->setSingleShot(true);
	soon_timer->setInterval(150);
	connect(soon_timer, &QTimer::timeout, this, &ViewerQueueHost::Sync);
}

ViewerQueueHost::~ViewerQueueHost()
{
	Stop();
}

QString ViewerQueueHost::ServerUrl()
{
	return QStringLiteral(PSRPT_SERVER_BASE) + QStringLiteral("psrpt_queue.php");
}

QString ViewerQueueHost::QueueLink(const QString &queue)
{
	QString page = QStringLiteral(PSRPT_PAGE_URL);
	if(!page.endsWith(QLatin1Char('/')))
		page += QLatin1Char('/');
	return page + QStringLiteral("#q=") + queue;
}

uint64_t ViewerQueueHost::Now() const
{
	return static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
}

coplay::QueueSettings ViewerQueueHost::Saved(Settings *settings)
{
	coplay::QueueSettings s;
	s.seats = settings->GetValue(QStringLiteral("coplay/queue/seats"), 1).toInt();
	s.turn_ms = static_cast<uint32_t>(qBound(0, settings->GetValue(QStringLiteral("coplay/queue/turn_minutes"), 0).toInt(), 240)) * 60000u;
	s.subscribers_first = settings->GetValue(QStringLiteral("coplay/queue/subscribers_first"), true).toBool();
	s.skip_absent = settings->GetValue(QStringLiteral("coplay/queue/skip_absent"), true).toBool();
	s.twitch_only = settings->GetValue(QStringLiteral("coplay/queue/twitch_only"), false).toBool();
	s.everybody.microphone = settings->GetValue(QStringLiteral("coplay/queue/mic"), false).toBool();
	s.everybody.camera = settings->GetValue(QStringLiteral("coplay/queue/camera"), false).toBool();
	s.everybody.chat = settings->GetValue(QStringLiteral("coplay/queue/chat"), true).toBool();
	s.open = true;
	return s;
}

void ViewerQueueHost::Save(Settings *settings, const coplay::QueueSettings &s)
{
	settings->SetValue(QStringLiteral("coplay/queue/seats"), s.seats);
	settings->SetValue(QStringLiteral("coplay/queue/turn_minutes"), static_cast<int>(s.turn_ms / 60000u));
	settings->SetValue(QStringLiteral("coplay/queue/subscribers_first"), s.subscribers_first);
	settings->SetValue(QStringLiteral("coplay/queue/skip_absent"), s.skip_absent);
	settings->SetValue(QStringLiteral("coplay/queue/twitch_only"), s.twitch_only);
	settings->SetValue(QStringLiteral("coplay/queue/mic"), s.everybody.microphone);
	settings->SetValue(QStringLiteral("coplay/queue/camera"), s.everybody.camera);
	settings->SetValue(QStringLiteral("coplay/queue/chat"), s.everybody.chat);
}

void ViewerQueueHost::Start(coplay::Host *h)
{
	if(host || !h)
		return;
	host = h;
	id = RandomHex(8);
	token = RandomHex(16);
	queue = coplay::ViewerQueue();
	error.clear();
	server_reached = false;
	coplay::QueueActions a;
	queue.SetSettings(Saved(settings), Now(), a);
	host->SetQueueDoor(true);
	tick_timer->start();
	Sync();
	emit Changed();
}

void ViewerQueueHost::Stop()
{
	if(!host)
		return;
	coplay::QueueActions a;
	queue.Close(a);
	Apply(a);
	host->SetQueueDoor(false);
	host = nullptr;
	tick_timer->stop();
	sync_timer->stop();
	soon_timer->stop();
	// The server forgets it (and its viewers hear "gone"); the answer does not matter
	QUrlQuery form;
	form.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	form.addQueryItem(QStringLiteral("action"), QStringLiteral("close"));
	form.addQueryItem(QStringLiteral("queue"), id);
	form.addQueryItem(QStringLiteral("token"), token);
	QNetworkRequest request{QUrl(ServerUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ControlTogether/%1").arg(QCoreApplication::applicationVersion()));
	QNetworkReply *reply = network->post(request, form.toString(QUrl::FullyEncoded).toUtf8());
	connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
	emit Changed();
}

void ViewerQueueHost::SetRoom(const Room &r)
{
	const bool changed = r.host_name != room.host_name || r.twitch != room.twitch || r.title != room.title
		|| r.room_link != room.room_link || r.invite != room.invite;
	room = r;
	if(changed && host)
	{
		SyncSoon();
		emit Changed();
	}
}

void ViewerQueueHost::Apply(const coplay::QueueActions &a)
{
	if(host)
	{
		for(const coplay::QueueCall &call : a.calls)
			host->AddTicket(call.ticket, call.rights, kTicketWaitMs);
		for(const std::string &ticket : a.drop_tickets)
			host->DropTicket(ticket);
		for(uint8_t slot : a.end_turns)
			host->EndTurn(slot);
		for(const coplay::QueueActions::Rights &r : a.rights)
		{
			host->SetGuestSilenced(r.slot, !r.rights.microphone);
			host->SetGuestCamBlocked(r.slot, !r.rights.camera);
			host->SetGuestChatBlocked(r.slot, !r.rights.chat);
		}
	}
	if(a.changed || !a.calls.empty() || !a.end_turns.empty())
	{
		SyncSoon();
		emit Changed();
	}
}

void ViewerQueueHost::SyncSoon()
{
	if(host && !soon_timer->isActive())
		soon_timer->start();
}

QByteArray ViewerQueueHost::Word() const
{
	const uint64_t now_ms = Now();
	const coplay::QueueSettings &s = queue.Settings();
	QJsonObject w;
	w[QStringLiteral("title")] = room.title;
	w[QStringLiteral("host")] = room.host_name;
	w[QStringLiteral("twitch")] = room.twitch;
	w[QStringLiteral("seats")] = s.seats;
	w[QStringLiteral("round")] = queue.Round();
	w[QStringLiteral("ends")] = static_cast<qint64>(queue.RoundEndsMs() > now_ms ? queue.RoundEndsMs() - now_ms : 0);
	w[QStringLiteral("open")] = s.open;
	w[QStringLiteral("only_twitch")] = s.twitch_only;
	// "!join CODE" is read in the streamer's chats (StreamChat): without one the pages show no code
	w[QStringLiteral("chat")] = room.chat;
	QJsonArray playing;
	for(const coplay::QueueEntry *e : queue.Players())
		playing.append(QString::fromStdString(e->Shown()));
	const std::vector<const coplay::QueueEntry *> line = queue.Line();
	QJsonArray next;
	for(const coplay::QueueEntry *e : line)
	{
		if(next.size() >= 8)
			break;
		next.append(QString::fromStdString(e->Shown()));
	}
	w[QStringLiteral("playing")] = playing;
	w[QStringLiteral("next")] = next;
	w[QStringLiteral("count")] = static_cast<int>(line.size());
	QJsonObject entries;
	for(const coplay::QueueEntry &e : queue.Entries())
	{
		QJsonObject o;
		o[QStringLiteral("p")] = queue.PlaceOf(e);
		o[QStringLiteral("s")] = QString::fromLatin1(coplay::QueueStateName(e.state));
		o[QStringLiteral("n")] = QString::fromStdString(e.Shown());
		if(!e.twitch_id.empty())
			o[QStringLiteral("tw")] = true;
		// The code we know it by: the server gives it a new one only to an app that says so
		o[QStringLiteral("c")] = QString::fromStdString(e.code);
		o[QStringLiteral("r")] = RightsWord(queue.RightsOf(e));
		// Only a called one gets the way in, and only while the room has an invite to give
		if(e.state == coplay::QueueState::Called && !room.invite.isEmpty())
		{
			o[QStringLiteral("t")] = QString::fromStdString(e.ticket);
			o[QStringLiteral("i")] = room.invite;
		}
		entries[QString::fromStdString(e.id)] = o;
	}
	w[QStringLiteral("entries")] = entries;
	return QJsonDocument(w).toJson(QJsonDocument::Compact);
}

void ViewerQueueHost::Sync()
{
	if(!host)
		return;
	if(syncing)
	{
		again = true;
		return;
	}
	syncing = true;
	again = false;
	sync_timer->stop();
	QUrlQuery form;
	form.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	form.addQueryItem(QStringLiteral("action"), server_reached ? QStringLiteral("sync") : QStringLiteral("open"));
	form.addQueryItem(QStringLiteral("queue"), id);
	form.addQueryItem(QStringLiteral("token"), token);
	form.addQueryItem(QStringLiteral("state"), QString::fromUtf8(Word()));
	QNetworkRequest request{QUrl(ServerUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ControlTogether/%1").arg(QCoreApplication::applicationVersion()));
	request.setTransferTimeout(10000);
	// Form-encoded by hand: QUrlQuery leaves "+" as it is, which the server would read as a space
	QByteArray body;
	for(const auto &item : form.queryItems(QUrl::FullyDecoded))
	{
		if(!body.isEmpty())
			body += '&';
		body += QUrl::toPercentEncoding(item.first) + '=' + QUrl::toPercentEncoding(item.second);
	}
	const QString sent_id = id;
	QNetworkReply *reply = network->post(request, body);
	connect(reply, &QNetworkReply::finished, this, [this, reply, sent_id] {
		reply->deleteLater();
		syncing = false;
		if(!host || sent_id != id)
			return;
		const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
		QString problem;
		if(reply->error() != QNetworkReply::NoError && answer.isEmpty())
			problem = tr("The queue server cannot be reached: %1").arg(reply->errorString());
		else if(!answer.value(QStringLiteral("ok")).toBool())
			problem = answer.value(QStringLiteral("error")).toString(tr("The queue server said no"));
		if(problem.isEmpty())
		{
			server_reached = true;
			sync_ms = qBound(1000, answer.value(QStringLiteral("poll")).toInt(2000), 10000);
			std::vector<coplay::QueueSeen> line;
			for(const QJsonValue &v : answer.value(QStringLiteral("entries")).toArray())
			{
				const QJsonObject o = v.toObject();
				coplay::QueueSeen s;
				s.id = o.value(QStringLiteral("id")).toString().toStdString();
				s.code = o.value(QStringLiteral("code")).toString().toStdString();
				s.name = o.value(QStringLiteral("name")).toString().left(32).toStdString();
				s.kind = o.value(QStringLiteral("kind")).toString().toStdString();
				s.ready = o.value(QStringLiteral("ready")).toBool();
				line.push_back(s);
			}
			coplay::QueueActions a;
			queue.Seen(line, Now(), a);
			Apply(a);
		}
		if(problem != error)
		{
			if(!problem.isEmpty())
				emit Notice(problem);
			error = problem;
			emit Changed();
		}
		sync_timer->start(again ? 0 : (problem.isEmpty() ? sync_ms : 5000));
	});
}

void ViewerQueueHost::Tick()
{
	if(!host)
		return;
	coplay::QueueActions a;
	queue.Tick(Now(), a);
	Apply(a);
	// The time left in the round goes on
	if(queue.RoundEndsMs())
		emit Changed();
}

void ViewerQueueHost::GuestsChanged()
{
	if(!host)
		return;
	std::vector<std::pair<std::string, uint8_t>> in;
	for(const coplay::GuestInfo &g : host->Guests())
	{
		if(!g.ticket.empty())
			in.emplace_back(g.ticket, g.slot);
	}
	coplay::QueueActions a;
	queue.InRoom(in, Now(), a);
	Apply(a);
}

coplay::QueueSettings ViewerQueueHost::Chosen(coplay::QueueSettings s, const QVariantMap &c)
{
	if(c.contains(QStringLiteral("seats")))
		s.seats = qBound(1, c.value(QStringLiteral("seats")).toInt(), static_cast<int>(coplay::kRoomGuests));
	if(c.contains(QStringLiteral("turnMinutes")))
		s.turn_ms = static_cast<uint32_t>(qBound(0, c.value(QStringLiteral("turnMinutes")).toInt(), 240)) * 60000u;
	if(c.contains(QStringLiteral("subscribersFirst")))
		s.subscribers_first = c.value(QStringLiteral("subscribersFirst")).toBool();
	if(c.contains(QStringLiteral("skipAbsent")))
		s.skip_absent = c.value(QStringLiteral("skipAbsent")).toBool();
	if(c.contains(QStringLiteral("twitchOnly")))
		s.twitch_only = c.value(QStringLiteral("twitchOnly")).toBool();
	if(c.contains(QStringLiteral("open")))
		s.open = c.value(QStringLiteral("open")).toBool();
	if(c.contains(QStringLiteral("mic")))
		s.everybody.microphone = c.value(QStringLiteral("mic")).toBool();
	if(c.contains(QStringLiteral("camera")))
		s.everybody.camera = c.value(QStringLiteral("camera")).toBool();
	if(c.contains(QStringLiteral("chat")))
		s.everybody.chat = c.value(QStringLiteral("chat")).toBool();
	return s;
}

void ViewerQueueHost::SaveChoices(Settings *settings, const QVariantMap &choices)
{
	Save(settings, Chosen(Saved(settings), choices));
}

void ViewerQueueHost::Set(const QVariantMap &c)
{
	const coplay::QueueSettings s = Chosen(host ? queue.Settings() : Saved(settings), c);
	Save(settings, s);
	if(!host)
	{
		emit Changed();
		return;
	}
	coplay::QueueActions a;
	queue.SetSettings(s, Now(), a);
	Apply(a);
	emit Changed();
}

void ViewerQueueHost::RoundOver()
{
	if(!host)
		return;
	coplay::QueueActions a;
	queue.RoundOver(Now(), a);
	Apply(a);
}

void ViewerQueueHost::KeepRound()
{
	if(!host)
		return;
	coplay::QueueActions a;
	queue.KeepRound(Now(), a);
	Apply(a);
}

void ViewerQueueHost::Remove(const QString &entry)
{
	if(!host)
		return;
	coplay::QueueActions a;
	queue.Remove(entry.toStdString(), a);
	Apply(a);
}

void ViewerQueueHost::SetOwn(const QString &entry, int which, bool on)
{
	if(!host || which < 0 || which > 2)
		return;
	coplay::QueueActions a;
	queue.SetOwn(entry.toStdString(), static_cast<coplay::QueueRight>(which), on, a);
	Apply(a);
}

void ViewerQueueHost::Proven(const JoinProof &p)
{
	if(!host || p.code.empty() || p.twitch_id.empty())
		return;
	coplay::QueueActions a;
	if(queue.Proven(p.code, p.twitch_id, p.login, p.name, p.badges, Now(), a))
		Apply(a);
}

std::string ViewerQueueHost::ShareJson(const ViewerQueueHost *q, Settings *settings, coplay::QueueShared shared, bool clocks)
{
	const bool on = q && q->host;
	shared.on = on;
	shared.id = on ? q->id.toStdString() : std::string();
	shared.error = on ? q->error.toStdString() : std::string();
	shared.reached = on && q->server_reached;
	const QString link = q && !q->room.room_link.isEmpty() ? q->room.room_link : (on ? QueueLink(q->id) : QString());
	shared.link = link.toStdString();
	shared.room_link = q && !q->room.room_link.isEmpty();
	const coplay::QueueSettings saved = settings ? Saved(settings) : coplay::QueueSettings();
	static const coplay::ViewerQueue none;
	return coplay::QueueStateJson(on ? q->queue : none, saved, shared, q ? q->Now() : 0, clocks);
}

void ViewerQueueHost::PutSettings(QVariantMap &m, const coplay::QueueSettings &s)
{
	m[QStringLiteral("seats")] = s.seats;
	m[QStringLiteral("turnMinutes")] = static_cast<int>(s.turn_ms / 60000u);
	m[QStringLiteral("subscribersFirst")] = s.subscribers_first;
	m[QStringLiteral("skipAbsent")] = s.skip_absent;
	m[QStringLiteral("twitchOnly")] = s.twitch_only;
	m[QStringLiteral("open")] = s.open;
	m[QStringLiteral("mic")] = s.everybody.microphone;
	m[QStringLiteral("camera")] = s.everybody.camera;
	m[QStringLiteral("chat")] = s.everybody.chat;
}

QVariantMap ViewerQueueHost::SavedState(Settings *settings)
{
	QVariantMap m;
	m[QStringLiteral("on")] = false;
	PutSettings(m, Saved(settings));
	m[QStringLiteral("playing")] = QVariantList();
	m[QStringLiteral("line")] = QVariantList();
	return m;
}

QVariantMap ViewerQueueHost::State() const
{
	const uint64_t now_ms = Now();
	QVariantMap m;
	m[QStringLiteral("on")] = host != nullptr;
	m[QStringLiteral("id")] = Id();
	m[QStringLiteral("link")] = !room.room_link.isEmpty() ? room.room_link : (host ? QueueLink(id) : QString());
	m[QStringLiteral("roomLink")] = !room.room_link.isEmpty();
	m[QStringLiteral("error")] = error;
	m[QStringLiteral("reached")] = server_reached;
	PutSettings(m, host ? queue.Settings() : Saved(settings));
	m[QStringLiteral("round")] = queue.Round();
	m[QStringLiteral("roundStartedAgo")] = static_cast<qint64>(host && queue.RoundStartedMs() ? now_ms - queue.RoundStartedMs() : 0);
	m[QStringLiteral("roundLeft")] = static_cast<qint64>(queue.RoundEndsMs() > now_ms ? queue.RoundEndsMs() - now_ms : 0);
	QVariantList playing;
	for(const coplay::QueueEntry *e : queue.Players())
		playing.append(EntryMap(queue, *e, now_ms));
	QVariantList line;
	for(const coplay::QueueEntry *e : queue.Line())
		line.append(EntryMap(queue, *e, now_ms));
	m[QStringLiteral("playing")] = playing;
	m[QStringLiteral("line")] = line;
	return m;
}

// ------------------------------------------------------------------ a viewer

ViewerQueueGuest::ViewerQueueGuest(QObject *parent)
	: QObject(parent)
	, network(new QNetworkAccessManager(this))
	, timer(new QTimer(this))
{
	timer->setSingleShot(true);
	connect(timer, &QTimer::timeout, this, [this] {
		// Not in line yet, for the queue could not be reached or had us wait: that first
		const QString now = state.value(QStringLiteral("state")).toString();
		const bool first = now == QLatin1String("joining") || now == QLatin1String("rate_limited");
		Post(first ? QStringLiteral("join") : QStringLiteral("poll"), first);
	});
}

ViewerQueueGuest::~ViewerQueueGuest()
{
	Leave();
}

void ViewerQueueGuest::Join(const QString &q, const QString &n, bool r)
{
	const QString now = state.value(QStringLiteral("state")).toString();
	const bool turn = now == QLatin1String("called") || now == QLatin1String("playing");
	if(!turn_over && Waiting() && q == queue && (turn || now == QLatin1String("joining") || now == QLatin1String("wait") || now == QLatin1String("next")))
	{
		ready = r;
		if(turn && !turn_ticket.isEmpty())
			Call();
		return;
	}
	if(Waiting())
		Leave();
	queue = q;
	places++;
	asking = false;
	entry = RandomHex(8);
	token = RandomHex(16);
	name = n.trimmed().left(32);
	ready = r;
	called_ticket.clear();
	turn_invite.clear();
	turn_ticket.clear();
	turn_over = false;
	want_code = false;
	state.clear();
	state[QStringLiteral("state")] = QStringLiteral("joining");
	emit Changed();
	Post(QStringLiteral("join"), true);
}

void ViewerQueueGuest::Call()
{
	// Who hears it may join this line again right then
	if(calling)
		return;
	calling = true;
	const QString invite = turn_invite, ticket = turn_ticket;
	called_ticket = ticket;
	emit Called(invite, ticket);
	calling = false;
}

void ViewerQueueGuest::Leave()
{
	if(!Waiting())
		return;
	timer->stop();
	QUrlQuery form;
	form.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	form.addQueryItem(QStringLiteral("action"), QStringLiteral("leave"));
	form.addQueryItem(QStringLiteral("queue"), queue);
	form.addQueryItem(QStringLiteral("entry"), entry);
	form.addQueryItem(QStringLiteral("token"), token);
	QNetworkRequest request{QUrl(ViewerQueueHost::ServerUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ControlTogether/%1").arg(QCoreApplication::applicationVersion()));
	QNetworkReply *reply = network->post(request, form.toString(QUrl::FullyEncoded).toUtf8());
	connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
	queue.clear();
	places++;
	asking = false;
	state.clear();
	emit Changed();
}

void ViewerQueueGuest::SetReady(bool r)
{
	ready = r;
}

void ViewerQueueGuest::NewCode()
{
	if(!Waiting() || !state.value(QStringLiteral("newCode")).toBool())
		return;
	state[QStringLiteral("newCode")] = false;
	emit Changed();
	// After what is being asked right now, whose answer still has the code before
	want_code = asking;
	if(!asking)
	{
		timer->stop();
		Post(QStringLiteral("code"), false);
	}
}

void ViewerQueueGuest::Post(const QString &action, bool first)
{
	if(!Waiting() || asking)
		return;
	asking = true;
	QByteArray body;
	const QList<QPair<QString, QString>> fields = {
		{ QStringLiteral("v"), QStringLiteral("1") }, { QStringLiteral("action"), action }, { QStringLiteral("queue"), queue },
		{ QStringLiteral("entry"), entry }, { QStringLiteral("token"), token }, { QStringLiteral("name"), name },
		{ QStringLiteral("kind"), QStringLiteral("app") }, { QStringLiteral("ready"), ready ? QStringLiteral("1") : QStringLiteral("0") } };
	for(const auto &f : fields)
	{
		if(!body.isEmpty())
			body += '&';
		body += QUrl::toPercentEncoding(f.first) + '=' + QUrl::toPercentEncoding(f.second);
	}
	QNetworkRequest request{QUrl(ViewerQueueHost::ServerUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ControlTogether/%1").arg(QCoreApplication::applicationVersion()));
	request.setTransferTimeout(10000);
	const int place = places;
	QNetworkReply *reply = network->post(request, body);
	const bool new_code = action == QLatin1String("code");
	connect(reply, &QNetworkReply::finished, this, [this, reply, place, first, new_code] {
		reply->deleteLater();
		if(place != places)
			return;
		asking = false;
		if(!Waiting())
			return;
		if(want_code)
		{
			want_code = false;
			Post(QStringLiteral("code"), false);
			return;
		}
		const QJsonObject a = QJsonDocument::fromJson(reply->readAll()).object();
		int poll = qBound(1000, a.value(QStringLiteral("poll")).toInt(3000), 15000);
		if(a.isEmpty())
		{
			// No answer: the place stays a minute, ask again soon
			state[QStringLiteral("error")] = tr("The queue cannot be reached right now: %1").arg(reply->errorString());
			emit Changed();
			timer->start(5000);
			return;
		}
		state.remove(QStringLiteral("error"));
		if(new_code)
		{
			// Without one the place is as it was: the next look says how
			if(a.value(QStringLiteral("ok")).toBool())
			{
				state[QStringLiteral("code")] = a.value(QStringLiteral("code")).toString();
				state[QStringLiteral("twitch")] = false;
				state[QStringLiteral("name")] = name;
				emit Changed();
			}
			timer->start(poll);
			return;
		}
		if(!a.value(QStringLiteral("ok")).toBool())
		{
			const QString code = a.value(QStringLiteral("code")).toString();
			// Gone, closed to newcomers, full, or not in line any more: said, and asked no more
			state[QStringLiteral("state")] = code == QLatin1String("out") ? QStringLiteral("removed") : (code.isEmpty() ? QStringLiteral("gone") : code);
			state[QStringLiteral("error")] = a.value(QStringLiteral("error")).toString();
			emit Changed();
			if(code == QLatin1String("rate_limited"))
				timer->start(60000);
			else
				queue.clear();
			return;
		}
		if(first)
		{
			state[QStringLiteral("code")] = a.value(QStringLiteral("code")).toString();
			state[QStringLiteral("state")] = QStringLiteral("wait");
			emit Changed();
			Post(QStringLiteral("poll"), false);
			return;
		}
		const QJsonObject you = a.value(QStringLiteral("you")).toObject();
		const QJsonObject line = a.value(QStringLiteral("line")).toObject();
		const QJsonObject about = a.value(QStringLiteral("queue")).toObject();
		const QString now = you.value(QStringLiteral("state")).toString(QStringLiteral("wait"));
		state[QStringLiteral("state")] = now;
		state[QStringLiteral("code")] = you.value(QStringLiteral("code")).toString(state.value(QStringLiteral("code")).toString());
		state[QStringLiteral("place")] = you.value(QStringLiteral("place")).toInt();
		state[QStringLiteral("name")] = you.value(QStringLiteral("name")).toString();
		state[QStringLiteral("twitch")] = you.value(QStringLiteral("twitch")).toBool();
		state[QStringLiteral("newCode")] = you.value(QStringLiteral("new_code")).toBool();
		state[QStringLiteral("rights")] = you.value(QStringLiteral("rights")).toString();
		for(const QString &key : { QStringLiteral("host"), QStringLiteral("title"), QStringLiteral("twitch") })
			state[QStringLiteral("q_") + key] = about.value(key).toString();
		state[QStringLiteral("seats")] = about.value(QStringLiteral("seats")).toInt(1);
		state[QStringLiteral("round")] = about.value(QStringLiteral("round")).toInt();
		state[QStringLiteral("endsMs")] = about.value(QStringLiteral("ends")).toInt();
		state[QStringLiteral("count")] = about.value(QStringLiteral("count")).toInt();
		state[QStringLiteral("onlyTwitch")] = about.value(QStringLiteral("only_twitch")).toBool();
		state[QStringLiteral("chat")] = about.value(QStringLiteral("chat")).toBool(true);
		state[QStringLiteral("playing")] = line.value(QStringLiteral("playing")).toVariant();
		state[QStringLiteral("next")] = line.value(QStringLiteral("next")).toVariant();
		emit Changed();
		// Over: the card says why, and nothing more is asked. A place still asked for would be a new one to the
		// streamer's app once that has forgotten this turn (ViewerQueue::Trim), and called again
		if(now == QLatin1String("missed") || now == QLatin1String("done") || now == QLatin1String("removed"))
			return;
		const QString ticket = you.value(QStringLiteral("ticket")).toString();
		const QString invite = you.value(QStringLiteral("invite")).toString();
		if(now == QLatin1String("called") && !ticket.isEmpty() && !invite.isEmpty() && ticket != called_ticket)
		{
			turn_ticket = ticket;
			turn_invite = invite;
			turn_over = false;
			Call();
			// Left, or in another line, by who heard it
			if(place != places || !Waiting())
				return;
		}
		// Still asked while playing: the streamer's word says when the turn is over
		timer->start(now == QLatin1String("next") || now == QLatin1String("called") ? std::min(poll, 2000) : poll);
	});
}
