// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "inbackground.h"
#include "looksfetch.h"
#include "liveemotes.h"
#include "releaseday.h"
#include "supporterlinks.h"

#include <coplay/emotepack.h>
#include <coplay/protocol.h>

#include <QDateTime>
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

bool IsId(const QString &id)
{
	static const QRegularExpression re(QStringLiteral("^[a-z0-9-]{1,32}$"));
	return re.match(id).hasMatch();
}

/** What a pack's picture may be: the stickers' SVG (as promo/emotes/make-packs.cjs and the page check it). */
bool PictureFine(const QByteArray &svg)
{
	static const QRegularExpression start(QStringLiteral("^<svg[\\s>]"));
	static const QRegularExpression element(QStringLiteral("<(script|foreignObject|image|filter|mask|text|style|a)[\\s>/]"),
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression attribute(QStringLiteral("clip-path|\\son\\w+\\s*=|javascript:|href=\"(?!#)"),
		QRegularExpression::CaseInsensitiveOption);
	const QString text = QString::fromUtf8(svg);
	return svg.size() <= 96 * 1024 && start.match(text).hasMatch() && !element.match(text).hasMatch() && !attribute.match(text).hasMatch();
}

/** A day between two asks of the list, or a few minutes when a pack nobody listed is wanted. */
constexpr qint64 kListAgainMs = 6 * 3600 * 1000;
constexpr qint64 kListSoonMs = 10 * 60 * 1000;

} // namespace

LiveEmotes::LiveEmotes(QObject *parent, const QString &content_key)
	: QObject(parent), key(content_key.isEmpty() ? QStringLiteral(PSRPT_SKIN_PUBKEY) : content_key), net(new QNetworkAccessManager(this))
{
	// Before anyone else hears of a change: the list is built anew for them (listcache.h)
	connect(this, &LiveEmotes::changed, this, [this] { data_cache.Clear(); });
	LoadKept();
	// The list a moment after start, then again now and then, as the skins'
	QTimer::singleShot(4000, this, &LiveEmotes::refresh);
	auto *again = new QTimer(this);
	again->setInterval(int(kListAgainMs));
	connect(again, &QTimer::timeout, this, &LiveEmotes::refresh);
	again->start();
}

QString LiveEmotes::Folder()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/emotes");
}

QString LiveEmotes::FilePath(const QString &id, int version)
{
	return Folder() + QStringLiteral("/%1-v%2.psrptemote").arg(id).arg(version);
}

void LiveEmotes::LoadKept()
{
	const QString content_key = key;
	InBackground<std::vector<KeptPack>>(this, [content_key] {
		std::vector<KeptPack> out;
		static const QRegularExpression name(QStringLiteral("^([a-z0-9-]{1,32})-v[0-9]+\\.psrptemote$"));
		for(const QString &file : QDir(Folder()).entryList({ QStringLiteral("*.psrptemote") }, QDir::Files))
		{
			const QRegularExpressionMatch m = name.match(file);
			QFile f(Folder() + QStringLiteral("/") + file);
			if(!m.hasMatch() || !f.open(QIODevice::ReadOnly))
				continue;
			KeptPack kept;
			kept.id = m.captured(1);
			QString why;
			if(Read(f.readAll(), kept.id, content_key, &kept.pack, &kept.ids, &kept.feelings, &why))
				out.push_back(std::move(kept));
			else
				qWarning("Emote pack %s not taken: %s", qPrintable(file), qPrintable(why));
		}
		return out;
	}, [this](std::vector<KeptPack> &kept) {
		bool taken = false;
		for(const KeptPack &k : kept)
			taken = Keep(k.id, k.pack, k.ids, k.feelings) || taken;
		kept_loaded = true;
		if(taken)
			emit changed();
		if(list_waits)
			refresh();
	});
}

QVariantList LiveEmotes::packData() const
{
	return data_cache.Get(this, [this] { return BuildPackData(); });
}

QVariantList LiveEmotes::BuildPackData() const
{
	QVariantList out;
	for(auto it = packs.constBegin(); it != packs.constEnd(); ++it)
	{
		if(!it->data.isEmpty())
			out.append(QJsonDocument::fromJson(it->data).object().toVariantMap());
	}
	return out;
}

QStringList LiveEmotes::dataKeys() const
{
	QStringList out;
	for(auto it = packs.constBegin(); it != packs.constEnd(); ++it)
	{
		if(!it->data.isEmpty())
			out.append(QStringLiteral("%1@%2").arg(it.key()).arg(it->version));
	}
	return out;
}

QString LiveEmotes::dataJson(const QString &pack) const
{
	return QString::fromUtf8(packs.value(pack).data);
}

