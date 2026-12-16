import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking
import "controls" as C
import "controls/emotemotion.js" as Motion

// What a gift is, as a picture (friendgift.h): a controller skin drawn on a controller, a look's
// preview, a set of matching skins (a pair turned to each other, four fanned out as a hand of
// cards), the "4" of any four skins, the heart of a year as a supporter; a look's whole set as the
// look with its skin, a nameplate round a picture over its look, three of an emote pack's emotes.
// Over the gift's design (winter, ginger, neon: the colours of controltogether.com/gift). Fills its size.
Item {
    id: pic

    /** The gift's "what": skin:<id>, look:<id>, lookskin:<id>, match:<set>, set:<look>, plate:<id>, emotes:<pack>, entrance:<id>, four, year. */
    property string what: ""
    /** winter, ginger or neon. */
    property string design: "winter"
    /** Rounded corners; 0 for a square cut (the card cuts its own). */
    property real radius: 12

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
        for (let i = 0; i < list.length; ++i) {
            const s = list[i];
            if ((kind === "skin" && s.id === itemId) || ((kind === "lookskin" || kind === "set") && s.look === itemId))
                return s;
        }
        return null;
    }

    Rectangle {
        id: ground
        anchors.fill: parent
        radius: pic.radius
        gradient: Gradient {
            GradientStop { position: 0.0; color: pic.c.top }
            GradientStop { position: 1.0; color: pic.c.bottom }
        }
    }

    // A soft light behind what is shown
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height) * 1.1
        height: width
        radius: width / 2
        color: pic.c.glow
        opacity: 0.8
        layer.enabled: true
        layer.effect: MultiEffect { blurEnabled: true; blurMax: 64; blur: 1.0 }
    }

    // A look: its preview, with the skin in front for a look with its skin
    Image {
        id: preview
        anchors.fill: parent
        visible: false
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        sourceSize.width: 640
        source: pic.look && pic.look.previewUrl && pic.kind !== "skin" ? pic.look.previewUrl : ""
    }
    MultiEffect {
        anchors.fill: parent
        visible: preview.status === Image.Ready
        source: preview
        maskEnabled: true
        maskSource: roundMask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
        // Darker behind what stands in front of it
        brightness: pic.kind === "look" ? 0 : pic.kind === "plate" || pic.kind === "emotes" ? -0.3 : -0.18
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

    C.SkinPad {
        id: pad
        anchors.centerIn: parent
        visible: (pic.kind === "skin" || pic.kind === "lookskin" || pic.kind === "set") && ready
        store: pic.skin ? pic.skin.store || "" : ""
        // As wide as fits, the controller's own height kept (its viewBox is about 868 x 672)
        factor: Math.min(pic.width * (pic.kind === "skin" ? 0.8 : 0.62), pic.height * (pic.kind === "skin" ? 0.92 : 0.78) * 868 / 672) / 807
    }

    // A nameplate: round a picture in the design's colours, moving a little
    Item {
        id: plateBox
        anchors.fill: parent
        // Whether the nameplate is known (its own visible is false while this box is hidden)
        visible: pic.kind === "plate" && !!plateFrame.plate
        readonly property real r: Math.min(pic.width, pic.height) * 0.19

        Rectangle {
            anchors.centerIn: parent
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
            anchors.centerIn: parent
            radius: plateBox.r
            plateId: pic.kind === "plate" ? pic.itemId : ""
            running: pic.visible
        }
    }

    // An emote pack: three of its emotes, the middle one in front
    Row {
        id: emoteRow
        anchors.centerIn: parent
        spacing: -size * 0.18
        visible: pic.kind === "emotes" && shown > 0
        readonly property real size: Math.min(pic.width * 0.36, pic.height * 0.66)
        readonly property var emotes: {
            // the pack's emotes come with its file (LiveEmotes' packData)
            const packs = Motion.setPackData(Chiaki.emotes ? Chiaki.emotes.packData : []);
            for (let i = 0; i < packs.length; ++i) {
                if (packs[i].id === pic.itemId)
                    return packs[i].emotes.slice(0, 3);
            }
            return [];
        }
        property int shown: 0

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
                sourceSize.width: 192
                source: Chiaki.emotes ? (Chiaki.emotes.revision, Chiaki.emotes.picture(pic.itemId, modelData.id)) : ""
                onStatusChanged: if (status === Image.Ready) emoteRow.shown++
            }
        }
    }

    // Any four, a year, or a skin whose file is not here yet: big words in the design's colours
    Item {
        id: words
        anchors.fill: parent
        visible: pic.kind === "four" || pic.kind === "year" || (pic.kind === "skin" && !pad.visible) || (pic.kind === "match" && !set.visible)
                 || ((pic.kind === "look" || pic.kind === "entrance") && preview.status !== Image.Ready)
                 || ((pic.kind === "lookskin" || pic.kind === "set") && preview.status !== Image.Ready && !pad.visible)
                 || (pic.kind === "plate" && !plateBox.visible) || (pic.kind === "emotes" && !emoteRow.visible && preview.status !== Image.Ready)

        Text {
            id: big
            anchors.centerIn: parent
            visible: false
            layer.enabled: true
            textFormat: Text.PlainText
            font.pixelSize: Math.min(pic.height * 0.62, pic.width * 0.5)
            font.weight: Font.Black
            color: "white"
            text: pic.kind === "four" ? "4" : pic.kind === "year" ? "♥" : "🎁"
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
            visible: pic.kind === "four" || pic.kind === "year"
            layer.enabled: true
        }
        // A skin or look whose picture is not here: the gift's own sign, calm
        C.Icon {
            anchors.centerIn: parent
            visible: pic.kind !== "four" && pic.kind !== "year"
            iconName: "gift"
            size: Math.min(pic.width, pic.height) * 0.42
            color: Qt.rgba(1, 1, 1, 0.85)
        }
    }
}
