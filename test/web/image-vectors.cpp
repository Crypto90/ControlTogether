// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes starts of pictures and what coplay's own check (coplay/include/coplay/imagecheck.h) says of each, as
// JSON: the format and size its first bytes name, and whether it may be drawn as a picture and as a webcam's. The
// browser page checks in JavaScript (web/js/imagecheck.js); test/web/imagecheck.test.mjs expects the same answers.
// Made again after a change to either side:
//
//   c++ -std=c++17 -Icoplay/include test/web/image-vectors.cpp -o /tmp/image-vectors
//   /tmp/image-vectors > test/web/image-vectors.json
//
// Not part of the build: the JSON it writes is in the repository.

#include <coplay/imagecheck.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
using namespace coplay;
using Bytes = std::vector<uint8_t>;

/** A JPEG's start: application data, tables, its frame of w x h (progressive: SOF2) and `scans` passes. */
static Bytes Jpeg(uint32_t w, uint32_t h, bool progressive, int scans, size_t app = 14)
{
	Bytes d = { 0xff, 0xd8, 0xff, 0xe0, static_cast<uint8_t>((app + 2) >> 8), static_cast<uint8_t>(app + 2) };
	d.insert(d.end(), app, 'J');
	d.insert(d.end(), { 0xff, 0xff, 0xdb, 0, 11 }); // with a byte of filling, as is allowed
	d.insert(d.end(), 9, 1);
	d.insert(d.end(), { 0xff, static_cast<uint8_t>(progressive ? 0xc2 : 0xc0), 0, 11, 8, static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h),
		static_cast<uint8_t>(w >> 8), static_cast<uint8_t>(w), 1, 1, 0x11, 0 });
	for(int i = 0; i < scans; i++)
		d.insert(d.end(), { 0xff, 0xda, 0, 8, 1, 1, 0, 0, 0, 0, 0x55, 0xff, 0, 0x55 });
	d.insert(d.end(), { 0xff, 0xd9 });
	return d;
}

static Bytes Png(uint32_t w, uint32_t h)
{
	Bytes d = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };
	for(uint32_t v : { w, h })
		d.insert(d.end(), { static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v) });
	d.insert(d.end(), { 8, 2, 0, 0, 0 });
	return d;
}

/** kind: ' ' lossy, 'L' lossless, 'X' extended. */
static Bytes Webp(char kind, uint32_t w, uint32_t h)
{
	Bytes d = { 'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', static_cast<uint8_t>(kind), 20, 0, 0, 0 };
	auto low = [&](uint32_t v, int bytes) {
		for(int i = 0; i < bytes; i++)
			d.push_back(static_cast<uint8_t>(v >> (8 * i)));
	};
	if(kind == ' ')
	{
		d.insert(d.end(), { 0x30, 1, 0, 0x9d, 1, 0x2a });
		low(w, 2);
		low(h, 2);
	}
	else if(kind == 'L')
	{
		d.push_back(0x2f);
		low((w - 1) | (h - 1) << 14, 4);
	}
	else
	{
		low(0, 4);
		low(w - 1, 3);
		low(h - 1, 3);
	}
	d.insert(d.end(), 8, 0);
	return d;
}

static Bytes With(Bytes d, std::initializer_list<Bytes> more)
{
	for(const Bytes &m : more)
		d.insert(d.end(), m.begin(), m.end());
	return d;
}

static Bytes Text(const char *t)
{
	return Bytes(t, t + std::strlen(t));
}

static bool first = true;

static void Print(const std::string &name, const Bytes &d)
{
	static const char *const formats[] = { "", "jpeg", "png", "webp" };
	const ImageHead head = ReadImageHead(d.data(), d.size());
	std::printf("%s\n  { \"name\": \"%s\", \"format\": \"%s\", \"width\": %u, \"height\": %u, \"picture\": %s, \"cam\": %s, \"hex\": \"",
		first ? "" : ",", name.c_str(), formats[static_cast<int>(head.format)], head.width, head.height,
		IsSaneImage(d.data(), d.size()) ? "true" : "false", IsSaneImage(d.data(), d.size(), kMaxCamSide) ? "true" : "false");
	first = false;
	for(uint8_t b : d)
		std::printf("%02x", b);
	std::printf("\" }");
}