QByteArray LiveEmotes::DataListJson() const
{
	QByteArrayList all;
	for(auto it = packs.constBegin(); it != packs.constEnd(); ++it)
	{
		if(!it->data.isEmpty())
			all.append(it->data);
	}
	return "[" + all.join(',') + "]";
}

bool LiveEmotes::Take(const QByteArray &file, const QString &id, QString *why)
{
	Pack pack;
	std::vector<std::string> ids;
	std::vector<std::string> feelings;
	if(!Read(file, id, key, &pack, &ids, &feelings, why))
		return false;
	if(Keep(id, pack, ids, feelings))
		emit changed();
	return true;
}

bool LiveEmotes::Keep(const QString &id, const Pack &pack, const std::vector<std::string> &ids, const std::vector<std::string> &feelings)
{
	if(!pack.data.isEmpty() && packs.value(id).version <= pack.version)
		coplay::SetEmotePackData(id.toStdString(), ids, feelings);
	if(packs.value(id).version > pack.version)
		return false;
	packs.insert(id, pack);
	rev++;
	return true;
}

bool LiveEmotes::Read(const QByteArray &file, const QString &id, const QString &key, Pack *out, std::vector<std::string> *ids,
	std::vector<std::string> *feelings, QString *why)
{
	const std::vector<uint8_t> bytes(file.begin(), file.end());
	const coplay::EmotePackCheck check = coplay::CheckEmotePackFile(bytes, key.toStdString());
	if(check != coplay::EmotePackCheck::Valid)
	{
		*why = QString::fromUtf8(coplay::EmotePackCheckText(check));
		return false;
	}
	const std::vector<uint8_t> body = coplay::EmotePackFileBody(bytes);
	const QByteArray json = qUncompress(reinterpret_cast<const uchar *>(body.data()), int(body.size()));
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	const QJsonArray emotes = o.value(QStringLiteral("emotes")).toArray();
	if(o.value(QStringLiteral("format")).toInt() != 1 || o.value(QStringLiteral("id")).toString() != id || emotes.size() != 8)
	{
		*why = QStringLiteral("this emote pack is damaged");
		return false;
	}
	Pack pack;
	pack.version = std::max(1, o.value(QStringLiteral("version")).toInt(1));
	for(const QJsonValue &v : emotes)
	{
		const QJsonObject e = v.toObject();
		const QString emote = e.value(QStringLiteral("id")).toString();
		const QByteArray svg = e.value(QStringLiteral("svg")).toString().toUtf8();
		const QByteArray sound = QByteArray::fromBase64(e.value(QStringLiteral("sound")).toString().toLatin1());
		if(!IsId(emote) || !PictureFine(svg) || sound.isEmpty())
		{
			*why = QStringLiteral("this emote pack is damaged");
			return false;
		}
		pack.pictures.insert(emote, svg);
		pack.sounds.insert(emote, sound);
	}
	// Every pack but the free one comes as data (its emotes name their motions or carry them recorded): its name and each emote's
	// name, colour, motion and feeling (emotemotion.js packData checks them as it takes them); the session's names and your game
	// night learn them here
	const QJsonObject first = emotes.first().toObject();
	if(first.value(QStringLiteral("motion")).isString() || first.value(QStringLiteral("track")).isObject())
	{
		QJsonObject data = o;
		data.remove(QStringLiteral("format"));
		data.remove(QStringLiteral("version"));
		data.remove(QStringLiteral("licence"));
		QJsonArray list;
		for(const QJsonValue &v : emotes)
		{
			QJsonObject e = v.toObject();
			e.remove(QStringLiteral("svg"));
			e.remove(QStringLiteral("sound"));
			ids->push_back(e.value(QStringLiteral("id")).toString().toStdString());
			feelings->push_back(e.value(QStringLiteral("feeling")).toString().toStdString());
			list.append(e);
		}
		data.insert(QStringLiteral("emotes"), list);
		pack.data = QJsonDocument(data).toJson(QJsonDocument::Compact);
	}
	*out = pack;
	return true;
}

