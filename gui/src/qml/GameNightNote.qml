import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import "controls" as C

// The note at the foot of the window after a good evening, as the page's gameNightNote(): "Your game
// night is ready", Open and a cross. It goes by itself after a minute, and at the next session.
Rectangle {
    id: note

    signal open()

    function show() {
        note.visible = true;
        hideLater.restart();
    }
    function hide() {
        note.visible = false;
        hideLater.stop();
    }

    visible: false
    z: 30
    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    anchors.bottomMargin: 22
    width: Math.min(560, (parent ? parent.width : 600) - 32)
    height: content.implicitHeight + 24
    radius: 18
    border.width: 1
    border.color: Qt.rgba(140 / 255, 82 / 255, 1, 0.4)
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: "#2b1f55" }
        GradientStop { position: 0.6; color: C.Theme.cardHigh }
    }

    Timer {
        id: hideLater
        interval: 60000
        onTriggered: note.hide()
    }

    RowLayout {
        id: content
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 10
        spacing: 14

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: qsTr("Your game night is ready")
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 14
                font.bold: true
                color: C.Theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Pictures of the evening and its best moments, to keep or to share")
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 12
                color: C.Theme.textSoft
            }
        }

        C.PillButton {
            kind: "primary"
            small: true
            text: qsTr("Open")
            onClicked: {
                note.hide();
                note.open();
            }
        }

        C.IconButton {
            iconName: "close"
            small: true
            tip: qsTr("Close")
            onClicked: note.hide()
        }
    }
}
