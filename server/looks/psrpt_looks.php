<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether looks and supporter keys for supporters and buyers.
//
// The project's own looks for the stream scenes (docs/stream-scenes.md, a .psrptpack file each)
// go to their owners through the app: it lists the looks released so far, shows their previews,
// and fetches a pack with the supporter key (docs/supporters.md), or for a look bought on Ko-fi as
// the installation that redeemed the buyer's code. A new look is released on a date of its own,
// so that a new one comes every week. Everybody may see the list and the previews; a pack is
// handed out only for a supporter key that is valid now, checked with the project's public key
// alone, or to an installation that redeemed a code for that look.
//
// A code can also carry a membership on Ko-fi: then it hands the installation a supporter key
// from a pool that the project signed ahead (supporter-keys pool; the private key is never here),
// and the app asks for the next one by itself while the membership runs. This file keeps no IP
// addresses, no e-mail addresses and no log.
//
// A buyer can always get their purchase back, while a code alone that went around gets nobody
// further than its six installations: the e-mail address of the Ko-fi order is the proof, kept
// only as a keyed hash (the "mail mark", psrpt_looks_mail_mark(): the same as the shop's webhook
// makes, with the same key). With it a lost code is replaced by a new one sent to that address
// (action lost), and a code in use on all its computers moves to a new one with a number sent there
// (move, move_confirm). Mail goes out only when asked for, and only to an address that bought.
//
// One file, no dependencies but PHP's sodium (PHP 7.4 or newer). README.md next to it says
// how to install it. The project: https://github.com/Crypto90/ControlTogether
//
// The looks folder (PSRPT_LOOKS_DIR) holds, next to each other:
//     looks.json         {"looks":[{"id":"neon-night","name":"Neon Night","version":1,"from":"2026-12-01","kofi":"70827d3b8c",
//                                   "hint":"Rain on a city that never sleeps."}, ...]}
//                        ("from": the day, UTC, from which it is handed out; left out: at once.
//                         "kofi": the code of its item in the Ko-fi shop, ko-fi.com/s/<code>.
//                         "hint": one line of at most 80 characters that never names the look,
//                         told ahead of its day; see "next" below)
//     <id>.psrptpack     the pack
//     <id>.jpg           its preview (640 x 360), optional
//     <id>-<show>.jpg    more of it for the shop, each optional: its other scenes (lobby, brb, play, difficulties,
//                        ending, 640 x 360), its background without any words (ground, 640 x 360) and its alerts
//                        (alerts, 960 x 540)
//     <id>-music.mp3     a short piece of its music (about 15 s), optional
//     <id>-sounds.mp3    some of its alert sounds one after another (about 10 s: follow, subscription, bits, raid),
//                        optional: the shop's Hear its alerts
//     <id>-tease.png     a picture of at most 12 x 7 pixels and 2 KB, made with the pack, optional:
//                        a blur of colour shown ahead of its day with the hint
//     skins.json         the controller skins (docs/controller-skins.md):
//                        {"skins":[{"id":"night-drive","name":"Neon Night","version":1,"family":"look","look":"neon-night",
//                                   "kofi":"...","about":"Gloss black, a neon rim and a sunset on the touchpad."},
//                                  {"id":"walnut",...,"family":"classic","from":"2026-12-01"}, ...]}
//                        (a skin made for a look, "look": released with that look, on its day here in
//                         looks.json and only once its pack is there, never on a day of its own; the
//                         others on "from", or at once without one; "about": one line about the skin,
//                         at most 240 characters, for the project's website, optional)
//                        an earned skin, never sold (Kindred, of Bring your friends' set): "earned": true and no
//                        "kofi" (any "kofi" is dropped), never chosen with credits; and
//                        matching skins, which come in sets: "set":"perfect-fit" on each skin of a set, and
//                        "sets":[{"id":"perfect-fit","name":"Perfect Fit","of":2,"kofi":"...","about":"..."}]
//                        ("of": 2 or 4, the friends a set's item is for: it gives a code for each, every code
//                         holding the whole set, psrpt_looks_set_codes_create(); a set is out once all its
//                         skins are, and has exactly "of" of them; a set's skin is no look's)
//     emotes.json        the premium emote packs of a session (web/js/emotemotion.js):
//                        {"emotes":[{"id":"neon","name":"Neon Nights","version":1,"kofi":"..."}, ...]}, listed at
//                        once or from a "from" day on, for the apps' "Get it" (ko-fi.com/s/<kofi>) and their files;
//                        "free" is everybody's, in the apps, never here
//     <id>.psrptemote    an emote pack's pictures and sounds, signed with the project's content key (made with
//                        promo/emotes/make-packs.cjs; this file hands it out, it does not check it)
//     plates.json        every nameplate (docs/controller-skins.md "Nameplates"): the numbers the apps draw the
//                        ring with, and the version of its decoration's pictures (web/js/nameplates.js):
//                        {"plates":[{"id":"coffee-house","name":"Coffee House","look":"coffee-house","art":1,
//                                    "ring":["#f8e8d0",...],"glow":"rgba(...)","text":["#ffe4c8",...],"accent":[...]}, ...]}
//                        (a look's own, "look": out with that look, never before it; any other on "from", none: out,
//                        and one of the apps' own with a look's id is listed as that look's once the look is out;
//                        "style":"squares" a ring of little squares; "earned":true never sold)
//     <id>.psrptplate    a nameplate's decoration, a still picture and a small sheet of it moving, signed with the
//     <id>.large.psrptplate  project's content key (coplay/nameplateart.h; made with the project's private
//                        renderer; this file hands them out, it does not check them); .large is the large sheet, for the big views
//     entrances.json     the entrances one arrives in (docs/entrances.md): {"entrances":[{"id":"royal","name":"Royal",
//                        "version":1,"kofi":"..."},{"id":"coffee-house","name":"Coffee House","look":"coffee-house"},
//                        {"id":"kindred","name":"Kindred","earned":true}, ...]}, listed at once or from a "from" day
//                        on, a look's own with its look; "hello" (Pop in) is everybody's, in the apps, never here
//     <id>.psrptentrance an entrance's drawings and sound, signed with the project's content key (made with
//                        promo/entrances/make-entrances.cjs; this file hands it out, it does not check it)
//     <id>.psrptskin     the skin's file, signed with the project's content key (made with
//                        promo/skins/make-skins.cjs; this file hands it out, it does not check it)
//     <id>-tease.png     for a skin made for a look, optional: its tease as a look's (at most 12 x 7
//                        and 2 KB), shown with the look's hint ahead of the look's day
// The codes folder (PSRPT_LOOKS_CODES_DIR; unless set, "codes" in the looks folder) holds what
// was bought on Ko-fi. None of it can be made again: keep the folder, and back it up.
//     <sha256 of the code>.json      {"v":1,"looks":["neon-night"],"skins":["night-drive"],"skin_credits":<n>,"emotes":["neon"],
//                                     "set":"<a set of matching skins: this code is one of its codes>",
//                                     "order":"<sha256 of the order id>","created":<Unix time>,
//                                     "owners":["<sha256 of an owner token>", ...],"member":"<a membership's name>",
//                                     "mail":"<the mail mark of the order's e-mail address>",
//                                     "seen":{"<sha256 of an owner token>":<Unix time, at most a day old>},
//                                     "move":{"owner":"<sha256 of a token>","number":"<a hash of the number>","until":<Unix time>,"tries":<n>}}
//                                    one of a batch, many codes made at once to be handed out, also has
//                                    {"batch":"<32 hex digits>","no":<its number in it>,"redeem_by":"<YYYY-MM-DD>, the last day
//                                     it can be redeemed for the first time (none: no such day)","redeemed":<when it first was>}
//                                    a code replaced by a new one (lost): {"v":1,"replaced":<Unix time>}
//     owners/<sha256 of a token>.json  {"codes":["<sha256 of a code>", ...]}
//     limits/<YYYY-MM-DD>/<sha256>    how often an address asked for a new code, or a code for a number, that day
//     members/<name>.json             a membership: {"v":1,"tier":"Venue","want":4,"until":<paid until, Unix time>,
//                                     "name":"<a keyed hash of the Ko-fi name>","created":..,"period":<days the last payment was for>,
//                                     "places":[{"id":"<supporter id>","until":<Unix time>,"owners":["<sha256 of a token>"]}]}
//                                     (<name>: a keyed hash of the buyer's e-mail address, made by the shop's webhook)
//     pool.txt                        the keys signed ahead (PSRPT_SUPPORTER_POOL): "<id> <YYYY-MM> <expiry> <key>" a line;
//                                     a new one is put in place with psrpt_looks_pool_install() (the website's admin
//                                     panel), which takes it only when every key is the project's and nothing of the
//                                     old one is lost - or copied over it by hand, unchecked
//     pool-used.txt                   every pool id ever given to a membership, one a line: an id is never given twice
// Deleting a code's file withdraws the code.
// The looks folder also gets counts/<YYYY-MM-DD>/<sha256> (a key's or an installation's packs that day, for the
// day's limit) and counts/days.txt, each cleared day's sums for two years: "<day> <packs> <keys and
// installations> <those at the limit>" a line, no key, id or hash. Next to the file of withdrawn ids
// (PSRPT_SUPPORTER_REVOKED), "<that file>.dates" notes the day each id was added: "<id> <YYYY-MM-DD>" a line.
//
// Reading (GET):
//     ?v=1                 the released looks: {"v":1,"ok":true,"looks":[{"id","name","version","size","from","preview","kofi","shows","skin"}],
//                          ("shows": what more of a look there is to see and hear, of PSRPT_LOOKS_SHOWS; none without;
//                          "skin": the skin it was made for where that skin is not its own, looks.json's "skin")
//                          "next":{"from":"YYYY-MM-DD","hint":"...","tease":"<base64 of the PNG>"}}
//                          ("next": the soonest look after today that has its pack and a hint, and only
//                          its day, its hint and its tease, never its id, name, version, size or Ko-fi
//                          item; "tease" only when <id>-tease.png is a PNG of at most 12 x 7 and 2 KB,
//                          handed on with nothing but its picture; no "next" when no look qualifies;
//                          "next":{...,"skin":{"tease":"<base64 of the PNG>"}} when a skin of skins.json is
//                          made for that look and <skin id>-tease.png is such a picture: only its tease,
//                          never the skin's id, name, version or Ko-fi item)
//                          and "skins":[{"id","name","version","family","look","set","earned","size","kofi","about"}], the released skins
//                          ("about" only when skins.json has one; nothing of a skin before its day, this line neither;
//                          "set" for a matching skin), "sets":[{"id","name","of","kofi","about"}] the sets whose
//                          skins are all out (no "sets" when there is none),
//                          and "plates":[{"id","name","look","deco","ring","glow","text","accent"}], the nameplates out,
//                          and "emotes":[{"id","name","kofi","version","size"}], the released emote packs of
//                          emotes.json ("size" once its file is there)
//     ?v=1&preview=<id>    a released look's preview, image/jpeg
//     ?v=1&preview=<id>&show=<show>  more of it (one of its "shows"): image/jpeg, the music and the sounds audio/mpeg
//     ?v=1&skin=<id>       a released skin's file, to anybody (the app's picker draws not-owned skins from it)
//     ?v=1&emote=<id>      a released emote pack's file, to anybody (everybody in a session draws everybody's emotes)
//     ?v=1&plate=<id>&part=base|large  a released nameplate's pictures (coplay/nameplateart.h), to anybody
//     ?v=1&levels=<engine>  the levels of VacuumAdventure for this version of the game (TikNova): "levels":{"list","sig"}, the
//                          list as text and its signature by the packs' key, as levels/<engine>/levels.json has it
// The app (POST, form fields):
//     v=1 action=get id=<id> key=<supporter key>
//     v=1 action=get id=<id> owner=<owner token>      (a look that a code redeemed there covers)
//   answer: the pack itself (application/octet-stream), or {"v":1,"ok":false,"error":"..."}
//   (429 once the key or the installation fetched PSRPT_LOOKS_PER_KEY_DAY packs today, UTC)
//     v=1 action=redeem code=<XXXX-XXXX-XXXX-XXXX> owner=<owner token>
//   answer: {"v":1,"ok":true,"looks":["neon-night", ...],"skins":[...],"skin_credits":<n>,"emotes":[...]} with the
//           looks the code covers, the released skins it covers, the skins it may still choose and its emote
//           packs; and for a
//           code with a membership "member" ("active", "ended", "waiting" or "full") and while it is
//           active "key" (a supporter key) and "until" (paid until, Unix time); or an error
//   (403 "code":"full" once PSRPT_LOOKS_OWNERS_PER_CODE other installations redeemed it, with
//    "move": whether it can be moved here (action move); a membership of more places takes one
//    installation for each. 410 "code":"replaced" for a code that lost replaced by a new one, "code":"late"
//    for one nobody redeemed by its last day)
//     v=1 action=peek code=<code>
//   answer: {"v":1,"ok":true,"looks":[...],"skins":[...],"skin_credits":<n>,"used":<installations>,"most":<n>}
//           and "member" (its tier) for a code with a membership, "set" for one of a set's codes: what a code holds, without redeeming
//           it and without writing anything (a gift: the giver's app checks the code before sending it
//           to a friend); errors as redeem (400, 404, 410 "replaced" or "late")
//     v=1 action=gift code=<code>
//   answer: {"v":1,"ok":true}, always the same: a code nobody uses yet is marked as a gift ("gift"), as the
//           giver's app sends it to a friend, so that the friend may keep it with their own e-mail address
//           once they open it (link); give marks its new code so too. At most 10 a code and day
//     v=1 action=link owner=<owner token> email=<address> [gift=<code>]
//   answer: {"v":1,"ok":true}, always the same: when the address bought anything, or this installation has
//           opened a gift nobody keeps yet, or gift is a code it may keep (a gift, or one it opened), a number
//           of 6 digits goes to it (PSRPT_LOOKS_LINKS_PER_DAY an address and day, 10 an installation), valid
//           for an hour
//     v=1 action=link_confirm owner=<owner token> number=<6 digits>
//   answer: as purchases, the installation now linked to the address (docs/kofi-link.md); or 403 "wrong"
//           with "left", 403 "tries", 410 "expired", 404 "none", as move_confirm. The gifts it has opened that
//           nobody keeps yet are kept with the address ("kept"), and so is each gift it opens from then on: that
//           address then lists them, uses them on another installation, gets them anew (lost) and moves them,
//           as the buyer's still can
//     v=1 action=purchases owner=<owner token>
//   answer: {"v":1,"ok":true,"purchases":[{"ref","looks","skins","skin_credits","member","used","most","here",
//           "given","at"}]} and "gift" for a gift the address keeps, newest first, never a code (ref: the first
//           16 hex digits of the code's hash);
//           404 "not_linked" for an installation linked to no address
//     v=1 action=use owner=<owner token> ref=<ref>
//   answer: as redeem, for a purchase of the linked address
//     v=1 action=keep owner=<owner token> code=<code>
//   answer: {"v":1,"ok":true,"kept":true|false}: the code kept with the linked address, when it is a gift or
//           this installation opened it, nobody keeps it yet and the address did not buy it ("kept": true also
//           when the address has it already); 404 "not_linked", at most 50 an installation and day
//     v=1 action=give owner=<owner token> ref=<ref> [again=1]
//   answer: {"v":1,"ok":true,"code":"<a new code>","ref":"<its ref>"}: a purchase nobody uses yet, as a gift
//           (the old code stops working); 409 "used" (somebody uses it), 409 "given" (given before: again=1
//           gives it once more, and the code given then stops working)
//     v=1 action=unlink owner=<owner token>
//   answer: {"v":1,"ok":true}; release unlinks too
//   (link, link_confirm need PSRPT_LOOKS_MAIL_KEY and PSRPT_LOOKS_MAILER, as lost and move)
//     v=1 action=renew owner=<owner token>
//   answer: {"v":1,"ok":true,"member":"active","key":"psrpt-s1...","until":<Unix time>}, or "member"
//           "ended" (the app keeps its key until it runs out) or "waiting"; 404 with no membership
//     v=1 action=lost email=<address>
//   answer: {"v":1,"ok":true}, always the same: each code of that address gets a new one in its place
//           (same looks and membership, same installations), all mailed to it in one e-mail, and the
//           old ones stop working; nothing when the address bought nothing, or asked
//           PSRPT_LOOKS_LOST_PER_DAY times today already
//     v=1 action=move code=<code> owner=<owner token> email=<address>
//   answer: {"v":1,"ok":true}, always the same: when the address is the code's, a number of 6 digits
//           goes to it (PSRPT_LOOKS_MOVES_PER_DAY a code and day), valid for an hour
//     v=1 action=move_confirm code=<code> owner=<owner token> number=<6 digits>
//   answer: as redeem, with this installation in the place of the one seen longest ago; or 403
//           "code":"wrong" with "left" (tries), 403 "tries" (the fifth wrong one: the number is void),
//           410 "expired", 404 "none" (no number for this installation)
//   (lost, move and move_confirm need PSRPT_LOOKS_MAIL_KEY and PSRPT_LOOKS_MAILER; without them 501
//    "code":"unavailable")
//     v=1 action=choose code=<code> owner=<owner token> skin=<id>     (or ref=<ref> for a linked installation's purchase)
//   answer: as redeem: one of the code's skin credits spent on a released skin it does not cover yet, for
//           good and for every installation of the code; 403 "code":"set" for a matching skin (it comes only
//           with its set), 403 "code":"earned" for an earned one, 403 "code":"none" without credits left, 409
//           "code":"covered" for a skin it covers already, 404 for no such skin (or not out yet); 429 after
//           PSRPT_LOOKS_CHOOSE_PER_DAY a code and day
//     v=1 action=levels owner=<owner token> inst=<installation key>          (TikNova: the levels of VacuumAdventure)
//   answer: {"v":1,"ok":true,"levels":[...],"level_credits":<n>,"member":true|false,"proofs":[...]}: the levels all
//           codes of this installation cover ("all": every one, later ones too), how many it may still choose, whether
//           one of them is a membership's, and a proof "level:<id>" for each level
//     v=1 action=choose_level owner=<owner token> inst=<installation key> level=<id>
//   answer: as levels: one level credit of one of its codes spent on a level it does not have yet, for good and for
//           every installation of that code; 404 for no such level, 409 "covered", 403 "none"; 429 after
//           PSRPT_LOOKS_CHOOSE_PER_DAY an installation and day
//     v=1 action=level id=<id> engine=<n> owner=<owner token>     (or key=<supporter key>)
//   answer: the level's pack (a zip, application/octet-stream) for whoever has the level or a valid supporter key; 403
//           for nobody else; 429 after PSRPT_LOOKS_SAME_LEVEL_PER_DAY for that level, an installation or key and day
//     v=1 action=release owner=<owner token>
//   answer: {"v":1,"ok":true,"released":<codes>}: the installation gives up its places on all its
//           codes (a computer being sold or reset); what it installed stays, without updates
// An owner token is 32 random bytes in base64url that an installation of the app makes once.
// The page for web browsers (another origin, PSRPT_LOOKS_ORIGINS) may ask for the list, a skin's file,
// redeem, peek, choose and renew, for the skins of its players, and link, link_confirm, purchases, keep, use,
// give, gift and unlink, to give its player's purchases as gifts; packs and everything else are for the app alone.
// A code notes when each of its installations last asked (redeem, get, renew; at most once a day):
// a move takes the place of the one seen longest ago, or of one never seen since this was added.
//
// A membership's key: of the pool's keys for the installation's id, the one that runs out first but
// not before the paid time. One place of one id takes up to PSRPT_LOOKS_OWNERS_PER_CODE
// installations; a membership of more places (a venue: one for each console) one installation each.
//
// Each pack handed out carries whom it was fetched for ("licensee", the first field of its JSON):
// the supporter key's id, or "o-" and 16 hex digits of a hash of the order behind the code. A pack
// that turns up in public names the key to withdraw, or the order. Kept per key or installation
// and day is only a count, under a hash, for the day's limit (and each day's sums, above); per code
// and membership only what is shown above, and a membership until 90 days after its paid time.
// The withdrawn ids are changed in one place (psrpt_looks_revoked_change()): under a lock, a whole new
// file moved into place, so that the servers reading it never see half of it.
// An id is 1 to 40 of a-z, 0-9 and "-", starting with a letter or digit.
//
// For whoever runs it, on the command line (as the web server's user):
//     php psrpt_looks.php issue <order> <id> [<id> ...]    a new code for these looks (skins as skin:<id>, skins to
//                                                          choose as credits:<n>, emote packs as emote:<id>
//                                                          from emotes.json; VacuumAdventure levels as level:<id> or
//                                                          level:all, to choose as levels:<n>; or set:<id> alone, a set's codes,
//                                                          one for each friend), printed (for a
//                                                          buyer whose e-mail got lost: <order> is the
//                                                          Ko-fi transaction id)
//     php psrpt_looks.php find <o-... | order>             the codes behind a stamp or an order
//     php psrpt_looks.php mail <order | code> <e-mail>     puts the mail mark of the order's address on its
//                                                          codes (orders from before lost and move), so
//                                                          that the buyer can restore them by themselves
//     php psrpt_looks.php pool                             how many ids are left, and how far the keys reach
//     php psrpt_looks.php pool skip <n>                    after a restore: the next n ids are never given
//     php psrpt_looks.php member <supporter id>            the membership that has this id
//     php psrpt_looks.php revoke <supporter id>            ends that membership and withdraws its ids

declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_looks.config.php next to this one that returns them as an array (an environment
// variable wins over the file, the file over the value here).

/** Folder with looks.json, the packs and the previews. Must not be reachable from the web. */
const PSRPT_LOOKS_DIR = '';
/** The project's public key for supporter keys (base64url, 32 bytes). Empty: no pack for anybody. */
const PSRPT_SUPPORTER_PUBKEY = '';
/** A file with withdrawn supporter ids, one per line. Empty: none. */
const PSRPT_SUPPORTER_REVOKED = '';
/** Packs one supporter key, or one installation with codes, may fetch per day (UTC): all looks twice over, then 429. */
const PSRPT_LOOKS_PER_KEY_DAY = 60;
/** Folder for the codes of looks bought on Ko-fi; keep it and back it up. Empty: "codes" in the looks folder. Must not be reachable from the web. */
const PSRPT_LOOKS_CODES_DIR = '';
/**
 * Installations one code may be redeemed on: the buyer's own. ControlTogether and CryptoPad take one
 * each, so six are three computers with both apps (3 until 2026-12, before CryptoPad took codes).
 */
const PSRPT_LOOKS_OWNERS_PER_CODE = 6;
/** The supporter keys signed ahead for memberships (supporter-keys pool); private, backed up. Empty: "pool.txt" in the codes folder. */
const PSRPT_SUPPORTER_POOL = '';
/**
 * The key of the mail marks: the same as the shop's webhook makes them with (on gamernova.net its
 * PSRPT_KOFI_FINGERPRINT_KEY). Secret. Empty: no lost and no move. With it, the file also needs
 * PSRPT_LOOKS_MAILER in psrpt_looks.config.php: a function (string $to, string $subject, string $text): bool
 * that sends a plain-text e-mail; with a fourth parameter, string $html, it gets the same e-mail as HTML too
 * and sends both (multipart/alternative).
 */
const PSRPT_LOOKS_MAIL_KEY = '';
/** New codes one e-mail address may ask for per day (UTC); beyond that the same answer, and no mail. */
const PSRPT_LOOKS_LOST_PER_DAY = 3;
/** Numbers for linking an app that may be mailed to one address per day (UTC). */
const PSRPT_LOOKS_LINKS_PER_DAY = 3;
/** Numbers for moving one code that may be mailed per day (UTC). */
const PSRPT_LOOKS_MOVES_PER_DAY = 3;
/** Wrong numbers a move takes before it is void. */
const PSRPT_LOOKS_MOVE_TRIES = 5;
/**
 * Skins one code, or levels one installation, may choose with its credits per day (UTC). Whoever buys two packages of 15
 * levels may choose all of them on one day: what is there to choose is bound by the credits, this only stops a loop.
 */
const PSRPT_LOOKS_CHOOSE_PER_DAY = 100;
/**
 * How often one installation or supporter key may fetch the pack of one and the same level per day (UTC): a key's six
 * installations twice each. Every level is counted for itself, so whoever has all of them gets all of them on one day,
 * however many there are by now; what this stops is a pack fetched over and over, and a key that is passed around.
 */
const PSRPT_LOOKS_SAME_LEVEL_PER_DAY = 12;
/**
 * Ownership proofs (docs/controller-skins.md, "Ownership"): how long one is valid. The app asks for
 * fresh ones whenever it is online, so an app that stays offline keeps what was bought this long.
 */
const PSRPT_LOOKS_PROOF_DAYS = 365;
/** How often an installation may ask for its proofs in a day (action=proof). */
const PSRPT_LOOKS_PROOFS_PER_DAY = 50;
/** Web pages that may ask for skins and redeem (the page for web browsers), comma-separated origins; empty: none. */
const PSRPT_LOOKS_ORIGINS = '';
/**
 * The header "Access-Control-Allow-Origin" for those pages: "origin" sends the asking page's own origin
 * back (a server of one's own with no proxy in front), another value is sent as it is ("*" or one
 * origin); empty when a reverse proxy adds it, as gamernova.net's does (two such headers and a browser
 * refuses the answer), as PSRPT_LINKS_CORS in psrpt_links.php.
 */
const PSRPT_LOOKS_CORS = '';
/** The most a next look's tease (<id>-tease.png, at most 12 x 7) may weigh; a larger one is left out. */
const PSRPT_LOOKS_TEASE_BYTES = 2048;
/**
 * The project's own nameplates' ids (coplay/include/coplay/nameplates.h): a code's "plates" are of these
 * or of a look's own in plates.json. Each is listed and drawn from plates.json and its pictures
 * (<id>.psrptplate); a code gives the proof "plate:<id>". Kindred is never sold: Bring your friends
 * gives it.
 */
const PSRPT_LOOKS_PLATES = ['aurora', 'laurel', 'neon', 'ember', 'frost', 'pixel', 'galaxy', 'sweetheart', 'sakura', 'deepsea',
    'thunder', 'royal', 'orbit', 'slime', 'jungle', 'turbo', 'rhythm', 'jewel', 'winter', 'kitty', 'imp', 'angel', 'glitch',
    'sunburst', 'kindred'];
/**
 * Bring your friends (docs/friends.md "Bring your friends"): the Kindred set comes once this many new
 * friends' installations have each played 20 minutes with the one who brought them, from at least
 * this many networks and on at least this many days; and how many a network may vouch for in a day.
 */
const PSRPT_LOOKS_INVITE_FRIENDS = 3;
const PSRPT_LOOKS_INVITE_NETWORKS = 2;
const PSRPT_LOOKS_INVITE_DAYS = 2;
/** Days a vouch's network (its keyed hash) is kept; after them only that it counted as a network stays. */
const PSRPT_LOOKS_VOUCH_NETWORK_DAYS = 30;
const PSRPT_LOOKS_VOUCHES_PER_DAY = 10;
/** The header a proxy in front names the caller's address in (the friends server's PSRPT_FRIENDS_CLIENT_HEADER); "" for none. */
const PSRPT_LOOKS_CLIENT_HEADER = '';
/**
 * The Kindred set, of every kind one: what Bring your friends gives, as one code linked to the one
 * who brought the friends. Never sold; a supporter has it only so too. Kinds this version does not
 * hand out yet stay in the code for the apps that know them.
 */
const PSRPT_LOOKS_KINDRED = ['skins' => ['kindred'], 'plates' => ['kindred'], 'emotes' => ['kindred'], 'entrances' => ['kindred'],
    'looks' => ['kindred']];

function psrpt_looks_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_looks.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

function psrpt_looks_setting(string $name, string $default): string
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_looks_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    return $value === '' ? $default : $value;
}

/** The page's origin when PSRPT_LOOKS_ORIGINS lets it ask (psrpt_looks_origin()), else "". */
$GLOBALS['psrpt_looks_cors'] = '';

/** For a page PSRPT_LOOKS_ORIGINS lets ask: the CORS header, as PSRPT_LOOKS_CORS says (none when a proxy adds it). */
function psrpt_looks_cors_header(): void
{
    if ($GLOBALS['psrpt_looks_cors'] === '') {
        return;
    }
    $cors = psrpt_looks_setting('PSRPT_LOOKS_CORS', PSRPT_LOOKS_CORS);
    if ($cors === 'origin') {
        header('Access-Control-Allow-Origin: ' . $GLOBALS['psrpt_looks_cors']);
        header('Vary: Origin');
    } elseif ($cors !== '' && preg_match('/^(\*|https?:\/\/[A-Za-z0-9.:\[\]-]+)$/', $cors)) {
        header('Access-Control-Allow-Origin: ' . $cors);
    }
}

