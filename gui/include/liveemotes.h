// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#ifndef CHIAKI_LIVEEMOTES_H
#define CHIAKI_LIVEEMOTES_H

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <string>
#include <vector>

#include "listcache.h"
#include "looksfetch.h"

class QNetworkAccessManager;

/**
 * The premium emote packs' pictures and sounds (docs/emotes.md): one signed file a pack (coplay/emotepack.h)
 * from the project's looks server (server/looks/README.md "Emote packs"), checked and kept in the data
 * folder (emotes/), so that a session needs no server. The free pack is the app's own (qrc:/emotes/free,
 * :/sounds/emotes/free). Who may send a pack's emotes is the ownership proofs' business, not this.
 * QML: Chiaki.emotes.
 */
class LiveEmotes : public QObject
{
	Q_OBJECT
	/** Goes up whenever a pack arrives: QML reads it with picture() so that its pictures follow. */
	Q_PROPERTY(int revision READ revision NOTIFY changed)
	/** The released packs as the server lists them: [{id, name, kofi, look, earned}] (a look's own pack names its look). */
	Q_PROPERTY(QVariantList packs READ packList NOTIFY changed)
	/**
	 * The looks' packs that came as data: each file's JSON without its pictures and sounds (its name, look and
	 * each emote's name, colour, motion, colours and feeling), for emotemotion.js setPackData().
	 */
	Q_PROPERTY(QVariantList packData READ packData NOTIFY changed)
	/**
	 * QML reads the packs that came as data one by one, only those that are new (pieces.js): the whole list holds
	 * every pack's recorded motions, a copy of all of it whenever it is read.
	 */

	public:
		/** content_key: the project's (PSRPT_SKIN_PUBKEY) unless given, as test/emotepacks.cpp does. */
		explicit LiveEmotes(QObject *parent = nullptr, const QString &content_key = QString());

		int revision() const { return rev; }
		/** Whether the kept files are read (they are, a moment after the start: LoadKept). */
		bool KeptLoaded() const { return kept_loaded; }
		QVariantList packList() const { return pack_list; }
		QVariantList packData() const;
		/** The packs that came as data, as "id@version": dataJson() gives each one's data. */
		Q_INVOKABLE QStringList dataKeys() const;
		/** One pack's data (its file's JSON without pictures and sounds) as text; "" for none. */
		Q_INVOKABLE QString dataJson(const QString &pack) const;
		/** Every pack's data as one JSON array (the overlay's list). */
		QByteArray DataListJson() const;

		/**
		 * An emote's picture for an Image: the free pack's from the resources, a premium pack's as a data
		 * URL once its file is here, else "" (and its pack is fetched).
		 */
		Q_INVOKABLE QString picture(const QString &pack, const QString &emote);
		/** Where "Get it" goes: the pack's Ko-fi item once the server names it, else the shop. */
		Q_INVOKABLE QString shop(const QString &pack) const;
		/** Fetches a pack that is not here yet (an emote of it arrived, its tab was opened). */
		Q_INVOKABLE void want(const QString &pack);
		/** The released packs, asked of the server again (at start, then now and then). */
		Q_INVOKABLE void refresh();

		/** An emote's picture (SVG) and its sound (MP3), for the overlay and the sounds; empty if not here. */
		QByteArray Picture(const QString &pack, const QString &emote) const;
		QByteArray Sound(const QString &pack, const QString &emote) const;
		/** All of a pack that came: each emote's picture and sound; empty if it is not here. */
		QHash<QString, QByteArray> Pictures(const QString &pack) const { return packs.value(pack).pictures; }
		QHash<QString, QByteArray> Sounds(const QString &pack) const { return packs.value(pack).sounds; }

	signals:
		void changed();

	private:
		/** Its list asked for again soon after a failure (looksfetch.h). */
		looksfetch::ListRetry list_retry { this, [this] { refresh(); } };
		/** The lists QML reads element by element, built once per change (listcache.h) */
		ListCache<QVariantList> data_cache;
		QVariantList BuildPackData() const;

		struct Pack
		{
			int version = 0;
			QHash<QString, QByteArray> pictures;
			QHash<QString, QByteArray> sounds;
			/** A look's pack (its file names it and its emotes): the JSON without pictures and sounds (compact). */
			QByteArray data;
		};
		/** A kept file read on another thread (LoadKept). */
		struct KeptPack
		{
			QString id;
			Pack pack;
			std::vector<std::string> ids;
			std::vector<std::string> feelings;
		};

		static QString Folder();
		static QString FilePath(const QString &id, int version);
		/** The kept files on a thread of their own (inbackground.h), then the list: it compares with them. */
		void LoadKept();
		/** Checks a file (signature, form): its pack and what the session learns of it, or why not. Any thread. */
		static bool Read(const QByteArray &file, const QString &id, const QString &key, Pack *pack, std::vector<std::string> *ids,
			std::vector<std::string> *feelings, QString *why);
		/** Takes a checked pack unless a newer one is here (true: taken); on the window's thread, without changed(). */
		bool Keep(const QString &id, const Pack &pack, const std::vector<std::string> &ids, const std::vector<std::string> &feelings);
		/** Checks a file (signature, form) and takes its pack; false with why otherwise. */
		bool Take(const QByteArray &file, const QString &id, QString *why);
		void Fetch(const QString &id, int version);

		QString key;
		QNetworkAccessManager *net = nullptr;
		QHash<QString, Pack> packs;
		/** What the server lists: id -> version (packs with their file there), and the Ko-fi codes. */
		QHash<QString, int> listed;
		QHash<QString, QString> kofi;
		QVariantList pack_list;
		QSet<QString> fetching;
		qint64 listed_at = 0;
		bool listing = false;
		/** The kept files read (LoadKept); a list asked for before waits for them. */
		bool kept_loaded = false;
		bool list_waits = false;
		int rev = 0;
};

#endif // CHIAKI_LIVEEMOTES_H
