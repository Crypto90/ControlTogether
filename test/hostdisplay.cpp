// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A game computer's screen matched to the picture (gui/host/hostdisplay.cpp, docs/game-computer.md):
// which mode is chosen, what Linux's tools say read right, and that a change is put back only while
// the screen still shows it. Nothing here changes a screen.
//
//   build/gui/hostdisplay-test

#include "hostdisplay.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <cstdio>

using HostDisplay::Mode;

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

static Mode M(int w, int h, double r, const QString &id = QString())
{
	Mode m;
	m.width = w;
	m.height = h;
	m.refresh = r;
	m.id = id;
	return m;
}

static void TestChooseMode()
{
	// A 4K TV
	const QList<Mode> tv = { M(3840, 2160, 60), M(3840, 2160, 120), M(2560, 1440, 120), M(1920, 1080, 60), M(1920, 1080, 120),
		M(1920, 1080, 50), M(1280, 720, 60), M(1680, 1050, 60) };
	const Mode now = M(3840, 2160, 60);
	CHECK(tv[HostDisplay::ChooseMode(tv, now, 1080, 60)].Same(M(1920, 1080, 60)));
	CHECK(tv[HostDisplay::ChooseMode(tv, now, 1080, 120)].Same(M(1920, 1080, 120)));
	// 90 is as far from 60 as from 120: the higher one
	CHECK(tv[HostDisplay::ChooseMode(tv, now, 1080, 90)].Same(M(1920, 1080, 120)));
	CHECK(tv[HostDisplay::ChooseMode(tv, now, 2160, 60)].Same(now));
	// 900 lines it has not: the fewest that are more, in the TV's shape (not 1680 x 1050)
	CHECK(tv[HostDisplay::ChooseMode(tv, now, 900, 60)].Same(M(1920, 1080, 60)));
	// More than it has: the most it has
	CHECK(tv[HostDisplay::ChooseMode(tv, now, 4320, 60)].Same(M(3840, 2160, 60)));
	// A 16:10 screen (a Steam Deck's) keeps its shape
	const QList<Mode> deck = { M(1280, 800, 60), M(1920, 1200, 60), M(1920, 1080, 60), M(2560, 1600, 60) };
	CHECK(deck[HostDisplay::ChooseMode(deck, M(2560, 1600, 60), 1080, 60)].Same(M(1920, 1200, 60)));
	// A Mac's own screen says no rate (0): as 60
	const QList<Mode> mac = { M(3024, 1964, 0), M(1512, 982, 0), M(1920, 1080, 60) };
	CHECK(HostDisplay::ChooseMode(mac, M(3024, 1964, 0), 982, 60) == 1);
	CHECK(HostDisplay::ChooseMode(QList<Mode>(), now, 1080, 60) == -1);
}

static void TestKscreen()
{
	const QByteArray json = R"({"outputs":[
		{"connected":true,"currentModeId":"3","enabled":true,"id":1,"name":"HDMI-A-1","priority":1,
		 "modes":[{"id":"1","name":"3840x2160@60","refreshRate":60.0,"size":{"height":2160,"width":3840}},
		          {"id":"2","name":"1920x1080@120","refreshRate":119.88,"size":{"height":1080,"width":1920}},
		          {"id":"3","name":"1920x1080@60","refreshRate":60.0,"size":{"height":1080,"width":1920}}]},
		{"connected":true,"currentModeId":"7","enabled":true,"id":2,"name":"eDP-1","priority":2,
		 "modes":[{"id":"7","name":"1280x800@60","refreshRate":60.0,"size":{"height":800,"width":1280}}]},
		{"connected":false,"enabled":false,"id":3,"name":"DP-1","modes":[]}
	],"screen":{}})";
	const QList<HostDisplay::Output> outputs = HostDisplay::ParseKscreen(json);
	CHECK(outputs.size() == 2);
	const int main = HostDisplay::MainOutput(outputs);
	CHECK(main == 0 && outputs[0].name == QLatin1String("HDMI-A-1") && outputs[0].primary);
	CHECK(outputs[0].current.Same(M(1920, 1080, 60)) && outputs[0].current.id == QLatin1String("3"));
	CHECK(outputs[0].modes.size() == 3 && outputs[0].modes[1].id == QLatin1String("2"));
	// Plasma 5 said "primary"
	const QList<HostDisplay::Output> older = HostDisplay::ParseKscreen(R"({"outputs":[
		{"connected":true,"currentModeId":"1","enabled":true,"name":"DP-2","primary":false,"modes":[{"id":"1","refreshRate":60,"size":{"height":1440,"width":2560}}]},
		{"connected":true,"currentModeId":"4","enabled":true,"name":"DP-3","primary":true,"modes":[{"id":"4","refreshRate":144,"size":{"height":1080,"width":1920}}]}]})");
	CHECK(HostDisplay::MainOutput(older) == 1);
}

