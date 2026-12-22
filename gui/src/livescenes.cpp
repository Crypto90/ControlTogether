// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "looksfetch.h"
#include "livescenes.h"
#include "releaseday.h"
#include "scenemusic.h"
#include "scenepacks.h"
#include "settings.h"
#include "sounddecoder.h"
#include "streampeople.h"
#include "streamsession.h"
#include "supporterlinks.h"
#include "weeklylook.h"

#include "qrcodegen.hpp"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

#ifdef CHIAKI_HAVE_MULTIMEDIA
#include <QAudioFormat>
#include <QAudioSink>
#include <QBuffer>
#include <QMediaDevices>
#endif

#include <QLoggingCategory>
Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

#include <algorithm>

namespace {

struct Key
{
	const char *name;
	QVariant default_value;
};

// The build's page (PSRPT_PAGE_URL in CMakeLists.txt)
const char kDefaultPage[] = PSRPT_PAGE_URL;
// Where a viewer gets the app: the project's website, at its download (it picks the viewer's system)
const char kAppPage[] = "https://controltogether.com/#download";
// What the scene shows of it, to type in: the site itself, without the part after the "#"
const char kAppPageShown[] = "controltogether.com";

qint64 NowMs()
{
	return QDateTime::currentMSecsSinceEpoch();
}

/** "https://example.org/page/" -> "example.org/page", for showing. */
QString ShownUrl(const QString &url)
{
	QString shown = url;
	shown.remove(QRegularExpression(QStringLiteral("^https?://")));
	while(shown.endsWith(QLatin1Char('/')))
		shown.chop(1);
	return shown;
}

QString Initial(const QString &name)
{
	const QString trimmed = name.trimmed();
	return trimmed.isEmpty() ? QStringLiteral("?") : trimmed.left(1).toUpper();
}

} // namespace

LiveScenes::LiveScenes(Settings *settings, QObject *parent)
	: QObject(parent), settings(settings)
{
	// Before anyone else hears of a change: the lists are built anew for them (listcache.h); the
	// installed looks, the project's list and what was tried, noticed or redeemed come with one of these
	const auto drop = [this] {
		looks_cache.Clear();
		store_cache.Clear();
	};
	connect(this, &LiveScenes::lookChanged, this, drop);
	connect(this, &LiveScenes::storeChanged, this, drop);
	connect(this, &LiveScenes::weeklyNoticeChanged, this, drop);
	const Key keys[] = {
		// What the player fills in once
		{ "channel", QString() },
		{ "next_stream", QString() },
		{ "countdown_minutes", 5 },
		{ "break_minutes", 5 },
		// While the console's connection is made again, the stream shows Technical difficulties
		{ "auto_difficulties", true },
		// The texts, with {game}, {host}, {me}, {players}, {channel}
		{ "starting_title", tr("Starting soon") },
		{ "starting_line", tr("Tonight: {game}") },
		{ "lobby_title", tr("Just chatting") },
		{ "lobby_line", tr("Hosted by {host}") },
		{ "brb_title", tr("Be right back") },
		{ "brb_line", tr("{me} is away for a moment. The others are still in the room.") },
		{ "play_title", tr("Want to play with us?") },
		{ "play_line", tr("No download, no PlayStation, no account. Your own controller plays along.") },
		{ "difficulties_title", tr("Hang tight") },
		{ "difficulties_line", tr("We lost the picture for a moment. The app is reconnecting by itself.") },
		{ "difficulties_footer", tr("Chat is still open – say hi while we wait.") },
		{ "ending_title", tr("Thanks for watching!") },
		// Music while Starting soon, Be right back and Thanks for watching are on the stream:
		// the app's own loop ("builtin") or the player's own files ("own")
		{ "music_starting_on", true },
		{ "music_starting_volume", 70 },
		{ "music_starting_source", QStringLiteral("builtin") },
		{ "music_starting_files", QStringList() },
		{ "music_starting_shuffle", false },
		{ "music_brb_on", true },
		{ "music_brb_volume", 70 },
		{ "music_brb_source", QStringLiteral("builtin") },
		{ "music_brb_files", QStringList() },
		{ "music_brb_shuffle", false },
		{ "music_ending_on", true },
		{ "music_ending_volume", 70 },
		{ "music_ending_source", QStringLiteral("builtin") },
		{ "music_ending_files", QStringList() },
		{ "music_ending_shuffle", false },
		// The look of the scenes: an installed pack's id, "" for the app's own (scenepacks.h)
		{ "look", QString() },
		// The app's name and icon in the corner of the scenes; only a supporter may hide them
		{ "show_brand", true },
		// How the lobby lays out its people: "grid" or "talker" (lobbyLayout())
		{ "lobby_layout", QStringLiteral("grid") },
	};
	for(const Key &k : keys)
	{
		QVariant v = settings->GetValue(QStringLiteral("scenes/%1").arg(QLatin1String(k.name)), k.default_value);
		if(k.default_value.typeId() == QMetaType::Bool)
			v = v.toBool();
		else if(k.default_value.typeId() == QMetaType::Int)
			v = v.toInt();
		else if(k.default_value.typeId() == QMetaType::QStringList)
			v = v.toStringList();
		else
			v = v.toString();
		map.insert(QLatin1String(k.name), v);
	}
	connect(&map, &QQmlPropertyMap::valueChanged, this, [this](const QString &key, const QVariant &value) {
		Store(key, value);
	});
	music = new SceneMusic(this, this);
	timer.setInterval(250);
	connect(&timer, &QTimer::timeout, this, &LiveScenes::Refresh);
	// The looks of a membership work while a valid supporter key is set (scenepacks::Usable()):
	// known from the start, and checked again every hour for a key that runs out meanwhile
	supporter_valid = supporter::Valid(settings->GetSupporterKey());
	looks_redeemed = settings->GetLooksRedeemed();
	looks_proven = supporter::Proven(settings, QStringLiteral("look"));
	supporter_timer.setInterval(60 * 60 * 1000);
	connect(&supporter_timer, &QTimer::timeout, this, &LiveScenes::CheckSupporter);
	// The look of the week: a new day changes what is new and the days left
	connect(&supporter_timer, &QTimer::timeout, this, &LiveScenes::CheckDay);
	supporter_timer.start();
	// ... and right when a look comes out (00:00 UTC, a moment later: releaseday::MsToNextRelease()), so that
	// a look that came out while the app runs is in its lists at once, with its skin, nameplate, emotes and entrance
	release_timer.setSingleShot(true);
	connect(&release_timer, &QTimer::timeout, this, [this] {
		CheckDay();
		ArmReleaseTimer();
	});
	ArmReleaseTimer();
	// A look chosen before the app kept the looks tried: tried
	if(!map.value(QStringLiteral("look")).toString().isEmpty())
		Remember(&Settings::GetLooksTried, &Settings::SetLooksTried, map.value(QStringLiteral("look")).toString());
	// The project's list without the page: shortly after the start, then every 6 hours, for the
	// start page's "New this week", the notice of a new look and a supporter's looks by themselves
	// (RefreshDue())
	day_utc = QDateTime::currentDateTimeUtc().date();
	day_local = QDate::currentDate();
	store_timer.setInterval(6 * 1000);
	connect(&store_timer, &QTimer::timeout, this, [this] {
		store_timer.setInterval(6 * 60 * 60 * 1000);
		RefreshDue();
	});
	store_timer.start();
	Refresh();
}

QVariantList LiveScenes::scenes() const
{
	QVariantList list;
	auto add = [&list](const char *id, const QString &name) {
		QVariantMap m;
		m["id"] = QString::fromLatin1(id);
		m["name"] = name;
		list.append(m);
	};
	add("game", tr("The game"));
	add("starting", tr("Starting soon"));
	add("lobby", tr("Lobby"));
	add("brb", tr("Be right back"));
	add("play", tr("Play with us"));
	add("difficulties", tr("Technical difficulties"));
	add("ending", tr("Thanks for watching"));
	return list;
}

QString LiveScenes::shown() const
{
	if(reconnecting && map.value("auto_difficulties").toBool() && scene == QLatin1String("game"))
		return QStringLiteral("difficulties");
	return scene;
}

void LiveScenes::show(const QString &id)
{
	bool known = false;
	for(const QVariant &s : scenes())
		known = known || s.toMap().value("id").toString() == id;
	if(!known || id == scene)
		return;
	const qint64 now = NowMs();
	if(id == QLatin1String("starting") && countdown_end_ms <= now)
		restartCountdown();
	if(id == QLatin1String("brb"))
		break_end_ms = now + static_cast<qint64>(std::max(1, map.value("break_minutes").toInt())) * 60000;
	scene = id;
	emit sceneChanged();
	Refresh();
}

QString LiveScenes::lobbyLayout() const
{
	if(lobby_focus >= 0)
		return QStringLiteral("one");
	return map.value("lobby_layout").toString() == QLatin1String("talker") ? QStringLiteral("talker") : QStringLiteral("grid");
}