void LiveEmotes::refresh()
{
	// The list is compared with the kept files: before they are read, every pack would come again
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
			list_retry.Failed("The emote packs' list", reply->error() != QNetworkReply::NoError ? reply->errorString() : QStringLiteral("not a list"));
			return;
		}
		list_retry.Succeeded();
		listed_at = QDateTime::currentMSecsSinceEpoch();
		listed.clear();
		kofi.clear();
		pack_list.clear();
		static const QRegularExpression kofi_re(QStringLiteral("^[a-z0-9]{1,40}$"));
		for(const QJsonValue &v : o.value(QStringLiteral("emotes")).toArray())
		{
			const QJsonObject p = v.toObject();
			const QString id = p.value(QStringLiteral("id")).toString();
			if(!IsId(id) || id == QStringLiteral("free"))
				continue;
			const QString code = p.value(QStringLiteral("kofi")).toString().toLower();
			if(kofi_re.match(code).hasMatch())
				kofi.insert(id, code);
			const QString look = p.value(QStringLiteral("look")).toString();
			pack_list.append(QVariantMap{ { QStringLiteral("id"), id }, { QStringLiteral("name"), p.value(QStringLiteral("name")).toString().left(60) },
				{ QStringLiteral("kofi"), kofi.value(id) }, { QStringLiteral("look"), IsId(look) ? look : QString() },
				{ QStringLiteral("earned"), p.value(QStringLiteral("earned")).toBool() } });
			if(p.value(QStringLiteral("size")).toInt() > 0)
				listed.insert(id, std::max(1, p.value(QStringLiteral("version")).toInt(1)));
		}
		// Every released pack, so that a session finds them here: eight pictures and sounds each
		for(auto it = listed.constBegin(); it != listed.constEnd(); ++it)
		{
			if(packs.value(it.key()).version != it.value())
				Fetch(it.key(), it.value());
		}
		emit changed();
	});
}

void LiveEmotes::Fetch(const QString &id, int version)
{
	if(fetching.contains(id))
		return;
	fetching.insert(id);
	QUrl url(supporter::LooksUrl());
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	q.addQueryItem(QStringLiteral("emote"), id);
	url.setQuery(q);
	QNetworkRequest request(url);
	request.setTransferTimeout(30000);
	looksfetch::Get(net, request, this, [this, id, version](QNetworkReply *reply) {
		reply->deleteLater();
		fetching.remove(id);
		const QByteArray file = reply->read(qint64(coplay::kMaxEmotePackSize) + 1);
		QString why;
		if(reply->error() != QNetworkReply::NoError || !Take(file, id, &why))
		{
			qWarning("Emote pack %s not fetched: %s", qPrintable(id), qPrintable(why.isEmpty() ? reply->errorString() : why));
			return;
		}
		QDir().mkpath(Folder());
		for(const QString &old : QDir(Folder()).entryList({ id + QStringLiteral("-v*.psrptemote") }, QDir::Files))
			QFile::remove(Folder() + QStringLiteral("/") + old);
		QSaveFile f(FilePath(id, version));
		if(f.open(QIODevice::WriteOnly))
		{
			f.write(file);
			f.commit();
		}
	});
}

void LiveEmotes::want(const QString &pack)
{
	if(!IsId(pack) || pack == QStringLiteral("free") || packs.contains(pack))
		return;
	if(listed.contains(pack))
		Fetch(pack, listed.value(pack));
	// Not listed: ask again, at most every few minutes, and at once when the list is from before today's looks came out
	else if(QDateTime::currentMSecsSinceEpoch() - listed_at > kListSoonMs || releaseday::ListedBeforeToday(listed_at, QDateTime::currentDateTimeUtc()))
		refresh();
}

QString LiveEmotes::picture(const QString &pack, const QString &emote)
{
	if(!IsId(pack) || !IsId(emote))
		return QString();
	if(pack == QStringLiteral("free"))
		return QStringLiteral("qrc:/emotes/free/%1.svg").arg(emote);
	const QByteArray svg = Picture(pack, emote);
	if(svg.isEmpty())
	{
		QTimer::singleShot(0, this, [this, pack]() { want(pack); });
		return QString();
	}
	return QStringLiteral("data:image/svg+xml;base64,") + QString::fromLatin1(svg.toBase64());
}

QString LiveEmotes::shop(const QString &pack) const
{
	const QString code = kofi.value(pack);
	return code.isEmpty() ? QStringLiteral("https://ko-fi.com/crypto90/shop") : QStringLiteral("https://ko-fi.com/s/") + code;
}

QByteArray LiveEmotes::Picture(const QString &pack, const QString &emote) const
{
	if(pack == QStringLiteral("free"))
	{
		QFile f(QStringLiteral(":/emotes/free/%1.svg").arg(emote));
		return IsId(emote) && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	}
	return packs.value(pack).pictures.value(emote);
}

QByteArray LiveEmotes::Sound(const QString &pack, const QString &emote) const
{
	if(pack == QStringLiteral("free"))
	{
		QFile f(QStringLiteral(":/sounds/emotes/free/%1.mp3").arg(emote));
		return IsId(emote) && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	}
	return packs.value(pack).sounds.value(emote);
}
