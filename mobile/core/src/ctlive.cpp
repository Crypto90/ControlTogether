// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live (include/ctlive.h), as the desktop's live::Engine (gui/src/livestream.cpp): one engine for
// the app. A mixer thread makes the stream's sound on a steady clock and hands it to the app to encode, for
// the wide and the upright picture each once (an alert is heard where it shows); the app hands back AAC and
// H.264. Every place the stream goes to has a thread, a queue and a connection of its own (Outlet;
// ctlive_rtmp.cpp): it takes its shape's pictures and sound, and makes its connection again when it is lost: after 2, 4, 8
// and then every 15 seconds, up to 20 times; a server that could never be reached is given up after three
// tries, until it gets another address or key. When more than 2.5 seconds wait to be sent there, pictures
// are left out for it alone until the next key frame; the sound goes on.

#include "ctclip_internal.h"
#include "ctlive_internal.h"

#include "qrcodegen.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace ctlive {

namespace {

constexpr int kRate = 48000;
constexpr size_t kBlock = 1024;                    // the AAC frame
constexpr size_t kFifoSamples = kRate;             // one second of sound waits at most
constexpr size_t kPrimeSamples = kRate * 60 / 1000; // start a part once 60 ms are there
constexpr size_t kMaxSamples = kRate * 400 / 1000;  // more than this waiting: catch up
constexpr size_t kMaxPages = 32;                    // sounds of web pages at once: a page that makes ever new ones stops here
constexpr int64_t kPageQuietUs = 10000000;          // a page's sound that has not come for so long is over
constexpr int64_t kHereQuietUs = 5000000;           // then this device's output of them is closed
constexpr int kMaxPageFrames = 16384;               // in one piece of a page's sound
constexpr size_t kPageReserve = kRate * 100 / 1000;    // a page's sound waits for this much at first, ...
constexpr size_t kMaxPageReserve = kRate * 400 / 1000; // ... and for at most this much where its pieces come late
constexpr int64_t kMaxBacklogMs = 2500;
/** Asked to stop: what is queued may still go out for this long (as the desktop app, gui/src/livestream.cpp). */
constexpr int64_t kRestMs = 5000;
constexpr int kFirstTries = 3;
constexpr int kReconnectTries = 20;
/** Even a dead upload never holds more than this in memory. */
constexpr int64_t kMaxQueuedBytes = 48 * 1024 * 1024;

int64_t NowUs()
{
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** Stereo float samples at 48 kHz, written by one part of the app and read by the mixer (the desktop's Fifo). */
struct Fifo
{
	std::vector<float> ring;
	size_t capacity = 0;
	size_t read_pos = 0;
	size_t fill = 0;
	bool primed = false;
	/** Sounds that come whole (alerts, the music player): no waiting for a reserve, no catching up. */
	bool whole = false;
	/** So much is there before it starts, and this much is left when it has to catch up. */
	size_t reserve = kPrimeSamples;
	double phase = 0.0;
	float last[2] = {0.0f, 0.0f};

	void Reset(size_t samples)
	{
		capacity = samples;
		ring.assign(samples * 2, 0.0f);
		read_pos = 0;
		fill = 0;
		primed = false;
		phase = 0.0;
		last[0] = last[1] = 0.0f;
	}

	void Clear()
	{
		read_pos = 0;
		fill = 0;
		primed = false;
	}

	void WriteSample(float l, float r)
	{
		if(ring.empty())
			return;
		if(fill == capacity)
		{
			read_pos = (read_pos + 1) % capacity;
			fill--;
		}
		const size_t at = (read_pos + fill) % capacity;
		ring[at * 2] = l;
		ring[at * 2 + 1] = r;
		fill++;
	}

	/** Any rate and channel count, to 48 kHz stereo (linear between two samples). */
	void Write(const int16_t *pcm, size_t frames, int channels, int rate, float gain = 1.0f)
	{
		const double step = static_cast<double>(rate) / kRate;
		for(size_t i = 0; i < frames; i++)
		{
			const float l = pcm[i * channels] / 32768.0f * gain;
			const float r = channels > 1 ? pcm[i * channels + 1] / 32768.0f * gain : l;
			if(rate == kRate)
			{
				WriteSample(l, r);
				continue;
			}
			while(phase < 1.0)
			{
				const float t = static_cast<float>(phase);
				WriteSample(last[0] + (l - last[0]) * t, last[1] + (r - last[1]) * t);
				phase += step;
			}
			phase -= 1.0;
			last[0] = l;
			last[1] = r;
		}
	}

	void MixInto(float *out, size_t count, float gain)
	{
		if(ring.empty())
			return;
		if(!whole)
		{
			// Its clock runs a little faster than ours, or it came in a burst: catch up
			if(fill > reserve + kMaxSamples - kPrimeSamples)
			{
				const size_t drop = fill - reserve;
				read_pos = (read_pos + drop) % capacity;
				fill -= drop;
			}
			if(!primed)
			{
				if(fill < reserve)
					return;
				primed = true;
			}
		}
		const size_t take = std::min(count, fill);
		for(size_t i = 0; i < take; i++)
		{
			const size_t at = (read_pos + i) % capacity;
			out[i * 2] += ring[at * 2] * gain;
			out[i * 2 + 1] += ring[at * 2 + 1] * gain;
		}
		read_pos = (read_pos + take) % capacity;
		fill -= take;
		if(take < count)
			primed = false; // ran dry: wait for a little reserve again
	}
};

/**
 * The sounds of web pages by their names, each a part of its own at its own rate. Their pieces come through the web
 * view and the app's main thread, on a busy device unevenly: how much waits in reserve is learned from how late they were.
 */
struct Pages
{
	struct Page
	{
		Fifo fifo;
		int64_t at_us = 0;
		int64_t dry_us = 0; // it ran dry then, and nothing has come since
	};
	std::map<std::string, Page> all;
	size_t reserve = kPageReserve;

	void Write(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain)
	{
		const int64_t now = NowUs();
		for(auto it = all.begin(); it != all.end();)
			it = now - it->second.at_us > kPageQuietUs ? all.erase(it) : std::next(it);
		auto it = all.find(tap);
		if(it == all.end())
		{
			if(all.size() >= kMaxPages)
				return;
			it = all.emplace(tap, Page()).first;
			it->second.fifo.Reset(kFifoSamples);
		}
		Page &page = it->second;
		// Late, not the next sound after a pause: from now on this much more is kept
		const int64_t late = page.dry_us ? now - page.dry_us : 0;
		if(late > 0 && late < static_cast<int64_t>(kMaxPageReserve) * 1000000 / kRate)
			reserve = std::min(kMaxPageReserve, reserve + static_cast<size_t>(late * kRate / 1000000) + kBlock);
		page.dry_us = 0;
		page.at_us = now;
		page.fifo.reserve = reserve;
		page.fifo.Write(pcm, frames, 2, rate, gain);
	}

	void MixInto(float *out, size_t count)
	{
		const int64_t now = NowUs();
		for(auto &p : all)
		{
			Page &page = p.second;
			Fifo &f = page.fifo;
			// A sound shorter than the reserve: no more of it comes, so it plays as it is
			if(!f.primed && f.fill && now - page.at_us > static_cast<int64_t>(f.reserve) * 1000000 / kRate)
				f.primed = true;
			const bool played = f.primed;
			f.MixInto(out, count, 1.0f);
			if(played && !f.primed)
				page.dry_us = now;
		}
	}

	void Clear()
	{
		for(auto &p : all)
			p.second.fifo.Clear();
	}
};

/** Base64 of exactly `size` bytes, as a web page writes it; false for anything else. */
bool FromBase64(const char *text, size_t length, uint8_t *out, size_t size)
{
	if(length != (size + 2) / 3 * 4)
		return false;
	auto value = [](char c) {
		return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
	};
	const size_t pad = (3 - size % 3) % 3;
	size_t at = 0;
	for(size_t i = 0; i < length; i += 4)
	{
		uint32_t bits = 0;
		for(size_t k = 0; k < 4; k++)
		{
			const bool filled = i + k >= length - pad;
			const int v = filled ? (text[i + k] == '=' ? 0 : -1) : value(text[i + k]);
			if(v < 0)
				return false;
			bits = bits << 6 | static_cast<uint32_t>(v);
		}
		for(int k = 16; k >= 0 && at < size; k -= 8)
			out[at++] = static_cast<uint8_t>(bits >> k);
	}
	return at == size;
}

/** What the pages play on this device: also without a stream, pulled by the app's output. */
struct Here
{
	std::mutex mutex;
	Pages pages;
	int64_t at_us = 0;
	std::vector<float> mix;
};

Here &H()
{
	static Here here;
	return here;
}

using Body = std::shared_ptr<const std::vector<uint8_t>>;

/** One FLV tag body waiting to be sent; every place that takes it has the same one. */
struct Item
{
	uint8_t type = 0; // 8 sound, 9 picture
	int64_t time_ms = 0;
	Body body;
};

/** A session's picture, for the app's drawing of the stream. */
struct Source
{
	void *source = nullptr;
	AskKey ask = nullptr;
	int codec = 0;
	int width = 0;
	int height = 0;
	std::vector<uint8_t> config;
};

const char *StateName(int state)
{
	switch(state)
	{
		case CT_LIVE_CONNECTING: return "connecting";
		case CT_LIVE_LIVE: return "live";
		case CT_LIVE_RECONNECTING: return "reconnecting";
		case CT_LIVE_FAILED: return "failed";
		default: return "off";
	}
}

std::string JsonText(const std::string &s)
{
	std::string o = "\"";
	for(unsigned char c : s)
	{
		switch(c)
		{
			case '"': o += "\\\""; break;
			case '\\': o += "\\\\"; break;
			case '\n': o += "\\n"; break;
			case '\r': o += "\\r"; break;
			case '\t': o += "\\t"; break;
			default:
				if(c < 0x20)
				{
					char buf[8];
					std::snprintf(buf, sizeof(buf), "\\u%04x", c);
					o += buf;
				}
				else
					o += static_cast<char>(c);
		}
	}
	return o + "\"";
}

/** Calls `fn(type, nal, size)` for each NAL unit of H.264 Annex B. */
template<typename Fn> void EachNal(const uint8_t *data, size_t size, Fn fn)
{
	size_t i = 0;
	auto next_start = [&](size_t from, size_t &code_len) -> size_t {
		for(size_t j = from; j + 3 <= size; j++)
		{
			if(data[j] == 0 && data[j + 1] == 0)
			{
				if(data[j + 2] == 1)
				{
					code_len = 3;
					return j;
				}
				if(j + 4 <= size && data[j + 2] == 0 && data[j + 3] == 1)
				{
					code_len = 4;
					return j;
				}
			}
		}
		code_len = 0;
		return size;
	};
	size_t len = 0;
	i = next_start(0, len);
	while(i < size)
	{
		const size_t begin = i + len;
		size_t next_len = 0;
		size_t end = next_start(begin, next_len);
		size_t stop = end;
		// Trailing zeros belong to the next start code
		while(stop > begin && data[stop - 1] == 0)
			stop--;
		if(stop > begin)
			fn(data[begin] & 0x1f, data + begin, stop - begin);
		i = end;
		len = next_len;
	}
}

const char *ShapeName(int shape) { return shape == CT_LIVE_UPRIGHT ? "upright" : "wide"; }

const char kBadAddress[] = "The address is not one the app can use: it starts with rtmp:// or rtmps:// and ends with the stream key.";

class Engine;

/** One place, as the app sees it. */
struct PlaceNumbers
{
	std::string id;
	int shape = CT_LIVE_WIDE;
	int state = CT_LIVE_OFF;
	std::string error;
	int kbps = 0;
	int64_t seconds = 0;
	uint64_t dropped = 0;
	int reconnects = 0;
	/** It was taken away, or changed its shape, and only says goodbye. */
	bool ending = false;
};

/**
 * The connection to one place: its own thread connects, sends what the app's encoders made, and connects anew
 * when it is lost. Its times count from the connection, it starts with a key frame, and what it cannot send in
 * time is left out for it alone, up to the next key frame.
 */
class Outlet
{
	public:
		Outlet(Engine *engine, std::string id, int shape, std::string address);
		~Outlet();

		void Start() { thread = std::thread(&Outlet::Main, this); }
		/** Another address or key: connects anew at once, also after giving up. */
		void SetAddress(const std::string &address);
		/** Says goodbye and ends (after what still waits, for a few seconds at most); does not wait. */
		void End();
		/** Its picture cannot be made: gives up, until it is set again. */
		void GiveUp(const std::string &why);

		const std::string &Id() const { return id; }
		int Shape() const { return shape; }
		/** Its thread is through: nothing more comes. */
		bool Done() const { return done; }
		bool Ending() const { return ending; }
		bool GaveUp() const
		{
			std::lock_guard<std::mutex> lock(mutex);
			return state == CT_LIVE_FAILED;
		}

		struct Took
		{
			/** It waits to be sent there. */
			bool sent = false;
			/** A key frame is needed before anything goes on there. */
			bool want_key = false;
		};
		/** One picture (its shape's); `header`: the AVC header that goes with it, `version` which one that is. */
		Took Picture(const Body &body, const Body &header, uint64_t version, int64_t time_ms, bool key);
		void Sound(const Body &body, int64_t time_ms);
		PlaceNumbers Numbers() const;

	private:
		void Main();
		/** Sends until it ends, gets another address or the connection is lost. */
		void RunLive(Rtmp &rtmp);
		void Fail(std::unique_lock<std::mutex> &lock, const std::string &why);

		/** (with mutex) */
		int64_t BacklogMs() const;
		void Push(uint8_t type, int64_t time_ms, const Body &body)
		{
			queued_bytes += static_cast<int64_t>(body->size());
			queue.push_back({type, time_ms, body});
			cv.notify_all();
		}
		void Forget()
		{
			queue.clear();
			queued_bytes = 0;
		}
		/** (with mutex) What it does now; one whose picture cannot be made has failed already. */
		void SetState(int s)
		{
			if(refused.empty())
				state = s;
		}
		/** Something the connecting and sending must hear of at once: what is waited for is over. */
		bool Called() const { return ending || again || !refused.empty(); }

		Engine *engine;
		const std::string id;
		const int shape;
		std::thread thread;
		mutable std::mutex mutex;
		std::condition_variable cv;

		/** With its key: never logged or shown. */
		std::string address;
		std::atomic<bool> ending{false};
		std::atomic<bool> done{false};
		/** Another address or key came, or it was asked to try again. */
		bool again = false;
		/** GiveUp()'s reason. */
		std::string refused;
		/** Connecting and sending are cut short (Rtmp::Open's stop). */
		std::atomic<bool> cut{false};

		// ---- what waits to be sent
		std::deque<Item> queue;
		int64_t queued_bytes = 0;
		bool accepting = false;
		/** When this connection was made, on the stream's clock: its times count from here. */
		int64_t from_ms = 0;
		bool need_key = true;
		bool dropping = false;
		/** The AVC header sent last on this connection (Pictures::version); 0: none yet. */
		uint64_t header_sent = 0;

		// ---- the numbers
		int state = CT_LIVE_CONNECTING;
		std::string error;
		uint64_t dropped = 0;
		int reconnects = 0;
		int kbps = 0;
		int64_t since_us = 0;
};

class Engine
{
	public:
		// ---- set by the app
		std::mutex cb_mutex;
		ct_live_callbacks cb{};

		ct_live_callbacks Callbacks()
		{
			std::lock_guard<std::mutex> lock(cb_mutex);
			return cb;
		}

		// ---- the stream
		std::mutex run_mutex; // start and stop
		std::thread thread;
		std::atomic<bool> running{false};
		std::atomic<bool> stop{false};
		std::mutex wait_mutex;
		std::condition_variable wait_cv;
		std::string ca_file;
		Metadata meta[CT_LIVE_SHAPES];
		std::atomic<int64_t> t0_us{0};

		// ---- the sound
		std::mutex audio_mutex;
		Fifo game, own, music, room_music, presses;
		/** The alerts' sounds, for the places of each shape. */
		Fifo effects[CT_LIVE_SHAPES];
		/** The web pages' (ct_live_page()), for the places of each shape. */
		Pages pages[CT_LIVE_SHAPES];
		std::map<int, Fifo> voices;
		std::atomic<int> game_level{100}, voices_level{100}, mic_level{100};
		std::atomic<bool> voices_on{true}, mic_on{true}, room_allowed{false};
		std::atomic<uint64_t> left_out{0};

		// ---- the pictures' headers, each shape's own
		struct Pictures
		{
			std::mutex mutex;
			std::vector<uint8_t> sps, pps;
			/** The FLV tag with the newest parameter sets; null before they came. */
			Body header;
			/** Which header that is; counts on over streams. */
			uint64_t version = 0;
			int64_t last_key_ask_us = 0;
		};
		Pictures pictures[CT_LIVE_SHAPES];

		// ---- the places (locked before an Outlet's own mutex, never after)
		mutable std::mutex out_mutex;
		std::vector<std::shared_ptr<Outlet>> outlets;

		// ---- the numbers
		std::atomic<uint64_t> frames{0};
		std::atomic<int64_t> live_since_us{0};
		mutable std::mutex stats_mutex;
		std::string encoder;
		/** scheme://host[:port] of the first place's server: never the key. */
		std::string shown;
		/** How the last stream ended: CT_LIVE_FAILED with why, and the places as they were then. */
		int ended = CT_LIVE_OFF;
		std::string ended_error;
		std::vector<PlaceNumbers> ended_places;

		// ---- the game picture
		std::mutex src_mutex;
		std::condition_variable src_cv;
		Source current;
		int asking = 0;
		/** Sessions being freed: what they still hand over is ignored. */
		std::vector<void *> gone;

		bool GoneLocked(void *source) const { return std::find(gone.begin(), gone.end(), source) != gone.end(); }

		int64_t ClockMs() const { return (NowUs() - t0_us.load()) / 1000; }

		void AskKeyframe(int shape)
		{
			const ct_live_callbacks c = Callbacks();
			if(c.keyframe)
				c.keyframe(c.user, shape);
		}

		/** The session whose picture plays is asked for a key frame (never one that has gone). */
		void AskGameKeyframe()
		{
			AskKey ask = nullptr;
			void *source = nullptr;
			{
				std::lock_guard<std::mutex> lock(src_mutex);
				ask = current.ask;
				source = current.source;
				if(!ask || !source)
					return;
				asking++;
			}
			ask(source);
			{
				std::lock_guard<std::mutex> lock(src_mutex);
				asking--;
			}
			src_cv.notify_all();
		}

		/** The FLV tag for new parameter sets; null while one of them is missing. */
		static Body AvcHeader(const std::vector<uint8_t> &sps, const std::vector<uint8_t> &pps)
		{
			if(sps.size() < 4 || pps.empty())
				return nullptr;
			std::vector<uint8_t> b = {0x17, 0x00, 0, 0, 0};
			b.push_back(1);
			b.push_back(sps[1]);
			b.push_back(sps[2]);
			b.push_back(sps[3]);
			b.push_back(0xff); // four bytes of NAL length
			b.push_back(0xe1); // one SPS
			b.push_back(static_cast<uint8_t>(sps.size() >> 8));
			b.push_back(static_cast<uint8_t>(sps.size()));
			b.insert(b.end(), sps.begin(), sps.end());
			b.push_back(1);
			b.push_back(static_cast<uint8_t>(pps.size() >> 8));
			b.push_back(static_cast<uint8_t>(pps.size()));
			b.insert(b.end(), pps.begin(), pps.end());
			return std::make_shared<const std::vector<uint8_t>>(std::move(b));
		}

		/** The newest header of this shape, and which one it is. */
		Body Header(int shape, uint64_t &version)
		{
			Pictures &p = pictures[shape];
			std::lock_guard<std::mutex> lock(p.mutex);
			version = p.header ? p.version : 0;
			return p.header;
		}

		/** Whether a place still gets through, or may. */
		bool Trying() const
		{
			std::lock_guard<std::mutex> lock(out_mutex);
			return TryingLocked();
		}
		bool TryingLocked() const
		{
			return std::any_of(outlets.begin(), outlets.end(), [](const auto &o) { return !o->Done() && !o->GaveUp(); });
		}

		bool Uses(int shape) const
		{
			if(shape < 0 || shape >= CT_LIVE_SHAPES || !running || stop)
				return false;
			std::lock_guard<std::mutex> lock(out_mutex);
			return std::any_of(outlets.begin(), outlets.end(),
				[shape](const auto &o) { return o->Shape() == shape && !o->Done() && !o->Ending() && !o->GaveUp(); });
		}

		// ------------------------------------------------------------------ the mixer

		void Main()
		{
			const int64_t t0 = t0_us.load();
			int64_t block = 0;
			std::vector<float> all(kBlock * 2), mix[CT_LIVE_SHAPES];
			std::vector<int16_t> pcm(kBlock * 2);
			while(!stop && Tidy())
			{
				const int64_t due = t0 + (block + 1) * static_cast<int64_t>(kBlock) * 1000000 / kRate;
				const int64_t now = NowUs();
				if(now < due)
				{
					std::unique_lock<std::mutex> lk(wait_mutex);
					wait_cv.wait_for(lk, std::chrono::microseconds(due - now), [this] { return stop.load(); });
					continue;
				}
				// Held up for more than a second (the device was asleep, say): carry on from now
				if(now - due > 1000000)
				{
					block = (now - t0) * kRate / 1000000 / static_cast<int64_t>(kBlock);
					continue;
				}
				std::fill(all.begin(), all.end(), 0.0f);
				bool wanted[CT_LIVE_SHAPES];
				for(int i = 0; i < CT_LIVE_SHAPES; i++)
					wanted[i] = Uses(i);
				{
					std::lock_guard<std::mutex> lock(audio_mutex);
					game.MixInto(all.data(), kBlock, game_level / 100.0f);
					const float v = voices_on ? voices_level / 100.0f : 0.0f;
					for(auto &f : voices)
						f.second.MixInto(all.data(), kBlock, v);
					own.MixInto(all.data(), kBlock, mic_on ? mic_level / 100.0f : 0.0f);
					music.MixInto(all.data(), kBlock, 1.0f);
					room_music.MixInto(all.data(), kBlock, room_allowed ? game_level / 100.0f : 0.0f);
					presses.MixInto(all.data(), kBlock, 1.0f);
					for(int i = 0; i < CT_LIVE_SHAPES; i++)
					{
						if(!wanted[i])
						{
							effects[i].Clear(); // nobody hears it: not later either
							pages[i].Clear();
							continue;
						}
						mix[i] = all;
						effects[i].MixInto(mix[i].data(), kBlock, 1.0f);
						pages[i].MixInto(mix[i].data(), kBlock);
					}
				}
				const int64_t time_ms = block * static_cast<int64_t>(kBlock) * 1000 / kRate;
				block++;
				const ct_live_callbacks c = Callbacks();
				for(int i = 0; i < CT_LIVE_SHAPES && c.audio; i++)
				{
					if(!wanted[i])
						continue;
					for(size_t k = 0; k < kBlock * 2; k++)
						pcm[k] = static_cast<int16_t>(std::clamp(mix[i][k], -1.0f, 1.0f) * 32767.0f);
					c.audio(c.user, i, pcm.data(), kBlock, time_ms);
				}
			}
		}

		// ------------------------------------------------------------------ the places

		/** (with out_mutex) No place is left that may still get through: the stream ends, and says how. */
		bool OverLocked()
		{
			if(stop || TryingLocked())
				return stop;
			// Every place gave up: say why. The last one was taken away: simply over
			std::lock_guard<std::mutex> lock(stats_mutex);
			ended = CT_LIVE_OFF;
			for(const auto &o : outlets)
			{
				if(o->Done())
					continue;
				ended = CT_LIVE_FAILED;
				ended_places.push_back(o->Numbers());
				if(!ended_places.back().error.empty())
					ended_error = ended_places.back().error;
			}
			stop = true;
			return true;
		}

		/** Forgets the places that ended; false when the stream is over. */
		bool Tidy()
		{
			std::vector<std::shared_ptr<Outlet>> through; // joined after the lock is let go
			std::lock_guard<std::mutex> lock(out_mutex);
			for(auto it = outlets.begin(); it != outlets.end();)
			{
				if((*it)->Done())
				{
					through.push_back(*it);
					it = outlets.erase(it);
				}
				else
					++it;
			}
			return !OverLocked();
		}

		/** Every place says goodbye; waits for them, a few seconds at most. */
		void End()
		{
			std::vector<std::shared_ptr<Outlet>> last;
			{
				std::lock_guard<std::mutex> lock(out_mutex);
				stop = true;
				for(const auto &o : outlets)
					o->End();
				last = outlets;
			}
			for(const auto &o : last)
			{
				while(!o->Done())
				{
					std::unique_lock<std::mutex> lk(wait_mutex);
					wait_cv.wait_for(lk, std::chrono::milliseconds(20), [&o] { return o->Done(); });
				}
			}
			{
				std::lock_guard<std::mutex> lock(out_mutex);
				outlets.clear();
			}
			last.clear();
			running = false;
		}

		bool SetPlace(const std::string &id, const std::string &address, int shape)
		{
			if(id.empty() || shape < 0 || shape >= CT_LIVE_SHAPES)
				return false;
			std::lock_guard<std::mutex> lock(out_mutex);
			if(!running || OverLocked())
				return false;
			for(const auto &o : outlets)
			{
				if(o->Id() == id && o->Shape() == shape && !o->Ending() && !o->Done())
				{
					o->SetAddress(address);
					return true;
				}
			}
			// New, or in the other shape now, or switched on again while it says goodbye: that one ends, this one begins
			for(const auto &o : outlets)
			{
				if(o->Id() == id)
					o->End();
			}
			outlets.push_back(std::make_shared<Outlet>(this, id, shape, address));
			outlets.back()->Start();
			return true;
		}

		void RemovePlace(const std::string &id)
		{
			std::lock_guard<std::mutex> lock(out_mutex);
			for(const auto &o : outlets)
			{
				if(o->Id() == id)
					o->End();
			}
		}

		void NoPicture(int shape, const std::string &why)
		{
			std::lock_guard<std::mutex> lock(out_mutex);
			for(const auto &o : outlets)
			{
				if(o->Shape() == shape)
					o->GiveUp(why);
			}
		}

		// ------------------------------------------------------------------ from the app

		void Video(int shape, const uint8_t *data, size_t size, int64_t time_ms, bool key)
		{
			// The parameter sets are kept even before the stream runs (an encoder's codec config may come first)
			if(!data || !size || shape < 0 || shape >= CT_LIVE_SHAPES)
				return;
			auto body = std::make_shared<std::vector<uint8_t>>();
			body->reserve(size + 64);
			body->assign({0x27, 0x01, 0, 0, 0});
			std::vector<uint8_t> new_sps, new_pps;
			bool idr = false;
			EachNal(data, size, [&](int type, const uint8_t *nal, size_t n) {
				if(type == 7)
					new_sps.assign(nal, nal + n);
				else if(type == 8)
					new_pps.assign(nal, nal + n);
				else if(type == 9)
					return; // access unit delimiters: FLV has none
				else
				{
					idr = idr || type == 5;
					body->push_back(static_cast<uint8_t>(n >> 24));
					body->push_back(static_cast<uint8_t>(n >> 16));
					body->push_back(static_cast<uint8_t>(n >> 8));
					body->push_back(static_cast<uint8_t>(n));
					body->insert(body->end(), nal, nal + n);
				}
			});
			key = key || idr;
			if(key)
				(*body)[0] = 0x17;
			Pictures &p = pictures[shape];
			Body header;
			uint64_t version = 0;
			{
				std::lock_guard<std::mutex> lock(p.mutex);
				const bool other_sps = !new_sps.empty() && new_sps != p.sps;
				const bool other_pps = !new_pps.empty() && new_pps != p.pps;
				if(other_sps)
					p.sps = new_sps;
				if(other_pps)
					p.pps = new_pps;
				if(other_sps || other_pps)
				{
					p.header = AvcHeader(p.sps, p.pps);
					p.version++;
				}
				header = p.header;
				version = p.header ? p.version : 0;
			}
			if(body->size() <= 5 || !running)
				return;
			Outlet::Took took;
			{
				const Body picture = std::move(body);
				std::lock_guard<std::mutex> lock(out_mutex);
				for(const auto &o : outlets)
				{
					if(o->Shape() != shape)
						continue;
					const Outlet::Took t = o->Picture(picture, header, version, time_ms, key);
					took.sent = took.sent || t.sent;
					took.want_key = took.want_key || t.want_key;
				}
			}
			if(took.sent)
				frames++;
			if(!took.want_key)
				return;
			{
				// At most once a second, whoever wants one
				std::lock_guard<std::mutex> lock(p.mutex);
				const int64_t now = NowUs();
				if(now - p.last_key_ask_us <= 1000000)
					return;
				p.last_key_ask_us = now;
			}
			AskKeyframe(shape);
		}

		void Audio(int shape, const uint8_t *data, size_t size, int64_t time_ms)
		{
			if(!running || !data || !size || shape < 0 || shape >= CT_LIVE_SHAPES)
				return;
			auto body = std::make_shared<std::vector<uint8_t>>();
			body->reserve(size + 2);
			body->assign({0xaf, 0x01});
			body->insert(body->end(), data, data + size);
			const Body sound = std::move(body);
			std::lock_guard<std::mutex> lock(out_mutex);
			for(const auto &o : outlets)
			{
				if(o->Shape() == shape)
					o->Sound(sound, time_ms);
			}
		}

		void Pcm(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate)
		{
			if(!running || !pcm || !frames || channels < 1 || channels > 8 || rate < 8000 || rate > 384000)
				return;
			std::lock_guard<std::mutex> lock(audio_mutex);
			switch(part)
			{
				case CT_LIVE_GAME:
					game.Write(pcm, frames, channels, rate);
					break;
				case CT_LIVE_VOICE: {
					if(!voices_on || slot < 0 || slot > 63 || (left_out.load() & (1ull << slot)))
						return;
					Fifo &f = voices[slot];
					if(f.ring.empty())
						f.Reset(kFifoSamples);
					f.Write(pcm, frames, channels, rate);
					break;
				}
				case CT_LIVE_MIC:
					if(mic_on)
						own.Write(pcm, frames, channels, rate);
					break;
				case CT_LIVE_EFFECT:
					for(int i = 0; i < CT_LIVE_SHAPES; i++)
					{
						if(slot != 0 && !(slot & (1 << i)))
							continue;
						effects[i].phase = 0.0;
						effects[i].last[0] = effects[i].last[1] = 0.0f;
						effects[i].Write(pcm, frames, channels, rate);
					}
					break;
				case CT_LIVE_MUSIC:
					music.Write(pcm, frames, channels, rate);
					break;
				case CT_LIVE_ROOM_MUSIC:
					if(room_allowed)
						room_music.Write(pcm, frames, channels, rate);
					break;
				case CT_LIVE_PRESSES:
					presses.Write(pcm, frames, channels, rate);
					break;
				default:
					break;
			}
		}

		void Page(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain, unsigned shapes)
		{
			if(!running)
				return;
			for(int i = 0; i < CT_LIVE_SHAPES; i++)
			{
				if(!(shapes & (1u << i)) || !Uses(i))
					continue;
				std::lock_guard<std::mutex> lock(audio_mutex);
				pages[i].Write(tap, pcm, frames, rate, gain);
			}
		}

		bool Start(const ct_live_picture *shapes, int audio_kbps, const char *ca, const ct_live_place *places, size_t count, std::string &why)
		{
			std::lock_guard<std::mutex> lock(run_mutex);
			if(running)
			{
				if(stop || !Trying())
				{
					why = "The last stream is still ending. Try again in a moment.";
					return false;
				}
				return true; // live already
			}
			if(thread.joinable())
				thread.join();
			Url first;
			bool any = false;
			for(size_t i = 0; places && i < count && !any; i++)
				any = places[i].id && *places[i].id && places[i].url && ParseUrl(places[i].url, first);
			if(!any || !shapes)
			{
				why = kBadAddress;
				return false;
			}
			ca_file = ca ? ca : "";
			for(int i = 0; i < CT_LIVE_SHAPES; i++)
			{
				meta[i].width = std::max(180, shapes[i].width) & ~1;
				meta[i].height = std::max(180, shapes[i].height) & ~1;
				meta[i].fps = std::clamp(shapes[i].fps, 10, 60);
				meta[i].video_kbps = std::clamp(shapes[i].video_kbps, 100, 50000);
				meta[i].audio_kbps = std::clamp(audio_kbps, 32, 512);
			}
			{
				std::lock_guard<std::mutex> l(audio_mutex);
				game.Reset(kFifoSamples);
				own.Reset(kFifoSamples);
				voices.clear();
				for(Pages &p : pages)
					p.all.clear();
				// Up to 20 seconds of alert sounds may wait
				for(Fifo &f : effects)
				{
					f.Reset(kRate * 20);
					f.whole = true;
				}
				// The music player keeps a fraction of a second ahead
				music.Reset(kRate * 2);
				music.whole = true;
				// The room's music comes at its own pace, as the game sound does
				room_music.Reset(kFifoSamples);
				// The controller presses come in pieces with sound in them, each played as it comes
				presses.Reset(kRate * 2);
				presses.whole = true;
			}
			frames = 0;
			live_since_us = 0;
			{
				std::lock_guard<std::mutex> l(stats_mutex);
				ended = CT_LIVE_OFF;
				ended_error.clear();
				ended_places.clear();
				shown = first.shown;
			}
			t0_us = NowUs();
			{
				std::lock_guard<std::mutex> l(out_mutex);
				outlets.clear();
				for(size_t i = 0; i < count; i++)
				{
					const std::string id = places[i].id ? places[i].id : "";
					if(id.empty() || std::any_of(outlets.begin(), outlets.end(), [&](const auto &o) { return o->Id() == id; }))
						continue;
					outlets.push_back(std::make_shared<Outlet>(this, id, places[i].shape == CT_LIVE_UPRIGHT ? CT_LIVE_UPRIGHT : CT_LIVE_WIDE,
						places[i].url ? places[i].url : ""));
				}
				stop = false;
				running = true;
				for(const auto &o : outlets)
					o->Start();
			}
			thread = std::thread([this] {
				Main();
				End();
			});
			// The app's drawing of the game picture starts with the newest parameter sets and a key frame
			Source s;
			{
				std::lock_guard<std::mutex> l(src_mutex);
				s = current;
			}
			const ct_live_callbacks c = Callbacks();
			if(s.source && !s.config.empty() && c.video_config)
				c.video_config(c.user, s.codec, s.width, s.height, s.config.data(), s.config.size());
			AskGameKeyframe();
			return true;
		}

		void RequestStop()
		{
			std::lock_guard<std::mutex> lock(run_mutex);
			if(!running)
				return;
			std::lock_guard<std::mutex> l(out_mutex);
			OverLocked(); // one that has failed already stays that
			stop = true;
			wait_cv.notify_all();
			for(const auto &o : outlets)
				o->End();
		}

		void Shutdown()
		{
			RequestStop();
			std::lock_guard<std::mutex> lock(run_mutex);
			if(thread.joinable())
				thread.join();
		}

		/** All places together, and each. */
		struct Sum
		{
			int state = CT_LIVE_OFF;
			std::string error;
			int kbps = 0;
			uint64_t dropped = 0;
			int reconnects = 0;
			std::vector<PlaceNumbers> places;
		};

		Sum Numbers() const
		{
			Sum sum;
			// The best any place has: live, else being made again, else on its way
			auto rank = [](int state) { return state == CT_LIVE_LIVE ? 3 : state == CT_LIVE_RECONNECTING ? 2 : state == CT_LIVE_CONNECTING ? 1 : 0; };
			std::lock_guard<std::mutex> lock(out_mutex);
			{
				std::lock_guard<std::mutex> s(stats_mutex);
				if(!running || ended == CT_LIVE_FAILED)
				{
					sum.state = ended;
					sum.error = ended_error;
					sum.places = ended_places;
					return sum;
				}
			}
			for(const auto &o : outlets)
			{
				if(o->Done())
					continue;
				PlaceNumbers n = o->Numbers();
				if(sum.state == CT_LIVE_OFF || rank(n.state) > rank(sum.state))
					sum.state = n.state;
				sum.kbps += n.kbps;
				sum.dropped += n.dropped;
				sum.reconnects += n.reconnects;
				if(n.state != CT_LIVE_LIVE && !n.error.empty())
					sum.error = n.error;
				// One that comes back while the old connection still says goodbye: the new one counts
				auto same = std::find_if(sum.places.begin(), sum.places.end(), [&n](const PlaceNumbers &p) { return p.id == n.id; });
				if(same == sum.places.end())
					sum.places.push_back(std::move(n));
				else if(!n.ending)
					*same = std::move(n);
			}
			return sum;
		}

		std::string StatsJson()
		{
			const Sum sum = Numbers();
			const int64_t since = live_since_us;
			const bool on = since > 0 && sum.state != CT_LIVE_OFF && sum.state != CT_LIVE_FAILED;
			std::string j = "{\"state\":\"" + std::string(StateName(sum.state)) + "\"";
			j += ",\"kbps\":" + std::to_string(sum.kbps);
			j += ",\"frames\":" + std::to_string(frames.load());
			j += ",\"dropped\":" + std::to_string(sum.dropped);
			j += ",\"seconds\":" + std::to_string(on ? (NowUs() - since) / 1000000 : 0);
			j += ",\"reconnects\":" + std::to_string(sum.reconnects);
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				j += ",\"encoder\":" + JsonText(encoder);
				j += ",\"error\":" + JsonText(sum.error);
				j += ",\"server\":" + JsonText(shown);
			}
			j += ",\"places\":{";
			bool first = true;
			for(const PlaceNumbers &p : sum.places)
			{
				j += (first ? "" : ",") + JsonText(p.id) + ":{\"shape\":\"" + ShapeName(p.shape) + "\",\"state\":\"" + StateName(p.state) + "\"";
				j += ",\"error\":" + JsonText(p.error);
				j += ",\"kbps\":" + std::to_string(p.kbps);
				j += ",\"seconds\":" + std::to_string(p.seconds);
				j += ",\"dropped\":" + std::to_string(p.dropped);
				j += ",\"reconnects\":" + std::to_string(p.reconnects) + "}";
				first = false;
			}
			return j + "}}";
		}
};

// ------------------------------------------------------------------ one place

Outlet::Outlet(Engine *engine, std::string id, int shape, std::string address)
	: engine(engine), id(std::move(id)), shape(shape), address(std::move(address))
{
}

Outlet::~Outlet()
{
	End();
	if(thread.joinable())
		thread.join();
}

void Outlet::SetAddress(const std::string &other)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(other == address && state != CT_LIVE_FAILED && refused.empty())
		return;
	address = other;
	refused.clear();
	if(state == CT_LIVE_FAILED)
		state = CT_LIVE_CONNECTING; // it counts as trying from here on, not once its thread woke up
	again = true;
	cut = true;
	cv.notify_all();
}

void Outlet::End()
{
	std::lock_guard<std::mutex> lock(mutex);
	ending = true;
	cut = true;
	cv.notify_all();
}

void Outlet::GiveUp(const std::string &why)
{
	std::lock_guard<std::mutex> lock(mutex);
	const bool gave_up = state == CT_LIVE_FAILED;
	error = why.empty() ? "This device could not draw the stream's picture." : why;
	state = CT_LIVE_FAILED;
	if(gave_up)
		return;
	refused = error;
	cut = true;
	cv.notify_all();
}

int64_t Outlet::BacklogMs() const
{
	const Metadata &meta = engine->meta[shape];
	return queued_bytes * 8 / std::max(1, meta.video_kbps + meta.audio_kbps);
}

PlaceNumbers Outlet::Numbers() const
{
	std::lock_guard<std::mutex> lock(mutex);
	PlaceNumbers n;
	n.id = id;
	n.shape = shape;
	n.state = state;
	n.error = error;
	n.kbps = state == CT_LIVE_LIVE ? kbps : 0;
	n.seconds = state == CT_LIVE_LIVE && since_us ? (NowUs() - since_us) / 1000000 : 0;
	n.dropped = dropped;
	n.reconnects = reconnects;
	n.ending = ending;
	return n;
}

Outlet::Took Outlet::Picture(const Body &body, const Body &header, uint64_t version, int64_t time_ms, bool key)
{
	Took took;
	std::lock_guard<std::mutex> lock(mutex);
	// Taken before this connection, by an encoder that is far behind: it has no time in this stream. The key frame
	// asked for when it began is still to come (until 1.3.9 all of them went out at 0, a jump at the start)
	if(!accepting || time_ms < from_ms)
		return took;
	// The upload cannot keep up: pictures wait for the next key frame, the sound goes on
	if(BacklogMs() > kMaxBacklogMs)
	{
		dropping = true;
		need_key = true;
		dropped++;
		took.want_key = true;
		return took;
	}
	if(need_key && !key)
	{
		if(dropping)
			dropped++;
		took.want_key = true;
		return took;
	}
	if(key && header && header_sent != version)
	{
		Push(9, time_ms, header);
		header_sent = version;
	}
	if(!header_sent)
		return took; // nothing a viewer could decode yet
	if(queued_bytes + static_cast<int64_t>(body->size()) > kMaxQueuedBytes)
	{
		// Never a hole a viewer's decoder would trip over: on from the next key frame
		dropping = true;
		need_key = true;
		dropped++;
		return took;
	}
	need_key = false;
	dropping = false;
	Push(9, time_ms, body);
	took.sent = true;
	return took;
}

void Outlet::Sound(const Body &body, int64_t time_ms)
{
	std::lock_guard<std::mutex> lock(mutex);
	if(accepting && time_ms >= from_ms && queued_bytes + static_cast<int64_t>(body->size()) <= kMaxQueuedBytes)
		Push(8, time_ms, body);
}

/** Gives up (with the lock): waits until it gets another address or key, or ends. */
void Outlet::Fail(std::unique_lock<std::mutex> &lock, const std::string &why)
{
	error = why;
	refused.clear();
	state = CT_LIVE_FAILED;
	engine->wait_cv.notify_all();
	cv.wait(lock, [this] { return ending || again; });
}

void Outlet::Main()
{
	bool was_live = false;
	int failures = 0;
	for(;;)
	{
		Url url;
		{
			std::unique_lock<std::mutex> lock(mutex);
			if(ending)
				break;
			if(!refused.empty())
			{
				Fail(lock, std::string(refused));
				was_live = false;
				continue;
			}
			if(again)
				failures = 0;
			again = false;
			cut = false;
			if(!ParseUrl(address, url))
			{
				Fail(lock, kBadAddress);
				was_live = false;
				continue;
			}
			SetState(was_live ? CT_LIVE_RECONNECTING : CT_LIVE_CONNECTING);
		}
		Rtmp rtmp;
		std::string why;
		if(rtmp.Open(url, engine->ca_file, cut, why) && rtmp.SendMetadata(engine->meta[shape]))
		{
			failures = 0;
			was_live = true;
			RunLive(rtmp);
			bool lost;
			{
				std::lock_guard<std::mutex> lock(mutex);
				lost = !Called();
			}
			rtmp.Close(!lost);
			std::lock_guard<std::mutex> lock(mutex);
			if(ending)
				break;
			if(!refused.empty())
				continue;
			reconnects++;
			if(lost)
				error = "The connection to the server was lost (" + (rtmp.Error().empty() ? std::string("it closed") : rtmp.Error()) + ").";
		}
		else
		{
			rtmp.Close(false);
			std::unique_lock<std::mutex> lock(mutex);
			if(Called())
				continue;
			failures++;
			error = why.empty() ? "The server did not take the stream. Check the address and the stream key." : why;
			if(failures >= (was_live ? kReconnectTries : kFirstTries))
			{
				Fail(lock, std::string(error));
				was_live = false;
				continue;
			}
		}
		// Wait a little longer after each failed try: 2, 4, 8, 15, 15, ... seconds
		std::unique_lock<std::mutex> lock(mutex);
		SetState(was_live ? CT_LIVE_RECONNECTING : CT_LIVE_CONNECTING);
		cv.wait_for(lock, std::chrono::seconds(std::min(15, 1 << std::min(failures + 1, 4))), [this] { return Called(); });
	}
	{
		std::lock_guard<std::mutex> lock(mutex);
		state = CT_LIVE_OFF;
		accepting = false;
		Forget();
	}
	done = true;
	engine->wait_cv.notify_all();
}

void Outlet::RunLive(Rtmp &rtmp)
{
	// The sound's and the picture's headers first, then what comes from now
	{
		const std::vector<uint8_t> aac = {0xaf, 0x00, 0x11, 0x90};
		rtmp.Send(8, 0, aac.data(), aac.size());
	}
	uint64_t version = 0;
	if(const Body avc = engine->Header(shape, version))
		rtmp.Send(9, 0, avc->data(), avc->size());
	int64_t base_ms = 0;
	{
		std::lock_guard<std::mutex> lock(mutex);
		Forget();
		header_sent = version;
		base_ms = from_ms = engine->ClockMs();
		need_key = true;
		dropping = false;
		accepting = true;
		SetState(CT_LIVE_LIVE);
		if(refused.empty())
			error.clear();
		kbps = 0;
		since_us = NowUs();
	}
	int64_t none = 0;
	engine->live_since_us.compare_exchange_strong(none, NowUs());
	engine->AskKeyframe(shape);
	int64_t rate_at = NowUs();
	uint64_t rate_bytes = rtmp.BytesSent();
	int64_t rest_until = 0; // asked to stop: until then what is queued still goes out, nothing new
	for(;;)
	{
		Item item;
		{
			std::unique_lock<std::mutex> lock(mutex);
			if(!rest_until)
				cv.wait_for(lock, std::chrono::milliseconds(50), [this] { return !queue.empty() || Called(); });
			if(again || !refused.empty())
				break;
			if(!rest_until && ending)
			{
				// Those seconds were played already: thrown away (until 1.3.7), a slow upload lost a stream's end
				accepting = false;
				rest_until = NowUs() + kRestMs * 1000;
			}
			if(rest_until && (queue.empty() || NowUs() > rest_until))
				break;
			if(!queue.empty())
			{
				item = std::move(queue.front());
				queue.pop_front();
				queued_bytes -= static_cast<int64_t>(item.body->size());
			}
		}
		if(item.body)
		{
			const int64_t ts = item.time_ms - base_ms; // never below 0: Picture() and Sound() take nothing older
			if(!rtmp.Send(item.type, static_cast<uint32_t>(ts & 0xffffffff), item.body->data(), item.body->size()))
				break;
		}
		if(!rtmp.Poll())
			break;
		const int64_t t = NowUs();
		if(t - rate_at >= 2000000)
		{
			const uint64_t sent = rtmp.BytesSent();
			std::lock_guard<std::mutex> lock(mutex);
			kbps = static_cast<int>((sent - rate_bytes) * 8 * 1000 / static_cast<uint64_t>(std::max<int64_t>(1, t - rate_at)));
			rate_at = t;
			rate_bytes = sent;
		}
	}
	std::lock_guard<std::mutex> lock(mutex);
	accepting = false;
	Forget();
}

Engine &E()
{
	static Engine *engine = new Engine; // lives as long as the app: its threads may still say goodbye at exit
	return *engine;
}

} // namespace