void LiveScenes::setLobbyLayout(const QString &layout)
{
	if(layout == QLatin1String("one"))
	{
		// Who talks now (oneself last), else the host, else the first who is here
		int pick = -1;
		int host = -1;
		int first_other = -1;
		int first = -1;
		for(const QVariant &v : qml_data.value("players").toList())
		{
			const QVariantMap p = v.toMap();
			const int slot = p.value("slot").toInt();
			if(first < 0)
				first = slot;
			if(!p.value("you").toBool() && first_other < 0)
				first_other = slot;
			if(p.value("host").toBool())
				host = slot;
		}
		pick = speaker_others.slot >= 0 ? speaker_others.slot : speaker_all.slot;
		if(pick < 0)
			pick = host >= 0 ? host : (first_other >= 0 ? first_other : first);
		focusLobby(pick);
		return;
	}
	if(layout != QLatin1String("grid") && layout != QLatin1String("talker"))
		return;
	const bool was_one = lobby_focus >= 0;
	lobby_focus = -1;
	if(map.value("lobby_layout").toString() != layout)
	{
		map.insert(QStringLiteral("lobby_layout"), layout);
		Store(QStringLiteral("lobby_layout"), layout);
	}
	else if(was_one)
	{
		emit lobbyChanged();
		Refresh();
	}
}

void LiveScenes::focusLobby(int slot)
{
	const int wanted = slot < 0 ? -1 : slot;
	if(wanted == lobby_focus)
		return;
	lobby_focus = wanted;
	emit lobbyChanged();
	Refresh();
}

void LiveScenes::Speaker::Update(const QList<int> &talking, const QList<int> &present, qint64 now_ms)
{
	if(slot >= 0 && !present.contains(slot))
		slot = -1;
	// Nobody talks, or the one shown still does: it stays
	if(talking.isEmpty() || talking.contains(slot))
		return;
	// Somebody else talks: on to them once the one before was shown for a moment
	if(slot < 0 || now_ms - since_ms >= 1500)
	{
		slot = talking.first();
		since_ms = now_ms;
	}
}

void LiveScenes::restartCountdown()
{
	countdown_end_ms = NowMs() + static_cast<qint64>(std::max(1, map.value("countdown_minutes").toInt())) * 60000;
	Refresh();
}

void LiveScenes::set(const QString &key, const QVariant &value)
{
	if(map.value(key) == value)
		return;
	map.insert(key, value);
	Store(key, value);
}

void LiveScenes::Store(const QString &key, const QVariant &value)
{
	settings->SetValue(QStringLiteral("scenes/%1").arg(key), value);
	emit valuesChanged();
	if(key == QLatin1String("auto_difficulties"))
		emit sceneChanged();
	if(key == QLatin1String("lobby_layout"))
		emit lobbyChanged();
	Refresh();
}

void LiveScenes::SetSession(StreamSession *new_session)
{
	if(session == new_session)
		return;
	// The session that gets the console back after a lost connection carries on the old
	// one: the old object is still there when its successor comes
	const bool successor = session && new_session;
	session = new_session;
	if(session && !successor)
	{
		// A new session: Thanks for watching counts from here
		session_start_ms = NowMs();
		session_end_ms = 0;
		seen_names.clear();
		seen_slots.clear();
		game_picture.clear();
		talk_lobby_done = false;
		speaker_all = Speaker();
		speaker_others = Speaker();
		if(lobby_focus >= 0)
		{
			lobby_focus = -1;
			emit lobbyChanged();
		}
	}
	else
	{
		session_end_ms = NowMs();
		reconnecting = false;
		// No game behind the stream any more
		if(scene != QLatin1String("game"))
		{
			scene = QStringLiteral("game");
		}
		emit sceneChanged();
	}
	UpdateTimer();
	Refresh();
	// What waited for the session to end: the project's list, a new look's notice, a supporter's
	// looks by themselves; a moment later, once the stream has gone
	if(!session && (store_due || weekly_due))
	{
		QTimer::singleShot(5000, this, [this] {
			if(session)
				return;
			if(store_due)
				RefreshDue();
			else if(weekly_due)
				AfterStore();
		});
	}
}

void LiveScenes::SetGame(const QString &name)
{
	if(game == name)
		return;
	game = name;
	Refresh();
}

void LiveScenes::SetReconnecting(bool now)
{
	if(reconnecting == now)
		return;
	reconnecting = now;
	emit sceneChanged();
	Refresh();
}

void LiveScenes::SetOverlayUrl(const QString &url)
{
	overlay_url = url;
}

QVariantMap LiveScenes::obsUrls() const
{
	QVariantMap urls;
	if(overlay_url.isEmpty())
		return urls;
	QString base = overlay_url;
	if(!base.endsWith(QLatin1Char('/')))
		base += QLatin1Char('/');
	for(const QVariant &s : scenes())
	{
		const QString id = s.toMap().value("id").toString();
		urls[id] = base + QStringLiteral("scene/") + (id == QLatin1String("game") ? QStringLiteral("current") : id);
	}
	return urls;
}

void LiveScenes::copy(const QString &text) const
{
	QGuiApplication::clipboard()->setText(text);
}

namespace {

/** A source of an OBS scene collection, with what OBS writes for every source. */
QJsonObject ObsSource(const QString &name, const QString &id, const QJsonObject &settings, bool audio)
{
	QJsonObject o;
	o["balance"] = 0.5;
	o["deinterlace_field_order"] = 0;
	o["deinterlace_mode"] = 0;
	o["enabled"] = true;
	o["flags"] = 0;
	o["hotkeys"] = QJsonObject();
	o["id"] = id;
	o["versioned_id"] = id;
	o["mixers"] = audio ? 255 : 0;
	o["monitoring_type"] = 0;
	o["muted"] = false;
	o["name"] = name;
	o["private_settings"] = QJsonObject();
	o["push-to-mute"] = false;
	o["push-to-mute-delay"] = 0;
	o["push-to-talk"] = false;
	o["push-to-talk-delay"] = 0;
	o["settings"] = settings;
	o["sync"] = 0;
	o["volume"] = 1.0;
	return o;
}

/** A source placed in a scene: at the top left, its own size, or fitted into 1920 x 1080. */
QJsonObject ObsItem(const QString &source, int id, bool fit)
{
	auto vec = [](double x, double y) {
		QJsonObject v;
		v["x"] = x;
		v["y"] = y;
		return v;
	};
	QJsonObject o;
	o["align"] = 5;
	o["blend_method"] = QStringLiteral("default");
	o["blend_type"] = QStringLiteral("normal");
	o["bounds"] = vec(1920.0, 1080.0);
	o["bounds_align"] = 0;
	// 2: scaled into the bounds, keeping its shape
	o["bounds_type"] = fit ? 2 : 0;
	o["crop_bottom"] = 0;
	o["crop_left"] = 0;
	o["crop_right"] = 0;
	o["crop_top"] = 0;
	o["group_item_backup"] = false;
	o["id"] = id;
	o["locked"] = false;
	o["name"] = source;
	o["pos"] = vec(0.0, 0.0);
	o["private_settings"] = QJsonObject();
	o["rot"] = 0.0;
	o["scale"] = vec(1.0, 1.0);
	o["scale_filter"] = QStringLiteral("disable");
	o["visible"] = true;
	return o;
}

QJsonObject ObsBrowser(const QString &url, bool sound, bool only_while_shown = false)
{
	QJsonObject s;
	s["url"] = url;
	s["width"] = 1920;
	s["height"] = 1080;
	// "Control audio via OBS": the voices, the alert sounds and the scenes' music go into the stream
	s["reroute_audio"] = sound;
	// A scene's page runs only while its scene is shown: its music starts with it, faded in
	s["shutdown"] = only_while_shown;
	s["restart_when_active"] = only_while_shown;
	return s;
}

} // namespace

