// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app's nameplate pictures (gui/src/liveplateart.cpp, docs/controller-skins.md "Nameplates"): a file
// the project signed gives its pictures, decoded from WebP with FFmpeg as the browsers decode them (with
// their alpha); one signed by anybody else, an emote pack's or a skin's, or one with numbers that make no
// sense gives nothing. A made-up 8 x 8 picture (left half red, right half clear) and a throwaway content
// key, as coplay's own tests sign.

#include "liveplateart.h"

#include <coplay/emotepack.h>
#include <coplay/nameplateart.h>
#include <coplay/skin.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <QColor>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace supporter {
// No looks server in the test: nothing is fetched here
QString LooksUrl() { return QStringLiteral("http://127.0.0.1:9/none"); }
}

static int failed = 0;
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); failed++; } } while(0)

// 8 x 8, lossy with alpha (cwebp -q 90 -alpha_q 100): the left four columns (200, 40, 40), the right four clear
static const unsigned char kWebp[] = {
	0x52,0x49,0x46,0x46,0x68,0x00,0x00,0x00,0x57,0x45,0x42,0x50,0x56,0x50,0x38,0x58,0x0a,0x00,0x00,0x00,0x10,0x00,0x00,0x00,0x07,0x00,0x00,0x07,0x00,0x00,
	0x41,0x4c,0x50,0x48,0x0b,0x00,0x00,0x00,0x01,0x0f,0x30,0xff,0x11,0x11,0xa2,0x0f,0x11,0xfd,0x0f,0x00,0x56,0x50,0x38,0x20,0x36,0x00,0x00,0x00,0x10,0x02,
	0x00,0x9d,0x01,0x2a,0x08,0x00,0x08,0x00,0x00,0xc0,0x12,0x25,0xa8,0x02,0x74,0x72,0x00,0xab,0xff,0xdc,0x00,0x05,0xc0,0x00,0xfe,0xf7,0xc4,0x5f,0xfe,0xdb,
	0x3b,0xad,0xfb,0x6f,0xc2,0x4f,0xff,0xf7,0x10,0xfe,0x48,0x27,0x69,0x9f,0xff,0xb1,0x0f,0xe4,0x82,0x75,0xe0,0x00,
};

static QJsonObject Sheet(int r, bool still)
{
	const QString webp = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(kWebp), int(sizeof(kWebp))).toBase64());
	if(still)
		return QJsonObject{ { "webp", webp }, { "r", r } };
	return QJsonObject{ { "webp", webp }, { "r", r }, { "cell", 4 }, { "cols", 2 }, { "frames", 4 }, { "fps", 15 }, { "loop", 6 } };
}

static QByteArray File(const coplay::SkinPrivateKey &priv, QJsonObject json, const char *kind = "PSPL")
{
	const QByteArray body = qCompress(QJsonDocument(json).toJson(QJsonDocument::Compact));
	const std::vector<uint8_t> b(body.begin(), body.end());
	std::vector<uint8_t> file = std::strcmp(kind, "PSPL") == 0 ? coplay::SignPlateArtFile(priv, b)
		: std::strcmp(kind, "PSEM") == 0 ? coplay::SignEmotePackFile(priv, b) : coplay::SignSkinFile(priv, b);
	return QByteArray(reinterpret_cast<const char *>(file.data()), int(file.size()));
}

int main(int argc, char **argv)
{
	QStandardPaths::setTestModeEnabled(true);
	QCoreApplication app(argc, argv);
	coplay::SkinPrivateKey priv, other_priv;
	coplay::SkinPublicKey pub, other_pub;
	CHECK(coplay::GenerateSupporterKeyPair(priv, pub) && coplay::GenerateSupporterKeyPair(other_priv, other_pub));
	const QString key = QString::fromStdString(coplay::SupporterPublicKeyToText(pub));

	// The picture, through FFmpeg: its size, its colour where it is, clear where it is not
	const QImage image = LivePlateArt::DecodeWebp(QByteArray(reinterpret_cast<const char *>(kWebp), int(sizeof(kWebp))));
	CHECK(image.width() == 8 && image.height() == 8);
	if(!image.isNull())
	{
		const QColor left = QColor::fromRgba(image.convertToFormat(QImage::Format_ARGB32).pixel(1, 4));
		const QColor right = QColor::fromRgba(image.convertToFormat(QImage::Format_ARGB32).pixel(6, 4));
		CHECK(left.alpha() == 255 && std::abs(left.red() - 200) < 16 && std::abs(left.green() - 40) < 16 && std::abs(left.blue() - 40) < 16);
		CHECK(right.alpha() == 0);
	}
	CHECK(LivePlateArt::DecodeWebp(QByteArray("RIFF\x10\0\0\0WEBPnot a picture at all", 32)).isNull());
	CHECK(LivePlateArt::DecodeWebp(QByteArray()).isNull());

	const QJsonObject base{ { "format", 1 }, { "id", "test-plate" }, { "version", 2 }, { "part", "base" }, { "licence", "test" },
		{ "still", Sheet(160, true) }, { "sheet", Sheet(36, false) } };
	const QJsonObject large{ { "format", 1 }, { "id", "test-plate" }, { "version", 2 }, { "part", "large" }, { "licence", "test" },
		{ "sheet", Sheet(80, false) } };
	QString why;
	CHECK(LivePlateArt::ReadFile(File(priv, base), key, &why).value(QStringLiteral("part")).toString() == QStringLiteral("base"));
	CHECK(LivePlateArt::ReadFile(File(priv, large), key, &why).value(QStringLiteral("part")).toString() == QStringLiteral("large"));
	// Nothing else: another key, another kind of file, numbers that make no sense
	CHECK(LivePlateArt::ReadFile(File(other_priv, base), key, &why).isEmpty() && why.contains(QStringLiteral("not made by the project")));
	CHECK(LivePlateArt::ReadFile(File(priv, base, "PSEM"), key, &why).isEmpty());
	CHECK(LivePlateArt::ReadFile(File(priv, base, "PSKN"), key, &why).isEmpty());
	QJsonObject bad = base;
	bad.insert(QStringLiteral("part"), QStringLiteral("medium"));
	CHECK(LivePlateArt::ReadFile(File(priv, bad), key, &why).isEmpty());
	bad = base;
	bad.remove(QStringLiteral("still"));
	CHECK(LivePlateArt::ReadFile(File(priv, bad), key, &why).isEmpty());
	bad = base;
	QJsonObject s = Sheet(36, false);
	s.insert(QStringLiteral("fps"), 0);
	bad.insert(QStringLiteral("sheet"), s);
	CHECK(LivePlateArt::ReadFile(File(priv, bad), key, &why).isEmpty());
	bad = base;
	bad.insert(QStringLiteral("id"), QStringLiteral("Bad Id"));
	CHECK(LivePlateArt::ReadFile(File(priv, bad), key, &why).isEmpty());

	// What QML is given: nothing for a plate without pictures; asking for one with them fetches (no
	// server here: nothing comes, and nothing breaks)
	LivePlateArt art(nullptr, key);
	CHECK(art.art(QStringLiteral("test-plate"), 0, false).isEmpty());
	CHECK(art.art(QStringLiteral("Bad Id"), 1, false).isEmpty());
	CHECK(art.art(QStringLiteral("test-plate"), 2, true).isEmpty());

	std::printf("plateart: %s\n", failed ? "FAILED" : "all passed");
	return failed ? 1 : 0;
}
