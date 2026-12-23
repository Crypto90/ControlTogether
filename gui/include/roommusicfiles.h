// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_ROOMMUSICFILES_H
#define PSRPT_ROOMMUSICFILES_H

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace sound { class Stream; }

/**
 * The host's own music for the room (docs/room-music.md, "Your own music"): music files played one
 * after the other, in real time, and handed out as the room's music: Opus frames as a shared
 * program's sound is (PcProgramSound), so every player hears it with their own Music volume, lower
 * while somebody talks, and switches it off for themselves. Which track plays, its tags and its
 * cover go to the room as coplay::MusicNow.
 *
 * The list, the controls and the tags live on the GUI thread; the sound comes from a thread of its
 * own that reads the current file 20 ms at a time.
 */
class RoomMusicFiles : public QObject
{
	Q_OBJECT

	public:
		struct Track
		{
			/** Another number for each entry of the list (the same file twice is two entries). */
			quint64 id = 0;
			QString path;
			/** Its tag, or the file's name without its ending until the tags are read. */
			QString title;
			QString artist;
			QString album;
			qint64 duration_ms = 0;
			/** Its picture for MusicCoverProvider ("image://musiccover/<cover>"), empty without one. */
			QString cover;
			int track = 0;
			int disc = 0;
			bool read = false;
		};

		struct Callbacks
		{
			/** One Opus frame (960 samples, stereo, 48 kHz), on the sound's thread. */
			std::function<void(const uint8_t *data, size_t size)> on_opus;
			/** The same before it is encoded, 16-bit stereo at 48 kHz (for live streams), on the sound's thread. */
			std::function<void(const int16_t *samples, size_t frames)> on_samples;
		};

		static constexpr int kRepeatOff = 0;
		static constexpr int kRepeatAll = 1;
		static constexpr int kRepeatOne = 2;

		/** The endings of the files it plays ("mp3", "flac", …). */
		static QStringList Extensions();
		/** For a file dialog: "Music (*.mp3 *.flac …)". */
		static QString DialogFilter();
		/** The music files in a folder and below, in the order of their albums (disc, track, name). */
		static QStringList FilesIn(const QString &folder);

		explicit RoomMusicFiles(const Callbacks &callbacks, QObject *parent = nullptr);
		~RoomMusicFiles() override;

		/** Files and folders at the end of the list; `play`: the first of them starts now. */
		void Add(const QStringList &paths, bool play);
		void Play(int index);
		/** Pause and go on; with nothing chosen yet, the first track. */
		void SetPlaying(bool on);
		void Next();
		/** The start of this track, or the one before when it has only just begun. */
		void Previous();
		void Seek(qint64 ms);
		void Remove(int index);
		void Move(int from, int to);
		void Clear();
		void SetShuffle(bool on);
		void SetRepeat(int mode);

		const QVector<Track> &Tracks() const { return tracks; }
		/** The track that plays or is paused, -1 for none. */
		int Current() const { return current; }
		bool Playing() const { return playing; }
		bool Shuffle() const { return shuffle; }
		int Repeat() const { return repeat; }
		/** Where the current track is, in milliseconds. */
		qint64 PositionMs() const;
		/** Changes with each track started, also the same one again (coplay::MusicNow::track). */
		quint32 TrackNumber() const { return track_number; }
		/** The current track's cover as the room gets it: a JPEG of at most 320x320 and 48 KB; empty without. */
		QByteArray RoomCover() const;

	signals:
		/** Tracks added, removed or moved, or their tags read. */
		void ListChanged();
		/** Another track, playing or paused, a jump in its position, shuffle or repeat. */
		void StateChanged();

	private:
		void Run();
		/** Opens the track at `index` for the sound's thread; false if it cannot be played. */
		bool Open(int index, qint64 at_ms = 0);
		/** The track that comes after the current one, as shuffle and repeat say; -1 for none. */
		int Following() const;
		/** The sound's thread reached the end of the track. */
		void Ended();
		void ReadTags(const QVector<Track> &which);
		/** Called on the GUI thread with what ReadTags() found. */
		void TagsRead(const QVector<Track> &found, const QHash<QString, QByteArray> &room_covers);

		Callbacks callbacks;
		QVector<Track> tracks;
		quint64 next_id = 1;
		int current = -1;
		bool playing = false;
		bool shuffle = false;
		int repeat = kRepeatOff;
		quint32 track_number = 0;
		/** Shuffle: the entries played in this round, and the order they played in (for Previous). */
		QVector<quint64> played;
		QHash<QString, QByteArray> room_covers;

		// Shared with the sound's thread
		std::mutex sound_mutex;
		std::unique_ptr<sound::Stream> stream;
		bool paused = true;
		std::atomic<qint64> frames{0};
		std::atomic<bool> quit{false};
		std::thread thread;
};

/**
 * The covers of the room's music for QML: "image://musiccover/<id>". The host's are its files'
 * (RoomMusicFiles), a guest's the one the host sends ("room-<hash>").
 */
class MusicCoverProvider : public QQuickImageProvider
{
	public:
		MusicCoverProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
		QImage requestImage(const QString &id, QSize *size, const QSize &requested_size) override;

		/** At most kMost of them are kept, the ones shown last. */
		static void Set(const QString &id, const QImage &image);
		/**
		 * One of the player's own covers as the room gets it (a small JPEG): in a long list the large
		 * picture may have had to go, it is made from this one then. Kept until ForgetOwn().
		 */
		static void SetOwn(const QString &id, const QByteArray &jpeg);
		static bool Has(const QString &id);
		/** The session is over: what the others' music looked like. */
		static void ForgetRoom();
		/** The list is empty or gone: the player's own covers. */
		static void ForgetOwn();

		/** A cover of 640 x 640 takes 1.6 MB. */
		static constexpr int kMost = 32;
};

#endif // PSRPT_ROOMMUSICFILES_H