QString LiveScenes::exportObs()
{
	QString base = overlay_url;
	if(base.isEmpty())
	{
		int port = settings->GetOverlayPort();
		if(port < 1 || port > 65535)
			port = 9412;
		base = QStringLiteral("http://localhost:%1/").arg(port);
	}
	if(!base.endsWith(QLatin1Char('/')))
		base += QLatin1Char('/');

	QJsonArray sources;
	QJsonArray order;
	const QString overlay_name = tr("Overlay and Twitch elements");
	const QString alerts_name = tr("Twitch alerts");
	const QString game_name = tr("ControlTogether window");
	const QString sound_name = tr("ControlTogether sound");
	sources.append(ObsSource(overlay_name, QStringLiteral("browser_source"), ObsBrowser(base, true), true));
	sources.append(ObsSource(alerts_name, QStringLiteral("browser_source"), ObsBrowser(base + QStringLiteral("alerts"), true), true));

	// The game: this app's window (and on macOS its sound), as OBS captures it on each system.
	// OBS may still ask once which window it is.
	bool with_sound_source = false;
#if defined(Q_OS_MACOS)
	QSettings plist(QCoreApplication::applicationDirPath() + QStringLiteral("/../Info.plist"), QSettings::NativeFormat);
	const QString bundle = plist.value(QStringLiteral("CFBundleIdentifier"), QStringLiteral("net.gamernova.psremoteplaytogether")).toString();
	QJsonObject capture;
	capture["type"] = 2; // the application, whichever window it shows
	capture["application"] = bundle;
	capture["show_cursor"] = false;
	sources.append(ObsSource(game_name, QStringLiteral("screen_capture"), capture, false));
	QJsonObject sound;
	sound["type"] = 1; // the application's sound
	sound["application"] = bundle;
	sources.append(ObsSource(sound_name, QStringLiteral("sck_audio_capture"), sound, true));
	with_sound_source = true;
#elif defined(Q_OS_WIN)
	QJsonObject capture;
	// "title:class:program"; 2: found by its program, whatever the title says
	capture["window"] = QStringLiteral("ControlTogether::") + QFileInfo(QCoreApplication::applicationFilePath()).fileName();
	capture["priority"] = 2;
	capture["method"] = 2; // Windows Graphics Capture
	capture["capture_audio"] = true;
	capture["cursor"] = false;
	sources.append(ObsSource(game_name, QStringLiteral("window_capture"), capture, true));
#else
	sources.append(ObsSource(game_name, QStringLiteral("pipewire-screen-capture-source"), QJsonObject(), false));
#endif

	auto scene = [&](const QString &name, const QList<QPair<QString, bool>> &items) {
		QJsonArray list;
		int id = 0;
		for(const auto &item : items)
			list.append(ObsItem(item.first, ++id, item.second));
		QJsonObject s;
		s["custom_size"] = false;
		s["id_counter"] = id;
		s["items"] = list;
		sources.append(ObsSource(name, QStringLiteral("scene"), s, false));
		QJsonObject o;
		o["name"] = name;
		order.append(o);
	};

	const QString game_scene = tr("Game with overlay");
	QList<QPair<QString, bool>> game_items = { { game_name, true } };
	if(with_sound_source)
		game_items.append({ sound_name, false });
	game_items.append({ overlay_name, false });
	game_items.append({ alerts_name, false });
	scene(game_scene, game_items);

	for(const QVariant &v : scenes())
	{
		const QVariantMap m = v.toMap();
		const QString id = m.value("id").toString();
		if(id == QLatin1String("game"))
			continue;
		const QString page = m.value("name").toString() + QStringLiteral(" – ") + tr("page");
		sources.append(ObsSource(page, QStringLiteral("browser_source"), ObsBrowser(base + QStringLiteral("scene/") + id, true, true), true));
		scene(m.value("name").toString(), { { page, false }, { alerts_name, false } });
	}

	QJsonObject collection;
	collection["name"] = QStringLiteral("ControlTogether");
	collection["current_scene"] = game_scene;
	collection["current_program_scene"] = game_scene;
	collection["current_transition"] = QStringLiteral("Fade");
	collection["transition_duration"] = 300;
	collection["transitions"] = QJsonArray();
	collection["groups"] = QJsonArray();
	collection["modules"] = QJsonObject();
	collection["preview_locked"] = false;
	collection["quick_transitions"] = QJsonArray();
	collection["saved_projectors"] = QJsonArray();
	collection["scaling_enabled"] = false;
	collection["scene_order"] = order;
	collection["sources"] = sources;

	const QString start = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("ControlTogether OBS.json"));
	const QString file = QFileDialog::getSaveFileName(QApplication::focusWidget(), tr("Save the OBS layout"), start,
		tr("OBS scene collection (*.json)"));
	if(file.isEmpty())
		return QString();
	QSaveFile out(file);
	if(!out.open(QIODevice::WriteOnly))
		return QString();
	out.write(QJsonDocument(collection).toJson(QJsonDocument::Indented));
	return out.commit() ? file : QString();
}

void LiveScenes::SetPageClients(int count)
{
	page_clients = count;
	UpdateTimer();
}

void LiveScenes::UpdateTimer()
{
	const bool needed = session || page_clients > 0;
	if(needed && !timer.isActive())
		timer.start();
	else if(!needed && timer.isActive())
		timer.stop();
}

void LiveScenes::SetGamePicture(const QByteArray &jpeg)
{
	if(jpeg.isEmpty())
		return;
	game_picture = jpeg;
	picture_serial++;
	Refresh();
}

QString LiveScenes::fill(const QString &text) const
{
	QString me;
	QString host;
	int players = 0;
	for(const QVariant &p : qml_data.value("players").toList())
	{
		const QVariantMap m = p.toMap();
		players++;
		if(m.value("you").toBool())
			me = m.value("name").toString();
		if(m.value("host").toBool())
			host = m.value("name").toString();
	}
	if(me.isEmpty() && session)
		me = settings->GetCoPlayName();
	const QString channel = map.value("channel").toString().trimmed();
	const struct
	{
		const char *key;
		QString value;
	} values[] = {
		{ "{game}", game.isEmpty() && session ? session->GetCoPlayRoomGame() : game },
		{ "{host}", host },
		{ "{me}", me },
		{ "{players}", players > 0 ? QString::number(players) : QString() },
		{ "{channel}", channel },
	};
	QString out = text;
	for(const auto &v : values)
	{
		if(!out.contains(QLatin1String(v.key)))
			continue;
		// A line whose placeholder has nothing to say is left out altogether
		if(v.value.trimmed().isEmpty())
			return QString();
		out.replace(QLatin1String(v.key), v.value);
	}
	return out.trimmed();
}

/** The QR code of `url` as SVG, and its rows of modules ("0101...") for QML. */
static QByteArray QrCodeSvg(const QString &url, QVariantList *rows)
{
	using qrcodegen::QrCode;
	const QByteArray utf8 = url.toUtf8();
	const QrCode qr = QrCode::encodeText(utf8.constData(), QrCode::Ecc::MEDIUM);
	const int size = qr.getSize();
	const int border = 2;
	QByteArray path;
	for(int y = 0; y < size; y++)
	{
		QString row;
		for(int x = 0; x < size; x++)
		{
			const bool dark = qr.getModule(x, y);
			row += dark ? QLatin1Char('1') : QLatin1Char('0');
			if(dark)
				path += "M" + QByteArray::number(x + border) + "," + QByteArray::number(y + border) + "h1v1h-1z";
		}
		if(rows)
			rows->append(row);
	}
	const QByteArray side = QByteArray::number(size + 2 * border);
	return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + side + " " + side
		+ "\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"#f3f1ff\"/><path fill=\"#15122b\" d=\""
		+ path + "\"/></svg>";
}

QByteArray LiveScenes::DemoQrSvg()
{
	static const QByteArray svg = QrCodeSvg(QString::fromLatin1(kDefaultPage), nullptr);
	return svg;
}

QVariantList LiveScenes::QrRows(const QString &url)
{
	QVariantList rows;
	if(!url.isEmpty())
		QrCodeSvg(url, &rows);
	return rows;
}

void LiveScenes::BuildQr(const QString &url)
{
	if(url == qr_url)
		return;
	qr_url = url;
	qr_svg.clear();
	qr_rows.clear();
	if(url.isEmpty())
		return;
	qr_svg = QrCodeSvg(url, &qr_rows);
}

