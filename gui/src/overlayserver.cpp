// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "overlayserver.h"
#include "localhttp.h"
#include "liveemotes.h"
#include "liveentrances.h"
#include "skins.h"
#include "livescenes.h"
#include "livealerts.h"
#include "twitchelements.h"
#include "settings.h"
#include "streamsession.h"

#include <coplay/protocol.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUrl>

static const int kMaxRequestBytes = 8192;
static const int kTickMs = 16; // one update per frame at 60 fps
static const qint64 kKeepaliveMs = 10000;
static const char kResourceRoot[] = ":/overlay";
// The pages' WebSocket (RFC 6455): the kinds of frames, and what the first byte of one that is not text says
enum : quint8 { kFrameText = 0x1, kFrameBinary = 0x2, kFrameClose = 0x8, kFramePing = 0x9, kFramePong = 0xa };
enum : char { kFeedVoice = 1, kFeedCam = 2 };
// A page that is so far behind gets no new state and webcams until it has caught up, so that its sound does not have
// to wait behind them; late sound is worse than a gap
static const qint64 kLateMs = 200;
static const qint64 kLateSoundMs = 500;

OverlayServer::OverlayServer(Settings *settings, QObject *parent)
	: QObject(parent), settings(settings)
{
	connect(&server, &QTcpServer::newConnection, this, &OverlayServer::OnNewConnection);
	timer.setInterval(kTickMs);
	timer.setTimerType(Qt::PreciseTimer);
	connect(&timer, &QTimer::timeout, this, &OverlayServer::Tick);
}

OverlayServer::~OverlayServer()
{
	// abort() reports the disconnect right away, which edits the lists: walk copies
	const QList<QTcpSocket *> sockets = event_clients + voice_clients + cam_clients.keys();
	for(QTcpSocket *socket : sockets)
		socket->abort();
	server.close();
}