/** @return never */
function psrpt_looks_answer(int $status, array $body): void
{
    http_response_code($status);
    psrpt_looks_cors_header();
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    echo json_encode(['v' => 1] + $body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

/**
 * Answers at once and goes on afterwards: for lost and move, whose answer is the same whatever they
 * find, so that neither it nor how long it took says whether an address bought anything. The answer
 * goes out whole (its length said, not compressed) before the work starts; the caller exits. Without
 * PHP-FPM the connection stays open until then, which only a proxy in front keeps from the caller.
 */
function psrpt_looks_answer_first(int $status, array $body): void
{
    ignore_user_abort(true);
    if (ini_get('zlib.output_compression')) {
        @ini_set('zlib.output_compression', '0');
    }
    if (function_exists('apache_setenv')) {
        @apache_setenv('no-gzip', '1');
    }
    $text = (string) json_encode(['v' => 1] + $body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    http_response_code($status);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    header('Content-Length: ' . strlen($text));
    header('Connection: close');
    echo $text;
    if (function_exists('fastcgi_finish_request')) {
        fastcgi_finish_request();
        return;
    }
    while (ob_get_level() > 0) {
        @ob_end_flush();
    }
    flush();
}

function psrpt_looks_b64($text): ?string
{
    if (!is_string($text) || $text === '' || !preg_match('/^[A-Za-z0-9_-]+$/', $text)) {
        return null;
    }
    $raw = base64_decode(strtr($text, '-_', '+/') . str_repeat('=', (4 - strlen($text) % 4) % 4), true);
    return $raw === false ? null : $raw;
}

/**
 * A supporter key's id and expiry when the project signed it - its shape and its signature, whatever
 * its expiry or the list of withdrawn ids say; a string saying why not otherwise.
 *
 * @return array{id: string, exp: int}|string
 */
function psrpt_looks_signed($key)
{
    if (!function_exists('sodium_crypto_sign_verify_detached')) {
        return 'this server cannot check supporter keys (PHP without sodium)';
    }
    $pub = psrpt_looks_b64(psrpt_looks_setting('PSRPT_SUPPORTER_PUBKEY', PSRPT_SUPPORTER_PUBKEY));
    if ($pub === null || strlen($pub) !== SODIUM_CRYPTO_SIGN_PUBLICKEYBYTES) {
        return 'this server takes no supporter keys';
    }
    if (!is_string($key) || strlen($key) > 200 || strncmp($key, 'psrpt-s1.', 9) !== 0) {
        return 'this is not a supporter key';
    }
    $parts = explode('.', substr($key, 9));
    if (count($parts) !== 2) {
        return 'this is not a supporter key';
    }
    $payload = psrpt_looks_b64($parts[0]);
    $sig = psrpt_looks_b64($parts[1]);
    if ($payload === null || $sig === null || strlen($sig) !== SODIUM_CRYPTO_SIGN_BYTES
        || !preg_match('/^\{"v":1,"id":"([0-9a-f]{16})","exp":([1-9][0-9]{0,11})\}$/', $payload, $m)) {
        return 'this is not a supporter key';
    }
    if (!sodium_crypto_sign_verify_detached($sig, $payload, $pub)) {
        return 'this key was not made by the project';
    }
    return ['id' => $m[1], 'exp' => (int) $m[2]];
}

/**
 * A supporter key's id and expiry when it is valid now; a string saying why not otherwise.
 * Exactly what coplay's CheckSupporterKey() takes (supporter.h), as psrpt_links.php checks it.
 *
 * @return array{id: string, exp: int}|string
 */
function psrpt_looks_supporter($key)
{
    $signed = psrpt_looks_signed($key);
    if (is_string($signed)) {
        return $signed;
    }
    $revoked_file = psrpt_looks_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED);
    if ($revoked_file !== '' && is_file($revoked_file)) {
        $revoked = file($revoked_file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [];
        if (in_array($signed['id'], array_map('trim', $revoked), true)) {
            return 'this key was withdrawn';
        }
    }
    if ($signed['exp'] <= time()) {
        return 'this key has run out';
    }
    return $signed;
}

function psrpt_looks_id($value): ?string
{
    return is_string($value) && preg_match('/^[a-z0-9][a-z0-9-]{0,39}$/', $value) ? $value : null;
}

/**
 * The longest id a piece somebody wears may have: a look, its skin, nameplate, emote pack and entrance share
 * the look's id, and a whole set (the skin, the nameplate and the entrance, each with its ownership proof)
 * must fit a guest's Hello in one packet with the longest name (coplay's test
 * net_entrances_everybody_sees_only_what_the_host_checked: 1194 of 1202 bytes at 16 letters, about 6 more
 * for every letter, so 17 just fits and 18 does not; 16 keeps a letter's room). Lifting it means sending
 * what one wears in a message of its own.
 */
const PSRPT_LOOKS_WORN_ID_MAX = 16;

/** An id of looks.json, skins.json, plates.json, emotes.json or entrances.json: well-formed and short enough to wear. */
function psrpt_looks_worn_id($value, string $list): ?string
{
    $id = psrpt_looks_id($value);
    if ($id !== null && strlen($id) > PSRPT_LOOKS_WORN_ID_MAX) {
        // Left out without a word (this file writes no log): the project's tools refuse such an id before it
        // reaches a list (promo/looks check_look_id), as a whole set would not fit a guest's Hello
        return null;
    }
    return $id;
}

/**
 * Every look of looks.json with a well-formed id and day, released or not, with or without its pack:
 * "kofi" is the code of its item in the Ko-fi shop, or "", and "hint" its hint as psrpt_looks_hint()
 * lets it through, or "", and "accent" its accent colour (#rrggbb, for the app's card of a look not
 * installed yet), or "", and "skin" the skin of skins.json the look was made for, where that skin is not the
 * look's own (a skin of its own, out before the look, or one of a matching set: it keeps its family, item and
 * set), or "", and "upright" which part of its picture stands in a live stream's upright picture, or null.
 *
 * @return array<string, array{id: string, name: string, version: int, from: string, kofi: string, hint: string, accent: string, earned: bool, skin: string, upright: ?array{x: float, top: bool}}>
 */
function psrpt_looks_list(string $dir): array
{
    $raw = @file_get_contents($dir . DIRECTORY_SEPARATOR . 'looks.json');
    $data = is_string($raw) ? json_decode($raw, true) : null;
    $list = is_array($data) && isset($data['looks']) && is_array($data['looks']) ? $data['looks'] : [];
    $looks = [];
    foreach ($list as $look) {
        if (!is_array($look)) {
            continue;
        }
        $id = psrpt_looks_worn_id($look['id'] ?? null, 'looks.json');
        $from = is_string($look['from'] ?? null) ? $look['from'] : '';
        if ($id === null || ($from !== '' && !preg_match('/^\d{4}-\d{2}-\d{2}$/', $from))) {
            continue;
        }
        $name = is_string($look['name'] ?? null) ? trim($look['name']) : $id;
        $name = function_exists('mb_substr') ? mb_substr($name, 0, 60) : substr($name, 0, 60);
        $kofi = $look['kofi'] ?? null;
        $looks[$id] = [
            'id' => $id,
            'name' => $name !== '' ? $name : $id,
            'version' => max(1, (int) ($look['version'] ?? 1)),
            'from' => $from,
            'kofi' => is_string($kofi) && preg_match('/^[a-z0-9]{1,40}$/i', $kofi) ? strtolower($kofi) : '',
            'hint' => psrpt_looks_hint($look['hint'] ?? null, $id, $name !== '' ? $name : $id),
            'accent' => is_string($look['accent'] ?? null) && preg_match('/^#[0-9a-f]{6}$/i', $look['accent']) ? strtolower($look['accent']) : '',
            // Earned, never sold (Kindred, of Bring your friends' set): no Ko-fi item, never a supporter key's
            'earned' => ($look['earned'] ?? false) === true,
            'skin' => is_string($look['skin'] ?? null) && preg_match('/^[a-z0-9][a-z0-9-]{0,39}$/', $look['skin']) ? $look['skin'] : '',
            'upright' => psrpt_looks_upright($look['upright'] ?? null),
        ];
        if ($looks[$id]['earned']) {
            $looks[$id]['kofi'] = '';
        }
    }
    return $looks;
}

/**
 * Which part of a look's wide picture stands in the upright picture of a live stream: "x", the part of its width in
 * the middle (0 to 1), and "top", whether its art hangs from the upper edge; null when looks.json says nothing.
 *
 * @return array{x: float, top: bool}|null
 */
function psrpt_looks_upright($upright): ?array
{
    $x = is_array($upright) ? ($upright['x'] ?? null) : null;
    if (!is_int($x) && !is_float($x)) {
        return null;
    }
    return ['x' => round(max(0.0, min(1.0, (float) $x)), 3), 'top' => ($upright['top'] ?? false) === true];
}

/** Lower case words of letters and digits, one space between them and one on each end. */
function psrpt_looks_words(string $text): string
{
    $lower = function_exists('mb_strtolower') ? mb_strtolower($text, 'UTF-8') : strtolower($text);
    return ' ' . trim((string) preg_replace('/[^\p{L}\p{N}]+/u', ' ', $lower)) . ' ';
}

/**
 * A look's hint as it may be told ahead of its day: one line of at most 80 characters that names the
 * look neither by its name nor by its id (as words in any case, or a name of several words run
 * together); "" otherwise, and then the look has no hint.
 */
function psrpt_looks_hint($hint, string $id, string $name): string
{
    if (!is_string($hint) || !preg_match('//u', $hint)) {
        return '';
    }
    $hint = trim($hint);
    $length = function_exists('mb_strlen') ? mb_strlen($hint, 'UTF-8') : strlen($hint);
    if ($hint === '' || $length > 80 || preg_match('/[\x00-\x1F\x7F\x{2028}\x{2029}]/u', $hint)) {
        return '';
    }
    $words = psrpt_looks_words($hint);
    $joined = str_replace(' ', '', $words);
    foreach ([$name, str_replace('-', ' ', $id)] as $own) {
        $own = psrpt_looks_words($own);
        if (trim($own) !== '' && (strpos($words, $own) !== false
            || (substr_count(trim($own), ' ') > 0 && strpos($joined, str_replace(' ', '', $own)) !== false))) {
            return '';
        }
    }
    return $hint;
}

/**
 * A look's tease, <id>-tease.png: a PNG of at most 12 x 7 pixels and PSRPT_LOOKS_TEASE_BYTES, handed on
 * with only the chunks of its picture (IHDR, PLTE, tRNS, IDAT, IEND), so that no text or date written
 * into the file goes along; null when there is none, or it is anything else.
 */
function psrpt_looks_tease(string $dir, string $id): ?string
{
    // basename(): an id never names another folder
    $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '-tease.png';
    $size = is_file($file) ? filesize($file) : false;
    if ($size === false || $size > PSRPT_LOOKS_TEASE_BYTES) {
        return null;
    }
    $png = @file_get_contents($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in looks.json, under basename()
    if (!is_string($png) || strncmp($png, "\x89PNG\r\n\x1a\n", 8) !== 0) {
        return null;
    }
    $kept = substr($png, 0, 8);
    $at = 8;
    $total = strlen($png);
    $header = false;
    while ($at + 12 <= $total) {
        $length = unpack('N', substr($png, $at, 4))[1];
        $type = substr($png, $at + 4, 4);
        if ($length > $total - $at - 12
            || pack('N', crc32($type . substr($png, $at + 8, $length))) !== substr($png, $at + 8 + $length, 4)) {
            return null;
        }
        if (!$header) {
            // The first chunk says its size: 1 to 12 wide, 1 to 7 high
            $pixels = $type === 'IHDR' && $length === 13 ? unpack('Nwidth/Nheight', substr($png, $at + 8, 8)) : null;
            if (!$pixels || $pixels['width'] < 1 || $pixels['width'] > 12 || $pixels['height'] < 1 || $pixels['height'] > 7) {
                return null;
            }
            $header = true;
        }
        if (in_array($type, ['IHDR', 'PLTE', 'tRNS', 'IDAT', 'IEND'], true)) {
            $kept .= substr($png, $at, 12 + $length);
        }
        $at += 12 + $length;
        if ($type === 'IEND') {
            return $kept;
        }
    }
    return null;
}

/**
 * What everybody may know of the next look ahead of its day: the soonest one after today (UTC) that
 * has its pack and a hint, as {"from", "hint", "tease"} ("tease" only with psrpt_looks_tease()), or null
 * when none does. Nothing else of it: not its id, name, version, size, Ko-fi item or preview, which
 * stay as hidden as its pack until its day. A skin made for it (skins.json, with its file) is teased
 * along as "skin": {"tease"}, its <skin id>-tease.png with the same checks, and nothing else of it
 * either: no id, name, version or Ko-fi item; no "skin" without such a picture.
 *
 * @return array{from: string, hint: string, tease?: string, skin?: array{tease: string}}|null
 */
function psrpt_looks_next(string $dir): ?array
{
    $today = gmdate('Y-m-d');
    $soonest = null;
    foreach (psrpt_looks_list($dir) as $id => $look) {
        if ($look['from'] === '' || $look['from'] <= $today || $look['hint'] === ''
            || !is_file($dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptpack')) {
            continue;
        }
        // Two on the same day: the first in looks.json
        if ($soonest === null || $look['from'] < $soonest['from']) {
            $soonest = $look;
        }
    }
    if ($soonest === null) {
        return null;
    }
    $tease = psrpt_looks_tease($dir, $soonest['id']);
    // Its skin, if one is made for it: the first in skins.json with its file and its tease
    $skin_tease = null;
    foreach (psrpt_looks_skins_list($dir) as $id => $skin) {
        if ($skin['look'] === $soonest['id'] && is_file($dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptskin')) {
            $skin_tease = psrpt_looks_tease($dir, $id);
            if ($skin_tease !== null) {
                break;
            }
        }
    }
    return ['from' => $soonest['from'], 'hint' => $soonest['hint']]
        + ($tease !== null ? ['tease' => base64_encode($tease)] : [])
        + ($skin_tease !== null ? ['skin' => ['tease' => base64_encode($skin_tease)]] : []);
}

/** What more of a look the shop may show (<id>-<show>.jpg, the music and its alerts' sounds <id>-<show>.mp3), in this order. */
const PSRPT_LOOKS_SHOWS = ['lobby', 'brb', 'play', 'difficulties', 'ending', 'ground', 'alerts', 'music', 'sounds'];

/** Whether a show (PSRPT_LOOKS_SHOWS) is to hear (audio/mpeg), not to see. */
function psrpt_looks_show_heard(string $show): bool
{
    return $show === 'music' || $show === 'sounds';
}

/**
 * The file of a look's show (PSRPT_LOOKS_SHOWS) in the folder, whether or not it is there.
 */
function psrpt_looks_show_file(string $dir, string $id, string $show): string
{
    return $dir . DIRECTORY_SEPARATOR . basename($id) . '-' . basename($show) . (psrpt_looks_show_heard($show) ? '.mp3' : '.jpg');
}

/**
 * The looks released by now, from looks.json, each with its pack in the folder.
 *
 * @return array<string, array{id: string, name: string, version: int, from: string, size: int, preview: bool, kofi?: string, shows?: list<string>, skin?: string, upright?: array{x: float, top: bool}}>
 */
function psrpt_looks_released(string $dir): array
{
    $today = gmdate('Y-m-d');
    $released = [];
    foreach (psrpt_looks_list($dir) as $id => $look) {
        // basename(): an id never names another folder
        $pack = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptpack';
        if ($look['from'] > $today || !is_file($pack)) {
            continue;
        }
        $released[$id] = [
            'id' => $id,
            'name' => $look['name'],
            'version' => $look['version'],
            'from' => $look['from'],
            'size' => (int) filesize($pack),
            'preview' => is_file($dir . DIRECTORY_SEPARATOR . basename($id) . '.jpg'),
        ] + ($look['kofi'] !== '' ? ['kofi' => $look['kofi']] : [])
            + (($shows = array_values(array_filter(PSRPT_LOOKS_SHOWS, fn(string $show): bool => is_file(psrpt_looks_show_file($dir, $id, $show))))) !== []
                ? ['shows' => $shows] : [])
            + ($look['accent'] !== '' ? ['colors' => ['accent' => $look['accent']]] : [])
            + ($look['earned'] ? ['earned' => true] : [])
            // The skin it was made for, when that skin is not its own (its look's item sells them together)
            + ($look['skin'] !== '' ? ['skin' => $look['skin']] : [])
            + ($look['upright'] !== null ? ['upright' => $look['upright']] : []);
    }
    return $released;
}

/**
 * Every skin of skins.json with a well-formed id: "look" the look it is made for (it comes out with it),
 * "from" its own day for any other ("" at once), "set" the set of matching skins it belongs to ("" none;
 * a set skins.json's "sets" names, psrpt_looks_sets_list(), and never a look's skin).
 *
 * @return array<string, array{id: string, name: string, version: int, family: string, look: string, from: string, kofi: string, about: string, set: string, earned: bool}>
 */
function psrpt_looks_skins_list(string $dir): array
{
    $raw = @file_get_contents($dir . DIRECTORY_SEPARATOR . 'skins.json');
    $data = is_string($raw) ? json_decode($raw, true) : null;
    $sets = psrpt_looks_sets_list($dir);
    $skins = [];
    foreach (is_array($data) && is_array($data['skins'] ?? null) ? $data['skins'] : [] as $skin) {
        if (!is_array($skin)) {
            continue;
        }
        $id = psrpt_looks_worn_id($skin['id'] ?? null, 'skins.json');
        $look = isset($skin['look']) ? psrpt_looks_id($skin['look']) : '';
        $from = is_string($skin['from'] ?? null) ? $skin['from'] : '';
        if ($id === null || $look === null || ($from !== '' && !preg_match('/^\d{4}-\d{2}-\d{2}$/', $from))) {
            continue;
        }
        $name = is_string($skin['name'] ?? null) ? trim($skin['name']) : '';
        $name = function_exists('mb_substr') ? mb_substr($name, 0, 60) : substr($name, 0, 60);
        $family = is_string($skin['family'] ?? null) && preg_match('/^[a-z]{1,20}$/', $skin['family']) ? $skin['family'] : 'own';
        $kofi = $skin['kofi'] ?? null;
        // One line about it, for the website: one line of text, whatever skins.json has in it
        $about = is_string($skin['about'] ?? null) ? preg_replace('/[\x00-\x1F\x7F\s]+/u', ' ', $skin['about']) : '';
        $about = trim(is_string($about) ? $about : '');
        $about = function_exists('mb_substr') ? mb_substr($about, 0, 240) : substr($about, 0, 240);
        $set = isset($skin['set']) ? psrpt_looks_id($skin['set']) : '';
        $skins[$id] = [
            'id' => $id,
            'name' => $name !== '' ? $name : $id,
            'version' => max(1, (int) ($skin['version'] ?? 1)),
            'family' => $family,
            'look' => $look,
            // A look's skin never has a day of its own: its look's day is the only one
            'from' => $look !== '' ? '' : $from,
            'kofi' => ($skin['earned'] ?? null) !== true && is_string($kofi) && preg_match('/^[a-z0-9]{1,40}$/i', $kofi) ? strtolower($kofi) : '',
            'about' => $about,
            // A matching skin: only of a set skins.json has, and never a look's
            'set' => $set !== null && $set !== '' && $look === '' && isset($sets[$set]) ? $set : '',
            // Earned, never sold (Kindred, of Bring your friends' set): no Ko-fi item, never chosen with credits
            'earned' => ($skin['earned'] ?? null) === true,
        ];
    }
    return $skins;
}

/**
 * The sets of matching skins in skins.json ("sets"): id, name, "of" (2 or 4: the friends its item is
 * for, a code each), its Ko-fi item, one line about it. Whether a set is out: psrpt_looks_sets_released().
 *
 * @return array<string, array{id: string, name: string, of: int, kofi: string, about: string}>
 */
function psrpt_looks_sets_list(string $dir): array
{
    $raw = @file_get_contents($dir . DIRECTORY_SEPARATOR . 'skins.json');
    $data = is_string($raw) ? json_decode($raw, true) : null;
    $sets = [];
    foreach (is_array($data) && is_array($data['sets'] ?? null) ? $data['sets'] : [] as $set) {
        if (!is_array($set)) {
            continue;
        }
        $id = psrpt_looks_id($set['id'] ?? null);
        $of = $set['of'] ?? null;
        if ($id === null || ($of !== 2 && $of !== 4)) {
            continue;
        }
        $name = is_string($set['name'] ?? null) ? trim($set['name']) : '';
        $name = function_exists('mb_substr') ? mb_substr($name, 0, 60) : substr($name, 0, 60);
        $about = is_string($set['about'] ?? null) ? preg_replace('/[\x00-\x1F\x7F\s]+/u', ' ', $set['about']) : '';
        $about = trim(is_string($about) ? $about : '');
        $about = function_exists('mb_substr') ? mb_substr($about, 0, 240) : substr($about, 0, 240);
        $kofi = $set['kofi'] ?? null;
        $sets[$id] = [
            'id' => $id,
            'name' => $name !== '' ? $name : $id,
            'of' => $of,
            'kofi' => is_string($kofi) && preg_match('/^[a-z0-9]{1,40}$/i', $kofi) ? strtolower($kofi) : '',
            'about' => $about,
        ];
    }
    return $sets;
}

/**
 * The skins of each set (psrpt_looks_skins_list()'s order), whether out or not: set id => skin ids.
 *
 * @return array<string, list<string>>
 */
function psrpt_looks_set_members(array $skins): array
{
    $out = [];
    foreach ($skins as $id => $skin) {
        if (($skin['set'] ?? '') !== '') {
            $out[$skin['set']][] = (string) $id;
        }
    }
    return $out;
}

/**
 * The sets that are out: every one of its skins out ($skins_released, psrpt_looks_skins_released(),
 * which lists a set's skins only together), exactly as many as its "of". Before that a set says
 * nothing of itself, as a skin does not.
 *
 * @return array<string, array{id: string, name: string, of: int, kofi?: string, about?: string}>
 */
function psrpt_looks_sets_released(string $dir, array $skins_released): array
{
    $members = psrpt_looks_set_members(psrpt_looks_skins_list($dir));
    $out = [];
    foreach (psrpt_looks_sets_list($dir) as $id => $set) {
        $skins = $members[$id] ?? [];
        if (count($skins) !== $set['of'] || array_diff($skins, array_keys($skins_released))) {
            continue;
        }
        $out[$id] = ['id' => $id, 'name' => $set['name'], 'of' => $set['of']]
            + ($set['kofi'] !== '' ? ['kofi' => $set['kofi']] : [])
            + ($set['about'] !== '' ? ['about' => $set['about']] : []);
    }
    return $out;
}

/**
 * The skins out today, with their files: a look's skin only once its look is released (on its day in
 * looks.json, with its pack there: $released_looks, psrpt_looks_released()); any other on its "from".
 * Before that nothing of a skin is handed out: not in the list, not its file, not to a code.
 */
function psrpt_looks_skins_released(string $dir, array $released_looks): array
{
    $today = gmdate('Y-m-d');
    $out = [];
    $list = psrpt_looks_skins_list($dir);
    foreach ($list as $id => $skin) {
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptskin';
        if ($skin['look'] !== '' ? !isset($released_looks[$skin['look']]) : $skin['from'] > $today) {
            continue;
        }
        if (!is_file($file)) {
            continue;
        }
        $out[$id] = ['id' => $id, 'name' => $skin['name'], 'version' => $skin['version'], 'family' => $skin['family']]
            + ($skin['look'] !== '' ? ['look' => $skin['look']] : [])
            + ($skin['set'] !== '' ? ['set' => $skin['set']] : [])
            + ($skin['earned'] ? ['earned' => true] : [])
            + ['size' => (int) filesize($file)]
            + ($skin['kofi'] !== '' ? ['kofi' => $skin['kofi']] : [])
            + ($skin['about'] !== '' ? ['about' => $skin['about']] : []);
    }
    // A matching skin comes out with its whole set: every skin of the set out, exactly as many as it is for
    $sets = psrpt_looks_sets_list($dir);
    foreach (psrpt_looks_set_members($list) as $set => $members) {
        if (count($members) !== ($sets[$set]['of'] ?? 0) || array_diff($members, array_keys($out))) {
            foreach ($members as $id) {
                unset($out[$id]);
            }
        }
    }
    return $out;
}

/**
 * The memberships sold as things of their own, for oneself or as a gift (memberships.json, psrpt_looks_member_gift()):
 * {"memberships":[{"tier":"supporter"|"streamer"|"venue","kofi":"<the code of ko-fi.com/s/<code>>",
 * "lengths":[{"months":1,"price":"4 \u20ac"}, ...]}]}. The months are the item's variations there; one without an item
 * or without a length is not offered. The website's shop has the days of each (PSRPT_KOFI_MEMBER_ITEMS).
 */
function psrpt_looks_memberships_list(string $dir): array
{
    $data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'memberships.json'), true);
    $out = [];
    foreach (is_array($data) && is_array($data['memberships'] ?? null) ? $data['memberships'] : [] as $one) {
        $tier = is_array($one) ? ($one['tier'] ?? null) : null;
        $kofi = is_array($one) && is_string($one['kofi'] ?? null) && preg_match('/^[0-9a-z]{1,40}$/i', $one['kofi']) ? $one['kofi'] : '';
        if (!in_array($tier, ['supporter', 'streamer', 'venue'], true) || $kofi === '' || isset($out[$tier])) {
            continue;
        }
        $lengths = [];
        foreach (is_array($one['lengths'] ?? null) ? $one['lengths'] : [] as $length) {
            $months = is_array($length) ? ($length['months'] ?? null) : null;
            $price = is_array($length) && is_string($length['price'] ?? null) ? trim($length['price']) : '';
            if (is_int($months) && $months >= 1 && $months <= 24 && $price !== '' && strlen($price) <= 16) {
                $lengths[$months] = ['months' => $months, 'price' => $price];
            }
        }
        ksort($lengths);
        if ($lengths) {
            $out[$tier] = ['tier' => $tier, 'kofi' => $kofi, 'lengths' => array_values($lengths)];
        }
    }
    return array_values($out);
}

/**
 * The released emote packs (emotes.json), by id: {"id","name","kofi","version"} and "size" once the pack's
 * signed file (<id>.psrptemote) is there. A pack with a "from" day comes on that day, like a look; "free"
 * is everybody's, in the apps, and never one of them.
 *
 * @return array<string, array{id: string, name: string, kofi: string, version: int, size?: int}>
 */
function psrpt_looks_emotes_list(string $dir): array
{
    $data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'emotes.json'), true);
    $today = gmdate('Y-m-d');
    $out = [];
    foreach (is_array($data) && is_array($data['emotes'] ?? null) ? $data['emotes'] : [] as $pack) {
        $id = is_array($pack) ? psrpt_looks_worn_id($pack['id'] ?? null, 'emotes.json') : null;
        if ($id === null || $id === 'free') {
            continue;
        }
        $from = is_string($pack['from'] ?? null) && preg_match('/^\d{4}-\d{2}-\d{2}$/', $pack['from']) ? $pack['from'] : '';
        if ($from > $today) {
            continue;
        }
        $kofi = is_string($pack['kofi'] ?? null) && preg_match('/^[0-9a-z]{1,40}$/i', $pack['kofi']) ? $pack['kofi'] : '';
        $name = is_string($pack['name'] ?? null) ? substr(trim($pack['name']), 0, 60) : $id;
        $version = is_int($pack['version'] ?? null) && $pack['version'] >= 1 ? $pack['version'] : 1;
        // basename(): an id never names another folder
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptemote';
        // A look's own pack names its look (its whole set is given as one gift); an earned one is never sold
        $look = psrpt_looks_id($pack['look'] ?? null);
        $out[$id] = ['id' => $id, 'name' => $name !== '' ? $name : $id, 'kofi' => $kofi, 'version' => $version]
            + ($look !== null ? ['look' => $look] : []) + (($pack['earned'] ?? false) === true ? ['earned' => true] : [])
            + (is_file($file) ? ['size' => (int) filesize($file)] : []);
    }
    return $out;
}

/**
 * The released entrances (entrances.json, docs/entrances.md), by id: {"id","name","kofi","version"}, "look" for
 * a look's own, "earned" for one never sold (Kindred), and "size" once its signed file (<id>.psrptentrance) is
 * there. One with a "from" day comes on that day; a look's own never before its look. "hello" (Pop in) is
 * everybody's, in the apps, and never one of them.
 *
 * @param array<string, mixed> $released_looks psrpt_looks_released()
 * @return array<string, array{id: string, name: string, kofi: string, version: int, look?: string, earned?: bool, size?: int}>
 */
function psrpt_looks_entrances_list(string $dir, array $released_looks): array
{
    $data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'entrances.json'), true);
    $today = gmdate('Y-m-d');
    $out = [];
    foreach (is_array($data) && is_array($data['entrances'] ?? null) ? $data['entrances'] : [] as $entrance) {
        $id = is_array($entrance) ? psrpt_looks_worn_id($entrance['id'] ?? null, 'entrances.json') : null;
        if ($id === null || $id === 'hello') {
            continue;
        }
        $from = is_string($entrance['from'] ?? null) && preg_match('/^\d{4}-\d{2}-\d{2}$/', $entrance['from']) ? $entrance['from'] : '';
        $look = isset($entrance['look']) ? psrpt_looks_id($entrance['look']) : '';
        if ($from > $today || $look === null || ($look !== '' && !isset($released_looks[$look]) && ($entrance['earned'] ?? false) !== true)) {
            continue;
        }
        $kofi = is_string($entrance['kofi'] ?? null) && preg_match('/^[0-9a-z]{1,40}$/i', $entrance['kofi']) ? $entrance['kofi'] : '';
        $name = is_string($entrance['name'] ?? null) ? substr(trim($entrance['name']), 0, 40) : '';
        $version = is_int($entrance['version'] ?? null) && $entrance['version'] >= 1 ? $entrance['version'] : 1;
        // basename(): an id never names another folder
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptentrance';
        $out[$id] = ['id' => $id, 'name' => $name !== '' ? $name : $id, 'kofi' => $kofi, 'version' => $version]
            + ($look !== '' ? ['look' => $look] : []) + (($entrance['earned'] ?? false) === true ? ['earned' => true] : [])
            + (is_file($file) ? ['size' => (int) filesize($file)] : []);
    }
    return $out;
}

/** A code's emote packs (well-formed ids, never "free"). @return list<string> */
function psrpt_looks_code_emotes(array $record): array
{
    return is_array($record['emotes'] ?? null)
        ? array_values(array_unique(array_filter($record['emotes'], fn ($e) => psrpt_looks_id($e) !== null && $e !== 'free'))) : [];
}

/** A code's skins (well-formed ids) and its credits for skins still to choose. @return array{0: list<string>, 1: int} */
function psrpt_looks_code_skins(array $record): array
{
    $skins = is_array($record['skins'] ?? null) ? array_values(array_filter($record['skins'], fn ($s) => psrpt_looks_id($s) !== null)) : [];
    $credits = is_int($record['skin_credits'] ?? null) ? max(0, min(1000, $record['skin_credits'])) : 0;
    return [$skins, $credits];
}

/** A code's entrances (well-formed ids; a look's full set brings its own). @return list<string> */
function psrpt_looks_code_entrances(array $record): array
{
    return is_array($record['entrances'] ?? null)
        ? array_values(array_unique(array_filter($record['entrances'], fn ($e) => psrpt_looks_id($e) !== null))) : [];
}

/**
 * A code's levels of VacuumAdventure, TikNova's game ("all": every level, those of later too), and its credits for levels the
 * buyer still chooses. @return array{0: list<string>, 1: int}
 */
function psrpt_looks_code_levels(array $record): array
{
    $levels = is_array($record['levels'] ?? null) ? array_values(array_unique(array_filter($record['levels'], fn ($l) => psrpt_looks_id($l) !== null))) : [];
    $credits = is_int($record['level_credits'] ?? null) ? max(0, min(1000, $record['level_credits'])) : 0;
    return [$levels, $credits];
}

/** Whether a code holds levels of VacuumAdventure (or levels to choose) and nothing else: one of the game alone, redeemed in TikNova. */
function psrpt_looks_code_levels_only(array $record): bool
{
    return psrpt_looks_code_levels($record) !== [[], 0] && !is_string($record['member'] ?? null) && empty($record['skin_credits'])
        && !array_filter(['looks', 'skins', 'emotes', 'plates', 'entrances'], fn ($kind) => !empty($record[$kind]));
}

/** Where the level packs for one version of the game are ("levels/<engine>" in the looks folder), or null. */
function psrpt_looks_levels_dir(string $dir, $engine): ?string
{
    if (!is_string($engine) || !preg_match('/^[1-9][0-9]{0,3}$/', $engine)) {
        return null;
    }
    $folder = $dir . DIRECTORY_SEPARATOR . 'levels' . DIRECTORY_SEPARATOR . $engine;
    return is_dir($folder) ? $folder : null;
}

/**
 * The list of the level packs as TikNova's scripts/home_levels.py made it: {"list":"<its text>","sig":"<Ed25519 signature>"}. It is
 * handed out as it is; the app checks the signature. @return array{list: string, sig: string}|null
 */
function psrpt_looks_levels_signed(string $folder): ?array
{
    $signed = json_decode((string) @file_get_contents($folder . DIRECTORY_SEPARATOR . 'levels.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the looks folder and a number of 1 to 4 digits (psrpt_looks_levels_dir())
    return is_array($signed) && is_string($signed['list'] ?? null) && is_string($signed['sig'] ?? null) ? ['list' => $signed['list'], 'sig' => $signed['sig']] : null;
}

/** Every level there is, of any version of the game: [id => name]. @return array<string, string> */
function psrpt_looks_levels_known(string $dir): array
{
    $known = [];
    foreach (glob($dir . DIRECTORY_SEPARATOR . 'levels' . DIRECTORY_SEPARATOR . '*', GLOB_ONLYDIR) ?: [] as $folder) {
        $signed = psrpt_looks_levels_signed($folder);
        $list = $signed !== null ? json_decode($signed['list'], true) : null;
        foreach (is_array($list) && is_array($list['levels'] ?? null) ? $list['levels'] : [] as $level) {
            $id = is_array($level) ? psrpt_looks_id($level['id'] ?? null) : null;
            if ($id !== null && $id !== 'all') {
                $known[$id] = is_string($level['name'] ?? null) && trim($level['name']) !== '' ? substr(trim($level['name']), 0, 60) : $id;
            }
        }
    }
    return $known;
}

/**
 * What an item of the Ko-fi shop holds for TikNova, by its code (levels/offers.json: {"offers":[{"kofi":"<code>","levels":1},
 * {"kofi":"<code>","levels":5},{"kofi":"<code>","all":true}]}), for the shop's webhook: the last two arguments of
 * psrpt_looks_code_create(), or null for an item that is none of them.
 *
 * @return array{0: list<string>, 1: int}|null
 */
function psrpt_looks_level_offer(string $dir, string $kofi): ?array
{
    $data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'levels' . DIRECTORY_SEPARATOR . 'offers.json'), true);
    foreach (is_array($data) && is_array($data['offers'] ?? null) ? $data['offers'] : [] as $offer) {
        if (is_array($offer) && is_string($offer['kofi'] ?? null) && $offer['kofi'] !== '' && strcasecmp($offer['kofi'], $kofi) === 0) {
            return ($offer['all'] ?? false) === true ? [['all'], 0] : [[], is_int($offer['levels'] ?? null) ? max(1, min(1000, $offer['levels'])) : 1];
        }
    }
    return null;
}

