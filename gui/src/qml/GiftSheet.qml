import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking
import "controls" as C

// Giving a friend something from the project's Ko-fi shop (friendgift.h): pick it, buy it on Ko-fi,
// paste the code Ko-fi's order e-mails, wrap it (a design, a few words) and send it into the chat.
// Ko-fi sends every code to the buyer: there is no way around pasting it once. The code is looked
// at by the looks server first (peek: what it holds, whether it is in use), never redeemed here.
// What was picked stays while the app runs, so that buying on Ko-fi and coming back finds it.
Rectangle {
    id: sheet

    /** FriendsClient (Chiaki.friends). */
    property var fr: null
    /** The friend it is for: {fp, name}. */
    property var friend: null
    /** What was picked and typed, per friend, while the app runs: fp -> {what, code, design, note}. */
    property var drafts: ({})
    signal back()
    signal sent()

    /** "pick" (what to give) or "code" (buy, paste, wrap, send). */
    property string step: "pick"
    property var item: null
    property string code: ""
    property var peek: null
    property string design: "winter"
    property bool peeking: false
    /** A draft's gift whose item is not in the list yet (the shop still loading). */
    property string draftWhat: ""

    readonly property string friendName: friend ? friend.name || qsTr("your friend") : ""
    readonly property var items: fr ? fr.giftCatalogue(Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : [], Chiaki.skins ? Chiaki.skins.skins || [] : []) : []
    readonly property var shown: {
        const words = search.text.trim().toLowerCase();
        const out = [];
        for (let i = 0; i < items.length; ++i) {
            const it = items[i];
            if (words && (it.name + " " + it.line).toLowerCase().indexOf(words) < 0)
                continue;
            const kind = it.what.split(":")[0];
            out.push(Object.assign({}, it, {
                group: kind === "four" || kind === "year" ? qsTr("Bundles") : kind === "skin" ? qsTr("Controller skins") : qsTr("Looks for their stream")
            }));
        }
        return out;
    }
    readonly property string fits: peek ? peek.fits || "" : ""
    readonly property var holdsItem: {
        const h = peek ? peek.holds || "" : "";
        for (let i = 0; i < items.length; ++i) {
            if (items[i].what === h)
                return items[i];
        }
        return null;
    }
    readonly property bool canSend: !!item && code.length === 19 && !peeking && fits !== "other" && fits !== "unknown" && fits !== "replaced" && fits !== "bad"

    color: C.Theme.ground

    function start(f) {
        friend = f;
        const d = f ? drafts[f.fp] : null;
        item = null;
        step = "pick";
        code = "";
        peek = null;
        peeking = false;
        draftWhat = "";
        design = "winter";
        search.text = "";
        codeField.text = "";
        noteField.text = "";
        if (d) {
            for (let i = 0; i < items.length; ++i) {
                if (items[i].what === d.what)
                    item = items[i];
            }
            if (!item)
                draftWhat = d.what || "";
            design = d.design || "winter";
            noteField.text = d.note || "";
            codeField.text = d.code || "";
            step = item || d.code ? "code" : "pick";
        }
        if (Chiaki.scenes && Chiaki.scenes.refreshStore)
            Chiaki.scenes.refreshStore();
        if (Chiaki.skins && Chiaki.skins.refresh)
            Chiaki.skins.refresh();
    }

    function keep() {
        if (!friend)
            return;
        const all = Object.assign({}, drafts);
        all[friend.fp] = { what: item ? item.what : "", code: codeField.text, design: design, note: noteField.text };
        drafts = all;
    }

    /** Asks what the code holds for the gift picked now; an answer for another code or gift is not taken. */
    function check() {
        peek = null;
        peeking = !!code;
        if (code)
            fr.peekGift(code, item ? item.what : "");
    }

    function pick(it) {
        item = it;
        draftWhat = "";
        step = "code";
        keep();
        check();
    }

    // The shop came in: a draft's gift is in it now
    onItemsChanged: {
        if (item || !draftWhat)
            return;
        for (let i = 0; i < items.length; ++i) {
            if (items[i].what === draftWhat) {
                item = items[i];
                draftWhat = "";
                check();
                return;
            }
        }
    }

    function codeTyped(text) {
        const found = fr ? fr.giftCode(text).code : "";
        if (found !== code) {
            code = found;
            check();
        }
        keep();
    }

    function send() {
        if (!canSend)
            return;
        const ok = fr.sendGift(friend.fp, { code: code, what: item.what, name: item.name, design: design, note: noteField.text.trim() });
        if (!ok)
            return;
        const all = Object.assign({}, drafts);
        delete all[friend.fp];
        drafts = all;
        sent();
    }

    Connections {
        target: sheet.fr
        function onGiftPeeked(code, answer) {
            if (code !== sheet.code || (answer.what || "") !== (sheet.item ? sheet.item.what : ""))
                return;
            sheet.peeking = false;
            sheet.peek = answer;
            // A code bought without picking here first: it says what it is, and is asked again for it
            if (!sheet.item && sheet.holdsItem) {
                sheet.item = sheet.holdsItem;
                sheet.keep();
                sheet.check();
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 12
            Layout.bottomMargin: 8
            spacing: 8

            C.IconButton {
                iconName: "back"
                tip: qsTr("Back")
                onClicked: {
                    if (sheet.step === "code" && !sheet.code) {
                        sheet.step = "pick";
                        return;
                    }
                    sheet.keep();
                    sheet.back();
                }
            }

            Label {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                elide: Text.ElideRight
                font.pixelSize: 18
                font.bold: true
                color: C.Theme.text
                text: qsTr("A gift for %1").arg(sheet.friendName)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: C.Theme.line
        }

        // ---------------------------------------------------- what to give
        ColumnLayout {
            visible: sheet.step === "pick"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 10

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: C.Theme.textSoft
                font.pixelSize: 13
                text: qsTr("Pick something from the Ko-fi shop. You pay for it on Ko-fi, Ko-fi e-mails you its code, and it goes to %1 here, wrapped.").arg(sheet.friendName)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                C.Field {
                    id: search
                    Layout.fillWidth: true
                    iconName: "search"
                    hint: qsTr("Search skins and looks")
                }
                C.PillButton {
                    small: true
                    kind: "ghost"
                    text: qsTr("I have a code")
                    onClicked: {
                        sheet.item = null;
                        sheet.step = "code";
                        codeField.forceActiveFocus();
                    }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: sheet.shown
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Column {
                    id: entry
                    required property var modelData
                    required property int index
                    // A heading where a group starts (the list is in groups' order)
                    readonly property bool starts: index === 0 || sheet.shown[index - 1].group !== modelData.group
                    width: list.width
                    spacing: 0

                    Text {
                        visible: entry.starts
                        width: parent.width
                        topPadding: entry.index === 0 ? 0 : 10
                        bottomPadding: 6
                        textFormat: Text.PlainText
                        color: C.Theme.textDim
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1.1
                        font.capitalization: Font.AllUppercase
                        text: entry.modelData.group
                    }

                ItemDelegate {
                    id: row
                    readonly property var modelData: entry.modelData
                    width: list.width
                    height: 64
                    padding: 0
                    onClicked: sheet.pick(row.modelData)
                    Accessible.name: row.modelData.name + ", " + row.modelData.price

                    background: Rectangle {
                        radius: 12
                        color: row.hovered || row.visualFocus ? C.Theme.cardHigh : C.Theme.card
                        border.width: row.visualFocus ? 2 : 0
                        border.color: C.Theme.focus
                    }

                    contentItem: RowLayout {
                        spacing: 12

                        GiftPicture {
                            Layout.leftMargin: 8
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 48
                            radius: 9
                            what: row.modelData.what
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: C.Theme.text
                                font.pixelSize: 14
                                font.bold: true
                                text: row.modelData.name
                            }
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: C.Theme.textSoft
                                font.pixelSize: 12
                                text: row.modelData.line
                            }
                        }

                        Text {
                            Layout.rightMargin: 14
                            textFormat: Text.PlainText
                            color: C.Theme.text
                            font.pixelSize: 14
                            font.bold: true
                            text: row.modelData.price
                        }
                    }
                }
                }

                Text {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    textFormat: Text.PlainText
                    color: C.Theme.textDim
                    font.pixelSize: 13
                    text: sheet.items.length <= 2 && !search.text ? qsTr("Loading the shop…") : qsTr("Nothing by that name")
                }
            }
        }

        // ---------------------------------------------------- buy, paste, wrap, send
        Flickable {
            id: codeFlick
            visible: sheet.step === "code"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: codeColumn.implicitHeight + 32
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: codeColumn
                x: 16
                y: 14
                width: codeFlick.width - 32
                spacing: 10

                // What it is (once known)
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 72
                    radius: 14
                    color: C.Theme.card
                    visible: !!sheet.item

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 12

                        GiftPicture {
                            Layout.preferredWidth: 70
                            Layout.preferredHeight: 52
                            radius: 9
                            what: sheet.item ? sheet.item.what : ""
                            design: sheet.design
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: C.Theme.text
                                font.pixelSize: 14
                                font.bold: true
                                text: sheet.item ? sheet.item.name : ""
                            }
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: C.Theme.textSoft
                                font.pixelSize: 12
                                text: sheet.item ? sheet.item.price + " · " + sheet.item.line : ""
                            }
                        }
                        C.PillButton {
                            small: true
                            kind: "ghost"
                            text: qsTr("Change")
                            onClicked: sheet.step = "pick"
                        }
                    }
                }

                // 1. Buy it
                StepTitle {
                    visible: !!sheet.item
                    number: 1
                    text: qsTr("Buy it on Ko-fi")
                }
                C.PillButton {
                    visible: !!sheet.item
                    Layout.fillWidth: true
                    kind: sheet.code ? "ghost" : "brand"
                    iconName: "external"
                    text: sheet.item ? qsTr("Buy on Ko-fi · %1").arg(sheet.item.price) : ""
                    onClicked: Qt.openUrlExternally(sheet.fr.giftKofiUrl(sheet.item.what, sheet.item.kofi || ""))
                }
                Text {
                    visible: !!sheet.item
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: C.Theme.textSoft
                    font.pixelSize: 12
                    text: sheet.item && sheet.item.what.indexOf("lookskin:") === 0
                          ? qsTr("On Ko-fi, choose “With its controller skin”. Ko-fi e-mails you the code after paying: don't redeem it yourself, it's theirs.")
                          : qsTr("Ko-fi e-mails you the code after paying: don't redeem it yourself, it's theirs.")
                }

                // 2. The code
                StepTitle {
                    number: sheet.item ? 2 : 1
                    text: qsTr("Paste the code from the e-mail")
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    C.Field {
                        id: codeField
                        objectName: "giftCode"
                        Layout.fillWidth: true
                        hint: "ABCD-EFGH-JKLM-NPQR"
                        maximumLength: 2000
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhPreferUppercase
                        onTextChanged: sheet.codeTyped(text)
                    }
                    C.PillButton {
                        small: true
                        kind: "ghost"
                        iconName: "copy"
                        text: qsTr("Paste")
                        onClicked: {
                            codeField.selectAll();
                            codeField.paste();
                        }
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: sheet.fits === "ok" ? C.Theme.good
                           : sheet.fits === "used" ? C.Theme.textSoft
                           : sheet.peeking ? C.Theme.textDim : C.Theme.bad
                    text: sheet.peeking ? qsTr("Looking at the code…")
                          : sheet.code.length !== 19 ? (codeField.text.trim().length >= 16 ? qsTr("That's no code: a code has 16 letters and digits.") : "")
                          : sheet.fits === "ok" ? qsTr("✓ The code for %1, not used yet.").arg(sheet.item ? sheet.item.name : qsTr("this gift"))
                          : sheet.fits === "used" ? qsTr("This code is in use already: %1 would share it with whoever uses it now (it works on six installations).").arg(sheet.friendName)
                          : sheet.fits === "other" ? (sheet.holdsItem ? qsTr("This code is for %1.").arg(sheet.holdsItem.name) : qsTr("This code is for something else."))
                          : sheet.fits === "unknown" ? qsTr("This code isn't known. Check it against the e-mail.")
                          : sheet.fits === "replaced" ? qsTr("This code was replaced by a newer one. Use the code from the newest e-mail.")
                          : ""
                }
                C.PillButton {
                    visible: sheet.fits === "other" && !!sheet.holdsItem
                    small: true
                    kind: "primary"
                    text: sheet.holdsItem ? qsTr("Give %1 instead").arg(sheet.holdsItem.name) : ""
                    onClicked: {
                        sheet.item = sheet.holdsItem;
                        sheet.keep();
                        sheet.check();
                    }
                }
                C.PillButton {
                    visible: !sheet.item && sheet.code.length === 19 && !sheet.peeking && !sheet.holdsItem
                    small: true
                    kind: "primary"
                    text: qsTr("Pick what it is")
                    onClicked: sheet.step = "pick"
                }

                // 3. Wrap it
                StepTitle {
                    visible: !!sheet.item
                    number: 3
                    text: qsTr("Wrap it")
                }
                RowLayout {
                    visible: !!sheet.item
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: [["winter", qsTr("Winter night")], ["ginger", qsTr("Gingerbread")], ["neon", qsTr("Neon")]]

                        delegate: AbstractButton {
                            id: paper
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: 62
                            checkable: true
                            checked: sheet.design === modelData[0]
                            onClicked: {
                                sheet.design = modelData[0];
                                sheet.keep();
                            }
                            Accessible.name: modelData[1]

                            contentItem: Item {
                                GiftPicture {
                                    width: parent.width
                                    height: 40
                                    radius: 9
                                    what: ""
                                    design: paper.modelData[0]
                                }
                                Text {
                                    y: 44
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    color: paper.checked ? C.Theme.text : C.Theme.textSoft
                                    font.pixelSize: 11
                                    font.bold: paper.checked
                                    text: paper.modelData[1]
                                }
                            }
                            background: Rectangle {
                                width: parent.width
                                height: 40
                                radius: 10
                                color: "transparent"
                                border.width: paper.checked || paper.visualFocus ? 2 : 0
                                border.color: paper.visualFocus ? C.Theme.focus : C.Theme.brandFrom
                                z: 2
                            }
                        }
                    }
                }
                C.Field {
                    id: noteField
                    visible: !!sheet.item
                    Layout.fillWidth: true
                    maximumLength: 200
                    hint: qsTr("A few words for %1 (optional)").arg(sheet.friendName)
                    onTextChanged: sheet.keep()
                }

                C.PillButton {
                    visible: !!sheet.item
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    implicitHeight: 44
                    kind: "brand"
                    iconName: "gift"
                    enabled: sheet.canSend
                    text: qsTr("Send the gift to %1").arg(sheet.friendName)
                    onClicked: sheet.send()
                }
                Text {
                    visible: !!sheet.item
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: C.Theme.textDim
                    font.pixelSize: 11
                    text: qsTr("It goes into your chat, sealed like every message. %1 opens it with one click and gets it on up to six of their devices.").arg(sheet.friendName)
                }
            }
        }
    }

    component StepTitle: RowLayout {
        id: stepRoot
        property int number: 1
        property alias text: label.text
        Layout.fillWidth: true
        Layout.topMargin: 6
        spacing: 8

        Rectangle {
            width: 22
            height: 22
            radius: 11
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: C.Theme.brandFrom }
                GradientStop { position: 1.0; color: C.Theme.brandTo }
            }
            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: 12
                font.bold: true
                text: stepRoot.number
            }
        }
        Label {
            id: label
            Layout.fillWidth: true
            textFormat: Text.PlainText
            color: C.Theme.text
            font.pixelSize: 14
            font.bold: true
        }
    }
}
