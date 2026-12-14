// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PADFIELD_H
#define PADFIELD_H

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

/**
 * A player's controller in their look as a friend's profile and a public room name it (docs/friends.md
 * "Their controller", the page's web/js/friends/pad.js): {kind "skin", id, shape} or {kind "colour",
 * colour, own, shape}, checked; empty for none and for anything else.
 */
QJsonObject CleanPad(const QJsonValue &v);

/**
 * A player's nameplate as a friend's profile names it (docs/friends.md "Their nameplate", the page's
 * plateField in web/js/friends/client.js): a nameplate's id (coplay/nameplates.h), "" for none and
 * for anything else.
 */
QString CleanPlate(const QJsonValue &v);

/** An invite code of Bring your friends as a profile names it (the looks server's: 10 of 2-9 and a-z without i, l, o), "" for anything else. */
QString CleanInvite(const QJsonValue &v);

#endif // PADFIELD_H