static void TestWlrRandr()
{
	const QByteArray json = R"([{"name":"DP-1","description":"Dell","enabled":true,"modes":[
		{"width":2560,"height":1440,"refresh":143.912003,"preferred":true,"current":true},
		{"width":1920,"height":1080,"refresh":60.000000,"preferred":false,"current":false}]},
		{"name":"HDMI-A-1","enabled":false,"modes":[{"width":1920,"height":1080,"refresh":60.0,"current":false}]}])";
	const QList<HostDisplay::Output> outputs = HostDisplay::ParseWlrRandr(json);
	CHECK(outputs.size() == 2);
	CHECK(HostDisplay::MainOutput(outputs) == 0);
	CHECK(outputs[0].current.width == 2560 && outputs[0].current.refresh > 143.9);
	CHECK(!outputs[1].enabled);
}

static void TestXrandr()
{
	const QByteArray text =
		"Screen 0: minimum 8 x 8, current 1920 x 1080, maximum 32767 x 32767\n"
		"DP-1 disconnected (normal left inverted right x axis y axis)\n"
		"HDMI-1 connected primary 1920x1080+0+0 (normal left inverted right x axis y axis) 527mm x 296mm\n"
		"   3840x2160     60.00 +  30.00  \n"
		"   1920x1080     60.00*   50.00    59.94  \n"
		"   1920x1080i    60.00    50.00  \n"
		"   1280x720      60.00    50.00  \n"
		"DP-2 connected (normal left inverted right x axis y axis)\n"
		"   2560x1440     59.95 +\n";
	const QList<HostDisplay::Output> outputs = HostDisplay::ParseXrandr(text);
	CHECK(outputs.size() == 2);
	CHECK(outputs[0].name == QLatin1String("HDMI-1") && outputs[0].primary && outputs[0].enabled);
	CHECK(outputs[0].current.Same(M(1920, 1080, 60)));
	// Interlaced modes are left out: 2 + 3 + 2 rates
	CHECK(outputs[0].modes.size() == 7);
	CHECK(!outputs[1].enabled && !outputs[1].current.Valid());
	CHECK(HostDisplay::MainOutput(outputs) == 0);
}

static void TestRestore()
{
	HostDisplay::Change c;
	c.system = QStringLiteral("kscreen");
	c.output = QStringLiteral("HDMI-A-1");
	c.before = M(3840, 2160, 60, QStringLiteral("1"));
	c.now = M(1920, 1080, 60, QStringLiteral("3"));
	// Written down and read back as it was
	const HostDisplay::Change back = HostDisplay::Change::FromJson(QJsonDocument::fromJson(QJsonDocument(c.ToJson()).toJson()).object());
	CHECK(back.Valid() && back.system == c.system && back.output == c.output && back.before.Same(c.before) && back.now.Same(c.now));
	CHECK(back.before.id == QLatin1String("1"));
	// Still showing what it was set to: back; already back, or set to another since: left alone
	CHECK(HostDisplay::ShouldRestore(c, M(1920, 1080, 60)));
	CHECK(HostDisplay::ShouldRestore(c, M(1920, 1080, 59.94)));
	CHECK(!HostDisplay::ShouldRestore(c, M(3840, 2160, 60)));
	CHECK(!HostDisplay::ShouldRestore(c, M(2560, 1440, 120)));
	CHECK(!HostDisplay::ShouldRestore(HostDisplay::Change(), M(1920, 1080, 60)));

	// A marker that names nothing is cleared; none at all is nothing to put back
	QTemporaryDir dir;
	const QString marker = dir.filePath(QStringLiteral("display-changed.json"));
	HostDisplay::Matcher matcher(marker);
	QString what;
	CHECK(!matcher.Changed() && matcher.Restore(&what));
	QFile f(marker);
	CHECK(f.open(QIODevice::WriteOnly) && f.write("{}") == 2);
	f.close();
	CHECK(matcher.Changed() && matcher.Restore(&what) && !matcher.Changed());
}

