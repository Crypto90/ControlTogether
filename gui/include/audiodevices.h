// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_AUDIODEVICES_H
#define CHIAKI_AUDIODEVICES_H

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include <SDL.h>

#include <functional>

/**
 * Opening and closing sound devices away from the main thread.
 *
 * Opening a microphone can take as long as the user takes to answer a permission prompt
 * (Windows' or a security program's, Norton's for one). SDL 3 on Windows opens and closes
 * every device on one thread of its own, so while a microphone waits there, so does every
 * other open and close, speakers included. On the main thread that froze the app.
 *
 * Here all of that runs on one thread of the app's own, in the order asked. The main thread
 * never waits for it.
 */
namespace AudioDevices
{
	/** Runs task on the sound device thread, after every task posted before it. Any thread. */
	void Post(std::function<void()> task);

	/** Closes the device on the sound device thread. 0 is ignored. Any thread. */
	void Close(SDL_AudioDeviceID device);

	/**
	 * For trying things out: with PSRPT_TEST_SLOW_AUDIO_MS set, every open first waits that
	 * long, as one waiting for a permission prompt would. Call it before opening.
	 */
	void TestDelay();

	/** Runs task on the main thread, from any thread. Dropped once the app is quitting. */
	void ToMain(std::function<void()> task);

	struct Opened
	{
		SDL_AudioDeviceID device = 0; // 0: could not be opened
		SDL_AudioSpec obtained = {};
		/** The named device could not be opened, the default one was. */
		bool fell_back = false;
		/** Why the named device could not be opened (fell_back), or why none could (device 0). */
		QString error;
		/** How long the open took. */
		qint64 ms = 0;
	};

	/**
	 * Opens a device without a callback (SDL_QueueAudio / SDL_DequeueAudio), paused: name, or
	 * the default one if name is empty or cannot be opened. done gets it on the main thread and
	 * owns it from then on. If guard is gone by then, the device is closed instead.
	 */
	void OpenQueued(const QString &name, bool capture, const SDL_AudioSpec &spec, QObject *guard,
		std::function<void(const Opened &)> done);
}

#endif // CHIAKI_AUDIODEVICES_H