/** A code's nameplates (PSRPT_LOOKS_PLATES, or a look's own of plates.json: any well-formed id). @return list<string> */
function psrpt_looks_code_plates(array $record): array
{
    return is_array($record['plates'] ?? null)
        ? array_values(array_unique(array_filter($record['plates'], fn ($p) => is_string($p) && psrpt_looks_plate_id($p) !== null))) : [];
}

/** A nameplate's id: one of the apps' own (PSRPT_LOOKS_PLATES) or of plates.json's form (a-z, 0-9 and -, at most 32); or null. */
function psrpt_looks_plate_id($value): ?string
{
    return is_string($value) && (in_array($value, PSRPT_LOOKS_PLATES, true) || preg_match('/^[a-z0-9][a-z0-9-]{0,31}$/', $value)) ? $value : null;
}

/**
 * The nameplates of plates.json that are out today: a look's own with its look ($released_looks,
 * psrpt_looks_released()), any other (the apps' own of PSRPT_LOOKS_PLATES, Kindred's) on its "from"
 * (none: out). One of the apps' own with the id of a look (Ember's, Sweetheart's: older than their looks'
 * sets) is that look's from the look's day on. Only what the apps need to draw it: a colour is #rrggbb
 * or rgba(), "style" '' or 'squares' (a ring of little squares), and "art" the version of its
 * decoration's pictures where their files are here (<id>.psrptplate, <id>.large.psrptplate: coplay/nameplateart.h; none: the ring alone).
 *
 * @return array<string, array<string, mixed>>
 */
function psrpt_looks_plates_released(string $dir, array $released_looks): array
{
    $data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'plates.json'), true);
    $today = gmdate('Y-m-d');
    $colour = fn ($c) => is_string($c) && (preg_match('/^#[0-9a-f]{6}$/i', $c) || preg_match('/^rgba\(\s*\d{1,3}\s*,\s*\d{1,3}\s*,\s*\d{1,3}\s*,\s*(0|1|0?\.\d+)\s*\)$/', $c));
    $colours = fn ($list, $most) => is_array($list) ? array_slice(array_values(array_filter($list, $colour)), 0, $most) : [];
    $plates = array_filter(is_array($data) && is_array($data['plates'] ?? null) ? $data['plates'] : [], 'is_array');
    $named = array_column($plates, 'look');
    $out = [];
    foreach ($plates as $p) {
        $id = psrpt_looks_plate_id($p['id'] ?? null);
        $id = $id !== null && !in_array($id, PSRPT_LOOKS_PLATES, true) ? psrpt_looks_worn_id($id, 'plates.json') : $id;
        $look = isset($p['look']) ? psrpt_looks_id($p['look']) : '';
        $from = is_string($p['from'] ?? null) && preg_match('/^\d{4}-\d{2}-\d{2}$/', $p['from']) ? $p['from'] : '';
        if ($id === null || $look === null || ($look !== '' ? !isset($released_looks[$look]) : $from > $today)) {
            continue;
        }
        // The same nameplate psrpt_looks_look_pieces() gives with the look's full set: without its look the apps'
        // shop leaves it out. Before the look's day it is listed as ever, for whoever wears it
        if ($look === '' && $id !== 'kindred' && in_array($id, PSRPT_LOOKS_PLATES, true) && isset($released_looks[$id])
            && !in_array($id, $named, true)) {
            $look = $id;
        }
        $ring = $colours($p['ring'] ?? null, 8);
        $text = $colours($p['text'] ?? null, 3);
        if (count($ring) < 2 || count($text) < 2 || !$colour($p['glow'] ?? null)) {
            continue;
        }
        $name = is_string($p['name'] ?? null) ? trim($p['name']) : $id;
        $art = is_int($p['art'] ?? null) && $p['art'] > 0 && is_file($dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptplate') ? $p['art'] : 0;
        $out[$id] = ['id' => $id, 'name' => substr($name !== '' ? $name : $id, 0, 40),
            'style' => ($p['style'] ?? '') === 'squares' ? 'squares' : '',
            'ring' => $ring, 'glow' => $p['glow'], 'text' => $text, 'accent' => $colours($p['accent'] ?? null, 6)]
            + ($art > 0 ? ['art' => $art] : [])
            + ($look !== '' ? ['look' => $look] : [])
            + (($p['earned'] ?? false) === true ? ['earned' => true] : []);
    }
    return $out;
}

/** Puts "Require all denied" into a folder, should it end up under the web root after all. */
function psrpt_looks_deny(string $dir): void
{
    $deny = $dir . DIRECTORY_SEPARATOR . '.htaccess';
    if (!is_file($deny) && is_writable($dir)) {
        @file_put_contents($deny, "Require all denied\n");
    }
}

/** The codes folder: PSRPT_LOOKS_CODES_DIR, or "codes" in the looks folder. */
function psrpt_looks_codes_dir(string $dir): string
{
    $codes = psrpt_looks_setting('PSRPT_LOOKS_CODES_DIR', PSRPT_LOOKS_CODES_DIR);
    return $codes !== '' ? $codes : $dir . DIRECTORY_SEPARATOR . 'codes';
}

/**
 * A code as somebody typed it (any case, with or without dashes and spaces) in its one form
 * XXXX-XXXX-XXXX-XXXX, or null. Its 32 letters leave out 0, 1, I and O, which are easily mixed up.
 */
function psrpt_looks_code($text): ?string
{
    if (!is_string($text) || strlen($text) > 64) {
        return null;
    }
    $plain = strtoupper((string) preg_replace('/[\s-]+/', '', $text));
    return preg_match('/^[2-9A-HJ-NP-Z]{16}$/', $plain) ? implode('-', str_split($plain, 4)) : null;
}

/** Where a code is kept: under a hash of it, never the code itself. */
function psrpt_looks_code_file(string $codes, string $code): string
{
    return $codes . DIRECTORY_SEPARATOR . hash('sha256', $code) . '.json';
}

/** What a pack fetched with a code names: "o-" and 16 hex digits of a hash of its order's hash. */
function psrpt_looks_stamp(string $order_hash): string
{
    return 'o-' . substr(hash('sha256', $order_hash), 0, 16);
}

/**
 * A new code for these looks, bought with this order (a Ko-fi transaction id, kept only as its
 * hash), and for a membership ($member: its name, psrpt_looks_member_pay()) when given: 16 of the
 * 32 letters, 80 bits from the system's random source. $mail is the mail mark of the order's e-mail
 * address (psrpt_looks_mail_mark(), 64 hex digits; the shop's webhook makes it): with it the buyer
 * can get a new code and move it to a new computer by themselves. $emotes: emote packs it holds
 * (emotes.json's ids). $levels, $level_credits: levels of VacuumAdventure and levels to choose
 * (psrpt_looks_level_offer()). $from: "kofi" for one the shop's webhook made, "hand" for one an operator made, for
 * the operator's numbers. $batch: ["id" => 32 hex digits, "no" => its number, "redeem_by" => "YYYY-MM-DD" or ""] for
 * one of many made at once. Gives the code, or null when it could not be stored.
 */
function psrpt_looks_code_create(string $codes, array $looks, string $order, string $member = '', string $mail = '', array $skins = [], int $skin_credits = 0,
    array $emotes = [], array $plates = [], array $entrances = [], array $levels = [], int $level_credits = 0, string $from = '', array $batch = []): ?string
{
    $emotes = psrpt_looks_code_emotes(['emotes' => $emotes]);
    // A look's full set on Ko-fi (promo/looks/RULES.md "Full set") brings its nameplate and its entrance too
    $plates = array_values(array_unique(array_filter($plates, fn ($p) => psrpt_looks_plate_id($p) !== null)));
    $entrances = array_values(array_unique(array_filter($entrances, fn ($e) => psrpt_looks_id($e) !== null)));
    return psrpt_looks_code_store($codes, ['v' => 1, 'looks' => array_values($looks), 'order' => hash('sha256', $order), 'created' => time(), 'owners' => []]
        + ($skins ? ['skins' => array_values(array_filter($skins, fn ($s) => psrpt_looks_id($s) !== null))] : [])
        + ($skin_credits > 0 ? ['skin_credits' => min(1000, $skin_credits)] : [])
        + ($emotes ? ['emotes' => $emotes] : [])
        + ($plates ? ['plates' => $plates] : [])
        + ($entrances ? ['entrances' => $entrances] : [])
        + ($levels ? ['levels' => psrpt_looks_code_levels(['levels' => $levels])[0]] : [])
        + ($level_credits > 0 ? ['level_credits' => min(1000, $level_credits)] : [])
        + (in_array($from, ['kofi', 'hand'], true) ? ['from' => $from] : [])
        + (preg_match('/^[0-9a-f]{64}$/', $member) ? ['member' => $member] : [])
        + (preg_match('/^[0-9a-f]{64}$/', $mail) ? ['mail' => $mail] : [])
        + psrpt_looks_code_batch($batch + ['batch' => $batch['id'] ?? null]));
}

/**
 * What says that a code is one of a batch: its id and its number, the last day it can be redeemed for the first time
 * and when it first was. Empty for every other code.
 *
 * @return array{batch?: string, no?: int, redeem_by?: string, redeemed?: int}
 */
function psrpt_looks_code_batch(array $record): array
{
    if (!is_string($record['batch'] ?? null) || !preg_match('/^[0-9a-f]{32}$/', $record['batch'])) {
        return [];
    }
    return ['batch' => $record['batch'], 'no' => max(1, (int) ($record['no'] ?? 1))]
        + (is_string($record['redeem_by'] ?? null) && preg_match('/^\d{4}-\d{2}-\d{2}$/', $record['redeem_by']) ? ['redeem_by' => $record['redeem_by']] : [])
        + (is_int($record['redeemed'] ?? null) && $record['redeemed'] > 0 ? ['redeemed' => $record['redeemed']] : []);
}

/**
 * The refusal for a code of a batch that nobody redeemed by its last day, or null. The day ends when it is over
 * everywhere, 12 hours after it is in UTC; whoever redeemed it in time adds computers later as with any code.
 */
function psrpt_looks_code_late(array $record, int $now): ?array
{
    $batch = psrpt_looks_code_batch($record);
    $day = $batch['redeem_by'] ?? '';
    if ($day === '' || isset($batch['redeemed']) || !empty($record['owners']) || $now < (int) strtotime($day . ' 00:00:00 UTC') + 36 * 3600) {
        return null;
    }
    return ['ok' => false, 'code' => 'late', 'error' => "this code could be redeemed until $day and that day is over; ask whoever gave it to you for a new one"];
}

/**
 * A look's own pieces of its full set (promo/looks/RULES.md "Full set"), for a set sold as a look's Ko-fi item:
 * its nameplate (the one of plates.json with that "look", else the built-in nameplate of the look's id, as
 * Ember's and Sweetheart's), its emote pack (emotes.json's with that "look") and its entrance (entrances.json's,
 * {"entrances":[{"id","look",...}]}). '' for a piece it has none of (yet); an earned one is never a look's to sell.
 *
 * @return array{plate: string, emotes: string, entrance: string}
 */
function psrpt_looks_look_pieces(string $dir, string $look): array
{
    $of = function (string $file, string $key) use ($dir, $look): string {
        $data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . $file), true);
        foreach (is_array($data) && is_array($data[$key] ?? null) ? $data[$key] : [] as $entry) {
            if (is_array($entry) && ($entry['look'] ?? null) === $look && ($entry['earned'] ?? false) !== true) {
                $id = $key === 'plates' ? psrpt_looks_plate_id($entry['id'] ?? null) : psrpt_looks_id($entry['id'] ?? null);
                if ($id !== null && $id !== 'free') {
                    return $id;
                }
            }
        }
        return '';
    };
    $plate = $of('plates.json', 'plates');
    if ($plate === '' && $look !== 'kindred' && in_array($look, PSRPT_LOOKS_PLATES, true)) {
        $plate = $look;
    }
    return ['plate' => $plate, 'emotes' => $of('emotes.json', 'emotes'), 'entrance' => $of('entrances.json', 'entrances')];
}

/**
 * A code for a set of things of every kind (looks, skins, plates, emotes, entrances: lists of ids),
 * for $order (the Kindred set of Bring your friends, a nameplate issued by hand); $owners the
 * installations it is theirs for already. Gives the code, or null when it could not be stored.
 */
function psrpt_looks_code_create_set(string $codes, string $order, array $set, array $owners = []): ?string
{
    $data = ['v' => 1, 'looks' => [], 'order' => hash('sha256', $order), 'created' => time(), 'owners' => array_values($owners)];
    foreach (['looks', 'skins', 'plates', 'emotes', 'entrances'] as $kind) {
        $ids = array_values(array_unique(array_filter(is_array($set[$kind] ?? null) ? $set[$kind] : [], fn ($i) => psrpt_looks_id($i) !== null)));
        if ($ids) {
            $data[$kind] = $ids;
        }
    }
    return psrpt_looks_code_store($codes, $data);
}

/**
 * The codes of a set of matching skins bought with this order: one for each friend the set is for
 * (its "of": two or four), each holding every skin of the set (out or not yet: a skin says nothing of
 * itself before its day), each its own code with its own six installations, all with the order's
 * mail mark. The shop's webhook mails them together: one for the buyer, the others to give. Gives the
 * codes, or null when the set is not in skins.json or a code could not be stored (then none is kept).
 *
 * @return list<string>|null
 */
function psrpt_looks_set_codes_create(string $codes, string $dir, string $set, string $order, string $mail = ''): ?array
{
    $sets = psrpt_looks_sets_list($dir);
    $members = psrpt_looks_set_members(psrpt_looks_skins_list($dir))[$set] ?? [];
    if (!isset($sets[$set]) || count($members) !== $sets[$set]['of']) {
        return null;
    }
    $made = [];
    for ($i = 0; $i < $sets[$set]['of']; $i++) {
        $code = psrpt_looks_code_store($codes, ['v' => 1, 'looks' => [], 'skins' => $members, 'set' => $set, 'order' => hash('sha256', $order),
            'created' => time(), 'owners' => []] + (preg_match('/^[0-9a-f]{64}$/', $mail) ? ['mail' => $mail] : []));
        if ($code === null) {
            foreach ($made as $old) {
                @unlink(psrpt_looks_code_file($codes, $old));
            }
            return null;
        }
        $made[] = $code;
    }
    return $made;
}

/** The set of matching skins a code is one of the codes of, or "". */
function psrpt_looks_code_set(array $record): string
{
    $set = isset($record['set']) ? psrpt_looks_id($record['set']) : null;
    return $set !== null ? $set : '';
}

/** Stores a code's record under a new code it makes for it; gives the code, or null when it could not be stored. */
function psrpt_looks_code_store(string $codes, array $data): ?string
{
    if (!is_dir($codes) && !@mkdir($codes, 0700, true) && !is_dir($codes)) {
        return null;
    }
    psrpt_looks_deny($codes);
    $record = (string) json_encode($data, JSON_UNESCAPED_SLASHES);
    $letters = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ';
    for ($try = 0; $try < 3; $try++) {
        $code = '';
        for ($i = 0; $i < 16; $i++) {
            $code .= ($i > 0 && $i % 4 === 0 ? '-' : '') . $letters[random_int(0, 31)];
        }
        // 'x': never over a code that exists
        $handle = @fopen(psrpt_looks_code_file($codes, $code), 'x');
        if ($handle === false) {
            continue;
        }
        $written = fwrite($handle, $record) === strlen($record) && fflush($handle);
        fclose($handle);
        if ($written) {
            return $code;
        }
        @unlink(psrpt_looks_code_file($codes, $code));
        return null;
    }
    return null;
}

/** An owner token (32 random bytes in base64url, made once by an installation of the app) as its hash, or null. */
function psrpt_looks_owner($text): ?string
{
    $raw = is_string($text) && strlen($text) === 43 ? psrpt_looks_b64($text) : null;
    return $raw !== null && strlen($raw) === 32 ? hash('sha256', (string) $text) : null;
}

/** Whether the file is there this moment, not as PHP remembers it. */
function psrpt_looks_there(string $file): bool
{
    clearstatcache(true, $file);
    return is_file($file);
}

/**
 * The JSON object in a file opened for reading and writing, locked until psrpt_looks_unlock().
 * Null and nothing kept open when the file is not there (unless $create) or cannot be locked.
 *
 * @return array{0: resource, 1: array<string, mixed>}|null
 */
function psrpt_looks_lock(string $file, bool $create): ?array
{
    $handle = @fopen($file, $create ? 'c+' : 'r+');
    if ($handle === false) {
        return null;
    }
    // Withdrawn (moved away) while this request waited for the lock: it is not there any more
    if (!flock($handle, LOCK_EX) || (!$create && !psrpt_looks_there($file))) {
        fclose($handle);
        return null;
    }
    $data = json_decode((string) stream_get_contents($handle), true);
    return [$handle, is_array($data) ? $data : []];
}

/** Writes $data into a file psrpt_looks_lock() opened, when given, and closes it. */
function psrpt_looks_unlock($handle, ?array $data = null): bool
{
    $ok = true;
    if ($data !== null) {
        $text = (string) json_encode($data, JSON_UNESCAPED_SLASHES);
        $ok = ftruncate($handle, 0) && rewind($handle) && fwrite($handle, $text) === strlen($text) && fflush($handle);
    }
    flock($handle, LOCK_UN);
    fclose($handle);
    return $ok;
}

/** Puts $text in place of a file at once: a new file moved over it, so that whoever reads it never sees half of it. */
function psrpt_looks_replace(string $file, string $text): bool
{
    $tmp = $file . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($tmp, $text) !== strlen($text) || !@rename($tmp, $file)) {
        @unlink($tmp);
        return false;
    }
    return true;
}

/**
 * Whom a pack of this look is for when an installation asks for it with its owner token: the
 * stamp of the first code it redeemed that covers the look and is not withdrawn, or null. With
 * $now, the code notes that it saw the installation (psrpt_looks_seen_touch()).
 */
function psrpt_looks_covered(string $codes, string $owner, string $id, int $now = 0): ?string
{
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true);
        if (is_array($record) && is_array($record['looks'] ?? null) && is_array($record['owners'] ?? null)
            && is_string($record['order'] ?? null) && in_array($id, $record['looks'], true) && in_array($owner, $record['owners'], true)) {
            if ($now > 0) {
                psrpt_looks_seen_touch($codes, $code_hash, $record, $owner, $now);
            }
            return psrpt_looks_stamp($record['order']);
        }
    }
    return null;
}

/** The hashes of the codes an installation redeemed (owners/<its hash>.json). @return list<string> */
function psrpt_looks_index(string $codes, string $owner): array
{
    $index = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . 'owners' . DIRECTORY_SEPARATOR . $owner . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    $list = [];
    foreach (is_array($index) && is_array($index['codes'] ?? null) ? $index['codes'] : [] as $code_hash) {
        if (is_string($code_hash) && preg_match('/^[0-9a-f]{64}$/', $code_hash)) {
            $list[] = $code_hash;
        }
    }
    return $list;
}

/**
 * Changes an installation's list of its codes: $add in the place of $remove (or at its end), or
 * $remove taken out ($add ""). Gives whether it was stored.
 */
function psrpt_looks_index_change(string $codes, string $owner, string $add, string $remove = ''): bool
{
    $dir = $codes . DIRECTORY_SEPARATOR . 'owners';
    $locked = (is_dir($dir) || @mkdir($dir, 0700, true) || is_dir($dir)) ? psrpt_looks_lock($dir . DIRECTORY_SEPARATOR . $owner . '.json', true) : null;
    if ($locked === null) {
        return false;
    }
    [$handle, $index] = $locked;
    $list = is_array($index['codes'] ?? null) ? array_values(array_filter($index['codes'], 'is_string')) : [];
    $before = $list;
    $at = $remove !== '' ? array_search($remove, $list, true) : false;
    if ($at !== false) {
        array_splice($list, (int) $at, 1, $add !== '' && !in_array($add, $list, true) ? [$add] : []);
    } elseif ($add !== '' && !in_array($add, $list, true)) {
        $list[] = $add;
    }
    return psrpt_looks_unlock($handle, $list === $before ? null : ['codes' => $list]);
}

/** A code that works: not replaced by a new one, and with looks, skins, emote packs, levels or a membership. */
function psrpt_looks_live(array $record): bool
{
    return !isset($record['replaced']) && ((is_array($record['looks'] ?? null) && $record['looks']) || is_string($record['member'] ?? null)
        || (is_array($record['skins'] ?? null) && $record['skins']) || (is_int($record['skin_credits'] ?? null) && $record['skin_credits'] > 0)
        || psrpt_looks_code_emotes($record) || psrpt_looks_code_plates($record) || psrpt_looks_code_entrances($record)
        || psrpt_looks_code_levels($record) !== [[], 0]);
}

/** When a code last saw each of its installations: [owner hash => Unix time]. @return array<string, int> */
function psrpt_looks_seen_of(array $record): array
{
    $seen = [];
    foreach (is_array($record['seen'] ?? null) ? $record['seen'] : [] as $owner => $time) {
        if (is_string($owner) && preg_match('/^[0-9a-f]{64}$/', $owner) && is_int($time)) {
            $seen[$owner] = $time;
        }
    }
    return $seen;
}

/** Whether the code's note of when it last saw the installation is a day old or older (or missing). */
function psrpt_looks_seen_stale(array $record, string $owner, int $now): bool
{
    return (psrpt_looks_seen_of($record)[$owner] ?? 0) <= $now - 86400;
}

/**
 * Notes in a code that it saw one of its installations now, at most once a day: $record is the code
 * as just read, so that a fresh note costs no write.
 */
function psrpt_looks_seen_touch(string $codes, string $code_hash, array $record, string $owner, int $now): void
{
    if (!psrpt_looks_seen_stale($record, $owner, $now)) {
        return;
    }
    $locked = psrpt_looks_lock($codes . DIRECTORY_SEPARATOR . $code_hash . '.json', false);
    if ($locked === null) {
        return;
    }
    [$handle, $record] = $locked;
    if (!psrpt_looks_live($record) || !in_array($owner, (array) ($record['owners'] ?? []), true) || !psrpt_looks_seen_stale($record, $owner, $now)) {
        psrpt_looks_unlock($handle);
        return;
    }
    $record['seen'] = [$owner => $now] + psrpt_looks_seen_of($record);
    psrpt_looks_unlock($handle, $record);
}

/** Of a code's installations, the one it saw longest ago: one never seen first, then the first one bound. */
function psrpt_looks_oldest(array $owners, array $seen): string
{
    $oldest = '';
    foreach ($owners as $owner) {
        if ($oldest === '' || ($seen[$owner] ?? 0) < ($seen[$oldest] ?? 0)) {
            $oldest = $owner;
        }
    }
    return $oldest;
}

/** How many installations a code takes: PSRPT_LOOKS_OWNERS_PER_CODE, or one for each place of a larger membership. */
function psrpt_looks_most(string $codes, string $member): int
{
    return max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_OWNERS_PER_CODE', (string) PSRPT_LOOKS_OWNERS_PER_CODE),
        $member !== '' ? (int) (psrpt_looks_member_read($codes, $member)['want'] ?? 0) : 0);
}

// ------------------------------------------------------------------ the buyer's e-mail address

/**
 * The mail mark of an e-mail address: a keyed hash of it, never the address. The very formula of the
 * shop's webhook (psrpt_kofi_fingerprint($key, 'email', $address) on gamernova.net), so that the marks
 * it puts on the codes and the ones made here from a typed address are the same.
 */
function psrpt_looks_mail_mark(string $key, string $address): string
{
    $address = trim($address);
    return hash_hmac('sha256', 'psrpt-kofi-email:' . (function_exists('mb_strtolower') ? mb_strtolower($address) : strtolower($address)), $key);
}

/** An e-mail address as typed (trimmed), or null: no spaces or control characters, one @, a dot in the domain, at most 254 characters. */
function psrpt_looks_address($text): ?string
{
    if (!is_string($text)) {
        return null;
    }
    $address = trim($text);
    return strlen($address) <= 254 && preg_match('/^[^\s@\x00-\x1f\x7f]+@[^\s@\x00-\x1f\x7f.][^\s@\x00-\x1f\x7f]*\.[^\s@\x00-\x1f\x7f]+$/u', $address) === 1
        ? $address : null;
}

/**
 * The key of the mail marks and the mailer, from the settings (the mailer only from psrpt_looks.config.php,
 * as PSRPT_LOOKS_MAILER: a function (string $to, string $subject, string $text[, string $html[, string $as]]): bool).
 * Null without either: then the file offers no lost and no move.
 *
 * @return array{0: string, 1: callable}|null
 */
function psrpt_looks_mail_setup(): ?array
{
    $key = psrpt_looks_setting('PSRPT_LOOKS_MAIL_KEY', PSRPT_LOOKS_MAIL_KEY);
    $mailer = psrpt_looks_config()['PSRPT_LOOKS_MAILER'] ?? null;
    return $key !== '' && is_callable($mailer) ? [$key, $mailer] : null;
}

/**
 * For lost, move and move_confirm: the mail marks' key and the mailer, or the answer 501 when this
 * server has not both (the e-mail address of the order is what proves a purchase there).
 *
 * @return array{0: string, 1: callable}
 */
function psrpt_looks_mail_ready(): array
{
    $mail = psrpt_looks_mail_setup();
    if ($mail === null) {
        psrpt_looks_answer(501, ['ok' => false, 'code' => 'unavailable', 'error' => 'this server does not offer that']);
    }
    return $mail;
}

/**
 * Sends an e-mail with the configured mailer: the plain text always, and the same e-mail as HTML ($html)
 * to a mailer that takes a fourth parameter for it (one with three sends the text alone, as before). $as, the
 * sender's name, goes to one with a fifth: "VacuumAdventure" for the e-mails of the game's own.
 * False when the mailer said so, or failed.
 */
function psrpt_looks_send(callable $mailer, string $to, string $subject, string $text, string $html = '', string $as = 'ControlTogether'): bool
{
    try {
        $takes = (new ReflectionFunction(Closure::fromCallable($mailer)))->getNumberOfParameters();
        return $mailer(...array_slice([$to, $subject, $text, $html, $as], 0, $html !== '' ? max(3, min(5, $takes)) : 3)) === true;
    } catch (Throwable $e) {
        return false;
    }
}

// ------------------------------------------------------------------ e-mails in the project's own layout
//
// The layout of the shop's e-mails with a code (on gamernova.net, api/psrpt_kofi.php): a dark card, a glowing
// header with the app's icon and name, the number or code large in a box of its own, a quiet footer. The
// app's colours (Theme.qml and the website's base.css): space #06050f, ground #0c0a1d, card #15122b, purple
// #8c52ff, violet #a77bff, pink #f0469b, text #f3f1ff, soft #b9b4d6, dim #8f8aad, heading-soft #a9b0ff.
// Inline styles and tables only, as mail clients need them; no gradient text (Gmail drops it). Every e-mail
// goes as plain text too, for the mail programs that show no HTML.

/** The project's website: the icon in the header, the app to download, the footer's link. */
const PSRPT_LOOKS_MAIL_SITE = 'https://controltogether.com';

/** Text for an e-mail's HTML. */
function psrpt_looks_mail_e(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
}

/** A paragraph of the body ($html: HTML). */
function psrpt_looks_mail_p(string $html): string
{
    return "<p style='margin: 0 0 16px 0; color: #e7e4fa; font-size: 16px; line-height: 1.7;'>$html</p>";
}

/** A menu or button of the app, in bold (text). */
function psrpt_looks_mail_b(string $text): string
{
    return "<b style='color: #ffffff;'>" . psrpt_looks_mail_e($text) . '</b>';
}

/** A number or code, large in its own box: $label over it, $under below it (all text). */
function psrpt_looks_mail_box(string $label, string $big, string $under, bool $number = false): string
{
    return "<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' style='margin: 6px 0 28px 0;'><tr><td align='center' style='padding: 26px 16px 22px 16px; background-color: #15122b; border: 1px solid #8c52ff; border-radius: 18px;'>"
        . "<div style='font-size: 12px; letter-spacing: 2px; text-transform: uppercase; color: #a9b0ff; font-weight: 800;'>" . psrpt_looks_mail_e($label) . '</div>'
        . '<div' . ($number ? '' : " class='ctm-code'") . " style='margin-top: 10px; white-space: nowrap; font-family: SFMono-Regular, Menlo, Consolas, \"Courier New\", monospace; font-size: " . ($number ? '44px' : '30px')
        . '; font-weight: 800; letter-spacing: ' . ($number ? '10px' : '3px') . "; color: #ffffff;'>" . psrpt_looks_mail_e($big) . '</div>'
        . ($under !== '' ? "<div style='margin-top: 10px; font-size: 14px; line-height: 1.5; color: #b9b4d6;'>" . psrpt_looks_mail_e($under) . '</div>' : '')
        . '</td></tr></table>';
}

/**
 * Numbered steps.
 *
 * @param list<string> $steps each HTML
 */
function psrpt_looks_mail_steps(array $steps): string
{
    $rows = '';
    foreach (array_values($steps) as $i => $html) {
        $rows .= "<tr><td valign='top' style='width: 42px; padding: 0 0 14px 0;'>"
            . "<div style='width: 28px; height: 28px; line-height: 28px; border-radius: 14px; background-color: #8c52ff; background-image: linear-gradient(135deg, #8c52ff, #f0469b); color: #ffffff; font-size: 14px; font-weight: 800; text-align: center;'>" . ($i + 1) . '</div></td>'
            . "<td style='padding: 3px 0 14px 0; color: #e7e4fa; font-size: 16px; line-height: 1.6;'>$html</td></tr>";
    }
    return "<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' style='margin: 0 0 14px 0;'>$rows</table>";
}

/** The one big button. */
function psrpt_looks_mail_button(string $url, string $label): string
{
    return "<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' style='margin: 4px 0 30px 0;'><tr><td align='center'>"
        . "<a href='" . psrpt_looks_mail_e($url) . "' target='_blank' style='background-color: #8c52ff; background-image: linear-gradient(to right, #8c52ff, #f0469b); color: #ffffff; text-decoration: none; padding: 17px 40px; border-radius: 30px; font-weight: 800; font-size: 16px; display: inline-block; box-shadow: 0 10px 26px rgba(140, 82, 255, 0.45); text-transform: uppercase; letter-spacing: 1px;'>" . psrpt_looks_mail_e($label) . '</a>'
        . '</td></tr></table>';
}

/** A quiet box with a title and a line (text): what to do when it was not you. */
function psrpt_looks_mail_quiet(string $title, string $text): string
{
    return "<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' style='margin: 0 0 26px 0;'><tr><td style='padding: 18px 22px; background-color: #110e24; border: 1px solid #2a2250; border-radius: 18px;'>"
        . "<div style='margin: 0 0 6px 0; color: #ffffff; font-size: 15px; font-weight: 800;'>" . psrpt_looks_mail_e($title) . '</div>'
        . "<div style='color: #cfcae8; font-size: 15px; line-height: 1.6;'>" . psrpt_looks_mail_e($text) . '</div>'
        . '</td></tr></table>';
}

/**
 * The whole e-mail. $kicker: a short label over the title, $title: the heading, $preview: the line mail
 * programs show next to the subject, $why: the footer's line (all text); $body: HTML from the parts above.
 */
