// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SKINS_H
#define CHIAKI_SKINS_H

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QMutex>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>

/*
 * Controller skins (docs/controller-skins.md): a skin file read and checked, and the pictures a
 * controller is stacked from on the game picture. The page does the same in JavaScript
 * (web/js/skinrender.js), to the byte: test/skins.cpp and test/web/skinrender.test.mjs check both
 * against the same file (test/fixtures/skin.json).
 */
namespace skins {

/** The project's content key (PSRPT_SKIN_PUBKEY, base64url); empty: this build draws no skins. */
QString PublicKey();

/** '' if a piece of a skin's drawing is only what skins may draw; why not otherwise. */
QString CheckFragment(const QString &text);
/** '' if a skin's JSON is a skin, with nothing but allowed drawing; why not otherwise. */
QString CheckSkin(const QJsonObject &skin);
/** The pictures a controller of this shape is stacked from, bottom first, without the empty ones. */
QStringList SpriteNames(const QJsonObject &skin, const QString &shape);
/** One picture as an SVG document with only the defs it uses; '' if the shape has none such. */
QString SpriteSvg(const QJsonObject &skin, const QString &shape, const QString &name);
/** '' and the skin in `out` if the file is the project's and a skin; why not otherwise. */
QString ReadSkinFile(const QByteArray &file, const QString &public_key, QJsonObject *out);
/** The shape a player's controller is drawn as: "ds4", "xb", or "ds" for any other (coplay's ControllerKind). */
QString ShapeForController(int kind);
/** A picture drawn at a size, keeping its proportions within it (transparent around). */
QImage Render(const QString &svg, const QSize &size);

/**
 * The skins this app has: its own and those of the others in a session, by the id their file has
 * in the session (the hex of its BlobRef hash). Thread safe; one for the whole app.
 */
class Store
{
	public:
		static Store &Instance();

		/** Takes a file in: its id, or '' (and why in `error`) if it is not the project's skin. */
		QString Add(const QByteArray &file, QString *error = nullptr);
		bool Has(const QString &id);
		QByteArray File(const QString &id);
		QJsonObject Skin(const QString &id);
		QString Sprite(const QString &id, const QString &shape, const QString &name);
		/**
		 * What QML needs to stack it: name, press colour, and per shape the sprites in order, the
		 * view box, where the sticks are and how far they travel.
		 */
		QVariantMap Describe(const QString &id);
		/** For tests: another content key than the build's. */
		void SetPublicKey(const QString &key);

		/** The id a file has in a session (coplay::MakeBlobRef's hash, as hex). */
		static QString IdOf(const QByteArray &file);

	private:
		QMutex mutex;
		QString public_key;
		bool key_set = false;
		QHash<QString, QByteArray> files;
		QHash<QString, QJsonObject> parsed;
		QHash<QString, QString> sprites;
};

} // namespace skins

#endif // CHIAKI_SKINS_H
