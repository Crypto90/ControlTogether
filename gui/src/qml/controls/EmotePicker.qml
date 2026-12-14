import QtQuick
import QtQuick.Controls
import org.streetpea.chiaking

import "emotemotion.js" as Motion

// The emotes in the stream menu: the packs as tabs of pictures, a row of eight (keys 1 to 8), whether
// their sounds play here, and how to send one from a controller. A pack this player does not
// have shows its emotes to try (they play on their tile, for nobody else) with where to get it.
// As on the page for web browsers (web/js/menu.js, emotePicker).
Column {
    id: picker

    /** The packs this player may send ("free" always; every pack for a supporter). */
    property var owned: ["free"]
    /** The pack shown (the one the keys 1 to 8 and the controller send from). */
    property string packId: "free"
    property bool soundsOn: true
    /** "Create", "Share" or "View": the button held for the controller's emotes. */
    property string holdName: "Create"
    property bool showControllerHint: true
    /** Each tile, by its number: whether it waits (somebody sent one less than a second ago). */
    property bool waiting: false

    signal sent(string pack, int index)
    signal packChosen(string pack)
    signal soundsToggled()
    signal getPack(string pack)

    /** Every pack this app knows (its own and the looks' that came as data), the player's own first. */
    readonly property var packs: {
        const all = Motion.setPackData(Chiaki.emotes ? Chiaki.emotes.packData : []);
        return all.filter((p) => owned.indexOf(p.id) >= 0).concat(all.filter((p) => owned.indexOf(p.id) < 0));
    }
    readonly property var pack: packs.find((p) => p.id === packId) || packs[0]
    readonly property bool mine: owned.indexOf(pack.id) >= 0
    /** The tile trying an emote (a pack not owned), and since when. */
    property int trying: -1
    property real tryNow: 0

    spacing: 8

    Row {
        width: parent.width
        height: 26
        spacing: 8

        SectionLabel {
            id: reactLabel
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("React")
        }

        // The pack shown, by name (its tab below shows it by a picture)
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - reactLabel.width - soundButton.width - 2 * parent.spacing
            elide: Text.ElideRight
            color: Theme.text
            font.pixelSize: 12
            font.weight: Font.Bold
            textFormat: Text.StyledText
            text: picker.pack.premium ? "<font color=\"#ffd84d\">✦</font> " + picker.pack.name : picker.pack.name
        }

        // The emotes' sounds, for this player only
        AbstractButton {
            id: soundButton
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: 26
            implicitHeight: 26
            hoverEnabled: true
            onClicked: picker.soundsToggled()
            Accessible.name: picker.soundsOn ? qsTr("Emote sounds on") : qsTr("Emote sounds off")
            ToolTip.visible: hovered
            ToolTip.text: picker.soundsOn ? qsTr("Emote sounds on · click to mute them for you") : qsTr("Emote sounds off · click to hear them")
            background: Rectangle {
                radius: 13
                color: soundButton.hovered ? Theme.raised : "transparent"
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    size: 15
                    iconName: picker.soundsOn ? "speaker" : "speaker-off"
                    color: picker.soundsOn ? Theme.textSoft : Theme.bad
                }
            }
        }
    }

    // The packs as tabs, each shown by one of its pictures (as an emoji keyboard's groups): eight
    // in a row, as wide as the emotes below; more go on to a second row
    Flow {
        id: tabs
        width: parent.width
        spacing: 4
        Repeater {
            model: picker.packs
            AbstractButton {
                id: tab
                required property var modelData
                required property int index
                readonly property bool chosen: tab.modelData.id === picker.pack.id
                readonly property bool locked: tab.modelData.premium && picker.owned.indexOf(tab.modelData.id) < 0
                implicitWidth: 34
                implicitHeight: 30
                hoverEnabled: true
                onClicked: {
                    picker.trying = -1;
                    picker.packChosen(tab.modelData.id);
                }
                Accessible.name: tab.modelData.name
                ToolTip.visible: hovered
                ToolTip.text: tab.locked ? qsTr("%1 · premium pack, try it").arg(tab.modelData.name) : tab.modelData.name
                background: Rectangle {
                    radius: 9
                    color: tab.chosen ? Qt.rgba(140 / 255, 82 / 255, 1, 0.3) : tab.hovered ? Theme.raised : "transparent"
                    border.width: 1
                    border.color: tab.chosen ? Theme.brandFrom : Theme.line
                }
                contentItem: Item {
                    Image {
                        anchors.centerIn: parent
                        width: 22
                        height: 22
                        sourceSize: Qt.size(44, 44)
                        source: tab.modelData.id === "free" ? "qrc:/emotes/free/" + tab.modelData.emotes[0].id + ".svg"
                              : Chiaki.emotes ? (Chiaki.emotes.revision, Chiaki.emotes.picture(tab.modelData.id, tab.modelData.emotes[0].id)) : ""
                        opacity: tab.chosen || tab.hovered ? 1 : 0.8
                    }
                    Text {
                        visible: tab.locked
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.rightMargin: -2
                        anchors.topMargin: -4
                        color: "#ffd84d"
                        style: Text.Outline
                        styleColor: Theme.ground
                        font.pixelSize: 10
                        text: "✦"
                    }
                }
            }
        }
    }

    // The eight, with their keys
    Row {
        id: tiles
        width: parent.width
        spacing: 6
        readonly property real tile: Math.floor((width - 7 * spacing) / 8)

        Repeater {
            model: picker.pack.emotes
            AbstractButton {
                id: tile
                required property var modelData
                required property int index
                implicitWidth: tiles.tile
                implicitHeight: tiles.tile
                hoverEnabled: true
                enabled: !picker.waiting || !picker.mine
                Accessible.name: tile.modelData.name
                ToolTip.visible: hovered
                ToolTip.text: picker.mine ? qsTr("%1 · key %2").arg(tile.modelData.name).arg(index + 1)
                                          : qsTr("%1 · try it").arg(tile.modelData.name)
                onClicked: {
                    if (picker.mine) {
                        picker.sent(picker.pack.id, index);
                    } else {
                        picker.trying = index;
                        picker.tryNow = 0;
                        tryClock.restart();
                    }
                }
                background: Rectangle {
                    radius: 12
                    color: tile.down ? Theme.cardHigh : tile.hovered ? Theme.raised : Theme.card
                    border.width: 1
                    border.color: tile.hovered || tile.visualFocus ? Qt.rgba(1, 1, 1, 0.3) : Theme.line
                }
                contentItem: Item {
                    EmoteView {
                        anchors.centerIn: parent
                        size: Math.round(tiles.tile * 0.74)
                        pack: picker.pack.id
                        emote: tile.modelData.id
                        opacity: picker.mine ? (tile.enabled ? 1 : 0.45) : 0.8
                        elapsed: picker.trying === tile.index ? picker.tryNow : -1
                    }
                    Text {
                        visible: picker.mine
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.rightMargin: 3
                        anchors.bottomMargin: 1
                        color: Theme.textDim
                        font.pixelSize: 9
                        font.weight: Font.ExtraBold
                        text: tile.index + 1
                    }
                }
            }
        }
    }

    Timer {
        id: tryClock
        interval: 16
        repeat: true
        onTriggered: {
            picker.tryNow += interval / 1000;
            if (picker.tryNow > 1.6) {
                stop();
                picker.trying = -1;
            }
        }
    }

    // How to send them, or where to get this pack
    Text {
        visible: picker.mine
        width: parent.width
        wrapMode: Text.WordWrap
        font.pixelSize: 11
        color: Theme.textDim
        textFormat: Text.StyledText
        text: picker.showControllerHint
              ? qsTr("Keys <b>1</b>–<b>8</b> · on a controller hold <b>%1</b>, then the D-pad or a face button").arg(picker.holdName)
              : qsTr("Keys <b>1</b>–<b>8</b> send one")
    }

    Rectangle {
        visible: !picker.mine
        width: parent.width
        height: getRow.implicitHeight + 16
        radius: 12
        color: Qt.rgba(1, 216 / 255, 77 / 255, 0.08)
        border.width: 1
        border.color: Qt.rgba(1, 216 / 255, 77 / 255, 0.3)

        Row {
            id: getRow
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 20
            spacing: 8

            Column {
                width: parent.width - getButton.width - 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    color: Theme.text
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    text: qsTr("Try them here")
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.textSoft
                    font.pixelSize: 11
                    // Kindred is earned, never sold: three friends who come and play with you
                    text: picker.pack.earned
                        ? qsTr("%1 is earned: bring three friends who come and play with you, then everybody sees yours").arg(picker.pack.name)
                        : qsTr("Get %1 on Ko-fi, or every pack as a supporter: then everybody sees yours").arg(picker.pack.name)
                }
            }

            PillButton {
                id: getButton
                anchors.verticalCenter: parent.verticalCenter
                small: true
                implicitHeight: 28
                iconName: "gift"
                text: picker.pack.earned ? qsTr("Bring 3 friends") : qsTr("Get it")
                onClicked: picker.getPack(picker.pack.id)
            }
        }
    }
}