// ------------------------------------------------------------------ the sessions' taps

void VideoConfig(void *source, AskKey ask, int codec, int width, int height, const uint8_t *data, size_t size)
{
	if(!source || !data || !size)
		return;
	ctclip::VideoConfig(codec, width, height, data, size);
	Engine &e = E();
	{
		std::lock_guard<std::mutex> lock(e.src_mutex);
		if(e.GoneLocked(source))
			return;
		e.current.source = source;
		e.current.ask = ask;
		e.current.codec = codec;
		e.current.width = width;
		e.current.height = height;
		e.current.config.assign(data, data + size);
	}
	if(!e.running)
		return;
	const ct_live_callbacks c = e.Callbacks();
	if(c.video_config)
		c.video_config(c.user, codec, width, height, data, size);
}

void VideoFrame(void *source, AskKey ask, const uint8_t *data, size_t size, bool key)
{
	if(!source || !data || !size)
		return;
	ctclip::Video(data, size, key);
	Engine &e = E();
	{
		std::lock_guard<std::mutex> lock(e.src_mutex);
		if(e.GoneLocked(source))
			return;
		if(e.current.source != source)
		{
			// Another session plays now (one that took a lost one's place): its parameter sets come with it
			e.current = Source();
			e.current.source = source;
		}
		e.current.ask = ask;
	}
	if(!e.running)
		return;
	const ct_live_callbacks c = e.Callbacks();
	if(c.video_frame)
		c.video_frame(c.user, data, size, key ? 1 : 0);
}