QStringList OverlayServer::Skins()
{
	return QDir(QString(kResourceRoot) + "/cryptopad/templates").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

QString OverlayServer::Url() const
{
	if(!server.isListening())
		return QString();
	return QStringLiteral("http://localhost:%1/").arg(server.serverPort());
}

void OverlayServer::ApplySettings()
{
	bool enabled = settings->GetOverlayEnabled();
	int port = settings->GetOverlayPort();
	if(port < 1 || port > 65535)
		port = 9412;

	if(server.isListening() && (!enabled || server.serverPort() != port))
	{
		const QList<QTcpSocket *> sockets = event_clients + voice_clients + cam_clients.keys();
		for(QTcpSocket *socket : sockets)
			socket->disconnectFromHost();
		server.close();
		timer.stop();
	}
	last_error.clear();
	if(enabled && !server.isListening())
	{
		// This computer only: OBS runs here, and nobody else on the network needs to see it
		if(!server.listen(QHostAddress::LocalHost, static_cast<quint16>(port)))
			last_error = server.errorString();
	}

	// Options changed: tell the pages that are open
	QByteArray config = ConfigJson();
	if(config != last_config)
	{
		last_config = config;
		for(QTcpSocket *socket : std::as_const(event_clients))
			SendEvent(socket, "config", config);
	}
	UpdateVoiceTap();
	emit StateChanged();
}

void OverlayServer::SetSession(StreamSession *new_session)
{
	session = new_session;
	UpdateVoiceTap();
	// Emotes at once, to the overlay pages (not the scenes' or the alerts'): they play there over the stream
	if(session)
		connect(session, &StreamSession::coplayEmote, this, &OverlayServer::OnEmote, Qt::UniqueConnection);
}

void OverlayServer::OnEmote(const QVariantMap &emote)
{
	if(event_clients.isEmpty())
		return;
	QJsonObject e;
	e.insert(QStringLiteral("slot"), emote.value(QStringLiteral("slot")).toInt());
	e.insert(QStringLiteral("id"), emote.value(QStringLiteral("id")).toInt());
	e.insert(QStringLiteral("pack"), emote.value(QStringLiteral("pack")).toString());
	e.insert(QStringLiteral("emote"), emote.value(QStringLiteral("emote")).toString());
	e.insert(QStringLiteral("index"), emote.value(QStringLiteral("index")).toInt());
	const QByteArray json = QJsonDocument(e).toJson(QJsonDocument::Compact);
	for(QTcpSocket *socket : std::as_const(event_clients))
	{
		if(!scene_clients.contains(socket) && !alert_clients.contains(socket) && Behind(socket) < 256 * 1024)
			SendEvent(socket, "emote", json);
	}
}

void OverlayServer::UpdateVoiceTap()
{
	// The session copies the conversation for us only while a page is listening
	bool on = !voice_clients.isEmpty() && settings->GetOverlayVoice();
	bool own = settings->GetOverlayOwnVoice();
	if(session == tap_session && on == tap_on && own == tap_own)
		return;
	if(tap_session && tap_session != session)
		tap_session->CoPlaySetOverlayAudio(false, false);
	tap_session = session;
	tap_on = on;
	tap_own = own;
	if(session)
		session->CoPlaySetOverlayAudio(on, own);
}

void OverlayServer::UpdateTimer()
{
	bool needed = !event_clients.isEmpty() || !cam_clients.isEmpty() || !voice_clients.isEmpty();
	if(needed && !timer.isActive())
		timer.start();
	else if(!needed && timer.isActive())
		timer.stop();
}

QByteArray OverlayServer::ConfigJson() const
{
	QJsonObject o;
	o["players"] = settings->GetOverlayPlayers();
	o["pads"] = settings->GetOverlayPads();
	o["combined"] = settings->GetOverlayCombined();
	o["skin"] = settings->GetOverlaySkin();
	o["scale"] = qBound(10, settings->GetOverlayScale(), 100);
	o["layout"] = settings->GetOverlayLayout() == "column" ? "column" : "row";
	o["cams"] = settings->GetOverlayWebcams();
	o["voice"] = settings->GetOverlayVoice();
	// The others' controller presses, as the app plays them (web/js/presssounds.js); with the voices' sound
	o["presses"] = settings->GetCoPlayPressSounds();
	o["press_volume"] = settings->GetCoPlayPressVolume();
	o["battery"] = settings->GetValue("overlay/battery", true).toBool();
	o["notices"] = settings->GetValue("overlay/notices", true).toBool();
	o["entrances"] = settings->GetValue("overlay/entrances", true).toBool();
	o["chat"] = settings->GetValue("overlay/chat", true).toBool();
	QString style = settings->GetValue("overlay/style", "transparent").toString();
	o["style"] = (style == "glass" || style == "solid") ? style : QString("transparent");
	// Free placement: every player's card and the console's controller sit where they were
	// dragged to, as fractions of the space that is left over (0 = left/top, 1 = right/bottom)
	o["free"] = settings->GetValue("overlay/free", false).toBool();
	o["combined_x"] = qBound(0.0, settings->GetValue("overlay/combined_x", 0.0).toDouble(), 1.0);
	o["combined_y"] = qBound(0.0, settings->GetValue("overlay/combined_y", 1.0).toDouble(), 1.0);
	// Negative: not placed yet, the page lines such cards up along the top
	for(int slot = 0; slot <= static_cast<int>(coplay::kMaxGuests); slot++)
	{
		QString key = QString("p%1").arg(slot);
		double x = settings->GetValue("overlay/" + key + "_x", -1.0).toDouble();
		double y = settings->GetValue("overlay/" + key + "_y", -1.0).toDouble();
		o[key + "_x"] = x < 0.0 ? -1.0 : qMin(x, 1.0);
		o[key + "_y"] = y < 0.0 ? -1.0 : qMin(y, 1.0);
	}
	o["skins"] = QJsonArray::fromStringList(Skins());
	return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray OverlayServer::ChatJson() const
{
	QJsonArray chat = session ? session->OverlayChat() : QJsonArray();
	return QJsonDocument(chat).toJson(QJsonDocument::Compact);
}

QJsonObject OverlayServer::DemoPad(double t)
{
	// One button at a time, 0.4 s each; the left stick circling, the right one drawing a figure; the
	// triggers pulled in turn (CryptoPad's demo_state, padshapes.js demoPad)
	static const int order[] = { 0, 1, 2, 3, 6, 5, 7, 4, 8, 9, 13, 12, 14, 15, 10, 11, 0, 3, 8, 9 };
	const int step = static_cast<int>(std::floor(t * 2.5)) % 20;
	const double angle = t * 2.2;
	const double pull = (std::sin(1.7 * t) + 1) / 2;
	QJsonObject pad;
	pad["b"] = static_cast<qint64>(1u << order[step]);
	pad["l2"] = static_cast<int>(std::lround(255 * pull));
	pad["r2"] = static_cast<int>(std::lround(255 * (1 - pull)));
	pad["lx"] = static_cast<int>(std::lround(32767 * std::cos(angle)));
	pad["ly"] = static_cast<int>(std::lround(32767 * std::sin(angle)));
	pad["rx"] = static_cast<int>(std::lround(32767 * std::sin(0.7 * angle)));
	pad["ry"] = static_cast<int>(std::lround(32767 * std::cos(1.3 * angle)));
	return pad;
}

void OverlayServer::SetDemo(bool on, const QJsonObject &player)
{
	demo_on = on;
	demo_player = player;
}

QByteArray OverlayServer::StateJson() const
{
	QJsonObject state;
	if(session)
		state = session->OverlayState();
	else if(demo_on)
	{
		// No session: the demo's one player, playing by itself
		const QJsonObject pad = DemoPad(static_cast<double>(QDateTime::currentMSecsSinceEpoch() % 86400000) / 1000.0);
		QJsonObject player = demo_player;
		player["slot"] = 0;
		player["you"] = true;
		player["host"] = true;
		player["canControl"] = true;
		player["inControl"] = true;
		player["battery"] = 255;
		player["pad"] = pad;
		state["active"] = true;
		state["mixMode"] = 0;
		state["players"] = QJsonArray{ player };
		state["combined"] = pad;
	}
	else
		state["active"] = false;
	return QJsonDocument(state).toJson(QJsonDocument::Compact);
}

void OverlayServer::OnNewConnection()
{
	while(QTcpSocket *socket = server.nextPendingConnection())
	{
		pending.insert(socket, QByteArray());
		connect(socket, &QTcpSocket::readyRead, this, [this, socket] { OnReadyRead(socket); });
		connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
			pending.remove(socket);
			event_clients.removeAll(socket);
			if(scene_clients.removeAll(socket) && scenes)
				scenes->SetPageClients(static_cast<int>(scene_clients.size()));
			alert_clients.removeAll(socket);
			cam_clients.remove(socket);
			pages.remove(socket);
			if(voice_clients.removeAll(socket))
				UpdateVoiceTap();
			UpdateTimer();
			socket->deleteLater();
		});
	}
}

