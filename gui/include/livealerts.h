// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVEALERTS_H
#define CHIAKI_LIVEALERTS_H

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QQmlPropertyMap>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <deque>
#include <memory>
#include <vector>

class Settings;
class LiveScenes;
class QObject;

/**
 * Alerts for the live stream (Chiaki.alerts): whatever Twitch tells about the channel
 * (twitch.h) as a card over the game, one after the other, never two at once, with
 * "N more coming up". Each kind (follow, sub, resub, gift subs, bits, raid, channel
 * points, hype train, poll, prediction, goal, charity, shoutout, ad break) can be
 * switched off, has its own sound, volume, time on screen and a minimum (bits from 100,
 * say), and a Test. With an upright picture for phones in the stream (livecontroller.h) each kind
 * says which picture it shows on, and is heard there: Twitch's need not come up on TikTok.
 *
 * Shown in the app's own live stream (StreamView's live overlay), on the streamer's own
 * screen if wanted, and for OBS as /alerts of the overlay server; the sound goes into
 * the live stream and is played here as well. Names and messages come from viewers:
 * they are plain text, cut short, and blocked words are hidden.
 */
class LiveAlerts : public QObject
{
	Q_OBJECT
	Q_PROPERTY(QObject *values READ valuesObject CONSTANT)
	/** Each kind: {id, name, what, hasMin, minName}. */
	Q_PROPERTY(QVariantList kinds READ kinds CONSTANT)
	/** The alert on the wide picture now, empty when there is none; see Make(). */
	Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
	/** 0..1: how much of its time the current alert has left. */
	Q_PROPERTY(qreal left READ left NOTIFY leftChanged)
	Q_PROPERTY(int waiting READ waiting NOTIFY currentChanged)
	/** The next few waiting: {initial, color, icon, face}. */
	Q_PROPERTY(QVariantList next READ next NOTIFY currentChanged)
	/** The same for the upright picture. */
	Q_PROPERTY(QVariantMap currentUpright READ currentUpright NOTIFY currentChanged)
	Q_PROPERTY(qreal leftUpright READ leftUpright NOTIFY leftChanged)
	Q_PROPERTY(int waitingUpright READ waitingUpright NOTIFY currentChanged)
	Q_PROPERTY(QVariantList nextUpright READ nextUpright NOTIFY currentChanged)
	/** Whether one is up on any picture, and how many are up or waiting (the stream menu). */
	Q_PROPERTY(bool showing READ showing NOTIFY currentChanged)
	Q_PROPERTY(int pending READ pending NOTIFY currentChanged)
	Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY currentChanged)
	/**
	 * How the cards look and move, the active look's (docs/stream-scenes.md, "Alerts in a look")
	 * or the app's own, the same for StreamAlert.qml and the OBS page: {look (a look is on),
	 * entrance, particles, particleColors (1 to 4), glow, speed, shake, card (the card's colours
	 * by what they colour: panel, ink, frame, ...), lookName, lookSounds (the kinds, and "chat",
	 * whose "app" sound is the look's own)}.
	 */
	Q_PROPERTY(QVariantMap style READ style NOTIFY styleChanged)
	/** Whether a preview's sound plays now (hearEmote(), hearEntrance()): its button says Stop meanwhile. */
	Q_PROPERTY(bool hearing READ hearing NOTIFY hearingChanged)

	public:
		LiveAlerts(Settings *settings, LiveScenes *scenes, QObject *parent = nullptr);
		~LiveAlerts() override;

		QObject *valuesObject() { return &map; }
		QVariantList kinds() const;
		QVariantMap current() const { return lanes[0].shown; }
		qreal left() const { return Left(0); }
		int waiting() const { return Waiting(0); }
		QVariantList next() const { return Coming(0); }
		QVariantMap currentUpright() const { return lanes[1].shown; }
		qreal leftUpright() const { return Left(1); }
		int waitingUpright() const { return Waiting(1); }
		QVariantList nextUpright() const { return Coming(1); }
		bool showing() const { return !lanes[0].shown.isEmpty() || !lanes[1].shown.isEmpty(); }
		int pending() const;
		/** Whether the stream has an upright picture at all (a place that takes it): without one, all show on the wide one. */
		void SetUpright(bool there);
		bool paused() const { return is_paused; }
		QVariantMap style() const { return look_style; }
		void setPaused(bool paused);

		Q_INVOKABLE void set(const QString &key, const QVariant &value);
		Q_INVOKABLE void test(const QString &kind);
		Q_INVOKABLE void skip();
		Q_INVOKABLE void clear();
		/** Asks for an own sound file for a kind (WAV, FLAC, MP3 or Ogg). */
		Q_INVOKABLE void chooseSoundFile(const QString &kind);
		/** Plays a kind's sound here once, at its level now (after moving its slider). "chat": the chat sound. */
		Q_INVOKABLE void preview(const QString &kind);
		/** A short sound of the app's own (":/sounds/turn-soon.flac") on this computer only, at volume 0..100. */
		void PlayHere(const QString &resource, int volume);
		/** "app", "none" or the own file: what a kind sounds like. */
		Q_INVOKABLE void setSound(const QString &kind, const QString &sound);

		/** An EventSub notification (TwitchClient::Event). */
		void OnTwitchEvent(const QString &type, const QJsonObject &event);
		/** A viewer wrote in one of the chats (StreamChat::Wrote): the chat's sound. */
		void OnStreamChat() { OnChatMessage(); }
		/** The words to hide, "word, another word". */
		QString Blocked() const { return map.value(QStringLiteral("blocked")).toString(); }
		/** The alert as data for the OBS page (/alerts). */
		QByteArray PageJson() const { return page_json; }
		/**
		 * The sound of a kind ("chat": the chat sound), for the OBS page; type: its media type. The
		 * app's own is the active look's where it has one; an own file or "none" always win.
		 */
		QByteArray SoundFile(const QString &kind, QByteArray *type = nullptr) const;
		/**
		 * A file of the active look's alert skin, for the OBS page (/alerts/skin/<name>): only the
		 * skin's own names (scenepacks.h), "font" for its font; type: its media type. Empty with none.
		 */
		QByteArray SkinFile(const QString &name, QByteArray *type) const;
		/**
		 * A chat message came in (the room's or Twitch's), not one of the streamer's own: the
		 * chat sound, here and, if wanted, on the stream; at most one every 1.5 s.
		 */
		void OnChatMessage();
		/** A message of the room's chat (StreamSession::coplayChatMessage): others' only. */
		void OnRoomChat(const QVariantMap &message);
		/**
		 * Somebody's emote in the session, ours too (StreamSession::coplayEmote): its sound here
		 * (web/sounds/emotes/<pack>/<id>.mp3), unless emote sounds are off (Settings::GetCoPlayEmoteSounds()).
		 */
		void OnEmote(const QVariantMap &emote);
		/** Where the premium emote packs' sounds are (the free pack's are the app's own). */
		void SetEmotes(class LiveEmotes *e) { emotes = e; }
		/**
		 * Somebody arrived (EntranceView in StreamHud.qml): their entrance's sound here, as quiet as the
		 * emotes' and off with them (Settings::GetCoPlayEmoteSounds()).
		 */
		Q_INVOKABLE void playEntrance(const QString &entrance);
		/** Where the premium entrances' sounds are (Pop in's is the app's own). */
		void SetEntrances(class LiveEntrances *e) { entrances = e; }
		/**
		 * Sound in the previews of premium pieces, only when asked (the shop's Hear it, New this week's speaker, a pack
		 * or an entrance chosen under Your style, an emote tapped; web/js/hearing.js on the page): an emote's or an
		 * entrance's own sound, one at a time (the one before stops), as loud as in a session, and only while the
		 * emote sounds are on. A polite one plays only when none does (an emote over an entrance waits its turn).
		 * Whether it plays (false: the sounds are off, or its file is not here yet).
		 */
		Q_INVOKABLE bool hearEmote(const QString &pack, const QString &emote, bool polite = false);
		Q_INVOKABLE bool hearEntrance(const QString &entrance, bool polite = false);
		/** Stops a preview's sound (its window or page closed, Stop). */
		Q_INVOKABLE void stopHearing();
		bool hearing() const { return is_hearing; }
		/** A viewer's text made safe to show: one line, no control characters, blocked words hidden, at most max. */
		QString Clean(const QString &text, int max) const;

	signals:
		void currentChanged();
		void hearingChanged();
		void leftChanged();
		void valuesChanged();
		void styleChanged();

	private:
		class LiveEmotes *emotes = nullptr;
		class LiveEntrances *entrances = nullptr;
		/** A sound in the cache, decoded once; empty when it cannot be played. */
		std::shared_ptr<const std::vector<int16_t>> Decoded(const QString &key, const QByteArray &mp3);
		struct Alert
		{
			QVariantMap data;
			QString kind;
			/** The pictures it shows on (alertlanes.h). */
			int where = 1;
		};
		/** What one picture shows now: 0 the wide one, 1 the upright one. */
		struct Lane
		{
			QVariantMap shown;
			qint64 since_ms = 0;
			qint64 for_ms = 0;
		};

		void Store(const QString &key, const QVariant &value);
		void Push(const QString &kind, QVariantMap data);
		/** Starts what may start now: the first waiting for each picture that shows none. */
		void Next();
		void Tick();
		int Where(const QString &kind) const;
		qreal Left(int lane) const;
		int Waiting(int lane) const;
		QVariantList Coming(int lane) const;
		void UpdatePage();
		/** here: also on this computer; stream: into the stream, for the places that take these pictures (alertlanes.h; 0: no). */
		void PlaySound(const QString &kind, bool here, int stream);
		/** The kind's level now, 0..100, with the master level and mute. */
		int Level(const QString &kind) const;
		bool Held() const;
		/** The active look's alerts (LiveScenes::look()): style, colours and sounds, anew when it changes. */
		void LoadLook();
		/** A kind's colours into an alert: the look's for it, or the app's own. */
		void Dress(QVariantMap &d) const;
		/** The look's skin into the style: where its files are, its font loaded for the alerts. */
		void LoadSkin(const QVariantMap &look, QVariantMap &style);

		Settings *settings;
		QPointer<LiveScenes> scenes;
		QQmlPropertyMap map;
		std::deque<Alert> queue;
		Lane lanes[2];
		bool has_upright = false;
		bool is_paused = false;
		QTimer timer;
		quint64 serial = 0;
		QByteArray page_json;
		QVariantMap look_style;
		/** The look's colours by kind ({kind: [colour, second, label]}) and its sounds ({sound: path}). */
		QVariantMap look_kinds;
		/** The skin's words for the kinds' labels; its folder; its font (QFontDatabase), -1 with none. */
		QVariantMap look_titles;
		QString skin_dir;
		int skin_font_id = -1;
		QVariantMap look_sounds;
		QByteArray look_key;
		/** Decoded sounds, 48 kHz stereo. */
		QHash<QString, std::shared_ptr<const std::vector<int16_t>>> sound_cache;
		/** Plays on this computer (Qt Multimedia); null without it. */
		QObject *local = nullptr;
		bool is_hearing = false;
		/** Plays a preview's sound (decoded) at the session's level, as hearEmote() and hearEntrance() say. */
		bool Hear(const std::shared_ptr<const std::vector<int16_t>> &pcm, bool polite);
		qint64 chat_sound_ms = 0;
		/** Chat sounds that went to the stream, for the OBS page to play each once. */
		int chat_count = 0;
		/** The next alert shown was a Test: its sound plays here too. */
		bool test_next = false;
		/** The last level a hype train told about: progress only alerts at a new level. */
		int hype_level = 0;
};

#endif // CHIAKI_LIVEALERTS_H
