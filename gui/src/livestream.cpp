// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "livestream.h"

#include "h264encoder.h"

#include <QLoggingCategory>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
}

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

namespace live {

namespace {

constexpr int kRate = 48000;
constexpr size_t kFifoSamples = kRate;           // one second of sound waits at most
constexpr size_t kPrimeSamples = kRate * 60 / 1000; // start a part once 60 ms are there
constexpr size_t kMaxSamples = kRate * 400 / 1000;  // more than this waiting: catch up
constexpr size_t kMaxPages = 32;                    // sounds of web pages at once: a page that makes ever new ones stops here
constexpr int64_t kPageQuietUs = 10000000;          // a page's sound that has not come for so long is over
/** More than this waits to be sent: leave pictures out until the connection catches up. */
constexpr int64_t kMaxBacklogMs = 2500;
/** Tries before giving up when the server was never reached in the first place. */
constexpr int kFirstTries = 3;
/** Tries before giving up after the connection was lost. */
constexpr int kReconnectTries = 20;

int64_t NowUs()
{
	return std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string AvError(int err)
{
	char buf[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(err, buf, sizeof(buf));
	return buf;
}

bool IsRtmps(const std::string &url)
{
	return url.rfind("rtmps://", 0) == 0;
}

} // namespace

// ------------------------------------------------------------------ one place

/**
 * The connection to one place: its own thread connects, sends what the encoders made, and connects anew when it
 * is lost. It starts with a full picture, its times count from there, and what it cannot send in time is left
 * out for it alone, up to the next full picture (a picture in between cannot be missing for the ones after it).
 */
class Engine::Outlet
{
	public:
		Outlet(Engine *engine, const Place &place) : engine(engine), shape(place.shape), place(place) {}
		~Outlet()
		{
			// One that is saying goodbye finishes that (its deadline is set)
			if(!ending)
				End(false);
			if(thread.joinable())
				thread.join();
		}

		void Start() { thread = std::thread(&Outlet::Main, this); }

		/** Another address or key: connects anew at once, also after giving up. */
		void SetPlace(const Place &p)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(p.url == place.url && state != State::Failed)
				return;
			place = p;
			again = true;
			cv.notify_all();
		}
		/** Says goodbye and ends (graceful: after what still waits, for a few seconds at most); does not wait. */
		void End(bool graceful)
		{
			std::lock_guard<std::mutex> lock(mutex);
			// Still connecting: there is nobody to say goodbye to
			give_up_us = graceful && open ? NowUs() + 5000000 : 1;
			ending = true;
			cv.notify_all();
		}
		bool Done() const { return done; }
		/** Says goodbye or did: it does not come back, whoever wants its place again needs a new one. */
		bool Ending() const { return ending; }

		std::string Id() const { std::lock_guard<std::mutex> lock(mutex); return place.id; }
		Shape GetShape() const { return shape; }
		bool Open() const { return open; }
		bool GaveUp() const { std::lock_guard<std::mutex> lock(mutex); return state == State::Failed; }
		/** Connected, and still without the full picture it starts with. */
		bool Waits() const { std::lock_guard<std::mutex> lock(mutex); return open && base_us < 0; }
		/** The encoder is another one: this connection's header is not its. */
		void Renew()
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(open)
				again = true;
			cv.notify_all();
		}
		/** More waits than its connection takes. */
		bool Behind() const
		{
			std::lock_guard<std::mutex> lock(mutex);
			return BehindLocked();
		}

		/** A packet from an encoder, for this place if it can take it. */
		void Offer(const AVPacket *pkt, bool picture, AVRational time_base)
		{
			std::lock_guard<std::mutex> lock(mutex);
			if(!open || lost || ending)
				return;
			const int64_t at_us = av_rescale_q(pkt->pts, time_base, AVRational{ 1, 1000000 });
			const bool key = picture && (pkt->flags & AV_PKT_FLAG_KEY) != 0;
			if(base_us < 0)
			{
				if(!key)
					return;
				base_us = at_us;
			}
			if(at_us < base_us)
				return;
			if(picture)
			{
				if(!skipping && BehindLocked())
					skipping = true;
				if(skipping && key && !BehindLocked())
					skipping = false;
				if(skipping)
				{
					dropped++;
					return;
				}
			}
			AVPacket *mine = av_packet_clone(pkt);
			if(!mine)
				return;
			const AVRational us = { 1, 1000000 };
			mine->pts = av_rescale_q(at_us - base_us, us, picture ? video_tb : audio_tb);
			mine->dts = mine->pts; // no B-frames
			mine->duration = av_rescale_q(pkt->duration, time_base, picture ? video_tb : audio_tb);
			mine->stream_index = picture ? 0 : 1;
			queued_bytes += mine->size;
			queue.push_back(mine);
			cv.notify_all();
		}

		PlaceStats GetStats() const
		{
			std::lock_guard<std::mutex> lock(mutex);
			PlaceStats p;
			p.id = place.id;
			p.shape = shape;
			p.state = state;
			p.kbps = state == State::Live ? kbps : 0;
			p.dropped = dropped;
			p.live_seconds = state == State::Live && since_us ? (NowUs() - since_us) / 1000000 : 0;
			p.reconnects = reconnects;
			p.error = error;
			return p;
		}

	private:
		bool BehindLocked() const
		{
			const int rate = std::max(1, engine->config.pictures[static_cast<int>(shape)].kbps + engine->config.audio_kbps);
			return queued_bytes * 8 / rate > kMaxBacklogMs;
		}

