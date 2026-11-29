// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The room's music on the host: one program's sound alone (PcProgramSound), as the Music button
// shares it. Lists the programs it offers, or captures the first whose name or window title
// contains the given text and says, every second, how many Opus frames came, how big, and how
// loud the sound was. "test" takes the made-up test music (PSRPT_PC_SOURCE_TEST is set here).
//
//   program-sound-test                   the programs on offer
//   program-sound-test <name> [seconds]  capture one of them (default 6 seconds)

#include "pcsource.h"

#include <QCoreApplication>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

int main(int argc, char **argv)
{
	qputenv("PSRPT_PC_SOURCE_TEST", "1");
	QCoreApplication app(argc, argv);
	const QString unsupported = PcProgramSound::Unsupported();
	if(!unsupported.isEmpty())
	{
		std::printf("unsupported: %s\n", qPrintable(unsupported));
		return 1;
	}
	const QList<PcSource::Target> programs = PcProgramSound::Programs();
	if(argc < 2)
	{
		for(const PcSource::Target &t : programs)
			std::printf("%-8s pid %-6u %-28s %s\n", qPrintable(t.kind), t.pid, qPrintable(t.app), qPrintable(t.title));
		return 0;
	}
	const QString wanted = QString::fromLocal8Bit(argv[1]);
	const int seconds = argc > 2 ? std::atoi(argv[2]) : 6;
	PcSource::Target chosen;
	for(const PcSource::Target &t : programs)
	{
		if(t.app.contains(wanted, Qt::CaseInsensitive) || t.title.contains(wanted, Qt::CaseInsensitive))
		{
			chosen = t;
			break;
		}
	}
	if(!chosen.Valid())
	{
		std::printf("no program matches \"%s\"\n", argv[1]);
		return 1;
	}
	std::printf("capturing %s (%s), pid %u, for %d s\n", qPrintable(chosen.app), qPrintable(chosen.title), chosen.pid, seconds);

	std::mutex mutex;
	uint64_t frames = 0, bytes = 0;
	double square_sum = 0.0;
	uint64_t samples = 0;
	PcProgramSound::Callbacks cb;
	cb.on_opus = [&](const uint8_t *, size_t size) {
		std::lock_guard<std::mutex> lock(mutex);
		frames++;
		bytes += size;
	};
	cb.on_samples = [&](const int16_t *pcm, size_t n) {
		std::lock_guard<std::mutex> lock(mutex);
		for(size_t i = 0; i < n * 2; i++)
			square_sum += static_cast<double>(pcm[i]) * pcm[i];
		samples += n * 2;
	};
	cb.on_log = [](const std::string &line) { std::printf("log: %s\n", line.c_str()); };
	PcProgramSound sound(chosen, cb);
	sound.Start();
	uint64_t total_frames = 0;
	for(int s = 1; s <= seconds; s++)
	{
		std::this_thread::sleep_for(std::chrono::seconds(1));
		std::lock_guard<std::mutex> lock(mutex);
		const double rms = samples ? std::sqrt(square_sum / static_cast<double>(samples)) : 0.0;
		const double db = rms > 0.5 ? 20.0 * std::log10(rms / 32768.0) : -99.0;
		std::printf("%2d s: %3llu Opus frames, %5.1f kbit/s, level %6.1f dBFS\n", s, static_cast<unsigned long long>(frames),
			static_cast<double>(bytes) * 8.0 / 1000.0, db);
		std::fflush(stdout);
		total_frames += frames;
		frames = bytes = samples = 0;
		square_sum = 0.0;
	}
	sound.Stop();
	// About 50 frames of 20 ms a second while it runs
	return total_frames >= static_cast<uint64_t>(seconds - 1) * 40 ? 0 : 1;
}
