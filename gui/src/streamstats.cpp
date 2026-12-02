// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The stream statistics' compact line (streamstats.h).

#include "streamstats.h"

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace {

QString Tr(const char *text)
{
	return QCoreApplication::translate("StreamStats", text);
}

/** A number of milliseconds: whole ones, a tenth under ten. */
QString Ms(double ms)
{
	return ms < 9.95 ? QString::number(ms, 'f', 1) : QString::number(std::lround(ms));
}

} // namespace

QString StreamStats::CompactLine(const Values &v, uint32_t items)
{
	QStringList parts;
	if((items & kShownFps) && v.shown_fps >= 0)
		parts << Tr("%1 fps").arg(std::lround(v.shown_fps));
	if((items & kArrivingFps) && v.arriving_fps >= 0)
		parts << Tr("%1 fps in").arg(std::lround(v.arriving_fps));
	if((items & kRoundTrip) && v.rtt_ms >= 0)
		parts << Tr("%1 ms").arg(Ms(v.rtt_ms));
	if((items & kBitrate) && v.mbps >= 0)
		parts << Tr("%1 Mbps").arg(v.mbps < 9.95 ? QString::number(v.mbps, 'f', 1) : QString::number(std::lround(v.mbps)));
	if((items & kLoss) && v.loss_percent >= 0)
		parts << Tr("%1 % loss").arg(QString::number(v.loss_percent, 'f', 1));
	if((items & kFrames) && (v.frames_lost >= 0 || v.frames_dropped >= 0))
	{
		if(v.frames_lost >= 0)
			parts << Tr("%1 lost").arg(v.frames_lost);
		// Dropped here only when some were: it is mostly none
		if(v.frames_dropped > 0)
			parts << Tr("%1 dropped").arg(v.frames_dropped);
	}
	if((items & kDecode) && v.decode_ms >= 0)
		parts << Tr("%1 ms decode").arg(Ms(v.decode_ms));
	if((items & kEncoder) && v.encode_ms >= 0)
		parts << Tr("%1 ms encode").arg(Ms(v.encode_ms));
	return parts.join(QStringLiteral(" · "));
}

QString StreamStats::Milliseconds(double ms)
{
	return Ms(ms);
}

QString StreamStats::RouteWord(int route)
{
	switch(route)
	{
		case kRouteRelay: return Tr("relay");
		case kRouteBrowser: return Tr("browser");
		case kRouteBrowserRelay: return Tr("browser via relay");
		default: return Tr("direct");
	}
}

QString StreamStats::GuestName(const GuestValues &v)
{
	return v.name.isEmpty() ? Tr("Guest %1").arg(v.slot) : v.name;
}

int StreamStats::GuestHealth(const GuestValues &v)
{
	int health = kHealthUnknown;
	auto rate = [&health](double value, double wait, double bad) {
		if(value < 0)
			return;
		health = std::max(health, value >= bad ? int(kHealthBad) : value >= wait ? int(kHealthWait) : int(kHealthGood));
	};
	// Over the internet a few dozen milliseconds are normal; past these a player feels the delay
	rate(v.rtt_ms, 80.0, 150.0);
	rate(v.loss_percent, 1.0, 3.0);
	if(v.video)
	{
		rate(v.jitter_ms, 5.0, 12.0);
		// The longest frame of the last seconds against the usual one: a hitch one sees
		if(v.frame_ms > 0 && v.worst_ms >= 0)
			rate(v.worst_ms / v.frame_ms, 4.0, 8.0);
	}
	if(v.fell_behind > 0)
		health = std::max(health, int(kHealthWait));
	return health;
}

QString StreamStats::GuestLine(const GuestValues &v, uint32_t items)
{
	QStringList parts;
	parts << GuestName(v);
	if(items & kGuestRoute)
		parts << RouteWord(v.route);
	if((items & kGuestRoundTrip) && v.rtt_ms >= 0)
		parts << Tr("%1 ms").arg(Ms(v.rtt_ms));
	if(!v.video)
	{
		// Controller only: no picture, so none of its numbers
		parts << Tr("controller only");
		return parts.join(QStringLiteral(" · "));
	}
	if((items & kGuestJitter) && v.jitter_ms >= 0)
		parts << Tr("%1 ms jitter").arg(Ms(v.jitter_ms));
	if((items & kGuestArrivingFps) && v.arriving_fps >= 0)
		parts << Tr("%1 fps in").arg(std::lround(v.arriving_fps));
	if((items & kGuestShownFps) && v.shown_fps >= 0)
		parts << Tr("%1 fps").arg(std::lround(v.shown_fps));
	if((items & kGuestFrameTime) && v.frame_ms >= 0)
	{
		// The longest of the last seconds where it stands out: that is the stutter one feels
		if(v.worst_ms >= 0 && v.worst_ms >= v.frame_ms * 1.5)
			parts << Tr("%1 ms frames (%2 worst)").arg(Ms(v.frame_ms), Ms(v.worst_ms));
		else
			parts << Tr("%1 ms frames").arg(Ms(v.frame_ms));
	}
	if((items & kGuestBitrate) && v.mbps >= 0)
		parts << Tr("%1 Mbps").arg(v.mbps < 9.95 ? QString::number(v.mbps, 'f', 1) : QString::number(std::lround(v.mbps)));
	if((items & kGuestLoss) && v.loss_percent >= 0)
		parts << Tr("%1 % loss").arg(QString::number(v.loss_percent, 'f', 1));
	if(items & kGuestFrames)
	{
		if(v.frames_lost >= 0)
			parts << Tr("%1 lost").arg(v.frames_lost);
		if(v.frames_dropped > 0)
			parts << Tr("%1 dropped").arg(v.frames_dropped);
	}
	if((items & kGuestDecode) && v.decode_ms >= 0)
		parts << Tr("%1 ms decode").arg(Ms(v.decode_ms));
	return parts.join(QStringLiteral(" · "));
}