static void TestScreensOff()
{
	using HostDisplay::Screens;
	// KDE with the TV switched off: KWin keeps a placeholder of its own, kscreen-doctor lists nothing
	CHECK(HostDisplay::KscreenScreens(R"({"features":0,"outputs":[],"screen":{"currentSize":{"height":0,"width":0}}})") == Screens::Off);
	// Plugged in but switched off there, or not connected: off; one that is on: on
	CHECK(HostDisplay::KscreenScreens(R"({"outputs":[{"connected":true,"enabled":false,"name":"HDMI-A-1","modes":[]},
		{"connected":false,"enabled":true,"name":"DP-1","modes":[]}]})") == Screens::Off);
	CHECK(HostDisplay::KscreenScreens(R"({"outputs":[{"connected":true,"enabled":false,"name":"HDMI-A-1"},
		{"connected":true,"enabled":true,"name":"eDP-1"}]})") == Screens::On);
	CHECK(HostDisplay::KscreenScreens(R"({"outputs":[{"enabled":true,"name":"HDMI-A-1"}]})") == Screens::On);
	// Not its list: nothing is known
	CHECK(HostDisplay::KscreenScreens("") == Screens::Unknown);
	CHECK(HostDisplay::KscreenScreens("kscreen-doctor: could not connect") == Screens::Unknown);
	CHECK(HostDisplay::KscreenScreens(R"({"screen":{}})") == Screens::Unknown);
	CHECK(HostDisplay::KscreenScreens("[]") == Screens::Unknown);

	CHECK(HostDisplay::WlrRandrScreens("[]") == Screens::Off);
	CHECK(HostDisplay::WlrRandrScreens(R"([{"name":"HDMI-A-1","enabled":false,"modes":[]}])") == Screens::Off);
	CHECK(HostDisplay::WlrRandrScreens(R"([{"name":"HDMI-A-1","enabled":false},{"name":"DP-1","enabled":true}])") == Screens::On);
	CHECK(HostDisplay::WlrRandrScreens(R"({"outputs":[]})") == Screens::Unknown);
	CHECK(HostDisplay::WlrRandrScreens("") == Screens::Unknown);

	CHECK(HostDisplay::XrandrMonitors("Monitors: 0\n") == Screens::Off);
	CHECK(HostDisplay::XrandrMonitors("Monitors: 2\n 0: +*HDMI-1 1920/527x1080/296+0+0  HDMI-1\n 1: +DP-2 2560/597x1440/336+1920+0  DP-2\n") == Screens::On);
	CHECK(HostDisplay::XrandrMonitors("Can't open display\n") == Screens::Unknown);

	// The kernel's connectors (Steam's Game Mode, any desktop)
	using C = QList<QPair<QString, QString>>;
	CHECK(HostDisplay::DrmConnectors(C{ { "card0-HDMI-A-1", "disconnected" }, { "card0-DP-1", "disconnected\n" } }) == Screens::Off);
	CHECK(HostDisplay::DrmConnectors(C{ { "card0-HDMI-A-1", "disconnected" }, { "card0-eDP-1", "connected" } }) == Screens::On);
	// "unknown" may be a screen; a writeback connector is none
	CHECK(HostDisplay::DrmConnectors(C{ { "card1-DP-2", "unknown" } }) == Screens::On);
	CHECK(HostDisplay::DrmConnectors(C{ { "card0-Writeback-1", "unknown" }, { "card0-HDMI-A-1", "disconnected" } }) == Screens::Off);
	CHECK(HostDisplay::DrmConnectors(C{ { "card0-Writeback-1", "unknown" } }) == Screens::Unknown);
	CHECK(HostDisplay::DrmConnectors(C()) == Screens::Unknown);

	// What the app is told
	CHECK(HostDisplay::ScreenOffText(QStringLiteral("steamdeck"))
		== QStringLiteral("steamdeck's screen is off: turn on its TV or monitor (or plug one in), then play again."));
	CHECK(HostDisplay::ScreenOffText(QString()).startsWith(QStringLiteral("The game computer's screen is off: ")));
	// This computer's own, as it is now: whatever it says, it says how it knows
	QString how;
	HostDisplay::ScreensNow(&how);
	CHECK(!how.isEmpty());
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	TestChooseMode();
	TestKscreen();
	TestWlrRandr();
	TestXrandr();
	TestScreensOff();
	TestRestore();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
