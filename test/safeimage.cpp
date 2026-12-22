// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Pictures from other people (gui/include/safeimage.h) and what the app makes of them: only JPEG,
// PNG and WebP, by their bytes, and none of an absurd size. Also the picture of a link preview
// (coplaylinkpreview.h).
// Run: QT_QPA_PLATFORM=offscreen build/gui/safeimage-test

#include "safeimage.h"
#include "coplaylinkpreview.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QPainter>

#include <cstdio>

static int failures = 0;

#define CHECK(x) do { if(!(x)) { std::printf("    FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

static QImage Drawn(int w, int h)
{
	QImage image(w, h, QImage::Format_RGB32);
	image.fill(QColor(140, 82, 255));
	QPainter(&image).fillRect(0, 0, w / 2, h, Qt::red);
	return image;
}

static QByteArray File(const QImage &image, const char *format, bool progressive = false)
{
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	QImageWriter writer(&buffer, format);
	writer.setProgressiveScanWrite(progressive);
	writer.write(image);
	return bytes;
}

int main(int argc, char **argv)
{
	QGuiApplication app(argc, argv);

	std::printf("the three formats, each by its bytes\n");
	const QImage image = Drawn(300, 200);
	const QByteArray jpeg = File(image, "jpeg"), png = File(image, "png"), webp = File(image, "webp");
	for(const QByteArray &file : { jpeg, File(image, "jpeg", true), png })
	{
		const QImage read = safeimage::Read(file);
		CHECK(read.size() == QSize(300, 200));
		CHECK(QColor(read.pixel(20, 100)).red() > 240 && QColor(read.pixel(280, 100)).blue() > 240);
	}
	CHECK(safeimage::Url(jpeg) == QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpeg.toBase64()));
	CHECK(safeimage::Url(png).startsWith(QStringLiteral("data:image/png;base64,")));
	if(QImageWriter::supportedImageFormats().contains("webp"))
	{
		CHECK(safeimage::Read(webp).size() == QSize(300, 200));
		CHECK(safeimage::Url(webp).startsWith(QStringLiteral("data:image/webp;base64,")));
	}
	else
		std::printf("    this Qt has no WebP: skipped\n");

	std::printf("no larger than it is shown\n");
	CHECK(safeimage::Read(jpeg, QSize(150, 150)).size() == QSize(150, 100));
	CHECK(safeimage::Read(png, QSize(640, 640)).size() == QSize(300, 200));
	CHECK(safeimage::Read(File(Drawn(1000, 2), "png"), QSize(64, 64)).size() == QSize(64, 1));

	std::printf("no other format\n");
	const QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'><rect width='64' height='64' fill='red'/></svg>";
	if(QImage::fromData(svg).isNull())
		std::printf("    this Qt has no SVG: nothing to leave out\n");
	CHECK(safeimage::Read(svg).isNull() && safeimage::Url(svg).isEmpty());
	CHECK(safeimage::Read("<?xml version='1.0'?>" + svg).isNull());
	CHECK(safeimage::Read(File(image, "bmp")).isNull() && safeimage::Url(File(image, "bmp")).isEmpty());
	CHECK(safeimage::Read(QByteArray("GIF89a\x40\x00\x40\x00\x00\x00\x00 and so on, longer than a head", 45)).isNull());
	CHECK(safeimage::Read(QByteArray()).isNull() && safeimage::Url(QByteArray()).isEmpty());
	// The start of a picture, and a drawing behind it
	CHECK(safeimage::Read(jpeg.left(4) + svg).isNull() && safeimage::Read(png.left(8) + svg).isNull());

	std::printf("too large a picture\n");
	QImage flat(9000, 9000, QImage::Format_Mono);
	flat.fill(0);
	const QByteArray huge = File(flat, "png");
	CHECK(huge.size() < 48 * 1024);
	CHECK(safeimage::Read(huge).isNull() && safeimage::Url(huge).isEmpty() && safeimage::Read(huge, QSize(64, 64)).isNull());
	CHECK(safeimage::Read(File(Drawn(1500, 900), "jpeg")).isNull());
	CHECK(safeimage::Read(File(Drawn(1500, 900), "jpeg"), QSize(), coplay::kMaxCamSide).size() == QSize(1500, 900));

	std::printf("cut off: nothing, or what there is of it\n");
	for(qsizetype n = 0; n < jpeg.size(); n += 7)
		(void)safeimage::Read(jpeg.left(n));
	for(qsizetype n = 0; n < png.size(); n += 7)
		(void)safeimage::Read(png.left(n));

	std::printf("the picture of a link preview\n");
	const QByteArray thumb = CoPlayLinkPreview::Thumbnail(File(Drawn(1200, 630), "png"));
	CHECK(safeimage::Read(thumb).size() == QSize(400, 210));
	CHECK(CoPlayLinkPreview::Thumbnail(svg).isEmpty());
	CHECK(CoPlayLinkPreview::Thumbnail(huge).isEmpty());

	std::printf("%s\n", failures ? "FAILED" : "all passed");
	return failures ? 1 : 0;
}
