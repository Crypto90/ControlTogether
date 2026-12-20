// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips (docs/clips.md): the last 30 seconds of a session, kept as the pieces they came in, and put
// together as a video only when somebody makes one of it. One rule everywhere: the desktop app
// (gui/src/clips.cpp), Android and iOS (mobile/core) use this; the page for web browsers has it in
// JavaScript (web/js/clip/; test/web/clip.test.mjs checks that both read the same file, lay it out
// alike and write the same MP4 from test/web/clip-vectors.json).
//
// The pieces: the game's picture as it was encoded, the sounds as 48 kHz samples (the game, and one
// track for each player's voice), each webcam's JPEGs, and who is there. Nothing is drawn or encoded
// while one plays, so a clip costs memory only, and the format and what is in it are chosen afterwards.

#ifndef COPLAY_CLIP_H
#define COPLAY_CLIP_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "protocol.h"
#include "video.h"

namespace coplay {

/** How much of the session a clip keeps. */
constexpr uint32_t kClipSeconds = 30;
/** The sounds' rate, whatever they came in. */
constexpr uint32_t kClipRate = 48000;
/** ClipPiece::track of the game's sound; a player's voice is kClipVoice + slot. */
constexpr uint8_t kClipGame = 0;
constexpr uint8_t kClipVoice = 16;

enum class ClipPieceKind : uint8_t
{
	Config = 1, // the picture's parameter sets (SPS, PPS, VPS): codec in track, its size in width and height
	Video = 2,  // one encoded picture: codec in track, kClipKey for a whole one
	Audio = 3,  // samples, 16 bit little endian: the sound in track, channels in width
	Cam = 4,    // one JPEG of a webcam: slot in track; empty when it went off
	People = 5, // who is there (WriteClipPeople)
	Talk = 6,   // who talks: one bit for each slot, u32
	Face = 7,   // a player's own picture (PNG or JPEG): slot in track
};

/** ClipPiece::flags of a picture that can be decoded on its own. */
constexpr uint8_t kClipKey = 1;

struct ClipPiece
{
	ClipPieceKind kind = ClipPieceKind::Video;
	uint8_t track = 0;
	uint8_t flags = 0;
	uint16_t width = 0;
	uint16_t height = 0;
	/** When it came: of the app's own clock in the buffer, from the first piece on in a clip. */
	uint64_t ms = 0;
	std::shared_ptr<const std::vector<uint8_t>> data;
};

struct ClipPerson
{
	uint8_t slot = 0;
	std::string name;
	/** The one who made the clip. */
	bool self = false;
	/** "Leave me out of their streams" (kMediaNoStreams): neither seen nor heard in anybody's clip. */
	bool left_out = false;
};

std::vector<uint8_t> WriteClipPeople(const std::vector<ClipPerson> &people);
bool ReadClipPeople(const uint8_t *data, size_t size, std::vector<ClipPerson> &people);

/** The pieces of a kept clip, in the order they came. */
struct Clip
{
	/** What was played ("" for none), and when it was kept (Unix time, milliseconds). */
	std::string game;
	uint64_t made_ms = 0;
	/** What to show: from and to, on the pieces' clock. The pictures begin at a key frame at or before it. */
	uint32_t start_ms = 0;
	uint32_t end_ms = 0;
	std::vector<ClipPiece> pieces;

	uint32_t Length() const { return end_ms > start_ms ? end_ms - start_ms : 0; }
	/** Who was there at the end of the clip, and whoever was there before and left. */
	std::vector<ClipPerson> People() const;
	/** The slots with a webcam picture between start and end, without those left out. */
	std::vector<uint8_t> Cams() const;

	/** The clip as a file (".ctclip"), handed to `out` piece by piece. False if `out` said so. */
	bool Write(const std::function<bool(const void *data, size_t size)> &out) const;
	/** Reads a file written by Write(), here or by the page. */
	static bool Read(const uint8_t *data, size_t size, Clip &clip, std::string *error);
};

/**
 * Keeps the last seconds while one plays. Any thread may hand it pieces. The picture is dropped by
 * whole stretches from one key frame to the next, so that what is kept can always be decoded; where the
 * next key frame is long in coming, the stretch may grow up to `max_bytes`, and then it begins again
 * with the next one.
 */
class ClipBuffer
{
	public:
		struct Limits
		{
			uint32_t seconds = kClipSeconds;
			size_t max_bytes = 200 * 1024 * 1024;
		};

		ClipBuffer() = default;
		explicit ClipBuffer(const Limits &limits) : limits(limits) {}

		/** Off, it keeps nothing and forgets what it had. */
		void SetOn(bool on);
		bool On() const;

		void Config(VideoCodec codec, uint16_t width, uint16_t height, const uint8_t *data, size_t size, uint64_t now_ms);
		void Video(VideoCodec codec, bool key, const uint8_t *data, size_t size, uint64_t now_ms);
		/** Samples as they are: any rate (made 48 kHz here), one channel or two. `frames` for each channel. */
		void Audio(uint8_t track, const int16_t *samples, size_t frames, uint32_t channels, uint32_t rate, uint64_t now_ms);
		void Cam(uint8_t slot, const uint8_t *jpeg, size_t size, uint64_t now_ms);
		void People(const std::vector<ClipPerson> &people, uint64_t now_ms);
		void Talk(uint32_t slots, uint64_t now_ms);
		void Face(uint8_t slot, const uint8_t *picture, size_t size, uint64_t now_ms);

		/** How far back the pictures reach now, at most Limits::seconds: 0 until a key frame came. */
		uint32_t Ready(uint64_t now_ms) const;
		/** How long ago the last key frame came; 0 if there is none to ask about (nothing plays yet). */
		uint32_t KeyAge(uint64_t now_ms) const;
		size_t Bytes() const;

