// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "livecontroller.h"
#include "keystore.h"
#include "livestream.h"
#include "settings.h"
#include "streamsession.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

namespace {

/** Twitch's own choice of the nearest ingest server, over TLS (ingest.twitch.tv/ingests, "Default"). */
const char kTwitchServer[] = "rtmps://ingest.global-contribute.live-video.net/app";
/** YouTube's own for its encrypted streams, as Studio shows it; each channel's key does the rest. */
const char kYouTubeServer[] = "rtmps://a.rtmps.youtube.com/live2";

struct Quality
{
	const char *name;
	int width;
	int height;
	int fps;
	/** What suits it, kbit/s: for the wide ones what Twitch recommends. */
	int kbps;
};

const Quality kQualities[] = {
	{ "720p30", 1280, 720, 30, 3000 },
	{ "720p60", 1280, 720, 60, 4500 },
	{ "1080p30", 1920, 1080, 30, 4500 },
	{ "1080p60", 1920, 1080, 60, 6000 },
};

/** Upright: seen on phones, whose services ask for 2500 to 4500 at 30 frames a second. */
const Quality kUprightQualities[] = {
	{ "720p30", 720, 1280, 30, 2500 },
	{ "1080p30", 1080, 1920, 30, 4000 },
	{ "1080p60", 1080, 1920, 60, 6000 },
};

constexpr int kAudioKbps = 160;

template<size_t N> const Quality &FindQuality(const Quality (&list)[N], const QString &name)
{
	for(const Quality &q : list)
	{
		if(name == QLatin1String(q.name))
			return q;
	}
	return list[0];
}

int Kbps(const QVariant &chosen, const Quality &q)
{
	const int kbps = chosen.toInt();
	return kbps > 0 ? std::clamp(kbps, 500, 20000) : q.kbps;
}

struct Key
{
	const char *name;
	QVariant default_value;
};

const Key kKeys[] = {
	// the wide picture, for every place that takes it; 0 kbit/s: what the quality calls for
	{ "quality", QStringLiteral("720p30") },
	{ "video_kbps", 0 },
	// and the upright one
	{ "upright_quality", QStringLiteral("1080p30") },
	{ "upright_kbps", 0 },
	// "friends" (the webcams above, the game below), "whole" (all of the game) or "game" (nothing else)
	{ "upright_layout", QStringLiteral("friends") },
	{ "upright_webcams", true },
	{ "upright_controllers", true },
	{ "upright_queue", true },
	{ "upright_chat", true },
	{ "upright_clear", true },
	// which part of the game shows where it is cut: its middle, percent, and how much closer
	{ "upright_x", 50 },
	{ "upright_y", 50 },
	{ "upright_zoom", 100 },
	// what goes into the stream
	{ "overlays", true },
	{ "voices", true },
	{ "own_mic", true },
	// percent, 0..200
	{ "game_level", 100 },
	{ "voices_level", 100 },
	{ "mic_level", 100 },
	// where the preview windows were: x,y,width,height
	{ "preview_wide_at", QString() },
	{ "preview_upright_at", QString() },
	// the others leave us out of their streams
	{ "leave_me_out", false },
};

} // namespace

LiveController::LiveController(Settings *settings, QObject *parent)
	: QObject(parent), settings(settings)
{
	for(const Key &k : kKeys)
	{
		QVariant v = settings->GetValue(QStringLiteral("live/%1").arg(QLatin1String(k.name)), k.default_value);
		// QSettings hands back text for everything it read from the file
		if(k.default_value.typeId() == QMetaType::Bool)
			v = v.toBool();
		else if(k.default_value.typeId() == QMetaType::Int)
			v = v.toInt();
		else
			v = v.toString();
		map.insert(QLatin1String(k.name), v);
	}
	LoadTargets();
	connect(&map, &QQmlPropertyMap::valueChanged, this, [this](const QString &key, const QVariant &value) {
		Store(key, value);
		Apply(key);
	});
	poll_timer.setInterval(500);
	connect(&poll_timer, &QTimer::timeout, this, &LiveController::Poll);
}

