// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SCENEPACKS_H
#define CHIAKI_SCENEPACKS_H

#include <QByteArray>
#include <QJsonValue>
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
 *      "alerts": {"entrance": "pop", "particles": "petals", ...},       (optional, AlertStyle())
 *      "licensee": "<16 hex> | o-<16 hex>", "licence": "...",            (optional, kept, never shown)
 *      "typeface": {"scenes": true, "case": "none", ...},                (optional, TypefaceStyle())
 *      "upright": {"x": 0.6, "top": true},                               (optional, UprightSpot())
 *      "files": {"background.jpg": "<base64>", "music-starting.ogg": "<base64>", ...}}
 *
 * Files: background.jpg/.png (1920 x 1080, at most kMaxBackground bytes), music-<scene>.ogg,
 * .flac or .mp3 for starting, brb and ending (at most kMaxMusic bytes each), preview.jpg/.png
 * (for the list, at most kMaxPreview), alert-<sound>.ogg, .flac or .mp3 for the alerts' sounds
 * (AlertSounds(), at most kMaxAlertSound each, and the bytes must be that kind of file), and the
 * alerts' skin (docs/stream-scenes.md, "Alert skins"): skin-frame.png, skin-medal.png, skin-texture.png/.jpg,
 * skin-icon-<kind>.png, skin-decor-1..8.png, skin-font.ttf/.otf with skin-font-licence.txt, each
 * within its limits below and really of its kind (a font without its licence text is left out).
 * Nothing else is taken, and no name in it ever becomes a path of its own: what is written are these
 * fixed names in the pack's own folder.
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
constexpr qint64 kMaxAlertSound = 2 * 1024 * 1024;
constexpr int kMaxLicence = 500;
/** The alerts' skin: the most bytes, and the largest picture (width and height), of each file. */
constexpr qint64 kMaxSkinFrame = 1536 * 1024;
constexpr int kMaxSkinFrameSide = 2560;
constexpr qint64 kMaxSkinMedal = 600 * 1024;
constexpr int kMaxSkinMedalSide = 1024;
constexpr qint64 kMaxSkinTexture = 512 * 1024;
constexpr int kMaxSkinTextureSide = 512;
constexpr qint64 kMaxSkinIcon = 300 * 1024;
constexpr int kMaxSkinIconSide = 512;
/** A face's advance widths in a skin's `font.advances`: one for each of U+0020 … U+00FF. */
constexpr int kFaceAdvances = 224;
constexpr qint64 kMaxSkinDecor = 600 * 1024;
constexpr int kMaxSkinDecorSide = 2048;
constexpr qint64 kMaxSkinFont = 1536 * 1024;
constexpr qint64 kMaxSkinFontLicence = 8 * 1024;

/**
 * Alerts in a look (docs/stream-scenes.md, "Alerts in a look"): the alerts' sounds a look may
 * bring, by the name of the app's own (res/sounds/<sound>.flac), "chat" among them.
 */
const QStringList &AlertSounds();
/** How a card may come and go, the first the app's own. */
const QStringList &AlertEntrances();
/** What may fly around a card, the first the app's own. */
const QStringList &AlertParticles();
/** The kinds of alerts a look may colour (livealerts.cpp). */
const QStringList &AlertKinds();
/**
 * A look's `typeface` object, cleaned (docs/stream-scenes.md, "Looks"): {given, scenes (the skin's
 * font on the scenes' big headings), case, tracking (-2..12 px), size (0.8..1.25), weight}.
 */
QVariantMap TypefaceStyle(const QJsonValue &typeface);
/**
 * Which part of a look's wide background stands in a live stream's upright picture (web/js/live/uprightlayout.js,
 * uprightScene()): {x: the part of its width in the middle, 0 to 1, top: its art hangs from the upper edge}; empty
 * when nothing is said, and then its art stands on the right.
 */
QVariantMap UprightSpot(const QJsonValue &upright);
/** The skin's layouts of a card, the first the app's own. */
const QStringList &SkinLayouts();
/**
 * A look's `alerts.skin` object, cleaned: every field there, what is missing, out of range or not
 * known is the app's own (docs/stream-scenes.md, "Alert skins"). Colours are "#rrggbb", a role's
 * name, or "" (the layout's own). `given`: the look has the object at all.
 */
