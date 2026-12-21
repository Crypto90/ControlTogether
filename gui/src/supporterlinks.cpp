// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "supporterlinks.h"
#include "settings.h"

#include <algorithm>

#include <coplay/supporter.h>
#include <coplay/ownership.h>
#include <coplay/crypto.h>
#include <coplay/nameplates.h>

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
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

#ifndef PSRPT_PROOF_PUBKEY
#define PSRPT_PROOF_PUBKEY ""
#endif

QString ProofPublicKey()
{
	return QStringLiteral(PSRPT_PROOF_PUBKEY);
}

bool ProofsNeeded()
{
	return !ProofPublicKey().isEmpty() && QDateTime::currentSecsSinceEpoch() >= kProofsNeededFrom;
}

QString InstallationKey(Settings *settings, std::array<uint8_t, 32> *seed)
{
	coplay::InstallationPrivateKey priv{};
	coplay::InstallationPublicKey pub{};
	const QByteArray kept = QByteArray::fromBase64(settings->GetValue(QStringLiteral("ownership/installation")).toByteArray(),
		QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	bool have = kept.size() == 32;
	if(have)
	{
		std::copy(kept.begin(), kept.end(), priv.begin());
		have = coplay::InstallationPublicFromPrivate(priv, pub);
	}
	if(!have)
	{
		if(!coplay::GenerateInstallationKey(priv, pub))
			return QString();
		const QByteArray raw(reinterpret_cast<const char *>(priv.data()), static_cast<int>(priv.size()));
		settings->SetValue(QStringLiteral("ownership/installation"),
			QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
	}
	if(seed)
		*seed = priv;
	return QString::fromStdString(coplay::InstallationKeyToText(pub));
}

void KeepProofs(Settings *settings, const QStringList &proofs)
{
	// A supporter's proof comes only with the key (action=proof): an answer without one keeps the one kept
	QStringList keep = proofs;
	const std::string pub = ProofPublicKey().toStdString();
	auto supporters = [&pub](const QString &text) {
		coplay::OwnershipProof proof;
		return !pub.empty() && coplay::CheckOwnershipProof(text.toStdString(), pub, QDateTime::currentSecsSinceEpoch(), &proof) == coplay::OwnershipCheck::Valid
			&& proof.kind == "supporter";
	};
	if(std::none_of(keep.begin(), keep.end(), supporters))
	{
		for(const QString &text : settings->GetValue(QStringLiteral("ownership/proofs")).toStringList())
		{
			if(supporters(text))
				keep.append(text);
		}
	}
	settings->SetValue(QStringLiteral("ownership/proofs"), keep);
}

QString ProofFor(Settings *settings, const QString &kind, const QString &id)
{
	const std::string pub = ProofPublicKey().toStdString();
	if(pub.empty() || id.isEmpty())
		return QString();
	const QString mine = InstallationKey(settings);
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	for(const QString &text : settings->GetValue(QStringLiteral("ownership/proofs")).toStringList())
	{
		coplay::OwnershipProof proof;
		if(coplay::CheckOwnershipProof(text.toStdString(), pub, now, &proof) == coplay::OwnershipCheck::Valid
			&& QString::fromStdString(proof.installation) == mine && QString::fromStdString(proof.kind) == kind
			&& QString::fromStdString(proof.id) == id)
			return text;
	}
	return QString();
}

QStringList Proven(Settings *settings, const QString &kind)
{
	QStringList ids;
	const std::string pub = ProofPublicKey().toStdString();
	if(pub.empty())
		return ids;
	const QString mine = InstallationKey(settings);
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	for(const QString &text : settings->GetValue(QStringLiteral("ownership/proofs")).toStringList())
	{
		coplay::OwnershipProof proof;
		if(coplay::CheckOwnershipProof(text.toStdString(), pub, now, &proof) == coplay::OwnershipCheck::Valid
			&& QString::fromStdString(proof.installation) == mine && QString::fromStdString(proof.kind) == kind)
			ids.append(QString::fromStdString(proof.id));
	}
	return ids;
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
	a.queue = o.value(QStringLiteral("queue")).toString();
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
	Set(name, spelling, key, invite, web, QString(), done);
}

void RoomLinks::Set(const QString &name, const QString &spelling, const QString &key, const QString &invite, const QString &web,
	const QString &queue, Done done)
{
	// Always a spelling, the name itself for none: the server keeps the one it has when none comes (an app of 0.8.0)
	QVariantMap fields = { { QStringLiteral("action"), QStringLiteral("set") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key },
		{ QStringLiteral("invite"), invite }, { QStringLiteral("web"), web },
		{ QStringLiteral("spelling"), supporter::ValidSpelling(spelling, name) ? spelling : name } };
	if(!queue.isEmpty())
		fields[QStringLiteral("queue")] = queue;
	Post(fields, done);
}

void RoomLinks::Clear(const QString &name, const QString &key, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("clear") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key } }, done);
}

