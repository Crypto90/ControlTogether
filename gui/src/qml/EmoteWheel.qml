import QtQuick
import QtQuick.Shapes

import "controls" as C
import "controls/emotemotion.js" as Motion
import org.streetpea.chiaking
import "controls/pieces.js" as Pieces

// While Create (Share, View) is held on a controller: the eight emotes of the pack, four on
// the D-pad and four on the face buttons, where the thumb finds them. L1 and R1 switch packs.
// The game gets neither Create nor what is pressed with it. On the page: web/js/hud.js.
Rectangle {
    id: wheel

    property string packId: "free"
    /** "Create", "Share" or "View". */
    property string holdName: "Create"
    /** "ps" or "xbox": which symbols the face buttons have. */
    property string padKind: "ps"
    /** The emote just sent from here (0 to 7), lit while it plays; -1 for none. */
    property int lit: -1
    property real litElapsed: -1
    property bool more: known.length > 1

    /** Its pack: the app's own or a look's that came as data (Chiaki.emotes.packData). */
    readonly property var known: Pieces.packs(Chiaki.emotes)
    readonly property var pack: known.find((p) => p.id === packId) || known[0]

    width: 548
    height: 262
    radius: 26
    color: Qt.rgba(12 / 255, 10 / 255, 26 / 255, 0.86)
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.14)

    readonly property var faceSymbols: padKind === "xbox"
        ? [{ t: "Y", c: "#f5c542" }, { t: "B", c: "#f0466e" }, { t: "A", c: "#34d399" }, { t: "X", c: "#4ea8ff" }]
        : [{ t: "△", c: "#34d399" }, { t: "○", c: "#f0466e" }, { t: "✕", c: "#7c9bff" }, { t: "□", c: "#f07ad0" }]
    // Up, right, down, left
    readonly property var spots: [Qt.point(0, -64), Qt.point(64, 0), Qt.point(0, 64), Qt.point(-64, 0)]

    Row {
        id: head
        x: 20
        y: 16
        spacing: 8
        Text {
            anchors.verticalCenter: parent.verticalCenter
            color: C.Theme.textSoft
            font.pixelSize: 13
            font.weight: Font.Bold
            text: qsTr("Holding")
        }
        C.Keycap {
            anchors.verticalCenter: parent.verticalCenter
            small: true
            text: wheel.holdName
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            color: C.Theme.textSoft
            font.pixelSize: 13
            font.weight: Font.Bold
            text: qsTr("· press to send")
        }
    }

    Row {
        visible: wheel.more
        anchors.right: parent.right
        anchors.rightMargin: 18
        y: 16
        spacing: 6
        C.Keycap { anchors.verticalCenter: parent.verticalCenter; small: true; text: "L1" }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            color: wheel.pack.premium ? "#ffd84d" : C.Theme.text
            font.pixelSize: 13
            font.weight: Font.ExtraBold
            textFormat: Text.PlainText
            text: (wheel.pack.premium ? "✦ " : "") + wheel.pack.name
        }
        C.Keycap { anchors.verticalCenter: parent.verticalCenter; small: true; text: "R1" }
    }

    component Spot: Item {
        id: spot
        required property int number
        property string badge: ""
        property color badgeColor: "white"
        readonly property bool on: wheel.lit === number
        width: 58
        height: 58
        Rectangle {
            anchors.fill: parent
            radius: 18
            color: spot.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.32) : Qt.rgba(1, 1, 1, 0.05)
            border.width: spot.on ? 2 : 1
            border.color: spot.on ? "#b07cff" : Qt.rgba(1, 1, 1, 0.1)
        }
        C.EmoteView {
            anchors.centerIn: parent
            size: 44
            pack: wheel.pack.id
            emote: wheel.pack.emotes[spot.number].id
            elapsed: spot.on ? wheel.litElapsed : -1
        }
        Rectangle {
            visible: spot.badge.length > 0
            x: parent.width - width + 4
            y: parent.height - height + 4
            width: 20
            height: 20
            radius: 10
            color: "#15122b"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.2)
            Text {
                anchors.centerIn: parent
                color: spot.badgeColor
                font.pixelSize: wheel.padKind === "xbox" ? 11 : 12
                font.weight: Font.ExtraBold
                textFormat: Text.PlainText
                text: spot.badge
            }
        }
    }

    // The D-pad: 1 to 4
    Item {
        id: dpadSide
        x: 38
        y: 54
        width: 180
        height: 190

        Shape {
            anchors.centerIn: parent
            width: 36
            height: 36
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: Qt.rgba(1, 1, 1, 0.16)
                strokeColor: Qt.rgba(1, 1, 1, 0.35)
                strokeWidth: 1.2
                PathSvg { path: "M13 2 h10 a2 2 0 0 1 2 2 v9 h9 a2 2 0 0 1 2 2 v6 a2 2 0 0 1 -2 2 h-9 v9 a2 2 0 0 1 -2 2 h-10 a2 2 0 0 1 -2 -2 v-9 h-9 a2 2 0 0 1 -2 -2 v-6 a2 2 0 0 1 2 -2 h9 v-9 a2 2 0 0 1 2 -2 z" }
            }
        }

        Repeater {
            model: 4
            Spot {
                required property int index
                number: index
                x: dpadSide.width / 2 + wheel.spots[index].x - width / 2
                y: dpadSide.height / 2 + wheel.spots[index].y - height / 2
            }
        }
    }

    // The face buttons: 5 to 8
    Item {
        id: faceSide
        x: wheel.width - 38 - width
        y: 54
        width: 180
        height: 190

        Repeater {
            model: 4
            Rectangle {
                required property int index
                x: faceSide.width / 2 + wheel.spots[index].x * 0.16 - 5
                y: faceSide.height / 2 + wheel.spots[index].y * 0.16 - 5
                width: 10
                height: 10
                radius: 5
                color: wheel.faceSymbols[index].c
                opacity: 0.8
            }
        }

        Repeater {
            model: 4
            Spot {
                required property int index
                number: 4 + index
                badge: wheel.faceSymbols[index].t
                badgeColor: wheel.faceSymbols[index].c
                x: faceSide.width / 2 + wheel.spots[index].x - width / 2
                y: faceSide.height / 2 + wheel.spots[index].y - height / 2
            }
        }
    }
}