void LiveScenes::Refresh()
{
	const qint64 now = NowMs();
	// Just talk (nobody shares a game): the lobby comes up by itself, once a session, for the
	// host and every guest; the stream menu's Scenes go back to the plain view
	if(session && !talk_lobby_done && session->GetCoPlayTalkOnly())
	{
		talk_lobby_done = true;
		if(scene == QLatin1String("game"))
		{
			scene = QStringLiteral("lobby");
			emit sceneChanged();
		}
	}
	QVariantMap d;
	d["scene"] = shown();
	d["chosen"] = scene;
	d["live"] = !!session;

	// ---- the players, as streams may show them
	QVariantList players;
	QVariantList page_players;
	int in_voice = 0;
	QString host_name;
	QString own_name;
	// For the lobby's layouts: who is here and who talks, all of them and without oneself
	QList<int> present_all, present_others, talking_all, talking_others;
	int host_slot = -1;
	QHash<int, QString> left_out_names; // slot -> "Player N"
	if(session)
	{
		QVariantList list = session->GetCoPlayPlayers();
		if(list.isEmpty())
			list.append(session->coplayOwnPlayer());
		const QVariantMap talking = session->GetCoPlayTalking();
		const int cam_serial = session->GetCoPlayCamSerial();
		for(const QVariant &entry : std::as_const(list))
		{
			const QVariantMap p = streampeople::Shown(entry.toMap());
			const int slot = p.value("slot").toInt();
			const bool you = p.value("you").toBool();
			const bool left_out = streampeople::LeftOut(p);
			QVariantMap m;
			m["slot"] = slot;
			m["name"] = p.value("name").toString();
			if(m["name"].toString().trimmed().isEmpty())
				m["name"] = streampeople::Numbered(slot);
			if(left_out && slot > 0)
				left_out_names.insert(slot, m["name"].toString());
			m["initial"] = Initial(m["name"].toString());
			m["host"] = p.value("host").toBool();
			m["you"] = you;
			m["live"] = p.value("live").toBool();
			m["voice"] = p.value("voice").toBool();
			m["muted"] = p.value("muted").toBool() || p.value("silenced").toBool();
			m["talking"] = !left_out && talking.value(QString::number(slot)).toBool();
			m["camera"] = p.value("camera").toBool();
			const QString avatar = p.value("avatar").toString();
			if(m["voice"].toBool())
				in_voice++;
			if(m["host"].toBool())
			{
				host_name = m["name"].toString();
				host_slot = slot;
			}
			if(you)
				own_name = m["name"].toString();
			present_all.append(slot);
			if(!you)
				present_others.append(slot);
			if(m["talking"].toBool())
			{
				talking_all.append(slot);
				if(!you)
					talking_others.append(slot);
			}

			QVariantMap qml = m;
			qml["avatarUrl"] = p.value("avatarUrl").toString();
			qml["camUrl"] = m["camera"].toBool() ? QStringLiteral("image://coplaycam/%1/%2").arg(slot).arg(cam_serial) : QString();
			players.append(qml);

			QVariantMap page = m;
			page["avatarUrl"] = avatar.isEmpty() ? QString() : QStringLiteral("/avatar/%1").arg(avatar);
			page["camUrl"] = m["camera"].toBool() ? QStringLiteral("/cam/%1.mjpg").arg(slot) : QString();
			page_players.append(page);

			if(!seen_slots.contains(slot) || !seen_names.contains(m["name"].toString()))
			{
				seen_slots.insert(slot);
				if(!seen_names.contains(m["name"].toString()))
					seen_names.append(m["name"].toString());
			}
		}
	}
	d["players"] = players;
	d["playerCount"] = players.size();

	// ---- the lobby's layout: who is big
	speaker_all.Update(talking_all, present_all, now);
	speaker_others.Update(talking_others, present_others, now);
	if(lobby_focus >= 0 && !present_all.contains(lobby_focus))
	{
		// Who was big has left: back to the layout chosen
		lobby_focus = -1;
		emit lobbyChanged();
	}
	// Until somebody talked: the host, else the first (without oneself where others are)
	auto speaker = [&](const Speaker &sp, const QList<int> &present) {
		if(sp.slot >= 0)
			return sp.slot;
		if(host_slot >= 0 && present.contains(host_slot))
			return host_slot;
		if(!present.isEmpty())
			return present.first();
		return present_all.isEmpty() ? -1 : present_all.first();
	};
	d["lobbyLayout"] = lobbyLayout();
	d["lobbyFocus"] = lobbyFocus();
	d["speaker"] = speaker(speaker_all, present_all);
	d["speakerOthers"] = speaker(speaker_others, present_others);
	d["inVoice"] = in_voice;
	d["hostName"] = host_name;
	d["ownName"] = own_name;

	// ---- the room and how to get in
	const bool hosting = session && session->IsCoPlayHosting();
	const bool is_public = session && session->GetCoPlayPublic();
	const int max_players = hosting ? settings->GetCoPlayMaxGuests() + 1 : 0;
	d["maxPlayers"] = max_players;
	d["freePlaces"] = max_players > 0 ? std::max(0, max_players - static_cast<int>(players.size())) : -1;
	const QString shown_game = game.isEmpty() && session ? session->GetCoPlayRoomGame() : game;
	d["game"] = shown_game;
	d["roomTitle"] = session ? session->GetCoPlayRoomTitle() : QString();
	d["public"] = is_public;
	const int mix = session ? session->GetCoPlayMixMode() : 0;
	d["mixText"] = mix == 2 ? tr("Only the host plays") : (mix == 1 ? tr("One at a time") : tr("Everybody plays together"));
	const int policy = session ? session->GetCoPlayJoinPolicy() : 0;
	d["policyText"] = policy == 2 ? tr("Join and play") : (policy == 1 ? tr("Join as viewers") : tr("Ask to join"));
	const bool web = hosting && session->GetCoPlayWebGuestsOn();
	d["browsers"] = web;

	QString join_url;
	QVariantList steps;
	const QString room = d["roomTitle"].toString();
	const QString host_for_steps = host_name.isEmpty() ? tr("the host") : host_name;
	const QString last_step = policy == 2 ? tr("Connect a controller and join – you play right away.")
		: policy == 1 ? tr("Connect a controller and join – %1 lets you play.").arg(host_for_steps)
		: tr("Connect a controller and knock – %1 lets you in.").arg(host_for_steps);
	// A supporter's own room link, while it leads to this session: shown and in the QR code in
	// place of the room list, public room or not (docs/supporters.md)
	const QString room_link = hosting ? session->GetCoPlayRoomLink() : QString();
	d["joinLink"] = !room_link.isEmpty();
	// The viewer queue (docs/viewer-queue.md): its link and how to get in line, and who plays and is next. Also
	// on the stream of a guest the host lets run its queue: "Play with" that guest, whose viewers they are
	const bool runs_queue = session && !hosting && session->CoPlayQueueManaging();
	const QVariantMap queue = hosting || runs_queue ? session->GetCoPlayQueue() : QVariantMap();
	QVariantMap queue_shown;
	if(queue.value(QStringLiteral("on")).toBool() && !queue.value(QStringLiteral("link")).toString().isEmpty())
	{
		// Who is in the room by now and asked to be left out of streams: as everywhere
		QStringList playing, next;
		for(const QVariant &v : queue.value(QStringLiteral("playing")).toList())
		{
			const QVariantMap e = v.toMap();
			playing << left_out_names.value(e.value(QStringLiteral("slot")).toInt(), e.value(QStringLiteral("name")).toString());
		}
		const QVariantList line = queue.value(QStringLiteral("line")).toList();
		for(const QVariant &v : line)
		{
			if(next.size() >= 3)
				break;
			next << v.toMap().value(QStringLiteral("name")).toString();
		}
		// The streamer the viewers know: the guest who runs the queue, on its stream and the host's alike
		const QString manager = left_out_names.value(queue.value(QStringLiteral("managerSlot")).toInt(), queue.value(QStringLiteral("managerName")).toString());
		const QString runner = runs_queue ? own_name : manager;
		queue_shown[QStringLiteral("title")] = tr("Play with %1").arg(!runner.isEmpty() ? runner : host_for_steps);
		queue_shown[QStringLiteral("seats")] = queue.value(QStringLiteral("seats")).toInt();
		queue_shown[QStringLiteral("playing")] = playing;
		queue_shown[QStringLiteral("next")] = next;
		// (the guest who runs it gets at most the first 100 of the line, and how many wait)
		const int waiting = std::max(static_cast<int>(line.size()), queue.value(QStringLiteral("lineCount")).toInt());
		queue_shown[QStringLiteral("more")] = std::max(0, waiting - static_cast<int>(next.size()));
		// "!join CODE" only where the app reads a chat of the stream, on whichever platform
		// (on the host's own stream while a guest runs it: that guest's chat, as the page says)
		const bool reads_chat = manager.isEmpty() ? session->CoPlayQueueReadsChat()
			: queue.contains(QStringLiteral("chatRead")) ? queue.value(QStringLiteral("chatRead")).toBool()
			: !queue.value(QStringLiteral("chatOf")).toString().isEmpty(); // a host before 1.4.5
		queue_shown[QStringLiteral("then")] = reads_chat && !manager.isEmpty() ? tr("Then type !join and the code from the page in %1's chat").arg(manager)
			: reads_chat ? tr("Then type !join and the code from the page in chat")
			: tr("Keep the page open: it joins by itself when it is your turn");
		queue_shown[QStringLiteral("chat")] = reads_chat;
	}
	d["queue"] = queue_shown;
	if(!queue_shown.isEmpty())
	{
		join_url = queue.value(QStringLiteral("link")).toString();
		steps << tr("Open the link below on a computer, or scan the code with a phone.")
		      << (queue_shown.value(QStringLiteral("chat")).toBool() ? tr("Type !join and the code from the page in chat.") : tr("Get in line with your name."))
		      << tr("Wait for your turn: you hear a sound when it comes.");
		d["joinMode"] = QStringLiteral("queue");
	}
	else if(!room_link.isEmpty())
	{
		join_url = room_link;
		if(web)
		{
			steps << tr("Open the link below in Chrome, Edge, Firefox or Safari.")
			      << tr("It leads straight to this session, no download.")
			      << last_step;
			d["joinMode"] = QStringLiteral("web");
		}
		else
		{
			steps << tr("Get ControlTogether, free for Windows, macOS and Linux.")
			      << tr("Join → paste the link below.")
			      << last_step;
			d["joinMode"] = QStringLiteral("app");
		}
	}
	else if(is_public && web)
	{
		QString page = session->GetCoPlayWebPage();
		join_url = page.isEmpty() ? QString::fromLatin1(kDefaultPage) : page;
		steps << tr("Open the link below in Chrome, Edge, Firefox or Safari.")
		      << tr("Pick “%1” under Public rooms.").arg(room)
		      << last_step;
		d["joinMode"] = QStringLiteral("web");
	}
	else if(is_public)
	{
		join_url = QString::fromLatin1(kAppPage);
		steps << tr("Get ControlTogether from the link below.")
		      << tr("Join → Public rooms → “%1”.").arg(room)
		      << last_step;
		d["joinMode"] = QStringLiteral("app");
	}
	else
	{
		steps << tr("Ask in the chat for an invite.")
		      << tr("%1 sends it to you.").arg(host_for_steps)
		      << tr("Open it with ControlTogether or in your browser.");
		d["joinMode"] = QStringLiteral("invite");
	}
	d["steps"] = steps;
	d["joinUrl"] = join_url;
	// The app's name in the corner: a supporter may hide it
	d["showBrand"] = map.value("show_brand").toBool() || !supporter::Valid(settings->GetSupporterKey());
	d["joinShown"] = join_url == QLatin1String(kAppPage) ? QString::fromLatin1(kAppPageShown) : ShownUrl(join_url);
	BuildQr(join_url);
	d["qrRows"] = qr_rows;

	// ---- the clocks
	const int countdown_minutes = std::max(1, map.value("countdown_minutes").toInt());
	const qint64 countdown_left = countdown_end_ms > now ? countdown_end_ms - now : 0;
	const qint64 countdown_secs = (countdown_left + 999) / 1000;
	d["countdown"] = countdown_end_ms > 0
		? QStringLiteral("%1:%2").arg(countdown_secs / 60, 2, 10, QLatin1Char('0')).arg(countdown_secs % 60, 2, 10, QLatin1Char('0'))
		: QStringLiteral("%1:00").arg(countdown_minutes, 2, 10, QLatin1Char('0'));
	d["countdownDone"] = countdown_end_ms > 0 && countdown_left == 0;
	d["progress"] = countdown_end_ms > 0
		? std::clamp(1.0 - static_cast<double>(countdown_left) / (countdown_minutes * 60000.0), 0.0, 1.0) : 0.0;
	const qint64 break_left = break_end_ms > now ? break_end_ms - now : 0;
	d["breakMinutes"] = static_cast<int>(std::max<qint64>(1, (break_left + 59999) / 60000));
	const qint64 together_ms = session_start_ms > 0 ? (session_end_ms > 0 ? session_end_ms : now) - session_start_ms : 0;
	const int together_min = static_cast<int>(together_ms / 60000);
	d["togetherText"] = together_min >= 60 ? tr("%1 h %2 min").arg(together_min / 60).arg(together_min % 60)
		: tr("%n min", "", std::max(1, together_min));
	d["seenNames"] = seen_names;
	d["seenCount"] = seen_names.size();

	// ---- the connection, for Technical difficulties
	QVariantList rows;
	auto row = [&rows](const QString &what, const QString &state, const QString &tone) {
		QVariantMap r;
		r["what"] = what;
		r["state"] = state;
		r["tone"] = tone;
		rows.append(r);
	};
	if(session && session->IsCoPlayGuest())
		row(tr("Host"), session->IsCoPlayReconnecting() ? tr("Reconnecting…") : tr("Connected"),
			session->IsCoPlayReconnecting() ? QStringLiteral("wait") : QStringLiteral("good"));
	else
		row(tr("Console"), reconnecting ? tr("Reconnecting…") : (session ? tr("Connected") : tr("Not connected")),
			reconnecting ? QStringLiteral("wait") : (session ? QStringLiteral("good") : QStringLiteral("bad")));
	row(tr("Voice chat"), session && session->GetCoPlayVoiceOn() ? tr("Connected") : tr("Off"),
		session && session->GetCoPlayVoiceOn() ? QStringLiteral("good") : QStringLiteral("neutral"));
	row(tr("Players"), tr("%n in the room", "", static_cast<int>(players.size())), QStringLiteral("good"));
	d["connection"] = rows;

	// ---- what the player filled in
	const QString channel = map.value("channel").toString().trimmed();
	d["channelLine"] = channel.isEmpty() ? QString() : QStringLiteral("twitch.tv/%1").arg(channel);
	const QString next = map.value("next_stream").toString().trimmed();
	d["nextLine"] = next.isEmpty() ? QString() : tr("Next stream: %1").arg(next);
	qml_data = d; // fill() reads the players from here
	QVariantMap texts;
	for(const char *key : { "starting_title", "starting_line", "lobby_title", "lobby_line", "brb_title", "brb_line",
		"play_title", "play_line", "difficulties_title", "difficulties_line", "difficulties_footer", "ending_title" })
		texts[QLatin1String(key)] = fill(map.value(key).toString());
	d["texts"] = texts;

	// ---- the game's picture: a fresh one now and then, while a scene shows it
	const QString shown_scene = shown();
	const bool picture_shown = session && (page_clients > 0 || shown_scene == QLatin1String("play")
		|| shown_scene == QLatin1String("brb") || shown_scene == QLatin1String("lobby"));
	if(picture_shown && now - picture_asked_ms > 8000)
	{
		picture_asked_ms = now;
		picture_wanted.storeRelaxed(1);
	}
	const bool has_picture = !game_picture.isEmpty();
	d["hasGamePicture"] = has_picture;

	QVariantMap qml = d;
	qml["gamePicture"] = has_picture
		? QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(game_picture.toBase64()) : QString();
	QVariantMap page = d;
	page["players"] = page_players;
	page.remove("qrRows");
	page["qr"] = qr_svg.isEmpty() ? QString() : QStringLiteral("/scene/qr.svg?v=%1").arg(qHash(qr_url));
	page["gamePicture"] = has_picture ? QStringLiteral("/scene/game.jpg?v=%1").arg(picture_serial) : QString();
	// The music, for the pages to play: how loud, and how many of the player's own files
	// (their names stay here: the page asks for them by number)
	QVariantMap music;
	for(const char *id : { "starting", "brb", "ending" })
	{
		const QString s = QString::fromLatin1(id);
		QVariantMap m;
		m["on"] = map.value(QStringLiteral("music_%1_on").arg(s)).toBool();
		m["volume"] = map.value(QStringLiteral("music_%1_volume").arg(s)).toInt();
		const QStringList files = map.value(QStringLiteral("music_%1_files").arg(s)).toStringList();
		const bool own = map.value(QStringLiteral("music_%1_source").arg(s)).toString() == QLatin1String("own") && !files.isEmpty();
		m["own"] = own ? files.size() : 0;
		m["shuffle"] = map.value(QStringLiteral("music_%1_shuffle").arg(s)).toBool();
		// A new list of files: the pages load them anew
		m["serial"] = static_cast<int>(qHash(files.join(QLatin1Char('\n'))) & 0x7fffffff);
		music[s] = m;
	}
	page["music"] = music;
	// The look: its colours, its background (by its id, so that a new look loads anew) and
	// which tracks are the look's own (the pages ask for "builtin" either way)
	const QVariantMap t = theme();
	QVariantMap page_theme;
	page_theme["colors"] = t.value(QStringLiteral("colors"));
	page_theme["background"] = t.value(QStringLiteral("background")).toString().isEmpty() ? QString()
		: QStringLiteral("/scene/look/background?v=%1").arg(look());
	page_theme["id"] = look();
	// The look's face on the big headings, from the overlay server (/scene/look/font)
	QVariantMap page_face = t.value(QStringLiteral("typeface")).toMap();
	page_face.remove(QStringLiteral("family"));
	page_face[QStringLiteral("url")] = page_face.value(QStringLiteral("on")).toBool()
		? QStringLiteral("/scene/look/font?v=%1").arg(look()) : QString();
	page_theme["typeface"] = page_face;
	page["theme"] = page_theme;

	const QByteArray json = QJsonDocument(QJsonObject::fromVariantMap(page)).toJson(QJsonDocument::Compact);
	// The page's data names the picture by its number, so this covers a new picture too
	const bool changed = json != page_json;
	page_json = json;
	qml_data = qml;
	if(changed)
		emit dataChanged();
}