LiveController::~LiveController()
{
	Shutdown();
}

void LiveController::Shutdown()
{
	poll_timer.stop();
	live::Engine::Get().Stop();
}

void LiveController::set(const QString &key, const QVariant &value)
{
	if(map.value(key) == value)
		return;
	map.insert(key, value);
	Store(key, value);
	Apply(key);
}

void LiveController::Store(const QString &key, const QVariant &value)
{
	settings->SetValue(QStringLiteral("live/%1").arg(key), value);
	emit valuesChanged();
}

void LiveController::Apply(const QString &key)
{
	live::Engine &engine = live::Engine::Get();
	if(key.endsWith(QLatin1String("_level")))
	{
		engine.SetLevels(map.value("game_level").toInt(), map.value("voices_level").toInt(), map.value("mic_level").toInt());
	}
	else if((key == QLatin1String("voices") || key == QLatin1String("own_mic")) && session && told_session)
	{
		session->CoPlaySetLiveAudio(map.value("voices").toBool(), map.value("own_mic").toBool());
	}
	else if(key == QLatin1String("leave_me_out") && session)
	{
		session->CoPlaySetLeaveMeOut(map.value("leave_me_out").toBool());
	}
	else if(key.endsWith(QLatin1String("_kbps")) || key.endsWith(QLatin1String("quality")))
	{
		// What they take together
		emit placesChanged();
	}
}

// ------------------------------------------------------------------ the places

QString LiveController::KeyName(const QString &id)
{
	// "twitch" and "custom" are where the one key of 1.4.2 and earlier is
	return QStringLiteral("live-stream-key-") + id;
}

void LiveController::LoadTargets()
{
	const QString saved = settings->GetValue(QStringLiteral("live/places"), QString()).toString();
	targets.clear();
	for(const QJsonValue &v : QJsonDocument::fromJson(saved.toUtf8()).array())
	{
		const QJsonObject o = v.toObject();
		Target t;
		t.id = o.value(QStringLiteral("id")).toString();
		t.service = o.value(QStringLiteral("service")).toString();
		t.name = o.value(QStringLiteral("name")).toString();
		t.shape = o.value(QStringLiteral("shape")).toString() == QLatin1String("upright") ? QStringLiteral("upright") : QStringLiteral("wide");
		t.server = o.value(QStringLiteral("server")).toString();
		t.on = o.value(QStringLiteral("on")).toBool();
		if(!t.id.isEmpty() && !Find(t.id))
			targets.append(t);
	}
	if(!saved.isEmpty())
		return;
	// Up to 1.4.2 there was one: Twitch, or another service by its address
	const bool custom = settings->GetValue(QStringLiteral("live/service"), QString()).toString() == QLatin1String("custom");
	const QString server = settings->GetValue(QStringLiteral("live/server"), QString()).toString().trimmed();
	targets.append({ QStringLiteral("twitch"), QStringLiteral("twitch"), QStringLiteral("Twitch"), QStringLiteral("wide"), QString(), !custom });
	if(custom || !server.isEmpty())
	{
		const QString host = QUrl(server).host();
		targets.append({ QStringLiteral("custom"), QStringLiteral("other"), host.isEmpty() ? tr("My service") : host, QStringLiteral("wide"), server, custom });
	}
}

void LiveController::SaveTargets()
{
	QJsonArray list;
	for(const Target &t : std::as_const(targets))
	{
		list.append(QJsonObject{ { QStringLiteral("id"), t.id }, { QStringLiteral("service"), t.service }, { QStringLiteral("name"), t.name },
			{ QStringLiteral("shape"), t.shape }, { QStringLiteral("server"), t.server }, { QStringLiteral("on"), t.on } });
	}
	settings->SetValue(QStringLiteral("live/places"), QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));
	emit placesChanged();
}

LiveController::Target *LiveController::Find(const QString &id)
{
	for(Target &t : targets)
	{
		if(t.id == id)
			return &t;
	}
	return nullptr;
}

