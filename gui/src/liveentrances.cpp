// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "inbackground.h"
#include "looksfetch.h"
#include "liveentrances.h"
#include "releaseday.h"
#include "supporterlinks.h"

#include <coplay/emotepack.h>

#include <QDateTime>
#include <QFontDatabase>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>

#ifndef PSRPT_SKIN_PUBKEY
#define PSRPT_SKIN_PUBKEY ""
#endif

namespace {

const QString kFree = QStringLiteral("hello");

bool IsId(const QString &id)
{
	static const QRegularExpression re(QStringLiteral("^[a-z0-9-]{1,32}$"));
	return re.match(id).hasMatch();
}

/** What a drawing may be: the emote packs' SVG (as promo/entrances/make-entrances.cjs and the page check it). */
bool DrawingFine(const QByteArray &svg)
{
	static const QRegularExpression start(QStringLiteral("^<svg[\\s>]"));
	static const QRegularExpression element(QStringLiteral("<(script|foreignObject|image|filter|mask|text|style|a)[\\s>/]"),
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression attribute(QStringLiteral("clip-path|\\son\\w+\\s*=|javascript:|href=\"(?!#)"),
		QRegularExpression::CaseInsensitiveOption);
	const QString text = QString::fromUtf8(svg);
	return svg.size() <= 96 * 1024 && start.match(text).hasMatch() && !element.match(text).hasMatch() && !attribute.match(text).hasMatch();
}

constexpr qint64 kListAgainMs = 6 * 3600 * 1000;
constexpr qint64 kListSoonMs = 10 * 60 * 1000;

} // namespace

LiveEntrances::LiveEntrances(QObject *parent, const QString &content_key)
	: QObject(parent), key(content_key.isEmpty() ? QStringLiteral(PSRPT_SKIN_PUBKEY) : content_key), net(new QNetworkAccessManager(this))
{
	// Before anyone else hears of a change: the list is built anew for them (listcache.h)
	connect(this, &LiveEntrances::changed, this, [this] { data_cache.Clear(); });
	LoadKept();
	QTimer::singleShot(5000, this, &LiveEntrances::refresh);
	auto *again = new QTimer(this);
	again->setInterval(int(kListAgainMs));
	connect(again, &QTimer::timeout, this, &LiveEntrances::refresh);
	again->start();
}

QString LiveEntrances::Folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/entrances");
}

QString LiveEntrances::FilePath(const QString &id, int version)
{
	return Folder() + QStringLiteral("/%1-v%2.psrptentrance").arg(id).arg(version);
}

void LiveEntrances::LoadKept()
{
	const QString content_key = key;
	InBackground<std::vector<KeptEntrance>>(this, [content_key] {
		std::vector<KeptEntrance> out;
		static const QRegularExpression name(QStringLiteral("^([a-z0-9-]{1,32})-v[0-9]+\\.psrptentrance$"));
		for(const QString &file : QDir(Folder()).entryList({ QStringLiteral("*.psrptentrance") }, QDir::Files))
		{
			const QRegularExpressionMatch m = name.match(file);
			QFile f(Folder() + QStringLiteral("/") + file);
			if(!m.hasMatch() || !f.open(QIODevice::ReadOnly))
				continue;
			KeptEntrance kept;
			kept.id = m.captured(1);
			QString why;
			if(Read(f.readAll(), kept.id, content_key, &kept.entrance, &kept.font, &why))
				out.push_back(std::move(kept));
			else
				qWarning("Entrance %s not taken: %s", qPrintable(file), qPrintable(why));
		}
		return out;
	}, [this](std::vector<KeptEntrance> &kept) {
		bool taken = false;
		for(const KeptEntrance &k : kept)
			taken = Keep(k.id, k.entrance, k.font) || taken;
		kept_loaded = true;
		if(taken)
			emit changed();
		if(list_waits)
			refresh();
	});
}

QVariantList LiveEntrances::entranceData() const
{
	return data_cache.Get(this, [this] { return BuildEntranceData(); });
}

QVariantList LiveEntrances::BuildEntranceData() const
{
	QVariantList out;
	for(auto it = entrances.constBegin(); it != entrances.constEnd(); ++it)
	{
		if(!it->data.isEmpty())
			out.append(QJsonDocument::fromJson(it->data).object().toVariantMap());
	}
	return out;
}

QStringList LiveEntrances::dataKeys() const
{
	QStringList out;
	for(auto it = entrances.constBegin(); it != entrances.constEnd(); ++it)
	{
		if(!it->data.isEmpty())
			out.append(QStringLiteral("%1@%2").arg(it.key()).arg(it->version));
	}
	return out;
}