// ------------------------------------------------------------------ music

void LiveScenes::chooseMusicFiles(const QString &scene)
{
	if(!SceneMusic::HasMusic(scene))
		return;
	const QStringList files = QFileDialog::getOpenFileNames(QApplication::focusWidget(), tr("Choose music for this scene"), QString(),
		tr("Music (*.mp3 *.ogg *.opus *.flac *.wav)"));
	if(files.isEmpty())
		return;
	const QString key = QStringLiteral("music_%1_files").arg(scene);
	QStringList list = map.value(key).toStringList();
	for(const QString &f : files)
	{
		if(!list.contains(f))
			list.append(f);
	}
	set(key, list);
	set(QStringLiteral("music_%1_source").arg(scene), QStringLiteral("own"));
	music_notes.remove(scene);
	emit musicNotesChanged();
}

void LiveScenes::removeMusicFile(const QString &scene, int index)
{
	const QString key = QStringLiteral("music_%1_files").arg(scene);
	QStringList list = map.value(key).toStringList();
	if(index < 0 || index >= list.size())
		return;
	list.removeAt(index);
	set(key, list);
	music_notes.remove(scene);
	emit musicNotesChanged();
}

void LiveScenes::SetMusicNote(const QString &scene, const QString &note)
{
	if(music_notes.value(scene).toString() == note)
		return;
	music_notes[scene] = note;
	emit musicNotesChanged();
}

// ------------------------------------------------------------------ looks

QVariantList LiveScenes::looks() const
{
	return looks_cache.Get(this, [this] { return BuildLooks(); });
}

QVariantList LiveScenes::BuildLooks() const
{
	QVariantList list = scenepacks::Installed(scenepacks::Folder());
	for(QVariant &v : list)
	{
		QVariantMap m = v.toMap();
		m[QStringLiteral("locked")] = !scenepacks::Usable(m, looks_redeemed, supporter_valid, looks_proven, supporter::ProofsNeeded());
		v = m;
	}
	return list;
}

QVariantMap LiveScenes::ChosenLook() const
{
	const QString id = map.value(QStringLiteral("look")).toString();
	return id.isEmpty() ? QVariantMap() : scenepacks::Look(scenepacks::Folder(), id);
}

QString LiveScenes::look() const
{
	// A look that was removed outside the app is the app's own again, and so is one of a
	// membership without a valid supporter key: that one stays chosen and comes back with a key
	const QVariantMap chosen = ChosenLook();
	return chosen.isEmpty() || !scenepacks::Usable(chosen, looks_redeemed, supporter_valid, looks_proven, supporter::ProofsNeeded()) ? QString()
		: chosen.value(QStringLiteral("id")).toString();
}

QVariantMap LiveScenes::lockedLook() const
{
	const QVariantMap chosen = ChosenLook();
	if(chosen.isEmpty() || scenepacks::Usable(chosen, looks_redeemed, supporter_valid, looks_proven, supporter::ProofsNeeded()))
		return QVariantMap();
	return QVariantMap { { QStringLiteral("id"), chosen.value(QStringLiteral("id")) }, { QStringLiteral("name"), chosen.value(QStringLiteral("name")) } };
}

