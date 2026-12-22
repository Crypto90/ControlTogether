// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_COMPANIONHOST_H
#define CHIAKI_COMPANIONHOST_H

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

#include <coplay/companion.h>

/**
 * What a companion shows and does: the app itself (appcompanion.h), or a stand-in in test/companionhost.cpp. The names
 * of parts and actions are those of docs/companion.md.
 */
class CompanionTarget
{
	public:
		virtual ~CompanionTarget() = default;
		/** Every part there may be, but "app", which CompanionHost makes. */
		virtual QStringList Parts() const = 0;
		/** One part as it is now; null for none. */
		virtual QJsonValue Part(const QString &name) = 0;
		/** Pictures: parts that go out only to a device that shows them. `see` is what a page says it shows. */
		virtual QStringList Pictures(const QString &see) const = 0;
		/** A picture as a data URL, empty while there is none; asked again and again while a device shows it. */
		virtual QString Picture(const QString &name) = 0;
		/** What devices look at now; again whenever it changes. */
		virtual void Seen(const QStringList &see) = 0;
		/** The viewers' messages, oldest first, each with its "key"; null for no chat at all. */
		virtual QJsonValue Chat() = 0;
		/** What can be done right now. */
		virtual QStringList Can() const = 0;
		/** Does it; `done` gets an empty text, or what went wrong in the player's words. */
		virtual void Act(const QString &what, const QJsonObject &with, std::function<void(const QString &error)> done) = 0;
		/** {name, version, device} for the page's head. */
		virtual QJsonObject App() const = 0;
};

/**
 * The app's side of the companion (docs/companion.md): the QR code, who may come in and what they may do, and the state
 * for everybody who is in. Several times a second it looks at what the target says and sends the parts that changed;
 * nothing is looked at while no device is in, and nobody is asked for at the meeting point while the switch is off or no
 * device is known.
 */
