import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Controls as QQC

import org.streetpea.chiaking

import "../controls" as C
import "../controls/padshapes.js" as Shapes

// Controller skins (docs/controller-skins.md): how one's own controller looks to everybody in a
// session, on their game picture, in their stream and in OBS: a free colour, or a skin of the
// project's. Skins come with a supporter key (all of them), or bought on Ko-fi on their own, with
// their look, or as skins to choose (a code's credits). The skins are drawn from their files.
C.SettingsPage {
    id: page
    title: qsTr("Controller skins")
    description: qsTr("How your controller looks to everybody in your sessions: on their game picture, in their stream and in OBS. A free colour, or one of the project's skins.")

    readonly property QtObject skins: Chiaki.skins
    readonly property var list: skins ? skins.skins : []
    readonly property var shown: skins ? skins.shown : ({})
    readonly property string mine: skins ? skins.mine : ""
    readonly property bool supporter: skins ? skins.supporter : false
    readonly property var credits: skins ? skins.credits : []
    readonly property var colours: skins ? skins.colours : []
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
        { key: "classic", title: qsTr("Inspired by classics"), note: qsTr("Real controllers and colours of their time, never copied: our own names, no logos.") },
        { key: "own", title: qsTr("Our own"), note: qsTr("Materials no controller is made of.") }
    ]

    Component.onCompleted: if (page.skins) page.skins.refresh()

    /** For a link to another page: the settings window does it (SettingsView.openPage). */
    function openPage(key, rowTitle, byKeys) {
        for (let p = page.parent; p; p = p.parent) {
            if (typeof p.openPage === "function") {
                p.openPage(key, rowTitle, byKeys);
                return;
            }
        }
    }

    /** A free colour's name for people: "PS5 (cosmic red)" is "Cosmic Red". */
    function colourName(c) {
        if (c === "PS5")
            return qsTr("White");
        return String(c).replace("PS5 (", "").replace(")", "").split(" ")
            .map((w) => w.length > 0 && w[0] >= "a" && w[0] <= "z" ? w[0].toUpperCase() + w.slice(1) : w).join(" ");
    }

    /** How a skin not one's own can be had, in words. */
    function howToGet(skin) {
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
        /** Not one's own, but the code has skins to choose. */
        readonly property bool choosable: !card.owned && page.credits.length > 0 && !page.supporter
        /** On sale with its look too: "3 € · with its look 5 €", the second part its look's item. */
        readonly property bool bundle: card.here && !card.choosable && page.withItsLook(card.modelData)
        readonly property string actionText: !card.here ? qsTr("Fetching…")
            : card.chosen ? qsTr("In use")
            : card.owned ? qsTr("Use")
            : card.choosable ? qsTr("Choose with your code")
            : qsTr("3 € on Ko-fi")
        width: 200
        height: 180
        enabled: card.here && (!card.chosen) && !(card.choosable && page.skins.busy)
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        Accessible.name: card.modelData.name + ". " + card.actionText
        Accessible.description: card.owned ? "" : page.howToGet(card.modelData)
        onClicked: {
            if (card.owned)
                page.skins.mine = "skin:" + card.modelData.id;
            else if (card.choosable)
                root.showConfirmDialog(qsTr("Choose %1?").arg(card.modelData.name),
                    qsTr("It takes one of the skins to choose of your code ending in %1, and becomes yours for good, on all the computers of that code. This can't be changed.").arg(page.credits[0].code),
                    () => page.skins.choose(page.credits[0].code, card.modelData.id), null,
                    { kind: "warning", icon: "gamepad", kicker: qsTr("Skins to choose"), yes: qsTr("Choose it"), no: qsTr("Not now") });
            else
                Qt.openUrlExternally(card.modelData.kofi ? "https://ko-fi.com/s/" + card.modelData.kofi : "https://ko-fi.com/crypto90/shop");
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
                opacity: card.owned ? 1 : 0.9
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
                            text: card.bundle ? qsTr("3 € ·") : card.actionText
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
                            Accessible.name: qsTr("%1 with its look %2: 5 € on Ko-fi").arg(card.modelData.name).arg(card.modelData.lookName || "")
                            QQC.ToolTip.visible: withLook.hovered
                            QQC.ToolTip.delay: 400
                            QQC.ToolTip.text: qsTr("The look %1 and this skin together for 5 €: the look's item on Ko-fi, “With its controller skin”.").arg(card.modelData.lookName || "")
                            onClicked: Qt.openUrlExternally(card.modelData.lookKofi ? "https://ko-fi.com/s/" + card.modelData.lookKofi : "https://ko-fi.com/crypto90/shop")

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

        // "Coming Monday": the weekday it comes out, in the user's language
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
     * A free choice, as a card like the skins': as each of them chooses, or one of the free colours.
     * Free colours are drawn as the PS5 controller on every game picture, so they show as one here.
     */
    component FreeCard: QQC.AbstractButton {
        id: free
        /** "" (as each of them chooses) or "colour:<name>". */
        required property string value
        readonly property string colour: free.value.startsWith("colour:") ? free.value.substring(7) : ""
        readonly property bool inUse: page.mine === free.value
        readonly property string actionText: free.inUse ? qsTr("In use") : qsTr("Use · free")
        width: 200
        height: 180
        enabled: !free.inUse
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.Button
        Accessible.name: nameText.text + ". " + free.actionText
        onClicked: page.skins.mine = free.value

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
                player: ({ look: free.colour.length > 0 ? "colour" : "", skin: "", lookColour: free.colour, controller: 1 })
                shapeOverride: page.shape
                colours: page.colours
                factor: 0.2
                opacity: free.colour.length > 0 ? 1 : 0.55
            }

            // As each of them chooses: everybody's own colour, so a question mark over the plain one
            Text {
                visible: free.colour.length === 0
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
                        text: free.colour.length > 0 ? page.colourName(free.colour) : qsTr("As each of them chooses")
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

        C.SettingsRow {
            title: qsTr("Skins")
            subtitle: page.supporter
                      ? qsTr("Every skin covers the PS5, the PS4 and the Xbox controller, on the one you hold. As a supporter every skin is yours, also the new ones.")
                      : qsTr("Every skin covers the PS5, the PS4 and the Xbox controller, on the one you hold. The project's skins are 3 € each on Ko-fi, any four of your choice 9 €, and stay yours for good; or every one while you're a supporter.")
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

            Flow {
                Layout.fillWidth: true
                spacing: 12

                Repeater {
                    model: [""].concat(page.colours.map((c) => "colour:" + c))

                    FreeCard {
                        required property string modelData
                        value: modelData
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
                onClicked: Qt.openUrlExternally("https://ko-fi.com/crypto90/shop")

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
                        text: qsTr("More skins")
                    }

                    Text {
                        id: moreLine
                        width: parent.width - 28
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        color: C.Theme.textSoft
                        text: qsTr("3 € each, or every one while you're a supporter.")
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
                onClicked: Qt.openUrlExternally(page.packUrl)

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
                readonly property var members: page.list.filter((s) => (s.family || "own") === familyBox.modelData.key
                                                                    && page.ownTop.every((o) => o.id !== s.id))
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
                    text: page.supporter ? qsTr("%1, included for you").arg(familyBox.modelData.title) : familyBox.modelData.title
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
                    Layout.fillWidth: true
                    spacing: 12

                    // Next Monday's first, as next week's look leads the Look page's From the project
                    SkinTeaser {
                        visible: familyBox.teased
                    }

                    Repeater {
                        model: familyBox.members

                        SkinCard {}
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
}