void LiveScenes::CheckSupporter()
{
	const bool valid = supporter::Valid(settings->GetSupporterKey());
	const QStringList redeemed = settings->GetLooksRedeemed();
	// Bought looks count by their ownership proofs too (supporter::Proven())
	const QStringList proven = supporter::Proven(settings, QStringLiteral("look"));
	if(valid == supporter_valid && redeemed == looks_redeemed && proven == looks_proven)
		return;
	supporter_valid = valid;
	looks_redeemed = redeemed;
	looks_proven = proven;
	// The scenes, the alerts and the OBS pages: the chosen look, or the app's own while it is locked
	emit lookChanged();
	emit storeChanged();
	Refresh();
}

QVariantMap LiveScenes::theme() const
{
	const QVariantMap look_map = scenepacks::Look(scenepacks::Folder(), look());
	QVariantMap t;
	t[QStringLiteral("id")] = look();
	t[QStringLiteral("colors")] = look_map.isEmpty() ? scenepacks::DefaultColors() : look_map.value(QStringLiteral("colors")).toMap();
	const QString background = look_map.value(QStringLiteral("background")).toString();
	t[QStringLiteral("background")] = background.isEmpty() ? QString() : QUrl::fromLocalFile(background).toString();
	// The look's face on the big headings, when it brings one and wants it there (scenepacks.h)
	QVariantMap face = look_map.value(QStringLiteral("typeface")).toMap();
	const QString font = look_map.value(QStringLiteral("skinFiles")).toMap().value(QStringLiteral("font")).toString();
	const QString key = face.value(QStringLiteral("scenes")).toBool() ? font : QString();
	if(key != face_key)
	{
		// Loaded once per font, for the scenes only: the app's own texts never ask for its family
		face_key = key;
		if(face_font_id >= 0)
			QFontDatabase::removeApplicationFont(face_font_id);
		face_font_id = -1;
		face_family.clear();
		QFile file(key);
		if(!key.isEmpty() && file.open(QIODevice::ReadOnly) && file.size() <= scenepacks::kMaxSkinFont)
		{
			face_font_id = QFontDatabase::addApplicationFontFromData(file.readAll());
			face_family = QFontDatabase::applicationFontFamilies(face_font_id).value(0);
			// Glyphs the face lacks come from the app's own font
			if(!face_family.isEmpty())
				QFont::insertSubstitution(face_family, QStringLiteral("Plus Jakarta Sans"));
		}
	}
	face[QStringLiteral("on")] = !face_family.isEmpty();
	face[QStringLiteral("family")] = face_family;
	t[QStringLiteral("typeface")] = face;
	// Which part of its picture stands in the upright one of a live stream: the pack's own word, or, for one from
	// before packs said it, the project's list
	QVariantMap upright = look_map.value(QStringLiteral("upright")).toMap();
	for(const QVariant &v : store_list)
	{
		if(upright.isEmpty() && !look_map.isEmpty() && v.toMap().value(QStringLiteral("id")).toString() == look())
			upright = v.toMap().value(QStringLiteral("upright")).toMap();
	}
	t[QStringLiteral("upright")] = upright;
	return t;
}

QByteArray LiveScenes::LookFont(QByteArray *type) const
{
	const QVariantMap look_map = scenepacks::Look(scenepacks::Folder(), look());
	if(!look_map.value(QStringLiteral("typeface")).toMap().value(QStringLiteral("scenes")).toBool())
		return QByteArray();
	const QString path = look_map.value(QStringLiteral("skinFiles")).toMap().value(QStringLiteral("font")).toString();
	QFile file(path);
	if(path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > scenepacks::kMaxSkinFont)
		return QByteArray();
	*type = path.endsWith(QLatin1String(".otf")) ? "font/otf" : "font/ttf";
	return file.readAll();
}

void LiveScenes::setLook(const QString &id)
{
	const QVariantMap look_map = id.isEmpty() ? QVariantMap() : scenepacks::Look(scenepacks::Folder(), id);
	const QString chosen = look_map.isEmpty() ? QString() : id;
	// A look of a membership without a valid supporter key stays listed, but cannot be chosen
	if(chosen == map.value(QStringLiteral("look")).toString() || (!look_map.isEmpty() && !scenepacks::Usable(look_map, looks_redeemed, supporter_valid, looks_proven, supporter::ProofsNeeded())))
		return;
	map.insert(QStringLiteral("look"), chosen);
	emit lookChanged();
	Store(QStringLiteral("look"), chosen);
	// Chosen once: no longer "New this week" among the installed ones, and no notice for it
	if(!chosen.isEmpty() && !settings->GetLooksTried().contains(chosen))
	{
		Remember(&Settings::GetLooksTried, &Settings::SetLooksTried, chosen);
		emit storeChanged();
	}
}

QString LiveScenes::installLookFile(const QString &path)
{
	QFile file(path);
	if(!file.open(QIODevice::ReadOnly))
		return tr("The file could not be opened.");
	if(file.size() > scenepacks::kMaxPackFile)
		return tr("This file is too large to be a pack.");
	scenepacks::Pack pack;
	QString error;
	if(!scenepacks::Read(file.readAll(), pack, &error) || !scenepacks::Install(scenepacks::Folder(), pack, &error))
		return error;
	Remember(&Settings::GetLooksArrived, &Settings::SetLooksArrived, pack.id);
	emit lookChanged();
	setLook(pack.id);
	emit storeChanged();
	return QString();
}

QString LiveScenes::installLook()
{
	const QString path = QFileDialog::getOpenFileName(nullptr, tr("Install a look"), QString(), tr("Looks (*.psrptpack)"));
	return path.isEmpty() ? QString() : installLookFile(path);
}

void LiveScenes::removeLook(const QString &id)
{
	// The chosen one, also while it is locked: the app's own from here on
	if(!id.isEmpty() && id == map.value(QStringLiteral("look")).toString())
		setLook(QString());
	scenepacks::Remove(scenepacks::Folder(), id);
	emit lookChanged();
}

// ------------------------------------------------------------------ the project's looks

/**
 * Where the project's looks are (server/looks/psrpt_looks.php). Built in, never a setting: the
 * supporter key, the owner token and the codes go there and nowhere else, as with the room links.
 */
static QString LooksUrl()
{
	return supporter::LooksUrl();
}

/** The server's error, or what went wrong on the way, in words. */
static QString StoreError(QNetworkReply *reply, const QByteArray &body)
{
	const QString said = QJsonDocument::fromJson(body).object().value(QStringLiteral("error")).toString();
	if(!said.isEmpty())
		return said;
	const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	return status ? LiveScenes::tr("The looks answered with %1.").arg(status) : reply->errorString();
}

void LiveScenes::listen(const QString &look, const QString &show)
{
	// its music, or its alerts' sounds (the looks server's "sounds"); again: it stops
	const QString what = show == QLatin1String("sounds") ? QStringLiteral("sounds") : QStringLiteral("music");
	const bool again = look == listening_look && what == listening_show;
	stopListening();
	if(again)
		return;
	QString url;
	for(const QVariant &v : store_list)
	{
		const QVariantMap m = v.toMap();
		if(m.value(QStringLiteral("id")).toString() == look && m.value(QStringLiteral("preview")).toBool()
			&& m.value(QStringLiteral("shows")).toStringList().contains(what))
			url = LooksUrl() + QStringLiteral("?v=1&preview=") + QString::fromLatin1(QUrl::toPercentEncoding(look)) + QStringLiteral("&show=") + what;
	}
#ifdef CHIAKI_HAVE_MULTIMEDIA
	if(url.isEmpty())
		return;
	listening_look = look;
	listening_show = what;
	listening_busy = true;
	emit listeningChanged();
	const quint64 serial = ++listening_serial;
	if(!store_net)
		store_net = new QNetworkAccessManager(this);
	QNetworkRequest request{QUrl(url)};
	request.setTransferTimeout(20000);
	looksfetch::Get(store_net, request, this, [this, serial](QNetworkReply *reply) {
		reply->deleteLater();
		if(serial != listening_serial)
			return;
		// A piece of about 15 s: a few hundred kB; nothing larger is decoded
		const QByteArray bytes = reply->error() == QNetworkReply::NoError ? reply->read(4 * 1024 * 1024) : QByteArray();
		sound::Pcm pcm;
		QAudioFormat format;
		format.setSampleRate(sound::kRate);
		format.setChannelCount(2);
		format.setSampleFormat(QAudioFormat::Int16);
		const QAudioDevice device = QMediaDevices::defaultAudioOutput();
		if(bytes.isEmpty() || !sound::DecodeAll(bytes, &pcm) || pcm.empty() || device.isNull() || !device.isFormatSupported(format))
		{
			qCWarning(chiakiGui) << "A look's music for the shop could not be played:" << reply->errorString();
			stopListening();
			return;
		}
		auto *sink = new QAudioSink(device, format, this);
		auto *buffer = new QBuffer(sink);
		buffer->setData(QByteArray(reinterpret_cast<const char *>(pcm.data()), static_cast<qsizetype>(pcm.size() * sizeof(int16_t))));
		buffer->open(QIODevice::ReadOnly);
		sink->setVolume(0.7);
		listening_sink = sink;
		listening_busy = false;
		emit listeningChanged();
		connect(sink, &QAudioSink::stateChanged, this, [this, sink](QAudio::State state) {
			if((state == QAudio::IdleState || state == QAudio::StoppedState) && sink == listening_sink)
				stopListening();
		});
		sink->start(buffer);
	});
#else
	Q_UNUSED(url);
#endif
}

