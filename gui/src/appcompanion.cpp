// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "appcompanion.h"

#include "clips.h"
#include "livealerts.h"
#include "livecontroller.h"
#include "liveemotes.h"
#include "livepreview.h"
#include "livescenes.h"
#include "presetsettings.h"
#include "qmlmainwindow.h"
#include "qmlsettings.h"
#include "streamchat.h"
#include "streamsession.h"
#include "twitchelements.h"
#include "websources.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QLocale>
#include <QQmlPropertyMap>
#include <QSysInfo>

#include <algorithm>
#include <cmath>

namespace {

/** As large as a phone or a tablet shows them. */
constexpr QSize kShotWide(640, 360);
constexpr QSize kShotUpright(270, 480);
constexpr int kSceneWidth = 320;
constexpr int kLookWidth = 240;
/** The room's messages a device gets; the app has them all. */
constexpr int kRoomChatMost = 60;

QString Str(const QVariantMap &m, const char *key) { return m.value(QLatin1String(key)).toString(); }

QJsonArray Copy(const QVariantList &list, const QStringList &keys)
{
	QJsonArray out;
	for(const QVariant &v : list)
	{
		const QVariantMap m = v.toMap();
		QJsonObject o;
		for(const QString &k : keys)
			o.insert(k, QJsonValue::fromVariant(m.value(k)));
		out.append(o);
	}
	return out;
}

/** One of the settings QML reads as `values.<key>`. */
QVariant Value(QObject *values, const QString &key)
{
	const auto *map = qobject_cast<QQmlPropertyMap *>(values);
	return map ? map->value(key) : QVariant();
}

int Percent(double value, double whole) { return static_cast<int>(std::lround(value * 100 / whole)); }

} // namespace

QString CompanionJpeg(const QImage &image, int width, int quality)
{
	if(image.isNull())
		return QString();
	const QImage small = image.width() > width ? image.scaledToWidth(width, Qt::SmoothTransformation) : image;
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	if(!small.convertToFormat(QImage::Format_RGB32).save(&buffer, "JPG", quality))
		return QString();
	return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
}

AppCompanion::AppCompanion(const Uses &a, QObject *parent)
	: QObject(parent)
	, app(a)
{
	automation.SetClips(app.clips);
	connect(&LivePreview::Get(), &LivePreview::changed, this, [this](int shape) {
		if(shape == 0 || shape == 1)
			shot_old[shape] = true;
	});
	// The pictures are as large as the stream is; that can be chosen anew
	connect(app.live, &LiveController::valuesChanged, this, &AppCompanion::WatchShots);
	connect(app.scenes, &LiveScenes::lookChanged, this, [this] {
		looks_kept = QJsonValue::Undefined;
		emit soon();
	});
	connect(app.emotes, &LiveEmotes::changed, this, [this] {
		emotes_kept = QJsonValue::Undefined;
		emote_pictures.clear();
	});
	// What a person beside the screen sees at the same moment
	connect(app.scenes, &LiveScenes::sceneChanged, this, &AppCompanion::soon);
	connect(app.live, &LiveController::placesChanged, this, &AppCompanion::soon);
	connect(app.alerts, &LiveAlerts::currentChanged, this, &AppCompanion::soon);
	connect(app.chat, &StreamChat::messagesChanged, this, &AppCompanion::soon);
	connect(app.clips, &Clips::keptChanged, this, &AppCompanion::soon);
	looks_kept = emotes_kept = QJsonValue::Undefined;
}

AppCompanion::~AppCompanion()
{
	LivePreview::Get().Unwatch(this, 0);
	LivePreview::Get().Unwatch(this, 1);
}

void AppCompanion::SetSession(StreamSession *new_session)
{
	session = new_session;
	automation.SetSession(new_session);
	emotes_kept = QJsonValue::Undefined;
	if(!new_session)
	{
		shot[0].clear();
		shot[1].clear();
	}
	else
	{
		connect(new_session, &StreamSession::CoPlayChanged, this, &AppCompanion::soon, Qt::UniqueConnection);
		connect(new_session, &StreamSession::CoPlayMediaChanged, this, &AppCompanion::soon, Qt::UniqueConnection);
		connect(new_session, &StreamSession::CoPlayChatChanged, this, &AppCompanion::soon, Qt::UniqueConnection);
		connect(new_session, &StreamSession::CoPlayQueueChanged, this, &AppCompanion::soon, Qt::UniqueConnection);
	}
	emit soon();
}

// ------------------------------------------------------------------ who is asking what

bool AppCompanion::Streams() const
{
	// Somebody who streams: there is a place to stream to, or a scene is up for OBS
	return session && (!app.live->places().isEmpty() || app.scenes->current() != QLatin1String("game"));
}

bool AppCompanion::StreamReady() const
{
	if(app.live->live() || app.scenes->current() != QLatin1String("game"))
		return true;
	// A place without its key is there from the start, for everybody; whoever streams with OBS signed in to Twitch
	const QVariantList places = app.live->places(), chats = app.chat->platforms();
	return std::any_of(places.begin(), places.end(), [](const QVariant &p) { return Str(p.toMap(), "missing").isEmpty(); })
		|| std::any_of(chats.begin(), chats.end(), [](const QVariant &p) { return Str(p.toMap(), "id") == QLatin1String("twitch") && !Str(p.toMap(), "line").isEmpty(); });
}

bool AppCompanion::Room() const { return session && session->IsCoPlayActive(); }
bool AppCompanion::Hosts() const { return session && session->IsCoPlayHosting(); }

bool AppCompanion::Queue() const
{
	return session && session->GetCoPlayQueue().value(QStringLiteral("allowed")).toBool();
}

