// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// This computer as the game source on Linux (docs/pc-source.md):
//  - the system's own screen sharing (xdg-desktop-portal's ScreenCast) asks which window or
//    screen, on Wayland and X11 alike, and gives a PipeWire stream of it;
//  - the pictures come through PipeWire in memory, scaled into the picture size keeping
//    their shape (pcscale.cpp);
//  - the sound is the game's own (its PipeWire streams, linked to ours), else every
//    program's but this app's and voice chats';
//  - the game is found among the processes the way the GamerNova client finds it, with
//    Steam's own name (SteamAppId) where Steam started it, Proton games included.
// libpipewire is opened when needed, so the app also starts where there is none.

#include "pcsource_p.h"
#include "pckwin.h"
#include "pcmutter.h"
#include "pccursor.h"
#include "pcscale.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QSet>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>

#include <pipewire/pipewire.h>
#include <spa/buffer/meta.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/video/format-utils.h>
#include <spa/pod/builder.h>
#include <spa/utils/dict.h>

extern "C" {
#include <libavutil/imgutils.h>
}

// ------------------------------------------------------------------ libpipewire, opened when needed

namespace {

struct PwApi
{
	bool ok = false;
	std::string error;
	decltype(&::pw_init) init = nullptr;
	decltype(&::pw_thread_loop_new) thread_loop_new = nullptr;
	decltype(&::pw_thread_loop_destroy) thread_loop_destroy = nullptr;
	decltype(&::pw_thread_loop_start) thread_loop_start = nullptr;
	decltype(&::pw_thread_loop_stop) thread_loop_stop = nullptr;
	decltype(&::pw_thread_loop_lock) thread_loop_lock = nullptr;
	decltype(&::pw_thread_loop_unlock) thread_loop_unlock = nullptr;
	decltype(&::pw_thread_loop_get_loop) thread_loop_get_loop = nullptr;
	decltype(&::pw_context_new) context_new = nullptr;
	decltype(&::pw_context_destroy) context_destroy = nullptr;
	decltype(&::pw_context_connect) context_connect = nullptr;
	decltype(&::pw_context_connect_fd) context_connect_fd = nullptr;
	decltype(&::pw_core_disconnect) core_disconnect = nullptr;
	decltype(&::pw_properties_new) properties_new = nullptr;
	decltype(&::pw_stream_new) stream_new = nullptr;
	decltype(&::pw_stream_destroy) stream_destroy = nullptr;
	decltype(&::pw_stream_add_listener) stream_add_listener = nullptr;
	decltype(&::pw_stream_connect) stream_connect = nullptr;
	decltype(&::pw_stream_disconnect) stream_disconnect = nullptr;
	decltype(&::pw_stream_update_params) stream_update_params = nullptr;
	decltype(&::pw_stream_dequeue_buffer) stream_dequeue_buffer = nullptr;
	decltype(&::pw_stream_queue_buffer) stream_queue_buffer = nullptr;
	decltype(&::pw_stream_get_node_id) stream_get_node_id = nullptr;
	decltype(&::pw_proxy_destroy) proxy_destroy = nullptr;
};

const PwApi &Pw()
{
	static PwApi api;
	static std::once_flag once;
	std::call_once(once, [] {
		void *lib = dlopen("libpipewire-0.3.so.0", RTLD_NOW | RTLD_LOCAL);
		if(!lib)
		{
			api.error = "PipeWire is not installed (libpipewire-0.3.so.0)";
			return;
		}
		bool all = true;
		auto get = [&](auto &fn, const char *name) {
			fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(dlsym(lib, name));
			if(!fn)
			{
				all = false;
				api.error = std::string("PipeWire has no ") + name;
			}
		};
		get(api.init, "pw_init");
		get(api.thread_loop_new, "pw_thread_loop_new");
		get(api.thread_loop_destroy, "pw_thread_loop_destroy");
		get(api.thread_loop_start, "pw_thread_loop_start");
		get(api.thread_loop_stop, "pw_thread_loop_stop");
		get(api.thread_loop_lock, "pw_thread_loop_lock");
		get(api.thread_loop_unlock, "pw_thread_loop_unlock");
		get(api.thread_loop_get_loop, "pw_thread_loop_get_loop");
		get(api.context_new, "pw_context_new");
		get(api.context_destroy, "pw_context_destroy");
		get(api.context_connect, "pw_context_connect");
		get(api.context_connect_fd, "pw_context_connect_fd");
		get(api.core_disconnect, "pw_core_disconnect");
		get(api.properties_new, "pw_properties_new");
		get(api.stream_new, "pw_stream_new");
		get(api.stream_destroy, "pw_stream_destroy");
		get(api.stream_add_listener, "pw_stream_add_listener");
		get(api.stream_connect, "pw_stream_connect");
		get(api.stream_disconnect, "pw_stream_disconnect");
		get(api.stream_update_params, "pw_stream_update_params");
		get(api.stream_dequeue_buffer, "pw_stream_dequeue_buffer");
		get(api.stream_queue_buffer, "pw_stream_queue_buffer");
		get(api.stream_get_node_id, "pw_stream_get_node_id");
		get(api.proxy_destroy, "pw_proxy_destroy");
		if(!all)
			return;
		api.init(nullptr, nullptr);
		api.ok = true;
	});
	return api;
}

/** A PipeWire connection with its own thread: to the portal's stream (fd) or to the system's PipeWire. */
class PwConnection
{
	public:
		~PwConnection() { Close(); }

		bool Open(const char *name, int fd, std::string *error)
		{
			const PwApi &pw = Pw();
			if(!pw.ok)
			{
				*error = pw.error;
				if(fd >= 0)
					close(fd);
				return false;
			}
			loop = pw.thread_loop_new(name, nullptr);
			context = loop ? pw.context_new(pw.thread_loop_get_loop(loop), nullptr, 0) : nullptr;
			if(!context || pw.thread_loop_start(loop) < 0)
			{
				*error = "PipeWire could not be started";
				if(fd >= 0)
					close(fd);
				return false;
			}
			Lock();
			// pw_context_connect_fd() owns the fd from here on, failing or not
			core = fd >= 0 ? pw.context_connect_fd(context, fd, nullptr, 0) : pw.context_connect(context, nullptr, 0);
			Unlock();
			if(!core)
			{
				*error = fd >= 0 ? "the screen sharing's PipeWire connection failed" : "PipeWire does not answer";
				return false;
			}
			return true;
		}

		void Close()
		{
			const PwApi &pw = Pw();
			if(core)
			{
				Lock();
				pw.core_disconnect(core);
				core = nullptr;
				Unlock();
			}
			if(loop)
				pw.thread_loop_stop(loop);
			if(context)
			{
				pw.context_destroy(context);
				context = nullptr;
			}
			if(loop)
			{
				pw.thread_loop_destroy(loop);
				loop = nullptr;
			}
		}

		void Lock() { Pw().thread_loop_lock(loop); }
		void Unlock() { Pw().thread_loop_unlock(loop); }

		pw_thread_loop *loop = nullptr;
		pw_context *context = nullptr;
		pw_core *core = nullptr;
};

} // namespace

// ------------------------------------------------------------------ the system's screen sharing (portal)

static const char kPortalService[] = "org.freedesktop.portal.Desktop";
static const char kPortalPath[] = "/org/freedesktop/portal/desktop";
static const char kScreenCast[] = "org.freedesktop.portal.ScreenCast";

