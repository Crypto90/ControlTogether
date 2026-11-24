// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SCENEPACKS_H
#define CHIAKI_SCENEPACKS_H

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

/**
 * Looks for the stream scenes (docs/stream-scenes.md, "Looks"): a pack gives the scenes
 * other colours, a background picture of its own and music of its own, in the app's stream
 * and in OBS alike. The app's own look is always there; packs come as one .psrptpack file
 * each (sold on Ko-fi, every one of them for supporters) and are installed under the app's
 * data folder.
 *
 * A .psrptpack file is JSON:
 *
 *     {"psrptpack": 1, "id": "neon-night", "name": "Neon Night", "author": "...", "version": "1.0",
 *      "description": "...",
 *      "colors": {"ground": "#05010f", "accent": "#ff2bd6", ...},      (any of kRoles, #rrggbb)
 *      "files": {"background.jpg": "<base64>", "music-starting.ogg": "<base64>", ...}}
 *
 * Files: background.jpg/.png (1920 x 1080, at most kMaxBackground bytes), music-<scene>.ogg,
 * .flac or .mp3 for starting, brb and ending (at most kMaxMusic bytes each), preview.jpg/.png
 * (for the list, at most kMaxPreview). Nothing else is taken, and no name in it ever becomes a
 * path of its own: what is written are these fixed names in the pack's own folder.
 */
namespace scenepacks {

/** The colours a look can set, and the app's own (every scene is drawn with these roles). */
const QStringList &Roles();
/** The app's own colours, role -> "#rrggbb". */
const QVariantMap &DefaultColors();

constexpr qint64 kMaxPackFile = 40 * 1024 * 1024;
constexpr qint64 kMaxBackground = 6 * 1024 * 1024;
constexpr qint64 kMaxPreview = 512 * 1024;
constexpr qint64 kMaxMusic = 12 * 1024 * 1024;

struct Pack
{
	QString id;
	QString name;
	QString author;
	QString version;
	QString description;
	/** Role -> "#rrggbb", only those the pack sets. */
	QVariantMap colors;
	/** File name -> its bytes (only the names Pack files may have). */
	QMap<QString, QByteArray> files;
};

/** Reads and checks a .psrptpack file's bytes; false and why (in words) when it is not one. */
bool Read(const QByteArray &bytes, Pack &out, QString *error);

/** Where the packs are kept: <app data>/scene-packs (made when needed). */
QString Folder();
/** Installs a pack into `folder` (a newer one with the same id replaces it); false and why. */
bool Install(const QString &folder, const Pack &pack, QString *error);
bool Remove(const QString &folder, const QString &id);
/**
 * The packs installed in `folder`: {id, name, author, version, description, colors (all roles,
 * the app's own where the pack sets none), preview (file path or ""), background, music
 * ({scene: path})}. Sorted by name.
 */
QVariantList Installed(const QString &folder);
/** One installed pack as Installed() lists it; empty for "" (the app's own) or one that is gone. */
QVariantMap Look(const QString &folder, const QString &id);

} // namespace scenepacks

#endif // CHIAKI_SCENEPACKS_H
