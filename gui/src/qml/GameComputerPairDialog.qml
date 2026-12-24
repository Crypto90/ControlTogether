import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "controls" as C

// Pairing a game computer (docs/game-computer.md): it shows an 8-digit PIN, on its screen or
// with `controltogether-host pair`, and this app types it in once. The PIN itself never travels.
DialogView {
    id: dialog
    property string gcId
    property string gcName
    /** The PIN is on its screen as a notification; otherwise only `controltogether-host pair` shows it. */
    property bool onScreen: true
    property int seconds: 300
    property bool pairing: false
    property string message: ""

    title: qsTr("Pair %1").arg(gcName)
    buttonText: pairing ? qsTr("Pairing…") : qsTr("Pair")
    buttonEnabled: pin.acceptableInput && !pairing
    onAccepted: {
        pairing = true;
        message = "";
        Chiaki.submitGameComputerPin(gcId, pin.text);
    }

    Item {
        id: page

        Connections {
            target: Chiaki

            function onGameComputerPaired(id, name) {
                if (id !== dialog.gcId)
                    return;
                dialog.pairing = false;
                stack.pop();
            }

            function onGameComputerPairFailed(id, text) {
                if (id !== dialog.gcId)
                    return;
                dialog.pairing = false;
                dialog.message = text;
                pin.text = "";
                pin.forceActiveFocus(Qt.TabFocusReason);
            }

            function onGameComputerPinShown(id, name, onScreen, seconds) {
                if (id !== dialog.gcId)
                    return;
                dialog.onScreen = onScreen;
                dialog.seconds = seconds;
                dialog.message = "";
            }
        }

        C.FormCard {
            title: qsTr("Type the PIN it shows")
            text: dialog.onScreen
                  ? qsTr("%1 shows an 8-digit PIN on its screen now. Type it here to pair this app with it, once.").arg(dialog.gcName)
                  : qsTr("%1 has a PIN ready. Type it here to pair this app with it, once.").arg(dialog.gcName)
            footnote: qsTr("On a Steam Deck in Game Mode it shows over the game. No PIN on its screen (closed, or a computer without a desktop)? On that computer, press Show a PIN in its app under Settings › Game computer, or run controltogether-host pair in a terminal or over SSH. The PIN works for 5 minutes.")

            ColumnLayout {
                width: Math.min(512, page.width - 80)
                spacing: 6

                Text {
                    text: qsTr("PIN")
                    color: C.Theme.textSoft
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }

                C.Field {
                    id: pin
                    Layout.fillWidth: true
                    Accessible.name: qsTr("PIN")
                    hint: qsTr("8 digits")
                    validator: RegularExpressionValidator { regularExpression: /[0-9]{4} ?[0-9]{4}/ }
                    inputMethodHints: Qt.ImhDigitsOnly
                    echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                    firstInFocusChain: true
                    onAccepted: if (dialog.buttonEnabled) dialog.accepted()
                    Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
                }

                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    visible: dialog.message.length > 0
                    wrapMode: Text.WordWrap
                    color: C.Theme.bad
                    font.pixelSize: 13
                    textFormat: Text.PlainText
                    text: dialog.message
                }

                C.PillButton {
                    Layout.topMargin: 8
                    small: true
                    kind: "ghost"
                    text: qsTr("Show a new PIN")
                    lastInFocusChain: true
                    onClicked: {
                        dialog.message = "";
                        Chiaki.pairGameComputer(dialog.gcId);
                    }
                }
            }
        }
    }
}
