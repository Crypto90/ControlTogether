// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Compiles every QML file of the app with the Qt this is built against, and says what does
// not compile. The Windows and Linux builds use an older Qt than a Mac with Homebrew's: a
// word, a type or a property that only the newer one knows makes the app's window fail to
// load there ("Component not ready"), which no build notices (0.4.0 to 0.4.2 shipped so).
//
//   qmlcheck <qml.rcc> [more.rcc ...]
//
// The .rcc files are the app's resources (gui/src/qml/qml.qrc, and gui/res for what the QML
// loads), made with the same Qt's rcc. Nothing is created, only compiled: the app's own
// module is a stand-in, so what the pages read from it is not checked. Exits with 1 if a
// file does not compile. The drawing code the app shares with the page (clipjs.qrc) is loaded
// and called once.
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRegularExpression>
#include <QResource>

#include <cstdio>

class StandIn : public QObject
{
	Q_OBJECT
	public:
		using QObject::QObject;
};

class StandInWindow : public StandIn { Q_OBJECT public: using StandIn::StandIn; };
class StandInSettings : public StandIn { Q_OBJECT public: using StandIn::StandIn; };
class StandInSession : public StandIn { Q_OBJECT public: using StandIn::StandIn; };

/** The app's own items (QmlBackend registers them), with the properties the pages set. */
class StandInClipView : public QQuickItem
{
	Q_OBJECT
	Q_PROPERTY(QObject *editor MEMBER editor)
	public:
		using QQuickItem::QQuickItem;
		QObject *editor = nullptr;
};

class StandInLivePreviewView : public QQuickItem
{
	Q_OBJECT
	Q_PROPERTY(bool upright MEMBER upright NOTIFY changed)
	Q_PROPERTY(QSize streamSize MEMBER stream_size NOTIFY changed)
	Q_PROPERTY(bool showing MEMBER showing NOTIFY changed)
	public:
		using QQuickItem::QQuickItem;
		bool upright = false;
		QSize stream_size;
		bool showing = false;
	signals:
		void changed();
};

/** Windows' view of a web page: registered there alone, its file is among everyone's. */
class StandInWebPageView : public QQuickItem
{
	Q_OBJECT
	Q_PROPERTY(int pageWidth MEMBER page_width NOTIFY changed)
	Q_PROPERTY(int pageHeight MEMBER page_height NOTIFY changed)
	Q_PROPERTY(QString script MEMBER script)
	Q_PROPERTY(QString title MEMBER title NOTIFY titleChanged)
	public:
		using QQuickItem::QQuickItem;
		int page_width = 0;
		int page_height = 0;
		QString script;
		QString title;
	signals:
		void changed();
		void titleChanged();
		void started();
		void finished();
		void failed(const QString &why);
		void message(const QString &text);
};

int main(int argc, char **argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
	qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
	QGuiApplication app(argc, argv);
	const QStringList args = app.arguments();
	if(args.size() < 2)
	{
		fprintf(stderr, "usage: qmlcheck <qml.rcc> [more.rcc ...]\n");
		return 2;
	}
	for(int i = 1; i < args.size(); i++)
	{
		if(!QResource::registerResource(args[i]))
		{
			fprintf(stderr, "cannot read %s\n", qPrintable(args[i]));
			return 2;
		}
	}

	// The app's own module (QmlBackend), as names only
	const char *uri = "org.streetpea.chiaking";
	StandIn chiaki;
	qmlRegisterSingletonInstance(uri, 1, 0, "Chiaki", &chiaki);
	qmlRegisterUncreatableType<StandInWindow>(uri, 1, 0, "ChiakiWindow", {});
	qmlRegisterUncreatableType<StandInSettings>(uri, 1, 0, "ChiakiSettings", {});
	qmlRegisterUncreatableType<StandInSession>(uri, 1, 0, "ChiakiSession", {});
	qmlRegisterType<StandInClipView>(uri, 1, 0, "ClipView");
	qmlRegisterType<StandInLivePreviewView>(uri, 1, 0, "LivePreviewView");
	qmlRegisterType<StandInWebPageView>(uri, 1, 0, "WebPageView");

	QQmlEngine engine;
	QStringList files;
	QDirIterator it(QStringLiteral(":/"), { QStringLiteral("*.qml") }, QDir::Files, QDirIterator::Subdirectories);
	while(it.hasNext())
	{
		const QString path = it.next();
		// Qt's own files are in the resources too
		if(!path.startsWith(QLatin1String(":/qt-project.org")) && !path.startsWith(QLatin1String(":/qt/")))
			files.append(path);
	}
	files.sort();
	int bad = 0;
	// The app's names come from its module, which every file that uses them must import: without it
	// a file still compiles, and only fails when it runs ("ReferenceError: Chiaki is not defined";
	// the friends panel in a session showed nothing for that from 0.6.0 to 0.8.0)
	const QRegularExpression comments(QStringLiteral("/\\*.*?\\*/|//[^\\n]*"), QRegularExpression::DotMatchesEverythingOption);
	const QRegularExpression uses(QStringLiteral("\\bChiaki(Window|Settings|Session)?\\b"));
	const QRegularExpression imports(QStringLiteral("^\\s*import\\s+org\\.streetpea\\.chiaking\\b"), QRegularExpression::MultilineOption);
	for(const QString &path : files)
	{
		QFile file(path);
		if(file.open(QIODevice::ReadOnly))
		{
			const QString text = QString::fromUtf8(file.readAll());
			QString code = text;
			code.remove(comments);
			if(code.contains(uses) && !text.contains(imports))
			{
				bad++;
				printf("qrc%s: uses the app's names (Chiaki) without import org.streetpea.chiaking\n", qPrintable(path));
				continue;
			}
		}
		QQmlComponent component(&engine, QUrl(QStringLiteral("qrc") + path));
		if(component.status() == QQmlComponent::Ready)
			continue;
		bad++;
		const auto errors = component.errors();
		for(const auto &e : errors)
			printf("%s\n", qPrintable(e.toString()));
		if(errors.isEmpty())
			printf("%s: not ready\n", qPrintable(path));
	}
	// The page's drawing code for clips, as the app loads it (Clips::scene(), cliprender.cpp): with everything it takes in
	const QJSValue scene = engine.importModule(QStringLiteral(":/clip/js/clip/scene.mjs"));
	const QJSValue look = scene.property(QStringLiteral("usualLook")).call();
	const QJSValue clip = engine.evaluate(QStringLiteral("({ gameWidth: 1920, gameHeight: 1080, cams: [0], people: [{ slot: 0, name: 'Nova', plate: '', pad: null }] })"));
	const QJSValue out = scene.property(QStringLiteral("layOut")).call({ look, clip });
	if(scene.isError() || out.isError() || out.property(QStringLiteral("tiles")).property(QStringLiteral("length")).toInt() != 1)
	{
		bad++;
		const QJSValue &e = scene.isError() ? scene : out;
		printf("%s:%d: %s\n", qPrintable(e.property(QStringLiteral("fileName")).toString()), e.property(QStringLiteral("lineNumber")).toInt(), qPrintable(e.toString()));
	}
	printf("%lld QML files compiled with Qt %s, %d with errors\n", static_cast<long long>(files.size()), qVersion(), bad);
	return bad ? 1 : 0;
}

#include "qmlcheck.moc"
