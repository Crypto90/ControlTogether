import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml" as App

// The shop (gui/src/qml/Shop.qml) as the app shows it once the looks server answered, with the server's list
// and pictures as scripts/appshot/shopdata.py put them into build/shop-preview (private; the premium designs
// never go into the repository): every look, skin, emote pack, nameplate and entrance, the skins drawn from
// their files (APPSHOT_SKINS, APPSHOT_SKIN_PUBKEY: the project's content key's public half).
//   view=me|friend     for oneself (default) or as a gift
//   supporter=1        everything one's own ("Included")
//   members=1          the memberships for 1, 3, 6 and 12 months, as the server's list offers them
//   only=<shelf>       one shelf (sets, looks, plates, emotes, entrances, skins, matching, more)
//   what=<item>        an item's page open (set:lighthouse, plate:aurora, emotes:neon, entrance:royal, ...)
//   see=<piece>        on a look's page: that piece on the stage (look, skin, plate, emotes, entrance), the choice as it is
//   scroll=<px>        the shop scrolled down so far
//   QML_XHR_ALLOW_FILE_READ=1 FILMSHOT_DPR=2 QML_IMPORT_PATH=$PWD/scripts/appshot/qml:$PWD/gui/src/qml \
//     build/appshot/appshot scripts/appshot/shop.qml 1400 860 shot out.png 6 supporter=1
Item {
    id: stage
    property real t: 0
    property string view: "me"
    property string supporter: ""
    property string only: ""
    property string members: ""
    property string what: ""
    property string scroll: "0"
    property string see: ""

    readonly property url base: Qt.resolvedUrl("../../build/shop-preview/")
    readonly property var shopData: {
        const r = new XMLHttpRequest();
        r.open("GET", stage.base + "shop.json", false);
        r.send();
        try {
            return JSON.parse(r.responseText);
        } catch (e) {
            console.warn("shop.qml: no build/shop-preview/shop.json (python3 scripts/appshot/shopdata.py)");
            return { list: { looks: [], skins: [], emotes: [], plates: [], entrances: [], sets: [] }, packs: [], entrances: [] };
        }
    }
    readonly property var list: shopData.list
    readonly property bool all: stage.supporter === "1"

    // The objects of the app's QmlBackend the shop reads, as LiveScenes, LiveSkins, LiveEmotes, LiveEntrances
    // and FriendsClient give them
    QtObject {
        id: scenes
        readonly property var storeLooks: stage.list.looks.map((l) => {
            const shows = {};
            for (const s of l.shows || [])
                shows[s] = stage.base + "looks/" + l.id + "-" + s + ".jpg";
            return { id: l.id, name: l.name, from: l.from || "", kofi: l.kofi || "", earned: !!l.earned, skin: l.skin || "",
                     accent: l.colors ? l.colors.accent || "" : "", preview: true, previewUrl: stage.base + "looks/" + l.id + ".jpg",
                     showUrls: shows, owned: stage.all };
        })
        readonly property var nextLook: ({ day: "18 Dec", when: "tomorrow", weekday: "Friday", hint: stage.list.next ? stage.list.next.hint || "" : "" })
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
            for (const s of stage.list.sets || [])
                out[s.id] = s;
            return out;
        }
        readonly property var looksById: {
            const out = {};
            for (const l of stage.list.looks)
                out[l.id] = l;
            return out;
        }
        readonly property var skins: stage.list.skins.map((s) => {
            const set = s.set ? skins.sets[s.set] || null : null;
            return { id: s.id, name: s.name, family: s.family || "own", look: s.look || "", version: s.version || 1, kofi: s.kofi || "",
                     lookKofi: s.look && skins.looksById[s.look] ? skins.looksById[s.look].kofi || "" : "",
                     set: set ? set.id : "", setName: set ? set.name : "", setOf: set ? set.of : 0, setKofi: set ? set.kofi || "" : "",
                     owned: stage.all, store: (typeof appshotSkins !== "undefined" && appshotSkins[s.id]) || "" };
        })
        readonly property var servedPlates: stage.list.plates || []
        readonly property int platesRevision: 1
        readonly property var entrances: (stage.list.entrances || []).map((e) => ({ id: e.id, name: e.name || "", look: e.look || "", kofi: e.kofi || "",
                                                                                    earned: !!e.earned, sold: !e.earned, owned: stage.all }))
        readonly property bool supporter: stage.all
        property string shape: ""
        function refresh() {}
        function describe(store) { return (typeof appshotSkinInfo !== "undefined" && appshotSkinInfo[store]) || ({}); }
        function emotePackOwned(pack) { return stage.all; }
    }
    QtObject {
        id: emotes
        readonly property int revision: 0
        readonly property var packs: stage.list.emotes || []
        readonly property var packData: stage.shopData.packs || []
        function picture(pack, emote) { return pack === "free" ? "qrc:/emotes/free/" + emote + ".svg" : stage.base + "emotes/" + pack + "/" + emote + ".svg"; }
        function want(pack) {}
        function shop(pack) { return "https://ko-fi.com/crypto90/shop"; }
    }
    QtObject {
        id: entrances
        readonly property int revision: 0
        readonly property var entrances: stage.shopData.entrances || []
        function picture(e, piece) { return e === "hello" ? "qrc:/entrances/hello/" + piece + ".svg" : stage.base + "entrances/" + e + "/" + piece + ".svg"; }
        function ready(e) { return true; }
        function want(e) {}
        function font(e) { return ""; }
        function shop(e) { return "https://ko-fi.com/crypto90/shop"; }
        function refresh() {}
    }
    QtObject {
        id: friends
        // What can be bought: the page's catalogue (gift.js, the same entries as the app's), worked out by shopdata.py
        function giftCatalogue(looks, skinList, pieces) {
            const items = stage.shopData.items || [];
            if (!stage.members)
                return items;
            const of = (tier, name, line, prices) => prices.map((p) => ({ what: "member:" + tier + "-" + p[0], name: name + ", " + p[2], line: line, price: p[1], kofi: "aaaaaa1111", option: p[2] }));
            return items.concat(of("supporter", "Supporter", "Every look and every skin while it runs, new ones too", [[1, "4 €", "1 month"], [3, "12 €", "3 months"], [6, "22 €", "6 months"]]),
                                of("streamer", "Streamer", "Everything in Supporter, and a look made just for them", [[1, "9 €", "1 month"], [3, "27 €", "3 months"], [6, "50 €", "6 months"], [12, "90 €", "1 year"]]),
                                of("venue", "Venue", "Everything in Supporter, for up to 4 consoles", [[1, "29 €", "1 month"], [3, "87 €", "3 months"], [6, "160 €", "6 months"], [12, "290 €", "1 year"]]));
        }
        function giftWhatOf() { return ""; }
    }

    Component.onCompleted: {
        Chiaki.scenes = scenes;
        Chiaki.skins = skins;
        Chiaki.emotes = emotes;
        Chiaki.entrances = entrances;
        Chiaki.friends = friends;
        Chiaki.owned = { items: [], all: stage.all };
    }
    // The shot's parameters come after the scene is made: the shop opens once they are there
    Timer {
        interval: 60
        running: true
        onTriggered: {
            Chiaki.owned = { items: [], all: stage.all };
            shopLoader.active = true;
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#0c0a1d"
    }

    Loader {
        id: shopLoader
        anchors.fill: parent
        anchors.margins: 24
        active: false
        sourceComponent: App.Shop {
            id: theShop
            Component.onCompleted: {
                start({ mode: stage.view === "friend" ? "friend" : "me", friend: stage.view === "friend" ? { fp: "nova", name: "Nova", owned: { items: [], all: false } } : null,
                        who: { name: "Alex", picture: "", plate: "" }, only: stage.only, what: stage.what });
                scrollLater.start();
            }
            Timer {
                id: scrollLater
                interval: 400
                onTriggered: {
                    // the shop's own scrolling area: the tallest flickable in it
                    const found = [];
                    const walk = (o) => {
                        if (!o)
                            return;
                        if (String(o).startsWith("QQuickFlickable") && o.contentHeight > 600)
                            found.push(o);
                        const kids = o.children || [];
                        for (let i = 0; i < kids.length; ++i)
                            walk(kids[i]);
                    };
                    walk(theShop);
                    const look = (o) => {
                        if (o && o.see && o.pieces && stage.see)
                            o.see(stage.see);
                        const kids = o ? o.children || [] : [];
                        for (let i = 0; i < kids.length; ++i)
                            look(kids[i]);
                    };
                    look(theShop);
                    if (found.length)
                        found[0].contentY = Number(stage.scroll) || 0;
                }
            }
        }
    }
}
