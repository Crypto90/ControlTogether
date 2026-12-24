// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-host: a game computer for ControlTogether (docs/game-computer.md). A computer
// that runs it can be found, paired and played on from the app as if it were a console. Its
// program file keeps the name psrpt-host of before 0.9.0 (gui/CMakeLists.txt says why).

#include "hostservice.h"
#include "hoststore.h"
#include "hostsystem.h"
#include "hostupdate.h"

#include "pcsource.h"
#include "virtualpads.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPair>
#include <QThread>

#include <csignal>
#include <cstdio>

#ifndef PSRPT_VERSION
#define PSRPT_VERSION "dev"
#endif

namespace {

void Out(const QString &text)
{
	std::fputs(text.toUtf8().constData(), stdout);
	std::fputs("\n", stdout);
	std::fflush(stdout);
}

void Err(const QString &text)
{
	std::fputs(text.toUtf8().constData(), stderr);
	std::fputs("\n", stderr);
	std::fflush(stderr);
}

const char kUsage[] =
	"controltogether-host: this computer as a game computer for ControlTogether.\n"
	"The app on another computer finds it, pairs once with a PIN, and plays on it like on a console.\n"
	"(On Windows and a Mac its program file keeps its name from before 0.9.0: psrpt-host.exe, psrpt-host.)\n"
	"\n"
	"  controltogether-host install           start it with your login from now on, and now\n"
	"  controltogether-host install --print   only show what install would write, and where\n"
	"  controltogether-host uninstall         stop it and take it out again\n"
	"  controltogether-host stop              stop the running one (it starts again with the next login)\n"
	"  controltogether-host pair              show the PIN for pairing an app (and wait until it is used);\n"
	"                                         at once, also after too many tries that went wrong\n"
	"  controltogether-host apps              the paired apps\n"
	"  controltogether-host apps remove WHICH remove one (its number in the list, or its name)\n"
	"  controltogether-host status            whether it runs, and how it is set\n"
	"  controltogether-host status --json     the same for the app's Settings › Game computer\n"
	"  controltogether-host set name NAME     the name the apps show (empty: the computer's own)\n"
	"  controltogether-host set kind KIND     its picture: steamdeck, steammachine, tower, minipc, laptop, macmini, macbook\n"
	"  controltogether-host set port PORT     the UDP port (9413)\n"
	"  controltogether-host set updates on|off  whether its own download updates itself (on)\n"
	"  controltogether-host set pairing local|anywhere  from where apps may pair: this network (local), or any\n"
	"  controltogether-host update            look for a newer version now and put it in place\n"
	"  controltogether-host targets           the windows and screens it can share\n"
	"  controltogether-host controllers       set up what the players' controllers need (asks for permission)\n"
	"  controltogether-host wake [on|off]     which network adapters wake it from sleep; on: let them (asks for permission)\n"
	"  controltogether-host run [--verbose]   the service itself, in this window (what install starts)\n"
	"\n"
	"More: https://github.com/Crypto90/ControlTogether/blob/main/docs/game-computer.md\n";

QString Grouped(const QString &pin)
{
	return pin.size() == 8 ? pin.left(4) + QLatin1Char(' ') + pin.mid(4) : pin;
}

QString Ago(const QDateTime &t)
{
	if(!t.isValid())
		return QStringLiteral("never");
	return t.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

int Run(HostStore &store)
{
	if(const qint64 pid = store.RunningPid(); pid && pid != QCoreApplication::applicationPid())
	{
		Err(QStringLiteral("controltogether-host runs already (process %1). Stop it first, or use that one.").arg(pid));
		return 1;
	}
	HostService service(&store);
	service.SetVerbose(QCoreApplication::arguments().contains(QStringLiteral("--verbose")));
	QString error;
	if(!service.Start(&error))
	{
		Err(error);
		return 1;
	}
	// Ends cleanly when the system or launchd says so
	auto quit = [](int) { QMetaObject::invokeMethod(QCoreApplication::instance(), &QCoreApplication::quit, Qt::QueuedConnection); };
	std::signal(SIGINT, quit);
	std::signal(SIGTERM, quit);
	const int code = QCoreApplication::exec();
	service.Stop();
	return code;
}

int Stop(HostStore &store)
{
	const qint64 pid = store.RunningPid();
	if(!pid)
	{
		Out(QStringLiteral("controltogether-host does not run."));
		return 0;
	}
	HostSystem::StopProcess(pid);
	// Gone within a few seconds (it ends its session first)
	for(int i = 0; i < 50 && store.RunningPid(); i++)
		QThread::msleep(100);
	if(store.RunningPid())
	{
		Err(QStringLiteral("controltogether-host (process %1) did not stop.").arg(pid));
		return 1;
	}
	store.ClearPid();
	Out(QStringLiteral("Stopped."));
	return 0;
}

int Pair(HostStore &store)
{
	int wrong = 0;
	const HostStore::Pin pin = store.OpenPinHere(HostStore::kPinSeconds, &wrong);
	if(pin.pin.isEmpty())
	{
		Err(QStringLiteral("Could not write the PIN in %1.").arg(store.Dir()));
		return 1;
	}
	const qint64 left = pin.expires - QDateTime::currentSecsSinceEpoch();
	Out(QStringLiteral("PIN for pairing:  %1").arg(Grouped(pin.pin)));
	Out(QStringLiteral("In the app, choose this game computer and type the PIN. It works for %1 more minute(s).")
		.arg(qMax<qint64>(1, (left + 59) / 60)));
	if(wrong >= HostStore::kPinTries)
		Out(QStringLiteral("Note: %1 wrong PINs were typed here in the last 24 hours. If that was not you, somebody keeps guessing.").arg(wrong));
	if(!store.RunningPid())
		Out(QStringLiteral("Note: controltogether-host does not run right now. Start it (controltogether-host install, or controltogether-host run) before you pair."));
	// Waits until it is used, runs out, or Ctrl+C
	auto known = [](const QList<HostStore::App> &apps) {
		QList<QPair<coplay::GameComputerId, coplay::Key>> list;
		for(const HostStore::App &a : apps)
			list.append({ a.id, a.key });
		return list;
	};
	const auto before = known(store.LoadApps());
	while(true)
	{
		QThread::msleep(500);
		// A new pairing (or the same app paired anew, with a new key)
		for(const HostStore::App &a : store.LoadApps())
		{
			if(!before.contains(QPair<coplay::GameComputerId, coplay::Key>(a.id, a.key)))
			{
				Out(QStringLiteral("Paired with \"%1\".").arg(a.name));
				return 0;
			}
		}
		HostStore::Pin now;
		const bool up = store.LoadPin(now) && now.pin == pin.pin;
		if(up && now.Valid(QDateTime::currentSecsSinceEpoch()))
			continue;
		if(up && now.tries <= 0)
			Err(QStringLiteral("The PIN was typed wrong too often. Run controltogether-host pair again for a new one."));
		else if(up)
			Err(QStringLiteral("The PIN ran out. Run controltogether-host pair again for a new one."));
		else
			Err(QStringLiteral("The PIN is no longer up (a new one was made, or it was used). Run controltogether-host pair again."));
		return 1;
	}
}

int Apps(HostStore &store, const QStringList &args)
{
	if(args.size() >= 2 && args.at(0) == QLatin1String("remove"))
	{
		const QString which = args.mid(1).join(QLatin1Char(' '));
		const int gone = store.RemoveApps(which);
		if(gone == 0)
		{
			Err(QStringLiteral("No paired app is called \"%1\" or has that number. controltogether-host apps lists them.").arg(which));
			return 1;
		}
		Out(QStringLiteral("Removed. It cannot play here any more until it pairs again."));
		return 0;
	}
	const QList<HostStore::App> apps = store.LoadApps();
	if(apps.isEmpty())
	{
		Out(QStringLiteral("No app is paired yet. Pair one: controltogether-host pair"));
		return 0;
	}
	int i = 1;
	for(const HostStore::App &a : apps)
		Out(QStringLiteral("%1. %2  (paired %3, last played %4)").arg(i++).arg(a.name, Ago(a.paired), Ago(a.last_seen)));
	return 0;
}

/**
 * What `status` says, for the app (Settings › Game computer, gui/src/gamecomputersetup.cpp): one
 * JSON object on one line. Keys are only ever added; the app passes over the ones it does not know.
 */
int StatusJson(HostStore &store)
{
	const HostStore::Settings s = store.LoadSettings();
	QJsonObject o;
	o[QStringLiteral("version")] = QStringLiteral(PSRPT_VERSION);
	o[QStringLiteral("runs")] = store.RunningPid() != 0;
	o[QStringLiteral("installed")] = HostSystem::ServiceInstalled();
	o[QStringLiteral("serviceFile")] = HostSystem::ServiceFile();
	o[QStringLiteral("installedProgram")] = HostSystem::InstalledProgram();
	o[QStringLiteral("ownDownloadPath")] = HostSystem::OwnDownloadPath();
	o[QStringLiteral("name")] = s.name.isEmpty() ? HostSystem::ComputerName() : s.name;
	o[QStringLiteral("kind")] = s.kind.isEmpty() ? HostSystem::DetectKind() : s.kind;
	o[QStringLiteral("system")] = HostSystem::SystemName();
	o[QStringLiteral("port")] = static_cast<int>(s.port);
	const bool updates_itself = !HostUpdater::OwnAppImage().isEmpty();
	o[QStringLiteral("updatesItself")] = updates_itself;
	o[QStringLiteral("updates")] = s.updates;
	o[QStringLiteral("updatesWhyNot")] = updates_itself ? QString() : HostUpdater::WhyNot();
	QJsonArray apps;
	for(const HostStore::App &a : store.LoadApps())
	{
		apps.append(QJsonObject{
			{ QStringLiteral("name"), a.name },
			{ QStringLiteral("paired"), a.paired.toString(Qt::ISODate) },
			{ QStringLiteral("lastSeen"), a.last_seen.isValid() ? a.last_seen.toString(Qt::ISODate) : QString() },
		});
	}
	o[QStringLiteral("apps")] = apps;
	o[QStringLiteral("picture")] = PcSource::Unsupported();
#ifdef __APPLE__
	o[QStringLiteral("controllers")] = QStringLiteral("none on a Mac (macOS lets programs add game controllers only with a permission Apple gives out itself): the players watch");
	o[QStringLiteral("controllersOnMac")] = true;
#else
	o[QStringLiteral("controllers")] = VirtualPads::Problem();
	// From 1.0.0: why a player who holds a DualSense gets an Xbox controller (Linux: no uhid)
	o[QStringLiteral("controllersPlayStation")] = VirtualPads::PlayStationProblem();
	o[QStringLiteral("controllersFix")] = VirtualPads::FixCommand();
	// Whether "controltogether-host controllers" (and the app's own button) can set them up at one click
	o[QStringLiteral("controllersSetUp")] = VirtualPads::CanSetUp();
#endif
	o[QStringLiteral("dir")] = store.Dir();
	std::fputs(QJsonDocument(o).toJson(QJsonDocument::Compact).constData(), stdout);
	std::fputs("\n", stdout);
	std::fflush(stdout);
	return 0;
}

int Status(HostStore &store)
{
	const HostStore::Settings s = store.LoadSettings();
	const qint64 pid = store.RunningPid();
	Out(pid ? QStringLiteral("Runs: yes (process %1)").arg(pid) : QStringLiteral("Runs: no"));
	Out(QStringLiteral("Starts with the login: %1").arg(HostSystem::ServiceInstalled()
		? QStringLiteral("yes (%1)").arg(HostSystem::ServiceFile()) : QStringLiteral("no (controltogether-host install)")));
	Out(QStringLiteral("Name: %1%2").arg(s.name.isEmpty() ? HostSystem::ComputerName() : s.name,
		s.name.isEmpty() ? QStringLiteral(" (the computer's)") : QString()));
	Out(QStringLiteral("Kind: %1%2").arg(s.kind.isEmpty() ? HostSystem::DetectKind() : s.kind,
		s.kind.isEmpty() ? QStringLiteral(" (found by itself)") : QString()));
	Out(QStringLiteral("Port: %1 (UDP)").arg(s.port));
	Out(QStringLiteral("Version: %1").arg(QStringLiteral(PSRPT_VERSION)));
	if(!HostUpdater::OwnAppImage().isEmpty())
		Out(s.updates ? QStringLiteral("Updates itself: yes, it looks every %1 hours and updates when nobody plays (controltogether-host set updates off)")
				.arg(HostUpdater::kEveryHours)
			: QStringLiteral("Updates itself: no (controltogether-host set updates on); controltogether-host update does it now"));
	else
		Out(QStringLiteral("Updates itself: no. %1").arg(HostUpdater::WhyNot()));
	Out(QStringLiteral("Paired apps: %1").arg(store.LoadApps().size()));
	Out(s.pair_anywhere ? QStringLiteral("Pairing: from anywhere (controltogether-host set pairing local)")
		: QStringLiteral("Pairing: from this network only (controltogether-host set pairing anywhere)"));
	HostStore::Pin pin;
	store.LoadPin(pin);
	if(const qint64 now = QDateTime::currentSecsSinceEpoch(); !pin.Valid(now) && pin.Wait(now) > 0)
		Out(QStringLiteral("  %1: the next PIN opens in %2, or at once: controltogether-host pair")
			.arg(pin.taken.isEmpty() ? QStringLiteral("Nobody typed the last PINs")
				: QStringLiteral("%1 wrong PINs in the last 24 hours").arg(pin.taken.size()),
				QString::fromStdString(coplay::GcWaitText(static_cast<uint32_t>(pin.Wait(now))))));
	const QString unsupported = PcSource::Unsupported();
	Out(QStringLiteral("Sharing the picture: %1").arg(unsupported.isEmpty() ? QStringLiteral("possible") : unsupported));
#ifdef __APPLE__
	const QString pads = QStringLiteral("none on a Mac (macOS lets programs add game controllers only with a permission Apple gives out itself): the players watch");
#else
	const QString pads = VirtualPads::Problem();
#endif
	Out(QStringLiteral("Controllers for the players: %1").arg(pads.isEmpty() ? QStringLiteral("possible") : pads));
#ifndef __APPLE__
	if(pads.isEmpty() && VirtualPads::PlayStationBuilt())
	{
		const QString playstation = VirtualPads::PlayStationProblem();
#ifdef _WIN32
		const QString kind = QStringLiteral("a DualShock 4");
#else
		const QString kind = QStringLiteral("a DualSense");
#endif
		Out(playstation.isEmpty() ? QStringLiteral("  Who holds a PlayStation controller gets %1 here (motion, touchpad, light bar)").arg(kind)
			: QStringLiteral("  %1").arg(playstation));
	}
#endif
	if(!pads.isEmpty() && VirtualPads::CanSetUp())
		Out(QStringLiteral("  To set them up: controltogether-host controllers"));
	if(!pads.isEmpty() && !VirtualPads::FixCommand().isEmpty())
		Out(QStringLiteral("  %1 %2").arg(VirtualPads::CanSetUp() ? QStringLiteral("Or in a terminal:") : QStringLiteral("To allow them:"),
			VirtualPads::FixCommand()));
	Out(QStringLiteral("Settings and paired apps: %1").arg(store.Dir()));
	return 0;
}

/**
 * controltogether-host wake [on|off]: which network adapters wake this computer from sleep with
 * a magic packet (the app's "Wake up & play"), and switching that on (or back) through the system.
 */
int Wake(const QString &what)
{
	if(what == QLatin1String("on") || what == QLatin1String("off"))
	{
		Out(what == QLatin1String("on") ? QStringLiteral("Switching on waking from afar: the system may ask for permission...")
			: QStringLiteral("Setting waking from afar back to the system's default..."));
		QString message;
		const bool ok = HostSystem::SetWake(what == QLatin1String("on"), &message);
		(ok ? Out : Err)(message);
		if(!ok)
			return 1;
	}
	const QList<HostSystem::WakeAdapter> adapters = HostSystem::WakeAdapters();
	if(adapters.isEmpty())
	{
		Out(QStringLiteral("No network adapters to wake it through that this system lets controltogether-host see."));
		return 0;
	}
	bool any = false;
	for(const HostSystem::WakeAdapter &a : adapters)
	{
		Out(QStringLiteral("  %1 (%2, %3): %4%5").arg(a.name, a.wifi ? QStringLiteral("Wi-Fi") : QStringLiteral("wired"), a.mac,
			a.wakes ? QStringLiteral("a magic packet wakes the computer") : QStringLiteral("does not wake it"),
			a.up ? QString() : QStringLiteral(" (not connected)")));
		any = any || (a.up && a.wakes);
	}
	Out(any ? QStringLiteral("The paired apps can wake this computer from sleep (Wake up & play).")
		: QStringLiteral("To let the paired apps wake it from sleep: controltogether-host wake on"));
	return 0;
}

/** controltogether-host controllers: what the app's "Set up controllers" does, from here. */
int Controllers()
{
#ifdef __APPLE__
	Err(QStringLiteral("None on a Mac: macOS lets programs add game controllers only with a permission Apple gives out itself. The players watch."));
	return 1;
#else
	// From 1.0.0 the same rule lets it add a DualSense (uhid) too
	const QString problem = !VirtualPads::Problem().isEmpty() ? VirtualPads::Problem() : VirtualPads::PlayStationProblem();
	if(problem.isEmpty())
	{
		Out(QStringLiteral("Controllers for the players: possible already."));
		return 0;
	}
	if(!VirtualPads::CanSetUp())
	{
		Err(problem);
		if(!VirtualPads::FixCommand().isEmpty())
			Err(QStringLiteral("In a terminal: %1").arg(VirtualPads::FixCommand()));
		return 1;
	}
	Out(QStringLiteral("Setting up the controllers: the system asks for permission..."));
	QString why;
	switch(VirtualPads::SetUp(0, &why))
	{
		case VirtualPads::SetUpResult::Done:
			Out(QStringLiteral("Done: the players' controllers can be added now."));
			return 0;
		case VirtualPads::SetUpResult::Restart:
			Out(QStringLiteral("Set up. Restart the computer, then the players' controllers work."));
			return 0;
		case VirtualPads::SetUpResult::Cancelled:
			Err(QStringLiteral("Not set up: the question was answered with no."));
			return 1;
		case VirtualPads::SetUpResult::Failed:
			break;
	}
	Err(why.isEmpty() ? problem : why);
	if(!VirtualPads::FixCommand().isEmpty())
		Err(QStringLiteral("In a terminal: %1").arg(VirtualPads::FixCommand()));
	return 1;
#endif
}

int Set(HostStore &store, const QStringList &args)
{
	if(args.isEmpty())
	{
		Err(QStringLiteral("controltogether-host set name|kind|port|updates|pairing VALUE"));
		return 2;
	}
	HostStore::Settings s = store.LoadSettings();
	const QString what = args.at(0);
	const QString value = args.mid(1).join(QLatin1Char(' ')).trimmed();
	if(what == QLatin1String("name"))
		s.name = value.left(64);
	else if(what == QLatin1String("kind"))
	{
		if(!value.isEmpty() && !HostSystem::Kinds().contains(value))
		{
			Err(QStringLiteral("Kinds: %1 (or nothing: found by itself)").arg(HostSystem::Kinds().join(QStringLiteral(", "))));
			return 2;
		}
		s.kind = value;
	}
	else if(what == QLatin1String("port"))
	{
		bool ok = false;
		const int port = value.toInt(&ok);
		if(!ok || port < 1024 || port > 65535)
		{
			Err(QStringLiteral("A port from 1024 to 65535."));
			return 2;
		}
		s.port = static_cast<quint16>(port);
	}
	else if(what == QLatin1String("pairing"))
	{
		const QString v = value.toLower();
		if(v != QLatin1String("local") && v != QLatin1String("anywhere"))
		{
			Err(QStringLiteral("controltogether-host set pairing local, or anywhere"));
			return 2;
		}
		s.pair_anywhere = v == QLatin1String("anywhere");
	}
	else if(what == QLatin1String("updates"))
	{
		const QString v = value.toLower();
		if(v == QLatin1String("on") || v == QLatin1String("yes") || v == QLatin1String("true"))
			s.updates = true;
		else if(v == QLatin1String("off") || v == QLatin1String("no") || v == QLatin1String("false"))
			s.updates = false;
		else
		{
			Err(QStringLiteral("controltogether-host set updates on, or off"));
			return 2;
		}
		if(!store.SaveSettings(s))
		{
			Err(QStringLiteral("Could not write the settings in %1.").arg(store.Dir()));
			return 1;
		}
		// The service reads it at each look, no new start needed
		if(HostUpdater::OwnAppImage().isEmpty())
			Out(QStringLiteral("Set. Note: %1").arg(HostUpdater::WhyNot()));
		else
			Out(s.updates ? QStringLiteral("Set: it updates itself again, when nobody plays.")
				: QStringLiteral("Set: it no longer updates itself. controltogether-host update, or Update in an app, still does."));
		return 0;
	}
	else
	{
		Err(QStringLiteral("controltogether-host set name|kind|port|updates|pairing VALUE"));
		return 2;
	}
	if(!store.SaveSettings(s))
	{
		Err(QStringLiteral("Could not write the settings in %1.").arg(store.Dir()));
		return 1;
	}
	Out(store.RunningPid() ? QStringLiteral("Set. It counts from the service's next start (controltogether-host install starts it anew).")
		: QStringLiteral("Set."));
	return 0;
}

int Update(HostStore &store)
{
	if(HostUpdater::OwnAppImage().isEmpty())
	{
		Err(HostUpdater::WhyNot());
		return 1;
	}
	Out(QStringLiteral("Looking for a newer version (this is %1)...").arg(QStringLiteral(PSRPT_VERSION)));
	HostUpdater updater;
	int result = HostUpdater::Failed;
	QObject::connect(&updater, &HostUpdater::finished, [&result](int r, const QString &, const QString &text) {
		result = r;
		(r == HostUpdater::Failed ? Err : Out)(text);
		QCoreApplication::quit();
	});
	updater.Check();
	QCoreApplication::exec();
	if(result == HostUpdater::Updated)
	{
		// The service sees it and starts anew from it (HostService::CheckRestart)
		if(store.RunningPid() && HostSystem::ServiceInstalled())
			Out(QStringLiteral("The running service starts anew as the new version within a few minutes, once nobody plays here."));
		else if(store.RunningPid())
			Out(QStringLiteral("The controltogether-host that runs now goes on as it is: start it again for the new version."));
	}
	return result == HostUpdater::Failed ? 1 : 0;
}

int Targets()
{
	const QString unsupported = PcSource::Unsupported();
	if(!unsupported.isEmpty())
		Out(QStringLiteral("Note: %1").arg(unsupported));
	for(const PcSource::Target &t : PcSource::Targets())
		Out(QStringLiteral("%1  %2%3%4").arg(t.kind, -7).arg(t.title, t.app.isEmpty() ? QString() : QStringLiteral("  (%1)").arg(t.app),
			t.game ? QStringLiteral("  [game]") : QString()));
	return 0;
}

} // namespace

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);
	// Its name before 0.9.0, as it was called then: nothing a person reads (its folders are named in hoststore.cpp)
	QCoreApplication::setApplicationName(QStringLiteral("psrpt-host"));
	QCoreApplication::setApplicationVersion(QStringLiteral(PSRPT_VERSION));
	QStringList args = QCoreApplication::arguments().mid(1);
	const QString command = args.isEmpty() ? QString() : args.takeFirst();
	// The service started by the system has no console; the commands borrow the one they come from
	if(command != QLatin1String("run"))
		HostSystem::AttachConsole();

	if(command == QLatin1String("--version") || command == QLatin1String("version"))
	{
		Out(QStringLiteral("controltogether-host %1").arg(QStringLiteral(PSRPT_VERSION)));
		return 0;
	}
	HostStore store;
	if(command == QLatin1String("run"))
		return Run(store);
	if(command == QLatin1String("pair"))
		return Pair(store);
	if(command == QLatin1String("stop"))
		return Stop(store);
	if(command == QLatin1String("apps"))
		return Apps(store, args);
	if(command == QLatin1String("status"))
		return args.contains(QStringLiteral("--json")) ? StatusJson(store) : Status(store);
	if(command == QLatin1String("set"))
		return Set(store, args);
	if(command == QLatin1String("targets"))
		return Targets();
	if(command == QLatin1String("controllers"))
		return Controllers();
	if(command == QLatin1String("wake"))
		return Wake(args.isEmpty() ? QString() : args.at(0));
	if(command == QLatin1String("update"))
		return Update(store);
	if(command == QLatin1String("install") && args.contains(QStringLiteral("--print")))
	{
		// What it would write, and where, without writing it
		if(HostSystem::OwnDownload() && !HostSystem::OwnDownloadPath().isEmpty()
			&& QFileInfo(qEnvironmentVariable("APPIMAGE")).canonicalFilePath() != QFileInfo(HostSystem::OwnDownloadPath()).canonicalFilePath())
			Out(QStringLiteral("(it puts itself at %1 first)").arg(HostSystem::OwnDownloadPath()));
		Out(HostSystem::ServiceFile());
		Out(HostSystem::ServiceDefinition());
		return 0;
	}
	if(command == QLatin1String("install") || command == QLatin1String("uninstall"))
	{
		QString message;
		const bool ok = command == QLatin1String("install") ? HostSystem::InstallService(&message)
			: HostSystem::UninstallService(&message);
		(ok ? Out : Err)(message);
		if(ok && command == QLatin1String("install") && store.LoadApps().isEmpty())
			Out(QStringLiteral("Next: pair the app. In the app this computer shows up by itself; choose it, then type the PIN it shows (or the one controltogether-host pair shows)."));
		// Its own download stays where it is: what to delete to remove it all (only its own
		// folder as a whole, never the folder a downloaded file happens to be in)
		if(ok && command == QLatin1String("uninstall") && HostSystem::OwnDownload())
		{
			QStringList files;
			const QString place = HostSystem::OwnDownloadPath();
			if(!place.isEmpty() && QFileInfo::exists(place))
				files.append(QStringLiteral("\"%1\"").arg(QFileInfo(place).absolutePath()));
			const QString running = QFileInfo(qEnvironmentVariable("APPIMAGE")).canonicalFilePath();
			if(!running.isEmpty() && running != QFileInfo(place).canonicalFilePath())
				files.append(QStringLiteral("\"%1\"").arg(running));
			files.append(QStringLiteral("\"%1\"").arg(store.Dir()));
			Out(QStringLiteral("To remove it all: rm -r %1 (the last: its settings and paired apps).").arg(files.join(QLatin1Char(' '))));
		}
		return ok ? 0 : 1;
	}
	std::fputs(kUsage, command.isEmpty() || command == QLatin1String("help") || command == QLatin1String("--help") ? stdout : stderr);
	return command.isEmpty() || command == QLatin1String("help") || command == QLatin1String("--help") ? 0 : 2;
}