		static int Interrupted(void *opaque)
		{
			auto self = static_cast<Outlet *>(opaque);
			const int64_t until = self->give_up_us;
			return (until && NowUs() >= until) || self->again ? 1 : 0;
		}

		void Main()
		{
			bool was_live = false;
			int failures = 0;
			while(!ending)
			{
				Place to;
				{
					std::lock_guard<std::mutex> lock(mutex);
					to = place;
					if(again)
						failures = 0;
					again = false;
					state = was_live ? State::Reconnecting : State::Connecting;
				}
				std::string why;
				AVFormatContext *out = Connect(to, &why);
				if(out)
				{
					failures = 0;
					was_live = true;
					qCInfo(chiakiGui).noquote() << "Live: on air at" << QString::fromStdString(to.shown_url);
					why = Send(out);
					Close(out);
					if(ending)
						break;
					std::lock_guard<std::mutex> lock(mutex);
					reconnects++;
					if(!why.empty())
						error = why;
					qCWarning(chiakiGui).noquote() << "Live: the connection to" << QString::fromStdString(to.shown_url)
						<< (again ? "is made anew" : "was lost, making it again:") << QString::fromStdString(why);
				}
				else if(!ending && !again)
				{
					failures++;
					qCWarning(chiakiGui).noquote() << "Live: could not go live at" << QString::fromStdString(to.shown_url)
						<< "-" << QString::fromStdString(why);
					std::unique_lock<std::mutex> lock(mutex);
					error = why;
					if(failures >= (was_live ? kReconnectTries : kFirstTries) || engine->video[static_cast<int>(to.shape)].no_encoder)
					{
						// Gives up, until it gets another address or key
						state = State::Failed;
						engine->wait_cv.notify_all();
						cv.wait(lock, [this] { return ending.load() || again.load(); });
						was_live = false;
						continue;
					}
				}
				if(ending || again)
					continue;
				// Wait a little longer after each failed try: 2, 4, 8, 15, 15, ... seconds
				const int wait_s = std::min(15, 1 << std::min(failures + 1, 4));
				std::unique_lock<std::mutex> lock(mutex);
				cv.wait_for(lock, std::chrono::seconds(wait_s), [this] { return ending.load() || again.load(); });
			}
			{
				std::lock_guard<std::mutex> lock(mutex);
				state = State::Off;
				Forget();
			}
			done = true;
			engine->wait_cv.notify_all();
		}

		AVFormatContext *Connect(const Place &to, std::string *why)
		{
			AVFormatContext *out = nullptr;
			int err = avformat_alloc_output_context2(&out, nullptr, "flv", to.url.c_str());
			if(err < 0 || !out)
			{
				*why = "This build cannot write FLV: " + AvError(err);
				return nullptr;
			}
			out->interrupt_callback.callback = &Outlet::Interrupted;
			out->interrupt_callback.opaque = this;
			AVStream *v = avformat_new_stream(out, nullptr);
			AVStream *a = avformat_new_stream(out, nullptr);
			if(!v || !a)
			{
				*why = "Out of memory.";
				Close(out);
				return nullptr;
			}
			// The encoders open a moment after the start; the header says what they make
			Engine::Video &video = engine->video[static_cast<int>(to.shape)];
			for(;;)
			{
				{
					std::lock_guard<std::mutex> lock(engine->par_mutex);
					if(video.par && engine->apar)
					{
						avcodec_parameters_copy(v->codecpar, video.par);
						avcodec_parameters_copy(a->codecpar, engine->apar);
						break;
					}
				}
				if(video.no_encoder)
					*why = "This computer has no H.264 encoder the app can use for this picture.";
				if(video.no_encoder || ending || again)
				{
					Close(out);
					return nullptr;
				}
				std::unique_lock<std::mutex> lock(mutex);
				cv.wait_for(lock, std::chrono::milliseconds(50), [this] { return ending.load() || again.load(); });
			}
			const int fps = engine->config.pictures[static_cast<int>(to.shape)].fps;
			v->time_base = AVRational{ 1, 1000 };
			v->avg_frame_rate = AVRational{ fps, 1 };
			a->time_base = AVRational{ 1, kRate };
			av_dict_set(&out->metadata, "encoder", "ControlTogether", 0);

			AVDictionary *opts = nullptr;
			// A connection that takes no data for this long is treated as lost (microseconds)
			av_dict_set(&opts, "rw_timeout", "15000000", 0);
			av_dict_set(&opts, "rtmp_live", "live", 0);
			if(IsRtmps(to.url))
			{
				// Never hand the stream key to a server that cannot prove who it is
				av_dict_set(&opts, "tls_verify", "1", 0);
				if(!engine->config.ca_file.empty())
					av_dict_set(&opts, "ca_file", engine->config.ca_file.c_str(), 0);
			}
			err = 0;
			if(!(out->oformat->flags & AVFMT_NOFILE))
				err = avio_open2(&out->pb, to.url.c_str(), AVIO_FLAG_WRITE, &out->interrupt_callback, &opts);
			av_dict_free(&opts);
			if(err < 0)
			{
				*why = err == AVERROR(ECONNREFUSED) ? "The server refused the connection. Check the address."
					: err == AVERROR_EXIT ? "Stopped."
					: "The server did not take the stream (" + AvError(err) + "). Check the address and the stream key.";
				Close(out);
				return nullptr;
			}
			// A live stream has no length to go back and write into its header
			AVDictionary *flv = nullptr;
			av_dict_set(&flv, "flvflags", "no_duration_filesize", 0);
			err = avformat_write_header(out, &flv);
			av_dict_free(&flv);
			if(err < 0)
			{
				*why = "The server did not take the stream (" + AvError(err) + "). Check the stream key.";
				Close(out);
				return nullptr;
			}
			return out;
		}