QJsonObject AppCompanion::App() const
{
	QString name = app.settings->coplayName().trimmed();
	name = name.isEmpty() ? QSysInfo::machineHostName().section(QLatin1Char('.'), 0, 0) : tr("%1’s computer").arg(name);
	return { { QStringLiteral("name"), name }, { QStringLiteral("version"), QCoreApplication::applicationVersion() },
		{ QStringLiteral("device"), QStringLiteral("computer") } };
}

QStringList AppCompanion::Parts() const
{
	static const QStringList parts = { QStringLiteral("session"), QStringLiteral("live"), QStringLiteral("room"), QStringLiteral("roomchat"),
		QStringLiteral("queue"), QStringLiteral("alerts"), QStringLiteral("overlays"), QStringLiteral("display"), QStringLiteral("looks"), QStringLiteral("clips"),
		QStringLiteral("sound"), QStringLiteral("music"), QStringLiteral("device"), QStringLiteral("emotes"), QStringLiteral("chat") };
	return parts;
}

QJsonValue AppCompanion::Part(const QString &name)
{
	if(name == QLatin1String("session"))
		return SessionPart();
	if(name == QLatin1String("live"))
		return LivePart();
	if(name == QLatin1String("room"))
		return RoomPart();
	if(name == QLatin1String("roomchat"))
		return RoomChatPart();
	if(name == QLatin1String("queue"))
		return QueuePart();
	if(name == QLatin1String("alerts"))
		return AlertsPart();
	if(name == QLatin1String("overlays"))
		return OverlaysPart();
	if(name == QLatin1String("display"))
		return DisplayPart();
	if(name == QLatin1String("looks"))
		return LooksPart();
	if(name == QLatin1String("clips"))
		return ClipsPart();
	if(name == QLatin1String("sound"))
		return SoundPart();
	if(name == QLatin1String("music"))
		return MusicPart();
	if(name == QLatin1String("device"))
		return DevicePart();
	if(name == QLatin1String("emotes"))
		return EmotesPart();
	if(name == QLatin1String("chat"))
		return ChatPart();
	return QJsonValue::Null;
}

// ------------------------------------------------------------------ the parts

QJsonValue AppCompanion::SessionPart() const
{
	if(!session)
		return QJsonValue::Null;
	QJsonObject s;
	const bool room = Room();
	s.insert(QStringLiteral("role"), session->IsCoPlayGuest() ? QStringLiteral("guest") : room ? QStringLiteral("host") : QStringLiteral("alone"));
	QString title = session->IsCoPlayGuest() ? Str(session->GetCoPlayJoinedRoom(), "title") : session->GetCoPlayRoomTitle();
	const QString device = session->IsGameComputer() ? session->GetGameComputerName() : session->IsPcSource() ? session->GetPcSourceName() : session->GetNickname();
	s.insert(QStringLiteral("title"), title.isEmpty() ? device : title);
	s.insert(QStringLiteral("game"), session->GetCoPlayRoomGame());
	s.insert(QStringLiteral("source"), session->IsPcSource() || session->IsGameComputer() ? QStringLiteral("computer") : QStringLiteral("console"));
	if(room)
	{
		s.insert(QStringLiteral("mic"), QJsonObject { { QStringLiteral("on"), session->GetCoPlayVoiceOn() && !session->GetCoPlayMicMuted() } });
		if(session->GetCoPlayCameraSupported())
			s.insert(QStringLiteral("camera"), QJsonObject { { QStringLiteral("on"), session->GetCoPlayCameraOn() } });
	}
	return s;
}

QJsonValue AppCompanion::LivePart() const
{
	if(!Streams())
		return QJsonValue::Null;
	QJsonObject l;
	l.insert(QStringLiteral("on"), app.live->live());
	l.insert(QStringLiteral("ready"), StreamReady());
	l.insert(QStringLiteral("seconds"), app.live->live() ? app.live->stats().value(QStringLiteral("seconds")).toLongLong() : 0);
	const int viewers = app.elements->data().value(QStringLiteral("viewers"), -1).toInt();
	if(viewers >= 0)
		l.insert(QStringLiteral("viewers"), viewers);
	const bool wide = app.live->wide(), upright = app.live->upright();
	l.insert(QStringLiteral("wide"), wide || !upright);
	l.insert(QStringLiteral("upright"), upright);
	l.insert(QStringLiteral("scene"), app.scenes->shown());
	l.insert(QStringLiteral("scenes"), Copy(app.scenes->scenes(), { QStringLiteral("id"), QStringLiteral("name") }));
	QJsonArray places;
	const QVariantMap states = app.live->placeStates();
	for(const QVariant &v : app.live->places())
	{
		const QVariantMap p = v.toMap();
		const QVariantMap now = states.value(Str(p, "id")).toMap();
		const QString state = Str(now, "state");
		QJsonObject o;
		o.insert(QStringLiteral("id"), Str(p, "id"));
		o.insert(QStringLiteral("platform"), Str(p, "service"));
		o.insert(QStringLiteral("name"), Str(p, "name"));
		o.insert(QStringLiteral("on"), p.value(QStringLiteral("on")).toBool());
		o.insert(QStringLiteral("state"), state == QLatin1String("live") ? QStringLiteral("live") : state == QLatin1String("connecting") ? QStringLiteral("starting")
			: state == QLatin1String("reconnecting") ? QStringLiteral("again") : QStringLiteral("off"));
		const QString missing = Str(p, "missing");
		const QString problem = !Str(now, "error").isEmpty() ? Str(now, "error") : p.value(QStringLiteral("on")).toBool() ? missing : QString();
		if(!problem.isEmpty())
			o.insert(QStringLiteral("problem"), problem);
		if(viewers >= 0 && Str(p, "service") == QLatin1String("twitch") && state == QLatin1String("live"))
			o.insert(QStringLiteral("viewers"), viewers);
		places.append(o);
	}
	l.insert(QStringLiteral("places"), places);
	return l;
}

