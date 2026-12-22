// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Browser sources as the app draws them: its own QML (scenes/WebPages.qml, WebLayer.qml, WebPage.qml) with Qt WebEngine
// and pages from a server in this process. A page lies at its place, see-through where it is; what it plays arrives at the
// app; one that is not there yet comes later. Needs a display with OpenGL (Xvfb does). WEBPAGES_OUT=<folder> keeps pictures.

#include "websources.h"

#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickView>
#include <QTcpServer>
#include <QTcpSocket>
#include <QQuickWebEngineProfile>
#include <QtWebEngineQuick>

#include <cmath>
#include <cstdio>
#include <cstring>

static int checks = 0, failed = 0;
#define CHECK(x) Check(static_cast<bool>(x), #x, __LINE__)
static void Check(bool ok, const char *what, int line)
{
	checks++;
	if(!ok)
	{
		failed++;
		std::printf("    FAILED test/webpages.cpp:%d: %s\n", line, what);
	}
}

template<typename F> static bool WaitFor(F &&done, int ms)
{
	QElapsedTimer timer;
	timer.start();
	while(!done() && timer.elapsed() < ms)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	return done();
}

static void Wait(int ms)
{
	WaitFor([] { return false; }, ms);
}

static QByteArray Wav(double hz, double seconds)
{
	const int rate = 44100, n = static_cast<int>(rate * seconds);
	QByteArray b;
	auto u32 = [&](quint32 v) { b.append(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](quint16 v) { b.append(reinterpret_cast<const char *>(&v), 2); };
	b += "RIFF"; u32(36 + n * 2); b += "WAVEfmt "; u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16); b += "data"; u32(n * 2);
	for(int i = 0; i < n; i++)
		u16(static_cast<quint16>(static_cast<qint16>(12000 * std::sin(2 * M_PI * hz * i / rate))));
	return b;
}

struct Pages : QTcpServer
{
	Pages()
	{
		connect(this, &QTcpServer::newConnection, this, [this]() {
			QTcpSocket *s = nextPendingConnection();
			connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
			connect(s, &QTcpSocket::readyRead, this, [this, s]() {
				const QByteArray path = s->readAll().split(' ').value(1);
				QByteArray body, type = "text/html";
				const QByteArray head = "<!doctype html><title>Goals</title><style>html,body{margin:0;background:transparent}"
					"div{position:absolute;left:100px;top:50px;width:400px;height:200px;background:#ff0000}</style>";
				if(path == "/box")
					body = head + "<div></div>";
				else if(path == "/half")
					body = head + "<div style='background:rgba(0,0,255,0.5)'></div>";
				else if(path == "/size")
					body = head + "<div style='left:0;top:0;width:100vw;height:100vh;background:#fff'></div><script>document.title=innerWidth+'x'+innerHeight+'@'+devicePixelRatio</script>";
				else if(path == "/tone")
					body = head + "<script>const c=new AudioContext(),o=c.createOscillator(),g=c.createGain();g.gain.value=.5;o.frequency.value=500;o.connect(g).connect(c.destination);o.start()</script>";
				else if(path == "/file")
					body = head + "<script>setTimeout(()=>new Audio('/a.wav').play(),300)</script>";
				else if(path == "/frame")
					body = head + "<iframe allow=autoplay src='http://localhost:" + QByteArray::number(serverPort()) + "/file'></iframe>";
				else if(path == "/ask")
					body = head + "<script>alert('x');confirm('y');Notification.requestPermission();navigator.mediaDevices&&navigator.mediaDevices.getUserMedia({audio:true}).then(()=>document.title='mic',()=>document.title='refused');window.open('/box');console.log('a secret')</script><div></div>";
				else if(path.startsWith("/restless"))
					body = head + "<div></div><script>setTimeout(()=>location.href='/restless'+Math.random(),1)</script>";
				else if(path == "/a.wav")
				{
					body = Wav(600, 1.5);
					type = "audio/wav";
				}
				s->write((body.isEmpty() ? "HTTP/1.1 404 Not Found" : "HTTP/1.1 200 OK") + QByteArray("\r\nContent-Type: ") + type
					+ "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
				s->disconnectFromHost();
			});
		});
	}
};

/** What the QML calls Chiaki, as far as it is needed here. */
class App : public QObject
{
	Q_OBJECT
	Q_PROPERTY(QObject *sources READ sources CONSTANT)

	public:
		WebSources *list = nullptr;
		QQuickWebEngineProfile *profile = nullptr;
		QObject *sources() const { return list; }
		Q_INVOKABLE QQuickWebEngineProfile *webSourcesProfile()
		{
			if(!profile)
			{
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
				profile = new QQuickWebEngineProfile(QString(), this);
#else
				profile = new QQuickWebEngineProfile(this);
#endif
			}
			return profile;
		}
};

static const char kStage[] = R"(
import QtQuick
import "SCENES"
Rectangle {
    width: 960; height: 540; color: "#00ff00"
    property bool on: true
    property alias there: session.active
    Loader {
        id: session
        anchors.fill: parent
        sourceComponent: Item {
            WebPages { id: pages; wide: parent.parent.parent.on; upright: true }
            WebLayer { picture: "wide"; pages: pages; scale: 0.5; transformOrigin: Item.TopLeft }
            WebLayer { x: 700; picture: "upright"; pages: pages; scale: 0.2; transformOrigin: Item.TopLeft }
        }
    }
}
)";

