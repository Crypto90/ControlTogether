// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "smallerpicture.h"
#include "pcsource.h"

#include <chiaki/time.h>

#include <QString>

#include <algorithm>

SmallerPicture &SmallerPicture::Get()
{
	static SmallerPicture picture;
	return picture;
}

bool SmallerPicture::Start(int w, int h, int frame_rate, int kbps, const Callbacks &cb, std::string *error)
{
	Stop();
	std::lock_guard<std::mutex> lock(mutex);
	callbacks = cb;
	feed = std::make_shared<PcFrameFeed>();
	PcCapture::Config config;
	config.target.kind = QStringLiteral("feed");
	config.target.title = QStringLiteral("the game picture, smaller");
	config.width = w & ~1;
	config.height = h & ~1;
	config.fps = std::clamp(frame_rate, 10, 120);
	config.video_kbps = kbps;
	config.sound = false;
	config.feed = feed;
	PcCapture::Callbacks pc;
	pc.on_video = [this](const uint8_t *data, size_t size) { Delivered(data, size); };
	pc.on_error = [this](const std::string &why) {
		running = false;
		if(callbacks.on_error)
			callbacks.on_error(why);
	};
	pc.on_log = [this](const std::string &line) {
		if(callbacks.on_log)
			callbacks.on_log(line);
	};
	capture = std::make_unique<PcCapture>(config, pc);
	if(!capture->Start(error))
	{
		capture.reset();
		feed.reset();
		return false;
	}
	width = config.width;
	height = config.height;
	fps = config.fps;
	next_capture_us = 0;
	pushed_us = 0;
	stats_since_us = chiaki_time_now_monotonic_us();
	stats_frames = stats_bytes = 0;
	stats_delay_us = stats_delay_max_us = 0;
	running = true;
	return true;
}

void SmallerPicture::Stop()
{
	std::unique_ptr<PcCapture> stopping;
	{
		std::lock_guard<std::mutex> lock(mutex);
		running = false;
		stopping = std::move(capture);
	}
	// Without the lock: its threads may be in Delivered() right now
	if(stopping)
		stopping->Stop();
	std::lock_guard<std::mutex> lock(mutex);
	feed.reset();
}

void SmallerPicture::RequestKeyframe()
{
	std::lock_guard<std::mutex> lock(mutex);
	if(capture)
		capture->RequestKeyframe();
}

std::string SmallerPicture::Encoder() const
{
	std::lock_guard<std::mutex> lock(mutex);
	return capture ? capture->Encoder() : std::string();
}

bool SmallerPicture::WantsFrame(int64_t now_us, int *w, int *h)
{
	if(!running)
		return false;
	const int64_t interval = 1000000 / std::max(1, fps.load());
	int64_t next = next_capture_us.load();
	// A little early is fine: the screen draws when it likes, the encoder takes the newest
	if(now_us < next - interval / 4)
		return false;
	next = now_us - next > interval ? now_us + interval : next + interval;
	next_capture_us = next;
	*w = width;
	*h = height;
	return true;
}

void SmallerPicture::PushFrame(const uint8_t *y, int y_stride, const uint8_t *uv, int uv_stride, int w, int h)
{
	std::shared_ptr<PcFrameFeed> f;
	{
		std::lock_guard<std::mutex> lock(mutex);
		f = feed;
	}
	if(!f || w != width || h != height)
		return;
	pushed_us = static_cast<int64_t>(chiaki_time_now_monotonic_us());
	f->Push(y, y_stride, uv, uv_stride, w, h);
}

void SmallerPicture::Delivered(const uint8_t *data, size_t size)
{
	const int64_t now = static_cast<int64_t>(chiaki_time_now_monotonic_us());
	const int64_t pushed = pushed_us.load();
	// The encoder takes the newest picture: from its handing over to here is what the guests wait more
	const int64_t delay = pushed ? now - pushed : -1;
	stats_frames++;
	stats_bytes += size;
	if(delay >= 0 && delay < 200000)
	{
		stats_delay_us += delay;
		stats_delay_max_us = std::max(stats_delay_max_us, delay);
	}
	if(now - stats_since_us >= 10000000)
	{
		const double seconds = (now - stats_since_us) / 1e6;
		char line[200];
		snprintf(line, sizeof(line), "smaller picture: %.0f fps, %.1f Mbit/s, %.1f ms from picture to frame (at most %.1f)",
			stats_frames / seconds, stats_bytes * 8.0 / seconds / 1e6,
			stats_frames ? stats_delay_us / 1000.0 / static_cast<double>(stats_frames) : 0.0, stats_delay_max_us / 1000.0);
		if(callbacks.on_log)
			callbacks.on_log(line);
		stats_since_us = now;
		stats_frames = stats_bytes = 0;
		stats_delay_us = stats_delay_max_us = 0;
	}
	if(callbacks.on_video)
		callbacks.on_video(data, size);
}
