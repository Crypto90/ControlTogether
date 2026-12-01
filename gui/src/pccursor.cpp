// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The mouse pointer drawn into a shared picture (pccursor.h).

#include "pccursor.h"

#include <algorithm>
#include <cmath>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

bool PcCursor::ToRgba(const uint8_t *data, int width, int height, int stride, Layout layout, Bitmap *out)
{
	if(!data || width <= 0 || height <= 0 || width > 1024 || height > 1024 || stride < width * 4)
		return false;
	// Where red, green, blue and alpha are in each pixel's four bytes
	int r = 0, g = 1, b = 2, a = 3;
	switch(layout)
	{
		case Layout::RGBA: r = 0; g = 1; b = 2; a = 3; break;
		case Layout::BGRA: r = 2; g = 1; b = 0; a = 3; break;
		case Layout::ARGB: r = 1; g = 2; b = 3; a = 0; break;
		case Layout::ABGR: r = 3; g = 2; b = 1; a = 0; break;
	}
	out->width = width;
	out->height = height;
	out->rgba.resize(static_cast<size_t>(width) * height * 4);
	for(int y = 0; y < height; y++)
	{
		const uint8_t *in = data + static_cast<size_t>(y) * stride;
		uint8_t *to = out->rgba.data() + static_cast<size_t>(y) * width * 4;
		for(int x = 0; x < width; x++, in += 4, to += 4)
		{
			const uint8_t alpha = in[a];
			// Premultiplied: no colour may be brighter than its alpha
			to[0] = std::min(in[r], alpha);
			to[1] = std::min(in[g], alpha);
			to[2] = std::min(in[b], alpha);
			to[3] = alpha;
		}
	}
	return true;
}

namespace {

/** One pixel of the pointer's picture where it covers a pixel of the frame (premultiplied, 0..1). */
struct Cover
{
	float a = 0, r = 0, g = 0, b = 0;
};

/** BT.709 in video range, of premultiplied colour: what the pointer adds where it covers with alpha a. */
float LumaOf(const Cover &c)
{
	return 16.0f * c.a + 219.0f * (0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b);
}

float CbOf(const Cover &c)
{
	return 128.0f * c.a + 224.0f * (-0.1146f * c.r - 0.3854f * c.g + 0.5f * c.b);
}

float CrOf(const Cover &c)
{
	return 128.0f * c.a + 224.0f * (0.5f * c.r - 0.4542f * c.g - 0.0458f * c.b);
}

uint8_t Clamp8(float v)
{
	return static_cast<uint8_t>(std::min(255L, std::max(0L, std::lround(v))));
}

} // namespace

void PcCursor::Draw(AVFrame *frame, const State &cursor, const Placement &place)
{
	if(!frame || !cursor.visible || cursor.bitmap.Empty() || place.src_w <= 0 || place.src_h <= 0 || place.dst_w <= 0 || place.dst_h <= 0)
		return;
	const bool nv12 = frame->format == AV_PIX_FMT_NV12;
	if(!nv12 && frame->format != AV_PIX_FMT_YUV420P)
		return;
	const double sx = static_cast<double>(place.dst_w) / place.src_w;
	const double sy = static_cast<double>(place.dst_h) / place.src_h;
	// The pointer's picture's top left corner, in the picture as sent and then in the frame
	const int left = cursor.x - cursor.hot_x - place.src_x;
	const int top = cursor.y - cursor.hot_y - place.src_y;
	const int bw = cursor.bitmap.width, bh = cursor.bitmap.height;
	// The frame's pixels it covers, inside the picture's rectangle and the frame
	const int x0 = std::max({ place.dst_x, 0, static_cast<int>(std::floor(place.dst_x + left * sx)) });
	const int y0 = std::max({ place.dst_y, 0, static_cast<int>(std::floor(place.dst_y + top * sy)) });
	const int x1 = std::min({ place.dst_x + place.dst_w, frame->width, static_cast<int>(std::ceil(place.dst_x + (left + bw) * sx)) });
	const int y1 = std::min({ place.dst_y + place.dst_h, frame->height, static_cast<int>(std::ceil(place.dst_y + (top + bh) * sy)) });
	if(x0 >= x1 || y0 >= y1)
		return;
	// The pointer's pixel at the middle of a pixel of the frame (the nearest: a pointer is small and sharp)
	auto cover = [&](int fx, int fy) {
		Cover c;
		if(fx < x0 || fx >= x1 || fy < y0 || fy >= y1)
			return c;
		const int bx = static_cast<int>(std::floor((fx + 0.5 - place.dst_x) / sx)) - left;
		const int by = static_cast<int>(std::floor((fy + 0.5 - place.dst_y) / sy)) - top;
		if(bx < 0 || by < 0 || bx >= bw || by >= bh)
			return c;
		const uint8_t *p = cursor.bitmap.rgba.data() + (static_cast<size_t>(by) * bw + bx) * 4;
		c.r = p[0] / 255.0f;
		c.g = p[1] / 255.0f;
		c.b = p[2] / 255.0f;
		c.a = p[3] / 255.0f;
		return c;
	};
	for(int y = y0; y < y1; y++)
	{
		uint8_t *row = frame->data[0] + static_cast<ptrdiff_t>(y) * frame->linesize[0];
		for(int x = x0; x < x1; x++)
		{
			const Cover c = cover(x, y);
			if(c.a <= 0.0f)
				continue;
			row[x] = Clamp8(row[x] * (1.0f - c.a) + LumaOf(c));
		}
	}
	// Colour once for each 2 x 2 pixels: what the pointer covers of them, on average
	for(int cy = y0 / 2; cy <= (y1 - 1) / 2; cy++)
	{
		for(int cx = x0 / 2; cx <= (x1 - 1) / 2; cx++)
		{
			Cover sum;
			for(int dy = 0; dy < 2; dy++)
			{
				for(int dx = 0; dx < 2; dx++)
				{
					const Cover c = cover(cx * 2 + dx, cy * 2 + dy);
					sum.a += c.a / 4.0f;
					sum.r += c.r / 4.0f;
					sum.g += c.g / 4.0f;
					sum.b += c.b / 4.0f;
				}
			}
			if(sum.a <= 0.0f)
				continue;
			if(nv12)
			{
				uint8_t *uv = frame->data[1] + static_cast<ptrdiff_t>(cy) * frame->linesize[1] + cx * 2;
				uv[0] = Clamp8(uv[0] * (1.0f - sum.a) + CbOf(sum));
				uv[1] = Clamp8(uv[1] * (1.0f - sum.a) + CrOf(sum));
			}
			else
			{
				uint8_t *u = frame->data[1] + static_cast<ptrdiff_t>(cy) * frame->linesize[1] + cx;
				uint8_t *v = frame->data[2] + static_cast<ptrdiff_t>(cy) * frame->linesize[2] + cx;
				*u = Clamp8(*u * (1.0f - sum.a) + CbOf(sum));
				*v = Clamp8(*v * (1.0f - sum.a) + CrOf(sum));
			}
		}
	}
}
