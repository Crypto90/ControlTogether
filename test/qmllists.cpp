// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app's own lists in the app's own scripts: the nameplates, emote packs and entrances the looks server
// lists come to QML from C++ (LiveSkins.servedPlates, LiveEmotes.packData, LiveEntrances.entrances, each a
// QVariantList of QVariantMap), and Qt hands them to JavaScript as sequences: not arrays (Array.isArray is
// false, for each list inside an item too). 1.3.0 checked for arrays and so threw every one away in the app
// (every nameplate "None", no premium emote pack, no premium entrance), while the page and the web tests,
// which have real arrays, were fine. This hands the three readers (gui/src/qml/controls/nameplates.mjs,
// emotemotion.js, entrancemotion.js) a made-up one of each the way the app does, through a C++ property,
// and checks each is kept. The data: test/fixtures/qmllists/, made with test/web's own helpers.
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QUrl>
#include <cstdio>
#include <memory>

class Lists : public QObject
{
	Q_OBJECT
	Q_PROPERTY(QVariantList plates MEMBER plates CONSTANT)
	Q_PROPERTY(QVariantList packs MEMBER packs CONSTANT)
	Q_PROPERTY(QVariantList entrances MEMBER entrances CONSTANT)

	public:
		QVariantList plates, packs, entrances;
};

static QVariantList Read(const QString &dir, const char *name)
{
	QFile f(dir + QStringLiteral("/") + QLatin1String(name));
	if(!f.open(QIODevice::ReadOnly))
		return {};
	// As the app's readers make them: QJsonObject::toVariantMap() for each item
	return QJsonDocument::fromJson(f.readAll()).array().toVariantList();
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	if(argc < 3)
	{
		fprintf(stderr, "usage: qmllists-unit <source dir> <fixtures dir>\n");
		return 2;
	}
	const QString src = QString::fromLocal8Bit(argv[1]);
	const QString fixtures = QString::fromLocal8Bit(argv[2]);
	Lists lists;
	lists.plates = Read(fixtures, "plates.json");
	lists.packs = Read(fixtures, "packs.json");
	lists.entrances = Read(fixtures, "entrances.json");
	if(lists.plates.size() != 1 || lists.packs.size() != 1 || lists.entrances.size() != 1)
	{
		fprintf(stderr, "the fixtures in %s are missing\n", qPrintable(fixtures));
		return 2;
	}

	QQmlEngine engine;
	engine.rootContext()->setContextProperty(QStringLiteral("lists"), &lists);
	const QString controls = QUrl::fromLocalFile(src + QStringLiteral("/gui/src/qml/controls/")).toString();
	const QByteArray qml = QStringLiteral(
		"import QtQml\n"
		"import \"%1nameplates.mjs\" as Plates\n"
		"import \"%1emotemotion.js\" as EmoteMotion\n"
		"import \"%1entrancemotion.js\" as EntranceMotion\n"
		"QtObject {\n"
		"    readonly property bool sequence: !Array.isArray(lists.plates) && !Array.isArray(lists.plates[0].ring)\n"
		"    readonly property int plates: Plates.addPlates(lists.plates)\n"
		"    readonly property string plate: { const p = Plates.nameplateOf('qt-plate'); return p ? p.name + '/' + p.ring.length + '/' + p.look : 'none'; }\n"
		"    readonly property string pack: { const p = EmoteMotion.setPackData(lists.packs).find((x) => x.id === 'qt-pack'); return p ? p.name + '/' + p.emotes.length + '/' + p.look : 'none'; }\n"
		"    readonly property string entrance: { const e = EntranceMotion.setEntranceData(lists.entrances).find((x) => x.id === 'qt-entrance'); return e ? e.name + '/' + e.look : 'none'; }\n"
		"}\n").arg(controls).toUtf8();
	QQmlComponent component(&engine);
	component.setData(qml, QUrl::fromLocalFile(src + QStringLiteral("/test/qmllists.qml")));
	std::unique_ptr<QObject> o(component.create());
	if(!o)
	{
		fprintf(stderr, "%s\n", qPrintable(component.errorString()));
		return 1;
	}

	int failed = 0;
	const auto check = [&failed](const char *what, const QVariant &got, const QVariant &want) {
		const bool ok = got == want;
		printf("%s %s: %s\n", ok ? "ok  " : "FAIL", what, qPrintable(got.toString()));
		if(!ok)
		{
			printf("       wanted: %s\n", qPrintable(want.toString()));
			failed++;
		}
	};
	// The case itself: if Qt ever hands over real arrays, this test no longer tests what it is for
	check("the lists reach JavaScript as Qt's sequences, not arrays", o->property("sequence"), true);
	check("a nameplate the looks server lists is kept", o->property("plates"), 1);
	check("and drawn by its name, its ring and its look", o->property("plate"), QStringLiteral("Qt Plate/3/qt-look"));
	check("an emote pack that came as data is kept, all eight emotes", o->property("pack"), QStringLiteral("Qt Pack/8/qt-look"));
	check("an entrance that came as data is kept", o->property("entrance"), QStringLiteral("Qt Entrance/qt-look"));
	printf("%d checks, %d failed\n", 5, failed);
	return failed ? 1 : 0;
}

#include "qmllists.moc"
