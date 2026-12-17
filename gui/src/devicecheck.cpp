// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "devicecheck.h"

#include "audiodevices.h"
#include "coplaycamera.h"
#include "settings.h"
#include "sounddecoder.h"
#include "voicechat.h"

#include <QFile>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kRate = 48000;
constexpr int kTestMs = 2 * 60 * 1000;

} // namespace

std::vector<int16_t> devicecheck::Chime(std::vector<int> *steps_ms)
{
	// A recorded marimba (scripts/sounds/make_real_sounds.py, web/sounds/chime.flac): G and C on the left, E and G
	// on the right, then a C major chord on both. The page and the phones play the same file.
	sound::Pcm pcm;
	QFile file(QStringLiteral(":/sounds/chime.flac"));
	if(!file.open(QIODevice::ReadOnly) || !sound::DecodeAll(file.readAll(), &pcm))
		pcm.clear();
	if(steps_ms)
		*steps_ms = { 0, 850, 1700, static_cast<int>(pcm.size() / 2 * 1000 / kRate) };
	return pcm;
}

DeviceCheck::DeviceCheck(Settings *settings, QObject *parent) : QObject(parent), settings(settings)
{
	mic_poll.setInterval(50);
	connect(&mic_poll, &QTimer::timeout, this, [this]() {
		const int level = voice ? voice->OwnLevel() : 0;
		if(level == mic_level)
			return;
		mic_level = level;
		emit micLevelChanged();
	});
	mic_limit.setSingleShot(true);
	mic_limit.setInterval(kTestMs);
	connect(&mic_limit, &QTimer::timeout, this, &DeviceCheck::stopMic);
	mic_slow.setSingleShot(true);
	mic_slow.setInterval(3000);
	connect(&mic_slow, &QTimer::timeout, this, [this]() {
		if(!mic_testing || !voice || voice->MicrophoneOpen())
			return;
		mic_waiting = true;
		emit micChanged();
	});

	speaker_steps.setSingleShot(true);
	connect(&speaker_steps, &QTimer::timeout, this, [this]() {
		const std::vector<int> &steps = speaker_steps_ms;
		speaker_step++;
		if(speaker_step >= static_cast<int>(steps.size()) - 1)
		{
			StopSpeakers();
			return;
		}
		speaker_side = speaker_step + 1;
		emit speakerChanged();
		speaker_steps.start(steps[speaker_step + 1] - steps[speaker_step]);
	});

	camera_limit.setSingleShot(true);
	camera_limit.setInterval(kTestMs);
	connect(&camera_limit, &QTimer::timeout, this, &DeviceCheck::stopCamera);
}

DeviceCheck::~DeviceCheck()
{
	stopMic();
	StopSpeakers();
	stopCamera();
}

int DeviceCheck::micGate() const
{
	// The voice chat's gate (an RMS of 160) on its own scale of -60..0 dBFS
	const double db = 20.0 * std::log10(160.0 / 32768.0);
	return static_cast<int>(std::lround((db + 60.0) / 60.0 * 100.0));
}

void DeviceCheck::startMic()
{
	stopMic();
	voice = std::make_unique<VoiceChat>(nullptr);
	// Only listening: nothing is ever sent from here
	voice->SetMuted(true);
	auto failed = [this](const QString &error) {
		stopMic();
		mic_error = error.isEmpty() ? tr("The microphone could not be opened.") : error;
		emit micChanged();
	};
	// Opens on the sound device thread: it can wait for a permission prompt
	QString error;
	const bool trying = voice->OpenMicrophone(settings->GetAudioInDevice(), this, [this, failed](bool ok, const QString &error) {
		mic_slow.stop();
		if(!ok)
		{
			failed(error);
			return;
		}
		if(mic_waiting)
		{
			mic_waiting = false;
			emit micChanged();
		}
	}, &error);
	if(!trying)
	{
		failed(error);
		return;
	}
	mic_error.clear();
	mic_testing = true;
	mic_poll.start();
	mic_limit.start();
	mic_slow.start();
	emit micChanged();
}

void DeviceCheck::stopMic()
{
	mic_poll.stop();
	mic_limit.stop();
	mic_slow.stop();
	mic_waiting = false;
	const bool was = mic_testing;
	if(voice)
	{
		voice->CloseMicrophone();
		voice.reset();
	}
	mic_testing = false;
	if(mic_level)
	{
		mic_level = 0;
		emit micLevelChanged();
	}
	if(was)
		emit micChanged();
}

void DeviceCheck::playTestSound()
{
	StopSpeakers();
	SDL_AudioSpec want;
	SDL_zero(want);
	want.freq = kRate;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = 1024;
	// Opens on the sound device thread, where it would wait behind a microphone's prompt
	const uint64_t request = ++speaker_request;
	AudioDevices::OpenQueued(settings->GetAudioOutDevice(), false, want, this, [this, request](const AudioDevices::Opened &opened) {
		if(request != speaker_request)
		{
			AudioDevices::Close(opened.device);
			return;
		}
		if(!opened.device)
		{
			speaker_error = opened.error.isEmpty() ? tr("The speakers could not be opened.") : opened.error;
			emit speakerChanged();
			return;
		}
		speaker_error.clear();
		speaker_device = opened.device;
		const std::vector<int16_t> chime = devicecheck::Chime(&speaker_steps_ms);
		const std::vector<int> &steps = speaker_steps_ms;
		if(chime.empty() || steps.back() <= steps[2])
		{
			AudioDevices::Close(speaker_device);
			speaker_device = 0;
			speaker_error = tr("The test sound could not be read.");
			emit speakerChanged();
			return;
		}
		SDL_QueueAudio(speaker_device, chime.data(), static_cast<Uint32>(chime.size() * sizeof(int16_t)));
		SDL_PauseAudioDevice(speaker_device, 0);
		speaker_step = 0;
		speaker_side = 1;
		speaker_steps.start(steps[1] - steps[0]);
		emit speakerChanged();
	});
}

void DeviceCheck::StopSpeakers()
{
	speaker_steps.stop();
	speaker_request++;
	const bool was = speaker_device != 0;
	AudioDevices::Close(speaker_device);
	speaker_device = 0;
	speaker_side = 0;
	if(was)
		emit speakerChanged();
}

void DeviceCheck::startCamera()
{
	stopCamera();
	camera = new CoPlayCamera(this);
	connect(camera, &CoPlayCamera::Frame, this, [this](const QByteArray &, const QImage &image) {
		CoPlayCamProvider::Set(kCameraSlot, image);
		camera_frame++;
		emit cameraFrameChanged();
	});
	connect(camera, &CoPlayCamera::Failed, this, [this](const QString &message) {
		camera_error = message;
		stopCamera();
		emit cameraChanged();
	});
	camera_error.clear();
	camera_testing = true;
	camera_limit.start();
	emit cameraChanged();
	camera->Start(settings->GetCoPlayCameraDevice(), settings->GetCoPlayCameraQuality());
}

void DeviceCheck::stopCamera()
{
	camera_limit.stop();
	const bool was = camera_testing;
	if(camera)
	{
		camera->disconnect(this);
		camera->Stop();
		camera->deleteLater();
		camera = nullptr;
	}
	camera_testing = false;
	CoPlayCamProvider::Clear(kCameraSlot);
	if(was)
		emit cameraChanged();
}

void DeviceCheck::stopAll()
{
	stopMic();
	StopSpeakers();
	stopCamera();
}
