// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#ifndef CHIAKI_LIVEENTRANCES_H
#define CHIAKI_LIVEENTRANCES_H

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <vector>

#include "listcache.h"
#include "looksfetch.h"

class QNetworkAccessManager;

/**
 * The premium entrances' drawings and sounds (docs/entrances.md): one signed file an entrance
 * (coplay/emotepack.h "PSEN") from the project's looks server (server/looks/README.md "Entrances"),
 * checked and kept in the data folder (entrances/), so that a session needs no server. The free one
 * (Pop in) is the app's own (qrc:/entrances/hello, :/sounds/entrances/hello.mp3). Who may arrive with
 * which is the ownership proofs' business, not this. QML: Chiaki.entrances.
 */
class LiveEntrances : public QObject
{
	Q_OBJECT
	/** Goes up whenever an entrance arrives: QML reads it with picture() so that its drawings follow. */
	Q_PROPERTY(int revision READ revision NOTIFY changed)
	/**
	 * The looks' entrances that came as data: each file's JSON without its drawings, sound and typeface (its
	 * name, look, style, colours, words, plate), for entrancemotion.js setEntranceData().
	 */
	Q_PROPERTY(QVariantList entrances READ entranceData NOTIFY changed)
	/**
	 * QML reads the entrances that came as data one by one, only those that are new (pieces.js): the whole list
	 * holds every file's recorded motion, a copy of all of it whenever it is read.
	 */

	public:
		/** content_key: the project's (PSRPT_SKIN_PUBKEY) unless given, as the tests do. */
		explicit LiveEntrances(QObject *parent = nullptr, const QString &content_key = QString());

		int revision() const { return rev; }
		/** Whether the kept files are read (they are, a moment after the start: LoadKept). */
		bool KeptLoaded() const { return kept_loaded; }
		QVariantList entranceData() const;
		/** The entrances that came as data, as "id@version": dataJson() gives each one's data. */
		Q_INVOKABLE QStringList dataKeys() const;
		/** One entrance's data (its file's JSON without drawings, sound and typeface) as text; "" for none. */
		Q_INVOKABLE QString dataJson(const QString &entrance) const;
		/** Every entrance's data as one JSON array (the overlay's list). */
		QByteArray DataListJson() const;
		/** The family of a look entrance's own typeface (the title's font "look"), or "". */
		Q_INVOKABLE QString font(const QString &entrance) const;
		/** A look entrance's typeface file (TTF), for the overlay; empty if none. */
		QByteArray Font(const QString &entrance) const;

		/**
		 * One of an entrance's drawings for an Image: Pop in's from the resources, a premium one's as a
		 * data URL once its file is here, else "" (and its file is fetched).
		 */
		Q_INVOKABLE QString picture(const QString &entrance, const QString &piece);
		/** Whether an entrance can be drawn now: Pop in always, another once its file is here. */
		Q_INVOKABLE bool ready(const QString &entrance) const;
		/** Where "Get it" goes: the entrance's Ko-fi item once the server names it, else the shop. */
		Q_INVOKABLE QString shop(const QString &entrance) const;
		/** Fetches an entrance that is not here yet (somebody arrived with it, it was chosen). */
		Q_INVOKABLE void want(const QString &entrance);
		/** The released entrances, asked of the server again (at start, then now and then). */
		Q_INVOKABLE void refresh();

		/** A drawing (SVG) and the sound (MP3) of an entrance, for the sounds; empty if not here. */
		QByteArray Picture(const QString &entrance, const QString &piece) const;
		QByteArray Sound(const QString &entrance) const;
		/** Every drawing of an entrance that came; empty if it is not here. */
		QHash<QString, QByteArray> Pictures(const QString &entrance) const { return entrances.value(entrance).art; }

		/** Checks a file (signature, form) and takes its entrance; false with why otherwise. */
		bool Take(const QByteArray &file, const QString &id, QString *why);

	signals:
		void changed();

	private:
		/** Its list asked for again soon after a failure (looksfetch.h). */
		looksfetch::ListRetry list_retry { this, [this] { refresh(); } };
		/** The lists QML reads element by element, built once per change (listcache.h) */
		ListCache<QVariantList> data_cache;
		QVariantList BuildEntranceData() const;

		struct Entrance
		{
			int version = 0;
			QHash<QString, QByteArray> art;
			QByteArray sound;
			/** A look's entrance: the JSON without drawings, sound and typeface (compact), its typeface and its family. */
			QByteArray data;
			QByteArray font;
			QString family;
		};
		/** A kept file read on another thread (LoadKept); its typeface is registered by Keep(). */
		struct KeptEntrance
		{
			QString id;
			Entrance entrance;
			QByteArray font;
		};

		static QString Folder();
		static QString FilePath(const QString &id, int version);
		/** The kept files on a thread of their own (inbackground.h), then the list: it compares with them. */
		void LoadKept();
		/** Checks a file (signature, form): its entrance and its typeface (not yet registered), or why not. Any thread. */
		static bool Read(const QByteArray &file, const QString &id, const QString &key, Entrance *entrance, QByteArray *font, QString *why);
		/** Takes a checked entrance unless a newer one is here (true: taken), its typeface registered; on the window's thread,
		 * without changed(). */
		bool Keep(const QString &id, Entrance entrance, const QByteArray &font);
		void Fetch(const QString &id, int version);

		QString key;
		QNetworkAccessManager *net = nullptr;
		QHash<QString, Entrance> entrances;
		/** What the server lists: id -> version (entrances with their file there), and the Ko-fi codes. */
		QHash<QString, int> listed;
		QHash<QString, QString> kofi;
		QSet<QString> fetching;
		qint64 listed_at = 0;
		bool listing = false;
		/** The kept files read (LoadKept); a list asked for before waits for them. */
		bool kept_loaded = false;
		bool list_waits = false;
		int rev = 0;
};

#endif // CHIAKI_LIVEENTRANCES_H
