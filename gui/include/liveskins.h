// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVESKINS_H
#define CHIAKI_LIVESKINS_H

#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "listcache.h"
#include "looksfetch.h"

class QNetworkAccessManager;
class ShopCodes;
class Settings;

/**
 * Controller skins for the settings page and the session (docs/controller-skins.md): the released
 * skins of the project's server (server/looks/psrpt_looks.php), their files fetched and kept in the
 * data folder (skins/), which of them are this installation's (all of them with a valid supporter
 * key; bought ones for good), the codes that still hold skins to choose, and one's own look, which
 * everybody in a session sees. QML: Chiaki.skins.
 */
class LiveSkins : public QObject
{
	Q_OBJECT
	/**
	 * The released skins: {id, name, family, look, owned, store}, store the id of its file in
	 * skins::Store once it is here (for image://skin/), "" while it is fetched. A matching skin
	 * also has its set: set, setName, setOf (2 or 4 friends), setKofi, setAbout.
	 */
	Q_PROPERTY(QVariantList skins READ skins NOTIFY changed)
	/** One's own look: "" (none), "colour:<free colour>" or "skin:<id>". */
	Q_PROPERTY(QString mine READ mine WRITE setMine NOTIFY changed)
	/**
	 * Controller shape: "" (Automatic, the controller one holds), "ds" (PS5), "ds4" (PS4) or "xb"
	 * (Xbox). Everybody's apps and pages draw one's controller so, in one's skin or free colour.
	 */
	Q_PROPERTY(QString shape READ shape WRITE setShape NOTIFY changed)
	/**
	 * One's nameplate (docs/controller-skins.md "Nameplates"): its id, "" for none. Friends and everybody
	 * in a session see it round one's picture and in one's name, while one owns it.
	 */
	Q_PROPERTY(QString plate READ plate WRITE setPlate NOTIFY changed)
	/** Every nameplate: {id, owned, sold (false: earned only, Kindred)}, in the order of coplay/nameplates.h. */
	Q_PROPERTY(QVariantList plates READ plates NOTIFY changed)
	/**
	 * The looks' own nameplates the looks server lists (out with their looks): their data, as
	 * controls/nameplates.mjs addPlates() takes them (Nameplate.qml, NameText.qml).
	 */
	Q_PROPERTY(QVariantList servedPlates READ servedPlates NOTIFY changed)
	/**
	 * Goes up whenever servedPlates changes: QML reads the list again only then (nameplates.mjs addPlatesOf()), as
	 * every read copies all of it and every nameplate drawn asks.
	 */
	Q_PROPERTY(int platesRevision READ platesRevision NOTIFY changed)
	/**
	 * One's entrance (docs/entrances.md): how one arrives over the game picture when one comes into a
	 * session, which everybody already in it sees. Its id, "" for Pop in (everybody's); another shows
	 * only while one owns it. setEntrance() changes it (also from QML: Use the whole set).
	 */
	Q_PROPERTY(QString entrance READ entrance WRITE setEntrance NOTIFY changed)
	/**
	 * Every entrance one can wear: {id, owned, sold (false: earned only, Kindred), look (a look's own:
	 * its look's id), kofi (its Ko-fi item, "" for none)}: the apps' own (coplay/entrances.h), then the
	 * looks' own the looks server lists (out with their looks). Pop in is not in it: everybody's.
	 */
	Q_PROPERTY(QVariantList entrances READ entrances NOTIFY changed)
	/** What the others see of it now: {kind: "none"|"colour"|"skin", colour, skin (id), store}. */
	Q_PROPERTY(QVariantMap shown READ shown NOTIFY changed)
	/**
	 * One's own controller as friends see it next to one's name (OwnPad: a skin or a free colour, on its shape,
	 * {} for none): the start page's You play as and one's row in Friends show it too.
	 */
	Q_PROPERTY(QVariantMap ownPad READ ownPad NOTIFY changed)
	/** A valid supporter key: every skin is one's own. */
	Q_PROPERTY(bool supporter READ supporter NOTIFY changed)
	/** Codes with skins still to choose: {code (its last four), left}. */
	Q_PROPERTY(QVariantList credits READ credits NOTIFY changed)
	/** The free colours (folders of the CryptoPad pictures), "PS5" being white. */
	Q_PROPERTY(QStringList colours READ colours CONSTANT)
	/**
	 * The PS4's and the Xbox controller's own free colour (since 0.9.8, as in CryptoPad): one of their
	 * folders ("PS4 (white)", "Xbox (blue)"), or "" for the nearest of the PS5 colour. Choosing one
	 * makes one's look a free colour (`mine`), with the PS5 colour chosen last.
	 */
	Q_PROPERTY(QString colourDs4 READ colourDs4 WRITE setColourDs4 NOTIFY changed)
	Q_PROPERTY(QString colourXb READ colourXb WRITE setColourXb NOTIFY changed)
	/** The PS5 colour chosen last ("PS5" at first), also while one's look is a skin or none. */
	Q_PROPERTY(QString colourDs READ colourDs NOTIFY changed)
	/**
	 * Demo (as in CryptoPad): one's controller plays by itself, on the Controller skins page and in
	 * OBS while no session runs, for setting up a scene without a controller. Not kept: off at start.
	 */
	Q_PROPERTY(bool demo READ demo WRITE setDemo NOTIFY demoChanged)
	Q_PROPERTY(bool busy READ busy NOTIFY changed)
	/** Why the list could not be fetched, or ""; what came of the last choice, or "". */
	Q_PROPERTY(QString problem READ problem NOTIFY changed)
	Q_PROPERTY(QString note READ note NOTIFY changed)
	/**
	 * The skin made for next week's look, ahead of the look's day, as the look itself is teased: {tease
	 * (a data: URL of its tease made large), hint (the look's), from, day, date, weekday, days, when};
	 * empty without one. Never its id or name: the server tells neither before the day.
	 */
	Q_PROPERTY(QVariantMap nextSkin READ nextSkin NOTIFY changed)
	/** The memberships sold for a time, from the server's list: [{tier, kofi, lengths: [{months, price}]}] (friendgift::Catalogue). */
	Q_PROPERTY(QVariantList memberships READ memberships NOTIFY changed)

