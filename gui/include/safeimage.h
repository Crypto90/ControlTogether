// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SAFEIMAGE_H
#define CHIAKI_SAFEIMAGE_H

#include <coplay/imagecheck.h>

#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <QImageReader>
#include <QSize>
#include <QString>

/**
 * Pictures that come from somebody else: a player's or a friend's, a music cover, the picture of a
 * link preview, a webcam's.
 *
 * So that no other format is ever read, such bytes go through here: a JPEG, PNG or WebP by its first
 * bytes, its size read and limited before anything is decoded, that one decoder and no other, and no
 * more pixels than are shown.
 */
namespace safeimage
{

inline coplay::ImageFormat FormatOf(const QByteArray &bytes, uint32_t most_side = coplay::kMaxImageSide)
{
	const auto *data = reinterpret_cast<const uint8_t *>(bytes.constData());
	const size_t size = static_cast<size_t>(bytes.size());
	return coplay::IsSaneImage(data, size, most_side) ? coplay::ReadImageHead(data, size).format : coplay::ImageFormat::None;
}

/**
 * The picture, or a null image when it is none, or larger than `most_side` pixels a side; made
 * smaller to fit into `fit` where that is given.
 */
inline QImage Read(const QByteArray &bytes, const QSize &fit = QSize(), uint32_t most_side = coplay::kMaxImageSide)
{
	const coplay::ImageFormat format = FormatOf(bytes, most_side);
	if(format == coplay::ImageFormat::None)
		return QImage();
	QBuffer buffer;
	buffer.setData(bytes);
	buffer.open(QIODevice::ReadOnly);
	QImageReader reader(&buffer, format == coplay::ImageFormat::Jpeg ? "jpeg" : format == coplay::ImageFormat::Png ? "png" : "webp");
	reader.setAutoDetectImageFormat(false);
	const QSize size = reader.size();
	const int most = static_cast<int>(most_side);
	if(size.isEmpty() || size.width() > most || size.height() > most)
		return QImage();
	if(!fit.isEmpty() && (size.width() > fit.width() || size.height() > fit.height()))
		reader.setScaledSize(size.scaled(fit, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
	return reader.read();
}

/** The same bytes as a data: URL for QML's Image; empty when they are no such picture. */
inline QString Url(const QByteArray &bytes)
{
	switch(FormatOf(bytes))
	{
		case coplay::ImageFormat::Jpeg: return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
		case coplay::ImageFormat::Png: return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
		case coplay::ImageFormat::Webp: return QStringLiteral("data:image/webp;base64,") + QString::fromLatin1(bytes.toBase64());
		case coplay::ImageFormat::None: break;
	}
	return QString();
}

} // namespace safeimage

#endif // CHIAKI_SAFEIMAGE_H
