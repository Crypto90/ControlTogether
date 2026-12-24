// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Whether what another player sent as a picture is one, and of a sane size: read from its first
// bytes, before anything decodes it. Host and Client keep anything else from every app (blob.h,
// client.cpp, host.cpp); the desktop app asks here too, for the pictures that come another way
// (gui/include/safeimage.h). The browser page has the same check in web/js/imagecheck.js: change
// both, and test/web/image-vectors.cpp's samples.

#ifndef COPLAY_IMAGECHECK_H
#define COPLAY_IMAGECHECK_H

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace coplay {

/**
 * The most pixels a side. What the apps and the web page send: players' pictures 160 x 160 or
 * 256 x 256, music covers 320 x 320, the pictures of link previews within 400 x 225; webcams up to
 * 640 x 360. The rest is room for other apps, older and newer.
 */
constexpr uint32_t kMaxImageSide = 1024;
constexpr uint32_t kMaxCamSide = 1920;
/** The most passes of a JPEG that builds up in steps, which has about ten. */
constexpr int kMaxJpegScans = 32;
/** And the pictures inside a JPEG (a thumbnail, the light map of an HDR photo). */
constexpr int kMaxJpegInner = 8;

enum class ImageFormat : uint8_t
{
	None = 0,
	Jpeg,
	Png,
	Webp,
};

/** What the first bytes of a picture say. No format: not one of the three, or cut off before its size. */
struct ImageHead
{
	ImageFormat format = ImageFormat::None;
	uint32_t width = 0;
	uint32_t height = 0;

	bool Fits(uint32_t most_side) const
	{
		return format != ImageFormat::None && width && height && width <= most_side && height <= most_side;
	}
};

/** A JPEG's head: its markers up to the frame's, one after the other as decoders read them. */
inline ImageHead ReadJpegHead(const uint8_t *d, size_t size)
{
	ImageHead head;
	if(size < 4 || d[0] != 0xff || d[1] != 0xd8 || d[2] != 0xff)
		return head;
	size_t at = 2;
	while(at + 4 <= size && d[at] == 0xff)
	{
		const uint8_t marker = d[at + 1];
		if(marker == 0xff)
		{
			at++; // filling
			continue;
		}
		const size_t length = static_cast<size_t>(d[at + 2] << 8 | d[at + 3]);
		const bool tables = marker == 0xc4 || marker == 0xc8 || marker == 0xcc;
		if(marker >= 0xc0 && marker <= 0xcf && !tables)
		{
			if(at + 9 > size)
				return head;
			head.format = ImageFormat::Jpeg;
			head.height = static_cast<uint32_t>(d[at + 5] << 8 | d[at + 6]);
			head.width = static_cast<uint32_t>(d[at + 7] << 8 | d[at + 8]);
			return head;
		}
		// Picture data before the size, or a marker that has no place here
		if(marker < 0xc0 || (marker >= 0xd0 && marker <= 0xda) || length < 2)
			return head;
		at += 2 + length;
	}
	return head;
}

inline ImageHead ReadImageHead(const uint8_t *d, size_t size)
{
	ImageHead head;
	if(!d)
		return head;
	const auto le24 = [d](size_t at) { return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16); };
	if(size >= 24 && std::memcmp(d, "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16) == 0)
	{
		const auto be32 = [d](size_t at) {
			return static_cast<uint32_t>(d[at]) << 24 | static_cast<uint32_t>(d[at + 1] << 16 | d[at + 2] << 8 | d[at + 3]);
		};
		head.format = ImageFormat::Png;
		head.width = be32(16);
		head.height = be32(20);
	}
	else if(size >= 30 && std::memcmp(d, "RIFF", 4) == 0 && std::memcmp(d + 8, "WEBPVP8", 7) == 0)
	{
		// Three kinds: the lossy frame, the lossless one, and the extended file that names its canvas
		if(d[15] == ' ' && std::memcmp(d + 23, "\x9d\x01\x2a", 3) == 0)
		{
			head.width = static_cast<uint32_t>((d[26] | d[27] << 8) & 0x3fff);
			head.height = static_cast<uint32_t>((d[28] | d[29] << 8) & 0x3fff);
		}
		else if(d[15] == 'L' && d[20] == 0x2f)
		{
			head.width = static_cast<uint32_t>((d[21] | d[22] << 8) & 0x3fff) + 1;
			head.height = static_cast<uint32_t>((d[22] >> 6 | d[23] << 2 | d[24] << 10) & 0x3fff) + 1;
		}
		else if(d[15] == 'X')
		{
			head.width = le24(24) + 1;
			head.height = le24(27) + 1;
		}
		if(head.width && head.height)
			head.format = ImageFormat::Webp;
	}
	else
		head = ReadJpegHead(d, size);
	return head;
}

/** A JPEG, PNG or WebP of at most `most_side` pixels a side, and no costlier to decode than such a one is. */
inline bool IsSaneImage(const uint8_t *data, size_t size, uint32_t most_side = kMaxImageSide)
{
	const ImageHead head = ReadImageHead(data, size);
	if(!head.Fits(most_side))
		return false;
	if(head.format != ImageFormat::Jpeg)
		return true;
	// The passes, and the pictures behind the first one, which some decoders read along
	int scans = 0, inner = 0;
	for(size_t at = 2; at + 1 < size; at++)
	{
		const void *next = std::memchr(data + at, 0xff, size - at - 1);
		if(!next)
			break;
		at = static_cast<size_t>(static_cast<const uint8_t *>(next) - data);
		if(data[at + 1] == 0xda && ++scans > kMaxJpegScans)
			return false;
		if(data[at + 1] != 0xd8 || at + 2 >= size || data[at + 2] != 0xff)
			continue;
		const ImageHead other = ReadJpegHead(data + at, size - at);
		if(++inner > kMaxJpegInner || (other.format != ImageFormat::None && !other.Fits(most_side)))
			return false;
	}
	return true;
}

} // namespace coplay

#endif // COPLAY_IMAGECHECK_H