function psrpt_looks_mail_html(string $kicker, string $title, string $preview, string $body, string $why): string
{
    $site = PSRPT_LOOKS_MAIL_SITE;
    $year = gmdate('Y');
    return "<!DOCTYPE html>
<html lang='en'>
<head>
<meta charset='utf-8'>
<meta name='viewport' content='width=device-width, initial-scale=1.0'>
<meta name='x-apple-disable-message-reformatting'>
<meta name='color-scheme' content='dark'>
<meta name='supported-color-schemes' content='dark'>
<style>
  @media only screen and (max-width: 520px) {
    .ctm-head { padding: 36px 18px 30px 18px !important; }
    .ctm-body { padding: 30px 18px 4px 18px !important; }
    .ctm-code { font-size: 21px !important; letter-spacing: 1px !important; }
  }
</style>
<title>" . psrpt_looks_mail_e($title) . "</title>
</head>
<body style='margin: 0; padding: 0; background-color: #06050f; font-family: -apple-system, BlinkMacSystemFont, \"Segoe UI\", Roboto, Helvetica, Arial, sans-serif;'>
<div style='display: none; max-height: 0; overflow: hidden; mso-hide: all; font-size: 1px; line-height: 1px; color: #06050f; opacity: 0;'>" . psrpt_looks_mail_e($preview) . "</div>
<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' bgcolor='#06050f' style='table-layout: fixed; background-color: #06050f;'><tr><td align='center' style='padding: 44px 10px;'>
<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' style='max-width: 640px; background-color: #0c0a1d; border: 1px solid #3a2a7a; border-radius: 24px; overflow: hidden; box-shadow: 0 20px 50px rgba(140, 82, 255, 0.35); text-align: left;'>
<tr><td style='height: 4px; line-height: 4px; font-size: 0; background-color: #8c52ff; background-image: linear-gradient(to right, #8c52ff, #f0469b);'>&nbsp;</td></tr>
<tr><td align='center' class='ctm-head' style='padding: 46px 30px 40px 30px; background-color: #120e2a; background-image: radial-gradient(circle at top center, #3d2187 0%, #120e2a 75%); border-bottom: 1px solid #2a2250;'>
  <img src='{$site}/img/icon-192.png' width='84' height='84' alt='ControlTogether' style='display: block; margin: 0 auto 18px auto; border: 0; border-radius: 20px;' />
  <div style='font-size: 30px; font-weight: 900; color: #f3f1ff; letter-spacing: -0.5px; line-height: 1.2;'>Control<span style='color: #f0469b;'>Together</span></div>
  <div style='margin: 22px 0 0 0;'><span style='display: inline-block; padding: 5px 14px; border-radius: 14px; background-color: #2a1d55; border: 1px solid #5b3fb0; color: #d9ccff; font-size: 12px; font-weight: 800; letter-spacing: 1.5px; text-transform: uppercase;'>" . psrpt_looks_mail_e($kicker) . "</span></div>
  <h1 style='margin: 14px 0 0 0; color: #ffffff; font-size: 26px; font-weight: 800; line-height: 1.3;'>" . psrpt_looks_mail_e($title) . "</h1>
</td></tr>
<tr><td class='ctm-body' style='padding: 38px 30px 8px 30px; word-break: break-word;'>{$body}</td></tr>
<tr><td align='center' style='padding: 28px 30px; background-color: #06050f; border-top: 1px solid #1f1a3d; font-size: 12px; color: #8f8aad; line-height: 1.8;'>
  <p style='margin: 0 0 10px 0;'><a href='{$site}' style='color: #a77bff; text-decoration: none; font-weight: bold;'>ControlTogether</a> &amp; <a href='{$site}/cryptopad/' style='color: #a9b0ff; text-decoration: none; font-weight: bold;'>CryptoPad</a> &middot; free and open source &middot; &copy; {$year}</p>
  <p style='margin: 0;'>" . psrpt_looks_mail_e($why) . "</p>
</td></tr>
</table></td></tr></table>
</body>
</html>
";
}

/** The plain text's last lines: who sends it, and where the project is. */
function psrpt_looks_mail_sign(): string
{
    return "ControlTogether\n" . PSRPT_LOOKS_MAIL_SITE . "\n";
}

/** The website of VacuumAdventure: the picture in the header of its e-mails and the footer's link. */
const PSRPT_LOOKS_GAME_SITE = 'https://vacuumadventure.com';
/** TikNova, the free app VacuumAdventure is part of: where it is downloaded. */
const PSRPT_LOOKS_GAME_APP = 'https://github.com/Crypto90/TikNova/releases/latest';
/**
 * The colours of VacuumAdventure's e-mails (its website's: night, cream, noon, sun) for the ones of ControlTogether's
 * above, so that the parts of an e-mail - paragraphs, the code's box, steps, the button - are written once for both.
 */
const PSRPT_LOOKS_GAME_COLOURS = [
    '#e7e4fa' => '#2b1a26', '#ffffff' => '#2b1a26', '#cfcae8' => '#4a3440', '#b9b4d6' => '#6b4f5c', '#a9b0ff' => '#8a4b1f', // texts
    '#a77bff' => '#9a3f1d', // links
    '#15122b' => '#ffe9cc', '#110e24' => '#fff9ef', '#2a2250' => '#f0d3a6', // boxes and their lines
    '#8c52ff' => '#ffcd5c', '#f0469b' => '#ffb648', 'rgba(140, 82, 255, 0.45)' => 'rgba(120, 66, 30, 0.28)', // the button, the steps' numbers
];

/**
 * An e-mail of VacuumAdventure in the game's own look: its picture from the website, a warm light card in a dark room,
 * a sun-yellow button. $kicker, $title, $preview and $why as psrpt_looks_mail_html() has them; $body: HTML from the
 * parts above, or the shop's (api/psrpt_kofi.php), whose colours are the same.
 */
function psrpt_looks_mail_game(string $kicker, string $title, string $preview, string $body, string $why): string
{
    $site = PSRPT_LOOKS_GAME_SITE;
    $app = PSRPT_LOOKS_GAME_APP;
    $body = strtr($body, PSRPT_LOOKS_GAME_COLOURS);
    $year = gmdate('Y');
    return "<!DOCTYPE html>
<html lang='en'>
<head>
<meta charset='utf-8'>
<meta name='viewport' content='width=device-width, initial-scale=1.0'>
<meta name='x-apple-disable-message-reformatting'>
<meta name='color-scheme' content='light'>
<meta name='supported-color-schemes' content='light'>
<style>
  @media only screen and (max-width: 520px) {
    .ctm-head { padding: 26px 18px 0 18px !important; }
    .ctm-body { padding: 24px 18px 4px 18px !important; }
    .ctm-code { font-size: 21px !important; letter-spacing: 1px !important; }
  }
</style>
<title>" . psrpt_looks_mail_e($title) . "</title>
</head>
<body style='margin: 0; padding: 0; background-color: #1c1220; font-family: -apple-system, BlinkMacSystemFont, \"Segoe UI\", Roboto, Helvetica, Arial, sans-serif;'>
<div style='display: none; max-height: 0; overflow: hidden; mso-hide: all; font-size: 1px; line-height: 1px; color: #1c1220; opacity: 0;'>" . psrpt_looks_mail_e($preview) . "</div>
<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' bgcolor='#1c1220' style='table-layout: fixed; background-color: #1c1220;'><tr><td align='center' style='padding: 32px 10px;'>
<table role='presentation' width='100%' cellpadding='0' cellspacing='0' border='0' style='max-width: 640px; background-color: #fff4e2; border-radius: 24px; overflow: hidden; text-align: left;'>
<tr><td align='center' bgcolor='#572c49' style='padding: 0; background-color: #572c49;'><a href='{$site}' target='_blank' style='text-decoration: none;'><img src='{$site}/media/share.jpg' width='640' alt='VacuumAdventure' style='display: block; width: 100%; max-width: 640px; height: auto; border: 0; font-size: 34px; line-height: 2.6; font-weight: 900; text-align: center; color: #ffcd5c;' /></a></td></tr>
<tr><td style='height: 5px; line-height: 5px; font-size: 0; background-color: #ffcd5c; background-image: linear-gradient(to right, #ffcd5c, #7fe9ff);'>&nbsp;</td></tr>
<tr><td align='center' class='ctm-head' style='padding: 34px 30px 0 30px;'>
  <div><span style='display: inline-block; padding: 5px 14px; border-radius: 14px; background-color: #2b1a26; color: #ffcd5c; font-size: 12px; font-weight: 800; letter-spacing: 1.5px; text-transform: uppercase;'>" . psrpt_looks_mail_e($kicker) . "</span></div>
  <h1 style='margin: 14px 0 0 0; color: #2b1a26; font-size: 28px; font-weight: 800; line-height: 1.25;'>" . psrpt_looks_mail_e($title) . "</h1>
</td></tr>
<tr><td class='ctm-body' style='padding: 26px 30px 8px 30px; word-break: break-word;'>{$body}</td></tr>
<tr><td align='center' style='padding: 26px 30px; background-color: #ffe9cc; font-size: 12px; color: #6b4f5c; line-height: 1.8;'>
  <p style='margin: 0 0 10px 0;'><a href='{$site}' style='color: #9a3f1d; text-decoration: none; font-weight: bold;'>VacuumAdventure</a> &middot; also part of <a href='{$app}' style='color: #9a3f1d; text-decoration: none; font-weight: bold;'>TikNova</a>, both free &middot; &copy; {$year}</p>
  <p style='margin: 0;'>" . psrpt_looks_mail_e($why) . "</p>
</td></tr>
</table></td></tr></table>
</body>
</html>
";
}

/**
 * The e-mail with new codes for a lost one, when all of them hold levels of VacuumAdventure and nothing else: the buyer
 * redeems them in TikNova and may not know ControlTogether. [subject, text, HTML], as psrpt_looks_mail_lost().
 *
 * @param array<string, string> $words each new code => what it holds
 * @return array{0: string, 1: string, 2: string}
 */
function psrpt_looks_mail_lost_game(array $words): array
{
    $one = count($words) === 1;
    $lines = '';
    $boxes = '';
    foreach ($words as $code => $what) {
        $lines .= '    ' . $code . '    ' . $what . "\n";
        $boxes .= psrpt_looks_mail_box($one ? 'Your new code' : 'A new code', (string) $code, $what !== '' ? 'for ' . $what : '');
    }
    $where = ['3D Games', 'VacuumAdventure', 'Levels'];
    $asked = 'A new code was asked for in TikNova for the levels this address bought on Ko-fi, most likely by you.';
    $replaces = $one ? 'It replaces your old code, which no longer works.' : 'They replace your old codes, which no longer work.';
    $kept = 'The computers where you redeemed ' . ($one ? 'it' : 'them') . ' before keep their levels, with updates: nothing to do there.';
    $not_you = 'If you did not ask for it, you may ignore this e-mail: only this address gets the new code, and your levels stay yours.';
    $text = "Hello,\n\n" . lcfirst($asked) . "\n\n" . ($one ? "Your new code:\n\n" : "Your new codes:\n\n") . $lines . "\n"
        . $replaces . ' ' . $kept . "\n"
        . 'On another computer, enter it in TikNova under ' . implode(' > ', $where) . ", and choose Redeem.\n\n"
        . $not_you . "\n\nVacuumAdventure\n" . PSRPT_LOOKS_GAME_SITE . "\n";
    $html = psrpt_looks_mail_game('Your levels', $one ? 'Your new code' : 'Your new codes',
        ($one ? 'Your new code is inside. ' : 'Your new codes are inside. ') . $replaces,
        psrpt_looks_mail_p(psrpt_looks_mail_e($asked)) . $boxes . psrpt_looks_mail_p(psrpt_looks_mail_e($replaces . ' ' . $kept))
        . psrpt_looks_mail_steps([
            'On another computer, open ' . psrpt_looks_mail_b('TikNova') . ' and go to ' . psrpt_looks_mail_b(implode(' → ', $where)) . '.',
            'Enter the code and choose ' . psrpt_looks_mail_b('Redeem') . '. Keep this e-mail: you need the code again on a new computer.',
        ])
        . psrpt_looks_mail_button(PSRPT_LOOKS_GAME_APP, 'Get TikNova')
        . psrpt_looks_mail_quiet('Not you?', $not_you),
        'You get this e-mail because a new code was asked for with this address, the one of an order of VacuumAdventure on Ko-fi.');
    return [$one ? 'Your new code for VacuumAdventure' : 'Your new codes for VacuumAdventure', $text, $html];
}
/**
 * The e-mail with new codes for a lost one: [subject, text, HTML]. $words: each new code => what it holds
 * (psrpt_looks_code_words()); $gifts: some of them are gifts the address keeps (docs/kofi-link.md "Gifts kept"); $levels:
 * some hold levels of VacuumAdventure, which are redeemed in TikNova (a membership holds them too, once the server has any).
 *
 * @param array<string, string> $words
 * @return array{0: string, 1: string, 2: string}
 */
function psrpt_looks_mail_lost(array $words, bool $gifts = false, bool $levels = false): array
{
    $one = count($words) === 1;
    $for = $gifts ? 'for what this address bought on Ko-fi or keeps as a gift' : 'for what this address bought on Ko-fi';
    $lines = '';
    $boxes = '';
    foreach ($words as $code => $what) {
        $lines .= '    ' . $code . '    ' . $what . "\n";
        $boxes .= psrpt_looks_mail_box($one ? 'Your new code' : 'A new code', (string) $code, $what !== '' ? 'for ' . $what : '');
    }
    $replaces = $one ? 'It replaces your old code, which no longer works.' : 'They replace your old codes, which no longer work.';
    $kept = 'The computers where you redeemed ' . ($one ? 'it' : 'them') . ' before keep what they have, with updates: nothing to do there.';
    $where_ct = ['Settings', 'Supporter', 'Bought on Ko-fi'];
    $where_cp = ['Supporter & purchases', 'Bought on Ko-fi'];
    $where_tn = ['3D Games', 'VacuumAdventure', 'Levels'];
    $asked = 'new code was asked for in ' . ($levels ? 'ControlTogether, CryptoPad or TikNova ' : 'ControlTogether or CryptoPad ') . $for . ', most likely by you.';
    $not_you = 'If you did not ask for it, you may ignore this e-mail: only this address gets the new code, and your purchases stay yours.';
    $text = "Hello,\n\n"
        . 'a ' . $asked . "\n\n"
        . ($one ? "Your new code:\n\n" : "Your new codes:\n\n") . $lines . "\n"
        . $replaces . ' ' . $kept . "\n"
        . 'On another computer, enter it in ControlTogether under ' . implode(' > ', $where_ct)
        . ', or in CryptoPad under ' . implode(' > ', $where_cp) . ($levels ? ', or for levels of VacuumAdventure in TikNova under ' . implode(' > ', $where_tn) : '') . ", and choose Redeem.\n\n"
        . $not_you . "\n\n"
        . psrpt_looks_mail_sign();
    $html = psrpt_looks_mail_html('Your purchases', $one ? 'Your new code' : 'Your new codes',
        ($one ? 'Your new code is inside. ' : 'Your new codes are inside. ') . $replaces,
        psrpt_looks_mail_p('A ' . $asked)
        . $boxes
        . psrpt_looks_mail_p(psrpt_looks_mail_e($replaces . ' ' . $kept))
        . psrpt_looks_mail_steps([
            'On another computer, open ' . psrpt_looks_mail_b('ControlTogether') . ' and go to ' . psrpt_looks_mail_b(implode(' → ', $where_ct))
                . ', or in ' . psrpt_looks_mail_b('CryptoPad') . ' to ' . psrpt_looks_mail_b(implode(' → ', $where_cp))
                . ($levels ? ', or for levels of VacuumAdventure in ' . psrpt_looks_mail_b('TikNova') . ' to ' . psrpt_looks_mail_b(implode(' → ', $where_tn)) : '') . '.',
            'Enter the code and choose ' . psrpt_looks_mail_b('Redeem') . '. Keep this e-mail: you need the code again on a new computer.',
        ])
        . psrpt_looks_mail_button(PSRPT_LOOKS_MAIL_SITE . '/#download', 'Get the app')
        . psrpt_looks_mail_quiet('Not you?', $not_you),
        'You get this e-mail because a new code was asked for with this address, ' . ($gifts ? 'which keeps a gift in ControlTogether' : 'the one of an order in the ControlTogether shop on Ko-fi') . '.');
    return [$one ? 'Your new code for ControlTogether' : 'Your new codes for ControlTogether', $text, $html];
}

/**
 * The e-mail with a number of six digits: [subject, text, HTML]. $why: "link" (an app linked to the
 * address's purchases), "keep" (an app linked to an address that bought nothing, to keep the gifts it has opened with
 * it) or "move" (the code ending in $code_end, to another computer).
 *
 * @return array{0: string, 1: string, 2: string}
 */
function psrpt_looks_mail_number(string $why, string $number, string $code_end = ''): array
{
    if ($why === 'move') {
        $asked = 'Somebody asked in ControlTogether or CryptoPad to move your code ending in ' . $code_end . ' to another computer, most likely you.';
        $then = 'That computer then takes the place of the one you used longest ago: what that one installed stays there, but gets no more updates.';
        $type = 'Type it in the app on that computer within an hour.';
        $not_you = 'If you did not ask for it, you may ignore this e-mail: nothing changes without the number.';
        $kicker = 'Moving your code';
        $title = 'Your code, on another computer';
        $step = 'Type it in the app on that computer, where it asks for the number.';
        $footer = 'You get this e-mail because this address bought the code in the ControlTogether shop on Ko-fi.';
    } elseif ($why === 'keep') {
        $asked = 'Somebody asked in ControlTogether to keep the gifts they got with this e-mail address, most likely you.';
        $then = 'Those gifts then stay yours with this address: on a new phone or computer, link it again and they are there, with no code to look for.';
        $type = 'Type it in the app within an hour.';
        $not_you = 'If you did not ask for it, you may ignore this e-mail: nothing is kept without the number.';
        $kicker = 'Your e-mail';
        $title = 'Keep your gifts safe';
        $step = 'Type it in the app where you asked for it, and choose ' . psrpt_looks_mail_b('Link') . '.';
        $footer = 'You get this e-mail because this address was typed in ControlTogether to keep a gift with it.';
    } else {
        $asked = 'Somebody asked in ControlTogether or CryptoPad to link an app to what this address bought on Ko-fi and the gifts kept with it, most likely you.';
        $then = 'That app then lists your purchases and shows new ones by itself, with no code to type. It can use them, and ControlTogether can give them to a friend.';
        $type = 'Type it in the app within an hour.';
        $not_you = 'If you did not ask for it, you may ignore this e-mail: nothing is linked without the number.';
        $kicker = 'Your Ko-fi e-mail';
        $title = 'Link your purchases';
        $step = 'Type it in the app where you asked for it, and choose ' . psrpt_looks_mail_b('Link') . '.';
        $footer = 'You get this e-mail because this address bought something in the ControlTogether shop on Ko-fi.';
    }
    $text = "Hello,\n\n" . lcfirst($asked) . "\n\n" . "Your number:\n\n    " . $number . "\n\n"
        . $type . ' ' . $then . "\n\n" . $not_you . "\n\n" . psrpt_looks_mail_sign();
    $html = psrpt_looks_mail_html($kicker, $title, 'Your number: ' . $number . '. ' . $type,
        psrpt_looks_mail_p(psrpt_looks_mail_e($asked))
        . psrpt_looks_mail_box('Your number', $number, 'Valid for one hour', true)
        . psrpt_looks_mail_steps([$step, psrpt_looks_mail_e($then)])
        . psrpt_looks_mail_quiet('Not you?', $not_you),
        $footer);
    return ['Your number for ControlTogether: ' . $number, $text, $html];
}

/**
 * Counts one more of something limited per day (UTC), under a hash of $name in limits/<day>/; days
 * before yesterday are cleared on the way. Gives false, and counts nothing, once $most were counted
 * today (or when it cannot count). $count: how many it was today, with this one when it was counted.
 * $of: one of many things that are each counted for themselves (a level), all in the one file of $name.
 */