QJsonValue AppCompanion::RoomPart()
{
	if(!Room())
		return QJsonValue::Null;
	const bool host = Hosts();
	// The host's has everything already, in the words of docs/automation.md
	QJsonObject r;
	const QJsonObject status = host ? automation.Status() : QJsonObject();
	if(host)
	{
		for(const char *key : { "mode", "joinPolicy", "locked", "maxGuests" })
			r.insert(QLatin1String(key), status.value(QLatin1String(key)));
		r.insert(QStringLiteral("code"), session->GetCoPlayRoomCode());
		const QString link = !session->GetCoPlayRoomLink().isEmpty() ? session->GetCoPlayRoomLink()
			: !session->GetCoPlayInviteWeb().isEmpty() ? session->GetCoPlayInviteWeb() : session->GetCoPlayInviteShown();
		r.insert(QStringLiteral("link"), link);
		r.insert(QStringLiteral("eachTheirOwn"), session->IsPcSource() || session->IsGameComputer());
	}
	else
		r.insert(QStringLiteral("mode"), QStringList { QStringLiteral("together"), QStringLiteral("one-at-a-time"), QStringLiteral("only-me"),
			QStringLiteral("each-their-own") }.value(session->GetCoPlayMixMode(), QStringLiteral("together")));

	const QVariantMap c = session->GetCoPlayControl();
	const qint64 turn_ms = c.value(QStringLiteral("turnMs")).toLongLong();
	const bool paused = c.value(QStringLiteral("paused")).toBool();
	qint64 left = c.value(QStringLiteral("leftMs")).toLongLong();
	if(!paused)
		left = std::max<qint64>(0, left - (QDateTime::currentMSecsSinceEpoch() - c.value(QStringLiteral("at")).toLongLong()));
	auto slot = [&c](const char *key) {
		const int n = c.value(QLatin1String(key), -1).toInt();
		return n < 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(n);
	};
	r.insert(QStringLiteral("control"), QJsonObject {
		{ QStringLiteral("policy"), QStringList { QStringLiteral("pick-up"), QStringLiteral("host-decides"), QStringLiteral("turns") }
			.value(c.value(QStringLiteral("policy")).toInt(), QStringLiteral("pick-up")) },
		{ QStringLiteral("holder"), slot("holder") }, { QStringLiteral("next"), slot("next") },
		{ QStringLiteral("turnSeconds"), turn_ms / 1000 },
		{ QStringLiteral("leftSeconds"), turn_ms > 0 ? QJsonValue((left + 999) / 1000) : QJsonValue(QJsonValue::Null) },
		{ QStringLiteral("paused"), paused } });

	QJsonArray players;
	for(const QVariant &v : session->GetCoPlayPlayers())
	{
		const QVariantMap p = v.toMap();
		const bool you = p.value(QStringLiteral("you")).toBool();
		if(you)
			r.insert(QStringLiteral("me"), p.value(QStringLiteral("slot")).toInt());
		QJsonObject o;
		o.insert(QStringLiteral("slot"), p.value(QStringLiteral("slot")).toInt());
		const QString name = Str(p, "name").trimmed();
		o.insert(QStringLiteral("name"), !name.isEmpty() ? name : you ? tr("You") : tr("Player %1").arg(p.value(QStringLiteral("slot")).toInt() + 1));
		o.insert(QStringLiteral("host"), p.value(QStringLiteral("host")).toBool());
		o.insert(QStringLiteral("canPlay"), p.value(QStringLiteral("canControl")).toBool());
		o.insert(QStringLiteral("inControl"), p.value(QStringLiteral("inControl")).toBool());
		o.insert(QStringLiteral("web"), p.value(QStringLiteral("web")).toBool());
		o.insert(QStringLiteral("voice"), p.value(QStringLiteral("voice")).toBool() && !p.value(QStringLiteral("muted")).toBool());
		o.insert(QStringLiteral("silenced"), p.value(QStringLiteral("silenced")).toBool());
		o.insert(QStringLiteral("camBlocked"), p.value(QStringLiteral("camBlocked")).toBool());
		o.insert(QStringLiteral("mutedHere"), p.value(QStringLiteral("mutedHere")).toBool());
		// In steps: it moves with every packet, and nobody reads it that closely
		const int rtt = p.value(QStringLiteral("rttMs")).toInt();
		if(rtt > 0)
			o.insert(QStringLiteral("rttMs"), std::max(5, (rtt + 5) / 10 * 10));
		players.append(o);
	}
	r.insert(QStringLiteral("players"), players);
	r.insert(QStringLiteral("waiting"), status.value(QLatin1String("waiting")).toArray());
	return r;
}

QJsonValue AppCompanion::RoomChatPart() const
{
	if(!Room())
		return QJsonValue::Null;
	QJsonArray out;
	const QVariantList all = session->GetCoPlayChat();
	for(qsizetype i = std::max<qsizetype>(0, all.size() - kRoomChatMost); i < all.size(); i++)
	{
		const QVariantMap m = all[i].toMap();
		if(m.value(QStringLiteral("failed")).toBool())
			continue;
		QJsonObject o { { QStringLiteral("key"), Str(m, "key") }, { QStringLiteral("name"), Str(m, "name") }, { QStringLiteral("text"), Str(m, "text") } };
		if(m.value(QStringLiteral("you")).toBool())
			o.insert(QStringLiteral("mine"), true);
		if(m.value(QStringLiteral("deleted")).toBool())
			o.insert(QStringLiteral("gone"), true);
		out.append(o);
	}
	return out;
}

