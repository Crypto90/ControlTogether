import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking
import "controls" as C

// What a gift is, as a picture (friendgift.h): a controller skin drawn on a controller, a look's
// preview, a set of matching skins (a pair turned to each other, four fanned out as a hand of
// cards), the "4" of any four skins, the heart of a year as a supporter. Over the gift's design
// (winter, ginger, neon: the colours of controltogether.com/gift). Fills its size.
Item {
    id: pic

    /** The gift's "what": skin:<id>, look:<id>, lookskin:<id>, match:<set>, four, year. */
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

    /** The look of this gift (a look or a look with its skin, or the look a skin is made for). */
    readonly property var look: {
        const list = Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : [];
        let id = kind === "look" || kind === "lookskin" ? itemId : "";
        if (kind === "skin" && skin && skin.look)
            id = skin.look;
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
            if ((kind === "skin" && s.id === itemId) || (kind === "lookskin" && s.look === itemId))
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
        source: pic.look && pic.look.previewUrl && (pic.kind === "look" || pic.kind === "lookskin") ? pic.look.previewUrl : ""
    }
    MultiEffect {
        anchors.fill: parent
        visible: preview.status === Image.Ready
        source: preview
        maskEnabled: true
        maskSource: roundMask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
        brightness: pic.kind === "lookskin" ? -0.18 : 0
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
        visible: (pic.kind === "skin" || pic.kind === "lookskin") && ready
        store: pic.skin ? pic.skin.store || "" : ""
        // As wide as fits, the controller's own height kept (its viewBox is about 868 x 672)
        factor: Math.min(pic.width * (pic.kind === "lookskin" ? 0.62 : 0.8), pic.height * (pic.kind === "lookskin" ? 0.78 : 0.92) * 868 / 672) / 807
    }

    // Any four, a year, or a skin whose file is not here yet: big words in the design's colours
    Item {
        id: words
        anchors.fill: parent
        visible: pic.kind === "four" || pic.kind === "year" || (pic.kind === "skin" && !pad.visible) || (pic.kind === "match" && !set.visible)
                 || (pic.kind === "look" && preview.status !== Image.Ready) || (pic.kind === "lookskin" && preview.status !== Image.Ready && !pad.visible)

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
