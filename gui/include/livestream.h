// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVESTREAM_H
#define CHIAKI_LIVESTREAM_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "h264encoder.h"

extern "C" {
struct AVFormatContext;
struct AVCodecContext;
struct AVStream;
struct AVFrame;
struct AVPacket;
struct AVCodecParameters;
}

/**
 * Going live from the app: what this player sees and hears goes to Twitch (or any
 * RTMP(S) server) straight from this computer. Nothing passes through a server of ours.
 *
 * The stream window draws the picture a second time at stream size (game picture and
 * the display on top of it, never the menus) and hands it over here as NV12; the game
 * sound and the voices come from where the app plays them. One thread for each shape encodes on a
 * steady clock (H.264 + AAC; the last picture is repeated when none came in time), and
 * each place the stream goes to has a connection of its own (FLV over RTMP or RTMPS), so
 * that a slow upload leaves pictures out for that place alone, and one that is lost or
 * refused does not touch the others. A lost connection is made again by itself.
 *
 * There is one engine for the whole app (Engine::Get()); everything that feeds it can
 * call it at any time, it ignores what comes while it is not running.
 */
namespace live {

enum class State
{
	Off,
	Connecting,
	Live,
	/** Was live, lost the connection and is making it again. */
	Reconnecting,
	/** Gave up; Stats::error says why. */
	Failed
};

/**
 * The two pictures a stream can have. Each is drawn and encoded once, however many places it goes to:
 * the wide one as on screen, the upright one laid out for phones (docs/live-streaming.md).
 */
enum class Shape
{
	Wide = 0,
	Upright = 1
};
constexpr int kShapes = 2;
/** Every shape, as a bit for each (1 << Shape). */
constexpr unsigned kEveryShape = (1u << kShapes) - 1;

struct Picture
{
	int width = 1280;
	int height = 720;
	int fps = 30;
	int kbps = 4500;
};

/** One place the stream goes to: Twitch, TikTok, ... */
struct Place
{
	/** The settings' name for it: SetPlace() and RemovePlace() find it by this. */
	std::string id;
	/** Where to send to, with the stream key. Never logged or shown. */
	std::string url;
	/** The same without the key, for the log. */
	std::string shown_url;
	Shape shape = Shape::Wide;
};

struct Config
{
	Picture pictures[kShapes];
	int audio_kbps = 160;
	/** Certificates to check an RTMPS server with; empty: whatever the TLS library finds itself. */
	std::string ca_file;
	std::vector<Place> places;
};

/** One place while live. */
struct PlaceStats
{
	std::string id;
	Shape shape = Shape::Wide;
	State state = State::Off;
	/** What actually went out to it over the last seconds, picture and sound. */
	int kbps = 0;
	/** Pictures left out because its connection could not keep up. */
	uint64_t dropped = 0;
	/** Seconds its current connection is up. */
	int64_t live_seconds = 0;
	int reconnects = 0;
	/** Its last problem, in words for the player; empty if there is none. */
	std::string error;
};

struct Stats
{
	/** Live as soon as one place is; Failed when every one gave up. */
	State state = State::Off;
	/** To all places together. */
	int kbps = 0;
	/** Pictures encoded since going live, both shapes. */
	uint64_t frames = 0;
	uint64_t dropped = 0;
	/** Seconds since the first place was live. */
	int64_t live_seconds = 0;
	int reconnects = 0;
	/** The H.264 encoder in use, e.g. "h264_videotoolbox". */
	std::string encoder;
	/** The last problem of a place that is not live. */
	std::string error;
	std::vector<PlaceStats> places;
};

class Engine
{
	public:
		static Engine &Get();

		/** Starts going live; false if it is already running. */
		bool Start(const Config &config);
		/**
		 * While live: another place, or this one with another address or key (it connects anew, also when
		 * it had given up). The others go on. False when nothing runs.
		 */
		bool SetPlace(const Place &place);
		/** While live: this place ends (it hears a goodbye), the others go on. The last one ends the stream. */
		void RemovePlace(const std::string &id);
		/** Ends the stream and waits for it (a few seconds at most); safe to call at any time. */
		void Stop();
		/** Ends the stream without waiting: it says goodbye to the server in the background. */
		void RequestStop();
		bool Running() const { return running.load(); }

		/** Whether a place wants this picture: the render thread draws only those. */
		bool Uses(Shape shape) const { return video[static_cast<int>(shape)].wanted.load(); }
		/**
		 * The render thread asks this before drawing a picture for the stream: true when
		 * the next one is due. Pictures come at most at the shape's frame rate.
		 */
		bool WantsFrame(Shape shape, int64_t now_us);
		int Width(Shape shape) const { return video[static_cast<int>(shape)].width.load(); }
		int Height(Shape shape) const { return video[static_cast<int>(shape)].height.load(); }
		/** One picture, NV12 (BT.709, limited range) at Width() x Height(). Any thread. */
		void PushFrame(Shape shape, const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int frame_width, int frame_height);

