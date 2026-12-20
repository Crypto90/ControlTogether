// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_VOICECHAT_H
#define CHIAKI_VOICECHAT_H

#include <QByteArray>
#include <QMutex>
#include <QString>

#include <SDL.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class QObject;
struct OpusEncoder;
struct OpusDecoder;
typedef struct chiaki_log_t ChiakiLog;

/**
 * The players of a shared session talking to each other.
 *
 * Sending: the microphone is recorded, quiet stretches are left out and the
 * rest goes out as Opus frames of 20 ms through the send callback.
 *
 * Receiving: every other player's Opus frames are decoded into a short buffer
 * of their own and mixed for the speakers. The same mix is offered to the
 * stream overlay (the "tap"), so that the conversation can end up in OBS.
 *
 * It does not know about the network; the session feeds it and sends for it.
 *
 * The microphone and the speakers open on the sound device thread (audiodevices.h): opening
 * a microphone can wait for a permission prompt, and the main thread must not wait with it.
 */
class VoiceChat
{
	public:
		static constexpr int kRate = 48000;
		static constexpr int kFrameSamples = 960; // 20 ms
		static constexpr int kMaxPlayers = 9;

		explicit VoiceChat(ChiakiLog *log);
		~VoiceChat();
		VoiceChat(const VoiceChat &) = delete;
		VoiceChat &operator=(const VoiceChat &) = delete;

		/** Gets every Opus frame worth sending. Called on an audio thread; set before opening the microphone. */
		void SetSendCallback(std::function<void(const uint8_t *, size_t)> callback) { send_callback = std::move(callback); }

		/** Whether a device opened, and if not, why. */
		using Done = std::function<void(bool ok, const QString &error)>;

		/**
		 * Starts opening the microphone. done gets the outcome on context's thread, unless the
		 * microphone was closed or asked for again in the meantime. context must outlive this.
		 * @param device empty for the system's default; "test" for a made-up voice instead of a microphone
		 * @return false if it could not even be tried (error says why); done is not called then
		 */
		bool OpenMicrophone(const QString &device, QObject *context, Done done, QString *error);
		/** Never waits for the device: an open still under way is dropped, the device closes on its thread. */
		void CloseMicrophone();
		bool MicrophoneOpen() const { return mic_open; }
		/** Muted: still recording (for the level meter), but nothing is sent. */
		void SetMuted(bool muted) { mic_muted = muted; }
		bool Muted() const { return mic_muted; }
		/** Our own place in the session, for our voice in a clip (clips.h). */
		void SetOwnSlot(int slot) { own_slot = slot; }

		/** Starts opening the speakers; done as with OpenMicrophone(). */
		void OpenSpeakers(const QString &device, QObject *context, Done done);
		void CloseSpeakers();
		bool SpeakersOpen() const { return speaker_open; }
		/** Deafened: nothing is played, but the stream overlay still gets the conversation. */
		void SetDeafened(bool deafened) { this->deafened = deafened; }
		bool Deafened() const { return deafened; }
		/** 0..200 percent. */
		void SetVolume(int percent);
		/** Stops playing one player here, for the others nothing changes. */
		void SetPlayerMuted(int slot, bool muted);
		bool PlayerMuted(int slot) const;

		/** One Opus frame of another player. Any thread. */
		void PushVoice(int slot, const uint8_t *data, size_t size);
		/** A player left: whoever gets the place next starts fresh. */
		void ForgetPlayer(int slot);

		/** How loud a player is right now, 0..100; 0 again shortly after they stop. */
		int Level(int slot) const;
		int OwnLevel() const;
		/** True while our own voice is being sent. */
		bool OwnSpeaking() const;
		/**
		 * How loud each voice was since the last call (about every half second), for the highlights of
		 * a game night (coplay/highlights.h): the RMS of its samples (-1..1) times three, at most 1. For
		 * each player as heard here (0 for one muted here), and our own while the microphone is on and
		 * not muted. Nothing is kept but the sums.
		 */
		void TakeLoudness(double others[kMaxPlayers], double *own);

