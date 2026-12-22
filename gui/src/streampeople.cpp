// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "streampeople.h"

#include <QCoreApplication>
#include <QSet>

#include <algorithm>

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

void Seen::Update(const QVariantList &players, const QStringList &removed)
{
	struct Here
	{
		Person person;
		bool known = false;
	};
	QList<Here> here;
	QSet<QString> left_out;
	for(const QVariant &v : players)
	{
		const QVariantMap p = v.toMap();
		const int slot = p.value(QStringLiteral("slot")).toInt();
		Here h;
		h.person.place = p.value(QStringLiteral("you")).toBool() ? kSelf : slot;
		h.person.name = p.value(QStringLiteral("name")).toString();
		h.person.shown = Shown(p).value(QStringLiteral("name")).toString();
		if(h.person.shown.trimmed().isEmpty())
			h.person.shown = Numbered(slot);
		if(LeftOut(p))
			left_out.insert(h.person.name);
		here.append(h);
	}
	// Those who stayed, under their name of now; the others have left
	for(Person &person : people)
	{
		auto it = std::find_if(here.begin(), here.end(), [&person](const Here &h) { return !h.known && h.person.place == person.place; });
		if(it == here.end())
		{
			person.place = kGone;
			continue;
		}
		person = it->person;
		it->known = true;
	}
	for(Here &h : here)
	{
		if(h.known)
			continue;
		// Came back: the same person
		auto it = std::find_if(people.begin(), people.end(), [&h](const Person &p) { return p.place == kGone && p.name == h.person.name; });
		if(it != people.end())
			*it = h.person;
		else
			people.append(h.person);
	}
	// Not whom the host removed, and not the name from before of somebody who is here and wants none shown
	people.removeIf([&](const Person &p) { return p.place == kGone && (removed.contains(p.name) || left_out.contains(p.name)); });
}

QStringList Seen::Names() const
{
	QStringList names;
	for(const Person &p : people)
	{
		if(!names.contains(p.shown))
			names.append(p.shown);
	}
	return names;
}

void Seen::NewPlaces()
{
	for(Person &p : people)
		p.place = kGone;
}

} // namespace streampeople