void RoomLinks::Check(const QString &name, const QString &key, Done done)
{
	Post({ { QStringLiteral("action"), QStringLiteral("check") }, { QStringLiteral("name"), name }, { QStringLiteral("key"), key } }, done);
}

ShopCodes::ShopCodes(Settings *settings, QObject *parent) : QObject(parent), net(new QNetworkAccessManager(this)), settings(settings) {}

QByteArray ShopCodes::Inst() const
{
	if(!settings)
		return QByteArray();
	const QString inst = supporter::InstallationKey(settings);
	return inst.isEmpty() ? QByteArray() : "&inst=" + QUrl::toPercentEncoding(inst);
}

void ShopCodes::Post(const QByteArray &body, Done done)
{
	QNetworkRequest request{QUrl(supporter::LooksUrl())};
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
	request.setTransferTimeout(15000);
	QNetworkReply *reply = net->post(request, body);
	QPointer<ShopCodes> self(this);
	connect(reply, &QNetworkReply::finished, this, [self, reply, done] {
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
		for(const QJsonValue &v : o.value(QStringLiteral("plates")).toArray())
		{
			if(coplay::NameplateIdForm(v.toString().toStdString()))
				a.plates.append(v.toString());
		}
		for(const QJsonValue &v : o.value(QStringLiteral("emotes")).toArray())
		{
			if(id_re.match(v.toString()).hasMatch())
				a.emotes.append(v.toString());
		}
		for(const QJsonValue &v : o.value(QStringLiteral("entrances")).toArray())
		{
			if(id_re.match(v.toString()).hasMatch())
				a.entrances.append(v.toString());
		}
		// Bring your friends (action=invite)
		static const QRegularExpression invite_re(QStringLiteral("^[2-9a-hjkmnp-z]{10}$"));
		if(a.ok && invite_re.match(o.value(QStringLiteral("r")).toString()).hasMatch())
		{
			a.invite = o.value(QStringLiteral("r")).toString();
			a.friends = std::clamp(o.value(QStringLiteral("friends")).toInt(0), 0, 3);
			a.rewarded = o.value(QStringLiteral("rewarded")).toBool();
		}
		a.member = o.value(QStringLiteral("member")).toString();
		a.key = o.value(QStringLiteral("key")).toString().trimmed();
		a.until = static_cast<qint64>(o.value(QStringLiteral("until")).toDouble());
		a.error = o.value(QStringLiteral("error")).toString();
		// "code" is a reason in an error, a new code in give's answer
		a.reason = a.ok ? QString() : o.value(QStringLiteral("code")).toString();
		a.movable = o.value(QStringLiteral("move")).toBool();
		a.kept = o.value(QStringLiteral("kept")).toBool();
		a.left = o.value(QStringLiteral("left")).toInt(-1);
		for(const QJsonValue &v : o.value(QStringLiteral("proofs")).toArray())
		{
			const QString proof = v.toString();
			if(proof.startsWith(QLatin1String(coplay::kOwnershipProofPrefix)) && proof.size() <= static_cast<int>(coplay::kMaxOwnershipProofText))
				a.proofs.append(proof);
		}
		// Every proof there is comes at once: they take the place of those kept (an answer without
		// any, from a server that gives out none, leaves them)
		if(a.ok && self && self->settings && o.contains(QStringLiteral("proofs")) && !a.proofs.isEmpty())
			supporter::KeepProofs(self->settings, a.proofs);
		// A linked address's purchases: only well-formed entries, never a code among them
		static const QRegularExpression ref_re(QStringLiteral("^[0-9a-f]{16}$"));
		a.has_purchases = o.value(QStringLiteral("purchases")).isArray();
		for(const QJsonValue &v : o.value(QStringLiteral("purchases")).toArray())
		{
			const QJsonObject p = v.toObject();
			if(!ref_re.match(p.value(QStringLiteral("ref")).toString()).hasMatch())
				continue;
			auto ids = [&](const char *key) {
				QStringList out;
				for(const QJsonValue &l : p.value(QLatin1String(key)).toArray())
					if(id_re.match(l.toString()).hasMatch())
						out.append(l.toString());
				return out;
			};
			a.purchases.append(QVariantMap{ { QStringLiteral("ref"), p.value(QStringLiteral("ref")).toString() },
				{ QStringLiteral("looks"), ids("looks") }, { QStringLiteral("skins"), ids("skins") },
				{ QStringLiteral("emotes"), ids("emotes") }, { QStringLiteral("plates"), ids("plates") }, { QStringLiteral("entrances"), ids("entrances") },
				{ QStringLiteral("skin_credits"), std::max(0, p.value(QStringLiteral("skin_credits")).toInt(0)) },
				{ QStringLiteral("member"), p.value(QStringLiteral("member")).toString().left(40) },
				// One of a set's codes (matching skins): a gift of it is match:<set>
				{ QStringLiteral("set"), id_re.match(p.value(QStringLiteral("set")).toString()).hasMatch() ? p.value(QStringLiteral("set")).toString() : QString() },
				{ QStringLiteral("used"), std::max(0, p.value(QStringLiteral("used")).toInt(0)) },
				{ QStringLiteral("most"), std::max(0, p.value(QStringLiteral("most")).toInt(0)) },
				{ QStringLiteral("here"), p.value(QStringLiteral("here")).toBool() },
				{ QStringLiteral("given"), p.value(QStringLiteral("given")).toBool() },
				// A gift a friend sent, kept with this address (docs/kofi-link.md "Gifts kept")
				{ QStringLiteral("gift"), p.value(QStringLiteral("gift")).toBool() },
				{ QStringLiteral("at"), p.value(QStringLiteral("at")).toDouble() } });
		}
		static const QRegularExpression code_re(QStringLiteral("^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$"));
		if(code_re.match(o.value(QStringLiteral("code")).toString()).hasMatch())
			a.code = o.value(QStringLiteral("code")).toString();
		if(ref_re.match(o.value(QStringLiteral("ref")).toString()).hasMatch())
			a.ref = o.value(QStringLiteral("ref")).toString();
		if(!a.ok && a.error.isEmpty())
			a.error = status ? QObject::tr("The project's server answered with %1.").arg(status) : reply->errorString();
		if(done)
			done(a);
	});
}