int main(int argc, char **argv)
{
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-gpu"); // as the app does (main.cpp)
	if(!qEnvironmentVariableIsSet("QTWEBENGINE_DISABLE_SANDBOX"))
		qputenv("QTWEBENGINE_DISABLE_SANDBOX", "1"); // these run in a container as root
	QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
	QtWebEngineQuick::initialize();
	QGuiApplication app(argc, argv);
	const QString out = qEnvironmentVariable("WEBPAGES_OUT");

	QByteArray kept;
	WebSources list({ [&] { return kept; }, [&](const QByteArray &now) { kept = now; } });
	App chiaki;
	chiaki.list = &list;
	qmlRegisterSingletonInstance("org.streetpea.chiaking", 1, 0, "Chiaki", &chiaki);
	CHECK(list.engine() == "webengine" && list.script().contains("ctpage1|"));

	struct Heard { double seconds = 0; int peak = 0; unsigned shapes = 0; int crossings = 0; int16_t last = 0; } heard;
	list.SetSink([&](const WebSources::Piece &p) {
		bool any = false;
		for(size_t i = 0; i < p.frames; i++)
		{
			const int16_t v = p.pcm[i * 2];
			any |= std::abs(v) > 3;
			heard.peak = std::max(heard.peak, std::abs(static_cast<int>(v)));
			heard.crossings += heard.last <= 0 && v > 0;
			heard.last = v;
		}
		if(any)
			heard.seconds += static_cast<double>(p.frames) / p.rate;
		heard.shapes = p.shapes;
	});

	Pages server;
	server.listen(QHostAddress::LocalHost);
	const QString at = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());

	QQuickView view;
	const QString qml = QDir::temp().filePath(QStringLiteral("webpages-stage.qml"));
	{
		QFile f(qml);
		CHECK(f.open(QIODevice::WriteOnly));
		f.write(QByteArray(kStage).replace("SCENES", QByteArray("file://") + SCENES));
	}
	view.setSource(QUrl::fromLocalFile(qml));
	for(const QQmlError &e : view.errors())
		std::printf("%s\n", qPrintable(e.toString()));
	CHECK(view.status() == QQuickView::Ready);
	view.show();
	if(view.status() != QQuickView::Ready || !WaitFor([&] { return view.isExposed(); }, 5000))
	{
		std::printf("no window here\n");
		return 1;
	}
	auto grab = [&](const char *name) {
		const QImage i = view.grabWindow();
		if(!out.isEmpty())
			i.save(QDir(out).filePath(QLatin1String(name) + QStringLiteral(".png")));
		return i;
	};
	auto is = [](const QImage &i, int x, int y, int r, int g, int b) {
		const QColor c = i.pixelColor(x * i.width() / 960, y * i.height() / 540);
		const bool ok = std::abs(c.red() - r) < 12 && std::abs(c.green() - g) < 12 && std::abs(c.blue() - b) < 12;
		if(!ok)
			std::printf("    at %d,%d: %d %d %d\n", x, y, c.red(), c.green(), c.blue());
		return ok;
	};

	auto comes = [&](int x, int y, int r, int g, int b) {
		QElapsedTimer t;
		t.start();
		const bool ok = WaitFor([&] {
			const QColor c = view.grabWindow().pixelColor(x * view.width() / 960, y * view.height() / 540);
			return std::abs(c.red() - r) < 12 && std::abs(c.green() - g) < 12 && std::abs(c.blue() - b) < 12;
		}, 5000);
		std::printf("    seen after %lld ms\n", static_cast<long long>(t.elapsed()));
		return ok;
	};

	std::printf("a page at its place, see-through beside its box\n");
	const QString box = list.add(at + "/box");
	list.place(box, "wide", 200, 100, 960); // half its size
	CHECK(WaitFor([&] { return list.get(box).value("status") == "ready"; }, 30000));
	CHECK(list.get(box).value("name") == "Goals");
	CHECK(comes(175, 87, 255, 0, 0));
	QImage i = grab("1-box");
	// On the wide picture the box is at 200 + 50, 100 + 25, 200 x 100; the window shows that at half
	CHECK(is(i, 175, 87, 255, 0, 0));
	CHECK(is(i, 130, 87, 255, 0, 0) && is(i, 220, 108, 255, 0, 0));
	CHECK(is(i, 110, 60, 0, 255, 0) && is(i, 240, 87, 0, 255, 0) && is(i, 175, 120, 0, 255, 0));

	std::printf("another half see-through one over it, on both pictures\n");
	const QString half = list.add(at + "/half");
	list.set(half, "where", "both");
	list.place(half, "wide", 200, 100, 960);
	list.place(half, "upright", 0, 1000, 1080);
	CHECK(WaitFor([&] { return list.get(half).value("status") == "ready"; }, 20000));
	CHECK(comes(175, 87, 127, 0, 128));
	i = grab("2-half");
	CHECK(is(i, 175, 87, 127, 0, 128));
	// Upright: 1080 of 1920 wide, at a fifth, from 700 on: the box from 56 to 281 across and 1028 to 1140 down
	CHECK(is(i, 700 + 30, 216, 0, 127, 128) && is(i, 700 + 30, 100, 0, 255, 0));
	list.move(half, -1);
	CHECK(comes(175, 87, 255, 0, 0));
	i = grab("3-under");
	CHECK(is(i, 175, 87, 255, 0, 0));
	list.set(box, "on", false);
	CHECK(comes(175, 87, 0, 127, 128));
	i = grab("4-off");
	CHECK(is(i, 175, 87, 0, 127, 128));
	list.remove(half);

	std::printf("its size is the picture's, whatever the screen\n");
	const QString size = list.add(at + "/size");
	list.set(size, "width", 640);
	list.set(size, "height", 360);
	WaitFor([&] { return list.get(size).value("name").toString().contains('@'); }, 20000);
	list.reload(size);
	CHECK(WaitFor([&] { return list.get(size).value("name") == "640x360@1"; }, 10000));
	if(failed)
		std::printf("    it says %s\n", qPrintable(list.get(size).value("name").toString()));
	list.remove(size);

	std::printf("what they play\n");
	const QString tone = list.add(at + "/tone");
	CHECK(WaitFor([&] { return heard.seconds > 1.0; }, 20000));
	std::printf("    %.2f s, peak %d, about %.0f Hz\n", heard.seconds, heard.peak, heard.crossings / std::max(0.01, heard.seconds));
	CHECK(heard.shapes == 1 && heard.peak > 12000 && std::abs(heard.crossings / heard.seconds - 500) < 40);
	{
		QElapsedTimer t;
		heard = {};
		t.start();
		Wait(3000);
		std::printf("    in %.2f s came %.2f s\n", t.elapsed() / 1000.0, heard.seconds);
		CHECK(std::abs(heard.seconds - t.elapsed() / 1000.0) < 0.25);
	}
	list.remove(tone);
	Wait(500);
	heard = {};
	Wait(700);
	CHECK(heard.seconds == 0);
	const QString file = list.add(at + "/file");
	CHECK(WaitFor([&] { return heard.seconds > 1.2; }, 20000) && heard.peak > 10000);
	list.remove(file);
	heard = {};
	const QString frame = list.add(at + "/frame");
	CHECK(WaitFor([&] { return heard.seconds > 1.2; }, 20000) && heard.peak > 10000);
	list.remove(frame);

	std::printf("one that asks for things gets on without them\n");
	const QString ask = list.add(at + "/ask");
	CHECK(WaitFor([&] { return list.get(ask).value("status") == "ready"; }, 15000));
	CHECK(WaitFor([&] { return list.get(ask).value("name") != "mic"; }, 1000));
	list.remove(ask);

	std::printf("taken away at any moment, while it goes from page to page\n");
	for(int n = 0; n < 60; n++)
	{
		const QString restless = list.add(at + "/restless");
		Wait(n < 20 ? n * 3 : 60 + n * 7 % 97);
		if(n % 3 == 0)
			list.reload(restless);
		if(n % 3 == 1)
			list.set(restless, "on", false);
		if(n % 2)
			Wait(1);
		list.remove(restless);
	}
	CHECK(list.count() == 1);
	std::printf("    sixty of them; and the session ends in the middle of it\n");
	const QString restless = list.add(at + "/restless");
	for(int n = 0; n < 20; n++)
	{
		view.rootObject()->setProperty("there", false);
		Wait(n % 5 * 20);
		view.rootObject()->setProperty("there", true);
		Wait(n < 10 ? n * 7 : 100 + n * 13 % 89);
	}
	list.remove(restless);

	std::printf("a server that is not up yet\n");
	const quint16 port = server.serverPort();
	server.close();
	const QString late = list.add(at + "/box");
	list.set(late, "where", "wide");
	CHECK(WaitFor([&] { return list.get(late).value("status") == "failed"; }, 15000));
	std::printf("    %s\n", qPrintable(list.get(late).value("note").toString()));
	CHECK(server.listen(QHostAddress::LocalHost, port));
	CHECK(WaitFor([&] { return list.get(late).value("status") == "ready"; }, 20000));

	std::printf("nothing takes the pictures any more\n");
	view.rootObject()->setProperty("on", false);
	CHECK(WaitFor([&] { return list.get(late).value("status") == ""; }, 3000));

	std::printf("%d checks, %d failed\n", checks, failed);
	std::fflush(stdout);
	return failed ? 1 : 0;
}

#include "webpages.moc"
