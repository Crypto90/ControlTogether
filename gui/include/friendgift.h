// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Gifts between friends (docs/friends-protocol.md, "Gifts"): a player buys something on Ko-fi for a
// friend, pastes the code the order e-mailed them, and the code goes to that friend inside their chat,
// sealed as every message. The friend's app shows a gift card and redeems it with one button.
// The same rules as the page's (web/js/friends/gift.js), tested with the same cases
// (test/web/gift-vectors.json).

#ifndef CHIAKI_FRIENDGIFT_H
#define CHIAKI_FRIENDGIFT_H

#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace friendgift {

/** The project's Ko-fi shop and the two items that are no look or skin of their own. */
inline const QString KofiShop = QStringLiteral("https://ko-fi.com/crypto90/shop");
inline const QString KofiFour = QStringLiteral("d33b0bdbf8");
inline const QString KofiYear = QStringLiteral("d164df39ab");

/** How long a gift's name and note may be, in bytes of UTF-8. */
constexpr int NameBytes = 80;
constexpr int NoteBytes = 500;

/** A code as typed or pasted (any case, spaces and dashes anywhere) as ABCD-EFGH-JKLM-NPQR, or "". */
QString NormalCode(const QString &text);
/** The first code in a text (an e-mail pasted whole), or "". */
QString CodeIn(const QString &text);
/** skin, look, lookskin, match (one code of a set of matching skins), member (a tier for so many months), four or year; "" for anything else. */
QString KindOf(const QString &what);
/** The id of a skin's, look's or set's gift; "" for four and year. */
QString IdOf(const QString &what);
/** A membership's tier ("member:streamer-3"; the year is Supporter's), "" for anything else. */
QString MemberTier(const QString &what);
/** So many months in words, as the Ko-fi item's variations are called: "1 month", "3 months", "1 year". */
QString MonthsWords(int months);
/** The Ko-fi page to buy a gift on. */
QString KofiUrl(const QString &what, const QString &kofi);
/** What a gift is, in a few words. */
QString LineOf(const QString &what);
/** Its price on Ko-fi (a set's: 5 € for two codes, 9 € for four). */
QString PriceOf(const QString &what, int of = 2);
/**
 * Everything that can be given, from the released looks and skins as the app lists them (maps with
 * id, name, kofi and, for a skin, look, for a matching skin set, setName, setOf, setKofi): a year,
 * any four, each set of matching skins, each look alone and with its skin, each skin.
 * [{what, name, line, price, kofi, look, skin, of, option}]
 *
 * pieces: a look's own pieces the app knows ({kind: plate | emotes | entrance, id, name, look, kofi, earned}):
 * each a gift of its own, and a look whose emote pack is out has its whole set too (as gift.js catalogue()).
 * option: the option to choose on the look's Ko-fi item ("" for the look alone or an item of its own).
 * memberships: the server's ([{tier, kofi, lengths: [{months, price}]}]): each tier for each of its lengths.
 */
QVariantList Catalogue(const QVariantList &looks, const QVariantList &skins, const QVariantList &pieces = {}, const QVariantList &memberships = {});
/** "ok", "other", "used" or "" (see gift.js fits()). */
QString Fits(const QString &what, const QJsonObject &peek);
/** What a peek says the code holds, as a gift's "what", when it is one thing; "" otherwise. */
QString WhatOfPeek(const QJsonObject &peek);
/** A received gift as a client keeps it, or an empty object. */
QJsonObject CleanGift(const QJsonValue &gift);
/** The text a gift message carries for whoever shows only text: what, code, where, note. */
QString GiftText(const QJsonObject &gift);
/** A received receipt's gift message id, or "". */
QString CleanOpened(const QJsonValue &v);

}

#endif
