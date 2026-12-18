import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

// Bring your friends: the Kindred set is one's (docs/friends.md), as the page's panel says it
// (web/js/friends/panel.js showEarned): the friends who came, the five pieces, Put it on (the code
// redeemed here, then Controller skins) or Later. Once, the first time the looks server says so.
C.ModalDialog {
    id: dialog

    /** The friends who came (FriendsClient.bring.brought). */
    property var friends: []
    /** The set's code. */
    property string code: ""
    signal putOn(string code)

    readonly property var names: (friends || []).slice(0, 3).map((f) => f.name || "").filter((n) => n.length > 0)
    readonly property string who: names.length > 1 ? qsTr("%1 and %2").arg(names.slice(0, -1).join(", ")).arg(names[names.length - 1])
                                                   : names[0] || qsTr("Your friends")

    kind: "done"
    kicker: qsTr("YOU BROUGHT YOUR FRIENDS")
    title: qsTr("The Kindred set is yours")
    size: "medium"
    text: qsTr("%1 came because of you. Five pieces nobody can buy, and everybody you play with sees them.").arg(dialog.who)
    primaryText: qsTr("Put it on")
    secondaryText: qsTr("Later")
    onPrimaryChosen: dialog.putOn(dialog.code)

    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: 6
        spacing: -8

        Repeater {
            model: (dialog.friends || []).slice(0, 3)

            C.Avatar {
                required property var modelData
                Layout.preferredWidth: 52
                Layout.preferredHeight: 52
                source: modelData.avatar || ""
                name: modelData.name || "?"
                ringWidth: 3
                ringColor: "#1a1535"
            }
        }
    }

    // The body is a Column (ModalDialog.qml): the pieces wrap at its width, or the last ran off the card's edge
    Flow {
        width: parent ? parent.width : implicitWidth
        spacing: 6

        Repeater {
            model: [qsTr("Controller skin"), qsTr("Nameplate"), qsTr("8 emotes"), qsTr("Entrance"), qsTr("Stream look")]

            Rectangle {
                required property string modelData
                width: piece.implicitWidth + 16
                height: 24
                radius: 12
                color: Qt.rgba(1, 184 / 255, 77 / 255, 0.12)
                border.width: 1
                border.color: Qt.rgba(1, 184 / 255, 77 / 255, 0.3)

                Text {
                    id: piece
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    font.bold: true
                    color: "#ffd59a"
                    text: parent.modelData
                }
            }
        }
    }
}