int main()
{
	std::printf("{ \"side\": %u, \"camSide\": %u, \"pictures\": [", kMaxImageSide, kMaxCamSide);
	// What the apps and the page send
	Print("a player's picture", Jpeg(256, 256, false, 1));
	Print("a link's picture", Jpeg(400, 225, false, 3));
	Print("a webcam's, in steps", Jpeg(640, 360, true, 10));
	Print("a PNG", Png(160, 90));
	for(char kind : { ' ', 'L', 'X' })
		Print(std::string("a WebP of kind '") + kind + "'", Webp(kind, 512, 300));
	// As large as it may be, and one more
	Print("a JPEG as large as a picture may be", Jpeg(kMaxImageSide, kMaxImageSide, false, 1));
	Print("one wider", Jpeg(kMaxImageSide + 1, 8, false, 1));
	Print("one as large as a webcam's may be", Jpeg(kMaxCamSide, 1080, false, 1));
	Print("one higher than that", Jpeg(8, kMaxCamSide + 1, false, 1));
	Print("a PNG too wide", Png(1025, 1));
	Print("a PNG too high", Png(1, 0x7fffffff));
	Print("a PNG of the largest size there is", Png(0xffffffff, 0xffffffff));
	Print("a PNG of no size", Png(0, 5));
	for(char kind : { ' ', 'L', 'X' })
	{
		Print(std::string("a WebP too wide, kind '") + kind + "'", Webp(kind, 16383, 200));
		Print(std::string("a WebP too high, kind '") + kind + "'", Webp(kind, 200, 16383));
	}
	Print("a WebP with a canvas beyond 16 bits", Webp('X', 70000, 200));
	Print("a WebP of no size", Webp(' ', 0, 5));
	Print("a JPEG of no size", Jpeg(0, 100, false, 1));
	// Markers before the size, passes, and pictures inside
	Print("much application data before its size", Jpeg(300, 200, false, 1, 700));
	Print("as many passes as may be", Jpeg(256, 256, true, kMaxJpegScans));
	Print("one pass more", Jpeg(256, 256, true, kMaxJpegScans + 1));
	const Bytes thumb = Jpeg(16, 16, false, 1);
	Print("with a thumbnail", With(Jpeg(256, 256, false, 1), { thumb }));
	Print("with a picture inside that is too large", With(Jpeg(256, 256, false, 1), { Jpeg(12000, 12000, false, 1) }));
	Print("with too many pictures inside", With(Jpeg(256, 256, false, 1), { thumb, thumb, thumb, thumb, thumb, thumb, thumb, thumb, thumb }));
	// Cut off, or none
	Bytes cut = Jpeg(200, 100, false, 1);
	cut.resize(40);
	Print("a JPEG cut off before its size", cut);
	cut = Png(200, 100);
	cut.resize(23);
	Print("a PNG cut off", cut);
	cut = Webp('L', 200, 100);
	cut.resize(29);
	Print("a WebP cut off", cut);
	Print("a JPEG whose data comes before its size", { 0xff, 0xd8, 0xff, 0xda, 0, 8, 1, 1, 0, 0, 0, 0, 0xff, 0xc0, 0, 11, 8, 0, 9, 0, 9, 1, 1, 0x11, 0 });
	Print("a start and an end", { 0xff, 0xd8, 0xff, 0xd9 });
	Print("an SVG", Text("<svg xmlns='http://www.w3.org/2000/svg' width='9' height='9'/>"));
	Print("a GIF", Text("GIF89a\x01\x01\x01\x01 and more bytes than a head has"));
	Print("a bitmap", Text("BM and thirty more bytes of a bitmap file"));
	Print("a RIFF file of another kind", Text("RIFF1234WEBPVP8Z and thirty more bytes"));
	Print("nothing", {});
	std::printf("\n] }\n");
	return 0;
}
