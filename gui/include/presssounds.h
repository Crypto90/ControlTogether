// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_PRESSSOUNDS_H
#define CHIAKI_PRESSSOUNDS_H

#include "pressrules.h"

#include <QString>

#include <SDL.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

typedef struct chiaki_log_t ChiakiLog;

/**
 * Controller press sounds on the desktop: the others' presses while the session shows the players' controllers
 * (StreamHud.qml looks at them every 33 ms and hands each look to StreamSession::coplayPressLook). The rules are
 * pressrules.h, the recordings web/sounds/presses/ (in the app's resources as :/sounds/presses/).
 *
 * It has an output of its own next to the game sound, the voices and the room's music, opened at the first look
 * with the sounds on (on the sound device thread, audiodevices.h, as RoomMusicPlayer's), with a short buffer: the
 * click comes with the picture of the press. What it plays also goes to the tap: our live stream (livestream.h,
 * StreamSession sets it), which hears what we hear. test/presssounds.cpp plays it without an output.
 */
class PressSounds
{
	public:
		static constexpr int kRate = 48000;

		explicit PressSounds(ChiakiLog *log);
		~PressSounds();
		PressSounds(const PressSounds &) = delete;
		PressSounds &operator=(const PressSounds &) = delete;

		/** A look at everybody's controller as drawn now; with on false, nothing plays and the output closes. */
		void Look(const std::vector<press::Seen> &seen, int own_slot, bool on, int volume, const QString &device);
		/** Never waits for the output. */
		void Close();

		/** What plays goes here too, on the output's thread: 48 kHz stereo 16 bit at its level. */
		using Tap = std::function<void(const int16_t *pcm, size_t frames)>;
		void SetTap(Tap tap) { this->tap = std::move(tap); }

		/** For tests: no output device; Render() asks for what would play, and Look() goes by `clock` (seconds). */
		void SetHeadless(std::function<double()> clock);
		void Render(int16_t *out, size_t frames) { Fill(out, frames); }

	private:
		struct Gate
		{
			std::mutex mutex;
			PressSounds *owner = nullptr;
			uint64_t gen = 0;
		};
		struct Link
		{
			std::shared_ptr<Gate> gate;
			uint64_t gen;
		};
		/** One sound playing (or about to: from start_frame of the output's clock). */
		struct Voice
		{
			int id;
			int64_t start_frame;
			size_t from;   // first sample of its clip in bank
			size_t length; // in samples
			double pos;    // in samples of the clip
			double step;   // its pitch
			float left;
			float right;
			bool fading;
			float fade;
		};

		bool Load();
		void Open(const QString &device);
		static void Callback(void *user, Uint8 *stream, int len);
		void Fill(int16_t *out, size_t frames);

		ChiakiLog *log;
		std::shared_ptr<Gate> gate;
		SDL_AudioDeviceID device = 0; // under gate's mutex
		Link *link = nullptr;         // same
		std::atomic<bool> open{false};
		QString device_name;
		bool headless = false;
		std::function<double()> clock;
		Tap tap;

		// The recordings, mono at 48 kHz, and where each of them is
		bool loaded = false;
		bool load_failed = false;
		std::vector<float> bank;
		std::vector<std::pair<size_t, size_t>> clips;
		std::vector<int> lists[press::SetCount][press::KindCount][2];

		press::Rules rules;
		press::Voices admitted;
		double last_look = -1.0;

		std::mutex mix_mutex; // voices, frames_out
		std::vector<Voice> voices;
		int64_t frames_out = 0;
		std::atomic<float> level{0.25f};
		float gain = 0.0f; // the callback's own, moving towards level
		bool quiet = true; // the callback's own: nothing played in its last block
		std::vector<float> mix;
};

#endif // CHIAKI_PRESSSOUNDS_H
