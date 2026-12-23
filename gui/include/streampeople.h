// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_STREAMPEOPLE_H
#define CHIAKI_STREAMPEOPLE_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

/**
 * The players as a stream may show them, for every picture that leaves this computer for viewers: the
 * app's own stream (StreamHud.qml, scenes/UprightHud.qml), the stream scenes (livescenes.h) and the pages
 * for OBS (overlayserver.h). Players are the maps of StreamSession::coplayPlayers.
 */
namespace streampeople
{

/** Asked to be left out of streams (coplay::kMediaNoStreams), and is not the streamer. */
bool LeftOut(const QVariantMap &player);

/** "Player 3" for the third place: who has no name, or none for viewers. */
QString Numbered(int slot);

/** The player, or whoever is LeftOut() as "Player N": no picture, no webcam, nothing worn that tells who it is. */
QVariantMap Shown(const QVariantMap &player);
QVariantList Shown(const QVariantList &players);

/**
 * Everybody who was in the session, for Thanks for watching: one entry a person, under the name a stream
 * may show now. web/js/live/scenes.js (Seen) has the same rules for the phones.
 */
class Seen
{
	public:
		/** Who is here now (maps as above), and the names of those the host removed so far. */
		void Update(const QVariantList &players, const QStringList &removed);
		/** Each name once, in the order they came. */
		QStringList Names() const;
		/** Another session: nobody yet. */
		void Clear() { people.clear(); }
		/** The session goes on in another one: the places are given anew, the people are found by their names. */
		void NewPlaces();

	private:
		/** Places other than a slot: left, or oneself, whose slot changes with the room. */
		static constexpr int kGone = -1;
		static constexpr int kSelf = -2;
		struct Person
		{
			int place = kGone;
			/** Their own name, to know them again when they come back; never shown from here. */
			QString name;
			QString shown;
		};

		QList<Person> people;
};

} // namespace streampeople

#endif // CHIAKI_STREAMPEOPLE_H