void LiveScenes::stopListening()
{
	++listening_serial;
#ifdef CHIAKI_HAVE_MULTIMEDIA
	if(auto *sink = qobject_cast<QAudioSink *>(listening_sink))
	{
		listening_sink = nullptr;
		sink->disconnect(this);
		sink->stop();
		sink->deleteLater();
	}
#endif
	listening_sink = nullptr;
	if(listening_look.isEmpty() && !listening_busy)
		return;
	listening_look.clear();
	listening_show.clear();
	listening_busy = false;
	emit listeningChanged();
}

QVariantList LiveScenes::storeLooks() const
{
	return store_cache.Get(this, [this] { return BuildStoreLooks(); });
}

QVariantList LiveScenes::BuildStoreLooks() const
{
	QMap<QString, int> installed;
	QMap<QString, QString> accents;
	QSet<QString> locked;
	for(const QVariant &v : scenepacks::Installed(scenepacks::Folder()))
	{
		const QVariantMap m = v.toMap();
		installed.insert(m.value(QStringLiteral("id")).toString(), std::max(1, m.value(QStringLiteral("version")).toInt()));
		accents.insert(m.value(QStringLiteral("id")).toString(), m.value(QStringLiteral("colors")).toMap().value(QStringLiteral("accent")).toString());
		// Installed with the membership, and no valid key: no Install or Update, as in looks()
		if(!scenepacks::Usable(m, looks_redeemed, supporter_valid, looks_proven, supporter::ProofsNeeded()))
			locked.insert(m.value(QStringLiteral("id")).toString());
	}
	const QStringList redeemed = settings->GetLooksRedeemed();
	// The look of the week: new by UTC date as the server counts, chosen here at least once
	const QDate today = QDateTime::currentDateTimeUtc().date();
	const QStringList tried = settings->GetLooksTried();
	const QStringList noticed = settings->GetLooksNoticed();
	const QStringList by_themselves = settings->GetLooksByThemselves();
	const QLocale locale = weeklylook::Locale();
	QVariantList out;
	for(const QVariant &v : store_list)
	{
		QVariantMap m = v.toMap();
		const QString id = m.value(QStringLiteral("id")).toString();
		const int version = std::max(1, m.value(QStringLiteral("version")).toInt());
		m[QStringLiteral("installed")] = installed.contains(id);
		m[QStringLiteral("update")] = installed.contains(id) && installed.value(id) < version;
		m[QStringLiteral("busy")] = store_busy.contains(id);
		m[QStringLiteral("owned")] = redeemed.contains(id);
		m[QStringLiteral("locked")] = locked.contains(id) && !redeemed.contains(id);
		const QString kofi = m.value(QStringLiteral("kofi")).toString();
		m[QStringLiteral("shopUrl")] = kofi.isEmpty() ? QStringLiteral("https://ko-fi.com/crypto90/shop") : QStringLiteral("https://ko-fi.com/s/") + kofi;
		m[QStringLiteral("previewUrl")] = m.value(QStringLiteral("preview")).toBool()
			? LooksUrl() + QStringLiteral("?v=1&preview=") + QString::fromLatin1(QUrl::toPercentEncoding(id)) : QString();
		// More of it for the shop, by name (lobby, brb, play, difficulties, ending, ground, alerts, music): its address
		QVariantMap shows;
		if(m.value(QStringLiteral("preview")).toBool())
		{
			for(const QString &show : m.value(QStringLiteral("shows")).toStringList())
				shows.insert(show, m.value(QStringLiteral("previewUrl")).toString() + QStringLiteral("&show=") + show);
		}
		m[QStringLiteral("showUrls")] = shows;
		const QDate from = weeklylook::Day(m.value(QStringLiteral("from")).toString());
		const bool fresh = weeklylook::IsNew(from, today);
		m[QStringLiteral("day")] = from.isValid() ? weeklylook::ShortDay(from, locale) : QString();
		m[QStringLiteral("isNew")] = fresh;
		m[QStringLiteral("tried")] = tried.contains(id);
		m[QStringLiteral("noticed")] = noticed.contains(id);
		m[QStringLiteral("ribbon")] = fresh && (!installed.contains(id) || !tried.contains(id));
		m[QStringLiteral("byItself")] = installed.contains(id) && by_themselves.contains(id);
		if(m.value(QStringLiteral("accent")).toString().isEmpty())
			m[QStringLiteral("accent")] = accents.value(id);
		out.append(m);
	}
	return out;
}

void LiveScenes::refreshStore()
{
	if(!store_net)
		store_net = new QNetworkAccessManager(this);
	QUrl url(LooksUrl());
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	url.setQuery(q);
	QNetworkRequest request(url);
	request.setTransferTimeout(15000);
	looksfetch::Get(store_net, request, this, [this](QNetworkReply *reply) {
		reply->deleteLater();
		const QByteArray body = reply->readAll();
		const QJsonObject o = QJsonDocument::fromJson(body).object();
		if(reply->error() != QNetworkReply::NoError || !o.value(QStringLiteral("ok")).toBool())
		{
			store_problem = tr("The project's looks could not be listed: %1").arg(StoreError(reply, body));
			list_retry.Failed("The looks' list", store_problem);
			emit storeChanged();
			return;
		}
		list_retry.Succeeded();
		// The released looks newest first, and the next one by its day, hint and tease alone (weeklylook.h)
		const weeklylook::Answer answer = weeklylook::Parse(o, QDateTime::currentDateTimeUtc().date());
		// A look the list did not have before came out: the lists of its pieces are asked again (looksReleased)
		QSet<QString> before;
		for(const QVariant &v : store_list)
			before.insert(v.toMap().value(QStringLiteral("id")).toString());
		bool released = false;
		for(const QVariant &v : answer.looks)
			released = released || (!before.isEmpty() && !before.contains(v.toMap().value(QStringLiteral("id")).toString()));
		const QVariant stood = theme().value(QStringLiteral("upright"));
		store_list = answer.looks;
		// The scenes of the look on now stand upright as the list says from here on
		if(theme().value(QStringLiteral("upright")) != stood)
			emit lookChanged();
		store_next.clear();
		if(!answer.next.isEmpty())
		{
			store_next = answer.next;
			const QByteArray picture = weeklylook::TeasePicture(weeklylook::Tease(answer.next.value(QStringLiteral("tease")).toByteArray()));
			store_next[QStringLiteral("tease")] = picture.isEmpty() ? QString()
				: QStringLiteral("data:image/png;base64,") + QString::fromLatin1(picture.toBase64());
		}
		store_problem.clear();
		emit storeChanged();
		if(released)
			emit looksReleased();
		AfterStore();
	});
}

void LiveScenes::ArmReleaseTimer()
{
	// Not every app in the same second: up to releaseday::kSpreadMs later
	const qint64 ms = releaseday::MsToNextRelease(QDateTime::currentDateTimeUtc(),
		static_cast<qint64>(QRandomGenerator::global()->bounded(static_cast<quint32>(releaseday::kSpreadMs))) + 20000);
	release_timer.start(static_cast<int>(std::min<qint64>(ms, 24LL * 3600 * 1000 + releaseday::kSpreadMs + 20000)));
}

void LiveScenes::installStoreLook(const QString &id)
{
	InstallStore(id, true, false);
}

void LiveScenes::addStoreLook(const QString &id)
{
	InstallStore(id, false, false);
}

void LiveScenes::InstallStore(const QString &id, bool use, bool by_itself)
{
	// A look bought on Ko-fi comes as this installation (its pack then names the order), any other
	// with the supporter key
	const bool owned = settings->GetLooksRedeemed().contains(id);
	const QString key = settings->GetSupporterKey();
	if(store_busy.contains(id))
		return;
	// An earned look (Kindred) comes only with its code, never with the supporter key
	bool earned = false;
	for(const QVariant &v : store_list)
	{
		if(v.toMap().value(QStringLiteral("id")).toString() == id)
			earned = v.toMap().value(QStringLiteral("earned")).toBool();
	}
	if(!owned && earned)
	{
		if(!by_itself)
		{
			store_problem = tr("This look is earned with friends: Friends, Bring your friends.");
			emit storeChanged();
		}
		return;
	}
	if(!owned && !supporter::Valid(key))
	{
		if(by_itself)
			return;
		// Said, never a click that does nothing: the key may have run out while the page was open
		store_problem = tr("This look needs a valid supporter key (Settings › Supporter), or its code from Ko-fi.");
		CheckSupporter();
		emit storeChanged();
		return;
	}
	if(!store_net)
		store_net = new QNetworkAccessManager(this);
	QByteArray body = "v=1&action=get&id=" + QUrl::toPercentEncoding(id)
		+ (owned ? "&owner=" + QUrl::toPercentEncoding(supporter::OwnerToken(settings)) : "&key=" + QUrl::toPercentEncoding(key));
	QNetworkRequest request{QUrl(LooksUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setTransferTimeout(120000);
	QNetworkReply *reply = store_net->post(request, body);
	// A pack is at most kMaxPackFile: whatever says it is larger is not one
	connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
		if(received > scenepacks::kMaxPackFile || total > scenepacks::kMaxPackFile)
			reply->abort();
	});
	store_busy.insert(id);
	emit storeChanged();
	connect(reply, &QNetworkReply::finished, this, [this, reply, id, use, by_itself] {
		reply->deleteLater();
		store_busy.remove(id);
		const QByteArray bytes = reply->readAll();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		scenepacks::Pack pack;
		QString error;
		if(reply->error() != QNetworkReply::NoError || status != 200)
			error = StoreError(reply, bytes);
		else if(!scenepacks::Read(bytes, pack, &error))
			error = error.isEmpty() ? tr("It is not a look.") : error;
		else if(pack.id != id)
			error = tr("The look that came is not the one asked for.");
		else
			scenepacks::Install(scenepacks::Folder(), pack, &error);
		if(!error.isEmpty())
		{
			// One by itself is tried again with the next list, without a word on the page
			if(!by_itself)
				store_problem = tr("The look could not be installed: %1").arg(error);
			emit storeChanged();
			if(by_itself)
				InstallNextByItself();
			return;
		}
		if(!by_itself)
			store_problem.clear();
		// Installed here once: one removed later is not installed by itself again
		Remember(&Settings::GetLooksArrived, &Settings::SetLooksArrived, pack.id);
		if(by_itself)
			Remember(&Settings::GetLooksByThemselves, &Settings::SetLooksByThemselves, pack.id);
		// Fetched with the key it was just checked by: the looks of the membership know it too
		CheckSupporter();
		emit lookChanged();
		if(use)
			setLook(pack.id);
		emit storeChanged();
		if(by_itself)
			InstallNextByItself();
	});
}