namespace {
std::mutex device_mutex;
std::map<void *, std::pair<int, int>> device_sizes;
}

void DeviceSize(void *source, int width, int height)
{
	std::lock_guard<std::mutex> lock(device_mutex);
	device_sizes[source] = {width, height};
}

void DeviceVideo(void *source, AskKey ask, const uint8_t *data, size_t size)
{
	if(!source || !data || !size)
		return;
	// The parameter sets in band become the picture's config, as a console's come apart
	std::vector<uint8_t> config;
	bool key = false;
	EachNal(data, size, [&](int type, const uint8_t *nal, size_t n) {
		if(type == 7 || type == 8)
		{
			config.insert(config.end(), {0, 0, 0, 1});
			config.insert(config.end(), nal, nal + n);
		}
		key = key || type == 5;
	});
	if(!config.empty())
	{
		int w = 0, h = 0;
		{
			std::lock_guard<std::mutex> lock(device_mutex);
			auto it = device_sizes.find(source);
			if(it != device_sizes.end())
			{
				w = it->second.first;
				h = it->second.second;
			}
		}
		Source now;
		{
			Engine &e = E();
			std::lock_guard<std::mutex> lock(e.src_mutex);
			now = e.current;
		}
		if(now.source != source || now.config != config)
			VideoConfig(source, ask, CT_CODEC_H264, w, h, config.data(), config.size());
	}
	VideoFrame(source, ask, data, size, key);
}