QJsonValue AppCompanion::QueuePart() const
{
	if(!Room())
		return QJsonValue::Null;
	const QVariantMap q = session->GetCoPlayQueue();
	// A guest has it only where the host gave it to them
	if(!Hosts() && !q.value(QStringLiteral("allowed")).toBool())
		return QJsonValue::Null;
	QJsonObject o;
	for(const char *key : { "on", "allowed", "why", "error", "link", "seats", "seatsMost", "turnMinutes", "subscribersFirst", "skipAbsent", "twitchOnly",
			"open", "round", "roundLeft" })
		o.insert(QLatin1String(key), QJsonValue::fromVariant(q.value(QLatin1String(key))));
	const QStringList entry { QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("place"), QStringLiteral("sub"), QStringLiteral("ready"),
		QStringLiteral("away"), QStringLiteral("from") };
	o.insert(QStringLiteral("playing"), Copy(q.value(QStringLiteral("playing")).toList(), entry));
	o.insert(QStringLiteral("line"), Copy(q.value(QStringLiteral("line")).toList(), entry));
	return o;
}

QJsonValue AppCompanion::AlertsPart() const
{
	if(!Streams())
		return QJsonValue::Null;
	const QVariantMap a = app.alerts->showing() && app.alerts->current().isEmpty() ? app.alerts->currentUpright() : app.alerts->current();
	QString words;
	if(!a.isEmpty())
	{
		const QString name = Str(a, "name"), what = !Str(a, "title").isEmpty() ? Str(a, "title") : Str(a, "label");
		words = name.isEmpty() ? what : what.isEmpty() ? name : QStringLiteral("%1 · %2").arg(name, what);
	}
	return QJsonObject { { QStringLiteral("now"), words }, { QStringLiteral("waiting"), std::max(0, app.alerts->pending() - (a.isEmpty() ? 0 : 1)) },
		{ QStringLiteral("paused"), app.alerts->paused() }, { QStringLiteral("kinds"), Copy(app.alerts->kinds(), { QStringLiteral("id"), QStringLiteral("name") }) } };
}

QJsonValue AppCompanion::OverlaysPart() const
{
	if(!session)
		return QJsonValue::Null;
	QJsonArray out;
	auto add = [&out](const QString &id, const QString &name, const QString &sub, bool on, const QString &group) {
		QJsonObject o { { QStringLiteral("id"), id }, { QStringLiteral("name"), name }, { QStringLiteral("on"), on }, { QStringLiteral("group"), group } };
		if(!sub.isEmpty())
			o.insert(QStringLiteral("sub"), sub);
		out.append(o);
	};
	if(Streams())
	{
		const QString viewers = tr("For your viewers");
		add(QStringLiteral("live:overlays"), tr("Names and webcams"), tr("The display of your own game picture, on the stream too"),
			Value(app.live->valuesObject(), QStringLiteral("overlays")).toBool(), viewers);
		for(const QVariant &v : app.elements->elements())
		{
			const QVariantMap e = v.toMap();
			const QString id = Str(e, "id");
			add(QStringLiteral("element:") + id, Str(e, "name"), Str(e, "what"), Value(app.elements->valuesObject(), id + QStringLiteral("_show")).toBool(), viewers);
		}
		if(app.live->upright())
			add(QStringLiteral("live:upright_chat"), tr("Chat on the upright stream"), tr("Clear of TikTok’s own buttons and its own chat"),
				Value(app.live->valuesObject(), QStringLiteral("upright_chat")) != QVariant(false), viewers);
		for(int row = 0; row < app.sources->rowCount(); row++)
		{
			const QModelIndex at = app.sources->index(row);
			const QString name = app.sources->data(at, WebSources::NameRole).toString();
			add(QStringLiteral("source:") + app.sources->data(at, WebSources::IdRole).toString(), name.isEmpty() ? tr("Browser source") : name, QString(),
				app.sources->data(at, WebSources::OnRole).toBool(), tr("Your browser sources"));
		}
	}
	if(Room() && !session->GetPictureOff())
	{
		const std::pair<const char *, QString> shown[] = { { "players_show", tr("Players") }, { "cams_show", tr("Webcams in a corner") },
			{ "pads_show", tr("Everybody’s controller") }, { "combined_show", tr("The console’s controller") }, { "notices", tr("Joins and leaves") },
			{ "entrances", tr("Entrances") }, { "chat", tr("New chat messages") } };
		for(const auto &h : shown)
			add(QStringLiteral("hud:") + QLatin1String(h.first), h.second, QString(), app.hud->getBool(QLatin1String(h.first)), tr("On your own game picture"));
	}
	return out.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(out);
}

QJsonValue AppCompanion::DisplayPart() const
{
	if(!Room() || session->GetPictureOff())
		return QJsonValue::Null;
	return QJsonObject { { QStringLiteral("presets"), QJsonArray::fromStringList(app.hud->presets()) }, { QStringLiteral("now"), app.hud->active() } };
}

QJsonValue AppCompanion::LooksPart()
{
	if(!Streams())
		return QJsonValue::Null;
	if(!looks_kept.isUndefined())
		return looks_kept;
	auto entry = [](const QString &id, const QString &name, const QVariantMap &colors) {
		return QJsonObject { { QStringLiteral("id"), id }, { QStringLiteral("name"), name }, { QStringLiteral("from"), Str(colors, "accent") },
			{ QStringLiteral("to"), Str(colors, "accent2") } };
	};
	QJsonArray list { entry(QString(), tr("The app’s own"), QVariantMap { { QStringLiteral("accent"), QStringLiteral("#8c52ff") }, { QStringLiteral("accent2"), QStringLiteral("#f0469b") } }) };
	for(const QVariant &v : app.scenes->looks())
	{
		const QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("locked")).toBool())
			continue;
		QJsonObject o = entry(Str(m, "id"), Str(m, "name"), m.value(QStringLiteral("colors")).toMap());
		const QString file = Str(m, "preview");
		if(!file.isEmpty())
		{
			QImageReader reader(file);
			const QString picture = CompanionJpeg(reader.read(), kLookWidth, 72);
			if(!picture.isEmpty())
				o.insert(QStringLiteral("pic"), picture);
		}
		list.append(o);
	}
	looks_kept = QJsonObject { { QStringLiteral("now"), app.scenes->look() }, { QStringLiteral("list"), list } };
	return looks_kept;
}