function psrpt_looks_limit(string $codes, string $name, int $most, int $now, int &$count = 0, string $of = ''): bool
{
    $limits = $codes . DIRECTORY_SEPARATOR . 'limits';
    $day = $limits . DIRECTORY_SEPARATOR . gmdate('Y-m-d', $now);
    if (!is_dir($day) && !@mkdir($day, 0700, true) && !is_dir($day)) {
        return false;
    }
    foreach (glob($limits . DIRECTORY_SEPARATOR . '????-??-??', GLOB_ONLYDIR) ?: [] as $old) {
        if (basename($old) < gmdate('Y-m-d', $now - 86400)) {
            foreach (glob($old . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
                @unlink($file);
            }
            @rmdir($old);
        }
    }
    $handle = @fopen($day . DIRECTORY_SEPARATOR . hash('sha256', $name), 'c+');
    if ($handle === false) {
        return false;
    }
    if (!flock($handle, LOCK_EX)) {
        fclose($handle);
        return false;
    }
    $kept = json_decode((string) stream_get_contents($handle), true);
    $each = is_array($kept) ? $kept : [];
    $count = $of === '' ? (int) $kept : (int) ($each[$of] ?? 0);
    $ok = $count < $most;
    if ($ok) {
        ftruncate($handle, 0);
        rewind($handle);
        $count++;
        fwrite($handle, $of === '' ? (string) $count : (string) json_encode([$of => $count] + $each));
        fflush($handle);
    }
    flock($handle, LOCK_UN);
    fclose($handle);
    return $ok;
}

/**
 * What a code holds, in words for an e-mail: its looks' names, its skins' names ($skin_names, from
 * skins.json), its emote packs' ($emote_names, emotes.json), a set of matching skins by its name
 * ($set_names, psrpt_looks_sets_list()), and a membership.
 */
function psrpt_looks_code_words(array $record, array $names, array $skin_names = [], array $emote_names = [], array $set_names = [],
    array $plate_names = [], array $entrance_names = [], array $level_names = []): string
{
    $words = [];
    foreach (is_array($record['looks'] ?? null) ? $record['looks'] : [] as $id) {
        if (is_string($id)) {
            $words[] = $names[$id]['name'] ?? $id;
        }
    }
    [$skins, $credits] = psrpt_looks_code_skins($record);
    $set = psrpt_looks_code_set($record);
    if ($set !== '') {
        $of = array_map(fn ($id) => $skin_names[$id]['name'] ?? $id, $skins);
        $last = array_pop($of);
        $words[] = 'the matching skins ' . ($set_names[$set]['name'] ?? $set)
            . ($last !== null ? ' (' . ($of ? implode(', ', $of) . ' and ' : '') . $last . ')' : '');
        $skins = [];
    }
    foreach ($skins as $id) {
        $words[] = 'the controller skin ' . ($skin_names[$id]['name'] ?? $id);
    }
    if ($credits > 0) {
        $words[] = $credits === 1 ? 'one controller skin to choose' : $credits . ' controller skins to choose';
    }
    foreach (psrpt_looks_code_emotes($record) as $id) {
        $words[] = 'the emotes ' . ($emote_names[$id]['name'] ?? $id);
    }
    foreach (psrpt_looks_code_plates($record) as $id) {
        $words[] = 'the nameplate ' . ($plate_names[$id]['name'] ?? $id);
    }
    foreach (psrpt_looks_code_entrances($record) as $id) {
        $words[] = 'the entrance ' . ($entrance_names[$id]['name'] ?? $id);
    }
    [$levels, $level_credits] = psrpt_looks_code_levels($record);
    foreach ($levels as $id) {
        $words[] = $id === 'all' ? 'all levels of VacuumAdventure' : 'the VacuumAdventure level ' . ($level_names[$id] ?? $id);
    }
    if ($level_credits > 0) {
        $words[] = $level_credits === 1 ? 'one VacuumAdventure level to choose' : $level_credits . ' VacuumAdventure levels to choose';
    }
    if (is_string($record['member'] ?? null)) {
        $words[] = 'your membership\'s supporter key';
    }
    return implode(', ', $words);
}

/**
 * A lost code: every code that works and carries this mail mark gets a new code in its place, with
 * the same looks, order and membership and the same installations (their lists point at the new
 * one), and they go to $address: codes that hold levels of VacuumAdventure and nothing else in an
 * e-mail of the game's own, all others in ControlTogether's. $dir: the looks folder, for the looks'
 * names. Gives how many codes were replaced.
 */
function psrpt_looks_lost(string $codes, string $dir, string $mark, string $address, callable $mailer, int $now): int
{
    $found = [];
    foreach (glob($codes . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $hash = basename($file, '.json');
        $raw = preg_match('/^[0-9a-f]{64}$/', $hash) ? @file_get_contents($file) : false;
        if (!is_string($raw) || strpos($raw, $mark) === false) {
            continue;
        }
        $locked = psrpt_looks_lock($file, false);
        if ($locked === null) {
            continue;
        }
        [$handle, $record] = $locked;
        if (!psrpt_looks_live($record) || !psrpt_looks_marked($record, $mark)) {
            psrpt_looks_unlock($handle);
            continue;
        }
        $found[$hash] = [$handle, $record];
    }
    $game = array_filter($found, fn ($f) => psrpt_looks_code_levels_only($f[1]) && !psrpt_looks_kept_by($f[1], $mark));
    return psrpt_looks_lost_mail($codes, $dir, $game, true, $mark, $address, $mailer, $now)
        + psrpt_looks_lost_mail($codes, $dir, array_diff_key($found, $game), false, $mark, $address, $mailer, $now);
}

/**
 * One e-mail of psrpt_looks_lost(): new codes for $found (hash => [its lock, its record]), all in the
 * game's look or all in ControlTogether's. Only once it was sent do the old codes stop working
 * ({"v":1,"replaced":...}); if it could not be sent, nothing changes for them. Lets go of their locks
 * and gives how many were replaced.
 */
function psrpt_looks_lost_mail(string $codes, string $dir, array $found, bool $game, string $mark, string $address, callable $mailer, int $now): int
{
    if (!$found) {
        return 0;
    }
    $made = [];
    foreach ($found as $hash => [, $record]) {
        $new = $record;
        unset($new['move']);
        $new['created'] = $now;
        $code = psrpt_looks_code_store($codes, $new);
        if ($code === null) {
            break;
        }
        $made[$hash] = $code;
    }
    $names = psrpt_looks_list($dir);
    $skin_names = psrpt_looks_skins_list($dir);
    $emote_names = psrpt_looks_emotes_list($dir);
    $set_names = psrpt_looks_sets_list($dir);
    $released = psrpt_looks_released($dir);
    $plate_names = psrpt_looks_plates_released($dir, $released);
    $entrance_names = psrpt_looks_entrances_list($dir, $released);
    $level_names = psrpt_looks_levels_known($dir);
    $words = [];
    foreach ($made as $hash => $code) {
        $words[$code] = psrpt_looks_code_words($found[$hash][1], $names, $skin_names, $emote_names, $set_names, $plate_names, $entrance_names, $level_names);
    }
    $gifts = (bool) array_filter($found, fn ($f) => psrpt_looks_kept_by($f[1], $mark));
    [$subject, $text, $html] = $game ? psrpt_looks_mail_lost_game($words)
        : psrpt_looks_mail_lost($words, $gifts, (bool) array_filter($found, fn ($f) => psrpt_looks_code_levels($f[1]) !== [[], 0]
            || ($level_names && is_string($f[1]['member'] ?? null))));
    $sent = count($made) === count($found) && psrpt_looks_send($mailer, $address, $subject, $text, $html, $game ? 'VacuumAdventure' : 'ControlTogether');
    if (!$sent) {
        foreach ($made as $code) {
            @unlink(psrpt_looks_code_file($codes, $code));
        }
        foreach ($found as [$handle]) {
            psrpt_looks_unlock($handle);
        }
        return 0;
    }
    foreach ($found as $hash => [$handle, $record]) {
        $new_hash = hash('sha256', $made[$hash]);
        foreach (is_array($record['owners'] ?? null) ? $record['owners'] : [] as $owner) {
            if (is_string($owner) && preg_match('/^[0-9a-f]{64}$/', $owner)) {
                psrpt_looks_index_change($codes, $owner, $new_hash, $hash);
            }
        }
        psrpt_looks_unlock($handle, ['v' => 1, 'replaced' => $now]);
    }
    return count($made);
}

/** A number for a move, as the code keeps it: a hash of it with the code and the installation, never the number. */
function psrpt_looks_move_hash(string $code_hash, string $owner, string $number): string
{
    return hash('sha256', 'psrpt-looks-move:' . $code_hash . ':' . $owner . ':' . $number);
}

/** In the place of a number's hash where no number was sent: no number has this one, and nobody can tell. */
function psrpt_looks_no_number(): string
{
    return bin2hex(random_bytes(32));
}

/** Takes an installation out of a membership's places, so that another one can take its place. */
function psrpt_looks_member_drop(string $codes, string $member, string $owner): void
{
    $lock = psrpt_looks_member_file($codes, $member) === null ? null : psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return;
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        if ($record === null) {
            return;
        }
        $changed = false;
        foreach ($record['places'] as $i => $place) {
            if (in_array($owner, $place['owners'], true)) {
                $record['places'][$i]['owners'] = array_values(array_diff($place['owners'], [$owner]));
                $changed = true;
            }
        }
        if ($changed) {
            psrpt_looks_member_write($codes, $member, $record);
        }
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * An installation gives up its places on all the codes it redeemed (a computer being sold or reset):
 * it goes from each code's installations and a membership's places, and its list of codes goes. Its
 * owner token stays valid: redeeming a code again takes a place again. Gives how many codes it was
 * on, or null when its list could not be changed.
 */
function psrpt_looks_release(string $codes, string $owner): ?int
{
    $released = [];
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $locked = psrpt_looks_lock($codes . DIRECTORY_SEPARATOR . $code_hash . '.json', false);
        if ($locked === null) {
            $released[] = $code_hash;
            continue;
        }
        [$handle, $record] = $locked;
        $owners = is_array($record['owners'] ?? null) ? array_values(array_filter($record['owners'], 'is_string')) : [];
        $member = is_string($record['member'] ?? null) ? $record['member'] : '';
        $mine = in_array($owner, $owners, true);
        if ($mine) {
            $record['owners'] = array_values(array_diff($owners, [$owner]));
            $seen = psrpt_looks_seen_of($record);
            unset($seen[$owner]);
            if ($seen) {
                $record['seen'] = $seen;
            } else {
                unset($record['seen']);
            }
        }
        if (is_array($record['move'] ?? null) && ($record['move']['owner'] ?? '') === $owner) {
            unset($record['move']);
            $mine = true;
        }
        psrpt_looks_unlock($handle, $mine ? $record : null);
        if ($member !== '') {
            psrpt_looks_member_drop($codes, $member, $owner);
        }
        $released[] = $code_hash;
    }
    $file = $codes . DIRECTORY_SEPARATOR . 'owners' . DIRECTORY_SEPARATOR . $owner . '.json';
    $locked = is_file($file) ? psrpt_looks_lock($file, false) : null;
    if ($locked !== null) {
        [$handle, $index] = $locked;
        $left = array_values(array_diff(is_array($index['codes'] ?? null) ? array_filter($index['codes'], 'is_string') : [], $released));
        if (!psrpt_looks_unlock($handle, ['codes' => $left])) {
            return null;
        }
        if (!$left) {
            @unlink($file);
        }
    }
    return count($released);
}

/**
 * Puts a mail mark on the codes of an order (its Ko-fi transaction id), or on one code: for orders
 * from before the marks. Codes replaced by new ones are left out. Gives how many got it.
 */
function psrpt_looks_code_mark(string $codes, string $what, string $mark): int
{
    $files = [];
    $code = psrpt_looks_code($what);
    if ($code !== null && is_file(psrpt_looks_code_file($codes, $code))) {
        $files[] = psrpt_looks_code_file($codes, $code);
    } else {
        $order = hash('sha256', trim($what));
        foreach (glob($codes . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
            $record = json_decode((string) @file_get_contents($file), true);
            if (is_array($record) && ($record['order'] ?? null) === $order) {
                $files[] = $file;
            }
        }
    }
    $marked = 0;
    foreach ($files as $file) {
        $locked = psrpt_looks_lock($file, false);
        if ($locked === null) {
            continue;
        }
        [$handle, $record] = $locked;
        if (!psrpt_looks_live($record)) {
            psrpt_looks_unlock($handle);
            continue;
        }
        $record['mail'] = $mark;
        $marked += psrpt_looks_unlock($handle, $record) ? 1 : 0;
    }
    return $marked;
}

// ------------------------------------------------------------------ memberships

/** The pool of keys signed ahead: PSRPT_SUPPORTER_POOL, or pool.txt in the codes folder. */
function psrpt_looks_pool_file(string $codes): string
{
    $pool = psrpt_looks_setting('PSRPT_SUPPORTER_POOL', PSRPT_SUPPORTER_POOL);
    return $pool !== '' ? $pool : $codes . DIRECTORY_SEPARATOR . 'pool.txt';
}

/**
 * A line of the pool as supporter-keys pool writes it, "<id> <YYYY-MM> <expiry> <key>": [id, month,
 * expiry, key], or null for a line of another shape (a comment, an empty line).
 *
 * @return array{0: string, 1: string, 2: int, 3: string}|null
 */
function psrpt_looks_pool_line(string $line): ?array
{
    return preg_match('/^([0-9a-f]{16}) (\d{4}-\d{2}) ([1-9][0-9]{0,11}) (psrpt-s1\.[A-Za-z0-9_-]{20,120}\.[A-Za-z0-9_-]{80,90})\s*$/', $line, $m)
        ? [$m[1], $m[2], (int) $m[3], $m[4]] : null;
}

/**
 * The supporter keys signed ahead (coplay/tools/supporter-keys.cpp, "pool"): for each id, in the
 * file's order, its keys as [expiry, key, month], the one that runs out first first. Lines of
 * another shape are left out.
 *
 * @return array<string, list<array{0: int, 1: string, 2: string}>>
 */
function psrpt_looks_pool(string $codes): array
{
    $pool = [];
    $handle = @fopen(psrpt_looks_pool_file($codes), 'rb');
    if ($handle === false) {
        return [];
    }
    while (($text = fgets($handle)) !== false) {
        $line = psrpt_looks_pool_line($text);
        if ($line !== null) {
            $pool[$line[0]][] = [$line[2], $line[3], $line[1]];
        }
    }
    fclose($handle);
    foreach ($pool as $id => $keys) {
        usort($keys, fn ($a, $b) => $a[0] <=> $b[0]);
        $pool[$id] = $keys;
    }
    return $pool;
}

/** Every pool id ever given to a membership (pool-used.txt): never given again. @return array<string, true> */
function psrpt_looks_pool_used(string $codes): array
{
    $used = [];
    foreach (@file($codes . DIRECTORY_SEPARATOR . 'pool-used.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        if (preg_match('/^[0-9a-f]{16}$/', trim($line))) {
            $used[trim($line)] = true;
        }
    }
    return $used;
}

/**
 * An id's key for a time paid until $until: the one that runs out first but not before it, or
 * when the pool does not reach that far its last one ("short"). Null when the pool has none.
 *
 * @return array{key: string, exp: int, short: bool}|null
 */
function psrpt_looks_pool_key(array $pool, string $id, int $until): ?array
{
    $keys = $pool[$id] ?? [];
    foreach ($keys as [$exp, $key]) {
        if ($exp >= $until) {
            return ['key' => $key, 'exp' => $exp, 'short' => false];
        }
    }
    return $keys ? ['key' => $keys[count($keys) - 1][1], 'exp' => $keys[count($keys) - 1][0], 'short' => true] : null;
}

/** Where a membership is kept: its name is a keyed hash the shop's webhook makes, 64 hex digits. */
function psrpt_looks_member_file(string $codes, string $member): ?string
{
    return preg_match('/^[0-9a-f]{64}$/', $member) ? $codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . $member . '.json' : null;
}

/**
 * The lock for every change to the memberships, the pool's ids and their installations: one at a
 * time. Null when it cannot be had.
 *
 * @return resource|null
 */
function psrpt_looks_members_lock(string $codes)
{
    $dir = $codes . DIRECTORY_SEPARATOR . 'members';
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    psrpt_looks_deny($codes);
    $lock = @fopen($dir . DIRECTORY_SEPARATOR . 'lock', 'c');
    if ($lock === false) {
        return null;
    }
    if (!flock($lock, LOCK_EX)) {
        fclose($lock);
        return null;
    }
    return $lock;
}

/** A membership as stored, made whole, or null when there is none. */
function psrpt_looks_member_read(string $codes, string $member): ?array
{
    $file = psrpt_looks_member_file($codes, $member);
    $record = $file === null ? null : json_decode((string) @file_get_contents($file), true);
    if (!is_array($record) || !is_array($record['places'] ?? null)) {
        return null;
    }
    $places = [];
    foreach ($record['places'] as $place) {
        if (is_array($place)) {
            $places[] = ['id' => is_string($place['id'] ?? null) && preg_match('/^[0-9a-f]{16}$/', $place['id']) ? $place['id'] : '',
                'until' => (int) ($place['until'] ?? 0),
                'owners' => array_values(array_filter(is_array($place['owners'] ?? null) ? $place['owners'] : [], 'is_string'))];
        }
    }
    return ['v' => 1, 'tier' => is_string($record['tier'] ?? null) ? $record['tier'] : '', 'want' => max(1, (int) ($record['want'] ?? 1)),
        'until' => (int) ($record['until'] ?? 0), 'name' => is_string($record['name'] ?? null) ? $record['name'] : '',
        'created' => (int) ($record['created'] ?? 0), 'period' => max(0, (int) ($record['period'] ?? 0)),
        'wait' => max(0, (int) ($record['wait'] ?? 0)), 'places' => $places];
}

/** Stores a membership: a whole new file in place of the old one. */
function psrpt_looks_member_write(string $codes, string $member, array $record): bool
{
    $file = psrpt_looks_member_file($codes, $member);
    if ($file === null) {
        return false;
    }
    $text = (string) json_encode($record, JSON_UNESCAPED_SLASHES);
    $tmp = $file . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($tmp, $text) !== strlen($text) || !@rename($tmp, $file)) {
        @unlink($tmp);
        return false;
    }
    return true;
}

/**
 * Brings a membership's places in line with what it pays for: the places beyond its number go once
 * their own paid time ran out (a lower tier keeps the old ones until then), missing places are
 * added, and places without an id get pool ids that were never given before. Call it under the
 * members' lock. Gives how many places still wait for an id (the pool has none left).
 */
function psrpt_looks_member_fill(string $codes, array &$record, int $now): int
{
    $places = [];
    foreach ($record['places'] as $i => $place) {
        if ($i < $record['want'] || $place['until'] >= $now) {
            $places[] = $place;
        }
    }
    while (count($places) < $record['want']) {
        $places[] = ['id' => '', 'until' => $record['until'], 'owners' => []];
    }
    $missing = count(array_filter($places, fn ($p) => $p['id'] === ''));
    if ($missing > 0) {
        $used = psrpt_looks_pool_used($codes);
        $free = array_values(array_filter(array_keys(psrpt_looks_pool($codes)), fn ($id) => !isset($used[$id])));
        $given = [];
        foreach ($places as $i => $place) {
            if ($place['id'] === '' && $free) {
                $places[$i]['id'] = (string) array_shift($free);
                $given[] = $places[$i]['id'];
            }
        }
        if ($given && @file_put_contents($codes . DIRECTORY_SEPARATOR . 'pool-used.txt', implode("\n", $given) . "\n", FILE_APPEND) === false) {
            foreach ($places as $i => $place) {
                if (in_array($place['id'], $given, true)) {
                    $places[$i]['id'] = '';
                }
            }
        }
        $missing = count(array_filter($places, fn ($p) => $p['id'] === ''));
    }
    $record['places'] = $places;
    return $missing;
}

/**
 * A payment for a membership (the shop's webhook): $want places (0: as many as it has now, at least
 * one) for $days more, counted from its paid time or from now, whichever is later. Makes the
 * membership when there is none: $member is a keyed hash of the buyer's e-mail address, $name one of
 * the Ko-fi name (for the operator's lookups). The membership notes how many days this payment was
 * for ("period": 365 or more, a year paid at once). Gives ['new' => bool, 'record' => the membership,
 * 'waiting' => places still without an id], or null when it could not be stored.
 */
function psrpt_looks_member_pay(string $codes, string $member, string $name, string $tier, int $want, int $days, int $now): ?array
{
    if (psrpt_looks_member_file($codes, $member) === null || $days < 1) {
        return null;
    }
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return null;
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        $new = $record === null;
        if ($record === null) {
            $record = ['v' => 1, 'tier' => $tier, 'want' => max(1, $want), 'until' => 0, 'name' => $name, 'created' => $now, 'period' => 0, 'places' => []];
        }
        $record['period'] = $days;
        if (($record['wait'] ?? 0) > 0) {
            // Bought to give and not redeemed yet (psrpt_looks_member_gift()): more days that wait, none begins now
            $record['period'] = $record['wait'] += $days;
            if ($want > 0) {
                $record['want'] = min(16, $want);
                $record['tier'] = $tier;
            }
            return psrpt_looks_member_write($codes, $member, $record) ? ['new' => false, 'record' => $record, 'waiting' => 0] : null;
        }
        if ($want > 0) {
            $record['want'] = min(16, $want);
            $record['tier'] = $tier;
        } elseif ($record['until'] < $now) {
            $record['want'] = 1;
            $record['tier'] = $tier;
        }
        if ($name !== '') {
            $record['name'] = $name;
        }
        $record['until'] = max($record['until'], $now) + $days * 86400;
        foreach ($record['places'] as $i => $place) {
            if ($i < $record['want']) {
                $record['places'][$i]['until'] = $record['until'];
            }
        }
        $waiting = psrpt_looks_member_fill($codes, $record, $now);
        if (!psrpt_looks_member_write($codes, $member, $record)) {
            return null;
        }
        return ['new' => $new, 'record' => $record, 'waiting' => $waiting];
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * A membership bought as a thing of its own in the shop, for oneself or for a friend (a tier for so many months, the
 * year): never the buyer's own membership, which a monthly tier pays, so a supporter can give one away too. Nobody's
 * time runs yet: its $days begin when its code is redeemed for the first time ("wait", psrpt_looks_member_key()).
 * $member names it: a keyed hash of its order, not of an address. Gives the membership (the one there is, when the
 * shop's message comes again), or null when it could not be stored.
 */
function psrpt_looks_member_gift(string $codes, string $member, string $tier, int $want, int $days, int $now): ?array
{
    if (psrpt_looks_member_file($codes, $member) === null || $days < 1) {
        return null;
    }
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return null;
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        if ($record !== null) {
            return $record;
        }
        $record = ['v' => 1, 'tier' => $tier, 'want' => min(16, max(1, $want)), 'until' => 0, 'name' => '', 'created' => $now,
            'period' => $days, 'wait' => $days, 'places' => []];
        return psrpt_looks_member_write($codes, $member, $record) ? $record : null;
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * Until when an installation is paid by its other memberships (0: by none): the time of one it is given begins after
 * that, so nobody loses days they have already.
 */
function psrpt_looks_member_after(string $codes, string $owner, string $member, int $now): int
{
    $after = 0;
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . basename($code_hash) . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - a hash from the installation's own list, under basename()
        $other = is_array($record) && is_string($record['member'] ?? null) ? $record['member'] : '';
        $paid = $other === '' || $other === $member ? null : psrpt_looks_member_read($codes, $other);
        foreach ($paid['places'] ?? [] as $place) {
            if ($place['until'] >= $now && in_array($owner, $place['owners'], true)) {
                $after = max($after, $place['until']);
            }
        }
    }
    return $after;
}

/**
 * An installation's supporter key in a membership. With $bind, an installation that has no place
 * yet gets one where there is room: one place takes up to PSRPT_LOOKS_OWNERS_PER_CODE
 * installations when the membership has one, else one each. Gives ["member" => "active" with "key"
 * and "until", "ended", "waiting" (no id for it yet) or "full" (no room)].
 *
 * @return array{member: string, key?: string, until?: int}
 */
function psrpt_looks_member_key(string $codes, string $member, string $owner, bool $bind, int $now, int $after = 0): array
{
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return ['member' => 'waiting'];
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        if ($record === null) {
            return ['member' => 'ended'];
        }
        $before = json_encode($record);
        $begins = $record['wait'] > 0;
        if ($begins) {
            // One given away (psrpt_looks_member_gift()): its time begins now, or after what this installation has ($after)
            if (!$bind) {
                return ['member' => 'waiting'];
            }
            $record['until'] = max($now, $after) + $record['wait'] * 86400;
            foreach (array_keys($record['places']) as $i) {
                $record['places'][$i]['until'] = $record['until'];
            }
        }
        // An ended one takes no id of the pool any more
        $waiting = $record['until'] >= $now ? psrpt_looks_member_fill($codes, $record, $now) : 0;
        if ($begins && $waiting > 0) {
            // The pool has too few ids: no day is lost meanwhile, it begins at the next try that finds them
            $record['until'] = 0;
            foreach (array_keys($record['places']) as $i) {
                $record['places'][$i]['until'] = 0;
            }
            psrpt_looks_member_write($codes, $member, $record);
            return ['member' => 'waiting'];
        }
        $record['wait'] = 0;
        $mine = null;
        foreach ($record['places'] as $i => $place) {
            if (in_array($owner, $place['owners'], true)) {
                $mine = $i;
                break;
            }
        }
        if ($mine === null && $bind && $record['until'] >= $now) {
            $room = count($record['places']) === 1
                ? max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_OWNERS_PER_CODE', (string) PSRPT_LOOKS_OWNERS_PER_CODE)) : 1;
            foreach ($record['places'] as $i => $place) {
                if ($place['id'] !== '' && $place['until'] >= $now && count($place['owners']) < $room) {
                    $record['places'][$i]['owners'][] = $owner;
                    $mine = $i;
                    break;
                }
            }
        }
        if (json_encode($record) !== $before) {
            psrpt_looks_member_write($codes, $member, $record);
        }
        if ($mine === null) {
            return ['member' => $record['until'] < $now ? 'ended' : ($waiting > 0 ? 'waiting' : 'full')];
        }
        $place = $record['places'][$mine];
        if ($place['until'] < $now) {
            return ['member' => 'ended'];
        }
        $key = psrpt_looks_pool_key(psrpt_looks_pool($codes), $place['id'], $place['until']);
        if ($key === null || $key['short']) {
            // The operator is told (the shop's webhook, psrpt_looks_pool_state()): the pool must reach further
            @file_put_contents($codes . DIRECTORY_SEPARATOR . 'pool-short', (string) $place['until']);
        }
        return $key === null ? ['member' => 'waiting'] : ['member' => 'active', 'key' => $key['key'], 'until' => $place['until']];
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * The pool at a glance, for the operator and the shop's mail: ids in it, ids never given, the
 * month up to which every id has keys, memberships waiting for an id, and whether a key from the
 * pool's end was handed out (cleared once the pool reaches further again).
 *
 * @return array{ids: int, free: int, last: string, last_exp: int, waiting: int, short: bool}
 */
function psrpt_looks_pool_state(string $codes): array
{
    $pool = psrpt_looks_pool($codes);
    $used = psrpt_looks_pool_used($codes);
    $last = '';
    $last_exp = 0;
    foreach ($pool as $keys) {
        $end = $keys[count($keys) - 1];
        if ($last === '' || $end[0] < $last_exp) {
            [$last_exp, , $last] = $end;
        }
    }
    $waiting = 0;
    foreach (glob($codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $record = psrpt_looks_member_read($codes, basename($file, '.json'));
        foreach ($record['places'] ?? [] as $place) {
            $waiting += $place['id'] === '' ? 1 : 0;
        }
    }
    $short_file = $codes . DIRECTORY_SEPARATOR . 'pool-short';
    $needed = (int) @file_get_contents($short_file);
    if (is_file($short_file) && $last_exp > 0 && $last_exp >= $needed) {
        @unlink($short_file);
    }
    return ['ids' => count($pool), 'free' => count(array_filter(array_keys($pool), fn ($id) => !isset($used[$id]))),
        'last' => $last, 'last_exp' => $last_exp, 'waiting' => $waiting, 'short' => is_file($short_file)];
}

/** When a month's key of the pool runs out: the 8th of the next month, 00:00 UTC (supporter-keys, PoolExpiry()). */
function psrpt_looks_pool_expiry(string $month): int
{
    return gmmktime(0, 0, 0, (int) substr($month, 5, 2) + 1, 8, (int) substr($month, 0, 4));
}

/**
 * A new pool, as supporter-keys pool writes it, checked against the one in place before it may replace
 * it. Every line but comments and empty ones is "<id> <YYYY-MM> <expiry> <key>"; every key is signed with
 * the project's key (PSRPT_SUPPORTER_PUBKEY) for its line's id and expiry, and the expiry is its month's;
 * every id of the pool in place and every id ever given (pool-used.txt) is in it; and no id, nor the pool
 * as a whole, reaches less far than before - the safety net against a new file with other ids. At most
 * 16 MB. Gives ["ok" => true, "ids", "new" (ids not in the pool before), "keys", "last" (the month up to
 * which every id has keys), "last_exp"], or ["ok" => false, "why" => format, signature or lost, "error"]:
 * a line by its number, never its text.
 *
 * @return array{ok: bool, ids?: int, new?: int, keys?: int, last?: string, last_exp?: int, why?: string, error?: string}
 */
function psrpt_looks_pool_check(string $codes, string $text): array
{
    $no = fn (string $why, string $error): array => ['ok' => false, 'why' => $why, 'error' => $error];
    if (strlen($text) > 16 * 1024 * 1024) {
        return $no('format', 'the file is larger than 16 MB');
    }
    $pub = psrpt_looks_b64(psrpt_looks_setting('PSRPT_SUPPORTER_PUBKEY', PSRPT_SUPPORTER_PUBKEY));
    if (!function_exists('sodium_crypto_sign_verify_detached') || $pub === null || strlen($pub) !== SODIUM_CRYPTO_SIGN_PUBLICKEYBYTES) {
        return $no('signature', 'this server has no public key of the project (PSRPT_SUPPORTER_PUBKEY) to check the keys with');
    }
    $ends = [];
    $keys = 0;
    foreach (explode("\n", $text) as $number => $raw) {
        $raw = rtrim($raw, "\r");
        if ($raw === '' || $raw[0] === '#') {
            continue;
        }
        $line = psrpt_looks_pool_line($raw);
        if ($line === null || !preg_match('/^\d{4}-(0[1-9]|1[0-2])$/', $line[1])) {
            return $no('format', 'line ' . ($number + 1) . ' is not "<id> <YYYY-MM> <expiry> <key>" as supporter-keys pool writes it');
        }
        $signed = psrpt_looks_signed($line[3]);
        if (is_string($signed)) {
            $foreign = $signed === 'this key was not made by the project';
            return $no($foreign ? 'signature' : 'format', 'line ' . ($number + 1) . ': ' . $signed . ($foreign ? ' - a file signed with another key pair is refused as a whole' : ''));
        }
        if ($signed['id'] !== $line[0] || $signed['exp'] !== $line[2] || $line[2] !== psrpt_looks_pool_expiry($line[1])) {
            return $no('signature', 'line ' . ($number + 1) . ': the key is not the one for the id, month and expiry the line names');
        }
        $ends[$line[0]] = max($ends[$line[0]] ?? 0, $line[2]);
        $keys++;
    }
    if ($keys === 0) {
        return $no('format', 'the file holds no key');
    }
    $before = psrpt_looks_pool($codes);
    $missing = array_values(array_diff(array_keys($before), array_keys($ends)));
    if ($missing) {
        return $no('lost', count($missing) . ' id(s) of the pool on the server are not in the file, ' . $missing[0] . ' the first: extend the same file '
            . 'every time - a new one holds other ids (lost your copy? download the server\'s first)');
    }
    $given = array_values(array_diff(array_keys(psrpt_looks_pool_used($codes)), array_keys($ends)));
    if ($given) {
        return $no('lost', count($given) . ' id(s) given to memberships are not in the file, ' . $given[0] . ' the first: their supporters would get no more keys');
    }
    foreach ($before as $id => $old) {
        if ($ends[$id] < $old[count($old) - 1][0]) {
            return $no('lost', 'the keys of ' . $id . ' reach only to ' . gmdate('Y-m-d', $ends[$id]) . ', those on the server to '
                . gmdate('Y-m-d', $old[count($old) - 1][0]) . ': the file reaches less far than the pool in place');
        }
    }
    $last_exp = min($ends);
    $state = psrpt_looks_pool_state($codes);
    if ($state['last_exp'] > 0 && $last_exp < $state['last_exp']) {
        return $no('lost', 'every id has keys only up to ' . gmdate('Y-m-d', $last_exp) . ', the pool in place up to ' . gmdate('Y-m-d', $state['last_exp'])
            . ': the file reaches less far');
    }
    return ['ok' => true, 'ids' => count($ends), 'new' => count(array_diff_key($ends, $before)), 'keys' => $keys,
        'last' => gmdate('Y-m', $last_exp - 8 * 86400), 'last_exp' => $last_exp]; // the last day of the month whose key runs out then
}

/**
 * Puts a new pool in place of the one there once psrpt_looks_pool_check() takes it, under the members'
 * lock, so that no id is given while it changes: a file of its own beside it, readable by the server's
 * user alone (0600) before a key is written to it, moved over the old one. Gives the check's answer
 * (["why" => "busy"] when it could not be written).
 *
 * @return array{ok: bool, ids?: int, new?: int, keys?: int, last?: string, last_exp?: int, why?: string, error?: string}
 */
function psrpt_looks_pool_install(string $codes, string $text): array
{
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return ['ok' => false, 'why' => 'busy', 'error' => 'the pool cannot be changed right now, try again'];
    }
    try {
        $checked = psrpt_looks_pool_check($codes, $text);
        if (!$checked['ok']) {
            return $checked;
        }
        $file = psrpt_looks_pool_file($codes);
        $tmp = $file . '.' . bin2hex(random_bytes(4)) . '.tmp';
        $handle = @fopen($tmp, 'x');
        $ok = $handle !== false && @chmod($tmp, 0600) && fwrite($handle, $text) === strlen($text) && fflush($handle);
        if ($handle !== false) {
            fclose($handle);
        }
        if (!$ok || !@rename($tmp, $file)) {
            @unlink($tmp);
            return ['ok' => false, 'why' => 'busy', 'error' => 'the pool could not be written, nothing changed'];
        }
        return $checked;
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * Forgets memberships 90 days after their paid time ran out, and ones given away that nobody redeemed within four
 * years; their ids are never given again. Gives how many.
 */
function psrpt_looks_members_sweep(string $codes, int $now): int
{
    $gone = 0;
    foreach (glob($codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $record = psrpt_looks_member_read($codes, basename($file, '.json'));
        if ($record !== null && ($record['wait'] > 0 ? $record['created'] + 4 * 365 * 86400 : $record['until'] + 90 * 86400) < $now && @unlink($file)) {
            $gone++;
        }
    }
    return $gone;
}

/** What a code says of its membership to who looks at it: its tier, the days it was bought for, and whether they wait. */
function psrpt_looks_member_says(?array $record): array
{
    return ['member' => ($record['tier'] ?? '') !== '' ? $record['tier'] : 'Supporter']
        + (($record['period'] ?? 0) > 0 ? ['member_days' => $record['period']] : []) + (($record['wait'] ?? 0) > 0 ? ['member_waits' => true] : []);
}

/** The membership one of whose places has this supporter id: [its name, the membership], or null. */
function psrpt_looks_member_by_id(string $codes, string $id): ?array
{
    foreach (glob($codes . DIRECTORY_SEPARATOR . 'members' . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $record = psrpt_looks_member_read($codes, basename($file, '.json'));
        foreach ($record['places'] ?? [] as $place) {
            if ($place['id'] === $id) {
                return [basename($file, '.json'), $record];
            }
        }
    }
    return null;
}

/**
 * Ends a membership now and withdraws its ids: they go into the file of withdrawn keys
 * (PSRPT_SUPPORTER_REVOKED, psrpt_looks_revoked_change()), which every server of the project reads,
 * and its installations get no key any more. Gives the ids withdrawn, or null.
 *
 * @return list<string>|null
 */
function psrpt_looks_member_revoke(string $codes, string $member, int $now): ?array
{
    $lock = psrpt_looks_members_lock($codes);
    if ($lock === null) {
        return null;
    }
    try {
        $record = psrpt_looks_member_read($codes, $member);
        if ($record === null) {
            return null;
        }
        $ids = array_values(array_filter(array_column($record['places'], 'id')));
        if ($ids && !psrpt_looks_revoked_change(psrpt_looks_setting('PSRPT_SUPPORTER_REVOKED', PSRPT_SUPPORTER_REVOKED), $ids, [], $now)) {
            return null;
        }
        $record['until'] = $now - 1;
        $record['wait'] = 0; // one bought to give and not redeemed yet: it never begins
        foreach ($record['places'] as $i => $place) {
            $record['places'][$i]['until'] = $now - 1;
            $record['places'][$i]['owners'] = [];
        }
        return psrpt_looks_member_write($codes, $member, $record) ? $ids : null;
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/** A membership in words, for the operator. */
function psrpt_looks_member_text(string $member, array $record): string
{
    $text = 'membership ' . substr($member, 0, 12) . '…: ' . ($record['tier'] !== '' ? $record['tier'] : 'no tier') . ', ' . $record['want']
        . ' place(s), ' . ($record['wait'] > 0 ? $record['wait'] . ' days that begin with its first redeeming'
            : 'paid until ' . gmdate('Y-m-d', $record['until']) . ' UTC' . ($record['until'] < time() ? ' (ended)' : ''))
        . ', since ' . gmdate('Y-m-d', $record['created']) . "\n";
    foreach ($record['places'] as $place) {
        $text .= '    ' . ($place['id'] !== '' ? $place['id'] : '(waits for an id)') . ' until ' . gmdate('Y-m-d', $place['until'])
            . ', on ' . count($place['owners']) . " installation(s)\n";
    }
    return $text;
}

// ------------------------------------------------------------------ withdrawn ids

/** The days (UTC) on which psrpt_looks_revoked_change() added ids, from "<file>.dates". @return array<string, string> */
function psrpt_looks_revoked_dates(string $file): array
{
    $dates = [];
    foreach (@file($file . '.dates', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        if (preg_match('/^([0-9a-f]{16}) (\d{4}-\d{2}-\d{2})$/', trim($line), $m)) {
            $dates[$m[1]] = $m[2];
        }
    }
    return $dates;
}

/**
 * The withdrawn supporter ids of a file of them (PSRPT_SUPPORTER_REVOKED), in its order, each with the
 * day (UTC, YYYY-MM-DD) it was added when psrpt_looks_revoked_change() added it, else "".
 *
 * @return array<string, string>
 */
function psrpt_looks_revoked(string $file): array
{
    if ($file === '') {
        return [];
    }
    $dates = psrpt_looks_revoked_dates($file);
    $ids = [];
    foreach (@file($file, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        $id = trim($line);
        if (preg_match('/^[0-9a-f]{16}$/', $id) && !isset($ids[$id])) {
            $ids[$id] = $dates[$id] ?? '';
        }
    }
    return $ids;
}

/**
 * Adds ids to a file of withdrawn supporter ids and takes others out of it, one change at a time (a
 * lock on the file). The new list is a whole file moved into place, so that the servers reading it
 * never see half of it; its other lines stay as they were. The day each id was added goes into
 * "<file>.dates", for the operator. Gives whether the list was stored; false for no file ("").
 *
 * @param list<string> $add
 * @param list<string> $remove
 */
function psrpt_looks_revoked_change(string $file, array $add, array $remove, int $now): bool
{
    $ids = fn (array $list): array => array_values(array_unique(array_filter(array_map('strval', $list), fn ($id) => (bool) preg_match('/^[0-9a-f]{16}$/', $id))));
    $add = $ids($add);
    $remove = $ids($remove);
    for ($try = 0; $file !== '' && $try < 5; $try++) {
        $handle = @fopen($file, 'c+');
        if ($handle === false) {
            return false;
        }
        if (!flock($handle, LOCK_EX)) {
            fclose($handle);
            return false;
        }
        // Another change moved its new file into place while this one waited for the lock: lock that one
        clearstatcache(true, $file);
        $path = @stat($file);
        $open = fstat($handle);
        if ($path === false || $open === false || $path['ino'] !== $open['ino']) {
            flock($handle, LOCK_UN);
            fclose($handle);
            continue;
        }
        $text = (string) stream_get_contents($handle);
        $kept = array_values(array_filter($text === '' ? [] : explode("\n", rtrim($text, "\n")), fn ($line) => !in_array(trim($line), $remove, true)));
        $listed = array_map('trim', $kept);
        $new = array_values(array_filter($add, fn ($id) => !in_array($id, $listed, true)));
        $lines = array_merge($kept, $new);
        $result = $lines ? implode("\n", $lines) . "\n" : '';
        // A folder the server may not write into: the file itself, in place
        $ok = $result === $text || psrpt_looks_replace($file, $result)
            || (ftruncate($handle, 0) && rewind($handle) && fwrite($handle, $result) === strlen($result) && fflush($handle));
        if ($ok) {
            $dates = array_intersect_key(psrpt_looks_revoked_dates($file), array_flip(array_merge($listed, $new)));
            foreach ($new as $id) {
                $dates[$id] = gmdate('Y-m-d', $now);
            }
            $out = '';
            foreach ($dates as $id => $day) {
                $out .= "$id $day\n";
            }
            psrpt_looks_replace($file . '.dates', $out); // for the operator only: the list itself is what counts
        }
        flock($handle, LOCK_UN);
        fclose($handle);
        return $ok;
    }
    return false;
}

// ------------------------------------------------------------------ downloads

/**
 * One day's folder of counts: [packs fetched, keys and installations that fetched, those of them that
 * reached the day's limit].
 *
 * @return array{0: int, 1: int, 2: int}
 */
function psrpt_looks_count_day(string $day_dir, int $limit): array
{
    $day = [0, 0, 0];
    foreach (glob($day_dir . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
        $fetched = preg_match('/^[0-9a-f]{64}$/', basename($file)) ? (int) @file_get_contents($file) : 0;
        if ($fetched > 0) {
            $day = [$day[0] + $fetched, $day[1] + 1, $day[2] + ($fetched >= $limit ? 1 : 0)];
        }
    }
    return $day;
}

/**
 * The packs fetched per day (UTC), the newest first: the days still in count folders, and the ones
 * before as psrpt_looks_counts_sweep() kept them in counts/days.txt. Each [packs, keys and
 * installations, those at the day's limit].
 *
 * @return array<string, array{0: int, 1: int, 2: int}>
 */
function psrpt_looks_downloads(string $counts, int $limit): array
{
    $days = [];
    foreach (@file($counts . DIRECTORY_SEPARATOR . 'days.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES) ?: [] as $line) {
        if (preg_match('/^(\d{4}-\d{2}-\d{2}) (\d{1,9}) (\d{1,9}) (\d{1,9})$/', trim($line), $m)) {
            $days[$m[1]] = [(int) $m[2], (int) $m[3], (int) $m[4]];
        }
    }
    foreach (glob($counts . DIRECTORY_SEPARATOR . '????-??-??', GLOB_ONLYDIR) ?: [] as $dir) {
        $days[basename($dir)] = psrpt_looks_count_day($dir, $limit);
    }
    krsort($days);
    return $days;
}

/**
 * Clears the count folders of the days before yesterday (UTC), after keeping their sums in
 * counts/days.txt ("<day> <packs> <keys and installations> <at the limit>" a line, no key, id or hash),
 * for two years. One request does it while others pass.
 */
function psrpt_looks_counts_sweep(string $counts, int $limit, int $now): void
{
    $lock = @fopen($counts . DIRECTORY_SEPARATOR . 'lock', 'c');
    if ($lock === false) {
        return;
    }
    if (!flock($lock, LOCK_EX | LOCK_NB)) {
        fclose($lock);
        return;
    }
    $old = array_filter(glob($counts . DIRECTORY_SEPARATOR . '????-??-??', GLOB_ONLYDIR) ?: [], fn ($dir) => basename($dir) < gmdate('Y-m-d', $now - 86400));
    if ($old) {
        $days = psrpt_looks_downloads($counts, $limit);
        $text = '';
        foreach (array_reverse($days, true) as $day => [$packs, $who, $full]) {
            $text .= $day >= gmdate('Y-m-d', $now - 731 * 86400) && $day < gmdate('Y-m-d', $now - 86400) ? "$day $packs $who $full\n" : '';
        }
        // The sums first: a folder that stays after a failure is counted again, never lost
        if (psrpt_looks_replace($counts . DIRECTORY_SEPARATOR . 'days.txt', $text)) {
            foreach ($old as $dir) {
                foreach (glob($dir . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
                    @unlink($file);
                }
                @rmdir($dir);
            }
        }
    }
    flock($lock, LOCK_UN);
    fclose($lock);
}

/**
 * One more of something of VacuumAdventure's levels today (UTC), for the operator's numbers: "list" (the list was
 * asked for), "installs" (an installation with a code asked what it has, its first time that day), "members" (one of
 * them with a membership that runs), or a level's pack fetched, "bought" or "member", by its $level. Only sums, in one
 * small file a month (counts/levels/<YYYY-MM>.json), kept for two years: nothing says who. A count that cannot be
 * kept is lost: nobody's level waits for it.
 */
function psrpt_looks_level_count(string $dir, string $what, int $now, string $level = ''): void
{
    $folder = $dir . DIRECTORY_SEPARATOR . 'counts' . DIRECTORY_SEPARATOR . 'levels';
    if (!is_dir($folder) && !@mkdir($folder, 0700, true) && !is_dir($folder)) {
        return;
    }
    $file = $folder . DIRECTORY_SEPARATOR . gmdate('Y-m', $now) . '.json';
    if (!is_file($file)) {
        foreach (glob($folder . DIRECTORY_SEPARATOR . '????-??.json') ?: [] as $old) {
            if (basename($old, '.json') < gmdate('Y-m', $now - 731 * 86400)) {
                @unlink($old);
            }
        }
    }
    $handle = @fopen($file, 'c+');
    if ($handle === false) {
        return;
    }
    if (flock($handle, LOCK_EX)) {
        $days = json_decode((string) stream_get_contents($handle), true);
        $days = is_array($days) ? $days : [];
        $day = gmdate('Y-m-d', $now);
        $days[$day] = is_array($days[$day] ?? null) ? $days[$day] : [];
        if ($level === '') {
            $days[$day][$what] = (int) ($days[$day][$what] ?? 0) + 1;
        } else {
            $packs = is_array($days[$day][$what] ?? null) ? $days[$day][$what] : [];
            $days[$day][$what] = [$level => (int) ($packs[$level] ?? 0) + 1] + $packs;
        }
        ftruncate($handle, 0);
        rewind($handle);
        fwrite($handle, (string) json_encode($days));
        fflush($handle);
        flock($handle, LOCK_UN);
    }
    fclose($handle);
}

/**
 * What psrpt_looks_level_count() counted, by day (UTC), the oldest first.
 *
 * @return array<string, array{list: int, installs: int, members: int, bought: array<string, int>, member: array<string, int>}>
 */
function psrpt_looks_level_counts(string $dir): array
{
    $days = [];
    $packs = fn ($of): array => array_filter(array_map('intval', is_array($of) ? $of : []), fn ($n, $id) => $n > 0 && psrpt_looks_id((string) $id) !== null, ARRAY_FILTER_USE_BOTH);
    foreach (glob($dir . DIRECTORY_SEPARATOR . 'counts' . DIRECTORY_SEPARATOR . 'levels' . DIRECTORY_SEPARATOR . '????-??.json') ?: [] as $file) {
        $month = json_decode((string) @file_get_contents($file), true);
        foreach (is_array($month) ? $month : [] as $day => $counted) {
            if (is_array($counted) && preg_match('/^\d{4}-\d{2}-\d{2}$/', (string) $day)) {
                $days[(string) $day] = ['list' => (int) ($counted['list'] ?? 0), 'installs' => (int) ($counted['installs'] ?? 0), 'members' => (int) ($counted['members'] ?? 0),
                    'bought' => $packs($counted['bought'] ?? null), 'member' => $packs($counted['member'] ?? null)];
            }
        }
    }
    ksort($days);
    return $days;
}

/** The commands for whoever runs it (the comment at the top); gives the exit status. */
function psrpt_looks_cli(array $args): int
{
    $dir = psrpt_looks_setting('PSRPT_LOOKS_DIR', PSRPT_LOOKS_DIR);
    $codes = psrpt_looks_codes_dir($dir);
    $command = (string) ($args[0] ?? '');
    if ($command === 'issue' && count($args) >= 3 && trim((string) $args[1]) !== '') {
        // A set of matching skins alone: its codes, one for each friend
        if (count($args) === 3 && strncmp((string) $args[2], 'set:', 4) === 0) {
            $set = substr((string) $args[2], 4);
            $made = psrpt_looks_set_codes_create($codes, $dir, $set, trim((string) $args[1]));
            if ($made === null) {
                fwrite(STDERR, 'skins.json has no set "' . $set . '" with all its skins, or the codes could not be stored in ' . $codes . "\n");
                return 1;
            }
            fwrite(STDOUT, implode("\n", $made) . "\n" . 'for the set ' . $set . ', a code for each friend (every code holds the whole set); their packs name '
                . psrpt_looks_stamp(hash('sha256', trim((string) $args[1]))) . "\n");
            return 0;
        }
        // Looks by their ids, skins as skin:<id>, skins to choose as credits:<n>, nameplates as plate:<id>,
        // emote packs as emote:<id>, entrances as entrance:<id> (of entrances.json), levels of VacuumAdventure as
        // level:<id> or level:all, levels to choose as levels:<n>
        $known = psrpt_looks_list($dir);
        $known_skins = psrpt_looks_skins_list($dir);
        $known_emotes = psrpt_looks_emotes_list($dir);
        $looks = [];
        $skins = [];
        $emotes = [];
        $plates = [];
        $entrances = [];
        $levels = [];
        $credits = 0;
        $level_credits = 0;
        $known_levels = psrpt_looks_levels_known($dir) + ['all' => 'all'];
        $entrance_data = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'entrances.json'), true);
        $known_entrances = [];
        foreach (is_array($entrance_data) && is_array($entrance_data['entrances'] ?? null) ? $entrance_data['entrances'] : [] as $entry) {
            $entrance = is_array($entry) ? psrpt_looks_id($entry['id'] ?? null) : null;
            if ($entrance !== null && ($entry['earned'] ?? false) !== true) {
                $known_entrances[$entrance] = true;
            }
        }
        foreach (array_slice($args, 2) as $id) {
            $id = (string) $id;
            if (preg_match('/^credits:([1-9][0-9]{0,2})$/', $id, $m)) {
                $credits += (int) $m[1];
            } elseif (strncmp($id, 'skin:', 5) === 0 && isset($known_skins[substr($id, 5)])) {
                $skins[substr($id, 5)] = substr($id, 5);
            } elseif (strncmp($id, 'emote:', 6) === 0 && isset($known_emotes[substr($id, 6)])) {
                $emotes[substr($id, 6)] = substr($id, 6);
            } elseif (strncmp($id, 'plate:', 6) === 0 && (in_array(substr($id, 6), PSRPT_LOOKS_PLATES, true)
                || isset(psrpt_looks_plates_released($dir, psrpt_looks_released($dir))[substr($id, 6)]))) {
                $plates[substr($id, 6)] = substr($id, 6);
            } elseif (strncmp($id, 'entrance:', 9) === 0 && isset($known_entrances[substr($id, 9)])) {
                $entrances[substr($id, 9)] = substr($id, 9);
            } elseif (preg_match('/^levels:([1-9][0-9]{0,2})$/', $id, $m)) {
                $level_credits += (int) $m[1];
            } elseif (strncmp($id, 'level:', 6) === 0 && isset($known_levels[substr($id, 6)])) {
                $levels[substr($id, 6)] = substr($id, 6);
            } elseif (isset($known[$id])) {
                $looks[$id] = $id;
            } else {
                fwrite(STDERR, 'looks.json has no look "' . $id . '" (skins as skin:<id> from skins.json, skins to choose as credits:<n>, emote packs as emote:<id> from emotes.json, nameplates as plate:<id>, entrances as entrance:<id> from entrances.json, VacuumAdventure levels as level:<id> or level:all, levels to choose as levels:<n>, a set as set:<id> alone)' . "\n");
                return 1;
            }
        }
        $code = psrpt_looks_code_create($codes, array_values($looks), trim((string) $args[1]), '', '', array_values($skins), $credits, array_values($emotes),
            array_values($plates), array_values($entrances), array_values($levels), $level_credits, 'hand');
        if ($code === null) {
            fwrite(STDERR, "the code could not be stored in $codes\n");
            return 1;
        }
        fwrite(STDOUT, $code . "\n" . 'for ' . implode(', ', array_merge($looks, array_map(fn ($s) => 'skin ' . $s, $skins), array_map(fn ($e) => 'emotes ' . $e, $emotes),
            array_map(fn ($p) => 'nameplate ' . $p, $plates), array_map(fn ($e) => 'entrance ' . $e, $entrances),
            array_map(fn ($l) => 'level ' . $l, $levels), $credits > 0 ? [$credits . ' skin(s) to choose'] : [], $level_credits > 0 ? [$level_credits . ' level(s) to choose'] : []))
            . '; its packs name ' . psrpt_looks_stamp(hash('sha256', trim((string) $args[1]))) . "\n");
        return 0;
    }
    if ($command === 'find' && count($args) === 2) {
        $found = 0;
        foreach (glob($codes . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
            $record = json_decode((string) @file_get_contents($file), true);
            $order = is_array($record) && is_string($record['order'] ?? null) ? $record['order'] : '';
            if ($order === '' || ($args[1] !== psrpt_looks_stamp($order) && hash('sha256', (string) $args[1]) !== $order)) {
                continue;
            }
            $found++;
            fwrite(STDOUT, $file . "\n    " . implode(', ', array_merge(array_filter((array) ($record['looks'] ?? []), 'is_string'),
                array_map(fn ($e) => 'emotes ' . $e, psrpt_looks_code_emotes($record))))
                . '; made ' . gmdate('Y-m-d H:i', (int) ($record['created'] ?? 0)) . ' UTC; on ' . count((array) ($record['owners'] ?? []))
                . ' installation(s); ' . (is_string($record['mail'] ?? null) ? 'with' : 'without') . ' the mark of its e-mail address; its packs name '
                . psrpt_looks_stamp($order) . "\n");
        }
        fwrite(STDOUT, $found === 0 ? "no code\n" : "deleting a code's file withdraws it\n");
        return $found === 0 ? 1 : 0;
    }
    if ($command === 'mail' && count($args) === 3 && trim((string) $args[1]) !== '') {
        // An order from before the marks: its buyer can then get a new code, and move it, by themselves
        $key = psrpt_looks_setting('PSRPT_LOOKS_MAIL_KEY', PSRPT_LOOKS_MAIL_KEY);
        if ($key === '') {
            fwrite(STDERR, "PSRPT_LOOKS_MAIL_KEY is not set: the key the shop's webhook makes its e-mail marks with\n");
            return 1;
        }
        $address = psrpt_looks_address((string) $args[2]);
        if ($address === null) {
            fwrite(STDERR, "that is not an e-mail address\n");
            return 1;
        }
        $marked = psrpt_looks_code_mark($codes, (string) $args[1], psrpt_looks_mail_mark($key, $address));
        if ($marked === 0) {
            fwrite(STDERR, "no code of that order, nor such a code\n");
            return 1;
        }
        fwrite(STDOUT, "the mark of the address is on $marked code(s) now: its buyer can get a new code and move it by themselves\n");
        return 0;
    }
    if ($command === 'pool' && count($args) === 3 && $args[1] === 'skip' && (int) $args[2] >= 1) {
        // After a restore: ids given after the backup are not in the ledger any more. Ids are given
        // in the file's order, so the next ones are passed over, never to be given twice.
        $lock = psrpt_looks_members_lock($codes);
        $used = psrpt_looks_pool_used($codes);
        $skip = array_slice(array_values(array_filter(array_keys(psrpt_looks_pool($codes)), fn ($id) => !isset($used[$id]))), 0, (int) $args[2]);
        $ok = $lock !== null && (!$skip || @file_put_contents($codes . DIRECTORY_SEPARATOR . 'pool-used.txt', implode("\n", $skip) . "\n", FILE_APPEND) !== false);
        if ($lock !== null) {
            flock($lock, LOCK_UN);
            fclose($lock);
        }
        fwrite($ok ? STDOUT : STDERR, $ok ? count($skip) . " ids passed over\n" : "the ledger could not be written\n");
        return $ok ? 0 : 1;
    }
    if ($command === 'pool' && count($args) === 1) {
        $state = psrpt_looks_pool_state($codes);
        fwrite(STDOUT, psrpt_looks_pool_file($codes) . ': ' . $state['ids'] . ' ids, ' . $state['free'] . ' never given; every id has keys up to '
            . ($state['last'] !== '' ? $state['last'] . ' (until ' . gmdate('Y-m-d', $state['last_exp']) . ' UTC)' : 'no month at all')
            . ($state['waiting'] > 0 ? '; ' . $state['waiting'] . ' place(s) of memberships wait for an id' : '')
            . ($state['short'] ? '; a member got the last key there is' : '') . "\n");
        return 0;
    }
    if (($command === 'member' || $command === 'revoke') && count($args) === 2 && preg_match('/^[0-9a-f]{16}$/', (string) $args[1])) {
        $found = psrpt_looks_member_by_id($codes, (string) $args[1]);
        if ($found === null) {
            fwrite(STDERR, "no membership has the id {$args[1]}\n");
            return 1;
        }
        if ($command === 'revoke') {
            $ids = psrpt_looks_member_revoke($codes, $found[0], time());
            if ($ids === null) {
                fwrite(STDERR, "the membership could not be ended (is PSRPT_SUPPORTER_REVOKED set and writable?)\n");
                return 1;
            }
            fwrite(STDOUT, 'ended; withdrawn: ' . implode(' ', $ids) . "\n");
            $found[1] = psrpt_looks_member_read($codes, $found[0]) ?? $found[1];
        }
        fwrite(STDOUT, psrpt_looks_member_text($found[0], $found[1]));
        return 0;
    }
    if ($command === 'proofkey' && count($args) === 2) {
        // The key that signs ownership proofs, made here: its secret half into the file (never shown),
        // its public half printed, for the apps (PSRPT_PROOF_PUBKEY) and PSRPT_LOOKS_PROOF_KEY to name the file
        $file = (string) $args[1];
        if (file_exists($file)) {
            fwrite(STDERR, "$file exists already; a new key would make every proof given out so far worthless\n");
            return 1;
        }
        if (!function_exists('sodium_crypto_sign_keypair')) {
            fwrite(STDERR, "this PHP has no sodium\n");
            return 1;
        }
        $pair = sodium_crypto_sign_keypair();
        $handle = @fopen($file, 'x');
        if ($handle === false || fwrite($handle, psrpt_looks_b64url(sodium_crypto_sign_secretkey($pair)) . "\n") === false) {
            fwrite(STDERR, "$file cannot be written\n");
            return 1;
        }
        fclose($handle);
        @chmod($file, 0600);
        fwrite(STDOUT, 'public key (PSRPT_PROOF_PUBKEY): ' . psrpt_looks_b64url(sodium_crypto_sign_publickey($pair)) . "\n"
            . "now set PSRPT_LOOKS_PROOF_KEY to $file\n");
        return 0;
    }
    fwrite(STDERR, "usage: php psrpt_looks.php issue <order> <look id> [<look id> ...]\n"
        . "       php psrpt_looks.php find <o-... | order>\n"
        . "       php psrpt_looks.php mail <order | code> <e-mail address of the order>\n"
        . "       php psrpt_looks.php pool [skip <n>]\n"
        . "       php psrpt_looks.php member <supporter id>\n"
        . "       php psrpt_looks.php revoke <supporter id>\n"
        . "       php psrpt_looks.php proofkey <file for the secret key>\n");
    return 2;
}

/**
 * The answer to a redeemed (or moved) code: the installation's list of its codes gets the code, so
 * that it fetches the looks and renews its key later without the code (should this fail, redeeming
 * the code again mends it); then the code's looks, and a membership's key.
 *
 * @return never
 */
function psrpt_looks_redeemed(string $codes, string $owner, string $code_hash, array $looks, string $member, array $record = [], array $skins_released = []): void
{
    if (!psrpt_looks_index_change($codes, $owner, $code_hash)) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be redeemed right now, try again']);
    }
    // Only skins that are out: a code for a look's skin says nothing of it before the look's day
    [$skins, $credits] = psrpt_looks_code_skins($record);
    $skins = array_values(array_filter($skins, fn ($s) => isset($skins_released[$s])));
    $set = psrpt_looks_code_set($record);
    psrpt_looks_answer(200, ['ok' => true, 'looks' => $looks, 'skins' => $skins, 'skin_credits' => $credits,
        'emotes' => psrpt_looks_code_emotes($record), 'plates' => psrpt_looks_code_plates($record), 'entrances' => psrpt_looks_code_entrances($record),
        'proofs' => psrpt_looks_proofs($codes, $owner, $_POST['inst'] ?? null, $skins_released, time())]
        + psrpt_looks_levels_said($record)
        + ($set !== '' && $skins ? ['set' => $set] : [])
        + ($member !== '' ? psrpt_looks_member_key($codes, $member, $owner, true, time(), psrpt_looks_member_after($codes, $owner, $member, time())) : []));
}

/**
 * Redeems a code's file for an installation (redeem with the code, use with a linked purchase): this
 * installation takes one of its places, or has one already. Answers and ends.
 *
 * @return never
 */
function psrpt_looks_take(string $codes, string $file, string $code_hash, string $owner, array $skins_released): void
{
    $locked = psrpt_looks_lock($file, false);
    if ($locked === null) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'this code is not known; check it against the e-mail']);
    }
    [$handle, $record] = $locked;
    if (isset($record['replaced'])) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(410, ['ok' => false, 'code' => 'replaced', 'error' => 'this code was replaced by a new one, sent by e-mail; enter the newest code']);
    }
    $late = psrpt_looks_code_late($record, time());
    if ($late !== null) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(410, $late);
    }
    [$looks, $member] = psrpt_looks_code_holds($codes, $record);
    [$code_skins, $code_credits] = psrpt_looks_code_skins($record);
    $owners = is_array($record['owners'] ?? null) ? array_values(array_filter($record['owners'], 'is_string')) : [];
    if (!$looks && $member === '' && !$code_skins && $code_credits === 0 && !psrpt_looks_code_emotes($record) && !psrpt_looks_code_plates($record)
        && !psrpt_looks_code_entrances($record) && psrpt_looks_code_levels($record) === [[], 0]) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be read right now, try again']);
    }
    $now = time();
    // A gift opened on an installation linked to an e-mail address is kept with that address at once
    $keep = psrpt_looks_keeps($codes, $owner, $record);
    if ($keep !== '') {
        $record['kept'] = $keep;
        $record['kept_at'] = $now;
    }
    if (!in_array($owner, $owners, true)) {
        // A membership of more places (a venue) takes one installation for each
        $most = psrpt_looks_most($codes, $member);
        if (count($owners) >= $most) {
            psrpt_looks_unlock($handle);
            // Movable here when the buyer can prove the order with its e-mail address (move)
            psrpt_looks_answer(403, ['ok' => false, 'code' => 'full',
                'move' => psrpt_looks_mail_setup() !== null && (preg_match('/^[0-9a-f]{64}$/', (string) ($record['mail'] ?? '')) === 1
                    || preg_match('/^[0-9a-f]{64}$/', (string) ($record['kept'] ?? '')) === 1),
                'error' => "this code is already in use on $most computers; it works on no more"]);
        }
        $record['owners'] = array_merge($owners, [$owner]);
        $record['seen'] = [$owner => $now] + psrpt_looks_seen_of($record);
        if (isset($record['batch']) && !isset($record['redeemed'])) {
            $record['redeemed'] = $now; // of a batch: whoever handed them out sees which were used, and when
        }
        if (!psrpt_looks_unlock($handle, $record)) {
            psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be redeemed right now, try again']);
        }
    } elseif (psrpt_looks_seen_stale($record, $owner, $now)) {
        $record['seen'] = [$owner => $now] + psrpt_looks_seen_of($record);
        psrpt_looks_unlock($handle, $record);
    } else {
        psrpt_looks_unlock($handle, $keep !== '' ? $record : null);
    }
    psrpt_looks_redeemed($codes, $owner, $code_hash, $looks, $member, $record, $skins_released);
}

/** What an answer says of a code's levels: nothing for a code that has none. @return array{levels?: list<string>, level_credits?: int} */
function psrpt_looks_levels_said(array $record): array
{
    [$levels, $credits] = psrpt_looks_code_levels($record);
    return $levels || $credits > 0 ? ['levels' => $levels, 'level_credits' => $credits] : [];
}

/** A code's looks (well-formed ids) and its membership's name, or "". @return array{0: list<string>, 1: string} */
function psrpt_looks_code_holds(string $codes, array $record): array
{
    $looks = is_array($record['looks'] ?? null) ? array_values(array_filter($record['looks'], fn ($l) => psrpt_looks_id($l) !== null)) : [];
    $member = is_string($record['member'] ?? null) && psrpt_looks_member_file($codes, $record['member']) !== null ? $record['member'] : '';
    return [$looks, $member];
}

// ------------------------------------------------------------------ purchases linked by e-mail (docs/kofi-link.md)

/** An installation's file next to its index: "<what>" is "link" (the mail mark it is linked to) or "linking" (a number on its way). */
function psrpt_looks_link_file(string $codes, string $owner, string $what): string
{
    return $codes . DIRECTORY_SEPARATOR . 'owners' . DIRECTORY_SEPARATOR . $owner . '.' . $what;
}

/** A number for linking, as kept: a hash of it with the installation and the mail mark, never the number. */
function psrpt_looks_link_hash(string $owner, string $mark, string $number): string
{
    return hash('sha256', 'psrpt-looks-link:' . $owner . ':' . $mark . ':' . $number);
}

/** The mail mark an installation is linked to, or "". */
function psrpt_looks_linked(string $codes, string $owner): string
{
    $kept = json_decode((string) @file_get_contents(psrpt_looks_link_file($codes, $owner, 'link')), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token
    $mark = is_array($kept) && is_string($kept['mark'] ?? null) ? $kept['mark'] : '';
    return preg_match('/^[0-9a-f]{64}$/', $mark) ? $mark : '';
}

/**
 * A gift (a code marked "gift": wrapped for a friend, or given with give) nobody keeps yet, opened on an installation
 * linked to an e-mail address that is not the buyer's: that address's mark, to keep it with ("kept"); "" otherwise.
 */
function psrpt_looks_keeps(string $codes, string $owner, array $record): string
{
    if (!is_int($record['gift'] ?? null) || isset($record['kept'])) {
        return '';
    }
    $mark = psrpt_looks_linked($codes, $owner);
    return $mark !== '' && !psrpt_looks_marked($record, $mark) ? $mark : '';
}

/**
 * Whether a code may be kept with a mark by an installation: it works, nobody keeps it yet, the mark is not its
 * buyer's, and it is a gift ("gift") or this installation opened it (a gift sent by an app before gifts were marked).
 */
function psrpt_looks_keepable(array $record, string $owner, string $mark): bool
{
    $owners = is_array($record['owners'] ?? null) ? $record['owners'] : [];
    return psrpt_looks_live($record) && !isset($record['kept']) && !psrpt_looks_marked($record, $mark)
        && (is_int($record['gift'] ?? null) || in_array($owner, $owners, true));
}

/** Keeps one code (by its hash) with a mark, when it may be (psrpt_looks_keepable()); whether it is kept by it now. */
function psrpt_looks_keep_one(string $codes, string $hash, string $owner, string $mark, int $now): bool
{
    if (!preg_match('/^[0-9a-f]{64}$/', $hash)) {
        return false;
    }
    $locked = psrpt_looks_lock($codes . DIRECTORY_SEPARATOR . $hash . '.json', false);
    if ($locked === null) {
        return false;
    }
    [$handle, $record] = $locked;
    if (psrpt_looks_live($record) && psrpt_looks_kept_by($record, $mark)) {
        psrpt_looks_unlock($handle);
        return true;
    }
    if (!psrpt_looks_keepable($record, $owner, $mark)) {
        psrpt_looks_unlock($handle);
        return false;
    }
    $record['kept'] = $mark;
    $record['kept_at'] = $now;
    return psrpt_looks_unlock($handle, $record);
}

/** Whether the mark is the one a gift is kept with (a friend's, not the buyer's). */
function psrpt_looks_kept_by(array $record, string $mark): bool
{
    return is_string($record['kept'] ?? null) && hash_equals($record['kept'], $mark)
        && !(is_string($record['mail'] ?? null) && hash_equals($record['mail'], $mark));
}

/** The gifts an installation has opened that nobody keeps yet: their code hashes. @return list<string> */
function psrpt_looks_gifts_to_keep(string $codes, string $owner): array
{
    $out = [];
    foreach (psrpt_looks_index($codes, $owner) as $hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $hash . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash from the installation's index
        $owners = is_array($record) && is_array($record['owners'] ?? null) ? $record['owners'] : [];
        if (is_array($record) && psrpt_looks_live($record) && is_int($record['gift'] ?? null) && !isset($record['kept'])
            && in_array($owner, $owners, true)) {
            $out[] = $hash;
        }
    }
    return $out;
}

/** Keeps every gift an installation has opened that nobody keeps yet with the mark it was just linked to. */
function psrpt_looks_keep_gifts(string $codes, string $owner, string $mark, int $now): void
{
    foreach (psrpt_looks_gifts_to_keep($codes, $owner) as $hash) {
        psrpt_looks_keep_one($codes, $hash, $owner, $mark, $now);
    }
}

/**
 * Whether a code carries an e-mail address's mail mark: its order's ("mail", the buyer's), or, for a gift, that of
 * the friend who got it and keeps it with their own address ("kept", docs/kofi-link.md "Gifts kept"). Both may
 * then list it, use it on another device, get it anew (lost) and move it.
 */
function psrpt_looks_marked(array $record, string $mark): bool
{
    foreach (['mail', 'kept'] as $field) {
        if (is_string($record[$field] ?? null) && hash_equals($record[$field], $mark)) {
            return true;
        }
    }
    return false;
}

/** The codes that work and carry a mail mark: their hash => their record (read without a lock, for listing). @return array<string, array> */
function psrpt_looks_codes_of_mark(string $codes, string $mark): array
{
    $out = [];
    foreach (glob($codes . DIRECTORY_SEPARATOR . '*.json') ?: [] as $file) {
        $hash = basename($file, '.json');
        $raw = preg_match('/^[0-9a-f]{64}$/', $hash) ? @file_get_contents($file) : false;
        if (!is_string($raw) || strpos($raw, $mark) === false) {
            continue;
        }
        $record = json_decode($raw, true);
        if (is_array($record) && psrpt_looks_live($record) && psrpt_looks_marked($record, $mark)) {
            $out[$hash] = $record;
        }
    }
    return $out;
}

/**
 * What a linked installation's address bought, newest first, never a code: ref (the first 16 hex
 * digits of the code's hash), looks, skins (released ones), skin_credits, emotes, set (one of a set's codes), member (its tier), used
 * (installations), most, here (this installation has it), given (given away with give), gift (a gift this address
 * keeps, docs/kofi-link.md "Gifts kept").
 */
function psrpt_looks_purchases(string $codes, string $owner, string $mark, array $skins_released): array
{
    $out = [];
    foreach (psrpt_looks_codes_of_mark($codes, $mark) as $hash => $record) {
        [$looks, $member] = psrpt_looks_code_holds($codes, $record);
        [$skins, $credits] = psrpt_looks_code_skins($record);
        // As redeem: a look's skin says nothing of itself before the look's day
        $skins = array_values(array_filter($skins, fn ($s) => isset($skins_released[$s])));
        $emotes = psrpt_looks_code_emotes($record);
        $plates = psrpt_looks_code_plates($record);
        $entrances = psrpt_looks_code_entrances($record);
        if (!$looks && !$skins && $credits === 0 && $member === '' && !$emotes && !$plates && !$entrances && psrpt_looks_code_levels($record) === [[], 0]) {
            continue;
        }
        $owners = is_array($record['owners'] ?? null) ? array_values(array_filter($record['owners'], 'is_string')) : [];
        $paid = $member !== '' ? psrpt_looks_member_read($codes, $member) : null;
        $set = psrpt_looks_code_set($record);
        $out[] = ['ref' => substr($hash, 0, 16), 'looks' => $looks, 'skins' => $skins, 'skin_credits' => $credits, 'emotes' => $emotes,
            'plates' => $plates, 'entrances' => $entrances,
            'used' => count($owners), 'most' => psrpt_looks_most($codes, $member), 'here' => in_array($owner, $owners, true),
            'given' => (is_int($record['given'] ?? null) || isset($record['kept'])) && !psrpt_looks_kept_by($record, $mark), 'at' => (int) ($record['created'] ?? 0)]
            + psrpt_looks_levels_said($record)
            + (psrpt_looks_kept_by($record, $mark) ? ['gift' => true] : [])
            + ($set !== '' && $skins ? ['set' => $set] : [])
            + ($member !== '' ? psrpt_looks_member_says($paid) : []);
    }
    usort($out, fn ($a, $b) => $b['at'] <=> $a['at']);
    return $out;
}

/** A linked purchase's code file by its ref, when it carries the mark; "" when none or more than one. */
function psrpt_looks_ref_file(string $codes, string $mark, $ref): string
{
    if (!is_string($ref) || !preg_match('/^[0-9a-f]{16}$/', $ref)) {
        return '';
    }
    $files = glob($codes . DIRECTORY_SEPARATOR . $ref . '*.json') ?: [];
    if (count($files) !== 1 || !preg_match('/^[0-9a-f]{64}$/', basename($files[0], '.json'))) {
        return '';
    }
    $record = json_decode((string) @file_get_contents($files[0]), true);
    return is_array($record) && psrpt_looks_marked($record, $mark) ? $files[0] : '';
}

/** For purchases, use, give: the installation and the mark it is linked to, or the answer (400, 404 "not_linked"). @return array{0: string, 1: string} */
function psrpt_looks_link_ready(string $codes): array
{
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $mark = psrpt_looks_linked($codes, $owner);
    if ($mark === '') {
        psrpt_looks_answer(404, ['ok' => false, 'code' => 'not_linked', 'error' => 'this installation is linked to no e-mail address']);
    }
    return [$owner, $mark];
}

// ------------------------------------------------------------------ ownership proofs

/**
 * The key that signs ownership proofs: the file PSRPT_LOOKS_PROOF_KEY names, which holds the 64-byte
 * secret key of sodium's crypto_sign as base64url (made on the server with "php psrpt_looks.php
 * proofkey <file>"; its public half is built into the apps). It signs proofs and nothing else: no
 * supporter key, no skin file. null without one: then no proofs are given out.
 */
function psrpt_looks_proof_secret(): ?string
{
    $file = psrpt_looks_setting('PSRPT_LOOKS_PROOF_KEY', '');
    if ($file === '' || !function_exists('sodium_crypto_sign_detached')) {
        return null;
    }
    $raw = psrpt_looks_b64(trim((string) @file_get_contents($file))); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the server's own setting, never the caller's text
    return $raw !== null && strlen($raw) === SODIUM_CRYPTO_SIGN_SECRETKEYBYTES ? $raw : null;
}

function psrpt_looks_b64url(string $raw): string
{
    return rtrim(strtr(base64_encode($raw), '+/', '-_'), '=');
}

/** An installation's public key as the app sends it (base64url of 32 bytes); null otherwise. */
function psrpt_looks_inst($text): ?string
{
    if (!is_string($text) || strlen($text) !== 43) {
        return null;
    }
    $raw = psrpt_looks_b64($text);
    return $raw !== null && strlen($raw) === 32 ? $text : null;
}

/**
 * Whether proofs for this owner token may name this installation key: the first one it sent stays
 * its own (owners/<owner>.inst), so that a token passed on cannot sign up other installations.
 */
function psrpt_looks_inst_bind(string $codes, string $owner, string $inst): bool
{
    $dir = $codes . DIRECTORY_SEPARATOR . 'owners';
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return false;
    }
    $file = $dir . DIRECTORY_SEPARATOR . $owner . '.inst';
    $kept = trim((string) @file_get_contents($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    if ($kept === '') {
        $handle = @fopen($file, 'x'); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - as above
        if ($handle === false) {
            // Another request was first: what it kept counts
            return hash_equals(trim((string) @file_get_contents($file)), $inst); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - as above
        }
        $ok = fwrite($handle, $inst) === strlen($inst);
        fclose($handle);
        return $ok;
    }
    return hash_equals($kept, $inst);
}

/**
 * What an installation owns now: the looks, the released skins and the emote packs of its live codes.
 *
 * @return array{0: list<string>, 1: list<string>, 2: list<string>}
 */
function psrpt_looks_owned(string $codes, string $owner, array $skins_released): array
{
    $looks = [];
    $skins = [];
    $emotes = [];
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 64 hex digits (psrpt_looks_index()), in the codes folder
        if (!is_array($record) || !psrpt_looks_live($record) || !in_array($owner, is_array($record['owners'] ?? null) ? $record['owners'] : [], true)) {
            continue;
        }
        foreach (psrpt_looks_code_holds($codes, $record)[0] as $look) {
            $looks[$look] = $look;
        }
        foreach (psrpt_looks_code_skins($record)[0] as $skin) {
            if (isset($skins_released[$skin])) {
                $skins[$skin] = $skin;
            }
        }
        foreach (psrpt_looks_code_emotes($record) as $pack) {
            $emotes[$pack] = $pack;
        }
    }
    return [array_values($looks), array_values($skins), array_values($emotes)];
}

/** The nameplates of an installation's live codes. @return list<string> */
function psrpt_looks_owned_plates(string $codes, string $owner): array
{
    $plates = [];
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 64 hex digits (psrpt_looks_index()), in the codes folder
        if (!is_array($record) || !psrpt_looks_live($record) || !in_array($owner, is_array($record['owners'] ?? null) ? $record['owners'] : [], true)) {
            continue;
        }
        foreach (psrpt_looks_code_plates($record) as $plate) {
            $plates[$plate] = $plate;
        }
    }
    return array_values($plates);
}

/** The entrances of an installation's live codes (docs/entrances.md). @return list<string> */
function psrpt_looks_owned_entrances(string $codes, string $owner): array
{
    $entrances = [];
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 64 hex digits (psrpt_looks_index()), in the codes folder
        if (!is_array($record) || !psrpt_looks_live($record) || !in_array($owner, is_array($record['owners'] ?? null) ? $record['owners'] : [], true)) {
            continue;
        }
        foreach (psrpt_looks_code_entrances($record) as $entrance) {
            // Pop in is everybody's: never an entrance to prove
            if ($entrance !== 'hello' && strlen($entrance) <= 32) {
                $entrances[$entrance] = $entrance;
            }
        }
    }
    return array_values($entrances);
}

/**
 * What an installation's live codes hold of VacuumAdventure: the levels, how many it may still choose, whether one of the codes is
 * a membership's, and the code a level is chosen with ('' for none).
 *
 * @return array{0: list<string>, 1: int, 2: bool, 3: string}
 */
function psrpt_looks_owned_levels(string $codes, string $owner, int $now = 0): array
{
    $levels = [];
    $credits = 0;
    $member = false;
    $from = '';
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 64 hex digits (psrpt_looks_index()), in the codes folder
        if (!is_array($record) || !psrpt_looks_live($record) || !in_array($owner, is_array($record['owners'] ?? null) ? $record['owners'] : [], true)) {
            continue;
        }
        if ($now > 0) {
            psrpt_looks_seen_touch($codes, $code_hash, $record, $owner, $now);
        }
        [$here, $some] = psrpt_looks_code_levels($record);
        foreach ($here as $level) {
            $levels[$level] = $level;
        }
        $credits += $some;
        $from = $from === '' && $some > 0 ? $code_hash : $from;
        $member = $member || is_string($record['member'] ?? null);
    }
    return [array_values($levels), $credits, $member, $from];
}

/**
 * The answer to levels and choose_level: what the installation has of VacuumAdventure, with a proof for each level.
 *
 * @return never
 */
function psrpt_looks_levels_answer(string $codes, string $owner, $inst, array $skins_released): void
{
    [$levels, $credits, $member] = psrpt_looks_owned_levels($codes, $owner, time());
    psrpt_looks_answer(200, ['ok' => true, 'levels' => $levels, 'level_credits' => $credits, 'member' => $member,
        'proofs' => psrpt_looks_proofs($codes, $owner, $inst, $skins_released, time())]);
}

/**
 * One signed proof for each skin, look, emote pack, nameplate, entrance and level the installation owns: "psrpt-o1.<payload>.<signature>",
 * the payload {"v":1,"inst":"<its key>","item":"skin:<id>"|"look:<id>"|"emote:<id>"|"plate:<id>"|"entrance:<id>"|"level:<id>","iat":<now>,"exp":<until>}
 * (coplay's ownership.h checks it, offline, by the public key built into the apps). None without a
 * proof key, without an installation key, or for a token whose installation key is another.
 *
 * With a supporter key that is valid now ($supporter, psrpt_looks_supporter()'s answer), also the
 * proof "supporter:project", until the key runs out: a guest shows it to a host for the heart next
 * to its name, instead of the key, which opens the relay, the room links and the looks and so never
 * goes to another player. It names no id of the key's. A supporter has every emote pack, nameplate and
 * entrance but Kindred's: a host takes that from the supporter's proof, so there is no "emote:", "plate:"
 * or "entrance:" proof for what a code does not hold.
 *
 * @return list<string>
 */
function psrpt_looks_proofs(string $codes, string $owner, $inst_text, array $skins_released, int $now, ?array $supporter = null): array
{
    $secret = psrpt_looks_proof_secret();
    $inst = psrpt_looks_inst($inst_text);
    if ($secret === null || $inst === null || !psrpt_looks_inst_bind($codes, $owner, $inst)) {
        return [];
    }
    [$looks, $skins, $emotes] = psrpt_looks_owned($codes, $owner, $skins_released);
    $plates = psrpt_looks_owned_plates($codes, $owner);
    $entrances = psrpt_looks_owned_entrances($codes, $owner);
    $until = $now + PSRPT_LOOKS_PROOF_DAYS * 86400;
    $items = [];
    foreach (array_merge(array_map(fn ($s) => 'skin:' . $s, $skins), array_map(fn ($l) => 'look:' . $l, $looks),
        array_map(fn ($e) => 'emote:' . $e, $emotes), array_map(fn ($p) => 'plate:' . $p, $plates),
        array_map(fn ($e) => 'entrance:' . $e, $entrances), array_map(fn ($l) => 'level:' . $l, psrpt_looks_owned_levels($codes, $owner)[0])) as $item) {
        $items[] = [$item, $until];
    }
    if ($supporter !== null && isset($supporter['exp']) && (int) $supporter['exp'] > $now) {
        $items[] = ['supporter:project', min($until, (int) $supporter['exp'])];
    }
    $proofs = [];
    foreach ($items as [$item, $exp]) {
        $payload = '{"v":1,"inst":"' . $inst . '","item":"' . $item . '","iat":' . $now . ',"exp":' . $exp . '}';
        $proofs[] = 'psrpt-o1.' . psrpt_looks_b64url($payload) . '.' . psrpt_looks_b64url(sodium_crypto_sign_detached($payload, $secret));
    }
    return $proofs;
}

// ------------------------------------------------------------------ Bring your friends (docs/friends.md)

/**
 * The invites' folder: o-<owner hash>.json (one's invite code, the friends who vouched, the reward),
 * r-<code>.json (whose code it is), vouched/<hash> (an installation that vouched, once in its life),
 * salt (the key of the networks' hashes). Never the address, never who the friends are.
 */
function psrpt_looks_invites_dir(string $codes): ?string
{
    $dir = $codes . DIRECTORY_SEPARATOR . 'invites';
    if (!is_dir($dir . DIRECTORY_SEPARATOR . 'vouched') && !@mkdir($dir . DIRECTORY_SEPARATOR . 'vouched', 0700, true)
        && !is_dir($dir . DIRECTORY_SEPARATOR . 'vouched')) {
        return null;
    }
    psrpt_looks_deny($dir);
    return $dir;
}

/** An invite code as the apps carry it: 10 of 2-9 and a-z without i, l, o; or null. */
function psrpt_looks_invite_id($text): ?string
{
    return is_string($text) && preg_match('/^[2-9a-hjkmnp-z]{10}$/', $text) ? $text : null;
}

/** The caller's network as a keyed hash (an IPv4 address's /24, an IPv6 address's /48), or "" when it has none. */
function psrpt_looks_network(string $dir): string
{
    $address = '';
    $header = psrpt_looks_setting('PSRPT_LOOKS_CLIENT_HEADER', PSRPT_LOOKS_CLIENT_HEADER);
    if ($header !== '') {
        $passed = $_SERVER['HTTP_' . strtoupper(str_replace('-', '_', $header))] ?? '';
        $list = explode(',', is_string($passed) ? $passed : '');
        $address = trim((string) end($list));
    }
    if (filter_var($address, FILTER_VALIDATE_IP) === false) {
        $address = (string) ($_SERVER['REMOTE_ADDR'] ?? '');
    }
    $raw = filter_var($address, FILTER_VALIDATE_IP) !== false ? (string) inet_pton($address) : '';
    if ($raw === '') {
        return '';
    }
    $net = strlen($raw) === 4 ? substr($raw, 0, 3) : substr($raw, 0, 6);
    $salt_file = $dir . DIRECTORY_SEPARATOR . 'salt';
    $salt = (string) @file_get_contents($salt_file);
    if (strlen($salt) !== 64) {
        $salt = bin2hex(random_bytes(32));
        $handle = @fopen($salt_file, 'x');
        if ($handle !== false) {
            fwrite($handle, $salt);
            fclose($handle);
        }
        $salt = (string) @file_get_contents($salt_file);
    }
    return strlen($salt) === 64 ? hash_hmac('sha256', $net, $salt) : '';
}

/**
 * One's Bring your friends: one's invite code (made the first time), how many new friends have
 * vouched, and the Kindred set's code once it is one's. Null when it cannot be kept.
 *
 * @return array{r: string, friends: int, rewarded: bool, code?: string}|null
 */
function psrpt_looks_invite(string $codes, string $owner): ?array
{
    $dir = psrpt_looks_invites_dir($codes);
    if ($dir === null) {
        return null;
    }
    $locked = psrpt_looks_lock($dir . DIRECTORY_SEPARATOR . 'o-' . $owner . '.json', true);
    if ($locked === null) {
        return null;
    }
    [$handle, $record] = $locked;
    $r = psrpt_looks_invite_id($record['r'] ?? null);
    $changed = null;
    if ($r === null) {
        $letters = '23456789abcdefghjkmnpqrstuvwxyz';
        for ($try = 0; $try < 5 && $r === null; $try++) {
            $make = '';
            for ($i = 0; $i < 10; $i++) {
                $make .= $letters[random_int(0, strlen($letters) - 1)];
            }
            $claim = @fopen($dir . DIRECTORY_SEPARATOR . 'r-' . $make . '.json', 'x');
            if ($claim === false) {
                continue;
            }
            fwrite($claim, (string) json_encode(['owner' => $owner]));
            fclose($claim);
            $r = $make;
        }
        if ($r === null) {
            psrpt_looks_unlock($handle);
            return null;
        }
        $changed = $record = ['r' => $r, 'made' => time(), 'vouches' => []];
    }
    psrpt_looks_unlock($handle, $changed);
    $vouches = is_array($record['vouches'] ?? null) ? count($record['vouches']) : 0;
    $friends = max($vouches, is_int($record['friends'] ?? null) ? $record['friends'] : 0);
    $code = is_string($record['code'] ?? null) ? $record['code'] : '';
    return ['r' => $r, 'friends' => min($friends, PSRPT_LOOKS_INVITE_FRIENDS), 'rewarded' => $code !== ''] + ($code !== '' ? ['code' => $code] : []);
}

/** What the new friend's installation signs for a vouch: the words and the invite code. */
function psrpt_looks_vouch_words(string $r): string
{
    return 'psrpt-vouch1 ' . $r;
}

/**
 * An invite's vouches with the network of each one older than PSRPT_LOOKS_VOUCH_NETWORK_DAYS forgotten: its hash
 * goes, its day stays, and one vouch of each forgotten network that no newer vouch shares keeps counting as a
 * network of its own ("x").
 *
 * @param list<array<string, mixed>> $vouches
 * @return list<array<string, mixed>>
 */
function psrpt_looks_vouches_forget(array $vouches, int $now): array
{
    $cut = gmdate('Y-m-d', $now - PSRPT_LOOKS_VOUCH_NETWORK_DAYS * 86400);
    $kept = [];
    foreach ($vouches as $vouch) {
        $net = (string) ($vouch['n'] ?? '');
        if ($net !== '' && (string) ($vouch['d'] ?? '') >= $cut) {
            $kept[$net] = true;
        }
    }
    $counted = [];
    foreach ($vouches as $i => $vouch) {
        $net = (string) ($vouch['n'] ?? '');
        if ($net === '' || (string) ($vouch['d'] ?? '') >= $cut) {
            continue;
        }
        $vouches[$i] = ['n' => '', 'd' => (string) ($vouch['d'] ?? '')] + (!isset($kept[$net]) && !isset($counted[$net]) ? ['x' => 1] : []);
        $counted[$net] = true;
    }
    return array_values($vouches);
}

/** How many networks an invite's vouches came from: those still known, and one for each forgotten one that counted. */
function psrpt_looks_vouch_networks(array $vouches): int
{
    $known = array_filter(array_map(fn ($v) => is_array($v) ? (string) ($v['n'] ?? '') : '', $vouches), fn ($n) => $n !== '');
    return count(array_unique($known)) + count(array_filter($vouches, fn ($v) => is_array($v) && ($v['x'] ?? 0) === 1));
}

/**
 * Forgets the old vouches' networks in every invite not rewarded yet (psrpt_looks_vouches_forget()), at most once
 * a day: on the day's first invite or vouch request, so that an invite nobody vouches for again forgets them too.
 */
function psrpt_looks_invites_sweep(string $codes, int $now): void
{
    $dir = psrpt_looks_invites_dir($codes);
    if ($dir === null) {
        return;
    }
    $today = gmdate('Y-m-d', $now);
    $mark = @fopen($dir . DIRECTORY_SEPARATOR . 'swept', 'c+');
    if ($mark === false || !flock($mark, LOCK_EX | LOCK_NB)) {
        if ($mark !== false) {
            fclose($mark);
        }
        return;
    }
    if (trim((string) stream_get_contents($mark)) !== $today) {
        foreach (glob($dir . DIRECTORY_SEPARATOR . 'o-*.json') ?: [] as $file) {
            $locked = psrpt_looks_lock($file, false);
            if ($locked === null) {
                continue;
            }
            [$handle, $record] = $locked;
            $vouches = is_array($record['vouches'] ?? null) ? array_values(array_filter($record['vouches'], 'is_array')) : [];
            $forgot = psrpt_looks_vouches_forget($vouches, $now);
            psrpt_looks_unlock($handle, !is_string($record['code'] ?? null) && $forgot !== $vouches ? ['vouches' => $forgot] + $record : null);
        }
        ftruncate($mark, 0);
        rewind($mark);
        fwrite($mark, $today);
        fflush($mark);
    }
    flock($mark, LOCK_UN);
    fclose($mark);
}

/**
 * A new friend's installation vouches for the one whose invite code it carries: it has played 20
 * minutes with them. Each installation once in its life, never the inviter's own; the third from at
 * least two networks over at least two days gives the inviter the Kindred set (a code linked to
 * them). Gives [status, answer].
 *
 * @return array{0: int, 1: array<string, mixed>}
 */
function psrpt_looks_vouch(string $codes, string $r, string $inst, string $sig, string $network, int $now): array
{
    $dir = psrpt_looks_invites_dir($codes);
    if ($dir === null) {
        return [503, ['ok' => false, 'error' => 'invites cannot be kept right now, try again']];
    }
    $raw_sig = psrpt_looks_b64($sig);
    $raw_inst = psrpt_looks_b64($inst);
    if ($raw_sig === null || strlen($raw_sig) !== 64 || $raw_inst === null || strlen($raw_inst) !== 32
        || !sodium_crypto_sign_verify_detached($raw_sig, psrpt_looks_vouch_words($r), $raw_inst)) {
        return [400, ['ok' => false, 'error' => 'not signed by this installation']];
    }
    $whose = json_decode((string) @file_get_contents($dir . DIRECTORY_SEPARATOR . 'r-' . $r . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 10 letters of psrpt_looks_invite_id()
    $owner = is_array($whose) && is_string($whose['owner'] ?? null) && preg_match('/^[0-9a-f]{64}$/', $whose['owner']) ? $whose['owner'] : null;
    if ($owner === null) {
        return [404, ['ok' => false, 'code' => 'unknown', 'error' => 'no such invite']];
    }
    // Never the inviter's own installation
    $own = (string) @file_get_contents($codes . DIRECTORY_SEPARATOR . 'owners' . DIRECTORY_SEPARATOR . $owner . '.inst'); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - a sha256 hash read from the invite's own file
    if ($own !== '' && hash_equals($own, $inst)) {
        return [403, ['ok' => false, 'code' => 'own', 'error' => 'one cannot vouch for oneself']];
    }
    if ($network === '' || !psrpt_looks_limit($codes, 'vouch:' . $network, PSRPT_LOOKS_VOUCHES_PER_DAY, $now)) {
        return [429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'enough for today; try again tomorrow']];
    }
    // Once in an installation's life, for whoever it was
    $seen = $dir . DIRECTORY_SEPARATOR . 'vouched' . DIRECTORY_SEPARATOR . hash('sha256', 'psrpt-vouch:' . $inst);
    $mark = @fopen($seen, 'x');
    if ($mark === false) {
        return [409, ['ok' => false, 'code' => 'already', 'error' => 'this installation has vouched already']];
    }
    fclose($mark);
    $locked = psrpt_looks_lock($dir . DIRECTORY_SEPARATOR . 'o-' . $owner . '.json', false);
    if ($locked === null) {
        @unlink($seen);
        return [503, ['ok' => false, 'error' => 'invites cannot be kept right now, try again']];
    }
    [$handle, $record] = $locked;
    if (is_string($record['code'] ?? null)) {
        psrpt_looks_unlock($handle);
        return [200, ['ok' => true, 'done' => true]];
    }
    $vouches = psrpt_looks_vouches_forget(is_array($record['vouches'] ?? null) ? array_values(array_filter($record['vouches'], 'is_array')) : [], $now);
    $vouches[] = ['n' => $network, 'd' => gmdate('Y-m-d', $now)];
    $record['vouches'] = $vouches;
    $networks = psrpt_looks_vouch_networks($vouches);
    $days = count(array_unique(array_map(fn ($v) => (string) ($v['d'] ?? ''), $vouches)));
    if (count($vouches) >= PSRPT_LOOKS_INVITE_FRIENDS && $networks >= PSRPT_LOOKS_INVITE_NETWORKS && $days >= PSRPT_LOOKS_INVITE_DAYS) {
        $code = psrpt_looks_code_create_set($codes, 'kindred:' . $owner, PSRPT_LOOKS_KINDRED, [$owner]);
        if ($code !== null && psrpt_looks_index_change($codes, $owner, hash('sha256', $code))) {
            // Given: of the friends nothing stays but how many they were
            $record = ['r' => $record['r'] ?? '', 'made' => $record['made'] ?? $now, 'friends' => count($vouches), 'code' => $code, 'rewarded' => $now];
        }
    }
    psrpt_looks_unlock($handle, $record);
    return [200, ['ok' => true, 'done' => isset($record['code'])]];
}

// ------------------------------------------------------------------ the request

// Another file of the project's own may use the functions above: the Ko-fi webhook of the
// project's shop makes the codes for the looks bought there. It defines PSRPT_LOOKS_LIBRARY first.
if (defined('PSRPT_LOOKS_LIBRARY')) {
    return;
}
if (PHP_SAPI === 'cli') {
    exit(psrpt_looks_cli(array_slice((array) ($_SERVER['argv'] ?? []), 1)));
}
// Web pages have no business here but the page for web browsers, for the skins of its players
// (PSRPT_LOOKS_ORIGINS): the list, a skin's file, a look's preview and shows (its shop), redeem, peek, choose,
// renew, the linked purchases and the proofs (a supporter's, for the heart in a session). The app sends no Origin.
if (isset($_SERVER['HTTP_ORIGIN'])) {
    $origin = (string) $_SERVER['HTTP_ORIGIN'];
    $allowed = false;
    foreach (explode(',', psrpt_looks_setting('PSRPT_LOOKS_ORIGINS', PSRPT_LOOKS_ORIGINS)) as $page) {
        $page = rtrim(trim($page), '/');
        $allowed = $allowed || ($page !== '' && strcasecmp($page, $origin) === 0 && preg_match('#^https?://[A-Za-z0-9.:\[\]-]+$#', $origin));
    }
    $what = ($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'POST' ? (string) ($_POST['action'] ?? '') : (isset($_GET['preview']) ? 'preview' : 'list');
    if (!$allowed || !in_array($what, ['list', 'preview', 'redeem', 'peek', 'choose', 'renew', 'link', 'link_confirm', 'purchases', 'keep', 'use', 'give', 'gift', 'unlink', 'proof',
        'invite', 'vouch'], true)) {
        psrpt_looks_answer(403, ['ok' => false, 'error' => 'the looks are for the app, not for web pages']);
    }
    $GLOBALS['psrpt_looks_cors'] = $origin;
}
$dir = psrpt_looks_setting('PSRPT_LOOKS_DIR', PSRPT_LOOKS_DIR);
if ($dir === '' || !is_dir($dir)) {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'this server has no looks']);
}
// Never served, should the folder end up under the web root after all
psrpt_looks_deny($dir);
$released = psrpt_looks_released($dir);
$skins_released = psrpt_looks_skins_released($dir, $released);
$sets_released = psrpt_looks_sets_released($dir, $skins_released);

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
if ($method !== 'POST') {
    if (($_GET['v'] ?? '1') !== '1') {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'these looks only know version 1 of the protocol']);
    }
    if (isset($_GET['preview'])) {
        $id = psrpt_looks_id($_GET['preview']);
        if ($id === null || !isset($released[$id]) || !$released[$id]['preview']) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such preview']);
        }
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.jpg';
        $type = 'image/jpeg';
        if (isset($_GET['show'])) {
            // More of it for the shop: one of what the list says it shows
            $show = is_string($_GET['show']) ? $_GET['show'] : '';
            if (!in_array($show, $released[$id]['shows'] ?? [], true)) {
                psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such preview']);
            }
            $file = psrpt_looks_show_file($dir, $id, $show);
            $type = psrpt_looks_show_heard($show) ? 'audio/mpeg' : 'image/jpeg';
        }
        psrpt_looks_cors_header();
        header('Content-Type: ' . $type);
        header('Content-Length: ' . (string) filesize($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in looks.json, and a show of PSRPT_LOOKS_SHOWS, under basename()
        header('Cache-Control: public, max-age=86400');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in looks.json, under basename()
        exit;
    }
    if (isset($_GET['skin'])) {
        // A released skin's file, to anybody: it travels to everybody in a session anyway
        $id = psrpt_looks_id($_GET['skin']);
        if ($id === null || !isset($skins_released[$id])) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such skin']);
        }
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptskin';
        psrpt_looks_cors_header();
        header('Content-Type: application/octet-stream');
        header('Content-Length: ' . (string) filesize($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in skins.json, under basename()
        header('Cache-Control: public, max-age=3600');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in skins.json, under basename()
        exit;
    }
    if (isset($_GET['emote'])) {
        // A released emote pack's file, to anybody: everybody in a session draws the emotes sent there
        $id = psrpt_looks_id($_GET['emote']);
        $emotes = psrpt_looks_emotes_list($dir);
        if ($id === null || !isset($emotes[$id]['size'])) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such emote pack']);
        }
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptemote';
        psrpt_looks_cors_header();
        header('Content-Type: application/octet-stream');
        header('Content-Length: ' . (string) filesize($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in emotes.json, under basename()
        header('Cache-Control: public, max-age=3600');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in emotes.json, under basename()
        exit;
    }
    if (isset($_GET['plate'])) {
        // A released nameplate's pictures (coplay/nameplateart.h), to anybody: everybody draws everybody's
        // nameplate; "part" base (a still and a small sheet) or large (a large sheet, for the big views)
        $id = psrpt_looks_plate_id($_GET['plate']);
        $part = ($_GET['part'] ?? 'base') === 'large' ? 'large' : 'base';
        $plates = $id !== null ? psrpt_looks_plates_released($dir, $released) : [];
        $file = $id !== null ? $dir . DIRECTORY_SEPARATOR . basename($id) . ($part === 'large' ? '.large' : '') . '.psrptplate' : '';
        if ($id === null || !isset($plates[$id]['art']) || !is_file($file)) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such nameplate picture']);
        }
        psrpt_looks_cors_header();
        header('Content-Type: application/octet-stream');
        header('Content-Length: ' . (string) filesize($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, released in plates.json, under basename()
        header('Cache-Control: public, max-age=3600');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, released in plates.json, under basename()
        exit;
    }
    if (isset($_GET['entrance'])) {
        // A released entrance's file, to anybody: everybody in a session sees whoever arrives in it
        $id = psrpt_looks_id($_GET['entrance']);
        $entrances = psrpt_looks_entrances_list($dir, $released);
        if ($id === null || !isset($entrances[$id]['size'])) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such entrance']);
        }
        $file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptentrance';
        psrpt_looks_cors_header();
        header('Content-Type: application/octet-stream');
        header('Content-Length: ' . (string) filesize($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in entrances.json, under basename()
        header('Cache-Control: public, max-age=3600');
        header('X-Content-Type-Options: nosniff');
        header("Content-Security-Policy: default-src 'none'");
        readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in entrances.json, under basename()
        exit;
    }
    if (isset($_GET['levels'])) {
        // TikNova's levels of VacuumAdventure for one version of the game: which there are, signed, for the app to compare its own with
        $folder = psrpt_looks_levels_dir($dir, $_GET['levels']);
        $signed = $folder !== null ? psrpt_looks_levels_signed($folder) : null;
        if ($signed === null) {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'there are no levels for this version']);
        }
        psrpt_looks_level_count($dir, 'list', time());
        psrpt_looks_answer(200, ['ok' => true, 'levels' => $signed]);
    }
    // The next look: its day, its hint and its tease, nothing that names it (psrpt_looks_next())
    $next = psrpt_looks_next($dir);
    $memberships = psrpt_looks_memberships_list($dir);
    psrpt_looks_answer(200, ['ok' => true, 'looks' => array_values($released), 'skins' => array_values($skins_released),
        'emotes' => array_values(psrpt_looks_emotes_list($dir)), 'plates' => array_values(psrpt_looks_plates_released($dir, $released)),
        'entrances' => array_values(psrpt_looks_entrances_list($dir, $released))]
        + ($sets_released ? ['sets' => array_values($sets_released)] : [])
        + ($memberships ? ['memberships' => $memberships] : [])
        + ($next !== null ? ['next' => $next] : []));
}

if (($_POST['v'] ?? '') !== '1') {
    psrpt_looks_answer(400, ['ok' => false, 'error' => 'these looks only know version 1 of the protocol']);
}
$action = $_POST['action'] ?? '';
$codes = psrpt_looks_codes_dir($dir);

if ($action === 'redeem') {
    // A code from a Ko-fi order, for this installation: up to PSRPT_LOOKS_OWNERS_PER_CODE of them.
    // Guessing is no way in: 80 bits a code, and the edge's limit per address in front.
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    psrpt_looks_take($codes, psrpt_looks_code_file($codes, $code), hash('sha256', $code), $owner, $skins_released);
}

if ($action === 'peek') {
    // What a code holds, without redeeming it: for a gift, so that the giver's app checks the code
    // before it goes to a friend. Only to whoever has the code, as redeem; nothing is written.
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    $locked = psrpt_looks_lock(psrpt_looks_code_file($codes, $code), false);
    if ($locked === null) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'this code is not known; check it against the e-mail']);
    }
    [$handle, $record] = $locked;
    psrpt_looks_unlock($handle);
    if (isset($record['replaced'])) {
        psrpt_looks_answer(410, ['ok' => false, 'code' => 'replaced', 'error' => 'this code was replaced by a new one, sent by e-mail; enter the newest code']);
    }
    $late = psrpt_looks_code_late($record, time());
    if ($late !== null) {
        psrpt_looks_answer(410, $late);
    }
    [$looks, $member] = psrpt_looks_code_holds($codes, $record);
    [$code_skins, $code_credits] = psrpt_looks_code_skins($record);
    $owners = is_array($record['owners'] ?? null) ? array_values(array_filter($record['owners'], 'is_string')) : [];
    // As redeem: a look's skin says nothing of itself before the look's day
    $code_skins = array_values(array_filter($code_skins, fn ($s) => isset($skins_released[$s])));
    $paid = $member !== '' ? psrpt_looks_member_read($codes, $member) : null;
    // One of a set's codes: a gift of matching skins names its set (once its skins are out)
    $set = psrpt_looks_code_set($record);
    psrpt_looks_answer(200, ['ok' => true, 'looks' => $looks, 'skins' => $code_skins, 'skin_credits' => $code_credits,
        'emotes' => psrpt_looks_code_emotes($record), 'plates' => psrpt_looks_code_plates($record), 'entrances' => psrpt_looks_code_entrances($record),
        'used' => count($owners), 'most' => psrpt_looks_most($codes, $member)]
        + psrpt_looks_levels_said($record)
        + ($set !== '' && $code_skins ? ['set' => $set] : [])
        + ($member !== '' ? psrpt_looks_member_says($paid) : []));
}

if ($action === 'choose') {
    // One of the code's skin credits (a pack of skins of the buyer's choice) spent on a skin: only on a
    // released one it does not cover yet, under the code's lock, for good and for all its installations
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    // The code, or for a linked installation a purchase's ref (docs/kofi-link.md: used there without its code)
    $code = psrpt_looks_code($_POST['code'] ?? null);
    $code_file = $code !== null ? psrpt_looks_code_file($codes, $code) : '';
    if ($code === null && isset($_POST['ref'])) {
        [, $mark] = psrpt_looks_link_ready($codes);
        $code_file = psrpt_looks_ref_file($codes, $mark, $_POST['ref']);
        if ($code_file === '') {
            psrpt_looks_answer(404, ['ok' => false, 'error' => 'this purchase is not known']);
        }
    }
    if ($code_file === '') {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    $skin = psrpt_looks_id($_POST['skin'] ?? null);
    if ($skin === null || !isset($skins_released[$skin])) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such skin']);
    }
    // A matching skin comes only with its set: a code for each friend
    if (isset($skins_released[$skin]['set'])) {
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'set', 'error' => 'this skin comes only with its set of matching skins']);
    }
    // An earned skin (Kindred) is never sold, nor chosen with credits
    if (!empty($skins_released[$skin]['earned'])) {
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'earned', 'error' => 'this skin is earned, never sold: bring three friends']);
    }
    $code_hash = basename($code_file, '.json');
    if (!psrpt_looks_limit($codes, 'choose:' . $code_hash, max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_CHOOSE_PER_DAY', (string) PSRPT_LOOKS_CHOOSE_PER_DAY)), time())) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'this code chose enough skins for today; try again tomorrow']);
    }
    $locked = psrpt_looks_lock($code_file, false);
    if ($locked === null) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'this code is not known; check it against the e-mail']);
    }
    [$handle, $record] = $locked;
    $owners = is_array($record['owners'] ?? null) ? $record['owners'] : [];
    if (!psrpt_looks_live($record) || !in_array($owner, $owners, true)) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'not_redeemed', 'error' => 'redeem this code in this app first']);
    }
    [$code_skins, $code_credits] = psrpt_looks_code_skins($record);
    if (in_array($skin, $code_skins, true)) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(409, ['ok' => false, 'code' => 'covered', 'error' => 'this code has this skin already']);
    }
    if ($code_credits < 1) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'none', 'error' => 'this code has no skins left to choose']);
    }
    $record['skins'] = array_merge($code_skins, [$skin]);
    $record['skin_credits'] = $code_credits - 1;
    if (!psrpt_looks_unlock($handle, $record)) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this skin cannot be chosen right now, try again']);
    }
    [$looks, $member] = psrpt_looks_code_holds($codes, $record);
    psrpt_looks_redeemed($codes, $owner, $code_hash, $looks, $member, $record, $skins_released);
}

