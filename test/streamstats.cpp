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

	// The host's statistics of its guests (from 1.0.1): a line each, the name first
	GuestValues g;
	g.slot = 2;
	g.name = QStringLiteral("Nova");
	g.route = kRouteDirect;
	g.reports = true;
	g.rtt_ms = 24.2;
	g.jitter_ms = 2.14;
	g.arriving_fps = 59.6;
	g.shown_fps = 58.9;
	g.frame_ms = 16.8;
	g.worst_ms = 41.0;
	g.mbps = 18.3;
	g.loss_percent = 0.3;
	g.frames_lost = 1;
	g.frames_dropped = 0;
	g.decode_ms = 3.1;
	// The default: route, round trip, frames in, loss
	CHECK(GuestLine(g, kDefaultGuestItems) == QStringLiteral("Nova · direct · 24 ms · 60 fps in · 0.3 % loss"));
	// Everything, in its fixed order; a worst frame that stands out is said, nothing dropped is not
	CHECK(GuestLine(g, kAllGuestItems) == QStringLiteral(
		"Nova · direct · 24 ms · 2.1 ms jitter · 60 fps in · 59 fps · 17 ms frames (41 worst) · 18 Mbps · 0.3 % loss · 1 lost · 3.1 ms decode"));
	// Only the round trip, as the issue asked for: the name and the number
	CHECK(GuestLine(g, kGuestRoundTrip) == QStringLiteral("Nova · 24 ms"));
	// A worst frame near the usual one is not worth a word
	g.worst_ms = 18.0;
	CHECK(GuestLine(g, kGuestFrameTime) == QStringLiteral("Nova · 17 ms frames"));
	// The routes
	CHECK(RouteWord(kRouteRelay) == QStringLiteral("relay") && RouteWord(kRouteBrowser) == QStringLiteral("browser")
		&& RouteWord(kRouteBrowserRelay) == QStringLiteral("browser via relay"));
	// An older app: only what the host knows; no name: its place
	GuestValues old;
	old.slot = 3;
	old.route = kRouteBrowser;
	old.rtt_ms = 61;
	old.loss_percent = 2.04;
	CHECK(GuestLine(old, kAllGuestItems) == QStringLiteral("Guest 3 · browser · 61 ms · 2.0 % loss"));
	// Controller only: no picture, so none of its numbers
	GuestValues pad = g;
	pad.video = false;
	CHECK(GuestLine(pad, kAllGuestItems) == QStringLiteral("Nova · direct · 24 ms · controller only"));
	// How each does, at a glance
	CHECK(GuestHealth(GuestValues()) == kHealthUnknown);
	g.worst_ms = 41.0;
	CHECK(GuestHealth(g) == kHealthGood);
	CHECK(GuestHealth(old) == kHealthWait);         // 2 % loss
	GuestValues far = g;
	far.rtt_ms = 180;
	CHECK(GuestHealth(far) == kHealthBad);
	GuestValues hitch = g;
	hitch.worst_ms = 150;                            // nine frames' time at once
	CHECK(GuestHealth(hitch) == kHealthBad);
	GuestValues behind = g;
	behind.route = kRouteBrowser;
	behind.fell_behind = 2;
	CHECK(GuestHealth(behind) == kHealthWait);
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