QJsonValue AppCompanion::ClipsPart() const
{
	QJsonArray kept;
	const QDate today = QDate::currentDate();
	for(const QVariant &v : app.clips->kept())
	{
		const QVariantMap m = v.toMap();
		const QDateTime made = QDateTime::fromMSecsSinceEpoch(m.value(QStringLiteral("made")).toLongLong());
		kept.append(QJsonObject { { QStringLiteral("id"), Str(m, "id") }, { QStringLiteral("game"), Str(m, "game") },
			{ QStringLiteral("seconds"), m.value(QStringLiteral("seconds")).toInt() }, { QStringLiteral("people"), Str(m, "people") },
			{ QStringLiteral("when"), made.date() == today ? QLocale().toString(made.time(), QLocale::ShortFormat) : QLocale().toString(made.date(), QLocale::ShortFormat) } });
	}
	QJsonArray lengths;
	for(int s : app.clips->lengths())
		lengths.append(s);
	return QJsonObject { { QStringLiteral("wanted"), app.clips->wanted() }, { QStringLiteral("seconds"), app.clips->seconds() }, { QStringLiteral("lengths"), lengths },
		{ QStringLiteral("saving"), app.clips->saving() }, { QStringLiteral("here"), !session.isNull() }, { QStringLiteral("kept"), kept } };
}

QJsonValue AppCompanion::SoundPart() const
{
	auto level = [](const char *id, const QString &name, int value) {
		return QJsonObject { { QStringLiteral("id"), QLatin1String(id) }, { QStringLiteral("name"), name }, { QStringLiteral("value"), value } };
	};
	QJsonArray out { level("game", tr("Game"), Percent(app.settings->audioVolume(), 128)) };
	if(Room())
	{
		out.append(level("voices", tr("Friends’ voices"), app.settings->coplayVoiceVolume() / 2));
		out.append(level("music", tr("Music in the room"), app.settings->coplayMusicVolume()));
	}
	if(Streams())
		out.append(level("alerts", tr("Alerts"), Value(app.alerts->valuesObject(), QStringLiteral("sound_volume")).toInt()));
	return out;
}

QJsonValue AppCompanion::MusicPart() const
{
	if(!Room())
		return QJsonValue::Null;
	const QVariantMap now = session->GetCoPlayMusicNow();
	const QVariantList tracks = session->GetCoPlayMusicTracks();
	if(now.value(QStringLiteral("kind")).toInt() == 0 && tracks.isEmpty())
		return QJsonValue::Null;
	QJsonObject m;
	m.insert(QStringLiteral("title"), Str(now, "title"));
	m.insert(QStringLiteral("by"), !Str(now, "artist").isEmpty() ? Str(now, "artist") : Str(now, "djName"));
	m.insert(QStringLiteral("playing"), now.value(QStringLiteral("playing")).toBool());
	const bool mine = session->GetCoPlayMusicFiles() || (Hosts() && !tracks.isEmpty());
	m.insert(QStringLiteral("mayPlay"), mine || now.value(QStringLiteral("guestsControl")).toBool() || now.value(QStringLiteral("mine")).toBool());
	m.insert(QStringLiteral("current"), session->GetCoPlayMusicCurrent());
	QJsonArray list;
	for(qsizetype i = 0; i < std::min<qsizetype>(tracks.size(), 300); i++)
	{
		const QVariantMap t = tracks[i].toMap();
		list.append(QJsonObject { { QStringLiteral("index"), static_cast<int>(i) }, { QStringLiteral("title"), !Str(t, "title").isEmpty() ? Str(t, "title") : Str(t, "file") },
			{ QStringLiteral("by"), Str(t, "artist") } });
	}
	m.insert(QStringLiteral("tracks"), list);
	return m;
}

QJsonValue AppCompanion::DevicePart() const
{
	if(!session)
		return QJsonValue::Null;
	QJsonObject d;
	d.insert(QStringLiteral("name"), session->IsGameComputer() ? session->GetGameComputerName() : session->IsPcSource() ? session->GetPcSourceName() : session->GetNickname());
	if(!session->GetPictureOff())
	{
		const QmlMainWindow::VideoMode mode = app.window->videoMode();
		d.insert(QStringLiteral("picture"), mode == QmlMainWindow::VideoMode::Zoom ? QStringLiteral("zoom")
			: mode == QmlMainWindow::VideoMode::Stretch ? QStringLiteral("stretch") : QStringLiteral("fit"));
		d.insert(QStringLiteral("fullscreen"), app.window->windowState() == Qt::WindowFullScreen);
		d.insert(QStringLiteral("stats"), app.settings->showStreamStats());
	}
	d.insert(QStringLiteral("asleep"), session->GetCoPlayConsoleAsleep());
	QJsonArray numbers;
	auto number = [&numbers](const char *id, const QString &name, const QString &value) {
		numbers.append(QJsonObject { { QStringLiteral("id"), QLatin1String(id) }, { QStringLiteral("name"), name }, { QStringLiteral("value"), value } });
	};
	if(session->GetConnected())
	{
		number("rate", tr("Bit rate"), tr("%1 Mbit/s").arg(session->GetMeasuredBitrate(), 0, 'f', 1));
		const double loss = session->GetAveragePacketLoss();
		number("loss", tr("Lost on the way"), QStringLiteral("%1 %").arg(std::isfinite(loss) ? loss * 100 : 0.0, 0, 'f', 1));
		number("dropped", tr("Pictures left out"), QString::number(app.window->droppedFrames()));
	}
	d.insert(QStringLiteral("numbers"), numbers);
	return d;
}

