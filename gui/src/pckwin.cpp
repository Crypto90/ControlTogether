// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// KDE Plasma's own screen sharing through controltogether-capture (pckwin.h).

#include "pckwin.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(__linux__)
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#endif

// ------------------------------------------------------------------ reading what it says

PcKwin::Listing PcKwin::ParseList(const QByteArray &text)
{
	Listing listing;
	bool kwin = false, end = false;
	for(const QByteArray &raw : text.split('\n'))
	{
		const QByteArray line = raw.endsWith('\r') ? raw.chopped(1) : raw;
		if(line.isEmpty())
			continue;
		const QList<QByteArray> f = line.split('\t');
		const QByteArray what = f.value(0);
		if(what == "none")
		{
			listing.refused = QString::fromUtf8(f.value(1)).trimmed();
			if(listing.refused.isEmpty())
				listing.refused = QStringLiteral("failed");
			return listing;
		}
		if(what == "kwin" && f.size() >= 3)
		{
			kwin = true;
			listing.screencast_version = f.at(1).toInt();
			listing.window_list_version = f.at(2).toInt();
		}
		else if(what == "screen" && f.size() >= 8)
		{
			Screen s;
			s.name = QString::fromUtf8(f.at(1));
			s.width = f.at(2).toInt();
			s.height = f.at(3).toInt();
			s.x = f.at(4).toInt();
			s.y = f.at(5).toInt();
			s.main = f.at(6) == "1";
			// The description is last: whatever tabs it had were made spaces, but be safe
			s.description = QString::fromUtf8(f.mid(7).join(' ')).trimmed();
			if(!s.name.isEmpty())
				listing.screens.append(s);
		}
		else if(what == "window" && f.size() >= 8)
		{
			Window w;
			w.uuid = QString::fromUtf8(f.at(1));
			w.pid = f.at(2).toUInt();
			w.width = f.at(3).toInt();
			w.height = f.at(4).toInt();
			w.state = f.at(5).toUInt();
			w.app_id = QString::fromUtf8(f.at(6));
			w.title = QString::fromUtf8(f.mid(7).join(' ')).trimmed();
			if(!w.uuid.isEmpty())
				listing.windows.append(w);
		}
		else if(what == "end")
			end = true;
	}
	if(!kwin || !end)
		listing.refused = QStringLiteral("failed");
	return listing;
}

quint64 PcKwin::Handle(const QString &key)
{
	quint64 h = 1469598103934665603ull;
	for(const char c : key.toUtf8())
	{
		h ^= static_cast<unsigned char>(c);
		h *= 1099511628211ull;
	}
	return h ? h : 1;
}

QList<PcSource::Target> PcKwin::TargetsOf(const Listing &listing, quint32 own_pid)
{
	QList<PcSource::Target> list;
	if(!listing.refused.isEmpty())
		return list;
	// The main screen first: what a game computer shares when the app leaves it the choice
	QList<Screen> screens = listing.screens;
	std::stable_sort(screens.begin(), screens.end(), [](const Screen &a, const Screen &b) { return a.main && !b.main; });
	for(const Screen &s : screens)
	{
		PcSource::Target t;
		t.kind = QStringLiteral("screen");
		t.handle = Handle(QStringLiteral("screen:") + s.name);
		t.token = s.name;
		// "Bose Corporation HDMI-A-1-Bose LS" says the name twice: the model as KWin makes it is enough
		QString model = s.description;
		if(model.isEmpty() || model == s.name)
			t.title = s.name;
		else
			t.title = QStringLiteral("%1 (%2)").arg(model, s.name);
		t.width = s.width;
		t.height = s.height;
		list.append(t);
	}
	// A screen of its own beside them (KWin makes it while it is shared): for a game computer whose
	// TV is off or unplugged, or to play beside what its screen shows. Its size is the picture's.
	if(listing.screencast_version >= 2)
	{
		PcSource::Target t;
		t.kind = QStringLiteral("virtual");
		t.handle = Handle(QStringLiteral("virtual"));
		t.title = QCoreApplication::translate("PcSource", "A screen of its own");
		t.width = 1920;
		t.height = 1080;
		list.append(t);
	}
	for(const Window &w : listing.windows)
	{
		// Not this program's own, not the desktop's panels and pop-ups (left out of the task bar)
		if((own_pid && w.pid == own_pid) || (w.state & kStateSkipTaskbar))
			continue;
		PcSource::Target t;
		t.kind = QStringLiteral("window");
		t.handle = Handle(QStringLiteral("window:") + w.uuid);
		t.token = w.uuid;
		t.title = w.title.isEmpty() ? w.app_id : w.title;
		t.app = w.app_id;
		t.pid = w.pid;
		t.width = w.width;
		t.height = w.height;
		list.append(t);
	}
	return list;
}

