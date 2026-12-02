// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes with coplay's own code (coplay/src/protocol.cpp) a guest's reports of how the picture
// arrives and plays there (StatsReport, PacketType::StatsUp), as JSON. The browser page writes the
// same in JavaScript (web/js/proto.js statsFrame); test/web/stats.test.mjs expects the same bytes.
// Made again after a change to either side, with coplay built (build/coplay/libcoplay.a):
//
//   c++ -std=c++17 -Icoplay/include test/web/stats-vectors.cpp build/coplay/libcoplay.a -o /tmp/stats-vectors
//   /tmp/stats-vectors > test/web/stats-vectors.json
//
// (On macOS with the Command Line Tools, add the build's own flags if <array> is not found:
// -nostdinc++ -isystem /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1.)
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/protocol.h>
#include <coplay/bytes.h>
#include <cstdio>
#include <string>
#include <vector>
using namespace coplay;

static std::string Hex(const std::vector<uint8_t> &b)
{
	std::string out;
	char buf[3];
	for(uint8_t c : b)
	{
		std::snprintf(buf, sizeof(buf), "%02x", c);
		out += buf;
	}
	return out;
}

static std::string List(const std::vector<uint8_t> &v)
{
	std::string out = "[";
	for(size_t i = 0; i < v.size(); i++)
		out += (i ? ", " : "") + std::to_string(v[i]);
	return out + "]";
}

int main()
{
	std::vector<StatsReport> reports;
	{
		// Everything known: 59.8 fps in, 60 shown, 18.25 Mbit/s, 0.3 % loss, 16.7 ms, 2.1 ms jitter
		StatsReport r;
		r.fps_x10 = 598;
		r.shown_fps_x10 = 600;
		r.kbps = 18250;
		r.loss_permille = 3;
		r.frame_time_x10 = 167;
		r.jitter_x10 = 21;
		r.decode_x10 = 32;
		r.frames_lost = 2;
		r.frames_dropped = 5;
		for(int i = 0; i < 12; i++)
			r.frame_times.push_back(static_cast<uint8_t>(i % 4 == 3 ? 66 : 33));
		reports.push_back(r);
	}
	{
		// A page that counts less: no shown frames, no decode time, nothing dropped known
		StatsReport r;
		r.fps_x10 = 300;
		r.kbps = 4500;
		r.loss_permille = 0;
		r.frame_time_x10 = 333;
		r.jitter_x10 = 0;
		r.frames_lost = 0;
		r.frame_times = { 67, 66, 67, 255, 0 };
		reports.push_back(r);
	}
	{
		// Nothing arrives at all: no frame times
		StatsReport r;
		r.fps_x10 = 0;
		r.kbps = 12;
		r.loss_permille = 1000;
		r.frames_lost = 123456;
		reports.push_back(r);
	}
	std::printf("{\n  \"reports\": [\n");
	for(size_t i = 0; i < reports.size(); i++)
	{
		const StatsReport &r = reports[i];
		std::vector<uint8_t> payload;
		ByteWriter w(payload);
		WriteStatsReport(w, r);
		std::printf("    {\"fps_x10\": %u, \"shown_fps_x10\": %u, \"kbps\": %u, \"loss_permille\": %u, \"frame_time_x10\": %u, "
			"\"jitter_x10\": %u, \"decode_x10\": %u, \"frames_lost\": %u, \"frames_dropped\": %u, \"frame_times\": %s, \"hex\": \"%s\"}%s\n",
			r.fps_x10, r.shown_fps_x10, r.kbps, r.loss_permille, r.frame_time_x10, r.jitter_x10, r.decode_x10, r.frames_lost,
			r.frames_dropped, List(r.frame_times).c_str(), Hex(payload).c_str(), i + 1 < reports.size() ? "," : "");
	}
	std::printf("  ],\n  \"type\": %u,\n  \"ability\": %u,\n  \"max_frame_times\": %zu,\n  \"unit_us\": %u\n}\n",
		static_cast<unsigned>(PacketType::StatsUp), static_cast<unsigned>(kAbilityStats), kMaxReportFrameTimes, kFrameTimeUnitUs);
	return 0;
}
