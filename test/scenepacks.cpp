// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Look packs for the stream scenes (gui/src/scenepacks.cpp): what a .psrptpack may hold and
// what is refused, installing, listing with the app's own colours where a pack sets none,
// replacing and removing, and that nothing in a pack becomes a path of its own. Alerts in a
// look: their sounds and their `alerts` object, what falls back, and that older packs still read.
// Looks of a membership: usable only with a valid supporter key, unless bought (FromMembership()).
//
//   build/gui/scenepacks-test

#include "scenepacks.h"

#include <coplay/supporter.h>

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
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

/** A picture of noise: it does not pack small. */
static QByteArray Noise(int w, int h, const char *format)
{
	QImage image(w, h, QImage::Format_RGB32);
	quint32 x = 12345;
	for(int y = 0; y < h; y++)
	{
		for(int i = 0; i < w; i++)
		{
			x = x * 1664525u + 1013904223u;
			image.setPixel(i, y, x >> 8);
		}
	}
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, format);
	return bytes;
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

	// ---- alerts in a look
	auto b64 = [](const QByteArray &bytes) { return QString::fromLatin1(bytes.toBase64()); };
	{
		QJsonObject o = Base();
		o["id"] = "sakura";
		QJsonObject alerts;
		alerts["entrance"] = "pop";
		alerts["particles"] = "petals";
		alerts["particleColors"] = QJsonArray { "#FFC8DD", "#cdb4ff" };
		alerts["glow"] = 0.4;
		alerts["speed"] = 0.9;
		alerts["shake"] = true;
		QJsonObject kinds;
		kinds["follow"] = QJsonArray { "#ffc8dd", "#cdb4ff", "#fff0f6" };
		kinds["raid"] = QJsonArray { "#b8f2d0", "#CDB4FF", "#effff6" };
		alerts["kinds"] = kinds;
		o["alerts"] = alerts;
		QJsonObject files = o["files"].toObject();
		files["alert-follow.ogg"] = b64("OggS a follow");
		files["alert-raid.flac"] = b64("fLaC a raid");
		files["alert-chat.mp3"] = b64("ID3 a chat");
		files["alert-bits.mp3"] = b64(QByteArray("\xff\xfb\x90\x00 frames", 12));
		o["files"] = files;
		Check("a pack with alerts is read", Read(o, &pack).isEmpty(), Read(o));
		Check("... its alerts as given", pack.alerts.value("entrance") == "pop" && pack.alerts.value("particles") == "petals"
			&& pack.alerts.value("particleColors").toList() == QVariantList({ "#ffc8dd", "#cdb4ff" })
			&& qAbs(pack.alerts.value("glow").toDouble() - 0.4) < 1e-9 && qAbs(pack.alerts.value("speed").toDouble() - 0.9) < 1e-9
			&& pack.alerts.value("shake").toBool(), QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(pack.alerts)).toJson(QJsonDocument::Compact)));
		Check("... its kinds' colours in lower case", pack.alerts.value("kinds").toMap().value("raid").toList()
			== QVariantList({ "#b8f2d0", "#cdb4ff", "#effff6" }) && pack.alerts.value("kinds").toMap().size() == 2);
		Check("... and its sounds", pack.files.contains("alert-follow.ogg") && pack.files.contains("alert-chat.mp3") && pack.files.size() == 6);
		Check("installs with its alerts", scenepacks::Install(folder, pack, &error), error);
		const QStringList names = QDir(folder + "/sakura").entryList(QDir::Files, QDir::Name);
		Check("... its sounds under their fixed names", names == QStringList({ "alert-bits.mp3", "alert-chat.mp3", "alert-follow.ogg",
			"alert-raid.flac", "background.jpg", "music-brb.ogg", "pack.json" }), names.join(","));
		look = scenepacks::Look(folder, "sakura");
		const QVariantMap style = look.value("alerts").toMap();
		Check("the look has its alerts", style.value("entrance") == "pop" && style.value("particles") == "petals" && style.value("shake").toBool()
			&& style.value("kinds").toMap().value("follow").toList().value(2) == "#fff0f6",
			QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(style)).toJson(QJsonDocument::Compact)));
		const QVariantMap sounds = look.value("alertSounds").toMap();
		Check("... and its sounds by the app's names", sounds.size() == 4 && sounds.value("follow").toString().endsWith("/sakura/alert-follow.ogg")
			&& sounds.value("chat").toString().endsWith("/sakura/alert-chat.mp3") && !sounds.contains("subscribe"));
	}
	{
		// Values this app does not know fall back to its own, and are never a reason to refuse
		QJsonObject o = Base();
		QJsonObject alerts;
		alerts["entrance"] = "moonwalk";
		alerts["particles"] = 5;
		alerts["particleColors"] = QJsonArray { "red", "#ABCDEF", "#12345", "#123456", "#111111", "#222222", "#333333" };
		alerts["glow"] = 7;
		alerts["speed"] = "fast";
		alerts["shake"] = "yes";
		alerts["sparkle"] = "a key of a later app";
		QJsonObject kinds;
		kinds["follow"] = QJsonArray { "#ffc8dd", "#cdb4ff", "#fff0f6" };
		kinds["raid"] = QJsonArray { "#b8f2d0", "green", "#effff6" };
		kinds["sub"] = QJsonArray { "#b8f2d0", "#cdb4ff" };
		kinds["dance"] = QJsonArray { "#b8f2d0", "#cdb4ff", "#effff6" };
		kinds["gift"] = "#ffffff";
		alerts["kinds"] = kinds;
		o["alerts"] = alerts;
		Check("bad alert values do not refuse a pack", Read(o, &pack).isEmpty(), Read(o));
		Check("... an entrance and particles not known are the app's own", pack.alerts.value("entrance") == "slide"
			&& pack.alerts.value("particles") == "sparkles");
		Check("... colours that are no colours are left out, at most four", pack.alerts.value("particleColors").toList()
			== QVariantList({ "#abcdef", "#123456", "#111111", "#222222" }));
		Check("... numbers are kept within their range", qAbs(pack.alerts.value("glow").toDouble() - 1.0) < 1e-9
			&& qAbs(pack.alerts.value("speed").toDouble() - 1.0) < 1e-9 && !pack.alerts.value("shake").toBool());
		Check("... and kinds with a bad colour, too few or not known keep the app's own",
			pack.alerts.value("kinds").toMap().keys() == QStringList({ "follow" }));
		alerts = QJsonObject();
		alerts["speed"] = 0.1;
		alerts["glow"] = -1;
		o["alerts"] = alerts;
		Read(o, &pack);
		Check("... too slow is the slowest, no glow is none", qAbs(pack.alerts.value("speed").toDouble() - 0.6) < 1e-9
			&& qAbs(pack.alerts.value("glow").toDouble()) < 1e-9);
		alerts["speed"] = 9;
		o["alerts"] = alerts;
		Read(o, &pack);
		Check("... too quick is the quickest", qAbs(pack.alerts.value("speed").toDouble() - 1.6) < 1e-9);
		o["alerts"] = "pop";
		Check("an `alerts` that is not an object is left out", Read(o, &pack).isEmpty() && pack.alerts.isEmpty());
	}
	// Alert sounds: only the app's sounds, the three formats, one each, small and really sounds
	for(const char *bad : { "alert-dance.ogg", "alert-follow.wav", "alert-.ogg", "alerts-follow.ogg", "alert-follow.ogg.mp3", "Alert-follow.ogg" })
		Check("an alert sound a pack may not have", !Read(with_file(bad, b64("OggS"))).isEmpty(), QString::fromLatin1(bad));
	Check("an alert sound too large", Read(with_file("alert-raid.ogg", b64("OggS" + QByteArray(static_cast<int>(scenepacks::kMaxAlertSound), 'x'))))
		.contains("too large"), Read(with_file("alert-raid.ogg", b64("OggS" + QByteArray(static_cast<int>(scenepacks::kMaxAlertSound), 'x')))));
	Check("... while one just small enough is taken", Read(with_file("alert-raid.ogg",
		b64("OggS" + QByteArray(static_cast<int>(scenepacks::kMaxAlertSound) - 4, 'x')))).isEmpty());
	Check("an alert sound that is not what its name says", !Read(with_file("alert-follow.flac", b64("OggS but called flac"))).isEmpty()
		&& !Read(with_file("alert-follow.ogg", b64("RIFF a wav"))).isEmpty() && !Read(with_file("alert-follow.mp3", b64("just text"))).isEmpty());
	{
		QJsonObject o = with_file("alert-follow.ogg", b64("OggS"));
		QJsonObject files = o["files"].toObject();
		files["alert-follow.mp3"] = b64("ID3");
		o["files"] = files;
		Check("two sounds for one alert", !Read(o).isEmpty());
	}

	// A pack from before alerts in a look reads, installs and lists as it did, the app's own alerts
	{
		QJsonObject old = Base();
		old["id"] = "old-look";
		Read(old, &pack);
		Check("an older pack still reads, without alerts", pack.alerts.isEmpty() && pack.files.size() == 2);
		Check("... and installs", scenepacks::Install(folder, pack, &error), error);
		QFile meta(folder + "/old-look/pack.json");
		Check("... with nothing about alerts in its pack.json", meta.open(QIODevice::ReadOnly)
			&& !QJsonDocument::fromJson(meta.readAll()).object().contains("alerts"));
		look = scenepacks::Look(folder, "old-look");
		const QVariantMap style = look.value("alerts").toMap();
		Check("... its alerts are the app's own", style.value("entrance") == "slide" && style.value("particles") == "sparkles"
			&& style.value("particleColors").toList().isEmpty() && qAbs(style.value("glow").toDouble() - 0.5) < 1e-9
			&& qAbs(style.value("speed").toDouble() - 1.0) < 1e-9 && !style.value("shake").toBool() && style.value("kinds").toMap().isEmpty());
		Check("... with no sounds of its own", look.value("alertSounds").toMap().isEmpty());
	}
	// Who a pack was handed to, and its terms: kept with the installed look, never a reason to refuse it
	{
		QJsonObject o = Base();
		o["id"] = "licensed";
		o["licensee"] = "0123456789abcdef";
		o["licence"] = QStringLiteral("For the supporter it was fetched for.\nNot to be passed on.\x07");
		Check("a pack with a licensee and a licence is read", Read(o, &pack).isEmpty(), Read(o));
		Check("... with both", pack.licensee == "0123456789abcdef" && pack.licence == "For the supporter it was fetched for.\nNot to be passed on.",
			pack.licensee + " / " + pack.licence);
		Check("... and installs", scenepacks::Install(folder, pack, &error), error);
		QFile meta(folder + "/licensed/pack.json");
		const QJsonObject kept = meta.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(meta.readAll()).object() : QJsonObject();
		Check("... keeping both with the look", kept.value("licensee").toString() == "0123456789abcdef"
			&& kept.value("licence").toString().startsWith("For the supporter"));
		Check("... the look gives its licence", scenepacks::Look(folder, "licensed").value("licence").toString().endsWith("passed on."));
		for(const char *bad : { "0123456789ABCDEF", "0123456789abcde", "0123456789abcdef0", "0123456789abcdeg", "../../etc/passwd" })
		{
			o["licensee"] = bad;
			Check("a malformed licensee is dropped", Read(o, &pack).isEmpty() && pack.licensee.isEmpty(), QString::fromLatin1(bad));
		}
		// A code from an order: "o-" and 16 hex digits of a hash of the order
		o["licensee"] = "o-0123456789abcdef";
		Check("an order's licensee is kept", Read(o, &pack).isEmpty() && pack.licensee == "o-0123456789abcdef", pack.licensee);
		for(const char *bad : { "o-0123456789abcde", "o-0123456789ABCDEF", "O-0123456789abcdef", "x-0123456789abcdef", "o-", "oo-0123456789abcdef" })
		{
			o["licensee"] = bad;
			Check("... a malformed one is dropped", Read(o, &pack).isEmpty() && pack.licensee.isEmpty(), QString::fromLatin1(bad));
		}
		o["licensee"] = 1234;
		o["licence"] = QString(800, 'x');
		Check("... a licensee that is no text too, and a licence is cut at its length", Read(o, &pack).isEmpty() && pack.licensee.isEmpty()
			&& pack.licence.size() == scenepacks::kMaxLicence);
		Check("... and with neither nothing is written about them", scenepacks::Install(folder, pack, &error));
		o.remove("licensee");
		o.remove("licence");
		o["somethingLater"] = "a field of a later app";
		Check("a pack without them, and with a field not known, reads as before", Read(o, &pack).isEmpty() && pack.licensee.isEmpty()
			&& pack.licence.isEmpty());
		Check("... and installs without them", scenepacks::Install(folder, pack, &error), error);
		QFile plain(folder + "/licensed/pack.json");
		const QJsonObject none = plain.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(plain.readAll()).object() : QJsonObject();
		Check("... nothing about them in its pack.json", !none.contains("licensee") && !none.contains("licence") && !none.contains("somethingLater")
			&& scenepacks::Look(folder, "licensed").value("licence").toString().isEmpty());
	}
	{
		// As the project's looks server hands it out: the licensee as the very first field
		QByteArray stamped = QJsonDocument(Base()).toJson(QJsonDocument::Compact);
		stamped = "{\"licensee\":\"a1a1a1a1a1a1a1a1\"," + stamped.mid(1);
		scenepacks::Pack served;
		Check("a pack as the looks server stamps it is read", scenepacks::Read(stamped, served, &error) && served.licensee == "a1a1a1a1a1a1a1a1", error);
	}

	Check("an alert sound for each of the app's", scenepacks::AlertSounds().size() == 15 && scenepacks::AlertEntrances().size() == 15
		&& scenepacks::AlertParticles().size() == 16 && scenepacks::AlertKinds().size() == 14);

	// ---- the alerts' skin
	{
		auto b64s = [](const QByteArray &bytes) { return QString::fromLatin1(bytes.toBase64()); };
		const QByteArray ttf = QByteArray("\x00\x01\x00\x00", 4) + QByteArray(64, 'f');
		QJsonObject o = Base();
		o["id"] = "brass";
		QJsonObject alerts;
		QJsonObject skin;
		skin["layout"] = "plaque";
		skin["frame"] = QJsonObject { { "slice", QJsonArray { 40, 44, 40, 44 } }, { "pad", QJsonArray { 30, 40, 30, 40 } }, { "scale", 0.5 }, { "edges", "round" } };
		skin["texture"] = QJsonObject { { "opacity", 0.4 }, { "scale", 0.25 } };
		skin["label"] = QJsonObject { { "case", "upper" }, { "tracking", 3 }, { "weight", 700 }, { "color", "accent" },
			{ "shadow", QJsonObject { { "color", "#000000" }, { "alpha", 0.5 }, { "blur", 4 } } } };
		skin["name"] = QJsonObject { { "gradient", QJsonArray { "#ffffff", "highlight" } }, { "size", 1.2 } };
		skin["icon"] = QJsonObject { { "motion", "spin" }, { "period", 6 } };
		skin["bar"] = QJsonObject { { "style", "segments" } };
		skin["decor"] = QJsonArray { QJsonObject { { "file", "skin-decor-1" }, { "anchor", "top-left" }, { "x", -40 }, { "w", 140 }, { "motion", "spin" },
			{ "reverse", true } },
			QJsonObject { { "file", "skin-decor-2" }, { "anchor", "bottom" } } };
		skin["titles"] = QJsonObject { { "follow", "A new cog in the machine" }, { "raid", "Raid!" } };
		skin["backdrop"] = QJsonObject { { "type", "rays" }, { "color", "highlight" }, { "strength", 0.5 }, { "kinds", QJsonArray { "raid" } } };
		skin["big"] = QJsonObject { { "kinds", QJsonArray { "raid", "hype" } }, { "scale", 1.2 } };
		skin["margin"] = QJsonObject { { "top", 120 } };
		skin["screen"] = QJsonObject { { "scanlines", true } };
		alerts["skin"] = skin;
		alerts["entrance"] = "stamp";
		o["alerts"] = alerts;
		QJsonObject files = o["files"].toObject();
		files["skin-frame.png"] = b64s(Picture(256, 192, "PNG"));
		files["skin-medal.png"] = b64s(Picture(600, 600, "PNG"));
		files["skin-texture.jpg"] = b64s(Picture(64, 32, "JPG"));
		files["skin-icon-follow.png"] = b64s(Picture(128, 128, "PNG"));
		files["skin-icon-raid.png"] = b64s(Picture(128, 128, "PNG"));
		files["skin-decor-1.png"] = b64s(Picture(200, 100, "PNG"));
		files["skin-font.ttf"] = b64s(ttf);
		files["skin-font-licence.txt"] = b64s(QStringLiteral("SIL Open Font License 1.1 – Grüße").toUtf8());
		o["files"] = files;
		Check("a pack with a skin is read", Read(o, &pack).isEmpty(), Read(o));
		const QVariantMap sk = pack.alerts.value("skin").toMap();
		Check("... its skin as given", sk.value("given").toBool() && sk.value("layout") == "plaque" && pack.alerts.value("entrance") == "stamp"
			&& sk.value("frame").toMap().value("slice").toList() == QVariantList({ 40, 44, 40, 44 }) && sk.value("frame").toMap().value("edges") == "round"
			&& qAbs(sk.value("texture").toMap().value("scale").toDouble() - 0.25) < 1e-9
			&& sk.value("label").toMap().value("color") == "accent" && sk.value("icon").toMap().value("motion") == "spin"
			&& sk.value("decor").toList().size() == 2 && sk.value("titles").toMap().value("raid") == "Raid!"
			&& sk.value("decor").toList().value(0).toMap().value("reverse").toBool() && !sk.value("decor").toList().value(1).toMap().value("reverse").toBool()
			&& qAbs(sk.value("margin").toMap().value("top").toDouble() - 120) < 1e-9 && sk.value("screen").toMap().value("scanlines") == true,
			QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(sk)).toJson(QJsonDocument::Compact)));
		Check("... and its files, the font with its licence", pack.files.contains("skin-frame.png") && pack.files.contains("skin-font.ttf")
			&& pack.files.contains("skin-font-licence.txt") && pack.files.contains("skin-medal.png") && pack.files.size() == 10);
		Check("installs with its skin", scenepacks::Install(folder, pack, &error), error);
		look = scenepacks::Look(folder, "brass");
		const QVariantMap sf = look.value("skinFiles").toMap();
		Check("the look has its skin's files", sf.value("frame").toString().endsWith("/brass/skin-frame.png")
			&& sf.value("textureSize").toList() == QVariantList({ 64, 32 }) && sf.value("icons").toMap().size() == 2
			&& sf.value("decor").toMap().value("skin-decor-1").toMap().value("h").toInt() == 100 && sf.value("font").toString().endsWith("skin-font.ttf"));
		const QVariantMap style = scenepacks::ResolvedAlertStyle(look);
		const QVariantMap rs = style.value("skin").toMap();
		Check("its style has the skin on, its colours resolved", rs.value("on").toBool()
			&& rs.value("label").toMap().value("color") == "#ff2bd6" && rs.value("name").toMap().value("gradient").toList().value(1) == "#00f2ff"
			&& rs.value("backdrop").toMap().value("color") == "#00f2ff",
			QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(rs)).toJson(QJsonDocument::Compact)));
		Check("... a decoration whose picture is missing left out, the other with its shape", rs.value("decor").toList().size() == 1
			&& qAbs(rs.value("decor").toList().value(0).toMap().value("ratio").toDouble() - 0.5) < 1e-9);
		Check("... and what files it has", rs.value("files").toMap().value("frame").toBool() && rs.value("files").toMap().value("font").toBool()
			&& rs.value("files").toMap().value("medal").toBool()
			&& rs.value("files").toMap().value("icons").toList().size() == 2 && rs.value("files").toMap().value("texture").toMap().value("w").toInt() == 64
			&& rs.value("v") == "brass-1.0");

		// A texture without a scale of its own is drawn at the frame's (0), also once the look is
		// installed and its cleaned style read again (that read made it 0.25, half the frame's 0.5)
		{
			QJsonObject t = o;
			QJsonObject ta = t["alerts"].toObject();
			QJsonObject ts = ta["skin"].toObject();
			ts["texture"] = QJsonObject { { "opacity", 0.4 } };
			ta["skin"] = ts;
			t["alerts"] = ta;
			Check("a texture without a scale has the frame's", Read(t, &pack).isEmpty()
				&& qAbs(pack.alerts.value("skin").toMap().value("texture").toMap().value("scale").toDouble()) < 1e-9);
			Check("... also once installed and read again", scenepacks::Install(folder, pack, &error)
				&& qAbs(scenepacks::ResolvedAlertStyle(scenepacks::Look(folder, "brass")).value("skin").toMap().value("texture").toMap()
					.value("scale").toDouble()) < 1e-9,
				QString::number(scenepacks::ResolvedAlertStyle(scenepacks::Look(folder, "brass")).value("skin").toMap().value("texture").toMap()
					.value("scale").toDouble()));
			Read(o, &pack);
			scenepacks::Install(folder, pack, &error);
		}

		// The face's advance widths: all 224 kept (held in 0 … 3000), also once installed and read
		// again; another count is none
		{
			auto advances_of = [](const QVariantMap &skin) { return skin.value("font").toMap().value("advances").toList(); };
			auto with_font = [&o](const QJsonObject &font) {
				QJsonObject t = o;
				QJsonObject ta = t["alerts"].toObject();
				QJsonObject ts = ta["skin"].toObject();
				ts["font"] = font;
				ta["skin"] = ts;
				t["alerts"] = ta;
				return t;
			};
			QJsonArray adv;
			for(int i = 0; i < 224; i++)
				adv.append(i == 1 ? 9000 : 500 + i);
			Check("a face's advance widths are kept", Read(with_font(QJsonObject { { "advances", adv } }), &pack).isEmpty()
				&& advances_of(pack.alerts.value("skin").toMap()).size() == 224
				&& advances_of(pack.alerts.value("skin").toMap()).value(2).toDouble() == 502
				&& advances_of(pack.alerts.value("skin").toMap()).value(1).toDouble() == 3000);
			Check("... also once installed and read again", scenepacks::Install(folder, pack, &error)
				&& advances_of(scenepacks::ResolvedAlertStyle(scenepacks::Look(folder, "brass")).value("skin").toMap()).size() == 224
				&& advances_of(scenepacks::ResolvedAlertStyle(scenepacks::Look(folder, "brass")).value("skin").toMap()).value(2).toDouble() == 502, error);
			adv.removeLast();
			Check("... and 223 of them are none", Read(with_font(QJsonObject { { "advances", adv } }), &pack).isEmpty()
				&& advances_of(pack.alerts.value("skin").toMap()).isEmpty());
			Read(o, &pack);
			scenepacks::Install(folder, pack, &error);
		}

		// Not what its name says, too large, too big a picture, a name a pack may not have
		auto with_skin_file = [&o](const QString &name, const QByteArray &data) {
			QJsonObject x = o;
			QJsonObject f = x["files"].toObject();
			f[name] = QString::fromLatin1(data.toBase64());
			x["files"] = f;
			return x;
		};
		Check("a skin picture that is a JPEG named .png", !Read(with_skin_file("skin-icon-sub.png", Picture(64, 64, "JPG"))).isEmpty());
		Check("a texture that is a PNG named .jpg", !Read(with_skin_file("skin-texture.jpg", Picture(64, 64, "PNG"))).isEmpty());
		Check("a picture that does not open", !Read(with_skin_file("skin-decor-3.png", QByteArray("\x89PNG\r\n\x1a\n broken"))).isEmpty());
		Check("an icon larger than 512 × 512", Read(with_skin_file("skin-icon-sub.png", Picture(600, 300, "PNG"))).contains("512"),
			Read(with_skin_file("skin-icon-sub.png", Picture(600, 300, "PNG"))));
		Check("an icon of more than 300 KB", Read(with_skin_file("skin-icon-sub.png", Noise(500, 500, "PNG"))).contains("too large"));
		Check("a frame larger than 2560", !Read(with_skin_file("skin-frame.png", Picture(2600, 64, "PNG"))).isEmpty());
		Check("... while a banner's frame at 2x (2480) is taken", Read(with_skin_file("skin-frame.png", Picture(2480, 400, "PNG"))).isEmpty());
		Check("a decoration larger than 2048", !Read(with_skin_file("skin-decor-4.png", Picture(2100, 64, "PNG"))).isEmpty());
		Check("... while a wide one (2000) is taken", Read(with_skin_file("skin-decor-4.png", Picture(2000, 300, "PNG"))).isEmpty());
		Check("a medal larger than 1024", !Read(with_skin_file("skin-medal.png", Picture(1100, 64, "PNG"))).isEmpty());
		Check("a medal of more than 600 KB", Read(with_skin_file("skin-medal.png", Noise(700, 700, "PNG"))).contains("too large"));
		Check("a texture larger than 512", !Read(with_skin_file("skin-texture.jpg", Picture(640, 64, "JPG"))).isEmpty());
		Check("a font that is not a TrueType one", !Read(with_skin_file("skin-font.ttf", QByteArray("OTTO") + QByteArray(64, 'f'))).isEmpty());
		Check("... nor an OpenType one", !Read(with_skin_file("skin-font.otf", ttf)).isEmpty());
		Check("a font licence that is not UTF-8", !Read(with_skin_file("skin-font-licence.txt", QByteArray("\xff\xfe\xfd bad"))).isEmpty());
		Check("a font too large", !Read(with_skin_file("skin-font.ttf", ttf + QByteArray(static_cast<int>(scenepacks::kMaxSkinFont), 'x'))).isEmpty());
		for(const char *bad : { "skin-icon-dance.png", "skin-decor-9.png", "skin-decor-0.png", "skin-frame.jpg", "skin-font.woff", "skin-icon-follow.jpg" })
			Check("a skin file a pack may not have", !Read(with_skin_file(bad, Picture(64, 64, "PNG"))).isEmpty(), QString::fromLatin1(bad));
		{
			QJsonObject x = with_skin_file("skin-texture.png", Picture(64, 64, "PNG"));
			Check("two textures", !Read(x).isEmpty());
		}
		{
			QJsonObject x = o;
			QJsonObject f = x["files"].toObject();
			f.remove("skin-font-licence.txt");
			x["files"] = f;
			Check("a font without its licence is read, but left out", Read(x, &pack).isEmpty() && !pack.files.contains("skin-font.ttf"));
			f = o["files"].toObject();
			f.remove("skin-font.ttf");
			x["files"] = f;
			Check("... and a licence without a font too", Read(x, &pack).isEmpty() && !pack.files.contains("skin-font-licence.txt"));
		}

		// Values not known fall back, and never refuse a pack
		QJsonObject bad;
		bad["layout"] = "spiral";
		bad["frame"] = QJsonObject { { "slice", QJsonArray { 1, 2 } }, { "pad", 12 }, { "scale", 9 }, { "edges", "wobbly" } };
		bad["texture"] = QJsonObject { { "opacity", "half" }, { "scale", 0.01 } };
		bad["label"] = QJsonObject { { "case", "title" }, { "tracking", 99 }, { "weight", 50 }, { "size", 3 }, { "color", "red" },
			{ "outline", QJsonObject { { "width", 40 } } }, { "glow", QJsonObject { { "blur", -4 } } } };
		bad["name"] = QJsonObject { { "gradient", QJsonArray { "#ffffff" } } };
		bad["icon"] = QJsonObject { { "motion", "dance" }, { "period", 0 } };
		bad["bar"] = QJsonObject { { "style", "zigzag" } };
		QJsonArray many;
		for(int i = 0; i < 12; i++)
			many.append(QJsonObject { { "file", QStringLiteral("skin-decor-%1").arg(i % 8 + 1) }, { "anchor", "somewhere" }, { "motion", "teleport" },
				{ "period", 0 }, { "layer", "middle" }, { "kinds", QJsonArray { "follow", "dance" } } });
		many.prepend(QJsonObject { { "file", "../../evil" } });
		bad["decor"] = many;
		bad["titles"] = QJsonObject { { "follow", QString(50, 'x') }, { "dance", "Dance" }, { "raid", 7 } };
		bad["backdrop"] = QJsonObject { { "type", "lasers" }, { "strength", 5 } };
		bad["big"] = QJsonObject { { "scale", 3 }, { "kinds", "raid" } };
		bad["margin"] = QJsonObject { { "top", 900 } };
		bad["screen"] = QJsonObject { { "scanlines", "yes" } };
		bad["later"] = "a key of a later app";
		QJsonObject x = Base();
		x["alerts"] = QJsonObject { { "skin", bad } };
		Check("a skin with values not known is read", Read(x, &pack).isEmpty(), Read(x));
		const QVariantMap b = pack.alerts.value("skin").toMap();
		Check("... its layout and frame fall back, numbers are held in range", b.value("layout") == "plaque"
			&& b.value("frame").toMap().value("slice").toList() == QVariantList({ 48, 48, 48, 48 })
			&& b.value("frame").toMap().value("pad").toList() == QVariantList({ 12, 12, 12, 12 })
			&& qAbs(b.value("frame").toMap().value("scale").toDouble() - 1.0) < 1e-9
			&& qAbs(b.value("texture").toMap().value("opacity").toDouble() - 0.35) < 1e-9 && b.value("frame").toMap().value("edges") == "stretch"
			&& qAbs(b.value("texture").toMap().value("scale").toDouble() - 0.25) < 1e-9);
		const QVariantMap label = b.value("label").toMap();
		Check("... a text's style too", label.value("case") == "upper" && qAbs(label.value("tracking").toDouble() - 12) < 1e-9
			&& label.value("weight").toInt() == 100 && qAbs(label.value("size").toDouble() - 1.6) < 1e-9 && label.value("color").toString().isEmpty()
			&& qAbs(label.value("outline").toMap().value("width").toDouble() - 6) < 1e-9 && qAbs(label.value("glow").toMap().value("blur").toDouble()) < 1e-9
			&& b.value("name").toMap().value("gradient").toList().isEmpty());
		Check("... the icon and the bar", b.value("icon").toMap().value("motion") == "none" && qAbs(b.value("icon").toMap().value("period").toDouble() - 0.3) < 1e-9
			&& b.value("bar").toMap().value("style") == "line");
		const QVariantList d = b.value("decor").toList();
		Check("... at most eight decorations, none by a path, each falling back", d.size() == 8 && d.value(0).toMap().value("anchor") == "top-left"
			&& d.value(0).toMap().value("motion") == "none" && d.value(0).toMap().value("layer") == "front"
			&& d.value(0).toMap().value("kinds").toList() == QVariantList({ "follow" }));
		Check("... titles cut at 32, only for kinds there are", b.value("titles").toMap().keys() == QStringList({ "follow" })
			&& b.value("titles").toMap().value("follow").toString().size() == 32);
		Check("... backdrop and big", b.value("backdrop").toMap().value("type") == "none" && qAbs(b.value("backdrop").toMap().value("strength").toDouble() - 1) < 1e-9
			&& qAbs(b.value("big").toMap().value("scale").toDouble() - 1.5) < 1e-9 && b.value("big").toMap().value("kinds").toList().isEmpty());
		Check("... room above at most 200, scanlines not a yes or no are the layout's own", qAbs(b.value("margin").toMap().value("top").toDouble() - 200) < 1e-9
			&& b.value("screen").toMap().value("scanlines") == "auto");
		x["alerts"] = QJsonObject { { "skin", "plaque" } };
		Check("a skin that is not an object is no skin", Read(x, &pack).isEmpty() && !pack.alerts.value("skin").toMap().value("given").toBool());

		// The face on the scenes' headings
		{
			QJsonObject f = o;
			f["typeface"] = QJsonObject { { "scenes", true }, { "case", "upper" }, { "tracking", 2 }, { "size", 1.2 }, { "weight", 600 } };
			Check("a pack with a typeface is read", Read(f, &pack).isEmpty() && pack.typeface.value("scenes").toBool()
				&& pack.typeface.value("case") == "upper" && pack.typeface.value("weight").toInt() == 600);
			Check("... installs, and the look has it with its font", scenepacks::Install(folder, pack, &error)
				&& scenepacks::Look(folder, "brass").value("typeface").toMap().value("scenes").toBool()
				&& !scenepacks::Look(folder, "brass").value("skinFiles").toMap().value("font").toString().isEmpty(), error);
			f["typeface"] = QJsonObject { { "scenes", "yes" }, { "case", "smallcaps" }, { "tracking", 40 }, { "size", 3 }, { "weight", 20 } };
			Read(f, &pack);
			Check("... out of range or not known falls back", !pack.typeface.value("scenes").toBool() && pack.typeface.value("case") == "none"
				&& qAbs(pack.typeface.value("tracking").toDouble() - 12) < 1e-9 && qAbs(pack.typeface.value("size").toDouble() - 1.25) < 1e-9
				&& pack.typeface.value("weight").toInt() == 100);
			f["typeface"] = QJsonObject { { "scenes", true } };
			QJsonObject ff = f["files"].toObject();
			ff.remove("skin-font.ttf");
			ff.remove("skin-font-licence.txt");
			f["files"] = ff;
			f["id"] = "faceless";
			Read(f, &pack);
			Check("... without a font it is there, but there is no face to use", pack.typeface.value("scenes").toBool() && scenepacks::Install(folder, pack, &error)
				&& scenepacks::Look(folder, "faceless").value("skinFiles").toMap().value("font").toString().isEmpty());
			Check("an older look has the scenes in the app's own face", !scenepacks::Look(folder, "old-look").value("typeface").toMap().value("scenes").toBool());
		}

		// The count chip: its text reads on its ground (at least 4.5:1), or is the skin's own
		{
			QVariantMap colors = scenepacks::DefaultColors();
			colors["accent2"] = "#f4f4f4"; // a look whose accent2 is near white (noir)
			colors["shade"] = "#0a0a0a";
			QVariantMap noir { { "id", "noir" }, { "colors", colors } };
			const QVariantMap st = scenepacks::ResolvedAlertStyle(noir);
			Check("on a light chip the text is the dark ink", st.value("card").toMap().value("timesInk") == "#0a0a0a"
				&& st.value("skin").toMap().value("chip").toMap().value("text") == "#0a0a0a",
				st.value("card").toMap().value("timesInk").toString());
			colors["accent2"] = "#5a1030";
			noir["colors"] = colors;
			Check("... on a dark one white", scenepacks::ResolvedAlertStyle(noir).value("card").toMap().value("timesInk") == "#ffffff");
			Check("without a look the chip is as it always was", scenepacks::ResolvedAlertStyle(QVariantMap()).value("card").toMap().value("timesInk") == "#ffffff");
			noir["alerts"] = QVariantMap { { "skin", QVariantMap { { "chip", QVariantMap { { "color", "highlight" }, { "text", "#123456" } } } } } };
			const QVariantMap chip = scenepacks::ResolvedAlertStyle(noir).value("skin").toMap().value("chip").toMap();
			Check("a skin's own chip colours, a role resolved", chip.value("color") == colors.value("highlight") && chip.value("text") == "#123456");
			noir["alerts"] = QVariantMap { { "skin", QVariantMap { { "chip", QVariantMap { { "color", "#f8f8f8" }, { "text", "pink" } } } } } };
			Check("... a text colour that is none reads on the ground", scenepacks::ResolvedAlertStyle(noir).value("skin").toMap().value("chip").toMap().value("text")
				== "#0a0a0a");
		}

		// Without a look, and with a look from before skins: no skin, the app's own card
		const QVariantMap none = scenepacks::ResolvedAlertStyle(QVariantMap());
		Check("without a look the skin is off and the card the app's own", !none.value("skin").toMap().value("on").toBool()
			&& none.value("card").toMap().value("panel") == "#120f27" && none.value("entrance") == "slide");
		const QVariantMap before = scenepacks::ResolvedAlertStyle(scenepacks::Look(folder, "old-look"));
		Check("an older look has no skin", !before.value("skin").toMap().value("on").toBool() && before.value("look").toBool()
			&& before.value("skin").toMap().value("layout") == "plaque",
			QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(before.value("skin").toMap())).toJson(QJsonDocument::Compact)).left(400));
	}

	// ---- looks of a membership (docs/stream-scenes.md, "Looks"): stamped with a supporter key's id,
	// they work only while a valid supporter key is set; bought ones, files and the app's own always
	{
		// A key pair of the test's own, as coplay's tests make one (never the project's)
		coplay::SupporterPrivateKey priv;
		coplay::SupporterPublicKey pub;
		Check("a supporter key pair of the test's own", coplay::GenerateSupporterKeyPair(priv, pub));
		const std::string pub_text = coplay::SupporterPublicKeyToText(pub);
		const std::string id = coplay::NewSupporterId();
		const qint64 now = QDateTime::currentSecsSinceEpoch();
		const std::string running = coplay::IssueSupporterKey(priv, id, now + 30 * 86400);
		const std::string ran_out = coplay::IssueSupporterKey(priv, id, now - 86400);
		// As supporter::Valid() checks the key in the settings: offline, by its signature and expiry
		auto valid = [&pub_text, now](const std::string &key) {
			return coplay::CheckSupporterKey(key, pub_text, now, {}) == coplay::SupporterCheck::Valid;
		};
		Check("... a key that runs is valid, one that ran out and none are not", valid(running) && !valid(ran_out) && !valid(""));

		auto install = [&folder](const char *look_id, const QJsonValue &licensee) {
			QJsonObject o = Base();
			o["id"] = look_id;
			if(!licensee.isUndefined())
				o["licensee"] = licensee;
			scenepacks::Pack p;
			QString why;
			if(!Read(o, &p).isEmpty() || !scenepacks::Install(folder, p, &why))
				return QVariantMap();
			return scenepacks::Look(folder, look_id);
		};
		const QString key_id = QString::fromStdString(id);
		const QVariantMap member = install("member-look", key_id);
		const QVariantMap bought = install("bought-look", "o-0123456789abcdef");
		const QVariantMap file = install("file-look", QJsonValue(QJsonValue::Undefined));
		Check("installed looks keep whom they were handed to", member.value("licensee").toString() == key_id
			&& bought.value("licensee").toString() == "o-0123456789abcdef" && file.contains("licensee") && file.value("licensee").toString().isEmpty(),
			member.value("licensee").toString() + " / " + bought.value("licensee").toString());
		bool listed = false;
		for(const QVariant &v : scenepacks::Installed(folder))
			listed = listed || (v.toMap().value("id") == "member-look" && v.toMap().value("licensee").toString() == key_id);
		Check("... in the list too", listed);

		const QStringList none;
		const QStringList redeemed = { "member-look" };
		Check("a supporter's stamp is of the membership", scenepacks::FromMembership(member, none));
		Check("... with a valid key: usable", scenepacks::Usable(member, none, valid(running)));
		Check("... with a key that ran out: locked", !scenepacks::Usable(member, none, valid(ran_out)));
		Check("... with no key: locked", !scenepacks::Usable(member, none, valid("")));
		Check("... but bought here too (looks/redeemed): not of the membership, usable without a key",
			!scenepacks::FromMembership(member, redeemed) && scenepacks::Usable(member, redeemed, valid(ran_out)));
		Check("... another look bought does not unlock it", !scenepacks::Usable(member, { "bought-look" }, false));
		Check("an order's stamp (o-...): usable without a key", !scenepacks::FromMembership(bought, none) && scenepacks::Usable(bought, none, valid(ran_out))
			&& scenepacks::Usable(bought, none, false));
		Check("no stamp (a file of one's own): usable without a key", !scenepacks::FromMembership(file, none) && scenepacks::Usable(file, none, false));
		Check("the app's own: usable without a key", !scenepacks::FromMembership(QVariantMap(), none) && scenepacks::Usable(QVariantMap(), none, false));
	}

	std::printf("%d checks, %d failed\n", checks, failed);
	return failed == 0 ? 0 : 1;
}