void OverlayServer::OnReadyRead(QTcpSocket *socket)
{
	auto it = pending.find(socket);
	if(it == pending.end())
	{
		if(pages.contains(socket))
			OnPageData(socket);
		else
			socket->readAll(); // an event stream: the page has nothing to say
		return;
	}
	it.value().append(socket->readAll());
	int end = it.value().indexOf("\r\n\r\n");
	if(end < 0)
	{
		if(it.value().size() > kMaxRequestBytes)
			socket->abort();
		return;
	}
	const QByteArray head = it.value().left(end);
	QByteArray request_line = head.split('\r').value(0);
	pending.erase(it);

	QList<QByteArray> parts = request_line.split(' ');
	if(parts.size() < 2)
	{
		Respond(socket, 400, "text/plain", "Bad request");
		return;
	}
	// What is here is for OBS and the player's own browser at this address. Its own pages send an Origin only
	// where they change something
	const QHash<QByteArray, QByteArray> headers = localhttp::Headers(head);
	const bool own_page = localhttp::OwnOrigin(headers);
	if(!localhttp::OwnHost(headers, server.serverPort()) || (headers.contains("origin") && !own_page))
	{
		Respond(socket, 403, "text/plain", "Only this overlay's own address is answered");
		return;
	}
	QString target = QString::fromUtf8(parts[1]);
	int query_at = target.indexOf('?');
	QString query;
	if(query_at >= 0)
	{
		query = target.mid(query_at + 1);
		target.truncate(query_at);
	}
	if(target == QLatin1String("/feed"))
	{
		// Browsers say with every WebSocket whose page opens it
		const QByteArray key = headers.value("sec-websocket-key");
		if(!own_page)
			Respond(socket, 403, "text/plain", "Only this overlay's own pages are answered");
		else if(parts[0] != "GET" || key.isEmpty() || headers.value("upgrade").toLower() != "websocket")
			Respond(socket, 400, "text/plain", "Bad request");
		else
			StartEvents(socket, query, key);
		return;
	}
	Handle(socket, parts[0], QUrl::fromPercentEncoding(target.toUtf8()), query, own_page);
}

static QByteArray MimeType(const QString &path)
{
	if(path.endsWith(".html"))
		return "text/html; charset=utf-8";
	if(path.endsWith(".css"))
		return "text/css; charset=utf-8";
	if(path.endsWith(".js"))
		return "text/javascript; charset=utf-8";
	if(path.endsWith(".svg"))
		return "image/svg+xml";
	if(path.endsWith(".png"))
		return "image/png";
	if(path.endsWith(".webp"))
		return "image/webp";
	if(path.endsWith(".jpg") || path.endsWith(".jpeg"))
		return "image/jpeg";
	return "application/octet-stream";
}