		/** Sends until it ends or the connection is lost (then why). */
		std::string Send(AVFormatContext *out)
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				Forget();
				video_tb = out->streams[0]->time_base;
				audio_tb = out->streams[1]->time_base;
				base_us = -1;
				skipping = false;
				lost = false;
				state = State::Live;
				error.clear();
				since_us = NowUs();
				window_us = since_us;
				window_bytes = 0;
				kbps = 0;
				open = true;
			}
			int64_t none = 0;
			engine->live_since_us.compare_exchange_strong(none, NowUs());
			// The encoder may have been waiting for somebody to send to
			engine->wait_cv.notify_all();
			std::string why;
			for(;;)
			{
				AVPacket *pkt = nullptr;
				{
					std::unique_lock<std::mutex> lock(mutex);
					cv.wait(lock, [this] { return !queue.empty() || ending.load() || again.load(); });
					if(again || (ending && (queue.empty() || give_up_us == 1)))
						break;
					pkt = queue.front();
					queue.pop_front();
				}
				const int size = pkt->size;
				const int err = av_interleaved_write_frame(out, pkt);
				av_packet_free(&pkt);
				std::lock_guard<std::mutex> lock(mutex);
				queued_bytes -= size;
				if(err < 0)
				{
					if(!again && !ending)
						why = "The connection to the server was lost (" + AvError(err) + ").";
					lost = true;
					break;
				}
				window_bytes += size;
				const int64_t now = NowUs();
				if(now - window_us >= 2000000)
				{
					kbps = static_cast<int>(window_bytes * 8 * 1000 / (now - window_us));
					window_us = now;
					window_bytes = 0;
				}
			}
			bool goodbye;
			{
				std::lock_guard<std::mutex> lock(mutex);
				open = false;
				goodbye = !lost && !again;
				Forget();
			}
			if(goodbye)
				av_write_trailer(out);
			return why;
		}

		void Close(AVFormatContext *out)
		{
			if(out->pb && !(out->oformat->flags & AVFMT_NOFILE))
				avio_closep(&out->pb);
			avformat_free_context(out);
		}

		/** What waits is not for the next connection (with mutex). */
		void Forget()
		{
			for(AVPacket *pkt : queue)
				av_packet_free(&pkt);
			queue.clear();
			queued_bytes = 0;
		}

		Engine *engine;
		std::thread thread;
		mutable std::mutex mutex;
		std::condition_variable cv;
		const Shape shape;
		Place place;
		std::atomic<bool> ending{ false };
		/** Another address or key came: the connection that is there ends. */
		std::atomic<bool> again{ false };
		std::atomic<bool> open{ false };
		std::atomic<bool> done{ false };
		/** From then on the network gives up whatever it does; 0: never. */
		std::atomic<int64_t> give_up_us{ 0 };
		bool lost = false;

		std::deque<AVPacket *> queue;
		int64_t queued_bytes = 0;
		AVRational video_tb = { 1, 1000 };
		AVRational audio_tb = { 1, 1000 };
		/** The first picture's time, from which this connection counts; -1 until then. */
		int64_t base_us = -1;
		bool skipping = false;

		State state = State::Connecting;
		std::string error;
		uint64_t dropped = 0;
		int reconnects = 0;
		int kbps = 0;
		int64_t since_us = 0;
		int64_t window_us = 0;
		int64_t window_bytes = 0;
};

const char *StateName(State state)
{
	switch(state)
	{
		case State::Off: return "off";
		case State::Connecting: return "connecting";
		case State::Live: return "live";
		case State::Reconnecting: return "reconnecting";
		case State::Failed: return "failed";
	}
	return "off";
}

// ------------------------------------------------------------------ sound

void Engine::Fifo::Reset(size_t samples)
{
	capacity = samples;
	ring.assign(samples * 2, 0.0f);
	read_pos = 0;
	fill = 0;
	primed = false;
	phase = 0.0;
	last[0] = last[1] = 0.0f;
}

void Engine::Fifo::WriteSample(float l, float r)
{
	if(ring.empty())
		return;
	if(fill == capacity)
	{
		read_pos = (read_pos + 1) % capacity;
		fill--;
	}
	size_t at = (read_pos + fill) % capacity;
	ring[at * 2] = l;
	ring[at * 2 + 1] = r;
	fill++;
}