QByteArray PcKwin::DesktopFile(const QString &helper_path)
{
	// Exec: KWin compares its first word, made canonical, with the program's file (/proc/PID/exe).
	// No menu entry. Name: what the system's screen sharing calls this app where it still asks.
	QByteArray text;
	text += "[Desktop Entry]\n";
	text += "Type=Application\n";
	text += "Name=ControlTogether\n";
	text += "Comment=Shares this computer's screen with the ControlTogether app that plays on it\n";
	text += "Exec=\"" + helper_path.toUtf8() + "\"\n";
	text += "NoDisplay=true\n";
	text += "Terminal=false\n";
	text += "X-KDE-Wayland-Interfaces=zkde_screencast_unstable_v1,org_kde_plasma_window_management\n";
	return text;
}

#if defined(__linux__)

// ------------------------------------------------------------------ the program at its fixed place

namespace {

const char kHelperName[] = "controltogether-capture";

bool SameFile(const QString &a, const QString &b)
{
	QFile fa(a), fb(b);
	if(fa.size() != fb.size() || !fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly))
		return false;
	return fa.readAll() == fb.readAll();
}

/** Writes a file only where it says something else now; true if it is as wanted. */
bool WriteIfChanged(const QString &path, const QByteArray &content, bool executable, bool *changed)
{
	QFile current(path);
	if(current.open(QIODevice::ReadOnly) && current.readAll() == content)
		return true;
	QDir().mkpath(QFileInfo(path).absolutePath());
	// Written beside it and then put in its place: a copy of the program that runs keeps running
	QSaveFile file(path);
	if(!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
		return false;
	if(executable && !QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
			| QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther))
		return false;
	*changed = true;
	return true;
}

std::mutex helper_mutex;

} // namespace

QString PcKwin::Helper()
{
	std::lock_guard<std::mutex> lock(helper_mutex);
	const QString bundled = QCoreApplication::applicationDirPath() + QLatin1Char('/') + QLatin1String(kHelperName);
	if(!QFileInfo(bundled).isExecutable())
		return QString();
	const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	if(data.isEmpty())
		return bundled;
	// Its own folder (bin/ beside an empty lib/): an AppImage's copy looks for libraries in ../lib
	const QString fixed = data + QStringLiteral("/controltogether/bin/") + QLatin1String(kHelperName);
	static QString checked_from;
	bool changed = false;
	if(checked_from != bundled || !QFileInfo(fixed).isExecutable())
	{
		if(!(QFileInfo(fixed).isExecutable() && SameFile(bundled, fixed)))
		{
			QFile source(bundled);
			if(!source.open(QIODevice::ReadOnly) || !WriteIfChanged(fixed, source.readAll(), true, &changed))
			{
				qWarning("KDE's screen sharing: %s could not be copied to %s, it runs from where it is",
					qPrintable(bundled), qPrintable(fixed));
				return bundled;
			}
		}
		checked_from = bundled;
	}
	const QString desktop = data + QStringLiteral("/applications/") + QLatin1String(kDesktopId) + QStringLiteral(".desktop");
	if(!WriteIfChanged(desktop, DesktopFile(fixed), false, &changed))
		qWarning("KDE's screen sharing: %s could not be written", qPrintable(desktop));
	if(changed)
	{
		// KDE's list of programs (KWin reads it) learns the new file at once; it would also on its own, a little later
		const QString sycoca = QStandardPaths::findExecutable(QStringLiteral("kbuildsycoca6"));
		if(!sycoca.isEmpty())
		{
			pid_t pid = -1;
			char *const args[] = { const_cast<char *>("kbuildsycoca6"), nullptr };
			const QByteArray program = sycoca.toLocal8Bit();
			posix_spawn_file_actions_t actions;
			posix_spawn_file_actions_init(&actions);
			posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
			posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
			if(posix_spawn(&pid, program.constData(), &actions, nullptr, args, environ) == 0)
			{
				// Not waited for here: reaped once it is done, without holding anyone up
				std::thread([pid]() { int status = 0; waitpid(pid, &status, 0); }).detach();
			}
			posix_spawn_file_actions_destroy(&actions);
		}
	}
	return fixed;
}

