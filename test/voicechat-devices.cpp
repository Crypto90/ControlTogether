// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The voice chat's microphone and speakers, and the game sound, open on the sound device thread
// (audiodevices.h): opening a microphone can wait for a permission prompt, and the main thread
// must not wait with it. Here every open is made slow, as one waiting for a prompt is, and the
// voice chat is closed, asked again and deleted while its devices open. And what the overlay for OBS
// gets of the players' voices.
//
// It runs on SDL's dummy sound driver unless SDL_AUDIODRIVER says otherwise: no real device,
// and no permission prompt. Best built
// with -DPSRPT_TEST_ASAN=ON, so that a callback reaching a deleted voice chat shows.

#include "audiodevices.h"
#include "livestream.h"
#include "voicechat.h"

#include <opus/opus.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

// The voice chat hands what it hears to a live stream; nothing streams here
namespace live {
Engine &Engine::Get()
{
	alignas(Engine) static unsigned char storage[sizeof(Engine)];
	return *reinterpret_cast<Engine *>(storage);
}
void Engine::PushVoices(const int16_t *, size_t) {}
void Engine::PushOwnVoice(const int16_t *, size_t) {}
}

static int failures = 0;

#define CHECK(cond) do { \
	if(cond) std::printf("  ok    %s\n", #cond); \
	else { failures++; std::printf("  FAIL  %s (line %d)\n", #cond, __LINE__); } \
} while(0)

static void Wait(int ms)
{
	QEventLoop loop;
	QTimer::singleShot(ms, &loop, &QEventLoop::quit);
	loop.exec();
}

/** Until the sound device thread has done everything posted so far. */
static void Settle()
{
	std::atomic<bool> done{false};
	AudioDevices::Post([&done]() { done = true; });
	while(!done)
		QThread::msleep(5);
	Wait(20); // and what it then told the main thread
}

static const int kSlowMs = 600;

int main(int argc, char **argv)
{
	if(!qEnvironmentVariableIsSet("SDL_AUDIODRIVER"))
		qputenv("SDL_AUDIODRIVER", "dummy");
	qputenv("PSRPT_TEST_SLOW_AUDIO_MS", QByteArray::number(kSlowMs));
	QCoreApplication app(argc, argv);
	if(SDL_Init(SDL_INIT_AUDIO) < 0)
	{
		std::printf("SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	std::printf("sound driver: %s, every open takes %d ms longer\n", SDL_GetCurrentAudioDriver(), kSlowMs);
	QObject context;

	// How the main thread fares meanwhile: the longest gap between two 10 ms ticks
	QElapsedTimer since_tick;
	since_tick.start();
	qint64 longest_gap = 0;
	QTimer ticker;
	ticker.setInterval(10);
	QObject::connect(&ticker, &QTimer::timeout, [&]() {
		longest_gap = std::max(longest_gap, since_tick.restart());
	});
	ticker.start();

	std::printf("Opening returns at once, the outcome comes later\n");
	{
		VoiceChat voice(nullptr);
		voice.SetTap(true, false); // what the speakers play goes there too
		int mic_done = 0, speakers_done = 0;
		bool mic_ok = false, speakers_ok = false;
		QString error;
		QElapsedTimer took;
		took.start();
		const bool trying = voice.OpenMicrophone(QString(), &context, [&](bool ok, const QString &) { mic_done++; mic_ok = ok; }, &error);
		voice.OpenSpeakers(QString(), &context, [&](bool ok, const QString &) { speakers_done++; speakers_ok = ok; });
		const qint64 open_ms = took.elapsed();
		CHECK(trying);
		CHECK(open_ms < 50);
		CHECK(!voice.MicrophoneOpen() && !voice.SpeakersOpen());
		longest_gap = 0;
		since_tick.restart();
		Wait(kSlowMs * 2 + 600);
		std::printf("  the main thread waited at most %lld ms meanwhile\n", static_cast<long long>(longest_gap));
		CHECK(longest_gap < 100);
		CHECK(mic_done == 1 && mic_ok && voice.MicrophoneOpen());
		CHECK(speakers_done == 1 && speakers_ok && voice.SpeakersOpen());
		Wait(300); // the callbacks run a while
		CHECK(voice.ReadTap().size() > 0); // the speakers' callback ran
		took.restart();
		voice.CloseMicrophone();
		voice.CloseSpeakers();
		CHECK(took.elapsed() < 50);
		CHECK(!voice.MicrophoneOpen() && !voice.SpeakersOpen());
	}
	Settle();

	std::printf("The overlay hears everybody but who asked to be left out of streams\n");
	{
		VoiceChat voice(nullptr);
		int error = 0;
		OpusEncoder *encoder = opus_encoder_create(48000, 1, OPUS_APPLICATION_VOIP, &error);
		CHECK(encoder != nullptr);
		// Half a second of a tone from the player in place 2; the loudest of what the overlay gets meanwhile
		const auto loudest = [&](uint32_t left_out, bool own_too) {
			voice.SetTap(false, false);
			voice.SetTap(true, own_too);
			voice.SetStreamExcluded(left_out);
			int most = 0;
			for(int frame = 0; frame < 25; frame++)
			{
				int16_t pcm[960];
				for(int i = 0; i < 960; i++)
					pcm[i] = static_cast<int16_t>(12000 * std::sin(2 * 3.14159265 * 400 * (frame * 960 + i) / 48000.0));
				uint8_t packet[1500];
				const int size = opus_encode(encoder, pcm, 960, packet, sizeof(packet));
				voice.PushVoice(2, packet, static_cast<size_t>(std::max(0, size)));
				Wait(20);
				const QByteArray tap = voice.ReadTap();
				const int16_t *heard = reinterpret_cast<const int16_t *>(tap.constData());
				for(int i = 0; i < static_cast<int>(tap.size() / 2); i++)
					most = std::max(most, std::abs(static_cast<int>(heard[i])));
			}
			Wait(200); // played to its end
			voice.ReadTap();
			return most;
		};
		voice.OpenSpeakers(QString(), &context, [](bool, const QString &) {});
		Wait(kSlowMs * 2 + 300);
		CHECK(voice.SpeakersOpen());
		CHECK(loudest(0, false) > 5000);
		CHECK(loudest(1u << 1, false) > 5000); // somebody else asked
		CHECK(loudest(1u << 2, false) == 0);
		CHECK(loudest(1u << 2, true) == 0);
		CHECK(voice.Level(2) > 0); // still heard here
		opus_encoder_destroy(encoder);
	}
	Settle();

	std::printf("Deleted while its devices open: nothing reaches it, the devices close again\n");
	{
		auto voice = std::make_unique<VoiceChat>(nullptr);
		int done = 0;
		QString error;
		voice->OpenMicrophone(QString(), &context, [&](bool, const QString &) { done++; }, &error);
		voice->OpenSpeakers(QString(), &context, [&](bool, const QString &) { done++; });
		Wait(100);
		voice.reset();
		Settle();
		CHECK(done == 0);
	}

	std::printf("Deleted after its devices opened, before the main thread heard of it\n");
	{
		auto voice = std::make_unique<VoiceChat>(nullptr);
		int done = 0;
		QString error;
		voice->OpenMicrophone(QString(), &context, [&](bool, const QString &) { done++; }, &error);
		voice->OpenSpeakers(QString(), &context, [&](bool, const QString &) { done++; });
		while(!voice->MicrophoneOpen() || !voice->SpeakersOpen())
			QThread::msleep(1); // no events: what it tells stays queued
		QThread::msleep(200); // their callbacks run meanwhile
		voice.reset();
		Settle();
		CHECK(done == 0);
	}

	std::printf("Asked again while opening: only the last one counts\n");
	{
		VoiceChat voice(nullptr);
		int first = 0, second = 0;
		QString error;
		voice.OpenMicrophone(QString(), &context, [&](bool, const QString &) { first++; }, &error);
		Wait(100);
		voice.OpenMicrophone(QString(), &context, [&](bool, const QString &) { second++; }, &error);
		Settle();
		CHECK(first == 0 && second == 1 && voice.MicrophoneOpen());
	}
	Settle();

	std::printf("Closed while opening\n");
	{
		VoiceChat voice(nullptr);
		int done = 0;
		QString error;
		voice.OpenMicrophone(QString(), &context, [&](bool, const QString &) { done++; }, &error);
		voice.OpenSpeakers(QString(), &context, [&](bool, const QString &) { done++; });
		Wait(100);
		voice.CloseMicrophone();
		voice.CloseSpeakers();
		Settle();
		CHECK(done == 0 && !voice.MicrophoneOpen() && !voice.SpeakersOpen());
	}

	std::printf("A microphone that is not there: the default one instead\n");
	{
		VoiceChat voice(nullptr);
		int done = 0;
		bool ok = false;
		QString error;
		voice.OpenMicrophone(QStringLiteral("No such microphone"), &context, [&](bool o, const QString &) { done++; ok = o; }, &error);
		Settle();
		CHECK(done == 1 && ok && voice.MicrophoneOpen());
	}
	Settle();

	std::printf("The test voice: no device, open at once, told later\n");
	{
		VoiceChat voice(nullptr);
		int done = 0;
		QString error;
		voice.OpenMicrophone(QStringLiteral("test"), &context, [&](bool, const QString &) { done++; }, &error);
		CHECK(voice.MicrophoneOpen() && done == 0);
		Wait(50);
		CHECK(done == 1);
	}

	std::printf("The game sound: handed over on the main thread, closed if its owner is gone\n");
	{
		SDL_AudioSpec spec = {};
		spec.freq = 48000;
		spec.format = AUDIO_S16SYS;
		spec.channels = 2;
		spec.samples = 512;
		int got = 0;
		SDL_AudioDeviceID device = 0;
		AudioDevices::OpenQueued(QString(), false, spec, &context, [&](const AudioDevices::Opened &opened) {
			got++;
			device = opened.device;
		});
		CHECK(got == 0);
		Settle();
		CHECK(got == 1 && device != 0);
		AudioDevices::Close(device);

		auto owner = std::make_unique<QObject>();
		int got_late = 0;
		AudioDevices::OpenQueued(QString(), false, spec, owner.get(), [&](const AudioDevices::Opened &) { got_late++; });
		owner.reset();
		Settle();
		CHECK(got_late == 0);
	}
	Settle();

	SDL_Quit();
	std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
