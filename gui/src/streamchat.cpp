// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "streamchat.h"

#include "chatvoice.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <algorithm>

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

namespace
{

constexpr int kLookMs = 5000;        // how often TikNova is looked for while it is away
constexpr int kElsewhereMs = 10 * 60 * 1000;
constexpr int kTestMs = 25000;       // made-up messages go again
constexpr int kFeedMax = 1 << 20;    // a line of its feed is never longer: something else answers there

double Now()
{
	return static_cast<double>(QDateTime::currentMSecsSinceEpoch());
}

/** The settings and what they are when nobody chose; the picture's are chat.js' DEFAULTS. */
const struct { const char *key; bool unset; } kSwitches[] = {
	{ "signs", true }, { "events", true }, { "links", false }, { "join", true }, { "tiknova", true },
	{ "voice", false }, { "voice_stream", true }, { "voice_events", false },
};

/** How loud the voice is, percent. */
constexpr int kVoiceVolume = 80;

/** The window's own, as text. */
const struct { const char *key, *unset; } kTexts[] = { { "size", "0" }, { "window_at", "" } };

} // namespace

StreamChat::StreamChat(Keep keep, QObject *parent)
	: QObject(parent)
	, keep(std::move(keep))
	, network(new QNetworkAccessManager(this))
{
	for(const auto &s : kSwitches)
	{
		const QString key = QLatin1String(s.key);
		map.insert(key, this->keep.read ? this->keep.read(QStringLiteral("chat/") + key, s.unset).toBool() : s.unset);
	}
	for(const auto &s : kTexts)
	{
		const QString key = QLatin1String(s.key), unset = QLatin1String(s.unset);
		map.insert(key, this->keep.read ? this->keep.read(QStringLiteral("chat/") + key, unset).toString() : unset);
	}
	map.insert(QStringLiteral("voice_volume"), std::clamp(this->keep.read ? this->keep.read(QStringLiteral("chat/voice_volume"), kVoiceVolume).toInt() : kVoiceVolume, 0, 100));
	connect(&map, &QQmlPropertyMap::valueChanged, this, &StreamChat::set);

	parse = engine.globalObject().property(QStringLiteral("JSON")).property(QStringLiteral("parse"));
	module = engine.importModule(QStringLiteral(":/live/js/chat.mjs"));
	if(module.isError())
		qCWarning(chiakiGui).noquote() << "Chat: chat.js line" << module.property(QStringLiteral("lineNumber")).toInt() << module.toString();
	chat = module.property(QStringLiteral("StreamChat")).callAsConstructor({ engine.newObject() });
	if(chat.isError())
		qCWarning(chiakiGui).noquote() << "Chat:" << chat.toString();

	aloud = module.property(QStringLiteral("ReadAloud")).callAsConstructor({ chat });
	voice = new ChatVoice([this]() { return Call(aloud, "next", { SettingsJs(), Now() }).toString(); },
		[this](const int16_t *pcm, size_t frames, int rate) {
			// The level of the alerts' sounds (LiveAlerts, Gain())
			const double level = map.value(QStringLiteral("voice_volume")).toInt() / 100.0;
			if(voice_sink)
				voice_sink(pcm, frames, rate, static_cast<float>(level * level), map.value(QStringLiteral("voice_stream")).toBool());
		}, this);
	connect(voice, &ChatVoice::problemChanged, this, &StreamChat::voiceProblemChanged);

	soon.setSingleShot(true);
	soon.setInterval(100);
	connect(&soon, &QTimer::timeout, this, &StreamChat::messagesChanged);
	elsewhere.setSingleShot(true);
	elsewhere.setInterval(kElsewhereMs);
	connect(&elsewhere, &QTimer::timeout, this, &StreamChat::messagesChanged);
	look_timer.setSingleShot(true);
	connect(&look_timer, &QTimer::timeout, this, [this]() { LookForTiknova(first_port); });
}

StreamChat::~StreamChat()
{
	if(feed)
	{
		feed->disconnect(this);
		feed->abort();
	}
}

// ------------------------------------------------------------------ chat.js

