// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PSRPT_STREAMSTATS_H
#define PSRPT_STREAMSTATS_H

// The stream statistics in levels (from 1.0.0): off, a compact line ("60 fps · 3 ms · 18 Mbps ·
// 0.2 % loss") of what the player chose in Settings, or the detailed card of every row. The same for
// consoles, This computer, game computers and guests; a value that does not apply is left out.

#include <QString>

#include <cstdint>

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

} // namespace StreamStats

#endif // PSRPT_STREAMSTATS_H
