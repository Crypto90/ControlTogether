// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The PC source sends at most its frame rate, whatever the capture delivers (issue #4: where Windows
// doesn't limit the capture, a fast screen or a frame generation tool brought hundreds of pictures a
// second, and as many times the bit rate). The test picture changes faster than the stream's frame
// rate; what the encoder hands out is counted.
//
//   build/gui/pcsource-rate-test [changes a second (240)] [fps (60)] [kbit/s (5000)] [seconds (6)]
//
// Exit code 0: at most the frame rate (and 10 % for timing) and at most twice the bit rate went out.

#include "pcsource.h"

#include <QCoreApplication>
#include <QByteArray>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

// Whether an access unit holds a picture (a slice), not only the parameter sets
static bool HasSlice(const uint8_t *data, size_t size)
{
	for(size_t i = 0; i + 3 < size; i++)
	{
		if(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1)
		{
			const unsigned type = data[i + 3] & 0x1f;
			if(type == 1 || type == 5)
				return true;
		}
	}
	return false;
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	const int changes = argc > 1 ? std::atoi(argv[1]) : 240;
	const int fps = argc > 2 ? std::atoi(argv[2]) : 60;
	const int kbps = argc > 3 ? std::atoi(argv[3]) : 5000;
	const int seconds = argc > 4 ? std::atoi(argv[4]) : 6;
	qputenv("PSRPT_PC_TEST_FPS", QByteArray::number(changes));

	PcCapture::Config config;
	config.target.kind = QStringLiteral("test");
	config.target.title = QStringLiteral("test picture");
	config.width = 1280;
	config.height = 720;
	config.fps = fps;
	config.video_kbps = kbps;
	config.sound = false;

	std::atomic<long long> pictures{0}, bytes{0};
	PcCapture::Callbacks callbacks;
	callbacks.on_video = [&](const uint8_t *data, size_t size) {
		if(HasSlice(data, size))
			pictures++;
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
	// The first second settles (the key frame, the encoder's rate control)
	std::this_thread::sleep_for(std::chrono::seconds(1));
	pictures = 0;
	bytes = 0;
	const auto from = std::chrono::steady_clock::now();
	std::this_thread::sleep_for(std::chrono::seconds(seconds));
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
	const double sent_fps = pictures / took;
	const double mbps = bytes * 8.0 / took / 1e6;
	capture.Stop();

	const bool ok = sent_fps <= fps * 1.1 && mbps <= kbps / 1000.0 * 2;
	std::printf("%s: the picture changes %d times a second; %.1f pictures a second sent (at most %d), %.2f Mbit/s (set %.1f): %s\n",
		capture.Encoder().c_str(), changes, sent_fps, fps, mbps, kbps / 1000.0, ok ? "ok" : "TOO MUCH");
	return ok ? 0 : 1;
}