void OverlayServer::Handle(QTcpSocket *socket, const QByteArray &method, const QString &path, const QString &query, bool own_page)
{
	// What moves the overlay is posted by its own page; everything else is only read
	if(path == "/layout" ? method != "POST" || !own_page : method != "GET" && method != "HEAD")
	{
		Respond(socket, 405, "text/plain", "Method not allowed");
		return;
	}
	// Nothing outside the overlay's own files
	if(path.contains("..") || path.contains('\\') || !path.startsWith('/'))
	{
		Respond(socket, 404, "text/plain", "Not found");
		return;
	}

	if(path == "/" || path == "/index.html")
		ServeResource(socket, "/index.html", false);
	// The stream scenes: /scene/starting, /scene/brb, ..., or /scene/current for the one
	// chosen in the stream menu. One page that reads which one from its address.
	else if(path == "/scene.css" || path == "/scene.js")
		ServeResource(socket, path, false);
	// The Twitch elements' icons, for the overlay page and the alerts
	else if(path.startsWith("/twitch/") && path.endsWith(".svg"))
	{
		static const QRegularExpression name("^/twitch/[a-z-]+\\.svg$");
		if(name.match(path).hasMatch())
			ServeFile(socket, ":" + path, "image/svg+xml");
		else
			Respond(socket, 404, "text/plain", "Not found");
	}
	else if(path == "/twitch/data")
		Respond(socket, 200, "application/json", twitch_elements ? twitch_elements->PageJson() : QByteArray("{}"));
	else if(path == "/twitch.css" || path == "/twitch.js")
		ServeResource(socket, path, false);
	// Emotes (the page's own drawing of them, web/js/emotes.js), their pictures from the app: the free
	// pack's resources, a premium pack's kept file (LiveEmotes)
	else if(path == "/js/emotes.js" || path == "/js/emotemotion.js" || path == "/js/dom.js" || path == "/css/emotes.css"
		|| path == "/js/emotepacks.js" || path == "/js/servers.js" || path == "/js/skinrender.js" || path == "/js/presssounds.js")
		ServeResource(socket, path, false);
	// The controller press sounds' recordings (web/sounds/presses/, in the app's resources)
	else if(path == "/sounds/presses/presses.mp3" || path == "/sounds/presses/presses.json")
	{
		QFile file(QStringLiteral(":") + path);
		if(file.open(QIODevice::ReadOnly))
			Respond(socket, 200, path.endsWith(".mp3") ? "audio/mpeg" : "application/json", file.readAll(), true);
		else
			Respond(socket, 404, "text/plain", "Not found");
	}
	// Entrances (web/js/entrances.js draws them as the page does), their drawings from the app: Pop in's
	// resources, a premium entrance's kept file (LiveEntrances)
	else if(path == "/js/entrances.js" || path == "/js/entrancedraw.js" || path == "/js/entrancemotion.js" || path == "/js/entrancefiles.js")
		ServeResource(socket, path, false);
	// The looks' entrances that came as data (style, colours, words), and their typefaces
	else if(path == "/entrances/list.json")
		Respond(socket, 200, "application/json",
			entrances ? entrances->DataListJson() : QByteArray("[]"));
	else if(path.startsWith("/entrances/font/"))
	{
		static const QRegularExpression name("^/entrances/font/([a-z0-9-]+)\\.ttf$");
		const QRegularExpressionMatch m = name.match(path);
		const QByteArray ttf = m.hasMatch() && entrances ? entrances->Font(m.captured(1)) : QByteArray();
		if(ttf.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, "font/ttf", ttf);
	}
	else if(path.startsWith("/img/entrances/"))
	{
		static const QRegularExpression name("^/img/entrances/([a-z0-9-]+)/([a-z0-9-]+)\\.svg$");
		const QRegularExpressionMatch m = name.match(path);
		const QByteArray svg = m.hasMatch() && entrances ? entrances->Picture(m.captured(1), m.captured(2)) : QByteArray();
		if(svg.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, "image/svg+xml", svg);
	}
	// The looks' packs that came as data (their names, motions and colours), for the page's motions
	else if(path == "/emotes/packs.json")
		Respond(socket, 200, "application/json",
			emotes ? emotes->DataListJson() : QByteArray("[]"));
	else if(path.startsWith("/img/emotes/"))
	{
		static const QRegularExpression name("^/img/emotes/([a-z0-9-]+)/([a-z0-9-]+)\\.svg$");
		const QRegularExpressionMatch m = name.match(path);
		const QByteArray svg = m.hasMatch() && emotes ? emotes->Picture(m.captured(1), m.captured(2)) : QByteArray();
		if(svg.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, "image/svg+xml", svg);
	}
	// Twitch alerts: /alerts, transparent, one card at a time with its sound
	else if(path == "/alerts")
		ServeResource(socket, "/alerts.html", false);
	else if(path == "/alerts.css" || path == "/alerts.js")
		ServeResource(socket, path, false);
	// The files of the look's alert skin, by their fixed names only, and its font
	else if(path.startsWith("/alerts/skin/"))
	{
		QByteArray type;
		QByteArray data = alerts ? alerts->SkinFile(path.mid(13), &type) : QByteArray();
		if(data.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, type, data);
	}
	// How the cards come and go and what flies around them: one script for this page and the
	// app's own stream (qml/scenes/StreamAlert.qml), so that both move the same
	else if(path == "/alertmotion.js")
	{
		QFile file(QStringLiteral(":/scenes/AlertMotion.js"));
		if(file.open(QIODevice::ReadOnly))
			Respond(socket, 200, MimeType(path), file.readAll(), false);
		else
			Respond(socket, 404, "text/plain", "Not found");
	}
	else if(path == "/alerts/data")
		Respond(socket, 200, "application/json", alerts ? alerts->PageJson() : QByteArray("{}"));
	else if(path.startsWith("/alerts/sound/"))
	{
		// By kind only ("/alerts/sound/follow", "/alerts/sound/chat"): never a path
		static const QRegularExpression kind_name("^[a-z]{2,12}$");
		const QString kind = path.mid(14);
		QByteArray type;
		QByteArray data = alerts && kind_name.match(kind).hasMatch() ? alerts->SoundFile(kind, &type) : QByteArray();
		if(data.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, type, data);
	}
	// The music of a scene, by scene and number only (/music/brb/builtin, /music/brb/0)
	else if(path.startsWith("/music/"))
	{
		static const QRegularExpression music_path("^/music/(starting|brb|ending)/(builtin|[0-9]{1,3})$");
		const auto m = music_path.match(path);
		QByteArray type;
		QByteArray data = m.hasMatch() && scenes ? scenes->MusicFile(m.captured(1), m.captured(2), &type) : QByteArray();
		if(data.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, type, data);
	}
	else if(path == "/scene/data")
		Respond(socket, 200, "application/json", scenes ? scenes->PageJson() : QByteArray("{}"));
	else if(path == "/scene/qr.svg")
	{
		QByteArray svg = scenes ? (query == QLatin1String("demo=1") ? LiveScenes::DemoQrSvg() : scenes->QrSvg()) : QByteArray();
		if(svg.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, "image/svg+xml", svg);
	}
	// The look's face for the scenes' headings
	else if(path == "/scene/look/font")
	{
		QByteArray type;
		QByteArray font = scenes ? scenes->LookFont(&type) : QByteArray();
		if(font.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, type, font);
	}
	else if(path == "/scene/look/background")
	{
		QByteArray type;
		QByteArray picture = scenes ? scenes->LookBackground(&type) : QByteArray();
		if(picture.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, type, picture);
	}
	else if(path == "/scene/game.jpg")
	{
		QByteArray jpeg = scenes ? scenes->GamePicture() : QByteArray();
		if(jpeg.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
			Respond(socket, 200, "image/jpeg", jpeg);
	}
	else if(path == "/scene/logo.svg")
		ServeFile(socket, ":/icons/ui/app-icon.svg", "image/svg+xml");
	else if(path == "/fonts/PlusJakartaSans.ttf")
		ServeFile(socket, ":/fonts/PlusJakartaSans.ttf", "font/ttf");
	else if(path.startsWith("/scene/"))
	{
		static const QStringList known = { "starting", "lobby", "brb", "play", "difficulties", "ending", "current" };
		if(known.contains(path.mid(7)))
			ServeResource(socket, "/scene.html", false);
		else
			Respond(socket, 404, "text/plain", "Not found");
	}
	else if(path == "/overlay.css" || path == "/overlay.js" || path == "/pad.js" || path == "/feed.js")
		ServeResource(socket, path, false);
	else if(path == "/favicon.ico")
		Respond(socket, 204, "image/x-icon", QByteArray(), true); // browsers ask; there is none
	else if(path == "/layout")
	{
		// The page in arrange mode (?edit=1) reports where things were dragged to.
		// Only placements are accepted, and only as numbers between 0 and 1.
		static const QRegularExpression allowed_key("^(combined|p[0-8]|tw_[a-z_]+)_(x|y)$");
		QVariantMap values;
		const QStringList pairs = query.split('&', Qt::SkipEmptyParts);
		for(const QString &pair : pairs)
		{
			int eq = pair.indexOf('=');
			if(eq <= 0)
				continue;
			QString key = pair.left(eq);
			bool ok = false;
			double value = pair.mid(eq + 1).toDouble(&ok);
			if(ok && allowed_key.match(key).hasMatch() && value >= 0.0 && value <= 1.0)
				values.insert(key, value);
		}
		if(!values.isEmpty())
			emit LayoutEdited(values);
		Respond(socket, 200, "application/json", "{}");
	}
	else if(path == "/config")
		Respond(socket, 200, "application/json", ConfigJson());
	else if(path == "/state")
		Respond(socket, 200, "application/json", StateJson());
	// What /feed brings, each by itself, for a page that was loaded from an app before 1.4.7 and for addresses in use
	else if(path == "/events")
		StartEvents(socket, query);
	else if(path == "/voice")
		StartVoice(socket);
	else if(path.startsWith("/cam/"))
	{
		// /cam/<slot>.mjpg: that player's webcam as it comes in; /cam/<slot>.jpg: the latest picture. None of
		// somebody who asked to be left out of streams
		QString name = path.mid(5);
		bool stream = name.endsWith(".mjpg");
		bool ok = false;
		int slot = name.left(name.lastIndexOf('.')).toInt(&ok);
		if(!ok || slot < 0 || slot > 255 || (!stream && !name.endsWith(".jpg")) || (session && session->CoPlayLeftOut(slot)))
			Respond(socket, 404, "text/plain", "Not found");
		else if(stream)
			StartCam(socket, slot);
		else
		{
			QByteArray jpeg = session ? session->CoPlayCamJpeg(slot) : QByteArray();
			if(jpeg.isEmpty())
				Respond(socket, 404, "text/plain", "Not found");
			else
				Respond(socket, 200, "image/jpeg", jpeg);
		}
	}
	else if(path.startsWith("/avatar/"))
	{
		QByteArray data = session ? session->CoPlayAvatarData(path.mid(8)) : QByteArray();
		if(data.isEmpty())
			Respond(socket, 404, "text/plain", "Not found");
		else
		{
			QByteArray type = "application/octet-stream";
			if(data.startsWith("\x89PNG"))
				type = "image/png";
			else if(data.startsWith("\xff\xd8\xff"))
				type = "image/jpeg";
			else if(data.startsWith("RIFF"))
				type = "image/webp";
			// The address contains the picture's hash, so it never changes
			Respond(socket, 200, type, data, true);
		}
	}
	else if(path.startsWith("/skin/"))
	{
		// A player's controller skin (docs/controller-skins.md): /skin/<id>.json what it is stacked from,
		// /skin/<id>/<shape>/<picture>.svg each picture; the id is the file's hash, so it never changes
		static const QRegularExpression json_re(QStringLiteral("^/skin/([0-9a-f]{16})\\.json$"));
		static const QRegularExpression svg_re(QStringLiteral("^/skin/([0-9a-f]{16})/(ds|ds4|xb)/([a-z0-9.]{3,20})\\.svg$"));
		const QRegularExpressionMatch json_m = json_re.match(path);
		const QRegularExpressionMatch svg_m = svg_re.match(path);
		if(json_m.hasMatch() && skins::Store::Instance().Has(json_m.captured(1)))
			Respond(socket, 200, "application/json", QJsonDocument(QJsonObject::fromVariantMap(skins::Store::Instance().Describe(json_m.captured(1)))).toJson(QJsonDocument::Compact), true);
		else if(svg_m.hasMatch())
		{
			const QString svg = skins::Store::Instance().Sprite(svg_m.captured(1), svg_m.captured(2), svg_m.captured(3));
			if(svg.isEmpty())
				Respond(socket, 404, "text/plain", "Not found");
			else
				Respond(socket, 200, "image/svg+xml", svg.toUtf8(), true);
		}
		else
			Respond(socket, 404, "text/plain", "Not found");
	}
	else if(path.startsWith("/pad/"))
	{
		// /pad/<skin>/index.html and what that page refers to: /pad/<skin>/static/...
		QString rest = path.mid(5);
		int slash = rest.indexOf('/');
		QString skin = slash < 0 ? rest : rest.left(slash);
		QString file = slash < 0 ? QString() : rest.mid(slash);
		if(!Skins().contains(skin))
			Respond(socket, 404, "text/plain", "Unknown skin");
		else if(file.isEmpty() || file == "/" || file == "/index.html")
			ServePad(socket, skin);
		else if(file.startsWith("/static/"))
			ServeResource(socket, "/cryptopad" + file, true);
		else
			Respond(socket, 404, "text/plain", "Not found");
	}
	else
		Respond(socket, 404, "text/plain", "Not found");
}

void OverlayServer::ServeResource(QTcpSocket *socket, const QString &resource, bool cacheable)
{
	QFile file(QString(kResourceRoot) + resource);
	if(!file.open(QIODevice::ReadOnly))
	{
		Respond(socket, 404, "text/plain", "Not found");
		return;
	}
	Respond(socket, 200, MimeType(resource), file.readAll(), cacheable);
}

void OverlayServer::ServePad(QTcpSocket *socket, const QString &skin)
{
	QFile file(QString(kResourceRoot) + "/cryptopad/templates/" + skin + "/index.html");
	if(!file.open(QIODevice::ReadOnly))
	{
		Respond(socket, 404, "text/plain", "Not found");
		return;
	}
	// CryptoPad's own page gets its data from its own server through socket.io.
	// Here the overlay page hands the data in, so swap the scripts.
	QString html = QString::fromUtf8(file.readAll());
	int script = html.indexOf("<script");
	int body_end = html.lastIndexOf("</body>");
	if(script >= 0 && body_end > script)
		html = html.left(script) + "<script src=\"/pad.js\"></script>\n" + html.mid(body_end);
	Respond(socket, 200, "text/html; charset=utf-8", html.toUtf8());
}

void OverlayServer::Respond(QTcpSocket *socket, int status, const QByteArray &content_type, const QByteArray &body, bool cacheable)
{
	QByteArray reason = status == 200 ? "OK" : (status == 204 ? "No Content" : (status == 404 ? "Not Found"
		: (status == 405 ? "Method Not Allowed" : (status == 403 ? "Forbidden" : "Bad Request"))));
	QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n"
		"Content-Type: " + content_type + "\r\n"
		"Content-Length: " + QByteArray::number(body.size()) + "\r\n"
		"Cache-Control: " + (cacheable ? "max-age=86400" : "no-cache") + "\r\n"
		"Connection: close\r\n\r\n";
	socket->write(head);
	socket->write(body);
	socket->disconnectFromHost();
}

void OverlayServer::SetScenes(LiveScenes *new_scenes)
{
	scenes = new_scenes;
}

void OverlayServer::SetAlerts(LiveAlerts *new_alerts)
{
	alerts = new_alerts;
}

void OverlayServer::SetTwitchElements(TwitchElements *elements)
{
	twitch_elements = elements;
}

void OverlayServer::ServeFile(QTcpSocket *socket, const QString &path, const QByteArray &type)
{
	QFile file(path);
	if(!file.open(QIODevice::ReadOnly))
	{
		Respond(socket, 404, "text/plain", "Not found");
		return;
	}
	Respond(socket, 200, type, file.readAll(), true);
}

void OverlayServer::StartEvents(QTcpSocket *socket, const QString &query, const QByteArray &key)
{
	const QStringList options = query.split('&');
	const bool scene_page = options.contains(QStringLiteral("scene=1"));
	const bool alert_page = options.contains(QStringLiteral("alerts=1"));
	if(key.isEmpty())
		socket->write("HTTP/1.1 200 OK\r\n"
			"Content-Type: text/event-stream\r\n"
			"Cache-Control: no-cache\r\n"
			"Connection: keep-alive\r\n\r\n");
	else
	{
		socket->write("HTTP/1.1 101 Switching Protocols\r\n"
			"Upgrade: websocket\r\n"
			"Connection: Upgrade\r\n"
			"Sec-WebSocket-Accept: " + QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64() + "\r\n\r\n");
		pages.insert(socket, Page());
	}
	socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
	event_clients.append(socket);
	SendEvent(socket, "config", ConfigJson());
	SendEvent(socket, "state", StateJson());
	SendEvent(socket, "chat", ChatJson());
	if(twitch_elements && !scene_page && !alert_page)
		SendEvent(socket, "twitch", twitch_elements->PageJson());
	if(scene_page && scenes)
	{
		scene_clients.append(socket);
		scenes->SetPageClients(static_cast<int>(scene_clients.size()));
		SendEvent(socket, "scene", scenes->PageJson());
	}
	if(alert_page && alerts)
	{
		alert_clients.append(socket);
		SendEvent(socket, "alert", alerts->PageJson());
	}
	UpdateTimer();
}

void OverlayServer::StartCam(QTcpSocket *socket, int slot)
{
	// Motion JPEG: every picture replaces the one before, which an <img> shows as video
	socket->write("HTTP/1.1 200 OK\r\n"
		"Content-Type: multipart/x-mixed-replace; boundary=frame\r\n"
		"Cache-Control: no-cache\r\n"
		"Connection: close\r\n\r\n");
	socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
	CamClient client;
	client.slot = slot;
	cam_clients.insert(socket, client);
	UpdateTimer();
}

void OverlayServer::StartVoice(QTcpSocket *socket)
{
	// Raw sound without an end: 48 kHz, mono, signed 16 bit little endian
	socket->write("HTTP/1.1 200 OK\r\n"
		"Content-Type: application/octet-stream\r\n"
		"Cache-Control: no-cache\r\n"
		"Connection: close\r\n\r\n");
	socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
	voice_clients.append(socket);
	UpdateVoiceTap();
	UpdateTimer();
}

/** A picture with nobody in it. */
static QByteArray BlackJpeg()
{
	QImage image(16, 9, QImage::Format_RGB32);
	image.fill(Qt::black);
	QByteArray jpeg;
	QBuffer buffer(&jpeg);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, "JPG");
	return jpeg;
}

