// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CLIPS_H
#define CHIAKI_CLIPS_H

#include "clippieces.h"
#include "cliprender.h"

#include <QElapsedTimer>
#include <QJSValue>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWaitCondition>

#include <SDL.h>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

class Settings;
class StreamSession;
class ClipEditor;

/**
 * Clips in the app: saving one of the last seconds, the ones kept (a few, on this computer only, until
 * their video is made or they are removed), and opening one to cut it and make its video (ClipEditor,
 * ClipDialog.qml).
 */
class Clips : public QObject
{
	Q_OBJECT
	/** The setting: keep the last seconds while one plays. */
	Q_PROPERTY(bool wanted READ wanted WRITE setWanted NOTIFY wantedChanged)
	/** How many, and the ones to choose from (coplay/clip.h). Changed while one plays, it counts from then on. */
	Q_PROPERTY(int seconds READ seconds WRITE setSeconds NOTIFY wantedChanged)
	Q_PROPERTY(QList<int> lengths READ lengths CONSTANT)
	/** The ones kept, the newest first: {id, game, made, seconds, people, thumb}. */
	Q_PROPERTY(QVariantList kept READ kept NOTIFY keptChanged)
	/** What is played now, as the window knows it (Main.qml): the next clip's game. */
	Q_PROPERTY(QString game MEMBER game_now NOTIFY gameChanged)
	/** A clip is being put away. */
	Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
	/**
	 * web/js/clip/scene.js for the window (ClipDialog.qml), in the window's own JavaScript engine. QML's import takes
	 * modules whose names end in .mjs only (Qt 6.9), and the page's files name each other .js.
	 */
	Q_PROPERTY(QJSValue scene READ scene CONSTANT)

	public:
		/** As many are kept; the oldest goes when there is another. */
		static constexpr int kKept = 10;
		/** And no more than this together: ten long ones would be several gigabytes. The newest always stays. */
		static constexpr qint64 kKeptBytes = 2ll * 1024 * 1024 * 1024;
		/** How many of the files stay, the newest first. */
		static int Staying(const QList<qint64> &sizes);

		explicit Clips(Settings *settings, QObject *parent = nullptr);
		~Clips();

		void SetSettings(Settings *new_settings);
		/** The running session, or null. */
		void SetSession(StreamSession *session);

		bool wanted() const;
		void setWanted(bool on);
		int seconds() const;
		void setSeconds(int seconds);
		QList<int> lengths() const;
		/** "30 seconds", "2 minutes". */
		Q_INVOKABLE QString words(int seconds) const;
		QVariantList kept() const { return list; }
		bool saving() const { return busy > 0; }
		QJSValue scene() const;

		/**
		 * Keeps the last seconds as a clip and tells everybody in the session. Answers at once with the
		 * seconds it has, 0 when there is nothing to keep (saveFailed() says why); saved() comes when it is on disk.
		 */
		Q_INVOKABLE int save();
		Q_INVOKABLE void remove(const QString &id);
		/** One of the kept ones to cut; owned by the caller's page (deleted with close()). Null if its file is gone. */
		Q_INVOKABLE ClipEditor *open(const QString &id);
		/** Where the nameplates, emotes and entrances come from that clips show (CollectClipArt()); asked on this thread. */
		using ArtSource = std::function<std::shared_ptr<const ClipArt>(const ClipNeeds &)>;
		void SetArtSource(ArtSource source) { art_source = std::move(source); }
		std::shared_ptr<const ClipArt> Art(const ClipNeeds &needs) const { return art_source ? art_source(needs) : nullptr; }
		/** A video's folder in the system's file manager. */
		Q_INVOKABLE void showFolder(const QUrl &file);

	signals:
		void wantedChanged();
		void gameChanged();
		void keptChanged();
		void savingChanged();
		void saved(const QVariantMap &clip);
		void saveFailed(const QString &why);
		/** There is more of it now: something was fetched. */
		void artChanged();

	private:
		QString Folder() const;
		/** The chosen length, for what is kept from now on. */
		void SetLength();
		void ReadKept();
		void Tidy();

		Settings *settings;
		QPointer<StreamSession> session;
		QVariantList list;
		QString game_now;
		int busy = 0;
		QElapsedTimer last_save;
		ArtSource art_source;
};

