import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "../controls" as C
import "../controls/entrancemotion.js" as Entrance
import "../controls/emotemotion.js" as Motion
import "../controls/pieces.js" as Pieces
import "UprightLayout.js" as Layout

// What lies over the game in the upright picture of the live stream (docs/live-streaming.md), 1080 x 1920: the
// people with their webcams and controllers, the viewer queue's card. The game itself is drawn by the app under
// it (uprightpicture.h), where this says; the preview of the settings page draws its own (`preview`).
// The places are UprightLayout.js, the same as the phones' (web/js/live/uprightlayout.js).
Item {
    id: up

    /** False while a scene covers everything. */
    property bool playing: true
    /** The settings page's picture of it: people of its own, and nothing is told to the app. */
    property bool preview: false
    property var previewPeople: []
    /** A layout to show instead of the chosen one (the settings page's three small pictures). */
    property string onlyLayout: ""

    readonly property var cfg: Chiaki.live.values
    readonly property var session: preview ? null : Chiaki.session
    readonly property bool shared: !!session && session.coplayActive
    readonly property var talking: shared ? session.coplayTalking : ({})
    readonly property int camSerial: shared ? session.coplayCamSerial : 0

    // Everybody in the room, or just us; who asked to be left out of streams without name, picture and webcam
    readonly property var players: {
        if (preview)
            return previewPeople;
        if (!session)
            return [];
        const list = session.coplayPlayers;
        if (list.length === 0)
            return [session.coplayOwnPlayer()];
        return list.map((p) => (p.noStreams && !p.you)
            ? Object.assign({}, p, { name: qsTr("Player %1").arg(p.slot + 1), avatarUrl: "", camera: false })
            : p);
    }
    readonly property bool webcams: cfg.upright_webcams !== false
    readonly property bool controllers: cfg.upright_controllers !== false
    readonly property var lay: Layout.uprightLayout({
        layout: onlyLayout || cfg.upright_layout || "friends",
        people: players.length,
        cameras: players.some((p) => !!p.camera),
        webcams: webcams,
        controllers: controllers,
        clear: cfg.upright_clear !== false,
        card: card.visible
    })

    // The viewers' chat, as the Twitch elements have it for the wide picture (Chiaki.twitchElements.data)
    readonly property var said: !preview && Chiaki.twitchElements ? Chiaki.twitchElements.data : ({})
    /** An alert shows on this picture (UprightStage.qml says so). */
    property bool alertUp: false
    readonly property bool saidNow: !!said.chat_live || (!!Chiaki.twitchElements && Chiaki.twitchElements.active)

    // Colours and whose controller looks how, as the display on the wide picture (StreamHud.qml)
    readonly property var hud: Chiaki.hud ? Chiaki.hud.values : ({})
    readonly property string oneColour: hud.skin && hud.skin !== "auto" && hud.skin !== "own" && String(hud.skin).startsWith("PS5") ? hud.skin : ""
    readonly property var padColours: (Chiaki.settings.overlaySkins || []).filter((s) => String(s).startsWith("PS5"))
    readonly property color green: "#34d399"

    width: Layout.UPRIGHT_W
    height: Layout.UPRIGHT_H

    FontLoader {
        id: jakarta
        source: "qrc:/fonts/PlusJakartaSans.ttf"
    }
    readonly property string family: jakarta.status === FontLoader.Ready ? jakarta.font.family : ""

    component T: Text {
        color: "white"
        font.family: up.family
        font.weight: Font.ExtraBold
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }

    // ------------------------------------------------------------ where the game goes

    function tellGame() {
        if (preview)
            return;
        const g = lay.game;
        Chiaki.window.setUprightGame(Qt.rect(g.x / width, g.y / height, g.w / width, g.h / height), lay.whole,
                                     Qt.point((cfg.upright_x === undefined ? 50 : cfg.upright_x) / 100, (cfg.upright_y === undefined ? 50 : cfg.upright_y) / 100),
                                     (cfg.upright_zoom || 100) / 100, lay.blurred);
    }
    onLayChanged: tellGame()
    Component.onCompleted: tellGame()

    Connections {
        target: Chiaki.live
        function onValuesChanged() {
            up.tellGame();
        }
    }

    // ------------------------------------------------------------ the people

    property var padStates: ({})
    Timer {
        interval: 33
        repeat: true
        running: up.playing && up.controllers && !!up.session && up.lay.tiles.length > 0
        onTriggered: up.padStates = up.session ? up.session.coplayPadStates() : ({})
    }

    Repeater {
        model: up.playing ? up.players.slice(0, up.lay.tiles.length) : []

        Item {
            id: tile
            required property var modelData
            required property int index
            readonly property var at: up.lay.tiles[index] || { x: 0, y: 0, w: 0, h: 0 }
            readonly property bool isTalking: !!up.talking[String(modelData.slot)] || !!modelData.talking
            readonly property bool hasPad: up.controllers && (modelData.controller === undefined || modelData.controller !== 0)
            /** Its controller is drawn for a picture this wide: a third of the tile, never tiny, never huge. */
            readonly property real padWide: up.lay.camera ? Math.min(230, Math.max(96, at.w * 0.34), at.h * 0.62)
                                                          : Math.min(260, at.w * 0.86, (at.h - 60) * 1.24)

            x: at.x
            y: at.y
            width: at.w
            height: at.h

            Rectangle {
                id: face
                anchors.fill: parent
                visible: up.lay.camera
                radius: up.lay.radius
                color: "#1b1634"
                clip: true

                C.Avatar {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -tile.height * 0.05
                    width: Math.min(tile.width, tile.height) * 0.5
                    height: width
                    visible: !cam.visible
                    source: tile.modelData.avatarUrl || ""
                    name: tile.modelData.name || ""
                }

                Image {
                    id: cam
                    anchors.fill: parent
                    visible: !!tile.modelData.camera && status !== Image.Error
                    cache: false
                    fillMode: Image.PreserveAspectCrop
                    source: !tile.modelData.camera ? "" : tile.modelData.camUrl ? tile.modelData.camUrl
                          : "image://coplaycam/" + tile.modelData.slot + "/" + up.camSerial
                    layer.enabled: up.lay.radius > 0
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: corners
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1.0
                    }
                }

                Rectangle {
                    id: corners
                    anchors.fill: parent
                    radius: up.lay.radius
                    visible: false
                    layer.enabled: up.lay.radius > 0
                }

                // Under the name and the controller, so that both read on any webcam
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: Math.min(110, parent.height * 0.4)
                    radius: up.lay.radius
                    gradient: Gradient {
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 1; color: Qt.rgba(5 / 255, 3 / 255, 16 / 255, 0.6) }
                    }
                }
            }

            Item {
                visible: tile.hasPad
                width: tile.padWide
                height: pad.height * pad.scale
                x: up.lay.camera ? tile.width - width - 14 : (tile.width - width) / 2
                y: up.lay.camera ? tile.height - height - 6 : Math.max(0, tile.height - height - 58)

                C.PlayerPad {
                    id: pad
                    player: tile.modelData
                    oneColour: up.oneColour
                    colours: up.padColours
                    // Drawn at about its size, then fitted: skins and other shapes are a little wider or narrower
                    factor: tile.padWide / 807
                    scale: width > 0 ? parent.width / width : 1
                    transformOrigin: Item.TopLeft
                    pad: up.padStates[String(tile.modelData.slot)] || null
                }
            }

            Rectangle {
                readonly property real room: up.lay.camera && tile.hasPad ? tile.width - tile.padWide - 40 : tile.width - 24
                x: up.lay.camera ? 14 : (tile.width - width) / 2
                y: tile.height - height - (up.lay.camera ? 14 : 4)
                width: Math.max(0, Math.min(nameText.implicitWidth + 32, room))
                height: nameText.font.pixelSize + 20
                radius: height / 2
                visible: width > 50
                color: Qt.rgba(8 / 255, 6 / 255, 20 / 255, 0.74)

                T {
                    id: nameText
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    verticalAlignment: Text.AlignVCenter
                    text: tile.modelData.name || qsTr("Player %1").arg(tile.modelData.slot + 1)
                    font.pixelSize: tile.width > 420 ? 34 : tile.width > 300 ? 28 : 24
                }
            }

            // Who talks
            Rectangle {
                anchors.fill: parent
                visible: tile.isTalking && up.lay.camera
                radius: up.lay.radius
                color: "transparent"
                border.width: 7
                border.color: up.green
            }
        }
    }

    // ------------------------------------------------------------ the viewer queue: how to play along

    readonly property var queueData: {
        if (preview)
            return onlyLayout ? null : { title: qsTr("Play with %1").arg((previewPeople[0] || {}).name || ""), shown: "play.controltogether.com", rows: sampleRows() };
        const d = Chiaki.scenes ? Chiaki.scenes.data : ({});
        return d.queue && d.queue.title ? { title: d.queue.title, shown: d.joinShown || "", rows: d.qrRows || [] } : null;
    }

    /** Something that looks like a code, for the settings page's picture (it leads nowhere). */
    function sampleRows() {
        const n = 25;
        const corner = (x, y) => {
            const ring = Math.max(Math.abs(x - 3), Math.abs(y - 3));
            return ring === 3 || ring < 2 ? 1 : 0;
        };
        const out = [];
        for (let y = 0; y < n; ++y) {
            let row = "";
            for (let x = 0; x < n; ++x) {
                const cx = x < 8 ? x : n - 1 - x, cy = y < 8 ? y : n - 1 - y;
                const inCorner = cx < 8 && cy < 8 && !(x > 8 && y > 8);
                row += inCorner ? (cx < 7 && cy < 7 ? corner(cx, cy) : 0) : ((x * 7 + y * 13 + x * y * 5) % 11 < 5 ? 1 : 0);
            }
            out.push(row);
        }
        return out;
    }

    Rectangle {
        id: card
        visible: up.playing && !!up.queueData && up.cfg.upright_queue !== false
        x: up.lay.card.x
        y: up.lay.card.y - height
        width: cardRow.implicitWidth + 44
        height: 178
        radius: 34
        color: Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0.93)
        border.width: 2
        border.color: Qt.rgba(1, 1, 1, 0.13)

        Row {
            id: cardRow
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 24

            QrCode {
                width: 138
                height: 138
                visible: rows.length > 0
                rows: up.queueData ? up.queueData.rows : []
            }

            // Who watches on a phone cannot scan what the phone shows: the address comes first
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                T {
                    width: Math.min(implicitWidth, 780)
                    text: up.queueData ? up.queueData.title : ""
                    font.pixelSize: 40
                    font.weight: Font.Black
                }

                T {
                    width: Math.min(implicitWidth, 780)
                    text: up.queueData ? up.queueData.shown : ""
                    font.pixelSize: 35
                    color: "#cfe3ff"
                }

                T {
                    text: qsTr("Or scan it from another screen")
                    font.pixelSize: 25
                    font.weight: Font.Bold
                    color: "#a9a3cc"
                }
            }
        }
    }

    // An alert or the big message comes where the chat stands: it steps aside for them
    ChatLines {
        id: chatLines
        visible: up.playing && up.cfg.upright_chat !== false && up.saidNow && shown.length > 0
        opacity: up.alertUp || bigOne.there ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: 220 } }
        free: up.lay.chat.h
        x: up.lay.chat.x
        y: up.lay.chat.y - height
        lines: up.said.chat || []
        signs: up.said.chat_signs !== false
        most: 4
        size: 32
        room: up.lay.chat.w
        family: up.family
    }

    ChatBig {
        id: bigOne
        visible: there && up.playing && !up.alertUp
        x: (Layout.UPRIGHT_W - width) / 2
        y: up.lay.alert.y
        z: 5
        message: up.said.chat_big || ({})
        size: 42
        room: 860
        family: up.family
    }

    // ------------------------------------------------------------ emotes and entrances, over the game

    /** Both as on the wide picture (StreamHud.qml), which plays their sounds; nothing at all over "Game only". */
    readonly property bool lively: playing && !preview && shared && cfg.upright_layout !== "game"
    /** From the game's top to the chat the apps lay over it. */
    readonly property real gameTop: lay.game.y
    readonly property real gameRoom: Layout.UPRIGHT_CHAT - gameTop

    /** The packs and entrances that came as data, known to the motions before one plays. */
    readonly property var emotePacks: Pieces.packs(Chiaki.emotes)
    readonly property var entranceData: Pieces.entrances(Chiaki.entrances)

    property var emotes: []
    property real emoteNow: 0
    property int emoteCount: 0
    readonly property var emoteLanes: [0.3, 0.66, 0.48, 0.78, 0.22, 0.58, 0.4, 0.7]

    function nameOf(slot) {
        const p = players.find((x) => x.slot === slot);
        return p && p.name ? p.name : qsTr("Player %1").arg(slot + 1);
    }

    Connections {
        target: up.session
        enabled: up.lively
        function onCoplayEmote(e) {
            const now = Date.now();
            const list = up.emotes.filter((x) => now - x.start < Motion.EMOTE_SECONDS * 1000);
            up.emoteCount++;
            list.push({ key: up.emoteCount, slot: e.slot, pack: e.pack, emote: e.emote, start: now,
                        seed: (e.id * 7919 + e.slot * 131) | 0, lane: up.emoteCount % up.emoteLanes.length });
            up.emoteNow = now;
            up.emotes = list.slice(-12);
        }
    }

    FrameAnimation {
        running: up.emotes.length > 0
        onTriggered: {
            const now = Date.now();
            up.emoteNow = now;
            if (up.emotes.every((x) => now - x.start >= Motion.EMOTE_SECONDS * 1000))
                up.emotes = [];
        }
    }

    Repeater {
        model: up.lively ? up.emotes : []

        Item {
            id: flying
            required property var modelData
            readonly property real since: (up.emoteNow - modelData.start) / 1000
            readonly property var lift: Motion.floatFrame(since)
            visible: since < Motion.EMOTE_SECONDS
            width: 190
            height: 190
            x: Math.round(up.width * up.emoteLanes[modelData.lane] - width / 2)
            y: Math.round(up.gameTop + up.gameRoom * 0.55 - height / 2 + lift.y * height)
            scale: lift.s
            opacity: lift.o

            C.EmoteView {
                anchors.centerIn: parent
                size: flying.width
                pack: flying.modelData.pack
                emote: flying.modelData.emote
                seed: flying.modelData.seed
                elapsed: flying.since
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.bottom
                anchors.topMargin: 12
                width: whose.implicitWidth + 36
                height: 46
                radius: 23
                color: Qt.rgba(8 / 255, 6 / 255, 20 / 255, 0.74)
                opacity: flying.lift.label

                T {
                    id: whose
                    anchors.centerIn: parent
                    text: up.nameOf(flying.modelData.slot)
                    font.pixelSize: 26
                }
            }
        }
    }

    property var known: ({})
    property bool knownReady: false
    property var arrivals: []
    property var arriving: null
    property real arrivingFor: -1

    onPlayersChanged: {
        if (preview)
            return;
        if (!shared) {
            known = {};
            knownReady = false;
            arrivals = [];
            arriving = null;
            return;
        }
        // Not for everybody who was there before
        const now = {};
        for (const p of players) {
            now[p.slot] = true;
            if (knownReady && lively && !(p.slot in known) && hud.entrances !== false) {
                const id = p.entrance && /^[a-z0-9-]{1,32}$/.test(p.entrance) ? p.entrance : "hello";
                if (id !== "hello" && Chiaki.entrances)
                    Chiaki.entrances.want(id);
                arrivals = arrivals.concat([{ entrance: id, name: nameOf(p.slot), picture: p.avatarUrl || "",
                    accent: accents[p.slot % accents.length], seed: p.slot * 7, asked: Date.now() }]).slice(-6);
            }
        }
        known = now;
        if (players.length > 0)
            knownReady = true;
    }
    readonly property var accents: ["#5ff0ff", "#ff5fa2", "#34d399", "#ffd84d", "#c77dff", "#8c52ff", "#ff8a3d", "#4dd0e1"]

    FrameAnimation {
        running: up.arriving !== null || up.arrivals.length > 0
        onTriggered: {
            const now = Date.now();
            if (!up.arriving) {
                const next = up.arrivals[0];
                const ready = !Chiaki.entrances || Chiaki.entrances.ready(next.entrance);
                if (!ready && now - next.asked < 1500)
                    return;
                up.arrivals = up.arrivals.slice(1);
                up.arriving = Object.assign({}, next, { entrance: ready ? next.entrance : "hello", start: now });
            }
            const t = (now - up.arriving.start) / 1000;
            if (t > Entrance.ENTRANCE_SECONDS) {
                up.arriving = null;
                up.arrivingFor = -1;
            } else {
                up.arrivingFor = t;
            }
        }
    }

    C.EntranceView {
        y: up.gameTop
        width: parent.width
        height: up.gameRoom
        visible: up.lively && up.arriving !== null && up.arrivingFor >= 0
        entrance: up.arriving ? up.arriving.entrance : "hello"
        elapsed: up.arriving ? up.arrivingFor : -1
        seed: up.arriving ? up.arriving.seed : 0
        name: up.arriving ? up.arriving.name : ""
        picture: up.arriving ? up.arriving.picture : ""
        accent: up.arriving ? up.arriving.accent : "#8c52ff"
        atY: 0.4
        // Its banner is a little over seven of these wide
        unit: Math.min(up.gameRoom * 0.24, up.width / 8)
        art: (e, piece) => Chiaki.entrances ? Chiaki.entrances.picture(e, piece) : ""
        lookFont: up.arriving && Chiaki.entrances ? (up.entranceData, Chiaki.entrances.font(up.arriving.entrance)) : ""
    }
}
