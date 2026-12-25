// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// The players' webcam pictures (gui/include/camdecoder.h): decoded beside the thread that shows them,
// the newest of each player, however fast they come.
// Run: QT_QPA_PLATFORM=offscreen build/gui/camdecoder-test

#include "camdecoder.h"

#include <QBuffer>
#include <QColor>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QThread>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <vector>

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

/** A grey picture: how bright says which one it is. */
static QByteArray Picture(int grey, int w = 640, int h = 360)
{
	QImage image(w, h, QImage::Format_RGB32);
	image.fill(QColor(grey, grey, grey));
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	QImageWriter(&buffer, "jpeg").write(image);
	return bytes;
}

static bool WaitFor(const std::function<bool()> &done, int ms = 10000)
{
	QElapsedTimer timer;
	timer.start();
	while(!done() && timer.elapsed() < ms)
	{
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
		QThread::msleep(1);
	}
	return done();
}

struct Shown
{
	int slot;
	int grey;
};

int main(int argc, char **argv)
{
	QGuiApplication app(argc, argv);
	std::vector<Shown> shown;
	bool own_thread = true;
	auto decoder = std::make_unique<CamDecoder>([&](int slot, const QByteArray &jpeg, const QImage &image) {
		own_thread = own_thread && QThread::currentThread() == app.thread() && !jpeg.isEmpty();
		shown.push_back({ slot, qGray(image.pixel(10, 10)) });
	});
	auto newest = [&](int slot) {
		int grey = -1;
		for(const Shown &s : shown)
			grey = s.slot == slot ? s.grey : grey;
		return grey;
	};
	auto near = [](int a, int b) { return std::abs(a - b) <= 2; };

	std::printf("many while the interface is busy: one that was begun, then the newest, of each player\n");
	// Large ones, so that this thread would notice if it decoded them itself
	std::vector<QByteArray> large;
	for(int i = 0; i < 40; i++)
		large.push_back(Picture(i * 5, 1920, 1080));
	for(const QByteArray &jpeg : large)
	{
		decoder->Push(1, jpeg);
		decoder->Push(2, jpeg);
	}
	CHECK(shown.empty()); // only once this thread comes round to it
	CHECK(WaitFor([&] { return near(newest(1), 39 * 5) && near(newest(2), 39 * 5); }));
	CHECK(shown.size() <= 4);
	CHECK(own_thread);

	std::printf("a picture that cannot be read stops nothing\n");
	shown.clear();
	QByteArray broken = Picture(90);
	broken.truncate(60);
	decoder->Push(1, broken);
	decoder->Push(1, QByteArray("no picture"));
	decoder->Push(1, Picture(120));
	CHECK(WaitFor([&] { return near(newest(1), 120); }));
	CHECK(shown.size() == 1);

	std::printf("a webcam that was switched off shows nothing late, and may come back\n");
	shown.clear();
	decoder->Push(1, large[10]);
	decoder->Push(1, large[11]);
	decoder->Push(2, large[12]);
	decoder->Forget(1);
	CHECK(WaitFor([&] { return newest(2) >= 0; }));
	QThread::msleep(200);
	QCoreApplication::processEvents();
	CHECK(newest(1) == -1);
	decoder->Push(1, Picture(200));
	CHECK(WaitFor([&] { return near(newest(1), 200); }));

	std::printf("the end of a session in the middle of it\n");
	shown.clear();
	decoder->Push(1, large[20]);
	decoder->Push(2, large[21]);
	decoder.reset();
	QCoreApplication::processEvents();
	CHECK(shown.empty());

	std::printf("%s\n", failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
