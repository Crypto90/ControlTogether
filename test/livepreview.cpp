// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The live stream's preview (gui/src/livepreview.cpp): the colours come out as they went in, whole and at half the
// size; a picture is taken only while a window asks for one, thirty a second, and it reaches the item's side.

#include "livepreview.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>

#include <cmath>
#include <cstdio>

static int checks = 0, failed = 0;
static void Check(bool ok, const char *what)
{
	checks++;
	if(!ok)
	{
		failed++;
		printf("FAILED: %s\n", what);
	}
}

/** BT.709, limited range, as the stream has it. */
static void ToYuv(int r, int g, int b, uint8_t *y, uint8_t *u, uint8_t *v)
{
	const double R = r / 255.0, G = g / 255.0, B = b / 255.0;
	const double Y = 0.2126 * R + 0.7152 * G + 0.0722 * B;
	*y = static_cast<uint8_t>(std::lround(16 + 219 * Y));
	*u = static_cast<uint8_t>(std::lround(128 + 224 * (B - Y) / 1.8556));
	*v = static_cast<uint8_t>(std::lround(128 + 224 * (R - Y) / 1.5748));
}

static bool Near(uint32_t got, int r, int g, int b, int off = 3)
{
	return std::abs(static_cast<int>(got >> 16 & 255) - r) <= off && std::abs(static_cast<int>(got >> 8 & 255) - g) <= off
		&& std::abs(static_cast<int>(got & 255) - b) <= off && got >> 24 == 255;
}

