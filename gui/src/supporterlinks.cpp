// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "supporterlinks.h"
#include "settings.h"

#include <algorithm>

#include <coplay/supporter.h>

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUrlQuery>

#ifndef PSRPT_SUPPORTER_PUBKEY
#define PSRPT_SUPPORTER_PUBKEY ""
#endif
#ifndef PSRPT_SERVER_BASE
#define PSRPT_SERVER_BASE "https://gamernova.net/api/"
#endif
#ifndef PSRPT_PAGE_URL
#define PSRPT_PAGE_URL "https://play.controltogether.com/"
#endif

namespace supporter {

bool Available()
{
	coplay::SupporterPublicKey pub;
	return coplay::SupporterPublicKeyFromText(PSRPT_SUPPORTER_PUBKEY, pub);
}

QString PublicKey()
{
	return QStringLiteral(PSRPT_SUPPORTER_PUBKEY);
}

QVariantMap Status(const QString &key)
{
	QVariantMap m;
	const QString text = key.trimmed();
	if(!Available())
	{
		m[QStringLiteral("state")] = QStringLiteral("unavailable");
		m[QStringLiteral("valid")] = false;
		m[QStringLiteral("text")] = QObject::tr("This build of the app knows no supporter keys.");
		return m;
	}
	if(text.isEmpty())
	{
		m[QStringLiteral("state")] = QStringLiteral("none");
		m[QStringLiteral("valid")] = false;
		m[QStringLiteral("text")] = QString();
		return m;
	}
	coplay::SupporterKey k;
	const coplay::SupporterCheck check = coplay::CheckSupporterKey(text.toStdString(), PSRPT_SUPPORTER_PUBKEY,
		QDateTime::currentSecsSinceEpoch(), {}, &k);
	const QString until = k.expires ? QDateTime::fromSecsSinceEpoch(k.expires).date().toString(Qt::ISODate) : QString();
	m[QStringLiteral("until")] = until;
	m[QStringLiteral("expires")] = static_cast<qint64>(k.expires);
	m[QStringLiteral("id")] = QString::fromStdString(k.id);
	m[QStringLiteral("valid")] = check == coplay::SupporterCheck::Valid;
	switch(check)
	{
		case coplay::SupporterCheck::Valid:
			m[QStringLiteral("state")] = QStringLiteral("valid");
			m[QStringLiteral("text")] = QObject::tr("Thank you! You are a supporter until %1.").arg(until);
			break;
		case coplay::SupporterCheck::Expired:
			m[QStringLiteral("state")] = QStringLiteral("expired");
			m[QStringLiteral("text")] = QObject::tr("This key ran out on %1. A new one comes with your next support.").arg(until);
			break;
		case coplay::SupporterCheck::Revoked:
			m[QStringLiteral("state")] = QStringLiteral("revoked");
			m[QStringLiteral("text")] = QObject::tr("This key was withdrawn.");
			break;
		case coplay::SupporterCheck::BadSignature:
		case coplay::SupporterCheck::Malformed:
			m[QStringLiteral("state")] = QStringLiteral("invalid");
			m[QStringLiteral("text")] = QObject::tr("This is not a supporter key of this project. Check that it was copied whole.");
			break;
		case coplay::SupporterCheck::NoPublicKey:
			m[QStringLiteral("state")] = QStringLiteral("unavailable");
			m[QStringLiteral("text")] = QObject::tr("This build of the app knows no supporter keys.");
			break;
	}
	return m;
}

bool Valid(const QString &key)
{
	return Status(key).value(QStringLiteral("valid")).toBool();
}

QString LinksUrl()
{
	return QStringLiteral(PSRPT_SERVER_BASE) + QStringLiteral("psrpt_links.php");
}

QString LinkUrl(const QString &name)
{
	// "/r/<name>": a path, which a chat app's preview fetcher sends to the server, so that the link
	// gets a preview of its own (server/links/psrpt_room_preview.php); what follows a "#" never
	// leaves the browser. The page's 404.html takes it where no server answers it (docs/supporters.md)
	QString page = QStringLiteral(PSRPT_PAGE_URL);
	if(!page.endsWith(QLatin1Char('/')))
		page += QLatin1Char('/');
	return page + QStringLiteral("r/") + name;
}

bool ValidName(const QString &name)
{
	static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,22}[a-z0-9]$"));
	return re.match(name).hasMatch() && !name.contains(QStringLiteral("--"));
}

bool ValidSpelling(const QString &spelling, const QString &name)
{
	// Letters of a-z and A-Z only: QString::toLower() also makes a "k" of the Kelvin sign
	static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9-]{3,24}$"));
	return ValidName(name) && re.match(spelling).hasMatch() && spelling.toLower() == name;
}