void Sound(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate)
{
	ctclip::Sound(part, slot, pcm, frames, channels, rate);
	E().Pcm(part, slot, pcm, frames, channels, rate);
}

void SourceGone(void *source)
{
	if(!source)
		return;
	{
		std::lock_guard<std::mutex> lock(device_mutex);
		device_sizes.erase(source);
	}
	ctclip::VideoGone();
	Engine &e = E();
	std::unique_lock<std::mutex> lock(e.src_mutex);
	if(!e.GoneLocked(source))
		e.gone.push_back(source);
	if(e.current.source == source)
		e.current = Source();
	// An ask of it in progress ends before it goes
	e.src_cv.wait(lock, [&e] { return e.asking == 0; });
}

void SourceFreed(void *source)
{
	Engine &e = E();
	std::lock_guard<std::mutex> lock(e.src_mutex);
	e.gone.erase(std::remove(e.gone.begin(), e.gone.end(), source), e.gone.end());
	if(e.current.source == source)
		e.current = Source();
}

std::string RoomTwitch(const std::vector<std::string> &logins)
{
	std::vector<std::string> seen;
	std::string out;
	for(const std::string &l : logins)
	{
		if(!TwitchLogin(l) || std::find(seen.begin(), seen.end(), l) != seen.end() || seen.size() >= 9)
			continue;
		out += (seen.empty() ? "" : ",") + l;
		seen.push_back(l);
	}
	return out;
}

