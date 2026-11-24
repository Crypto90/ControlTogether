// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_AUTOMATION_H
#define CHIAKI_AUTOMATION_H

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

class QTcpServer;
class QTcpSocket;

/**
 * What the automation interface reads and does: the session that is shared right now
 * (SessionAutomation), or a stand-in in tests. Called on the thread of the server.
 */
class AutomationTarget
{
	public:
		virtual ~AutomationTarget() = default;
		/** The session as JSON: who is here, who plays, the invites (docs/automation.md). */
		virtual QJsonObject Status() = 0;
		/**
		 * Does one thing (an action of docs/automation.md). @return empty when done, else why
		 * not, in words; `result` takes what to answer besides "ok".
		 */
		virtual QString Act(const QString &action, const QJsonObject &args, QJsonObject &result) = 0;
};

/**
 * A small HTTP interface on 127.0.0.1 for programs on the host's own computer: a booking
 * system, a stream deck, a script. Every request carries the key the settings show
 * ("Authorization: Bearer ..."). Requests from web pages are refused (they send an Origin),
 * and so are names other than the loopback address (a rebinding domain). JSON in and out;
 * GET /v1/events streams the status whenever it changes (server-sent events).
 * See docs/automation.md.
 */
class AutomationServer : public QObject
{
	Q_OBJECT

	public:
		static constexpr int kApiVersion = 1;
		static constexpr quint16 kDefaultPort = 9420;
		/** The largest request body read; anything bigger is refused. */
		static constexpr int kMaxBody = 16 * 1024;
		/** Event streams open at the same time. */
		static constexpr int kMaxStreams = 8;

		explicit AutomationServer(QObject *parent = nullptr);
		~AutomationServer() override;

		/** Listens on 127.0.0.1:port; false and why when that port cannot be had. */
		bool Start(quint16 port, const QString &token, QString *error);
		void Stop();
		bool IsRunning() const;
		quint16 Port() const;
		/** The session to answer for; null while none is shared (requests then get 409). */
		void SetTarget(AutomationTarget *target);
		/** The session changed: the event streams get its new status (a moment later, once). */
		void Changed();
		/** A new random key, as the settings keep it. */
		static QString NewToken();

		/** What the app says about itself in the status. */
		void SetAppVersion(const QString &version) { app_version = version; }

	private:
		struct Connection
		{
			QByteArray in;
			bool streaming = false;
		};

		void OnNewConnection();
		void OnReadyRead(QTcpSocket *socket);
		void Handle(QTcpSocket *socket, const QByteArray &method, const QByteArray &path,
			const QHash<QByteArray, QByteArray> &headers, const QByteArray &body);
		void Reply(QTcpSocket *socket, int status, const QJsonObject &body);
		void ReplyError(QTcpSocket *socket, int status, const QString &error);
		void StartStream(QTcpSocket *socket);
		void SendEvents();
		QJsonObject StatusBody();

		QTcpServer *server = nullptr;
		QByteArray token;
		AutomationTarget *target = nullptr;
		QHash<QTcpSocket *, Connection> connections;
		QList<QPointer<QTcpSocket>> streams;
		QTimer change_timer;
		QTimer keepalive_timer;
		QString app_version;
};

#endif // CHIAKI_AUTOMATION_H
