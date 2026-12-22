// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_STREAMPEOPLE_H
#define CHIAKI_STREAMPEOPLE_H

#include <QString>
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

} // namespace streampeople

#endif // CHIAKI_STREAMPEOPLE_H
