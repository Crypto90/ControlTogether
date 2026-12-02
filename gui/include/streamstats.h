// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_STREAMSTATS_H
#define PSRPT_STREAMSTATS_H

// The stream statistics in levels (from 1.0.0): off, a compact line ("60 fps · 3 ms · 18 Mbps ·
// 0.2 % loss") of what the player chose in Settings, or the detailed card of every row. The same for
// consoles, This computer, game computers and guests; a value that does not apply is left out.

#include <QString>

#include <cstdint>
#include <vector>

namespace StreamStats {

enum Level : int
{
	kOff = 0,
	kCompact = 1,
	kDetailed = 2,
};

/** The next level, as the stream menu's button steps through them: off, compact, detailed, off. */
inline int NextLevel(int level)
{
	return level == kOff ? kCompact : level == kCompact ? kDetailed : kOff;
}

/** What the compact line can show (bits of Settings' choice). */
enum Item : uint32_t
{
	/** Pictures the screen shows a second (counted where they are drawn). */
	kShownFps = 1u << 0,
	/** Pictures that arrive a second. */
	kArrivingFps = 1u << 1,
	/** There and back to the console, host or game computer. */
	kRoundTrip = 1u << 2,
	kBitrate = 1u << 3,
	kLoss = 1u << 4,
	/** Pictures lost on the way and dropped here. */
	kFrames = 1u << 5,
	/** A picture's time in the decoder. */
	kDecode = 1u << 6,
	/** A game computer's encoder: its time for a picture. */
	kEncoder = 1u << 7,
	kAllItems = (1u << 8) - 1,
};

/** What the compact line shows until the player chooses. */
constexpr uint32_t kDefaultItems = kShownFps | kRoundTrip | kBitrate | kLoss;

/** Where the statistics stand on the picture. */
enum Corner : int
{
	kTopLeft = 0,
	kTopRight = 1,
	kBottomLeft = 2,
	kBottomRight = 3,
};

/** The numbers of now; a negative one does not apply here (or is not known yet) and is left out. */
struct Values
{
	double shown_fps = -1;
	double arriving_fps = -1;
	double rtt_ms = -1;
	double mbps = -1;
	double loss_percent = -1;
	int frames_lost = -1;
	int frames_dropped = -1;
	double decode_ms = -1;
	double encode_ms = -1;
};

/** The compact line: the chosen items that apply, in a fixed order, joined by " · ". */
QString CompactLine(const Values &values, uint32_t items);

// The host's statistics of its guests (from 1.0.1, issue #12): with the statistics on, a line for
// each guest in Compact, a card with every number and a frame-time graph in Detailed.

/** What each guest's line shows (bits of Settings' choice). */
enum GuestItem : uint32_t
{
	/** Direct, through the relay, or in a web browser. */
	kGuestRoute = 1u << 0,
	kGuestRoundTrip = 1u << 1,
	kGuestJitter = 1u << 2,
	/** Pictures that arrive there a second. */
	kGuestArrivingFps = 1u << 3,
	/** Pictures its screen shows a second. */
	kGuestShownFps = 1u << 4,
	/** The time from one picture to the next, and the longest of the last seconds. */
	kGuestFrameTime = 1u << 5,
	kGuestBitrate = 1u << 6,
	kGuestLoss = 1u << 7,
	/** Pictures lost on the way there and dropped there. */
	kGuestFrames = 1u << 8,
	kGuestDecode = 1u << 9,
	kAllGuestItems = (1u << 10) - 1,
};

/** What each guest's line shows until the host chooses: "Nova · direct · 24 ms · 60 fps in · 0.3 % loss". */
constexpr uint32_t kDefaultGuestItems = kGuestRoute | kGuestRoundTrip | kGuestArrivingFps | kGuestLoss;

/** How a guest reaches the host (coplay::GuestRoute). */
enum GuestRoute : int
{
	kRouteDirect = 0,
	kRouteRelay = 1,
	kRouteBrowser = 2,
	kRouteBrowserRelay = 3,
};

/** One guest's numbers as the host has them; a negative one is not known (an older app, no report yet). */
struct GuestValues
{
	int slot = 0;
	QString name;
	int route = kRouteDirect;
	/** It gets the picture (not controller only). */
	bool video = true;
	/** Its app or page reports how the picture arrives there; an older one says only its round trip and loss. */
	bool reports = false;
	double rtt_ms = -1;
	double jitter_ms = -1;
	double arriving_fps = -1;
	double shown_fps = -1;
	double frame_ms = -1;
	/** The longest frame time of the last seconds. */
	double worst_ms = -1;
	double mbps = -1;
	double loss_percent = -1;
	double decode_ms = -1;
	int frames_lost = -1;
	int frames_dropped = -1;
	/** In a web browser: how often its connection could not keep up lately. */
	int fell_behind = 0;
	/** Its frame times of the last seconds, oldest first, in milliseconds. */
	std::vector<float> frame_times_ms;
};

/** "direct", "relay", "browser", "browser via relay". */
QString RouteWord(int route);
/** The guest's name, or "Guest 2" without one. */
QString GuestName(const GuestValues &values);

/** How a guest's connection is doing, at a glance (a dot by its name). */
enum Health : int
{
	kHealthUnknown = 0,
	kHealthGood = 1,
	/** Some loss, a long way, an uneven picture, or a browser that fell behind lately. */
	kHealthWait = 2,
	/** Much loss, a very long way, a very uneven picture: it will feel it. */
	kHealthBad = 3,
};
/** The worst of its round trip, loss, jitter and frame times; unknown while none of them is known. */
int GuestHealth(const GuestValues &values);
/** A guest's line: its name, then the chosen items that are known, in a fixed order, joined by " · ". */
QString GuestLine(const GuestValues &values, uint32_t items);
/** A number of milliseconds as the statistics write it: whole ones, a tenth under ten. */
QString Milliseconds(double ms);

} // namespace StreamStats

#endif // PSRPT_STREAMSTATS_H