	public:
		LiveSkins(Settings *settings, QObject *parent = nullptr);

		QVariantList skins() const;
		QString mine() const;
		void setMine(const QString &value);
		QString shape() const;
		void setShape(const QString &value);
		QString plate() const;
		QVariantMap ownPad() const { return OwnPad(settings); }
		void setPlate(const QString &value);
		QVariantList plates() const;
		QVariantList servedPlates() const { return served_plates; }
		int platesRevision() const { return plates_rev; }
		QString entrance() const;
		/** Wears entrance `id` from the next session on, while one owns it; "" for Pop in. */
		Q_INVOKABLE void setEntrance(const QString &id);
		QVariantList entrances() const;
		/** Whether this installation may arrive in entrance `id`: Pop in always; a supporter every one sold; else by its proof. */
		Q_INVOKABLE bool entranceOwned(const QString &id) const;
		QVariantMap shown() const;
		bool supporter() const;
		QVariantList credits() const;
		QStringList colours() const;
		bool busy() const { return fetching > 0 || choosing; }
		QString problem() const { return problem_text; }
		QString note() const { return note_text; }
		QVariantMap nextSkin() const;
		QVariantList memberships() const { return member_list; }

		/** Fetches the list and the files not here yet, and asks again what the codes with credits hold. */
		Q_INVOKABLE void refresh();
		/** Spends one of the code's credits (its last four, as in credits) on this skin, for good. */
		Q_INVOKABLE void choose(const QString &code_end, const QString &skin);
		/** What QML needs to stack a skin of skins::Store (skins::Store::Describe). */
		Q_INVOKABLE QVariantMap describe(const QString &store) const;
		/**
		 * Whether one may send from an emote pack (docs/emotes.md): the free one, a supporter's every one
		 * but an earned one (Kindred), or one whose proof is kept here (StreamSession::coplayEmotePacks
		 * outside a session). Stream scenes' Use the whole set asks it.
		 */
		Q_INVOKABLE bool emotePackOwned(const QString &pack) const;

