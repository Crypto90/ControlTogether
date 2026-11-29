// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "audiodevices.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QtGlobal>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace
{

class Worker
{
	public:
		Worker()
		{
			// Never joined: when the app quits while a device still waits for a prompt,
			// quitting must not wait for it too
			std::thread([this]() { Run(); }).detach();
		}

		void Post(std::function<void()> task)
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				tasks.push_back(std::move(task));
			}
			wake.notify_one();
		}

	private:
		void Run()
		{
			for(;;)
			{
				std::function<void()> task;
				{
					std::unique_lock<std::mutex> lock(mutex);
					wake.wait(lock, [this]() { return !tasks.empty(); });
					task = std::move(tasks.front());
					tasks.pop_front();
				}
				task();
			}
		}

		std::mutex mutex;
		std::condition_variable wake;
		std::deque<std::function<void()>> tasks;
};

Worker &TheWorker()
{
	// Never destroyed, as its thread never ends
	static Worker *worker = new Worker;
	return *worker;
}

}

namespace AudioDevices
{

void Post(std::function<void()> task)
{
	TheWorker().Post(std::move(task));
}

void Close(SDL_AudioDeviceID device)
{
	if(!device)
		return;
	Post([device]() { SDL_CloseAudioDevice(device); });
}

void TestDelay()
{
	static const int ms = qEnvironmentVariableIntValue("PSRPT_TEST_SLOW_AUDIO_MS");
	if(ms > 0)
		std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

void ToMain(std::function<void()> task)
{
	QCoreApplication *app = QCoreApplication::instance();
	if(!app)
		return;
	QMetaObject::invokeMethod(app, std::move(task), Qt::QueuedConnection);
}

void OpenQueued(const QString &name, bool capture, const SDL_AudioSpec &spec, QObject *guard,
	std::function<void(const Opened &)> done)
{
	SDL_AudioSpec want = spec;
	want.callback = nullptr;
	want.userdata = nullptr;
	QPointer<QObject> alive(guard); // only looked at on the main thread
	Post([name = name.toUtf8(), capture, want, alive, done = std::move(done)]() mutable {
		QElapsedTimer timer;
		timer.start();
		TestDelay();
		Opened opened;
		const int iscapture = capture ? 1 : 0;
		opened.device = SDL_OpenAudioDevice(name.isEmpty() ? nullptr : name.constData(), iscapture, &want, &opened.obtained, 0);
		if(!opened.device && !name.isEmpty())
		{
			opened.error = QString::fromUtf8(SDL_GetError());
			opened.device = SDL_OpenAudioDevice(nullptr, iscapture, &want, &opened.obtained, 0);
			opened.fell_back = opened.device != 0;
		}
		if(!opened.device)
			opened.error = QString::fromUtf8(SDL_GetError());
		opened.ms = timer.elapsed();
		ToMain([alive, opened, done = std::move(done)]() {
			if(!alive)
			{
				Close(opened.device);
				return;
			}
			done(opened);
		});
	});
}

}