static bool WaitFor(bool &done, int ms)
{
	QElapsedTimer timer;
	timer.start();
	while(!done && timer.elapsed() < ms)
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	return done;
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);

	const int colours[][3] = { { 0, 0, 0 }, { 255, 255, 255 }, { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 122, 60, 245 },
		{ 240, 70, 155 }, { 20, 17, 43 } };
	const int n = 8, w = 8 * n, h = 16, stride = w + 32;
	std::vector<uint8_t> y(stride * h, 200), uv(stride * h / 2, 40);
	for(int i = 0; i < n; i++)
	{
		uint8_t yy, u, v;
		ToYuv(colours[i][0], colours[i][1], colours[i][2], &yy, &u, &v);
		for(int row = 0; row < h; row++)
			for(int x = 0; x < 8; x++)
				y[row * stride + i * 8 + x] = yy;
		for(int row = 0; row < h / 2; row++)
			for(int x = 0; x < 8; x += 2)
			{
				uv[row * stride + i * 8 + x] = u;
				uv[row * stride + i * 8 + x + 1] = v;
			}
	}
	std::vector<uint32_t> out(w * h, 0), small(w * h / 4, 0);
	LivePreview::ToRgb(y.data(), stride, uv.data(), stride, w, h, false, out.data(), w);
	LivePreview::ToRgb(y.data(), stride, uv.data(), stride, w, h, true, small.data(), w / 2);
	bool whole_right = true, half_right = true;
	for(int row = 0; row < h; row++)
		for(int x = 0; x < w; x++)
			whole_right &= Near(out[row * w + x], colours[x / 8][0], colours[x / 8][1], colours[x / 8][2]);
	for(int row = 0; row < h / 2; row++)
		for(int x = 0; x < w / 2; x++)
			half_right &= Near(small[row * w / 2 + x], colours[x / 4][0], colours[x / 4][1], colours[x / 4][2]);
	Check(whole_right, "the colours, whole");
	Check(half_right, "the colours, at half the size");

	LivePreview &preview = LivePreview::Get();
	bool came = false;
	int which = -1, count = 0;
	QObject::connect(&preview, &LivePreview::changed, &app, [&](int shape) { came = true; which = shape; count++; }, Qt::QueuedConnection);

	preview.Push(1, 1000000, y.data(), stride, uv.data(), stride, w, h);
	Check(!WaitFor(came, 150), "nothing is taken while no window asks");
	Check(!preview.Wanted(0) && !preview.Wanted(1), "none is wanted at first");

	preview.Watch(&app, 1, QSize(w, h), QSize(w, h));
	Check(preview.Wanted(1) && !preview.Wanted(0) && preview.Width(1) == w && preview.Height(1) == h, "a window asks for the upright one");
	preview.Push(0, 1000000, y.data(), stride, uv.data(), stride, w, h);
	Check(!WaitFor(came, 150), "the wide one is still not taken");
	Check(preview.Due(1, 1000000), "one is due");
	preview.Push(1, 1000000, y.data(), stride, uv.data(), stride, w, h);
	Check(WaitFor(came, 2000) && which == 1, "the upright one comes");
	const QImage image = preview.Image(1);
	Check(image.size() == QSize(w, h) && Near(image.pixel(8 * 5 + 3, 7), 122, 60, 245), "with its colours, whole");
	Check(!preview.Due(1, 1010000), "the next is not due 10 ms later");
	Check(preview.Due(1, 1034000), "but 34 ms later");

	// Pictures at 60 a second: every other one is taken
	count = 0;
	for(int i = 1; i <= 60; i++)
	{
		came = false;
		preview.Push(1, 2000000 + i * 16667, y.data(), stride, uv.data(), stride, w, h);
		WaitFor(came, 4);
	}
	came = false;
	WaitFor(came, 60);
	Check(count >= 25 && count <= 31, "thirty of sixty");

	preview.Watch(&app, 1, QSize(w, h), QSize(w / 4, h / 4));
	came = false;
	preview.Push(1, 9000000, y.data(), stride, uv.data(), stride, w, h);
	WaitFor(came, 2000);
	Check(preview.Image(1).size() == QSize(w / 2, h / 2), "a small window gets it at half the size");

	preview.Unwatch(&app, 1);
	Check(!preview.Wanted(1) && preview.Image(1).isNull(), "the window closes: no picture is kept or drawn");

	// As StreamView.qml makes them: the wide window is open, then the upright one opens and closes beside it
	{
		LivePreviewView wide;
		static_cast<QQmlParserStatus &>(wide).componentComplete();
		wide.setStreamSize(QSize(w, h));
		Check(preview.Wanted(0) && !preview.Wanted(1), "the wide window asks for the wide one");
		{
			LivePreviewView upright;
			Check(preview.Wanted(0), "another view is made: the wide one goes on");
			upright.setUpright(true);
			Check(preview.Wanted(0) && !preview.Wanted(1), "it turns upright: the wide one goes on");
			upright.setStreamSize(QSize(h, w));
			static_cast<QQmlParserStatus &>(upright).componentComplete();
			Check(preview.Wanted(0) && preview.Wanted(1), "both are asked for");
			came = false;
			preview.Push(0, 20000000, y.data(), stride, uv.data(), stride, w, h);
			Check(WaitFor(came, 2000) && which == 0, "the wide one still comes");
		}
		Check(preview.Wanted(0) && !preview.Wanted(1), "the upright window closes, the wide one goes on");
		{
			LivePreviewView settings;
			settings.setStreamSize(QSize(w, h));
			static_cast<QQmlParserStatus &>(settings).componentComplete();
		}
		Check(preview.Wanted(0), "a second one of the wide picture comes and goes, the first goes on");
	}
	Check(!preview.Wanted(0), "and is over with its own window");

	printf("%d checks, %d failed\n", checks, failed);

	if(argc > 1)
	{
		// How long one takes here: livepreview-test time
		const int W = 1920, H = 1080;
		std::vector<uint8_t> Y(W * H, 100), C(W * H / 2, 130);
		std::vector<uint32_t> O(W * H);
		for(bool half : { false, true })
		{
			QElapsedTimer t;
			t.start();
			for(int i = 0; i < 50; i++)
				LivePreview::ToRgb(Y.data(), W, C.data(), W, W, H, half, O.data(), W);
			printf("1080p %s: %.2f ms\n", half ? "half" : "whole", t.nsecsElapsed() / 50e6);
		}
	}
	return failed ? 1 : 0;
}
