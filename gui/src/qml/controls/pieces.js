.pragma library
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The looks' emote packs and entrances that came as data, as every page that shows them needs them (their motion,
// names and colours: emotemotion.js, entrancemotion.js), read from the app once per change (the revision of
// Chiaki.emotes, LiveEmotes, and of Chiaki.entrances, LiveEntrances) and only what is new (dataKeys(), dataJson()).
// Their whole lists (packData, entrances) hold every file's recorded motion: read for every binding and every file
// that came, they were copied and checked again and again, and the app froze as the looks grew.
.import "emotemotion.js" as Motion
.import "entrancemotion.js" as Entrance

var packsRead = null;
var entrancesRead = null;

/** The emote packs this app knows (emotemotion.js allPacks()), the looks' as `emotes` (Chiaki.emotes) has them. */
function packs(emotes) {
    if (!emotes)
        return Motion.allPacks();
    var at = emotes.revision;
    if (at !== packsRead) {
        packsRead = at;
        if (typeof emotes.dataKeys === "function")
            Motion.syncPackData(emotes.dataKeys(), function (id) { return JSON.parse(emotes.dataJson(id) || "null"); });
        else
            Motion.setPackData(emotes.packData || []);
    }
    return Motion.allPacks();
}

/** The entrances this app knows (entrancemotion.js allEntrances()), the looks' as `entrances` (Chiaki.entrances) has them. */
function entrances(source) {
    if (!source)
        return Entrance.allEntrances();
    var at = source.revision;
    if (at !== entrancesRead) {
        entrancesRead = at;
        if (typeof source.dataKeys === "function")
            Entrance.syncEntranceData(source.dataKeys(), function (id) { return JSON.parse(source.dataJson(id) || "null"); });
        else
            Entrance.setEntranceData(source.entrances || []);
    }
    return Entrance.allEntrances();
}

var warmed = {};

/**
 * Finds ahead, in the background, the frames an entrance's card shows at rest (its recorded motion, found as it
 * first plays: a shelf of new entrances found them all at once as it scrolled), `count` entrances a call. Whether
 * some are still to find.
 */
function warmEntrances(count) {
    var list = Entrance.allEntrances();
    var done = 0;
    for (var i = 0; i < list.length && done < count; ++i) {
        var e = list[i];
        if (!e.timeline || warmed[e.id])
            continue;
        warmed[e.id] = true;
        // a card's entrance at rest (GiftPicture.qml: seed 0, 2 s in)
        Entrance.entranceFrame(e.id, 2.0, 0, "", "#8c52ff");
        done++;
    }
    for (var j = 0; j < list.length; ++j) {
        if (list[j].timeline && !warmed[list[j].id])
            return true;
    }
    return false;
}
