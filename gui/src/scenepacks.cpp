// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "scenepacks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace scenepacks {

const QStringList &Roles()
{
	static const QStringList roles = {
		QStringLiteral("ground"), QStringLiteral("groundDeep"), QStringLiteral("groundRaised"), QStringLiteral("panel"),
		QStringLiteral("shade"), QStringLiteral("ink"), QStringLiteral("inkSoft"), QStringLiteral("body"),
		QStringLiteral("lilac"), QStringLiteral("soft"), QStringLiteral("dim"), QStringLiteral("label"),
		QStringLiteral("brandText"), QStringLiteral("accent"), QStringLiteral("accentDeep"), QStringLiteral("accent2"),
		QStringLiteral("gradA"), QStringLiteral("gradB"), QStringLiteral("highlight"), QStringLiteral("highlightText") };
	return roles;
}

const QVariantMap &DefaultColors()
{
	// The app's own look, exactly as the scenes were drawn before looks existed
	static const QVariantMap colors = {
		{ QStringLiteral("ground"), QStringLiteral("#0c0a1d") }, { QStringLiteral("groundDeep"), QStringLiteral("#0a0918") },
		{ QStringLiteral("groundRaised"), QStringLiteral("#0f0c22") }, { QStringLiteral("panel"), QStringLiteral("#15122b") },
		{ QStringLiteral("shade"), QStringLiteral("#080614") }, { QStringLiteral("ink"), QStringLiteral("#f3f1ff") },
		{ QStringLiteral("inkSoft"), QStringLiteral("#e7e4fa") }, { QStringLiteral("body"), QStringLiteral("#cfc9ec") },
		{ QStringLiteral("lilac"), QStringLiteral("#ddd0ff") }, { QStringLiteral("soft"), QStringLiteral("#b9b4d6") },
		{ QStringLiteral("dim"), QStringLiteral("#8f8aad") }, { QStringLiteral("label"), QStringLiteral("#a9b0ff") },
		{ QStringLiteral("brandText"), QStringLiteral("#cdb6ff") }, { QStringLiteral("accent"), QStringLiteral("#8c52ff") },
		{ QStringLiteral("accentDeep"), QStringLiteral("#7a3cf5") }, { QStringLiteral("accent2"), QStringLiteral("#f0469b") },
		{ QStringLiteral("gradA"), QStringLiteral("#a77bff") }, { QStringLiteral("gradB"), QStringLiteral("#f0469b") },
		{ QStringLiteral("highlight"), QStringLiteral("#00f2ff") }, { QStringLiteral("highlightText"), QStringLiteral("#b8f9ff") } };
	return colors;
}

static const QStringList &FileNames()
{
	static const QStringList names = {
		QStringLiteral("background.jpg"), QStringLiteral("background.png"), QStringLiteral("preview.jpg"), QStringLiteral("preview.png"),
		QStringLiteral("music-starting.ogg"), QStringLiteral("music-starting.flac"), QStringLiteral("music-starting.mp3"),
		QStringLiteral("music-brb.ogg"), QStringLiteral("music-brb.flac"), QStringLiteral("music-brb.mp3"),
		QStringLiteral("music-ending.ogg"), QStringLiteral("music-ending.flac"), QStringLiteral("music-ending.mp3") };
	return names;
}

static bool Text(const QJsonObject &o, const char *key, int most, bool needed, QString &out, QString *error)
{
	const QJsonValue v = o.value(QLatin1String(key));
	if(v.isUndefined() && !needed)
		return true;
	const QString s = v.toString().simplified();
	if(!v.isString() || s.size() > most || (needed && s.isEmpty()))
	{
		if(error)
			*error = QObject::tr("The pack's \"%1\" is missing or too long.").arg(QLatin1String(key));
		return false;
	}
	out = s;
	return true;
}

