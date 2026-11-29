// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_ROOMMUSIC_H
#define PSRPT_ROOMMUSIC_H

#include <QString>

#include <SDL.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

struct OpusDecoder;
typedef struct chiaki_log_t ChiakiLog;

/**
 * A guest plays the room's music: what the host shares of a program on its computer
 * (coplay::PacketType::Music, PcProgramSound on the host), stereo Opus at 48 kHz.
 *
 * It has an output of its own next to the game sound and the voices, with its own volume. While
 * somebody else talks it goes down (SetDucked()), softly, so that the music never covers a
 * friend. The output opens and closes on the sound device thread (audiodevices.h), as the voice
 * chat's does; its callback reaches this object through a gate, so a device that outlives it
 * reaches nobody.
 */
class RoomMusicPlayer
{
	public:
		static constexpr int kRate = 48000;
		static constexpr int kChannels = 2;

		explicit RoomMusicPlayer(ChiakiLog *log);
		~RoomMusicPlayer();
		RoomMusicPlayer(const RoomMusicPlayer &) = delete;
		RoomMusicPlayer &operator=(const RoomMusicPlayer &) = delete;

		/** Opens the output (empty: the system's default). Never waits for it. */
		void Open(const QString &device);
		/** Never waits either; what is buffered goes. */
		void Close();
		bool IsOpen() const { return open; }

		/** One Opus frame from the host. Any thread. */
		void Push(const uint8_t *data, size_t size);
		/** Forgets what is buffered (the host stopped or changed the music). */
		void Clear();

		/** 0..100. */
		void SetVolume(int percent) { volume = static_cast<float>(percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100.0f; }
		/** Somebody else talks: the music goes down to kDuckedLevel of its volume. */
		void SetDucked(bool ducked) { this->ducked = ducked; }
		/** The decoded music goes into our live stream too (only where the host allows it). */
		void SetStreamTap(bool on) { stream_tap = on; }

		static constexpr float kDuckedLevel = 0.3f;

	private:
		struct Gate
		{
			std::mutex mutex;
			RoomMusicPlayer *owner = nullptr;
			uint64_t gen = 0;
		};
		struct Link
		{
			std::shared_ptr<Gate> gate;
			uint64_t gen;
		};

		static void Callback(void *user, Uint8 *stream, int len);
		void Fill(int16_t *out, size_t frames);

		ChiakiLog *log;
		std::shared_ptr<Gate> gate;
		SDL_AudioDeviceID device = 0; // under gate's mutex
		Link *link = nullptr;         // same
		std::atomic<bool> open{false};

		std::mutex decode_mutex; // decoder
		OpusDecoder *decoder = nullptr;

		std::mutex ring_mutex; // ring, read_pos, fill, playing
		std::vector<int16_t> ring; // interleaved stereo
		size_t read_pos = 0;
		size_t fill = 0; // in frames
		bool playing = false;

		std::atomic<float> volume{0.7f};
		std::atomic<bool> ducked{false};
		std::atomic<bool> stream_tap{false};
		float gain = 0.0f; // the callback's own, moving towards volume (ducked or not)
};

#endif // PSRPT_ROOMMUSIC_H