/** A property of the ScreenCast portal, or an invalid QVariant if there is no such portal. */
static QVariant PortalProperty(const char *name, int timeout_ms = 3000)
{
	QDBusMessage get = QDBusMessage::createMethodCall(QLatin1String(kPortalService), QLatin1String(kPortalPath),
		QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
	get << QLatin1String(kScreenCast) << QLatin1String(name);
	const QDBusMessage reply = QDBusConnection::sessionBus().call(get, QDBus::Block, timeout_ms);
	if(reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
		return QVariant();
	return reply.arguments().first().value<QDBusVariant>().variant();
}

/** One ScreenCast session: CreateSession, SelectSources, Start, OpenPipeWireRemote. */
class PsrptPortalSession : public QObject
{
	Q_OBJECT

	public:
		std::function<void(const PcPortal::Stream &, const QString &)> done;
		QString token;
		QString session_path;

		~PsrptPortalSession() override
		{
			if(!session_path.isEmpty())
			{
				// Ends the sharing; nobody waits for the answer
				QDBusMessage close = QDBusMessage::createMethodCall(QLatin1String(kPortalService), session_path,
					QStringLiteral("org.freedesktop.portal.Session"), QStringLiteral("Close"));
				bus.call(close, QDBus::NoBlock);
			}
			// Its own connection: the portal ends whatever is left of the session with it
			if(!bus_name.isEmpty())
				QDBusConnection::disconnectFromBus(bus_name);
		}

		void Begin()
		{
			// A connection of its own, told first which app this is (xdg-desktop-portal 1.19.1 and later):
			// the question names ControlTogether instead of "an unidentifiable application". It has to
			// come before anything else asked of the portal on that connection.
			static std::atomic<int> connections{0};
			bus_name = QStringLiteral("psrpt-portal-%1").arg(++connections);
			bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, bus_name);
			if(!bus.isConnected())
			{
				Finish(PcPortal::Stream(), tr("There is no session bus to ask the system for its screen sharing."));
				return;
			}
			if(PcKwin::DesktopFileReady())
			{
				QDBusMessage reg = QDBusMessage::createMethodCall(QLatin1String(kPortalService), QLatin1String(kPortalPath),
					QStringLiteral("org.freedesktop.host.portal.Registry"), QStringLiteral("Register"));
				reg << QLatin1String(PcKwin::kDesktopId) << QVariantMap();
				const QDBusMessage answer = bus.call(reg, QDBus::Block, 2000);
				if(answer.type() != QDBusMessage::ReplyMessage)
					qInfo("Screen sharing: the portal was not told this app's name (%s)", qPrintable(answer.errorMessage()));
			}
			const QVariant types = PortalProperty("AvailableSourceTypes");
			if(!types.isValid())
			{
				Finish(PcPortal::Stream(), tr("This system has no screen sharing (xdg-desktop-portal with a ScreenCast portal for your desktop)."));
				return;
			}
			source_types = types.toUInt() & 3u;
			if(!source_types)
				source_types = 1;
			cursor_modes = PortalProperty("AvailableCursorModes").toUInt();
			version = PortalProperty("version").toUInt();
			// The answers come to request objects named after this connection and a token
			sender = bus.baseService().mid(1).replace(QLatin1Char('.'), QLatin1Char('_'));
			QVariantMap options;
			options[QStringLiteral("session_handle_token")] = QStringLiteral("psrpt_session_%1").arg(Next());
			Call(QStringLiteral("CreateSession"), {}, options);
		}

	private slots:
		void OnResponse(uint response, const QVariantMap &results)
		{
			bus.disconnect(QLatin1String(kPortalService), request_path,
				QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
				this, SLOT(OnResponse(uint, QVariantMap)));
			if(response == 1)
			{
				// Cancelled: no words needed
				Finish(PcPortal::Stream(), QString());
				return;
			}
			if(response != 0)
			{
				qInfo("Screen sharing: the portal answered %u at step %d", response, step);
				Finish(PcPortal::Stream(), tr("The system's screen sharing said no."));
				return;
			}
			if(step == 1)
			{
				session_path = results.value(QStringLiteral("session_handle")).toString();
				if(session_path.isEmpty())
				{
					Finish(PcPortal::Stream(), tr("The system's screen sharing gave no session."));
					return;
				}
				QVariantMap options;
				options[QStringLiteral("types")] = source_types;
				options[QStringLiteral("multiple")] = false;
				// The mouse pointer beside the picture, drawn in here (PcCursor), where the system can: a
				// desktop that draws it in gives a new picture only when something else changes. Else
				// drawn in by the system
				if(cursor_modes & 4u)
					options[QStringLiteral("cursor_mode")] = 4u;
				else if(cursor_modes & 2u)
					options[QStringLiteral("cursor_mode")] = 2u;
				if(version >= 4)
				{
					// Shared again next time without asking, until the person says otherwise
					options[QStringLiteral("persist_mode")] = 2u;
					if(!token.isEmpty())
						options[QStringLiteral("restore_token")] = token;
				}
				Call(QStringLiteral("SelectSources"), { QVariant::fromValue(QDBusObjectPath(session_path)) }, options);
				return;
			}
			if(step == 2)
			{
				Call(QStringLiteral("Start"), { QVariant::fromValue(QDBusObjectPath(session_path)), QString() }, QVariantMap());
				return;
			}
			PcPortal::Stream stream;
			stream.token = results.value(QStringLiteral("restore_token")).toString();
			const QDBusArgument streams = results.value(QStringLiteral("streams")).value<QDBusArgument>();
			bool found = false;
			streams.beginArray();
			while(!streams.atEnd())
			{
				uint node = 0;
				QVariantMap props;
				streams.beginStructure();
				streams >> node >> props;
				streams.endStructure();
				if(found)
					continue;
				found = true;
				stream.node = node;
				stream.window = props.value(QStringLiteral("source_type")).toUInt() == 2;
				const QDBusArgument size = props.value(QStringLiteral("size")).value<QDBusArgument>();
				if(size.currentType() == QDBusArgument::StructureType)
				{
					int w = 0, h = 0;
					size.beginStructure();
					size >> w >> h;
					size.endStructure();
					stream.width = w;
					stream.height = h;
				}
			}
			streams.endArray();
			if(!found)
			{
				Finish(PcPortal::Stream(), tr("Nothing was chosen to share."));
				return;
			}
			QDBusMessage open = QDBusMessage::createMethodCall(QLatin1String(kPortalService), QLatin1String(kPortalPath),
				QLatin1String(kScreenCast), QStringLiteral("OpenPipeWireRemote"));
			open << QVariant::fromValue(QDBusObjectPath(session_path)) << QVariantMap();
			const QDBusMessage reply = bus.call(open, QDBus::Block, 5000);
			const QDBusUnixFileDescriptor fd = reply.arguments().isEmpty()
				? QDBusUnixFileDescriptor() : reply.arguments().first().value<QDBusUnixFileDescriptor>();
			if(reply.type() != QDBusMessage::ReplyMessage || !fd.isValid())
			{
				Finish(PcPortal::Stream(), tr("The system's screen sharing gave no picture: %1").arg(reply.errorMessage()));
				return;
			}
			// Our own copy: the QDBusUnixFileDescriptor closes its own
			stream.fd = fcntl(fd.fileDescriptor(), F_DUPFD_CLOEXEC, 3);
			Finish(stream, QString());
		}

	private:
		int Next() { return ++counter; }

		void Call(const QString &method, QVariantList args, QVariantMap options)
		{
			step++;
			const QString handle = QStringLiteral("psrpt_request_%1").arg(Next());
			options[QStringLiteral("handle_token")] = handle;
			request_path = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, handle);
			// Listening before asking: the answer may come at once
			bus.connect(QLatin1String(kPortalService), request_path, QStringLiteral("org.freedesktop.portal.Request"),
				QStringLiteral("Response"), this, SLOT(OnResponse(uint, QVariantMap)));
			QDBusMessage call = QDBusMessage::createMethodCall(QLatin1String(kPortalService), QLatin1String(kPortalPath),
				QLatin1String(kScreenCast), method);
			args.append(options);
			call.setArguments(args);
			auto watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
			connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, method](QDBusPendingCallWatcher *w) {
				w->deleteLater();
				if(w->isError())
					Finish(PcPortal::Stream(), tr("The system's screen sharing failed (%1: %2).").arg(method, w->error().message()));
			});
		}

		void Finish(const PcPortal::Stream &stream, const QString &error)
		{
			if(finished)
			{
				if(stream.fd >= 0)
					close(stream.fd);
				return;
			}
			finished = true;
			if(done)
			{
				// Called once and let go: what it holds (the PcPortal itself) must not keep this alive
				auto callback = std::move(done);
				done = nullptr;
				callback(stream, error);
			}
			else if(stream.fd >= 0)
				close(stream.fd);
		}

		QString bus_name;
		QDBusConnection bus{QString()};
		QString sender;
		QString request_path;
		uint source_types = 3;
		uint cursor_modes = 0;
		uint version = 0;
		int step = 0;
		int counter = 0;
		bool finished = false;
};

struct PcPortal::Private
{
	QPointer<PsrptPortalSession> session;
};

PcPortal::PcPortal() : d(std::make_unique<Private>())
{
}

PcPortal::~PcPortal()
{
	delete d->session.data();
}

// ------------------------------------------------------------------ the desktop after a mode switch

static const char kSystemd[] = "org.freedesktop.systemd1";
static const char kSystemdPath[] = "/org/freedesktop/systemd1";
static const char kSystemdManager[] = "org.freedesktop.systemd1.Manager";

