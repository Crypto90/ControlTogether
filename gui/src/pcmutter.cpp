// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// GNOME's own screen sharing through Mutter's D-Bus interfaces (pcmutter.h).

#include "pcmutter.h"
#include "pckwin.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QPointer>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <mutex>

namespace {

const char kScreenCast[] = "org.gnome.Mutter.ScreenCast";
const char kScreenCastPath[] = "/org/gnome/Mutter/ScreenCast";
const char kSession[] = "org.gnome.Mutter.ScreenCast.Session";
const char kStream[] = "org.gnome.Mutter.ScreenCast.Stream";
const char kDisplayConfig[] = "org.gnome.Mutter.DisplayConfig";
const char kDisplayConfigPath[] = "/org/gnome/Mutter/DisplayConfig";

struct Monitor
{
	QString connector;
	QString name;
	int width = 0;
	int height = 0;
	bool active = false;
	bool primary = false;
};

/** DisplayConfig.GetCurrentState's monitors: a((ssss)a(siiddada{sv})a{sv}). */
QList<Monitor> ReadMonitors(const QDBusArgument &arg)
{
	QList<Monitor> list;
	arg.beginArray();
	while(!arg.atEnd())
	{
		Monitor m;
		arg.beginStructure();
		{
			QString vendor, product, serial;
			arg.beginStructure();
			arg >> m.connector >> vendor >> product >> serial;
			arg.endStructure();
			m.name = product;
		}
		arg.beginArray();
		while(!arg.atEnd())
		{
			QString id;
			int width = 0, height = 0;
			double refresh = 0, preferred_scale = 0;
			QVariantMap props;
			arg.beginStructure();
			arg >> id >> width >> height >> refresh >> preferred_scale;
			arg.beginArray();
			while(!arg.atEnd())
			{
				double scale = 0;
				arg >> scale;
			}
			arg.endArray();
			arg >> props;
			arg.endStructure();
			if(props.value(QStringLiteral("is-current")).toBool())
			{
				m.width = width;
				m.height = height;
			}
		}
		arg.endArray();
		QVariantMap props;
		arg >> props;
		arg.endStructure();
		const QString display_name = props.value(QStringLiteral("display-name")).toString();
		if(!display_name.isEmpty())
			m.name = display_name;
		list.append(m);
	}
	arg.endArray();
	return list;
}

/** Its logical monitors, a(iiduba(ssss)a{sv}): which monitors are on, and which is the primary one. */
void ReadLogicalMonitors(const QDBusArgument &arg, QList<Monitor> *monitors)
{
	arg.beginArray();
	while(!arg.atEnd())
	{
		int x = 0, y = 0;
		double scale = 0;
		uint transform = 0;
		bool primary = false;
		arg.beginStructure();
		arg >> x >> y >> scale >> transform >> primary;
		arg.beginArray();
		while(!arg.atEnd())
		{
			QString connector, vendor, product, serial;
			arg.beginStructure();
			arg >> connector >> vendor >> product >> serial;
			arg.endStructure();
			for(Monitor &m : *monitors)
			{
				if(m.connector == connector)
				{
					m.active = true;
					m.primary = m.primary || primary;
				}
			}
		}
		arg.endArray();
		QVariantMap props;
		arg >> props;
		arg.endStructure();
	}
	arg.endArray();
}

/** Receives Mutter's signals on the session's own thread. */
class PsrptMutterReceiver : public QObject
{
	Q_OBJECT

	public:
		std::function<void(uint)> on_node;

	public slots:
		void StreamAdded(uint node)
		{
			if(on_node)
				on_node(node);
		}
};

/**
 * One ScreenCast session on a connection of its own, on a thread of its own with an event loop for
 * Mutter's signal: Mutter ends the session when the connection goes, so the thread holds it.
 */
class MutterThread : public QThread
{
	public:
		QString connector;

		std::mutex mutex;
		std::condition_variable changed;
		bool done = false;
		quint32 node = 0;
		std::string error;
		/** Lives in this thread while it runs: what ends its event loop is sent to it (under context_mutex). */
		std::mutex context_mutex;
		QObject *context = nullptr;

		/** Ends its event loop, also one that is about to start (the call waits for it). */
		void Quit()
		{
			std::lock_guard<std::mutex> lock(context_mutex);
			if(context)
				QMetaObject::invokeMethod(context, []() { QThread::currentThread()->quit(); }, Qt::QueuedConnection);
		}