bool Read(const QByteArray &bytes, Pack &out, QString *error)
{
	auto fail = [error](const QString &why) {
		if(error)
			*error = why;
		return false;
	};
	if(bytes.size() > kMaxPackFile)
		return fail(QObject::tr("This file is too large to be a pack."));
	QJsonParseError parse;
	const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parse);
	const QJsonObject o = doc.object();
	if(parse.error != QJsonParseError::NoError || !doc.isObject() || !o.contains(QStringLiteral("psrptpack")))
		return fail(QObject::tr("This is not a PSRemotePlayTogether pack (.psrptpack)."));
	if(o.value(QStringLiteral("psrptpack")).toInt() != 1)
		return fail(QObject::tr("This pack is for a newer version of the app."));
	Pack p;
	static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,30}[a-z0-9]$"));
	p.id = o.value(QStringLiteral("id")).toString();
	if(!id_re.match(p.id).hasMatch() || p.id.contains(QStringLiteral("--")))
		return fail(QObject::tr("The pack has no valid id."));
	if(!Text(o, "name", 40, true, p.name, error) || !Text(o, "author", 60, false, p.author, error)
		|| !Text(o, "version", 16, false, p.version, error) || !Text(o, "description", 300, false, p.description, error))
		return false;

	static const QRegularExpression color_re(QStringLiteral("^#[0-9a-fA-F]{6}$"));
	const QJsonObject colors = o.value(QStringLiteral("colors")).toObject();
	for(auto it = colors.constBegin(); it != colors.constEnd(); ++it)
	{
		if(!Roles().contains(it.key()))
			continue; // a role of a later version
		const QString c = it.value().toString();
		if(!color_re.match(c).hasMatch())
			return fail(QObject::tr("The pack's colour \"%1\" is not #rrggbb.").arg(it.key()));
		p.colors.insert(it.key(), c.toLower());
	}

	const QJsonObject files = o.value(QStringLiteral("files")).toObject();
	for(auto it = files.constBegin(); it != files.constEnd(); ++it)
	{
		const QString name = it.key();
		if(!FileNames().contains(name))
			return fail(QObject::tr("The pack has a file it may not have: %1").arg(name.left(40)));
		const QByteArray encoded = it.value().toString().toLatin1();
		const auto decoded = QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
		if(!it.value().isString() || !decoded || decoded.decoded.isEmpty())
			return fail(QObject::tr("The pack's file %1 is damaged.").arg(name));
		const QByteArray data = decoded.decoded;
		const bool picture = name.startsWith(QLatin1String("background.")) || name.startsWith(QLatin1String("preview."));
		const qint64 most = name.startsWith(QLatin1String("background.")) ? kMaxBackground
			: name.startsWith(QLatin1String("preview.")) ? kMaxPreview : kMaxMusic;
		if(data.size() > most)
			return fail(QObject::tr("The pack's file %1 is too large.").arg(name));
		if(picture)
		{
			QImage image;
			if(!image.loadFromData(data, name.endsWith(QLatin1String(".png")) ? "PNG" : "JPG") || image.width() < 320 || image.height() < 180
				|| image.width() > 3840 || image.height() > 2160)
				return fail(QObject::tr("The pack's picture %1 cannot be shown.").arg(name));
		}
		// One background, one preview, one track per scene
		const QString base = name.section(QLatin1Char('.'), 0, 0);
		for(const QString &other : p.files.keys())
		{
			if(other.section(QLatin1Char('.'), 0, 0) == base)
				return fail(QObject::tr("The pack has %1 twice.").arg(base));
		}
		p.files.insert(name, data);
	}
	out = p;
	return true;
}

QString Folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/scene-packs");
}

