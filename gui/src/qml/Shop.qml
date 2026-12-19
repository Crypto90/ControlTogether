import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects

import org.streetpea.chiaking
import "controls" as C
import "controls/shopmodel.mjs" as M
import "controls/emotemotion.js" as EmotePreview
import "controls/pieces.js" as Pieces

// The shop (docs/shop.md), as the page draws it (web/js/shopview.js, the same choices from
// shopmodel.mjs): browsed like a store, a look's own page with each way to get it, bought on Ko-fi.
// For a friend it ends wrapped and sent into their chat (friendgift.h); for oneself, redeemed here.
// ShopPopup.qml puts it over the window.
Item {
    id: shop

    /** "friend" (a gift) or "me". */
    property string mode: "friend"
    /** The friend it is for: {fp, name, owned: {items, all} as their apps told it, or null}. */
    property var friend: null
    /** Whose picture the look's nameplate goes round: {name, picture, plate}. */
    property var who: null
    /** One shelf's key ("" for all). */
    property string only: ""
    /** What was picked and typed, per friend, while the app runs: fp -> {what, code, design, note}. */
    property var drafts: ({})
    signal closed()
    signal sent(string fp)
    /** Where a piece of one's own is worn (its settings page). */
    signal wear(string what)

    readonly property bool forFriend: mode === "friend"
    readonly property string friendName: friend ? friend.name || qsTr("your friend") : ""
    /**
     * Who the nameplates, whole sets and entrances show (the banner and every card alike): one's own name and picture,
     * the friend's for a gift; without a picture their initial on the brand's colours (C.Avatar).
     */
    readonly property string personName: forFriend ? friendName : (Chiaki.settings.coplayName || qsTr("You"))
    readonly property string personPicture: who && who.picture ? who.picture : forFriend ? "" : (Chiaki.settings.coplayAvatarUrl || "")
    readonly property var fr: Chiaki.friends || null
    readonly property bool narrow: width < 720
    /**
     * The memberships at the top (shopmodel.mjs MEMBERSHIPS, membershipView()): "offer" (the three tiers on Ko-fi and the
     * year), "member" (a supporter: everything is theirs), "gift" (the year alone), "" (one shelf, a search).
     */
    readonly property string membersView: M.membershipView({ only: shop.only, search: search.text, friend: shop.forFriend,
                                                               supporter: !shop.forFriend && !!(Chiaki.owned && Chiaki.owned.all) })
    readonly property var yearItem: shop.items.find((i) => i.what === "year") || null
    /** The newest looks' pictures for the memberships' cards (MemberArt.qml), newest first. */
    readonly property var memberPictures: shop.storeLooks.filter((l) => !l.earned && !!l.previewUrl)
        .slice().sort((a, b) => String(b.from || "").localeCompare(String(a.from || ""))).slice(0, 3).map((l) => l.previewUrl)
    /** The memberships are on the screen: their pictures move (only then). */
    readonly property bool membersSeen: shop.visible && !shop.page && membersBox.visible
        && membersBox.y + membersBox.height > shopBody.contentY && membersBox.y < shopBody.contentY + shopBody.height
    /** The Supporter card's border: its colours going round, 0..1 in nine seconds while seen. */
    property real borderPhase: 0
    NumberAnimation on borderPhase {
        running: shop.membersSeen
        from: 0
        to: 1
        duration: 9000
        loops: Animation.Infinite
    }
    /** A colour of the brand's three (violet, pink, gold) at a point 0..1 round them. */
    function brandAt(p) {
        const c = [Qt.color("#8c52ff"), Qt.color("#f0469b"), Qt.color("#f2c46a")];
        const q = ((p % 1) + 1) % 1 * 3;
        const i = Math.floor(q), f = q - i;
        const a = c[i % 3], b = c[(i + 1) % 3];
        return Qt.rgba(a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f, 1);
    }
    /** Scrolls the shop's body to one of its parts (the two ways' buttons). */
    function scrollToPart(part) {
        const y = part.mapToItem(bodyColumn, 0, 0).y;
        shopBody.contentY = Math.max(0, Math.min(y - 12, shopBody.contentHeight - shopBody.height));
    }
    readonly property string today: new Date().toISOString().slice(0, 10)

    // ---- what can be bought (the gift catalogue, friendgift.h), and the looks' names and days
    readonly property var storeLooks: Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : []
    readonly property var looks: storeLooks.map((l) => ({ id: l.id, name: l.name, from: l.from || "", earned: !!l.earned }))
    property var items: fr && fr.giftCatalogue ? fr.giftCatalogue(storeLooks, Chiaki.skins ? Chiaki.skins.skins || [] : [], pieces,
                                                                                  Chiaki.skins ? Chiaki.skins.memberships || [] : []) : []
    readonly property var pieces: {
        const out = [];
        const plates = Chiaki.skins ? Chiaki.skins.servedPlates || [] : [];
        for (let i = 0; i < plates.length; ++i)
            out.push({ kind: "plate", id: plates[i].id, name: plates[i].name || "", look: plates[i].look || "", earned: !!plates[i].earned });
        const packs = Chiaki.emotes ? Chiaki.emotes.packs || [] : [];
        for (let i = 0; i < packs.length; ++i)
            out.push({ kind: "emotes", id: packs[i].id, name: packs[i].name || "", look: packs[i].look || "", kofi: packs[i].kofi || "", earned: !!packs[i].earned });
        // The entrances the server lists (Pop in is everybody's: never sold)
        const entrances = Chiaki.skins ? Chiaki.skins.entrances || [] : [];
        for (let i = 0; i < entrances.length; ++i) {
            const e = entrances[i];
            if (e.id !== "hello" && e.sold !== false && (e.name || "").length > 0)
                out.push({ kind: "entrance", id: e.id, name: e.name, look: e.look || "", kofi: e.kofi || "", earned: !!e.earned });
        }
        return out;
    }

    // ---- who owns what: oneself (Chiaki.owned), or the friend (what their apps told)
    readonly property var owner: {
        if (mode === "me") {
            const o = Chiaki.owned || ({});
            const have = o.items || [];
            return { owns: (w) => have.indexOf(w) >= 0, supporter: !!o.all };
        }
        if (!friend || !friend.owned)
            return null;
        const theirs = friend.owned.items || [];
        return { owns: (w) => theirs.indexOf(w) >= 0, supporter: !!friend.owned.all };
    }
    function mine(what) {
        return owner ? M.mineOf(items, what, owner) : "";
    }
    function mineWords(m) {
        if (!m)
            return "";
        return forFriend ? qsTr("Has it") : m === "included" ? qsTr("Included") : qsTr("Yours");
    }

    readonly property var shelves: {
        const o = { looks: looks, today: today, words: search.text, only: only };
        if (owner) {
            o.owns = owner.owns;
            o.supporter = owner.supporter;
        }
        return M.shelves(items, o);
    }
    readonly property var counts: M.counts(items, { looks: looks, today: today, memberships: forFriend ? "gift" : "mine" })
    readonly property var heroes: M.newest(items, looks, 3)
    property int heroAt: 0
    readonly property var hero: heroes.length ? heroes[heroAt % heroes.length] : null
    /** The next look's tease (its day and hint, nothing that names it), while it is still to come. */
    readonly property var nextLook: Chiaki.scenes ? Chiaki.scenes.nextLook || ({}) : ({})

    // ---- a page: a look's (each way to get it) or an item's own; then buy, paste, wrap or redeem
    /** null, {look: id}, {tier: a membership's, with its lengths}, {what: item} or {code: true}. */
    property var page: null
    property var item: null
    property string code: ""
    property var peek: null
    property bool peeking: false
    property string design: "winter"
    property string purchaseRef: ""
    property bool giving: false
    property string note: ""
    property bool done: false
    readonly property var options: page && page.look ? M.lookPage(items, page.look) : page && page.tier ? M.memberLengths(items, page.tier) : []
    readonly property var pageTier: page && page.tier ? M.MEMBERSHIPS.find((m) => m.key === page.tier) || null : null
    /** The memberships that can be paid once for a time, or given (shopmodel.mjs memberTiers()). */
    readonly property var timedTiers: M.memberTiers(items)
    /** So many months in words: "1 month", "3 months", "1 year" (as friends/gift.js monthsWords()). */
    function monthsWords(what) {
        const n = what === "year" ? 12 : Number(what.slice(what.lastIndexOf("-") + 1));
        return n === 12 ? qsTr("1 year") : n === 1 ? qsTr("1 month") : qsTr("%1 months").arg(n);
    }
    /** The page an item is on: its look's, its membership tier's, or its own. */
    function pageOf(look, what) {
        const tier = M.tierOf(items, what);
        return look ? { look: look } : tier ? { tier: tier } : { what: what };
    }
    readonly property var pageLook: {
        if (!page || !page.look)
            return null;
        for (let i = 0; i < storeLooks.length; ++i) {
            if (storeLooks[i].id === page.look)
                return storeLooks[i];
        }
        return null;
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
    readonly property string itemMine: item ? mine(item.what) : ""
    readonly property bool canSend: purchaseRef ? !!item && !giving
                                    : !!item && !itemMine && code.length === 19 && !peeking && ["other", "unknown", "replaced", "bad"].indexOf(fits) < 0
    readonly property bool redeeming: Chiaki.settings && Chiaki.settings.codeBusy && Chiaki.settings.codeWhere === "shop"
    readonly property bool canRedeem: code.length === 19 && !peeking && !redeeming && ["unknown", "replaced", "bad"].indexOf(fits) < 0
    /** The linked purchases nobody uses yet (docs/kofi-link.md). */
    readonly property var purchases: {
        if (!Chiaki.settings || !Chiaki.settings.kofiLinked)
            return [];
        const all = Chiaki.settings.kofiPurchases || [];
        const out = [];
        for (let i = 0; i < all.length; ++i) {
            const p = all[i];
            const what = fr && fr.giftWhatOf ? fr.giftWhatOf(p) : "";
            if (p.used === 0 && !p.given && what)
                out.push({ ref: p.ref, what: what, item: itemFor(what, p) });
        }
        return out;
    }

    function itemFor(what, p) {
        for (let i = 0; i < items.length; ++i) {
            if (items[i].what === what && (!p || !p.member || p.member_waits))
                return items[i];
        }
        return { what: what, name: p && p.member ? qsTr("Membership: %1").arg(p.member) : qsTr("A Ko-fi purchase"), line: "", price: "", kofi: "" };
    }

    function kindOf(what) {
        const s = String(what || "");
        return s.indexOf(":") > 0 ? s.split(":")[0] : s;
    }

    function idOf(what) {
        const s = String(what || "");
        return s.indexOf(":") > 0 ? s.slice(s.indexOf(":") + 1) : "";
    }

    function dayWords(from) {
        const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(from || "");
        // In the app's own words (English), as the page: "11 December"
        const months = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"];
        return m ? Number(m[3]) + " " + months[Number(m[2]) - 1] : "";
    }

    // ---------------------------------------------------- opening and closing

    /** Opens the shop: {mode, friend, who, only, what (an item to open at once), ref (a linked purchase)}. */
    function start(a) {
        mode = a.mode === "me" ? "me" : "friend";
        friend = a.friend || null;
        who = a.who || null;
        only = a.only || "";
        search.text = "";
        page = null;
        reset();
        heroAt = 0;
        if (Chiaki.scenes && Chiaki.scenes.refreshStore)
            Chiaki.scenes.refreshStore();
        if (Chiaki.skins && Chiaki.skins.refresh)
            Chiaki.skins.refresh();
        // The emote packs and entrances too: a look that came out while the app ran shows its pieces at once
        if (Chiaki.emotes && Chiaki.emotes.refresh)
            Chiaki.emotes.refresh();
        if (Chiaki.entrances && Chiaki.entrances.refresh)
            Chiaki.entrances.refresh();
        if (Chiaki.settings && Chiaki.settings.kofiLinked)
            Chiaki.settings.refreshPurchases();
        const d = forFriend && friend ? drafts[friend.fp] : null;
        if (a.ref) {
            for (let i = 0; i < purchases.length; ++i) {
                if (purchases[i].ref === a.ref)
                    takePurchase(purchases[i]);
            }
        } else if (a.what && a.what !== "memberships") {
            openItem(a.what, false);
        } else if (d && (d.what || d.code)) {
            design = d.design || "winter";
            noteField.text = d.note || "";
            codeField.text = d.code || "";
            if (d.what)
                openItem(d.what, true);
            else
                openCode();
        }
        shopBody.contentY = 0;
        forceActiveFocus();
        // Opened at the memberships (Settings › Supporter): there once it is laid out
        if (a.what === "memberships")
            Qt.callLater(() => Qt.callLater(() => shop.scrollToPart(membersBox)));
    }

    function reset() {
        item = null;
        code = "";
        peek = null;
        peeking = false;
        design = "winter";
        purchaseRef = "";
        giving = false;
        note = "";
        done = false;
        codeField.text = "";
        noteField.text = "";
    }

    function close() {
        keep();
        if (Chiaki.scenes && Chiaki.scenes.stopListening)
            Chiaki.scenes.stopListening();
        stopHearing();
        closed();
    }

    /** A preview's sound stopped (the shop or its page closed, another item opened); a look's music or sounds too. */
    function stopHearing() {
        if (Chiaki.alerts && Chiaki.alerts.stopHearing)
            Chiaki.alerts.stopHearing();
        if (Chiaki.scenes && Chiaki.scenes.stopListening && Chiaki.scenes.listening)
            Chiaki.scenes.stopListening();
    }
    /** A look's music or its alerts' sounds (LiveScenes.listen), one sound at a time with the previews. */
    function listen(look, show) {
        if (Chiaki.alerts && Chiaki.alerts.stopHearing)
            Chiaki.alerts.stopHearing();
        Chiaki.scenes.listen(look, show);
    }
    /** Whether a preview may sound: the emote sounds on (Your style). */
    readonly property bool soundsOn: !!Chiaki.alerts && !!Chiaki.alerts.hearEmote && Chiaki.settings.coplayEmoteSounds

    function keep() {
        if (!forFriend || !friend)
            return;
        const all = Object.assign({}, drafts);
        all[friend.fp] = { what: item ? item.what : "", code: codeField.text, design: design, note: noteField.text };
        drafts = all;
    }

    function openItem(what, keepCode) {
        let it = null;
        for (let i = 0; i < items.length; ++i) {
            if (items[i].what === what)
                it = items[i];
        }
        if (!it)
            return;
        const kind = kindOf(what);
        const look = kind === "set" || kind === "look" || kind === "lookskin" ? idOf(what) : it.option ? it.look : "";
        if (!keepCode)
            reset();
        stopHearing();
        page = pageOf(look, what);
        item = it;
        purchaseRef = "";
        if (code)
            check();
        keep();
        pageFlick.contentY = 0;
    }

    function openCode() {
        page = { code: true };
        item = null;
        codeField.forceActiveFocus();
    }

    function closePage() {
        keep();
        stopHearing();
        page = null;
    }

    function choose(op) {
        if (purchaseRef)
            return;
        stopHearing();
        item = op;
        peek = null;
        if (code)
            check();
        keep();
    }

    // ---------------------------------------------------- the code: what it holds, then give or redeem it

    /** Asks what the code holds for the item chosen now; an answer for another code or item is not taken. */
    function check() {
        peek = null;
        peeking = !!code;
        if (code && fr)
            fr.peekGift(code, item ? item.what : "");
    }

    function codeTyped(text) {
        const found = fr ? fr.giftCode(text).code : "";
        if (found !== code) {
            code = found;
            done = false;
            note = "";
            check();
        }
        keep();
    }

    function send() {
        if (!canSend)
            return;
        // A linked purchase: the server makes its gift's code now (the one from the e-mail stops working)
        if (purchaseRef) {
            giving = true;
            note = "";
            Chiaki.settings.givePurchase(purchaseRef, false);
            return;
        }
        wrapAndSend(code);
    }

    function wrapAndSend(giftCode) {
        const ok = fr.sendGift(friend.fp, { code: giftCode, what: item.what, name: item.name, design: design, note: noteField.text.trim() });
        if (!ok)
            return;
        if (Chiaki.settings && Chiaki.settings.noteGiven)
            Chiaki.settings.noteGiven(giftCode, friend.name || "");
        const all = Object.assign({}, drafts);
        delete all[friend.fp];
        drafts = all;
        sent(friend.fp);
    }

    function redeem() {
        if (!canRedeem)
            return;
        note = "";
        Chiaki.settings.redeemCode(code, "shop");
    }

    /** A linked purchase nobody uses yet: given to the friend without a code, or used here. */
    function takePurchase(p) {
        if (forFriend) {
            reset();
            const kind = kindOf(p.what);
            const look = kind === "set" || kind === "look" || kind === "lookskin" ? idOf(p.what) : p.item.option ? p.item.look : "";
            page = pageOf(look, p.what);
            item = p.item;
            purchaseRef = p.ref;
            return;
        }
        Chiaki.settings.usePurchase(p.ref);
    }

    Connections {
        target: Chiaki.settings || null
        ignoreUnknownSignals: true
        function onPurchaseGiven(ref, code, error, reason) {
            if (ref !== shop.purchaseRef || !shop.giving)
                return;
            shop.giving = false;
            if (code) {
                shop.wrapAndSend(code);
                return;
            }
            shop.note = reason === "used" ? qsTr("This purchase is in use already, so it can't be given.")
                      : reason === "given" ? qsTr("This purchase was given before.")
                      : qsTr("It could not be given: %1").arg(error);
        }
        function onCodeChanged() {
            if (!Chiaki.settings || Chiaki.settings.codeWhere !== "shop" || Chiaki.settings.codeBusy || shop.forFriend || !shop.page)
                return;
            shop.note = Chiaki.settings.codeNote || "";
            shop.done = !Chiaki.settings.codeFailed;
        }
    }

    Connections {
        target: shop.fr
        ignoreUnknownSignals: true
        function onGiftPeeked(code, answer) {
            if (code !== shop.code || (answer.what || "") !== (shop.item ? shop.item.what : ""))
                return;
            shop.peeking = false;
            shop.peek = answer;
            // A code bought without picking here first: it says what it is, and its page opens
            if (!shop.item && shop.holdsItem)
                shop.openItem(shop.holdsItem.what, true);
        }
    }

    Timer {
        // The newest looks, one after another, each long enough for its whole set to play (not while one looks at
        // them or listens to one, nor with less motion asked for)
        interval: 14000
        repeat: true
        running: shop.visible && !shop.page && shop.heroes.length > 1 && !heroArea.containsMouse && !(Chiaki.scenes && Chiaki.scenes.listening)
        onTriggered: shop.heroAt = (shop.heroAt + 1) % shop.heroes.length
    }

    // The entrances' cards at rest found ahead, a little at a time while the shop is open (Pieces.warmEntrances)
    Timer {
        id: warmTimer
        interval: 40
        repeat: true
        running: shop.visible && Chiaki.entrances !== null && Chiaki.entrances !== undefined
        onTriggered: {
            Pieces.entrances(Chiaki.entrances);
            if (!Pieces.warmEntrances(1))
                warmTimer.stop();
        }
    }
    Connections {
        target: Chiaki.entrances || null
        ignoreUnknownSignals: true
        // a new entrance came: find it ahead too
        function onChanged() {
            if (shop.visible)
                warmTimer.restart();
        }
    }

    Keys.onEscapePressed: shop.page ? shop.closePage() : shop.close()
    // gone however it went (its popup closed): no sound left behind
    onVisibleChanged: if (!visible) stopHearing()

    // ================================================================ drawing

    // A click on the shop stays in it (beside it, the popup closes it)
    MouseArea {
        anchors.fill: parent
    }

    Rectangle {
        id: box
        anchors.fill: parent
        radius: shop.narrow ? 0 : 22
        border.width: shop.narrow ? 0 : 1
        border.color: C.Theme.lineStrong
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#14112c" }
            GradientStop { position: 0.4; color: "#0d0b20" }
        }
    }

    Item {
        id: inner
        anchors.fill: parent
        layer.enabled: !shop.narrow
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: boxMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ---- the head: whose shop, a search, close
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: shop.narrow ? 16 : 22
                Layout.rightMargin: shop.narrow ? 16 : 22
                Layout.topMargin: shop.narrow ? 14 : 18
                Layout.bottomMargin: 12
                spacing: 14

                Rectangle {
                    implicitWidth: 34
                    implicitHeight: 34
                    radius: 11
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: C.Theme.brandFrom }
                        GradientStop { position: 1.0; color: C.Theme.brandTo }
                    }
                    C.Icon {
                        anchors.centerIn: parent
                        iconName: "gift"
                        size: 18
                        color: "white"
                    }
                }
                Label {
                    text: shop.forFriend ? qsTr("Gift shop") : qsTr("Shop")
                    font.pixelSize: shop.narrow ? 18 : 20
                    font.weight: Font.Black
                    color: C.Theme.text
                }
                // For whom
                Rectangle {
                    implicitWidth: forRow.implicitWidth + 20
                    implicitHeight: 40
                    radius: 20
                    color: Qt.rgba(1, 1, 1, 0.05)
                    border.color: C.Theme.line
                    Layout.maximumWidth: shop.narrow ? 180 : 320
                    RowLayout {
                        id: forRow
                        anchors.verticalCenter: parent.verticalCenter
                        x: shop.who && shop.who.picture ? 6 : 12
                        spacing: 8
                        C.Avatar {
                            visible: !!(shop.who && shop.who.picture)
                            Layout.preferredWidth: 30
                            Layout.preferredHeight: 30
                            source: shop.who ? shop.who.picture || "" : ""
                            name: shop.who ? shop.who.name || "" : ""
                        }
                        Label {
                            text: qsTr("for")
                            color: C.Theme.textSoft
                            font.pixelSize: 13
                        }
                        Label {
                            text: shop.forFriend ? shop.friendName : qsTr("you")
                            color: C.Theme.text
                            font.pixelSize: 14
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.maximumWidth: 180
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                C.Field {
                    id: search
                    visible: !shop.narrow
                    Layout.preferredWidth: 280
                    iconName: "search"
                    hint: qsTr("Search looks, skins, emotes…")
                    Accessible.name: qsTr("Search the shop")
                }
                C.IconButton {
                    iconName: "close"
                    tip: qsTr("Close the shop")
                    round: true
                    onClicked: shop.close()
                }
            }

            // ---- the shelves' buttons
            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                contentWidth: chipRow.implicitWidth + 44
                flickableDirection: Flickable.HorizontalFlick
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Row {
                    id: chipRow
                    x: shop.narrow ? 16 : 22
                    spacing: 8
                    Repeater {
                        model: [{ key: "", title: qsTr("All"), n: 0 }].concat(M.SHELVES.filter((s) => shop.counts[s.key]).map((s) => ({
                            key: s.key, title: shop.forFriend ? s.title : (s.tabMine || s.titleMine), n: shop.counts[s.key] })))
                        delegate: ShopChip {
                            required property var modelData
                            words: modelData.title
                            count: modelData.n
                            on: shop.only === modelData.key
                            onClicked: {
                                shop.only = modelData.key;
                                shopBody.contentY = 0;
                            }
                        }
                    }
                    ShopChip {
                        iconName: "enter"
                        words: shop.forFriend ? qsTr("I have a code") : qsTr("Redeem a code")
                        onClicked: shop.openCode()
                    }
                }
            }

            // ---- the shop itself
            Flickable {
                id: shopBody
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentHeight: bodyColumn.implicitHeight + 28
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                Column {
                    id: bodyColumn
                    x: shop.narrow ? 16 : 22
                    width: shopBody.width - 2 * x
                    spacing: 14

                    C.Field {
                        visible: shop.narrow
                        width: parent.width
                        iconName: "search"
                        hint: qsTr("Search looks, skins, emotes…")
                        onTextChanged: search.text = text
                    }

                    // The two ways to get things, first: single pieces once, or everything with a membership; a
                    // supporter's says everything is theirs and leads to the tiers, a gift shop's one piece or a year of everything
                    GridLayout {
                        id: waysBar
                        visible: shop.membersView.length > 0 && !shop.only
                        width: parent.width
                        columns: shop.narrow || shop.membersView === "member" ? 1 : 2
                        columnSpacing: 12
                        rowSpacing: 10

                        Repeater {
                            model: shop.membersView === "member"
                                ? [{ key: "member", icon: "heart", title: qsTr("You're a supporter ♥: everything is yours"),
                                     line: qsTr("Every look, skin, nameplate, emote pack and entrance, and each new one every Friday, while your membership runs."), go: qsTr("Memberships") }]
                                : shop.membersView === "gift"
                                ? [{ key: "single", icon: "gift", title: qsTr("Give one piece"),
                                     line: qsTr("A look, a skin, a nameplate, emotes or an entrance, %1's for good").arg(shop.friendName), go: qsTr("Below") },
                                   { key: "all", icon: "heart", title: shop.timedTiers.length ? qsTr("A membership · from %1").arg(shop.timedTiers[0].lengths[0].price)
                                                                                 : qsTr("A year of everything · %1").arg(shop.yearItem ? shop.yearItem.price : "40 €"),
                                     line: qsTr("Every look and piece there is for %1, new ones every Friday").arg(shop.friendName), go: qsTr("Below") }]
                                : [{ key: "single", icon: "gift", title: qsTr("Buy single pieces"),
                                     line: qsTr("Pay once, yours for good: from 2 € a piece, a look's whole set 9 €"), go: qsTr("Browse") },
                                   { key: "all", icon: "heart", title: qsTr("Unlock everything · from 4 € a month"),
                                     line: qsTr("Every look, skin, nameplate, emote pack and entrance while your membership runs, new ones every Friday"), go: qsTr("Memberships") }]
                            delegate: AbstractButton {
                                id: wayBtn
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: Math.max(66, wayRow.implicitHeight + 24)
                                hoverEnabled: true
                                Accessible.name: modelData.title
                                onClicked: shop.scrollToPart(modelData.key === "single" ? shelvesColumn : membersBox)
                                background: Rectangle {
                                    radius: 16
                                    border.width: 1
                                    border.color: wayBtn.modelData.key === "single" ? (wayBtn.hovered ? Qt.rgba(169 / 255, 176 / 255, 1, 0.55) : C.Theme.line)
                                                                                      : Qt.rgba(240 / 255, 70 / 255, 155 / 255, wayBtn.hovered ? 0.6 : 0.4)
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0; color: wayBtn.modelData.key === "single" ? Qt.rgba(1, 1, 1, 0.04) : Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.18) }
                                        GradientStop { position: 1; color: wayBtn.modelData.key === "single" ? Qt.rgba(1, 1, 1, 0.04) : Qt.rgba(140 / 255, 82 / 255, 1, 0.08) }
                                    }
                                }
                                contentItem: Item {}
                                RowLayout {
                                    id: wayRow
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 14
                                    spacing: 12
                                    Rectangle {
                                        Layout.preferredWidth: 40
                                        Layout.preferredHeight: 40
                                        radius: 12
                                        color: Qt.rgba(1, 1, 1, 0.06)
                                        // the brand's colours behind everything's heart
                                        Rectangle {
                                            anchors.fill: parent
                                            radius: parent.radius
                                            visible: wayBtn.modelData.key !== "single"
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0; color: C.Theme.brandFrom }
                                                GradientStop { position: 1; color: C.Theme.brandTo }
                                            }
                                        }
                                        C.Icon {
                                            anchors.centerIn: parent
                                            iconName: wayBtn.modelData.icon
                                            size: 20
                                            color: wayBtn.modelData.key === "single" ? "#c9c3ff" : "white"
                                        }
                                    }
                                    Column {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label {
                                            width: parent.width
                                            wrapMode: Text.Wrap
                                            color: C.Theme.text
                                            font.pixelSize: 15
                                            font.weight: Font.ExtraBold
                                            text: wayBtn.modelData.title
                                        }
                                        Label {
                                            width: parent.width
                                            wrapMode: Text.Wrap
                                            color: C.Theme.textSoft
                                            font.pixelSize: 13
                                            text: wayBtn.modelData.line
                                        }
                                    }
                                    Label {
                                        visible: !!wayBtn.modelData.go && !shop.narrow
                                        color: "#c9c3ff"
                                        font.pixelSize: 13
                                        font.weight: Font.Bold
                                        text: wayBtn.modelData.go + "  ›"
                                    }
                                }
                            }
                        }
                    }

                    // The newest looks, large
                    Item {
                        id: heroBox
                        visible: !!shop.hero && !shop.only && !search.text
                        width: parent.width
                        height: shop.narrow ? 220 + heroWords.implicitHeight + 22 : Math.max(372, heroWords.implicitHeight + 52)
                        readonly property var heroLook: {
                            if (!shop.hero)
                                return null;
                            for (let i = 0; i < shop.storeLooks.length; ++i) {
                                if (shop.storeLooks[i].id === shop.hero.look)
                                    return shop.storeLooks[i];
                            }
                            return null;
                        }
                        /** A look's picture for the banner: its background without any words where the server has it
                            (the scene's words would stand behind the banner's), else its Starting soon. */
                        function heroPicture(id) {
                            for (let i = 0; i < shop.storeLooks.length; ++i) {
                                if (shop.storeLooks[i].id === id)
                                    return (shop.storeLooks[i].showUrls || {}).ground || shop.storeLooks[i].previewUrl || "";
                            }
                            return "";
                        }
                        Rectangle {
                            id: heroGround
                            anchors.fill: parent
                            radius: 20
                            color: "#0b1622"
                            border.color: Qt.rgba(242 / 255, 196 / 255, 106 / 255, 0.25)
                            layer.enabled: true
                            layer.effect: MultiEffect {
                                maskEnabled: true
                                maskSource: heroMask
                                maskThresholdMin: 0.5
                                maskSpreadAtMin: 1.0
                            }
                            // The newest looks one after another, each fading in over the last once it is there (no
                            // flicker between them), the next one loaded ahead
                            C.CrossFadeImage {
                                anchors.fill: parent
                                sourceWidth: 1280
                                duration: 800
                                source: shop.hero ? heroBox.heroPicture(shop.hero.look) : ""
                                next: shop.heroes.length > 1 ? heroBox.heroPicture(shop.heroes[(shop.heroAt + 1) % shop.heroes.length].look) : ""
                            }
                            Rectangle {
                                anchors.fill: parent
                                gradient: Gradient {
                                    orientation: shop.narrow ? Gradient.Vertical : Gradient.Horizontal
                                    GradientStop { position: 0.0; color: shop.narrow ? Qt.rgba(8 / 255, 12 / 255, 24 / 255, 0.1) : Qt.rgba(8 / 255, 12 / 255, 24 / 255, 0.96) }
                                    GradientStop { position: 0.38; color: Qt.rgba(8 / 255, 12 / 255, 24 / 255, shop.narrow ? 0.5 : 0.82) }
                                    GradientStop { position: shop.narrow ? 0.62 : 0.7; color: Qt.rgba(8 / 255, 12 / 255, 24 / 255, shop.narrow ? 0.96 : 0.1) }
                                    GradientStop { position: 1.0; color: Qt.rgba(8 / 255, 12 / 255, 24 / 255, shop.narrow ? 0.96 : 0.05) }
                                }
                            }
                        }
                        Rectangle {
                            id: heroMask
                            anchors.fill: parent
                            radius: 20
                            visible: false
                            layer.enabled: true
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: 20
                            color: "transparent"
                            border.color: Qt.rgba(242 / 255, 196 / 255, 106 / 255, 0.25)
                        }
                        MouseArea {
                            id: heroArea
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.NoButton
                        }

                        // The look's whole set at once, as this week's look's window shows it: its skin, its emotes, your
                        // arrival and you with its nameplate, each named
                        LookShowcase {
                            x: 0
                            y: 0
                            width: parent.width
                            height: shop.narrow ? 220 : parent.height
                            look: heroBox.heroLook
                            narrow: shop.narrow
                            free: Math.min(0.42, (heroWords.x + heroWords.width + 20) / Math.max(1, parent.width))
                            // not while the shop is scrolled past it
                            running: shop.visible && heroBox.visible && !shop.page && heroBox.y + heroBox.height > shopBody.contentY
                            name: shop.personName
                            picture: shop.personPicture
                        }

                        ColumnLayout {
                            id: heroWords
                            x: shop.narrow ? 20 : 30
                            y: shop.narrow ? 220 : 26
                            width: shop.narrow ? parent.width - 40 : Math.min(460, parent.width - 60)
                            spacing: 9
                            RowLayout {
                                spacing: 8
                                Rectangle {
                                    implicitWidth: 7
                                    implicitHeight: 7
                                    radius: 4
                                    color: "#f2c46a"
                                }
                                Label {
                                    text: (shop.hero && M.isNew(shop.hero.from, shop.today) ? qsTr("New this week")
                                           : shop.hero && shop.hero.from ? qsTr("Out since %1").arg(shop.dayWords(shop.hero.from)) : qsTr("In the shop")).toUpperCase()
                                    color: "#f2c46a"
                                    font.pixelSize: 11
                                    font.weight: Font.Black
                                    font.letterSpacing: 1.6
                                }
                            }
                            Label {
                                text: shop.hero ? shop.hero.name : ""
                                color: "white"
                                font.pixelSize: shop.narrow ? 32 : 38
                                font.weight: Font.Black
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: 5
                                Repeater {
                                    model: {
                                        if (!shop.hero)
                                            return [];
                                        const has = shop.hero.options.map((i) => shop.kindOf(i.what));
                                        const all = [["look", qsTr("Look")], ["lookskin", qsTr("Skin")], ["plate", qsTr("Nameplate")], ["emotes", qsTr("8 emotes")], ["entrance", qsTr("Entrance")]];
                                        return all.filter((p) => has.indexOf(p[0]) >= 0).map((p) => p[1]);
                                    }
                                    delegate: Rectangle {
                                        required property string modelData
                                        implicitWidth: pieceRow.implicitWidth + 18
                                        implicitHeight: 24
                                        radius: 12
                                        color: Qt.rgba(1, 1, 1, 0.07)
                                        border.color: Qt.rgba(1, 1, 1, 0.1)
                                        Row {
                                            id: pieceRow
                                            anchors.centerIn: parent
                                            spacing: 6
                                            Rectangle {
                                                width: 6
                                                height: 6
                                                radius: 3
                                                color: "#6fc8d0"
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                            Label {
                                                text: modelData
                                                color: C.Theme.text
                                                font.pixelSize: 12
                                                font.bold: true
                                            }
                                        }
                                    }
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                Layout.topMargin: 8
                                spacing: 10
                                C.PillButton {
                                    readonly property var first: shop.hero ? shop.hero.options[0] : null
                                    readonly property string owned: first ? shop.mine(first.what) : ""
                                    width: shop.narrow ? heroWords.width : implicitWidth
                                    kind: owned ? "ghost" : "brand"
                                    iconName: owned ? "check" : shop.forFriend ? "gift" : "enter"
                                    text: !first ? "" : owned ? (shop.forFriend ? qsTr("%1 has it").arg(shop.friendName) : owned === "included" ? qsTr("Included for you") : qsTr("Yours already"))
                                          : (shop.forFriend ? qsTr("Give %1 · %2") : qsTr("Get %1 · %2")).arg(shop.kindOf(first.what) === "set" ? qsTr("the whole set") : qsTr("it")).arg(first.price)
                                    onClicked: if (first) shop.openItem(first.what, false)
                                }
                                C.PillButton {
                                    visible: !!shop.hero && shop.hero.options.length > 1
                                    width: shop.narrow ? heroWords.width : implicitWidth
                                    kind: "ghost"
                                    text: qsTr("Pick a piece")
                                    onClicked: shop.openItem(shop.hero.options[1].what, false)
                                }
                                // A piece of its music (the looks server's, on this computer only)
                                C.PillButton {
                                    readonly property bool on: !!shop.hero && Chiaki.scenes && Chiaki.scenes.listening === shop.hero.look
                                                               && Chiaki.scenes.listeningShow !== "sounds"
                                    visible: !!heroBox.heroLook && !!(heroBox.heroLook.showUrls || {}).music
                                    width: shop.narrow ? heroWords.width : implicitWidth
                                    kind: "ghost"
                                    iconName: on ? "pause" : "music"
                                    text: on ? (Chiaki.scenes.listeningBusy ? qsTr("Coming…") : qsTr("Stop the music")) : qsTr("Listen")
                                    onClicked: shop.listen(shop.hero.look, "music")
                                }
                            }
                        }

                        Row {
                            visible: shop.heroes.length > 1
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 4
                            Repeater {
                                model: shop.heroes.length
                                delegate: AbstractButton {
                                    required property int index
                                    width: 22
                                    height: 22
                                    Accessible.name: shop.heroes[index] ? shop.heroes[index].name : ""
                                    onClicked: shop.heroAt = index
                                    background: null
                                    contentItem: Item {
                                        Rectangle {
                                            anchors.centerIn: parent
                                            height: 7
                                            width: index === shop.heroAt % shop.heroes.length ? 20 : 7
                                            radius: 4
                                            color: index === shop.heroAt % shop.heroes.length ? "#f2c46a" : Qt.rgba(1, 1, 1, 0.3)
                                            Behavior on width { NumberAnimation { duration: 200 } }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // The next look, still to come: its day and hint, nothing that names it
                    Rectangle {
                        visible: !!shop.nextLook.day && !shop.only && !search.text
                        width: parent.width
                        height: 52
                        radius: 14
                        color: Qt.rgba(1, 1, 1, 0.03)
                        border.color: C.Theme.line
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 12
                            C.Icon {
                                iconName: "calendar"
                                size: 18
                                color: "#f2c46a"
                            }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                color: C.Theme.textSoft
                                font.pixelSize: 13
                                text: qsTr("Next look %1 (%2)").arg(shop.nextLook.when || "").arg(shop.nextLook.day || "")
                                      + (shop.nextLook.hint ? " · " + shop.nextLook.hint : "")
                            }
                            Label {
                                color: C.Theme.textDim
                                font.pixelSize: 12
                                text: shop.forFriend ? qsTr("Give it from %1").arg(shop.nextLook.weekday || "") : (Chiaki.owned && Chiaki.owned.all ? qsTr("Yours on %1").arg(shop.nextLook.weekday || "") : "")
                            }
                        }
                    }

                    // Everything, every week: the three tiers on Ko-fi (one page lists them, each with its Join) and the
                    // year as the shop's item; for a friend the year alone (Ko-fi gives no tier to somebody else)
                    Column {
                        id: membersBox
                        visible: shop.membersView.length > 0
                        width: parent.width
                        spacing: 10
                        Column {
                            width: parent.width
                            spacing: 4
                            Label {
                                color: C.Theme.text
                                font.pixelSize: 17
                                font.weight: Font.ExtraBold
                                text: shop.membersView === "gift" ? (shop.timedTiers.length ? qsTr("A membership") : qsTr("Everything, for a year")) : shop.membersView === "member" ? qsTr("Memberships") : qsTr("Everything, every week")
                            }
                            Label {
                                width: parent.width
                                wrapMode: Text.Wrap
                                color: C.Theme.textSoft
                                font.pixelSize: 13
                                text: shop.membersView === "gift" ? (shop.timedTiers.length ? qsTr("For a month, a quarter, half a year or a year, paid once: it ends by itself, and its time begins when %1 redeems it.").arg(shop.friendName)
                                                                                              : qsTr("Every look and piece there is, and each new one every Friday, for %1.").arg(shop.friendName))
                                    : shop.membersView === "member" ? qsTr("Yours is running, so everything is yours already. To change it, choose another tier on Ko-fi.")
                                                                  : qsTr("While your membership runs, every look and piece there is is yours, each new one every Friday; when it ends, what you bought on its own stays. Or a year at once.")
                            }
                        }
                        GridLayout {
                            readonly property bool one: shop.membersView === "gift" && !shop.timedTiers.length
                            width: one ? Math.min(parent.width, 420) : parent.width
                            columns: one ? 1 : shop.narrow ? 1 : parent.width < 980 ? 2 : 4
                            columnSpacing: 12
                            rowSpacing: 12
                            Repeater {
                                model: (shop.membersView === "gift" ? shop.timedTiers.map((t) => ({ key: t.key, name: t.name, mark: t.mark, price: t.lengths[0].price,
                                    per: qsTr("for %1, or longer").arg(shop.monthsWords(t.lengths[0].what)), line: M.timedLine(t.line, true),
                                    points: [], what: t.lengths[0].what })) : M.MEMBERSHIPS).concat([{ key: "year",
                                    name: shop.forFriend ? qsTr("A year of everything for %1").arg(shop.friendName) : qsTr("A year of everything"),
                                    mark: "", price: shop.yearItem ? shop.yearItem.price : "40 €", per: qsTr("once, for a year"),
                                    line: qsTr("Every look, skin, nameplate, emote pack and entrance for a year, new ones too: one payment, no renewal"), points: [] }])
                                delegate: AbstractButton {
                                    id: tierBtn
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.preferredWidth: 1
                                    implicitHeight: tierColumn.implicitHeight + 30
                                    hoverEnabled: true
                                    Accessible.name: qsTr("%1, %2 %3").arg(modelData.name).arg(modelData.price).arg(modelData.per)
                                    onClicked: modelData.what ? shop.openItem(modelData.what) : modelData.key === "year" ? shop.openItem("year") : Qt.openUrlExternally(M.KOFI_TIERS)
                                    // lifted a little while pointed at; Supporter's border in the brand's colours, going round
                                    transform: Translate { y: tierBtn.hovered ? -3 : 0; Behavior on y { NumberAnimation { duration: 180 } } }
                                    background: Item {
                                        Rectangle {
                                            visible: tierBtn.modelData.key === "supporter"
                                            anchors.fill: parent
                                            radius: 18
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0; color: shop.brandAt(shop.borderPhase) }
                                                GradientStop { position: 0.5; color: shop.brandAt(shop.borderPhase + 1 / 3) }
                                                GradientStop { position: 1; color: shop.brandAt(shop.borderPhase + 2 / 3) }
                                            }
                                        }
                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.margins: tierBtn.modelData.key === "supporter" ? 1.5 : 0
                                            radius: 18
                                            border.width: tierBtn.modelData.key === "supporter" ? 0 : 1
                                            border.color: tierBtn.hovered ? Qt.rgba(169 / 255, 176 / 255, 1, 0.55) : C.Theme.line
                                            gradient: Gradient {
                                                GradientStop { position: 0; color: tierBtn.modelData.key === "supporter" ? "#2a1c55" : "#1d1a33" }
                                                GradientStop { position: 1; color: tierBtn.modelData.key === "supporter" ? "#191433" : "#15132a" }
                                            }
                                        }
                                    }
                                    contentItem: Item {}
                                    Rectangle {
                                        visible: tierBtn.modelData.key === "supporter" && shop.membersView === "offer"
                                        z: 2
                                        x: tierBtn.width - width - 10
                                        y: 10
                                        width: badgeText.implicitWidth + 18
                                        height: 20
                                        radius: 10
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0; color: C.Theme.brandFrom }
                                            GradientStop { position: 1; color: C.Theme.brandTo }
                                        }
                                        Label {
                                            id: badgeText
                                            anchors.centerIn: parent
                                            color: "white"
                                            font.pixelSize: 11
                                            font.weight: Font.ExtraBold
                                            text: qsTr("Recommended")
                                        }
                                    }
                                    Column {
                                        id: tierColumn
                                        x: 16
                                        y: 15
                                        width: tierBtn.width - 32
                                        spacing: 2
                                        MemberArt {
                                            width: parent.width
                                            key: tierBtn.modelData.key
                                            pictures: shop.memberPictures
                                            running: shop.membersSeen
                                        }
                                        Item { width: 1; height: 8 }
                                        Label {
                                            textFormat: Text.StyledText
                                            color: C.Theme.text
                                            font.pixelSize: 15
                                            font.weight: Font.ExtraBold
                                            text: tierBtn.modelData.name + (tierBtn.modelData.mark
                                                  ? " <font color='" + (tierBtn.modelData.key === "streamer" ? "#f2c46a" : "#f0469b") + "'>" + tierBtn.modelData.mark + "</font>" : "")
                                        }
                                        Label {
                                            topPadding: 6
                                            color: C.Theme.text
                                            font.pixelSize: 26
                                            font.weight: Font.Black
                                            text: tierBtn.modelData.price
                                        }
                                        Label {
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                            text: tierBtn.modelData.per === "a month" ? qsTr("a month") : tierBtn.modelData.per
                                        }
                                        Label {
                                            topPadding: 10
                                            width: parent.width
                                            wrapMode: Text.Wrap
                                            color: C.Theme.textSoft
                                            font.pixelSize: 13
                                            lineHeight: 1.15
                                            text: tierBtn.modelData.line
                                        }
                                        Repeater {
                                            model: tierBtn.modelData.points
                                            delegate: Label {
                                                required property string modelData
                                                topPadding: 4
                                                width: tierColumn.width
                                                wrapMode: Text.Wrap
                                                color: C.Theme.textSoft
                                                font.pixelSize: 12
                                                text: "•  " + modelData
                                            }
                                        }
                                        Row {
                                            topPadding: 12
                                            spacing: 6
                                            C.Icon {
                                                iconName: shop.forFriend ? "gift" : "enter"
                                                size: 15
                                                color: "#c9c3ff"
                                            }
                                            Label {
                                                color: "#c9c3ff"
                                                font.pixelSize: 13
                                                font.weight: Font.Bold
                                                text: tierBtn.modelData.key === "year" ? (shop.forFriend ? qsTr("Give it") : qsTr("See it"))
                                                    : tierBtn.modelData.what ? qsTr("Choose how long")
                                                    : shop.membersView === "member" ? qsTr("See it on Ko-fi") : qsTr("Join on Ko-fi")
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        // The same tiers for a time, paid once: nothing that renews by itself (a gift shop's cards are these already)
                        Flow {
                            width: parent.width
                            visible: shop.membersView !== "gift" && shop.timedTiers.length > 0
                            topPadding: 4
                            spacing: 8
                            Label {
                                height: 34
                                verticalAlignment: Text.AlignVCenter
                                color: C.Theme.textSoft
                                font.pixelSize: 13
                                text: qsTr("Rather pay once? For 1, 3, 6 or 12 months, without a renewal:")
                            }
                            Repeater {
                                model: shop.timedTiers
                                delegate: C.PillButton {
                                    required property var modelData
                                    kind: "ghost"
                                    iconName: "enter"
                                    text: qsTr("%1, from %2").arg(modelData.name).arg(modelData.lengths[0].price)
                                    onClicked: shop.openItem(modelData.lengths[0].what, false)
                                }
                            }
                        }
                    }

                    // Bought already, nobody uses it
                    Repeater {
                        model: shop.only ? [] : shop.purchases
                        delegate: Rectangle {
                            required property var modelData
                            width: bodyColumn.width
                            height: 66
                            radius: 16
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.12) }
                                GradientStop { position: 1.0; color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.03) }
                            }
                            border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.25)
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 14
                                GiftPicture {
                                    Layout.preferredWidth: 66
                                    Layout.preferredHeight: 44
                                    radius: 10
                                    what: modelData.what
                                    design: "neon"
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        text: modelData.item.name
                                        color: C.Theme.text
                                        font.bold: true
                                        font.pixelSize: 14
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: shop.forFriend ? qsTr("Bought on Ko-fi, not used yet: give it without a code") : qsTr("Bought on Ko-fi, not used yet")
                                        color: C.Theme.textSoft
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                C.PillButton {
                                    small: true
                                    kind: "ghost"
                                    iconName: shop.forFriend ? "gift" : "check"
                                    text: shop.forFriend ? qsTr("Give it") : qsTr("Use it here")
                                    onClicked: shop.takePurchase(modelData)
                                }
                            }
                        }
                    }

                    // Where "Buy single pieces" leads: the shelves, below
                    Item {
                        id: shelvesColumn
                        width: parent.width
                        height: 1
                    }

                    // Shelves (a shelf's cards in a row) or one shelf (all its cards)
                    Repeater {
                        model: shop.shelves
                        delegate: Column {
                            id: shelf
                            required property var modelData
                            readonly property bool wide: modelData.key === "sets" || modelData.key === "more"
                            /** Its row of cards on the screen (its cards move only then). */
                            readonly property bool rowSeen: shop.visible && !shop.page && shelf.y + row.y + row.height > shopBody.contentY
                                                            && shelf.y + row.y < shopBody.contentY + shopBody.height
                            readonly property real cardWidth: (wide ? 262 : 206) * (shop.narrow ? 0.8 : 1)
                            readonly property real cardHeight: (wide ? 150 : 128) * (shop.narrow ? 0.82 : 1) + 70
                            width: bodyColumn.width
                            spacing: 10
                            topPadding: 10

                            RowLayout {
                                width: parent.width
                                spacing: 10
                                Label {
                                    text: shop.forFriend ? shelf.modelData.title : (M.SHELVES.find((s) => s.key === shelf.modelData.key) || {}).titleMine || shelf.modelData.title
                                    color: C.Theme.text
                                    font.pixelSize: 17
                                    font.weight: Font.Black
                                }
                                Label {
                                    text: shelf.modelData.line
                                    color: C.Theme.textDim
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                C.TextLink {
                                    visible: !shop.only
                                    text: qsTr("See all %1").arg(shelf.modelData.cards.length) + " ›"
                                    onClicked: {
                                        shop.only = shelf.modelData.key;
                                        shopBody.contentY = 0;
                                    }
                                }
                            }
                            ListView {
                                id: row
                                visible: !shop.only
                                width: parent.width
                                height: (shelf.wide ? 150 : 128) * (shop.narrow ? 0.82 : 1) + 70
                                orientation: ListView.Horizontal
                                spacing: 14
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds
                                model: shop.only ? [] : shelf.modelData.cards
                                delegate: ShopCard {
                                    card: modelData
                                    wide: shelf.wide
                                    seen: shelf.rowSeen && x + width > row.contentX && x < row.contentX + row.width
                                }
                                C.IconButton {
                                    visible: !shop.narrow && row.contentWidth > row.width && !row.atXEnd
                                    anchors.right: parent.right
                                    anchors.rightMargin: 6
                                    anchors.verticalCenter: parent.verticalCenter
                                    round: true
                                    iconName: "chevron-right"
                                    tip: qsTr("More")
                                    onClicked: row.contentX = Math.min(row.contentX + row.width * 0.8, row.contentWidth - row.width)
                                }
                            }
                            // One shelf, all of it: made as it comes on the screen, top to bottom
                            C.LazyGrid {
                                id: shelfGrid
                                visible: !!shop.only
                                width: parent.width
                                flick: shopBody
                                spacing: 14
                                cardWidth: shelf.cardWidth
                                cardHeight: shelf.cardHeight
                                model: shop.only ? shelf.modelData.cards : []
                                delegate: ShopCard {
                                    id: gridCard
                                    required property var modelData
                                    card: modelData
                                    wide: shelf.wide
                                    seen: !shop.page && shelfGrid.seen(gridCard)
                                }
                            }
                        }
                    }

                    Label {
                        visible: shop.shelves.length === 0
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        topPadding: 40
                        color: C.Theme.textDim
                        text: shop.items.length > 2 ? qsTr("Nothing by that name") : qsTr("Opening the shop…")
                    }
                }
            }
        }

        // ---- a look's or an item's page, over the right side
        Rectangle {
            anchors.fill: parent
            visible: !!shop.page
            color: Qt.rgba(5 / 255, 4 / 255, 16 / 255, 0.55)
            MouseArea {
                anchors.fill: parent
                onClicked: shop.closePage()
            }
        }
        Rectangle {
            id: pageBox
            visible: !!shop.page
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: shop.narrow ? parent.width : Math.min(430, parent.width)
            color: "#120f27"
            border.color: C.Theme.lineStrong
            border.width: shop.narrow ? 0 : 1

            MouseArea {
                anchors.fill: parent
            }

            Flickable {
                id: pageFlick
                anchors.fill: parent
                contentHeight: pageColumn.implicitHeight + 24
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: pageColumn
                    width: pageFlick.width
                    spacing: 10

                    GiftPicture {
                        id: pagePicture
                        Layout.fillWidth: true
                        Layout.preferredHeight: 190
                        radius: 0
                        what: shop.item ? shop.item.what : ""
                        design: shop.forFriend ? shop.design : "winter"
                        animate: shop.visible && !!shop.page
                        name: shop.personName
                        picture: shop.personPicture
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 20
                        Layout.rightMargin: 20
                        Layout.bottomMargin: 20
                        spacing: 10

                        Label {
                            Layout.fillWidth: true
                            text: shop.page && shop.page.code ? (shop.forFriend ? qsTr("Give a code you bought") : qsTr("Redeem a code"))
                                  : shop.pageLook ? shop.pageLook.name : shop.pageTier ? shop.pageTier.name : shop.item ? shop.item.name : ""
                            color: C.Theme.text
                            font.pixelSize: 24
                            font.weight: Font.Black
                            wrapMode: Text.Wrap
                        }
                        Label {
                            Layout.fillWidth: true
                            Layout.topMargin: -6
                            wrapMode: Text.Wrap
                            color: C.Theme.textSoft
                            font.pixelSize: 13
                            text: shop.page && shop.page.code ? (shop.forFriend ? qsTr("Paste it: the shop sees what it holds, and it goes to %1 wrapped.").arg(shop.friendName)
                                                                                : qsTr("Paste the code from Ko-fi's e-mail: the shop sees what it holds."))
                                  : shop.pageTier ? (shop.forFriend ? qsTr("%1. Paid once, it ends by itself, and its time begins when %2 redeems it.").arg(M.timedLine(shop.pageTier.line, true)).arg(shop.friendName)
                                                                    : qsTr("%1. Paid once, it ends by itself.").arg(M.timedLine(shop.pageTier.line, false)))
                                  : shop.pageLook ? (M.isNew(shop.pageLook.from, shop.today) ? qsTr("This week's look, out since %1").arg(shop.dayWords(shop.pageLook.from))
                                                    : shop.pageLook.from ? qsTr("Out since %1").arg(shop.dayWords(shop.pageLook.from)) : qsTr("A look for the stream scenes"))
                                  : shop.item ? shop.item.price + " · " + shop.item.line : ""
                        }

                        // Each way to get a look
                        Repeater {
                            model: shop.options.length > 1 ? shop.options : []
                            delegate: AbstractButton {
                                id: option
                                required property var modelData
                                readonly property string kind: shop.kindOf(modelData.what)
                                readonly property bool on: !!shop.item && shop.item.what === modelData.what
                                readonly property string owned: shop.mine(modelData.what)
                                readonly property var words: M.OPTION_WORDS[kind] || (shop.pageTier
                                    ? { name: shop.monthsWords(modelData.what), line: modelData.what === "year" ? qsTr("The best price") : "" } : { name: modelData.name, line: modelData.line })
                                Layout.fillWidth: true
                                implicitHeight: 52
                                enabled: !shop.purchaseRef || on
                                opacity: enabled ? 1 : 0.45
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: words.name + ", " + (owned ? shop.mineWords(owned) : modelData.price)
                                Accessible.checked: on
                                onClicked: shop.choose(modelData)
                                background: Rectangle {
                                    radius: 13
                                    color: option.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.12) : option.hovered ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(1, 1, 1, 0.04)
                                    border.width: option.on ? 2 : 1
                                    border.color: option.on ? C.Theme.brandFrom : option.visualFocus ? C.Theme.focus : C.Theme.line
                                }
                                contentItem: RowLayout {
                                    spacing: 12
                                    Rectangle {
                                        Layout.leftMargin: 13
                                        implicitWidth: 18
                                        implicitHeight: 18
                                        radius: 9
                                        color: "transparent"
                                        border.width: 2
                                        border.color: option.on ? C.Theme.brandTo : C.Theme.textDim
                                        Rectangle {
                                            anchors.centerIn: parent
                                            visible: option.on
                                            width: 8
                                            height: 8
                                            radius: 4
                                            color: C.Theme.brandTo
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Label {
                                            text: option.words.name
                                            color: C.Theme.text
                                            font.pixelSize: 14
                                            font.bold: true
                                        }
                                        Label {
                                            visible: text.length > 0
                                            text: shop.forFriend ? option.words.line : option.words.line.replace("they arrive", "you arrive")
                                            color: C.Theme.textDim
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                    Label {
                                        Layout.rightMargin: 13
                                        text: option.owned ? shop.mineWords(option.owned) : option.modelData.price
                                        color: option.owned ? "#8df0c4" : C.Theme.text
                                        font.pixelSize: option.owned ? 13 : 15
                                        font.weight: Font.Black
                                    }
                                }
                            }
                        }

                        // One's own (or the friend's) already: nothing to buy
                        Rectangle {
                            visible: !!shop.itemMine
                            Layout.fillWidth: true
                            implicitHeight: mineRow.implicitHeight + 20
                            radius: 12
                            color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.1)
                            border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.3)
                            RowLayout {
                                id: mineRow
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8
                                C.Icon {
                                    iconName: "check"
                                    size: 16
                                    color: "#b8f5dc"
                                }
                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    color: "#b8f5dc"
                                    font.pixelSize: 14
                                    font.bold: true
                                    text: !shop.forFriend ? (shop.itemMine === "included" ? qsTr("Included for you as a supporter.") : qsTr("This is yours already."))
                                          : shop.itemMine === "included" ? qsTr("%1 has everything as a supporter.").arg(shop.friendName)
                                          : qsTr("%1 has this already. Pick something else for them.").arg(shop.friendName)
                                }
                            }
                        }

                        // What it is, more of it: a look's scenes, its alerts and a piece of its music; a pack's eight emotes
                        ColumnLayout {
                            id: preview
                            readonly property var look: shop.pageLook
                            readonly property var more: look ? look.showUrls || {} : {}
                            readonly property var scenes: {
                                if (!look || !look.previewUrl)
                                    return [];
                                const names = [["lobby", qsTr("Lobby")], ["brb", qsTr("Be right back")], ["play", qsTr("Play with us")],
                                               ["difficulties", qsTr("Technical difficulties")], ["ending", qsTr("Thanks for watching")]];
                                return [{ url: look.previewUrl, name: qsTr("Starting soon") }].concat(names.filter((n) => !!preview.more[n[0]]).map((n) => ({ url: preview.more[n[0]], name: n[1] })));
                            }
                            readonly property var pack: {
                                if (!shop.item || shop.kindOf(shop.item.what) !== "emotes")
                                    return null;
                                const id = shop.idOf(shop.item.what);
                                const packs = Pieces.packs(Chiaki.emotes);
                                return packs.find((p) => p.id === id) || null;
                            }
                            /** An entrance's id, on its page (Hear it: it arrives again, with its sound). */
                            readonly property string entrance: shop.item && shop.kindOf(shop.item.what) === "entrance" ? shop.idOf(shop.item.what) : ""
                            visible: !shop.page || !shop.page.code ? (scenes.length > 1 || !!pack || entrance.length > 0) : false
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            spacing: 8

                            Label {
                                text: qsTr("What you get").toUpperCase()
                                color: C.Theme.textDim
                                font.pixelSize: 11
                                font.weight: Font.Black
                                font.letterSpacing: 1.4
                            }

                            // The look's scenes, two by two, each named
                            GridLayout {
                                visible: preview.scenes.length > 1
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 8
                                rowSpacing: 8
                                Repeater {
                                    model: preview.scenes.length > 1 ? preview.scenes : []
                                    delegate: Item {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: width * 9 / 16 + 20
                                        Rectangle {
                                            id: sceneFrame
                                            width: parent.width
                                            height: width * 9 / 16
                                            radius: 8
                                            color: "#0b0916"
                                            border.color: C.Theme.line
                                            clip: true
                                            Image {
                                                anchors.fill: parent
                                                anchors.margins: 1
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: true
                                                sourceSize.width: 400
                                                source: modelData.url
                                            }
                                        }
                                        Label {
                                            anchors.top: sceneFrame.bottom
                                            anchors.topMargin: 3
                                            text: modelData.name
                                            color: C.Theme.textSoft
                                            font.pixelSize: 11
                                            font.bold: true
                                            elide: Text.ElideRight
                                            width: parent.width
                                        }
                                    }
                                }
                            }

                            // Its alerts, as they come over the stream
                            Image {
                                visible: !!preview.more.alerts && status === Image.Ready
                                Layout.fillWidth: true
                                Layout.preferredHeight: width * 9 / 16
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                sourceSize.width: 800
                                source: preview.more.alerts || ""
                            }

                            // A piece of its music, and its alerts' sounds one after another (where the looks server has them)
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                C.PillButton {
                                    readonly property bool on: !!preview.look && Chiaki.scenes && Chiaki.scenes.listening === preview.look.id
                                                               && Chiaki.scenes.listeningShow !== "sounds"
                                    visible: !!preview.more.music
                                    kind: "ghost"
                                    small: true
                                    iconName: on ? "pause" : "music"
                                    text: on ? (Chiaki.scenes.listeningBusy ? qsTr("Coming…") : qsTr("Stop the music")) : qsTr("Listen to its music")
                                    onClicked: shop.listen(preview.look.id, "music")
                                }
                                C.PillButton {
                                    readonly property bool on: !!preview.look && Chiaki.scenes && Chiaki.scenes.listening === preview.look.id
                                                               && Chiaki.scenes.listeningShow === "sounds"
                                    visible: !!preview.more.sounds
                                    kind: "ghost"
                                    small: true
                                    iconName: on ? "pause" : "speaker"
                                    text: on ? (Chiaki.scenes.listeningBusy ? qsTr("Coming…") : qsTr("Stop")) : qsTr("Hear its alerts")
                                    onClicked: shop.listen(preview.look.id, "sounds")
                                }
                            }

                            // A pack's eight, one after another playing, each with its key; with their sounds once when asked
                            // (Hear it), one with its sound when tapped
                            Item {
                                id: packStage
                                visible: !!preview.pack
                                Layout.fillWidth: true
                                Layout.preferredHeight: 104
                                property real t: 0
                                /** Hear it: the eight with their sounds, once through. */
                                property bool hearing: false
                                property int heard: 0
                                property int alive: -1
                                readonly property int count: preview.pack ? preview.pack.emotes.length : 0
                                function hearAll() {
                                    shop.stopHearing();
                                    packStage.t = 0;
                                    packStage.alive = -1;
                                    packStage.heard = 0;
                                    packStage.hearing = true;
                                }
                                function stop() {
                                    packStage.hearing = false;
                                    shop.stopHearing();
                                }
                                /** One emote now, with its sound. */
                                function hearOne(index) {
                                    packStage.hearing = false;
                                    if (Chiaki.scenes && Chiaki.scenes.listening)
                                        Chiaki.scenes.stopListening();
                                    packStage.t = index * 1.3 + 0.001;
                                    packStage.alive = index;
                                    if (shop.soundsOn && preview.pack)
                                        Chiaki.alerts.hearEmote(preview.pack.id, preview.pack.emotes[index].id, false);
                                }
                                onVisibleChanged: if (!visible) hearing = false
                                Connections {
                                    target: preview
                                    function onPackChanged() {
                                        packStage.hearing = false;
                                    }
                                }
                                FrameAnimation {
                                    running: packStage.visible && shop.visible
                                    onTriggered: {
                                        packStage.t += frameTime;
                                        const now = packStage.count ? Math.floor(packStage.t / 1.3) % packStage.count : -1;
                                        if (now === packStage.alive)
                                            return;
                                        packStage.alive = now;
                                        if (!packStage.hearing)
                                            return;
                                        // once through: each as it comes, then quiet again
                                        if (packStage.heard >= packStage.count || !shop.soundsOn) {
                                            packStage.hearing = false;
                                            return;
                                        }
                                        packStage.heard++;
                                        Chiaki.alerts.hearEmote(preview.pack.id, preview.pack.emotes[now].id, false);
                                    }
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    radius: 12
                                    gradient: Gradient {
                                        GradientStop { position: 0; color: "#1d1638" }
                                        GradientStop { position: 1; color: "#0b0916" }
                                    }
                                }
                                Grid {
                                    anchors.centerIn: parent
                                    columns: 8
                                    spacing: 2
                                    Repeater {
                                        model: preview.pack ? preview.pack.emotes : []
                                        delegate: Item {
                                            required property var modelData
                                            required property int index
                                            width: Math.floor((packStage.width - 30) / 8)
                                            height: width + 16
                                            C.EmoteView {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                size: parent.width * 0.9
                                                pack: preview.pack ? preview.pack.id : ""
                                                emote: modelData.id
                                                seed: index
                                                elapsed: Math.floor(packStage.t / 1.3) % 8 === index ? packStage.t % 1.3 : -1
                                            }
                                            Label {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                anchors.bottom: parent.bottom
                                                text: String(index + 1)
                                                color: C.Theme.textDim
                                                font.pixelSize: 10
                                                font.bold: true
                                            }
                                            // a tap: this one, with its sound
                                            TapHandler {
                                                onTapped: packStage.hearOne(index)
                                            }
                                            HoverHandler {
                                                cursorShape: Qt.PointingHandCursor
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Hear it: a pack's eight with their sounds, or an entrance arriving with its sound; never by itself
                        RowLayout {
                            visible: preview.visible && (!!preview.pack || preview.entrance.length > 0)
                            Layout.fillWidth: true
                            spacing: 10
                            C.PillButton {
                                readonly property bool on: preview.pack ? packStage.hearing : !!Chiaki.alerts && Chiaki.alerts.hearing
                                kind: "ghost"
                                small: true
                                enabled: shop.soundsOn
                                iconName: on ? "pause" : "speaker"
                                text: on ? qsTr("Stop") : qsTr("Hear it")
                                Accessible.name: preview.pack ? (on ? qsTr("Stop the emotes' sounds") : qsTr("Hear the emotes with their sounds"))
                                                             : (on ? qsTr("Stop the entrance's sound") : qsTr("Hear the entrance with its sound"))
                                onClicked: {
                                    if (preview.pack) {
                                        if (packStage.hearing)
                                            packStage.stop();
                                        else
                                            packStage.hearAll();
                                    } else if (on) {
                                        shop.stopHearing();
                                    } else {
                                        shop.stopHearing();
                                        pagePicture.replay();
                                        Chiaki.alerts.hearEntrance(preview.entrance, false);
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: C.Theme.textDim
                                font.pixelSize: 12
                                text: shop.soundsOn ? (preview.pack ? qsTr("Or tap an emote.") : "") : qsTr("Emote sounds are off: Settings › Your style.")
                            }
                        }

                        // Some pieces of the look owned already: the whole set would bring them twice
                        Label {
                            readonly property var had: shop.options.filter((op) => ["look", "plate", "emotes", "entrance"].indexOf(shop.kindOf(op.what)) >= 0 && shop.mine(op.what))
                            readonly property var rest: shop.options.filter((op) => ["look", "plate", "emotes", "entrance"].indexOf(shop.kindOf(op.what)) >= 0 && !shop.mine(op.what))
                            readonly property bool hasSkin: !!shop.item && !!shop.item.skin && !!shop.owner && shop.owner.owns("skin:" + shop.item.skin)
                            readonly property bool partly: !shop.itemMine && !!shop.item && ["set", "lookskin"].indexOf(shop.kindOf(shop.item.what)) >= 0 && (had.length > 0 || hasSkin)
                            visible: partly
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            padding: 10
                            color: "#ffe3a3"
                            font.pixelSize: 13
                            background: Rectangle {
                                radius: 12
                                color: Qt.rgba(242 / 255, 196 / 255, 106 / 255, 0.1)
                                border.color: Qt.rgba(242 / 255, 196 / 255, 106 / 255, 0.3)
                            }
                            text: {
                                if (!partly)
                                    return "";
                                const names = { look: qsTr("the look"), plate: qsTr("the nameplate"), emotes: qsTr("the emotes"), entrance: qsTr("the entrance") };
                                const have = had.map((op) => names[shop.kindOf(op.what)]).concat(hasSkin ? [qsTr("the controller skin")] : []);
                                const list = have.length > 1 ? have.slice(0, -1).join(", ") + " " + qsTr("and") + " " + have[have.length - 1] : have[0] || "";
                                const left = rest.map((op) => M.OPTION_WORDS[shop.kindOf(op.what)].name + " · " + op.price);
                                return (shop.forFriend ? qsTr("%1 has %2 already.").arg(shop.friendName).arg(list) : qsTr("You have %1 already.").arg(list))
                                       + (left.length ? " " + qsTr("On their own: %1.").arg(left.join(", ")) : "");
                            }
                        }

                        Label {
                            visible: !!shop.purchaseRef
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: C.Theme.textDim
                            font.pixelSize: 12
                            text: qsTr("From your Ko-fi purchases: no code to paste. Its gift's code is made as you send it, and the code from Ko-fi's e-mail stops working then.")
                        }

                        // 1. Buy it
                        ShopStep {
                            visible: !!shop.item && !shop.itemMine && !shop.purchaseRef && !shop.done
                            number: 1
                            words: qsTr("Buy it on Ko-fi")
                        }
                        C.PillButton {
                            visible: !!shop.item && !shop.itemMine && !shop.purchaseRef && !shop.done
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            kind: shop.code ? "ghost" : "brand"
                            iconName: "enter"
                            text: shop.item ? qsTr("Buy on Ko-fi · %1").arg(shop.item.price) : ""
                            onClicked: if (shop.item && shop.fr) Qt.openUrlExternally(shop.fr.giftKofiUrl(shop.item.what, shop.item.kofi || ""))
                        }
                        Label {
                            visible: !!shop.item && !shop.itemMine && !shop.purchaseRef && !shop.done
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            Layout.topMargin: -4
                            wrapMode: Text.Wrap
                            color: C.Theme.textDim
                            font.pixelSize: 12
                            // A matching set's item brings a code for each friend (every code the whole set)
                            text: !shop.item ? ""
                                  : shop.kindOf(shop.item.what) === "match"
                                  ? (shop.forFriend ? (shop.item.of === 4 ? qsTr("Ko-fi e-mails you four codes after paying: one is yours, each of the others goes to a friend. Paste one of those here.")
                                                                         : qsTr("Ko-fi e-mails you two codes after paying: one is yours, the other goes to %1. Paste that one here.").arg(shop.friendName))
                                                    : (shop.item.of === 4 ? qsTr("Ko-fi e-mails you four codes after paying: redeem one here, give the others to your friends.")
                                                                         : qsTr("Ko-fi e-mails you two codes after paying: redeem one here, give the other to your friend.")))
                                  : (shop.item.option ? qsTr("On Ko-fi, choose “%1”.").arg(shop.item.option) + " " : "")
                                    + (shop.forFriend ? qsTr("Ko-fi e-mails you the code after paying: don't redeem it yourself, it's theirs.") : qsTr("Ko-fi e-mails you the code after paying."))
                        }

                        // 2. The code
                        ShopStep {
                            visible: !shop.itemMine && !shop.purchaseRef && !shop.done
                            number: shop.page && shop.page.code || !shop.item ? 1 : 2
                            words: qsTr("Paste the code from Ko-fi's e-mail")
                        }
                        RowLayout {
                            visible: !shop.itemMine && !shop.purchaseRef && !shop.done
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            spacing: 8
                            C.Field {
                                id: codeField
                                objectName: "giftCode"
                                Layout.fillWidth: true
                                hint: "ABCD-EFGH-JKLM-NPQR"
                                maximumLength: 2000
                                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhPreferUppercase
                                onTextChanged: shop.codeTyped(text)
                            }
                            C.PillButton {
                                small: true
                                kind: "ghost"
                                iconName: "copy"
                                text: qsTr("Paste")
                                onClicked: {
                                    codeField.text = "";
                                    codeField.paste();
                                }
                            }
                        }
                        Label {
                            readonly property string typed: codeField.text.trim()
                            visible: text !== "" && !shop.itemMine && !shop.purchaseRef && !shop.done
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            wrapMode: Text.Wrap
                            font.pixelSize: 13
                            color: shop.fits === "ok" ? C.Theme.good : shop.fits === "used" || shop.peeking ? C.Theme.textSoft : C.Theme.bad
                            text: shop.peeking ? qsTr("Looking at the code…")
                                  : shop.code.length !== 19 ? (typed.length >= 16 ? qsTr("That's no code: a code has 16 letters and digits.") : "")
                                  : shop.fits === "ok" ? qsTr("✓ The code for %1, not used yet.").arg(shop.item ? shop.item.name : qsTr("this"))
                                  : shop.fits === "used" ? (shop.forFriend ? qsTr("This code is in use already: %1 would share it with whoever uses it now (it works on six installations).").arg(shop.friendName)
                                                                          : qsTr("This code is in use already; it works on six installations."))
                                  : shop.fits === "other" ? (shop.holdsItem ? qsTr("This code is for %1.").arg(shop.holdsItem.name) : qsTr("This code is for something else."))
                                  : shop.fits === "unknown" ? qsTr("This code isn't known. Check it against the e-mail.")
                                  : shop.fits === "replaced" ? qsTr("This code was replaced by a newer one. Use the code from the newest e-mail.") : ""
                        }
                        C.PillButton {
                            visible: shop.fits === "other" && !!shop.holdsItem && !shop.purchaseRef
                            Layout.leftMargin: 34
                            small: true
                            kind: "ghost"
                            text: shop.holdsItem ? qsTr("It's %1: take that").arg(shop.holdsItem.name) : ""
                            onClicked: shop.openItem(shop.holdsItem.what, true)
                        }

                        // 3. For a friend: wrap it and send it
                        ShopStep {
                            visible: shop.forFriend && !!shop.item && !shop.itemMine
                            number: shop.purchaseRef ? 1 : 3
                            words: qsTr("Wrap it and send it")
                        }
                        Row {
                            visible: shop.forFriend && !!shop.item && !shop.itemMine
                            Layout.leftMargin: 34
                            spacing: 8
                            Repeater {
                                model: [["winter", qsTr("Winter night")], ["ginger", qsTr("Gingerbread")], ["neon", qsTr("Neon")]]
                                delegate: AbstractButton {
                                    id: paper
                                    required property var modelData
                                    readonly property bool on: shop.design === modelData[0]
                                    implicitWidth: 80
                                    implicitHeight: 70
                                    Accessible.name: modelData[1]
                                    onClicked: {
                                        shop.design = modelData[0];
                                        shop.keep();
                                    }
                                    background: Rectangle {
                                        radius: 12
                                        color: "transparent"
                                        border.width: 2
                                        border.color: paper.on || paper.visualFocus ? C.Theme.focus : "transparent"
                                    }
                                    contentItem: Column {
                                        spacing: 4
                                        topPadding: 3
                                        GiftPicture {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            width: 70
                                            height: 46
                                            radius: 9
                                            design: paper.modelData[0]
                                        }
                                        Label {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            text: paper.modelData[1]
                                            font.pixelSize: 11
                                            color: paper.on ? C.Theme.text : C.Theme.textSoft
                                        }
                                    }
                                }
                            }
                        }
                        C.Field {
                            id: noteField
                            visible: shop.forFriend && !!shop.item && !shop.itemMine
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            hint: qsTr("A few words for %1 (optional)").arg(shop.friendName)
                            maximumLength: 200
                            onTextChanged: shop.keep()
                        }
                        C.PillButton {
                            visible: shop.forFriend && !!shop.item && !shop.itemMine
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            kind: shop.canSend ? "brand" : "ghost"
                            enabled: shop.canSend
                            iconName: "gift"
                            text: shop.giving ? qsTr("Wrapping…") : qsTr("Send the gift to %1").arg(shop.friendName)
                            onClicked: shop.send()
                        }
                        Label {
                            visible: shop.forFriend && !!shop.item && !shop.itemMine
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            wrapMode: Text.Wrap
                            color: C.Theme.textDim
                            font.pixelSize: 12
                            text: qsTr("It goes into your chat, sealed like every message. %1 opens it with one click and gets it on up to six of their devices.").arg(shop.friendName)
                        }

                        // 3. For oneself: redeem it here
                        ShopStep {
                            visible: !shop.forFriend && !shop.itemMine && !shop.done
                            number: shop.page && shop.page.code || !shop.item ? 2 : 3
                            words: qsTr("Redeem it here")
                        }
                        C.PillButton {
                            visible: !shop.forFriend && !shop.itemMine && !shop.done
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            kind: shop.canRedeem ? "brand" : "ghost"
                            enabled: shop.canRedeem
                            iconName: "check"
                            text: shop.redeeming ? qsTr("Redeeming…") : qsTr("Redeem")
                            onClicked: shop.redeem()
                        }
                        Label {
                            visible: shop.note !== ""
                            Layout.fillWidth: true
                            Layout.leftMargin: 34
                            wrapMode: Text.Wrap
                            font.pixelSize: 13
                            color: shop.done ? C.Theme.good : C.Theme.bad
                            text: shop.note
                        }
                        C.PillButton {
                            visible: !shop.forFriend && !!shop.item && (!!shop.itemMine || shop.done)
                            Layout.fillWidth: true
                            kind: "ghost"
                            text: ["emotes", "entrance"].indexOf(shop.kindOf(shop.item ? shop.item.what : "")) >= 0 ? qsTr("See it") : qsTr("Wear it")
                            onClicked: {
                                shop.wear(shop.item.what);
                                shop.close();
                            }
                        }
                    }
                }
            }

            C.IconButton {
                x: 14
                y: 14
                round: true
                iconName: "back"
                tip: qsTr("Back to the shop")
                onClicked: shop.closePage()
            }
        }
    }
    Rectangle {
        id: boxMask
        anchors.fill: parent
        radius: 22
        visible: false
        layer.enabled: true
    }

    // ================================================================ its parts

    /** A shelf's button, with how many it holds. */
    component ShopChip: AbstractButton {
        id: chip
        property string words
        property int count: 0
        property bool on: false
        property string iconName
        implicitHeight: 34
        implicitWidth: chipContent.implicitWidth + 30
        Accessible.role: Accessible.PageTab
        Accessible.name: words
        background: Rectangle {
            radius: 17
            color: chip.on ? "transparent" : chip.hovered ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(1, 1, 1, 0.05)
            border.color: chip.on ? "transparent" : chip.visualFocus ? C.Theme.focus : C.Theme.line
            gradient: chip.on ? onGradient : null
            Gradient {
                id: onGradient
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: C.Theme.brandFrom }
                GradientStop { position: 1.0; color: C.Theme.brandTo }
            }
        }
        contentItem: Item {
            Row {
                id: chipContent
                anchors.centerIn: parent
                spacing: 7
                C.Icon {
                    visible: !!chip.iconName
                    iconName: chip.iconName || "gift"
                    size: 15
                    color: C.Theme.textSoft
                    anchors.verticalCenter: parent.verticalCenter
                }
                Label {
                    text: chip.words
                    color: chip.on ? "white" : C.Theme.textSoft
                    font.pixelSize: 13
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
                Label {
                    visible: chip.count > 0
                    text: String(chip.count)
                    color: chip.on ? Qt.rgba(1, 1, 1, 0.75) : C.Theme.textDim
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }

    /** A card on a shelf: its picture, its price (or "Yours", "Has it"), its name and words. */
    component ShopCard: AbstractButton {
        id: cardBtn
        property var card
        property bool wide: false
        /** On the screen now: its picture moves only then. */
        property bool seen: true
        readonly property real pictureHeight: (wide ? 150 : 128) * (shop.narrow ? 0.82 : 1)
        width: (wide ? 262 : 206) * (shop.narrow ? 0.8 : 1)
        height: pictureHeight + 70
        Accessible.name: cardBtn.card.name + ", " + (cardBtn.card.mine ? shop.mineWords(cardBtn.card.mine) : cardBtn.card.price)
        onClicked: shop.openItem(cardBtn.card.choose || cardBtn.card.what, false)
        transform: Translate { y: cardBtn.hovered || cardBtn.visualFocus ? -3 : 0 }
        background: Rectangle {
            radius: 16
            color: C.Theme.card
            border.color: cardBtn.hovered || cardBtn.visualFocus ? Qt.rgba(167 / 255, 123 / 255, 1, 0.6) : C.Theme.line
        }
        contentItem: Item {
            Item {
                id: cardInner
                anchors.fill: parent
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: cardMask
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1.0
                }
                GiftPicture {
                    width: parent.width
                    height: cardBtn.pictureHeight
                    radius: 0
                    what: cardBtn.card.what
                    // still until pointed at or focused, then a look's scenes one after another, an entrance arriving,
                    // a nameplate moving: a whole row of moving cards flickers (the banner and the item page move)
                    held: true
                    animate: shop.visible && !shop.page && (cardBtn.hovered || cardBtn.activeFocus)
                    seen: cardBtn.seen
                    name: shop.personName
                    picture: shop.personPicture
                    design: cardBtn.card.kind === "emotes" ? "neon" : cardBtn.card.kind === "four" ? "ginger" : cardBtn.card.kind === "year" ? "neon" : "winter"
                }
                Column {
                    y: cardBtn.pictureHeight + 10
                    x: 13
                    width: parent.width - 26
                    spacing: 3
                    Label {
                        width: parent.width
                        text: cardBtn.card.name
                        color: C.Theme.text
                        font.pixelSize: 14
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Label {
                        width: parent.width
                        text: cardBtn.card.line
                        color: C.Theme.textDim
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
            }
            Rectangle {
                id: cardMask
                anchors.fill: parent
                radius: 16
                visible: false
                layer.enabled: true
            }
            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                height: 24
                width: tag.implicitWidth + 20
                radius: 12
                color: cardBtn.card.mine ? Qt.rgba(20 / 255, 70 / 255, 52 / 255, 0.9) : Qt.rgba(10 / 255, 8 / 255, 26 / 255, 0.78)
                border.color: cardBtn.card.mine ? Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.5) : Qt.rgba(1, 1, 1, 0.14)
                Label {
                    id: tag
                    anchors.centerIn: parent
                    text: cardBtn.card.mine ? shop.mineWords(cardBtn.card.mine) : cardBtn.card.price
                    color: cardBtn.card.mine ? "#b8f5dc" : "white"
                    font.pixelSize: 12
                    font.weight: Font.Black
                }
            }
            Rectangle {
                visible: !!cardBtn.card.isNew
                x: 10
                y: 10
                height: 22
                width: newWord.implicitWidth + 16
                radius: 11
                color: "#f2c46a"
                Label {
                    id: newWord
                    anchors.centerIn: parent
                    text: qsTr("NEW")
                    color: "#1b1405"
                    font.pixelSize: 10
                    font.weight: Font.Black
                    font.letterSpacing: 0.8
                }
            }
        }
    }

    /** A step of buying: its number in the brand's colours, its words. */
    component ShopStep: RowLayout {
        id: stepRoot
        property int number: 1
        property string words
        Layout.fillWidth: true
        Layout.topMargin: 6
        spacing: 10
        Rectangle {
            implicitWidth: 24
            implicitHeight: 24
            radius: 12
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: C.Theme.brandFrom }
                GradientStop { position: 1.0; color: C.Theme.brandTo }
            }
            Label {
                anchors.centerIn: parent
                text: String(stepRoot.number)
                color: "white"
                font.pixelSize: 12
                font.bold: true
            }
        }
        Label {
            Layout.fillWidth: true
            text: stepRoot.words
            color: C.Theme.text
            font.pixelSize: 14
            font.weight: Font.Black
            wrapMode: Text.Wrap
        }
    }
}
