import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Effects

import "controls" as C

// A gift in a chat (friendgift.h, docs/friends-protocol.md "Gifts"): something from the project's
// Ko-fi shop that a friend bought for this player, or this player for a friend. For whoever gets it,
// it comes wrapped: who it is from, their note, and Open the gift, which redeems the code here; then
// what it is shows, and where to use it, and Keep it safe (with an e-mail address of theirs, so that a new
// device gets it back: docs/kofi-link.md "Gifts kept"). The giver sees what they gave and whether it was opened.
// The code itself is never shown on the card (Copy the code is in its menu).
Item {
    id: card

    /** {code, what, name, design, note}: as FriendsClient keeps it (CleanGift). */
    property var gift: ({})
    /** Given by this computer's player. */
    property bool mine: false
    /** Who gave it, or whom it went to. */
    property string person: ""
    /** Opened (redeemed) by whoever got it. */
    property bool opened: false
    /** Being redeemed here right now. */
    property bool busy: false
    /** What redeeming it here said (an error, or what it brought), shown under it. */
    property string note: ""
    property bool failed: false
    /** When it was sent, as text. */
    property string time: ""
    /**
     * For whoever got it, opened: kept with an e-mail address of theirs (true), not (false), or nothing to say
     * (null): docs/kofi-link.md "Gifts kept".
     */
    property var kept: null
    /** Being kept right now. */
    property bool keeping: false
    /** Redeem it here. */
    signal open()
    /** Keep it safe with an e-mail address. */
    signal keep()
    /** Go to where it is used (Controller skins, Stream scenes). */
    signal use()
    signal copyCode()

    readonly property string what: gift && gift.what ? gift.what : ""
    readonly property string kind: what.indexOf(":") > 0 ? what.split(":")[0] : what
    readonly property bool wrapped: !mine && !opened
    readonly property var colours: ({
        winter: { ribbon: "#eef4ff", edge: "#b8c8ea", soft: Qt.rgba(225 / 255, 235 / 255, 1, 0.82), line: Qt.rgba(190 / 255, 215 / 255, 1, 0.45) },
        ginger: { ribbon: "#d2263b", edge: "#8e1424", soft: Qt.rgba(1, 240 / 255, 222 / 255, 0.86), line: Qt.rgba(1, 235 / 255, 210 / 255, 0.55) },
        neon: { ribbon: "#ff4fa3", edge: "#a3226a", soft: Qt.rgba(236 / 255, 228 / 255, 1, 0.84), line: Qt.rgba(200 / 255, 150 / 255, 1, 0.55) }
    })[gift && gift.design ? gift.design : "winter"] || ({ ribbon: "#eef4ff", edge: "#b8c8ea", soft: Qt.rgba(225 / 255, 235 / 255, 1, 0.82), line: Qt.rgba(190 / 255, 215 / 255, 1, 0.45) })
    readonly property string name: gift && gift.name ? gift.name
                                   : kind === "four" ? qsTr("Any 4 controller skins")
                                   : kind === "year" ? qsTr("A year as a supporter") : kind === "member" ? qsTr("A membership") : qsTr("A gift")
    readonly property string line: mine ? (kind === "skin" ? qsTr("A controller skin, theirs for good")
                                           : kind === "look" ? qsTr("A look for their stream scenes")
                                           : kind === "lookskin" ? qsTr("A look and its controller skin")
                                           : kind === "match" ? qsTr("Matching controller skins: now you match")
                                           : kind === "four" ? qsTr("Any four controller skins of their choice")
                                           : kind === "year" ? qsTr("Every look and every skin for a year, new ones too")
                                           : kind === "member" ? qsTr("Every look and every skin while it runs, new ones too")
                                           : kind === "set" ? qsTr("The look with its controller skin, nameplate, emotes and entrance")
                                           : kind === "plate" ? qsTr("A nameplate round their picture and name")
                                           : kind === "emotes" ? qsTr("8 emotes for them to send in every session")
                                           : kind === "entrance" ? qsTr("How they arrive in every session") : "")
                                   : kind === "skin" ? qsTr("A controller skin, yours for good")
                                   : kind === "look" ? qsTr("A look for your stream scenes")
                                   : kind === "lookskin" ? qsTr("A look and its controller skin")
                                   : kind === "match" ? qsTr("Matching controller skins: pick yours, and you match %1").arg(person)
                                   : kind === "four" ? qsTr("Pick any four controller skins you like")
                                   : kind === "year" ? qsTr("Every look and every skin for a year, new ones too")
                                   : kind === "member" ? qsTr("Every look and every skin while it runs, new ones too")
                                   : kind === "set" ? qsTr("The look with its controller skin, nameplate, emotes and entrance")
                                   : kind === "plate" ? qsTr("A nameplate round your picture and name")
                                   : kind === "emotes" ? qsTr("8 emotes to send in every session")
                                   : kind === "entrance" ? qsTr("How you arrive in every session") : ""
    readonly property string useText: kind === "four" ? qsTr("Choose your 4")
                                      : kind === "match" ? qsTr("Pick yours")
                                      : kind === "look" || kind === "set" ? qsTr("See it in Stream scenes")
                                      : kind === "year" || kind === "member" ? qsTr("See your skins") : qsTr("Wear it")
    /** Emotes and an entrance are simply there in every session: nothing to put on. */
    readonly property bool usable: kind !== "emotes" && kind !== "entrance"

    implicitWidth: 340
    implicitHeight: shape.height

    Item {
        id: shape
        width: card.width
        height: body.y + body.height
        layer.enabled: true
        layer.smooth: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: cardMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        Rectangle {
            anchors.fill: parent
            color: "#161231"
        }

        // ---- the picture: what it is, or the wrapping over it
        GiftPicture {
            id: picture
            width: parent.width
            height: 150
            radius: 0
            what: card.what
            design: card.gift && card.gift.design ? card.gift.design : "winter"
            opacity: card.wrapped ? 0 : 1
            scale: card.wrapped ? 0.92 : 1
            Behavior on opacity { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 520; easing.type: Easing.OutBack } }
        }

        // The wrapping: the design's paper, a ribbon both ways and a bow where they cross
        Item {
            id: wrapping
            width: parent.width
            height: picture.height
            opacity: card.wrapped ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 360; easing.type: Easing.InCubic } }

            GiftPicture {
                anchors.fill: parent
                radius: 0
                what: "" // the paper alone: nothing of what is inside
                design: picture.design
                visible: true
            }
            // Faint stars on the paper
            Repeater {
                model: 14
                delegate: Rectangle {
                    required property int index
                    x: (index * 73 + 29) % Math.max(1, wrapping.width - 6)
                    y: (index * 41 + 17) % Math.max(1, wrapping.height - 6)
                    width: index % 3 === 0 ? 4 : 3
                    height: width
                    radius: width / 2
                    color: Qt.rgba(1, 1, 1, index % 2 ? 0.22 : 0.12)
                }
            }
            Rectangle {
                x: wrapping.width * 0.68 - width / 2
                width: 20
                height: wrapping.height
                color: card.colours.ribbon
                border.width: 1
                border.color: card.colours.edge
            }
            Rectangle {
                y: wrapping.height * 0.56 - height / 2
                width: wrapping.width
                height: 20
                color: card.colours.ribbon
                border.width: 1
                border.color: card.colours.edge
            }
            // The bow: two loops and a knot
            Item {
                x: wrapping.width * 0.68
                y: wrapping.height * 0.56

                Repeater {
                    model: [-1, 1]
                    delegate: Rectangle {
                        required property var modelData
                        width: 34
                        height: 22
                        radius: 11
                        x: modelData < 0 ? -width - 2 : 2
                        y: -height - 2
                        rotation: modelData * -28
                        transformOrigin: modelData < 0 ? Item.BottomRight : Item.BottomLeft
                        color: "transparent"
                        border.width: 7
                        border.color: card.colours.ribbon
                    }
                }
                Rectangle {
                    x: -10
                    y: -14
                    width: 20
                    height: 20
                    radius: 7
                    color: card.colours.ribbon
                    border.width: 1
                    border.color: card.colours.edge
                }
            }
        }

        // ---- what it says
        ColumnLayout {
            id: body
            y: picture.height
            width: parent.width
            spacing: 6

            Item { Layout.preferredHeight: 6 }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: card.colours.soft
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.2
                font.capitalization: Font.AllUppercase
                text: card.mine ? qsTr("Your gift for %1").arg(card.person) : qsTr("A gift from %1").arg(card.person)
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: C.Theme.text
                font.pixelSize: 17
                font.bold: true
                text: card.wrapped ? qsTr("Something for you") : card.name
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                visible: text.length > 0
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: C.Theme.textSoft
                font.pixelSize: 12
                text: card.wrapped ? qsTr("Open it to see what it is.") : card.line
            }

            // The giver's note, as written
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                Layout.topMargin: 2
                visible: !!(card.gift && card.gift.note)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: C.Theme.text
                font.pixelSize: 13
                font.italic: true
                text: card.gift && card.gift.note ? "“" + card.gift.note + "”" : ""
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                visible: card.note.length > 0
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: card.failed ? C.Theme.bad : C.Theme.good
                font.pixelSize: 12
                text: card.note
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                Layout.topMargin: 4
                Layout.bottomMargin: keepBox.visible ? 2 : 12
                spacing: 8

                // Whoever got it: open it, then use it
                C.PillButton {
                    visible: !card.mine && (card.wrapped || card.usable)
                    Layout.fillWidth: true
                    implicitHeight: 40
                    kind: card.wrapped ? "brand" : "ghost"
                    iconName: card.wrapped ? "gift" : ""
                    enabled: !card.busy
                    text: card.busy ? qsTr("Opening…") : card.wrapped ? qsTr("Open the gift") : card.useText
                    Accessible.description: card.name
                    onClicked: card.wrapped ? card.open() : card.use()
                }

                // Emotes or an entrance, opened: theirs in every session
                Row {
                    visible: !card.mine && !card.wrapped && !card.usable
                    Layout.fillWidth: true
                    spacing: 6

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "check"
                        size: 14
                        color: C.Theme.good
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        color: C.Theme.good
                        font.pixelSize: 12
                        text: qsTr("Yours in every session")
                    }
                }

                // The giver: whether it was opened
                Row {
                    visible: card.mine
                    Layout.fillWidth: true
                    spacing: 6

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: card.opened ? "check" : "gift"
                        size: 14
                        color: card.opened ? C.Theme.good : C.Theme.textSoft
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        color: card.opened ? C.Theme.good : C.Theme.textSoft
                        font.pixelSize: 12
                        text: card.opened ? qsTr("%1 opened it").arg(card.person) : qsTr("Not opened yet")
                    }
                }

                C.IconButton {
                    id: giftMore
                    iconName: "more"
                    small: true
                    tip: qsTr("More")
                    onClicked: giftMenu.popup(giftMore, 0, giftMore.height + 4)

                    C.Menu {
                        id: giftMenu

                        // Opened on another of this player's devices: this one redeems it too (six places a code)
                        C.MenuEntry {
                            iconName: "download"
                            visible: !card.mine && card.opened
                            height: visible ? implicitHeight : 0
                            text: qsTr("Open on this device too")
                            onTriggered: card.open()
                        }
                        C.MenuEntry {
                            iconName: "copy"
                            text: qsTr("Copy the code")
                            onTriggered: card.copyCode()
                        }
                    }
                }

                Text {
                    textFormat: Text.PlainText
                    color: C.Theme.textDim
                    font.pixelSize: 10
                    text: card.time
                }
            }

            // Opened: kept with the friend's own e-mail address, it is theirs again on a new device
            ColumnLayout {
                id: keepBox
                visible: !card.mine && card.opened && card.kept !== null && card.kept !== undefined
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                Layout.bottomMargin: 12
                spacing: 4

                Row {
                    visible: card.kept === true
                    spacing: 6

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "shield"
                        size: 14
                        color: C.Theme.good
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        color: C.Theme.good
                        font.pixelSize: 12
                        text: qsTr("Kept safe with your e-mail")
                    }
                }

                C.PillButton {
                    visible: card.kept === false
                    small: true
                    kind: "ghost"
                    iconName: "shield"
                    enabled: !card.keeping
                    text: card.keeping ? qsTr("Keeping it safe…") : qsTr("Keep it safe")
                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: qsTr("Keep it with your e-mail address, so that it is yours again on a new device")
                    onClicked: card.keep()
                }
                Text {
                    visible: card.kept === false
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: C.Theme.textSoft
                    font.pixelSize: 11
                    text: qsTr("With your e-mail, it is yours again on a new phone or computer.")
                }
            }
        }
    }

    Rectangle {
        id: cardMask
        width: shape.width
        height: shape.height
        radius: 18
        visible: false
        layer.enabled: true
    }

    Rectangle {
        width: shape.width
        height: shape.height
        radius: 18
        color: "transparent"
        border.width: 1
        border.color: card.colours.line
    }
}