void OverlayServer::SendPicture(QTcpSocket *socket, const QByteArray &jpeg)
{
	socket->write("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: " + QByteArray::number(jpeg.size()) + "\r\n\r\n");
	socket->write(jpeg);
	socket->write("\r\n");
}

void OverlayServer::SendEvent(QTcpSocket *socket, const QByteArray &event, const QByteArray &json)
{
	if(pages.contains(socket))
		SendFrame(socket, kFrameText, event + "\n" + json);
	else
		socket->write("event: " + event + "\ndata: " + json + "\n\n");
}

void OverlayServer::SendFrame(QTcpSocket *socket, quint8 kind, const QByteArray &payload)
{
	QByteArray head(1, static_cast<char>(0x80 | kind));
	const quint64 n = static_cast<quint64>(payload.size());
	const int bytes = n < 126 ? 0 : (n < 65536 ? 2 : 8);
	head.append(static_cast<char>(bytes == 0 ? n : (bytes == 2 ? 126 : 127)));
	for(int i = bytes - 1; i >= 0; i--)
		head.append(static_cast<char>((n >> (8 * i)) & 0xff));
	socket->write(head);
	socket->write(payload);
}

qint64 OverlayServer::Behind(QTcpSocket *socket) const
{
	qint64 bytes = socket->bytesToWrite();
	const auto page = pages.constFind(socket);
	if(page != pages.constEnd())
	{
		for(const Page::Cam &cam : page->cams)
			bytes -= cam.waiting;
	}
	return bytes;
}

