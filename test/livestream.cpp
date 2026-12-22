// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Going live to several places at once (gui/src/livestream.cpp), against RTMP servers of our own in this process
// (FFmpeg's listening RTMP): two shapes, a place refused while the others go on, a new address while live, one
// taken away, one whose server stops reading, one whose server goes away and comes back, and an alert heard on one
// picture alone (which alerts come when: alertlanes.h). Needs an H.264 encoder.

#include "alertlanes.h"
#include "livestream.h"

#include <QCoreApplication>
#include <QLoggingCategory>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

Q_LOGGING_CATEGORY(chiakiGui, "chiaki.gui")

using namespace live;

static int checks = 0, failed = 0;
#define CHECK(x) do { checks++; if(!(x)) { failed++; std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); } } while(0)

static int64_t Now() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static bool WaitFor(const std::function<bool()> &ok, int ms)
{
	const int64_t until = Now() + ms * 1000ll;
	while(Now() < until)
	{
		if(ok())
			return true;
		Sleep(20);
	}
	return ok();
}

/**
 * Reads what a place got (FLV): the FFmpeg the app ships with can only write it. Pictures as H.264 with their
 * parameter sets at hand, sound as AAC.
 */
struct FlvReader
{
	enum class Kind { Picture, Sound, Other };
	AVIOContext *io = nullptr;
	std::vector<uint8_t> data, video_header, audio_header;
	int64_t ms = 0;
	bool key = false;

	bool Open(const std::string &url, const AVIOInterruptCB &interrupt)
	{
		AVDictionary *opts = nullptr;
		av_dict_set(&opts, "listen", "1", 0);
		const int err = avio_open2(&io, url.c_str(), AVIO_FLAG_READ, &interrupt, &opts);
		av_dict_free(&opts);
		uint8_t head[13];
		return err >= 0 && avio_read(io, head, 13) == 13 && !memcmp(head, "FLV", 3);
	}
	~FlvReader() { avio_closep(&io); }

	/** False once the stream has ended. */
	bool Next(Kind *kind)
	{
		uint8_t head[11], size_again[4];
		if(avio_read(io, head, 11) != 11)
			return false;
		data.resize(head[1] << 16 | head[2] << 8 | head[3]);
		if(!data.empty() && avio_read(io, data.data(), static_cast<int>(data.size())) != static_cast<int>(data.size()))
			return false;
		if(avio_read(io, size_again, 4) != 4)
			return false;
		ms = head[4] << 16 | head[5] << 8 | head[6] | head[7] << 24;
		*kind = Kind::Other;
		if(head[0] == 9 && data.size() > 5)
		{
			key = data[0] >> 4 == 1;
			ms += (data[2] << 16 | data[3] << 8 | data[4]) << 8 >> 8; // signed 24 bit
			const uint8_t type = data[1];
			data.erase(data.begin(), data.begin() + 5);
			if(type == 0)
				video_header = data;
			else if(type == 1)
				*kind = Kind::Picture;
		}
		else if(head[0] == 8 && data.size() > 2)
		{
			const uint8_t type = data[1];
			data.erase(data.begin(), data.begin() + 2);
			if(type == 0)
				audio_header = data;
			else
				*kind = Kind::Sound;
		}
		return true;
	}

	AVCodecContext *Decoder(AVCodecID id, const std::vector<uint8_t> &header) const
	{
		const AVCodec *codec = avcodec_find_decoder(id);
		AVCodecContext *dec = avcodec_alloc_context3(codec);
		dec->extradata = static_cast<uint8_t *>(av_mallocz(header.size() + AV_INPUT_BUFFER_PADDING_SIZE));
		memcpy(dec->extradata, header.data(), header.size());
		dec->extradata_size = static_cast<int>(header.size());
		if(avcodec_open2(dec, codec, nullptr) < 0)
			avcodec_free_context(&dec);
		return dec;
	}
	bool Give(AVCodecContext *dec) const
	{
		AVPacket *pkt = av_packet_alloc();
		av_new_packet(pkt, static_cast<int>(data.size()));
		memcpy(pkt->data, data.data(), data.size());
		const bool ok = avcodec_send_packet(dec, pkt) >= 0;
		av_packet_free(&pkt);
		return ok;
	}
};

