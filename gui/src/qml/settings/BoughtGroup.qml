import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

import "../controls" as C
import ".."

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

    // ---- your Ko-fi e-mail (docs/kofi-link.md): no account, a number to the address; then the purchases
    // list themselves, new ones show by themselves, and each can be used here or given to a friend
    readonly property var purchases: Chiaki.settings.kofiLinked ? Chiaki.settings.kofiPurchases || [] : []

    /** A look's own pieces the app knows, for the gift list: the looks' nameplates and the emote packs (friendgift.h). */
    function giftPieces() {
        const out = [];
        const plates = Chiaki.skins ? Chiaki.skins.servedPlates || [] : [];
        for (let i = 0; i < plates.length; ++i)
            out.push({ kind: "plate", id: plates[i].id, name: plates[i].name || "", look: plates[i].look || "" });
        const packs = Chiaki.emotes ? Chiaki.emotes.packs || [] : [];
        for (let i = 0; i < packs.length; ++i)
            out.push({ kind: "emotes", id: packs[i].id, name: packs[i].name || "", look: packs[i].look || "", kofi: packs[i].kofi || "", earned: !!packs[i].earned });
        return out;
    }
    readonly property var catalogue: Chiaki.friends && Chiaki.friends.giftCatalogue
        ? Chiaki.friends.giftCatalogue(Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : [], Chiaki.skins ? Chiaki.skins.skins || [] : [], giftPieces(),
                                         Chiaki.skins ? Chiaki.skins.memberships || [] : []) : []

    /** A purchase as a gift's "what" and its name, from the shop's list. */
    function whatOf(p) {
        return Chiaki.friends && Chiaki.friends.giftWhatOf ? Chiaki.friends.giftWhatOf(p) : "";
    }
    function nameOf(p) {
        const what = whatOf(p);
        for (let i = 0; i < catalogue.length; ++i) {
            if (catalogue[i].what === what && what !== "year")
                return catalogue[i].name;
        }
        if (p.member)
            return qsTr("Membership: %1").arg(p.member);
        // One of a set's codes (matching skins), while the set has no Ko-fi item to name it
        if (p.set) {
            const list = Chiaki.skins ? Chiaki.skins.skins || [] : [];
            for (let i = 0; i < list.length; ++i) {
                if (list[i].set === p.set)
                    return qsTr("%1: matching skins").arg(list[i].setName || p.set);
            }
        }
        if (p.skin_credits > 0 && (!p.looks || p.looks.length === 0)) {
            const n = p.skin_credits + (p.skins ? p.skins.length : 0);
            return n === 1 ? qsTr("One controller skin of your choice") : qsTr("Any %1 controller skins").arg(n);
        }
        return qsTr("A Ko-fi purchase");
    }
    function stateOf(p) {
        if (p.given)
            return p.givenTo ? qsTr("Given to %1").arg(p.givenTo) : qsTr("Given away");
        // A gift from a friend, kept with this address (docs/kofi-link.md "Gifts kept")
        if (p.gift)
            return p.here ? qsTr("A gift, yours here") : qsTr("A gift, kept safe");
        if (p.here)
            return p.used > 2 ? qsTr("Yours here, and on %1 more devices").arg(p.used - 1)
                : p.used === 2 ? qsTr("Yours here, and on 1 more device") : qsTr("Yours here");
        if (p.used > 0)
            return p.used === 1 ? qsTr("In use on 1 device") : qsTr("In use on %1 devices").arg(p.used);
        return qsTr("Not used yet");
    }

    Component.onCompleted: {
        if (Chiaki.settings.kofiLinked) {
            Chiaki.settings.refreshPurchases();
            if (Chiaki.scenes && Chiaki.scenes.refreshStore)
                Chiaki.scenes.refreshStore();
            if (Chiaki.skins && Chiaki.skins.refresh)
                Chiaki.skins.refresh();
        }
    }
    // Seen here: the note of something new goes
    Component.onDestruction: if (Chiaki.settings.kofiNew > 0) Chiaki.settings.seenPurchases()

    C.SettingsRow {
        id: linkRow
        title: qsTr("Your e-mail")
        subtitle: Chiaki.settings.kofiNote.length > 0 ? Chiaki.settings.kofiNote
                  : Chiaki.settings.kofiLinked ? qsTr("Linked to %1. What you buy on Ko-fi with it, and the gifts friends gave you, show up here by themselves, to use here or to give to a friend. No account, no password: only this device knows the address.").arg(Chiaki.settings.kofiEmail || qsTr("your address"))
                  : qsTr("Link the address you pay with on Ko-fi, and your purchases show up here without codes: on a new device, and whatever you buy later. Gifts from friends stay yours with it too, with any address of yours. A number comes to that address once; no account, no password.")
        keywords: qsTr("ko-fi e-mail link purchases account restore new device gift keep safe no code")
        textMinimum: 220

        C.Field {
            id: linkField
            visible: !Chiaki.settings.kofiLinked
            Layout.preferredWidth: 220
            Accessible.name: Chiaki.settings.kofiWaiting ? qsTr("Number from the e-mail") : qsTr("Your Ko-fi e-mail address")
            hint: Chiaki.settings.kofiWaiting ? qsTr("Number from the e-mail") : qsTr("Your Ko-fi e-mail address")
            inputMethodHints: Chiaki.settings.kofiWaiting ? Qt.ImhDigitsOnly : (Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText)
            onAccepted: if (linkButton.enabled) linkButton.clicked()
        }
        C.PillButton {
            id: linkButton
            visible: !Chiaki.settings.kofiLinked
            small: true
            iconName: Chiaki.settings.kofiWaiting ? "check" : "link"
            text: Chiaki.settings.kofiBusy ? qsTr("One moment…") : Chiaki.settings.kofiWaiting ? qsTr("Link") : qsTr("Send a number")
            enabled: !Chiaki.settings.kofiBusy && linkField.text.trim().length > 0
            onClicked: {
                if (Chiaki.settings.kofiWaiting)
                    Chiaki.settings.confirmKofi(linkField.text);
                else
                    Chiaki.settings.linkKofi(linkField.text);
                linkField.text = "";
            }
        }
        C.PillButton {
            visible: !Chiaki.settings.kofiLinked && Chiaki.settings.kofiWaiting
            small: true
            kind: "ghost"
            text: qsTr("Another address")
            onClicked: Chiaki.settings.linkKofi("")
        }
        C.PillButton {
            visible: Chiaki.settings.kofiLinked
            small: true
            kind: "ghost"
            text: qsTr("Unlink")
            onClicked: Chiaki.settings.unlinkKofi()
        }
    }

    Repeater {
        model: bought.purchases

        delegate: C.SettingsRow {
            id: purchaseRow
            required property var modelData
            readonly property string what: bought.whatOf(modelData)
            readonly property bool canUse: !modelData.here && !modelData.given && modelData.used < modelData.most
            readonly property bool canGive: modelData.used === 0 && !modelData.given && what.length > 0
            sub: true
            title: (modelData.isNew ? "✨ " : "") + bought.nameOf(modelData)
            subtitle: bought.stateOf(modelData)
            keywords: qsTr("purchase ko-fi use here give gift")
            textMinimum: 180

            GiftPicture {
                Layout.preferredWidth: 64
                Layout.preferredHeight: 40
                radius: 8
                what: purchaseRow.what || (purchaseRow.modelData.member ? "year" : "")
            }
            C.PillButton {
                visible: purchaseRow.canUse
                small: true
                kind: "primary"
                text: Chiaki.settings.codeBusy && Chiaki.settings.codeWhere === "purchase" ? qsTr("One moment…") : qsTr("Use it here")
                enabled: !Chiaki.settings.codeBusy
                onClicked: Chiaki.settings.usePurchase(purchaseRow.modelData.ref)
            }
            C.PillButton {
                id: giveButton
                visible: purchaseRow.canGive
                small: true
                kind: "ghost"
                iconName: "gift"
                text: qsTr("Give…")
                onClicked: friendsMenu.popup(giveButton, 0, giveButton.height + 4)

                C.Menu {
                    id: friendsMenu

                    Repeater {
                        model: Chiaki.friends && Chiaki.friends.enabled ? Chiaki.friends.friends : []

                        delegate: C.MenuEntry {
                            required property var modelData
                            text: modelData.name || qsTr("A friend")
                            onTriggered: root.giveFromPurchase({ fp: modelData.fp, name: modelData.name || "" }, purchaseRow.modelData.ref)
                        }
                    }
                    C.MenuEntry {
                        iconName: "people"
                        enabled: false
                        visible: !Chiaki.friends || !Chiaki.friends.enabled || Chiaki.friends.friends.length === 0
                        height: visible ? implicitHeight : 0
                        text: qsTr("Add a friend first, under Friends")
                    }
                }
            }
        }
    }

    // What using a purchase here said
    C.SettingsRow {
        visible: Chiaki.settings.codeWhere === "purchase" && Chiaki.settings.codeNote.length > 0
        sub: true
        title: Chiaki.settings.codeFailed ? qsTr("Not used") : qsTr("Done")
        subtitle: Chiaki.settings.codeWhere === "purchase" ? Chiaki.settings.codeNote : ""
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
