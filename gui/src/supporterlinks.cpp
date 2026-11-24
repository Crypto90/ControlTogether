// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "supporterlinks.h"

#include <coplay/supporter.h>

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrlQuery>

#ifndef PSRPT_SUPPORTER_PUBKEY
#define PSRPT_SUPPORTER_PUBKEY ""
#endif
#ifndef PSRPT_SERVER_BASE
#define PSRPT_SERVER_BASE "https://gamernova.net/api/"
#endif
#ifndef PSRPT_PAGE_URL
#define PSRPT_PAGE_URL "https://play.gamernova.net/"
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
	return QStringLiteral(PSRPT_PAGE_URL) + QStringLiteral("#r=") + name;
}

bool ValidName(const QString &name)
{
	static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9-]{1,22}[a-z0-9]$"));
	return re.match(name).hasMatch() && !name.contains(QStringLiteral("--"));
}

QString NameInLink(const QString &text)
{
	static const QRegularExpression re(QStringLiteral("#r=([a-z0-9-]{3,24})(?:[&?]|$)"));
	const QRegularExpressionMatch m = re.match(text.trimmed());
	const QString name = m.hasMatch() ? m.captured(1) : QString();
	return ValidName(name) ? name : QString();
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
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		if(done)
			done(Read(reply));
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

void RoomLinks::Set(const QString &name, const QString &key, const QString &invite, const QString &web, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("set") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key },
		{ QStringLiteral("invite"), invite }, { QStringLiteral("web"), web } }, done);
}

void RoomLinks::Clear(const QString &name, const QString &key, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("clear") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key } }, done);
}

void RoomLinks::Check(const QString &name, const QString &key, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("check") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key } }, done);
}
