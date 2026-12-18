import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App
import "../../gui/src/qml/settings" as AppSettings

// How smoothly the lists of premium pieces scroll as the catalogue grows (scripts/appshot/bench.sh): the shop
// (all shelves, or one), Controller skins and Your style, from the looks server's list and pictures as
// scripts/appshot/shopdata.py put them into build/shop-preview (private), every list `copies` times over (a
// copy shows its original's pictures), everything one's own (a supporter: every card shown). After a moment
// to settle it scrolls its page down and up again at `speed` pixels a second; appshot's window mode measures
// the frames meanwhile (benchStart).
//   view=shop|skins|style   only=<shelf> (shop: one shelf)   copies=5   speed=1400
Item {
    id: bench
    property real t: 0
    property string view: "shop"
    property string only: ""
    property string copies: "5"
    property string speed: "1400"
    property string settle: "1500"
    /** Set once the page has settled: the frames from here on are measured. */
    property bool benchStart: false

    readonly property int n: Math.max(1, Number(copies) || 1)
    readonly property url base: Qt.resolvedUrl("../../build/shop-preview/")
    readonly property var shopData: {
        const r = new XMLHttpRequest();
        r.open("GET", bench.base + "shop.json", false);
        r.send();
        try {
            return JSON.parse(r.responseText);
        } catch (e) {
            console.warn("bench.qml: no build/shop-preview/shop.json (python3 scripts/appshot/shopdata.py)");
            return { list: { looks: [], skins: [], emotes: [], plates: [], entrances: [], sets: [] }, packs: [], entrances: [], items: [] };
        }
    }
    readonly property var list: shopData.list

    /** A copy's id: the original's with -x<copy> (the first copy is the original). */
    function copyId(id, c) {
        return c === 0 || !id ? id : id + "-x" + (c + 1);
    }
    /** The original of a copy's id, whose pictures it shows. */
    function orig(id) {
        return String(id || "").replace(/-x\d+$/, "");
    }
    function copied(arr, each) {
        const out = [];
        for (let c = 0; c < bench.n; ++c) {
            for (let i = 0; i < arr.length; ++i)
                out.push(each(arr[i], c));
        }
        return out;
    }
    readonly property var looks: copied(list.looks || [], (l, c) => Object.assign({}, l, { id: copyId(l.id, c), name: l.name + (c ? " " + (c + 1) : ""),
                                                                                         skin: copyId(l.skin || "", c) }))
    readonly property var skinList: copied(list.skins || [], (s, c) => Object.assign({}, s, { id: copyId(s.id, c), name: s.name + (c ? " " + (c + 1) : ""),
                                                                                           look: copyId(s.look || "", c), set: c ? "" : s.set || "" }))
    readonly property var plates: copied(list.plates || [], (p, c) => Object.assign({}, p, { id: copyId(p.id, c), name: p.name + (c ? " " + (c + 1) : ""),
                                                                                         look: copyId(p.look || "", c) }))
    readonly property var packs: copied(list.emotes || [], (p, c) => Object.assign({}, p, { id: p.id === "free" ? "free" : copyId(p.id, c),
                                                                                        name: p.name + (c ? " " + (c + 1) : ""), look: copyId(p.look || "", c) }))
        .filter((p, i, all) => p.id !== "free" || all.findIndex((q) => q.id === "free") === i)
    readonly property var packData: copied(shopData.packs || [], (p, c) => Object.assign({}, p, { id: copyId(p.id, c), name: p.name + (c ? " " + (c + 1) : ""),
                                                                                              look: copyId(p.look || "", c) }))
    readonly property var entranceList: copied(list.entrances || [], (e, c) => Object.assign({}, e, { id: e.id === "hello" ? "hello" : copyId(e.id, c),
                                                                                                  name: (e.name || "") + (c ? " " + (c + 1) : ""), look: copyId(e.look || "", c) }))
        .filter((e, i, all) => e.id !== "hello" || all.findIndex((q) => q.id === "hello") === i)
    readonly property var entranceData: copied(shopData.entrances || [], (e, c) => Object.assign({}, e, { id: copyId(e.id, c), name: (e.name || "") + (c ? " " + (c + 1) : ""),
                                                                                                      look: copyId(e.look || "", c) }))
    readonly property var items: {
        const all = shopData.items || [];
        const once = all.filter((i) => i.what === "four" || i.what === "year" || i.what.startsWith("match:"));
        const each = all.filter((i) => once.indexOf(i) < 0);
        return once.concat(copied(each, (i, c) => {
            const k = i.what.split(":")[0];
            const id = i.what.slice(k.length + 1);
            return Object.assign({}, i, { what: k + ":" + copyId(id, c), name: i.name + (c ? " " + (c + 1) : ""),
                                          look: copyId(i.look || "", c), skin: copyId(i.skin || "", c) });
        }));
    }

    // The objects of the app's QmlBackend the pages read, as scripts/appshot/shop.qml has them
    QtObject {
        id: scenes
        readonly property var storeLooks: bench.looks.map((l) => {
            const shows = {};
            for (const s of l.shows || [])
                shows[s] = bench.base + "looks/" + bench.orig(l.id) + "-" + s + ".jpg";
            return { id: l.id, name: l.name, from: l.from || "", kofi: l.kofi || "", earned: !!l.earned, skin: l.skin || "",
                     accent: l.colors ? l.colors.accent || "" : "", preview: true, previewUrl: bench.base + "looks/" + bench.orig(l.id) + ".jpg",
                     showUrls: shows, owned: true };
        })
        readonly property var nextLook: ({ day: "25 Dec", when: "in a week", weekday: "Friday", hint: "" })
        property string listening: ""
        property bool listeningBusy: false
        function refreshStore() {}
        function listen(look) { listening = listening === look ? "" : look; }
        function stopListening() { listening = ""; }
    }
    QtObject {
        id: skins
        readonly property var sets: {
            const out = {};
            for (const s of bench.list.sets || [])
                out[s.id] = s;
            return out;
        }
        readonly property var skins: bench.skinList.map((s) => {
            const set = s.set ? skins.sets[s.set] || null : null;
            return { id: s.id, name: s.name, family: s.family || "own", look: s.look || "", version: s.version || 1, kofi: s.kofi || "",
                     lookKofi: "", set: set ? set.id : "", setName: set ? set.name : "", setOf: set ? set.of : 0, setKofi: set ? set.kofi || "" : "",
                     owned: true, store: (typeof appshotSkins !== "undefined" && appshotSkins[bench.orig(s.id)]) || "" };
        })
        readonly property var servedPlates: bench.plates
        readonly property int platesRevision: 1
        readonly property var plates: bench.plates.map((p) => ({ id: p.id, owned: true }))
        readonly property var entrances: bench.entranceList.filter((e) => e.id !== "hello").map((e) => ({ id: e.id, name: e.name || "", look: e.look || "", kofi: e.kofi || "",
                                                                                                       earned: !!e.earned, sold: !e.earned, owned: true }))
        readonly property bool supporter: true
        property string mine: ""
        property string plate: ""
        property string entrance: ""
        property string shape: ""
        property var shown: ({})
        property var credits: []
        property var colours: []
        property string colourDs: ""
        property string colourDs4: ""
        property string colourXb: ""
        property bool demo: false
        property bool busy: false
        property string problem: ""
        property string note: ""
        property var nextSkin: ({})
        function refresh() {}
        function setEntrance(id) { entrance = id; }
        function describe(store) { return (typeof appshotSkinInfo !== "undefined" && appshotSkinInfo[store]) || ({}); }
        function emotePackOwned(pack) { return true; }
    }
    QtObject {
        id: emotes
        readonly property int revision: 0
        readonly property var packs: bench.packs
        readonly property var packData: bench.packData
        function picture(pack, emote) { return pack === "free" ? "qrc:/emotes/free/" + emote + ".svg" : bench.base + "emotes/" + bench.orig(pack) + "/" + emote + ".svg"; }
        function want(pack) {}
        function shop(pack) { return ""; }
    }
    QtObject {
        id: entrances
        readonly property int revision: 0
        readonly property var entrances: bench.entranceData
        function picture(e, piece) { return e === "hello" ? "qrc:/entrances/hello/" + piece + ".svg" : bench.base + "entrances/" + bench.orig(e) + "/" + piece + ".svg"; }
        function ready(e) { return true; }
        function want(e) {}
        function font(e) { return ""; }
        function shop(e) { return ""; }
        function refresh() {}
    }
    QtObject {
        id: friends
        function giftCatalogue(looks, skinList, pieces) { return bench.items; }
        function giftWhatOf() { return ""; }
    }

    Rectangle {
        anchors.fill: parent
        color: "#0c0a1d"
    }

    Component {
        id: shopPage
        App.Shop {
            id: theShop
            Component.onCompleted: start({ mode: "me", friend: null, who: { name: "Alex", picture: "", plate: "" }, only: bench.only, what: "" })
        }
    }
    Component {
        id: settingsPage
        Flickable {
            id: settingsFlick
            contentHeight: pageLoader.item ? pageLoader.item.implicitHeight + 48 : 0
            clip: true
            Loader {
                id: pageLoader
                x: 24
                y: 24
                width: settingsFlick.width - 48
                sourceComponent: bench.view === "skins" ? skinsPage : stylePage
            }
        }
    }
    Component {
        id: skinsPage
        AppSettings.SkinsPage {}
    }
    Component {
        id: stylePage
        AppSettings.StylePage {}
    }

    Loader {
        id: pageLoader
        anchors.fill: parent
        anchors.margins: bench.view === "shop" ? 24 : 0
        active: false
        sourceComponent: bench.view === "shop" ? shopPage : settingsPage
    }

    Component.onCompleted: {
        Chiaki.scenes = scenes;
        Chiaki.skins = skins;
        Chiaki.emotes = emotes;
        Chiaki.entrances = entrances;
        Chiaki.friends = friends;
        Chiaki.owned = { items: [], all: true };
        Chiaki.settings.coplayName = "Alex";
        // The page made in one go, as the app makes it when it opens
        const t0 = Date.now();
        pageLoader.active = true;
        console.log("bench: " + bench.view + (bench.only ? " (" + bench.only + ")" : "") + " made in " + (Date.now() - t0) + " ms with "
                    + bench.items.length + " items, " + bench.skinList.length + " skins, " + bench.plates.length + " nameplates, "
                    + bench.packs.length + " emote packs, " + bench.entranceList.length + " entrances");
        settleTimer.start();
    }

    // The page's own scrolling area: its tallest flickable
    property Item flick: null
    function findFlick() {
        let best = null;
        const walk = (o) => {
            if (!o)
                return;
            if (String(o).startsWith("QQuickFlickable") && o.contentHeight > o.height + 200 && (!best || o.contentHeight > best.contentHeight))
                best = o;
            const kids = o.children || [];
            for (let i = 0; i < kids.length; ++i)
                walk(kids[i]);
        };
        walk(pageLoader.item);
        return best;
    }
    Timer {
        id: settleTimer
        interval: Number(bench.settle) || 1500
        onTriggered: {
            bench.flick = bench.findFlick();
            console.log("bench: scrolling " + (bench.flick ? Math.round(bench.flick.contentHeight) + " px" : "nothing"));
            bench.benchStart = true;
        }
    }
    property real dir: 1
    FrameAnimation {
        running: bench.benchStart && !!bench.flick
        onTriggered: {
            const f = bench.flick;
            const end = Math.max(0, f.contentHeight - f.height);
            // a step a frame, as a scroll moves (not catching up after a slow frame: that would make more at once)
            let y = f.contentY + bench.dir * (Number(bench.speed) || 1400) * Math.min(frameTime, 1 / 50);
            if (y >= end) {
                y = end;
                bench.dir = -1;
            } else if (y <= 0) {
                y = 0;
                bench.dir = 1;
            }
            f.contentY = y;
        }
    }
}