namespace {

QString DesktopPath()
{
	const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	return data.isEmpty() ? QString() : data + QStringLiteral("/applications/") + QLatin1String(PcKwin::kDesktopId) + QStringLiteral(".desktop");
}

} // namespace

bool PcKwin::DesktopFileReady()
{
	const QString desktop = DesktopPath();
	if(desktop.isEmpty())
		return false;
	if(Helper().isEmpty())
	{
		// No program to name: this one, only for the name the system's screen sharing shows
		std::lock_guard<std::mutex> lock(helper_mutex);
		bool changed = false;
		const QString self = QFileInfo(qEnvironmentVariable("APPIMAGE")).isFile() ? qEnvironmentVariable("APPIMAGE")
			: QCoreApplication::applicationFilePath();
		WriteIfChanged(desktop, DesktopFile(self), false, &changed);
	}
	return QFileInfo::exists(desktop);
}

void PcKwin::RemoveFiles()
{
	std::lock_guard<std::mutex> lock(helper_mutex);
	const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	if(data.isEmpty())
		return;
	QFile::remove(DesktopPath());
	QFile::remove(data + QStringLiteral("/controltogether/bin/") + QLatin1String(kHelperName));
	// Its folders only where nothing else is in them
	QDir().rmdir(data + QStringLiteral("/controltogether/bin"));
	QDir().rmdir(data + QStringLiteral("/controltogether"));
}

// ------------------------------------------------------------------ running it

namespace {

/** The environment it runs with: this one's, with the system's own libraries and a runtime folder. */
std::vector<std::string> HelperEnvironment()
{
	std::vector<std::string> env;
	bool runtime = false;
	for(char **e = environ; e && *e; e++)
	{
		const std::string entry = *e;
		// The AppImage's libraries are not for a program outside it
		if(entry.rfind("LD_LIBRARY_PATH=", 0) == 0)
			continue;
		if(entry.rfind("XDG_RUNTIME_DIR=", 0) == 0)
			runtime = true;
		env.push_back(entry);
	}
	if(!runtime)
		env.push_back("XDG_RUNTIME_DIR=/run/user/" + std::to_string(getuid()));
	return env;
}

struct Child
{
	pid_t pid = -1;
	/** Its standard input (closing it ends a stream) and output. */
	int in = -1;
	int out = -1;
	std::string pending;

	bool Run(const QString &program, const QStringList &args)
	{
		int to_child[2], from_child[2];
		if(pipe2(to_child, O_CLOEXEC) < 0)
			return false;
		if(pipe2(from_child, O_CLOEXEC) < 0)
		{
			close(to_child[0]);
			close(to_child[1]);
			return false;
		}
		std::vector<std::string> argv_s;
		argv_s.push_back(program.toStdString());
		for(const QString &a : args)
			argv_s.push_back(a.toStdString());
		std::vector<char *> argv;
		for(std::string &a : argv_s)
			argv.push_back(a.data());
		argv.push_back(nullptr);
		std::vector<std::string> env_s = HelperEnvironment();
		std::vector<char *> envp;
		for(std::string &e : env_s)
			envp.push_back(e.data());
		envp.push_back(nullptr);
		posix_spawn_file_actions_t actions;
		posix_spawn_file_actions_init(&actions);
		posix_spawn_file_actions_adddup2(&actions, to_child[0], STDIN_FILENO);
		posix_spawn_file_actions_adddup2(&actions, from_child[1], STDOUT_FILENO);
		const int r = posix_spawn(&pid, argv_s[0].c_str(), &actions, nullptr, argv.data(), envp.data());
		posix_spawn_file_actions_destroy(&actions);
		close(to_child[0]);
		close(from_child[1]);
		if(r != 0)
		{
			pid = -1;
			close(to_child[1]);
			close(from_child[0]);
			return false;
		}
		in = to_child[1];
		out = from_child[0];
		return true;
	}

