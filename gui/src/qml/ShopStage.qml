import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

import org.streetpea.chiaking
import "controls" as C
import "controls/padshapes.js" as Shapes
import "controls/shopmodel.mjs" as M
import "controls/pieces.js" as Pieces

// The right side's stage in the shop (Shop.qml; docs/shop.md "The right side"; the page's is web/js/shopstage.js):
// what a thing of the shop is, shown the same way for every kind of it. On top the piece itself, large and moving,
// with its sound's button on it; in the same height more of it (a look's scenes, a pack's eight emotes, a skin on
// each controller), so that nothing under it jumps; then, for a look, the row of its pieces: a click shows one, and
// what the chosen way to get the look does not hold is dimmed. Looking never chooses, and nothing sounds by itself.
Column {
    id: stage

    /** What can be shown of the look (shopmodel.mjs stagePieces()); [] for one thing alone. */
    property var pieces: []
    /** The chosen item's "what" ("" with none yet: the paper alone). */
    property string what: ""
    /** The page's look as the looks server lists it (Chiaki.scenes.storeLooks), or null. */
    property var look: null
    property bool forFriend: false
    /** Who the pieces are shown on. */
    property string name: ""
    property string picture: ""
    /** The paper's colours behind what has no ground of its own. */
    property string design: "winter"
    /** A membership's picture (MemberArt.qml's key) and what it brings; "" for everything else. */
    property string art: ""
    property var points: []
    property var pictures: []
    /** The page is open and the shop on the screen: only then does anything move. */
    property bool running: false
    /** How high the stage is: less in a low window, so that the ways to get it are seen too. */
    property real stageHeight: 290
    /** The emote sounds are on (Your style): an emote and an entrance can be heard. */
    property bool soundsOn: false
    /** A look's music ("music") or its alerts' sounds ("sounds"), on or off; every sound off. */
    signal listen(string lookId, string show)
    signal quiet()

    // ---------------------------------------------------- which piece stands on it

    /** The piece looked at: its key in `pieces`, else the item's own kind. */
    property string at: M.stageStart(what)
    readonly property var piece: pieces.find((p) => p.key === stage.at) || null
    readonly property string shown: piece ? piece.what : what
    readonly property string kind: shown.indexOf(":") > 0 ? shown.split(":")[0] : shown
    readonly property string shownId: shown.indexOf(":") > 0 ? shown.slice(shown.indexOf(":") + 1) : ""
    onWhatChanged: {
        stage.quiet();
        stage.at = M.stageStart(stage.what);
    }
    onShownChanged: stage.turnTo()
    onArtChanged: stage.turnTo()
    Component.onCompleted: stage.turnTo()

    /** Shows a piece of the row; the choice stays as it is. */
    function see(key) {
        if (stage.at === key)
            return;
        stage.quiet();
        stage.at = key;
    }

    // Two places taking turns: the new piece fades in over the one before, which goes once it is covered
    property int front: 0
    function turnTo() {
        // its kind from the piece itself: `kind` may still be the one before while `shown` tells of its change
        const what = stage.shown;
        const next = { what: what, kind: stage.art ? "art:" + stage.art : what.indexOf(":") > 0 ? what.split(":")[0] : what };
        const now = stage.front === 0 ? one : two;
        if (now.piece && now.piece.what === next.what && now.piece.kind === next.kind)
            return;
        stage.scene = 0;
        stage.sceneByHand = false;
        stage.emoteT = 0;
        stage.emoteAt = 0;
        stage.hearing = false;
        const other = stage.front === 0 ? two : one;
        other.piece = next;
        stage.front = 1 - stage.front;
        fade.target = other;
        fade.restart();
    }
    NumberAnimation {
        id: fade
        property: "opacity"
        from: 0
        to: 1
        duration: 220
        onFinished: (stage.front === 0 ? two : one).piece = null
    }

    /** The look a piece is of: the page's, else the one its skin, pack or entrance is made for. */
    readonly property var groundLook: {
        if (stage.look)
            return stage.look;
        const list = !Chiaki.skins ? [] : kind === "skin" ? Chiaki.skins.skins || [] : kind === "entrance" ? Chiaki.skins.entrances || []
                   : kind === "emotes" && Chiaki.emotes ? Chiaki.emotes.packs || [] : [];
        const one = list.find((x) => x.id === stage.shownId);
        const looks = Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : [];
        return one && one.look ? looks.find((l) => l.id === one.look) || null : null;
    }

    // ---- a look: its scenes one after another, its alerts last; each a click away
    readonly property var scenes: {
        if (stage.kind !== "look" || !stage.look || !stage.look.previewUrl)
            return [];
        const more = stage.look.showUrls || {};
        const names = [["lobby", qsTr("Lobby")], ["brb", qsTr("Be right back")], ["play", qsTr("Play with us")],
                       ["difficulties", qsTr("Technical difficulties")], ["ending", qsTr("Thanks for watching")], ["alerts", qsTr("Its alerts")]];
        return [{ url: stage.look.previewUrl, name: qsTr("Starting soon") }]
            .concat(names.filter((n) => !!more[n[0]]).map((n) => ({ url: more[n[0]], name: n[1] })));
    }
    property int scene: 0
    property bool sceneByHand: false
    Timer {
        interval: 3200
        repeat: true
        running: stage.running && !stage.sceneByHand && stage.scenes.length > 1
        onTriggered: stage.scene = (stage.scene + 1) % stage.scenes.length
    }

    // ---- a controller skin: playing by itself, on each controller it is drawn for
    readonly property var skin: kind === "skin" && Chiaki.skins ? (Chiaki.skins.skins || []).find((s) => s.id === stage.shownId) || null : null
    property string shape: "ds"
    readonly property var shapes: {
        const info = stage.skin && stage.skin.store ? Chiaki.skins.describe(stage.skin.store) : null;
        const has = info && info.shapes ? info.shapes : {};
        return [["ds", "PS5"], ["ds4", "PS4"], ["xb", "Xbox"]].filter((s) => !!has[s[0]]);
    }
    readonly property string padShape: stage.shapes.some((s) => s[0] === stage.shape) ? stage.shape : "ds"
    property var pad: null
    property real padT: 0
    FrameAnimation {
        running: stage.running && stage.kind === "skin"
        onTriggered: {
            stage.padT += frameTime;
            stage.pad = Shapes.demoPad(stage.padT + 3);
        }
    }

    // ---- an emote pack: the one playing large, the eight under it; with their sounds once through when asked
    readonly property var pack: kind === "emotes" ? Pieces.packs(Chiaki.emotes).find((p) => p.id === stage.shownId) || null : null
    readonly property int packCount: pack ? pack.emotes.length : 0
    onPackCountChanged: if (kind === "emotes" && !packCount && Chiaki.emotes) Chiaki.emotes.want(stage.shownId)
    property real emoteT: 0
    property int emoteAt: 0
    /** Hear it: the eight with their sounds, once through. */
    property bool hearing: false
    property int heard: 0
    function hearEmotes() {
        stage.quiet();
        stage.emoteT = 0;
        stage.emoteAt = -1;
        stage.heard = 0;
        stage.hearing = true;
    }
    /** One emote now, with its sound. */
    function hearOne(index) {
        stage.hearing = false;
        stage.quiet();
        stage.emoteT = index * 1.3 + 0.001;
        stage.emoteAt = index;
        if (stage.soundsOn && stage.pack)
            Chiaki.alerts.hearEmote(stage.pack.id, stage.pack.emotes[index].id, false);
    }
    FrameAnimation {
        running: stage.running && stage.packCount > 0
        onTriggered: {
            stage.emoteT += frameTime;
            const now = Math.floor(stage.emoteT / 1.3) % stage.packCount;
            if (now === stage.emoteAt)
                return;
            stage.emoteAt = now;
            if (!stage.hearing)
                return;
            if (stage.heard >= stage.packCount || !stage.soundsOn) {
                stage.hearing = false;
                return;
            }
            stage.heard++;
            Chiaki.alerts.hearEmote(stage.pack.id, stage.pack.emotes[now].id, false);
        }
    }
    onRunningChanged: if (!running) hearing = false

    // ---- any four skins: the four newest that are sold, as a hand of cards
    readonly property var four: kind === "four" && Chiaki.skins ? (Chiaki.skins.skins || []).filter((s) => s.kofi && !s.set && !s.earned && s.store).slice(-4) : []

    // ---------------------------------------------------- the parts

    component Ground: Item {
        GiftPicture {
            anchors.fill: parent
            radius: 0
            design: stage.design
        }
        Image {
            anchors.fill: parent
            source: stage.groundLook && stage.groundLook.showUrls ? stage.groundLook.showUrls.ground || "" : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize.width: 960
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 300 } }
            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(0, 0, 0, 0.28)
            }
        }
    }

    /** A sound's button, on the stage: what it plays, and Stop while it does. */
    component SoundButton: AbstractButton {
        id: sound
        property string iconName: "speaker"
        property bool on: false
        property string words
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        implicitHeight: 34
        implicitWidth: soundRow.implicitWidth + 25
        text: on ? qsTr("Stop") : words
        background: Rectangle {
            radius: 17
            color: sound.hovered && sound.enabled ? Qt.rgba(140 / 255, 82 / 255, 1, 0.62) : Qt.rgba(10 / 255, 8 / 255, 26 / 255, 0.7)
            border.color: sound.visualFocus ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.18)
            border.width: sound.visualFocus ? 2 : 1
        }
        contentItem: Item {
            Row {
                id: soundRow
                anchors.centerIn: parent
                spacing: 7
                C.Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: sound.on ? "pause" : sound.iconName
                    size: 15
                    color: sound.enabled ? "white" : C.Theme.textDim
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: sound.text
                    color: sound.enabled ? "white" : C.Theme.textDim
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                }
            }
        }
    }

    // One piece as it stands on the stage, by its kind
    component Place: Loader {
        id: place
        property var piece: null
        anchors.fill: parent
        active: !!piece
        sourceComponent: !piece ? null : piece.kind.indexOf("art:") === 0 ? memberPlace : piece.kind === "look" && stage.look && stage.look.previewUrl ? scenePlace
                         : piece.kind === "skin" ? skinPlace : piece.kind === "emotes" ? emotePlace : piece.kind === "four" ? fourPlace : picturePlace
    }
    Component {
        id: picturePlace
        GiftPicture {
            property var of: parent ? parent.piece : null
            radius: 0
            what: of ? of.what : ""
            design: stage.design
            animate: stage.running
            name: stage.name
            picture: stage.picture
        }
    }
    Component {
        id: scenePlace
        Rectangle {
            color: "#0b0916"
            C.CrossFadeImage {
                id: sceneImage
                anchors.fill: parent
                sourceWidth: 960
                duration: 400
                source: stage.scenes.length ? stage.scenes[stage.scene % stage.scenes.length].url : ""
                next: stage.scenes.length > 1 ? stage.scenes[(stage.scene + 1) % stage.scenes.length].url : ""
            }
            C.Shimmer {
                anchors.fill: parent
                radius: 0
                waiting: !sceneImage.ready
            }
        }
    }
    Component {
        id: skinPlace
        Item {
            Ground { anchors.fill: parent }
            C.SkinPad {
                id: bigPad
                anchors.centerIn: parent
                anchors.verticalCenterOffset: 4 * Math.sin(stage.padT * 1.1)
                rotation: -3 + 1.5 * Math.sin(stage.padT * 0.7)
                store: stage.skin ? stage.skin.store || "" : ""
                shape: stage.padShape
                pad: stage.pad
                factor: Math.min(parent.width * 0.62, parent.height * 0.84 * 868 / 672) / 807
            }
            C.Shimmer {
                anchors.fill: parent
                radius: 0
                waiting: !bigPad.loaded
            }
        }
    }
    Component {
        id: emotePlace
        Item {
            Ground { anchors.fill: parent }
            C.EmoteView {
                visible: stage.packCount > 0
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -7
                size: Math.round(parent.height * 0.56)
                pack: stage.pack ? stage.pack.id : ""
                emote: stage.pack ? stage.pack.emotes[Math.max(0, stage.emoteAt)].id : ""
                seed: Math.max(0, stage.emoteAt)
                elapsed: stage.emoteT % 1.3
            }
        }
    }
    Component {
        id: fourPlace
        Item {
            id: hand
            readonly property real each: Math.min(width * 0.34, height * 0.62 * 868 / 672)
            GiftPicture {
                anchors.fill: parent
                radius: 0
                design: stage.design
                // without four to show: its sign
                what: stage.four.length < 4 ? "four" : ""
            }
            Repeater {
                model: stage.four.length === 4 ? stage.four : []
                C.SkinPad {
                    required property var modelData
                    required property int index
                    readonly property real from: index - 1.5
                    x: (hand.width - width) / 2 + from * hand.each * 0.4
                    y: (hand.height - height) / 2 + Math.abs(from) * hand.each * 0.03 - hand.each * 0.04
                    rotation: from * 9
                    transformOrigin: Item.Bottom
                    store: modelData.store || ""
                    factor: hand.each / 807
                }
            }
        }
    }
    Component {
        id: memberPlace
        Item {
            property var of: parent ? parent.piece : null
            GiftPicture {
                anchors.fill: parent
                radius: 0
                design: stage.design
            }
            MemberArt {
                anchors.centerIn: parent
                width: parent.width * 0.6
                height: 96
                scale: 1.55
                clip: false
                bare: true
                key: parent.of ? parent.of.kind.slice(4) : ""
                pictures: stage.pictures
                running: stage.running
            }
        }
    }

    // ---------------------------------------------------- the stage

    Rectangle {
        width: stage.width
        height: stage.stageHeight
        color: "#0b0916"
        clip: true

        Item {
            id: view
            width: parent.width
            height: parent.height - (more.visible ? more.height : 0)
            clip: true

            Place { id: one; z: stage.front === 0 ? 1 : 0 }
            Place { id: two; z: stage.front === 1 ? 1 : 0 }

            // Which scene, which emote
            Rectangle {
                z: 3
                visible: tag.text.length > 0
                x: 14
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12
                width: tag.implicitWidth + 22
                height: 26
                radius: 13
                color: Qt.rgba(10 / 255, 8 / 255, 26 / 255, 0.66)
                Label {
                    id: tag
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: stage.scenes.length ? stage.scenes[stage.scene % stage.scenes.length].name
                          : stage.packCount && stage.emoteAt >= 0 ? stage.pack.emotes[stage.emoteAt].name || "" : ""
                    color: C.Theme.text
                    font.pixelSize: 12
                    font.weight: Font.ExtraBold
                }
            }

            Row {
                z: 3
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: 12
                anchors.rightMargin: 12
                spacing: 8
                SoundButton {
                    readonly property var urls: stage.look ? stage.look.showUrls || {} : {}
                    visible: (stage.kind === "look" || stage.kind === "set") && !!urls.music
                    iconName: "music"
                    words: Chiaki.scenes && Chiaki.scenes.listeningBusy && on ? qsTr("Coming…") : qsTr("Music")
                    on: !!stage.look && !!Chiaki.scenes && Chiaki.scenes.listening === stage.look.id && Chiaki.scenes.listeningShow !== "sounds"
                    Accessible.name: on ? qsTr("Stop the music") : qsTr("Listen to a piece of its music")
                    onClicked: stage.listen(stage.look.id, "music")
                }
                SoundButton {
                    readonly property var urls: stage.look ? stage.look.showUrls || {} : {}
                    visible: stage.kind === "look" && !!urls.sounds
                    words: qsTr("Alerts")
                    on: !!stage.look && !!Chiaki.scenes && Chiaki.scenes.listening === stage.look.id && Chiaki.scenes.listeningShow === "sounds"
                    Accessible.name: on ? qsTr("Stop the alerts' sounds") : qsTr("Hear its alerts")
                    onClicked: stage.listen(stage.look.id, "sounds")
                }
                SoundButton {
                    visible: stage.kind === "entrance" || stage.packCount > 0
                    enabled: stage.soundsOn
                    words: stage.soundsOn ? qsTr("Hear it") : qsTr("Emote sounds are off")
                    on: stage.kind === "entrance" ? !!Chiaki.alerts && !!Chiaki.alerts.hearing : stage.hearing
                    Accessible.name: stage.kind === "entrance" ? (on ? qsTr("Stop the entrance's sound") : qsTr("Hear the entrance with its sound"))
                                                               : (on ? qsTr("Stop the emotes' sounds") : qsTr("Hear the emotes with their sounds"))
                    onClicked: {
                        const was = on;
                        stage.hearing = false;
                        if (was) {
                            stage.quiet();
                        } else if (stage.kind === "entrance") {
                            stage.quiet();
                            const now = (stage.front === 0 ? one : two).item;
                            if (now && now.replay)
                                now.replay();
                            Chiaki.alerts.hearEntrance(stage.shownId, false);
                        } else {
                            stage.hearEmotes();
                        }
                    }
                }
            }
        }

        // More of the piece, in the stage's own height: what is under it never jumps
        Item {
            id: more
            visible: !stage.art && (stage.scenes.length > 1 || stage.kind === "emotes" || stage.shapes.length > 1)
            anchors.bottom: parent.bottom
            width: parent.width
            height: 58

            Row {
                id: strip
                visible: stage.scenes.length > 1
                anchors.centerIn: parent
                spacing: 6
                Repeater {
                    model: stage.scenes
                    AbstractButton {
                        id: sceneBtn
                        required property var modelData
                        required property int index
                        readonly property bool on: index === stage.scene
                        width: (more.width - 28 - 6 * (stage.scenes.length - 1)) / Math.max(1, stage.scenes.length)
                        height: Math.min(44, width * 10 / 16)
                        hoverEnabled: true
                        Accessible.name: modelData.name
                        onClicked: {
                            stage.sceneByHand = true;
                            stage.scene = index;
                        }
                        background: null
                        contentItem: Item {
                            Image {
                                anchors.fill: parent
                                source: sceneBtn.modelData.url
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                sourceSize.width: 160
                                opacity: sceneBtn.on || sceneBtn.hovered ? 1 : 0.62
                            }
                            Rectangle {
                                anchors.fill: parent
                                color: "transparent"
                                radius: 3
                                border.width: sceneBtn.on || sceneBtn.visualFocus ? 2 : 1
                                border.color: sceneBtn.visualFocus ? C.Theme.focus : sceneBtn.on ? C.Theme.brandTo : C.Theme.line
                            }
                        }
                    }
                }
            }

            Row {
                visible: stage.packCount > 0
                anchors.centerIn: parent
                spacing: 4
                Repeater {
                    model: stage.pack ? stage.pack.emotes : []
                    AbstractButton {
                        id: emoteBtn
                        required property var modelData
                        required property int index
                        readonly property bool on: index === stage.emoteAt
                        width: (more.width - 28 - 4 * 7) / 8
                        height: 46
                        hoverEnabled: true
                        Accessible.name: qsTr("%1: hear it").arg(modelData.name || modelData.id)
                        onClicked: stage.hearOne(index)
                        background: Rectangle {
                            radius: 12
                            color: emoteBtn.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.28) : Qt.rgba(1, 1, 1, emoteBtn.hovered ? 0.1 : 0.04)
                            border.width: emoteBtn.on || emoteBtn.visualFocus ? 1.5 : 0
                            border.color: emoteBtn.visualFocus ? C.Theme.focus : C.Theme.brandFrom
                        }
                        contentItem: Item {
                            C.EmoteView {
                                anchors.centerIn: parent
                                size: 36
                                pack: stage.pack ? stage.pack.id : ""
                                emote: emoteBtn.modelData.id
                                seed: emoteBtn.index
                            }
                        }
                    }
                }
            }

            RowLayout {
                visible: stage.kind === "skin" && stage.shapes.length > 1
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 6
                Label {
                    Layout.fillWidth: true
                    text: qsTr("On each controller")
                    color: C.Theme.textSoft
                    font.pixelSize: 12
                }
                Repeater {
                    model: stage.kind === "skin" ? stage.shapes : []
                    AbstractButton {
                        id: shapeBtn
                        required property var modelData
                        readonly property bool on: modelData[0] === stage.padShape
                        implicitWidth: shapeWords.implicitWidth + 26
                        implicitHeight: 30
                        hoverEnabled: true
                        text: modelData[1]
                        onClicked: stage.shape = modelData[0]
                        background: Rectangle {
                            radius: 10
                            color: shapeBtn.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.2) : Qt.rgba(1, 1, 1, shapeBtn.hovered ? 0.08 : 0.04)
                            border.color: shapeBtn.visualFocus ? C.Theme.focus : shapeBtn.on ? C.Theme.brandFrom : C.Theme.line
                        }
                        contentItem: Label {
                            id: shapeWords
                            textFormat: Text.PlainText
                            text: shapeBtn.text
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: shapeBtn.on ? C.Theme.text : C.Theme.textSoft
                            font.pixelSize: 12
                            font.weight: Font.ExtraBold
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------- the row of its pieces

    Rectangle {
        visible: stage.pieces.length > 0
        width: stage.width
        height: railColumn.implicitHeight + 18
        color: "#0e0b20"

        Column {
            id: railColumn
            x: 14
            y: 8
            width: parent.width - 28
            spacing: 6
            Row {
                spacing: 6
                Repeater {
                    model: stage.pieces.map((p) => p.key)
                    AbstractButton {
                        id: tile
                        required property string modelData
                        readonly property var piece: stage.pieces.find((p) => p.key === tile.modelData) || { name: "", what: "", inside: true }
                        readonly property bool on: stage.at === modelData
                        width: (railColumn.width - 6 * (stage.pieces.length - 1)) / Math.max(1, stage.pieces.length)
                        height: 67
                        hoverEnabled: true
                        opacity: piece.inside ? 1 : on || hovered ? 0.8 : 0.42
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        Accessible.name: piece.inside ? piece.name : qsTr("%1, not part of your choice").arg(piece.name)
                        onClicked: stage.see(modelData)
                        background: Rectangle {
                            radius: 12
                            color: tile.on ? Qt.rgba(140 / 255, 82 / 255, 1, 0.28) : tile.hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                            border.width: tile.visualFocus ? 2 : 0
                            border.color: C.Theme.focus
                        }
                        padding: 0
                        contentItem: Item {
                            // cut to the tile, its corners rounded: a picture's soft light reaches further than it
                            Item {
                                x: 3
                                y: 3
                                width: tile.width - 6
                                height: 42
                                clip: true
                                layer.enabled: true
                                layer.effect: MultiEffect {
                                    maskEnabled: true
                                    maskSource: tileMask
                                    maskThresholdMin: 0.5
                                    maskSpreadAtMin: 1.0
                                }
                                GiftPicture {
                                    anchors.fill: parent
                                    radius: 0
                                    what: tile.piece.what
                                    design: stage.design
                                    name: stage.name
                                    picture: stage.picture
                                    seen: false
                                }
                            }
                            Rectangle {
                                id: tileMask
                                x: 3
                                y: 3
                                width: tile.width - 6
                                height: 42
                                radius: 9
                                visible: false
                                layer.enabled: true
                            }
                            Label {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 48
                                textFormat: Text.PlainText
                                text: tile.piece.name
                                color: tile.on ? C.Theme.text : C.Theme.textSoft
                                font.pixelSize: 11
                                font.weight: Font.ExtraBold
                            }
                        }
                    }
                }
            }
            Label {
                x: 6
                width: parent.width - 12
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                color: C.Theme.textSoft
                font.pixelSize: 12
                text: !stage.piece ? "" : "<b><font color=\"#f3f1ff\">" + (stage.piece.key === "set" ? qsTr("The whole set") : stage.piece.name) + "</font></b>&nbsp;&nbsp;"
                      + (stage.forFriend ? M.theirWords(stage.piece.line) : stage.piece.line)
                      + (stage.piece.inside ? "" : "&nbsp;&nbsp;<b><font color=\"#f2c46a\">" + qsTr("Not part of your choice") + "</font></b>")
            }
        }
    }

    // ---------------------------------------------------- what a membership brings

    Column {
        visible: stage.points.length > 0
        x: 20
        width: stage.width - 40
        topPadding: 16
        spacing: 7
        Repeater {
            model: stage.points
            RowLayout {
                required property string modelData
                width: parent ? parent.width : 0
                spacing: 9
                C.Icon {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 2
                    iconName: "check"
                    size: 15
                    color: "#8df0c4"
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: parent.modelData
                    color: C.Theme.text
                    font.pixelSize: 13
                }
            }
        }
    }
}