QVariantMap SkinStyle(const QJsonValue &skin);
/**
 * How the alerts look and move with an installed look (Look()), or with none (an empty map), as
 * LiveAlerts hands it to StreamAlert.qml and the OBS page: {look, entrance, particles,
 * particleColors (resolved), glow, speed, shake, kinds, card (the card's colours by what they
 * colour), skin (SkinStyle() with role names resolved to "#rrggbb", decorations without their file
 * left out, `on` when the look has a skin, and `files`: frame, medal, texture {name, w, h}, icons
 * [kinds], decor {name: {w, h}}, font)}.
 */
QVariantMap ResolvedAlertStyle(const QVariantMap &look);
/**
 * A look's `alerts` object, cleaned: {entrance, particles, particleColors (0 to 4 "#rrggbb";
 * none: the look's accents), glow (0..1), speed (0.6..1.6), shake, kinds ({kind: [colour,
 * second colour, light label colour]}, only those the look sets)}. Every field is there: what is
 * missing, not known or not valid is the app's own, so a pack made for a later app still opens.
 */
QVariantMap AlertStyle(const QJsonValue &alerts);

struct Pack
{
	QString id;
	QString name;
	QString author;
	QString version;
	QString description;
	/** Role -> "#rrggbb", only those the pack sets. */
	QVariantMap colors;
	/** The alerts' look (AlertStyle()), or empty when the pack says nothing about it. */
	QVariantMap alerts;
	/**
	 * Who it was handed to: the id of the supporter key it was fetched with (16 lowercase hex),
	 * or "o-" and 16 lowercase hex for a code from an order (else left out), and the terms it
	 * comes with (plain text, at most kMaxLicence). Both are kept with the installed look and
	 * never shown.
	 */
	QString licensee;
	QString licence;
	/** The face on the scenes' headings (TypefaceStyle()), or empty when the pack says nothing. */
	QVariantMap typeface;
	/** Its part for the upright picture (UprightSpot()), or empty. */
	QVariantMap upright;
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
 * ({scene: path}), alerts (AlertStyle(), the app's own where the pack sets none), alertSounds
 * ({sound: path}), licence (its terms, or ""), licensee (Pack::licensee, or ""; never shown),
 * typeface (TypefaceStyle()), upright (UprightSpot()), skinFiles ({frame, texture, font, fontLicence:
 * path; textureSize: [w, h]; icons: {kind: path}; decor: {name: {path, w, h}}})}. Sorted by name.
 */
QVariantList Installed(const QString &folder);
/** One installed pack as Installed() lists it; empty for "" (the app's own) or one that is gone. */
QVariantMap Look(const QString &folder, const QString &id);

/**
 * A look that came with a membership (docs/stream-scenes.md, "Looks"): fetched with a supporter
 * key (its licensee is a key's id, 16 hex) and not bought here as well (its id is not among
 * `redeemed`, the looks that codes redeemed in this installation cover, "looks/redeemed").
 * Looks bought on their own (licensee "o-..."), installed from a file without a licensee, and
 * the app's own (an empty map) are not. `look` as Installed() lists it.
 */
bool FromMembership(const QVariantMap &look, const QStringList &redeemed);
/**
 * Whether a look may be used: one that came with a membership only while `supporter` (a valid
 * supporter key is set, any; supporter::Valid(), offline), every other one always.
 */
bool Usable(const QVariantMap &look, const QStringList &redeemed, bool supporter);
/**
 * The same with ownership proofs (docs/controller-skins.md "Ownership"): a look of the project's (one
 * with a licensee) also works with its proof (`proven`, the ids); once `proofs_needed`, only so or
 * with a valid supporter key. One's own, installed from a file without a licensee, always works.
 */
bool Usable(const QVariantMap &look, const QStringList &redeemed, bool supporter, const QStringList &proven, bool proofs_needed);

} // namespace scenepacks

#endif // CHIAKI_SCENEPACKS_H
