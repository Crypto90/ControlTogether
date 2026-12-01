// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream statistics in levels (gui/include/streamstats.h, from 1.0.0): the compact line made of
// the items chosen, in their order, leaving out what does not apply; the levels the stream menu's
// button steps through.
//
//   build/gui/streamstats-test

#include "streamstats.h"

#include <cstdio>

static int checks = 0;
static int failed = 0;

#define CHECK(cond) \
	do \
	{ \
		checks++; \
		if(!(cond)) \
		{ \
			failed++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		} \
	} while(0)

using namespace StreamStats;

int main()
{
	Values v;
	v.shown_fps = 59.8;
	v.arriving_fps = 58.2;
	v.rtt_ms = 3.24;
	v.mbps = 18.04;
	v.loss_percent = 0.23;
	v.frames_lost = 2;
	v.frames_dropped = 0;
	v.decode_ms = 4.6;
	v.encode_ms = 12.3;
	// The default: shown fps, round trip, bit rate, loss
	CHECK(CompactLine(v, kDefaultItems) == QStringLiteral("60 fps · 3.2 ms · 18 Mbps · 0.2 % loss"));
	// Everything, in its fixed order; nothing dropped here is not said
	CHECK(CompactLine(v, kAllItems) == QStringLiteral("60 fps · 58 fps in · 3.2 ms · 18 Mbps · 0.2 % loss · 2 lost · 4.6 ms decode · 12 ms encode"));
	v.frames_dropped = 5;
	CHECK(CompactLine(v, kFrames) == QStringLiteral("2 lost · 5 dropped"));
	// A slow link: whole numbers from ten on, a tenth below
	v.rtt_ms = 48.6;
	v.mbps = 7.25;
	CHECK(CompactLine(v, kRoundTrip | kBitrate) == QStringLiteral("49 ms · 7.3 Mbps"));
	// What does not apply here is left out, not shown as 0 (a console: no encoder; no round trip known yet)
	Values console;
	console.shown_fps = 60;
	console.mbps = 15;
	console.loss_percent = 0;
	CHECK(CompactLine(console, kDefaultItems | kEncoder) == QStringLiteral("60 fps · 15 Mbps · 0.0 % loss"));
	// Nothing chosen, or nothing known: an empty line
	CHECK(CompactLine(v, 0).isEmpty());
	CHECK(CompactLine(Values(), kAllItems).isEmpty());
	// The button's steps
	CHECK(NextLevel(kOff) == kCompact && NextLevel(kCompact) == kDetailed && NextLevel(kDetailed) == kOff);
	CHECK(NextLevel(7) == kOff);
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