void OverlayServer::OnPageData(QTcpSocket *socket)
{
	QByteArray in = pages[socket].in + socket->readAll();
	while(in.size() >= 2)
	{
		const quint8 first = static_cast<quint8>(in[0]);
		int size = static_cast<quint8>(in[1]) & 0x7f;
		int at = 2;
		// A page masks what it says, and says little: no message in parts and none longer than a request
		if(!(first & 0x80) || !(in[1] & 0x80) || size == 127)
		{
			socket->abort();
			return;
		}
		if(size == 126)
		{
			if(in.size() < 4)
				break;
			size = (static_cast<quint8>(in[2]) << 8) | static_cast<quint8>(in[3]);
			at = 4;
		}
		if(size > kMaxRequestBytes)
		{
			socket->abort();
			return;
		}
		if(in.size() < at + 4 + size)
			break;
		QByteArray payload = in.mid(at + 4, size);
		for(int i = 0; i < size; i++)
			payload[i] = static_cast<char>(payload[i] ^ in[at + i % 4]);
		in.remove(0, at + 4 + size);
		const quint8 kind = first & 0x0f;
		if(kind == kFrameClose)
		{
			SendFrame(socket, kFrameClose, payload.left(2));
			socket->disconnectFromHost();
			return;
		}
		if(kind == kFramePing)
			SendFrame(socket, kFramePong, payload);
		else if(kind == kFrameText)
			OnPageText(socket, payload);
	}
	const auto page = pages.find(socket);
	if(page != pages.end())
		page->in = in;
}