QJSValue StreamChat::Call(QJSValue on, const char *what, const QJSValueList &arguments) const
{
	const QJSValue done = on.property(QLatin1String(what)).callWithInstance(on, arguments);
	if(done.isError())
		qCWarning(chiakiGui).noquote() << "Chat:" << what << "line" << done.property(QStringLiteral("lineNumber")).toInt() << done.toString();
	return done;
}

QJSValue StreamChat::Js(const QJsonObject &o) const
{
	return parse.call({ QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) });
}

QJSValue StreamChat::SettingsJs() const
{
	QJSValue s = engine.newObject();
	for(const auto &one : kSwitches)
		s.setProperty(QLatin1String(one.key), map.value(QLatin1String(one.key)).toBool());
	s.setProperty(QStringLiteral("blocked"), blocked);
	return s;
}

bool StreamChat::Take(const QJSValue &change)
{
	if(!change.isObject() || !Call(chat, "take", { change }).toBool())
		return false;
	Changed();
	const QJSValue added = change.property(QStringLiteral("add"));
	if(added.isObject())
		Came(added);
	return true;
}

void StreamChat::Came(const QJSValue &m)
{
	const auto text = [&m](const char *key) { return m.property(QLatin1String(key)).toString(); };
	if(text("from") != QLatin1String("twitch"))
		elsewhere.start();
	if(voice_sink && (wanted || window_open) && Call(aloud, "came", { m, SettingsJs() }).toBool())
		voice->Look();
	if(text("kind") != QLatin1String("say"))
		return;
	const QStringList badges = m.property(QStringLiteral("badges")).toVariant().toStringList();
	const QString code = Call(module, "joinCode", { m.property(QStringLiteral("text")) }).toString();
	const QString account = Call(module, "accountOf", { m }).toString();
	const bool counts = text("from") == QLatin1String("twitch") || map.value(QStringLiteral("join")).toBool();
	if(counts && !code.isEmpty() && !account.isEmpty())
		emit Joined(Join{ code, account, text("login").left(25), text("name").left(25), badges });
	if(!badges.contains(QLatin1String("broadcaster")))
		emit Wrote();
}

QString StreamChat::voiceProblem() const
{
	return voice->problem();
}

void StreamChat::Changed()
{
	messages_fresh = false;
	// Hidden, deleted by a moderator or switched off while it is being read
	if(voice->Busy() && (!map.value(QStringLiteral("voice")).toBool() || !Call(aloud, "still", { SettingsJs() }).toBool()))
		voice->Skip();
	if(!soon.isActive())
		soon.start();
}

QVariantList StreamChat::messages() const
{
	if(!messages_fresh)
	{
		messages_cache = Call(chat, "list", { shown_from }).toVariant().toList();
		messages_fresh = true;
	}
	return messages_cache;
}

QVariantList StreamChat::All() const
{
	return shown_from == QLatin1String("all") ? messages() : Call(chat, "list", { QStringLiteral("all") }).toVariant().toList();
}

void StreamChat::setFrom(const QString &from)
{
	if(from == shown_from)
		return;
	shown_from = from;
	messages_fresh = false;
	emit messagesChanged();
}

QVariantMap StreamChat::counts() const
{
	return Call(chat, "counts", {}).toVariant().toMap();
}

QVariantMap StreamChat::big() const
{
	const QJSValue m = chat.property(QStringLiteral("big"));
	if(!m.isObject())
		return QVariantMap();
	// As the stream may show it: links and blocked words are hidden in the big one too
	const QJSValue seen = Call(module, "onStream", { m, SettingsJs() });
	return seen.isObject() ? seen.toVariant().toMap() : QVariantMap();
}

QVariantList StreamChat::Picture(int max) const
{
	return Call(chat, "picture", { SettingsJs(), max }).toVariant().toList();
}

void StreamChat::hide(const QString &key, bool on)
{
	if(Call(chat, "hide", { key, on }).toBool())
		Changed();
}

void StreamChat::showBig(const QString &key)
{
	if(Call(chat, "showBig", { key }).toBool())
		Changed();
}

void StreamChat::clear()
{
	bool some = false;
	for(const char *from : { "twitch", "youtube", "tiktok" })
		some = Call(chat, "clear", { QLatin1String(from) }).toBool() || some;
	if(some)
		Changed();
}

