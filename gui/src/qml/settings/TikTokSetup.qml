import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "../controls" as C

// The way to a TikTok stream for somebody who never saw a stream key (LivePlace.qml): open TikTok's own page, copy what
// it shows, press Paste. The app asks TikTok for nothing and signs in nowhere; who gets a key is TikTok's to say. For
// the others: TikNova, and TikTok's own program with the upright preview's window.
Rectangle {
    id: setup

    /** One of Chiaki.live.places. */
    required property var place
    readonly property bool hasUrl: !!place.server
    readonly property bool hasKey: !!place.keySaved
    readonly property bool ready: hasUrl && hasKey
    property string note: ""

    implicitHeight: column.implicitHeight + 32
    radius: 16
    color: Qt.rgba(140 / 255, 82 / 255, 1, 0.08)
    border.width: 1
    border.color: Qt.rgba(167 / 255, 123 / 255, 1, 0.3)

    LiveKeyPaste {
        id: pasted
    }

    component Words: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: C.Theme.textDim
        font.pixelSize: 13
        lineHeight: 1.15
    }

    component Step: RowLayout {
        id: step
        property int number: 1
        property bool done: false
        property string title
        property string text
        default property alias actions: actionRow.data
        Layout.fillWidth: true
        spacing: 12

        Rectangle {
            Layout.alignment: Qt.AlignTop
            implicitWidth: 28
            implicitHeight: 28
            radius: 14
            color: step.done ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.18) : Qt.rgba(140 / 255, 82 / 255, 1, 0.28)

            Text {
                anchors.centerIn: parent
                visible: !step.done
                textFormat: Text.PlainText
                text: step.number
                color: C.Theme.text
                font.pixelSize: 14
                font.weight: Font.ExtraBold
            }

            C.Icon {
                anchors.centerIn: parent
                visible: step.done
                iconName: "check"
                size: 15
                color: C.Theme.good
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: step.title
                color: C.Theme.text
                font.pixelSize: 14
                font.weight: Font.ExtraBold
            }

            Words {
                text: step.text
            }
        }

        RowLayout {
            id: actionRow
            spacing: 8
        }
    }

    component Got: RowLayout {
        id: got
        property bool there: false
        property string text
        spacing: 6

        C.Icon {
            visible: got.there
            iconName: "check"
            size: 13
            color: C.Theme.good
        }

        Rectangle {
            visible: !got.there
            implicitWidth: 11
            implicitHeight: 11
            radius: 6
            color: "transparent"
            border.width: 2
            border.color: C.Theme.textDim
        }

        Text {
            textFormat: Text.PlainText
            text: got.text
            color: got.there ? C.Theme.good : C.Theme.textDim
            font.pixelSize: 12
            font.weight: Font.Bold
        }
    }

    ColumnLayout {
        id: column
        x: 16
        y: 16
        width: parent.width - 32
        spacing: 14

        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: setup.ready ? qsTr("TikTok is set up") : qsTr("Two steps to TikTok")
            color: C.Theme.text
            font.pixelSize: 16
            font.weight: Font.ExtraBold
        }

        Words {
            visible: setup.ready
            Layout.topMargin: -8
            text: qsTr("TikTok may give you a new key for every stream. Then do the same two steps again, here or under Go live in the stream menu.")
        }

        Step {
            number: 1
            title: qsTr("Open TikTok's LIVE page")
            text: qsTr("Sign in there with your own account and set up your LIVE. Accounts that may stream from other programs find a server URL and a stream key there.")

            C.PillButton {
                small: true
                kind: setup.ready ? "ghost" : "primary"
                iconName: "external"
                text: qsTr("Open TikTok")
                onClicked: Qt.openUrlExternally("https://livecenter.tiktok.com/producer")
            }
        }

        Step {
            number: 2
            done: setup.ready
            title: qsTr("Copy both to here")
            text: qsTr("Copy one of them there, press Paste here, then the other. The app knows which is which.")

            C.PillButton {
                small: true
                kind: setup.ready ? "ghost" : "primary"
                iconName: "copy"
                text: qsTr("Paste")
                Accessible.description: qsTr("The server URL or the stream key you copied")
                onClicked: setup.note = pasted.either(setup.place.id)
            }
        }

        RowLayout {
            Layout.leftMargin: 40
            Layout.topMargin: -6
            spacing: 16

            Got {
                there: setup.hasUrl
                text: qsTr("Server URL")
            }

            Got {
                there: setup.hasKey
                text: qsTr("Stream key")
            }
        }

        Words {
            visible: setup.note.length > 0
            Layout.leftMargin: 40
            Layout.topMargin: -6
            color: C.Theme.wait
            text: setup.note

            Timer {
                running: setup.note.length > 0
                interval: 8000
                onTriggered: setup.note = ""
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.rgba(1, 1, 1, 0.08)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("No key there? Try TikNova")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                }

                Words {
                    text: qsTr("Our free program for your TikTok LIVE can get you a server URL and a stream key too, through Streamlabs. It also brings alerts, games your chat plays and many overlays.")
                }
            }

            C.TextLink {
                text: qsTr("Get TikNova")
                iconName: "external"
                onClicked: Qt.openUrlExternally("https://github.com/Crypto90/TikNova/releases/latest")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("Without a key: TikTok LIVE Studio")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                }

                Words {
                    text: qsTr("TikTok's own program. In a session, open the stream menu → Go live → Preview → Upright, and add that window there as a source.")
                }
            }

            C.TextLink {
                text: qsTr("LIVE Studio")
                iconName: "external"
                onClicked: Qt.openUrlExternally("https://www.tiktok.com/live/studio/download")
            }
        }
    }
}
