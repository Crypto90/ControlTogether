// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// A game computer's encoder takes another bit rate while it runs (PcCapture::SetBitrate(), from
// 1.0.0, docs/game-computer.md "Wi-Fi"), at the frame rate asked for (up to 120). The test picture
// goes out at `fps`; the rate is set down, a little (nothing happens), and up again. What the
// encoder hands out is counted: pictures, key frames, bytes.
//
//   build/gui/pcsource-retarget-test [fps (120)] [kbit/s (20000)]
//   PSRPT_PC_ENCODER=libx264 build/gui/pcsource-retarget-test     (x264: in place, no key frame)
//
// Exit code 0: the frame rate holds, each change is taken once (the encoders on graphics cards start
// anew with one key frame, x264 needs none), a small change is left alone, and the stats say so.

#include "pcsource.h"

#include <QCoreApplication>
#include <QByteArray>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

namespace {

/** Slices in an access unit: whether it holds a picture, and whether that is a key frame (IDR). */
void Slices(const uint8_t *data, size_t size, bool &picture, bool &key)
{
	picture = key = false;
	for(size_t i = 0; i + 3 < size; i++)
	{
		if(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1)
		{
			const unsigned type = data[i + 3] & 0x1f;
			picture = picture || type == 1 || type == 5;
			key = key || type == 5;
		}
	}
}

std::atomic<long long> pictures{0}, keys{0}, bytes{0};

struct Window
{
	double fps = 0;
	double mbps = 0;
	long long keys = 0;
};

Window Measure(int seconds)
{
	pictures = 0;
	keys = 0;
	bytes = 0;
	const auto from = std::chrono::steady_clock::now();
	std::this_thread::sleep_for(std::chrono::seconds(seconds));
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
	Window w;
	w.fps = pictures / took;
	w.mbps = bytes * 8.0 / took / 1e6;
	w.keys = keys;
	return w;
}

} // namespace

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	const int fps = argc > 1 ? std::atoi(argv[1]) : 120;
	const int kbps = argc > 2 ? std::atoi(argv[2]) : 20000;
	// The test picture changes as fast as it is sent, with grain all over it: as much to encode as a game
	qputenv("PSRPT_PC_TEST_FPS", QByteArray::number(fps));
	qputenv("PSRPT_PC_TEST_GRAIN", "1");

	PcCapture::Config config;
	config.target.kind = QStringLiteral("test");
	config.target.title = QStringLiteral("test picture");
	config.width = 1920;
	config.height = 1080;
	config.fps = fps;
	config.video_kbps = kbps;
	config.sound = false;

	PcCapture::Callbacks callbacks;
	callbacks.on_video = [](const uint8_t *data, size_t size) {
		bool picture, key;
		Slices(data, size, picture, key);
		if(picture)
			pictures++;
		if(key)
			keys++;
		bytes += static_cast<long long>(size);
	};
	callbacks.on_log = [](const std::string &line) { std::printf("  log: %s\n", line.c_str()); };
	callbacks.on_error = [](const std::string &why) { std::printf("  error: %s\n", why.c_str()); };

	PcCapture capture(config, callbacks);
	std::string error;
	if(!capture.Start(&error))
	{
		std::printf("could not start: %s\n", error.c_str());
		return 2;
	}
	const bool in_place = capture.Encoder() == "libx264";
	bool ok = true;
	auto check = [&ok](bool good, const char *what) {
		std::printf("  %s: %s\n", good ? "ok" : "FAILED", what);
		ok = ok && good;
	};
	std::this_thread::sleep_for(std::chrono::seconds(1));
	const Window start = Measure(3);
	const PcCapture::Stats s0 = capture.GetStats();
	std::printf("%s at %d fps, %d kbit/s: %.1f pictures a second, %.2f Mbit/s, %lld key frame(s); stats: %d kbit/s, %d fps, %d us a picture\n",
		capture.Encoder().c_str(), fps, kbps, start.fps, start.mbps, start.keys, s0.target_kbps, s0.fps, s0.encode_us);
	check(start.fps >= fps * 0.8 && start.fps <= fps * 1.1, "the frame rate asked for");
	check(s0.target_kbps == kbps && s0.fps >= fps * 0.8 && s0.encode_us > 0, "the stats");

	// Down to a quarter (the link is full): taken once, within a few seconds
	capture.SetBitrate(kbps / 4);
	std::this_thread::sleep_for(std::chrono::milliseconds(2500));
	const Window down = Measure(3);
	const PcCapture::Stats s1 = capture.GetStats();
	std::printf("down to %d kbit/s: %.1f pictures a second, %.2f Mbit/s, %lld key frame(s); %d change(s), %d restart(s)\n",
		kbps / 4, down.fps, down.mbps, down.keys, s1.retargets, s1.restarts);
	check(s1.target_kbps == kbps / 4 && s1.retargets == 1 && s1.restarts == (in_place ? 0 : 1), "taken once");
	check(down.mbps <= kbps / 4 / 1000.0 * 1.6, "the bit rate follows");
	check(down.fps >= fps * 0.8, "the frame rate holds");

	// A small change is left alone (no key frame for 4 %)
	capture.SetBitrate(kbps / 4 + kbps / 100);
	std::this_thread::sleep_for(std::chrono::milliseconds(3000));
	check(capture.GetStats().retargets == 1, "a small change is left alone");

	// Up again: where the encoder starts anew, only after a while
	capture.SetBitrate(kbps);
	// (An encoder that starts anew takes a higher rate 10 s after its last change at the earliest)
	std::this_thread::sleep_for(std::chrono::milliseconds(in_place ? 1500 : 11000));
	const Window up = Measure(3);
	const PcCapture::Stats s2 = capture.GetStats();
	std::printf("up to %d kbit/s: %.1f pictures a second, %.2f Mbit/s, %lld key frame(s); %d change(s), %d restart(s)\n",
		kbps, up.fps, up.mbps, up.keys, s2.retargets, s2.restarts);
	check(s2.target_kbps == kbps && s2.retargets == 2 && s2.restarts == (in_place ? 0 : 2), "taken again");
	check(up.mbps > down.mbps, "more goes out");
	capture.Stop();
	std::printf("%s\n", ok ? "ok" : "FAILED");
	return ok ? 0 : 1;
}