QJsonValue AppCompanion::EmotesPart()
{
	if(!Room())
		return QJsonValue::Null;
	const QStringList packs = session->coplayEmotePacks();
	if(!emotes_kept.isUndefined() && packs == emotes_of)
		return emotes_kept;
	emotes_of = packs;
	QJsonArray out;
	auto add = [&](const QString &pack, const QString &pack_name, int index, const QString &id, const QString &name) {
		out.append(QJsonObject { { QStringLiteral("pack"), pack }, { QStringLiteral("packName"), pack_name }, { QStringLiteral("index"), index },
			{ QStringLiteral("id"), id }, { QStringLiteral("name"), name } });
	};
	for(const QString &pack : packs)
	{
		if(pack == QLatin1String(coplay::kFreeEmotePack))
		{
			const std::pair<const char *, QString> free[] = { { "gg", tr("GG") }, { "laugh", tr("Haha") }, { "fire", tr("Fire") }, { "heart", tr("Heart") },
				{ "wow", tr("Wow") }, { "thumbs", tr("Thumbs up") }, { "clap", tr("Applause") }, { "shock", tr("Shock") } };
			int i = 0;
			for(const auto &e : free)
				add(pack, tr("Free"), i++, QLatin1String(e.first), e.second);
			continue;
		}
		const QJsonObject data = QJsonDocument::fromJson(app.emotes->dataJson(pack).toUtf8()).object();
		int i = 0;
		for(const QJsonValue &v : data.value(QLatin1String("emotes")).toArray())
			add(pack, data.value(QLatin1String("name")).toString(), i++, v.toObject().value(QLatin1String("id")).toString(), v.toObject().value(QLatin1String("name")).toString());
	}
	emotes_kept = out;
	return emotes_kept;
}

QJsonValue AppCompanion::ChatPart() const
{
	// Nobody streams and nobody wrote: no page for it
	const QVariantMap counts = app.chat->counts();
	const QVariantList platforms = app.chat->platforms();
	const bool comes = std::any_of(platforms.begin(), platforms.end(), [](const QVariant &p) { return Str(p.toMap(), "state") != QLatin1String("off"); });
	if(!session || (!comes && counts.value(QStringLiteral("all")).toInt() == 0))
		return QJsonValue::Null;
	// To send a viewer the way into the line
	const QVariantMap queue = session->GetCoPlayQueue();
	const QString link = Queue() && queue.value(QStringLiteral("on")).toBool() ? Str(queue, "link") : QString();
	return QJsonObject { { QStringLiteral("counts"), QJsonObject::fromVariantMap(counts) }, { QStringLiteral("big"), Str(app.chat->big(), "key") },
		{ QStringLiteral("problem"), app.chat->problem() }, { QStringLiteral("link"), link },
		{ QStringLiteral("platforms"), Copy(platforms, { QStringLiteral("id"), QStringLiteral("name"), QStringLiteral("state"), QStringLiteral("writes") }) } };
}

QJsonValue AppCompanion::Chat()
{
	return session ? QJsonArray::fromVariantList(app.chat->All()) : QJsonArray();
}

// ------------------------------------------------------------------ pictures

QStringList AppCompanion::Pictures(const QString &see) const
{
	QStringList out;
	if(see == QLatin1String("shots"))
		return { QStringLiteral("shot.wide"), QStringLiteral("shot.upright") };
	if(see == QLatin1String("scenes") && Streams())
	{
		for(const QVariant &s : app.scenes->scenes())
			out.append(QStringLiteral("scene.") + Str(s.toMap(), "id"));
	}
	else if(see == QLatin1String("emotes"))
	{
		for(const QJsonValue &v : emotes_kept.toArray())
			out.append(QStringLiteral("emote.%1.%2").arg(v.toObject().value(QLatin1String("pack")).toString()).arg(v.toObject().value(QLatin1String("index")).toInt()));
	}
	return out;
}

QString AppCompanion::Picture(const QString &name)
{
	if(name.startsWith(QLatin1String("shot.")))
	{
		const int shape = name == QLatin1String("shot.upright") ? 1 : 0;
		if(!session || (shape == 1 && !app.live->upright()))
			return QString();
		if(shot_old[shape])
		{
			shot_old[shape] = false;
			shot[shape] = CompanionJpeg(LivePreview::Get().Image(shape), shape == 1 ? kShotUpright.width() : kShotWide.width(), 70);
		}
		return shot[shape];
	}
	if(name.startsWith(QLatin1String("scene.")))
	{
		const QString id = name.mid(6);
		// The game's own picture is there already, for the scenes that show it
		return id == QLatin1String("game") ? Str(app.scenes->data(), "gamePicture") : scene_pictures.value(id);
	}
	if(name.startsWith(QLatin1String("emote.")))
	{
		const auto kept = emote_pictures.constFind(name);
		if(kept != emote_pictures.constEnd())
			return kept.value();
		for(const QJsonValue &v : emotes_kept.toArray())
		{
			const QJsonObject e = v.toObject();
			const QString pack = e.value(QLatin1String("pack")).toString(), id = e.value(QLatin1String("id")).toString();
			if(QStringLiteral("emote.%1.%2").arg(pack).arg(e.value(QLatin1String("index")).toInt()) != name)
				continue;
			const QByteArray svg = app.emotes->Picture(pack, id);
			if(!svg.isEmpty())
				emote_pictures.insert(name, QStringLiteral("data:image/svg+xml;base64,") + QString::fromLatin1(svg.toBase64()));
			else
				app.emotes->want(pack);
			return emote_pictures.value(name);
		}
	}
	return QString();
}

void AppCompanion::Seen(const QStringList &see)
{
	shots_wanted = see.contains(QStringLiteral("shots"));
	WatchShots();
	const bool scenes = see.contains(QStringLiteral("scenes"));
	if(scenes != scenes_wanted)
	{
		scenes_wanted = scenes;
		emit scenesWantedChanged();
	}
}