/** A streaming service: takes one stream after the other at its address. */
struct Server
{
	int port;
	std::atomic<bool> stop{ false };
	/** Takes the stream, then reads no more. */
	std::atomic<bool> stuck{ false };
	/** Hangs up on the stream it has. */
	std::atomic<bool> hang_up{ false };
	std::atomic<int> streams{ 0 }, pictures{ 0 }, sounds{ 0 }, width{ 0 }, height{ 0 }, ended{ 0 };
	std::atomic<bool> first_is_key{ true }, in_order{ true }, starts_at_zero{ true };
	std::atomic<int> longest_gap_ms{ 0 };
	/** How loud the sound got, percent. */
	std::atomic<int> loudest{ 0 };
	std::thread thread;

	explicit Server(int port) : port(port) { thread = std::thread([this] { Main(); }); Sleep(150); }
	~Server() { stop = true; thread.join(); }
	std::string Url() const { return "rtmp://127.0.0.1:" + std::to_string(port) + "/app/key"; }
	static int Interrupt(void *p) { return static_cast<Server *>(p)->stop ? 1 : 0; }

	void Main()
	{
		while(!stop)
		{
			FlvReader in;
			if(!in.Open(Url(), AVIOInterruptCB{ &Server::Interrupt, this }))
			{
				Sleep(50);
				continue;
			}
			streams++;
			bool any_picture = false;
			int64_t last_ms = -1, last_picture_ms = -1;
			AVCodecContext *hears = nullptr;
			AVFrame *frame = av_frame_alloc();
			while(!stop && !hang_up)
			{
				if(stuck)
				{
					Sleep(20);
					continue;
				}
				FlvReader::Kind kind;
				if(!in.Next(&kind))
				{
					ended++;
					break;
				}
				if(kind == FlvReader::Kind::Other)
					continue;
				if(kind == FlvReader::Kind::Picture)
				{
					if(!any_picture)
					{
						if(!in.key)
							first_is_key = false;
						if(in.ms > 200)
							starts_at_zero = false;
						// The size is in the header (its parameter sets)
						AVCodecContext *dec = in.Decoder(AV_CODEC_ID_H264, in.video_header);
						if(dec && in.Give(dec))
						{
							avcodec_send_packet(dec, nullptr);
							if(avcodec_receive_frame(dec, frame) >= 0)
							{
								width = frame->width;
								height = frame->height;
							}
						}
						avcodec_free_context(&dec);
					}
					else if(last_picture_ms >= 0 && in.ms - last_picture_ms > longest_gap_ms)
						longest_gap_ms = static_cast<int>(in.ms - last_picture_ms);
					any_picture = true;
					last_picture_ms = in.ms;
					pictures++;
				}
				else
				{
					if(!hears)
						hears = in.Decoder(AV_CODEC_ID_AAC, in.audio_header);
					if(hears && in.Give(hears))
					{
						while(avcodec_receive_frame(hears, frame) >= 0)
						{
							const float *l = reinterpret_cast<const float *>(frame->extended_data[0]);
							for(int i = 0; i < frame->nb_samples; i++)
								loudest = std::max(loudest.load(), static_cast<int>(std::abs(l[i]) * 100.0f));
						}
					}
					sounds++;
				}
				if(in.ms < last_ms - 60)
					in_order = false;
				last_ms = std::max(last_ms, in.ms);
			}
			hang_up = false;
			av_frame_free(&frame);
			avcodec_free_context(&hears);
		}
	}
};

static Place At(const char *id, const std::string &url, Shape shape)
{
	Place p;
	p.id = id;
	p.url = url;
	p.shown_url = id;
	p.shape = shape;
	return p;
}

static Config Small()
{
	Config c;
	c.pictures[0] = Picture{ 640, 360, 30, 900 };
	c.pictures[1] = Picture{ 360, 640, 30, 700 };
	return c;
}