bool TwitchLogin(const std::string &login)
{
	if(login.size() < 3 || login.size() > 25)
		return false;
	for(char c : login)
	{
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			return false;
	}
	return true;
}

} // namespace ctlive

// ------------------------------------------------------------------ ctlive.h

using ctlive::E;

extern "C" {

void ct_live_set_callbacks(const ct_live_callbacks *callbacks)
{
	auto &e = E();
	std::lock_guard<std::mutex> lock(e.cb_mutex);
	e.cb = callbacks ? *callbacks : ct_live_callbacks{};
}

int ct_live_start(const ct_live_picture *pictures, int audio_kbps, const char *ca_file, const ct_live_place *places, size_t count,
	char *error, size_t error_size)
{
	std::string why;
	const bool ok = E().Start(pictures, audio_kbps, ca_file, places, count, why);
	if(error && error_size)
		std::snprintf(error, error_size, "%s", ok ? "" : why.c_str());
	return ok ? 1 : 0;
}

int ct_live_set_place(const char *id, const char *url, int shape) { return E().SetPlace(id ? id : "", url ? url : "", shape) ? 1 : 0; }
void ct_live_remove_place(const char *id) { E().RemovePlace(id ? id : ""); }
int ct_live_uses(int shape) { return E().Uses(shape) ? 1 : 0; }
void ct_live_no_picture(int shape, const char *why) { E().NoPicture(shape, why ? why : ""); }

void ct_live_stop(void) { E().RequestStop(); }
void ct_live_shutdown(void) { E().Shutdown(); }

int ct_live_state(void) { return E().Numbers().state; }

int ct_live_running(void)
{
	auto &e = E();
	return e.running && !e.stop && e.Trying() ? 1 : 0;
}

int64_t ct_live_clock_ms(void)
{
	auto &e = E();
	if(!e.running)
		return 0;
	return e.ClockMs();
}

void ct_live_video(int shape, const uint8_t *annexb, size_t size, int64_t time_ms, int key)
{
	E().Video(shape, annexb, size, time_ms, key != 0);
}

void ct_live_audio(int shape, const uint8_t *aac, size_t size, int64_t time_ms)
{
	E().Audio(shape, aac, size, time_ms);
}

void ct_live_set_encoder(const char *name)
{
	auto &e = E();
	std::lock_guard<std::mutex> lock(e.stats_mutex);
	e.encoder = name ? name : "";
}

void ct_live_want_game_keyframe(void)
{
	E().AskGameKeyframe();
}

void ct_live_pcm(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate)
{
	E().Pcm(part, slot, pcm, frames, channels, rate);
}

size_t ct_live_music_queued(void)
{
	auto &e = E();
	std::lock_guard<std::mutex> lock(e.audio_mutex);
	return e.music.fill;
}

/** A piece of a page's sound, or of the voice's: into the stream and to this device. */
static void PageSound(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain, unsigned shapes, int here)
{
	E().Page(tap, pcm, frames, rate, gain, shapes);
	if(!here)
		return;
	ctlive::Here &h = ctlive::H();
	std::lock_guard<std::mutex> lock(h.mutex);
	h.pages.Write(tap, pcm, frames, rate, gain);
	h.at_us = ctlive::NowUs();
}

int ct_live_page(const char *source, const char *message, size_t size, float gain, unsigned shapes, int here)
{
	static const char kMark[] = "ctpage1|";
	constexpr size_t kMarkSize = sizeof(kMark) - 1;
	if(!source || !*source || !message || size < kMarkSize || std::memcmp(message, kMark, kMarkSize) != 0)
		return CT_LIVE_PAGE_NONE;
	// ctpage1|d|<why>  or  ctpage1|s|<sound>|<rate>|<frames>|<base64>
	std::vector<std::pair<const char *, size_t>> parts;
	const char *at = message + kMarkSize, *end = message + size;
	while(parts.size() < 6)
	{
		const char *next = static_cast<const char *>(std::memchr(at, '|', static_cast<size_t>(end - at)));
		parts.push_back({at, static_cast<size_t>((next ? next : end) - at)});
		if(!next)
			break;
		at = next + 1;
	}
	if(parts[0].second != 1)
		return CT_LIVE_PAGE_NONE;
	if(*parts[0].first == 'd')
		return CT_LIVE_PAGE_DEAF;
	if(*parts[0].first != 's' || parts.size() != 5)
		return CT_LIVE_PAGE_NONE;
	auto number = [](const std::pair<const char *, size_t> &p) {
		int v = 0;
		for(size_t i = 0; i < p.second; i++)
		{
			if(p.first[i] < '0' || p.first[i] > '9' || p.second > 6)
				return -1;
			v = v * 10 + (p.first[i] - '0');
		}
		return p.second ? v : -1;
	};
	const int rate = number(parts[2]), frames = number(parts[3]);
	if(!parts[1].second || parts[1].second > 24 || rate < 8000 || rate > 384000 || frames < 1 || frames > ctlive::kMaxPageFrames)
		return CT_LIVE_PAGE_NONE;
	std::vector<int16_t> pcm(static_cast<size_t>(frames) * 2);
	// Every device this runs on is little endian, as the page wrote it
	if(!ctlive::FromBase64(parts[4].first, parts[4].second, reinterpret_cast<uint8_t *>(pcm.data()), pcm.size() * sizeof(int16_t)))
		return CT_LIVE_PAGE_NONE;
	if(!(gain > 0.0f))
		return CT_LIVE_PAGE_SOUND;
	PageSound(std::string(source) + "/" + std::string(parts[1].first, parts[1].second), pcm.data(), static_cast<size_t>(frames), rate, std::min(gain, 2.0f), shapes, here);
	return CT_LIVE_PAGE_SOUND;
}

void ct_live_voice(const int16_t *pcm, size_t frames, int channels, int rate, float gain, unsigned shapes, int here)
{
	if(!pcm || !frames || frames > static_cast<size_t>(ctlive::kMaxPageFrames) || channels < 1 || channels > 2 || rate < 8000 || rate > 384000 || !(gain > 0.0f))
		return;
	std::vector<int16_t> stereo(frames * 2);
	for(size_t i = 0; i < frames; i++)
	{
		stereo[i * 2] = pcm[i * static_cast<size_t>(channels)];
		stereo[i * 2 + 1] = pcm[i * static_cast<size_t>(channels) + static_cast<size_t>(channels - 1)];
	}
	// No page has this name: theirs have a "/" (above)
	PageSound("chat-voice", stereo.data(), frames, rate, std::min(gain, 2.0f), shapes, here);
}

int ct_live_pages_here(int16_t *pcm, size_t frames)
{
	if(!pcm || !frames)
		return 0;
	ctlive::Here &h = ctlive::H();
	std::lock_guard<std::mutex> lock(h.mutex);
	h.mix.assign(frames * 2, 0.0f);
	h.pages.MixInto(h.mix.data(), frames);
	for(size_t i = 0; i < frames * 2; i++)
		pcm[i] = static_cast<int16_t>(std::clamp(h.mix[i], -1.0f, 1.0f) * 32767.0f);
	return ctlive::NowUs() - h.at_us < ctlive::kHereQuietUs ? 1 : 0;
}

void ct_live_set_levels(int game_percent, int voices_percent, int mic_percent)
{
	auto &e = E();
	e.game_level = std::clamp(game_percent, 0, 200);
	e.voices_level = std::clamp(voices_percent, 0, 200);
	e.mic_level = std::clamp(mic_percent, 0, 200);
}

void ct_live_set_parts(int voices, int mic)
{
	auto &e = E();
	e.voices_on = voices != 0;
	e.mic_on = mic != 0;
	std::lock_guard<std::mutex> lock(e.audio_mutex);
	if(!voices)
		e.voices.clear();
	if(!mic)
		e.own.Clear();
}

void ct_live_set_left_out(uint64_t slots)
{
	auto &e = E();
	e.left_out = slots;
	std::lock_guard<std::mutex> lock(e.audio_mutex);
	for(auto it = e.voices.begin(); it != e.voices.end();)
	{
		if(it->first >= 0 && it->first < 64 && (slots & (1ull << it->first)))
			it = e.voices.erase(it);
		else
			++it;
	}
}

void ct_live_set_room_music(int allowed)
{
	auto &e = E();
	e.room_allowed = allowed != 0;
	if(!allowed)
	{
		std::lock_guard<std::mutex> lock(e.audio_mutex);
		e.room_music.Clear();
	}
}

size_t ct_live_stats_json(char *out, size_t size)
{
	const std::string j = E().StatsJson();
	if(!out || !size)
		return j.size();
	std::snprintf(out, size, "%s", j.c_str());
	return std::min(j.size(), size - 1);
}

size_t ct_qr_svg(const char *text, char *out, size_t size)
{
	if(!text || !out || !size)
		return 0;
	using qrcodegen::QrCode;
	std::string svg;
	try
	{
		const QrCode qr = QrCode::encodeText(text, QrCode::Ecc::MEDIUM);
		const int n = qr.getSize();
		const int border = 2;
		std::string path;
		for(int y = 0; y < n; y++)
		{
			for(int x = 0; x < n; x++)
			{
				if(qr.getModule(x, y))
					path += "M" + std::to_string(x + border) + "," + std::to_string(y + border) + "h1v1h-1z";
			}
		}
		const std::string side = std::to_string(n + 2 * border);
		svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + side + " " + side
			+ "\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"#f3f1ff\"/><path fill=\"#15122b\" d=\""
			+ path + "\"/></svg>";
	}
	catch(...)
	{
		return 0;
	}
	if(svg.size() + 1 > size)
		return 0;
	std::memcpy(out, svg.c_str(), svg.size() + 1);
	return svg.size();
}

} // extern "C"
