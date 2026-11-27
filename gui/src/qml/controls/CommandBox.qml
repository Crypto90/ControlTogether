import QtQuick
import QtQuick.Controls as QQC

// A command to type somewhere else, in a monospaced box, with its own Copy (then Copied).
// The text is selectable too. copyNow() copies it (the dialog's primary answer may call it).
Rectangle {
    id: box
    property string command: ""
    property bool copied: false

    function copyNow() {
        clipboard.text = command;
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
        copied = true;
        copiedTimer.restart();
    }

    // A text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    width: parent ? parent.width : 400
    height: Math.max(52, code.implicitHeight + 20)
    radius: 12
    color: "#0d0a20"
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.09)

    TextEdit {
        id: code
        x: 14
        width: parent.width - 14 - copyButton.width - 18
        anchors.verticalCenter: parent.verticalCenter
        text: box.command
        readOnly: true
        selectByMouse: true
        activeFocusOnPress: false
        textFormat: TextEdit.PlainText
        wrapMode: TextEdit.WrapAnywhere
        font.family: Theme.mono
        font.pixelSize: 13
        color: "#ece8ff"
        selectionColor: Theme.button
    }

    QQC.AbstractButton {
        id: copyButton
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        height: 32
        width: copyRow.implicitWidth + 24
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        Accessible.role: Accessible.Button
        Accessible.name: box.copied ? qsTr("Copied") : qsTr("Copy")
        onClicked: box.copyNow()

        background: Rectangle {
            radius: 10
            color: box.copied ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.14)
                 : copyButton.hovered ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(1, 1, 1, 0.07)
            border.width: 1
            border.color: box.copied ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.35) : Qt.rgba(1, 1, 1, 0.1)
        }
        contentItem: Item {
            Row {
                id: copyRow
                anchors.centerIn: parent
                spacing: 6

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    size: 14
                    iconName: box.copied ? "check" : "copy"
                    color: box.copied ? "#6ff0c0" : Theme.text
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: box.copied ? qsTr("Copied") : qsTr("Copy")
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: box.copied ? "#6ff0c0" : Theme.text
                }
            }
        }
    }

    Timer {
        id: copiedTimer
        interval: 2000
        onTriggered: box.copied = false
    }
}
