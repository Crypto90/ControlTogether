// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live (include/ctlive.h), as the desktop's live::Engine (gui/src/livestream.cpp): one engine for
// the app. A mixer thread makes the stream's sound on a steady clock and hands it to the app to encode;
// the app hands back AAC and H.264, which wait in one queue for the sending thread. That thread makes
// the connection (ctlive_rtmp.cpp), sends, and makes it again when it is lost: after 2, 4, 8 and then
// every 15 seconds, up to 20 times; a server that could never be reached is given up after three
// tries. When more than 2.5 seconds wait to be sent, pictures are left out until the next key frame;
// the sound goes on.

#include "ctclip_internal.h"
#include "ctlive_internal.h"

#include "qrcodegen.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

namespace ctlive {

namespace {

constexpr int kRate = 48000;
constexpr size_t kBlock = 1024;                    // the AAC frame
constexpr size_t kFifoSamples = kRate;             // one second of sound waits at most
constexpr size_t kPrimeSamples = kRate * 60 / 1000; // start a part once 60 ms are there
constexpr size_t kMaxSamples = kRate * 400 / 1000;  // more than this waiting: catch up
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
	void Write(const int16_t *pcm, size_t frames, int channels, int rate)
	{
		const double step = static_cast<double>(rate) / kRate;
		for(size_t i = 0; i < frames; i++)
		{
			const float l = pcm[i * channels] / 32768.0f;
			const float r = channels > 1 ? pcm[i * channels + 1] / 32768.0f : l;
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
			if(fill > kMaxSamples)
			{
				const size_t drop = fill - kPrimeSamples;
				read_pos = (read_pos + drop) % capacity;
				fill -= drop;
			}
			if(!primed)
			{
				if(fill < kPrimeSamples)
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

/** One FLV tag body waiting to be sent. */
struct Item
{
	uint8_t type = 0; // 8 sound, 9 picture
	int64_t time_ms = 0;
	std::vector<uint8_t> body;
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
		Url url;
		std::string ca_file;
		Metadata meta;
		std::atomic<int64_t> t0_us{0};

		// ---- the sound
		std::mutex audio_mutex;
		Fifo game, own, effects, music, room_music, presses;
		std::map<int, Fifo> voices;
		std::atomic<int> game_level{100}, voices_level{100}, mic_level{100};
		std::atomic<bool> voices_on{true}, mic_on{true}, room_allowed{false};
		std::atomic<uint64_t> left_out{0};

		// ---- what waits to be sent
		std::mutex q_mutex;
		std::condition_variable q_cv;
		std::deque<Item> queue;
		int64_t queued_bytes = 0;
		bool accepting = false;
		/** When this connection was made, on the stream's clock: its times count from here. */
		int64_t from_ms = 0;
		bool need_key = true;
		bool dropping = false;
		bool avc_sent = false;
		std::vector<uint8_t> sps, pps;
		bool avc_dirty = false;
		int64_t last_key_ask_us = 0;

		// ---- the numbers
		mutable std::mutex stats_mutex;
		int state = CT_LIVE_OFF;
		std::string error;
		std::string encoder;
		uint64_t frames = 0;
		uint64_t dropped = 0;
		int reconnects = 0;
		int kbps = 0;
		int64_t live_since_us = 0;
		/** scheme://host[:port] of the stream's server: never the key. */
		std::string shown;

		// ---- the game picture
		std::mutex src_mutex;
		std::condition_variable src_cv;
		Source current;
		int asking = 0;
		/** Sessions being freed: what they still hand over is ignored. */
		std::vector<void *> gone;

		bool GoneLocked(void *source) const { return std::find(gone.begin(), gone.end(), source) != gone.end(); }

		void SetState(int s)
		{
			std::lock_guard<std::mutex> lock(stats_mutex);
			state = s;
			if(s == CT_LIVE_LIVE)
				error.clear();
		}

		void SetError(const std::string &e)
		{
			std::lock_guard<std::mutex> lock(stats_mutex);
			error = e;
		}

		int State()
		{
			std::lock_guard<std::mutex> lock(stats_mutex);
			return state;
		}

		void AskKeyframe()
		{
			const ct_live_callbacks c = Callbacks();
			if(c.keyframe)
				c.keyframe(c.user);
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

		int64_t BacklogMsLocked() const
		{
			const int rate = std::max(1, meta.video_kbps + meta.audio_kbps);
			return queued_bytes * 8 / rate;
		}

		void Push(Item &&item)
		{
			queued_bytes += static_cast<int64_t>(item.body.size());
			queue.push_back(std::move(item));
			q_cv.notify_one();
		}

		std::vector<uint8_t> AvcHeader()
		{
			std::vector<uint8_t> b = {0x17, 0x00, 0, 0, 0};
			if(sps.size() < 4 || pps.empty())
				return {};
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
			return b;
		}

		// ------------------------------------------------------------------ the mixer

		void MixerMain()
		{
			const int64_t t0 = t0_us.load();
			int64_t block = 0;
			std::vector<float> mix(kBlock * 2);
			std::vector<int16_t> pcm(kBlock * 2);
			while(!stop)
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
				std::fill(mix.begin(), mix.end(), 0.0f);
				{
					std::lock_guard<std::mutex> lock(audio_mutex);
					game.MixInto(mix.data(), kBlock, game_level / 100.0f);
					const float v = voices_on ? voices_level / 100.0f : 0.0f;
					for(auto &f : voices)
						f.second.MixInto(mix.data(), kBlock, v);
					own.MixInto(mix.data(), kBlock, mic_on ? mic_level / 100.0f : 0.0f);
					effects.MixInto(mix.data(), kBlock, 1.0f);
					music.MixInto(mix.data(), kBlock, 1.0f);
					room_music.MixInto(mix.data(), kBlock, room_allowed ? game_level / 100.0f : 0.0f);
					presses.MixInto(mix.data(), kBlock, 1.0f);
				}
				for(size_t i = 0; i < kBlock * 2; i++)
					pcm[i] = static_cast<int16_t>(std::clamp(mix[i], -1.0f, 1.0f) * 32767.0f);
				const int64_t time_ms = block * static_cast<int64_t>(kBlock) * 1000 / kRate;
				block++;
				const ct_live_callbacks c = Callbacks();
				if(c.audio)
					c.audio(c.user, pcm.data(), kBlock, time_ms);
			}
		}

		// ------------------------------------------------------------------ the connection

		void Main()
		{
			std::thread mixer(&Engine::MixerMain, this);
			bool was_live = false;
			int failures = 0;
			while(!stop)
			{
				SetState(was_live ? CT_LIVE_RECONNECTING : CT_LIVE_CONNECTING);
				Rtmp rtmp;
				std::string why;
				if(rtmp.Open(url, ca_file, stop, why) && rtmp.SendMetadata(meta))
				{
					failures = 0;
					was_live = true;
					RunLive(rtmp);
					const bool lost = !stop;
					rtmp.Close(!lost);
					if(!lost)
						break;
					{
						std::lock_guard<std::mutex> lock(stats_mutex);
						reconnects++;
						error = "The connection to the server was lost (" + (rtmp.Error().empty() ? std::string("it closed") : rtmp.Error()) + ").";
					}
				}
				else
				{
					rtmp.Close(false);
					if(stop)
						break;
					failures++;
					SetError(why.empty() ? "The server did not take the stream. Check the address and the stream key." : why);
					if(failures >= (was_live ? kReconnectTries : kFirstTries))
					{
						SetState(CT_LIVE_FAILED);
						End(mixer);
						return;
					}
				}
				// Wait a little longer after each failed try: 2, 4, 8, 15, 15, ... seconds
				const int wait_s = std::min(15, 1 << std::min(failures + 1, 4));
				SetState(was_live ? CT_LIVE_RECONNECTING : CT_LIVE_CONNECTING);
				std::unique_lock<std::mutex> lk(wait_mutex);
				wait_cv.wait_for(lk, std::chrono::seconds(wait_s), [this] { return stop.load(); });
			}
			SetState(CT_LIVE_OFF);
			End(mixer);
		}

		void End(std::thread &mixer)
		{
			stop = true;
			wait_cv.notify_all();
			if(mixer.joinable())
				mixer.join();
			{
				std::lock_guard<std::mutex> lock(q_mutex);
				accepting = false;
				queue.clear();
				queued_bytes = 0;
			}
			running = false;
		}

		void RunLive(Rtmp &rtmp)
		{
			// The sound's and the picture's headers first, then what comes from now
			{
				const std::vector<uint8_t> aac = {0xaf, 0x00, 0x11, 0x90};
				rtmp.Send(8, 0, aac.data(), aac.size());
			}
			int64_t base_ms = 0;
			{
				std::lock_guard<std::mutex> lock(q_mutex);
				queue.clear();
				queued_bytes = 0;
				const std::vector<uint8_t> avc = AvcHeader();
				avc_sent = !avc.empty();
				avc_dirty = false;
				if(avc_sent)
					rtmp.Send(9, 0, avc.data(), avc.size());
				accepting = true;
				base_ms = from_ms = (NowUs() - t0_us.load()) / 1000;
				need_key = true;
				dropping = false;
			}
			{
				std::lock_guard<std::mutex> lock(stats_mutex);
				live_since_us = NowUs();
			}
			SetState(CT_LIVE_LIVE);
			AskKeyframe();
			int64_t rate_at = NowUs();
			uint64_t rate_bytes = rtmp.BytesSent();
			int64_t rest_until = 0; // asked to stop: until then what is queued still goes out, nothing new
			for(;;)
			{
				Item item;
				bool have = false;
				{
					std::unique_lock<std::mutex> lk(q_mutex);
					if(!rest_until)
						q_cv.wait_for(lk, std::chrono::milliseconds(50), [this] { return !queue.empty() || stop.load(); });
					if(!rest_until && stop)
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
						queued_bytes -= static_cast<int64_t>(item.body.size());
						have = true;
					}
				}
				if(have)
				{
					const int64_t ts = item.time_ms - base_ms; // never below 0: Video() and Audio() take nothing older
					if(!rtmp.Send(item.type, static_cast<uint32_t>(ts & 0xffffffff), item.body.data(), item.body.size()))
						break;
				}
				if(!rtmp.Poll())
					break;
				const int64_t t = NowUs();
				if(t - rate_at >= 2000000)
				{
					const uint64_t sent = rtmp.BytesSent();
					std::lock_guard<std::mutex> lock(stats_mutex);
					kbps = static_cast<int>((sent - rate_bytes) * 8 * 1000 / static_cast<uint64_t>(std::max<int64_t>(1, t - rate_at)));
					rate_at = t;
					rate_bytes = sent;
				}
			}
			std::lock_guard<std::mutex> lock(q_mutex);
			accepting = false;
			queue.clear();
			queued_bytes = 0;
		}

		// ------------------------------------------------------------------ from the app

		void Video(const uint8_t *data, size_t size, int64_t time_ms, bool key)
		{
			// The parameter sets are kept even before the stream runs (an encoder's codec config may come first)
			if(!data || !size)
				return;
			std::vector<uint8_t> nals;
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
					nals.push_back(static_cast<uint8_t>(n >> 24));
					nals.push_back(static_cast<uint8_t>(n >> 16));
					nals.push_back(static_cast<uint8_t>(n >> 8));
					nals.push_back(static_cast<uint8_t>(n));
					nals.insert(nals.end(), nal, nal + n);
				}
			});
			key = key || idr;
			bool ask = false;
			{
				std::lock_guard<std::mutex> lock(q_mutex);
				if(!new_sps.empty() && new_sps != sps)
				{
					sps = new_sps;
					avc_dirty = true;
				}
				if(!new_pps.empty() && new_pps != pps)
				{
					pps = new_pps;
					avc_dirty = true;
				}
				if(nals.empty() || !accepting)
					return;
				// Taken before this connection, by an encoder that is far behind: it has no time in this stream. The key frame
				// asked for when it began is still to come (until 1.3.9 all of them went out at 0, a jump at the start)
				if(time_ms < from_ms)
					return;
				// The upload cannot keep up: pictures wait for the next key frame, the sound goes on
				if(BacklogMsLocked() > kMaxBacklogMs)
				{
					dropping = true;
					need_key = true;
					const int64_t now = NowUs();
					ask = now - last_key_ask_us > 1000000;
					if(ask)
						last_key_ask_us = now;
					std::lock_guard<std::mutex> s(stats_mutex);
					dropped++;
				}
				else if(need_key && !key)
				{
					if(dropping)
					{
						std::lock_guard<std::mutex> s(stats_mutex);
						dropped++;
					}
					const int64_t now = NowUs();
					ask = now - last_key_ask_us > 1000000;
					if(ask)
						last_key_ask_us = now;
				}
				else
				{
					if(key && (avc_dirty || !avc_sent))
					{
						Item h;
						h.type = 9;
						h.time_ms = time_ms;
						h.body = AvcHeader();
						if(!h.body.empty())
						{
							Push(std::move(h));
							avc_sent = true;
							avc_dirty = false;
						}
					}
					if(!avc_sent)
						return; // nothing a viewer could decode yet
					need_key = false;
					dropping = false;
					Item it;
					it.type = 9;
					it.time_ms = time_ms;
					it.body.reserve(nals.size() + 5);
					it.body = {static_cast<uint8_t>(key ? 0x17 : 0x27), 0x01, 0, 0, 0};
					it.body.insert(it.body.end(), nals.begin(), nals.end());
					if(queued_bytes + static_cast<int64_t>(it.body.size()) <= kMaxQueuedBytes)
					{
						Push(std::move(it));
						std::lock_guard<std::mutex> s(stats_mutex);
						frames++;
					}
					else
					{
						// Never a hole a viewer's decoder would trip over: on from the next key frame
						dropping = true;
						need_key = true;
						std::lock_guard<std::mutex> s(stats_mutex);
						dropped++;
					}
				}
			}
			if(ask)
				AskKeyframe();
		}

