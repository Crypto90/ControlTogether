// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The HDR picture on Android. A PS5 asked for HDR (CT_CODEC_H265_HDR) sends H.265 Main 10 in BT.2020
// with PQ (HDR10); a friend's host passes on what its console sends. The decoder is told so in its
// format (MediaFormat's colour keys, Android 7 and newer), and marks each frame's dataspace for the
// SurfaceView: SurfaceFlinger shows it as HDR where the screen can, and maps it to SDR elsewhere.

#include "hdr.h"

#include "ctmobile.h"

namespace {

// MediaFormat's values (android.media.MediaFormat, MediaCodecInfo.CodecProfileLevel)
constexpr int32_t kStandardBt709 = 1;
constexpr int32_t kStandardBt2020 = 6;
constexpr int32_t kTransferSdr = 3;
constexpr int32_t kTransferSt2084 = 6;
constexpr int32_t kTransferHlg = 7;
constexpr int32_t kRangeFull = 1;
constexpr int32_t kRangeLimited = 2;
constexpr int32_t kHevcMain10 = 0x2;
constexpr int32_t kHevcMain10Hdr10 = 0x1000;

} // namespace

bool HdrFormat(AMediaFormat *format, int codec, const std::vector<uint8_t> &config)
{
	if(!format || codec == CT_CODEC_H264)
		return false;
	ct_video_color c{};
	if(!ct_video_color_read(codec, config.data(), config.size(), &c))
	{
		if(codec != CT_CODEC_H265_HDR)
			return false;
		// Said to be HDR, its parameter sets not read: a PS5's HDR is HDR10
		c.primaries = 9;
		c.transfer = 16;
		c.matrix = 9;
		c.full_range = 0;
		c.bit_depth = 10;
		c.hdr = 1;
	}
	if(!c.hdr)
		return false;
	// The keys by their names (MediaFormat's), which every Android version that has them takes
	AMediaFormat_setInt32(format, "color-standard", c.primaries == 1 ? kStandardBt709 : kStandardBt2020);
	AMediaFormat_setInt32(format, "color-transfer", c.transfer == 16 ? kTransferSt2084 : c.transfer == 18 ? kTransferHlg : kTransferSdr);
	AMediaFormat_setInt32(format, "color-range", c.full_range ? kRangeFull : kRangeLimited);
	if(c.bit_depth == 10)
		AMediaFormat_setInt32(format, "profile", c.transfer == 16 ? kHevcMain10Hdr10 : kHevcMain10);
	return true;
}
