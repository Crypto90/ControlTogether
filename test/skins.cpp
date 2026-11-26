// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins in the app (gui/src/skins.cpp, docs/controller-skins.md): a file is read only
// when it is the project's (here a key pair of the test's own, or the one test/fixtures was signed
// with), only allowed drawing gets through, the pictures are those the page makes from the same skin
// (test/web/skinrender.test.mjs, the same sum), and QtSvg draws them.
//
//   build/test/skins-unit <the repository's test/fixtures folder>

#include "skins.h"

#include <coplay/skin.h>
#include <coplay/supporter.h>

#include <QCryptographicHash>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>

#include <cstdio>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good, const QString &detail = QString())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s%s%s\n", what, detail.isEmpty() ? "" : ": ", qPrintable(detail));
}

static QByteArray Read(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

/** A file as the project's generator writes one, signed with this key. */
static QByteArray Sign(const coplay::SkinPrivateKey &priv, const QByteArray &json)
{
	const QByteArray body = qCompress(json);
	const std::vector<uint8_t> file = coplay::SignSkinFile(priv, std::vector<uint8_t>(body.constBegin(), body.constEnd()));
	return QByteArray(reinterpret_cast<const char *>(file.data()), static_cast<qsizetype>(file.size()));
}

int main(int argc, char **argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QGuiApplication app(argc, argv);
	const QString dir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("test/fixtures");
	const QByteArray fixture_json = Read(dir + QStringLiteral("/skin.json"));
	const QJsonObject fixture = QJsonDocument::fromJson(fixture_json).object();
	Check("the fixture is there", !fixture.isEmpty(), dir);

	// The pictures: exactly those the page makes
	Check("the fixture is a skin", skins::CheckSkin(fixture).isEmpty(), skins::CheckSkin(fixture));
	QString all;
	for(const QString &shape : { QStringLiteral("ds"), QStringLiteral("ds4"), QStringLiteral("xb") })
	{
		for(const QString &name : skins::SpriteNames(fixture, shape))
			all += shape + QLatin1Char('/') + name + QLatin1Char('\n') + skins::SpriteSvg(fixture, shape, name) + QLatin1Char('\n');
	}
	const QString sum = QString::fromLatin1(QCryptographicHash::hash(all.toUtf8(), QCryptographicHash::Sha256).toHex());
	const QString want = QString::fromLatin1(Read(dir + QStringLiteral("/skin.sprites.sha256"))).trimmed();
	Check("the same pictures as the page", sum == want, sum + QStringLiteral(" instead of ") + want);
	Check("bottom first, the empty ones left out", skins::SpriteNames(fixture, QStringLiteral("ds")).join(QLatin1Char(','))
		== QStringLiteral("back,press.l2,front,press.cross,cap0,cap0on,cap1,cap1on,top"), skins::SpriteNames(fixture, QStringLiteral("ds")).join(QLatin1Char(',')));
	Check("none for what a shape lacks", skins::SpriteSvg(fixture, QStringLiteral("ds"), QStringLiteral("press.options")).isEmpty());

	// The same drawing taken or refused as on the page
	const QJsonObject cases = QJsonDocument::fromJson(Read(dir + QStringLiteral("/skin-fragments.json"))).object();
	for(const QJsonValue &v : cases.value(QStringLiteral("good")).toArray())
		Check("allowed drawing is taken", skins::CheckFragment(v.toString()).isEmpty(), v.toString() + QStringLiteral(": ") + skins::CheckFragment(v.toString()));
	for(const QJsonValue &v : cases.value(QStringLiteral("bad")).toArray())
		Check("other drawing is refused", !skins::CheckFragment(v.toString()).isEmpty(), v.toString());
	Check("both lists are there", cases.value(QStringLiteral("good")).toArray().size() > 3 && cases.value(QStringLiteral("bad")).toArray().size() > 10);

	// The file the generator made for the tests (a key of its own, not the project's)
	const QString shared_key = QString::fromLatin1(Read(dir + QStringLiteral("/skin-test.pub"))).trimmed();
	const QByteArray shared = Read(dir + QStringLiteral("/skin-test.psrptskin"));
	QJsonObject from_shared;
	const QString shared_why = skins::ReadSkinFile(shared, shared_key, &from_shared);
	Check("a file of the generator is read", shared_why.isEmpty() && from_shared == fixture, shared_why);

	// Files signed here
	coplay::SkinPrivateKey priv, other_priv;
	coplay::SkinPublicKey pub, other_pub;
	Check("key pairs", coplay::GenerateSupporterKeyPair(priv, pub) && coplay::GenerateSupporterKeyPair(other_priv, other_pub));
	const QString pub_text = QString::fromStdString(coplay::SupporterPublicKeyToText(pub));
	const QByteArray compact = QJsonDocument(fixture).toJson(QJsonDocument::Compact);
	const QByteArray good = Sign(priv, compact);
	QJsonObject read;
	Check("a signed file is read", skins::ReadSkinFile(good, pub_text, &read).isEmpty() && read == fixture, skins::ReadSkinFile(good, pub_text, nullptr));
	Check("another key's file is refused", !skins::ReadSkinFile(Sign(other_priv, compact), pub_text, nullptr).isEmpty());
	Check("without the content key nothing", !skins::ReadSkinFile(good, QString(), nullptr).isEmpty());
	for(int at : { 4, 5, 70, static_cast<int>(good.size()) - 1 })
	{
		QByteArray bad = good;
		bad[at] = static_cast<char>(bad[at] ^ 1);
		Check("a changed file is refused", !skins::ReadSkinFile(bad, pub_text, nullptr).isEmpty(), QString::number(at));
	}
	Check("a file that is no JSON is refused", !skins::ReadSkinFile(Sign(priv, "not json"), pub_text, nullptr).isEmpty());
	QJsonObject sneaky = fixture;
	QJsonObject shapes = sneaky.value(QStringLiteral("shapes")).toObject();
	QJsonObject ds = shapes.value(QStringLiteral("ds")).toObject();
	ds[QStringLiteral("front")] = QStringLiteral("<image href=\"https://example.com/x.png\"/>");
	shapes[QStringLiteral("ds")] = ds;
	sneaky[QStringLiteral("shapes")] = shapes;
	Check("a signed file with other drawing is still refused",
		!skins::ReadSkinFile(Sign(priv, QJsonDocument(sneaky).toJson(QJsonDocument::Compact)), pub_text, nullptr).isEmpty());

	// The store: by the id the file has in a session
	skins::Store &store = skins::Store::Instance();
	store.SetPublicKey(pub_text);
	QString why;
	const QString id = store.Add(good, &why);
	Check("the store takes it", !id.isEmpty() && id == skins::Store::IdOf(good) && id.size() == 16, why);
	Check("and knows it", store.Has(id) && store.File(id) == good && store.Skin(id) == fixture);
	Check("its pictures", store.Sprite(id, QStringLiteral("ds"), QStringLiteral("front")) == skins::SpriteSvg(fixture, QStringLiteral("ds"), QStringLiteral("front")));
	Check("the store refuses another key's", store.Add(Sign(other_priv, compact)).isEmpty());
	const QVariantMap described = store.Describe(id);
	Check("what QML gets", described.value(QStringLiteral("name")).toString() == QStringLiteral("Test Skin")
		&& described.value(QStringLiteral("shapes")).toMap().value(QStringLiteral("xb")).toMap().value(QStringLiteral("sprites")).toStringList().size() == 8);

	// QtSvg draws them: something at the stick, nothing outside the controller
	const QImage front = skins::Render(skins::SpriteSvg(fixture, QStringLiteral("ds"), QStringLiteral("cap0")), QSize(434, 336));
	Check("drawn at the size asked for", front.size() == QSize(434, 336));
	// 868 x 672 units into 434 x 336: the cap at (290, 388) units is at (162, 197) pixels
	Check("the stick cap is drawn where it is", qAlpha(front.pixel(162, 197)) > 200, QString::number(qAlpha(front.pixel(162, 197))));
	Check("and nothing in a corner", qAlpha(front.pixel(2, 2)) == 0);

	// Each controller on its own shape
	Check("shapes", skins::ShapeForController(1) == QStringLiteral("ds") && skins::ShapeForController(4) == QStringLiteral("ds4")
		&& skins::ShapeForController(2) == QStringLiteral("xb") && skins::ShapeForController(3) == QStringLiteral("ds"));

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
