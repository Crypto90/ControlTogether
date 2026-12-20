// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips (docs/clips.md): the last 30 seconds of a session, kept as the pieces they came in, and put
// together as a video only when somebody makes one of it. One rule everywhere: the desktop app
// (gui/src/clips.cpp), Android and iOS (mobile/core) use this; the page for web browsers has it in
// JavaScript (web/js/clip/; test/web/clip.test.mjs checks that both read the same file, mix it alike
// and write the same MP4 from test/web/clip-vectors.json). What a clip looks like is one file for all,
// web/js/clip/scene.js.
//
// The pieces: the game's picture as it was encoded, the sounds as 48 kHz samples (the game, and one
// track for each player's voice), each webcam's JPEGs, who is there and how they look, what they press,
// the emotes and the entrances. Nothing is drawn or encoded while one plays, so a clip costs memory only,
// and the format and what is in it are chosen afterwards.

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

/** How much of the session a clip keeps, unless the player chose another length. */
constexpr uint32_t kClipSeconds = 30;
/** The lengths to choose from (Settings › General › Clip length), in seconds; phones have those up to a minute. */
constexpr uint32_t kClipLengths[] = { 15, 30, 60, 120 };
constexpr uint32_t kClipLongestOnPhone = 60;

/** A length as it was kept: one of the choices up to `longest`, or the usual one. */
constexpr uint32_t ClipLength(int64_t seconds, uint32_t longest = 120)
{
	for(uint32_t s : kClipLengths)
	{
		if(s <= longest && s == seconds)
			return s;
	}
	return kClipSeconds;
}

/**
 * How much memory the last `seconds` may take at most, the same in web/js/clip/core.js clipMemory(). A minute of a
 * PS5 at its best is about 220 MB, with the sounds and webcams some more; a phone has less to give.
 */
constexpr size_t ClipMemory(uint32_t seconds, bool phone = false)
{
	const size_t longer = seconds > kClipSeconds ? seconds - kClipSeconds : 0;
	return (phone ? 120 * 30 + 80 * longer : 200 * 30 + 150 * longer) * 1024 * 1024 / 30;
}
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
	Pad = 8,    // what a player presses (WriteClipPad): slot in track
	Style = 9,  // how a player looks, as JSON (ClipStyle): slot in track
	Skin = 10,  // the file of the player's controller skin: slot in track
	Emote = 11, // one thrown, {"pack", "index", "id"}: slot in track
	Entrance = 12, // somebody came in, {"entrance", "name", "seed"}: slot in track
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

/** How many bytes what a player presses takes: the buttons, the triggers, the sticks in 127 steps each way. */
constexpr size_t kClipPadSize = 10;
std::vector<uint8_t> WriteClipPad(const PadState &pad);

/**
 * How a player looks in the clip: the controller's shape ("ds", "ds4", "xb", "" for no controller), its free
 * colour (as PlayerLook has them) where no skin comes with it (ClipPieceKind::Skin), and the nameplate.
 */
struct ClipStyle
{
	std::string shape;
	std::string colour;
	/** The PS4's or the Xbox controller's own colour, where the player chose one. */
	std::string own;
	std::string plate;

	std::string Json() const;
};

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
		/** Another length, also while one plays: longer, it goes on from what it has; shorter, the oldest goes. */
		void SetLimits(const Limits &limits);

		void Config(VideoCodec codec, uint16_t width, uint16_t height, const uint8_t *data, size_t size, uint64_t now_ms);
		void Video(VideoCodec codec, bool key, const uint8_t *data, size_t size, uint64_t now_ms);
		/** Samples as they are: any rate (made 48 kHz here), one channel or two. `frames` for each channel. */
		void Audio(uint8_t track, const int16_t *samples, size_t frames, uint32_t channels, uint32_t rate, uint64_t now_ms);
		void Cam(uint8_t slot, const uint8_t *jpeg, size_t size, uint64_t now_ms);
		void People(const std::vector<ClipPerson> &people, uint64_t now_ms);
		void Talk(uint32_t slots, uint64_t now_ms);
		void Face(uint8_t slot, const uint8_t *picture, size_t size, uint64_t now_ms) { Own(ClipPieceKind::Face, slot, picture, size, now_ms); }
		/** What a player has in the whole clip, the last word counts: Face, Style or Skin. Without data: none. */
		void Own(ClipPieceKind kind, uint8_t slot, const uint8_t *data, size_t size, uint64_t now_ms);
		void Style(uint8_t slot, const ClipStyle &style, uint64_t now_ms);
		/** What a player presses now; kept where it changed. */
		void Pad(uint8_t slot, const PadState &pad, uint64_t now_ms);
		void Emote(uint8_t slot, const std::string &pack, int index, uint32_t id, uint64_t now_ms);
		void Entrance(uint8_t slot, const std::string &entrance, const std::string &name, int seed, uint64_t now_ms);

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
		void Event(ClipPieceKind kind, uint8_t slot, const std::string &json, uint64_t now_ms);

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
		std::map<std::pair<ClipPieceKind, uint8_t>, ClipPiece> own;
		std::map<uint8_t, ClipPiece> cams;
		std::map<uint8_t, ClipPiece> pads;
		std::map<uint8_t, std::vector<uint8_t>> pressed;
};

// ------------------------------------------------------------------ the sound

/** An emote's or an entrance's own sound: 48 kHz, two channels, interleaved. */
struct ClipExtra
{
	/** On the clip's clock. */
	uint32_t ms = 0;
	int gain = 100;
	std::shared_ptr<const std::vector<int16_t>> samples;
};

/** The volumes, in percent. */
struct ClipSound
{
	int game = 100;
	int voice = 100;
	/** Who is not heard (slots). */
	std::vector<uint8_t> silent;
	std::vector<ClipExtra> extra;
};

/**
 * A clip's sound between two moments of its own clock: 48 kHz, two channels, interleaved. The pieces
 * came over a network: each track runs on without a seam, a gap is a gap, and what came in a heap after
 * a stall is not stretched out. Nobody who is left out is heard.
 */
std::vector<int16_t> MixClip(const Clip &clip, uint32_t from_ms, uint32_t to_ms, const ClipSound &sound);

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