void StreamChat::test()
{
	const QJSValue samples = Call(module, "samples", { Now(), engine.toScriptValue(QStringList { "twitch", "tiktok" }) });
	const int n = samples.property(QStringLiteral("length")).toInt();
	for(int i = 0; i < n; i++)
	{
		QTimer::singleShot(i * 900, this, [this, samples, i]() {
			QJSValue m = samples.property(static_cast<quint32>(i));
			// Each time its own number, so the test can be run again
			const QString id = QStringLiteral("s%1").arg(Call(chat, "number", {}).toInt());
			m.setProperty(QStringLiteral("id"), id);
			m.setProperty(QStringLiteral("key"), m.property(QStringLiteral("from")).toString() + QLatin1Char(':') + id);
			QJSValue change = engine.newObject();
			change.setProperty(QStringLiteral("add"), m);
			Take(change);
			// Not left among the real ones
			QTimer::singleShot(kTestMs, this, [this, from = m.property(QStringLiteral("from")), id]() {
				QJSValue gone = engine.newObject(), what = engine.newObject();
				what.setProperty(QStringLiteral("from"), from);
				what.setProperty(QStringLiteral("id"), id);
				gone.setProperty(QStringLiteral("gone"), what);
				Take(gone);
				if(Call(chat, "counts", {}).property(QStringLiteral("all")).toInt() == 0)
					elsewhere.stop();
			});
		});
	}
}

// ------------------------------------------------------------------ the settings

void StreamChat::set(const QString &key, const QVariant &value)
{
	for(const auto &s : kTexts)
	{
		if(key != QLatin1String(s.key))
			continue;
		const QString text = value.toString().left(60);
		map.insert(key, text);
		if(keep.write)
			keep.write(QStringLiteral("chat/") + key, text);
		return;
	}
	if(key == QLatin1String("voice_volume"))
	{
		const int volume = std::clamp(value.toInt(), 0, 100);
		map.insert(key, volume);
		if(keep.write)
			keep.write(QStringLiteral("chat/") + key, volume);
		return;
	}
	bool known = false;
	for(const auto &s : kSwitches)
		known = known || key == QLatin1String(s.key);
	if(!known)
		return;
	map.insert(key, value.toBool());
	if(keep.write)
		keep.write(QStringLiteral("chat/") + key, value.toBool());
	if(key == QLatin1String("tiknova"))
		Listen();
	emit valuesChanged();
	Changed();
}

void StreamChat::SetBlocked(const QString &words)
{
	if(words == blocked)
		return;
	blocked = words;
	Changed();
}

// ------------------------------------------------------------------ Twitch

void StreamChat::OnTwitchEvent(const QString &type, const QJsonObject &event)
{
	Take(Call(module, "readTwitch", { type, Js(event), Now(), Call(chat, "number", {}) }));
}

void StreamChat::SetTwitch(bool on, bool connecting, const QString &login, Sender sender)
{
	const bool same = on == twitch_on && connecting == twitch_connecting && login == twitch_login && !!sender == !!twitch_sender;
	twitch_on = on;
	twitch_connecting = connecting;
	twitch_login = login;
	twitch_sender = std::move(sender);
	if(same)
		return;
	// Logged out: what was read with the login goes with it
	if(!on && !connecting && Call(chat, "clear", { QStringLiteral("twitch") }).toBool())
		Changed();
	emit platformsChanged();
}

QVariantList StreamChat::platforms() const
{
	const auto one = [](const char *id, const char *name, const QString &state, const QString &line, bool writes) {
		return QVariantMap{ { QStringLiteral("id"), QLatin1String(id) }, { QStringLiteral("name"), QLatin1String(name) },
			{ QStringLiteral("state"), state }, { QStringLiteral("line"), line }, { QStringLiteral("writes"), writes } };
	};
	QVariantList out;
	out << one("twitch", "Twitch", twitch_on ? QStringLiteral("on") : twitch_connecting ? QStringLiteral("connecting") : QStringLiteral("off"),
		twitch_login, twitch_on && twitch_sender);
	out << one("tiktok", "TikTok", tiknova, QString(), false);
	return out;
}

bool StreamChat::ReadsJoins() const
{
	// Twitch while it is logged in: its connection comes back by itself, and the pages' code should not come and go with it
	return twitch_on || twitch_connecting || (tiknova == QLatin1String("on") && map.value(QStringLiteral("join")).toBool());
}