QVariantList LiveController::places() const
{
	QVariantList list;
	for(const Target &t : targets)
	{
		QVariantMap m;
		m["id"] = t.id;
		m["service"] = t.service;
		m["name"] = t.name;
		m["shape"] = t.shape;
		m["server"] = Server(t);
		m["on"] = t.on;
		m["keySaved"] = KeySaved(t.id);
		m["keyAt"] = settings->GetValue(QStringLiteral("live/%1_at").arg(KeyName(t.id)), 0).toLongLong();
		m["missing"] = Missing(t);
		list.append(m);
	}
	return list;
}

bool LiveController::HasShape(const QString &shape) const
{
	return std::any_of(targets.begin(), targets.end(), [&](const Target &t) { return t.on && t.shape == shape; });
}

bool LiveController::knowsUpright() const
{
	return std::any_of(targets.begin(), targets.end(), [](const Target &t) { return t.shape == QLatin1String("upright"); });
}

int LiveController::upload() const
{
	int sum = 0;
	for(const Target &t : targets)
	{
		if(t.on)
		{
			sum += kAudioKbps + (t.shape == QLatin1String("upright")
				? Kbps(map.value("upright_kbps"), FindQuality(kUprightQualities, map.value("upright_quality").toString()))
				: Kbps(map.value("video_kbps"), FindQuality(kQualities, map.value("quality").toString())));
		}
	}
	return sum;
}

QString LiveController::where() const
{
	QStringList names;
	for(const Target &t : targets)
	{
		if(t.on)
			names.append(t.name);
	}
	if(names.size() < 2)
		return names.value(0);
	const QString last = names.takeLast();
	return tr("%1 and %2").arg(names.join(QStringLiteral(", ")), last);
}

QString LiveController::Server(const Target &t) const
{
	if(t.service == QLatin1String("twitch"))
		return QString::fromLatin1(kTwitchServer);
	QString server = t.server.trimmed();
	if(server.isEmpty() && t.service == QLatin1String("youtube"))
		server = QString::fromLatin1(kYouTubeServer);
	return server;
}

QString LiveController::Missing(const Target &t) const
{
	const QString server = Server(t);
	if(!server.startsWith(QLatin1String("rtmp://"), Qt::CaseInsensitive) && !server.startsWith(QLatin1String("rtmps://"), Qt::CaseInsensitive))
		return server.isEmpty() ? tr("Needs its stream URL") : tr("Its stream URL must start with rtmp:// or rtmps://");
	// Another service may have the key in its address, or none
	if(t.service != QLatin1String("other") && !KeySaved(t.id))
		return tr("Needs its stream key");
	return QString();
}

QString LiveController::addPlace(const QString &service)
{
	const bool known = service == QLatin1String("twitch") || service == QLatin1String("youtube") || service == QLatin1String("tiktok");
	Target t;
	t.service = known ? service : QStringLiteral("other");
	const QString base = service == QLatin1String("twitch") ? QStringLiteral("Twitch") : service == QLatin1String("youtube") ? QStringLiteral("YouTube")
		: service == QLatin1String("tiktok") ? QStringLiteral("TikTok") : tr("My service");
	t.shape = service == QLatin1String("tiktok") ? QStringLiteral("upright") : QStringLiteral("wide");
	auto taken = [this](const QString &name) { return std::any_of(targets.begin(), targets.end(), [&](const Target &o) { return o.name == name; }); };
	t.name = base;
	for(int n = 2; taken(t.name); n++)
		t.name = QStringLiteral("%1 %2").arg(base).arg(n);
	// Never an id that had a key before: that one may be another account's
	t.id = !Find(t.service) && known && !KeySaved(t.service) ? t.service : QUuid::createUuid().toString(QUuid::Id128).left(12);
	targets.append(t);
	SaveTargets();
	return t.id;
}