		void Finish(quint32 got, const std::string &why)
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				if(done)
					return;
				done = true;
				node = got;
				error = why;
			}
			changed.notify_all();
		}

	protected:
		void run() override
		{
			QObject here;
			{
				std::lock_guard<std::mutex> lock(context_mutex);
				context = &here;
			}
			static std::atomic<int> counter{0};
			const QString name = QStringLiteral("psrpt-mutter-%1").arg(++counter);
			QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
			QString session_path;
			Work(bus, &session_path);
			if(!session_path.isEmpty())
			{
				QDBusMessage stop = QDBusMessage::createMethodCall(QLatin1String(kScreenCast), session_path,
					QLatin1String(kSession), QStringLiteral("Stop"));
				bus.call(stop, QDBus::Block, 2000);
			}
			{
				std::lock_guard<std::mutex> lock(context_mutex);
				context = nullptr;
			}
			QDBusConnection::disconnectFromBus(name);
		}

	private:
		void Work(QDBusConnection &bus, QString *session_path)
		{
			if(!bus.isConnected())
			{
				Finish(0, "there is no session bus");
				return;
			}
			QDBusMessage create = QDBusMessage::createMethodCall(QLatin1String(kScreenCast), QLatin1String(kScreenCastPath),
				QLatin1String(kScreenCast), QStringLiteral("CreateSession"));
			create << QVariantMap();
			QDBusMessage reply = bus.call(create, QDBus::Block, 5000);
			if(reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
			{
				Finish(0, "GNOME's screen sharing gave no session: " + reply.errorMessage().toStdString());
				return;
			}
			*session_path = reply.arguments().first().value<QDBusObjectPath>().path();
			// The mouse pointer beside the picture (2: metadata), drawn in by the game computer (PcCursor),
			// so that it moves as often as the screen refreshes
			QVariantMap props;
			props[QStringLiteral("cursor-mode")] = QVariant::fromValue(2u);
			QDBusMessage record = QDBusMessage::createMethodCall(QLatin1String(kScreenCast), *session_path,
				QLatin1String(kSession), QStringLiteral("RecordMonitor"));
			record << connector << props;
			reply = bus.call(record, QDBus::Block, 5000);
			if(reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
			{
				Finish(0, "GNOME's screen sharing does not share " + connector.toStdString() + ": " + reply.errorMessage().toStdString());
				return;
			}
			const QString stream_path = reply.arguments().first().value<QDBusObjectPath>().path();
			// Listening before it starts: the node comes right after
			PsrptMutterReceiver receiver;
			receiver.on_node = [this](uint got) { Finish(got, got ? std::string() : "GNOME's screen sharing gave no picture"); };
			bus.connect(QLatin1String(kScreenCast), stream_path, QLatin1String(kStream), QStringLiteral("PipeWireStreamAdded"),
				&receiver, SLOT(StreamAdded(uint)));
			QDBusMessage start = QDBusMessage::createMethodCall(QLatin1String(kScreenCast), *session_path,
				QLatin1String(kSession), QStringLiteral("Start"));
			reply = bus.call(start, QDBus::Block, 5000);
			if(reply.type() != QDBusMessage::ReplyMessage)
			{
				Finish(0, "GNOME's screen sharing did not start: " + reply.errorMessage().toStdString());
				return;
			}
			// Until the stream is no longer wanted (~Stream)
			exec();
			bus.disconnect(QLatin1String(kScreenCast), stream_path, QLatin1String(kStream), QStringLiteral("PipeWireStreamAdded"),
				&receiver, SLOT(StreamAdded(uint)));
		}
};

} // namespace

QList<PcSource::Target> PcMutter::Targets()
{
	QList<PcSource::Target> list;
	QDBusConnection bus = QDBusConnection::sessionBus();
	if(!bus.isConnected())
		return list;
	// Asked with a plain message: this runs on any thread (the game computer's list on co-play's own)
	QDBusMessage has = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
		QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameHasOwner"));
	has << QLatin1String(kScreenCast);
	const QDBusMessage owned = bus.call(has, QDBus::Block, 2000);
	if(owned.type() != QDBusMessage::ReplyMessage || owned.arguments().isEmpty() || !owned.arguments().first().toBool())
		return list;
	QDBusMessage get = QDBusMessage::createMethodCall(QLatin1String(kDisplayConfig), QLatin1String(kDisplayConfigPath),
		QLatin1String(kDisplayConfig), QStringLiteral("GetCurrentState"));
	const QDBusMessage reply = bus.call(get, QDBus::Block, 3000);
	if(reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 3)
		return list;
	QList<Monitor> monitors = ReadMonitors(reply.arguments().at(1).value<QDBusArgument>());
	ReadLogicalMonitors(reply.arguments().at(2).value<QDBusArgument>(), &monitors);
	// The primary screen first: what a game computer shares when the app leaves it the choice
	std::stable_sort(monitors.begin(), monitors.end(), [](const Monitor &a, const Monitor &b) { return a.primary && !b.primary; });
	for(const Monitor &m : monitors)
	{
		if(!m.active || m.connector.isEmpty())
			continue;
		PcSource::Target t;
		t.kind = QStringLiteral("screen");
		t.handle = PcKwin::Handle(QStringLiteral("screen:") + m.connector);
		t.token = QLatin1String(kTokenPrefix) + m.connector;
		t.title = m.name.isEmpty() || m.name == m.connector ? m.connector : QStringLiteral("%1 (%2)").arg(m.name, m.connector);
		t.width = m.width;
		t.height = m.height;
		list.append(t);
	}
	return list;
}

struct PcMutter::Stream::Private
{
	std::unique_ptr<MutterThread> thread;
};

PcMutter::Stream::Stream() : d(std::make_unique<Private>())
{
}

PcMutter::Stream::~Stream()
{
	if(!d->thread)
		return;
	// Its event loop ends, then the session stops and the connection goes
	d->thread->Quit();
	if(!d->thread->wait(5000))
	{
		// Left to end on its own rather than taken down while it runs
		qWarning("GNOME's screen sharing: its session did not end in time");
		(void)d->thread.release();
	}
}

quint32 PcMutter::Stream::Node() const
{
	return d->thread ? d->thread->node : 0;
}

bool PcMutter::Stream::Start(const PcSource::Target &target, std::string *error)
{
	if(!target.token.startsWith(QLatin1String(kTokenPrefix)))
	{
		*error = "not one of GNOME's screens";
		return false;
	}
	d->thread = std::make_unique<MutterThread>();
	d->thread->connector = target.token.mid(static_cast<int>(strlen(kTokenPrefix)));
	d->thread->start();
	std::unique_lock<std::mutex> lock(d->thread->mutex);
	if(!d->thread->changed.wait_for(lock, std::chrono::seconds(6), [this] { return d->thread->done; }))
	{
		*error = "GNOME's screen sharing gave no picture in time";
		return false;
	}
	if(!d->thread->node)
	{
		*error = d->thread->error;
		return false;
	}
	return true;
}

#include "pcmutter.moc"