static State Of(const char *id)
{
	for(const PlaceStats &p : Engine::Get().GetStats().places)
	{
		if(p.id == id)
			return p.state;
	}
	return State::Off;
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	Engine &e = Engine::Get();

	std::printf("which alerts come next\n");
	{
		using namespace alertlanes;
		using V = std::vector<std::size_t>;
		CHECK((StartNow({}, 0) == V{}));
		CHECK((StartNow({ kWide, kWide }, 0) == V{ 0 }));
		// One picture's do not hold up the other's
		CHECK((StartNow({ kWide, kWide, kUpright }, 0) == V{ 0, 2 }));
		CHECK((StartNow({ kWide, kUpright }, kWide) == V{ 1 }));
		CHECK((StartNow({ kUpright, kWide }, kBoth) == V{}));
		// Both at the same moment, once both are free; nobody passes it
		CHECK((StartNow({ kBoth, kWide }, 0) == V{ 0 }));
		CHECK((StartNow({ kBoth, kWide, kUpright }, kWide) == V{}));
		CHECK((StartNow({ kUpright, kBoth, kWide }, 0) == V{ 0 }));
	}

	std::printf("two places and an upright one, each picture made once\n");
	{
		Server twitch(19471), youtube(19472), tiktok(19473);
		Config c = Small();
		c.places = { At("twitch", twitch.Url(), Shape::Wide), At("youtube", youtube.Url(), Shape::Wide), At("tiktok", tiktok.Url(), Shape::Upright) };
		CHECK(e.Start(c));
		CHECK(!e.Start(c)); // it runs
		CHECK(WaitFor([&] { return twitch.pictures > 60 && youtube.pictures > 60 && tiktok.pictures > 60; }, 15000));
		CHECK(e.GetStats().state == State::Live && e.GetStats().places.size() == 3);
		CHECK(e.Uses(Shape::Wide) && e.Uses(Shape::Upright));
		CHECK(twitch.width == 640 && twitch.height == 360 && youtube.width == 640);
		CHECK(tiktok.width == 360 && tiktok.height == 640);
		CHECK(twitch.sounds > 60 && tiktok.sounds > 60);
		// Both wide places share one encoding: as many pictures made as one wide and one upright stream have
		const Stats s = e.GetStats();
		CHECK(s.frames < static_cast<uint64_t>(twitch.pictures + tiktok.pictures) + 60);
		CHECK(s.kbps > 0 && !s.encoder.empty());

		std::printf("an alert that shows on one picture is heard there alone\n");
		std::vector<int16_t> tone(48000);
		for(size_t i = 0; i < tone.size(); i++)
			tone[i] = static_cast<int16_t>(16000.0 * std::sin(2.0 * M_PI * 440.0 * static_cast<double>(i) / 48000.0));
		e.PushEffects(tone.data(), tone.size(), 1, 48000, 1u << static_cast<int>(Shape::Upright));
		CHECK(WaitFor([&] { return tiktok.loudest > 30; }, 5000));
		Sleep(1500);
		CHECK(twitch.loudest < 3 && youtube.loudest < 3);
		tiktok.loudest = 0;
		e.PushEffects(tone.data(), tone.size(), 1, 48000, 1u << static_cast<int>(Shape::Wide));
		CHECK(WaitFor([&] { return twitch.loudest > 30 && youtube.loudest > 30; }, 5000));
		Sleep(1500);
		CHECK(tiktok.loudest < 3);
		twitch.loudest = 0;
		e.PushEffects(tone.data(), tone.size(), 1, 44100);
		CHECK(WaitFor([&] { return twitch.loudest > 30 && tiktok.loudest > 30; }, 5000));

		std::printf("a web page is heard where it shows, two of its sounds at once\n");
		{
			// As it comes from a page (web/js/live/pagesound.js): pieces of 2048, at the pace they play
			auto page = [&](const char *tap, int rate, double hz, double seconds, unsigned shapes) {
				std::vector<int16_t> piece(2048 * 2);
				double at = 0.0;
				const int64_t from = Now();
				for(int n = 0; n * 2048.0 / rate < seconds; n++)
				{
					for(size_t i = 0; i < 2048; i++, at += hz / rate)
						piece[i * 2] = piece[i * 2 + 1] = static_cast<int16_t>(12000.0 * std::sin(2.0 * M_PI * at));
					e.PushPage(tap, piece.data(), 2048, rate, 1.0f, shapes);
					while(Now() - from < static_cast<int64_t>((n + 1) * 2048.0 / rate * 1000000.0))
						Sleep(2);
				}
			};
			// What was sent a moment ago has to be through first
			CHECK(WaitFor([&] { twitch.loudest = tiktok.loudest = youtube.loudest = 0; Sleep(300); return twitch.loudest < 3 && tiktok.loudest < 3; }, 8000));
			std::thread second([&] { page("game-2", 44100, 660.0, 1.5, 1u << static_cast<int>(Shape::Upright)); });
			page("game-1", 48000, 440.0, 1.5, 1u << static_cast<int>(Shape::Upright));
			second.join();
			Sleep(600);
			CHECK(tiktok.loudest > 30);
			CHECK(twitch.loudest < 3 && youtube.loudest < 3);
			tiktok.loudest = 0;
			Sleep(500);
			page("goal-1", 44100, 440.0, 1.0, kEveryShape);
			CHECK(WaitFor([&] { return twitch.loudest > 30 && tiktok.loudest > 30; }, 3000));
			// Quiet again once it has played, and one that never stops making new ones does no harm
			Sleep(800);
			for(int i = 0; i < 200; i++)
			{
				const std::vector<int16_t> piece(2048 * 2, 0);
				e.PushPage("many-" + std::to_string(i), piece.data(), 2048, 48000, 1.0f, kEveryShape);
			}
			e.PushPage("odd", nullptr, 10, 48000, 1.0f, kEveryShape);
		}

		std::printf("the upright one is taken away, the others go on\n");
		e.RemovePlace("tiktok");
		CHECK(WaitFor([&] { return Of("tiktok") == State::Off && tiktok.ended >= 1; }, 7000));
		CHECK(WaitFor([&] { return !e.Uses(Shape::Upright); }, 2000));
		const int then = twitch.pictures;
		CHECK(WaitFor([&] { return twitch.pictures > then + 30; }, 5000));
		CHECK(twitch.streams == 1 && youtube.streams == 1);

		std::printf("and comes back while live\n");
		CHECK(e.SetPlace(At("tiktok", tiktok.Url(), Shape::Upright)));
		CHECK(WaitFor([&] { return Of("tiktok") == State::Live && tiktok.streams == 2; }, 10000));

		std::printf("switched off and on again at once, while it still says goodbye\n");
		e.RemovePlace("tiktok");
		CHECK(e.SetPlace(At("tiktok", tiktok.Url(), Shape::Upright)));
		CHECK(WaitFor([&] { return tiktok.streams == 3 && Of("tiktok") == State::Live; }, 20000));
		CHECK(twitch.streams == 1 && youtube.streams == 1);

		const int64_t t = Now();
		e.Stop();
		CHECK(Now() - t < 6000000);
		CHECK(!e.Running() && e.GetStats().state == State::Off);
		for(Server *x : { &twitch, &youtube, &tiktok })
		{
			CHECK(x->first_is_key && x->in_order && x->starts_at_zero);
			CHECK(x->longest_gap_ms < 200);
		}
	}

	std::printf("a place that is refused, then gets another address\n");
	{
		Server twitch(19474);
		Config c = Small();
		c.places = { At("twitch", twitch.Url(), Shape::Wide), At("tiktok", "rtmp://127.0.0.1:19499/app/old", Shape::Upright) };
		CHECK(e.Start(c));
		CHECK(WaitFor([&] { return Of("tiktok") == State::Failed; }, 30000));
		CHECK(Of("twitch") == State::Live && e.GetStats().state == State::Live);
		bool said = false;
		for(const PlaceStats &p : e.GetStats().places)
			said = said || (p.id == "tiktok" && !p.error.empty());
		CHECK(said);
		Server tiktok(19475);
		CHECK(e.SetPlace(At("tiktok", tiktok.Url(), Shape::Upright)));
		CHECK(WaitFor([&] { return Of("tiktok") == State::Live && tiktok.pictures > 30; }, 10000));
		CHECK(tiktok.first_is_key && tiktok.width == 360);
		CHECK(twitch.streams == 1 && twitch.longest_gap_ms < 200);
		e.Stop();
	}

	std::printf("a server that reads no more holds up nobody else\n");
	{
		Server twitch(19476), slow(19477);
		Config c = Small();
		// Much to send, so that the slow one's buffers are full soon
		c.pictures[0] = Picture{ 1280, 720, 30, 12000 };
		c.places = { At("twitch", twitch.Url(), Shape::Wide), At("slow", slow.Url(), Shape::Wide) };
		std::vector<uint8_t> y(1280 * 720), uv(1280 * 360, 128);
		CHECK(e.Start(c));
		std::atomic<bool> drawing{ true };
		std::thread draw([&] {
			uint32_t seed = 1;
			while(drawing)
			{
				if(e.WantsFrame(Shape::Wide, Now()))
				{
					for(uint8_t &b : y)
					{
						seed = seed * 1664525 + 1013904223;
						b = static_cast<uint8_t>(16 + (seed >> 24) % 200);
					}
					e.PushFrame(Shape::Wide, y.data(), 1280, uv.data(), 1280, 1280, 720);
				}
				Sleep(5);
			}
		});
		CHECK(WaitFor([&] { return twitch.pictures > 30 && slow.pictures > 30; }, 20000));
		slow.stuck = true;
		auto left_out = [&](const char *id) {
			for(const PlaceStats &p : e.GetStats().places)
			{
				if(p.id == id)
					return p.dropped;
			}
			return static_cast<uint64_t>(0);
		};
		CHECK(WaitFor([&] { return left_out("slow") > 10; }, 40000));
		const int then = twitch.pictures;
		CHECK(WaitFor([&] { return twitch.pictures > then + 60; }, 8000));
		CHECK(left_out("twitch") == 0 && twitch.streams == 1);
		drawing = false;
		draw.join();
		const int64_t t = Now();
		e.RequestStop();
		// Until the last goodbye it says how the places were, never that it connects
		bool stays = true;
		while(e.Running())
		{
			const Stats s = e.GetStats();
			// (over by now: nothing to say)
			if(e.Running() && (s.state != State::Live || s.places.size() != 2))
				stays = false;
			Sleep(20);
		}
		CHECK(stays);
		e.Stop();
		CHECK(Now() - t < 8000000); // it does not wait for the stuck one for long
	}

	std::printf("a lost connection is made again, only that one\n");
	{
		Server twitch(19478), youtube(19479);
		Config c = Small();
		c.places = { At("twitch", twitch.Url(), Shape::Wide), At("youtube", youtube.Url(), Shape::Wide) };
		CHECK(e.Start(c));
		CHECK(WaitFor([&] { return twitch.pictures > 30 && youtube.pictures > 30; }, 15000));
		youtube.hang_up = true;
		CHECK(WaitFor([&] { return youtube.streams == 2 && Of("youtube") == State::Live; }, 20000));
		const int then = youtube.pictures;
		CHECK(WaitFor([&] { return youtube.pictures > then + 30; }, 5000));
		CHECK(youtube.first_is_key && youtube.starts_at_zero);
		CHECK(twitch.streams == 1 && twitch.longest_gap_ms < 200);
		e.Stop();
	}

	std::printf("nobody takes it: the stream gives up and says why\n");
	{
		Config c = Small();
		c.places = { At("twitch", "rtmp://127.0.0.1:19499/app/x", Shape::Wide) };
		CHECK(e.Start(c));
		CHECK(WaitFor([&] { return !e.Running(); }, 40000));
		const Stats s = e.GetStats();
		CHECK(s.state == State::Failed && !s.error.empty() && s.places.size() == 1);
	}

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
