import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking
import "controls" as C
import "controls/emotemotion.js" as Motion
import "controls/entrancemotion.js" as Entrance
import "controls/nameplates.mjs" as Plates
import "controls/pieces.js" as Pieces

// What a gift is, as a picture (friendgift.h): a controller skin drawn on a controller; a look as its
// scenes, one after another (Starting soon, then those the looks server shows of it: lobby, be right back,
// play with us, technical difficulties, thanks for watching), with its skin in front for a look with its
// skin; a look's whole set as all of it at once on its background (its skin, three of its emotes, its
// nameplate round a picture); a nameplate round a picture with a name in its colours, as the friends list
// shows it; three of an emote pack's emotes; an entrance's banner as it arrives; a set of matching skins (a
// pair turned to each other, four fanned out as a hand of cards), the "4" of any four skins, the heart of a
// year as a supporter. A look's piece stands on its look's background without words (never on a scene and
// its words). Over the gift's design (winter, ginger, neon: the colours of controltogether.com/gift). Fills
// its size.
Item {
    id: pic

    /** The gift's "what": skin:<id>, look:<id>, lookskin:<id>, match:<set>, set:<look>, plate:<id>, emotes:<pack>, entrance:<id>, four, year. */
    property string what: ""
    /** winter, ginger or neon. */
    property string design: "winter"
    /** Rounded corners; 0 for a square cut (the card cuts its own). */
    property real radius: 12
    /** It moves: a look's scenes one after another, an entrance arriving (the shop's cards while seen). */
    property bool animate: false
    /**
     * A list's card (the shop's): still but while `animate` (pointed at or focused), its nameplate too, and back to
     * its first scene after; a whole row of cards moving at once flickers (1.3.5).
     */
    property bool held: false
    onAnimateChanged: if (!animate && held) slide = 0
    /** The name on a nameplate's or an entrance's picture. */
    property string name: qsTr("You")
    /**
     * The picture in a nameplate, a whole set's and an entrance (the shop's: one's own, or the friend's a gift is for,
     * as its banner): "" for their initial on the brand's colours (C.Avatar), and a quiet head and shoulders with no
     * name of their own either.
     */
    property string picture: ""
    readonly property bool personal: picture.length > 0 || name !== qsTr("You")
    /**
     * On the screen now (a card in a long list tells it): only then does anything in it move, its nameplate
     * included. Off the screen it stands still.
     */
    property bool seen: true

    readonly property string kind: what.indexOf(":") > 0 ? what.split(":")[0] : what
    readonly property string itemId: what.indexOf(":") > 0 ? what.slice(what.indexOf(":") + 1) : ""
    readonly property var colours: ({
        winter: { top: "#13205a", bottom: "#060a24", glow: Qt.rgba(120 / 255, 180 / 255, 1, 0.30), words: ["#9fe1ff", "#d7c8ff"], ribbon: "#eef4ff" },
        ginger: { top: "#7a4426", bottom: "#341a0e", glow: Qt.rgba(1, 190 / 255, 120 / 255, 0.30), words: ["#fff4e3", "#ffc98f"], ribbon: "#d2263b" },
        neon: { top: "#1d0d46", bottom: "#07051a", glow: Qt.rgba(160 / 255, 90 / 255, 1, 0.34), words: ["#59e3ff", "#c08bff"], ribbon: "#ff4fa3" }
    })[design] || null
    readonly property var c: colours || ({ top: "#13205a", bottom: "#060a24", glow: Qt.rgba(120 / 255, 180 / 255, 1, 0.30), words: ["#9fe1ff", "#d7c8ff"], ribbon: "#eef4ff" })

    /** An emote pack the server lists ({id, name, kofi, look}), for emotes:<pack>. */
    readonly property var pack: {
        const list = kind === "emotes" && Chiaki.emotes ? Chiaki.emotes.packs || [] : [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === itemId)
                return list[i];
        }
        return null;
    }
    /** The look of this gift (a look, its set or its pieces, or the look a skin is made for). */
    readonly property var look: {
        const list = Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : [];
        let id = kind === "look" || kind === "lookskin" || kind === "set" || kind === "entrance" ? itemId : "";
        if (kind === "skin" && skin && skin.look)
            id = skin.look;
        if (kind === "emotes" && pack && pack.look)
            id = pack.look;
        if (kind === "plate") {
            const plates = Chiaki.skins ? Chiaki.skins.servedPlates || [] : [];
            for (let j = 0; j < plates.length; ++j) {
                if (plates[j].id === itemId)
                    id = plates[j].look || "";
            }
        }
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === id)
                return list[i];
        }
        return null;
    }
    /** The skin of this gift (a skin, or a look's own skin). */
    readonly property var skin: {
        const list = Chiaki.skins ? Chiaki.skins.skins || [] : [];
        // a look's own skin, or the one it was made for (the list's "skin": a skin out before it, a matching one)
        const made = (kind === "lookskin" || kind === "set") && look && look.skin ? look.skin : "";
        let named = null;
        for (let i = 0; i < list.length; ++i) {
            const s = list[i];
            if ((kind === "skin" && s.id === itemId) || ((kind === "lookskin" || kind === "set") && (s.look === itemId || (made && s.id === made))))
                return s;
            // an earned set's skin, of the same name as its look and naming none (Kindred's: earned with friends)
            if (kind === "set" && s.id === itemId && s.earned && look && look.earned)
                named = s;
        }
        return named;
    }
    /** The look's pictures the server has: its scenes (Starting soon first) and its background without words. */
    readonly property var scenes: {
        if (!look || !look.previewUrl || (kind !== "look" && kind !== "lookskin"))
            return [];
        const more = look.showUrls || {};
        return [look.previewUrl].concat(["lobby", "brb", "play", "difficulties", "ending"].filter((n) => !!more[n]).map((n) => more[n]));
    }
    readonly property string ground: look && look.showUrls ? look.showUrls.ground || "" : ""
    /** A look's whole set: its nameplate (the server's of that look) and its emote pack, where it has them. */
    readonly property string setPlate: {
        if (kind !== "set")
            return "";
        const plates = Chiaki.skins ? Chiaki.skins.servedPlates || [] : [];
        for (let j = 0; j < plates.length; ++j) {
            if (plates[j].look === itemId)
                return plates[j].id;
        }
        // an earned set's, of the same name as its look and naming none (Kindred's)
        for (let j = 0; j < plates.length; ++j) {
            if (plates[j].id === itemId && plates[j].earned && look && look.earned)
                return plates[j].id;
        }
        return "";
    }
    readonly property var setPack: {
        if (kind !== "set")
            return null;
        const packs = Pieces.packs(Chiaki.emotes);
        for (let i = 0; i < packs.length; ++i) {
            if (packs[i].id !== "free" && (packs[i].look === itemId || packs[i].id === itemId))
                return packs[i];
        }
        return null;
    }
    // A set's emotes and an entrance come as signed files: asked for once (again for another piece, a card in a long
    // list being reused for the next)
    function wantFiles() {
        if (kind === "set" && Chiaki.emotes)
            Chiaki.emotes.want(itemId);
        if (kind === "entrance" && itemId !== "hello" && Chiaki.entrances)
            Chiaki.entrances.want(itemId);
    }
    Component.onCompleted: wantFiles()
    onWhatChanged: wantFiles()

    Rectangle {
        id: ground
        anchors.fill: parent
        radius: pic.radius
        gradient: Gradient {
            GradientStop { position: 0.0; color: pic.c.top }
            GradientStop { position: 1.0; color: pic.c.bottom }
        }
    }

    // A soft light behind what is shown: a light circle blurred, as a picture made once for each design (a blur run for
    // every card made long lists slow)
    Image {
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height) * 1.1 + 128
        height: width
        sourceSize: Qt.size(128, 128)
        smooth: true
        readonly property color g: pic.c.glow
        readonly property string rgb: "rgb(" + Math.round(g.r * 255) + "," + Math.round(g.g * 255) + "," + Math.round(g.b * 255) + ")"
        readonly property real a: g.a * 0.8
        source: "data:image/svg+xml;utf8," + encodeURIComponent("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>"
                + "<defs><radialGradient id='l'>"
                + "<stop offset='0' stop-color='" + rgb + "' stop-opacity='" + (a * 0.95).toFixed(3) + "'/>"
                + "<stop offset='0.3' stop-color='" + rgb + "' stop-opacity='" + (a * 0.8).toFixed(3) + "'/>"
                + "<stop offset='0.62' stop-color='" + rgb + "' stop-opacity='" + (a * 0.38).toFixed(3) + "'/>"
                + "<stop offset='1' stop-color='" + rgb + "' stop-opacity='0'/>"
                + "</radialGradient></defs><circle cx='50' cy='50' r='50' fill='url(#l)'/></svg>")
    }

    // The look's pictures: its scenes one after another (a look, a look with its skin), or its background
    // without words behind one of its pieces (a whole set, an emote pack, an entrance); darker behind what
    // stands in front. A nameplate and a skin of no look stand on the design.
    property int slide: 0
    /** A number of its own (from its id), so that the cards do not all change at once. */
    readonly property int pace: {
        let h = 0;
        for (let i = 0; i < pic.itemId.length; ++i)
            h = (h * 31 + pic.itemId.charCodeAt(i)) % 100003;
        return h;
    }
    Timer {
        interval: pic.held ? 1400 : 2200 + pic.pace % 1600
        repeat: true
        // a card's next scene at once as it is pointed at
        triggeredOnStart: pic.held
        running: pic.animate && pic.seen && pic.visible && pic.scenes.length > 1
        onTriggered: pic.slide = (pic.slide + 1) % pic.scenes.length
    }
    Item {
        id: backdrop
        anchors.fill: parent
        visible: preview.ready
        // its corners rounded and darker behind a piece: none of it for a look on a card (cut by the card itself)
        layer.enabled: visible && (pic.radius > 0 || pic.kind !== "look")
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: roundMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
            brightness: pic.kind === "look" ? 0 : pic.kind === "lookskin" ? -0.18 : pic.kind === "emotes" ? -0.16 : -0.1
        }
        // The scene showing and the next one loaded ahead: each fades in over the last once it is there, without a
        // flicker between them (C.CrossFadeImage)
        C.CrossFadeImage {
            id: preview
            anchors.fill: parent
            sourceWidth: 640
            duration: 700
            source: pic.scenes.length ? pic.scenes[pic.slide % pic.scenes.length]
                    : (pic.kind === "set" || pic.kind === "emotes" || pic.kind === "entrance") && pic.look
                      ? (pic.ground || (pic.kind === "set" ? pic.look.previewUrl || "" : "")) : ""
            next: pic.scenes.length > 1 ? pic.scenes[(pic.slide + 1) % pic.scenes.length] : ""
        }
    }
    // A look's scenes: which one shows, as small dots
    Row {
        visible: pic.animate && pic.scenes.length > 1
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 7
        z: 3
        spacing: 4
        Repeater {
            model: pic.scenes.length
            Rectangle {
                required property int index
                width: index === pic.slide ? 12 : 5
                height: 5
                radius: 2.5
                color: index === pic.slide ? "white" : Qt.rgba(1, 1, 1, 0.45)
                Behavior on width { NumberAnimation { duration: 200 } }
            }
        }
    }
    Rectangle {
        id: roundMask
        anchors.fill: parent
        radius: pic.radius
        visible: false
        layer.enabled: true
    }

    /** A set's skins (a gift of matching skins), in the list's order. */
    readonly property var members: {
        if (kind !== "match")
            return [];
        const list = Chiaki.skins ? Chiaki.skins.skins || [] : [];
        return list.filter((s) => s.set === itemId);
    }
    readonly property bool membersHere: members.length > 0 && members.every((s) => (s.store || "").length > 0)

    // A set of matching skins: a pair turned to each other, four fanned out as a hand of cards
    Item {
        id: set
        anchors.fill: parent
        visible: pic.kind === "match" && pic.membersHere
        readonly property int n: pic.members.length
        // each controller as wide as the set fits: a pair side by side, four overlapping
        readonly property real each: n > 2 ? Math.min(pic.width * 0.34, pic.height * 0.62 * 868 / 672) : Math.min(pic.width * 0.46, pic.height * 0.8 * 868 / 672)

        Repeater {
            model: pic.members

            C.SkinPad {
                required property var modelData
                required property int index
                readonly property real at: index - (set.n - 1) / 2
                x: (set.width - width) / 2 + at * (set.n > 2 ? set.each * 0.4 : set.each * 0.92)
                y: (set.height - height) / 2 + (set.n > 2 ? Math.abs(at) * set.each * 0.03 - set.each * 0.04 : 0)
                z: index
                rotation: set.n > 2 ? at * 9 : at * 14
                transformOrigin: set.n > 2 ? Item.Bottom : Item.Center
                store: modelData.store || ""
                factor: set.each / 807
            }
        }
    }

    // The skin: alone in the middle; with its look in a corner of its scenes; of a whole set left of the middle,
    // its emotes and its nameplate round it
    C.SkinPad {
        id: pad
        visible: (pic.kind === "skin" || pic.kind === "lookskin" || pic.kind === "set") && ready
        store: pic.skin ? pic.skin.store || "" : ""
        readonly property real share: pic.kind === "skin" ? 0.8 : pic.kind === "set" ? 0.5 : 0.42
        readonly property real tall: pic.kind === "skin" ? 0.92 : pic.kind === "set" ? 0.76 : 0.58
        // As wide as fits, the controller's own height kept (its viewBox is about 868 x 672)
        factor: Math.min(pic.width * share, pic.height * tall * 868 / 672) / 807
        x: pic.kind === "set" ? pic.width * 0.47 - width / 2 : pic.kind === "lookskin" ? pic.width - width - pic.width * 0.04 : (pic.width - width) / 2
        y: pic.kind === "lookskin" ? pic.height - height - pic.height * 0.08 : (pic.height - height) / 2
        z: 1
        rotation: pic.kind === "set" ? -5 : 0
    }

    /** The nameplate shown: its own, or a whole set's. */
    readonly property string plateShown: pic.kind === "plate" ? pic.itemId : pic.kind === "set" ? pic.setPlate : ""
    readonly property var plateData: {
        if (Chiaki.skins)
            Plates.addPlatesOf(Chiaki.skins.platesRevision, () => Chiaki.skins.servedPlates || []);
        return pic.plateShown ? Plates.nameplateOf(pic.plateShown) : null;
    }
    // A nameplate alone: on its own colours, softly
    Rectangle {
        anchors.fill: parent
        visible: pic.kind === "plate" && !!pic.plateData
        radius: pic.radius
        opacity: 0.38
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: pic.plateData && pic.plateData.ring ? pic.plateData.ring[0] : "#8c52ff" }
            GradientStop { position: 1.0; color: pic.plateData && pic.plateData.ring ? pic.plateData.ring[Math.min(2, pic.plateData.ring.length - 1)] : "#f0469b" }
        }
    }

    // A nameplate: round a picture in the design's colours, moving a little; alone with a name in its colours, as
    // the friends list shows it; in a whole set's corner small
    Item {
        id: plateBox
        anchors.fill: parent
        z: 2
        // Whether the nameplate is known (its own visible is false while this box is hidden)
        visible: (pic.kind === "plate" || pic.kind === "set") && !!pic.plateData
        readonly property real r: pic.kind === "set" ? Math.min(pic.width, pic.height) * 0.15 : Math.min(pic.width, pic.height) * 0.2
        readonly property real cx: pic.kind === "set" ? 12 + r * 1.2 : pic.width < 160 ? pic.width / 2 : pic.width * 0.3
        readonly property real cy: pic.kind === "set" ? pic.height - 12 - r * 1.2 : pic.height / 2

        // made only for a nameplate or a whole set (every other picture leaves it out)
        Loader {
            anchors.fill: parent
            active: plateBox.visible
            sourceComponent: Item {

                // Their picture (one's own in one's shop), else their initial
                C.Avatar {
                    visible: pic.personal
                    x: plateBox.cx - width / 2
                    y: plateBox.cy - height / 2
                    width: plateBox.r * 2
                    height: width
                    source: pic.picture
                    name: pic.name
                }
                Rectangle {
                    visible: !pic.personal
                    x: plateBox.cx - width / 2
                    y: plateBox.cy - height / 2
                    width: plateBox.r * 2
                    height: width
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: pic.c.words[0] }
                        GradientStop { position: 1.0; color: pic.c.words[1] }
                    }
                    // A head and shoulders, quietly
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: parent.height * 0.2
                        width: parent.width * 0.36
                        height: width
                        radius: width / 2
                        color: Qt.rgba(1, 1, 1, 0.55)
                    }
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: parent.height * 0.62
                        width: parent.width * 0.66
                        height: parent.height * 0.5
                        radius: width / 2
                        color: Qt.rgba(1, 1, 1, 0.55)
                    }
                    layer.enabled: true
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: plateRound
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1.0
                    }
                }
                Rectangle {
                    id: plateRound
                    width: plateBox.r * 2
                    height: width
                    radius: width / 2
                    visible: false
                    layer.enabled: true
                }
                C.Nameplate {
                    id: plateFrame
                    x: plateBox.cx - width / 2
                    y: plateBox.cy - height / 2
                    radius: plateBox.r
                    plateId: pic.plateShown
                    running: pic.visible && pic.seen && (!pic.held || pic.animate)
                }
                // The name in its colours, and a line under it, as a friend in the list (where there is room)
                Column {
                    visible: pic.kind === "plate" && pic.width >= 160
                    x: plateBox.cx + plateBox.r * 1.45
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    C.NameText {
                        text: pic.name
                        plateId: pic.plateShown
                        pixelSize: Math.round(Math.max(13, pic.height * 0.15))
                        weight: Font.ExtraBold
                        maxWidth: pic.width - plateBox.cx - plateBox.r * 1.6 - 8
                    }
                    Text {
                        textFormat: Text.PlainText
                        font.pixelSize: Math.round(Math.max(10, pic.height * 0.085))
                        font.weight: Font.Bold
                        color: Qt.rgba(1, 1, 1, 0.7)
                        text: qsTr("Online")
                    }
                }
            }
        }
    }

    // An emote pack: three of its emotes, the middle one in front
    Row {
        id: emoteRow
        readonly property bool inSet: pic.kind === "set"
        // a whole set's: in its lower right (its price and NEW stand at the top)
        x: inSet ? pic.width - width - 8 : (pic.width - width) / 2
        y: inSet ? pic.height - height - 8 : (pic.height - height) / 2
        z: 2
        spacing: -size * 0.18
        visible: (pic.kind === "emotes" || inSet) && shown > 0
        readonly property real size: inSet ? pic.height * 0.3 : Math.min(pic.width * 0.36, pic.height * 0.66)
        readonly property string packId: inSet ? (pic.setPack ? pic.setPack.id : "") : pic.itemId
        readonly property var emotes: {
            if (pic.kind !== "emotes" && !emoteRow.inSet)
                return [];
            // the pack's emotes come with its file (LiveEmotes' packData)
            const packs = Pieces.packs(Chiaki.emotes);
            for (let i = 0; i < packs.length; ++i) {
                if (packs[i].id === emoteRow.packId)
                    return packs[i].emotes.slice(0, 3);
            }
            return [];
        }
        property int shown: 0
        onPackIdChanged: shown = 0

        Repeater {
            model: emoteRow.emotes
            delegate: Image {
                required property var modelData
                required property int index
                width: emoteRow.size * (index === 1 ? 1 : 0.8)
                height: width
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                z: index === 1 ? 1 : 0
                rotation: index === 0 ? -10 : index === 2 ? 10 : 0
                fillMode: Image.PreserveAspectFit
                smooth: true
                // read without holding up the app (a shelf of packs makes many): the placeholder stays until all are here
                asynchronous: true
                sourceSize.width: 192
                source: Chiaki.emotes ? (Chiaki.emotes.revision, Chiaki.emotes.picture(emoteRow.packId, modelData.id)) : ""
                onStatusChanged: if (status === Image.Ready) emoteRow.shown++
            }
        }
    }

    // An entrance: its banner as everybody sees you arrive, at rest; arriving again and again while it moves, or once
    // more when asked (replay(): the shop's Hear it, with its sound)
    property real arrivedAt: 2.0
    property bool replaying: false
    /** Its file is here: it can be drawn. */
    readonly property bool arrivalReady: kind === "entrance" && (itemId === "hello" || !Chiaki.entrances || (Chiaki.entrances.revision, Chiaki.entrances.ready(itemId)))
    /** An entrance arrives once more from its start. */
    function replay() {
        if (pic.kind !== "entrance")
            return;
        pic.arrivedAt = 0;
        pic.replaying = true;
    }
    Timer {
        interval: 33
        repeat: true
        running: (pic.animate || pic.replaying) && pic.seen && pic.visible && pic.arrivalReady
        onTriggered: {
            // asked once: to its rest, then still
            if (pic.replaying && !pic.animate && pic.arrivedAt + 0.033 > Entrance.ENTRANCE_SECONDS) {
                pic.replaying = false;
                return;
            }
            if (pic.arrivedAt + 0.033 > Entrance.ENTRANCE_SECONDS)
                pic.replaying = false;
            pic.arrivedAt = pic.arrivedAt > Entrance.ENTRANCE_SECONDS + 1.4 ? 0 : pic.arrivedAt + 0.033;
        }
        onRunningChanged: if (!running) pic.arrivedAt = 2.0
    }
    // made only for an entrance (every other picture leaves it out)
    Loader {
        anchors.fill: parent
        z: 2
        active: pic.kind === "entrance"
        sourceComponent: C.EntranceView {
            clip: true
            visible: pic.arrivalReady
            entrance: pic.itemId
            elapsed: Math.min(pic.arrivedAt, Entrance.ENTRANCE_SECONDS - 0.01)
            name: pic.name
            picture: pic.picture
            accent: pic.look && pic.look.accent ? pic.look.accent : "#8c52ff"
            atY: 0.5
            unit: Math.min(pic.height * 0.2, pic.width / 7.6)
            art: (e, piece) => Chiaki.entrances ? Chiaki.entrances.picture(e, piece) : ""
            quick: true
        }
    }

    // ---- while its piece is on its way: a quiet placeholder (never the design with an empty sign), then the piece
    /** A piece to wait for (all but any four, a year, and the design alone). */
    readonly property bool needsPiece: kind !== "" && !signOnly
    /** Any four, a year or a membership for a time: a big sign, no piece of its own. */
    readonly property bool signOnly: kind === "four" || kind === "year" || kind === "member"
    /** Its piece is drawn: what shows of it is there. */
    readonly property bool here: {
        switch (pic.kind) {
        case "look":
            return preview.ready;
        case "lookskin":
        case "set":
            return preview.ready || pad.loaded;
        case "skin":
            return pad.loaded;
        case "match":
            return set.visible;
        case "plate":
            return plateBox.visible;
        case "emotes":
            return emoteRow.emotes.length > 0 && emoteRow.shown >= emoteRow.emotes.length;
        case "entrance":
            return pic.arrivalReady;
        }
        return true;
    }
    /** A piece that did not come in a while (its file on its way, or none): its sign instead. */
    property bool gaveUp: false
    onItemIdChanged: gaveUp = false
    Timer {
        interval: 15000
        running: pic.needsPiece && !pic.here && !pic.gaveUp && pic.visible
        onTriggered: pic.gaveUp = true
    }
    C.Shimmer {
        anchors.fill: parent
        z: 10
        radius: pic.radius
        waiting: pic.needsPiece && !pic.here && !pic.gaveUp
    }

    // Any four, a year, or a piece that did not come: big words in the design's colours, or the gift's sign (made only then)
    Loader {
        anchors.fill: parent
        active: pic.signOnly || (pic.needsPiece && pic.gaveUp && !pic.here)
        sourceComponent: Item {
        Text {
            id: big
            anchors.centerIn: parent
            visible: false
            layer.enabled: true
            textFormat: Text.PlainText
            font.pixelSize: Math.min(pic.height * 0.62, pic.width * 0.5)
            font.weight: Font.Black
            color: "white"
            text: pic.kind === "four" ? "4" : pic.kind === "year" ? "♥" : pic.kind !== "member" ? "🎁"
                  : pic.what.indexOf("streamer") > 0 ? "★" : pic.what.indexOf("venue") > 0 ? "♥×4" : "♥"
        }
        Rectangle {
            id: wordsFill
            anchors.fill: big
            visible: false
            layer.enabled: true
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: pic.c.words[0] }
                GradientStop { position: 1.0; color: pic.c.words[1] }
            }
        }
        MultiEffect {
            anchors.fill: big
            source: wordsFill
            maskEnabled: true
            maskSource: big
            visible: pic.signOnly
            layer.enabled: true
        }
        // A skin or look whose picture is not here: the gift's own sign, calm
        C.Icon {
            anchors.centerIn: parent
            visible: !pic.signOnly
            iconName: "gift"
            size: Math.min(pic.width, pic.height) * 0.42
            color: Qt.rgba(1, 1, 1, 0.85)
        }
        }
    }
}