/** A property of this user's systemd (or of one of its units), invalid without systemd. */
static QVariant SystemdProperty(const QString &path, const char *interface, const char *name)
{
	QDBusMessage get = QDBusMessage::createMethodCall(QLatin1String(kSystemd), path,
		QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
	get << QLatin1String(interface) << QLatin1String(name);
	const QDBusMessage reply = QDBusConnection::sessionBus().call(get, QDBus::Block, 2000);
	if(reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
		return QVariant();
	return reply.arguments().first().value<QDBusVariant>().variant();
}

/** One variable of an environment list (NAME=value), empty if it is not there. */
static QString EnvValue(const QStringList &environment, const QString &name)
{
	const QString prefix = name + QLatin1Char('=');
	for(const QString &line : environment)
	{
		if(line.startsWith(prefix))
			return line.mid(prefix.size());
	}
	return QString();
}

/** The desktop this user's systemd starts services for, as the session told it; empty without systemd. */
static QString SessionDesktop(bool *has_systemd = nullptr)
{
	const QVariant env = SystemdProperty(QLatin1String(kSystemdPath), kSystemdManager, "Environment");
	if(has_systemd)
		*has_systemd = env.isValid();
	return EnvValue(env.toStringList(), QStringLiteral("XDG_CURRENT_DESKTOP"));
}

bool PcPortal::DesktopReady(QString *why)
{
	bool has_systemd = false;
	const QString desktop = SessionDesktop(&has_systemd);
	if(!has_systemd)
		return true;
	// In Game Mode gamescope's own screen sharing is the right one; once gamescope is gone, its
	// name is still there until the desktop has told its own
	if(desktop.isEmpty() || (desktop.contains(QLatin1String("gamescope"), Qt::CaseInsensitive) && !PcLinux::GamescopeRunning()))
	{
		if(why)
			*why = desktop.isEmpty() ? QStringLiteral("no desktop told yet") : QStringLiteral("still Game Mode's (%1)").arg(desktop);
		return false;
	}
	// The desktop's session is up once its graphical-session.target is
	QDBusMessage get_unit = QDBusMessage::createMethodCall(QLatin1String(kSystemd), QLatin1String(kSystemdPath),
		QLatin1String(kSystemdManager), QStringLiteral("GetUnit"));
	get_unit << QStringLiteral("graphical-session.target");
	const QDBusMessage unit = QDBusConnection::sessionBus().call(get_unit, QDBus::Block, 2000);
	if(unit.type() != QDBusMessage::ReplyMessage || unit.arguments().isEmpty())
	{
		if(why)
			*why = QStringLiteral("its graphical session has not started");
		return false;
	}
	const QString path = unit.arguments().first().value<QDBusObjectPath>().path();
	const QString state = SystemdProperty(path, "org.freedesktop.systemd1.Unit", "ActiveState").toString();
	if(state != QLatin1String("active"))
	{
		if(why)
			*why = QStringLiteral("its graphical session is %1").arg(state.isEmpty() ? QStringLiteral("not there") : state);
		return false;
	}
	return true;
}

bool PcPortal::RestartIfStale(QString *what)
{
	bool has_systemd = false;
	const QString desktop = SessionDesktop(&has_systemd);
	if(!has_systemd || desktop.isEmpty())
		return false;
	// Who answers for the portal now; asking this does not start it
	QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
	if(!bus)
		return false;
	const QDBusReply<uint> pid = bus->servicePid(QLatin1String(kPortalService));
	if(!pid.isValid() || pid.value() == 0)
		return false;
	QFile environ(QStringLiteral("/proc/%1/environ").arg(pid.value()));
	if(!environ.open(QIODevice::ReadOnly))
		return false;
	QStringList lines;
	for(const QByteArray &line : environ.readAll().split('\0'))
		lines.append(QString::fromLocal8Bit(line));
	const QString its = EnvValue(lines, QStringLiteral("XDG_CURRENT_DESKTOP"));
	if(its == desktop)
		return false;
	QDBusMessage restart = QDBusMessage::createMethodCall(QLatin1String(kSystemd), QLatin1String(kSystemdPath),
		QLatin1String(kSystemdManager), QStringLiteral("RestartUnit"));
	restart << QStringLiteral("xdg-desktop-portal.service") << QStringLiteral("replace");
	const QDBusMessage reply = QDBusConnection::sessionBus().call(restart, QDBus::Block, 3000);
	if(reply.type() != QDBusMessage::ReplyMessage)
		return false;
	if(what)
		*what = QStringLiteral("the system's screen sharing ran with %1's settings in %2: restarted it")
			.arg(its.isEmpty() ? QStringLiteral("no desktop") : its, desktop);
	return true;
}

void PcPortal::Open(const QString &token, std::function<void(const Stream &stream, const QString &error)> done)
{
	delete d->session.data();
	auto session = new PsrptPortalSession;
	d->session = session;
	session->token = token;
	session->done = [done](const Stream &stream, const QString &error) {
		// Never from inside the D-Bus answer: whoever waits may delete this
		QMetaObject::invokeMethod(qApp, [done, stream, error]() { done(stream, error); }, Qt::QueuedConnection);
	};
	session->Begin();
}

// ------------------------------------------------------------------ what can be shared

QString PcLinux::SoundUnsupported()
{
	return Pw().ok ? QString() : QCoreApplication::translate("PcSource", "Sharing a program's sound needs PipeWire, which this system does not have.");
}

QString PcLinux::Unsupported()
{
	const PwApi &pw = Pw();
	if(!pw.ok)
		return QCoreApplication::translate("PcSource", "Sharing a game on this computer needs PipeWire, which this system does not have.");
	// Asked once: the answer does not change while the app runs
	static int portal = -1;
	if(portal < 0)
	{
		// Asked only where it shares a desktop, once that is up: asked while Game Mode closes it
		// would start with Game Mode's settings (PcPortal::DesktopReady)
		if(GamescopeRunning() || !PcPortal::DesktopReady())
			return QString();
		portal = PortalProperty("AvailableSourceTypes").isValid() ? 1 : 0;
	}
	// Steam Deck's Game Mode has no screen sharing of the system, but gamescope's own picture; KDE
	// Plasma and GNOME share their own without the system's (PcKwin, PcMutter)
	if(!portal && !GamescopeRunning() && !PcKwin::List().refused.isEmpty() && PcMutter::Targets().isEmpty())
		return QCoreApplication::translate("PcSource", "Sharing a game on this computer needs the system's screen sharing (xdg-desktop-portal with the portal of your desktop, e.g. xdg-desktop-portal-gnome, -kde or -wlr).");
	return QString();
}

bool PcLinux::GamescopeRunning()
{
	// Steam Deck's Game Mode (and SteamOS on other computers): gamescope draws the screen and
	// offers its picture on PipeWire, as Steam's own recording uses it
	const QStringList pids = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
	const uid_t me = getuid();
	for(const QString &pid : pids)
	{
		bool number = false;
		pid.toInt(&number);
		if(!number)
			continue;
		QFile comm(QStringLiteral("/proc/%1/comm").arg(pid));
		if(!comm.open(QIODevice::ReadOnly))
			continue;
		const QByteArray name = comm.readAll().trimmed();
		if(name != "gamescope" && name != "gamescope-wl")
			continue;
		// This user's: another user's PipeWire is out of reach
		QFileInfo info(QStringLiteral("/proc/%1").arg(pid));
		if(info.ownerId() == me)
			return true;
	}
	return false;
}

QList<PcSource::Target> PcLinux::Targets()
{
	QList<PcSource::Target> list;
	if(GamescopeRunning())
	{
		// Steam's Game Mode: one screen and no windows, gamescope's picture
		PcSource::Target g;
		g.kind = QStringLiteral("node");
		g.handle = 0;
		g.title = QCoreApplication::translate("PcSource", "The game screen (Game Mode)");
		g.token = QStringLiteral("gamescope");
		list.append(g);
		return list;
	}
	// KDE Plasma: its screens (the main one first) and windows, shared without a question on the
	// screen (PcKwin); the choice is made here, in the app
	const PcKwin::Listing kwin = PcKwin::List();
	if(kwin.refused.isEmpty())
	{
		list.append(PcKwin::TargetsOf(kwin, static_cast<quint32>(getpid())));
		if(!list.isEmpty())
			return list;
	}
	else if(kwin.refused != QLatin1String("no-wayland") && kwin.refused != QLatin1String("no-screencast"))
		qInfo("KDE's screen sharing is not there for this app (%s): the system's screen sharing asks instead", qPrintable(kwin.refused));
	// GNOME: its screens, the primary one first, also without a question (PcMutter)
	list.append(PcMutter::Targets());
	if(!list.isEmpty())
		return list;
	// Elsewhere the system shows its own list when sharing starts
	PcSource::Target t;
	t.kind = QStringLiteral("portal");
	t.handle = 0;
	t.title = QCoreApplication::translate("PcSource", "A window or a screen");
	list.append(t);
	return list;
}

// ------------------------------------------------------------------ which game

namespace {

struct Process
{
	int pid = 0;
	int ppid = 0;
	quint64 started = 0;
	/** The program: for Wine's programs the Windows program it runs. */
	QString program;
	/** The program's file name, lower case, without .exe. */
	QString binary;
	QString steam_app;
	QString steam_root;
	bool game = false;
};

QByteArray ReadSmall(const QString &path, qint64 max = 64 * 1024)
{
	QFile f(path);
	if(!f.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
		return QByteArray();
	return f.read(max);
}

/** A Wine program's Windows path as a path here where it can be told ("Z:\\home\\..." is "/home/..."). */
QString FromWine(QString path, const QString &prefix)
{
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	if(path.size() > 2 && path.at(1) == QLatin1Char(':'))
	{
		const QChar drive = path.at(0).toLower();
		if(drive == QLatin1Char('z'))
			return path.mid(2);
		if(drive == QLatin1Char('c') && !prefix.isEmpty())
			return prefix + QStringLiteral("/drive_c") + path.mid(2);
	}
	return path;
}

std::vector<Process> Processes()
{
	std::vector<Process> list;
	const uint me = getuid();
	const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
	for(const QString &entry : entries)
	{
		bool number = false;
		const int pid = entry.toInt(&number);
		if(!number || pid == getpid())
			continue;
		const QString dir = QStringLiteral("/proc/") + entry;
		if(QFileInfo(dir).ownerId() != me)
			continue;
		Process p;
		p.pid = pid;
		// stat: "pid (name) state ppid ... starttime" (22nd field); the name may hold spaces and brackets
		const QByteArray stat = ReadSmall(dir + QStringLiteral("/stat"), 4096);
		const int end = stat.lastIndexOf(')');
		if(end < 0)
			continue;
		const QList<QByteArray> fields = stat.mid(end + 2).split(' ');
		if(fields.size() > 19)
		{
			p.ppid = fields.at(1).toInt();
			p.started = fields.at(19).toULongLong();
		}
		const QByteArray cmdline = ReadSmall(dir + QStringLiteral("/cmdline"), 8192);
		const QString first = QString::fromUtf8(cmdline.left(cmdline.indexOf('\0')));
		const QString exe = QFileInfo(dir + QStringLiteral("/exe")).symLinkTarget();
		QString prefix;
		const QList<QByteArray> environ = ReadSmall(dir + QStringLiteral("/environ"), 256 * 1024).split('\0');
		for(const QByteArray &var : environ)
		{
			if(var.startsWith("SteamAppId="))
				p.steam_app = QString::fromUtf8(var.mid(11));
			else if(var.startsWith("SteamGameId=") && p.steam_app.isEmpty())
				p.steam_app = QString::fromUtf8(var.mid(12));
			else if(var.startsWith("STEAM_COMPAT_CLIENT_INSTALL_PATH="))
				p.steam_root = QString::fromUtf8(var.mid(33));
			else if(var.startsWith("WINEPREFIX="))
				prefix = QString::fromUtf8(var.mid(11));
		}
		if(p.steam_app == QLatin1String("0"))
			p.steam_app.clear();
		// Wine's programs (Proton too) run as wine-preloader with the Windows program first
		const QString exe_name = QFileInfo(exe).fileName().toLower();
		if(exe_name.startsWith(QLatin1String("wine")) && first.contains(QLatin1Char('\\')))
			p.program = FromWine(first, prefix);
		else if(first.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive))
			p.program = FromWine(first, prefix);
		else
			p.program = exe.isEmpty() ? first : exe;
		p.binary = p.program.section(QLatin1Char('/'), -1).toLower();
		if(p.binary.endsWith(QLatin1String(".exe")))
			p.binary.chop(4);
		p.game = PcSource::LooksLikeGame(p.program);
		list.push_back(p);
	}
	return list;
}

QString SteamRoot(const Process &p)
{
	if(!p.steam_root.isEmpty())
		return p.steam_root;
	for(const QString &candidate : { QDir::homePath() + QStringLiteral("/.local/share/Steam"),
			QDir::homePath() + QStringLiteral("/.steam/steam"),
			QDir::homePath() + QStringLiteral("/.var/app/com.valvesoftware.Steam/.local/share/Steam") })
	{
		if(QFileInfo::exists(candidate + QStringLiteral("/steamapps")))
			return candidate;
	}
	return QString();
}

/** The game started last, and every process that is part of it (for its sound). */
struct FoundGame
{
	PcSource::Game game;
	QSet<int> pids;
	QString binary;
};

FoundGame FindGame()
{
	FoundGame found;
	const std::vector<Process> all = Processes();
	const Process *newest = nullptr;
	for(const Process &p : all)
	{
		if(p.game && (!newest || p.started >= newest->started))
			newest = &p;
	}
	if(!newest)
		return found;
	found.game.path = newest->program;
	found.binary = newest->binary;
	if(!newest->steam_app.isEmpty())
		found.game.title = PcSource::SteamNameById(SteamRoot(*newest), newest->steam_app);
	if(found.game.title.isEmpty())
	{
		const QString steam = PcSource::SteamName(newest->program);
		found.game.title = !steam.isEmpty() ? steam : QFileInfo(newest->program).completeBaseName();
	}
	// Steam marks a game's processes; otherwise the game and what it started
	found.pids.insert(newest->pid);
	if(!newest->steam_app.isEmpty())
	{
		for(const Process &p : all)
		{
			if(p.steam_app == newest->steam_app)
				found.pids.insert(p.pid);
		}
	}
	for(bool more = true; more;)
	{
		more = false;
		for(const Process &p : all)
		{
			if(!found.pids.contains(p.pid) && found.pids.contains(p.ppid))
			{
				found.pids.insert(p.pid);
				more = true;
			}
		}
	}
	return found;
}

} // namespace

PcSource::Game PcLinux::DetectGame(const PcSource::Target &target)
{
	(void)target;
	// Which window the system shared is not told: the game started last, as on a screen
	return FindGame().game;
}

// ------------------------------------------------------------------ the picture

namespace {

/** Where red, green and blue sit in a pixel of a PipeWire format; false for formats not asked for. */
bool FromSpa(uint32_t format, PcScaler::Layout *layout)
{
	switch(format)
	{
		case SPA_VIDEO_FORMAT_BGRx:
		case SPA_VIDEO_FORMAT_BGRA: *layout = { 2, 1, 0 }; return true;
		case SPA_VIDEO_FORMAT_RGBx:
		case SPA_VIDEO_FORMAT_RGBA: *layout = { 0, 1, 2 }; return true;
		case SPA_VIDEO_FORMAT_xRGB: *layout = { 1, 2, 3 }; return true;
		case SPA_VIDEO_FORMAT_xBGR: *layout = { 3, 2, 1 }; return true;
		default: return false;
	}
}

class PwVideo : public PcFrameSource
{
	public:
		~PwVideo() override
		{
			const PwApi &pw = Pw();
			if(registry)
			{
				connection.Lock();
				pw.proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
				registry = nullptr;
				connection.Unlock();
			}
			if(stream)
			{
				connection.Lock();
				pw.stream_disconnect(stream);
				pw.stream_destroy(stream);
				stream = nullptr;
				connection.Unlock();
			}
			connection.Close();
			if(latest)
				av_frame_free(&latest);
			if(clean)
				av_frame_free(&clean);
		}

		bool Open(const PcCapture::Config &config, AVPixelFormat out, std::string *error)
		{
			width = config.width;
			height = config.height;
			fps = config.fps;
			format_out = out;
			if(out != AV_PIX_FMT_NV12 && out != AV_PIX_FMT_YUV420P)
			{
				*error = "the picture is made NV12 or YUV420P";
				return false;
			}
			// Steam Deck's Game Mode: gamescope's own stream, on this user's PipeWire, needs no
			// question of the system's screen sharing
			const bool node = config.target.kind == QLatin1String("node");
			// GNOME: one of Mutter's streams (PcMutter); KDE Plasma: one of KWin's (PcKwin). Both on this
			// user's PipeWire too, without a question on the screen
			const bool mutter = config.portal_fd < 0 && config.target.kind == QLatin1String("screen")
				&& config.target.token.startsWith(QLatin1String(PcMutter::kTokenPrefix));
			const bool kwin = config.portal_fd < 0 && !mutter && (config.target.kind == QLatin1String("screen")
				|| config.target.kind == QLatin1String("window") || config.target.kind == QLatin1String("virtual"));
			uint32_t stream_node = config.portal_node;
			if(mutter)
			{
				mutter_stream = std::make_unique<PcMutter::Stream>();
				if(!mutter_stream->Start(config.target, error))
					return false;
				stream_node = mutter_stream->Node();
			}
			else if(kwin)
			{
				kwin_stream = std::make_unique<PcKwin::Stream>();
				if(!kwin_stream->Start(config.target, config.width, config.height, error))
					return false;
				stream_node = kwin_stream->Node();
			}
			else if(config.portal_fd < 0 && !node)
			{
				*error = "the system's screen sharing gave no stream";
				return false;
			}
			// A copy each time: the encoders are tried one after the other
			const int fd = node || kwin || mutter ? -1 : fcntl(config.portal_fd, F_DUPFD_CLOEXEC, 3);
			if(!connection.Open("psrpt-picture", fd, error))
				return false;
			const PwApi &pw = Pw();
			connection.Lock();
			{
				spa_zero(core_events);
				core_events.version = PW_VERSION_CORE_EVENTS;
				core_events.error = &PwVideo::OnCoreError;
				pw_core_add_listener(connection.core, &core_listener, &core_events, this);
			}
			const QByteArray node_name = (config.target.token.isEmpty() ? QStringLiteral("gamescope") : config.target.token).toUtf8();
			// When gamescope goes (Game Mode closed, the switch to Desktop Mode), PipeWire leaves the
			// stream waiting for a node of that name to come back, and the last picture stood still
			// for as long as the session lasted, holding on while the system changed modes. The
			// desktop's screen sharing the same: its node went with the desktop, and the stream took
			// the next node of that number, Game Mode's. The node disappearing from the registry
			// ends the sharing at once: gamescope's by its name, the screen sharing's by its number.
			{
				if(node)
					target_name = node_name.toStdString();
				else
					target_id = stream_node;
				registry = pw_core_get_registry(connection.core, PW_VERSION_REGISTRY, 0);
				if(registry)
				{
					spa_zero(registry_events);
					registry_events.version = PW_VERSION_REGISTRY_EVENTS;
					registry_events.global = &PwVideo::OnGlobal;
					registry_events.global_remove = &PwVideo::OnGlobalRemove;
					pw_registry_add_listener(registry, &registry_listener, &registry_events, this);
				}
			}
			stream = pw.stream_new(connection.core, "ControlTogether", node
				? pw.properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen",
					PW_KEY_TARGET_OBJECT, node_name.constData(), nullptr)
				: pw.properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr));
			if(!stream)
			{
				connection.Unlock();
				*error = "PipeWire gave no stream";
				return false;
			}
			spa_zero(stream_events);
			stream_events.version = PW_VERSION_STREAM_EVENTS;
			stream_events.state_changed = &PwVideo::OnState;
			stream_events.param_changed = &PwVideo::OnParam;
			stream_events.process = &PwVideo::OnProcess;
			pw.stream_add_listener(stream, &stream_listener, &stream_events, this);

			// Pictures in memory, in any of the usual RGB layouts, as large as they are
			uint8_t buffer[1024];
			spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
			spa_rectangle size_def = { 1920, 1080 }, size_min = { 1, 1 }, size_max = { 16384, 16384 };
			spa_fraction rate_zero = { 0, 1 }, rate_def = { static_cast<uint32_t>(fps), 1 }, rate_min = { 1, 1 },
				rate_max = { static_cast<uint32_t>(fps), 1 };
			spa_pod_frame f;
			spa_pod_builder_push_object(&b, &f, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
			spa_pod_builder_add(&b, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), 0);
			spa_pod_builder_add(&b, SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), 0);
			spa_pod_builder_add(&b, SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(7, SPA_VIDEO_FORMAT_BGRx,
				SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA,
				SPA_VIDEO_FORMAT_xRGB, SPA_VIDEO_FORMAT_xBGR), 0);
			spa_pod_builder_add(&b, SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&size_def, &size_min, &size_max), 0);
			spa_pod_builder_add(&b, SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&rate_zero), 0);
			spa_pod_builder_add(&b, SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&rate_def, &rate_min, &rate_max), 0);
			const spa_pod *params[1] = { static_cast<const spa_pod *>(spa_pod_builder_pop(&b, &f)) };
			const int err = pw.stream_connect(stream, PW_DIRECTION_INPUT, node ? PW_ID_ANY : stream_node,
				static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, 1);
			connection.Unlock();
			if(err < 0)
			{
				*error = std::string("the screen sharing's stream could not be connected: ") + strerror(-err);
				return false;
			}
			return true;
		}

		AVFrame *Next(bool *ended_out, std::string *error) override
		{
			std::unique_lock<std::mutex> lock(mutex);
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
			for(;;)
			{
				if(latest)
				{
					AVFrame *f = latest;
					latest = nullptr;
					return f;
				}
				if(ended)
				{
					*ended_out = true;
					*error = why;
					return nullptr;
				}
				const auto now = std::chrono::steady_clock::now();
				if(now >= deadline)
					return nullptr;
				// A new picture or pointer that came too soon after the last one goes out once it is time
				if(dirty && clean)
				{
					const auto due = last_publish + Interval();
					if(now >= due)
					{
						Compose(now);
						continue;
					}
					changed.wait_until(lock, std::min(due, deadline));
				}
				else
					changed.wait_until(lock, deadline);
			}
		}

	private:
		static void OnGlobal(void *data, uint32_t id, uint32_t permissions, const char *type, uint32_t version, const spa_dict *props)
		{
			(void)permissions;
			(void)version;
			auto self = static_cast<PwVideo *>(data);
			if(!props || strcmp(type, PW_TYPE_INTERFACE_Node) != 0)
				return;
			// gamescope's node, by its name (the screen sharing's number is known from the start)
			const char *name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
			if(!self->target_name.empty() && name && self->target_name == name)
				self->target_id = id;
		}

		static void OnGlobalRemove(void *data, uint32_t id)
		{
			auto self = static_cast<PwVideo *>(data);
			if(self->target_id != SPA_ID_INVALID && id == self->target_id)
			{
				self->target_id = SPA_ID_INVALID;
				self->End(self->target_name.empty() ? "the system stopped the screen sharing" : "Game Mode was closed");
			}
		}

		static void OnCoreError(void *data, uint32_t id, int seq, int res, const char *message)
		{
			(void)seq;
			(void)res;
			auto self = static_cast<PwVideo *>(data);
			if(id == PW_ID_CORE)
				self->End(std::string("the system stopped the screen sharing") + (message ? std::string(" (") + message + ")" : ""));
		}

		static void OnState(void *data, pw_stream_state old, pw_stream_state state, const char *error)
		{
			auto self = static_cast<PwVideo *>(data);
			if(state == PW_STREAM_STATE_ERROR)
				self->End(std::string("the screen sharing failed") + (error ? std::string(": ") + error : ""));
			else if(state == PW_STREAM_STATE_UNCONNECTED && old != PW_STREAM_STATE_UNCONNECTED && old != PW_STREAM_STATE_CONNECTING)
				self->End("the system stopped the screen sharing");
		}

		static void OnParam(void *data, uint32_t id, const spa_pod *param)
		{
			auto self = static_cast<PwVideo *>(data);
			if(id != SPA_PARAM_Format || !param)
				return;
			uint32_t media_type = 0, media_subtype = 0;
			if(spa_format_parse(param, &media_type, &media_subtype) < 0 || media_type != SPA_MEDIA_TYPE_video
				|| media_subtype != SPA_MEDIA_SUBTYPE_raw)
				return;
			spa_video_info_raw info;
			spa_zero(info);
			if(spa_format_video_raw_parse(param, &info) < 0)
				return;
			self->format_known = FromSpa(info.format, &self->layout);
			self->in_width = static_cast<int>(info.size.width);
			self->in_height = static_cast<int>(info.size.height);
			// Buffers in memory, where a window's picture lies in them, and the mouse pointer beside the
			// picture (KDE and GNOME send it so when asked for it: PcCursor). Both sides have to name a
			// kind of metadata for it to come: the pointer's in any size its picture may have
			uint8_t buffer[1024];
			spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
			const spa_pod *params[3];
			params[0] = static_cast<const spa_pod *>(spa_pod_builder_add_object(&b,
				SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
				SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(8, 2, 16),
				SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd))));
			params[1] = static_cast<const spa_pod *>(spa_pod_builder_add_object(&b,
				SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
				SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoCrop),
				SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_region))));
			params[2] = static_cast<const spa_pod *>(spa_pod_builder_add_object(&b,
				SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta,
				SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Cursor),
				SPA_PARAM_META_size, SPA_POD_CHOICE_RANGE_Int(CursorMetaSize(64, 64), CursorMetaSize(1, 1), CursorMetaSize(1024, 1024))));
			Pw().stream_update_params(self->stream, params, 3);
		}

		static int CursorMetaSize(int w, int h)
		{
			return static_cast<int>(sizeof(spa_meta_cursor) + sizeof(spa_meta_bitmap)) + w * h * 4;
		}

		static void OnProcess(void *data)
		{
			auto self = static_cast<PwVideo *>(data);
			const PwApi &pw = Pw();
			// Only the newest picture counts; the pointer as the last buffer says (a buffer with only the
			// pointer comes whenever it moves while nothing else changes)
			pw_buffer *newest = nullptr;
			bool pointer_moved = false;
			while(pw_buffer *b = pw.stream_dequeue_buffer(self->stream))
			{
				pointer_moved = self->ReadCursor(b->buffer) || pointer_moved;
				if(!HasPicture(b->buffer))
				{
					pw.stream_queue_buffer(self->stream, b);
					continue;
				}
				if(newest)
					pw.stream_queue_buffer(self->stream, newest);
				newest = b;
			}
			if(newest)
			{
				self->Take(newest->buffer);
				pw.stream_queue_buffer(self->stream, newest);
			}
			else if(pointer_moved)
				self->PointerMoved();
		}

		/** Whether a buffer has a picture in it, not only the pointer's place. */
		static bool HasPicture(const spa_buffer *buf)
		{
			if(!buf || buf->n_datas < 1)
				return false;
			const spa_data &d = buf->datas[0];
			// "Corrupted": do not look at it (KWin's and Mutter's buffers with only the pointer)
			return d.data && d.chunk && d.chunk->size != 0 && !(d.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED);
		}

		/** The pointer as a buffer says it (beside the picture: PcCursor); true if it changed. */
		bool ReadCursor(spa_buffer *buf)
		{
			const spa_meta *meta = buf ? spa_buffer_find_meta(buf, SPA_META_Cursor) : nullptr;
			if(!meta || !meta->data || meta->size < sizeof(spa_meta_cursor))
				return false;
			const auto *mc = static_cast<const spa_meta_cursor *>(meta->data);
			std::lock_guard<std::mutex> lock(mutex);
			if(mc->id == 0)
			{
				// Not over this picture (or hidden)
				if(!cursor.visible)
					return false;
				cursor.visible = false;
				dirty = true;
				return true;
			}
			bool moved = !cursor.visible || cursor.x != mc->position.x || cursor.y != mc->position.y
				|| cursor.hot_x != mc->hotspot.x || cursor.hot_y != mc->hotspot.y;
			cursor.visible = true;
			cursor.x = mc->position.x;
			cursor.y = mc->position.y;
			cursor.hot_x = mc->hotspot.x;
			cursor.hot_y = mc->hotspot.y;
			// Its picture only when it changed; else the one before stays
			if(mc->bitmap_offset >= sizeof(spa_meta_cursor) && mc->bitmap_offset + sizeof(spa_meta_bitmap) <= meta->size)
			{
				const auto *mb = reinterpret_cast<const spa_meta_bitmap *>(static_cast<const uint8_t *>(meta->data) + mc->bitmap_offset);
				const int w = static_cast<int>(mb->size.width), h = static_cast<int>(mb->size.height);
				const size_t end = static_cast<size_t>(mc->bitmap_offset) + mb->offset + (h > 0 ? static_cast<size_t>(h - 1) * mb->stride : 0)
					+ static_cast<size_t>(w) * 4;
				PcCursor::Layout layout = PcCursor::Layout::RGBA;
				bool known = true;
				switch(mb->format)
				{
					case SPA_VIDEO_FORMAT_RGBA: layout = PcCursor::Layout::RGBA; break;
					case SPA_VIDEO_FORMAT_BGRA: layout = PcCursor::Layout::BGRA; break;
					case SPA_VIDEO_FORMAT_ARGB: layout = PcCursor::Layout::ARGB; break;
					case SPA_VIDEO_FORMAT_ABGR: layout = PcCursor::Layout::ABGR; break;
					default: known = false; break;
				}
				if(known && w > 0 && h > 0 && mb->stride > 0 && end <= meta->size)
				{
					const uint8_t *pixels = reinterpret_cast<const uint8_t *>(mb) + mb->offset;
					PcCursor::Bitmap bitmap;
					if(PcCursor::ToRgba(pixels, w, h, mb->stride, layout, &bitmap))
					{
						cursor.bitmap = std::move(bitmap);
						moved = true;
					}
				}
			}
			if(moved)
				dirty = true;
			return moved;
		}

		/** At most the frame rate the guests get (a little early is fine: the encoder takes the newest). */
		std::chrono::microseconds Interval() const
		{
			return std::chrono::microseconds(800000 / std::max(1, fps));
		}

		/** Only the pointer moved: the last picture with the pointer in its new place, once it is time. */
		void PointerMoved()
		{
			const auto now = std::chrono::steady_clock::now();
			{
				std::lock_guard<std::mutex> lock(mutex);
				if(!clean || !dirty || now < last_publish + Interval())
					return; // Next() sends it when it is time
				Compose(now);
			}
			changed.notify_one();
		}

		/** The newest picture with the pointer drawn in, for Next(); with the mutex held. */
		void Compose(std::chrono::steady_clock::time_point now)
		{
			AVFrame *f = nullptr;
			if(cursor.visible && !cursor.bitmap.Empty())
			{
				f = av_frame_alloc();
				if(!f)
					return;
				f->format = clean->format;
				f->width = clean->width;
				f->height = clean->height;
				if(av_frame_get_buffer(f, 0) < 0 || av_frame_copy(f, clean) < 0)
				{
					av_frame_free(&f);
					return;
				}
				PcCursor::Draw(f, cursor, place);
			}
			else
				f = av_frame_clone(clean); // the same picture, shared: nobody draws in it
			if(!f)
				return;
			if(latest)
				av_frame_free(&latest);
			latest = f;
			dirty = false;
			last_publish = now;
		}

		void Take(spa_buffer *buf)
		{
			if(!buf || buf->n_datas < 1 || !format_known || !HasPicture(buf))
				return;
			const spa_data &d = buf->datas[0];
			// At most the frame rate the guests get: a screen faster than that is not converted each time
			const auto now = std::chrono::steady_clock::now();
			if(have_last && now - last_frame < Interval())
			{
				PointerMoved();
				return;
			}
			int x = 0, y = 0, w = in_width, h = in_height;
			if(auto crop = static_cast<spa_meta_region *>(spa_buffer_find_meta_data(buf, SPA_META_VideoCrop, sizeof(spa_meta_region))))
			{
				if(crop->region.size.width > 0 && crop->region.size.height > 0)
				{
					x = std::clamp(crop->region.position.x, 0, std::max(0, in_width - 1));
					y = std::clamp(crop->region.position.y, 0, std::max(0, in_height - 1));
					w = std::min(static_cast<int>(crop->region.size.width), in_width - x);
					h = std::min(static_cast<int>(crop->region.size.height), in_height - y);
				}
			}
			if(w < 2 || h < 2)
				return;
			const int stride = d.chunk->stride > 0 ? d.chunk->stride : in_width * 4;
			const uint8_t *pixels = static_cast<const uint8_t *>(d.data) + d.chunk->offset;
			const size_t needed = d.chunk->offset + static_cast<size_t>(y + h - 1) * stride + static_cast<size_t>(x + w) * 4;
			if(needed > d.maxsize)
				return;
			PcCursor::Placement placed;
			AVFrame *f = Convert(pixels + static_cast<size_t>(y) * stride + static_cast<size_t>(x) * 4, stride, w, h, &placed);
			if(!f)
				return;
			placed.src_x = x;
			placed.src_y = y;
			have_last = true;
			last_frame = now;
			{
				// The picture without the pointer, kept for when only the pointer moves; out at once, or
				// by Next() when it is time
				std::lock_guard<std::mutex> lock(mutex);
				if(clean)
					av_frame_free(&clean);
				clean = f;
				place = placed;
				dirty = true;
				if(now >= last_publish + Interval())
					Compose(now);
			}
			changed.notify_one();
		}

		/** Into the picture size, keeping the shape: black bars where it does not fill it. */
		AVFrame *Convert(const uint8_t *pixels, int stride, int w, int h, PcCursor::Placement *placed)
		{
			const double fit = std::min(static_cast<double>(width) / w, static_cast<double>(height) / h);
			const int fw = std::clamp(static_cast<int>(w * fit) & ~1, 2, width);
			const int fh = std::clamp(static_cast<int>(h * fit) & ~1, 2, height);
			const int ox = ((width - fw) / 2) & ~1;
			const int oy = ((height - fh) / 2) & ~1;
			placed->src_w = w;
			placed->src_h = h;
			placed->dst_x = ox;
			placed->dst_y = oy;
			placed->dst_w = fw;
			placed->dst_h = fh;
			AVFrame *f = av_frame_alloc();
			f->format = format_out;
			f->width = width;
			f->height = height;
			if(av_frame_get_buffer(f, 0) < 0)
			{
				av_frame_free(&f);
				return nullptr;
			}
			const bool planar = format_out == AV_PIX_FMT_YUV420P;
			if(fw != width || fh != height)
			{
				for(int row = 0; row < height; row++)
					memset(f->data[0] + row * f->linesize[0], 16, static_cast<size_t>(width));
				for(int row = 0; row < height / 2; row++)
				{
					memset(f->data[1] + row * f->linesize[1], 128, static_cast<size_t>(planar ? width / 2 : width));
					if(planar)
						memset(f->data[2] + row * f->linesize[2], 128, static_cast<size_t>(width / 2));
				}
			}
			// The screen's full-range RGB into BT.709 video range, as the encoder says it is
			scaler.Convert(pixels, stride, w, h, layout,
				f->data[0] + oy * f->linesize[0] + ox, f->linesize[0],
				f->data[1] + (oy / 2) * f->linesize[1] + (planar ? ox / 2 : ox), f->linesize[1],
				planar ? f->data[2] + (oy / 2) * f->linesize[2] + ox / 2 : nullptr, planar ? f->linesize[2] : 0,
				fw, fh);
			return f;
		}

		void End(const std::string &reason)
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				if(ended)
					return;
				ended = true;
				why = reason;
			}
			changed.notify_all();
		}

		// KWin's or Mutter's stream, for as long as this picture: declared first, so that they end last
		std::unique_ptr<PcKwin::Stream> kwin_stream;
		std::unique_ptr<PcMutter::Stream> mutter_stream;
		PwConnection connection;
		pw_stream *stream = nullptr;
		spa_hook stream_listener = {};
		pw_stream_events stream_events = {};
		spa_hook core_listener = {};
		pw_core_events core_events = {};
		// A node's stream (gamescope's): its node in the registry, to notice it going
		pw_registry *registry = nullptr;
		spa_hook registry_listener = {};
		pw_registry_events registry_events = {};
		std::string target_name;
		uint32_t target_id = SPA_ID_INVALID;

		int width = 1920, height = 1080, fps = 60;
		AVPixelFormat format_out = AV_PIX_FMT_NV12;
		bool format_known = false;
		PcScaler::Layout layout;
		int in_width = 0, in_height = 0;
		PcScaler scaler;

		// When a picture was last converted (PipeWire's thread only)
		bool have_last = false;
		std::chrono::steady_clock::time_point last_frame;

		std::mutex mutex;
		std::condition_variable changed;
		AVFrame *latest = nullptr;
		bool ended = false;
		std::string why;
		// With the mutex: the newest picture without the pointer and where the picture lies in it, the
		// pointer, whether either changed since the last picture handed out, and when that was
		AVFrame *clean = nullptr;
		PcCursor::Placement place;
		PcCursor::State cursor;
		bool dirty = false;
		std::chrono::steady_clock::time_point last_publish;
};

} // namespace