void LiveController::setPlace(const QString &id, const QString &key, const QVariant &value)
{
	Target *t = Find(id);
	if(!t)
		return;
	const Target before = *t;
	if(key == QLatin1String("name") && !value.toString().trimmed().isEmpty())
		t->name = value.toString().trimmed().left(40);
	else if(key == QLatin1String("on"))
		t->on = value.toBool();
	else if(key == QLatin1String("shape"))
		t->shape = value.toString() == QLatin1String("upright") ? QStringLiteral("upright") : QStringLiteral("wide");
	else if(key == QLatin1String("server"))
		t->server = value.toString().trimmed();
	const Target now = *t;
	if(now.name == before.name && now.on == before.on && now.shape == before.shape && now.server == before.server)
		return;
	SaveTargets();
	if(!live())
		return;
	if(!now.on && before.on)
		live::Engine::Get().RemovePlace(id.toStdString());
	else if(now.on && (!before.on || now.shape != before.shape || now.server != before.server))
		Join(now);
	Poll();
}

void LiveController::removePlace(const QString &id)
{
	if(!Find(id))
		return;
	setPlace(id, QStringLiteral("on"), false);
	clearKey(id);
	targets.removeIf([&](const Target &t) { return t.id == id; });
	SaveTargets();
}

void LiveController::retry(const QString &id)
{
	const Target *t = Find(id);
	if(t && t->on && live())
		Join(*t);
	Poll();
}

bool LiveController::KeySaved(const QString &id) const
{
	// Only a note that there is one: asking the store itself could make it ask the player
	return settings->GetValue(QStringLiteral("live/%1_saved").arg(KeyName(id)), false).toBool()
		|| keys_in_memory.contains(KeyName(id));
}

QString LiveController::keyStore() const
{
	return keystore::StoreName();
}

QString LiveController::saveKey(const QString &id, const QString &key)
{
	const Target *t = Find(id);
	if(!t)
		return QString();
	const QString trimmed = key.trimmed();
	const QString name = KeyName(id);
	QString note;
	keys_in_memory.remove(name);
	if(trimmed.isEmpty())
	{
		keystore::Remove(name);
		settings->SetValue(QStringLiteral("live/%1_saved").arg(name), false);
	}
	else
	{
		QString error;
		const bool stored = keystore::Save(name, trimmed, &error);
		if(!stored)
		{
			note = error.isEmpty() || keystore::StoreName().isEmpty()
				? tr("This computer has no password store the app can use, so the key is kept only until the app quits.")
				: tr("The key could not be saved (%1), so it is kept only until the app quits.").arg(error);
			qCWarning(chiakiGui).noquote() << "Live: stream key kept in memory only:" << error;
			keys_in_memory.insert(name);
		}
		settings->SetValue(QStringLiteral("live/%1_saved").arg(name), stored);
		settings->SetValue(QStringLiteral("live/%1_at").arg(name), QDateTime::currentMSecsSinceEpoch());
	}
	emit placesChanged();
	// The old one did not work any more, say: this place connects with the new one, the others stay
	if(live() && t->on && !trimmed.isEmpty())
		Join(*t);
	return note;
}

void LiveController::clearKey(const QString &id)
{
	saveKey(id, QString());
}

bool LiveController::ToPlace(const Target &t, live::Place *place) const
{
	QString base = Server(t);
	while(base.endsWith(QLatin1Char('/')))
		base.chop(1);
	const QString key = KeySaved(t.id) ? keystore::Load(KeyName(t.id)) : QString();
	if(key.isEmpty() && t.service != QLatin1String("other"))
		return false;
	place->id = t.id.toStdString();
	place->url = (key.isEmpty() ? base : base + QLatin1Char('/') + key).toStdString();
	// Only where it goes: some services take the key as part of the address
	const QUrl url(base);
	place->shown_url = QStringLiteral("%1://%2%3").arg(url.scheme(), url.host(),
		url.port() > 0 ? QStringLiteral(":%1").arg(url.port()) : QString()).toStdString();
	place->shape = t.shape == QLatin1String("upright") ? live::Shape::Upright : live::Shape::Wide;
	return true;
}

