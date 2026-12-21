// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SUPPORTERLINKS_H
#define CHIAKI_SUPPORTERLINKS_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <array>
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
/** The address of a room link: the page's address with "r/<name>", https://play.controltogether.com/r/nico. */
QString LinkUrl(const QString &name);
/** A room link's name: 3 to 24 of a-z, 0-9 and -, starting and ending with a letter or digit. */
bool ValidName(const QString &name);
/**
 * The name as its owner writes it, which the room's preview says ("Nico's room"): the same letters,
 * digits and dashes as the name, only capitals may differ.
 */
bool ValidSpelling(const QString &spelling, const QString &name);
/**
 * The name in "https://play.controltogether.com/r/nico" (any address whose path ends in "/r/nico", as
 * play.gamernova.net's of 0.8.1 to 0.9.0), or in the room links of 0.8.0 and before,
 * "https://play.gamernova.net/#r=nico"; empty if none. Typed
 * with capitals ("/r/Nico") it is the same name, in small letters.
 */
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

// ---- ownership proofs (coplay/ownership.h, docs/controller-skins.md "Ownership")

/** The public half of the looks server's proof key (PSRPT_PROOF_PUBKEY), or "" in a build without it. */
QString ProofPublicKey();
/** From then on (Unix seconds, 2027-03-01 UTC) skins and looks bought count only with their proof. */
constexpr qint64 kProofsNeededFrom = 1803859200;
/** Whether they need it now: in a build with the proof key, from kProofsNeededFrom on. */
bool ProofsNeeded();
/**
 * This installation's own key (an Ed25519 key pair made the first time and kept in the settings,
 * "ownership/installation", never shown or sent): its public half as base64url; `seed` gets the
 * private half, to sign a Hello with.
 */
QString InstallationKey(Settings *settings, std::array<uint8_t, 32> *seed = nullptr);
/**
 * Keeps the proofs the server gave out, all of them at once (it always sends every one there is),
 * and a supporter's proof kept before when they bring none (it comes only with the key, Proof()).
 */
void KeepProofs(Settings *settings, const QStringList &proofs);
/**
 * The kept proof that this installation owns this ("skin" or "look", id), valid now; "" for none.
 * ("supporter", coplay::kSupporterProofId): that it supports the project, for the heart in a session.
 */
QString ProofFor(Settings *settings, const QString &kind, const QString &id);
/** The ids of what this installation has a valid proof for ("skin" or "look"). */
QStringList Proven(Settings *settings, const QString &kind);

} // namespace supporter

/**
 * Redeems codes of the project's shop and renews supporter keys from a membership, at the looks
 * server (server/looks/psrpt_looks.php, actions redeem and renew). A buyer gets a purchase back with
 * the e-mail address of the Ko-fi order: a new code for a lost one (lost), a code in use on all its
 * computers moved to this one with a number sent to that address (move, move_confirm); and this
 * installation gives up its places on its codes (release). Answers on the thread it lives on.
 */
class ShopCodes : public QObject
{
	Q_OBJECT

	public:
		/**
		 * With `settings`, every request names this installation's key (InstallationKey()) and the
		 * ownership proofs an answer brings are kept (KeepProofs()).
		 */
		explicit ShopCodes(Settings *settings = nullptr, QObject *parent = nullptr);

		struct Answer
		{
			bool ok = false;
			/** The looks the code covers (redeem). */
			QStringList looks;
			/** The released controller skins the code covers, and how many it may still choose (redeem, choose). */
			QStringList skins;
			int skin_credits = 0;
			/** The code's or the installation's membership: "", "active", "ended", "waiting" or "full". */
			QString member;
			/** With an active membership: the supporter key, and until when it is paid (Unix seconds). */
			QString key;
			qint64 until = 0;
			/** Why not, in words. */
			QString error;
			/**
			 * Why not, for the app: "full" (redeem: in use on all its computers), "replaced" (a new code
			 * took its place), "wrong", "tries", "expired" or "none" (move_confirm), "unavailable" (the
			 * server offers no lost and no move), "rate_limited"; or "".
			 */
			QString reason;
			/** Redeem said "full": the code can be moved here with the e-mail address of its order. */
			bool movable = false;
			/** keep: the gift is safe with the linked address now (docs/kofi-link.md "Gifts kept"). */
			bool kept = false;
			/** move_confirm said "wrong": the tries left. */
			int left = -1;
			/** The ownership proofs of everything this installation owns (redeem, choose, move_confirm, proof). */
			QStringList proofs;
			/**
			 * A linked address's purchases (link_confirm, purchases; docs/kofi-link.md): maps with ref,
			 * looks, skins, skin_credits, member, used, most, here, given, at.
			 */
			QVariantList purchases;
			bool has_purchases = false;
			/** give: the new code for the gift, and its ref; invite: the Kindred set's code once it is ours. */
			QString code;
			QString ref;
			/** The nameplates the code covers (redeem). */
			QStringList plates;
			/** The code's emote packs and entrances (redeem, use). */
			QStringList emotes;
			QStringList entrances;
			/** invite (Bring your friends): our invite code, how many new friends vouched, whether the set is ours. */
			QString invite;
			int friends = 0;
			bool rewarded = false;
		};
		using Done = std::function<void(const Answer &)>;

