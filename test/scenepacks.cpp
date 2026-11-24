// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Look packs for the stream scenes (gui/src/scenepacks.cpp): what a .psrptpack may hold and
// what is refused, installing, listing with the app's own colours where a pack sets none,
// replacing and removing, and that nothing in a pack becomes a path of its own.
//
//   build/gui/scenepacks-test

#include "scenepacks.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cstdio>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good, const QString &detail = QString())
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
	if(!detail.isEmpty())
		std::printf("  got: %s\n", qPrintable(detail));
}

static QByteArray Picture(int w, int h, const char *format)
{
	QImage image(w, h, QImage::Format_RGB32);
	image.fill(QColor(20, 10, 40));
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, format);
	return bytes;
}

static QJsonObject Base()
{
	QJsonObject o;
	o["psrptpack"] = 1;
	o["id"] = "neon-night";
	o["name"] = "Neon Night";
	o["author"] = "PSRemotePlayTogether";
	o["version"] = "1.0";
	o["description"] = "Synthwave.";
	QJsonObject colors;
	colors["ground"] = "#05010F";
	colors["accent"] = "#ff2bd6";
	colors["future"] = "#123456"; // a role of a later version: left out
	o["colors"] = colors;
	QJsonObject files;
	files["background.jpg"] = QString::fromLatin1(Picture(1920, 1080, "JPG").toBase64());
	files["music-brb.ogg"] = QString::fromLatin1(QByteArray("OggS fake but fine").toBase64());
	o["files"] = files;
	return o;
}

static QString Read(const QJsonObject &o, scenepacks::Pack *out = nullptr)
{
	scenepacks::Pack p;
	QString error;
	if(!scenepacks::Read(QJsonDocument(o).toJson(), p, &error))
		return error.isEmpty() ? QStringLiteral("refused without a reason") : error;
	if(out)
		*out = p;
	return QString();
}

