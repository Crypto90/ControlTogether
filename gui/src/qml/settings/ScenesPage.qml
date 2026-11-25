import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C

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
                        : qsTr("Packs come as one .psrptpack file each. The project's looks are 3 € each on Ko-fi and stay yours for good, installed here with the code from the e-mail; or every one while you're a supporter.")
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
            Layout.fillWidth: true
            Layout.margins: 14
            spacing: 12

            Repeater {
                // The app's own first, then the installed ones
                model: [{ id: "", name: qsTr("PSRemotePlayTogether"), author: qsTr("The app's own"), preview: "",
                          colors: { ground: "#0c0a1d", accent: "#8c52ff", accent2: "#f0469b", ink: "#f3f1ff" } }]
                       .concat(page.scenes ? page.scenes.looks : [])

                QQC.AbstractButton {
                    id: lookCard
                    required property var modelData
                    /** Came with a membership, and no valid supporter key is set: listed, but it cannot be chosen. */
                    readonly property bool locked: !!modelData.locked
                    readonly property bool chosen: (page.scenes ? page.scenes.look : "") === modelData.id
                    /** Its own item on Ko-fi, as the project's list knows it; else the shop. */
                    readonly property string shopUrl: {
                        const own = (page.scenes ? page.scenes.storeLooks : []).find(l => l.id === lookCard.modelData.id);
                        return own && own.shopUrl ? own.shopUrl : "https://ko-fi.com/crypto90/shop";
                    }
                    width: 200
                    height: 150
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: chosen
                    Accessible.name: modelData.name
                    Accessible.description: locked ? lockLine.text : ""
                    onClicked: if (!locked) page.scenes.setLook(modelData.id)

                    background: Rectangle {
                        radius: 14
                        color: lookCard.modelData.colors.ground || "#0c0a1d"
                        border.width: lookCard.chosen ? 3 : (lookCard.visualFocus ? 2 : 1)
                        border.color: lookCard.chosen ? C.Theme.focus : lookCard.visualFocus ? C.Theme.focus : C.Theme.lineStrong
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

                                Text {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    font.pixelSize: 11
                                    color: "#d9d5f2"
                                    text: lookCard.chosen ? qsTr("In use") : (lookCard.modelData.author || "")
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
                                    onClicked: Qt.openUrlExternally(lookCard.shopUrl)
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
            }

            // After the looks: where more come from. The shop on Ko-fi; a supporter has every look
            // included and installed in the app (From the project above), and a new one every week
            QQC.AbstractButton {
                id: moreLooks
                readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
                visible: !supporter
                width: 200
                height: 150
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.Link
                Accessible.name: title.text + ". " + line.text
                onClicked: Qt.openUrlExternally(supporter ? "https://ko-fi.com/crypto90/posts" : "https://ko-fi.com/crypto90/shop")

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
                        text: moreLooks.supporter ? qsTr("Your looks on Ko-fi") : qsTr("More looks")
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
                                                  : qsTr("3 € each, or every one while you're a supporter.")
                    }
                }
            }
        }

        // The project's looks (server/looks/psrpt_looks.php) that are not here yet, or newer than
        // the one here: a supporter installs them with a click, everybody else finds them on Ko-fi
        ColumnLayout {
            id: storeBox
            readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
            readonly property var missing: page.scenes ? page.scenes.storeLooks.filter(l => !l.installed || l.update) : []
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
                text: storeBox.supporter ? qsTr("From the project, included for you") : qsTr("From the project")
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

                Repeater {
                    model: storeBox.missing

                    QQC.AbstractButton {
                        id: storeCard
                        required property var modelData
                        /** Installed here with the membership, and no valid supporter key: no Update, only Ko-fi. */
                        readonly property bool locked: !!storeCard.modelData.locked
                        // A supporter has every look; a buyer the ones a code redeemed here covers
                        readonly property bool owned: (storeBox.supporter && !storeCard.locked) || !!storeCard.modelData.owned
                        readonly property string actionText: storeCard.modelData.busy ? qsTr("Installing…")
                            : !storeCard.owned ? qsTr("3 € on Ko-fi")
                            : storeCard.modelData.update ? qsTr("Update") : qsTr("Install")
                        width: 200
                        height: 150
                        enabled: !storeCard.modelData.busy
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.role: Accessible.Button
                        Accessible.name: storeCard.modelData.name + ". " + storeCard.actionText
                        Accessible.description: storeCard.locked ? qsTr("Included while you're a supporter. Renew your membership on Ko-fi, or buy this look on its own.") : ""
                        onClicked: {
                            if (storeCard.owned)
                                page.scenes.installStoreLook(storeCard.modelData.id);
                            else
                                Qt.openUrlExternally(storeCard.modelData.shopUrl || "https://ko-fi.com/crypto90/shop");
                        }

                        background: Rectangle {
                            radius: 14
                            color: C.Theme.card
                            border.width: storeCard.visualFocus ? 2 : 1
                            border.color: storeCard.visualFocus || storeCard.hovered ? C.Theme.focus : C.Theme.lineStrong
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

                                        Text {
                                            width: parent.width - (storeCard.locked ? 16 : 0)
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                            color: storeCard.owned ? C.Theme.focus : "#ffb3d4"
                                            text: storeCard.actionText
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // A look or a membership bought on Ko-fi: the code from the order's e-mail, redeemed for this
        // installation at the project's own server (Chiaki.settings.redeemCode): its looks then wait
        // above, under From the project; a membership's key goes into Settings › Supporter
        C.SettingsRow {
            id: redeemRow
            readonly property bool busy: Chiaki.settings.codeBusy && Chiaki.settings.codeWhere === "look"
            readonly property string note: Chiaki.settings.codeWhere === "look" ? Chiaki.settings.codeNote : ""
            title: qsTr("Redeem a code")
            subtitle: redeemRow.note.length > 0 ? redeemRow.note
                      : qsTr("Bought a look or a membership on Ko-fi? Enter the code from the e-mail of your order. Looks then wait under From the project, on up to three of your computers; a membership's key goes into Settings › Supporter.")
            keywords: qsTr("redeem code ko-fi bought buy purchase order e-mail look voucher membership supporter key")
            textMinimum: 200

            Connections {
                target: Chiaki.settings
                // The looks a code brought: listed again, now with Install
                function onCodeRedeemed() {
                    if (page.scenes)
                        page.scenes.refreshStore();
                }
            }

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
                onClicked: Chiaki.settings.redeemCode(codeField.text, "look")
            }
        }

        C.SettingsRow {
            id: brandRow
            readonly property bool supporter: !!(Chiaki.settings.supporterStatus || {}).valid
            title: qsTr("The app's name in the scenes")
            subtitle: brandRow.supporter ? qsTr("PSRemotePlayTogether and its icon in the corner of each scene. Thank you for your support: you may hide them.")
                                : qsTr("PSRemotePlayTogether and its icon in the corner of each scene. With a supporter key you may hide them (Settings › Supporter).")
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
