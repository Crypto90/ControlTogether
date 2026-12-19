// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CLIPS_H
#define CHIAKI_CLIPS_H

#include "cliprender.h"

#include <QElapsedTimer>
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
#include <memory>
#include <thread>

class Settings;
class StreamSession;
class ClipEditor;

/**
 * The last seconds of the running session (docs/clips.md): the session's threads put every piece in as it
 * comes. It keeps nothing while clips are off or nothing plays.
 */
coplay::ClipBuffer &ClipPieces();

/**
 * Clips in the app: saving one of the last 30 seconds, the ones kept (a few, on this computer only, until
 * their video is made or they are removed), and opening one to cut it and make its video (ClipEditor,
 * ClipDialog.qml).
 */
class Clips : public QObject
{
	Q_OBJECT
	/** The setting: keep the last 30 seconds while one plays. */
	Q_PROPERTY(bool wanted READ wanted WRITE setWanted NOTIFY wantedChanged)
	/** The ones kept, the newest first: {id, game, made, seconds, people, thumb}. */
	Q_PROPERTY(QVariantList kept READ kept NOTIFY keptChanged)
	/** What is played now, as the window knows it (Main.qml): the next clip's game. */
	Q_PROPERTY(QString game MEMBER game_now NOTIFY gameChanged)
	/** A clip is being put away. */
	Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)

	public:
		/** As many are kept; the oldest goes when there is another. */
		static constexpr int kKept = 10;

		explicit Clips(Settings *settings, QObject *parent = nullptr);
		~Clips();

		void SetSettings(Settings *new_settings);
		/** The running session, or null. */
		void SetSession(StreamSession *session);

		bool wanted() const;
		void setWanted(bool on);
		QVariantList kept() const { return list; }
		bool saving() const { return busy > 0; }

		/**
		 * Keeps the last 30 seconds as a clip and tells everybody in the session. Answers at once with the
		 * seconds it has, 0 when there is nothing to keep (saveFailed() says why); saved() comes when it is on disk.
		 */
		Q_INVOKABLE int save();
		Q_INVOKABLE void remove(const QString &id);
		/** One of the kept ones to cut; owned by the caller's page (deleted with close()). Null if its file is gone. */
		Q_INVOKABLE ClipEditor *open(const QString &id);
		/** A video's folder in the system's file manager. */
		Q_INVOKABLE void showFolder(const QUrl &file);

	signals:
		void wantedChanged();
		void gameChanged();
		void keptChanged();
		void savingChanged();
		void saved(const QVariantMap &clip);
		void saveFailed(const QString &why);

	private:
		QString Folder() const;
		void ReadKept();
		void Tidy();

		Settings *settings;
		QPointer<StreamSession> session;
		QVariantList list;
		QString game_now;
		int busy = 0;
		QElapsedTimer last_save;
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
	/** 0 wide, 1 upright; an upright one's layout: 0 friends, 1 whole game, 2 game only. */
	Q_PROPERTY(int format READ format WRITE setFormat NOTIFY lookChanged)
	Q_PROPERTY(int layout READ layout WRITE setLayout NOTIFY lookChanged)
	Q_PROPERTY(bool cams READ cams WRITE setCams NOTIFY lookChanged)
	Q_PROPERTY(bool voices READ voices WRITE setVoices NOTIFY lookChanged)
	Q_PROPERTY(bool names READ names WRITE setNames NOTIFY lookChanged)
	/** The small controltogether.com: only a supporter may leave it out. */
	Q_PROPERTY(bool mark READ mark WRITE setMark NOTIFY lookChanged)
	Q_PROPERTY(bool mayLeaveOutMark READ mayLeaveOutMark CONSTANT)
	/** Which part of the game an upright clip shows, 0 to 1, where it cannot show all of it. */
	Q_PROPERTY(double focus READ focus WRITE setFocus NOTIFY lookChanged)
	Q_PROPERTY(bool focusMatters READ focusMatters NOTIFY lookChanged)
	Q_PROPERTY(bool hasCams READ hasCams NOTIFY readyChanged)
	Q_PROPERTY(bool hasVoices READ hasVoices NOTIFY readyChanged)
	/** Small pictures along the clip, and one of each upright layout, as data: addresses. */
	Q_PROPERTY(QStringList strip READ strip NOTIFY stripChanged)
	Q_PROPERTY(QStringList layouts READ layouts NOTIFY layoutsChanged)
	/** 0 to 1 while the video is made, -1 otherwise. */
	Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
	/** What to call the video's file, with a folder to begin in. */
	Q_PROPERTY(QUrl suggestedFile READ suggestedFile NOTIFY lookChanged)

	public:
		ClipEditor(const QString &id, const QString &path, Settings *settings, QObject *parent = nullptr);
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
		int format() const { return static_cast<int>(look.choice.format); }
		int layout() const { return static_cast<int>(look.choice.layout); }
		bool cams() const { return look.choice.cams; }
		bool voices() const { return with_voices; }
		bool names() const { return look.choice.names; }
		bool mark() const { return look.mark; }
		bool mayLeaveOutMark() const { return supporter; }
		double focus() const { return look.choice.focus; }
		bool focusMatters() const;
		bool hasCams() const { return cams_there; }
		bool hasVoices() const { return voices_there; }
		void setFormat(int format);
		void setLayout(int layout);
		void setCams(bool on);
		void setVoices(bool on);
		void setNames(bool on);
		void setMark(bool on);
		void setFocus(double focus);
		QStringList strip() const { return strip_pictures; }
		QStringList layouts() const { return layout_pictures; }
		double progress() const { return made; }
		QUrl suggestedFile() const;

		Q_INVOKABLE void play();
		Q_INVOKABLE void pause();
		Q_INVOKABLE void seek(int ms);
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
		struct Wish
		{
			uint32_t ms = 0;
			ClipLook look;
			QSize size;
			bool due = false;
		};

		void Work(QString path);
		void Opened(std::shared_ptr<const coplay::Clip> clip, const QString &problem);
		void Show();
		void LookChanged(bool sound = false);
		void Tick();
		void StartSound();
		void StopSound();

		QString clip_id;
		Settings *settings;
		bool supporter = false;
		std::shared_ptr<const coplay::Clip> clip;
		bool is_ready = false;
		bool cams_there = false;
		bool voices_there = false;
		QString why;
		int cut_from = 0;
		int cut_to = 0;
		int at = 0;
		bool runs = false;
		int run_from = 0;
		QElapsedTimer run_clock;
		QTimer timer;
		ClipLook look;
		bool with_voices = true;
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
		bool sound_voices = true;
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
