import QtQuick
import QtQuick.Layouts

import "controls" as C

// How a game computer is updated where it does not update itself (docs/game-computer.md):
// Main.qml's showGameComputerUpdateHelp says it in words, with the one command for Linux and
// SteamOS to copy. Return or Cross copies the command (or closes), Escape or Circle closes.
C.PopupCard {
    id: dialog
    property alias text: label.text
    /** A command to run there; "" for none. */
    property string command: ""
    property bool copied: false
    property Item restoreFocusItem
    // Two items inside (the clipboard's and the column), so the card takes its size from the column itself
    contentWidth: column.implicitWidth
    contentHeight: column.implicitHeight

    onOpened: {
        copied = false;
        label.forceActiveFocus(Qt.TabFocusReason);
    }
    onClosed: {
        if (restoreFocusItem)
            restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
        label.focus = false;
    }

    function copyCommand() {
        clipboard.text = command;
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
        copied = true;
    }

    // A text item is the one thing in QML that reaches the clipboard
    TextEdit {
        id: clipboard
        visible: false
    }

    ColumnLayout {
        id: column
        spacing: 16

        Text {
            id: label
            // A computer's name comes into it: never rich text
            textFormat: Text.PlainText
            Layout.preferredWidth: Math.min(implicitWidth, 480, dialog.parent ? dialog.parent.width - 96 : 480)
            wrapMode: Text.WordWrap
            lineHeight: 1.2
            color: C.Theme.textSoft
            font.pixelSize: 14
            Keys.onEscapePressed: dialog.close()
            Keys.onReturnPressed: {
                if (dialog.command !== "" && !dialog.copied)
                    dialog.copyCommand();
                else
                    dialog.close();
            }
        }

        Rectangle {
            visible: dialog.command !== ""
            Layout.fillWidth: true
            Layout.preferredWidth: label.Layout.preferredWidth
            implicitHeight: commandText.implicitHeight + 20
            radius: 10
            color: Qt.rgba(1, 1, 1, 0.05)
            border.width: 1
            border.color: C.Theme.line

            TextEdit {
                id: commandText
                anchors {
                    left: parent.left
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                    leftMargin: 12
                    rightMargin: 12
                }
                text: dialog.command
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                color: C.Theme.text
                selectionColor: C.Theme.brandFrom
                font.family: "monospace"
                font.pixelSize: 12
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 10

            C.GlyphButton {
                visible: dialog.command !== ""
                text: dialog.copied ? qsTr("Copied") : qsTr("Copy the command")
                primary: !dialog.copied
                glyph: dialog.copied ? "" : root.controllerButton("cross")
                onClicked: dialog.copyCommand()
            }

            C.GlyphButton {
                text: qsTr("OK")
                primary: dialog.command === "" || dialog.copied
                glyph: dialog.command === "" || dialog.copied ? root.controllerButton("cross") : root.controllerButton("moon")
                onClicked: dialog.close()
            }
        }
    }
}