void LiveController::Join(const Target &t)
{
	live::Place place;
	if(Missing(t).isEmpty() && ToPlace(t, &place))
		live::Engine::Get().SetPlace(place);
}

QSize LiveController::streamSize() const
{
	const Quality &q = FindQuality(kQualities, map.value("quality").toString());
	return QSize(q.width, q.height);
}

QSize LiveController::uprightSize() const
{
	const Quality &q = FindQuality(kUprightQualities, map.value("upright_quality").toString());
	return QSize(q.width, q.height);
}

int LiveController::defaultKbps() const
{
	return FindQuality(kQualities, map.value("quality").toString()).kbps;
}

int LiveController::uprightDefaultKbps() const
{
	return FindQuality(kUprightQualities, map.value("upright_quality").toString()).kbps;
}

bool LiveController::live() const
{
	return current_state == QLatin1String("connecting") || current_state == QLatin1String("live")
		|| current_state == QLatin1String("reconnecting");
}

QString LiveController::CaFile()
{
	const QByteArray forced = qgetenv("PSRPT_LIVE_CA_FILE");
	if(!forced.isEmpty())
		return QString::fromLocal8Bit(forced);
#if defined(Q_OS_MACOS)
	// Every Mac has it; the OpenSSL that FFmpeg uses would otherwise look in Homebrew's folder
	return QStringLiteral("/etc/ssl/cert.pem");
#elif defined(Q_OS_WIN)
	// Windows checks the server against its own certificate store
	return QString();
#else
	const char *candidates[] = {
		"/etc/ssl/certs/ca-certificates.crt", // Debian, Ubuntu, Arch, SteamOS
		"/etc/pki/tls/certs/ca-bundle.crt",   // Fedora, RHEL
		"/etc/ssl/ca-bundle.pem",             // openSUSE
		"/etc/ssl/cert.pem",                  // Alpine, others
	};
	for(const char *c : candidates)
	{
		if(QFile::exists(QString::fromLatin1(c)))
			return QString::fromLatin1(c);
	}
	return QString();
#endif
}

QString LiveController::start()
{
	if(live())
		return QString();
	if(!session)
		return tr("Going live works while you play.");

	live::Config config;
	QString missing;
	for(const Target &t : std::as_const(targets))
	{
		if(!t.on)
			continue;
		live::Place place;
		const QString needs = Missing(t);
		if(needs.isEmpty() && ToPlace(t, &place))
			config.places.push_back(place);
		else if(missing.isEmpty())
			missing = tr("%1: %2. Settings → Live streaming.").arg(t.name, needs.isEmpty() ? tr("its stream key could not be read, paste it again") : needs);
	}
	if(config.places.empty())
		return missing.isEmpty() ? tr("Switch on where to stream under Settings → Live streaming.") : missing;

	const Quality &wide_q = FindQuality(kQualities, map.value("quality").toString());
	const Quality &upright_q = FindQuality(kUprightQualities, map.value("upright_quality").toString());
	config.pictures[static_cast<int>(live::Shape::Wide)] = { wide_q.width, wide_q.height, wide_q.fps, Kbps(map.value("video_kbps"), wide_q) };
	config.pictures[static_cast<int>(live::Shape::Upright)] = { upright_q.width, upright_q.height, upright_q.fps, Kbps(map.value("upright_kbps"), upright_q) };
	config.audio_kbps = kAudioKbps;
	config.ca_file = CaFile().toStdString();

	live::Engine &engine = live::Engine::Get();
	engine.SetLevels(map.value("game_level").toInt(), map.value("voices_level").toInt(), map.value("mic_level").toInt());
	if(!engine.Start(config))
		return tr("The last stream is still ending. Try again in a moment.");
	// The voices go to the stream from now; the others see us as live once we are on air (Poll)
	session->CoPlaySetLiveAudio(map.value("voices").toBool(), map.value("own_mic").toBool());
	told_session = true;
	told_live = false;
	current_state = QStringLiteral("connecting");
	current_stats = QVariantMap();
	place_states = QVariantMap();
	emit statsChanged();
	poll_timer.start();
	return QString();
}

