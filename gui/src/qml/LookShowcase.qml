import QtQuick
import QtQuick.Shapes

import org.streetpea.chiaking

import "controls" as C
import "controls/padshapes.js" as Shapes
import "controls/emotemotion.js" as EmoteMotion
import "controls/entrancemotion.js" as EntranceMotion

// A look's whole set at once, as this week's look's window shows it (WeeklyLookNotice.qml), for the shop's
// banner (Shop.qml): its controller skin large in the look's light, playing by itself; its emotes round it,
// one after another coming alive; your arrival with its entrance; you with its nameplate; each named with a
// small word. Each piece only where the look has it. The left part (free) is the banner's words'; on a narrow
// shop only the skin and its emotes. A preview shows; it never grants: nothing here is worn or sent.
Item {
    id: show

    /** The look as the project's list has it (Chiaki.scenes.storeLooks): id, accent, skin, ... */
    property var look: null
    /** Seen now: only then does it move. */
    property bool running: true
    /** The share of the width on the left the banner's words take. */
    property real free: 0.4
    /** A narrow shop: the skin and its emotes only. */
    property bool narrow: false
    /** Your name and picture (the shop's who), else the app's own. */
    property string name: Chiaki.settings.coplayName || qsTr("You")
    property string picture: Chiaki.settings.coplayAvatarUrl

    readonly property string lookId: look ? (look.id || "") : ""
    readonly property color accent: look && look.accent ? look.accent : C.Theme.focus
    readonly property color accentLight: Qt.tint(show.accent, Qt.rgba(1, 1, 1, 0.3))

    // ---- the look's own pieces, where it has them (as WeeklyLookNotice.qml and LookSetStage.qml find them)
    /** Its skin: its own (family "look"), or the one it was made for (the list's "skin"), drawn once its file is here. */
    readonly property var skin: {
        if (!show.lookId)
            return null;
        const made = show.look && show.look.skin ? show.look.skin : "";
        return (Chiaki.skins ? Chiaki.skins.skins : []).find((s) => (s.family === "look" && s.look === show.lookId) || (made && s.id === made)) || null;
    }
    readonly property bool hasSkin: !!show.skin && (show.skin.store || "").length > 0
    readonly property string plateId: {
        if (!show.lookId)
            return "";
        const served = Chiaki.skins ? (Chiaki.skins.servedPlates || []) : [];
        const p = served.find((x) => x.look === show.lookId) || served.find((x) => x.id === show.lookId);
        return p ? p.id : "";
    }
    readonly property var emotePack: {
        if (!show.lookId)
            return null;
        const known = EmoteMotion.setPackData(Chiaki.emotes ? Chiaki.emotes.packData : []);
        return known.find((p) => p.id !== "free" && (p.look === show.lookId || p.id === show.lookId)) || null;
    }
    readonly property var entrance: {
        if (!show.lookId)
            return null;
        const known = EntranceMotion.setEntranceData(Chiaki.entrances ? Chiaki.entrances.entrances : []);
        return known.find((e) => e.id !== "hello" && (e.look === show.lookId || e.id === show.lookId)) || null;
    }
    readonly property string padShape: {
        const chosen = Chiaki.skins ? (Chiaki.skins.shape || "") : "";
        if (chosen.length > 0)
            return chosen;
        const kinds = (Chiaki.controllers || []).map((c) => c.kind || 3);
        const held = kinds.indexOf(1) >= 0 ? 1 : (kinds.length ? kinds[0] : 0);
        return held ? Shapes.shapeOfKind(held) : "ds";
    }
    /** Its emote pack and entrance come as signed files: asked for as the look comes on. */
    function want() {
        if (!show.lookId)
            return;
        if (Chiaki.emotes)
            Chiaki.emotes.want(show.lookId);
        if (Chiaki.entrances)
            Chiaki.entrances.want(show.lookId);
    }
    onLookIdChanged: {
        show.t = 0;
        want();
    }
    Component.onCompleted: want()

    /** Seconds since the look came on: everything moves by this. */
    property real t: 0
    property var pad: null
    FrameAnimation {
        running: show.running && show.visible
        onTriggered: {
            show.t += frameTime;
            show.pad = show.hasSkin ? Shapes.demoPad(show.t + 3) : null;
        }
        onRunningChanged: if (!running) show.pad = null
    }

    /** A small word naming a piece, in the look's light. */
    component Callout: Text {
        textFormat: Text.PlainText
        font.pixelSize: 10
        font.weight: Font.ExtraBold
        font.letterSpacing: 1.5
        font.capitalization: Font.AllUppercase
        color: show.accentLight
        style: Text.Raised
        styleColor: Qt.rgba(0, 0, 0, 0.5)
    }

    // ---- where everything stands: the skin right of the words, your arrival and you between them
    readonly property real skinWidth: show.narrow ? Math.min(width * 0.36, height * 0.95) : Math.min(width * 0.25, height * 0.95)
    Item {
        id: spot
        x: show.narrow ? show.width * 0.6 : show.width * 0.765
        y: show.height * 0.54
    }
    readonly property real ringX: show.skinWidth * 0.82
    readonly property real ringY: show.height * 0.42
    readonly property real emoteSize: Math.round(show.height * (show.narrow ? 0.17 : 0.135))
    readonly property real middle: show.free + (0.765 - show.free) / 2 - 0.04

    // The look's light where its skin stands
    Shape {
        anchors.fill: parent
        ShapePath {
            strokeWidth: 0
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: spot.x
                centerY: spot.y
                focalX: spot.x
                focalY: spot.y - show.height * 0.12
                centerRadius: show.skinWidth * 1.1
                GradientStop { position: 0; color: Qt.rgba(show.accent.r, show.accent.g, show.accent.b, 0.42) }
                GradientStop { position: 0.55; color: Qt.rgba(show.accent.r, show.accent.g, show.accent.b, 0.1) }
                GradientStop { position: 1; color: "transparent" }
            }
            PathRectangle { width: show.width; height: show.height }
        }
    }

    // ---- its entrance: your arrival, played, held a while, gone, and again
    C.EntranceView {
        id: arrival
        anchors.fill: parent
        visible: !show.narrow && !!show.entrance
        readonly property real p: show.t % 6.4
        entrance: show.entrance ? show.entrance.id : "hello"
        elapsed: p < 2.2 ? p : p < 5.4 ? 2.2 : Math.min(3.8, 2.2 + (p - 5.4) * 1.6)
        name: show.name
        picture: show.picture
        accent: show.accent
        atX: show.middle
        atY: 0.3
        unit: show.height * 0.072
        art: (e, piece) => Chiaki.entrances ? Chiaki.entrances.picture(e, piece) : ""
    }

    Callout {
        visible: arrival.visible
        x: show.width * show.middle - implicitWidth / 2
        y: show.height * 0.3 - show.height * 0.072 * 1.05 - implicitHeight - 8
        text: show.entrance ? qsTr("Entrance · %1").arg(show.entrance.name) : ""
    }

    // ---- you, with its nameplate: your picture in its ring, your name in its colours
    Column {
        visible: !show.narrow && show.plateId.length > 0
        x: show.width * show.middle - width / 2
        y: show.height - height - 24
        spacing: 7

        Callout {
            text: qsTr("Nameplate")
        }

        Row {
            spacing: 14

            Item {
                width: Math.round(show.height * 0.15)
                height: width
                anchors.verticalCenter: parent.verticalCenter

                C.Avatar {
                    id: youPicture
                    anchors.fill: parent
                    source: show.picture
                    name: show.name || "?"
                }

                C.Nameplate {
                    anchors.centerIn: youPicture
                    radius: youPicture.width / 2
                    plateId: show.plateId
                    running: show.running && show.visible
                }
            }

            C.NameText {
                anchors.verticalCenter: parent.verticalCenter
                text: show.name
                plateId: show.plateId
                pixelSize: Math.round(show.height * 0.058)
                weight: Font.ExtraBold
                maxWidth: show.width * 0.16
            }
        }
    }

    // ---- its controller skin, large, in the look's light
    C.SkinPad {
        id: bigSkin
        visible: show.hasSkin
        store: show.hasSkin ? show.skin.store : ""
        shape: show.padShape
        pad: show.pad
        factor: show.skinWidth / 807
        x: spot.x - width / 2
        y: spot.y - height / 2 + 4 * Math.sin(show.t * 1.1)
        rotation: -5 + 1.5 * Math.sin(show.t * 0.7)
    }

    Callout {
        visible: show.hasSkin && !show.narrow
        x: spot.x - implicitWidth / 2
        y: Math.min(show.height - implicitHeight - 6, spot.y + bigSkin.height / 2 + 10)
        text: show.skin ? qsTr("Controller skin · %1").arg(show.skin.name) : ""
    }

    // ---- its emotes round the skin like stickers on a ring from its top left to its lower right, one after
    // another playing
    Repeater {
        model: show.emotePack ? show.emotePack.emotes : []

        C.EmoteView {
            required property var modelData
            required property int index
            readonly property int count: show.emotePack ? show.emotePack.emotes.length : 1
            readonly property real angle: (222 + 173 * index / Math.max(1, count - 1)) * Math.PI / 180
            readonly property bool alive: Math.floor(show.t / 1.1) % count === index
            size: Math.round(show.emoteSize * (index % 2 ? 0.88 : 1.0))
            pack: show.emotePack ? show.emotePack.id : ""
            emote: modelData.id
            seed: index
            rotation: (index % 3 - 1) * 8
            x: spot.x + show.ringX * Math.cos(angle) - size / 2
            y: spot.y + show.ringY * Math.sin(angle) - size / 2 + 4 * Math.sin(show.t * 1.4 + index * 1.7)
            elapsed: alive ? (show.t % 1.1) : -1
        }
    }

    Callout {
        visible: !!show.emotePack && !show.narrow
        x: spot.x - implicitWidth / 2
        y: Math.max(4, spot.y - show.ringY - show.emoteSize * 0.5 - implicitHeight - 4)
        text: show.emotePack ? qsTr("%1 emotes").arg(show.emotePack.emotes.length) : ""
    }
}