		void Redeem(const QString &code, const QString &owner, Done done);
		/** One of the code's skin credits spent on this skin, for good; answers as Redeem. */
		void Choose(const QString &code, const QString &owner, const QString &skin, Done done);
		void Renew(const QString &owner, Done done);
		/** A new code for each code of the address, sent to it; answers ok whether or not it bought. */
		void Lost(const QString &email, Done done);
		/** A number to the address of the code's order, for moving the code to this installation. */
		void Move(const QString &code, const QString &owner, const QString &email, Done done);
		/** The number from the e-mail: answers as Redeem when the code moved here. */
		void MoveConfirm(const QString &code, const QString &owner, const QString &number, Done done);
		/** This installation gives up its places on all its codes. */
		void Release(const QString &owner, Done done);
		/**
		 * Fresh ownership proofs of everything this installation owns (kept as with every answer); with
		 * a supporter key, also the supporter's proof, which a Hello carries instead of the key.
		 */
		void Proof(const QString &owner, const QString &supporter_key, Done done);
		/** Bring your friends (docs/friends.md): our invite code and how far it is (Answer::invite, friends, rewarded, code). */
		void Invite(const QString &owner, Done done);
		/**
		 * As a friend new to ControlTogether who played 20 minutes with the one whose invite code `r` is:
		 * this installation's signed word. ok, or reason "already", "own" or "unknown" (it never can).
		 */
		void Vouch(const QString &r, Done done);
		/**
		 * Purchases linked by e-mail (docs/kofi-link.md): a number to the address, when it bought anything; with a
		 * gift's code, also to an address that bought nothing, to keep that gift with it ("Gifts kept").
		 */
		void Link(const QString &owner, const QString &email, const QString &gift, Done done);
		/** A gift (or a code opened here) kept with the linked address: Answer::kept. */
		void Keep(const QString &owner, const QString &code, Done done);
		/** The number from the e-mail: this installation is linked; answers with the purchases. */
		void LinkConfirm(const QString &owner, const QString &number, Done done);
		/** The linked address's purchases (reason "not_linked" without a link). */
		void Purchases(const QString &owner, Done done);
		/** One of them used here: answers as Redeem. */
		void Use(const QString &owner, const QString &ref, Done done);
		/** One nobody uses yet, as a gift: a new code (code, ref); again: one given before, once more. */
		void Give(const QString &owner, const QString &ref, bool again, Done done);
		/** This installation forgets its link. */
		void Unlink(const QString &owner, Done done);

	private:
		void Post(const QByteArray &body, Done done);
		/** "&inst=<this installation's key>", or "" without settings. */
		QByteArray Inst() const;
		QNetworkAccessManager *net;
		Settings *settings = nullptr;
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
			/** Resolve: its streamer's viewer queue is on (docs/viewer-queue.md): get in line there, no invite. */
			QString queue;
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
		/**
		 * Claims the name with the key (the first time) and says where it leads; spelling: the name as
		 * its owner writes it (ValidSpelling()), for the room's preview, or empty for the name itself.
		 */
		void Set(const QString &name, const QString &spelling, const QString &key, const QString &invite, const QString &web, Done done);
		/** The same with the viewer queue on: queue is its id, and invite and web are empty. */
		void Set(const QString &name, const QString &spelling, const QString &key, const QString &invite, const QString &web,
			const QString &queue, Done done);
		/** Says that nobody hosts on it any more. */
		void Clear(const QString &name, const QString &key, Done done = nullptr);
		/** Whether the name is free for this key, or already its own. */
		void Check(const QString &name, const QString &key, Done done);

	private:
		void Post(const QVariantMap &fields, Done done);
		QNetworkAccessManager *net;
};

#endif // CHIAKI_SUPPORTERLINKS_H