/** One clip open to be cut: playing it, what is in it, making its video. Draws on a thread of its own. */
class ClipEditor : public QObject
{
	Q_OBJECT
	Q_PROPERTY(QString id READ id CONSTANT)
	Q_PROPERTY(QString game READ game CONSTANT)
	/** "Nova, Leo and Mia": who was there besides oneself. */
	Q_PROPERTY(QString people READ people CONSTANT)
	Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
	/** Why it cannot be shown, in words. */
	Q_PROPERTY(QString problem READ problem NOTIFY readyChanged)
	/** All in milliseconds from the clip's beginning. */
	Q_PROPERTY(int length READ length NOTIFY readyChanged)
	Q_PROPERTY(int from READ from WRITE setFrom NOTIFY cutChanged)
	Q_PROPERTY(int to READ to WRITE setTo NOTIFY cutChanged)
	Q_PROPERTY(int position READ position NOTIFY positionChanged)
	Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
	/**
	 * What the clip shows: web/js/clip/scene.js usualLook() as JSON, all of it. The window works on it with
	 * scene.js's own functions; keepLook() text of it goes into keep(), for the next clip. savedLook: that of last time.
	 */
	Q_PROPERTY(QString look READ look WRITE setLook NOTIFY lookChanged)
	Q_PROPERTY(QString savedLook READ savedLook CONSTANT)
	/** scene.js ClipOver's `info` without the presses, as JSON: for the window's own questions (where is what). */
	Q_PROPERTY(QString info READ info NOTIFY readyChanged)
	/** Everybody in it, oneself first: {slot, name, self, plate, avatar (a data: address), cam, pad, voice: whether there is one}. */
	Q_PROPERTY(QVariantList players READ players NOTIFY readyChanged)
	/** The small controltogether.com: only a supporter may leave it out. */
	Q_PROPERTY(bool mayLeaveOutMark READ mayLeaveOutMark CONSTANT)
	/** Small pictures along the clip, and one of each upright layout, as data: addresses. */
	Q_PROPERTY(QStringList strip READ strip NOTIFY stripChanged)
	Q_PROPERTY(QStringList layouts READ layouts NOTIFY layoutsChanged)
	/** 0 to 1 while the video is made, -1 otherwise. */
	Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
	/** What to call the video's file, with a folder to begin in. */
	Q_PROPERTY(QUrl suggestedFile READ suggestedFile NOTIFY lookChanged)

	public:
		ClipEditor(const QString &id, const QString &path, Settings *settings, Clips *clips);
		~ClipEditor();

		QString id() const { return clip_id; }
		QString game() const;
		QString people() const;
		bool ready() const { return is_ready; }
		QString problem() const { return why; }
		int length() const;
		int from() const { return cut_from; }
		int to() const { return cut_to; }
		void setFrom(int ms);
		void setTo(int ms);
		int position() const { return at; }
		bool playing() const { return runs; }
		QString look() const { return look_json; }
		QString savedLook() const;
		void setLook(const QString &json);
		QString info() const { return info_json; }
		QVariantList players() const { return player_list; }
		bool mayLeaveOutMark() const { return supporter; }
		QStringList strip() const { return strip_pictures; }
		QStringList layouts() const { return layout_pictures; }
		double progress() const { return made; }
		QUrl suggestedFile() const;

		Q_INVOKABLE void play();
		Q_INVOKABLE void pause();
		Q_INVOKABLE void seek(int ms);
		/** The choices the next clip begins with. */
		Q_INVOKABLE void keep(const QString &choices);
		/** Makes the video into this file: videoDone() or videoFailed(). */
		Q_INVOKABLE void makeVideo(const QUrl &file);
		Q_INVOKABLE void stopVideo();
		/** The page is closed: everything stops, and this goes. */
		Q_INVOKABLE void close();

		QImage Image() const { return image; }

	signals:
		void readyChanged();
		void cutChanged();
		void positionChanged();
		void playingChanged();
		void lookChanged();
		void stripChanged();
		void layoutsChanged();
		void progressChanged();
		void imageChanged();
		void videoDone(const QUrl &file);
		void videoFailed(const QString &why);

	private:
		/** What the drawing thread is to do next: only the newest of each counts. */
		struct Wish
		{
			uint32_t ms = 0;
			uint32_t from_ms = 0;
			QString look;
			QSize size;
			bool due = false;
			bool sound = false;
			std::shared_ptr<const ClipArt> art;
		};

		void Work(QString path);
		void Opened(std::shared_ptr<const coplay::Clip> clip, const QString &problem, const QString &info);
		void Show();
		/** What this clip is drawn with, asked for anew when it needs something else or more of it came. */
		void CollectArt(bool anew);
		/** The sound mixed for the look of now, unless it is already. */
		void WantSound();
		void Tick();
		void StartSound();
		void StopSound();

		QString clip_id;
		Settings *settings;
		bool supporter = false;
		std::shared_ptr<const coplay::Clip> clip;
		bool is_ready = false;
		QString info_json;
		QVariantList player_list;
		QString why;
		int cut_from = 0;
		int cut_to = 0;
		int at = 0;
		bool runs = false;
		int run_from = 0;
		QElapsedTimer run_clock;
		QTimer timer;
		Clips *clips;
		QString look_json;
		bool upright = false;
		ClipNeeds needs;
		std::shared_ptr<const ClipArt> art;
		QImage image;
		QStringList strip_pictures;
		QStringList layout_pictures;
		double made = -1;

		std::thread worker;
		QMutex mutex;
		QWaitCondition wake;
		Wish wish;
		bool quit = false;
		std::thread maker;
		std::atomic<bool> stop_making{false};

		SDL_AudioDeviceID speakers = 0;
		bool speakers_asked = false;
		std::vector<int16_t> sound;
		/** What of the look `sound` was mixed for, and what is asked for. */
		QString sound_for;
		QString sound_wanted;
};

/** Shows a ClipEditor's picture, fitted into it. */
class ClipView : public QQuickPaintedItem
{
	Q_OBJECT
	Q_PROPERTY(ClipEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)

	public:
		explicit ClipView(QQuickItem *parent = nullptr);
		ClipEditor *editor() const { return shown; }
		void setEditor(ClipEditor *editor);
		void paint(QPainter *painter) override;

	signals:
		void editorChanged();

	private:
		QPointer<ClipEditor> shown;
};

#endif // CHIAKI_CLIPS_H