		/** Switches the copy of the conversation for the stream overlay on or off. */
		void SetTap(bool enabled, bool include_own);
		/** What was said since the last call: 48 kHz, mono, signed 16 bit little endian. */
		QByteArray ReadTap();

		/**
		 * Hands the conversation to a live stream of ours (livestream.h): the others as we
		 * hear them, and our own voice while it is sent.
		 */
		void SetStreamTap(bool voices, bool own);
		/** Players (bit = slot) who asked to be left out of other people's streams. */
		void SetStreamExcluded(uint32_t mask) { stream_excluded = mask; }

	private:
		struct Player
		{
			OpusDecoder *decoder = nullptr;
			std::vector<int16_t> ring;
			size_t read_pos = 0;
			size_t fill = 0;
			bool playing = false;
			bool muted = false;
			std::atomic<int> level{0};
			std::atomic<qint64> level_ms{0};
			// TakeLoudness(): the sum of the squares (-1..1) since then, and how many
			double loud_sum = 0;
			uint64_t loud_count = 0;
		};

		/**
		 * How an audio callback reaches us. A device can outlive our wish for it (it opens and
		 * closes on another thread), so its callback checks first, under the mutex, that we still
		 * exist and that the device is the one wanted now (gen).
		 */
		struct Gate
		{
			std::mutex mutex;
			VoiceChat *owner = nullptr;
			uint64_t gen = 0; // counts every open and close
		};
		/** A device's callback data; deleted after the device closed. */
		struct Link
		{
			std::shared_ptr<Gate> gate;
			uint64_t gen;
		};

		void OpenDevice(bool capture, const QString &device, QObject *context, Done done);
		static void Tell(QObject *context, const std::shared_ptr<Gate> &gate, uint64_t gen, bool ok, const QString &error, const Done &done);

		static void CaptureCallback(void *user, Uint8 *stream, int len);
		static void PlaybackCallback(void *user, Uint8 *stream, int len);
		void OnCaptured(const int16_t *samples, size_t count);
		void ProcessFrame(int16_t *frame);
		void Mix(int16_t *out, size_t count);
		void TestVoiceMain();

		ChiakiLog *log;
		std::function<void(const uint8_t *, size_t)> send_callback;

		// microphone
		std::shared_ptr<Gate> mic_gate;
		SDL_AudioDeviceID mic_device = 0; // under mic_gate's mutex
		Link *mic_link = nullptr; // same
		std::atomic<bool> mic_open{false};
		std::atomic<bool> mic_muted{false};
		std::atomic<int> own_slot{0};
		OpusEncoder *encoder = nullptr;
		std::vector<int16_t> capture_buf;
		size_t capture_fill = 0;
		std::atomic<int> own_level{0};
		std::atomic<qint64> own_level_ms{0};
		std::atomic<qint64> own_sent_ms{0};
		QMutex own_loud_mutex; // own_loud_*
		double own_loud_sum = 0;
		uint64_t own_loud_count = 0;
		qint64 loud_until_ms = 0;
		void *preprocess = nullptr; // SpeexPreprocessState, if built with it
		std::thread test_thread;
		std::atomic<bool> test_running{false};

		// speakers
		std::shared_ptr<Gate> speaker_gate;
		SDL_AudioDeviceID speaker_device = 0; // under speaker_gate's mutex
		Link *speaker_link = nullptr; // same
		std::atomic<bool> speaker_open{false};
		std::atomic<bool> deafened{false};
		std::atomic<int> volume{100};
		mutable QMutex play_mutex; // players, tap
		Player players[kMaxPlayers];
		std::vector<int32_t> mix_buf;

		// what goes to our live stream
		std::atomic<bool> stream_voices{false};
		std::atomic<bool> stream_own{false};
		std::atomic<uint32_t> stream_excluded{0};
		std::vector<int32_t> stream_buf;
		std::vector<int16_t> stream_out;

		// what goes to the stream overlay
		bool tap_enabled = false;
		bool tap_include_own = false;
		QByteArray tap;
		QMutex own_mutex; // own_ring
		std::vector<int16_t> own_ring;
		size_t own_read_pos = 0;
		size_t own_fill = 0;
};

#endif // CHIAKI_VOICECHAT_H
