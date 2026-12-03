// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The picture's own colours (ct_picture_matrix, the desktop's Colour settings) and the decoder on
// the processor (ct_softdec_*, where the core has FFmpeg). With a stream file and its codec
// (ctpicture-test file.h264 0, or file.h265 1: Annex B with access unit delimiters), the decoder
// decodes it and says how many pictures came out at once.

#include "ctmobile.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

static int failures = 0;
#define CHECK(x) do { if(!(x)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

static bool Near(float a, float b, float within = 0.002f) { return std::fabs(a - b) <= within; }

/** M * rgb + offset, without the exponent. */
static void Apply(const float m[12], const float in[3], float out[3])
{
	for(int i = 0; i < 3; i++)
		out[i] = m[i * 3] * in[0] + m[i * 3 + 1] * in[1] + m[i * 3 + 2] * in[2] + m[9 + i];
}

static void Colours()
{
	ct_picture_adjust a;
	float m[12];
	ct_picture_neutral(&a);
	CHECK(ct_picture_is_neutral(&a) == 1);
	CHECK(Near(ct_picture_matrix(&a, m), 1.0f));
	for(int i = 0; i < 3; i++)
		for(int j = 0; j < 3; j++)
			CHECK(Near(m[i * 3 + j], i == j ? 1.0f : 0.0f));
	CHECK(Near(m[9], 0) && Near(m[10], 0) && Near(m[11], 0));

	// Saturation 0: grey, with BT.709's weights
	a.saturation = 0.0f;
	CHECK(ct_picture_is_neutral(&a) == 0);
	ct_picture_matrix(&a, m);
	const float red[3] = { 1, 0, 0 };
	float out[3];
	Apply(m, red, out);
	CHECK(Near(out[0], 0.2126f) && Near(out[1], 0.2126f) && Near(out[2], 0.2126f));

	// Hue turned once round: as it was; half round: red becomes cyan-ish (less red than green and blue)
	ct_picture_neutral(&a);
	a.hue = 6.2831853f;
	ct_picture_matrix(&a, m);
	Apply(m, red, out);
	CHECK(Near(out[0], 1) && Near(out[1], 0) && Near(out[2], 0));
	a.hue = 3.14159265f;
	ct_picture_matrix(&a, m);
	Apply(m, red, out);
	CHECK(out[0] < out[1] && out[0] < out[2]);

	// Contrast and brightness
	ct_picture_neutral(&a);
	a.contrast = 2.0f;
	a.brightness = 0.1f;
	ct_picture_matrix(&a, m);
	const float grey[3] = { 0.25f, 0.25f, 0.25f };
	Apply(m, grey, out);
	CHECK(Near(out[0], 0.6f) && Near(out[1], 0.6f) && Near(out[2], 0.6f));

	// Gamma: the exponent is 1/gamma; 0 is black
	ct_picture_neutral(&a);
	a.gamma = 2.0f;
	CHECK(Near(ct_picture_matrix(&a, m), 0.5f));
	a.gamma = 0.0f;
	ct_picture_matrix(&a, m);
	const float white[3] = { 1, 1, 1 };
	Apply(m, white, out);
	CHECK(Near(out[0], 0) && Near(out[1], 0) && Near(out[2], 0));

	// Temperature: warmer (3000 K) is redder than blue, cooler (10000 K) bluer than red
	ct_picture_neutral(&a);
	a.temperature = -1.0f;
	ct_picture_matrix(&a, m);
	Apply(m, white, out);
	std::printf("colours: white at 3000 K %.3f %.3f %.3f\n", out[0], out[1], out[2]);
	CHECK(out[0] > out[2] + 0.2f);
	a.temperature = 1.0f;
	ct_picture_matrix(&a, m);
	Apply(m, white, out);
	std::printf("colours: white at 10000 K %.3f %.3f %.3f\n", out[0], out[1], out[2]);
	CHECK(out[2] > out[0] + 0.1f);
	// The ends of the desktop's range stay finite
	a.temperature = 5.286f;
	ct_picture_matrix(&a, m);
	for(float v : m)
		CHECK(std::isfinite(v));
	a.temperature = -1.143f;
	ct_picture_matrix(&a, m);
	for(float v : m)
		CHECK(std::isfinite(v));
}