		/** What a redeemed code brought (QmlSettings::TakeRedeemed): its skins, and how many it may still choose. */
		void TakeCode(const QString &code, const QStringList &skins, int credits);
		/**
		 * One's own look for a session: kind (coplay::LookKind as int: 0 none, 1 colour, 2 skin), the
		 * colour, and for a skin its signed file.
		 */
		int OwnLookKind() const;
		QString OwnColour() const;
		QByteArray OwnSkinFile() const;
		/**
		 * The same from the settings and the files kept, for a session started anywhere: kind (0 none,
		 * 1 a free colour, 2 a skin), the colour, and for a skin its file (only one that is one's own
		 * and the project's).
		 */
		static int OwnLook(Settings *settings, QString *colour, QByteArray *file, QString *colour_ds4 = nullptr, QString *colour_xb = nullptr,
			QString *proof = nullptr);
		/**
		 * One's controller as friends and a public room show it (docs/friends.md "Their controller"):
		 * {kind "skin", id, shape} or {kind "colour", colour, own, shape}, empty for none; on the
		 * shape chosen (Automatic: the PS4's or the Xbox one where only that one has a colour of its
		 * own, else the PS5 one). `proof` gets a bought skin's ownership proof.
		 */
		static QVariantMap OwnPad(Settings *settings, QString *proof = nullptr);
		/**
		 * The nameplate others see (docs/controller-skins.md "Nameplates"): the one chosen, while this
		 * installation owns it (a supporter's, or bought: `proof` gets its ownership proof "plate:<id>"),
		 * else "".
		 */
		static QString OwnPlate(Settings *settings, QString *proof = nullptr);
		/**
		 * The entrance others see one arrive in (docs/entrances.md): the one chosen, while this
		 * installation owns it (a supporter's, but Kindred; or bought: `proof` gets its ownership proof
		 * "entrance:<id>"), else "" (Pop in).
		 */
		static QString OwnEntrance(Settings *settings, QString *proof = nullptr);
		/**
		 * Whether this installation may show this skin: a supporter's, or bought, by its ownership proof
		 * (coplay/ownership.h; `proof` gets it), or by the settings' list until proofs are needed.
		 */
		/** earned: an earned skin (Kindred), which a supporter has only by its proof. */
		static bool OwnsSkin(Settings *settings, const QString &id, QString *proof = nullptr, bool earned = false);
		/** Fresh ownership proofs from the looks server (ShopCodes::Proof), where something was bought. */
		void RefreshProofs();
		QString colourDs4() const;
		QString colourXb() const;
		QString colourDs() const;
		void setColourDs4(const QString &folder);
		void setColourXb(const QString &folder);
		bool demo() const { return demo_on; }
		void setDemo(bool on);
		/**
		 * The controller kind one's chosen shape stands for (coplay::ControllerKind as int: 1 DualSense,
		 * 2 Xbox, 4 DualShock 4), or 0 for Automatic: the kind of the controller one holds.
		 */
		static int OwnShapeKind(Settings *settings);

	signals:
		void changed();
		void demoChanged();
		/** New ownership proofs arrived: the looks bought count by them too (LiveScenes). */
		void proofsChanged();

	public slots:
		/** The supporter key changed: which skins are one's own may have. */
		void CheckSupporter();

	private:
		/** Its list asked for again soon after a failure (looksfetch.h). */
		looksfetch::ListRetry list_retry { this, [this] { refresh(); } };
		/** The lists QML reads element by element, built once per change (listcache.h) */
		ListCache<QVariantList> skins_cache, plates_cache, entrances_cache, credits_cache;
		QVariantList BuildSkins() const;
		QVariantList BuildPlates() const;
		QVariantList BuildEntrances() const;
		QVariantList BuildCredits() const;
		bool demo_on = false;
		/** The skins this installation has a valid proof for (supporter::Proven()). */
		QStringList proven;
		/** The nameplates this installation has a valid proof for. */
		QStringList proven_plates;
		/** The skins of earned looks (Kindred): never a supporter's, only by their proof. */
		QSet<QString> earned_skins;
		bool PlateOwned(const QString &id) const;
		/** Earned, never sold: Kindred, or a served nameplate marked so; never a supporter's without its proof. */
		bool PlateEarned(const QString &id) const;
		/** The looks' own nameplates the server lists (only those out), as its list gave them. */
		QVariantList served_plates;
		int plates_rev = 0;
		/** The entrances this installation has a valid proof for. */
		QStringList proven_entrances;
		/** Earned, never sold: Kindred, or a served entrance marked so; never a supporter's without its proof. */
		bool EntranceEarned(const QString &id) const;
		/** The entrances the server lists (only those out): {id, look, earned, kofi}. */
		QVariantList served_entrances;
		class QTimer *proof_timer = nullptr;
		bool Owned(const QString &id) const;
		/** A skin the list marks earned, never sold (Kindred): a supporter has it only by its proof. */
		bool Earned(const QString &id) const;
		QString FilePath(const QString &id, int version) const;
		/** The kept list at once, the kept files on a thread of their own (inbackground.h), then the list: it compares
		 * with them. */
		void LoadKept();
		/** Whether the kept files are read (LoadKept). */
		bool kept_loaded = false;
		bool list_waits = false;
		void Fetch(const QString &id, int version);

		Settings *settings;
		QNetworkAccessManager *net;
		ShopCodes *shop;
		/** The released skins from the server, in its order: {id, name, family, look, version}. */
		QVariantList list;
		/** Skin id -> id in skins::Store, for those whose file is here. */
		QVariantMap stored;
		QVariantList member_list;
		int fetching = 0;
		bool choosing = false;
		bool supporter_valid = false;
		QString problem_text;
		QString note_text;
		/** The next look's skin as the list told it: {from, hint, tease (data: URL)}, or empty. */
		QVariantMap next_skin;
};

#endif // CHIAKI_LIVESKINS_H
