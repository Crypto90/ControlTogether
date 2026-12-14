// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_GAMENIGHT_H
#define CHIAKI_GAMENIGHT_H

#include <coplay/highlights.h>

#include <QAtomicInteger>
#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QVariantMap>

#include <deque>
#include <memory>
#include <vector>

/**
 * Your game night (docs/supporters.md "Your game night"), as the page's web/js/gamenight.js does it:
 * while a session runs, its best moments (coplay/highlights.h) with a picture of the game for each,
 * and one of the game as it was; when it ends after a good while with somebody, the pictures to
 * offer (GameNight.qml, GameNightCard.qml). It outlives each session (a reconnect goes on with the
 * same evening): Main.qml starts it with the evening and finishes or drops it at the end.
 * Everything stays in memory, and goes nowhere unless the player saves or copies a picture.
 */
class GameNight : public QObject
{
	Q_OBJECT
	Q_PROPERTY(bool running READ running NOTIFY changed)

	public:
		explicit GameNight(QObject *parent = nullptr);

		/** A player in a half second (StreamSession): who, how loud, buttons pressed, whether with a controller. */
		struct Seen
		{
			uint32_t id = 0;
			QString name;
			double voice = 0;
			uint32_t presses = 0;
			bool controller = false;
		};

		bool running() const { return active; }

		/** Every half second of a session (the session's thread): who is there, the emotes sent. */
		void Sample(const std::vector<Seen> &players, const std::vector<coplay::Highlights::Emote> &emotes);
		/**
		 * Whether a picture of the game is wanted now (the frame thread asks, QmlBackend): about once a
		 * second while the evening runs.
		 */
		bool TakeFrameRequest() { return frame_wanted.fetchAndStoreRelaxed(0) != 0; }
		/** The picture asked for: a JPEG about 960 pixels wide (any thread; kept on this object's). */
		void AddFrame(const QByteArray &jpeg);

		/** The evening starts (a fresh session; not a reconnect): the last one's pictures go. */
		Q_INVOKABLE void start();
		/**
		 * The evening is over: its pictures to offer, {minutes, gameFrame (a data: address or ""), moments:
		 * [{kind, minute, words, frame, rank}] (the best three first, the rest after them), numbers:
		 * {lengthMs, curve, laughs, longestQuietMs, players: [{id, name, talkMs, presses, emotes, loudest}]}},
		 * or empty when it was not running.
		 */
		Q_INVOKABLE QVariantMap finish();
		/** The evening is over and was too short, or alone: nothing is kept. */
		Q_INVOKABLE void discard();
		/** A picture (an ItemGrabResult's image) onto the clipboard. */
		Q_INVOKABLE bool copyPicture(const QVariant &image);
		/** "Nova lost it", "Everybody laughed": a moment's words, with the name it is about. */
		static QString MomentWords(const QString &kind, const QString &name);

	signals:
		void changed();

	private:
		struct Frame
		{
			qint64 at = 0;
			QByteArray jpeg;
		};
		void KeepFrame(uint32_t id, qint64 at);

		bool active = false;
		QElapsedTimer clock;
		qint64 last_frame_ask = -1000000;
		qint64 game_frame_at = 0;
		QAtomicInteger<int> frame_wanted = 0;
		std::unique_ptr<coplay::Highlights> highlights;
		std::deque<Frame> ring;
		QHash<uint32_t, QByteArray> frames;
		QByteArray game_frame;
		QHash<uint32_t, QString> names;
};

#endif // CHIAKI_GAMENIGHT_H