if ($action === 'renew') {
    // The installation's supporter key from a membership it redeemed a code of: the app asks while
    // its key runs out within days, and keeps the old one when the membership has ended
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $best = null;
    foreach (psrpt_looks_index($codes, $owner) as $code_hash) {
        $record = json_decode((string) @file_get_contents($codes . DIRECTORY_SEPARATOR . $code_hash . '.json'), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - 64 hex digits (psrpt_looks_index()), in the codes folder
        $member = is_array($record) && is_string($record['member'] ?? null) ? $record['member'] : '';
        if ($member === '' || psrpt_looks_member_file($codes, $member) === null || !in_array($owner, (array) ($record['owners'] ?? []), true)) {
            continue;
        }
        psrpt_looks_seen_touch($codes, $code_hash, $record, $owner, time());
        $answer = psrpt_looks_member_key($codes, $member, $owner, true, time());
        if ($answer['member'] === 'active' && ($best === null || $best['member'] !== 'active' || $answer['until'] > $best['until'])) {
            $best = $answer;
        } elseif ($best === null || ($best['member'] !== 'active' && $answer['member'] === 'waiting')) {
            $best = $answer;
        }
    }
    if ($best === null) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'no membership was redeemed in this app']);
    }
    psrpt_looks_answer(200, ['ok' => true] + $best);
}

