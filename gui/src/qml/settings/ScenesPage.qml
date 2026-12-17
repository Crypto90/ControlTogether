import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C
import ".." as App

// Stream scenes: Starting soon, Lobby, Be right back, Play with us, Technical difficulties
// and Thanks for watching. Chosen in the stream menu (Scenes); shown in the app's own live
// stream and, for OBS, as browser sources of the overlay server. Here: what the player
// fills in once, the texts, and the addresses for OBS. Everything lives in Chiaki.scenes.
C.SettingsPage {
    id: page
    title: qsTr("Stream scenes")
    description: qsTr("Pictures for your stream that are not the game: starting soon, a lobby with everybody's webcams, be right back, play with us, technical difficulties and thanks for watching. Pick one in the stream menu under Scenes; the app fills in the players, the game and the room.")

    readonly property var scenes: Chiaki.scenes
    readonly property var values: scenes ? scenes.values : ({})
    readonly property var urls: scenes && Chiaki.overlayUrl ? scenes.obsUrls() : ({})
    readonly property bool vulkan: Chiaki.window.runtimeRendererBackend !== 1

    function set(key, value) {
        scenes.set(key, value);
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

    /** One text of a scene: a field that saves when you leave it. */
    component TextRow: C.SettingsRow {
        id: textRow
        property string key
        textMinimum: 200

        C.Field {
            Layout.preferredWidth: 380
            Layout.fillWidth: true
            Accessible.name: textRow.title
            text: page.values[textRow.key] || ""
            onEditingFinished: page.set(textRow.key, text)
        }
    }


    // ---------------------------------------- the look of the week (Chiaki.scenes.storeLooks, nextLook)

    /** The project's looks by id, for the installed ones: their day, whether they are new, their colour. */
    /** The shop for oneself (Shop.qml, Main.showShop): a shelf, or one thing's page. */
    function shop(only, what) {
        if (typeof root !== "undefined" && root.showShop)
            root.showShop(only || "", what || "");
        else
            Qt.openUrlExternally("https://ko-fi.com/crypto90/shop");
    }

    readonly property var storeLooks: scenes ? scenes.storeLooks : []
    readonly property var storeById: {
        const byId = {};
        for (const l of storeLooks)
            byId[l.id] = l;
        return byId;
    }
    readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
    /** The looks with a controller skin of their own (the skins page's list, as last fetched): sold with it for 5 €. */
    readonly property var lookSkins: {
        const out = {};
        for (const s of (Chiaki.skins ? Chiaki.skins.skins : []))
            if (s.family === "look" && s.look)
                out[s.look] = s;
        return out;
    }
    /** Next week's look: its day, hint and tease only (LiveScenes::nextLook). */
    readonly property var nextLook: scenes ? (scenes.nextLook || {}) : ({})
    readonly property bool hasNext: !!nextLook.from
    /** A supporter's new looks install by themselves: next week's comes by itself. */
    readonly property bool comesByItself: supporter && Chiaki.settings.looksAutoInstall
    /** The yellow of what is still to come. */
    readonly property color soon: "#ffe04a"

    /** Dark letters on a light colour, white ones on a dark colour. */
    function inkOn(c) {
        return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b > 0.55 ? "#1d0e05" : "#ffffff";
    }

    /** "New this week": on a look of the project while it is new, on an installed one until it is chosen. */
    component NewRibbon: Rectangle {
        id: ribbon
        property color accent: C.Theme.focus
        readonly property color fill: Qt.tint(accent, Qt.rgba(1, 1, 1, 0.25))
        x: 10
        y: 10
        width: ribbonRow.implicitWidth + 17
        height: 22
        radius: 8
        color: fill

        Row {
            id: ribbonRow
            anchors.centerIn: parent
            spacing: 5

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 6
                height: 6
                radius: 3
                color: page.inkOn(ribbon.fill)
                opacity: 0.55
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                font.pixelSize: 11
                font.weight: Font.ExtraBold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 0.6
                color: page.inkOn(ribbon.fill)
                text: qsTr("New this week")
            }
        }
    }

    /** A soft glow in the look's colour around a card that is new. */
    component NewGlow: Item {
        id: glow
        property color accent: C.Theme.focus
        anchors.fill: parent
        z: -2

        Rectangle {
            id: glowShape
            anchors.fill: parent
            anchors.margins: 3
            radius: 14
            color: glow.accent
            visible: false
            layer.enabled: true
        }

        MultiEffect {
            anchors.fill: glowShape
            source: glowShape
            blurEnabled: true
            blurMax: 24
            blur: 1.0
            opacity: 0.75
        }
    }

    /** The second line of a card: the day (dim) and what it says next to it. */
    component DayLine: Row {
        id: dayLine
        property string day
        property string text
        property color color: C.Theme.focus
        spacing: 0

        Text {
            id: dayText
            visible: dayLine.day.length > 0
            textFormat: Text.PlainText
            font.pixelSize: 11
            font.weight: Font.DemiBold
            color: Qt.rgba(1, 1, 1, 0.72)
            text: dayLine.day + " · "
        }

        Text {
            width: dayLine.width - (dayText.visible ? dayText.implicitWidth : 0)
            elide: Text.ElideRight
            textFormat: Text.PlainText
            font.pixelSize: 11
            font.weight: Font.Bold
            color: dayLine.color
            text: dayLine.text
        }
    }

    /** A look installed here (or the app's own): a click uses it. */
    component LookCard: QQC.AbstractButton {
        id: lookCard
        required property var modelData
        /** Came with a membership, and no valid supporter key is set: listed, but it cannot be chosen. */
        readonly property bool locked: !!modelData.locked
        readonly property bool chosen: (page.scenes ? page.scenes.look : "") === modelData.id
        /** As the project's list knows it: its day, new or not, its own item on Ko-fi. */
        readonly property var store: page.storeById[modelData.id] || ({})
        /** New this week and never chosen here. */
        readonly property bool fresh: !!store.ribbon && !locked && !chosen
        readonly property color accent: store.accent || (modelData.colors || {}).accent || C.Theme.focus
        /** Its own item on Ko-fi, as the project's list knows it; else the shop. */
        readonly property string shopUrl: store.shopUrl || "https://ko-fi.com/crypto90/shop"
        width: 200
        height: 150
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.RadioButton
        Accessible.checked: chosen
        Accessible.name: lookCard.fresh ? modelData.name + ". " + qsTr("New this week") : modelData.name
        Accessible.description: locked ? lockLine.text : lookCard.fresh ? qsTr("Not tried yet") : ""
        onClicked: if (!locked) page.scenes.setLook(modelData.id)

        NewGlow {
            visible: lookCard.fresh
            accent: lookCard.accent
        }

        background: Rectangle {
            radius: 14
            color: lookCard.modelData.colors.ground || "#0c0a1d"
            border.width: lookCard.chosen ? 3 : lookCard.fresh || lookCard.visualFocus ? 2 : 1
            border.color: lookCard.chosen || lookCard.visualFocus ? C.Theme.focus : lookCard.fresh ? lookCard.accent : C.Theme.lineStrong
            clip: true

            Image {
                anchors.fill: parent
                anchors.margins: 3
                visible: (lookCard.modelData.preview || "").length > 0
                source: lookCard.modelData.previewUrl || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                opacity: lookCard.locked ? 0.3 : 1
            }

            // Without a picture: its colours
            Row {
                visible: !(lookCard.modelData.preview || "").length
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -18
                opacity: lookCard.locked ? 0.3 : 1
                spacing: 8

                Repeater {
                    model: ["accent", "accent2", "ink"]

                    Rectangle {
                        required property string modelData
                        width: 26
                        height: 26
                        radius: 13
                        color: lookCard.modelData.colors[modelData] || "#ffffff"
                    }
                }
            }
        }

        contentItem: Item {
            NewRibbon {
                visible: lookCard.fresh
                accent: lookCard.accent
            }

            Rectangle {
                visible: !lookCard.locked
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
                    width: parent.width - 20 - (removeLook.visible ? removeLook.width + 4 : 0)
                    spacing: 1

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: "#ffffff"
                        text: lookCard.modelData.name
                    }

                    // In use; new and not tried yet, with its day; or who made it
                    DayLine {
                        width: parent.width
                        day: lookCard.fresh && !lookCard.chosen ? (lookCard.store.day || "") : ""
                        color: lookCard.chosen || lookCard.fresh ? C.Theme.focus : C.Theme.textSoft
                        text: lookCard.chosen ? qsTr("In use") : lookCard.fresh ? qsTr("Not tried yet") : (lookCard.modelData.author || "")
                    }
                }

                C.IconButton {
                    id: removeLook
                    visible: lookCard.modelData.id.length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    small: true
                    iconName: "trash"
                    tip: qsTr("Remove this look")
                    onClicked: page.scenes.removeLook(lookCard.modelData.id)
                }
            }

            // Locked: a lock, why in plain words, and the look's own item on Ko-fi
            Rectangle {
                visible: lookCard.locked
                anchors.fill: parent
                anchors.margins: 3
                radius: 11
                color: Qt.rgba(0, 0, 0, 0.55)

                Row {
                    id: lockTitle
                    x: 10
                    y: 10
                    width: parent.width - 20
                    spacing: 6

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "lock"
                        size: 14
                        color: "#ffffff"
                    }

                    Text {
                        width: parent.width - 20
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: "#ffffff"
                        text: lookCard.modelData.name
                    }
                }

                Text {
                    id: lockLine
                    x: 10
                    width: parent.width - 20
                    anchors.top: lockTitle.bottom
                    anchors.topMargin: 4
                    anchors.bottom: lockActions.top
                    anchors.bottomMargin: 4
                    wrapMode: Text.WordWrap
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.pixelSize: 11
                    color: "#d9d5f2"
                    text: qsTr("Included while you're a supporter. Renew your membership on Ko-fi, or buy this look on its own.")
                }

                Item {
                    id: lockActions
                    x: 7
                    width: parent.width - 14
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 7
                    height: buyLook.implicitHeight

                    C.PillButton {
                        id: buyLook
                        small: true
                        iconName: "external"
                        text: qsTr("3 € on Ko-fi")
                        onClicked: page.shop("", "look:" + lookCard.modelData.id)
                    }

                    C.IconButton {
                        anchors.right: parent.right
                        small: true
                        iconName: "trash"
                        tip: qsTr("Remove this look")
                        onClicked: page.scenes.removeLook(lookCard.modelData.id)
                    }
                }
            }
        }
    }

    /** One of the project's looks not here yet (or newer): Install, Update, or its item on Ko-fi. */
    component StoreCard: QQC.AbstractButton {
        id: storeCard
        required property var modelData
        /** Installed here with the membership, and no valid supporter key: no Update, only Ko-fi. */
        readonly property bool locked: !!storeCard.modelData.locked
        /** Earned with friends, never sold (Kindred, Bring your friends): not a supporter's, no Ko-fi. */
        readonly property bool earned: !!storeCard.modelData.earned
        // A supporter has every look but an earned one; a buyer the ones a code redeemed here covers
        readonly property bool owned: (page.supporter && !storeCard.locked && !storeCard.earned) || !!storeCard.modelData.owned
        readonly property string actionText: storeCard.modelData.busy ? qsTr("Installing…")
            : !storeCard.owned ? (storeCard.earned ? qsTr("Bring 3 friends") : qsTr("3 € on Ko-fi"))
            : storeCard.modelData.update ? qsTr("Update") : qsTr("Install")
        /** New this week: the ribbon and a glow in its colour. */
        readonly property bool fresh: !!storeCard.modelData.isNew
        readonly property color accent: storeCard.modelData.accent || C.Theme.focus
        /** Its controller skin, if it has one: its item on Ko-fi sells both together for 5 €. */
        readonly property var skin: page.lookSkins[storeCard.modelData.id] || null
        readonly property bool withSkin: !storeCard.owned && !!storeCard.skin && !storeCard.skin.owned
        width: 200
        height: 150
        enabled: !storeCard.modelData.busy
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        Accessible.name: storeCard.modelData.name + ". " + (storeCard.fresh ? qsTr("New this week") + ". " : "")
                         + (storeCard.modelData.day ? storeCard.modelData.day + ". " : "") + storeCard.actionText
        Accessible.description: (storeCard.locked ? qsTr("Included while you're a supporter. Renew your membership on Ko-fi, or buy this look on its own.") + " " : "")
                                + (storeCard.withSkin ? qsTr("Or 5 € together with its controller skin %1.").arg(storeCard.skin.name) : "")
        onClicked: {
            if (storeCard.owned)
                page.scenes.installStoreLook(storeCard.modelData.id);
            else if (!storeCard.earned)
                page.shop("", "look:" + storeCard.modelData.id);
        }

        NewGlow {
            visible: storeCard.fresh
            accent: storeCard.accent
        }

        background: Rectangle {
            radius: 14
            color: C.Theme.card
            border.width: storeCard.visualFocus || storeCard.fresh ? 2 : 1
            border.color: storeCard.visualFocus || storeCard.hovered ? C.Theme.focus : storeCard.fresh ? storeCard.accent : C.Theme.lineStrong
            clip: true

            Image {
                anchors.fill: parent
                anchors.margins: 3
                visible: (storeCard.modelData.previewUrl || "").length > 0
                source: storeCard.modelData.previewUrl || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                opacity: storeCard.modelData.busy || storeCard.locked ? 0.5 : 1
            }
        }

        contentItem: Item {
            NewRibbon {
                visible: storeCard.fresh
                accent: storeCard.accent
            }

            // With its controller skin: the same item, 5 € for both (the buyer picks it on Ko-fi)
            Rectangle {
                visible: storeCard.withSkin
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.bottom: storeBar.top
                anchors.bottomMargin: 6
                width: withSkinRow.implicitWidth + 16
                height: 22
                radius: 8
                color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.82)
                border.width: 1
                border.color: Qt.rgba(1, 179 / 255, 212 / 255, 0.55)

                Row {
                    id: withSkinRow
                    anchors.centerIn: parent
                    spacing: 5

                    C.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "gamepad"
                        size: 12
                        color: "#ffb3d4"
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        color: "#ffffff"
                        text: qsTr("With its skin 5 €")
                    }
                }
            }

            Rectangle {
                id: storeBar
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
                        text: storeCard.modelData.name
                    }

                    Row {
                        width: parent.width
                        spacing: 4

                        // Locked: it came with the membership, as the installed one above says
                        C.Icon {
                            visible: storeCard.locked
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: "lock"
                            size: 12
                            color: "#ffb3d4"
                        }

                        // Its day, and what a click does
                        DayLine {
                            width: parent.width - (storeCard.locked ? 16 : 0)
                            day: storeCard.modelData.day || ""
                            color: storeCard.owned ? C.Theme.focus : "#ffb3d4"
                            text: storeCard.actionText
                        }
                    }
                }
            }
        }
    }

    /**
     * Next week's look, ahead of its day: its tease blurred, a "?" and its hint, and when it comes.
     * Nothing to click: the server keeps its name and pictures until that day.
     */
    component TeaserCard: Item {
        id: teaser
        readonly property bool hasTease: (page.nextLook.tease || "").length > 0
        width: 200
        height: 150
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("Next week's look, %1, %2. A hint: %3").arg(page.nextLook.date || "")
                         .arg(page.comesByItself ? qsTr("comes by itself") : (page.nextLook.when || "")).arg(page.nextLook.hint || "")

        // The picture: the tease blurred, or the app's colours without one
        Item {
            id: art
            anchors.fill: parent
            anchors.margins: 3
            layer.enabled: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: artMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#2a1d5c" }
                    GradientStop { position: 1.0; color: "#0f0c22" }
                }
            }

            Rectangle {
                visible: !teaser.hasTease
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(140 / 255, 82 / 255, 1, 0.30) }
                    GradientStop { position: 1.0; color: Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.18) }
                }
            }

            Image {
                id: teaseImage
                anchors.fill: parent
                visible: false
                source: page.nextLook.tease || ""
                fillMode: Image.Stretch
                smooth: true
            }

            MultiEffect {
                anchors.fill: parent
                visible: teaser.hasTease
                source: teaseImage
                scale: 1.18
                blurEnabled: true
                blurMax: 32
                blur: 1.0
                saturation: 0.2
                brightness: -0.04
            }

            // A soft veil, darker in the middle where the hint is
            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.16)
            }

            Rectangle {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -10
                width: parent.width * 0.85
                height: parent.height * 0.6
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
            id: artMask
            anchors.fill: art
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
                PathLine { x: teaser.width - 14.5; y: 0.5 }
                PathArc { x: teaser.width - 0.5; y: 14.5; radiusX: 14; radiusY: 14 }
                PathLine { x: teaser.width - 0.5; y: teaser.height - 14.5 }
                PathArc { x: teaser.width - 14.5; y: teaser.height - 0.5; radiusX: 14; radiusY: 14 }
                PathLine { x: 14.5; y: teaser.height - 0.5 }
                PathArc { x: 0.5; y: teaser.height - 14.5; radiusX: 14; radiusY: 14 }
                PathLine { x: 0.5; y: 14.5 }
                PathArc { x: 14.5; y: 0.5; radiusX: 14; radiusY: 14 }
            }
        }

        // "Coming Friday": the weekday it comes out, in the user's language
        Rectangle {
            x: 10
            y: 10
            width: soonRow.implicitWidth + 18
            height: 22
            radius: 8
            color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.8)
            border.width: 1
            border.color: Qt.rgba(1, 224 / 255, 74 / 255, 0.6)

            Row {
                id: soonRow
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
                    text: qsTr("Coming %1").arg(page.nextLook.weekday || "")
                }
            }
        }

        // The clue: a question mark and the hint
        Column {
            x: 14
            y: 38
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
                text: "“" + (page.nextLook.hint || "") + "”"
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
                    text: qsTr("Next week's look")
                }

                DayLine {
                    width: parent.width
                    day: page.nextLook.day || ""
                    color: page.soon
                    text: page.comesByItself ? qsTr("comes by itself") : (page.nextLook.when || "")
                }
            }
        }
    }

    // ------------------------------------------------ filled in once

    C.SettingsGroup {
        title: qsTr("Filled in once")

        C.SettingsRow {
            title: qsTr("Your channel")
            subtitle: qsTr("Shown as twitch.tv/… on Starting soon and Thanks for watching. Leave it empty to show none.")
            keywords: qsTr("twitch channel name follow")
            textMinimum: 200

            C.Field {
                Layout.preferredWidth: 260
                Accessible.name: qsTr("Your channel")
                hint: qsTr("channel name")
                text: page.values.channel || ""
                onEditingFinished: page.set("channel", text.trim())
            }
        }

        C.SettingsRow {
            title: qsTr("Next stream")
            subtitle: qsTr("On Thanks for watching, for example “Friday, 8 pm”. Leave it empty to show none.")
            keywords: qsTr("schedule next time date")
            textMinimum: 200

            C.Field {
                Layout.preferredWidth: 260
                Accessible.name: qsTr("Next stream")
                hint: qsTr("Friday, 8 pm")
                text: page.values.next_stream || ""
                onEditingFinished: page.set("next_stream", text.trim())
            }
        }

        C.SettingsRow {
            title: qsTr("Countdown")
            subtitle: qsTr("Starting soon counts down from here when you pick it.")
            keywords: qsTr("timer minutes starting soon")
            textMinimum: 200

            C.ValueSlider {
                Layout.preferredWidth: 190
                valueWidth: 64
                Accessible.name: qsTr("Countdown")
                from: 1
                to: 30
                stepSize: 1
                snapMode: QQC.Slider.SnapAlways
                value: page.values.countdown_minutes || 5
                valueText: qsTr("%1 min").arg(Math.round(value))
                onMoved: page.set("countdown_minutes", Math.round(value))
            }
        }

        C.SettingsRow {
            title: qsTr("Break")
            subtitle: qsTr("Be right back says “back in about … min” from here.")
            keywords: qsTr("pause minutes be right back brb")
            textMinimum: 200

            C.ValueSlider {
                Layout.preferredWidth: 190
                valueWidth: 64
                Accessible.name: qsTr("Break")
                from: 1
                to: 30
                stepSize: 1
                snapMode: QQC.Slider.SnapAlways
                value: page.values.break_minutes || 5
                valueText: qsTr("%1 min").arg(Math.round(value))
                onMoved: page.set("break_minutes", Math.round(value))
            }
        }
    }

    // ------------------------------------------------ showing them

    // ---------------------------------------- the look: the app's own, or an installed look pack
    C.SettingsGroup {
        id: lookGroup
        title: qsTr("Look")
        note: qsTr("Colours, a background and music of their own, in your stream and in OBS alike.")
        /** Why the last look could not be installed; empty when it could. */
        property string problem: ""

        // The look in use on a stage, its whole set (LookSetStage.qml): its scenes live, its controller
        // skin, you with its nameplate and emotes, its entrance. The scenes go round by themselves, one
        // every few seconds, until one is picked under it. Made only while the page is shown
        // (SettingsView switches the others off)
        Item {
            id: sceneStage
            /** The scene on the stage. */
            property string scene: "starting"
            /** Picked by hand: it stays. */
            property bool held: false
            readonly property var list: (page.scenes ? page.scenes.scenes : []).filter((s) => s.id !== "game")
            /** The look in use: an installed one ({id, name, colors, …}), or null for the app's own. */
            readonly property var look: {
                const id = page.scenes ? page.scenes.look : "";
                const l = id ? (page.scenes.looks || []).find((x) => x.id === id) || null : null;
                return l ? Object.assign({ accent: (page.storeById[l.id] || {}).accent || (l.colors || {}).accent || "" }, l) : null;
            }
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 12
            implicitHeight: lookStage.height + 12 + chips.implicitHeight + (setPieces.visible ? 10 + setPieces.implicitHeight : 0)

            Timer {
                interval: 6000
                repeat: true
                running: !sceneStage.held && page.visible && page.enabled
                onTriggered: {
                    const ids = sceneStage.list.map((s) => s.id);
                    sceneStage.scene = ids[(ids.indexOf(sceneStage.scene) + 1) % ids.length] || "starting";
                }
            }

            App.LookSetStage {
                id: lookStage
                width: parent.width
                height: implicitHeight
                look: sceneStage.look
                live: true
                scene: sceneStage.scene
                active: page.visible && page.enabled
                status: sceneStage.look ? qsTr("%1 · in use").arg(sceneStage.look.name) : qsTr("ControlTogether · the app's own look")
            }

            // The six scenes: the one on the stage lit
            Flow {
                id: chips
                y: lookStage.height + 12
                width: parent.width
                spacing: 8

                Repeater {
                    model: sceneStage.list

                    C.ChipToggle {
                        required property var modelData
                        text: modelData.name
                        checked: sceneStage.scene === modelData.id
                        onClicked: {
                            sceneStage.scene = modelData.id;
                            sceneStage.held = true;
                            checked = Qt.binding(() => sceneStage.scene === modelData.id);
                        }
                    }
                }
            }

            App.LookSetPieces {
                id: setPieces
                y: chips.y + chips.implicitHeight + 10
                width: parent.width
                stage: lookStage
            }
        }

        // Use the whole set: the look's pieces that are one's own, in use at once (each stays changeable on
        // its own); those not one's own yet are named, and stay to buy
        C.SettingsRow {
            id: useSetRow
            readonly property var pieces: lookStage.setPieces
            readonly property var owned: pieces.filter((p) => p.owned)
            readonly property var notOwned: pieces.filter((p) => !p.owned)
            readonly property var toUse: owned.filter((p) => !p.inUse)
            /** The look as the project's list has it: its Ko-fi item (`kofi`, sold with each piece and as the full set), earned or not. */
            readonly property var listed: sceneStage.look ? (page.storeById[sceneStage.look.id] || {}) : ({})
            /** Earned with friends, never sold (Kindred): no Ko-fi, three friends brought. */
            readonly property bool earned: !!useSetRow.listed.earned
            /** What is missing can be bought: the look's own Ko-fi item (a look without one: no link). */
            readonly property bool buyable: useSetRow.notOwned.length > 0 && !useSetRow.earned && (useSetRow.listed.kofi || "").length > 0
            function names(list) {
                const n = list.map((p) => p.name);
                return n.length < 2 ? n.join("") : qsTr("%1 and %2").arg(n.slice(0, -1).join(", ")).arg(n[n.length - 1]);
            }
            visible: !!sceneStage.look && pieces.length > 0
            title: qsTr("Use the whole set")
            subtitle: !sceneStage.look ? ""
                      : useSetRow.owned.length === 0
                        ? qsTr("%1's %2 aren't yours yet: they come with the look's set.").arg(sceneStage.look.name).arg(useSetRow.names(useSetRow.pieces))
                        : qsTr("%1's %2 at once, with its look. Each stays changeable on its own.").arg(sceneStage.look.name).arg(useSetRow.names(useSetRow.pieces))
                          + (useSetRow.notOwned.length > 0 ? " " + qsTr("Not yours yet: the %1.").arg(useSetRow.names(useSetRow.notOwned)) : "")
                          + (useSetRow.notOwned.length > 0 && useSetRow.earned ? " " + qsTr("They're earned, never sold: bring 3 friends (Friends › Bring your friends).") : "")
            keywords: qsTr("whole set use all skin nameplate emotes entrance")
            textMinimum: 150

            // The look's Ko-fi item: the full set, or each missing piece on its own
            C.PillButton {
                visible: useSetRow.buyable
                small: true
                iconName: "external"
                text: qsTr("Get the full set")
                onClicked: Qt.openUrlExternally(useSetRow.listed.shopUrl || ("https://ko-fi.com/s/" + useSetRow.listed.kofi))
            }

            C.PillButton {
                small: true
                kind: useSetRow.toUse.length > 0 ? "primary" : "ghost"
                enabled: useSetRow.toUse.length > 0
                text: useSetRow.toUse.length > 0 ? qsTr("Use the set") : useSetRow.owned.length > 0 ? qsTr("In use") : qsTr("Not yours yet")
                onClicked: lookStage.useWholeSet()
            }
        }

        C.SettingsRow {
            id: looksRow
            /** The chosen look while it is locked (Chiaki.scenes.lockedLook): why the scenes show the app's own, said here only. */
            readonly property string lockedName: page.scenes && page.scenes.lockedLook ? (page.scenes.lockedLook.name || "") : ""
            title: qsTr("Looks")
            subtitle: lookGroup.problem.length > 0 ? lookGroup.problem
                      : looksRow.lockedName.length > 0
                        ? qsTr("Your scenes and alerts show the app's own look for now: “%1” came with your membership and needs a valid supporter key (Settings › Supporter). It comes back by itself once you're a supporter again.").arg(looksRow.lockedName)
                      : (Chiaki.settings.supporterStatus || {}).valid
                        ? qsTr("Packs come as one .psrptpack file each. As a supporter you install the project's looks right here, and a new one comes every week; they work while you're a supporter.")
                        : qsTr("Packs come as one .psrptpack file each. The project's looks are 3 € each on Ko-fi, or 5 € together with their controller skin, and stay yours for good, installed here with the code from the e-mail; or every one while you're a supporter.")
            keywords: qsTr("look theme pack skin colours background design psrptpack")
            textMinimum: 150

            C.PillButton {
                small: true
                iconName: "download"
                text: qsTr("Install a look…")
                onClicked: lookGroup.problem = page.scenes.installLook()
            }


        }

        Flow {
            id: installedFlow
            /** The installed looks that are new this week and never chosen: first, newest first. */
            readonly property var installed: page.scenes ? page.scenes.looks : []
            readonly property var fresh: installedFlow.installed
                .filter(l => !l.locked && (page.storeById[l.id] || {}).ribbon && l.id !== (page.scenes ? page.scenes.look : ""))
                .sort((a, b) => (page.storeById[b.id].from || "").localeCompare(page.storeById[a.id].from || ""))
            readonly property var rest: installedFlow.installed.filter(l => installedFlow.fresh.every(f => f.id !== l.id))
            Layout.fillWidth: true
            Layout.margins: 14
            spacing: 12

            Repeater {
                // The app's own first, then the installed ones that are new this week
                model: [{ id: "", name: qsTr("ControlTogether"), author: qsTr("The app's own"), preview: "",
                          colors: { ground: "#0c0a1d", accent: "#8c52ff", accent2: "#f0469b", ink: "#f3f1ff" } }]
                       .concat(installedFlow.fresh)

                LookCard { }
            }

            // Next week's look, here when From the project shows nothing (a supporter who has every look)
            TeaserCard {
                visible: page.hasNext && storeBox.missing.length === 0
            }

            Repeater {
                model: installedFlow.rest

                LookCard { }
            }

            // After the looks: where more come from. The shop on Ko-fi; a supporter has every look
            // included and installed in the app (From the project above), and a new one every week
            QQC.AbstractButton {
                id: moreLooks
                readonly property bool supporter: page.supporter
                visible: !supporter
                width: 200
                height: 150
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.Link
                Accessible.name: title.text + ". " + line.text
                onClicked: supporter ? Qt.openUrlExternally("https://ko-fi.com/crypto90/posts") : page.shop("looks", "")

                background: Rectangle {
                    radius: 14
                    color: moreLooks.hovered ? C.Theme.raised : C.Theme.card
                    border.width: moreLooks.visualFocus ? 2 : 1
                    border.color: moreLooks.visualFocus ? C.Theme.focus : C.Theme.lineStrong
                }

                contentItem: Column {
                    spacing: 6
                    topPadding: 22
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
                            source: C.Theme.iconBase + (moreLooks.supporter ? "heart" : "plus") + ".svg"
                        }
                    }

                    Text {
                        id: title
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        font.weight: Font.ExtraBold
                        color: C.Theme.text
                        text: moreLooks.supporter ? qsTr("Your looks on Ko-fi") : qsTr("The shop")
                    }

                    Text {
                        id: line
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: C.Theme.textSoft
                        text: moreLooks.supporter ? qsTr("Every look is included for you, and a new one comes every week.")
                                                  : qsTr("Every look in the shop: 3 € each, or a whole set for 9 €.")
                    }
                }
            }
        }

        // The project's looks (server/looks/psrpt_looks.php) that are not here yet, or newer than
        // the one here, newest first: a supporter installs them with a click, everybody else finds
        // them on Ko-fi. Next week's look first, by its day and hint alone
        ColumnLayout {
            id: storeBox
            // One's own to install (a supporter's: every one sold; an earned one by its code); the rest is in the shop
            readonly property var missing: page.storeLooks.filter(l => (!l.installed || l.update) && (l.owned || (page.supporter && !l.earned)))
            readonly property string problem: page.scenes ? page.scenes.storeProblem : ""
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 14
            spacing: 10
            visible: missing.length > 0 || problem.length > 0

            Component.onCompleted: if (page.scenes) page.scenes.refreshStore()

            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                font.pixelSize: 13
                font.weight: Font.ExtraBold
                color: C.Theme.headingSoft
                text: page.supporter ? qsTr("From the project, included for you · newest first") : qsTr("From the project · newest first")
            }

            Text {
                Layout.fillWidth: true
                visible: storeBox.problem.length > 0
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: C.Theme.wait
                text: storeBox.problem
            }

            Flow {
                Layout.fillWidth: true
                spacing: 12

                TeaserCard {
                    visible: page.hasNext
                }

                Repeater {
                    model: storeBox.missing

                    StoreCard { }
                }
            }
        }

        // A supporter's new looks install by themselves (Chiaki.scenes, AfterStore()): on unless switched off
        C.SettingsRow {
            id: byThemselvesRow
            visible: page.supporter
            title: qsTr("Install new looks by themselves")
            subtitle: qsTr("Each Friday's look comes into this list on its own while you're a supporter. You choose when to use it.")
            keywords: qsTr("automatic install new look weekly friday supporter download")
            textMinimum: 200
            switchItem: byThemselvesToggle

            C.Toggle {
                id: byThemselvesToggle
                Accessible.name: qsTr("Install new looks by themselves")
                checked: Chiaki.settings.looksAutoInstall
                onToggled: Chiaki.settings.looksAutoInstall = checked
            }
        }

        // When next week's look comes: the days left, and Tell me on Friday (a notice in the main
        // window that day, also without stream scenes); for a supporter whose looks install by
        // themselves, that it does
        Rectangle {
            id: countdown
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: byThemselvesRow.visible ? 6 : 0
            Layout.bottomMargin: 16
            visible: page.hasNext
            implicitHeight: countdownRow.implicitHeight + 24
            radius: 12
            color: C.Theme.cardHigh
            border.width: 1
            border.color: Qt.rgba(1, 224 / 255, 74 / 255, 0.28)

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: 11
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(1, 224 / 255, 74 / 255, 0.10) }
                    GradientStop { position: 0.7; color: Qt.rgba(1, 224 / 255, 74 / 255, 0) }
                }
            }

            RowLayout {
                id: countdownRow
                anchors {
                    left: parent.left
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                    leftMargin: 14
                    rightMargin: 14
                }
                spacing: 14

                Column {
                    Layout.preferredWidth: 46
                    Layout.alignment: Qt.AlignVCenter

                    Text {
                        visible: (page.nextLook.days || 0) > 0
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        font.pixelSize: 22
                        font.weight: Font.ExtraBold
                        color: page.soon
                        text: String(page.nextLook.days || 0)
                    }

                    C.Icon {
                        visible: !(page.nextLook.days || 0)
                        anchors.horizontalCenter: parent.horizontalCenter
                        iconName: "clock"
                        size: 22
                        color: page.soon
                    }

                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 0.6
                        color: C.Theme.textDim
                        text: !(page.nextLook.days || 0) ? qsTr("today") : page.nextLook.days === 1 ? qsTr("day") : qsTr("days")
                    }
                }

                Text {
                    id: countdownText
                    readonly property string date: "<b><font color=\"" + C.Theme.text + "\">" + (page.nextLook.date || "").replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</font></b>"
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    wrapMode: Text.WordWrap
                    textFormat: Text.StyledText
                    font.pixelSize: 13
                    lineHeight: 1.15
                    color: C.Theme.textSoft
                    text: page.comesByItself
                          ? qsTr("Next week's look installs itself on %1, ready for your stream. One hint until then: the card above.").arg(countdownText.date)
                          : qsTr("Next week's look comes on %1. One hint until then: the card above. Its name and pictures stay on the server, locked, until that morning.").arg(countdownText.date)
                }

                // A notice in the main window the day it comes, also without stream scenes
                C.PillButton {
                    readonly property bool on: Chiaki.settings.looksTellMe
                    visible: !page.comesByItself
                    Layout.alignment: Qt.AlignVCenter
                    small: true
                    kind: on ? "primary" : "ghost"
                    iconName: on ? "check" : "bell"
                    text: qsTr("Tell me on %1").arg(page.nextLook.weekday || "")
                    Accessible.checkable: true
                    Accessible.checked: on
                    onClicked: Chiaki.settings.looksTellMe = !on
                }
            }
        }

        // A look bought on Ko-fi: its code is redeemed in one place for looks, skins and memberships,
        // Settings › Supporter › Bought on Ko-fi; its looks then wait above, under From the project
        C.SettingsRow {
            title: qsTr("Redeem a code")
            subtitle: qsTr("Bought a look on Ko-fi? Enter the code from the e-mail of your order under Settings › Supporter › Bought on Ko-fi: its looks then wait here, under From the project. A lost code is sent again from there too.")
            keywords: qsTr("redeem code ko-fi bought buy purchase order e-mail look voucher lost code remove computer")
            textMinimum: 200

            Connections {
                target: Chiaki.settings
                // The looks a code brought: listed again, now with Install
                function onCodeRedeemed() {
                    if (page.scenes)
                        page.scenes.refreshStore();
                }
            }

            C.TextLink {
                text: qsTr("Redeem a code")
                iconName: "chevron-right"
                onClicked: page.openPage("supporter", qsTr("Redeem a code"), false)
            }
        }

        C.SettingsRow {
            id: brandRow
            readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
            title: qsTr("The app's name in the scenes")
            subtitle: brandRow.supporter ? qsTr("ControlTogether and its icon in the corner of each scene. Thank you for your support: you may hide them.")
                                : qsTr("ControlTogether and its icon in the corner of each scene. With a supporter key you may hide them (Settings › Supporter).")
            keywords: qsTr("brand branding logo name watermark hide supporter")
            textMinimum: 200
            switchItem: brandToggle

            C.Toggle {
                id: brandToggle
                Accessible.name: qsTr("The app's name in the scenes")
                enabled: brandRow.supporter
                checked: !brandRow.supporter || page.values.show_brand !== false
                onToggled: page.set("show_brand", checked)
            }
        }
    }

    C.SettingsGroup {
        title: qsTr("While you stream")
        note: page.vulkan ? "" : qsTr("Scenes in the app's own stream need the Vulkan renderer (Picture → Rendering). In OBS they work either way.")

        C.SettingsRow {
            title: qsTr("Technical difficulties by itself")
            subtitle: qsTr("While the app gets the console back after a lost connection, the stream shows Technical difficulties instead of a frozen picture.")
            keywords: qsTr("reconnect connection lost automatic")
            textMinimum: 200
            switchItem: autoToggle

            C.Toggle {
                id: autoToggle
                Accessible.name: qsTr("Technical difficulties by itself")
                checked: !!page.values.auto_difficulties
                onToggled: page.set("auto_difficulties", checked)
            }
        }
    }

    // ------------------------------------------------ music

    C.SettingsGroup {
        title: qsTr("Music")
        note: qsTr("Plays in your stream and in OBS while the scene is on, fading in and out.")

        Repeater {
            model: [
                { id: "starting", name: qsTr("Starting soon") },
                { id: "brb", name: qsTr("Be right back") },
                { id: "ending", name: qsTr("Thanks for watching") },
            ]

            ColumnLayout {
                id: musicRows
                required property var modelData
                required property int index
                readonly property string id: modelData.id
                readonly property bool own: page.values["music_" + id + "_source"] === "own"
                readonly property var files: page.values["music_" + id + "_files"] || []
                readonly property string note: page.scenes && page.scenes.musicNotes ? (page.scenes.musicNotes[id] || "") : ""
                Layout.fillWidth: true
                spacing: 0

                // Counts as a row above this one: the line between two scenes stays
                Item {
                    readonly property bool isSettingRow: true
                    visible: musicRows.index > 0
                    Layout.preferredHeight: 0
                }

                C.SettingsRow {
                    title: musicRows.modelData.name
                    // Said once when something chosen could not be played
                    subtitle: musicRows.note
                    keywords: qsTr("music background loop song sound") + " " + musicRows.id
                    textMinimum: 180
                    switchItem: musicOn

                    C.ValueSlider {
                        Layout.preferredWidth: 170
                        valueWidth: 48
                        enabled: musicOn.checked
                        Accessible.name: qsTr("Volume of the music of %1").arg(musicRows.modelData.name)
                        from: 0
                        to: 100
                        stepSize: 5
                        value: page.values["music_" + musicRows.id + "_volume"] || 0
                        valueText: qsTr("%1 %").arg(Math.round(value))
                        onMoved: page.set("music_" + musicRows.id + "_volume", Math.round(value))
                    }

                    C.Toggle {
                        id: musicOn
                        Accessible.name: qsTr("Music on %1").arg(musicRows.modelData.name)
                        checked: !!page.values["music_" + musicRows.id + "_on"]
                        onToggled: page.set("music_" + musicRows.id + "_on", checked)
                    }
                }

                C.SettingsRow {
                    sub: true
                    enabled: musicOn.checked
                    title: qsTr("Music")
                    subtitle: musicRows.own ? qsTr("Pick one or more files; they play in order and start over.")
                                            : qsTr("Our own music, safe to stream.")
                    textMinimum: 150

                    C.Segmented {
                        model: [qsTr("Built-in track"), qsTr("Your own music")]
                        currentIndex: musicRows.own ? 1 : 0
                        onActivated: (index) => {
                            if (index === 1 && musicRows.files.length === 0)
                                page.scenes.chooseMusicFiles(musicRows.id);
                            else
                                page.set("music_" + musicRows.id + "_source", index === 1 ? "own" : "builtin");
                        }
                    }
                }

                // The player's own files: each can be removed
                Repeater {
                    model: musicRows.own ? musicRows.files : []

                    C.SettingsRow {
                        required property string modelData
                        required property int index
                        sub: true
                        enabled: musicOn.checked
                        title: modelData.split(/[\\/]/).pop()
                        textMinimum: 150

                        C.PillButton {
                            small: true
                            iconName: "trash"
                            text: qsTr("Remove")
                            // The row goes away with it: the focus must not, or the page jumps to the top
                            focusPolicy: Qt.NoFocus
                            onClicked: page.scenes.removeMusicFile(musicRows.id, index)
                        }
                    }
                }

                C.SettingsRow {
                    visible: musicRows.own
                    sub: true
                    enabled: musicOn.checked
                    title: qsTr("Shuffle")
                    subtitle: qsTr("Only use music you are allowed to stream – Twitch may mute or flag copyrighted songs.")
                    textMinimum: 150
                    switchItem: shuffleToggle

                    C.PillButton {
                        small: true
                        iconName: "plus"
                        text: qsTr("Choose files…")
                        onClicked: page.scenes.chooseMusicFiles(musicRows.id)
                    }

                    C.Toggle {
                        id: shuffleToggle
                        Accessible.name: qsTr("Shuffle the music of %1").arg(musicRows.modelData.name)
                        checked: !!page.values["music_" + musicRows.id + "_shuffle"]
                        onToggled: page.set("music_" + musicRows.id + "_shuffle", checked)
                    }
                }
            }
        }
    }

    // ------------------------------------------------ OBS

    C.SettingsGroup {
        title: qsTr("In OBS")
        note: Chiaki.overlayUrl ? qsTr("Add an address as a Browser Source of 1920 × 1080. “Follows the stream menu” shows whichever scene you pick in the app, and nothing while the game is on.")
                                : ""

        C.SettingsRow {
            visible: !Chiaki.overlayUrl
            title: qsTr("The OBS overlay is off")
            subtitle: qsTr("The scenes come from the same small server on this computer as the OBS overlay.")
            textMinimum: 200

            C.PillButton {
                small: true
                text: qsTr("Overlays & OBS")
                onClicked: page.openPage("overlays", "", false)
            }
        }

        Repeater {
            model: Chiaki.overlayUrl && page.scenes ? page.scenes.scenes : []

            C.SettingsRow {
                required property var modelData
                title: modelData.id === "game" ? qsTr("Follows the stream menu") : modelData.name
                subtitle: page.urls[modelData.id] || ""
                keywords: qsTr("obs browser source address url")
                textMinimum: 200

                C.PillButton {
                    small: true
                    iconName: "copy"
                    text: qsTr("Copy")
                    onClicked: page.scenes.copy(page.urls[modelData.id] || "")
                }
            }
        }
    }

    // ------------------------------------------------ the texts

    C.SettingsGroup {
        title: qsTr("Texts")
        note: qsTr("{game}, {host}, {me}, {players} and {channel} fill themselves in. A line whose name is not known is left out.")

        TextRow { key: "starting_title"; title: qsTr("Starting soon"); keywords: qsTr("title") }
        TextRow { key: "starting_line"; title: qsTr("Starting soon, below"); sub: true }
        TextRow { key: "lobby_title"; title: qsTr("Lobby"); keywords: qsTr("title just chatting") }
        TextRow { key: "lobby_line"; title: qsTr("Lobby, below"); sub: true }
        TextRow { key: "brb_title"; title: qsTr("Be right back"); keywords: qsTr("title brb") }
        TextRow { key: "brb_line"; title: qsTr("Be right back, below"); sub: true }
        TextRow { key: "play_title"; title: qsTr("Play with us"); keywords: qsTr("title") }
        TextRow { key: "play_line"; title: qsTr("Play with us, below"); sub: true }
        TextRow { key: "difficulties_title"; title: qsTr("Technical difficulties"); keywords: qsTr("title hang tight") }
        TextRow { key: "difficulties_line"; title: qsTr("Technical difficulties, below"); sub: true }
        TextRow { key: "difficulties_footer"; title: qsTr("Technical difficulties, at the bottom"); sub: true }
        TextRow { key: "ending_title"; title: qsTr("Thanks for watching"); keywords: qsTr("title ending") }
    }
}
