// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "streampeople.h"

#include <QCoreApplication>

namespace streampeople
{

bool LeftOut(const QVariantMap &player)
{
	return player.value(QStringLiteral("noStreams")).toBool() && !player.value(QStringLiteral("you")).toBool();
}

QString Numbered(int slot)
{
	return QCoreApplication::translate("LiveScenes", "Player %1").arg(slot + 1);
}

QVariantMap Shown(const QVariantMap &player)
{
	if(!LeftOut(player))
		return player;
	QVariantMap p = player;
	p[QStringLiteral("name")] = Numbered(p.value(QStringLiteral("slot")).toInt());
	p[QStringLiteral("camera")] = false;
	for(const char *key : { "avatar", "avatarUrl", "plate", "entrance", "look", "lookColour", "lookColourDs4", "lookColourXb", "skin", "twitch" })
		p[QLatin1String(key)] = QString();
	return p;
}

QVariantList Shown(const QVariantList &players)
{
	QVariantList out;
	out.reserve(players.size());
	for(const QVariant &p : players)
		out.append(Shown(p.toMap()));
	return out;
}

} // namespace streampeople