void ShopCodes::Redeem(const QString &code, const QString &owner, Done done)
{
	Post("v=1&action=redeem&code=" + QUrl::toPercentEncoding(code) + "&owner=" + QUrl::toPercentEncoding(owner) + Inst(), done);
}

void ShopCodes::Choose(const QString &code, const QString &owner, const QString &skin, Done done)
{
	// "ref:<ref>": a purchase used through the e-mail link, chosen by its ref (no code here)
	const QByteArray which = code.startsWith(QLatin1String("ref:")) ? "ref=" + QUrl::toPercentEncoding(code.mid(4)) : "code=" + QUrl::toPercentEncoding(code);
	Post("v=1&action=choose&" + which + "&owner=" + QUrl::toPercentEncoding(owner) + "&skin=" + QUrl::toPercentEncoding(skin) + Inst(), done);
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
		+ "&number=" + QUrl::toPercentEncoding(number) + Inst(), done);
}

void ShopCodes::Link(const QString &owner, const QString &email, const QString &gift, Done done)
{
	Post("v=1&action=link&owner=" + QUrl::toPercentEncoding(owner) + "&email=" + QUrl::toPercentEncoding(email)
		+ (gift.isEmpty() ? QByteArray() : "&gift=" + QUrl::toPercentEncoding(gift)), done);
}