void LiveController::stop()
{
	live::Engine::Get().RequestStop();
	ForgetSession();
	Poll();
}

void LiveController::ForgetSession()
{
	if(session && told_session)
	{
		session->CoPlaySetLive(false);
		session->CoPlaySetLiveAudio(false, false);
	}
	told_session = false;
	told_live = false;
}

void LiveController::SetSession(StreamSession *new_session)
{
	if(session == new_session)
		return;
	// The picture and the sound of this session are what goes out: no session, no stream
	if(!new_session)
	{
		if(live())
			stop();
		session = nullptr;
		preview_wide = preview_upright = false;
		emit previewChanged();
		return;
	}
	// Another session in its place: the one that gets the console back after a lost
	// connection. The stream goes on with it.
	session = new_session;
	told_session = false;
	told_live = false;
	if(live())
	{
		session->CoPlaySetLiveAudio(map.value("voices").toBool(), map.value("own_mic").toBool());
		told_session = true;
		Poll();
	}

	// For trying it out without clicking (like COPLAY_TEST_CAMERA): PSRPT_LIVE_START=N goes
	// live a few seconds into a session and stops after N seconds (0: stays live)
	if(session && qEnvironmentVariableIsSet("PSRPT_LIVE_START"))
	{
		const int stay = qEnvironmentVariableIntValue("PSRPT_LIVE_START");
		qCInfo(chiakiGui) << "Live: PSRPT_LIVE_START is set, going live in 4 s";
		QTimer::singleShot(4000, this, [this, stay] {
			if(!session || live())
				return;
			const QString problem = start();
			if(!problem.isEmpty())
				qCWarning(chiakiGui).noquote() << "Live:" << problem;
			else if(stay > 0)
				QTimer::singleShot(stay * 1000, this, [this] { stop(); });
		});
	}
}

void LiveController::Poll()
{
	const live::Stats s = live::Engine::Get().GetStats();
	QVariantMap m;
	m["kbps"] = s.kbps;
	m["frames"] = static_cast<qulonglong>(s.frames);
	m["dropped"] = static_cast<qulonglong>(s.dropped);
	m["seconds"] = static_cast<qlonglong>(s.live_seconds);
	m["reconnects"] = s.reconnects;
	m["encoder"] = QString::fromStdString(s.encoder);
	m["error"] = QString::fromStdString(s.error);
	QVariantMap each;
	for(const live::PlaceStats &p : s.places)
	{
		QVariantMap one;
		one["state"] = QString::fromLatin1(live::StateName(p.state));
		one["error"] = QString::fromStdString(p.error);
		one["kbps"] = p.kbps;
		one["seconds"] = static_cast<qlonglong>(p.live_seconds);
		one["dropped"] = static_cast<qulonglong>(p.dropped);
		one["reconnects"] = p.reconnects;
		each[QString::fromStdString(p.id)] = one;
	}
	// Switched on, but it cannot join yet: it says what it needs
	if(s.state != live::State::Off && s.state != live::State::Failed)
	{
		for(const Target &t : std::as_const(targets))
		{
			if(t.on && !each.contains(t.id))
				each[t.id] = QVariantMap{ { "state", "missing" }, { "error", Missing(t) } };
		}
	}
	const QString state = QString::fromLatin1(live::StateName(s.state));
	const bool changed = state != current_state || m != current_stats || each != place_states;
	current_state = state;
	current_stats = m;
	place_states = each;
	if(s.state == live::State::Off || s.state == live::State::Failed)
	{
		poll_timer.stop();
		// It gave up by itself: the others should not see us as live any more
		ForgetSession();
	}
	else if(s.state == live::State::Live && session && told_session && !told_live)
	{
		// On air: now everybody sees it (and keeps seeing it while a lost connection is made again)
		session->CoPlaySetLive(true);
		told_live = true;
	}
	if(changed)
		emit statsChanged();
}