if ($action === 'release') {
    // A computer being sold or reset: this installation gives up its places on all its codes, so that
    // another computer can take them. What it installed stays, without updates.
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $released = psrpt_looks_release($codes, $owner);
    // A computer being sold: its link to the buyer's address goes too
    @unlink(psrpt_looks_link_file($codes, $owner, 'link')); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    @unlink(psrpt_looks_link_file($codes, $owner, 'linking')); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    if ($released === null) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this computer cannot be removed right now, try again']);
    }
    psrpt_looks_answer(200, ['ok' => true, 'released' => $released]);
}

if ($action === 'lost') {
    // A lost code: a new one for each code of the address, sent there. The same answer whatever it
    // finds, given before it looks, so that nobody learns which addresses bought
    [$mail_key, $mailer] = psrpt_looks_mail_ready();
    $address = psrpt_looks_address($_POST['email'] ?? null);
    if ($address === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not an e-mail address']);
    }
    $mark = psrpt_looks_mail_mark($mail_key, $address);
    psrpt_looks_answer_first(200, ['ok' => true]);
    $now = time();
    if (psrpt_looks_limit($codes, 'lost:' . $mark, max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_LOST_PER_DAY', (string) PSRPT_LOOKS_LOST_PER_DAY)), $now)) {
        psrpt_looks_lost($codes, $dir, $mark, $address, $mailer, $now);
    }
    exit;
}

if ($action === 'move') {
    // A code in use on all its computers, to be moved to this one: a number goes to the order's
    // address. The same answer whatever it finds, given before it looks
    [$mail_key, $mailer] = psrpt_looks_mail_ready();
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    $address = psrpt_looks_address($_POST['email'] ?? null);
    if ($address === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not an e-mail address']);
    }
    $mark = psrpt_looks_mail_mark($mail_key, $address);
    psrpt_looks_answer_first(200, ['ok' => true]);
    $now = time();
    $code_hash = hash('sha256', $code);
    $locked = psrpt_looks_lock(psrpt_looks_code_file($codes, $code), false);
    if ($locked === null) {
        exit;
    }
    [$handle, $record] = $locked;
    if (!psrpt_looks_live($record)) {
        psrpt_looks_unlock($handle);
        exit;
    }
    $sends = psrpt_looks_marked($record, $mark)
        && psrpt_looks_limit($codes, 'move:' . $code_hash, max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_MOVES_PER_DAY', (string) PSRPT_LOOKS_MOVES_PER_DAY)), $now);
    // A new number replaces one sent before, for whichever installation. Also when none is sent: the code
    // then waits for one that nobody can type, so that move_confirm says the same to whoever asks with
    // the right address and with another
    $number = sprintf('%06d', random_int(0, 999999));
    $record['move'] = ['owner' => $owner, 'number' => $sends ? psrpt_looks_move_hash($code_hash, $owner, $number) : psrpt_looks_no_number(),
        'until' => $now + 3600, 'tries' => 0];
    if (psrpt_looks_unlock($handle, $record) && $sends) {
        [$subject, $text, $html] = psrpt_looks_mail_number('move', $number, substr($code, -4));
        psrpt_looks_send($mailer, $address, $subject, $text, $html);
    }
    exit;
}

if ($action === 'move_confirm') {
    // The number from the e-mail: this installation takes the place of the one seen longest ago
    psrpt_looks_mail_ready();
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    $number = is_string($_POST['number'] ?? null) ? (string) preg_replace('/\s+/', '', $_POST['number']) : '';
    if (!preg_match('/^[0-9]{6}$/', $number)) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the number from the e-mail has 6 digits']);
    }
    $none = ['ok' => false, 'code' => 'none', 'error' => 'no number was sent for this code to this computer; ask for one'];
    $locked = psrpt_looks_lock(psrpt_looks_code_file($codes, $code), false);
    if ($locked === null) {
        psrpt_looks_answer(404, $none);
    }
    [$handle, $record] = $locked;
    $move = $record['move'] ?? null;
    if (!psrpt_looks_live($record) || !is_array($move) || ($move['owner'] ?? '') !== $owner || !is_string($move['number'] ?? null)) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(404, $none);
    }
    $now = time();
    $code_hash = hash('sha256', $code);
    if ((int) ($move['until'] ?? 0) < $now) {
        unset($record['move']);
        psrpt_looks_unlock($handle, $record);
        psrpt_looks_answer(410, ['ok' => false, 'code' => 'expired', 'error' => 'this number has run out; ask for a new one']);
    }
    if (!hash_equals($move['number'], psrpt_looks_move_hash($code_hash, $owner, $number))) {
        $tries = (int) ($move['tries'] ?? 0) + 1;
        if ($tries >= PSRPT_LOOKS_MOVE_TRIES) {
            unset($record['move']);
            psrpt_looks_unlock($handle, $record);
            psrpt_looks_answer(403, ['ok' => false, 'code' => 'tries', 'error' => 'that was the ' . PSRPT_LOOKS_MOVE_TRIES . 'th wrong number: this one no longer works; ask for a new one']);
        }
        $record['move']['tries'] = $tries;
        psrpt_looks_unlock($handle, $record);
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'wrong', 'left' => PSRPT_LOOKS_MOVE_TRIES - $tries, 'error' => 'this is not the number from the e-mail']);
    }
    unset($record['move']);
    [$looks, $member] = psrpt_looks_code_holds($codes, $record);
    $owners = is_array($record['owners'] ?? null) ? array_values(array_filter($record['owners'], 'is_string')) : [];
    $seen = psrpt_looks_seen_of($record);
    $dropped = '';
    if (!in_array($owner, $owners, true)) {
        if (count($owners) >= psrpt_looks_most($codes, $member)) {
            $dropped = psrpt_looks_oldest($owners, $seen);
            $owners = array_values(array_diff($owners, [$dropped]));
            unset($seen[$dropped]);
        }
        $owners[] = $owner;
    }
    $record['owners'] = $owners;
    $record['seen'] = [$owner => $now] + $seen;
    if (!psrpt_looks_unlock($handle, $record)) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this code cannot be moved right now, try again']);
    }
    // The installation that made room: the code goes from its list, and from a membership's places
    if ($dropped !== '') {
        psrpt_looks_index_change($codes, $dropped, '', $code_hash);
        if ($member !== '') {
            psrpt_looks_member_drop($codes, $member, $dropped);
        }
    }
    psrpt_looks_redeemed($codes, $owner, $code_hash, $looks, $member, $record, $skins_released);
}

