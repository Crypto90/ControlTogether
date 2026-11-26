// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SKINPROVIDER_H
#define CHIAKI_SKINPROVIDER_H

#include <QQuickImageProvider>

/**
 * The pictures of controller skins for QML (controls/SkinPad.qml): image://skin/<id>/<shape>/<sprite>,
 * <id> a skin of skins::Store, drawn with QtSvg at the size the Image asks for.
 */
class SkinImageProvider : public QQuickImageProvider
{
	public:
		SkinImageProvider();
		QImage requestImage(const QString &id, QSize *size, const QSize &requested_size) override;
};

#endif // CHIAKI_SKINPROVIDER_H
