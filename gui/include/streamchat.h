// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_STREAMCHAT_H
#define CHIAKI_STREAMCHAT_H

#include <QByteArray>
#include <QJSEngine>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QQmlPropertyMap>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <functional>

class ChatVoice;
class QNetworkAccessManager;
class QNetworkReply;

/**
 * One chat out of several (Chiaki.streamChat; docs/live-streaming.md, "One chat for every platform"): what viewers write
 * on Twitch, YouTube and TikTok, each message with the sign of where it is from. The chat's window, the chat on the
 * stream's pictures and "!join CODE" of the viewer queue take it from here.
 *
 * What a message is, what the stream may show of it and what is a !join is decided by web/js/live/chat.js, the very file
 * the phones use, in Qt's JavaScript engine (streamchatjs.qrc). This class brings the platforms to it:
 *   Twitch   its EventSub (TwitchClient::Event), and writing through its API
 *   TikTok   TikNova's event feed on this computer (http://127.0.0.1:5000/events), found by itself while it runs
 * Everything in a message comes from strangers: plain text, cut short by chat.js.
 */
class StreamChat : public QObject
{
	Q_OBJECT
	/** The settings, by the names chat.js has them (DEFAULTS), "tiknova": read along with a running TikNova, and the
	 *  window's "size" of its letters (0 to 2) and "window_at" (x,y,width,height). */
	Q_PROPERTY(QObject *values READ valuesObject CONSTANT)
	/** The messages of `from`, oldest first; the hidden ones marked. */
	Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
	/** Whose messages the window shows: "all", "twitch", "youtube" or "tiktok". */
	Q_PROPERTY(QString from READ from WRITE setFrom NOTIFY messagesChanged)
	/** How many are here: {all, twitch, youtube, tiktok}. */
	Q_PROPERTY(QVariantMap counts READ counts NOTIFY messagesChanged)
	/** The message shown big on the stream; empty for none. */
	Q_PROPERTY(QVariantMap big READ big NOTIFY messagesChanged)
	/** Each platform: {id, name, state: "on" | "connecting" | "off", line, writes}. */
	Q_PROPERTY(QVariantList platforms READ platforms NOTIFY platformsChanged)
	/** The chat's window is open (StreamChatWindow.qml). */
	Q_PROPERTY(bool window READ window WRITE setWindow NOTIFY windowChanged)
	/** Why the voice cannot read the messages out loud here; empty when it can. */
	Q_PROPERTY(QString voiceProblem READ voiceProblem NOTIFY voiceProblemChanged)
	/** Why the last own message did not get out; empty when it did. */
	Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

	public:
		/** Where the settings are kept. */
		struct Keep
		{
			std::function<QVariant(const QString &key, const QVariant &unset)> read;
			std::function<void(const QString &key, const QVariant &value)> write;
		};
		/** "!join CODE" of a viewer: as ViewerQueueHost::JoinProof has it, `account` telling the platforms apart. */
		struct Join
		{
			QString code, account, login, name;
			QStringList badges;
		};
		/** Sends a text into a platform's chat; `done` gets an empty text, or what went wrong. */
		using Sender = std::function<void(const QString &text, std::function<void(const QString &problem)> done)>;

		/** What the voice says, in pieces as it is heard: 16 bit stereo at `gain`; `streamed`: the viewers hear it too. */
		using VoiceSink = std::function<void(const int16_t *pcm, size_t frames, int rate, float gain, bool streamed)>;

		explicit StreamChat(Keep keep, QObject *parent = nullptr);
		~StreamChat() override;

		QObject *valuesObject() { return &map; }
		QVariantList messages() const;
		/** Every platform's, whatever the window shows (the companion). */
		QVariantList All() const;
		QString from() const { return shown_from; }
		void setFrom(const QString &from);
		QVariantMap counts() const;
		QVariantMap big() const;
		QVariantList platforms() const;
		QString problem() const { return last_problem; }
		QString voiceProblem() const;
		bool window() const { return window_open; }
		void setWindow(bool open);