void OverlayServer::OnPageText(QTcpSocket *socket, const QByteArray &json)
{
	const QJsonObject said = QJsonDocument::fromJson(json).object();
	Page &page = pages[socket];
	if(said.contains("there"))
	{
		page.asked_ms = 0;
		page.answered_ms = QDateTime::currentMSecsSinceEpoch();
	}
	if(said.contains("seen"))
	{
		for(Page::Cam &cam : page.cams)
		{
			if(cam.slot == said["seen"].toInt(-1))
				cam.waiting = 0;
		}
		SendPictures(socket, page);
	}
	if(said.contains("cams"))
	{
		QList<Page::Cam> cams;
		const auto of = [](const QList<Page::Cam> &list, int slot) {
			return std::find_if(list.begin(), list.end(), [slot](const Page::Cam &cam) { return cam.slot == slot; });
		};
		for(const QJsonValue &v : said["cams"].toArray())
		{
			Page::Cam cam;
			cam.slot = v.toInt(-1);
			if(cam.slot < 0 || cam.slot > 255 || of(cams, cam.slot) != cams.end())
				continue;
			const auto had = of(page.cams, cam.slot);
			cams.append(had != page.cams.end() ? *had : cam);
		}
		page.cams = cams;
	}
	if(said.contains("voice") && said["voice"].toBool() != voice_clients.contains(socket))
	{
		if(said["voice"].toBool())
			voice_clients.append(socket);
		else
			voice_clients.removeAll(socket);
		UpdateVoiceTap();
	}
}

void OverlayServer::SendPictures(QTcpSocket *socket, Page &page)
{
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	for(Page::Cam &cam : page.cams)
	{
		if(session && session->CoPlayLeftOut(cam.slot))
		{
			// As in Tick(): their last picture does not stay where it was shown
			if(cam.serial)
				SendFrame(socket, kFrameBinary, QByteArray(1, kFeedCam) + static_cast<char>(cam.slot) + BlackJpeg());
			cam.serial = 0;
			continue;
		}
		// One picture at a time, the next when the page has shown it (one that does not say so for two seconds gets
		// the next all the same)
		if(!session || page.Late(now) >= kLateMs || (cam.waiting > 0 && now - cam.sent_ms < 2000))
			continue;
		quint64 serial = 0;
		const QByteArray jpeg = session->CoPlayCamJpeg(cam.slot, &serial);
		if(jpeg.isEmpty() || serial == cam.serial)
			continue;
		cam.serial = serial;
		cam.waiting = static_cast<int>(jpeg.size());
		cam.sent_ms = now;
		SendFrame(socket, kFrameBinary, QByteArray(1, kFeedCam) + static_cast<char>(cam.slot) + jpeg);
	}
}

