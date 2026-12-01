// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// KDE Plasma's own screen sharing (gui/include/pckwin.h, from 1.0.0, docs/game-computer.md "What it
// shares on Linux"): what controltogether-capture list prints, read into the screens and windows a
// game computer offers the app (the main screen first, never a panel or this program's own), the
// handles that stay the same, its refusals, and the desktop file that lets KWin before Plasma 6.8
// trust the program. The lines are as the program printed them on a Steam Machine (KWin 6.8.2).
//
//   build/gui/pckwin-test

#include "pckwin.h"

#include <cstdio>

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

using namespace PcKwin;

static const QByteArray kSteamMachine =
	"kwin\t6\t16\n"
	"screen\tHDMI-A-1\t1920\t1080\t0\t0\t1\tBose Corporation HDMI-A-1-Bose LS\n"
	"window\t{a4bcee9e-adf4-418e-80a7-025162ef71ce}\t668755\t1147\t600\t1281793\tsteam\tSteam\n"
	"end\n";

static void Reading()
{
	const Listing l = ParseList(kSteamMachine);
	CHECK(l.refused.isEmpty());
	CHECK(l.screencast_version == 6);
	CHECK(l.window_list_version == 16);
	CHECK(l.screens.size() == 1);
	CHECK(l.screens.value(0).name == QLatin1String("HDMI-A-1"));
	CHECK(l.screens.value(0).width == 1920 && l.screens.value(0).height == 1080);
	CHECK(l.screens.value(0).main);
	CHECK(l.screens.value(0).description == QLatin1String("Bose Corporation HDMI-A-1-Bose LS"));
	CHECK(l.windows.size() == 1);
	CHECK(l.windows.value(0).uuid == QLatin1String("{a4bcee9e-adf4-418e-80a7-025162ef71ce}"));
	CHECK(l.windows.value(0).pid == 668755);
	CHECK(l.windows.value(0).app_id == QLatin1String("steam"));
	CHECK(l.windows.value(0).title == QLatin1String("Steam"));

	// Its refusals, as it says them
	CHECK(ParseList("none\tuntrusted\n").refused == QLatin1String("untrusted"));
	CHECK(ParseList("none\tno-screencast\n").refused == QLatin1String("no-screencast"));
	CHECK(ParseList("none\tno-wayland\n").refused == QLatin1String("no-wayland"));
	// Cut off (it was killed after the time it had), or nothing at all: not to be trusted
	CHECK(ParseList("kwin\t6\t16\nscreen\tDP-1\t2560\t1440\t0\t0\t1\tDell\n").refused == QLatin1String("failed"));
	CHECK(ParseList(QByteArray()).refused == QLatin1String("failed"));
	CHECK(ParseList("garbage\n").refused == QLatin1String("failed"));
	// Lines it does not know yet are passed over
	CHECK(ParseList("kwin\t6\t16\nsomething\tnew\nend\n").refused.isEmpty());
	// A title with what looks like more fields
	const Listing t = ParseList("kwin\t6\t16\nwindow\t{u}\t42\t800\t600\t0\tfirefox\tA\tB\nend\r\n");
	CHECK(t.refused.isEmpty() && t.windows.size() == 1 && t.windows.value(0).title == QLatin1String("A B"));
}