class CompanionHost : public QObject
{
	Q_OBJECT
	/** The switch: devices known here come in by themselves. */
	Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)
	/** This build can (it has the WebRTC side). */
	Q_PROPERTY(bool supported READ supported CONSTANT)
	/** Why nobody can come in, in words; empty while all is well. */
	Q_PROPERTY(QString problem READ problem NOTIFY changed)
	/** The QR code's link while pairing() is on. */
	Q_PROPERTY(QString link READ link NOTIFY linkChanged)
	/** Who waits for a word here: {peer, name, kind}; empty for nobody. */
	Q_PROPERTY(QVariantMap asking READ asking NOTIFY askingChanged)
	/** Every device let in once: {id, name, kind, rights (1 look, 2 stream, 3 everything), here}. */
	Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
	/** How many are connected now. */
	Q_PROPERTY(int here READ here NOTIFY changed)

	public:
		struct Keep
		{
			std::function<QVariant(const QString &key, const QVariant &unset)> read;
			std::function<void(const QString &key, const QVariant &value)> write;
		};
		/** Where the page is and how devices find this computer; asked again by Follow(). */
		struct Way
		{
			coplay::MeetConfig meet;
			/** The page's address. */
			std::string page;
			/** For the link: a meeting point and a STUN server of one's own, empty for the built-in ones. */
			std::string invite_meet;
			std::string invite_stun;
			bool Same(const Way &o) const;
		};

		/** `target` and what `way` reads must outlive it. web_factory: for tests, as in coplay::CompanionConfig. */
		CompanionHost(Keep keep, std::function<Way()> way, CompanionTarget *target, QObject *parent = nullptr,
			coplay::WebGatewayFactory web_factory = nullptr);
		~CompanionHost() override;

		bool on() const { return is_on; }
		void setOn(bool on);
		bool supported() const;
		QString problem() const;
		QString link() const { return pair_link; }
		QVariantMap asking() const;
		QVariantList devices() const;
		int here() const { return static_cast<int>(peers.size()); }

		/** The QR code is on the screen (a fresh code, renewed while it stays), or no longer. */
		Q_INVOKABLE void pairing(bool on);
		/** `peer`, who waits (asking.peer), may come in, with these rights; or not. Only the one the question is about. */
		Q_INVOKABLE void allow(const QString &peer, int rights);
		Q_INVOKABLE void deny(const QString &peer);
		Q_INVOKABLE void setRights(const QString &id, int rights);
		Q_INVOKABLE void rename(const QString &id, const QString &name);
		Q_INVOKABLE void forget(const QString &id);

		/** The settings Way comes from may be others now. */
		void Follow();
		/** Something changed that somebody waits for: looked at in a moment, not only when it is due. */
		void Soon();
		/** The app ends. */
		void Shutdown();

		/** The least rights an action needs; Everything for one nobody thought of. */
		static coplay::CompanionRights Needs(const QString &what);

	signals:
		void changed();
		void linkChanged();
		void askingChanged();
		/** Somebody stands at the door (the app shows it wherever the player is). */
		void asked(const QString &name);

	private:
		struct Peer
		{
			QString id;
			coplay::CompanionRights rights = coplay::CompanionRights::Look;
			QStringList see;
			/** What it was sent last, by part. */
			QHash<QString, QJsonValue> sent;
			QHash<QString, qint64> sent_at;
			/** The chat's messages it has, by key. */
			QHash<QString, QJsonValue> lines;
			bool chat_sent = false;
		};
		struct Asking
		{
			uint64_t peer = 0;
			QString name, kind, number;
			/** The question before was about another device, a moment ago. */
			bool another = false;
		};

		/** Starts it, stops it or starts it anew, as the switch, the devices and the way want it. */
		bool Wanted() const;
		void Apply();
		void ApplySoon();
		void Stop();
		void NewLink();
		void KeepDevices();
		void OnAsk(quint64 peer, const QString &name, const QString &kind, const QString &number);
		/** Takes the first one's question away; false if this is no answer to it. */
		bool Answered(const QString &peer);
		void NextQuestion();
		void OnOpen(quint64 peer);
		void OnMessage(quint64 peer, const QByteArray &text);
		void OnClosed(quint64 peer);
		void Look();
		void SendTo(quint64 peer, Peer &p, qint64 now);
		void SendChat(quint64 peer, Peer &p);
		void Send(quint64 peer, const QJsonObject &message);
		void TellSeen();
		/** A part as somebody with these rights may see it. */
		static QJsonValue For(coplay::CompanionRights rights, const QString &name, const QJsonValue &value);

		Keep keep;
		std::function<Way()> read_way;
		Way way;
		CompanionTarget *target;
		coplay::WebGatewayFactory web_factory;
		bool is_on = true;
		bool is_pairing = false;
		QString pair_link;
		QList<Asking> waiting;
		/** When the last question ended, by its answer or by itself; -1 none yet. */
		qint64 asked_at = -1;
		QHash<quint64, Peer> peers;
		std::vector<coplay::CompanionDevice> known;
		coplay::Secret secret{};
		QTimer look_timer;
		QTimer soon_timer;
		QTimer link_timer;
		/** This round's parts and pictures, the same for everybody. */
		QHash<QString, QJsonValue> parts_now;
		QJsonValue chat_now;
		QStringList seen_now;
		/** Counts up with every start: words from a companion that was stopped are not for the next one. */
		int run = 0;
		std::unique_ptr<coplay::Companion> companion;
};

/**
 * Whether a part is to be sent again: another value than the one sent `ms` ago, but for clocks in it that only went on
 * ("seconds" counts up; "leftSeconds" and "roundLeft" count down, unless "paused"). The page counts along by itself.
 */
bool CompanionPartNew(const QJsonValue &sent, const QJsonValue &now, qint64 ms);

#endif // CHIAKI_COMPANIONHOST_H