std::unique_ptr<PcFrameSource> PcLinux::OpenVideo(const PcCapture::Config &config, AVPixelFormat format, std::string *error)
{
	auto video = std::make_unique<PwVideo>();
	if(!video->Open(config, format, error))
		return nullptr;
	return video;
}

// ------------------------------------------------------------------ the sound

namespace {

/** Programs whose sound never goes to the guests: voice chats (they would hear themselves). */
const char *const kVoiceChats[] = {
	"discord", "vesktop", "webcord", "armcord", "teamspeak", "ts3client", "mumble", "skype", "zoom", "telegram",
	"signal", "element", "slack", "teams", "whatsapp", "jitsi", "guilded", "revolt",
	// What browsers and Electron apps call their calls' sound
	"webrtc voiceengine",
};

class PwSound : public PcSoundSource
{
	public:
		~PwSound() override
		{
			watching = false;
			if(watcher.joinable())
				watcher.join();
			const PwApi &pw = Pw();
			if(connection.loop)
			{
				connection.Lock();
				for(auto &link : links)
					pw.proxy_destroy(link.second);
				links.clear();
				for(auto &node : nodes)
				{
					if(node.second.proxy)
						pw.proxy_destroy(node.second.proxy);
				}
				nodes.clear();
				if(registry)
					pw.proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
				registry = nullptr;
				if(stream)
				{
					pw.stream_disconnect(stream);
					pw.stream_destroy(stream);
					stream = nullptr;
				}
				connection.Unlock();
			}
			connection.Close();
		}