QString LiveEntrances::dataJson(const QString &entrance) const
{
	return QString::fromUtf8(entrances.value(entrance).data);
}

QByteArray LiveEntrances::DataListJson() const
{
	QByteArrayList all;
	for(auto it = entrances.constBegin(); it != entrances.constEnd(); ++it)
	{
		if(!it->data.isEmpty())
			all.append(it->data);
	}
	return "[" + all.join(',') + "]";
}

QString LiveEntrances::font(const QString &entrance) const
{
	return entrances.value(entrance).family;
}

QByteArray LiveEntrances::Font(const QString &entrance) const
{
	return entrances.value(entrance).font;
}

bool LiveEntrances::Take(const QByteArray &file, const QString &id, QString *why)
{
	Entrance e;
	QByteArray font;
	if(!Read(file, id, key, &e, &font, why))
		return false;
	if(Keep(id, e, font))
		emit changed();
	return true;
}

bool LiveEntrances::Keep(const QString &id, Entrance e, const QByteArray &font)
{
	if(entrances.value(id).version > e.version)
		return false;
	if(!font.isEmpty())
	{
		const int added = QFontDatabase::addApplicationFontFromData(font);
		const QStringList families = added >= 0 ? QFontDatabase::applicationFontFamilies(added) : QStringList();
		if(!families.isEmpty())
		{
			e.font = font;
			e.family = families.first();
		}
	}
	entrances.insert(id, e);
	rev++;
	return true;
}

bool LiveEntrances::Read(const QByteArray &file, const QString &id, const QString &key, Entrance *out, QByteArray *font_out, QString *why)
{
	const std::vector<uint8_t> bytes(file.begin(), file.end());
	const coplay::EmotePackCheck check = coplay::CheckEntranceFile(bytes, key.toStdString());
	if(check != coplay::EmotePackCheck::Valid)
	{
		*why = QString::fromUtf8(coplay::EntranceCheckText(check));
		return false;
	}
	const std::vector<uint8_t> body = coplay::EntranceFileBody(bytes);
	const QByteArray json = qUncompress(reinterpret_cast<const uchar *>(body.data()), int(body.size()));
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	const QJsonObject art = o.value(QStringLiteral("art")).toObject();
	if(o.value(QStringLiteral("format")).toInt() != 1 || o.value(QStringLiteral("id")).toString() != id || id == kFree
		|| art.isEmpty() || art.size() > 24 || !art.contains(QStringLiteral("plate")))
	{
		*why = QStringLiteral("this entrance is damaged");
		return false;
	}
	Entrance e;
	e.version = std::max(1, o.value(QStringLiteral("version")).toInt(1));
	for(auto it = art.constBegin(); it != art.constEnd(); ++it)
	{
		const QByteArray svg = it.value().toString().toUtf8();
		if(!IsId(it.key()) || !DrawingFine(svg))
		{
			*why = QStringLiteral("this entrance is damaged");
			return false;
		}
		e.art.insert(it.key(), svg);
	}
	e.sound = QByteArray::fromBase64(o.value(QStringLiteral("sound")).toString().toLatin1());
	if(e.sound.isEmpty())
	{
		*why = QStringLiteral("this entrance is damaged");
		return false;
	}
	// Every entrance but Pop in comes as data: its style and colours, or its motion recorded, and its words
	// (entrancemotion.js entranceData checks them as it takes them), and a look's own typeface for the name
	if(o.value(QStringLiteral("style")).isString() || o.value(QStringLiteral("timeline")).isObject())
	{
		QJsonObject data = o;
		for(const char *k : { "format", "version", "licence", "art", "sound", "font" })
			data.remove(QLatin1String(k));
		e.data = QJsonDocument(data).toJson(QJsonDocument::Compact);
		const QByteArray font = QByteArray::fromBase64(o.value(QStringLiteral("font")).toString().toLatin1());
		if(!font.isEmpty() && font.size() <= 300 * 1024)
			*font_out = font;
	}
	*out = e;
	return true;
}