void OverlayServer::Tick()
{
	if(!voice_clients.isEmpty() && session && tap_on)
	{
		QByteArray audio = session->CoPlayReadOverlayAudio();
		if(!audio.isEmpty())
		{
			for(QTcpSocket *socket : std::as_const(voice_clients))
			{
				const auto page = pages.constFind(socket);
				if(page == pages.constEnd())
				{
					if(socket->bytesToWrite() < 96 * 1024)
						socket->write(audio);
				}
				else if(page->Late(QDateTime::currentMSecsSinceEpoch()) < kLateSoundMs)
					SendFrame(socket, kFrameBinary, QByteArray(1, kFeedVoice) + '\0' + audio);
			}
		}
	}
	QList<QTcpSocket *> left_out;
	for(auto it = cam_clients.begin(); it != cam_clients.end(); ++it)
	{
		QTcpSocket *socket = it.key();
		if(session && session->CoPlayLeftOut(it->slot))
		{
			left_out.append(socket);
			continue;
		}
		quint64 serial = 0;
		QByteArray jpeg = session ? session->CoPlayCamJpeg(it->slot, &serial) : QByteArray();
		if(jpeg.isEmpty() || serial == it->serial || socket->bytesToWrite() > 512 * 1024)
			continue;
		it->serial = serial;
		SendPicture(socket, jpeg);
	}
	// Asked to be left out of streams just now: their last picture does not stay where it was shown
	for(QTcpSocket *socket : std::as_const(left_out))
	{
		cam_clients.remove(socket);
		SendPicture(socket, BlackJpeg());
		socket->write("--frame--\r\n");
		socket->disconnectFromHost();
	}

	if(event_clients.isEmpty())
		return;
	// A new alert, at once
	if(!alert_clients.isEmpty() && alerts)
	{
		QByteArray alert = alerts->PageJson();
		if(alert != last_alert)
		{
			last_alert = alert;
			for(QTcpSocket *socket : std::as_const(alert_clients))
			{
				if(Behind(socket) < 256 * 1024)
					SendEvent(socket, "alert", alert);
			}
		}
	}
	// The Twitch elements, when something changed
	if(twitch_elements)
	{
		QByteArray tw = twitch_elements->PageJson();
		if(tw != last_twitch)
		{
			last_twitch = tw;
			for(QTcpSocket *socket : std::as_const(event_clients))
			{
				if(!scene_clients.contains(socket) && !alert_clients.contains(socket) && Behind(socket) < 256 * 1024)
					SendEvent(socket, "twitch", tw);
			}
		}
	}
	// The scenes' data, a few times a second at most: countdowns, who talks
	if(!scene_clients.isEmpty() && scenes && ++scene_tick * kTickMs >= 250)
	{
		scene_tick = 0;
		QByteArray scene = scenes->PageJson();
		if(scene != last_scene)
		{
			last_scene = scene;
			for(QTcpSocket *socket : std::as_const(scene_clients))
			{
				if(Behind(socket) < 256 * 1024)
					SendEvent(socket, "scene", scene);
			}
		}
	}
	// The chat on its own: it changes seldom, the controllers all the time
	QByteArray chat = ChatJson();
	if(chat != last_chat)
	{
		last_chat = chat;
		for(QTcpSocket *socket : std::as_const(event_clients))
		{
			if(Behind(socket) < 256 * 1024)
				SendEvent(socket, "chat", chat);
		}
	}
	QByteArray state = StateJson();
	qint64 now = QDateTime::currentMSecsSinceEpoch();
	const bool news = state != last_state;
	for(QTcpSocket *socket : std::as_const(event_clients))
	{
		// A page that does not keep up gets the next state instead of a growing backlog, and the last one in any case
		const auto page = pages.find(socket);
		if(page == pages.end())
		{
			if(news && socket->bytesToWrite() < 256 * 1024)
				SendEvent(socket, "state", state);
		}
		else if(news || page->state_due)
		{
			page->state_due = page->Late(now) >= kLateMs;
			if(!page->state_due)
				SendEvent(socket, "state", state);
		}
	}
	if(news)
	{
		last_state = state;
		last_keepalive_ms = now;
	}
	else if(now - last_keepalive_ms > kKeepaliveMs)
	{
		last_keepalive_ms = now;
		for(QTcpSocket *socket : std::as_const(event_clients))
		{
			if(pages.contains(socket))
				SendFrame(socket, kFramePing, QByteArray());
			else
				socket->write(": keep-alive\n\n");
		}
	}
	for(auto it = pages.begin(); it != pages.end(); ++it)
	{
		// How far behind a page is: how long it takes to answer this, behind everything sent before
		if(!it->asked_ms && now - it->answered_ms >= 50)
		{
			it->asked_ms = now;
			SendEvent(it.key(), "there", "1");
		}
		// The webcams last: everything else goes ahead of them
		SendPictures(it.key(), it.value());
	}
}