		/**
		 * Only this program's sound (the room's music, PcProgramSound): its process, or a stream
		 * of the same program file. Without, the game's, else everybody's but this app's.
		 */
		void SetProgram(int pid, const QString &binary)
		{
			fixed = true;
			fixed_pid = pid;
			fixed_binary = binary;
		}

		bool Open(PcSamples out, PcSoundInfo *info, std::string *error)
		{
			samples = std::move(out);
			if(!connection.Open(fixed ? "psrpt-music" : "psrpt-sound", -1, error))
				return false;
			const PwApi &pw = Pw();
			Refresh();
			connection.Lock();
			// Not linked by the system: this app links what is to be heard. Music and a game's sound
			// may be taken at the same time: each has a node of its own.
			stream = pw.stream_new(connection.core, fixed ? "ControlTogether music" : "ControlTogether game sound",
				pw.properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, fixed ? "Music" : "Game",
					PW_KEY_NODE_NAME, fixed ? "psremoteplaytogether.music" : "psremoteplaytogether.game-sound", PW_KEY_NODE_AUTOCONNECT, "false",
					nullptr));
			if(!stream)
			{
				connection.Unlock();
				*error = "PipeWire gave no stream";
				return false;
			}
			spa_zero(stream_events);
			stream_events.version = PW_VERSION_STREAM_EVENTS;
			stream_events.state_changed = &PwSound::OnState;
			stream_events.process = &PwSound::OnProcess;
			pw.stream_add_listener(stream, &stream_listener, &stream_events, this);
			uint8_t buffer[512];
			spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
			spa_audio_info_raw raw;
			spa_zero(raw);
			raw.format = SPA_AUDIO_FORMAT_S16;
			raw.rate = PcCapture::kAudioRate;
			raw.channels = PcCapture::kAudioChannels;
			raw.position[0] = SPA_AUDIO_CHANNEL_FL;
			raw.position[1] = SPA_AUDIO_CHANNEL_FR;
			const spa_pod *params[1] = { spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &raw) };
			int err = pw.stream_connect(stream, PW_DIRECTION_INPUT, PW_ID_ANY,
				static_cast<pw_stream_flags>(PW_STREAM_FLAG_MAP_BUFFERS), params, 1);
			if(err >= 0)
			{
				registry = pw_core_get_registry(connection.core, PW_VERSION_REGISTRY, 0);
				spa_zero(registry_events);
				registry_events.version = PW_VERSION_REGISTRY_EVENTS;
				registry_events.global = &PwSound::OnGlobal;
				registry_events.global_remove = &PwSound::OnGlobalRemove;
				if(registry)
					pw_registry_add_listener(registry, &registry_listener, &registry_events, this);
			}
			connection.Unlock();
			if(err < 0 || !registry)
			{
				*error = "the sound stream could not be connected";
				return false;
			}
			info->what = fixed ? "the program's own sound through PipeWire"
				: "the game's own sound through PipeWire (without a game: every program's but this app's and voice chats')";
			// The game may start, end or change while sharing
			watching = true;
			watcher = std::thread([this] {
				while(watching)
				{
					for(int i = 0; i < 30 && watching; i++)
						std::this_thread::sleep_for(std::chrono::milliseconds(100));
					if(!watching)
						break;
					Refresh();
					connection.Lock();
					Relink();
					connection.Unlock();
				}
			});
			return true;
		}

	private:
		/** A program's sound stream; which program it is comes with the node's info. */
		struct Node
		{
			/** From the node's info: what a PulseAudio program (most games) says it is. */
			int pid = 0;
			QString binary;
			QString name;
			/** The PipeWire client: for PipeWire's own programs it knows the process. */
			uint32_t client = SPA_ID_INVALID;
			bool output_stream = false;
			PwSound *owner = nullptr;
			uint32_t id = 0;
			pw_proxy *proxy = nullptr;
			spa_hook listener = {};
		};
		struct Port
		{
			uint32_t node = 0;
			bool output = false;
			bool monitor = false;
			QString channel;
		};

	public:
		/**
		 * The programs that play sound right now, each once (PcProgramSound::Programs()): what
		 * PipeWire's registry says of its streams, after a moment for their info to come.
		 */
		QList<PcSource::Target> ListPrograms()
		{
			QList<PcSource::Target> list;
			std::string error;
			if(!connection.Open("psrpt-sound-list", -1, &error))
				return list;
			connection.Lock();
			registry = pw_core_get_registry(connection.core, PW_VERSION_REGISTRY, 0);
			spa_zero(registry_events);
			registry_events.version = PW_VERSION_REGISTRY_EVENTS;
			registry_events.global = &PwSound::OnGlobal;
			registry_events.global_remove = &PwSound::OnGlobalRemove;
			if(registry)
				pw_registry_add_listener(registry, &registry_listener, &registry_events, this);
			connection.Unlock();
			std::this_thread::sleep_for(std::chrono::milliseconds(500));
			connection.Lock();
			const int me = getpid();
			QSet<QString> seen;
			for(const auto &node : nodes)
			{
				const Node &n = node.second;
				int pid = n.pid;
				if(!pid)
				{
					auto client = client_pids.find(n.client);
					pid = client != client_pids.end() ? client->second : 0;
				}
				if(!n.output_stream || n.name.isEmpty() || !pid || pid == me)
					continue;
				const QString key = n.binary.isEmpty() ? n.name : n.binary;
				if(seen.contains(key))
					continue;
				seen.insert(key);
				PcSource::Target t;
				t.kind = QStringLiteral("program");
				t.title = n.name;
				t.app = n.binary;
				t.pid = static_cast<quint32>(pid);
				list.append(t);
			}
			connection.Unlock();
			return list;
		}

	private:
		/** The game's processes now (on the watcher's thread). */
		void Refresh()
		{
			if(fixed)
			{
				std::lock_guard<std::mutex> lock(game_mutex);
				game_pids = { fixed_pid };
				game_binary = fixed_binary;
				return;
			}
			const FoundGame found = FindGame();
			std::lock_guard<std::mutex> lock(game_mutex);
			game_pids = found.pids;
			game_binary = found.binary;
		}

		static void OnState(void *data, pw_stream_state old, pw_stream_state state, const char *error)
		{
			(void)old;
			(void)error;
			auto self = static_cast<PwSound *>(data);
			if(state == PW_STREAM_STATE_PAUSED || state == PW_STREAM_STATE_STREAMING)
			{
				const uint32_t id = Pw().stream_get_node_id(self->stream);
				if(id != self->own_node)
				{
					self->own_node = id;
					self->Relink();
				}
			}
		}

		static void OnProcess(void *data)
		{
			auto self = static_cast<PwSound *>(data);
			const PwApi &pw = Pw();
			pw_buffer *b = pw.stream_dequeue_buffer(self->stream);
			if(!b)
				return;
			spa_buffer *buf = b->buffer;
			if(buf->n_datas > 0 && buf->datas[0].data && buf->datas[0].chunk)
			{
				const spa_data &d = buf->datas[0];
				const uint32_t offset = std::min(d.chunk->offset, d.maxsize);
				const uint32_t size = std::min(d.chunk->size, d.maxsize - offset);
				const size_t frames = size / (sizeof(int16_t) * PcCapture::kAudioChannels);
				if(frames > 0 && self->samples)
					self->samples(reinterpret_cast<const int16_t *>(static_cast<const uint8_t *>(d.data) + offset), frames);
			}
			pw.stream_queue_buffer(self->stream, b);
		}

		static void OnGlobal(void *data, uint32_t id, uint32_t permissions, const char *type, uint32_t version, const spa_dict *props)
		{
			(void)permissions;
			(void)version;
			auto self = static_cast<PwSound *>(data);
			if(!props)
				return;
			if(strcmp(type, PW_TYPE_INTERFACE_Node) == 0)
			{
				const char *media_class = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
				if(!media_class || strcmp(media_class, "Stream/Output/Audio") != 0)
					return;
				Node &n = self->nodes[id];
				n.output_stream = true;
				n.owner = self;
				n.id = id;
				if(const char *client = spa_dict_lookup(props, PW_KEY_CLIENT_ID))
					n.client = static_cast<uint32_t>(atoi(client));
				// The program behind it is only in the node's own info, not in the registry's
				n.proxy = static_cast<pw_proxy *>(pw_registry_bind(self->registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
				if(n.proxy)
				{
					static const pw_node_events events = [] {
						pw_node_events e;
						spa_zero(e);
						e.version = PW_VERSION_NODE_EVENTS;
						e.info = &PwSound::OnNodeInfo;
						return e;
					}();
					pw_node_add_listener(reinterpret_cast<pw_node *>(n.proxy), &n.listener, &events, &n);
				}
				return;
			}
			else if(strcmp(type, PW_TYPE_INTERFACE_Client) == 0)
			{
				// The process at the other end of the client's connection, as the kernel tells it
				if(const char *pid = spa_dict_lookup(props, PW_KEY_SEC_PID))
					self->client_pids[id] = atoi(pid);
			}
			else if(strcmp(type, PW_TYPE_INTERFACE_Port) == 0)
			{
				Port p;
				if(const char *node = spa_dict_lookup(props, PW_KEY_NODE_ID))
					p.node = static_cast<uint32_t>(atoi(node));
				const char *direction = spa_dict_lookup(props, PW_KEY_PORT_DIRECTION);
				p.output = direction && strcmp(direction, "out") == 0;
				const char *monitor = spa_dict_lookup(props, PW_KEY_PORT_MONITOR);
				p.monitor = monitor && strcmp(monitor, "true") == 0;
				if(const char *channel = spa_dict_lookup(props, PW_KEY_AUDIO_CHANNEL))
					p.channel = QString::fromUtf8(channel);
				self->ports[id] = p;
			}
			else
				return;
			self->Relink();
		}

		static void OnNodeInfo(void *data, const pw_node_info *info)
		{
			auto n = static_cast<Node *>(data);
			if(!info || !info->props || !(info->change_mask & PW_NODE_CHANGE_MASK_PROPS))
				return;
			if(const char *pid = spa_dict_lookup(info->props, PW_KEY_APP_PROCESS_ID))
				n->pid = atoi(pid);
			if(const char *binary = spa_dict_lookup(info->props, PW_KEY_APP_PROCESS_BINARY))
			{
				n->binary = QString::fromUtf8(binary).toLower();
				if(n->binary.endsWith(QLatin1String(".exe")))
					n->binary.chop(4);
			}
			if(const char *name = spa_dict_lookup(info->props, PW_KEY_APP_NAME))
				n->name = QString::fromUtf8(name).toLower();
			n->owner->Relink();
		}

		static void OnGlobalRemove(void *data, uint32_t id)
		{
			auto self = static_cast<PwSound *>(data);
			self->client_pids.erase(id);
			auto node = self->nodes.find(id);
			if(node != self->nodes.end())
			{
				if(node->second.proxy)
					Pw().proxy_destroy(node->second.proxy);
				self->nodes.erase(node);
			}
			self->ports.erase(id);
			// Links of a port that went are gone with it
			for(auto it = self->links.begin(); it != self->links.end();)
			{
				if(it->first.first == id || it->first.second == id)
				{
					Pw().proxy_destroy(it->second);
					it = self->links.erase(it);
				}
				else
					++it;
			}
		}

		bool IsVoiceChat(const QString &binary) const
		{
			for(const char *name : kVoiceChats)
			{
				if(binary.contains(QLatin1String(name)))
					return true;
			}
			return false;
		}

		/** The links there should be, made and unmade (on PipeWire's thread, or with its lock). */
		void Relink()
		{
			if(own_node == SPA_ID_INVALID || !registry)
				return;
			uint32_t own_left = SPA_ID_INVALID, own_right = SPA_ID_INVALID;
			for(const auto &port : ports)
			{
				if(port.second.node != own_node || port.second.output)
					continue;
				if(port.second.channel == QLatin1String("FL"))
					own_left = port.first;
				else if(port.second.channel == QLatin1String("FR"))
					own_right = port.first;
			}
			if(own_left == SPA_ID_INVALID || own_right == SPA_ID_INVALID)
				return;
			QSet<int> pids;
			QString binary;
			{
				std::lock_guard<std::mutex> lock(game_mutex);
				pids = game_pids;
				binary = game_binary;
			}
			const int me = getpid();
			auto pid_of = [this](const Node &n) {
				if(n.pid)
					return n.pid;
				auto client = client_pids.find(n.client);
				return client != client_pids.end() ? client->second : 0;
			};
			// The game's streams, if it plays any; else everybody's but this app's and voice chats'
			std::vector<uint32_t> sources;
			for(const auto &node : nodes)
			{
				const Node &n = node.second;
				const int pid = pid_of(n);
				if(n.output_stream && pid != me && ((pid && pids.contains(pid)) || (!binary.isEmpty() && n.binary == binary)))
					sources.push_back(node.first);
			}
			if(sources.empty() && !fixed)
			{
				// Only programs that are known: whose info came, so a voice chat is never let in unseen
				for(const auto &node : nodes)
				{
					const Node &n = node.second;
					const int pid = pid_of(n);
					if(n.output_stream && !n.name.isEmpty() && pid && pid != me && !IsVoiceChat(n.binary) && !IsVoiceChat(n.name))
						sources.push_back(node.first);
				}
			}
			std::map<std::pair<uint32_t, uint32_t>, bool> wanted;
			for(const auto &port : ports)
			{
				const Port &p = port.second;
				if(!p.output || p.monitor || std::find(sources.begin(), sources.end(), p.node) == sources.end())
					continue;
				const QString &ch = p.channel;
				const bool left = ch == QLatin1String("FL") || ch == QLatin1String("SL") || ch == QLatin1String("RL")
					|| ch == QLatin1String("MONO") || ch == QLatin1String("FC") || ch.isEmpty();
				const bool right = ch == QLatin1String("FR") || ch == QLatin1String("SR") || ch == QLatin1String("RR")
					|| ch == QLatin1String("MONO") || ch == QLatin1String("FC") || ch.isEmpty();
				if(left)
					wanted[{ port.first, own_left }] = true;
				if(right)
					wanted[{ port.first, own_right }] = true;
			}
			const PwApi &pw = Pw();
			for(auto it = links.begin(); it != links.end();)
			{
				if(!wanted.count(it->first))
				{
					pw.proxy_destroy(it->second);
					it = links.erase(it);
				}
				else
					++it;
			}
			for(const auto &w : wanted)
			{
				if(links.count(w.first))
					continue;
				const uint32_t out_port = w.first.first, in_port = w.first.second;
				const std::string out_node = std::to_string(ports[out_port].node), in_node = std::to_string(own_node);
				const std::string out_id = std::to_string(out_port), in_id = std::to_string(in_port);
				spa_dict_item items[] = {
					SPA_DICT_ITEM_INIT(PW_KEY_LINK_OUTPUT_NODE, out_node.c_str()),
					SPA_DICT_ITEM_INIT(PW_KEY_LINK_OUTPUT_PORT, out_id.c_str()),
					SPA_DICT_ITEM_INIT(PW_KEY_LINK_INPUT_NODE, in_node.c_str()),
					SPA_DICT_ITEM_INIT(PW_KEY_LINK_INPUT_PORT, in_id.c_str()),
					SPA_DICT_ITEM_INIT(PW_KEY_OBJECT_LINGER, "false"),
				};
				const spa_dict dict = SPA_DICT_INIT_ARRAY(items);
				auto proxy = static_cast<pw_proxy *>(pw_core_create_object(connection.core, "link-factory",
					PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &dict, 0));
				if(proxy)
					links[w.first] = proxy;
			}
		}

		PwConnection connection;
		PcSamples samples;
		pw_stream *stream = nullptr;
		spa_hook stream_listener = {};
		pw_stream_events stream_events = {};
		pw_registry *registry = nullptr;
		spa_hook registry_listener = {};
		pw_registry_events registry_events = {};
		uint32_t own_node = SPA_ID_INVALID;
		std::map<uint32_t, Node> nodes;
		std::map<uint32_t, int> client_pids;
		std::map<uint32_t, Port> ports;
		std::map<std::pair<uint32_t, uint32_t>, pw_proxy *> links;

		std::mutex game_mutex;
		QSet<int> game_pids;
		QString game_binary;
		bool fixed = false;
		int fixed_pid = 0;
		QString fixed_binary;
		std::atomic<bool> watching{false};
		std::thread watcher;
};

} // namespace