int main(int argc, char **argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QGuiApplication app(argc, argv);

	// ---- reading
	scenepacks::Pack pack;
	Check("a good pack is read", Read(Base(), &pack).isEmpty(), Read(Base()));
	Check("... with its id, name and the files it has", pack.id == "neon-night" && pack.name == "Neon Night" && pack.files.size() == 2);
	Check("... colours in lower case, later roles left out", pack.colors.value("ground").toString() == "#05010f"
		&& pack.colors.size() == 2 && !pack.colors.contains("future"));

	auto with = [](const char *key, const QJsonValue &value) {
		QJsonObject o = Base();
		o[key] = value;
		return o;
	};
	Check("not JSON", !scenepacks::Read("hello", pack, nullptr));
	Check("not a pack", !Read(with("psrptpack", QJsonValue())).isEmpty());
	{
		QJsonObject o = Base();
		o.remove("psrptpack");
		Check("no format number", !Read(o).isEmpty());
	}
	Check("a newer format", Read(with("psrptpack", 2)).contains("newer"), Read(with("psrptpack", 2)));
	for(const char *bad : { "../evil", "Neon", "a", "-neon", "neon-", "ne--on", "neon/night", "neon.night", "" })
		Check("not an id", !Read(with("id", bad)).isEmpty(), QString::fromLatin1(bad));
	Check("no name", !Read(with("name", "")).isEmpty());
	Check("a name too long", !Read(with("name", QString(41, 'x'))).isEmpty());
	{
		QJsonObject o = Base();
		QJsonObject colors;
		colors["accent"] = "red";
		o["colors"] = colors;
		Check("a colour that is not #rrggbb", !Read(o).isEmpty());
		colors["accent"] = "#12345";
		o["colors"] = colors;
		Check("... or too short", !Read(o).isEmpty());
	}
	auto with_file = [](const QString &name, const QJsonValue &data) {
		QJsonObject o = Base();
		QJsonObject files = o["files"].toObject();
		files[name] = data;
		o["files"] = files;
		return o;
	};
	for(const char *bad : { "../../evil.sh", "background.gif", "pack.json", "music-lobby.ogg", "music-starting.wav", "Background.jpg", "x/background.jpg" })
		Check("a file a pack may not have", !Read(with_file(bad, "AAAA")).isEmpty(), QString::fromLatin1(bad));
	Check("damaged base64", !Read(with_file("music-starting.ogg", "@@@notbase64")).isEmpty());
	Check("an empty file", !Read(with_file("music-starting.ogg", "")).isEmpty());
	Check("a picture that is none", !Read(with_file("preview.png", QString::fromLatin1(QByteArray("not a png").toBase64()))).isEmpty());
	Check("a picture too small", !Read(with_file("preview.jpg", QString::fromLatin1(Picture(100, 50, "JPG").toBase64()))).isEmpty());
	Check("two backgrounds", !Read(with_file("background.png", QString::fromLatin1(Picture(1920, 1080, "PNG").toBase64()))).isEmpty());
	Check("two tracks for one scene", !Read(with_file("music-brb.flac", QString::fromLatin1(QByteArray("fLaC").toBase64()))).isEmpty());
	Check("a track too large", !Read(with_file("music-ending.ogg",
		QString::fromLatin1(QByteArray(static_cast<int>(scenepacks::kMaxMusic) + 1, 'x').toBase64()))).isEmpty());
	Check("a file too large to be a pack", !scenepacks::Read(QByteArray(static_cast<int>(scenepacks::kMaxPackFile) + 1, ' '), pack, nullptr));
	Check("every role has the app's own colour", scenepacks::DefaultColors().size() == scenepacks::Roles().size()
		&& scenepacks::DefaultColors().value("ground").toString() == "#0c0a1d");

	// ---- installing
	QTemporaryDir dir;
	const QString folder = dir.path() + "/packs";
	QString error;
	Read(Base(), &pack);
	Check("installs", scenepacks::Install(folder, pack, &error), error);
	const QStringList written = QDir(folder + "/neon-night").entryList(QDir::Files, QDir::Name);
	Check("... its fixed names only", written == QStringList({ "background.jpg", "music-brb.ogg", "pack.json" }), written.join(","));
	QVariantList installed = scenepacks::Installed(folder);
	Check("is listed", installed.size() == 1);
	QVariantMap look = scenepacks::Look(folder, "neon-night");
	Check("its colours over the app's own", look.value("colors").toMap().value("accent").toString() == "#ff2bd6"
		&& look.value("colors").toMap().value("ink").toString() == "#f3f1ff"
		&& look.value("colors").toMap().size() == scenepacks::Roles().size());
	Check("its background and music", look.value("background").toString().endsWith("/neon-night/background.jpg")
		&& look.value("music").toMap().value("brb").toString().endsWith("/music-brb.ogg") && !look.value("music").toMap().contains("starting"));
	Check("the background is the preview when there is none", look.value("preview").toString() == look.value("background").toString()
		&& look.value("previewUrl").toString().startsWith("file:"));
	Check("the app's own look is not a pack", scenepacks::Look(folder, "").isEmpty());
	Check("no look by a path", scenepacks::Look(folder, "../packs/neon-night").isEmpty() && scenepacks::Look(folder, "neon-night/.").isEmpty());

	// A newer version replaces the old one whole: what it no longer has goes
	QJsonObject newer = Base();
	newer["version"] = "1.1";
	QJsonObject files;
	files["preview.png"] = QString::fromLatin1(Picture(640, 360, "PNG").toBase64());
	newer["files"] = files;
	Read(newer, &pack);
	Check("a newer version installs", scenepacks::Install(folder, pack, &error), error);
	look = scenepacks::Look(folder, "neon-night");
	Check("... in place of the old one", look.value("version").toString() == "1.1" && look.value("background").toString().isEmpty()
		&& look.value("preview").toString().endsWith("preview.png") && scenepacks::Installed(folder).size() == 1);

	// A second one, listed by name
	QJsonObject other = Base();
	other["id"] = "arctic";
	other["name"] = "Arctic";
	Read(other, &pack);
	scenepacks::Install(folder, pack, &error);
	installed = scenepacks::Installed(folder);
	Check("sorted by name", installed.size() == 2 && installed[0].toMap().value("id") == "arctic");

	// A folder that is not a pack, or a pack.json that names another id, is not listed
	QDir().mkpath(folder + "/stray");
	QDir().mkpath(folder + "/fake");
	QFile fake(folder + "/fake/pack.json");
	fake.open(QIODevice::WriteOnly);
	fake.write("{\"id\":\"arctic\",\"name\":\"Fake\"}");
	fake.close();
	Check("strays are not listed", scenepacks::Installed(folder).size() == 2);

	// Removing
	Check("removes", scenepacks::Remove(folder, "arctic") && scenepacks::Installed(folder).size() == 1);
	Check("removes nothing by a path", !scenepacks::Remove(folder, "..") && !scenepacks::Remove(folder, "../packs")
		&& QDir(folder).exists());

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed == 0 ? 0 : 1;
}
