// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The stream statistics' compact line (streamstats.h).

#include "streamstats.h"

#include <QCoreApplication>
#include <QStringList>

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