QString NameInLink(const QString &text)
{
	// As the page reads one (web/js/roomlinks.js): "…/r/nico", "/r/nico" or "r/nico", in the
	// address's path only (an invite's "#…" or "?…" may hold a path of its own); and as links of
	// 0.8.0 and before say it, "…#r=nico", "#r=nico" or "r=nico"
	const QString t = text.trimmed();
	static const QRegularExpression in_path(QStringLiteral("(?:^|/)r/([A-Za-z0-9-]{3,24})/?$"));
	static const QRegularExpression after_hash(QStringLiteral("(?:^|#)r=([A-Za-z0-9-]{3,24})(?:[&?]|$)"));
	static const QRegularExpression query_or_hash(QStringLiteral("[?#]"));
	const qsizetype end = t.indexOf(query_or_hash);
	QRegularExpressionMatch m = in_path.match(end < 0 ? t : t.left(end));
	if(!m.hasMatch())
		m = after_hash.match(t);
	// Typed with capitals, the same link (an owner's spelling in a preview may lead people to type it so)
	const QString name = m.hasMatch() ? m.captured(1).toLower() : QString();
	return ValidName(name) ? name : QString();
}

QString LooksUrl()
{
	return QStringLiteral(PSRPT_SERVER_BASE) + QStringLiteral("psrpt_looks.php");
}

QString OwnerToken(Settings *settings)
{
	QString owner = settings->GetLooksOwner();
	if(owner.length() != 43)
	{
		QByteArray raw(32, Qt::Uninitialized);
		for(int i = 0; i < raw.size(); i++)
			raw[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
		owner = QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
		settings->SetLooksOwner(owner);
	}
	return owner;
}

QString CodeIn(const QString &text)
{
	// 16 of 32 letters: no 0, 1, I or O, which are easily mixed up (server/looks/psrpt_looks.php)
	QString plain = text.trimmed().toUpper();
	if(plain.startsWith(QLatin1String("PSRPT-")))
		return QString();
	static const QRegularExpression sep(QStringLiteral("[\\s-]"));
	plain.remove(sep);
	static const QRegularExpression re(QStringLiteral("^[2-9A-HJ-NP-Z]{16}$"));
	if(!re.match(plain).hasMatch())
		return QString();
	return plain.mid(0, 4) + QLatin1Char('-') + plain.mid(4, 4) + QLatin1Char('-') + plain.mid(8, 4) + QLatin1Char('-') + plain.mid(12, 4);
}

} // namespace supporter

RoomLinks::RoomLinks(QObject *parent) : QObject(parent), net(new QNetworkAccessManager(this)) {}

static RoomLinks::Answer Read(QNetworkReply *reply)
{
	RoomLinks::Answer a;
	const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
	const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	a.ok = o.value(QStringLiteral("ok")).toBool();
	a.live = o.value(QStringLiteral("live")).toBool();
	a.invite = o.value(QStringLiteral("invite")).toString();
	a.web = o.value(QStringLiteral("web")).toString();
	a.free = o.value(QStringLiteral("free")).toBool();
	a.yours = o.value(QStringLiteral("yours")).toBool();
	a.refresh_ms = std::max(60000, o.value(QStringLiteral("refresh")).toInt(300000));
	a.error = o.value(QStringLiteral("error")).toString();
	if(!a.ok && a.error.isEmpty())
		a.error = status ? QObject::tr("The room links answered with %1.").arg(status) : reply->errorString();
	return a;
}

void RoomLinks::Resolve(const QString &name, Done done)
{
	QUrl url(supporter::LinksUrl());
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("v"), QStringLiteral("1"));
	q.addQueryItem(QStringLiteral("name"), name);
	url.setQuery(q);
	QNetworkRequest request(url);
	request.setTransferTimeout(15000);
	QNetworkReply *reply = net->get(request);
	connect(reply, &QNetworkReply::finished, this, [reply, done, name] {
		reply->deleteLater();
		const bool answered = reply->error() == QNetworkReply::NoError || reply->bytesAvailable() > 0;
		RoomLinks::Answer a = Read(reply);
		// In sentences, as the page for web browsers says them (web/js/roomlinks.js), not the server's words
		if(!a.ok)
		{
			const QString said = a.error;
			if(!answered)
				a.error = QObject::tr("The room link could not be looked up. Check your connection and try again.");
			else if(said == QLatin1String("no such room link"))
				a.error = QObject::tr("There is no room link \"%1\".").arg(name);
			else if(said == QLatin1String("the support behind this room link has ended"))
				a.error = QObject::tr("The room link \"%1\" is not in use any more.").arg(name);
			else if(said.startsWith(QLatin1String("The room links answered with")) || said.isEmpty())
				a.error = QObject::tr("The room link could not be looked up.");
		}
		if(done)
			done(a);
	});
}