void AppCompanion::WatchShots()
{
	LivePreview &preview = LivePreview::Get();
	// While nobody looks nothing is drawn for it
	if(!shots_wanted)
	{
		preview.Unwatch(this, 0);
		preview.Unwatch(this, 1);
		return;
	}
	preview.Watch(this, 0, app.live->streamSize(), kShotWide);
	if(app.live->upright())
		preview.Watch(this, 1, app.live->uprightSize(), kShotUpright);
	else
		preview.Unwatch(this, 1);
}

void AppCompanion::takeScene(const QString &id, const QVariant &image)
{
	const QString picture = CompanionJpeg(image.value<QImage>(), kSceneWidth, 72);
	if(picture.isEmpty() || scene_pictures.value(id) == picture)
		return;
	scene_pictures.insert(id, picture);
	emit soon();
}

// ------------------------------------------------------------------ presses

QStringList AppCompanion::Can() const
{
	QStringList can;
	auto add = [&can](std::initializer_list<const char *> list) {
		for(const char *what : list)
			can.append(QLatin1String(what));
	};
	add({ "clips-on", "clips-length", "clip-remove", "volume" });
	if(!session)
		return can;
	add({ "clip", "end", "picture", "fullscreen", "stats", "overlay", "display" });
	// A guest's is the host's console, where the host lets them
	if(session->IsCoPlayGuest() ? session->CoPlayGuestMaySleep() : !session->IsPcSource() && !session->IsGameComputer())
		add({ "end-sleep" });
	if(Streams())
		add({ "scene", "countdown", "place", "live-start", "live-stop", "alert-skip", "alert-pause", "alert-clear", "alert-test", "look",
			"chat-big", "chat-hide", "chat-test" });
	for(const QVariant &p : app.chat->platforms())
	{
		if(p.toMap().value(QStringLiteral("writes")).toBool() && !can.contains(QStringLiteral("chat-send")))
			add({ "chat-send" });
	}
	if(session->GetCoPlayConsoleAsleep() && (Hosts() || session->GetCoPlayMayWake()))
		add({ "wake" });
	if(!Room())
		return can;
	add({ "say", "mic", "hear", "emote" });
	if(session->GetCoPlayCameraSupported())
		add({ "camera" });
	const QVariantMap music = session->GetCoPlayMusicNow();
	if(Hosts() || music.value(QStringLiteral("guestsControl")).toBool() || music.value(QStringLiteral("mine")).toBool())
		add({ "music" });
	if(Queue())
		add({ "round-over", "queue-on", "queue-set", "queue-keep", "queue-remove" });
	if(Hosts())
		add({ "lock", "join-policy", "mode", "control", "give", "next-turn", "pause-turns", "extend-turn", "can-play", "kick", "admit", "silence", "cam-block" });
	else
	{
		// Whoever has the controller may hand it on, where the host lets them
		const QVariantMap c = session->GetCoPlayControl();
		if(c.value(QStringLiteral("mayPass")).toBool() && c.value(QStringLiteral("holder"), -1).toInt() == c.value(QStringLiteral("you"), -2).toInt())
			add({ "give", "next-turn" });
	}
	return can;
}

void AppCompanion::Act(const QString &what, const QJsonObject &with, std::function<void(const QString &error)> done)
{
	done(Do(what, with));
}