		/** The game sound as played here: interleaved signed 16 bit. Any thread. */
		void PushGameAudio(const int16_t *pcm, size_t frames, int channels, int rate);
		/** The other players' voices as heard here: 48 kHz mono. Any thread. */
		void PushVoices(const int16_t *mono, size_t samples);
		/** Our own microphone while it is sending: 48 kHz mono. Any thread. */
		void PushOwnVoice(const int16_t *mono, size_t samples);
		/**
		 * A sound of our own (an alert): played out whole, after anything still playing. `shapes`: the pictures
		 * whose places hear it, a bit for each. Any thread.
		 */
		void PushEffects(const int16_t *pcm, size_t frames, int channels, int rate, unsigned shapes = kEveryShape);
		/**
		 * Background music (a scene's loop): 48 kHz stereo, already at its level and faded.
		 * The player keeps a little ahead, MusicQueued() says how much is waiting. Any thread.
		 */
		void PushMusic(const int16_t *pcm, size_t frames);
		size_t MusicQueued();
		/**
		 * The room's music (a program the host shares, roommusic.h) as it comes, only where the
		 * host lets it into live streams: 48 kHz stereo, at the game sound's level. Any thread.
		 */
		void PushRoomMusic(const int16_t *pcm, size_t frames);
		/**
		 * The others' controller presses as we hear them (presssounds.h): 48 kHz stereo at their level, as the
		 * output plays it. Any thread.
		 */
		void PushPresses(const int16_t *pcm, size_t frames);
		/**
		 * The sound of a web page in the stream (websources.h) as it comes, in pieces of about 40 ms: 16 bit stereo at
		 * its level. `tap`: which of the page's sounds, as several can play at once; each keeps its own pace.
		 * `shapes`: the pictures the page shows on, whose places hear it. Any thread.
		 */
		void PushPage(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain, unsigned shapes);
		/** Loudness of each part in the stream, percent (0..200). */
		void SetLevels(int game_percent, int voices_percent, int mic_percent);

		Stats GetStats() const;

	private:
		class Outlet;

		Engine() = default;
		~Engine();
		Engine(const Engine &) = delete;
		Engine &operator=(const Engine &) = delete;

		/** Stereo float samples at 48 kHz, written by one part of the app and read by the encoder. */
		struct Fifo
		{
			std::vector<float> ring; // interleaved stereo
			size_t capacity = 0;     // in samples (two floats each)
			size_t read_pos = 0;
			size_t fill = 0;
			bool primed = false;
			/** Sounds that come whole (alerts): no waiting for a reserve, no catching up. */
			bool whole = false;
			// a simple resampler for sound that does not come at 48 kHz
			double phase = 0.0;
			float last[2] = {0.0f, 0.0f};

			void Reset(size_t samples);
			void WriteSample(float l, float r);
			/** Adds `count` samples, multiplied by `gain`, to `out`; pads with silence if it runs dry. */
			void MixInto(float *out, size_t count, float gain);
		};

		/** One shape's pictures: the newest one, and the encoder all its places share. */
		struct Video
		{
			std::atomic<bool> wanted{false};
			std::atomic<int> width{0};
			std::atomic<int> height{0};
			std::atomic<int> fps{30};
			std::atomic<int64_t> next_capture_us{0};
			std::mutex mutex;
			std::vector<uint8_t> y;
			std::vector<uint8_t> uv;
			std::thread thread;
			H264Encoder encoder;
			std::string chosen_encoder;
			/** A full picture was asked for, for somebody who just connected. */
			bool asked_key = false;
			/** For the places' headers, with par_mutex; null until the encoder is open. */
			AVCodecParameters *par = nullptr;
			std::atomic<bool> no_encoder{false};
		};

		void Main();
		void VideoMain(int shape);
		bool OpenVideoEncoder(int shape);
		bool OpenAudioEncoder(std::string *error);
		void EncodeVideo(int shape, int64_t index);
		void EncodeAudio(int64_t first_sample);
		void DrainVideo(int shape);
		void DrainAudio(int shape);
		void FillBlack(Video &v);
		/** Starts the encoder of each shape a place wants, once. */
		void StartWanted();
		/** Forgets places that ended; false when none is left that may still get through. */
		bool Tidy();

		Config config;
		std::thread thread;
		std::atomic<bool> running{false};
		std::atomic<bool> stop{false};
		std::mutex wait_mutex;
		std::condition_variable wait_cv;
		/** The clock of both pictures and the sound. */
		int64_t t0_us = 0;

		Video video[kShapes];

		// sound
		std::mutex audio_mutex;
		Fifo game;
		Fifo voices;
		Fifo own;
		/** The alerts' sounds, one for each shape: an alert may show on one picture alone. */
		Fifo effects[kShapes];
		Fifo music;
		Fifo room_music;
		Fifo presses;
		/** One sound of a web page: heard by the places of each picture it shows on. */
		struct Page
		{
			Fifo fifo[kShapes];
			/** When it last came, on our own clock: forgotten once it has been quiet for a while. */
			int64_t at_us = 0;
		};
		std::map<std::string, Page> pages;
		std::atomic<int> game_level{100};
		std::atomic<int> voices_level{100};
		std::atomic<int> mic_level{100};
		std::vector<float> mix_buf;
		std::vector<float> shape_buf;
		/** One a shape, the same but for the alerts' sounds. */
		AVCodecContext *actx[kShapes] = {};
		AVFrame *aframe = nullptr;
		AVCodecParameters *apar = nullptr;
		std::mutex par_mutex;

		// the places
		mutable std::mutex outlets_mutex;
		std::vector<std::shared_ptr<Outlet>> outlets;
		/** Once stopped, how the places were: some still say goodbye, for a few seconds at most. */
		std::vector<PlaceStats> leaving;

		// numbers for the player
		std::atomic<uint64_t> frames{0};
		std::atomic<uint64_t> held_up{0};
		std::atomic<int64_t> live_since_us{0};
		mutable std::mutex stats_mutex;
		State ended = State::Off;
		std::string ended_error;
		std::vector<PlaceStats> ended_places;
		std::string encoder_name;
};

const char *StateName(State state);

} // namespace live

#endif // CHIAKI_LIVESTREAM_H