/** Access units of an Annex B stream, split before each access unit delimiter. */
static std::vector<std::vector<uint8_t>> Units(const std::vector<uint8_t> &s, bool hevc)
{
	std::vector<size_t> starts;
	for(size_t i = 0; i + 4 < s.size(); i++)
	{
		if(s[i] == 0 && s[i + 1] == 0 && s[i + 2] == 1)
		{
			const int type = hevc ? (s[i + 3] >> 1) & 0x3f : s[i + 3] & 0x1f;
			if(type == (hevc ? 35 : 9))
				starts.push_back(i > 0 && s[i - 1] == 0 ? i - 1 : i);
		}
	}
	std::vector<std::vector<uint8_t>> out;
	for(size_t k = 0; k < starts.size(); k++)
	{
		const size_t end = k + 1 < starts.size() ? starts[k + 1] : s.size();
		out.emplace_back(s.begin() + static_cast<long>(starts[k]), s.begin() + static_cast<long>(end));
	}
	return out;
}

static void Decoder(const char *path, int codec)
{
	if(!ct_softdec_available())
	{
		CHECK(ct_softdec_new(CT_CODEC_H264) == nullptr);
		std::printf("decoder: not in this build\n");
		return;
	}
	if(!path)
	{
		ct_softdec *d = ct_softdec_new(CT_CODEC_H264);
		CHECK(d != nullptr);
		const uint8_t junk[] = { 0, 0, 0, 1, 0x65, 0x88, 0x80, 0x10, 0x00 };
		int w = 0, h = 0, full = 0;
		CHECK(ct_softdec_decode(d, junk, sizeof(junk), &w, &h, &full) <= 0); // a slice without its parameter sets
		ct_softdec_free(d);
		std::printf("decoder: built in (no stream given)\n");
		return;
	}
	std::ifstream f(path, std::ios::binary);
	const std::vector<uint8_t> s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	const auto units = Units(s, codec != CT_CODEC_H264);
	CHECK(units.size() >= 10);
	ct_softdec *d = ct_softdec_new(codec);
	CHECK(d != nullptr);
	if(!d)
		return;
	int pictures = 0, w = 0, h = 0, full = 0;
	std::vector<uint8_t> y, uv;
	for(const auto &u : units)
	{
		const int r = ct_softdec_decode(d, u.data(), u.size(), &w, &h, &full);
		CHECK(r >= 0);
		if(r == 1)
		{
			pictures++;
			y.assign(static_cast<size_t>(w * h), 0);
			uv.assign(static_cast<size_t>(((w + 1) / 2) * 2 * ((h + 1) / 2)), 0);
			ct_softdec_nv12(d, y.data(), static_cast<size_t>(w), uv.data(), static_cast<size_t>((w + 1) / 2 * 2));
		}
	}
	ct_softdec_free(d);
	// A test picture is not one colour: the luma has more than a few values
	int lo = 255, hi = 0;
	for(uint8_t v : y)
	{
		lo = v < lo ? v : lo;
		hi = v > hi ? v : hi;
	}
	std::printf("decoder: %d access units, %d pictures, %dx%d, luma %d..%d, %s range\n",
		static_cast<int>(units.size()), pictures, w, h, lo, hi, full ? "full" : "limited");
	CHECK(pictures >= static_cast<int>(units.size()) - 1); // each picture out as its access unit comes, not later
	CHECK(w > 0 && h > 0);
	CHECK(hi - lo > 64);
}

int main(int argc, char **argv)
{
	Colours();
	Decoder(argc > 1 ? argv[1] : nullptr, argc > 2 ? std::atoi(argv[2]) : CT_CODEC_H264);
	if(failures)
	{
		std::printf("%d FAILED\n", failures);
		return 1;
	}
	std::printf("ctpicture-test: all good\n");
	return 0;
}
