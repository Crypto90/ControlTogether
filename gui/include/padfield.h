// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef PADFIELD_H
#define PADFIELD_H

#include <QJsonObject>
#include <QJsonValue>

/**
 * A player's controller in their look as a friend's profile and a public room name it (docs/friends.md
 * "Their controller", the page's web/js/friends/pad.js): {kind "skin", id, shape} or {kind "colour",
 * colour, own, shape}, checked; empty for none and for anything else.
 */
QJsonObject CleanPad(const QJsonValue &v);

#endif // PADFIELD_H
