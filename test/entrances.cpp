// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app's premium entrances (gui/src/liveentrances.cpp, docs/entrances.md): a kept file the project signed
// gives its drawings and sound; one signed by anybody else, an emote pack's file, one with a drawing the apps
// do not draw or without its plate gives nothing. With a throwaway content key, as coplay's own tests sign.

#include "liveentrances.h"

#include <coplay/emotepack.h>
#include <coplay/skin.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QStandardPaths>

#include <cstdio>

namespace supporter {
// No looks server in the test: its list is never asked here
QString LooksUrl() { return QStringLiteral("http://127.0.0.1:9/none"); }
}

static int failed = 0;
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); failed++; } } while(0)

static const char kSvg[] = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 560 120\"><rect width=\"560\" height=\"120\"/></svg>";

static QByteArray Entrance(const coplay::SkinPrivateKey &priv, const QString &id, const QJsonObject &art, bool as_pack = false)
{
	const QByteArray json = QJsonDocument(QJsonObject{ { "format", 1 }, { "id", id }, { "name", id }, { "version", 1 },
		{ "art", art }, { "sound", QString::fromLatin1(QByteArray("ID3 the sound of ").append(id.toUtf8()).toBase64()) } })
		.toJson(QJsonDocument::Compact);
	const QByteArray body = qCompress(json);
	const std::vector<uint8_t> in(body.begin(), body.end());
	const std::vector<uint8_t> file = as_pack ? coplay::SignEmotePackFile(priv, in) : coplay::SignEntranceFile(priv, in);
	return QByteArray(reinterpret_cast<const char *>(file.data()), int(file.size()));
}

int main(int argc, char **argv)
{
	QStandardPaths::setTestModeEnabled(true);
	QCoreApplication app(argc, argv);
	app.setApplicationName(QStringLiteral("entrances-unit"));
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/entrances");
	QDir(folder).removeRecursively();
	QDir().mkpath(folder);

	coplay::SkinPrivateKey priv, other_priv;
	coplay::SkinPublicKey pub, other_pub;
	CHECK(coplay::GenerateSupporterKeyPair(priv, pub) && coplay::GenerateSupporterKeyPair(other_priv, other_pub));
	const QJsonObject art{ { "plate", QString::fromLatin1(kSvg) }, { "crown", QString::fromLatin1(kSvg) } };
	const auto keep = [&](const QString &name, const QByteArray &bytes) {
		QFile f(folder + QStringLiteral("/") + name);
		CHECK(!bytes.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size());
	};
	keep(QStringLiteral("royal-v1.psrptentrance"), Entrance(priv, QStringLiteral("royal"), art));
	keep(QStringLiteral("forged-v1.psrptentrance"), Entrance(other_priv, QStringLiteral("forged"), art));
	keep(QStringLiteral("pack-v1.psrptentrance"), Entrance(priv, QStringLiteral("pack"), art, true));
	keep(QStringLiteral("script-v1.psrptentrance"), Entrance(priv, QStringLiteral("script"),
		QJsonObject{ { "plate", QStringLiteral("<svg><script>x()</script></svg>") } }));
	keep(QStringLiteral("noplate-v1.psrptentrance"), Entrance(priv, QStringLiteral("noplate"), QJsonObject{ { "crown", QString::fromLatin1(kSvg) } }));
	keep(QStringLiteral("named-v1.psrptentrance"), Entrance(priv, QStringLiteral("other-name"), art));

	LiveEntrances entrances(nullptr, QString::fromStdString(coplay::SupporterPublicKeyToText(pub)));
	// The kept files are read on a thread of their own (the start held the window for them): there a moment later,
	// with one changed() for all of them
	int changes = 0;
	QObject::connect(&entrances, &LiveEntrances::changed, &app, [&changes] { changes++; });
	CHECK(!entrances.KeptLoaded() && !entrances.ready(QStringLiteral("royal")));
	QElapsedTimer waited;
	waited.start();
	while(!entrances.KeptLoaded() && waited.elapsed() < 10000)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	CHECK(entrances.KeptLoaded() && changes == 1);
	const QString plate = entrances.picture(QStringLiteral("royal"), QStringLiteral("plate"));
	CHECK(plate.startsWith(QStringLiteral("data:image/svg+xml;base64,")));
	CHECK(QByteArray::fromBase64(plate.mid(26).toLatin1()) == QByteArray(kSvg));
	CHECK(entrances.Picture(QStringLiteral("royal"), QStringLiteral("crown")) == QByteArray(kSvg));
	CHECK(entrances.Sound(QStringLiteral("royal")) == QByteArray("ID3 the sound of royal"));
	CHECK(entrances.ready(QStringLiteral("royal")));
	CHECK(entrances.Picture(QStringLiteral("royal"), QStringLiteral("nope")).isEmpty());
	// Signed by anybody else, an emote pack, a drawing the apps do not draw, no plate, another entrance's name
	for(const char *id : { "forged", "pack", "script", "noplate", "named", "other-name" })
	{
		CHECK(entrances.picture(QString::fromLatin1(id), QStringLiteral("plate")).isEmpty());
		CHECK(!entrances.ready(QString::fromLatin1(id)));
	}
	// Pop in is the app's own; "Get it" goes to the shop until the server names an item
	CHECK(entrances.ready(QStringLiteral("hello")));
	CHECK(entrances.picture(QStringLiteral("hello"), QStringLiteral("plate")) == QStringLiteral("qrc:/entrances/hello/plate.svg"));
	CHECK(entrances.picture(QStringLiteral("../x"), QStringLiteral("plate")).isEmpty());
	CHECK(entrances.shop(QStringLiteral("royal")) == QStringLiteral("https://ko-fi.com/crypto90/shop"));
	CHECK(entrances.revision() >= 1);
	// A file taken while running too
	QString why;
	CHECK(entrances.Take(Entrance(priv, QStringLiteral("warp"), art), QStringLiteral("warp"), &why) && entrances.ready(QStringLiteral("warp")));
	CHECK(!entrances.Take(Entrance(priv, QStringLiteral("hello"), art), QStringLiteral("hello"), &why) && !why.isEmpty());

	QDir(folder).removeRecursively();
	std::printf("entrances: %s\n", failed ? "FAILED" : "all passed");
	return failed ? 1 : 0;
}
