// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "roommusic.h"
#include "audiodevices.h"
#include "livestream.h"

#include <chiaki/log.h>

#include <opus/opus.h>

#include <algorithm>
#include <cstring>

namespace {
/** It starts once this much is buffered: rides out the jitter between packets. */
constexpr size_t kStartFrames = RoomMusicPlayer::kRate * 60 / 1000;
/** More than this buffered means we fell behind: skip ahead to kCatchUpFrames, to keep the delay short. */
constexpr size_t kMaxFrames = RoomMusicPlayer::kRate * 300 / 1000;
constexpr size_t kCatchUpFrames = RoomMusicPlayer::kRate * 100 / 1000;
constexpr size_t kRingFrames = RoomMusicPlayer::kRate;
/** Opus frames are at most 120 ms. */
constexpr int kMaxDecodeFrames = RoomMusicPlayer::kRate * 120 / 1000;
/** How fast the level follows: down within 150 ms (a friend starts to talk), up within 500 ms. */
constexpr float kStepDown = 1.0f / (RoomMusicPlayer::kRate * 0.15f);
constexpr float kStepUp = 1.0f / (RoomMusicPlayer::kRate * 0.5f);
}

RoomMusicPlayer::RoomMusicPlayer(ChiakiLog *log) : log(log)
{
	gate = std::make_shared<Gate>();
	gate->owner = this;
	ring.assign(kRingFrames * kChannels, 0);
	int error = 0;
	decoder = opus_decoder_create(kRate, kChannels, &error);
}

RoomMusicPlayer::~RoomMusicPlayer()
{
	Close();
	{
		std::lock_guard<std::mutex> lock(gate->mutex);
		gate->owner = nullptr;
	}
	std::lock_guard<std::mutex> lock(decode_mutex);
	if(decoder)
		opus_decoder_destroy(decoder);
	decoder = nullptr;
}

void RoomMusicPlayer::Open(const QString &name)
{
	Close();
	uint64_t gen;
	{
		std::lock_guard<std::mutex> lock(gate->mutex);
		gen = ++gate->gen;
	}
	Link *l = new Link{ gate, gen };
	AudioDevices::Post([l, name = name.toUtf8()]() {
		SDL_AudioSpec want;
		SDL_zero(want);
		want.freq = kRate;
		want.format = AUDIO_S16SYS;
		want.channels = kChannels;
		want.samples = 480;
		want.callback = Callback;
		want.userdata = l;
		SDL_AudioSpec have;
		AudioDevices::TestDelay();
		// Opens paused: nothing runs before it is handed over below
		SDL_AudioDeviceID dev = SDL_OpenAudioDevice(name.isEmpty() ? nullptr : name.constData(), 0, &want, &have, 0);
		if(!dev && !name.isEmpty())
			dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
		const QString error = dev ? QString() : QString::fromUtf8(SDL_GetError());
		bool handed = false;
		{
			std::lock_guard<std::mutex> lock(l->gate->mutex);
			RoomMusicPlayer *self = l->gate->owner;
			if(self && l->gate->gen == l->gen)
			{
				if(dev)
				{
					self->device = dev;
					self->link = l;
					self->open = true;
					handed = true;
					CHIAKI_LOGI(self->log, "Room music: output open");
				}
				else
					CHIAKI_LOGE(self->log, "Room music: cannot open the output: %s", qPrintable(error));
			}
		}
		if(handed)
			SDL_PauseAudioDevice(dev, 0);
		else
		{
			if(dev)
				SDL_CloseAudioDevice(dev);
			delete l;
		}
	});
}

void RoomMusicPlayer::Close()
{
	open = false;
	SDL_AudioDeviceID dev;
	Link *l;
	{
		std::lock_guard<std::mutex> lock(gate->mutex);
		gate->gen++;
		dev = device;
		l = link;
		device = 0;
		link = nullptr;
	}
	if(dev)
		AudioDevices::Post([dev, l]() {
			SDL_CloseAudioDevice(dev);
			delete l;
		});
	Clear();
}

void RoomMusicPlayer::Clear()
{
	std::lock_guard<std::mutex> lock(ring_mutex);
	read_pos = 0;
	fill = 0;
	playing = false;
}

void RoomMusicPlayer::Push(const uint8_t *data, size_t size)
{
	if(!data || !size)
		return;
	int16_t pcm[kMaxDecodeFrames * kChannels];
	int frames;
	{
		std::lock_guard<std::mutex> lock(decode_mutex);
		if(!decoder)
			return;
		frames = opus_decode(decoder, data, static_cast<opus_int32>(size), pcm, kMaxDecodeFrames, 0);
	}
	if(frames <= 0)
		return;
	// Into our live stream as it comes, only where the host lets it in (SetStreamTap)
	if(stream_tap)
		live::Engine::Get().PushRoomMusic(pcm, static_cast<size_t>(frames));
	if(!open)
		return;
	std::lock_guard<std::mutex> lock(ring_mutex);
	for(int i = 0; i < frames; i++)
	{
		if(fill == kRingFrames)
		{
			read_pos = (read_pos + 1) % kRingFrames;
			fill--;
		}
		const size_t at = (read_pos + fill) % kRingFrames;
		ring[at * 2] = pcm[i * 2];
		ring[at * 2 + 1] = pcm[i * 2 + 1];
		fill++;
	}
	if(fill > kMaxFrames)
	{
		const size_t drop = fill - kCatchUpFrames;
		read_pos = (read_pos + drop) % kRingFrames;
		fill -= drop;
	}
}

void RoomMusicPlayer::Callback(void *user, Uint8 *stream, int len)
{
	Link *l = static_cast<Link *>(user);
	std::lock_guard<std::mutex> lock(l->gate->mutex);
	RoomMusicPlayer *self = l->gate->owner;
	if(self && l->gate->gen == l->gen)
		self->Fill(reinterpret_cast<int16_t *>(stream), static_cast<size_t>(len) / (sizeof(int16_t) * kChannels));
	else
		memset(stream, 0, static_cast<size_t>(len));
}

void RoomMusicPlayer::Fill(int16_t *out, size_t frames)
{
	const float target = volume * (ducked ? kDuckedLevel : 1.0f);
	std::lock_guard<std::mutex> lock(ring_mutex);
	if(!playing && fill >= kStartFrames)
		playing = true;
	for(size_t i = 0; i < frames; i++)
	{
		// The level moves towards its target: no click when it changes
		if(gain > target)
			gain = std::max(target, gain - kStepDown);
		else if(gain < target)
			gain = std::min(target, gain + kStepUp);
		if(!playing || fill == 0)
		{
			playing = false; // ran dry: wait until enough is buffered again
			out[i * 2] = out[i * 2 + 1] = 0;
			continue;
		}
		out[i * 2] = static_cast<int16_t>(static_cast<float>(ring[read_pos * 2]) * gain);
		out[i * 2 + 1] = static_cast<int16_t>(static_cast<float>(ring[read_pos * 2 + 1]) * gain);
		read_pos = (read_pos + 1) % kRingFrames;
		fill--;
	}
}