// ------------------------------------------------------------------ the look of the week

QVariantMap LiveScenes::nextLook() const
{
	const QDate day = weeklylook::Day(store_next.value(QStringLiteral("from")).toString());
	const QDateTime now = QDateTime::currentDateTime();
	// Out by now: the next list has it among the others
	if(!day.isValid() || day <= now.toUTC().date())
		return QVariantMap();
	const QLocale locale = weeklylook::Locale();
	const weeklylook::Countdown left = weeklylook::Until(day, now);
	QVariantMap m = store_next;
	m[QStringLiteral("day")] = weeklylook::ShortDay(day, locale);
	m[QStringLiteral("date")] = weeklylook::LongDay(day, locale);
	m[QStringLiteral("weekday")] = locale.dayName(day.dayOfWeek());
	m[QStringLiteral("days")] = left.days;
	m[QStringLiteral("when")] = left.when == weeklylook::When::Today ? tr("today")
		: left.when == weeklylook::When::Tomorrow ? tr("tomorrow") : tr("in %1 days").arg(left.days);
	return m;
}

bool LiveScenes::UsesScenes() const
{
	return !map.value(QStringLiteral("look")).toString().isEmpty() || !settings->GetLooksTried().isEmpty()
		|| !scenepacks::Installed(scenepacks::Folder()).isEmpty() || settings->GetOverlayEnabled()
		|| settings->GetValue(QStringLiteral("live/live-stream-key-twitch_saved"), false).toBool()
		|| settings->GetValue(QStringLiteral("live/live-stream-key-custom_saved"), false).toBool()
		|| !settings->GetValue(QStringLiteral("twitch/login")).toString().isEmpty();
}

void LiveScenes::RefreshDue()
{
	if(session)
	{
		store_due = true;
		return;
	}
	store_due = false;
	// Everybody: the start page's head shows this week's look (Main.qml weeklyLook). The notice goes
	// to those who use scenes or asked for it, the installs by themselves to supporters (AfterStore())
	refreshStore();
}

void LiveScenes::CheckDay()
{
	const QDate utc = QDateTime::currentDateTimeUtc().date();
	const QDate local = QDate::currentDate();
	if(utc == day_utc && local == day_local)
		return;
	day_utc = utc;
	day_local = local;
	emit storeChanged();
	// The next look is out: the list has it now
	const QDate next = weeklylook::Day(store_next.value(QStringLiteral("from")).toString());
	if(next.isValid() && next <= utc)
		RefreshDue();
}

void LiveScenes::WeeklySettingsChanged()
{
	emit storeChanged();
	if(store_list.isEmpty())
		RefreshDue();
	else
		AfterStore();
}

void LiveScenes::AfterStore()
{
	// Never during a session: an install could make the stream stutter, a notice would cover the game
	if(session)
	{
		weekly_due = true;
		return;
	}
	weekly_due = false;
	const QDate today = QDateTime::currentDateTimeUtc().date();
	if(supporter_valid && settings->GetLooksAutoInstall())
	{
		by_itself_queue = weeklylook::ToInstall(storeLooks(), today, settings->GetLooksArrived());
		InstallNextByItself();
	}
	if(weekly_notice.isEmpty() && (UsesScenes() || settings->GetLooksTellMe()))
	{
		const QString id = weeklylook::NoticeFor(store_list, today, settings->GetLooksNoticed(), settings->GetLooksTried());
		for(const QVariant &v : storeLooks())
		{
			const QVariantMap look = v.toMap();
			if(id.isEmpty() || look.value(QStringLiteral("id")).toString() != id)
				continue;
			const QVariantMap next = nextLook();
			weekly_notice = QVariantMap {
				{ QStringLiteral("id"), id },
				{ QStringLiteral("name"), look.value(QStringLiteral("name")) },
				{ QStringLiteral("previewUrl"), look.value(QStringLiteral("previewUrl")) },
				{ QStringLiteral("accent"), look.value(QStringLiteral("accent")) },
				{ QStringLiteral("hint"), next.value(QStringLiteral("hint")).toString() },
				{ QStringLiteral("weekday"), next.value(QStringLiteral("weekday")).toString() },
			};
			emit weeklyNoticeChanged();
			break;
		}
	}
}

void LiveScenes::InstallNextByItself()
{
	if(session)
	{
		// The rest when the session is over
		if(!by_itself_queue.isEmpty())
			weekly_due = true;
		return;
	}
	if(!supporter_valid || !settings->GetLooksAutoInstall())
	{
		by_itself_queue.clear();
		return;
	}
	// One at a time; one being fetched already (a click) is left to that
	while(!by_itself_queue.isEmpty())
	{
		const QString id = by_itself_queue.takeFirst();
		if(store_busy.contains(id))
			continue;
		InstallStore(id, false, true);
		return;
	}
}

void LiveScenes::weeklyNoticeShown(const QString &id)
{
	if(id.isEmpty())
		return;
	const bool known = settings->GetLooksNoticed().contains(id);
	Remember(&Settings::GetLooksNoticed, &Settings::SetLooksNoticed, id);
	// The start page's "New this week" stops calling (storeLooks' noticed)
	if(!known)
		emit storeChanged();
	if(weekly_notice.value(QStringLiteral("id")).toString() == id)
	{
		weekly_notice.clear();
		emit weeklyNoticeChanged();
	}
}

void LiveScenes::Remember(QStringList (Settings::*get)() const, void (Settings::*set)(const QStringList &), const QString &id)
{
	QStringList ids = (settings->*get)();
	if(id.isEmpty() || ids.contains(id))
		return;
	ids.append(id);
	// Only the last ones: the oldest looks no longer matter
	while(ids.size() > 200)
		ids.removeFirst();
	(settings->*set)(ids);
}

QByteArray LiveScenes::LookBackground(QByteArray *type) const
{
	const QString path = scenepacks::Look(scenepacks::Folder(), look()).value(QStringLiteral("background")).toString();
	QFile file(path);
	if(path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > scenepacks::kMaxBackground)
		return QByteArray();
	*type = path.endsWith(QLatin1String(".png")) ? "image/png" : "image/jpeg";
	return file.readAll();
}

QByteArray LiveScenes::BuiltinMusic(const QString &scene, QByteArray *type) const
{
	// The look's own track for the scene, where it has one
	const QString own = scenepacks::Look(scenepacks::Folder(), look()).value(QStringLiteral("music")).toMap().value(scene).toString();
	if(!own.isEmpty())
	{
		QFile file(own);
		if(file.open(QIODevice::ReadOnly) && file.size() <= scenepacks::kMaxMusic)
		{
			*type = own.endsWith(QLatin1String(".mp3")) ? "audio/mpeg" : own.endsWith(QLatin1String(".flac")) ? "audio/flac" : "audio/ogg";
			return file.readAll();
		}
	}
	QFile file(QStringLiteral(":/sounds/music-%1.flac").arg(scene));
	*type = "audio/flac";
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray LiveScenes::MusicFile(const QString &scene, const QString &which, QByteArray *type) const
{
	if(!SceneMusic::HasMusic(scene))
		return QByteArray();
	if(which == QLatin1String("builtin"))
		return BuiltinMusic(scene, type);
	bool ok = false;
	const int index = which.toInt(&ok);
	const QStringList files = map.value(QStringLiteral("music_%1_files").arg(scene)).toStringList();
	if(!ok || index < 0 || index >= files.size())
		return QByteArray();
	// Only the files the player chose for this scene, by their number
	QFile file(files.at(index));
	if(!file.open(QIODevice::ReadOnly) || file.size() > 128 * 1024 * 1024)
		return QByteArray();
	const QString ext = QFileInfo(files.at(index)).suffix().toLower();
	*type = ext == QLatin1String("mp3") ? "audio/mpeg" : ext == QLatin1String("flac") ? "audio/flac"
		: ext == QLatin1String("wav") ? "audio/wav" : "audio/ogg";
	return file.readAll();
}
