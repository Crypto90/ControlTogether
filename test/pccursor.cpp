// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The mouse pointer drawn into a shared picture (gui/include/pccursor.h, from 1.0.0): KDE Plasma and
// GNOME send it beside the picture, and the game computer draws it in. Its tip (hotspot), the
// edges of the picture and of the frame, a picture scaled down with black bars, the byte orders
// compositors send (RGBA, BGRA, ARGB, ABGR, premultiplied), half-transparent pixels, NV12 and
// YUV420P.
//
//   build/gui/pccursor-test

#include "pccursor.h"

#include <cstdio>
#include <cstdlib>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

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

using namespace PcCursor;

/** A frame of one grey (luma 100, no colour). */
static AVFrame *Grey(int width, int height, AVPixelFormat format)
{
	AVFrame *f = av_frame_alloc();
	f->format = format;
	f->width = width;
	f->height = height;
	av_frame_get_buffer(f, 0);
	for(int y = 0; y < height; y++)
		for(int x = 0; x < width; x++)
			f->data[0][y * f->linesize[0] + x] = 100;
	for(int y = 0; y < height / 2; y++)
	{
		for(int x = 0; x < (format == AV_PIX_FMT_NV12 ? width : width / 2); x++)
		{
			f->data[1][y * f->linesize[1] + x] = 128;
			if(format == AV_PIX_FMT_YUV420P)
				f->data[2][y * f->linesize[2] + x] = 128;
		}
	}
	return f;
}

static int Luma(const AVFrame *f, int x, int y)
{
	return f->data[0][y * f->linesize[0] + x];
}

/** A pointer of w x h pixels of one colour (premultiplied RGBA). */
static Bitmap Solid(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
	Bitmap bm;
	bm.width = w;
	bm.height = h;
	for(int i = 0; i < w * h; i++)
	{
		bm.rgba.push_back(r);
		bm.rgba.push_back(g);
		bm.rgba.push_back(b);
		bm.rgba.push_back(a);
	}
	return bm;
}

static Placement Whole(int w, int h)
{
	Placement p;
	p.src_w = p.dst_w = w;
	p.src_h = p.dst_h = h;
	return p;
}

/** How many pixels of the frame are not grey any more. */
static int Changed(const AVFrame *f)
{
	int n = 0;
	for(int y = 0; y < f->height; y++)
		for(int x = 0; x < f->width; x++)
			n += Luma(f, x, y) != 100;
	return n;
}

static void Tip()
{
	// A white 2 x 2 pointer whose tip is its bottom right pixel, at (5, 5): it covers 4..5
	AVFrame *f = Grey(16, 16, AV_PIX_FMT_NV12);
	State c;
	c.visible = true;
	c.x = 5;
	c.y = 5;
	c.hot_x = 1;
	c.hot_y = 1;
	c.bitmap = Solid(2, 2, 255, 255, 255, 255);
	Draw(f, c, Whole(16, 16));
	CHECK(Luma(f, 4, 4) == 235 && Luma(f, 5, 5) == 235 && Luma(f, 4, 5) == 235 && Luma(f, 5, 4) == 235);
	CHECK(Luma(f, 6, 5) == 100 && Luma(f, 3, 4) == 100 && Luma(f, 5, 6) == 100);
	CHECK(Changed(f) == 4);
	// White has no colour: the chroma stays as it was
	CHECK(f->data[1][2 * f->linesize[1] + 4] == 128 && f->data[1][2 * f->linesize[1] + 5] == 128);
	av_frame_free(&f);

	// Not visible, or without a picture: nothing
	f = Grey(16, 16, AV_PIX_FMT_NV12);
	c.visible = false;
	Draw(f, c, Whole(16, 16));
	c.visible = true;
	c.bitmap = Bitmap();
	Draw(f, c, Whole(16, 16));
	CHECK(Changed(f) == 0);
	av_frame_free(&f);
}

static void Edges()
{
	// Half outside the top left corner: only what is inside, without writing outside
	AVFrame *f = Grey(16, 16, AV_PIX_FMT_NV12);
	State c;
	c.visible = true;
	c.x = -2;
	c.y = -2;
	c.bitmap = Solid(4, 4, 0, 0, 0, 255);
	Draw(f, c, Whole(16, 16));
	CHECK(Luma(f, 0, 0) == 16 && Luma(f, 1, 1) == 16);
	CHECK(Changed(f) == 4);
	av_frame_free(&f);

	// The bottom right corner
	f = Grey(16, 16, AV_PIX_FMT_NV12);
	c.x = 14;
	c.y = 15;
	Draw(f, c, Whole(16, 16));
	CHECK(Luma(f, 15, 15) == 16 && Luma(f, 14, 15) == 16);
	CHECK(Changed(f) == 2);
	av_frame_free(&f);

	// Far outside: nothing
	f = Grey(16, 16, AV_PIX_FMT_NV12);
	c.x = 400;
	c.y = -300;
	Draw(f, c, Whole(16, 16));
	CHECK(Changed(f) == 0);
	av_frame_free(&f);

	// A 4:3 picture in a 16:9 frame (bars left and right): never into the bars
	f = Grey(32, 18, AV_PIX_FMT_YUV420P);
	Placement p;
	p.src_w = 24;
	p.src_h = 18;
	p.dst_x = 4;
	p.dst_y = 0;
	p.dst_w = 24;
	p.dst_h = 18;
	c.x = 22;
	c.y = 5;
	Draw(f, c, p);
	CHECK(Luma(f, 4 + 22, 5) == 16 && Luma(f, 4 + 23, 5) == 16);
	CHECK(Luma(f, 4 + 24, 5) == 100);
	CHECK(Changed(f) == 2 * 4);
	av_frame_free(&f);
}

