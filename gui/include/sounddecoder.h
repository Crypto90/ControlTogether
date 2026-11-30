// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SOUNDDECODER_H
#define CHIAKI_SOUNDDECODER_H

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

/**
 * Sound files for the live stream: the app's own alert sounds and scene music (FLAC, in its
 * resources), the player's own files (MP3, Ogg Vorbis or Opus, FLAC, WAV, AAC/M4A) and the
 * room's music player's, decoded with
 * FFmpeg into 48 kHz stereo 16 bit, the format of the stream's mix (livestream.h).
 */
namespace sound {

constexpr int kRate = 48000;

/** Samples, two channels interleaved, 48 kHz. */
using Pcm = std::vector<int16_t>;

/** What a music file says about itself (the room's music player, roommusicfiles.h). */
struct Tags
{
	QString title;
	QString artist;
	QString album;
	/** The track's number on its album and the disc's, 0 where not said: for a folder's order. */
	int track = 0;
	int disc = 0;
	int64_t duration_ms = 0;
	/** The picture in it (JPEG or PNG, as stored), empty without one. */
	QByteArray cover;
};

/** Reads the tags of a file on disk without decoding its sound; false if it is no sound file this app reads. */
bool ReadTags(const QString &path, Tags *out);

/** A whole file at once: for the short sounds and the app's own loops. */
bool DecodeAll(const QByteArray &file, Pcm *out, QString *error = nullptr);

/**
 * A file read piece by piece, for music of any length: either bytes (the app's own) or a
 * file on disk. Read() hands out the next samples and 0 at the end; Rewind() starts over,
 * sample-exact for FLAC and WAV, which makes a seamless loop.
 */
class Stream
{
	public:
		explicit Stream(const QByteArray &file);
		explicit Stream(const QString &path);
		~Stream();
		Stream(const Stream &) = delete;
		Stream &operator=(const Stream &) = delete;

		bool Open(QString *error = nullptr);
		/** Up to `frames` frames (two samples each) into out; 0 at the end or on an error. */
		size_t Read(int16_t *out, size_t frames);
		bool Rewind();
		/** Goes to about `ms` from the start (the music player's position); false if the file cannot. */
		bool Seek(int64_t ms);
		/** How long it plays, in milliseconds; 0 if the file does not say. After Open(). */
		int64_t DurationMs() const;

	private:
		struct Impl;
		std::unique_ptr<Impl> d;
};

} // namespace sound

#endif // CHIAKI_SOUNDDECODER_H
