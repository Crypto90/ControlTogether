import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC
import QtQuick.Window

import org.streetpea.chiaking

import "../controls" as C
import "../controls/nameplates.mjs" as Plates
import "../controls/entrancemotion.js" as Entrance
import "../controls/emotemotion.js" as Motion
import "../controls/pieces.js" as Pieces

// Your style (docs/emotes.md, docs/entrances.md, docs/controller-skins.md "Nameplates"): how you show up to your friends and in every session, apart from your
// controller (Controller skins) and your stream (Stream scenes): a nameplate round your picture and in your
// name, how you arrive when you come into a session, and your emotes with how you send them. Each shows
// what is yours to choose; the others are in the shop.
C.SettingsPage {
    id: page
    title: qsTr("Your style")
    description: qsTr("How you show up to your friends and in every session: a nameplate round your picture and your name, how you arrive, and your emotes.")

    readonly property QtObject skins: Chiaki.skins
    /** Opened in front of the game (StreamSettingsWindow, from the stream menu's React). */
    property bool inSession: false
    readonly property bool supporter: skins ? skins.supporter : false

    // The stages play only while one sees the page (as Controller skins' stage): SettingsView switches off the
    // pages not shown (enabled), and the main window's own scene is drawn offscreen (Chiaki.window.quickWindow)
    readonly property bool onScreen: {
        const w = page.Window.window;
        if (!w)
            return false;
        if (w.visible)
            return true;
        const app = Chiaki.window;
        return !!app && w === app.quickWindow && app.visible && app.visibility !== Window.Minimized;
    }

    Component.onCompleted: {
        if (page.skins)
            page.skins.refresh();
        for (let p = page.parent; p; p = p.parent) {
            if (p.contentItem !== undefined && p.contentY !== undefined && p.flickableDirection !== undefined) {
                page.flick = p;
                break;
            }
        }
    }

    /** Whether a piece may sound when asked: the emote sounds on (below). */
    readonly property bool soundsOn: !!Chiaki.alerts && !!Chiaki.alerts.hearEmote && Chiaki.settings.coplayEmoteSounds
    function stopHearing() {
        if (Chiaki.alerts && Chiaki.alerts.stopHearing)
            Chiaki.alerts.stopHearing();
    }
    // A sound asked for here stops as the page goes
    onOnScreenChanged: if (!onScreen) stopHearing()
    onEnabledChanged: if (!enabled) stopHearing()
    Component.onDestruction: stopHearing()

    /** The settings' scrolling area the page stands in: its stages play only while they show in it. */
    property Flickable flick: null
    /** Whether `item` shows in the scrolling area now (again as it scrolls). */
    function shows(item) {
        const f = page.flick;
        if (!f || !item)
            return true;
        f.contentY;
        f.height;
        f.contentHeight;
        const p = item.mapToItem(f, 0, 0);
        return p.y + item.height > 0 && p.y < f.height;
    }

    /** The shop for oneself (Shop.qml, Main.showShop): a shelf, or one thing's page. */
    function shop(only, what) {
        if (typeof root !== "undefined" && root.showShop)
            root.showShop(only || "", what || "");
        else
            Qt.openUrlExternally("https://ko-fi.com/crypto90/shop");
    }

    /** For a link to another page: the settings window does it (SettingsView.openPage). */
    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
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

        // One's own: the others are in the shop. Made as they come on the screen (a supporter has every one)
        C.LazyGrid {
            id: plateGrid
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 4
            Layout.bottomMargin: 8
            Layout.preferredHeight: implicitHeight
            flick: page.flick
            spacing: 10
            cardWidth: 112
            cardHeight: 132
            readonly property string chosen: page.skins ? page.skins.plate : ""
            model: [{ id: "", owned: true }].concat((page.skins ? page.skins.plates : []).filter((p) => p.owned))

            delegate: QQC.AbstractButton {
                id: plateTile
                required property var modelData
                readonly property bool chosen: plateGrid.chosen === modelData.id
                readonly property var plate: {
                    if (page.skins)
                        Plates.addPlatesOf(page.skins.platesRevision, () => page.skins.servedPlates || []);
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

    // ---------------------------------------- the entrance: how one arrives over everybody's game picture
    C.SettingsGroup {
        id: entranceGroup
        title: qsTr("Entrance")
        note: qsTr("Seen by everybody already in a session when you come in: over their game picture, for a moment.")

        /** The looks' entrances that came as data (their style, colours, words), known to the motion before one plays. */
        readonly property var entranceData: Pieces.entrances(Chiaki.entrances)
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
                running: entranceStage.visible && page.enabled && page.onScreen && entranceStage.drawable && page.shows(entranceStage)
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
                    text: qsTr("In the shop")
                    iconName: "gift"
                    onClicked: page.shop("", "entrance:" + entranceGroup.shownId)
                }
            }
        }

        // Made as they come on the screen
        C.LazyGrid {
            id: entranceGrid
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 10
            Layout.bottomMargin: 8
            Layout.preferredHeight: implicitHeight
            flick: page.flick
            spacing: 10
            cardWidth: 132
            cardHeight: 96
            /** Pop in, then the apps' own and the looks' own one can wear: {id, owned, sold, look, kofi}. */
            readonly property var tiles: [{ id: "hello", owned: true, sold: true }].concat(page.skins ? page.skins.entrances : [])
            model: entranceGrid.tiles

            delegate: QQC.AbstractButton {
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
                // chosen (or tried): it arrives on the stage once more, with its sound (never on the pointer alone)
                onClicked: {
                    entranceGroup.previewId = modelData.id;
                    entranceStage.at = 0;
                    if (page.soundsOn)
                        Chiaki.alerts.hearEntrance(modelData.id, false);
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

                        Image {
                            id: bannerImage
                            anchors.fill: parent
                            visible: entranceTile.banner !== ""
                            source: entranceTile.banner
                            sourceSize.width: 224
                            sourceSize.height: 68
                            fillMode: Image.PreserveAspectFit
                            smooth: entranceTile.modelData.id !== "pixel"
                            asynchronous: true
                        }

                        // Until its drawing is here: a quiet placeholder (no box in the entrance's colour)
                        C.Shimmer {
                            anchors.fill: parent
                            radius: 8
                            waiting: bannerImage.status !== Image.Ready && !bannerWait.done
                            Timer {
                                id: bannerWait
                                property bool done: false
                                // a tile reused for another entrance waits for its banner anew
                                readonly property string banner: entranceTile.banner
                                onBannerChanged: done = false
                                interval: 15000
                                running: bannerImage.status !== Image.Ready
                                onTriggered: done = true
                            }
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

    // ---------------------------------------- the emotes: the pack one sends, its sounds, from the controller
    C.SettingsGroup {
        id: emoteGroup
        title: qsTr("Emotes")
        note: qsTr("Everybody in your session sees an emote at your name and over their game picture, and hears it.")

        /** The packs the looks server lists, and of them one's own: the free pack first (a supporter has all but an earned one). */
        readonly property var listed: Chiaki.emotes ? Chiaki.emotes.packs || [] : []
        readonly property var ownIds: {
            // asked again when the supporter key, the proofs or the skins' list change
            const ownership = page.skins ? [page.skins.skins, page.skins.supporter] : [];
            const out = ["free"];
            for (const p of emoteGroup.listed) {
                if (p.id !== "free" && ownership.length > 0 && page.skins.emotePackOwned(p.id))
                    out.push(p.id);
            }
            return out;
        }
        /** The packs whose files are here: their emotes, names and colours. */
        readonly property var known: Pieces.packs(Chiaki.emotes)
        readonly property string chosen: emoteGroup.ownIds.indexOf(Chiaki.settings.coplayEmotePack) >= 0 ? Chiaki.settings.coplayEmotePack : "free"
        readonly property var chosenPack: emoteGroup.known.find((p) => p.id === emoteGroup.chosen) || null
        function nameOf(id) {
            const k = emoteGroup.known.find((p) => p.id === id);
            const l = emoteGroup.listed.find((p) => p.id === id);
            return k ? k.name : l ? l.name : id === "free" ? qsTr("Free") : id;
        }
        // One's own packs' files: asked for once each (they carry the pictures and the motion)
        onOwnIdsChanged: if (Chiaki.emotes) for (const id of emoteGroup.ownIds) if (id !== "free") Chiaki.emotes.want(id)
        Component.onCompleted: if (Chiaki.emotes) for (const id of emoteGroup.ownIds) if (id !== "free") Chiaki.emotes.want(id)

        C.SettingsRow {
            title: qsTr("Your emote pack")
            subtitle: qsTr("The eight emotes your keys 1 to 8 and your controller send. In a session you can change it under React in the stream menu too.")
            keywords: qsTr("emotes emote pack reactions react gg haha keys 1 to 8 wheel")
            textMinimum: 150
        }

        // The pack's eight on a stage, one after another playing (the one under the pointer at once), each with its key
        Rectangle {
            id: emoteStage
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 4
            Layout.preferredHeight: 132
            radius: 14
            gradient: Gradient {
                GradientStop { position: 0; color: "#1d1638" }
                GradientStop { position: 1; color: "#0b0916" }
            }
            Accessible.role: Accessible.Animation
            Accessible.name: qsTr("The emotes of %1").arg(emoteGroup.nameOf(emoteGroup.chosen))

            property real t: 0
            property int hoveredIndex: -1
            /** The pack just chosen: its eight with their sounds, once through. */
            property bool hearing: false
            property int heard: 0
            property int alive: -1
            function hearAll() {
                emoteStage.hoveredIndex = -1;
                emoteStage.t = 0;
                emoteStage.alive = -1;
                emoteStage.heard = 0;
                emoteStage.hearing = true;
            }
            /** One emote now with its sound (tapped). */
            function hearOne(index) {
                emoteStage.hearing = false;
                emoteStage.hoveredIndex = index;
                emoteStage.t = 0;
                const pack = emoteGroup.chosenPack;
                if (page.soundsOn && pack && pack.emotes[index])
                    Chiaki.alerts.hearEmote(emoteGroup.chosen, pack.emotes[index].id, false);
            }
            Timer {
                interval: 33
                repeat: true
                running: emoteStage.visible && page.enabled && page.onScreen && !!emoteGroup.chosenPack && page.shows(emoteStage)
                onTriggered: {
                    emoteStage.t += 0.033;
                    if (!emoteStage.hearing)
                        return;
                    const pack = emoteGroup.chosenPack;
                    const n = pack ? pack.emotes.length : 0;
                    const now = n ? Math.floor(emoteStage.t / 1.3) % n : -1;
                    if (now === emoteStage.alive)
                        return;
                    emoteStage.alive = now;
                    // once through, then quiet again
                    if (emoteStage.heard >= n || !page.soundsOn) {
                        emoteStage.hearing = false;
                        return;
                    }
                    emoteStage.heard++;
                    Chiaki.alerts.hearEmote(emoteGroup.chosen, pack.emotes[now].id, false);
                }
                onRunningChanged: if (!running) emoteStage.hearing = false
            }

            Row {
                id: emoteRow
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -6
                readonly property int count: emoteGroup.chosenPack ? emoteGroup.chosenPack.emotes.length : 0
                readonly property real cell: Math.min(76, (emoteStage.width - 28) / Math.max(1, emoteRow.count))
                Repeater {
                    model: emoteGroup.chosenPack ? emoteGroup.chosenPack.emotes : []

                    Item {
                        id: emoteCell
                        required property var modelData
                        required property int index
                        readonly property bool alive: emoteStage.hoveredIndex >= 0 ? emoteStage.hoveredIndex === index
                                                                                   : Math.floor(emoteStage.t / 1.3) % Math.max(1, emoteRow.count) === index
                        width: emoteRow.cell
                        height: emoteRow.cell + 22

                        C.EmoteView {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: emoteRow.cell * 0.78
                            pack: emoteGroup.chosen
                            emote: emoteCell.modelData.id
                            seed: emoteCell.index
                            elapsed: emoteCell.alive ? emoteStage.t % 1.3 : -1
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            color: C.Theme.textDim
                            text: String(emoteCell.index + 1)
                        }

                        HoverHandler {
                            cursorShape: Qt.PointingHandCursor
                            onHoveredChanged: {
                                if (emoteStage.hearing)
                                    return;
                                if (hovered) {
                                    emoteStage.hoveredIndex = emoteCell.index;
                                    emoteStage.t = 0;
                                } else if (emoteStage.hoveredIndex === emoteCell.index) {
                                    emoteStage.hoveredIndex = -1;
                                }
                            }
                        }
                        // a tap: this one, with its sound (the pointer alone plays it quiet)
                        TapHandler {
                            onTapped: emoteStage.hearOne(emoteCell.index)
                        }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: !emoteGroup.chosenPack
                textFormat: Text.PlainText
                font.pixelSize: 13
                color: C.Theme.textDim
                text: qsTr("%1 is on its way…").arg(emoteGroup.nameOf(emoteGroup.chosen))
            }
        }

        // One's own packs, each by three of its emotes, then More packs; the others are in the shop. Made as they come on
        // the screen
        C.LazyGrid {
            id: packGrid
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 10
            Layout.bottomMargin: 4
            Layout.preferredHeight: implicitHeight
            flick: page.flick
            spacing: 10
            cardWidth: 132
            cardHeight: 96
            model: emoteGroup.ownIds.concat(["+more"])

            delegate: Item {
                id: packCell
                required property string modelData
                width: 132
                height: 96

                Loader {
                    anchors.fill: parent
                    active: packCell.modelData !== "+more"
                    sourceComponent: QQC.AbstractButton {
                        id: packTile
                        readonly property string modelData: packCell.modelData
                        readonly property bool chosen: emoteGroup.chosen === modelData
                        readonly property var pack: emoteGroup.known.find((p) => p.id === packTile.modelData) || null
                        width: 132
                        height: 96
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.role: Accessible.RadioButton
                        Accessible.checked: chosen
                        Accessible.name: emoteGroup.nameOf(modelData)
                        // chosen: its eight play once through with their sounds
                        onClicked: {
                            Chiaki.settings.coplayEmotePack = modelData;
                            emoteStage.hearAll();
                        }

                        background: Rectangle {
                            radius: 14
                            color: packTile.chosen ? Qt.rgba(1, 1, 1, 0.08) : packTile.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
                            border.width: packTile.chosen || packTile.visualFocus ? 2 : 0
                            border.color: C.Theme.focus
                        }

                        contentItem: Item {
                            // Three of its emotes, the middle one in front
                            Row {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 8
                                spacing: -8
                                Repeater {
                                    model: packTile.pack ? packTile.pack.emotes.slice(0, 3) : []
                                    Image {
                                        required property var modelData
                                        required property int index
                                        width: index === 1 ? 44 : 36
                                        height: width
                                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                                        z: index === 1 ? 1 : 0
                                        rotation: index === 0 ? -10 : index === 2 ? 10 : 0
                                        fillMode: Image.PreserveAspectFit
                                        smooth: true
                                        sourceSize.width: 96
                                        source: packTile.modelData === "free" ? "qrc:/emotes/free/" + modelData.id + ".svg"
                                                : Chiaki.emotes ? (Chiaki.emotes.revision, Chiaki.emotes.picture(packTile.modelData, modelData.id)) : ""
                                    }
                                }
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 56
                                width: parent.width - 8
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                font.pixelSize: 13
                                font.weight: Font.ExtraBold
                                color: C.Theme.text
                                text: emoteGroup.nameOf(packTile.modelData)
                            }

                            Row {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 76
                                spacing: 3

                                C.Icon {
                                    visible: packTile.chosen
                                    anchors.verticalCenter: parent.verticalCenter
                                    iconName: "check"
                                    size: 11
                                    color: C.Theme.focus
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    color: packTile.chosen ? C.Theme.focus : C.Theme.textDim
                                    text: packTile.chosen ? qsTr("In use") : qsTr("Use")
                                }
                            }
                        }

                        HoverHandler {
                            cursorShape: Qt.PointingHandCursor
                        }
                    }
                }

                // More packs: the shop's emote packs
                Loader {
                    anchors.fill: parent
                    active: packCell.modelData === "+more"
                    sourceComponent: QQC.AbstractButton {
                        id: morePacks
                        width: 132
                        height: 96
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: qsTr("More emote packs in the shop")
                        onClicked: page.shop("emotes", "")

                        background: Rectangle {
                            radius: 14
                            color: morePacks.hovered ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(1, 1, 1, 0.025)
                            border.width: 1
                            border.color: morePacks.visualFocus ? C.Theme.focus : C.Theme.line
                        }

                        contentItem: Item {
                            C.Icon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 18
                                iconName: "gift"
                                size: 26
                                color: C.Theme.textSoft
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 56
                                textFormat: Text.PlainText
                                font.pixelSize: 13
                                font.weight: Font.ExtraBold
                                color: C.Theme.text
                                text: qsTr("More packs")
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 76
                                textFormat: Text.PlainText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                color: C.Theme.textDim
                                text: qsTr("In the shop")
                            }
                        }

                        HoverHandler {
                            cursorShape: Qt.PointingHandCursor
                        }
                    }
                }
            }
        }

        C.SettingsRow {
            title: qsTr("Emote sounds")
            subtitle: qsTr("Hear the emotes and the entrances in a session, yours and everybody's. Off, they only show.")
            keywords: qsTr("emote sounds entrance sounds quiet mute reactions")
            textMinimum: 150
            switchItem: emoteSounds

            C.Toggle {
                id: emoteSounds
                Accessible.name: qsTr("Emote sounds")
                checked: Chiaki.settings.coplayEmoteSounds
                onToggled: Chiaki.settings.coplayEmoteSounds = checked
            }
        }

        C.SettingsRow {
            title: qsTr("Emotes from your controller")
            subtitle: qsTr("Hold Create (Share or View) and press the D-pad for 1 to 4 or a face button for 5 to 8; L1 and R1 change the pack. Create on its own still goes to the game.")
            keywords: qsTr("emotes controller create share view hold d-pad face buttons wheel combo")
            textMinimum: 150
            switchItem: emoteCombo

            C.Toggle {
                id: emoteCombo
                Accessible.name: qsTr("Emotes from your controller")
                checked: Chiaki.settings.coplayEmoteCombo
                onToggled: Chiaki.settings.coplayEmoteCombo = checked
            }
        }
    }
}