// ------------------------------------------------------------------ a microphone for the players

namespace {

/**
 * "ControlTogether microphone": a PipeWire node of the class Audio/Source, which programs list
 * among the microphones (PipeWire's own, PulseAudio's and ALSA's through PipeWire). Its samples
 * come from Push(); a little is kept before it starts playing, silence where none come.
 */
class PwMic : public PcMicSink
{
	public:
		~PwMic() override
		{
			const PwApi &pw = Pw();
			if(connection.loop && stream)
			{
				connection.Lock();
				pw.stream_disconnect(stream);
				pw.stream_destroy(stream);
				stream = nullptr;
				connection.Unlock();
			}
			connection.Close();
		}

		bool Open(std::string *error)
		{
			if(!connection.Open("psrpt-mic", -1, error))
				return false;
			const PwApi &pw = Pw();
			connection.Lock();
			// Not linked by the system to a speaker: it is a microphone that programs record from
			stream = pw.stream_new(connection.core, "ControlTogether microphone",
				pw.properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_CLASS, "Audio/Source",
					PW_KEY_MEDIA_ROLE, "Communication", PW_KEY_NODE_NAME, "controltogether.microphone",
					PW_KEY_NODE_DESCRIPTION, "ControlTogether microphone", PW_KEY_NODE_NICK, "ControlTogether",
					PW_KEY_NODE_LATENCY, "480/48000", PW_KEY_NODE_AUTOCONNECT, "false", nullptr));
			if(!stream)
			{
				connection.Unlock();
				*error = "PipeWire gave no stream";
				return false;
			}
			spa_zero(stream_events);
			stream_events.version = PW_VERSION_STREAM_EVENTS;
			stream_events.process = &PwMic::OnProcess;
			pw.stream_add_listener(stream, &stream_listener, &stream_events, this);
			uint8_t buffer[512];
			spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
			spa_audio_info_raw raw;
			spa_zero(raw);
			raw.format = SPA_AUDIO_FORMAT_S16;
			raw.rate = 48000;
			raw.channels = 1;
			raw.position[0] = SPA_AUDIO_CHANNEL_MONO;
			const spa_pod *params[1] = { spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &raw) };
			const int err = pw.stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
				static_cast<pw_stream_flags>(PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS), params, 1);
			connection.Unlock();
			if(err < 0)
			{
				*error = "the microphone could not be connected to PipeWire";
				return false;
			}
			return true;
		}

		void Push(const int16_t *samples, size_t count) override
		{
			std::lock_guard<std::mutex> lock(mutex);
			// At most a quarter of a second waits: more would be heard late, the oldest goes
			const size_t most = 48000 / 4;
			ring.insert(ring.end(), samples, samples + count);
			if(ring.size() > most)
				ring.erase(ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(ring.size() - most));
		}

	private:
		static void OnProcess(void *data)
		{
			auto self = static_cast<PwMic *>(data);
			const PwApi &pw = Pw();
			pw_buffer *b = pw.stream_dequeue_buffer(self->stream);
			if(!b)
				return;
			spa_buffer *buf = b->buffer;
			if(buf->n_datas > 0 && buf->datas[0].data && buf->datas[0].chunk)
			{
				spa_data &d = buf->datas[0];
				auto out = static_cast<int16_t *>(d.data);
				// What PipeWire asks for this round (from 0.3.49), else the node's 10 ms
				size_t count = 480;
#if PW_CHECK_VERSION(0, 3, 49)
				if(b->requested)
					count = static_cast<size_t>(b->requested);
#endif
				count = std::min<size_t>(count, d.maxsize / sizeof(int16_t));
				self->Fill(out, count);
				d.chunk->offset = 0;
				d.chunk->stride = sizeof(int16_t);
				d.chunk->size = static_cast<uint32_t>(count * sizeof(int16_t));
			}
			pw.stream_queue_buffer(self->stream, b);
		}

		/** On PipeWire's thread: what came, after 40 ms have gathered (and again after it ran dry). */
		void Fill(int16_t *out, size_t count)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!playing && ring.size() >= 48000 / 25)
				playing = true;
			size_t taken = 0;
			if(playing)
			{
				taken = std::min(count, ring.size());
				std::copy(ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(taken), out);
				ring.erase(ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(taken));
				if(ring.empty())
					playing = false;
			}
			std::fill(out + taken, out + count, static_cast<int16_t>(0));
		}

		PwConnection connection;
		pw_stream *stream = nullptr;
		spa_hook stream_listener = {};
		pw_stream_events stream_events = {};
		std::mutex mutex;
		std::deque<int16_t> ring;
		bool playing = false;
};

} // namespace

std::unique_ptr<PcMicSink> PcLinux::OpenMic(std::string *error)
{
	auto mic = std::make_unique<PwMic>();
	if(!mic->Open(error))
		return nullptr;
	return mic;
}

std::unique_ptr<PcSoundSource> PcLinux::OpenSound(const PcCapture::Config &config, PcSamples samples, PcSoundInfo *info, std::string *error)
{
	auto sound = std::make_unique<PwSound>();
	if(config.target.kind == QLatin1String("program"))
		sound->SetProgram(static_cast<int>(config.target.pid), config.target.app);
	if(!sound->Open(std::move(samples), info, error))
		return nullptr;
	return sound;
}

QList<PcSource::Target> PcLinux::SoundPrograms()
{
	PwSound lister;
	return lister.ListPrograms();
}

#include "pcsource_linux.moc"