if ($action === 'gift') {
    // A code about to go to a friend as a gift (the gift sheet, as it sends it): marked, so that the friend may keep it
    // with their own e-mail address once they open it (docs/kofi-link.md "Gifts kept"); it stays the buyer's too. Only a
    // code nobody uses yet. The same answer whatever it finds, given before it looks
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    psrpt_looks_answer_first(200, ['ok' => true]);
    $now = time();
    if (!psrpt_looks_limit($codes, 'gift:' . hash('sha256', $code), 10, $now)) {
        exit;
    }
    $locked = psrpt_looks_lock(psrpt_looks_code_file($codes, $code), false);
    if ($locked === null) {
        exit;
    }
    [$handle, $record] = $locked;
    $owners = is_array($record['owners'] ?? null) ? array_filter($record['owners'], 'is_string') : [];
    if (!psrpt_looks_live($record) || $owners || is_int($record['gift'] ?? null)) {
        psrpt_looks_unlock($handle);
        exit;
    }
    $record['gift'] = $now;
    psrpt_looks_unlock($handle, $record);
    exit;
}

if ($action === 'link') {
    // Linking this installation to the e-mail address of Ko-fi orders: a number goes to the address
    // when it bought anything. The same answer whatever it finds, given before it looks
    [$mail_key, $mailer] = psrpt_looks_mail_ready();
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $address = psrpt_looks_address($_POST['email'] ?? null);
    if ($address === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not an e-mail address']);
    }
    $mark = psrpt_looks_mail_mark($mail_key, $address);
    // A gift to keep with the address, by its code (the gift's card: "Keep it safe")
    $gift_code = psrpt_looks_code($_POST['gift'] ?? null);
    psrpt_looks_answer_first(200, ['ok' => true]);
    $now = time();
    $gift_hash = '';
    if ($gift_code !== null) {
        $gift = json_decode((string) @file_get_contents(psrpt_looks_code_file($codes, $gift_code)), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of a well-formed code, never the caller's text
        $gift_hash = is_array($gift) && psrpt_looks_keepable($gift, $owner, $mark) ? hash('sha256', $gift_code) : '';
    }
    // An address that bought something, or any address for an installation that has gifts to keep with it
    $bought = (bool) psrpt_looks_codes_of_mark($codes, $mark);
    $sends = ($bought || $gift_hash !== '' || psrpt_looks_gifts_to_keep($codes, $owner))
        && psrpt_looks_limit($codes, 'link:' . $mark, max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_LINKS_PER_DAY', (string) PSRPT_LOOKS_LINKS_PER_DAY)), $now)
        && psrpt_looks_limit($codes, 'linkby:' . $owner, 10, $now);
    $dir_owners = $codes . DIRECTORY_SEPARATOR . 'owners';
    if (!is_dir($dir_owners) && !@mkdir($dir_owners, 0700, true) && !is_dir($dir_owners)) {
        exit;
    }
    // Those nobody typed a number for: an hour is over
    if (random_int(1, 20) === 1) {
        foreach (glob($dir_owners . DIRECTORY_SEPARATOR . '*.linking') ?: [] as $old) {
            if ((int) @filemtime($old) < $now - 7200) {
                @unlink($old);
            }
        }
    }
    // A new number replaces one sent before. Also when none is sent: the installation then waits for one
    // that nobody can type (and nothing of the address is kept), so that link_confirm says the same
    // whether or not the address bought anything
    $number = sprintf('%06d', random_int(0, 999999));
    $pending = ['mark' => $sends ? $mark : bin2hex(random_bytes(32)), 'number' => $sends ? psrpt_looks_link_hash($owner, $mark, $number) : psrpt_looks_no_number(),
        'until' => $now + 3600, 'tries' => 0] + ($sends && $gift_hash !== '' ? ['gift' => $gift_hash] : []);
    if (psrpt_looks_replace(psrpt_looks_link_file($codes, $owner, 'linking'), (string) json_encode($pending)) && $sends) {
        [$subject, $text, $html] = psrpt_looks_mail_number($bought ? 'link' : 'keep', $number);
        psrpt_looks_send($mailer, $address, $subject, $text, $html);
    }
    exit;
}

if ($action === 'link_confirm') {
    // The number from the e-mail: this installation is linked, and gets the address's purchases
    psrpt_looks_mail_ready();
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    $number = is_string($_POST['number'] ?? null) ? (string) preg_replace('/\s+/', '', $_POST['number']) : '';
    if (!preg_match('/^[0-9]{6}$/', $number)) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the number from the e-mail has 6 digits']);
    }
    $none = ['ok' => false, 'code' => 'none', 'error' => 'no number was sent for this app; ask for one'];
    $locked = psrpt_looks_lock(psrpt_looks_link_file($codes, $owner, 'linking'), false);
    if ($locked === null) {
        psrpt_looks_answer(404, $none);
    }
    [$handle, $pending] = $locked;
    $mark = is_string($pending['mark'] ?? null) ? $pending['mark'] : '';
    if (!preg_match('/^[0-9a-f]{64}$/', $mark) || !is_string($pending['number'] ?? null)) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(404, $none);
    }
    $now = time();
    $gone = function () use ($handle, $codes, $owner): void {
        psrpt_looks_unlock($handle);
        @unlink(psrpt_looks_link_file($codes, $owner, 'linking')); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    };
    if ((int) ($pending['until'] ?? 0) < $now) {
        $gone();
        psrpt_looks_answer(410, ['ok' => false, 'code' => 'expired', 'error' => 'this number has run out; ask for a new one']);
    }
    if (!hash_equals($pending['number'], psrpt_looks_link_hash($owner, $mark, $number))) {
        $tries = (int) ($pending['tries'] ?? 0) + 1;
        if ($tries >= PSRPT_LOOKS_MOVE_TRIES) {
            $gone();
            psrpt_looks_answer(403, ['ok' => false, 'code' => 'tries', 'error' => 'that was the ' . PSRPT_LOOKS_MOVE_TRIES . 'th wrong number: this one no longer works; ask for a new one']);
        }
        $pending['tries'] = $tries;
        psrpt_looks_unlock($handle, $pending);
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'wrong', 'left' => PSRPT_LOOKS_MOVE_TRIES - $tries, 'error' => 'this is not the number from the e-mail']);
    }
    $gone();
    if (!psrpt_looks_replace(psrpt_looks_link_file($codes, $owner, 'link'), (string) json_encode(['mark' => $mark, 'at' => $now]))) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this app cannot be linked right now, try again']);
    }
    // The gifts this installation has opened are kept with the address from now on, and the one asked for
    psrpt_looks_keep_gifts($codes, $owner, $mark, $now);
    if (is_string($pending['gift'] ?? null)) {
        psrpt_looks_keep_one($codes, $pending['gift'], $owner, $mark, $now);
    }
    psrpt_looks_answer(200, ['ok' => true, 'purchases' => psrpt_looks_purchases($codes, $owner, $mark, $skins_released)]);
}

if ($action === 'purchases') {
    // What the linked address bought: the app asks at its start and once a day
    [$owner, $mark] = psrpt_looks_link_ready($codes);
    if (!psrpt_looks_limit($codes, 'purchases:' . $owner, 200, time())) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'enough for today; try again tomorrow']);
    }
    psrpt_looks_answer(200, ['ok' => true, 'purchases' => psrpt_looks_purchases($codes, $owner, $mark, $skins_released)]);
}

if ($action === 'keep') {
    // A gift kept with the address this installation is linked to, by its code (the gift's card): a gift, or a
    // code this installation opened, that nobody keeps yet and that its address did not buy
    [$owner, $mark] = psrpt_looks_link_ready($codes);
    $code = psrpt_looks_code($_POST['code'] ?? null);
    if ($code === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'this is not a code: a code has 16 letters and digits, such as ABCD-EFGH-JKLM-NPQR']);
    }
    if (!psrpt_looks_limit($codes, 'keep:' . $owner, 50, time())) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'enough for today; try again tomorrow']);
    }
    $kept = psrpt_looks_keep_one($codes, hash('sha256', $code), $owner, $mark, time());
    $record = $kept ? [] : json_decode((string) @file_get_contents(psrpt_looks_code_file($codes, $code)), true); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of a well-formed code, never the caller's text
    psrpt_looks_answer(200, ['ok' => true, 'kept' => $kept || (is_array($record) && psrpt_looks_live($record) && psrpt_looks_marked($record, $mark))]);
}

if ($action === 'use') {
    // A purchase of the linked address, used here: redeemed as its code would be
    [$owner, $mark] = psrpt_looks_link_ready($codes);
    $file = psrpt_looks_ref_file($codes, $mark, $_POST['ref'] ?? null);
    if ($file === '') {
        psrpt_looks_answer(404, ['ok' => false, 'code' => 'none', 'error' => 'this purchase is not known']);
    }
    psrpt_looks_take($codes, $file, basename($file, '.json'), $owner, $skins_released);
}

if ($action === 'give') {
    // A purchase nobody uses yet, as a gift: a new code for it, handed to this app once (it goes into
    // a chat); the old code, from the e-mail, stops working, so that it cannot be used as well
    [$owner, $mark] = psrpt_looks_link_ready($codes);
    $file = psrpt_looks_ref_file($codes, $mark, $_POST['ref'] ?? null);
    if ($file === '') {
        psrpt_looks_answer(404, ['ok' => false, 'code' => 'none', 'error' => 'this purchase is not known']);
    }
    $now = time();
    if (!psrpt_looks_limit($codes, 'give:' . $owner, 20, $now)) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'enough gifts for today; try again tomorrow']);
    }
    $locked = psrpt_looks_lock($file, false);
    if ($locked === null) {
        psrpt_looks_answer(404, ['ok' => false, 'code' => 'none', 'error' => 'this purchase is not known']);
    }
    [$handle, $record] = $locked;
    $owners = is_array($record['owners'] ?? null) ? array_filter($record['owners'], 'is_string') : [];
    if (!psrpt_looks_live($record)) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(404, ['ok' => false, 'code' => 'none', 'error' => 'this purchase is not known']);
    }
    if ($owners) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(409, ['ok' => false, 'code' => 'used', 'error' => 'this purchase is in use already; only one nobody uses can be given']);
    }
    if (is_int($record['given'] ?? null) && ($_POST['again'] ?? '') !== '1') {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(409, ['ok' => false, 'code' => 'given', 'error' => 'this purchase was given before; giving it again stops the code given then']);
    }
    $new = $record;
    // A gift given on (a friend's kept gift, given again) is the next friend's to keep
    unset($new['move'], $new['seen'], $new['kept'], $new['kept_at']);
    $new['owners'] = [];
    $new['created'] = $now;
    $new['given'] = $now;
    $new['gift'] = $now;
    $code = psrpt_looks_code_store($codes, $new);
    if ($code === null || !psrpt_looks_unlock($handle, ['v' => 1, 'replaced' => $now])) {
        if ($code !== null) {
            @unlink(psrpt_looks_code_file($codes, $code));
        }
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this purchase cannot be given right now, try again']);
    }
    psrpt_looks_answer(200, ['ok' => true, 'code' => $code, 'ref' => substr(hash('sha256', $code), 0, 16)]);
}

if ($action === 'unlink') {
    // This installation forgets its link (what it uses stays)
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    @unlink(psrpt_looks_link_file($codes, $owner, 'link')); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    @unlink(psrpt_looks_link_file($codes, $owner, 'linking')); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the codes folder and a sha256 hash of the token, never the caller's text
    psrpt_looks_answer(200, ['ok' => true]);
}

if ($action === 'invite') {
    // Bring your friends: one's invite code (for the friend card), how many have vouched, the set once it is one's
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    psrpt_looks_invites_sweep($codes, time());
    $state = psrpt_looks_invite($codes, $owner);
    if ($state === null) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'invites cannot be kept right now, try again']);
    }
    psrpt_looks_answer(200, ['ok' => true] + $state);
}

if ($action === 'vouch') {
    // A new friend's installation, after 20 minutes played with the one who brought it
    $r = psrpt_looks_invite_id($_POST['r'] ?? null);
    $inst = psrpt_looks_inst($_POST['inst'] ?? null);
    if ($r === null || $inst === null || !is_string($_POST['sig'] ?? null)) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no invite or no installation key; update the app']);
    }
    psrpt_looks_invites_sweep($codes, time());
    // The network's keyed hash, with the salt kept beside the invites (invites/salt)
    $invites = psrpt_looks_invites_dir($codes);
    [$status, $answer] = psrpt_looks_vouch($codes, $r, $inst, (string) $_POST['sig'], $invites === null ? '' : psrpt_looks_network($invites), time());
    psrpt_looks_answer($status, $answer);
}

if ($action === 'proof') {
    // Fresh ownership proofs for what this installation owns: the app asks whenever it is online
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    if (psrpt_looks_inst($_POST['inst'] ?? null) === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no installation key; update the app']);
    }
    if (psrpt_looks_proof_secret() === null) {
        psrpt_looks_answer(503, ['ok' => false, 'code' => 'no_proofs', 'error' => 'this server gives out no proofs']);
    }
    if (!psrpt_looks_limit($codes, 'proof:' . $owner, PSRPT_LOOKS_PROOFS_PER_DAY, time())) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'enough proofs for today; try again tomorrow']);
    }
    if (!psrpt_looks_inst_bind($codes, $owner, (string) $_POST['inst'])) {
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'other_installation', 'error' => 'this token belongs to another installation']);
    }
    // With the supporter key (only ever sent here, the project's own server): the supporter's proof too.
    // A key that is not valid now gives none, and says why, the other proofs still
    $supporter = null;
    $supporter_error = null;
    if (($_POST['key'] ?? '') !== '') {
        $checked = psrpt_looks_supporter($_POST['key']);
        if (is_array($checked)) {
            $supporter = $checked;
        } else {
            $supporter_error = $checked;
        }
    }
    psrpt_looks_answer(200, ['ok' => true, 'proofs' => psrpt_looks_proofs($codes, $owner, $_POST['inst'], $skins_released, time(), $supporter)]
        + ($supporter_error !== null ? ['supporter' => $supporter_error] : []));
}

if ($action === 'levels' || $action === 'choose_level') {
    // VacuumAdventure in TikNova: what this installation has, and one of its level credits spent on a level of its choice
    $owner = psrpt_looks_owner($_POST['owner'] ?? null);
    if ($owner === null) {
        psrpt_looks_answer(400, ['ok' => false, 'error' => 'the app sent no token of its own; update the app']);
    }
    if ($action === 'levels') {
        $asked = 0;
        if (!psrpt_looks_limit($codes, 'levels:' . $owner, PSRPT_LOOKS_PROOFS_PER_DAY, time(), $asked)) {
            psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'this app asked often enough today; try again tomorrow']);
        }
        // Its first time today, with a code: counted, not named
        if ($asked === 1 && psrpt_looks_index($codes, $owner)) {
            psrpt_looks_level_count($dir, 'installs', time());
            if (psrpt_looks_member_after($codes, $owner, '', time()) > 0) {
                psrpt_looks_level_count($dir, 'members', time());
            }
        }
        psrpt_looks_levels_answer($codes, $owner, $_POST['inst'] ?? null, $skins_released);
    }
    $level = psrpt_looks_id($_POST['level'] ?? null);
    if ($level === null || !isset(psrpt_looks_levels_known($dir)[$level])) {
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such level']);
    }
    if (!psrpt_looks_limit($codes, 'choose_level:' . $owner, max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_CHOOSE_PER_DAY', (string) PSRPT_LOOKS_CHOOSE_PER_DAY)), time())) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'enough levels were chosen for today; try again tomorrow']);
    }
    [$levels, , , $from] = psrpt_looks_owned_levels($codes, $owner);
    if (in_array($level, $levels, true) || in_array('all', $levels, true)) {
        psrpt_looks_answer(409, ['ok' => false, 'code' => 'covered', 'error' => 'this level is there already']);
    }
    $locked = $from !== '' ? psrpt_looks_lock($codes . DIRECTORY_SEPARATOR . $from . '.json', false) : null;
    if ($locked === null) {
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'none', 'error' => 'there are no levels left to choose']);
    }
    [$handle, $record] = $locked;
    // Read again under the lock: another installation of the same code may have been quicker
    [$here, $some] = psrpt_looks_code_levels($record);
    if (!psrpt_looks_live($record) || $some < 1 || in_array($level, $here, true)) {
        psrpt_looks_unlock($handle);
        psrpt_looks_answer(409, ['ok' => false, 'code' => 'again', 'error' => 'this code was just used somewhere else, try again']);
    }
    $record['levels'] = array_merge($here, [$level]);
    $record['level_credits'] = $some - 1;
    // Which of them were chosen, for the operator's numbers: with level_credits also how many it was made with
    $record['chosen'] = array_merge(is_array($record['chosen'] ?? null) ? $record['chosen'] : [], [$level]);
    if (!psrpt_looks_unlock($handle, $record)) {
        psrpt_looks_answer(503, ['ok' => false, 'error' => 'this level cannot be chosen right now, try again']);
    }
    psrpt_looks_levels_answer($codes, $owner, $_POST['inst'] ?? null, $skins_released);
}

if ($action === 'level') {
    // A level's pack, for an installation that has it or for a supporter
    $folder = psrpt_looks_levels_dir($dir, $_POST['engine'] ?? null);
    $level = psrpt_looks_id($_POST['id'] ?? null);
    $file = $folder !== null && $level !== null ? $folder . DIRECTORY_SEPARATOR . basename($level) . '.zip' : '';
    if ($file === '' || !is_file($file)) { // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, in a folder named by 1 to 4 digits, under basename()
        psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such level']);
    }
    if (($_POST['key'] ?? '') === '' && ($_POST['owner'] ?? '') !== '') {
        $owner = psrpt_looks_owner($_POST['owner']);
        $levels = $owner !== null ? psrpt_looks_owned_levels($codes, $owner)[0] : [];
        if (!in_array($level, $levels, true) && !in_array('all', $levels, true)) {
            psrpt_looks_answer(403, ['ok' => false, 'code' => 'not_covered', 'error' => 'no code redeemed in this app covers this level']);
        }
        $who = 'level-owner:' . $owner;
        $as = 'bought';
    } else {
        $supporter = psrpt_looks_supporter($_POST['key'] ?? null);
        if (is_string($supporter)) {
            psrpt_looks_answer(403, ['ok' => false, 'error' => $supporter]);
        }
        $who = 'level-key:' . $supporter['id'];
        $as = 'member';
    }
    $fetched = 0;
    if (!psrpt_looks_limit($codes, $who, max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_SAME_LEVEL_PER_DAY', (string) PSRPT_LOOKS_SAME_LEVEL_PER_DAY)), time(), $fetched, $level)) {
        psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => 'this level was fetched often enough today; try again tomorrow']);
    }
    psrpt_looks_level_count($dir, $as, time(), $level);
    header('Content-Type: application/octet-stream');
    header('Content-Length: ' . (string) filesize($file)); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - as above
    header('Content-Disposition: attachment; filename="' . $level . '.zip"');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    readfile($file); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - as above
    exit;
}

if ($action !== 'get') {
    psrpt_looks_answer(400, ['ok' => false, 'error' => 'unknown action']);
}
$id = psrpt_looks_id($_POST['id'] ?? null);
if ($id === null || !isset($released[$id])) {
    psrpt_looks_answer(404, ['ok' => false, 'error' => 'no such look']);
}
if (($_POST['key'] ?? '') === '' && ($_POST['owner'] ?? '') !== '') {
    // A look bought on Ko-fi: a code this installation redeemed covers it
    $owner = psrpt_looks_owner($_POST['owner']);
    $licensee = $owner === null ? null : psrpt_looks_covered($codes, $owner, $id, time());
    if ($owner === null || $licensee === null) {
        psrpt_looks_answer(403, ['ok' => false, 'error' => 'no code redeemed in this app covers this look']);
    }
    $count_name = 'psrpt-looks-owner:' . $owner;
    $enough = 'this app fetched enough looks for today; try again tomorrow';
} else {
    $supporter = psrpt_looks_supporter($_POST['key'] ?? null);
    if (is_string($supporter)) {
        psrpt_looks_answer(403, ['ok' => false, 'error' => $supporter]);
    }
    // An earned look (Kindred) is never a supporter key's: only a code covers it (Bring your friends)
    if (!empty($released[$id]['earned'])) {
        psrpt_looks_answer(403, ['ok' => false, 'code' => 'earned', 'error' => 'this look is earned with friends, not a supporter\'s']);
    }
    $licensee = $supporter['id'];
    $count_name = 'psrpt-looks:' . $supporter['id'];
    $enough = 'this key fetched enough looks for today; try again tomorrow';
}
// The day's limit per key or installation: a count under a hash of it, one folder per day (UTC);
// days before yesterday are cleared on the way, their sums kept for the operator
$limit = max(1, (int) psrpt_looks_setting('PSRPT_LOOKS_PER_KEY_DAY', (string) PSRPT_LOOKS_PER_KEY_DAY));
$counts = $dir . DIRECTORY_SEPARATOR . 'counts';
$today = gmdate('Y-m-d');
if (!is_dir($counts . DIRECTORY_SEPARATOR . $today) && !@mkdir($counts . DIRECTORY_SEPARATOR . $today, 0700, true)
    && !is_dir($counts . DIRECTORY_SEPARATOR . $today)) {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'the looks cannot count right now, try again']);
}
psrpt_looks_counts_sweep($counts, $limit, time());
$count_file = $counts . DIRECTORY_SEPARATOR . $today . DIRECTORY_SEPARATOR . hash('sha256', $count_name);
$handle = @fopen($count_file, 'c+'); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the looks folder, a day and a sha256 hash, never the caller's text
if ($handle === false || !flock($handle, LOCK_EX)) {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'the looks cannot count right now, try again']);
}
$fetched = (int) stream_get_contents($handle);
if ($fetched >= $limit) {
    psrpt_looks_answer(429, ['ok' => false, 'code' => 'rate_limited', 'error' => $enough]);
}
ftruncate($handle, 0);
rewind($handle);
fwrite($handle, (string) ($fetched + 1));
fflush($handle);
flock($handle, LOCK_UN);
fclose($handle);

// The pack with its licensee in front: '{"licensee":"<key id or o-...>",' and the rest of the file after its '{'
$file = $dir . DIRECTORY_SEPARATOR . basename($id) . '.psrptpack';
$pack = @fopen($file, 'rb'); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - an id of a-z, 0-9 and -, listed in looks.json, under basename()
if ($pack === false || fread($pack, 1) !== '{') {
    psrpt_looks_answer(503, ['ok' => false, 'error' => 'this look cannot be read right now']);
}
$stamp = '{"licensee":"' . $licensee . '",';
header('Content-Type: application/octet-stream');
header('Content-Length: ' . (string) (filesize($file) - 1 + strlen($stamp)));
header('Content-Disposition: attachment; filename="' . $id . '.psrptpack"');
header('Cache-Control: no-store');
header('X-Content-Type-Options: nosniff');
echo $stamp; // nosemgrep: php.lang.security.injection.echoed-request.echoed-request - application/octet-stream with nosniff; a key id of 16 hex digits or "o-" and 16 hex digits of a hash
fpassthru($pack);
fclose($pack);