void RoomLinks::Post(const QVariantMap &fields, Done done)
{
	// Every value percent-encoded as a whole: invites carry ':', '/', '?', '=' and '&'
	QByteArray body = "v=1";
	for(auto it = fields.constBegin(); it != fields.constEnd(); ++it)
		body += "&" + QUrl::toPercentEncoding(it.key()) + "=" + QUrl::toPercentEncoding(it.value().toString());
	QNetworkRequest request{QUrl(supporter::LinksUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setTransferTimeout(15000);
	QNetworkReply *reply = net->post(request, body);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		if(done)
			done(Read(reply));
	});
}

void RoomLinks::Set(const QString &name, const QString &spelling, const QString &key, const QString &invite, const QString &web, Done done)
{
	// Always a spelling, the name itself for none: the server keeps the one it has when none comes (an app of 0.8.0)
	Post({ { QStringLiteral("action"), QStringLiteral("set") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key },
		{ QStringLiteral("invite"), invite }, { QStringLiteral("web"), web },
		{ QStringLiteral("spelling"), supporter::ValidSpelling(spelling, name) ? spelling : name } }, done);
}

void RoomLinks::Clear(const QString &name, const QString &key, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("clear") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key } }, done);
}

void RoomLinks::Check(const QString &name, const QString &key, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("check") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key } }, done);
}

ShopCodes::ShopCodes(QObject *parent) : QObject(parent), net(new QNetworkAccessManager(this)) {}

void ShopCodes::Post(const QByteArray &body, Done done)
{
	QNetworkRequest request{QUrl(supporter::LooksUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setTransferTimeout(15000);
	QNetworkReply *reply = net->post(request, body);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		Answer a;
		const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		static const QRegularExpression id_re(QStringLiteral("^[a-z0-9][a-z0-9-]{0,39}$"));
		a.ok = reply->error() == QNetworkReply::NoError && o.value(QStringLiteral("ok")).toBool();
		for(const QJsonValue &v : o.value(QStringLiteral("looks")).toArray())
		{
			if(id_re.match(v.toString()).hasMatch())
				a.looks.append(v.toString());
		}
		for(const QJsonValue &v : o.value(QStringLiteral("skins")).toArray())
		{
			if(id_re.match(v.toString()).hasMatch())
				a.skins.append(v.toString());
		}
		a.skin_credits = std::max(0, o.value(QStringLiteral("skin_credits")).toInt(0));
		a.member = o.value(QStringLiteral("member")).toString();
		a.key = o.value(QStringLiteral("key")).toString().trimmed();
		a.until = static_cast<qint64>(o.value(QStringLiteral("until")).toDouble());
		a.error = o.value(QStringLiteral("error")).toString();
		a.reason = o.value(QStringLiteral("code")).toString();
		a.movable = o.value(QStringLiteral("move")).toBool();
		a.left = o.value(QStringLiteral("left")).toInt(-1);
		if(!a.ok && a.error.isEmpty())
			a.error = status ? QObject::tr("The project's server answered with %1.").arg(status) : reply->errorString();
		if(done)
			done(a);
	});
}

void ShopCodes::Redeem(const QString &code, const QString &owner, Done done)
{
	Post("v=1&action=redeem&code=" + QUrl::toPercentEncoding(code) + "&owner=" + QUrl::toPercentEncoding(owner), done);
}

void ShopCodes::Choose(const QString &code, const QString &owner, const QString &skin, Done done)
{
	Post("v=1&action=choose&code=" + QUrl::toPercentEncoding(code) + "&owner=" + QUrl::toPercentEncoding(owner)
		+ "&skin=" + QUrl::toPercentEncoding(skin), done);
}

void ShopCodes::Renew(const QString &owner, Done done)
{
	Post("v=1&action=renew&owner=" + QUrl::toPercentEncoding(owner), done);
}

void ShopCodes::Lost(const QString &email, Done done)
{
	Post("v=1&action=lost&email=" + QUrl::toPercentEncoding(email), done);
}

void ShopCodes::Move(const QString &code, const QString &owner, const QString &email, Done done)
{
	Post("v=1&action=move&code=" + QUrl::toPercentEncoding(code) + "&owner=" + QUrl::toPercentEncoding(owner)
		+ "&email=" + QUrl::toPercentEncoding(email), done);
}

void ShopCodes::MoveConfirm(const QString &code, const QString &owner, const QString &number, Done done)
{
	Post("v=1&action=move_confirm&code=" + QUrl::toPercentEncoding(code) + "&owner=" + QUrl::toPercentEncoding(owner)
		+ "&number=" + QUrl::toPercentEncoding(number), done);
}

void ShopCodes::Release(const QString &owner, Done done)
{
	Post("v=1&action=release&owner=" + QUrl::toPercentEncoding(owner), done);
}
