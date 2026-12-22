// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_PAGESOUNDS_H
#define CHIAKI_PAGESOUNDS_H

#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <SDL.h>

#include <string>
#include <vector>

/**
 * Plays what the browser sources on the streamer's own screen play (websources.h). The web engines themselves are
 * silent, so that the stream and this computer hear the same, at the same level.
 *
 * Each sound of a page has an output of its own while it comes, at its own rate; the system mixes them. It is opened
 * on the sound device thread (audiodevices.h) and closed once the page has been quiet for a while. Main thread.
 */
class PageSounds : public QObject
{
	Q_OBJECT

	public:
		explicit PageSounds(QObject *parent = nullptr);
		~PageSounds() override;

		/** 16 bit stereo; `device` as in the settings, empty for the system's own choice. */
		void Play(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain, const QString &device);
		/** All of it stops at once. */
		void Stop();

	private:
		struct Out
		{
			SDL_AudioDeviceID device = 0;
			int rate = 0;
			bool opening = false;
			bool failed = false;
			qint64 last_ms = 0;
			quint64 number = 0;
			/** What came while it was being opened. */
			std::vector<int16_t> waiting;
		};
		void Tidy();

		QHash<QByteArray, Out> outs;
		QTimer tidy;
		quint64 numbers = 0;
};

#endif // CHIAKI_PAGESOUNDS_H
