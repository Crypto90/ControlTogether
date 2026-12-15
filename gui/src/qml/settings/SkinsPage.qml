import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Controls as QQC
import QtQuick.Window

import org.streetpea.chiaking

import "../controls" as C
import "../controls/padshapes.js" as Shapes
import "../controls/nameplates.mjs" as Plates
import "../controls/entrancemotion.js" as Entrance

// Controller skins (docs/controller-skins.md): how one's own controller looks to everybody in a
// session, on their game picture, in their stream and in OBS: a free colour, or a skin of the
// project's. Skins come with a supporter key (all of them), or bought on Ko-fi on their own, with
// their look, or as skins to choose (a code's credits). The skins are drawn from their files.
C.SettingsPage {
    id: page
    title: qsTr("Controller skins")
    description: qsTr("How your controller looks to everybody in your sessions: on their game picture, in their stream and in OBS. A free colour, or one of the project's skins.")

    readonly property QtObject skins: Chiaki.skins
    /** Opened in front of the game (StreamSettingsWindow: a friend's gift to wear). */
    property bool inSession: false
    readonly property var list: skins ? skins.skins : []
    readonly property var shown: skins ? skins.shown : ({})
    readonly property string mine: skins ? skins.mine : ""
    readonly property bool supporter: skins ? skins.supporter : false
    readonly property var credits: skins ? skins.credits : []
    readonly property var colours: skins ? skins.colours : []
    // Free colours per controller (as in CryptoPad): the PS5 one, and the PS4's and the Xbox's own
    // ("" for the nearest of the PS5 one)
    readonly property string colourDs: skins ? skins.colourDs : "PS5"
    readonly property string colourDs4: skins ? skins.colourDs4 : ""
    readonly property string colourXb: skins ? skins.colourXb : ""
    /** One's look is a free colour (then the PS4's and the Xbox's own colours count). */
    readonly property bool usesColour: page.mine.startsWith("colour:")
    function ownColourOf(shape) {
        return shape === "ds4" ? page.colourDs4 : shape === "xb" ? page.colourXb : "";
    }
    /** What one's PS5 colour is on the PS4 or the Xbox controller: the nearest of theirs. */
    function nearestOf(shape) {
        return Shapes.padFolder(shape, page.colourDs);
    }
    /**
     * Try on (as in CryptoPad): a skin not one's own, drawn on the stage only. The others and OBS keep
     * seeing one's own look; nothing is chosen or sent. "" for one's own look.
     */
    property string trying: ""
    readonly property var tryingSkin: page.trying !== "" && !!page.byId[page.trying] ? page.byId[page.trying] : null
    onMineChanged: page.trying = ""
    /** Demo (as in CryptoPad): one's controller plays by itself, on the stage and in OBS while no session runs. */
    readonly property bool demo: skins ? skins.demo : false
    /** The controller held, for the stage: a DualSense first, as the session counts. */
    readonly property var heldController: {
        const list = Chiaki.controllers || [];
        for (const c of list)
            if (c && c.kind === 1)
                return c;
        return list.length > 0 ? list[0] : null;
    }
    /** What the stage's controller does now ({b, l2, r2, lx, ly, rx, ry}): the demo's, or the controller held. */
    property var stagePad: null
    /** One's player as the stage draws it: one's look, or the skin tried on. */
    readonly property var stagePlayer: {
        if (page.tryingSkin && (page.tryingSkin.store || "").length > 0)
            return { look: "skin", skin: page.tryingSkin.store, lookColour: "", controller: 1 };
        const s = page.shown || {};
        if (s.kind === "skin")
            return { look: "skin", skin: s.store || "", lookColour: "", controller: 1 };
        if (s.kind === "colour")
            return { look: "colour", lookColour: s.colour || "", lookColourDs4: page.colourDs4, lookColourXb: page.colourXb, skin: "", controller: 1 };
        return { look: "", lookColour: "", skin: "", controller: 1 };
    }
    /** The controllers' colour pickers, the one drawn now first (as CryptoPad orders them). */
    readonly property var colourShapes: [page.shape].concat(["ds", "ds4", "xb"].filter((x) => x !== page.shape))
    function controllerTitle(shape) {
        return shape === "ds4" ? qsTr("PS4 controller") : shape === "xb" ? qsTr("Xbox controller") : qsTr("PS5 controller");
    }
    function controllerWord(shape) {
        return shape === "ds4" ? qsTr("PS4") : shape === "xb" ? qsTr("Xbox") : qsTr("PS5");
    }

    // The stage's controller, as often as it is drawn: by itself (Demo), or as the controller held does.
    // Only while one sees the page: SettingsView switches off the pages not shown (enabled), and the main
    // window's own scene is drawn offscreen (Chiaki.window.quickWindow), so that its window never counts
    // as visible: there the app's window does. In front of the game (StreamSettingsWindow) its own does.
    readonly property bool onScreen: {
        const w = page.Window.window;
        if (!w)
            return false;
        if (w.visible)
            return true;
        const app = Chiaki.window;
        return !!app && w === app.quickWindow && app.visible && app.visibility !== Window.Minimized;
    }
    Timer {
        interval: 16
        repeat: true
        running: page.visible && page.enabled && page.onScreen
        onTriggered: page.stagePad = page.demo ? Shapes.demoPad(Date.now() / 1000)
                                                : page.heldController ? page.heldController.padNow() : null
        // Back to rest when it stops, not frozen in the middle of a press
        onRunningChanged: if (!running) page.stagePad = null
    }
    /** The skin of next week's look, by its tease, the look's hint and day alone (LiveSkins::nextSkin). */
    readonly property var nextSkin: skins ? (skins.nextSkin || {}) : ({})
    readonly property bool hasNextSkin: !!page.nextSkin.from && (page.nextSkin.tease || "").length > 0
    /** The yellow of what is to come, as the Look page's. */
    readonly property color soon: "#ffe04a"
    /** Controller shape as chosen: "" (Automatic), "ds" (PS5), "ds4" (PS4) or "xb" (Xbox). */
    readonly property string chosenShape: skins ? skins.shape : ""
    /** The kind of the controller held now (a DualSense first, as the session counts), 0 for none. */
    readonly property int heldKind: {
        const kinds = (Chiaki.controllers || []).map((c) => c.kind || 3);
        return kinds.indexOf(1) >= 0 ? 1 : (kinds.length ? kinds[0] : 0);
    }
    /** What the cards show the skins and colours on: the shape everybody sees now. */
    readonly property string shape: chosenShape !== "" ? chosenShape : heldKind ? Shapes.shapeOfKind(heldKind) : "ds"
    function shapeName(shape) {
        return shape === "ds4" ? qsTr("a PS4 controller") : shape === "xb" ? qsTr("an Xbox controller") : qsTr("a PS5 controller");
    }
    /** The skins by id, for names. */
    readonly property var byId: {
        const out = {};
        for (const s of page.list)
            out[s.id] = s;
        return out;
    }
    /**
     * One's own at the top, as the Look page shows the installed looks: a buyer's skins; for a supporter
     * (every skin is theirs) only the one in use, the rest wait by family below as "included for you".
     */
    readonly property var ownTop: page.supporter ? page.list.filter((s) => page.mine === "skin:" + s.id)
                                                 : page.list.filter((s) => !!s.owned)
    /** Any 4 skins of your choice: the pack's own item on Ko-fi (9 €), its code holds four skins to choose. */
    readonly property string packUrl: "https://ko-fi.com/s/d33b0bdbf8"
    /** The looks bought here (a code redeemed), as the Look page knows them: no look twice in a bundle. */
    readonly property var ownedLooks: (Chiaki.scenes ? Chiaki.scenes.storeLooks : []).filter((l) => !!l.owned).map((l) => l.id)
    /** A look's skin not one's own can also come with its look: the look's item, 5 € for both. */
    function withItsLook(skin) {
        return !page.supporter && skin.family === "look" && (skin.look || "").length > 0 && !skin.owned
            && page.ownedLooks.indexOf(skin.look) < 0;
    }
    /** The families, as the shop has them. */
    readonly property var families: [
        { key: "look", title: qsTr("From our looks"), note: qsTr("Each in the spirit of one of our stream looks, and out on the same day as its look. 3 € on its own, or 5 € together with its look: the look's item on Ko-fi, “With its controller skin”.") },
        { key: "friends", title: qsTr("Earned with friends"), note: qsTr("Never sold, not even to supporters: the controller skin of the Kindred set, yours with all of the set once three friends you invited to ControlTogether have played with you.") },
        { key: "matching", title: qsTr("Matching, for friends"), note: qsTr("Sets of skins that belong together, for two or for four. One item brings a code for each of you, and every code holds the whole set: each picks a skin of it, and you match in every session.") },
        { key: "classic", title: qsTr("Inspired by classics"), note: qsTr("Real controllers and colours of their time, never copied: our own names, no logos.") },
        { key: "own", title: qsTr("Our own"), note: qsTr("Materials no controller is made of.") }
    ]

    Component.onCompleted: if (page.skins) page.skins.refresh()

    /** For a link to another page: the settings window does it (SettingsView.openPage). */
    /** The shop for oneself (Shop.qml, Main.showShop): a shelf, or one thing's page. */
    function shop(only, what) {
        if (typeof root !== "undefined" && root.showShop)
            root.showShop(only || "", what || "");
        else
            Qt.openUrlExternally("https://ko-fi.com/crypto90/shop");
    }

    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
            }
        }
    }

    /** A free colour's name for people, as CryptoPad says it: "PS5 (cosmic red)" Cosmic Red, "PS4 (white)" White, "Xbox" Black. */
    function colourName(c) {
        return Shapes.colourName(c);
    }

    /** A skin earned, never sold (Kindred, of Bring your friends' set): never chosen with credits either. */
    function earned(skin) {
        return !!skin && skin.earned === true;
    }
    /** A matching skin: one of a set, had only with its set (a code for each friend). */
    function inSet(skin) {
        return !!skin && (skin.set || "").length > 0;
    }
    /** A set's price on Ko-fi, as the shop has it: 5 € for two, 9 € for four. */
    function setPrice(of) {
        return of === 4 ? qsTr("9 €") : qsTr("5 €");
    }
    /** A set's item on Ko-fi, or the shop while it has none. */
    function setUrl(skin) {
        return skin && skin.setKofi ? "https://ko-fi.com/s/" + skin.setKofi : "https://ko-fi.com/crypto90/shop";
    }
    /** What a set's item brings, in words: the codes, one's own and the friends'. */
    function setCodes(of) {
        return of === 4 ? qsTr("Four codes: one for you, three to give") : qsTr("Two codes: one for you, one to give");
    }
    /** The sets of a list of skins, in the list's order: [{set, name, of, kofi, about, members}]. */
    function setsOf(members) {
        const out = [];
        const at = {};
        for (const s of members) {
            if (!page.inSet(s))
                continue;
            if (at[s.set] === undefined) {
                at[s.set] = out.length;
                out.push({ set: s.set, name: s.setName || s.set, of: s.setOf || 2, kofi: s.setKofi || "", about: s.setAbout || "", members: [] });
            }
            out[at[s.set]].members.push(s);
        }
        return out;
    }

    /** How a skin not one's own can be had, in words. */
    function howToGet(skin) {
        if (page.earned(skin))
            return qsTr("Earned, never sold: invite three friends to ControlTogether, and once they have played with you, it is yours.");
        if (page.inSet(skin))
            return qsTr("Comes with %1: %2 on Ko-fi for %3. Included for supporters.").arg(skin.setName || "").arg(page.setPrice(skin.setOf)).arg(page.setCodes(skin.setOf).toLowerCase());
        return page.withItsLook(skin)
            ? qsTr("3 € on its own, or 5 € together with its look %1. Included for supporters.").arg(skin.lookName || "")
            : qsTr("3 € on its own. Included for supporters.");
    }

    /**
     * One skin, as the Look page shows one of the project's looks (ScenesPage's StoreCard): the skin
     * drawn on the card, a dark bar at its foot with the name and one line saying what a click does,
     * and the whole card is the button: Use, In use, Choose (skins to choose) or its item on Ko-fi.
     * A look's skin also names the bundle, its look's item on Ko-fi: a link of its own in that line.
     */
    component SkinCard: QQC.AbstractButton {
        id: card
        required property var modelData
        readonly property bool owned: !!modelData.owned
        readonly property bool chosen: page.mine === "skin:" + modelData.id
        readonly property bool here: (modelData.store || "").length > 0
        /** Not one's own, but the code has skins to choose (a matching skin comes only with its set). */
        readonly property bool choosable: !card.owned && page.credits.length > 0 && !page.supporter && !page.inSet(card.modelData) && !page.earned(card.modelData)
        /** On sale with its look too: "3 € · with its look 5 €", the second part its look's item. */
        readonly property bool bundle: card.here && !card.choosable && page.withItsLook(card.modelData)
        /** Tried on, on the stage above. */
        readonly property bool onStage: page.trying === card.modelData.id
        readonly property string actionText: !card.here ? qsTr("Fetching…")
            : card.chosen ? qsTr("In use")
            : card.owned ? qsTr("Use")
            : card.onStage ? qsTr("On the stage")
            : card.choosable ? qsTr("Try it on · choose it")
            : page.earned(card.modelData) ? qsTr("Try it on · bring 3 friends")
            : page.inSet(card.modelData) ? (card.modelData.setOf === 4 ? qsTr("Try it on · for four") : qsTr("Try it on · for two"))
            : qsTr("Try it on · 3 €")
        width: 200
        height: 180
        enabled: card.here && !card.chosen
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        Accessible.name: card.modelData.name + ". " + card.actionText
        Accessible.description: card.owned ? "" : page.howToGet(card.modelData)
        // One's own is used; any other is tried on the stage (again: back to one's own), and bought or
        // chosen from there
        onClicked: {
            if (card.owned) {
                page.trying = "";
                page.skins.mine = "skin:" + card.modelData.id;
            } else {
                page.trying = card.onStage ? "" : card.modelData.id;
            }
        }

        background: Rectangle {
            radius: 14
            color: C.Theme.card
            border.width: card.visualFocus || card.chosen ? 2 : 1
            border.color: card.visualFocus || card.hovered || card.chosen ? C.Theme.focus : C.Theme.lineStrong
            clip: true

            // A soft light behind the controller, as a look's preview has a picture
            Rectangle {
                anchors.fill: parent
                anchors.margins: 3
                radius: 11
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#221a44" }
                    GradientStop { position: 1.0; color: "#0e0b20" }
                }
            }
        }

        contentItem: Item {
            // The skin itself, as a look's card shows its preview
            C.SkinPad {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 6
                visible: card.here
                store: card.modelData.store || ""
                shape: page.shape
                factor: 0.2
                onlyShown: true
                opacity: card.owned ? 1 : 0.9
            }

            // Tried on: it stands on the stage now
            Rectangle {
                visible: card.onStage
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 8
                width: onStageText.implicitWidth + 16
                height: 20
                radius: 7
                color: C.Theme.focus

                Text {
                    id: onStageText
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    font.pixelSize: 10
                    font.weight: Font.ExtraBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.5
                    color: "#0c0a1d"
                    text: qsTr("On the stage")
                }
            }

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    margins: 3
                }
                height: 46
                radius: 11
                color: Qt.rgba(0, 0, 0, 0.62)

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 10
                    width: parent.width - 20
                    spacing: 1

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: "#ffffff"
                        text: card.modelData.name
                    }

                    Row {
                        width: parent.width
                        spacing: 4

                        C.Icon {
                            visible: card.chosen
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: "check"
                            size: 12
                            color: C.Theme.focus
                        }

                        Text {
                            id: actionLine
                            width: card.bundle ? implicitWidth : parent.width - (card.chosen ? 16 : 0)
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            color: card.owned || card.choosable ? C.Theme.focus : "#ffb3d4"
                            text: card.bundle ? (card.onStage ? qsTr("On the stage · 3 € ·") : qsTr("Try it on · 3 € ·")) : card.actionText
                        }

                        // The look and its skin together: the look's own item on Ko-fi, in its option
                        QQC.AbstractButton {
                            id: withLook
                            visible: card.bundle
                            width: Math.min(withLookText.implicitWidth, parent.width - actionLine.width - parent.spacing)
                            height: withLookText.implicitHeight
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Accessible.role: Accessible.Link
                            // A look's skin carries the look's name (one name for a look's set): said once
                            Accessible.name: card.modelData.name === card.modelData.lookName
                                ? qsTr("%1 look with controller skin: 5 € on Ko-fi").arg(card.modelData.name)
                                : qsTr("%1 with its look %2: 5 € on Ko-fi").arg(card.modelData.name).arg(card.modelData.lookName || "")
                            QQC.ToolTip.visible: withLook.hovered
                            QQC.ToolTip.delay: 400
                            QQC.ToolTip.text: qsTr("The look %1 and this skin together for 5 €: the look's item on Ko-fi, “With its controller skin”.").arg(card.modelData.lookName || "")
                            onClicked: page.shop("", card.modelData.look ? "lookskin:" + card.modelData.look : "skin:" + card.modelData.id)

                            HoverHandler {
                                cursorShape: Qt.PointingHandCursor
                            }

                            contentItem: Text {
                                id: withLookText
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.underline: withLook.hovered || withLook.visualFocus
                                color: C.Theme.focus
                                text: qsTr("with its look 5 €")
                            }
                        }
                    }
                }
            }
        }
    }

    /**
     * The skin of next week's look, ahead of its day, as the Look page teases the look (ScenesPage's
     * TeaserCard): its tease blurred where a skin's controller stands, a "?" and the look's hint, and
     * when it comes, with its look. Nothing to click: the server keeps its name and picture until then.
     */
    /**
     * A set of matching skins as one card, two cards wide: its skins side by side, a pair turned to
     * each other, four fanned out as a hand of cards; its name, and what its item on Ko-fi brings (a
     * code for each friend). The whole card is its item on Ko-fi; a supporter has the skins, and
     * gives the codes.
     */
    component SetCard: QQC.AbstractButton {
        id: setCard
        /** {set, name, of, kofi, about, members} (page.setsOf). */
        property var set: ({})
        readonly property var members: setCard.set.members || []
        readonly property int of: setCard.set.of || 2
        readonly property bool all: setCard.members.length > 0 && setCard.members.every((m) => !!m.owned)
        width: 412
        height: 180
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Link
        Accessible.name: setTitle.text + ". " + setLine.text
        onClicked: Qt.openUrlExternally(setCard.set.kofi ? "https://ko-fi.com/s/" + setCard.set.kofi : "https://ko-fi.com/crypto90/shop")

        background: Rectangle {
            radius: 14
            color: C.Theme.card
            border.width: setCard.visualFocus ? 2 : 1
            border.color: setCard.visualFocus || setCard.hovered ? C.Theme.focus : C.Theme.lineStrong
            clip: true

            Rectangle {
                anchors.fill: parent
                anchors.margins: 3
                radius: 11
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#2a1d52" }
                    GradientStop { position: 0.5; color: "#1a1438" }
                    GradientStop { position: 1.0; color: "#2a1d52" }
                }
            }

            // The brand's light behind the set, as the pack's badge has it
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 6
                width: 300
                height: 110
                radius: 55
                opacity: 0.22
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: C.Theme.brandFrom }
                    GradientStop { position: 1; color: C.Theme.brandTo }
                }
                layer.enabled: true
                layer.effect: MultiEffect { blurEnabled: true; blurMax: 48; blur: 1.0 }
            }
        }

        contentItem: Item {
            // The set's skins: a pair turned to each other, four fanned out as a hand of cards
            Repeater {
                model: setCard.members

                C.SkinPad {
                    required property var modelData
                    required property int index
                    readonly property int n: setCard.members.length
                    readonly property real step: n > 2 ? 62 : 148
                    x: (setCard.availableWidth - width) / 2 + (index - (n - 1) / 2) * step
                    y: (n > 2 ? 14 : 10) + (n > 2 ? Math.abs(index - (n - 1) / 2) * 5 : 0)
                    z: n > 2 ? index : 0
                    rotation: n > 2 ? (index - (n - 1) / 2) * 9 : (index === 0 ? -7 : 7)
                    transformOrigin: n > 2 ? Item.Bottom : Item.Center
                    store: modelData.store || ""
                    shape: page.shape
                    factor: n > 2 ? 0.17 : 0.2
                }
            }

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    margins: 3
                }
                height: 46
                radius: 11
                color: Qt.rgba(0, 0, 0, 0.62)

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 10
                    width: parent.width - 20
                    spacing: 1

                    Row {
                        width: parent.width
                        spacing: 8

                        Text {
                            id: setTitle
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            font.weight: Font.ExtraBold
                            color: "#ffffff"
                            text: setCard.set.name || ""
                        }

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: forText.implicitWidth + 12
                            height: 17
                            radius: 8.5
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: C.Theme.brandFrom }
                                GradientStop { position: 1; color: C.Theme.brandTo }
                            }

                            Text {
                                id: forText
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                font.pixelSize: 10
                                font.weight: Font.ExtraBold
                                font.capitalization: Font.AllUppercase
                                font.letterSpacing: 0.5
                                color: "#ffffff"
                                text: setCard.of === 4 ? qsTr("For four") : qsTr("For two")
                            }
                        }
                    }

                    Text {
                        id: setLine
                        width: parent.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        color: page.supporter || setCard.all ? C.Theme.focus : "#ffb3d4"
                        text: page.supporter || setCard.all
                              ? (setCard.of === 4 ? qsTr("Yours · to give: 9 € for four codes") : qsTr("Yours · to give: 5 € for two codes"))
                              : (setCard.of === 4 ? qsTr("9 € · a code for you, three to give") : qsTr("5 € · a code for you, one to give"))
                    }
                }
            }
        }
    }

    component SkinTeaser: Item {
        id: skinTeaser
        width: 200
        height: 180
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("A skin with next week's look, %1, %2. A hint: %3").arg(page.nextSkin.date || "")
                         .arg(page.nextSkin.when || "").arg(page.nextSkin.hint || "")

        // The card's ground, the tease blurred on it, all within the rounded edge
        Item {
            id: teaseArt
            anchors.fill: parent
            anchors.margins: 3
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: teaseMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#221a44" }
                    GradientStop { position: 1.0; color: "#0e0b20" }
                }
            }

            // Where a skin's controller stands on its card (SkinCard: the PS5 shape at 0.2)
            Image {
                id: skinTeaseImage
                x: (parent.width - width) / 2
                y: 3
                width: 174
                height: 135
                visible: false
                source: page.nextSkin.tease || ""
                fillMode: Image.Stretch
                smooth: true
            }

            MultiEffect {
                anchors.fill: skinTeaseImage
                source: skinTeaseImage
                blurEnabled: true
                blurMax: 32
                blur: 1.0
                saturation: 0.2
                brightness: -0.04
            }

            // A soft veil, darker in the middle where the hint is
            Rectangle {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -18
                width: parent.width * 0.85
                height: 80
                radius: height / 2
                color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.32)
                layer.enabled: true
                layer.effect: MultiEffect {
                    blurEnabled: true
                    blurMax: 32
                    blur: 1.0
                }
            }
        }

        Rectangle {
            id: teaseMask
            anchors.fill: teaseArt
            radius: 11
            visible: false
            layer.enabled: true
        }

        // A dashed edge in the yellow of what is to come
        Shape {
            anchors.fill: parent
            layer.enabled: true
            layer.samples: 4

            ShapePath {
                fillColor: "transparent"
                strokeColor: Qt.rgba(1, 224 / 255, 74 / 255, 0.55)
                strokeWidth: 1
                strokeStyle: ShapePath.DashLine
                dashPattern: [4, 3]
                startX: 14.5
                startY: 0.5
                PathLine { x: skinTeaser.width - 14.5; y: 0.5 }
                PathArc { x: skinTeaser.width - 0.5; y: 14.5; radiusX: 14; radiusY: 14 }
                PathLine { x: skinTeaser.width - 0.5; y: skinTeaser.height - 14.5 }
                PathArc { x: skinTeaser.width - 14.5; y: skinTeaser.height - 0.5; radiusX: 14; radiusY: 14 }
                PathLine { x: 14.5; y: skinTeaser.height - 0.5 }
                PathArc { x: 0.5; y: skinTeaser.height - 14.5; radiusX: 14; radiusY: 14 }
                PathLine { x: 0.5; y: 14.5 }
                PathArc { x: 14.5; y: 0.5; radiusX: 14; radiusY: 14 }
            }
        }

        // "Coming Friday": the weekday it comes out, in the user's language
        Rectangle {
            x: 10
            y: 10
            width: skinSoonRow.implicitWidth + 18
            height: 22
            radius: 8
            color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.8)
            border.width: 1
            border.color: Qt.rgba(1, 224 / 255, 74 / 255, 0.6)

            Row {
                id: skinSoonRow
                anchors.centerIn: parent
                spacing: 5

                C.Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "clock"
                    size: 12
                    color: page.soon
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    font.weight: Font.ExtraBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.6
                    color: page.soon
                    text: qsTr("Coming %1").arg(page.nextSkin.weekday || "")
                }
            }
        }

        // The clue: a question mark and the look's hint
        Column {
            x: 14
            y: 42
            width: parent.width - 28
            spacing: 2

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                font.pixelSize: 22
                font.weight: Font.ExtraBold
                color: page.soon
                text: "?"
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                textFormat: Text.PlainText
                font.pixelSize: 12
                font.weight: Font.Bold
                font.italic: true
                lineHeight: 1.05
                color: C.Theme.text
                style: Text.Raised
                styleColor: Qt.rgba(0, 0, 0, 0.45)
                text: "“" + (page.nextSkin.hint || "") + "”"
            }
        }

        Rectangle {
            anchors {
                left: parent.left
                right: parent.right
                bottom: parent.bottom
                margins: 3
            }
            height: 46
            radius: 11
            color: Qt.rgba(0, 0, 0, 0.62)

            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: 10
                width: parent.width - 20
                spacing: 1

                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: "#ffffff"
                    text: qsTr("With next week's look")
                }

                Row {
                    width: parent.width
                    spacing: 0

                    Text {
                        id: skinDayText
                        visible: (page.nextSkin.day || "").length > 0
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        color: Qt.rgba(1, 1, 1, 0.72)
                        text: (page.nextSkin.day || "") + " · "
                    }

                    Text {
                        width: parent.width - (skinDayText.visible ? skinDayText.implicitWidth : 0)
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        color: page.soon
                        text: page.supporter ? qsTr("yours %1").arg(page.nextSkin.when || "") : (page.nextSkin.when || "")
                    }
                }
            }
        }
    }

    /**
     * A free choice, as a card like the skins', for one controller (as in CryptoPad): on the PS5
     * controller as each of them chooses, or one of its fourteen colours; on the PS4 and the Xbox
     * controller one of their own colours, which is in use where it is one's own pick, or the
     * nearest of one's PS5 colour while one follows that.
     */
    component FreeCard: QQC.AbstractButton {
        id: free
        /** "" (as each of them chooses) or "colour:<name>" on the PS5 controller; on the others "own:<folder>". */
        required property string value
        /** The controller it is for: "ds", "ds4" or "xb". */
        property string shape: "ds"
        readonly property string colour: free.value.startsWith("colour:") ? free.value.substring(7) : ""
        readonly property string folder: free.value.startsWith("own:") ? free.value.substring(4) : free.colour
        /** The PS4's or the Xbox's colour that is shown because it is the nearest of one's PS5 colour. */
        readonly property bool nearest: free.shape !== "ds" && page.usesColour && page.ownColourOf(free.shape) === ""
                                        && page.nearestOf(free.shape) === free.folder
        readonly property bool inUse: free.shape === "ds" ? page.mine === free.value
                                      : page.usesColour && (page.ownColourOf(free.shape) === free.folder || free.nearest)
        readonly property string actionText: free.nearest ? qsTr("In use · nearest") : free.inUse ? qsTr("In use") : qsTr("Use · free")
        width: 200
        height: 180
        enabled: !free.inUse || free.nearest
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        Accessible.name: nameText.text + ". " + free.actionText
        QQC.ToolTip.visible: free.hovered && free.folder.length > 0
        QQC.ToolTip.delay: 600
        QQC.ToolTip.text: qsTr("The %1 controller in %2").arg(page.controllerWord(free.shape)).arg(page.colourName(free.folder))
        onClicked: {
            page.trying = "";
            if (free.shape === "ds4")
                page.skins.colourDs4 = free.folder;
            else if (free.shape === "xb")
                page.skins.colourXb = free.folder;
            else
                page.skins.mine = free.value;
        }

        background: Rectangle {
            radius: 14
            color: C.Theme.card
            border.width: free.visualFocus || free.inUse ? 2 : 1
            border.color: free.visualFocus || free.hovered || free.inUse ? C.Theme.focus : C.Theme.lineStrong
            clip: true

            Rectangle {
                anchors.fill: parent
                anchors.margins: 3
                radius: 11
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#221a44" }
                    GradientStop { position: 1.0; color: "#0e0b20" }
                }
            }
        }

        contentItem: Item {
            C.PlayerPad {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 6
                player: free.shape === "ds"
                        ? ({ look: free.colour.length > 0 ? "colour" : "", skin: "", lookColour: free.colour, controller: 1 })
                        : ({ look: "colour", skin: "", lookColour: page.colourDs, lookColourDs4: free.shape === "ds4" ? free.folder : "",
                             lookColourXb: free.shape === "xb" ? free.folder : "", controller: 1 })
                shapeOverride: free.shape
                colours: page.colours
                factor: 0.2
                // A hundred cards: their pictures come in the background, not before the page
                asynchronous: true
                opacity: free.folder.length > 0 ? 1 : 0.55
            }

            // As each of them chooses: everybody's own colour, so a question mark over the plain one
            Text {
                visible: free.folder.length === 0
                anchors.horizontalCenter: parent.horizontalCenter
                y: 36
                font.pixelSize: 40
                font.weight: Font.ExtraBold
                color: "#ffffff"
                text: "?"
            }

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    margins: 3
                }
                height: 46
                radius: 11
                color: Qt.rgba(0, 0, 0, 0.62)

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 10
                    width: parent.width - 20
                    spacing: 1

                    Text {
                        id: nameText
                        width: parent.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: "#ffffff"
                        text: free.folder.length > 0 ? page.colourName(free.folder) : qsTr("As each of them chooses")
                    }

                    Row {
                        width: parent.width
                        spacing: 4

                        C.Icon {
                            visible: free.inUse
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: "check"
                            size: 12
                            color: C.Theme.focus
                        }

                        Text {
                            width: parent.width - (free.inUse ? 16 : 0)
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            color: C.Theme.focus
                            text: free.actionText
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------- the skin: a free colour, or one of the project's skins
    C.SettingsGroup {
        id: skinGroup
        title: qsTr("Skin")
        note: qsTr("Seen by everybody in your sessions: on their game picture, in their stream and in OBS alike.")

        // The stage (as in CryptoPad): one's controller, large, in one's look on the shape everybody
        // sees, moving as the controller held does or by itself (Demo). A skin not one's own is tried
        // on here, and only here: the others and OBS keep seeing one's own look.
        Item {
            id: stage
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 12
            Layout.preferredHeight: Math.round(Math.max(280, Math.min(400, stage.width * 0.5)))
            Accessible.role: Accessible.Graphic
            Accessible.name: page.tryingSkin ? qsTr("Your controller in %1, tried on").arg(page.tryingSkin.name)
                                             : qsTr("Your controller as everybody sees it")

            // The ground: a soft light in the middle, a faint grid, a shadow where the controller stands
            Canvas {
                id: stageGround
                anchors.fill: parent
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d");
                    const w = width, h = height, r = 20;
                    ctx.reset();
                    ctx.beginPath();
                    ctx.roundedRect(0.5, 0.5, w - 1, h - 1, r, r);
                    const light = ctx.createRadialGradient(w * 0.5, h * 0.45, 0, w * 0.5, h * 0.45, Math.max(w, h) * 0.7);
                    light.addColorStop(0, "#1b2030");
                    light.addColorStop(0.7, "#10131a");
                    light.addColorStop(1, "#0c0e13");
                    ctx.fillStyle = light;
                    ctx.fill();
                    ctx.save();
                    ctx.clip();
                    ctx.strokeStyle = "rgba(255,255,255,0.025)";
                    ctx.lineWidth = 1;
                    for (let x = 28; x < w; x += 28) {
                        ctx.beginPath();
                        ctx.moveTo(x + 0.5, 0);
                        ctx.lineTo(x + 0.5, h);
                        ctx.stroke();
                    }
                    for (let y = 28; y < h; y += 28) {
                        ctx.beginPath();
                        ctx.moveTo(0, y + 0.5);
                        ctx.lineTo(w, y + 0.5);
                        ctx.stroke();
                    }
                    // The floor under the controller
                    const rx = w * 0.35, ry = h * 0.11;
                    ctx.translate(w * 0.5, h * 0.83);
                    ctx.scale(1, ry / rx);
                    const floor = ctx.createRadialGradient(0, 0, 0, 0, 0, rx);
                    floor.addColorStop(0, "rgba(0,0,0,0.55)");
                    floor.addColorStop(1, "rgba(0,0,0,0)");
                    ctx.fillStyle = floor;
                    ctx.beginPath();
                    ctx.arc(0, 0, rx, 0, Math.PI * 2);
                    ctx.fill();
                    ctx.restore();
                    ctx.beginPath();
                    ctx.roundedRect(0.5, 0.5, w - 1, h - 1, r, r);
                    ctx.strokeStyle = "#262c3a";
                    ctx.stroke();
                }
            }

            C.PlayerPad {
                id: stagePadItem
                /** The room the controller has: all of it, but the banner of a skin tried on. */
                readonly property real room: stage.height - 40 - (tryBanner.visible ? tryBanner.height + 10 : 0)
                anchors.horizontalCenter: parent.horizontalCenter
                y: 20 + Math.max(0, (room - height) / 2)
                player: page.stagePlayer
                pad: page.stagePad
                shapeOverride: page.shape
                colours: page.colours
                factor: Math.max(0.1, Math.min((stage.width - 48) / 807, room / (807 * 0.84)))
            }

            // What moves it: the controller held, Demo, or nothing yet
            Rectangle {
                x: 12
                y: 12
                width: stageStatus.implicitWidth + 30
                height: 24
                radius: 12
                color: Qt.rgba(12 / 255, 14 / 255, 19 / 255, 0.72)
                border.width: 1
                border.color: "#262c3a"

                Rectangle {
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8
                    height: 8
                    radius: 4
                    color: page.demo ? "#8c52ff" : page.heldController ? C.Theme.good : C.Theme.textDim
                }

                Text {
                    id: stageStatus
                    x: 24
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: C.Theme.textSoft
                    text: page.demo ? qsTr("Demo: the controller plays by itself")
                          : page.heldController ? (page.heldController.name || qsTr("Your controller"))
                          : qsTr("No controller connected")
                }
            }

            // Tried on: what it is, and how to have it
            Rectangle {
                id: tryBanner
                visible: !!page.tryingSkin
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    margins: 14
                }
                height: bannerColumn.implicitHeight + 24
                radius: 14
                color: Qt.rgba(20 / 255, 24 / 255, 33 / 255, 0.86)
                border.width: 1
                border.color: "#323a4c"

                ColumnLayout {
                    id: bannerColumn
                    anchors {
                        left: parent.left
                        right: parent.right
                        top: parent.top
                        margins: 12
                        leftMargin: 14
                        rightMargin: 14
                    }
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 14
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                        text: page.tryingSkin ? qsTr("Trying on %1").arg(page.tryingSkin.name) : ""
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.topMargin: -6
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        color: C.Theme.textSoft
                        text: page.earned(page.tryingSkin)
                              ? qsTr("Not yours yet: the others and OBS keep seeing your own look. Earned, never sold: invite three friends, and once they have played with you, it is yours.")
                              : page.inSet(page.tryingSkin)
                              ? qsTr("Not yours yet: the others and OBS keep seeing your own look. %1.").arg(page.setCodes(page.tryingSkin.setOf))
                              : qsTr("Not yours yet: the others and OBS keep seeing your own look.")
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8

                        // A matching skin: its set's item, a code for each friend
                        C.PillButton {
                            visible: page.inSet(page.tryingSkin)
                            small: true
                            kind: "light"
                            text: page.tryingSkin && page.tryingSkin.setOf === 4 ? qsTr("All four · 9 € on Ko-fi") : qsTr("Both · 5 € on Ko-fi")
                            onClicked: Qt.openUrlExternally(page.setUrl(page.tryingSkin))
                        }

                        C.PillButton {
                            visible: !!page.tryingSkin && !(page.credits.length > 0 && !page.supporter) && !page.inSet(page.tryingSkin) && !page.earned(page.tryingSkin)
                            small: true
                            kind: "light"
                            text: qsTr("3 € on Ko-fi")
                            onClicked: page.shop("", "skin:" + page.tryingSkin.id)
                        }

                        C.PillButton {
                            visible: !!page.tryingSkin && page.withItsLook(page.tryingSkin) && !(page.credits.length > 0 && !page.supporter)
                            small: true
                            text: qsTr("With its look 5 €")
                            onClicked: page.shop("", "lookskin:" + page.tryingSkin.look)
                        }

                        C.PillButton {
                            visible: !!page.tryingSkin && page.credits.length > 0 && !page.supporter && !page.inSet(page.tryingSkin) && !page.earned(page.tryingSkin)
                            small: true
                            kind: "primary"
                            enabled: !page.skins.busy
                            text: qsTr("Choose with your code")
                            onClicked: {
                                const skin = page.tryingSkin;
                                root.showConfirmDialog(qsTr("Choose %1?").arg(skin.name),
                                    qsTr("It takes one of the skins to choose of your code ending in %1, and becomes yours for good, on all the computers of that code. This can't be changed.").arg(page.credits[0].code),
                                    () => page.skins.choose(page.credits[0].code, skin.id), null,
                                    { kind: "warning", icon: "gamepad", kicker: qsTr("Skins to choose"), yes: qsTr("Choose it"), no: qsTr("Not now") });
                            }
                        }

                        C.PillButton {
                            small: true
                            text: qsTr("Back to mine")
                            onClicked: page.trying = ""
                        }
                    }
                }
            }
        }

        C.SettingsRow {
            title: qsTr("Controller shape")
            subtitle: page.chosenShape !== ""
                      ? qsTr("Everybody sees %1, whatever you hold, in your skin or colour. From your next session.").arg(page.shapeName(page.chosenShape))
                      : page.heldKind
                        ? qsTr("Everybody sees the controller you hold, in your skin or colour: now %1.").arg(page.shapeName(page.shape))
                        : qsTr("Everybody sees the controller you hold, in your skin or colour. Any other controller is shown as a PS5 one.")
            keywords: qsTr("controller type shape ps5 ps4 xbox dualsense dualshock automatic")
            textMinimum: 150

            C.Segmented {
                readonly property var values: ["", "ds", "ds4", "xb"]
                model: [qsTr("Automatic"), qsTr("PS5"), qsTr("PS4"), qsTr("Xbox")]
                currentIndex: Math.max(0, values.indexOf(page.chosenShape))
                onActivated: (index) => page.skins.shape = values[index]
            }
        }

        C.SettingsRow {
            title: qsTr("Demo")
            subtitle: qsTr("Your controller plays by itself, here and in OBS while no session runs: for setting up a scene without a controller.")
            keywords: qsTr("demo preview stage obs scene play by itself controller test")
            switchItem: demoSwitch
            textMinimum: 150

            C.Toggle {
                id: demoSwitch
                Accessible.name: qsTr("Demo")
                checked: page.demo
                onToggled: page.skins.demo = checked
            }
        }


        C.SettingsRow {
            title: qsTr("Skins")
            subtitle: page.supporter
                      ? qsTr("Every skin covers the PS5, the PS4 and the Xbox controller, on the one you hold. As a supporter every skin is yours, also the new ones.")
                      : qsTr("Every skin covers the PS5, the PS4 and the Xbox controller, on the one you hold. The project's skins are 3 € each on Ko-fi, any four of your choice 9 €, matching sets with a code for each friend 5 € for two or 9 € for four, and stay yours for good; or every one while you're a supporter.")
            keywords: qsTr("controller skin look colour own everybody sees ko-fi")
            textMinimum: 150

            C.PillButton {
                small: true
                iconName: "key"
                text: qsTr("Redeem a code…")
                onClicked: page.openPage("supporter", qsTr("Redeem a code"), false)
            }
        }

        C.SettingsRow {
            visible: (page.skins ? page.skins.problem : "").length > 0 || (page.skins ? page.skins.note : "").length > 0
            sub: true
            title: page.skins && page.skins.problem ? qsTr("Not all skins are here") : qsTr("Done")
            subtitle: page.skins ? (page.skins.problem || page.skins.note) : ""
            textMinimum: 150

            C.PillButton {
                visible: page.skins && page.skins.problem.length > 0
                small: true
                iconName: "refresh"
                text: qsTr("Try again")
                onClicked: page.skins.refresh()
            }
        }

        // Skins to choose (a code's credits): how many are left, chosen one by one from the cards below
        Repeater {
            model: page.supporter ? [] : page.credits

            C.SettingsRow {
                required property var modelData
                sub: true
                title: qsTr("%n skin(s) to choose", "", modelData.left)
                subtitle: qsTr("From your code ending in %1. Choose them one by one, any time, from the skins below that are not yours yet. A choice is for good.").arg(modelData.code)
                keywords: qsTr("choose skins credits pack code")
                textMinimum: 150
            }
        }

        // Free for everybody, first, as the Look page shows the app's own look first; the same room
        // below it as below each family, so that the next heading does not sit on its cards
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 14
            Layout.bottomMargin: 14
            spacing: 10

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                font.pixelSize: 13
                font.weight: Font.ExtraBold
                color: C.Theme.headingSoft
                text: qsTr("Free colours · for everybody")
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: -6
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font.pixelSize: 11
                color: C.Theme.textSoft
                text: qsTr("Each controller in its own real colours, free for everybody. Pick one for each: everybody sees the one of the controller you show.")
            }

            // One picker for each controller, the one drawn now first
            Repeater {
                model: page.colourShapes

                ColumnLayout {
                    id: colourBox
                    required property string modelData
                    readonly property bool follows: colourBox.modelData !== "ds" && page.ownColourOf(colourBox.modelData) === ""
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    spacing: 8

                    Row {
                        spacing: 8

                        Text {
                            textFormat: Text.PlainText
                            font.pixelSize: 12
                            font.weight: Font.ExtraBold
                            color: C.Theme.text
                            text: page.controllerTitle(colourBox.modelData)
                        }

                        Text {
                            visible: colourBox.modelData === page.shape
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            color: C.Theme.focus
                            text: qsTr("drawn now")
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.topMargin: -4
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: C.Theme.textSoft
                        text: {
                            const shape = colourBox.modelData;
                            if (shape === "ds")
                                return qsTr("Fourteen colours of the PS5 controller.");
                            const lead = shape === "ds4" ? qsTr("The PS4 controller in its fifteen colours.") : qsTr("The Xbox controller in its seventeen colours.");
                            return colourBox.follows
                                ? lead + " " + qsTr("Until you pick one, it is the one nearest to your PS5 colour: now %1.").arg(page.colourName(page.nearestOf(shape)))
                                : lead + " " + qsTr("Your own pick.");
                        }
                    }

                    C.TextLink {
                        visible: !colourBox.follows && colourBox.modelData !== "ds"
                        text: qsTr("Follow my PS5 colour instead")
                        onClicked: {
                            if (colourBox.modelData === "ds4")
                                page.skins.colourDs4 = "";
                            else
                                page.skins.colourXb = "";
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 12

                        Repeater {
                            model: colourBox.modelData === "ds" ? [""].concat(page.colours.map((c) => "colour:" + c))
                                                                : Shapes.shapeColours(colourBox.modelData).map((f) => "own:" + f)

                            FreeCard {
                                required property string modelData
                                value: modelData
                                shape: colourBox.modelData
                            }
                        }
                    }
                }
            }
        }

        // One's skins, then where more come from
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            visible: page.ownTop.length > 0 || !page.supporter
            textFormat: Text.PlainText
            font.pixelSize: 13
            font.weight: Font.ExtraBold
            color: C.Theme.headingSoft
            text: page.supporter ? qsTr("Your skin") : qsTr("Your skins")
        }

        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 14
            Layout.topMargin: -4
            visible: page.ownTop.length > 0 || !page.supporter
            spacing: 12

            Repeater {
                model: page.ownTop

                SkinCard {}
            }

            QQC.AbstractButton {
                id: moreSkins
                visible: !page.supporter
                width: 200
                height: 180
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.Link
                Accessible.name: moreTitle.text + ". " + moreLine.text
                onClicked: page.shop("skins", "")

                background: Rectangle {
                    radius: 14
                    color: moreSkins.hovered ? C.Theme.raised : C.Theme.card
                    border.width: moreSkins.visualFocus ? 2 : 1
                    border.color: moreSkins.visualFocus ? C.Theme.focus : C.Theme.lineStrong
                }

                contentItem: Column {
                    spacing: 6
                    topPadding: 34
                    leftPadding: 14
                    rightPadding: 14

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 44
                        height: 44
                        radius: 22
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: C.Theme.brandFrom }
                            GradientStop { position: 1; color: C.Theme.brandTo }
                        }

                        Image {
                            anchors.centerIn: parent
                            width: 22
                            height: 22
                            sourceSize: Qt.size(44, 44)
                            source: C.Theme.iconBase + "plus.svg"
                        }
                    }

                    Text {
                        id: moreTitle
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                        text: qsTr("The shop")
                    }

                    Text {
                        id: moreLine
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: C.Theme.textSoft
                        text: qsTr("Every skin, look, nameplate and emote pack. Skins 3 € each.")
                    }
                }
            }

            // The pack: four skins to choose, picked here one by one (its code's credits, above)
            QQC.AbstractButton {
                id: packSkins
                visible: !page.supporter
                width: 200
                height: 180
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.Link
                Accessible.name: packTitle.text + ". " + packLine.text
                onClicked: page.shop("more", "four")

                background: Rectangle {
                    radius: 14
                    color: packSkins.hovered ? C.Theme.raised : C.Theme.card
                    border.width: packSkins.visualFocus ? 2 : 1
                    border.color: packSkins.visualFocus ? C.Theme.focus : C.Theme.lineStrong
                }

                contentItem: Column {
                    spacing: 6
                    topPadding: 26
                    leftPadding: 14
                    rightPadding: 14

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 44
                        height: 44
                        radius: 22
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: C.Theme.brandFrom }
                            GradientStop { position: 1; color: C.Theme.brandTo }
                        }

                        Text {
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            font.pixelSize: 22
                            font.weight: Font.ExtraBold
                            color: "#ffffff"
                            text: "4"
                        }
                    }

                    Text {
                        id: packTitle
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                        text: qsTr("Any 4 skins of your choice")
                    }

                    Text {
                        id: packLine
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: C.Theme.textSoft
                        text: qsTr("9 € on Ko-fi. Pick them here one by one, whenever you like; each stays yours for good.")
                    }
                }
            }
        }

        // The project's skins, by family, as the Look page lists the project's looks
        Repeater {
            model: page.families

            ColumnLayout {
                id: familyBox
                required property var modelData
                // One's own (with skins still to choose by a code, every one: tried on, then chosen); the rest is in the shop
                readonly property var members: page.list.filter((s) => (s.family || "own") === familyBox.modelData.key
                                                                    && page.ownTop.every((o) => o.id !== s.id)
                                                                    && (page.credits.length > 0 || !!s.owned))
                /** The looks' skins start with the one of next week's look, teased, as the Look page does. */
                readonly property bool teased: familyBox.modelData.key === "look" && page.hasNextSkin
                visible: familyBox.members.length > 0 || familyBox.teased
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 14
                Layout.bottomMargin: 14
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: C.Theme.headingSoft
                    text: page.supporter && familyBox.modelData.key !== "friends" ? qsTr("%1, included for you").arg(familyBox.modelData.title) : familyBox.modelData.title
                }

                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: -6
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    color: C.Theme.textSoft
                    text: familyBox.modelData.note
                }

                Flow {
                    visible: familyBox.modelData.key !== "matching"
                    Layout.fillWidth: true
                    spacing: 12

                    // Next Friday's first, as next week's look leads the Look page's From the project
                    SkinTeaser {
                        visible: familyBox.teased
                    }

                    Repeater {
                        model: familyBox.modelData.key !== "matching" ? familyBox.members : []

                        SkinCard {}
                    }
                }

                // Matching skins by their set: the set first (its item: a code for each friend), then its skins
                Repeater {
                    model: familyBox.modelData.key === "matching" ? page.setsOf(familyBox.members) : []

                    ColumnLayout {
                        id: setBox
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            visible: (setBox.modelData.about || "").length > 0
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            color: C.Theme.textSoft
                            text: setBox.modelData.name + " · " + setBox.modelData.about
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 12

                            SetCard {
                                set: setBox.modelData
                            }

                            Repeater {
                                model: setBox.modelData.members

                                SkinCard {}
                            }
                        }
                    }
                }
            }
        }

        C.SettingsRow {
            title: qsTr("Redeem a code")
            subtitle: qsTr("Bought a skin, a look with its skin, or skins to choose on Ko-fi? Enter the code from the e-mail of your order under Settings › Supporter › Bought on Ko-fi: its skins then wait here.")
            keywords: qsTr("redeem code ko-fi bought buy purchase skin")
            textMinimum: 150

            C.TextLink {
                text: qsTr("Redeem a code")
                iconName: "chevron-right"
                onClicked: page.openPage("supporter", qsTr("Redeem a code"), false)
            }
        }
    }

    // ---------------------------------------- the nameplate: a frame round one's picture, one's name in its colours
    C.SettingsGroup {
        title: qsTr("Nameplate")
        note: qsTr("Seen by your friends in their list, and by everybody in your sessions: round your picture and in your name.")

        C.SettingsRow {
            title: qsTr("Your nameplate")
            subtitle: page.supporter
                      ? qsTr("A frame round your picture and your name in its colours: your friends see it, and everybody you play with. As a supporter every nameplate is yours.")
                      : qsTr("A frame round your picture and your name in its colours: your friends see it, and everybody you play with. 2 € each on Ko-fi, yours for good; or every one while you're a supporter.")
            keywords: qsTr("nameplate frame ring name colour profile picture friends everybody sees")
            textMinimum: 150
        }

        Flow {
            id: plateGrid
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 4
            Layout.bottomMargin: 8
            spacing: 10
            readonly property string chosen: page.skins ? page.skins.plate : ""

            Repeater {
                // One's own: the others are in the shop
                model: [{ id: "", owned: true }].concat((page.skins ? page.skins.plates : []).filter((p) => p.owned))

                QQC.AbstractButton {
                    id: plateTile
                    required property var modelData
                    readonly property bool chosen: plateGrid.chosen === modelData.id
                    readonly property var plate: {
                        Plates.addPlates(page.skins ? page.skins.servedPlates || [] : []);
                        return Plates.nameplateOf(modelData.id);
                    }
                    width: 112
                    height: 132
                    enabled: modelData.owned
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: chosen
                    Accessible.name: (plate ? plate.name : qsTr("No nameplate")) + (modelData.owned ? "" : ". " + qsTr("Not yours yet"))
                    QQC.ToolTip.visible: hovered && !modelData.owned
                    QQC.ToolTip.delay: 400
                    QQC.ToolTip.text: modelData.sold === false ? qsTr("Never sold: bring three friends to ControlTogether (Friends, Bring your friends)")
                                                               : qsTr("2 € on Ko-fi, or every nameplate while you're a supporter")
                    onClicked: page.skins.plate = modelData.id

                    background: Rectangle {
                        radius: 14
                        color: plateTile.chosen ? Qt.rgba(1, 1, 1, 0.08) : plateTile.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
                        border.width: plateTile.chosen || plateTile.visualFocus ? 2 : 0
                        border.color: C.Theme.focus
                    }

                    contentItem: Item {
                        opacity: plateTile.modelData.owned ? 1 : 0.55

                        C.Avatar {
                            id: platePicture
                            width: 52
                            height: 52
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 22
                            source: Chiaki.settings.coplayAvatarUrl
                            name: Chiaki.settings.coplayName || "?"
                        }

                        C.Nameplate {
                            anchors.centerIn: platePicture
                            radius: 26
                            plateId: plateTile.modelData.id
                            running: plateTile.hovered || plateTile.chosen
                        }

                        C.NameText {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 88
                            maxWidth: parent.width - 12
                            pixelSize: 14
                            plainColor: C.Theme.text
                            text: Chiaki.settings.coplayName || qsTr("You")
                            plateId: plateTile.modelData.id
                        }

                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 110
                            spacing: 3

                            C.Icon {
                                visible: !plateTile.modelData.owned || plateTile.chosen
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: plateTile.chosen ? "check" : "lock"
                                size: 11
                                color: plateTile.chosen ? C.Theme.focus : C.Theme.textDim
                            }

                            Text {
                                textFormat: Text.PlainText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                color: plateTile.chosen ? C.Theme.focus : C.Theme.textDim
                                text: plateTile.plate ? plateTile.plate.name : qsTr("None")
                            }
                        }
                    }

                    HoverHandler {
                        cursorShape: plateTile.modelData.owned ? Qt.PointingHandCursor : Qt.ArrowCursor
                    }
                }
            }
        }
    }

    // ---------------------------------------- the entrance: how one arrives over everybody's game picture
    C.SettingsGroup {
        id: entranceGroup
        title: qsTr("Entrance")
        note: qsTr("Seen by everybody already in a session when you come in: over their game picture, for a moment.")

        /** The looks' entrances that came as data (their style, colours, words), known to the motion before one plays. */
        readonly property var entranceData: Entrance.setEntranceData(Chiaki.entrances ? Chiaki.entrances.entrances : [])
        /** The entrance worn ("" for Pop in). */
        readonly property string chosen: page.skins ? page.skins.entrance : ""
        /** The one on the stage: the one under the pointer or picked last, else the one worn. */
        property string previewId: ""
        readonly property string shownId: previewId !== "" ? previewId : chosen !== "" ? chosen : "hello"
        readonly property var shownTile: (entranceGrid.tiles.find((t) => t.id === entranceGroup.shownId) || null)
        /** An entrance's name; a look's whose file has not come yet by its id. */
        function nameOf(id) {
            const e = Entrance.entranceOf(id);
            // a look's entrance whose file has not come yet: its id in words until it has
            return e.id === id ? e.name : id.split("-").map((w) => w.charAt(0).toUpperCase() + w.slice(1)).join(" ");
        }
        function ready(id) {
            return !Chiaki.entrances || (Chiaki.entrances.revision, Chiaki.entrances.ready(id));
        }

        C.SettingsRow {
            title: qsTr("Your entrance")
            subtitle: page.supporter
                      ? qsTr("How you arrive when you come into a session: your picture and your name on its banner, with its light and its sound. As a supporter every entrance is yours; Kindred comes with Bring your friends.")
                      : qsTr("How you arrive when you come into a session: your picture and your name on its banner, with its light and its sound. Pop in is everybody's; the others 2 € each on Ko-fi, yours for good, or every one while you're a supporter.")
            keywords: qsTr("entrance arrive arrival come in join banner sound pop in spotlight warp royal thunder ninja pixel kindred")
            textMinimum: 150
        }

        // The entrance on a small stage, as everybody sees you arrive (EntranceView, the game's own)
        Rectangle {
            id: entranceStage
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 4
            Layout.preferredHeight: 196
            radius: 14
            clip: true
            gradient: Gradient {
                GradientStop { position: 0; color: "#1d1638" }
                GradientStop { position: 1; color: "#0b0916" }
            }
            Accessible.role: Accessible.Animation
            Accessible.name: qsTr("%1, as everybody sees you arrive").arg(entranceGroup.nameOf(entranceGroup.shownId))

            readonly property bool drawable: entranceGroup.ready(entranceGroup.shownId)
            /** Seconds into the entrance; past its end a short rest, then again. */
            property real at: 0
            Timer {
                interval: 33
                repeat: true
                running: entranceStage.visible && page.enabled && page.onScreen && entranceStage.drawable
                onTriggered: entranceStage.at = entranceStage.at > Entrance.ENTRANCE_SECONDS + 1.2 ? 0 : entranceStage.at + 0.033
            }
            Connections {
                target: entranceGroup
                function onShownIdChanged() {
                    entranceStage.at = 0;
                    // a premium one's drawings and sound come in its file, fetched once
                    if (entranceGroup.shownId !== "hello" && Chiaki.entrances)
                        Chiaki.entrances.want(entranceGroup.shownId);
                }
            }

            C.EntranceView {
                anchors.fill: parent
                visible: entranceStage.drawable && entranceStage.at <= Entrance.ENTRANCE_SECONDS
                entrance: entranceGroup.shownId
                elapsed: entranceStage.drawable && entranceStage.at <= Entrance.ENTRANCE_SECONDS ? entranceStage.at : -1
                seed: 3
                name: Chiaki.settings.coplayName || qsTr("You")
                picture: Chiaki.settings.coplayAvatarUrl
                accent: "#8c52ff"
                atY: 0.5
                unit: Math.min(height * 0.2, width / 7.4)
                art: (e, piece) => Chiaki.entrances ? Chiaki.entrances.picture(e, piece) : ""
                lookFont: Chiaki.entrances ? (entranceGroup.entranceData, Chiaki.entrances.revision, Chiaki.entrances.font(entranceGroup.shownId)) : ""
            }

            Text {
                anchors.centerIn: parent
                visible: !entranceStage.drawable
                textFormat: Text.PlainText
                font.pixelSize: 13
                color: C.Theme.textDim
                text: qsTr("%1 is on its way…").arg(entranceGroup.nameOf(entranceGroup.shownId))
            }

            // What is on the stage, and for one not one's own how to have it
            Row {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 12
                spacing: 10

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    color: "#ffffff"
                    opacity: 0.8
                    text: entranceGroup.nameOf(entranceGroup.shownId)
                          + (entranceGroup.shownId === entranceGroup.chosen || (entranceGroup.shownId === "hello" && entranceGroup.chosen === "")
                             ? " · " + qsTr("In use") : "")
                }

                C.TextLink {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !!entranceGroup.shownTile && !entranceGroup.shownTile.owned && entranceGroup.shownTile.sold !== false
                    text: qsTr("Get it on Ko-fi")
                    iconName: "link"
                    onClicked: Qt.openUrlExternally(Chiaki.entrances ? Chiaki.entrances.shop(entranceGroup.shownId) : "https://ko-fi.com/crypto90/shop")
                }
            }
        }

        Flow {
            id: entranceGrid
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 10
            Layout.bottomMargin: 8
            spacing: 10
            /** Pop in, then the apps' own and the looks' own one can wear: {id, owned, sold, look, kofi}. */
            readonly property var tiles: [{ id: "hello", owned: true, sold: true }].concat(page.skins ? page.skins.entrances : [])

            Repeater {
                model: entranceGrid.tiles

                QQC.AbstractButton {
                    id: entranceTile
                    required property var modelData
                    readonly property bool chosen: modelData.id === "hello" ? entranceGroup.chosen === "" : entranceGroup.chosen === modelData.id
                    readonly property string title: entranceGroup.nameOf(modelData.id)
                    readonly property string banner: Chiaki.entrances ? (Chiaki.entrances.revision, Chiaki.entrances.picture(modelData.id, "plate")) : ""
                    width: 132
                    height: 96
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: chosen
                    Accessible.name: title + (modelData.owned ? "" : ". " + qsTr("Not yours yet"))
                    QQC.ToolTip.visible: hovered && !modelData.owned
                    QQC.ToolTip.delay: 400
                    QQC.ToolTip.text: modelData.sold === false ? qsTr("Never sold: bring three friends to ControlTogether (Friends, Bring your friends)")
                                                               : qsTr("2 € on Ko-fi, or every entrance while you're a supporter")
                    // Under the pointer or the keyboard's focus: on the stage. One's own is put on; another is only tried
                    onHoveredChanged: if (hovered) entranceGroup.previewId = modelData.id
                    onActiveFocusChanged: if (activeFocus) entranceGroup.previewId = modelData.id
                    onClicked: {
                        entranceGroup.previewId = modelData.id;
                        entranceStage.at = 0;
                        if (modelData.owned && page.skins)
                            page.skins.setEntrance(modelData.id === "hello" ? "" : modelData.id);
                    }

                    background: Rectangle {
                        radius: 14
                        color: entranceTile.chosen ? Qt.rgba(1, 1, 1, 0.08) : entranceTile.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
                        border.width: entranceTile.chosen || entranceTile.visualFocus ? 2 : 0
                        border.color: C.Theme.focus
                    }

                    contentItem: Item {
                        // The entrance's banner, as small as a tile takes it
                        Item {
                            id: bannerBox
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 12
                            width: 112
                            height: 34
                            opacity: entranceTile.modelData.owned ? 1 : 0.55

                            Rectangle {
                                anchors.fill: parent
                                visible: entranceTile.banner === ""
                                radius: 8
                                color: Entrance.entranceOf(entranceTile.modelData.id).color || "#8c52ff"
                                opacity: 0.35
                            }

                            Image {
                                anchors.fill: parent
                                visible: entranceTile.banner !== ""
                                source: entranceTile.banner
                                sourceSize.width: 224
                                sourceSize.height: 68
                                fillMode: Image.PreserveAspectFit
                                smooth: entranceTile.modelData.id !== "pixel"
                                asynchronous: true
                            }
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 54
                            width: parent.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            font.weight: Font.ExtraBold
                            color: C.Theme.text
                            opacity: entranceTile.modelData.owned ? 1 : 0.55
                            text: entranceTile.title
                        }

                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 74
                            spacing: 3

                            C.Icon {
                                visible: !entranceTile.modelData.owned || entranceTile.chosen
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: entranceTile.chosen ? "check" : "lock"
                                size: 11
                                color: entranceTile.chosen ? C.Theme.focus : C.Theme.textDim
                            }

                            Text {
                                textFormat: Text.PlainText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                color: entranceTile.chosen ? C.Theme.focus : C.Theme.textDim
                                text: entranceTile.chosen ? qsTr("In use") : entranceTile.modelData.owned ? qsTr("Use")
                                      : entranceTile.modelData.sold === false ? qsTr("Bring 3 friends") : qsTr("2 € · Ko-fi")
                            }
                        }
                    }

                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }
        }
    }
}