void ShopCodes::Keep(const QString &owner, const QString &code, Done done)
{
	Post("v=1&action=keep&owner=" + QUrl::toPercentEncoding(owner) + "&code=" + QUrl::toPercentEncoding(code), done);
}

void ShopCodes::LinkConfirm(const QString &owner, const QString &number, Done done)
{
	Post("v=1&action=link_confirm&owner=" + QUrl::toPercentEncoding(owner) + "&number=" + QUrl::toPercentEncoding(number), done);
}

void ShopCodes::Purchases(const QString &owner, Done done)
{
	Post("v=1&action=purchases&owner=" + QUrl::toPercentEncoding(owner), done);
}

void ShopCodes::Use(const QString &owner, const QString &ref, Done done)
{
	Post("v=1&action=use&owner=" + QUrl::toPercentEncoding(owner) + "&ref=" + QUrl::toPercentEncoding(ref) + Inst(), done);
}

void ShopCodes::Give(const QString &owner, const QString &ref, bool again, Done done)
{
	Post("v=1&action=give&owner=" + QUrl::toPercentEncoding(owner) + "&ref=" + QUrl::toPercentEncoding(ref) + (again ? "&again=1" : ""), done);
}

void ShopCodes::Unlink(const QString &owner, Done done)
{
	Post("v=1&action=unlink&owner=" + QUrl::toPercentEncoding(owner), done);
}

void ShopCodes::Release(const QString &owner, Done done)
{
	Post("v=1&action=release&owner=" + QUrl::toPercentEncoding(owner), done);
}

void ShopCodes::Invite(const QString &owner, Done done)
{
	Post("v=1&action=invite&owner=" + QUrl::toPercentEncoding(owner), done);
}

void ShopCodes::Vouch(const QString &r, Done done)
{
	// This installation's key signs only an invite code: "psrpt-vouch1 <r>"
	static const QRegularExpression invite_re(QStringLiteral("^[2-9a-hjkmnp-z]{10}$"));
	std::array<uint8_t, 32> seed{};
	const QString inst = settings ? supporter::InstallationKey(settings, &seed) : QString();
	coplay::InstallationSignature sig{};
	const std::string words = "psrpt-vouch1 " + r.toStdString();
	if(!invite_re.match(r).hasMatch() || inst.isEmpty()
		|| !coplay::SignWithInstallation(seed, std::vector<uint8_t>(words.begin(), words.end()), sig))
	{
		if(done)
			done(Answer());
		return;
	}
	Post("v=1&action=vouch&r=" + r.toLatin1() + "&inst=" + QUrl::toPercentEncoding(inst)
		+ "&sig=" + QByteArray::fromStdString(coplay::Base64UrlEncode(sig.data(), sig.size())), done);
}

void ShopCodes::Proof(const QString &owner, const QString &supporter_key, Done done)
{
	// The supporter key goes to the project's own looks server only, for the supporter's proof
	Post("v=1&action=proof&owner=" + QUrl::toPercentEncoding(owner) + Inst()
		+ (supporter_key.isEmpty() ? QByteArray() : "&key=" + QUrl::toPercentEncoding(supporter_key)), done);
}
