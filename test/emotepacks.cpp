// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app's premium emote packs (gui/src/liveemotes.cpp, docs/emotes.md): a kept file the project signed
// gives its pictures and sounds; one signed by anybody else, a skin file, or one with a picture the apps do
// not draw gives nothing. With a throwaway content key, as coplay's own tests sign.

#include "liveemotes.h"

#include <coplay/emotepack.h>
#include <coplay/skin.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QStandardPaths>

#include <cstdio>
#include <cstring>

namespace supporter {
// No looks server in the test: its list is never asked here
QString LooksUrl() { return QStringLiteral("http://127.0.0.1:9/none"); }
}

static int failed = 0;
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); failed++; } } while(0)

static const char kSvg[] = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 128 128\"><circle cx=\"64\" cy=\"64\" r=\"50\"/></svg>";

static QByteArray Pack(const coplay::SkinPrivateKey &priv, const QString &id, const QString &svg = QString::fromLatin1(kSvg),
	const char magic[4] = "PSEM")
{
	QJsonArray emotes;
	for(const char *e : { "a", "b", "c", "d", "e", "f", "g", "h" })
		emotes.append(QJsonObject{ { "id", e }, { "name", e }, { "svg", svg },
			{ "sound", QString::fromLatin1(QByteArray("ID3 sound of ").append(e).toBase64()) } });
	const QByteArray json = QJsonDocument(QJsonObject{ { "format", 1 }, { "id", id }, { "name", id }, { "version", 1 },
		{ "emotes", emotes } }).toJson(QJsonDocument::Compact);
	const QByteArray body = qCompress(json);
	std::vector<uint8_t> file = coplay::SignEmotePackFile(priv, std::vector<uint8_t>(body.begin(), body.end()));
	if(std::memcmp(magic, "PSEM", 4) != 0)
		file = coplay::SignSkinFile(priv, std::vector<uint8_t>(body.begin(), body.end()));
	return QByteArray(reinterpret_cast<const char *>(file.data()), int(file.size()));
}

int main(int argc, char **argv)
{
	QStandardPaths::setTestModeEnabled(true);
	QCoreApplication app(argc, argv);
	app.setApplicationName(QStringLiteral("emotepacks-unit"));
	const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/emotes");
	QDir(folder).removeRecursively();
	QDir().mkpath(folder);

	coplay::SkinPrivateKey priv, other_priv;
	coplay::SkinPublicKey pub, other_pub;
	CHECK(coplay::GenerateSupporterKeyPair(priv, pub) && coplay::GenerateSupporterKeyPair(other_priv, other_pub));
	const auto keep = [&](const QString &name, const QByteArray &bytes) {
		QFile f(folder + QStringLiteral("/") + name);
		CHECK(!bytes.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size());
	};
	keep(QStringLiteral("good-v1.psrptemote"), Pack(priv, QStringLiteral("good")));
	keep(QStringLiteral("forged-v1.psrptemote"), Pack(other_priv, QStringLiteral("forged")));
	keep(QStringLiteral("skin-v1.psrptemote"), Pack(priv, QStringLiteral("skin"), QString::fromLatin1(kSvg), "PSKN"));
	keep(QStringLiteral("script-v1.psrptemote"), Pack(priv, QStringLiteral("script"), QStringLiteral("<svg><script>x()</script></svg>")));
	keep(QStringLiteral("named-v1.psrptemote"), Pack(priv, QStringLiteral("other-name")));

	LiveEmotes emotes(nullptr, QString::fromStdString(coplay::SupporterPublicKeyToText(pub)));
	// The kept files are read on a thread of their own (the start held the window for them): there a moment later,
	// with one changed() for all of them
	int changes = 0;
	QObject::connect(&emotes, &LiveEmotes::changed, &app, [&changes] { changes++; });
	CHECK(!emotes.KeptLoaded());
	QElapsedTimer waited;
	waited.start();
	while(!emotes.KeptLoaded() && waited.elapsed() < 10000)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	CHECK(emotes.KeptLoaded() && changes == 1);
	const QString picture = emotes.picture(QStringLiteral("good"), QStringLiteral("a"));
	CHECK(picture.startsWith(QStringLiteral("data:image/svg+xml;base64,")));
	CHECK(QByteArray::fromBase64(picture.mid(26).toLatin1()) == QByteArray(kSvg));
	CHECK(emotes.Picture(QStringLiteral("good"), QStringLiteral("h")) == QByteArray(kSvg));
	CHECK(emotes.Sound(QStringLiteral("good"), QStringLiteral("c")) == QByteArray("ID3 sound of c"));
	CHECK(emotes.Picture(QStringLiteral("good"), QStringLiteral("z")).isEmpty());
	// Signed by anybody else, a skin, a picture the apps do not draw, or a file under another pack's name
	for(const char *id : { "forged", "skin", "script", "named", "other-name" })
		CHECK(emotes.picture(QString::fromLatin1(id), QStringLiteral("a")).isEmpty());
	CHECK(emotes.Sound(QStringLiteral("forged"), QStringLiteral("a")).isEmpty());
	// The free pack is the app's own; "Get it" goes to the shop until the server names an item
	CHECK(emotes.picture(QStringLiteral("free"), QStringLiteral("gg")) == QStringLiteral("qrc:/emotes/free/gg.svg"));
	CHECK(emotes.picture(QStringLiteral("../x"), QStringLiteral("a")).isEmpty());
	CHECK(emotes.shop(QStringLiteral("good")) == QStringLiteral("https://ko-fi.com/crypto90/shop"));
	CHECK(emotes.revision() >= 1);

	QDir(folder).removeRecursively();
	std::printf("emotepacks: %s\n", failed ? "FAILED" : "all passed");
	return failed ? 1 : 0;
}