		/** The last seconds as a clip of its own; nothing is copied. Null while there is no picture yet. */
		std::shared_ptr<Clip> Take(const std::string &game, uint64_t made_ms, uint64_t now_ms) const;
		void Clear();

	private:
		struct Stretch
		{
			/** The parameter sets that were in force when it began. */
			ClipPiece config;
			std::vector<ClipPiece> pictures;
			size_t bytes = 0;
		};

		void Trim(uint64_t now_ms);

		mutable std::mutex mutex;
		Limits limits;
		bool on = false;
		ClipPiece config;
		std::deque<Stretch> stretches;
		/** The sounds and webcams, in the order they came. */
		std::deque<ClipPiece> others;
		size_t other_bytes = 0;
		/** The last word about who is there, who talks, and each player's own picture: what still holds when it began. */
		ClipPiece people;
		ClipPiece talk;
		std::map<uint8_t, ClipPiece> faces;
		std::map<uint8_t, ClipPiece> cams;
};

// ------------------------------------------------------------------ the sound

struct ClipSound
{
	bool game = true;
	bool voices = true;
};

/**
 * A clip's sound between two moments of its own clock: 48 kHz, two channels, interleaved. The pieces
 * came over a network: each track runs on without a seam, a gap is a gap, and what came in a heap after
 * a stall is not stretched out. Nobody who is left out is heard.
 */
std::vector<int16_t> MixClip(const Clip &clip, uint32_t from_ms, uint32_t to_ms, const ClipSound &sound);

// ------------------------------------------------------------------ the picture

enum class ClipFormat : uint8_t { Wide = 0, Upright = 1 };
/** An upright clip's layouts; a wide one has the webcams over the game. */
enum class ClipLayout : uint8_t { Friends = 0, Whole = 1, Game = 2 };

struct ClipRect
{
	float x = 0, y = 0, w = 0, h = 0;
};

struct ClipTile
{
	uint8_t slot = 0;
	ClipRect at;
	float radius = 0;
	/** The height of the name's letters in it, 0: no name. */
	float text = 0;
};

/** Where everything is in a clip's picture, in its own pixels (1920 x 1080 or 1080 x 1920). */
struct ClipScene
{
	uint32_t width = 1920;
	uint32_t height = 1080;
	/** The game: where it is, and which part of it (of 0 to 1 each way). */
	ClipRect game;
	ClipRect game_part;
	/** The game again behind everything, blurred and darker (Whole). */
	bool backdrop = false;
	/** The webcams; without one, the players' own pictures (Friends with no webcam at all). */
	std::vector<ClipTile> tiles;
	/** The players' names with their small pictures, in a row from here (Game); none when h is 0. */
	ClipRect names;
	/** Where the icon and "controltogether.com" begin: the left and the bottom of it, and its height. */
	ClipRect mark;
};

struct ClipChoice
{
	ClipFormat format = ClipFormat::Wide;
	ClipLayout layout = ClipLayout::Friends;
	bool cams = true;
	bool names = true;
	/** Which part of the game an upright clip shows where it cannot show all of it: 0 left, 0.5 the middle, 1 right. */
	float focus = 0.5f;
};

/**
 * Where everything goes. `cams`: the slots with a webcam in this clip, `people`: everybody in it
 * (without those left out), both in the order they are shown; the game's size in pixels.
 */
ClipScene LayOutClip(const ClipChoice &choice, uint32_t game_width, uint32_t game_height,
	const std::vector<uint8_t> &cams, const std::vector<uint8_t> &people);

// ------------------------------------------------------------------ the file

/**
 * Writes an MP4 of H.264 and AAC in memory: one picture track, one sound track, the index in front, so
 * that it plays while it loads. FFmpeg's own is not in every build of the app, and the phones have none.
 */
class Mp4Writer
{
	public:
		/** The picture's size and its parameter sets, each without a start code. */
		void SetVideo(uint32_t width, uint32_t height, const std::vector<uint8_t> &sps, const std::vector<uint8_t> &pps);
		/** AAC: its AudioSpecificConfig, and how many samples at the beginning are the encoder's run-up. */
		void SetAudio(uint32_t rate, uint32_t channels, const std::vector<uint8_t> &config, uint32_t priming);
		/**
		 * One picture, in Annex B (start codes) as encoders give it, with the times it is shown and decoded at
		 * in microseconds from the clip's beginning. Parameter sets, access unit delimiters and filler in it are
		 * left out; the first picture's own parameter sets are taken, also over those set before.
		 */
		bool AddVideo(const uint8_t *annexb, size_t size, int64_t pts_us, int64_t dts_us, bool key);
		/** One AAC frame of 1024 samples, without a header. */
		void AddAudio(const uint8_t *data, size_t size);
		size_t Pictures() const { return video.size(); }
		/** The whole file; empty if there is no picture. `end_us`: when the last picture ends. */
		std::vector<uint8_t> Finish(int64_t end_us);

	private:
		struct Sample
		{
			std::vector<uint8_t> data;
			int64_t pts = 0; // in the track's time scale
			int64_t dts = 0;
			bool key = false;
		};
		uint32_t width = 0, height = 0;
		std::vector<uint8_t> sps, pps;
		uint32_t rate = 0, channels = 0, priming = 0;
		std::vector<uint8_t> audio_config;
		std::vector<Sample> video, audio;
};

/** The NAL units of an Annex B buffer, without their start codes: where each begins and how long it is. */
std::vector<std::pair<size_t, size_t>> NalUnits(const uint8_t *data, size_t size);

} // namespace coplay

#endif // COPLAY_CLIP_H
