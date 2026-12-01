import QtQuick
import QtQuick.Layouts

import org.streetpea.chiaking

import "../controls" as C

// What was bought on Ko-fi (server/looks/README.md), in one place for looks, controller skins and
// memberships: a code from an order's e-mail redeemed for this installation (Chiaki.settings.redeemCode),
// moved here from a computer in use with the order's e-mail address, a lost code sent again, and this
// computer giving up its places. Settings › Supporter; Stream scenes › Look and Controller skins lead here.
C.SettingsGroup {
    id: bought
    title: qsTr("Bought on Ko-fi")

    // The code's looks, skins and key: shown again where they live
    Connections {
        target: Chiaki.settings
        function onCodeRedeemed() {
            if (Chiaki.scenes)
                Chiaki.scenes.refreshStore();
        }
    }

    C.SettingsRow {
        id: redeemRow
        readonly property bool busy: Chiaki.settings.codeBusy && Chiaki.settings.codeWhere === "shop"
        readonly property string note: Chiaki.settings.codeWhere === "shop" ? Chiaki.settings.codeNote : ""
        title: qsTr("Redeem a code")
        subtitle: redeemRow.note.length > 0 ? redeemRow.note
                  : qsTr("Bought a look, a controller skin or a membership on Ko-fi? Enter the code from the e-mail of your order. The same code works in ControlTogether and in CryptoPad, six times in all: each app on each computer counts once. Looks then wait under Settings › Stream scenes › Look, skins under Settings › Controller skins; a membership's key goes into the field above.")
        keywords: qsTr("redeem code ko-fi bought buy purchase order e-mail look skin voucher membership supporter key")
        textMinimum: 200

        C.Field {
            id: codeField
            Layout.preferredWidth: 220
            Accessible.name: qsTr("Code")
            hint: "ABCD-EFGH-JKLM-NPQR"
            inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
            onAccepted: if (redeemButton.enabled) redeemButton.clicked()
        }

        C.PillButton {
            id: redeemButton
            small: true
            iconName: "check"
            text: redeemRow.busy ? qsTr("Redeeming…") : qsTr("Redeem")
            enabled: !redeemRow.busy && codeField.text.trim().length > 0
            onClicked: Chiaki.settings.redeemCode(codeField.text, "shop")
        }
    }

    // The code just entered is in use on all its computers: moved here with the order's e-mail address
    MoveCodeRow {
        where: "shop"
    }

    // A lost code: a new one goes to the e-mail address of the order (Chiaki.settings.sendLostCode), for
    // looks, skins and memberships alike; the computers that use the old one keep working with the new one
    C.SettingsRow {
        id: lostRow
        readonly property bool busy: Chiaki.settings.lostBusy
        sub: true
        title: qsTr("Lost your code?")
        subtitle: Chiaki.settings.lostNote.length > 0 ? Chiaki.settings.lostNote
                  : qsTr("A new code comes to the e-mail address you paid with on Ko-fi, for looks, skins and memberships alike. It replaces the old one, and your computers keep working with it.")
        keywords: qsTr("lost code forgot e-mail new code restore purchase reinstall order ko-fi membership skin")
        textMinimum: 200

        C.Field {
            id: lostField
            Layout.preferredWidth: 240
            Accessible.name: qsTr("E-mail address of your order")
            hint: qsTr("E-mail address of your order")
            inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onAccepted: if (lostButton.enabled) lostButton.clicked()
        }

        C.PillButton {
            id: lostButton
            small: true
            iconName: "send"
            text: lostRow.busy ? qsTr("Sending…") : qsTr("Send me a new code")
            enabled: !lostRow.busy && lostField.text.trim().length > 0
            onClicked: Chiaki.settings.sendLostCode(lostField.text)
        }
    }

    // A computer being sold or reset gives up its places on the codes redeemed here
    // (Chiaki.settings.releasePurchases), so that another one can take them
    C.SettingsRow {
        readonly property bool done: Chiaki.settings.releaseNote.length > 0
        visible: Chiaki.settings.hasPurchases || done
        title: qsTr("Remove this computer from my purchases")
        subtitle: done ? Chiaki.settings.releaseNote
                  : qsTr("Before you sell or reset this computer: it gives up its place on your codes, so that another computer can take it. Its looks stay installed here, without updates; its skins go.")
        keywords: qsTr("remove computer release give up place sell reset purchases code membership")
        textMinimum: 200

        C.PillButton {
            visible: Chiaki.settings.hasPurchases
            small: true
            kind: "danger"
            iconName: "leave"
            text: Chiaki.settings.releaseBusy ? qsTr("Removing…") : qsTr("Remove…")
            enabled: !Chiaki.settings.releaseBusy
            onClicked: root.showConfirmDialog(qsTr("Remove this computer from your purchases?"),
                qsTr("It gives up its place on every code redeemed here, and a supporter key from a membership goes from it. The looks stay installed here, without updates; its controller skins go. Redeeming the code again takes a place back, if one is free."),
                () => Chiaki.settings.releasePurchases(), null,
                { kind: "danger", icon: "remove-person", kicker: qsTr("Bought on Ko-fi"), yes: qsTr("Remove"), no: qsTr("Cancel") })
        }
    }
}