static void Targets()
{
	// Two screens, the main one second as KWin lists them; a panel, this program's own window,
	// a game, a minimized window
	const QByteArray text =
		"kwin\t6\t16\n"
		"screen\tDP-2\t2560\t1440\t1920\t0\t0\tDell Inc. DELL U2720Q\n"
		"screen\tHDMI-A-1\t1920\t1080\t0\t0\t1\tBose Corporation HDMI-A-1-Bose LS\n"
		"window\t{panel}\t1200\t1920\t44\t4096\tplasmashell\tPanel\n"
		"window\t{own}\t777\t800\t600\t0\tcontroltogether\tControlTogether\n"
		"window\t{game}\t4242\t1920\t1080\t8\tsteam_app_1086940\tBaldur's Gate 3\n"
		"window\t{min}\t5151\t1000\t700\t2\torg.kde.dolphin\t\n"
		"end\n";
	const QList<PcSource::Target> list = TargetsOf(ParseList(text), 777);
	CHECK(list.size() == 5);
	// The main screen first: what a game computer shares when the app leaves it the choice
	CHECK(list.value(0).kind == QLatin1String("screen"));
	CHECK(list.value(0).token == QLatin1String("HDMI-A-1"));
	CHECK(list.value(0).title == QLatin1String("Bose Corporation HDMI-A-1-Bose LS (HDMI-A-1)"));
	CHECK(list.value(0).width == 1920 && list.value(0).height == 1080);
	CHECK(list.value(1).kind == QLatin1String("screen") && list.value(1).token == QLatin1String("DP-2"));
	// A screen of its own after the screens (KWin's screen sharing from version 2)
	CHECK(list.value(2).kind == QLatin1String("virtual"));
	CHECK(list.value(2).title == QLatin1String("A screen of its own"));
	CHECK(list.value(2).token.isEmpty());
	CHECK(list.value(3).kind == QLatin1String("window"));
	CHECK(list.value(3).token == QLatin1String("{game}"));
	CHECK(list.value(3).title == QLatin1String("Baldur's Gate 3"));
	CHECK(list.value(3).app == QLatin1String("steam_app_1086940"));
	CHECK(list.value(3).pid == 4242);
	// A window without a title is named by its program
	CHECK(list.value(4).title == QLatin1String("org.kde.dolphin"));
	for(const PcSource::Target &t : list)
	{
		CHECK(t.handle != 0);
		CHECK(t.kind != QLatin1String("portal"));
	}
	// The same screen or window keeps its handle; a window and a screen of one name do not share one
	CHECK(TargetsOf(ParseList(text), 777).value(0).handle == list.value(0).handle);
	CHECK(Handle(QStringLiteral("screen:HDMI-A-1")) == list.value(0).handle);
	CHECK(Handle(QStringLiteral("screen:x")) != Handle(QStringLiteral("window:x")));
	// A refusal gives nothing to choose: the system's screen sharing is asked instead
	CHECK(TargetsOf(ParseList("none\tuntrusted\n"), 0).isEmpty());
	// A screen whose description is only its name
	const QList<PcSource::Target> bare = TargetsOf(ParseList("kwin\t1\t0\nscreen\tVirtual-1\t1280\t720\t0\t0\t1\tVirtual-1\nend\n"), 0);
	// (Version 1 of KWin's screen sharing makes no screens of its own)
	CHECK(bare.size() == 1 && bare.value(0).title == QLatin1String("Virtual-1"));
	// No screen at all (its TV unplugged): a screen of its own is still there to share
	const QList<PcSource::Target> none = TargetsOf(ParseList("kwin\t6\t16\nend\n"), 0);
	CHECK(none.size() == 1 && none.value(0).kind == QLatin1String("virtual"));
}

static void Desktop()
{
	const QString path = QStringLiteral("/home/deck/.local/share/controltogether/bin/controltogether-capture");
	const QString text = QString::fromUtf8(DesktopFile(path));
	CHECK(text.startsWith(QLatin1String("[Desktop Entry]\n")));
	CHECK(text.contains(QLatin1String("\nType=Application\n")));
	// KWin compares the first word of Exec with the program's file
	CHECK(text.contains(QStringLiteral("\nExec=\"%1\"\n").arg(path)));
	CHECK(text.contains(QLatin1String("\nX-KDE-Wayland-Interfaces=zkde_screencast_unstable_v1,org_kde_plasma_window_management\n")));
	// No menu entry, and the name the system's screen sharing shows where it still asks
	CHECK(text.contains(QLatin1String("\nNoDisplay=true\n")));
	CHECK(text.contains(QLatin1String("\nName=ControlTogether\n")));
	CHECK(QString::fromLatin1(kDesktopId) == QLatin1String("com.controltogether.capture"));
}

int main()
{
	Reading();
	Targets();
	Desktop();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
