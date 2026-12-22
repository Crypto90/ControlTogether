import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// Somebody opened the companion with the code from this screen (Chiaki.companion.asking, docs/companion.md): may they,
// and what. On the settings' Companion page, at the foot of the start page, or over the game in a window of its own
// (StreamView.qml), which takes clicks, never the keys or the controller. One click answers it.
Rectangle {
    id: card

    readonly property var asking: Chiaki.companion ? Chiaki.companion.asking : ({})
    /** Somebody waits for a word. */
    readonly property bool wanted: !!asking.name
    readonly property string kindWords: asking.kind === "phone" ? qsTr("A phone")
                                      : asking.kind === "tablet" ? qsTr("A tablet") : qsTr("A computer")
    /** For the settings page's keys: its answers are in the ring of the page. */
    property bool keys: false

    implicitHeight: column.implicitHeight + 32
    radius: 20
    border.width: 2
    border.color: C.Theme.brandFrom
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: "#2b1f55" }
        GradientStop { position: 0.7; color: C.Theme.cardHigh }
    }

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            C.Icon {
                iconName: card.asking.kind === "phone" ? "phone" : card.asking.kind === "tablet" ? "tablet" : "monitor"
                size: 30
                color: "#cdb6ff"
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    text: (card.asking.another ? qsTr("“%1” wants to be a companion too") : qsTr("“%1” wants to be a companion")).arg(card.asking.name || "")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 16
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                }

                Label {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: (card.asking.another ? qsTr("Another device. %1 opened the code from this screen. Does it show the number %2? Then say what it may do.")
                                               : qsTr("%1 opened the code from this screen. Does it show the number %2? Then say what it may do.")).arg(card.kindWords).arg(card.asking.number || "")
                    wrapMode: Text.WordWrap
                    font.pixelSize: 13
                    color: C.Theme.textSoft
                }
            }

            C.PillButton {
                small: true
                kind: "danger"
                text: qsTr("Not at all")
                focusPolicy: card.keys ? Qt.StrongFocus : Qt.NoFocus
                onClicked: Chiaki.companion.deny(card.asking.peer)
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: card.width < 520 ? 1 : 3
            columnSpacing: 8
            rowSpacing: 8

            Repeater {
                model: [
                    { rights: 3, title: qsTr("Everything"), line: qsTr("As if you sat here") },
                    { rights: 2, title: qsTr("Stream and chat"), line: qsTr("Scenes, chat, alerts, queue") },
                    { rights: 1, title: qsTr("Only look"), line: qsTr("Chat and numbers") }
                ]

                AbstractButton {
                    id: choice
                    required property var modelData
                    property bool firstInFocusChain: false
                    property bool lastInFocusChain: false

                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    implicitHeight: words.implicitHeight + 22
                    hoverEnabled: true
                    focusPolicy: card.keys ? Qt.StrongFocus : Qt.NoFocus
                    Accessible.name: modelData.title
                    Accessible.description: modelData.line
                    Keys.onPressed: (event) => C.FocusChain.handle(choice, event)
                    onClicked: Chiaki.companion.allow(card.asking.peer, modelData.rights)

                    background: Rectangle {
                        radius: 14
                        color: choice.modelData.rights === 3 ? (choice.hovered ? Qt.lighter(C.Theme.button, 1.15) : C.Theme.button)
                                                             : Qt.rgba(1, 1, 1, choice.hovered ? 0.13 : 0.07)
                        border.width: choice.visualFocus ? 2 : 1
                        border.color: choice.visualFocus ? C.Theme.focus : C.Theme.lineStrong
                    }

                    contentItem: Item {
                        ColumnLayout {
                            id: words
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 8; rightMargin: 8 }
                            spacing: 1
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: choice.modelData.title
                                elide: Text.ElideRight
                                font.pixelSize: 14
                                font.weight: Font.ExtraBold
                                color: C.Theme.text
                            }
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: choice.modelData.line
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                color: choice.modelData.rights === 3 ? "#ddd0ff" : C.Theme.textSoft
                            }
                        }
                    }
                }
            }
        }
    }
}