static void Scaled()
{
	// A 32 x 32 picture into 16 x 16: a 4 x 4 pointer at (8, 8) covers 4..5
	AVFrame *f = Grey(16, 16, AV_PIX_FMT_NV12);
	State c;
	c.visible = true;
	c.x = 8;
	c.y = 8;
	c.bitmap = Solid(4, 4, 255, 255, 255, 255);
	Placement p;
	p.src_w = p.src_h = 32;
	p.dst_w = p.dst_h = 16;
	Draw(f, c, p);
	CHECK(Luma(f, 4, 4) == 235 && Luma(f, 5, 5) == 235);
	CHECK(Changed(f) == 4);
	av_frame_free(&f);

	// A part of a larger buffer (a window's), at (10, 10) of it
	f = Grey(16, 16, AV_PIX_FMT_NV12);
	p = Whole(16, 16);
	p.src_x = 10;
	p.src_y = 10;
	c.x = 12;
	c.y = 13;
	c.bitmap = Solid(1, 1, 255, 255, 255, 255);
	Draw(f, c, p);
	CHECK(Luma(f, 2, 3) == 235);
	CHECK(Changed(f) == 1);
	av_frame_free(&f);
}

static void Layouts()
{
	// One red half-transparent pixel and one opaque blue one in each order, premultiplied
	const uint8_t rgba[] = { 128, 0, 0, 128, 0, 0, 255, 255 };
	const uint8_t bgra[] = { 0, 0, 128, 128, 255, 0, 0, 255 };
	const uint8_t argb[] = { 128, 128, 0, 0, 255, 0, 0, 255 };
	const uint8_t abgr[] = { 128, 0, 0, 128, 255, 255, 0, 0 };
	Bitmap a, b, c, d;
	CHECK(ToRgba(rgba, 2, 1, 8, Layout::RGBA, &a));
	CHECK(ToRgba(bgra, 2, 1, 8, Layout::BGRA, &b));
	CHECK(ToRgba(argb, 2, 1, 8, Layout::ARGB, &c));
	CHECK(ToRgba(abgr, 2, 1, 8, Layout::ABGR, &d));
	CHECK(a.rgba == b.rgba && a.rgba == c.rgba && a.rgba == d.rgba);
	CHECK(a.rgba.size() == 8 && a.rgba[0] == 128 && a.rgba[3] == 128 && a.rgba[6] == 255 && a.rgba[7] == 255);
	// Rows longer than the picture (stride), and a colour above its alpha is kept below it
	const uint8_t padded[] = { 255, 10, 20, 100, 9, 9, 9, 9, 1, 2, 3, 255, 9, 9, 9, 9 };
	Bitmap e;
	CHECK(ToRgba(padded, 1, 2, 8, Layout::RGBA, &e));
	CHECK(e.width == 1 && e.height == 2 && e.rgba.size() == 8);
	CHECK(e.rgba[0] == 100 && e.rgba[1] == 10 && e.rgba[3] == 100 && e.rgba[4] == 1 && e.rgba[7] == 255);
	// Unusable
	Bitmap f;
	CHECK(!ToRgba(nullptr, 2, 2, 8, Layout::RGBA, &f));
	CHECK(!ToRgba(rgba, 0, 1, 8, Layout::RGBA, &f));
	CHECK(!ToRgba(rgba, 2, 1, 4, Layout::RGBA, &f));
	CHECK(!ToRgba(rgba, 4096, 1, 4 * 4096, Layout::RGBA, &f));
}

static void Blending()
{
	// Half-transparent black over grey 100: halfway to 16
	AVFrame *f = Grey(16, 16, AV_PIX_FMT_NV12);
	State c;
	c.visible = true;
	c.x = 2;
	c.y = 2;
	c.bitmap = Solid(2, 2, 0, 0, 0, 128);
	Draw(f, c, Whole(16, 16));
	CHECK(std::abs(Luma(f, 2, 2) - 58) <= 1);
	// Fully transparent pixels leave the picture as it is
	c.x = 8;
	c.bitmap = Solid(2, 2, 0, 0, 0, 0);
	Draw(f, c, Whole(16, 16));
	CHECK(Luma(f, 8, 2) == 100);
	av_frame_free(&f);

	// An opaque red pointer over a whole 2 x 2 block: the block's colour is red's (BT.709, video range)
	f = Grey(16, 16, AV_PIX_FMT_YUV420P);
	c.x = 4;
	c.y = 4;
	c.bitmap = Solid(2, 2, 255, 0, 0, 255);
	Draw(f, c, Whole(16, 16));
	CHECK(std::abs(Luma(f, 4, 4) - 63) <= 1);
	CHECK(std::abs(f->data[1][2 * f->linesize[1] + 2] - 102) <= 1);
	CHECK(std::abs(f->data[2][2 * f->linesize[2] + 2] - 240) <= 1);
	// The block beside it keeps its colour
	CHECK(f->data[1][2 * f->linesize[1] + 3] == 128 && f->data[2][2 * f->linesize[2] + 3] == 128);
	av_frame_free(&f);
}

int main()
{
	Tip();
	Edges();
	Scaled();
	Layouts();
	Blending();
	std::printf("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