		void Audio(const uint8_t *data, size_t size, int64_t time_ms)
		{
			if(!running || !data || !size)
				return;
			std::lock_guard<std::mutex> lock(q_mutex);
			if(!accepting || time_ms < from_ms || queued_bytes + static_cast<int64_t>(size) > kMaxQueuedBytes)
				return;
			Item it;
			it.type = 8;
			it.time_ms = time_ms;
			it.body.reserve(size + 2);
			it.body = {0xaf, 0x01};
			it.body.insert(it.body.end(), data, data + size);
			Push(std::move(it));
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
					effects.phase = 0.0;
					effects.last[0] = effects.last[1] = 0.0f;
					effects.Write(pcm, frames, channels, rate);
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

		bool Start(const char *address, const char *ca, int width, int height, int fps, int video_kbps, int audio_kbps, std::string &why)
		{
			std::lock_guard<std::mutex> lock(run_mutex);
			if(running)
			{
				if(stop)
				{
					why = "The last stream is still ending. Try again in a moment.";
					return false;
				}
				return true; // live already
			}
			if(thread.joinable())
				thread.join();
			Url u;
			if(!address || !ParseUrl(address, u))
			{
				why = "The address is not one the app can use: it starts with rtmp:// or rtmps:// and ends with the stream key.";
				return false;
			}
			url = u;
			ca_file = ca ? ca : "";
			meta.width = std::max(320, width) & ~1;
			meta.height = std::max(180, height) & ~1;
			meta.fps = std::clamp(fps, 10, 60);
			meta.video_kbps = std::clamp(video_kbps, 100, 50000);
			meta.audio_kbps = std::clamp(audio_kbps, 32, 512);
			{
				std::lock_guard<std::mutex> l(audio_mutex);
				game.Reset(kFifoSamples);
				own.Reset(kFifoSamples);
				voices.clear();
				// Up to 20 seconds of alert sounds may wait
				effects.Reset(kRate * 20);
				effects.whole = true;
				// The music player keeps a fraction of a second ahead
				music.Reset(kRate * 2);
				music.whole = true;
				// The room's music comes at its own pace, as the game sound does
				room_music.Reset(kFifoSamples);
				// The controller presses come in pieces with sound in them, each played as it comes
				presses.Reset(kRate * 2);
				presses.whole = true;
			}
			{
				std::lock_guard<std::mutex> l(q_mutex);
				queue.clear();
				queued_bytes = 0;
				accepting = false;
				avc_sent = false;
			}
			{
				std::lock_guard<std::mutex> l(stats_mutex);
				state = CT_LIVE_CONNECTING;
				error.clear();
				frames = dropped = 0;
				reconnects = 0;
				kbps = 0;
				live_since_us = 0;
				shown = u.shown;
			}
			t0_us = NowUs();
			stop = false;
			running = true;
			thread = std::thread(&Engine::Main, this);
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
			stop = true;
			wait_cv.notify_all();
			q_cv.notify_all();
		}

		void Shutdown()
		{
			RequestStop();
			std::lock_guard<std::mutex> lock(run_mutex);
			if(thread.joinable())
				thread.join();
		}

		std::string StatsJson()
		{
			std::lock_guard<std::mutex> lock(stats_mutex);
			const bool on_air = state == CT_LIVE_LIVE && live_since_us > 0;
			std::string j = "{\"state\":\"" + std::string(StateName(state)) + "\"";
			j += ",\"kbps\":" + std::to_string(on_air ? kbps : 0);
			j += ",\"frames\":" + std::to_string(frames);
			j += ",\"dropped\":" + std::to_string(dropped);
			j += ",\"seconds\":" + std::to_string(on_air ? (NowUs() - live_since_us) / 1000000 : 0);
			j += ",\"reconnects\":" + std::to_string(reconnects);
			j += ",\"encoder\":" + JsonText(encoder);
			j += ",\"error\":" + JsonText(error);
			j += ",\"server\":" + JsonText(shown);
			return j + "}";
		}
};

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

int ct_live_start(const char *url, const char *ca_file, int width, int height, int fps, int video_kbps, int audio_kbps,
	char *error, size_t error_size)
{
	std::string why;
	const bool ok = E().Start(url, ca_file, width, height, fps, video_kbps, audio_kbps, why);
	if(error && error_size)
		std::snprintf(error, error_size, "%s", ok ? "" : why.c_str());
	return ok ? 1 : 0;
}

void ct_live_stop(void) { E().RequestStop(); }
void ct_live_shutdown(void) { E().Shutdown(); }

int ct_live_state(void) { return E().State(); }

int ct_live_running(void)
{
	auto &e = E();
	return e.running && !e.stop ? 1 : 0;
}

int64_t ct_live_clock_ms(void)
{
	auto &e = E();
	if(!e.running)
		return 0;
	return (ctlive::NowUs() - e.t0_us.load()) / 1000;
}

void ct_live_video(const uint8_t *annexb, size_t size, int64_t time_ms, int key)
{
	E().Video(annexb, size, time_ms, key != 0);
}

void ct_live_audio(const uint8_t *aac, size_t size, int64_t time_ms)
{
	E().Audio(aac, size, time_ms);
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
