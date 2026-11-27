import QtQuick
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "controls" as C

// The console asks for the passcode of the user on it (its 4-digit login PIN) while connecting,
// in the look of every box: over the game (StreamView), in the window of its own the OpenGL
// renderer needs, and while connecting over PSN (PsnView). The digits go straight in; Return logs
// in, and Cancel, Escape, Circle or the × stop connecting, since the console waits for nothing else.
C.ModalDialog {
    id: dialog

    /** The console's name, for the small line; empty: "Your console". */
    property string consoleName: ""

    signal pinEntered(string pin)
    signal cancelled()

    kind: "neutral"
    iconName: "lock"
    size: "small"
    kicker: consoleName.length > 0 ? consoleName : qsTr("Your console")
    title: qsTr("Type your passcode")
    text: qsTr("Your user on the console has a 4-digit passcode, and the console asks for it now.")
    primaryText: qsTr("Log in")
    secondaryText: qsTr("Cancel")
    primaryEnabled: pin.acceptableInput

    onAboutToShow: pin.text = ""
    // The digits go in at once, without a click first
    onOpened: Qt.callLater(() => pin.forceActiveFocus(Qt.TabFocusReason))
    onPrimaryChosen: pinEntered(pin.text)
    onSecondaryChosen: cancelled()

    QQC.TextField {
        id: pin
        width: parent ? parent.width : 300
        height: 52
        leftPadding: 16
        rightPadding: 16
        topPadding: 0
        bottomPadding: 0
        verticalAlignment: TextInput.AlignVCenter
        color: C.Theme.text
        selectionColor: C.Theme.button
        selectedTextColor: "#ffffff"
        font.pixelSize: 24
        font.weight: Font.ExtraBold
        font.letterSpacing: 12
        maximumLength: 4
        inputMethodHints: Qt.ImhDigitsOnly
        // Not in a stream's picture where the streamer mode is on
        echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
        validator: RegularExpressionValidator { regularExpression: /[0-9]{4}/ }
        Accessible.name: qsTr("Passcode")

        // The field has the keys while the box is open: Return and Escape answer from here
        Keys.onReturnPressed: if (acceptableInput) dialog.choose("primary")
        Keys.onEnterPressed: if (acceptableInput) dialog.choose("primary")
        Keys.onEscapePressed: dialog.choose("secondary")

        background: Rectangle {
            implicitWidth: 200
            implicitHeight: 52
            radius: C.Theme.radiusField
            color: C.Theme.field
            border.width: pin.activeFocus ? 2 : 1
            border.color: pin.activeFocus ? C.Theme.brandFrom : Qt.rgba(1, 1, 1, 0.12)

            Text {
                anchors.verticalCenter: parent.verticalCenter
                x: pin.leftPadding
                visible: pin.length === 0 && pin.preeditText.length === 0
                text: qsTr("4 digits")
                color: C.Theme.textDim
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
        }
    }

    Text {
        width: parent ? parent.width : 300
        text: qsTr("To skip this next time, save it with PIN on the console’s card under Your consoles.")
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
        lineHeight: 1.25
        color: C.Theme.textDim
        font.pixelSize: 13
    }
}