void LiveEntrances::refresh()
{
	// The list is compared with the kept files: before they are read, every entrance would come again
	if(!kept_loaded)
	{
		list_waits = true;
		return;
	}
	list_waits = false;
	if(listing)
		return;
	listing = true;
	QUrl url(supporter::LooksUrl());
	url.setQuery(QStringLiteral("v=1"));
	QNetworkRequest request(url);
	request.setTransferTimeout(20000);
	looksfetch::Get(net, request, this, [this](QNetworkReply *reply) {
		reply->deleteLater();
		listing = false;
		const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
		if(reply->error() != QNetworkReply::NoError || !o.value(QStringLiteral("ok")).toBool())
		{
			list_retry.Failed("The entrances' list", reply->error() != QNetworkReply::NoError ? reply->errorString() : QStringLiteral("not a list"));
			return;
		}
		list_retry.Succeeded();
		listed_at = QDateTime::currentMSecsSinceEpoch();
		listed.clear();
		kofi.clear();
		static const QRegularExpression kofi_re(QStringLiteral("^[a-z0-9]{1,40}$"));
		for(const QJsonValue &v : o.value(QStringLiteral("entrances")).toArray())
		{
			const QJsonObject p = v.toObject();
			const QString id = p.value(QStringLiteral("id")).toString();
			if(!IsId(id) || id == kFree)
				continue;
			const QString code = p.value(QStringLiteral("kofi")).toString().toLower();
			if(kofi_re.match(code).hasMatch())
				kofi.insert(id, code);
			if(p.value(QStringLiteral("size")).toInt() > 0)
				listed.insert(id, std::max(1, p.value(QStringLiteral("version")).toInt(1)));
		}
		// Every released entrance, so that an arrival finds it here: a few drawings and a sound each
		for(auto it = listed.constBegin(); it != listed.constEnd(); ++it)
		{
			if(entrances.value(it.key()).version != it.value())
				Fetch(it.key(), it.value());
		}
		emit changed();
	});
}

void LiveEntrances::Fetch(const QString &id, int version)
{
	if(fetching.contains(id))
		return;
	fetching.insert(id);
	QUrl url(supporter::LooksUrl());
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	q.addQueryItem(QStringLiteral("entrance"), id);
	url.setQuery(q);
	QNetworkRequest request(url);
	request.setTransferTimeout(30000);
	looksfetch::Get(net, request, this, [this, id, version](QNetworkReply *reply) {
		reply->deleteLater();
		fetching.remove(id);
		const QByteArray file = reply->read(qint64(coplay::kMaxEntranceFileSize) + 1);
		QString why;
		if(reply->error() != QNetworkReply::NoError || !Take(file, id, &why))
		{
			qWarning("Entrance %s not fetched: %s", qPrintable(id), qPrintable(why.isEmpty() ? reply->errorString() : why));
			return;
		}
		QDir().mkpath(Folder());
		for(const QString &old : QDir(Folder()).entryList({ id + QStringLiteral("-v*.psrptentrance") }, QDir::Files))
			QFile::remove(Folder() + QStringLiteral("/") + old);
		QSaveFile f(FilePath(id, version));
		if(f.open(QIODevice::WriteOnly))
		{
			f.write(file);
			f.commit();
		}
	});
}

void LiveEntrances::want(const QString &entrance)
{
	if(!IsId(entrance) || entrance == kFree || entrances.contains(entrance))
		return;
	if(listed.contains(entrance))
		Fetch(entrance, listed.value(entrance));
	// Not listed: ask again, at most every few minutes, and at once when the list is from before today's looks came out
	else if(QDateTime::currentMSecsSinceEpoch() - listed_at > kListSoonMs || releaseday::ListedBeforeToday(listed_at, QDateTime::currentDateTimeUtc()))
		refresh();
}

bool LiveEntrances::ready(const QString &entrance) const
{
	return entrance == kFree || entrances.contains(entrance);
}

QString LiveEntrances::picture(const QString &entrance, const QString &piece)
{
	if(!IsId(entrance) || !IsId(piece))
		return QString();
	if(entrance == kFree)
		return QStringLiteral("qrc:/entrances/hello/%1.svg").arg(piece);
	const QByteArray svg = Picture(entrance, piece);
	if(svg.isEmpty())
	{
		if(!entrances.contains(entrance))
			QTimer::singleShot(0, this, [this, entrance]() { want(entrance); });
		return QString();
	}
	return QStringLiteral("data:image/svg+xml;base64,") + QString::fromLatin1(svg.toBase64());
}

QString LiveEntrances::shop(const QString &entrance) const
{
	const QString code = kofi.value(entrance);
	return code.isEmpty() ? QStringLiteral("https://ko-fi.com/crypto90/shop") : QStringLiteral("https://ko-fi.com/s/") + code;
}

QByteArray LiveEntrances::Picture(const QString &entrance, const QString &piece) const
{
	if(entrance == kFree)
	{
		QFile f(QStringLiteral(":/entrances/hello/%1.svg").arg(piece));
		return IsId(piece) && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	}
	return entrances.value(entrance).art.value(piece);
}

QByteArray LiveEntrances::Sound(const QString &entrance) const
{
	if(entrance == kFree)
	{
		QFile f(QStringLiteral(":/sounds/entrances/hello.mp3"));
		return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	}
	return entrances.value(entrance).sound;
}
