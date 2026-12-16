// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LIVEPLATEART_H
#define CHIAKI_LIVEPLATEART_H

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QQuickImageProvider>
#include <QSet>
#include <QString>
#include <QVariantMap>

class QNetworkAccessManager;

/**
 * What decorates a nameplate's ring (docs/controller-skins.md "Nameplates"): pictures the project drew,
 * not part of the open source, two signed files a nameplate (coplay/nameplateart.h) from the looks server
 * (server/looks/README.md "Nameplates"): "base" (a still picture and a small sheet of it moving) and
 * "large" (a large sheet, for the big views). Fetched the first time a nameplate is drawn, checked, kept
 * in the data folder (plates/), and decoded (WebP, with FFmpeg's decoder: Qt has no WebP plugin in these
 * builds) when it is drawn. The QML engine draws them through the image provider "plateart"
 * (PlateArtImageProvider) with web/js/nameplates.js's drawFrame (controls/Nameplate.qml).
 * QML: Chiaki.plateArt.
 */
class LivePlateArt : public QObject
{
	Q_OBJECT
	/** Goes up whenever pictures arrive: QML reads it with art() so that frames follow. */
	Q_PROPERTY(int revision READ revision NOTIFY changed)

	public:
		/** content_key: the project's (PSRPT_SKIN_PUBKEY) unless given, as test/plateart.cpp does. */
		explicit LivePlateArt(QObject *parent = nullptr, const QString &content_key = QString());
		~LivePlateArt() override;

		int revision() const { return rev; }

		/**
		 * What drawFrame() takes for nameplate `id` whose pictures the looks server lists at `version`
		 * ({still: {img, r}, small: {img, r, cell, cols, frames, fps, loop}, large: …}, each img an
		 * image://plateart/ URL), as far as they are here; asks for what is missing (the large sheet only
		 * with `large`). Empty for a nameplate without pictures.
		 */
		Q_INVOKABLE QVariantMap art(const QString &id, int version, bool large);

		/**
		 * A file read: its JSON if it is the project's and a nameplate's pictures (signature, form, the
		 * part's numbers), else an empty object and why.
		 */
		static QJsonObject ReadFile(const QByteArray &file, const QString &content_key, QString *why);
		/** A WebP picture (with its alpha) as an image, through FFmpeg's decoder; null if it is none. */
		static QImage DecodeWebp(const QByteArray &webp);
		/** A picture taken from the store for the image provider ("<id>/<version>/<part>"), null if not there. */
		static QImage Picture(const QString &key);

	signals:
		void changed();

	private:
		static QString Folder();
		static QString FilePath(const QString &id, int version, const QString &part);
		/** Takes a read file: its pictures decoded into the store, its numbers kept. */
		bool Take(const QJsonObject &o, const QString &id, int version);
		void Fetch(const QString &id, int version, const QString &part);

		QString key;
		QNetworkAccessManager *net = nullptr;
		/** "<id>/<version>/<part>" -> the sheet's numbers (r, cell, cols, frames, fps, loop) and its img URL */
		QHash<QString, QVariantMap> parts;
		QSet<QString> fetching;
		/** Parts that could not come (not on the server, damaged): not asked again this run. */
		QSet<QString> failed;
		int rev = 0;
};

/** image://plateart/<id>/<version>/<part> (part: still, small, large): LivePlateArt's pictures. */
class PlateArtImageProvider : public QQuickImageProvider
{
	public:
		PlateArtImageProvider();
		QImage requestImage(const QString &id, QSize *size, const QSize &requested_size) override;
};

#endif // CHIAKI_LIVEPLATEART_H
