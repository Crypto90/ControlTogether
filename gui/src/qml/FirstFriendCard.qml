import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

// Over the game, for whoever hosts: while nobody is here yet, the link to send; and when a friend
// found the room but the two routers could not connect, what helps, the easiest first. It takes
// clicks, never the keys or the controller (StreamView.qml has it in a window of its own).
Rectangle {
    id: card
    property var session: null
    /** A friend could not get in: what helps. Else: nobody is here yet. */
    property bool failed: false
    signal closed()

    readonly property string webLink: session ? (session.coplayInviteWeb || "") : ""
    /** Without the page for browsers, the app's own invite. */
    readonly property string link: webLink || (session ? (session.coplayInvitePublic || session.coplayInvite || "") : "")
    readonly property string code: session ? (session.coplayRoomCode || "") : ""
    readonly property var steps: session ? (session.coplayHelpSteps || []) : []
    /** There is a game: not in Just talk, nor while the room's console sleeps. */
    readonly property bool playing: !!session && !session.coplayTalkOnly && !session.coplayConsoleAsleep
    readonly property bool reachKnown: !!session && (session.coplayReachText || "").length > 0

    width: 470
    height: column.implicitHeight + 40
    radius: 22
    color: Qt.rgba(13 / 255, 11 / 255, 32 / 255, 0.96)
    border.width: 1
    border.color: failed ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.55) : C.Theme.lineStrong

    // Copies any text: a text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    function copyText(text) {
        clipboard.text = text;
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
        copied.restart();
    }

    Timer {
        id: copied
        interval: 1500
    }

    ColumnLayout {
        id: column
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            margins: 20
        }
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: C.Theme.text
                    font.pixelSize: 19
                    font.weight: Font.ExtraBold
                    text: card.failed ? qsTr("A friend could not get in") : qsTr("Your room is open: send the link")
                }

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: C.Theme.textSoft
                    font.pixelSize: 14
                    text: card.failed ? qsTr("They found your room, but your two routers could not connect. Try these, easiest first:")
                                      : card.playing ? qsTr("Keep playing. This goes when your first friend is here.")
                                                     : qsTr("This goes when your first friend is here.")
                }
            }

            C.IconButton {
                Layout.alignment: Qt.AlignTop
                small: true
                iconName: "close"
                tip: qsTr("Close")
                focusPolicy: Qt.NoFocus
                onClicked: card.closed()
            }
        }

        // ---------------------------------------- nobody is here yet

        Flow {
            Layout.fillWidth: true
            visible: !card.failed
            spacing: 10

            C.PillButton {
                kind: "primary"
                focusPolicy: Qt.NoFocus
                iconName: copied.running ? "check" : "copy"
                text: copied.running ? qsTr("Copied") : card.webLink ? qsTr("Copy link") : qsTr("Copy invite")
                enabled: card.link.length > 0
                onClicked: card.copyText(card.link)
            }

            Row {
                visible: card.code.length > 0
                height: 44
                spacing: 10

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("or the code")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                }

                C.RoomCodeDigits {
                    anchors.verticalCenter: parent.verticalCenter
                    code: card.code
                    secret: !!Chiaki.settings.streamerMode
                    size: 13
                }
            }
        }

        RowLayout {
            visible: !card.failed && card.reachKnown
            spacing: 8

            Rectangle {
                implicitWidth: 8
                implicitHeight: 8
                radius: 4
                color: card.session && card.session.coplayReachGood ? C.Theme.good : C.Theme.wait
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: card.session && card.session.coplayReachGood ? "#9ff0cc" : "#fbd98c"
                font.pixelSize: 13
                font.weight: Font.Bold
                text: card.session && card.session.coplayReachGood ? qsTr("Friends over the internet can get in")
                                                                   : qsTr("Some friends over the internet may not get in: the stream menu says why")
            }
        }

        // ---------------------------------------- one could not get in

        Repeater {
            model: card.failed ? card.steps : []

            RowLayout {
                id: step
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 12

                Rectangle {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 26
                    implicitHeight: 26
                    radius: 13
                    color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.16)

                    Text {
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: step.index + 1
                        color: C.Theme.wait
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: step.modelData.title
                        color: C.Theme.text
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: step.modelData.text
                        color: C.Theme.textSoft
                        font.pixelSize: 13
                    }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: card.failed
            spacing: 10

            C.PillButton {
                kind: "primary"
                small: true
                focusPolicy: Qt.NoFocus
                iconName: copied.running ? "check" : "copy"
                text: copied.running ? qsTr("Copied") : qsTr("Copy a message for them")
                onClicked: card.copyText(card.session ? card.session.coplayHelpMessage : "")
            }

            C.PillButton {
                small: true
                focusPolicy: Qt.NoFocus
                iconName: "external"
                iconAfter: true
                text: qsTr("How to open a port")
                // Not where a port cannot help (no address of one's own on the internet)
                visible: card.steps.length > 2
                onClicked: Qt.openUrlExternally("https://github.com/Crypto90/ControlTogether/blob/main/docs/open-a-port.md")
            }
        }
    }
}