		Q_INVOKABLE void set(const QString &key, const QVariant &value);
		/** Hides a message from the stream (the streamer still sees it), or shows it again. */
		Q_INVOKABLE void hide(const QString &key, bool on);
		/** Shows a message big on the stream; "" takes it away. */
		Q_INVOKABLE void showBig(const QString &key);
		Q_INVOKABLE void clear();
		/** Made-up messages of all three, one after the other, to try it with. */
		Q_INVOKABLE void test();
		/** Writes to the viewers, wherever the app can. */
		Q_INVOKABLE void send(const QString &text);

		/** An event of Twitch's (TwitchClient::Event). */
		void OnTwitchEvent(const QString &type, const QJsonObject &event);
		/** Twitch's login: whether its chat comes in, and how to write there (null: not allowed yet). */
		void SetTwitch(bool on, bool connecting, const QString &login, Sender sender);
		/** Somebody hosts or is live: TikNova is looked for. Off, nothing is asked. */
		void SetWanted(bool wanted);
		/** The alerts' blocked words, "word, another word". */
		void SetBlocked(const QString &words);
		/** The last messages a picture may show, as TwitchElements' data has them: at most `max`. */
		QVariantList Picture(int max) const;
		/** "!join CODE" is read somewhere now: Twitch's chat comes in, or another one's that may (the switch "join"). */
		bool ReadsJoins() const;
		bool Signs() const { return map.value(QStringLiteral("signs")).toBool(); }
		/** YouTube's or TikTok's viewers wrote in the last ten minutes: there is a stream, wherever it is made. */
		bool Elsewhere() const { return elsewhere.isActive(); }
		/** Where the voice that reads the chat (chatvoice.h) goes; without it nothing is read. */
		void SetVoiceSink(VoiceSink sink) { voice_sink = std::move(sink); }
		/** For tests: the voice, to give it another sound than the computer's. */
		ChatVoice *Voice() { return voice; }
		/** For tests: where TikNova is looked for first. */
		void SetTiknovaPort(int first, int count) { first_port = first; port_count = count; }

	signals:
		/** At most ten times a second, however busy the chat is. */
		void messagesChanged();
		void platformsChanged();
		void problemChanged();
		void windowChanged();
		void voiceProblemChanged();
		void valuesChanged();
		void Joined(const StreamChat::Join &join);
		/** A viewer wrote something (not the streamer): the chat's sound. */
		void Wrote();

	private:
		QJSValue Call(QJSValue on, const char *what, const QJSValueList &arguments) const;
		QJSValue Js(const QJsonObject &o) const;
		QJSValue SettingsJs() const;
		bool Take(const QJSValue &change);
		void Came(const QJSValue &message);
		void Changed();
		void Listen();
		void LookForTiknova(int port);
		void ListenTo(int port);
		void OnFeed();
		void SetTiknova(const QString &state);

		Keep keep;
		QQmlPropertyMap map;
		QString blocked;
		mutable QJSEngine engine;
		QJSValue parse;
		QJSValue module;
		QJSValue chat;
		/** Which messages the voice reads (chat.js, ReadAloud). */
		QJSValue aloud;
		ChatVoice *voice;
		VoiceSink voice_sink;
		QString shown_from = QStringLiteral("all");
		QTimer soon;
		QTimer elsewhere;
		QString last_problem;

		bool twitch_on = false, twitch_connecting = false;
		QString twitch_login;
		Sender twitch_sender;

		bool wanted = false, window_open = false;
		int first_port = 5000, port_count = 40;
		QNetworkAccessManager *network;
		QPointer<QNetworkReply> feed;
		QByteArray feed_buffer;
		QString tiknova = QStringLiteral("off");
		QTimer look_timer;

		mutable bool messages_fresh = false;
		mutable QVariantList messages_cache;
};

#endif // CHIAKI_STREAMCHAT_H
