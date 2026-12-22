// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "pagesounds.h"

#include "audiodevices.h"

#include <QDateTime>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kMostOuts = 8;           // sounds at once: a page that makes ever new ones stops here
constexpr int kStartMs = 60;           // of sound before it begins, so that it does not stutter
constexpr int kMostMs = 400;           // more waiting than this: too late, it catches up
constexpr qint64 kQuietMs = 5000;      // then its output is closed

size_t Bytes(int rate, int ms)
{
	return static_cast<size_t>(rate) * ms / 1000 * 4;
}

} // namespace

PageSounds::PageSounds(QObject *parent) : QObject(parent)
{
	tidy.setInterval(1000);
	connect(&tidy, &QTimer::timeout, this, &PageSounds::Tidy);
}

PageSounds::~PageSounds()
{
	Stop();
}

void PageSounds::Play(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain, const QString &device)
{
	const QByteArray key = QByteArray::fromStdString(tap);
	auto it = outs.find(key);
	if(it == outs.end())
	{
		if(outs.size() >= kMostOuts)
			return;
		it = outs.insert(key, Out());
		it->number = ++numbers;
		it->rate = rate;
		it->opening = true;
		SDL_AudioSpec want = {};
		want.freq = rate;
		want.format = AUDIO_S16SYS;
		want.channels = 2;
		want.samples = 1024;
		AudioDevices::OpenQueued(device, false, want, this, [this, key, number = it->number](const AudioDevices::Opened &opened) {
			auto out = outs.find(key);
			if(out == outs.end() || out->number != number)
			{
				AudioDevices::Close(opened.device);
				return;
			}
			out->opening = false;
			out->device = opened.device;
			out->failed = opened.device == 0;
			if(out->device)
			{
				SDL_QueueAudio(out->device, out->waiting.data(), static_cast<Uint32>(out->waiting.size() * sizeof(int16_t)));
				SDL_PauseAudioDevice(out->device, 0);
			}
			out->waiting = std::vector<int16_t>();
		});
		tidy.start();
	}
	Out &out = *it;
	out.last_ms = QDateTime::currentMSecsSinceEpoch();
	if(out.failed || out.rate != rate)
		return;
	std::vector<int16_t> loud(frames * 2);
	for(size_t i = 0; i < loud.size(); i++)
		loud[i] = static_cast<int16_t>(std::lround(std::clamp(pcm[i] * gain, -32768.0f, 32767.0f)));
	if(!out.device)
	{
		if(out.waiting.size() * sizeof(int16_t) < Bytes(rate, kMostMs))
			out.waiting.insert(out.waiting.end(), loud.begin(), loud.end());
		return;
	}
	const Uint32 queued = SDL_GetQueuedAudioSize(out.device);
	if(queued > Bytes(rate, kMostMs))
		SDL_ClearQueuedAudio(out.device);
	else if(queued == 0)
	{
		// It ran dry: a little silence first, so that the pieces have time to come
		const std::vector<int16_t> silence(Bytes(rate, kStartMs) / sizeof(int16_t), 0);
		SDL_QueueAudio(out.device, silence.data(), static_cast<Uint32>(silence.size() * sizeof(int16_t)));
	}
	SDL_QueueAudio(out.device, loud.data(), static_cast<Uint32>(loud.size() * sizeof(int16_t)));
}

void PageSounds::Tidy()
{
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	for(auto it = outs.begin(); it != outs.end();)
	{
		if(now - it->last_ms > kQuietMs && !it->opening)
		{
			AudioDevices::Close(it->device);
			it = outs.erase(it);
		}
		else
			++it;
	}
	if(outs.isEmpty())
		tidy.stop();
}

void PageSounds::Stop()
{
	for(const Out &out : std::as_const(outs))
		AudioDevices::Close(out.device);
	outs.clear();
	tidy.stop();
}
