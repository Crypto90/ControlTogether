// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SUPPORTERLINKS_H
#define CHIAKI_SUPPORTERLINKS_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class QNetworkAccessManager;
class Settings;

/*
 * Supporters in the app (docs/supporters.md): whether the key in the settings is valid with the
 * project's public key (PSRPT_SUPPORTER_PUBKEY), and room links, an address of one's own that
 * leads to the session one hosts (server/links/psrpt_links.php).
 */
namespace supporter {

/** Whether this build knows supporters at all (it has the project's public key). */
bool Available();
/**
 * What the key says: state ("none", "valid", "expired", "revoked", "invalid", "unavailable"),
 * valid (bool), until (yyyy-MM-dd, local), text (in words, for the settings), id.
 */
QVariantMap Status(const QString &key);
bool Valid(const QString &key);
/** The project's public key, as the host checks guests' keys with it. */
QString PublicKey();
/** Where the room links are kept. */
QString LinksUrl();
/** The address of a room link: the page with "#r=<name>". */
QString LinkUrl(const QString &name);
/** A room link's name: 3 to 24 of a-z, 0-9 and -, starting and ending with a letter or digit. */
bool ValidName(const QString &name);
/** The name in "https://play.gamernova.net/#r=nico" (or any text with "#r=nico"); empty if none. */
QString NameInLink(const QString &text);
/**
 * Where the project's looks and the codes of its shop are (server/looks/psrpt_looks.php). Built in,
 * never a setting: the supporter key, the owner token and the codes go there and nowhere else.
 */
QString LooksUrl();
/**
 * This installation's owner token for the looks server (server/looks/README.md): 32 random bytes in
 * base64url, made the first time it is needed and kept in the settings ("looks/owner"), never shown.
 */
QString OwnerToken(Settings *settings);
/** A code from the e-mail of a Ko-fi order in its form XXXX-XXXX-XXXX-XXXX (any case, dashes or spaces typed), or "". */
QString CodeIn(const QString &text);

} // namespace supporter

/**
 * Redeems codes of the project's shop and renews supporter keys from a membership, at the looks
 * server (server/looks/psrpt_looks.php, actions redeem and renew); answers on the thread it lives on.
 */
class ShopCodes : public QObject
{
	Q_OBJECT

	public:
		explicit ShopCodes(QObject *parent = nullptr);

		struct Answer
		{
			bool ok = false;
			/** The looks the code covers (redeem). */
			QStringList looks;
			/** The code's or the installation's membership: "", "active", "ended", "waiting" or "full". */
			QString member;
			/** With an active membership: the supporter key, and until when it is paid (Unix seconds). */
			QString key;
			qint64 until = 0;
			/** Why not, in words. */
			QString error;
		};
		using Done = std::function<void(const Answer &)>;

		void Redeem(const QString &code, const QString &owner, Done done);
		void Renew(const QString &owner, Done done);

	private:
		void Post(const QByteArray &body, Done done);
		QNetworkAccessManager *net;
};

/** Talks to the room links: one per user of them, answers on the thread it lives on. */
class RoomLinks : public QObject
{
	Q_OBJECT

	public:
		explicit RoomLinks(QObject *parent = nullptr);

		struct Answer
		{
			bool ok = false;
			/** Somebody hosts on it right now (Resolve). */
			bool live = false;
			QString invite;
			QString web;
			/** Check: free to take, or already this key's. */
			bool free = false;
			bool yours = false;
			/** How often to send the invite again while hosting, in ms (Set). */
			int refresh_ms = 300000;
			QString error;
		};
		using Done = std::function<void(const Answer &)>;

		/** Where a room link leads right now. */
		void Resolve(const QString &name, Done done);
		/** Claims the name with the key (the first time) and says where it leads. */
		void Set(const QString &name, const QString &key, const QString &invite, const QString &web, Done done);
		/** Says that nobody hosts on it any more. */
		void Clear(const QString &name, const QString &key, Done done = nullptr);
		/** Whether the name is free for this key, or already its own. */
		void Check(const QString &name, const QString &key, Done done);

	private:
		void Post(const QVariantMap &fields, Done done);
		QNetworkAccessManager *net;
};

#endif // CHIAKI_SUPPORTERLINKS_H
