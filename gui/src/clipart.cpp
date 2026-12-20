// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a clip is drawn with that the app has (cliprender.h ClipArt): the nameplates, emote packs and entrances it
// needs, of what is here; the rest is fetched meanwhile, as for a session.

#include "cliprender.h"

#include "liveemotes.h"
#include "liveentrances.h"
#include "liveplateart.h"
#include "liveskins.h"

#include <QJsonArray>
#include <QJsonDocument>

std::shared_ptr<const ClipArt> CollectClipArt(const ClipNeeds &needs, LiveEmotes *emotes, LiveEntrances *entrances, LivePlateArt *plates, LiveSkins *skins)
{
	auto art = std::make_shared<ClipArt>();
	QJsonArray listed;
	const QVariantList served = skins ? skins->servedPlates() : QVariantList();
	for(const QVariant &v : served)
	{
		const QVariantMap plate = v.toMap();
		const QString id = plate.value(QStringLiteral("id")).toString();
		if(!needs.plates.contains(id))
			continue;
		listed.append(QJsonValue::fromVariant(plate));
		QVariantMap numbers = plates ? plates->art(id, plate.value(QStringLiteral("art")).toInt(), false) : QVariantMap();
		numbers.remove(QStringLiteral("large"));
		if(numbers.isEmpty())
			continue;
		for(const QString &part : { QStringLiteral("still"), QStringLiteral("small") })
			art->plate_pictures.insert(id + QLatin1Char('/') + part, LivePlateArt::Picture(numbers.value(part).toMap().value(QStringLiteral("img")).toString().section(QStringLiteral("image://plateart/"), 1)));
		art->plate_numbers.insert(id, numbers);
	}
	art->plates = QJsonDocument(listed).toJson(QJsonDocument::Compact);
	for(const QString &pack : needs.packs)
	{
		const QString data = emotes ? emotes->dataJson(pack) : QString();
		if(data.isEmpty())
		{
			if(emotes)
				emotes->want(pack);
			continue;
		}
		art->packs.insert(pack, data.toUtf8());
		const QHash<QString, QByteArray> pictures = emotes->Pictures(pack), sounds = emotes->Sounds(pack);
		for(auto it = pictures.constBegin(); it != pictures.constEnd(); ++it)
			art->emotes.insert(pack + QLatin1Char('/') + it.key(), it.value());
		for(auto it = sounds.constBegin(); it != sounds.constEnd(); ++it)
			art->sounds.insert(pack + QLatin1Char('/') + it.key(), it.value());
	}
	for(const QString &entrance : needs.entrances)
	{
		if(!entrances || !entrances->ready(entrance))
		{
			if(entrances)
				entrances->want(entrance);
			continue;
		}
		const QString data = entrances->dataJson(entrance);
		if(!data.isEmpty())
			art->entrances.insert(entrance, data.toUtf8());
		const QHash<QString, QByteArray> pieces = entrances->Pictures(entrance);
		for(auto it = pieces.constBegin(); it != pieces.constEnd(); ++it)
			art->pieces.insert(entrance + QLatin1Char('/') + it.key(), it.value());
		art->sounds.insert(entrance, entrances->Sound(entrance));
		art->fonts.insert(entrance, entrances->font(entrance));
	}
	return art;
}
