// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the app's C++ hands its pages as pictures, for scripts/appshot: the console and button
// drawings (the app's own QmlSvgProvider) and the players' webcams, which come from files of the
// stand-in data here (data/cams/<slot>.jpg) instead of cameras. And the QR code the stream scenes
// show for joining (LiveScenes::BuildQr), as `appshotQrRows` for Chiaki.qml. And the controller
// skins, drawn by the app's own code from skin files: every .psrptskin in APPSHOT_SKINS, checked
// with APPSHOT_SKIN_PUBKEY (a design's mockup files are signed with a key of their own, never the
// project's content key), as `appshotSkins` ({skin id: its id in the store}) and `appshotSkinInfo`
// ({id in the store: what LiveSkins::describe() says}) for Chiaki.qml.

#include "qmlsvgprovider.h"
#include "qrcodegen.hpp"
#include "skinprovider.h"
#include "skins.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickImageProvider>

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

} // namespace

void FilmshotHook(QQmlEngine &engine)
{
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
