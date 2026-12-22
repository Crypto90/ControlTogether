// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the app's C++ hands its pages as pictures, for scripts/appshot: the console and button
// drawings (the app's own QmlSvgProvider) and the players' webcams, which come from files of the
// stand-in data here (data/cams/<slot>.jpg) instead of cameras. And the QR code the stream scenes
// show for joining (LiveScenes::BuildQr), as `appshotQrRows` for Chiaki.qml. And the controller
// skins, drawn by the app's own code from skin files: every .psrptskin in APPSHOT_SKINS, checked
// with APPSHOT_SKIN_PUBKEY (a design's mockup files are signed with a key of their own, never the
// project's content key), as `appshotSkins` ({skin id: its id in the store}) and `appshotSkinInfo`
// ({id in the store: what LiveSkins::describe() says}) for Chiaki.qml. And the browser sources, the app's own list
// (gui/src/websources.cpp) with those of data/sources.json, as `appshotSources`: the pages are drawings
// (qml/QtWebEngine), and TikNova is answered for by data/tiknova.json (or the file APPSHOT_TIKNOVA; "none": it does not run).

#include "qmlsvgprovider.h"
#include "qrcodegen.hpp"
#include "skinprovider.h"
#include "skins.h"
#include "streamchat.h"
#include "websources.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLoggingCategory>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QTcpServer>
#include <QTcpSocket>

/** The app's log, for streamchat.cpp. */
Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui", QtInfoMsg);

namespace {

QString DataDir()
{
	const QByteArray set = qgetenv("APPSHOT_DATA");
	return set.isEmpty() ? QDir::current().filePath("scripts/appshot/data") : QString::fromLocal8Bit(set);
}

/** image://coplaycam/<slot>/<anything>: data/cams/<slot>.jpg, as the app's CoPlayCamProvider hands a webcam's latest picture. */
class CamProvider : public QQuickImageProvider
{
	public:
		CamProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
		QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
		{
			const QString slot = id.section('/', 0, 0);
			QImage image(QDir(DataDir()).filePath("cams/" + slot + ".jpg"));
			if(image.isNull())
			{
				image = QImage(16, 9, QImage::Format_RGB32);
				image.fill(QColor(30, 26, 54));
			}
			if(requested.isValid())
				image = image.scaled(requested, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
			if(size)
				*size = image.size();
			return image;
		}
};

/** The rows of the QR code of `url`, "0101…", as LiveScenes::BuildQr gives them to the scenes (qrRows). */
QStringList QrRows(const QString &url)
{
	const QByteArray utf8 = url.toUtf8();
	const auto qr = qrcodegen::QrCode::encodeText(utf8.constData(), qrcodegen::QrCode::Ecc::MEDIUM);
	QStringList rows;
	for(int y = 0; y < qr.getSize(); y++)
	{
		QString row;
		for(int x = 0; x < qr.getSize(); x++)
			row += qr.getModule(x, y) ? QLatin1Char('1') : QLatin1Char('0');
		rows.append(row);
	}
	return rows;
}

QByteArray DataFile(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/** TikNova as the browser sources find it: a server on this computer that has a list of overlays. */
void PlayTiknova(QObject *parent)
{
	const QString other = qEnvironmentVariable("APPSHOT_TIKNOVA");
	if(other == QLatin1String("none"))
		return;
	const QByteArray list = DataFile(other.isEmpty() ? QDir(DataDir()).filePath("tiknova.json") : other);
	auto *server = new QTcpServer(parent);
	for(int port = 5001; port < 5037 && !server->listen(QHostAddress::LocalHost, static_cast<quint16>(port)); port++)
		;
	QObject::connect(server, &QTcpServer::newConnection, server, [server, list]() {
		while(QTcpSocket *socket = server->nextPendingConnection())
		{
			QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
			QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, list]() {
				if(!socket->peek(65536).contains("\r\n\r\n"))
					return;
				// Its event feed stays open, for the viewers' chat
				if(socket->readAll().startsWith("GET /events"))
				{
					socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n");
					return;
				}
				socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
					+ QByteArray::number(list.size()) + "\r\n\r\n" + list);
				socket->disconnectFromHost();
			});
		}
	});
}

} // namespace

void FilmshotHook(QQmlEngine &engine)
{
	PlayTiknova(&engine);
	engine.rootContext()->setContextProperty(QStringLiteral("appshotSources"), new WebSources(
		{ []() { return DataFile(QDir(DataDir()).filePath("sources.json")); }, nullptr }, &engine));
	// The viewers' chat (gui/src/streamchat.cpp, chat.js), with its own test messages: APPSHOT_CHAT=1, and a second for each
	auto *chat = new StreamChat({}, &engine);
	chat->SetTwitch(true, false, QStringLiteral("alex_plays"), [](const QString &, const std::function<void(const QString &)> &done) { done({}); });
	chat->SetWanted(true);
	if(qEnvironmentVariableIsSet("APPSHOT_CHAT"))
		chat->test();
	engine.rootContext()->setContextProperty(QStringLiteral("appshotChat"), chat);
	// The join page of a public room that browsers may join (PSRPT_PAGE_URL)
	engine.rootContext()->setContextProperty(QStringLiteral("appshotQrRows"), QrRows(QStringLiteral("https://play.controltogether.com/")));
	// "Version 0.9.1" at the start page's foot: the app's version, which render.sh passes on
	QCoreApplication::setApplicationVersion(qEnvironmentVariable("APPSHOT_VERSION", "0.0.0"));
	engine.addImageProvider(QStringLiteral("svg"), new QmlSvgProvider);
	engine.addImageProvider(QStringLiteral("coplaycam"), new CamProvider);
	engine.addImageProvider(QStringLiteral("skin"), new SkinImageProvider);
	QVariantMap ids, info;
	const QString folder = qEnvironmentVariable("APPSHOT_SKINS");
	if(!folder.isEmpty())
	{
		skins::Store &store = skins::Store::Instance();
		store.SetPublicKey(qEnvironmentVariable("APPSHOT_SKIN_PUBKEY"));
		for(const QString &name : QDir(folder).entryList({ QStringLiteral("*.psrptskin") }, QDir::Files, QDir::Name))
		{
			QFile file(QDir(folder).filePath(name));
			if(!file.open(QIODevice::ReadOnly))
				continue;
			QString why;
			const QString id = store.Add(file.readAll(), &why);
			if(id.isEmpty())
			{
				qWarning("appshot: %s: %s", qPrintable(name), qPrintable(why));
				continue;
			}
			ids[store.Skin(id).value(QStringLiteral("id")).toString()] = id;
			info[id] = store.Describe(id);
		}
	}
	engine.rootContext()->setContextProperty(QStringLiteral("appshotSkins"), ids);
	engine.rootContext()->setContextProperty(QStringLiteral("appshotSkinInfo"), info);
}