void StreamChat::send(const QString &text)
{
	const QString line = text.simplified().left(500);
	if(line.isEmpty())
		return;
	const auto say = [this](const QString &problem) {
		if(problem == last_problem)
			return;
		last_problem = problem;
		emit problemChanged();
	};
	if(!twitch_on || !twitch_sender)
	{
		say(tr("There is no chat the app can write in."));
		return;
	}
	QPointer<StreamChat> self(this);
	twitch_sender(line, [self, say](const QString &problem) {
		if(self)
			say(problem);
	});
}

// ------------------------------------------------------------------ TikTok, through TikNova on this computer

void StreamChat::SetWanted(bool on)
{
	wanted = on;
	Listen();
}

void StreamChat::setWindow(bool open)
{
	if(open == window_open)
		return;
	window_open = open;
	Listen();
	emit windowChanged();
}

/** Looks for TikNova and listens to it while there is somebody to read it, and lets go of it otherwise. */
void StreamChat::Listen()
{
	if((wanted || window_open) && map.value(QStringLiteral("tiknova")).toBool())
	{
		if(!feed && !look_timer.isActive())
			look_timer.start(0);
		return;
	}
	look_timer.stop();
	if(feed)
	{
		feed->disconnect(this);
		feed->abort();
		feed->deleteLater();
		feed.clear();
	}
	SetTiknova(QStringLiteral("off"));
}

void StreamChat::SetTiknova(const QString &state)
{
	if(state == tiknova)
		return;
	tiknova = state;
	emit platformsChanged();
}

/** Asks one port after the other for TikNova's list of overlays: other programs use 5000 too (AirPlay on a Mac). */
void StreamChat::LookForTiknova(int port)
{
	if(feed || !(wanted || window_open))
		return;
	if(port >= first_port + port_count)
	{
		SetTiknova(QStringLiteral("off"));
		look_timer.start(kLookMs);
		return;
	}
	QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/api/overlays").arg(port)));
	request.setTransferTimeout(1500);
	QNetworkReply *reply = network->get(request);
	feed = reply;
	connect(reply, &QNetworkReply::finished, this, [this, reply, port]() {
		reply->deleteLater();
		feed.clear();
		const QJsonDocument said = QJsonDocument::fromJson(reply->read(kFeedMax));
		const QJsonArray list = said.isArray() ? said.array() : said.object().value(QLatin1String("overlays")).toArray();
		const bool there = reply->error() == QNetworkReply::NoError && !list.isEmpty() && list.at(0).toObject().contains(QLatin1String("path"));
		if(there)
			ListenTo(port);
		else
			LookForTiknova(port + 1);
	});
}

void StreamChat::ListenTo(int port)
{
	QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/events").arg(port)));
	request.setRawHeader("Accept", "text/event-stream");
	feed_buffer.clear();
	QNetworkReply *reply = network->get(request);
	feed = reply;
	SetTiknova(QStringLiteral("connecting"));
	connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply]() {
		if(reply == feed && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200)
			SetTiknova(QStringLiteral("on"));
	});
	connect(reply, &QNetworkReply::readyRead, this, &StreamChat::OnFeed);
	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		// TikNova was closed, or dropped us: looked for again
		reply->deleteLater();
		if(reply != feed)
			return;
		feed.clear();
		SetTiknova(QStringLiteral("off"));
		look_timer.start(kLookMs);
	});
}

void StreamChat::OnFeed()
{
	if(!feed)
		return;
	feed_buffer += feed->readAll();
	for(int end; (end = static_cast<int>(feed_buffer.indexOf('\n'))) >= 0;)
	{
		const QByteArray line = feed_buffer.left(end).trimmed();
		feed_buffer.remove(0, end + 1);
		if(!line.startsWith("data:"))
			continue;
		const QJsonObject o = QJsonDocument::fromJson(line.mid(5).trimmed()).object();
		if(!o.isEmpty())
			Take(Call(module, "readTikTok", { Js(o), Now(), Call(chat, "number", {}) }));
	}
	if(feed_buffer.size() > kFeedMax)
		feed->abort();
}