void Engine::Fifo::MixInto(float *out, size_t count, float gain)
{
	if(ring.empty())
		return;
	if(!whole)
	{
		// Its clock runs a little faster than ours, or it came in a burst: catch up
		if(fill > kMaxSamples)
		{
			size_t drop = fill - kPrimeSamples;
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
	size_t take = std::min(count, fill);
	for(size_t i = 0; i < take; i++)
	{
		size_t at = (read_pos + i) % capacity;
		out[i * 2] += ring[at * 2] * gain;
		out[i * 2 + 1] += ring[at * 2 + 1] * gain;
	}
	read_pos = (read_pos + take) % capacity;
	fill -= take;
	if(take < count)
		primed = false; // ran dry: wait for a little reserve again
}

void Engine::PushGameAudio(const int16_t *pcm, size_t frames, int channels, int rate)
{
	if(!running || !pcm || channels < 1 || rate < 8000)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	const double step = static_cast<double>(rate) / kRate;
	for(size_t i = 0; i < frames; i++)
	{
		const float l = pcm[i * channels] / 32768.0f;
		const float r = channels > 1 ? pcm[i * channels + 1] / 32768.0f : l;
		if(rate == kRate)
		{
			game.WriteSample(l, r);
			continue;
		}
		// Between the previous sample and this one, as many of ours as fall in there
		while(game.phase < 1.0)
		{
			const float t = static_cast<float>(game.phase);
			game.WriteSample(game.last[0] + (l - game.last[0]) * t, game.last[1] + (r - game.last[1]) * t);
			game.phase += step;
		}
		game.phase -= 1.0;
		game.last[0] = l;
		game.last[1] = r;
	}
}

void Engine::PushRoomMusic(const int16_t *pcm, size_t frames)
{
	if(!running || !pcm)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	for(size_t i = 0; i < frames; i++)
		room_music.WriteSample(pcm[i * 2] / 32768.0f, pcm[i * 2 + 1] / 32768.0f);
}

void Engine::PushPresses(const int16_t *pcm, size_t frames)
{
	if(!running || !pcm)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	for(size_t i = 0; i < frames; i++)
		presses.WriteSample(pcm[i * 2] / 32768.0f, pcm[i * 2 + 1] / 32768.0f);
}

void Engine::PushVoices(const int16_t *mono, size_t samples)
{
	if(!running || !mono)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	for(size_t i = 0; i < samples; i++)
	{
		const float v = mono[i] / 32768.0f;
		voices.WriteSample(v, v);
	}
}

void Engine::PushOwnVoice(const int16_t *mono, size_t samples)
{
	if(!running || !mono)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	for(size_t i = 0; i < samples; i++)
	{
		const float v = mono[i] / 32768.0f;
		own.WriteSample(v, v);
	}
}

void Engine::PushEffects(const int16_t *pcm, size_t frames, int channels, int rate, unsigned shapes)
{
	if(!running || !pcm || channels < 1 || rate < 8000)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	const double step = static_cast<double>(rate) / kRate;
	for(int shape = 0; shape < kShapes; shape++)
	{
		// A picture nobody takes has no sound either
		if(!(shapes & (1u << shape)) || !video[shape].wanted)
			continue;
		Fifo &to = effects[shape];
		to.phase = 0.0;
		to.last[0] = to.last[1] = 0.0f;
		for(size_t i = 0; i < frames; i++)
		{
			const float l = pcm[i * channels] / 32768.0f;
			const float r = channels > 1 ? pcm[i * channels + 1] / 32768.0f : l;
			if(rate == kRate)
			{
				to.WriteSample(l, r);
				continue;
			}
			while(to.phase < 1.0)
			{
				const float t = static_cast<float>(to.phase);
				to.WriteSample(to.last[0] + (l - to.last[0]) * t, to.last[1] + (r - to.last[1]) * t);
				to.phase += step;
			}
			to.phase -= 1.0;
			to.last[0] = l;
			to.last[1] = r;
		}
	}
}

void Engine::PushPage(const std::string &tap, const int16_t *pcm, size_t frames, int rate, float gain, unsigned shapes)
{
	if(!running || !pcm || rate < 8000 || rate > 384000 || !(shapes & kEveryShape))
		return;
	const int64_t now = NowUs();
	std::lock_guard<std::mutex> locker(audio_mutex);
	for(auto it = pages.begin(); it != pages.end();)
		it = now - it->second.at_us > kPageQuietUs ? pages.erase(it) : std::next(it);
	auto it = pages.find(tap);
	if(it == pages.end())
	{
		if(pages.size() >= kMaxPages)
			return;
		it = pages.emplace(tap, Page()).first;
		for(Fifo &f : it->second.fifo)
			f.Reset(kFifoSamples);
	}
	Page &page = it->second;
	page.at_us = now;
	const double step = static_cast<double>(rate) / kRate;
	for(int shape = 0; shape < kShapes; shape++)
	{
		if(!(shapes & (1u << shape)) || !video[shape].wanted)
			continue;
		Fifo &to = page.fifo[shape];
		for(size_t i = 0; i < frames; i++)
		{
			const float l = pcm[i * 2] / 32768.0f * gain;
			const float r = pcm[i * 2 + 1] / 32768.0f * gain;
			if(rate == kRate)
			{
				to.WriteSample(l, r);
				continue;
			}
			while(to.phase < 1.0)
			{
				const float t = static_cast<float>(to.phase);
				to.WriteSample(to.last[0] + (l - to.last[0]) * t, to.last[1] + (r - to.last[1]) * t);
				to.phase += step;
			}
			to.phase -= 1.0;
			to.last[0] = l;
			to.last[1] = r;
		}
	}
}

void Engine::PushMusic(const int16_t *pcm, size_t frames)
{
	if(!running || !pcm)
		return;
	std::lock_guard<std::mutex> locker(audio_mutex);
	for(size_t i = 0; i < frames; i++)
		music.WriteSample(pcm[i * 2] / 32768.0f, pcm[i * 2 + 1] / 32768.0f);
}

size_t Engine::MusicQueued()
{
	std::lock_guard<std::mutex> locker(audio_mutex);
	return music.fill;
}

void Engine::SetLevels(int game_percent, int voices_percent, int mic_percent)
{
	game_level = std::clamp(game_percent, 0, 200);
	voices_level = std::clamp(voices_percent, 0, 200);
	mic_level = std::clamp(mic_percent, 0, 200);
}

// ------------------------------------------------------------------ pictures

bool Engine::WantsFrame(Shape shape, int64_t now_us)
{
	Video &v = video[static_cast<int>(shape)];
	if(!running || !v.wanted)
		return false;
	const int64_t interval = 1000000 / std::max(1, v.fps.load());
	int64_t next = v.next_capture_us.load();
	// A little early is fine: the display draws when it likes, the encoder takes the newest
	if(now_us < next - interval / 4)
		return false;
	next = now_us - next > interval ? now_us + interval : next + interval;
	v.next_capture_us = next;
	return true;
}

void Engine::PushFrame(Shape shape, const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int frame_width, int frame_height)
{
	Video &v = video[static_cast<int>(shape)];
	if(!running || !v.wanted || frame_width != v.width.load() || frame_height != v.height.load())
		return;
	std::lock_guard<std::mutex> locker(v.mutex);
	const size_t w = static_cast<size_t>(frame_width);
	const size_t h = static_cast<size_t>(frame_height);
	v.y.resize(w * h);
	v.uv.resize(w * (h / 2));
	for(size_t row = 0; row < h; row++)
		memcpy(v.y.data() + row * w, y + row * y_stride, w);
	for(size_t row = 0; row < h / 2; row++)
		memcpy(v.uv.data() + row * w, uv + row * uv_stride, w);
}

void Engine::FillBlack(Video &v)
{
	const size_t w = static_cast<size_t>(v.width.load());
	const size_t h = static_cast<size_t>(v.height.load());
	v.y.assign(w * h, 16);
	v.uv.assign(w * (h / 2), 128);
}

// ------------------------------------------------------------------ start and stop

Engine &Engine::Get()
{
	static Engine engine;
	return engine;
}

Engine::~Engine()
{
	Stop();
}

bool Engine::Start(const Config &new_config)
{
	// Still running, or the last stream is still saying goodbye to its servers
	if(running || new_config.places.empty())
		return false;
	if(thread.joinable())
		thread.join();
	config = new_config;
	for(int i = 0; i < kShapes; i++)
	{
		Picture &p = config.pictures[i];
		p.width = std::max(180, p.width) & ~1;
		p.height = std::max(180, p.height) & ~1;
		p.fps = std::clamp(p.fps, 10, 60);
		Video &v = video[i];
		v.wanted = false;
		v.no_encoder = false;
		v.chosen_encoder.clear();
		v.width = p.width;
		v.height = p.height;
		v.fps = p.fps;
		v.next_capture_us = 0;
		std::lock_guard<std::mutex> locker(v.mutex);
		FillBlack(v);
	}
	{
		std::lock_guard<std::mutex> locker(audio_mutex);
		game.Reset(kFifoSamples);
		voices.Reset(kFifoSamples);
		own.Reset(kFifoSamples);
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
		// The controller presses come at their output's pace, as the room's music does
		presses.Reset(kFifoSamples);
		pages.clear();
	}
	frames = 0;
	held_up = 0;
	live_since_us = 0;
	{
		std::lock_guard<std::mutex> locker(stats_mutex);
		ended = State::Off;
		ended_error.clear();
		ended_places.clear();
		encoder_name.clear();
	}
	stop = false;
	running = true;
	{
		std::lock_guard<std::mutex> locker(outlets_mutex);
		leaving.clear();
		for(const Place &place : config.places)
		{
			outlets.push_back(std::make_shared<Outlet>(this, place));
			video[static_cast<int>(place.shape)].wanted = true;
		}
		for(const auto &o : outlets)
			o->Start();
	}
	thread = std::thread(&Engine::Main, this);
	return true;
}

bool Engine::SetPlace(const Place &place)
{
	std::lock_guard<std::mutex> locker(outlets_mutex);
	if(!running || stop)
		return false;
	for(const auto &o : outlets)
	{
		if(o->Id() == place.id && o->GetShape() == place.shape && !o->Ending() && !o->Done())
		{
			o->SetPlace(place);
			return true;
		}
	}
	// New, or in the other shape now: that one ends, this one begins
	for(const auto &o : outlets)
	{
		if(o->Id() == place.id)
			o->End(true);
	}
	outlets.push_back(std::make_shared<Outlet>(this, place));
	outlets.back()->Start();
	video[static_cast<int>(place.shape)].wanted = true;
	wait_cv.notify_all();
	return true;
}

void Engine::RemovePlace(const std::string &id)
{
	std::lock_guard<std::mutex> locker(outlets_mutex);
	for(const auto &o : outlets)
	{
		if(o->Id() == id)
			o->End(true);
	}
	wait_cv.notify_all();
}

void Engine::RequestStop()
{
	stop = true;
	wait_cv.notify_all();
}

void Engine::Stop()
{
	RequestStop();
	if(thread.joinable())
		thread.join();
	running = false;
}

Stats Engine::GetStats() const
{
	Stats s;
	{
		std::lock_guard<std::mutex> locker(stats_mutex);
		s.state = ended;
		s.error = ended_error;
		s.encoder = encoder_name;
		s.places = ended_places;
	}
	s.frames = frames;
	s.dropped = held_up;
	if(!running)
		return s;
	s.places.clear();
	s.state = State::Failed;
	s.error.clear();
	// The best any place has: live, else being made again, else on its way
	auto rank = [](State state) { return state == State::Live ? 3 : state == State::Reconnecting ? 2 : state == State::Connecting ? 1 : 0; };
	std::lock_guard<std::mutex> locker(outlets_mutex);
	std::vector<PlaceStats> now = leaving;
	for(const auto &o : outlets)
	{
		if(!o->Done())
			now.push_back(o->GetStats());
	}
	for(PlaceStats &p : now)
	{
		if(rank(p.state) > rank(s.state))
			s.state = p.state;
		s.kbps += p.kbps;
		s.dropped += p.dropped;
		s.reconnects += p.reconnects;
		if(p.state != State::Live && !p.error.empty())
			s.error = p.error;
		s.places.push_back(std::move(p));
	}
	const int64_t since = live_since_us;
	if(s.places.empty())
		s.state = since ? State::Live : State::Connecting;
	if(since)
		s.live_seconds = (NowUs() - since) / 1000000;
	return s;
}

// ------------------------------------------------------------------ the sound, and who is still there

void Engine::StartWanted()
{
	for(int i = 0; i < kShapes; i++)
	{
		if(video[i].wanted && !video[i].thread.joinable())
			video[i].thread = std::thread(&Engine::VideoMain, this, i);
	}
}

bool Engine::Tidy()
{
	// Threads that ended are joined here, not where somebody waits for an answer
	std::vector<std::shared_ptr<Outlet>> gone;
	std::lock_guard<std::mutex> locker(outlets_mutex);
	bool trying = false;
	bool wanted[kShapes] = {};
	for(auto it = outlets.begin(); it != outlets.end();)
	{
		if((*it)->Done())
		{
			gone.push_back(*it);
			it = outlets.erase(it);
			continue;
		}
		if(!(*it)->GaveUp())
			trying = wanted[static_cast<int>((*it)->GetShape())] = true;
		++it;
	}
	// A picture nobody takes any more is not drawn either
	for(int i = 0; i < kShapes; i++)
		video[i].wanted = wanted[i];
	return trying;
}

void Engine::Main()
{
	{
		std::lock_guard<std::mutex> locker(outlets_mutex);
		for(const Place &place : config.places)
		{
			const Picture &p = config.pictures[static_cast<int>(place.shape)];
			qCInfo(chiakiGui).noquote() << "Live: going live to" << QString::fromStdString(place.shown_url)
				<< QStringLiteral("(%1x%2, %3 fps, %4 + %5 kbit/s)").arg(p.width).arg(p.height).arg(p.fps).arg(p.kbps).arg(config.audio_kbps);
		}
	}
	t0_us = NowUs();
	std::string error;
	bool trying = true;
	if(OpenAudioEncoder(&error))
	{
		const int samples = aframe->nb_samples;
		mix_buf.assign(static_cast<size_t>(samples) * 2, 0.0f);
		int64_t at = 0;
		while(!stop)
		{
			StartWanted();
			trying = Tidy();
			if(!trying)
				break;
			const int64_t now = NowUs() - t0_us;
			const int64_t due = (at + samples) * 1000000 / kRate;
			// Held up for more than a second (the computer was asleep, say): carry on from now
			if(now - due > 1000000)
			{
				at = now * kRate / 1000000 / samples * samples;
				continue;
			}
			if(now >= due)
			{
				EncodeAudio(at);
				at += samples;
				continue;
			}
			std::unique_lock<std::mutex> lk(wait_mutex);
			wait_cv.wait_for(lk, std::chrono::microseconds(std::max<int64_t>(500, due - now)), [this] { return stop.load(); });
		}
	}
	else
		qCWarning(chiakiGui).noquote() << "Live: no sound encoder:" << QString::fromStdString(error);

	// The pictures end first, with what the encoders still hold; then the places say goodbye
	const bool asked = stop;
	stop = true;
	wait_cv.notify_all();
	for(Video &v : video)
	{
		if(v.thread.joinable())
			v.thread.join();
		v.wanted = false;
	}
	for(int i = 0; i < kShapes; i++)
	{
		if(!actx[i])
			continue;
		avcodec_send_frame(actx[i], nullptr);
		DrainAudio(i);
	}
	std::vector<std::shared_ptr<Outlet>> last;
	std::vector<PlaceStats> how;
	{
		std::lock_guard<std::mutex> locker(outlets_mutex);
		for(const auto &o : outlets)
		{
			how.push_back(o->GetStats());
			o->End(true);
		}
		last.swap(outlets);
		leaving = how;
	}
	const bool any_left = !how.empty();
	last.clear(); // waits for each, a few seconds at most
	for(AVCodecContext *&c : actx)
		avcodec_free_context(&c);
	av_frame_free(&aframe);
	{
		std::lock_guard<std::mutex> locker(par_mutex);
		avcodec_parameters_free(&apar);
		for(Video &v : video)
			avcodec_parameters_free(&v.par);
	}
	{
		std::lock_guard<std::mutex> locker(stats_mutex);
		// Every place gave up: say why. The last one was taken away, or stopped: simply over
		ended = !asked && (any_left || !error.empty()) ? State::Failed : State::Off;
		if(ended == State::Failed)
		{
			ended_error = error;
			for(const PlaceStats &p : how)
			{
				if(!p.error.empty())
					ended_error = p.error;
			}
			ended_places = how;
		}
	}
	qCInfo(chiakiGui) << "Live: the stream has ended";
	running = false;
}

bool Engine::OpenAudioEncoder(std::string *error)
{
	const AVCodec *codec = avcodec_find_encoder_by_name("aac");
	if(!codec)
	{
		*error = "This build has no AAC encoder.";
		return false;
	}
	AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
	for(AVCodecContext *&c : actx)
	{
		c = avcodec_alloc_context3(codec);
		c->sample_fmt = AV_SAMPLE_FMT_FLTP;
		c->sample_rate = kRate;
		c->time_base = AVRational{1, kRate};
		av_channel_layout_copy(&c->ch_layout, &stereo);
		c->bit_rate = static_cast<int64_t>(config.audio_kbps) * 1000;
		c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
		const int err = avcodec_open2(c, codec, nullptr);
		if(err < 0)
		{
			*error = "The AAC encoder would not open: " + AvError(err);
			return false;
		}
	}
	aframe = av_frame_alloc();
	aframe->format = AV_SAMPLE_FMT_FLTP;
	aframe->sample_rate = kRate;
	aframe->nb_samples = actx[0]->frame_size > 0 ? actx[0]->frame_size : 1024;
	av_channel_layout_copy(&aframe->ch_layout, &stereo);
	if(av_frame_get_buffer(aframe, 0) < 0)
	{
		*error = "Out of memory for the sound.";
		return false;
	}
	std::lock_guard<std::mutex> locker(par_mutex);
	apar = avcodec_parameters_alloc();
	// The same for both
	avcodec_parameters_from_context(apar, actx[0]);
	return true;
}

void Engine::EncodeAudio(int64_t first_sample)
{
	const size_t count = static_cast<size_t>(aframe->nb_samples);
	std::fill(mix_buf.begin(), mix_buf.end(), 0.0f);
	{
		std::lock_guard<std::mutex> locker(audio_mutex);
		game.MixInto(mix_buf.data(), count, game_level / 100.0f);
		voices.MixInto(mix_buf.data(), count, voices_level / 100.0f);
		own.MixInto(mix_buf.data(), count, mic_level / 100.0f);
		music.MixInto(mix_buf.data(), count, 1.0f);
		room_music.MixInto(mix_buf.data(), count, game_level / 100.0f);
		presses.MixInto(mix_buf.data(), count, 1.0f);
	}
	for(int shape = 0; shape < kShapes; shape++)
	{
		if(!video[shape].wanted)
		{
			// Nothing of now is heard when somebody takes it again
			std::lock_guard<std::mutex> locker(audio_mutex);
			effects[shape].fill = 0;
			for(auto &p : pages)
				p.second.fifo[shape].fill = 0;
			continue;
		}
		// All of it is the same on both pictures, except for an alert or a web page that shows on one of them
		std::vector<float> &all = shape_buf;
		all = mix_buf;
		{
			std::lock_guard<std::mutex> locker(audio_mutex);
			effects[shape].MixInto(all.data(), count, 1.0f);
			for(auto &p : pages)
				p.second.fifo[shape].MixInto(all.data(), count, 1.0f);
		}
		if(av_frame_make_writable(aframe) < 0)
			return;
		float *l = reinterpret_cast<float *>(aframe->data[0]);
		float *r = reinterpret_cast<float *>(aframe->data[1]);
		for(size_t i = 0; i < count; i++)
		{
			l[i] = std::clamp(all[i * 2], -1.0f, 1.0f);
			r[i] = std::clamp(all[i * 2 + 1], -1.0f, 1.0f);
		}
		aframe->pts = first_sample;
		const int err = avcodec_send_frame(actx[shape], aframe);
		if(err < 0 && err != AVERROR(EAGAIN))
			qCWarning(chiakiGui).noquote() << "Live: the sound encoder failed:" << QString::fromStdString(AvError(err));
		DrainAudio(shape);
	}
}

void Engine::DrainAudio(int shape)
{
	AVPacket *pkt = av_packet_alloc();
	while(pkt && avcodec_receive_packet(actx[shape], pkt) >= 0)
	{
		std::lock_guard<std::mutex> locker(outlets_mutex);
		for(const auto &o : outlets)
		{
			if(static_cast<int>(o->GetShape()) == shape)
				o->Offer(pkt, false, actx[shape]->time_base);
		}
		av_packet_unref(pkt);
	}
	av_packet_free(&pkt);
}

// ------------------------------------------------------------------ one shape's pictures

bool Engine::OpenVideoEncoder(int shape)
{
	Video &v = video[shape];
	const Picture &p = config.pictures[shape];
	// Twitch wants a full picture every two seconds. Once an encoder worked, it is taken again
	const char *forced = getenv("PSRPT_LIVE_ENCODER");
	std::string tried;
	if(!v.encoder.Open(p.width, p.height, p.fps, p.kbps, p.fps * 2,
		!v.chosen_encoder.empty() ? v.chosen_encoder : std::string(forced ? forced : ""), &tried))
	{
		qCWarning(chiakiGui).noquote() << "Live: no H.264 encoder would open for the"
			<< (shape == static_cast<int>(Shape::Upright) ? "upright" : "wide") << "picture:" << QString::fromStdString(tried);
		return false;
	}
	v.chosen_encoder = v.encoder.name;
	qCInfo(chiakiGui).noquote() << "Live: the" << (shape == static_cast<int>(Shape::Upright) ? "upright" : "wide")
		<< "picture is made by" << QString::fromStdString(v.encoder.name);
	{
		std::lock_guard<std::mutex> locker(stats_mutex);
		if(encoder_name.empty() || shape == static_cast<int>(Shape::Wide))
			encoder_name = v.encoder.name;
	}
	std::lock_guard<std::mutex> locker(par_mutex);
	avcodec_parameters_free(&v.par);
	v.par = avcodec_parameters_alloc();
	avcodec_parameters_from_context(v.par, v.encoder.context);
	return true;
}

void Engine::VideoMain(int shape)
{
	Video &v = video[shape];
	const int fps = config.pictures[shape].fps;
	if(!OpenVideoEncoder(shape))
	{
		v.no_encoder = true;
		return;
	}
	int64_t index = 0;
	bool sending = false;
	while(!stop && !v.no_encoder)
	{
		const int64_t now = NowUs() - t0_us;
		const int64_t due = index * 1000000 / fps;
		if(now < due)
		{
			std::unique_lock<std::mutex> lk(wait_mutex);
			wait_cv.wait_for(lk, std::chrono::microseconds(std::max<int64_t>(500, due - now)), [this] { return stop.load(); });
			continue;
		}
		// Held up for more than a second: carry on from now
		if(now - due > 1000000)
		{
			const int64_t skip_to = now * fps / 1000000;
			if(sending)
				held_up += static_cast<uint64_t>(skip_to - index);
			index = skip_to;
			continue;
		}
		// Who takes it: nobody yet, nothing to encode; everybody behind, better leave it out before encoding
		// than up to the next full picture afterwards
		bool any = false, room = false, fresh = false;
		{
			std::lock_guard<std::mutex> locker(outlets_mutex);
			for(const auto &o : outlets)
			{
				if(static_cast<int>(o->GetShape()) != shape || !o->Open())
					continue;
				any = true;
				room = room || !o->Behind();
				fresh = fresh || o->Waits();
			}
		}
		// Somebody who just connected starts with a full picture: now, not in up to two seconds
		if(fresh && !v.asked_key)
			v.encoder.key_next = true;
		v.asked_key = fresh;
		sending = any;
		if(any && room)
			EncodeVideo(shape, index);
		else if(any)
			held_up++;
		index++;
	}
	// What the encoder still holds
	if(v.encoder.context)
	{
		avcodec_send_frame(v.encoder.context, nullptr);
		DrainVideo(shape);
	}
	v.encoder.Close();
}

void Engine::EncodeVideo(int shape, int64_t index)
{
	Video &v = video[shape];
	H264Encoder &encoder = v.encoder;
	if(av_frame_make_writable(encoder.frame) < 0)
		return;
	{
		std::lock_guard<std::mutex> locker(v.mutex);
		const int w = config.pictures[shape].width;
		const int h = config.pictures[shape].height;
		if(v.y.size() < static_cast<size_t>(w) * h)
			FillBlack(v);
		for(int row = 0; row < h; row++)
			memcpy(encoder.frame->data[0] + row * encoder.frame->linesize[0], v.y.data() + static_cast<size_t>(row) * w, w);
		if(!encoder.planar)
		{
			for(int row = 0; row < h / 2; row++)
				memcpy(encoder.frame->data[1] + row * encoder.frame->linesize[1], v.uv.data() + static_cast<size_t>(row) * w, w);
		}
		else
		{
			// NV12 -> YUV420P
			for(int row = 0; row < h / 2; row++)
			{
				const uint8_t *src = v.uv.data() + static_cast<size_t>(row) * w;
				uint8_t *u = encoder.frame->data[1] + row * encoder.frame->linesize[1];
				uint8_t *b = encoder.frame->data[2] + row * encoder.frame->linesize[2];
				for(int x = 0; x < w / 2; x++)
				{
					u[x] = src[x * 2];
					b[x] = src[x * 2 + 1];
				}
			}
		}
	}
	const int err = encoder.Send(index);
	if(err == AVERROR(ENOBUFS))
	{
		// No room on the graphics card for this one
		held_up++;
		return;
	}
	if(err < 0 && err != AVERROR(EAGAIN))
	{
		// The encoder died (the graphics card was reset, say): a new one, whose stream every place starts anew
		qCWarning(chiakiGui).noquote() << "Live: the encoder failed:" << QString::fromStdString(AvError(err));
		encoder.Close();
		if(!OpenVideoEncoder(shape))
		{
			v.chosen_encoder.clear();
			if(!OpenVideoEncoder(shape))
			{
				// None is left: this shape's places give up and say so, the other shape goes on
				v.no_encoder = true;
				std::lock_guard<std::mutex> locker(par_mutex);
				avcodec_parameters_free(&v.par);
			}
		}
		std::lock_guard<std::mutex> locker(outlets_mutex);
		for(const auto &o : outlets)
		{
			if(static_cast<int>(o->GetShape()) == shape)
				o->Renew();
		}
		return;
	}
	DrainVideo(shape);
	frames++;
}

void Engine::DrainVideo(int shape)
{
	AVCodecContext *ctx = video[shape].encoder.context;
	AVPacket *pkt = av_packet_alloc();
	while(pkt && avcodec_receive_packet(ctx, pkt) >= 0)
	{
		std::lock_guard<std::mutex> locker(outlets_mutex);
		for(const auto &o : outlets)
		{
			if(static_cast<int>(o->GetShape()) == shape)
				o->Offer(pkt, true, ctx->time_base);
		}
		av_packet_unref(pkt);
	}
	av_packet_free(&pkt);
}

} // namespace live
