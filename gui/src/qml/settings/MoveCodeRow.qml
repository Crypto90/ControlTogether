import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "../controls" as C

// A code in use on all its computers, moved to this one with the e-mail address of its Ko-fi
// order: a number goes to that address, and typed in here it moves the code; the computer used
// longest ago gives up its place (server/looks/README.md, move). Shown where the code was entered,
// right below its row: Settings › Stream scenes › Look and Settings › Supporter.
C.SettingsRow {
    id: moveRow
    /** Where the code was entered: "look" or "supporter" (Chiaki.settings.codeWhere). */
    property string where
    readonly property bool sent: Chiaki.settings.moveSent
    readonly property bool busy: Chiaki.settings.moveBusy

    visible: Chiaki.settings.codeWhere === moveRow.where && Chiaki.settings.codeMovable
    sub: true
    title: qsTr("Move it to this computer")
    subtitle: Chiaki.settings.moveNote.length > 0 ? Chiaki.settings.moveNote
              : qsTr("Type the e-mail address you paid with on Ko-fi, and a number comes to it. With the number, this computer takes the place of the one you used longest ago; that one keeps its looks, without updates.")
    keywords: qsTr("move code computer new full places e-mail number transfer")
    textMinimum: 200

    C.Field {
        id: mailField
        visible: !moveRow.sent
        Layout.preferredWidth: 240
        Accessible.name: qsTr("E-mail address of your order")
        hint: qsTr("E-mail address of your order")
        inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onAccepted: if (sendButton.enabled) sendButton.clicked()
    }

    C.PillButton {
        id: sendButton
        visible: !moveRow.sent
        small: true
        iconName: "send"
        text: moveRow.busy ? qsTr("Sending…") : qsTr("Send a number")
        enabled: !moveRow.busy && mailField.text.trim().length > 0
        onClicked: Chiaki.settings.askMoveNumber(mailField.text)
    }

    C.Field {
        id: numberField
        visible: moveRow.sent
        Layout.preferredWidth: 130
        Accessible.name: qsTr("Number from the e-mail")
        hint: "123456"
        maximumLength: 7
        inputMethodHints: Qt.ImhDigitsOnly
        validator: RegularExpressionValidator { regularExpression: /[0-9 ]{0,7}/ }
        onAccepted: if (moveButton.enabled) moveButton.clicked()
        onVisibleChanged: if (!visible) text = ""
    }

    C.PillButton {
        id: moveButton
        visible: moveRow.sent
        small: true
        kind: "primary"
        iconName: "check"
        text: moveRow.busy ? qsTr("Moving…") : qsTr("Move")
        enabled: !moveRow.busy && numberField.text.replace(/\s/g, "").length === 6
        onClicked: Chiaki.settings.confirmMove(numberField.text)
    }

    C.TextLink {
        visible: moveRow.sent
        enabled: !moveRow.busy
        text: qsTr("New number")
        onClicked: Chiaki.settings.newMoveNumber()
    }
}