QString AppCompanion::Do(const QString &what, const QJsonObject &with)
{
	const QString id = with.value(QLatin1String("id")).toString();
	const bool on = with.value(QLatin1String("on")).toBool();
	const int slot = with.value(QLatin1String("slot")).toInt(-1);
	const int value = std::clamp(with.value(QLatin1String("value")).toInt(), 0, 100);

	// ---- the app, also without a session
	if(what == QLatin1String("clips-on"))
		return app.clips->setWanted(on), QString();
	if(what == QLatin1String("clips-length"))
		return app.clips->setSeconds(with.value(QLatin1String("seconds")).toInt()), QString();
	if(what == QLatin1String("clip-remove"))
		return app.clips->remove(id), QString();
	if(what == QLatin1String("volume"))
	{
		if(id == QLatin1String("game"))
			app.settings->setAudioVolume(static_cast<int>(std::lround(value * 1.28)));
		else if(id == QLatin1String("voices"))
			app.settings->setCoplayVoiceVolume(value * 2);
		else if(id == QLatin1String("music"))
			app.settings->setCoplayMusicVolume(value);
		else if(id == QLatin1String("alerts"))
			app.alerts->set(QStringLiteral("sound_volume"), value);
		return QString();
	}
	if(!session)
		return tr("No session is running.");

	// ---- the stream
	if(what == QLatin1String("scene"))
	{
		const QVariantList all = app.scenes->scenes();
		if(std::none_of(all.begin(), all.end(), [&](const QVariant &s) { return Str(s.toMap(), "id") == id; }))
			return tr("There is no such scene.");
		app.scenes->show(id);
		return QString();
	}
	if(what == QLatin1String("countdown"))
		return app.scenes->restartCountdown(), QString();
	if(what == QLatin1String("place"))
		return app.live->setPlace(id, QStringLiteral("on"), on), QString();
	if(what == QLatin1String("live-start"))
		return app.live->start();
	if(what == QLatin1String("live-stop"))
		return app.live->stop(), QString();
	if(what == QLatin1String("alert-skip"))
		return app.alerts->skip(), QString();
	if(what == QLatin1String("alert-pause"))
		return app.alerts->setPaused(on), QString();
	if(what == QLatin1String("alert-clear"))
		return app.alerts->clear(), QString();
	if(what == QLatin1String("alert-test"))
		return app.alerts->test(with.value(QLatin1String("kind")).toString()), QString();
	if(what == QLatin1String("overlay"))
	{
		if(id.startsWith(QLatin1String("source:")))
			app.sources->set(id.mid(7), QStringLiteral("on"), on);
		else if(id.startsWith(QLatin1String("element:")))
		{
			// Its name becomes one in the settings file: only those there are
			const QVariantList all = app.elements->elements();
			if(std::any_of(all.begin(), all.end(), [&](const QVariant &e) { return Str(e.toMap(), "id") == id.mid(8); }))
				app.elements->set(id.mid(8) + QStringLiteral("_show"), on);
		}
		else if(id == QLatin1String("live:overlays") || id == QLatin1String("live:upright_chat"))
			app.live->set(id.mid(5), on);
		else if(id.startsWith(QLatin1String("hud:")))
			app.hud->set(id.mid(4), on);
		return QString();
	}
	if(what == QLatin1String("display"))
		return app.hud->setActive(with.value(QLatin1String("index")).toInt(-1)), QString();
	if(what == QLatin1String("look"))
		return app.scenes->setLook(id), QString();
	if(what == QLatin1String("chat-big"))
		return app.chat->showBig(with.value(QLatin1String("key")).toString()), QString();
	if(what == QLatin1String("chat-hide"))
		return app.chat->hide(with.value(QLatin1String("key")).toString(), on), QString();
	if(what == QLatin1String("chat-test"))
		return app.chat->test(), QString();
	if(what == QLatin1String("chat-send"))
	{
		const QString text = with.value(QLatin1String("text")).toString().trimmed();
		if(!text.isEmpty())
			app.chat->send(text.left(500));
		return QString();
	}
	if(what == QLatin1String("queue-on"))
		return session->coplayQueueOn(on), QString();
	if(what == QLatin1String("queue-set"))
	{
		QVariantMap choices;
		for(const char *key : { "seats", "turnMinutes" })
		{
			if(with.contains(QLatin1String(key)))
				choices.insert(QLatin1String(key), with.value(QLatin1String(key)).toInt());
		}
		for(const char *key : { "subscribersFirst", "skipAbsent", "twitchOnly", "open" })
		{
			if(with.contains(QLatin1String(key)))
				choices.insert(QLatin1String(key), with.value(QLatin1String(key)).toBool());
		}
		return session->coplayQueueSet(choices), QString();
	}
	if(what == QLatin1String("queue-keep"))
		return session->coplayQueueKeepRound(), QString();
	if(what == QLatin1String("queue-remove"))
		return session->coplayQueueRemove(id), QString();
	if(what == QLatin1String("round-over"))
		return session->coplayQueueRoundOver(), QString();

	// ---- this computer
	if(what == QLatin1String("picture"))
	{
		const QString mode = with.value(QLatin1String("mode")).toString();
		app.window->setVideoMode(mode == QLatin1String("zoom") ? QmlMainWindow::VideoMode::Zoom
			: mode == QLatin1String("stretch") ? QmlMainWindow::VideoMode::Stretch : QmlMainWindow::VideoMode::Normal);
		return QString();
	}
	if(what == QLatin1String("fullscreen"))
	{
		if((app.window->windowState() == Qt::WindowFullScreen) != on)
			app.window->toggleFullscreen();
		return QString();
	}
	if(what == QLatin1String("stats"))
		return app.settings->setShowStreamStats(on), QString();
	if(what == QLatin1String("wake"))
		return session->coplayWake(), QString();
	if(what == QLatin1String("end") || what == QLatin1String("end-sleep"))
	{
		if(app.stop)
			app.stop(what == QLatin1String("end-sleep"));
		return QString();
	}

	// ---- the room
	if(what == QLatin1String("mic"))
	{
		if(on && !session->GetCoPlayVoiceOn())
			session->SetCoPlayVoiceOn(true);
		if(session->GetCoPlayVoiceOn())
			session->SetCoPlayMicMuted(!on);
		return QString();
	}
	if(what == QLatin1String("camera"))
		return session->SetCoPlayCameraOn(on), QString();
	if(what == QLatin1String("hear"))
		return session->coplaySetPlayerMuted(slot, !on), QString();
	if(what == QLatin1String("silence"))
		return session->coplaySetSilenced(slot, on), QString();
	if(what == QLatin1String("cam-block"))
		return session->coplaySetCamBlocked(slot, on), QString();
	if(what == QLatin1String("say"))
	{
		const QString text = with.value(QLatin1String("text")).toString().trimmed();
		if(text.toUtf8().size() > 400)
			return tr("That is too long.");
		if(!text.isEmpty())
			session->coplaySendChat(text);
		return QString();
	}
	if(what == QLatin1String("emote"))
	{
		// Sooner than a second after the last one it is left out: no word about it
		session->coplaySendEmote(with.value(QLatin1String("pack")).toString(), with.value(QLatin1String("index")).toInt());
		return QString();
	}
	if(what == QLatin1String("music"))
	{
		const QString press = with.value(QLatin1String("what")).toString();
		// A guest's press is a wish: the host's app answers it, as in the music window
		if(!Hosts() && press == QLatin1String("play"))
			session->coplayMusicChoose(with.value(QLatin1String("index")).toInt(), false);
		else if(!Hosts())
			session->coplayMusicPress(press);
		else if(press == QLatin1String("toggle"))
			session->coplayMusicToggle();
		else if(press == QLatin1String("next"))
			session->coplayMusicNext();
		else if(press == QLatin1String("previous"))
			session->coplayMusicPrevious();
		else if(press == QLatin1String("play"))
			session->coplayMusicPlay(with.value(QLatin1String("index")).toInt());
		return QString();
	}
	if(!Hosts() && what == QLatin1String("give"))
		return session->coplayGiveControl(slot), QString();
	if(!Hosts() && what == QLatin1String("next-turn"))
		return session->coplayEndTurn(), QString();
	// The rest is the host's, with the checks of docs/automation.md
	QJsonObject result;
	return automation.Act(what, with, result);
}
