import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "controls" as C

// After a good session, once in a while and never for a supporter (Main.qml says when): who played
// and for how long, that the app is free, and the ways to help as one: a supporter, a controller
// skin, a gift for a friend, or once on Ko-fi. Not now just closes it.
C.ModalDialog {
    id: notice
    /** How long the session lasted, in minutes. */
    property int minutes: 0
    /** The others who played, as the session's list had them: [{ name, avatarUrl, pad, store }] (pad: controls/PadBadge.qml). */
    property var people: []
    /** Ko-fi, the controller skins, and a gift for a friend: Main.qml opens them. */
    signal support()
    signal skins()
    signal gift()
    /** The evening's pictures are there (gamenight.h): a way to them under the ways to help. */
    property bool nightReady: false
    signal night()

    readonly property var shown: (notice.people || []).slice(0, 5)
    readonly property string names: {
        const n = (notice.people || []).map((p) => p.name || "").filter((s) => s.length > 0);
        if (n.length === 0)
            return "";
        if (n.length > 4)
            return qsTr("%1 and %n others", "", n.length - 3).arg(n.slice(0, 3).join(", "));
        if (n.length === 1)
            return n[0];
        return qsTr("%1 and %2").arg(n.slice(0, -1).join(", ")).arg(n[n.length - 1]);
    }
    /** The gift, for whom was there: a skin or a look for the first ones by name. */
    readonly property string giftLine: {
        const n = (notice.people || []).map((p) => p.name || "").filter((s) => s.length > 0);
        if (n.length === 0)
            return qsTr("A skin or a look for a friend");
        if (n.length === 1)
            return qsTr("A skin or a look for %1").arg(n[0]);
        return qsTr("A skin or a look for %1 or %2").arg(n.slice(0, Math.min(n.length, 3) - 1).join(", ")).arg(n[Math.min(n.length, 3) - 1]);
    }
    readonly property string duration: notice.minutes >= 60
        ? qsTr("%1 h %2 min").arg(Math.floor(notice.minutes / 60)).arg(notice.minutes % 60)
        : qsTr("%n min", "", Math.max(1, notice.minutes))

    kind: "app"
    iconName: "heart"
    kicker: notice.names.length > 0 ? qsTr("%1 with %2").arg(notice.duration).arg(notice.names) : notice.duration
    title: qsTr("Hope you had a good time together")
    size: "medium"
    bodyBesideBadge: false
    glowColour: Qt.rgba(1.0, 0.42, 0.55, 0.26)
    kickerColour: "#ffb3c4"
    primaryText: qsTr("Open Ko-fi")
    secondaryText: qsTr("Not now")
    onPrimaryChosen: notice.support()
    // The three ways are in the ring too (Up from the answers), for a controller and a TV's remote
    picks: 3
    onPicked: (index) => notice.go(["support", "skins", "gift"][index])

    /** One of the ways chosen: the card closes and Main.qml opens its place. */
    function go(way) {
        notice.close();
        if (way === "skins")
            notice.skins();
        else if (way === "gift")
            notice.gift();
        else
            notice.support();
    }

    // Who was there: their pictures side by side, a little over each other; with their controllers
    // (controls/PadBadge.qml), a little apart, each one's controller in front of their picture
    readonly property bool withPads: notice.shown.some((p) => !!p.pad)

    Item {
        visible: notice.shown.length > 0
        width: parent ? parent.width : 452
        height: visible ? (notice.withPads ? 58 : 52) : 0

        Row {
            spacing: notice.withPads ? 30 : -10
            Repeater {
                model: notice.shown
                Item {
                    required property var modelData
                    width: 44
                    height: 44

                    C.Avatar {
                        anchors.fill: parent
                        source: parent.modelData.avatarUrl || ""
                        name: parent.modelData.name || ""
                        ringColor: C.Theme.card
                        ringWidth: 3
                    }

                    C.PadBadge {
                        visible: notice.withPads && ready
                        width: 38
                        x: 44 - width + 20
                        y: 44 - height + 8
                        rotation: -10
                        pad: parent.modelData.pad || null
                        store: parent.modelData.store || ""
                        layer.enabled: visible
                        layer.effect: MultiEffect {
                            shadowEnabled: true
                            shadowColor: Qt.rgba(0, 0, 0, 0.6)
                            shadowVerticalOffset: 3
                            shadowBlur: 0.4
                        }
                    }
                }
            }
        }
    }

    C.ModalText {
        text: qsTr("Free and without ads, and it stays that way. Every bit of support keeps it going, once or every month:")
    }

    // The ways to help, side by side and as one: each opens its own place
    Row {
        id: ways
        width: parent ? parent.width : 452
        spacing: 10
        readonly property real tileWidth: (width - spacing * 2) / 3

        Repeater {
            model: [
                // Each its own colour, the same size: none is the one to pick
                { icon: "heart", title: qsTr("Supporter"), line: qsTr("4 € a month, everything included"), go: "support",
                  tint: Qt.rgba(1.0, 0.42, 0.55, 1), ink: "#ffb3c4" },
                { icon: "gamepad", title: qsTr("A controller skin"), line: qsTr("From 3 €, yours for good"), go: "skins",
                  tint: Qt.rgba(0.55, 0.32, 1.0, 1), ink: "#cdb6ff" },
                { icon: "gift", title: qsTr("A gift"), line: notice.giftLine, go: "gift",
                  tint: Qt.rgba(1.0, 0.72, 0.30, 1), ink: "#ffd59a" }
            ]

            Rectangle {
                id: tile
                required property var modelData
                required property int index
                readonly property bool ringed: notice.ringShown && notice.pick === tile.index
                width: ways.tileWidth
                height: 128
                radius: 16
                readonly property color tint: modelData.tint
                color: Qt.rgba(tint.r, tint.g, tint.b, tileMouse.containsMouse || tile.ringed ? 0.17 : 0.09)
                border.width: tile.ringed ? 2 : 1
                border.color: tile.ringed ? C.Theme.focus : Qt.rgba(tint.r, tint.g, tint.b, tileMouse.containsMouse ? 0.55 : 0.28)

                Column {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 6

                    Rectangle {
                        width: 34
                        height: 34
                        radius: 17
                        color: Qt.rgba(tile.tint.r, tile.tint.g, tile.tint.b, 0.2)

                        C.Icon {
                            anchors.centerIn: parent
                            iconName: tile.modelData.icon
                            size: 18
                            color: tile.modelData.ink
                        }
                    }

                    Text {
                        width: parent.width
                        text: tile.modelData.title
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        color: C.Theme.text
                    }

                    Text {
                        width: parent.width
                        text: tile.modelData.line
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        lineHeight: 1.15
                        font.pixelSize: 12
                        color: C.Theme.textSoft
                    }
                }

                MouseArea {
                    id: tileMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: notice.go(tile.modelData.go)
                }
            }
        }
    }

    // The evening's pictures (GameNight.qml), where there are some
    C.PillButton {
        visible: notice.nightReady
        small: true
        text: qsTr("See your game night")
        onClicked: {
            notice.close();
            notice.night();
        }
    }
}
