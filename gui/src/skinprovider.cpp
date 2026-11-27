// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "skinprovider.h"
#include "skins.h"

SkinImageProvider::SkinImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage SkinImageProvider::requestImage(const QString &id, QSize *size, const QSize &requested_size)
{
	const QStringList parts = id.split(QLatin1Char('/'));
	QString svg;
	if(parts.size() == 3)
		svg = skins::Store::Instance().Sprite(parts[0], parts[1], parts[2]);
	// Every sprite of a shape has the shape's view box: the same size for all, so they stack
	QSize want = requested_size;
	if(want.width() <= 0 && want.height() <= 0)
		want = QSize(160, 130);
	else if(want.height() <= 0)
		want.setHeight(want.width() * 130 / 160);
	else if(want.width() <= 0)
		want.setWidth(want.height() * 160 / 130);
	QImage image = svg.isEmpty() ? QImage(want, QImage::Format_ARGB32_Premultiplied) : skins::Render(svg, want);
	if(svg.isEmpty())
		image.fill(Qt::transparent);
	if(size)
		*size = image.size();
	return image;
}
