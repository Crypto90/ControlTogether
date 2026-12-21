// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Going live to several places at once (gui/src/livestream.cpp), against RTMP servers of our own in this process
// (FFmpeg's listening RTMP): two shapes, a place refused while the others go on, a new address while live, one
// taken away, one whose server stops reading, one whose server goes away and comes back. Needs an H.264 encoder.

#include "livestream.h"

#include <QCoreApplication>
#include <QLoggingCategory>

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>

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
	std::thread thread;

	explicit Server(int port) : port(port) { thread = std::thread([this] { Main(); }); Sleep(150); }
	~Server() { stop = true; thread.join(); }
	std::string Url() const { return "rtmp://127.0.0.1:" + std::to_string(port) + "/app/key"; }
	static int Interrupt(void *p) { return static_cast<Server *>(p)->stop ? 1 : 0; }

	void Main()
	{
		while(!stop)
		{
			AVFormatContext *in = avformat_alloc_context();
			in->interrupt_callback.callback = &Server::Interrupt;
			in->interrupt_callback.opaque = this;
			AVDictionary *opts = nullptr;
			av_dict_set(&opts, "listen", "1", 0);
			const int err = avformat_open_input(&in, Url().c_str(), av_find_input_format("flv"), &opts);
			av_dict_free(&opts);
			if(err < 0)
			{
				Sleep(50);
				continue;
			}
			streams++;
			bool any_picture = false;
			int64_t last_ms = -1, last_picture_ms = -1;
			AVPacket *pkt = av_packet_alloc();
			while(!stop && !hang_up)
			{
				if(stuck)
				{
					Sleep(20);
					continue;
				}
				if(av_read_frame(in, pkt) < 0)
				{
					ended++;
					break;
				}
				const AVCodecParameters *par = in->streams[pkt->stream_index]->codecpar;
				const int64_t ms = av_rescale_q(pkt->pts, in->streams[pkt->stream_index]->time_base, AVRational{ 1, 1000 });
				if(par->codec_type == AVMEDIA_TYPE_VIDEO)
				{
					if(!any_picture)
					{
						if(!(pkt->flags & AV_PKT_FLAG_KEY))
							first_is_key = false;
						if(ms > 200)
							starts_at_zero = false;
						// The size is in the header (its parameter sets)
						const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
						AVCodecContext *dec = avcodec_alloc_context3(codec);
						avcodec_parameters_to_context(dec, par);
						if(avcodec_open2(dec, codec, nullptr) >= 0 && avcodec_send_packet(dec, pkt) >= 0)
						{
							avcodec_send_packet(dec, nullptr);
							AVFrame *f = av_frame_alloc();
							if(avcodec_receive_frame(dec, f) >= 0)
							{
								width = f->width;
								height = f->height;
							}
							av_frame_free(&f);
						}
						avcodec_free_context(&dec);
					}
					else if(last_picture_ms >= 0 && ms - last_picture_ms > longest_gap_ms)
						longest_gap_ms = static_cast<int>(ms - last_picture_ms);
					any_picture = true;
					last_picture_ms = ms;
					pictures++;
				}
				else
					sounds++;
				if(ms < last_ms - 60)
					in_order = false;
				last_ms = std::max(last_ms, ms);
				av_packet_unref(pkt);
			}
			hang_up = false;
			av_packet_free(&pkt);
			avformat_close_input(&in);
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