	/** The next line it says, waiting until the deadline; false at its end or the deadline. */
	bool ReadLine(std::chrono::steady_clock::time_point deadline, std::string *line)
	{
		for(;;)
		{
			const size_t at = pending.find('\n');
			if(at != std::string::npos)
			{
				*line = pending.substr(0, at);
				pending.erase(0, at + 1);
				return true;
			}
			if(out < 0)
				return false;
			const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
			if(left <= 0)
				return false;
			pollfd p = { out, POLLIN, 0 };
			const int r = poll(&p, 1, static_cast<int>(left));
			if(r < 0 && errno == EINTR)
				continue;
			if(r <= 0)
				return false;
			char buffer[4096];
			const ssize_t got = read(out, buffer, sizeof(buffer));
			if(got < 0 && errno == EINTR)
				continue;
			if(got <= 0)
			{
				close(out);
				out = -1;
				if(!pending.empty())
				{
					*line = pending;
					pending.clear();
					return true;
				}
				return false;
			}
			pending.append(buffer, static_cast<size_t>(got));
		}
	}

	/** Its end: standard input closed (a stream ends), then a moment, then killed. */
	void Finish()
	{
		if(in >= 0)
		{
			close(in);
			in = -1;
		}
		if(out >= 0)
		{
			close(out);
			out = -1;
		}
		if(pid <= 0)
			return;
		int status = 0;
		for(int i = 0; i < 100; i++)
		{
			const pid_t r = waitpid(pid, &status, WNOHANG);
			if(r == pid || (r < 0 && errno != EINTR))
			{
				pid = -1;
				return;
			}
			usleep(10000);
		}
		kill(pid, SIGKILL);
		waitpid(pid, &status, 0);
		pid = -1;
	}

	~Child() { Finish(); }
};

} // namespace

PcKwin::Listing PcKwin::List(int timeout_ms)
{
	Listing listing;
	const QString helper = Helper();
	if(helper.isEmpty())
	{
		listing.refused = QStringLiteral("no-helper");
		return listing;
	}
	Child child;
	if(!child.Run(helper, { QStringLiteral("list") }))
	{
		listing.refused = QStringLiteral("no-helper");
		return listing;
	}
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
	QByteArray text;
	std::string line;
	while(child.ReadLine(deadline, &line))
	{
		text += QByteArray::fromStdString(line) + '\n';
		if(line == "end" || line.rfind("none", 0) == 0)
			break;
	}
	child.Finish();
	return ParseList(text);
}

struct PcKwin::Stream::Private
{
	Child child;
	quint32 node = 0;
};

PcKwin::Stream::Stream() : d(std::make_unique<Private>())
{
}

PcKwin::Stream::~Stream()
{
	d->child.Finish();
}

quint32 PcKwin::Stream::Node() const
{
	return d->node;
}

bool PcKwin::Stream::Start(const PcSource::Target &target, int width, int height, std::string *error)
{
	const QString helper = Helper();
	if(helper.isEmpty())
	{
		*error = "KDE's screen sharing needs controltogether-capture, which is missing next to this program";
		return false;
	}
	QStringList args = { QStringLiteral("stream") };
	if(target.kind == QLatin1String("window"))
		args << QStringLiteral("window") << target.token;
	else if(target.kind == QLatin1String("virtual"))
	{
		// Its desktop as large as on a TV of that size: scaled from 1080 lines up, in steps of a quarter
		const double scale = std::max(1.0, std::round(height / 1080.0 * 4.0) / 4.0);
		args << QStringLiteral("virtual") << QStringLiteral("ControlTogether") << QString::number(width) << QString::number(height)
			<< QString::number(scale, 'f', 2);
	}
	else
	{
		args << QStringLiteral("screen");
		if(!target.token.isEmpty())
			args << target.token;
	}
	if(!d->child.Run(helper, args))
	{
		*error = "controltogether-capture did not start";
		return false;
	}
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	std::string line;
	while(d->child.ReadLine(deadline, &line))
	{
		if(line.rfind("node\t", 0) == 0)
		{
			d->node = static_cast<quint32>(std::strtoul(line.c_str() + 5, nullptr, 10));
			if(d->node)
				return true;
		}
		else if(line.rfind("failed\t", 0) == 0)
		{
			*error = "KDE's screen sharing said: " + line.substr(7);
			d->child.Finish();
			return false;
		}
		else if(line.rfind("none\t", 0) == 0)
		{
			const std::string why = line.substr(5);
			*error = why == "untrusted" ? "KDE does not let ControlTogether share the screen (its desktop file was not taken)"
				: "this desktop has no screen sharing of KDE's";
			d->child.Finish();
			return false;
		}
		else if(line == "closed")
			break;
	}
	*error = "KDE's screen sharing gave no picture";
	d->child.Finish();
	return false;
}

#endif // __linux__