static bool Write(const QString &path, const QByteArray &data)
{
	QSaveFile f(path);
	return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

bool Install(const QString &folder, const Pack &pack, QString *error)
{
	const QString dir = folder + QLatin1Char('/') + pack.id;
	QDir(dir).removeRecursively();
	if(!QDir().mkpath(dir))
	{
		if(error)
			*error = QObject::tr("The pack could not be saved.");
		return false;
	}
	QJsonObject meta;
	meta[QStringLiteral("psrptpack")] = 1;
	meta[QStringLiteral("id")] = pack.id;
	meta[QStringLiteral("name")] = pack.name;
	meta[QStringLiteral("author")] = pack.author;
	meta[QStringLiteral("version")] = pack.version;
	meta[QStringLiteral("description")] = pack.description;
	meta[QStringLiteral("colors")] = QJsonObject::fromVariantMap(pack.colors);
	bool ok = Write(dir + QStringLiteral("/pack.json"), QJsonDocument(meta).toJson(QJsonDocument::Compact));
	for(auto it = pack.files.constBegin(); ok && it != pack.files.constEnd(); ++it)
		ok = FileNames().contains(it.key()) && Write(dir + QLatin1Char('/') + it.key(), it.value());
	if(!ok)
	{
		QDir(dir).removeRecursively();
		if(error)
			*error = QObject::tr("The pack could not be saved.");
	}
	return ok;
}

bool Remove(const QString &folder, const QString &id)
{
	static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,30}[a-z0-9]$"));
	if(!id_re.match(id).hasMatch())
		return false;
	return QDir(folder + QLatin1Char('/') + id).removeRecursively();
}

static QVariantMap Entry(const QString &dir)
{
	QFile f(dir + QStringLiteral("/pack.json"));
	if(!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024)
		return QVariantMap();
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	const QString id = o.value(QStringLiteral("id")).toString();
	if(id.isEmpty() || id != QFileInfo(dir).fileName())
		return QVariantMap();
	QVariantMap m;
	m[QStringLiteral("id")] = id;
	m[QStringLiteral("name")] = o.value(QStringLiteral("name")).toString();
	m[QStringLiteral("author")] = o.value(QStringLiteral("author")).toString();
	m[QStringLiteral("version")] = o.value(QStringLiteral("version")).toString();
	m[QStringLiteral("description")] = o.value(QStringLiteral("description")).toString();
	QVariantMap colors = DefaultColors();
	const QVariantMap own = o.value(QStringLiteral("colors")).toObject().toVariantMap();
	for(auto it = own.constBegin(); it != own.constEnd(); ++it)
	{
		if(Roles().contains(it.key()))
			colors[it.key()] = it.value();
	}
	m[QStringLiteral("colors")] = colors;
	auto first = [&dir](const QStringList &names) {
		for(const QString &n : names)
		{
			if(QFileInfo::exists(dir + QLatin1Char('/') + n))
				return dir + QLatin1Char('/') + n;
		}
		return QString();
	};
	m[QStringLiteral("background")] = first({ QStringLiteral("background.jpg"), QStringLiteral("background.png") });
	m[QStringLiteral("preview")] = first({ QStringLiteral("preview.jpg"), QStringLiteral("preview.png"), QStringLiteral("background.jpg"), QStringLiteral("background.png") });
	m[QStringLiteral("previewUrl")] = m.value(QStringLiteral("preview")).toString().isEmpty() ? QString()
		: QUrl::fromLocalFile(m.value(QStringLiteral("preview")).toString()).toString();
	QVariantMap music;
	for(const QString scene : { QStringLiteral("starting"), QStringLiteral("brb"), QStringLiteral("ending") })
	{
		const QString path = first({ QStringLiteral("music-%1.ogg").arg(scene), QStringLiteral("music-%1.flac").arg(scene), QStringLiteral("music-%1.mp3").arg(scene) });
		if(!path.isEmpty())
			music[scene] = path;
	}
	m[QStringLiteral("music")] = music;
	return m;
}

QVariantList Installed(const QString &folder)
{
	QVariantList out;
	const QStringList dirs = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	for(const QString &d : dirs)
	{
		const QVariantMap m = Entry(folder + QLatin1Char('/') + d);
		if(!m.isEmpty())
			out.append(m);
	}
	std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
		return a.toMap().value(QStringLiteral("name")).toString().localeAwareCompare(b.toMap().value(QStringLiteral("name")).toString()) < 0;
	});
	return out;
}

QVariantMap Look(const QString &folder, const QString &id)
{
	if(id.isEmpty() || id.contains(QLatin1Char('/')) || id.contains(QLatin1Char('.')))
		return QVariantMap();
	return Entry(folder + QLatin1Char('/') + id);
}

} // namespace scenepacks
