import QtQuick
import QtQuick.Layouts
import QtQuick.Effects

import org.streetpea.chiaking

import "../controls" as C
import "LobbyLayout.js" as LobbyJs

// The lobby of the stream scenes (StreamScene.qml): everybody in the session as tiles with
// their webcam or picture, name, mic and who talks: up to 16 people with the host (a room
// through a relay), and 17 without overlapping in a 0.8.0 host's room. Laid out as
// Chiaki.scenes.lobbyLayout says: all alike in a grid, who talks big, or one person big, the
// others in a strip beside. The same layouts as the OBS page (res/overlay/scene.js) and the
// browser page (web/js/lobby.js), from LobbyLayout.js.
//
// On this computer's own screen (`scene.interactive`) it takes clicks, taps, keys and a
// controller: a person is big with a click (or A), back to everybody with another click or
// Escape (B); the switch in the corner chooses the layout, L1 / R1 go through them. What is
// chosen is this computer's own, and its stream and OBS show the same.
//
// Every colour comes from the look (scene.panel, scene.accent, ...); green, amber, red and LIVE
// keep their meaning in every look. Text always sits on a panel or a shade, never bare on a
// look's background picture.
Item {
    id: lobby

    /** The StreamScene this is drawn in: its colours, fonts and data. */
    required property var scene
    /** In the upright picture: on that scene's ground, its head in large words for a phone. */
    property bool upright: false

    readonly property var players: scene.players.slice(0, 17)
    /** A small window: a smaller head, no line at the foot. */
    readonly property bool compact: height < 900 || width < 1500
    /** A narrow one (a phone, a window standing upright): the layout switch on a line of its own. */
    readonly property bool narrow: width < 1250
    /** "grid", "talker" or "one". */
    readonly property string layoutMode: Chiaki.scenes && Chiaki.scenes.lobbyLayout ? Chiaki.scenes.lobbyLayout : "grid"
    /** Who is big: with "one" whom the viewer chose, with "talker" who talks (oneself left out where nobody watches). */
    readonly property int bigSlot: layoutMode === "one" ? (Chiaki.scenes ? Chiaki.scenes.lobbyFocus : -1)
                                 : layoutMode === "talker" ? (scene.viewers ? numberOr(scene.d.speaker, -1) : numberOr(scene.d.speakerOthers, -1)) : -1
    readonly property real gap: players.length > 9 ? 18 : (compact ? 20 : 28)

    function numberOr(v, fallback) {
        return v === undefined || v === null ? fallback : v;
    }

    /** slot -> {x, y, w, h, big} inside the stage; who left keeps theirs while fading. */
    property var place: ({})
    /** The tiles move to their new places only when the people or the layout change, not while the window is resized. */
    property bool moving: false
    /** Keys and a controller: the tile with the outline (-1: none), or one of the switch's choices. */
    property int navSlot: -1
    property int navChoice: -1
    property bool navShown: false

    readonly property var choices: [
        { id: "grid", name: qsTr("Grid") },
        { id: "talker", name: qsTr("Who talks") },
        { id: "one", name: qsTr("One person") }
    ]

    onPlayersChanged: sync()
    onLayoutModeChanged: relayout(true)
    onBigSlotChanged: relayout(true)
    Component.onCompleted: sync()

    /** Text in the scenes' font and the look's ink. */
    component T: Text {
        color: lobby.scene.ink
        font.family: lobby.scene.family
        font.weight: Font.Bold
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }

    ListModel {
        id: seats
    }

    Timer {
        id: movingTimer
        interval: 420
        onTriggered: lobby.moving = false
    }

    Timer {
        id: goneTimer
        interval: 320
        onTriggered: {
            for (let i = seats.count - 1; i >= 0; i--) {
                if (seats.get(i).gone)
                    seats.remove(i);
            }
        }
    }

    /** The players as tiles: the same tile stays with the same person, so that webcams keep running. */
    function sync() {
        relayout(true);
        const seen = {};
        for (let i = 0; i < players.length; i++) {
            const p = players[i];
            seen[p.slot] = true;
            const row = {
                slot: p.slot,
                name: p.name || "",
                avatarUrl: p.avatarUrl || "",
                camUrl: p.camUrl || "",
                camera: !!p.camera,
                host: !!p.host,
                live: !!p.live,
                muted: !!p.muted,
                talking: !!p.talking,
                gone: false
            };
            let at = -1;
            for (let j = 0; j < seats.count; j++) {
                if (seats.get(j).slot === p.slot) {
                    at = j;
                    break;
                }
            }
            if (at < 0) {
                seats.append(row);
                continue;
            }
            const now = seats.get(at);
            for (const key in row) {
                if (now[key] !== row[key])
                    seats.setProperty(at, key, row[key]);
            }
        }
        let leaving = false;
        for (let j = 0; j < seats.count; j++) {
            const s = seats.get(j);
            if (!seen[s.slot] && !s.gone) {
                seats.setProperty(j, "gone", true);
                leaving = true;
            }
        }
        if (leaving)
            goneTimer.restart();
        if (navSlot >= 0 && !seen[navSlot])
            navSlot = -1;
    }

    function relayout(animated) {
        if (animated) {
            moving = true;
            movingTimer.restart();
        }
        const slots = players.map((p) => p.slot);
        const next = LobbyJs.lobbyPlaces(slots, stage.width, stage.height, layoutMode, bigSlot, gap);
        // Who is leaving fades where they were
        for (const key in place) {
            if (next[key] === undefined && place[key])
                next[key] = place[key];
        }
        place = next;
    }

    function activate(slot) {
        if (!Chiaki.scenes)
            return;
        if (layoutMode === "one" && Chiaki.scenes.lobbyFocus === slot)
            Chiaki.scenes.focusLobby(-1);
        else
            Chiaki.scenes.focusLobby(slot);
    }

    function choose(id) {
        if (Chiaki.scenes)
            Chiaki.scenes.setLobbyLayout(id);
    }

    function presentPlaces() {
        const out = {};
        for (const p of players) {
            if (place[p.slot])
                out[p.slot] = place[p.slot];
        }
        return out;
    }

    /** Keys and a controller (StreamScene forwards them): arrows, Return (A), Escape (B), Page Up / Down (L1 / R1). */
    function keyPress(event) {
        if (!scene.interactive)
            return;
        const key = event.key;
        const dirs = {};
        dirs[Qt.Key_Left] = "left";
        dirs[Qt.Key_Right] = "right";
        dirs[Qt.Key_Up] = "up";
        dirs[Qt.Key_Down] = "down";
        const order = LobbyJs.lobbyOrder(presentPlaces());
        if (dirs[key] !== undefined) {
            event.accepted = true;
            navShown = true;
            const dir = dirs[key];
            if (navChoice >= 0) {
                if (dir === "left")
                    navChoice = Math.max(0, navChoice - 1);
                else if (dir === "right")
                    navChoice = Math.min(choices.length - 1, navChoice + 1);
                else if (dir === "down") {
                    navChoice = -1;
                    if (navSlot < 0 && order.length)
                        navSlot = order[0];
                }
                return;
            }
            if (navSlot < 0) {
                if (order.length)
                    navSlot = order[0];
                return;
            }
            const step = LobbyJs.lobbyStep(presentPlaces(), navSlot, dir);
            if (step >= 0)
                navSlot = step;
            else if (dir === "up")
                navChoice = Math.max(0, choices.findIndex((c) => c.id === layoutMode));
            return;
        }
        if (key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space || key === Qt.Key_Select) {
            event.accepted = true;
            navShown = true;
            if (navChoice >= 0)
                choose(choices[navChoice].id);
            else if (navSlot >= 0)
                activate(navSlot);
            else if (order.length)
                navSlot = order[0];
            return;
        }
        if (key === Qt.Key_Escape) {
            if (layoutMode === "one" && Chiaki.scenes) {
                Chiaki.scenes.focusLobby(-1);
                event.accepted = true;
            } else if (layoutMode === "talker") {
                choose("grid");
                event.accepted = true;
            } else if (navShown) {
                navShown = false;
                navChoice = -1;
                event.accepted = true;
            }
            return;
        }
        if (key === Qt.Key_PageUp || key === Qt.Key_PageDown) {
            event.accepted = true;
            const at = Math.max(0, choices.findIndex((c) => c.id === layoutMode));
            const to = (at + (key === Qt.Key_PageDown ? 1 : choices.length - 1)) % choices.length;
            choose(choices[to].id);
        }
    }

    // ------------------------------------------------------------ the ground

    Rectangle {
        anchors.fill: parent
        visible: !lobby.upright
        color: scene.ground

        Canvas {
            id: glows
            anchors.fill: parent
            visible: scene.backdrop.length === 0
            readonly property color ca: scene.a(scene.accent, 0.26)
            readonly property color cb: scene.a(scene.accent2, 0.16)
            onCaChanged: requestPaint()
            onCbChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                const glow = (x, y, rx, c) => {
                    const g = ctx.createRadialGradient(x, y, 0, x, y, rx);
                    g.addColorStop(0, c);
                    g.addColorStop(0.7, "rgba(0,0,0,0)");
                    ctx.fillStyle = g;
                    ctx.fillRect(0, 0, width, height);
                };
                glow(0, 0, 1100, ca);
                glow(width, height, 950, cb);
            }
        }

        // A look's own picture: in place of the ground and its glows, under everything else
        Image {
            anchors.fill: parent
            visible: scene.backdrop.length > 0
            source: scene.backdrop
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: lobby.upright ? 0 : lobby.compact ? 32 : 56
        anchors.rightMargin: lobby.upright ? 0 : lobby.compact ? 32 : 56
        anchors.topMargin: lobby.upright ? 0 : lobby.compact ? 24 : 36
        anchors.bottomMargin: lobby.upright ? 0 : lobby.compact ? 24 : 36
        spacing: lobby.compact ? 18 : 24

        // ------------------------------------------------------------ the head

        RowLayout {
            visible: lobby.upright
            Layout.fillWidth: true
            spacing: 24

            T {
                Layout.maximumWidth: lobby.width * 0.72
                text: scene.heading(scene.texts.lobby_title)
                font.pixelSize: 58 * scene.faceSize
                font.weight: scene.faceOn ? scene.face.weight : Font.ExtraBold
                font.family: scene.faceOn ? scene.face.family : scene.family
                font.letterSpacing: scene.faceOn ? scene.face.tracking : 0
            }

            T {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                text: scene.texts.lobby_line || ""
                color: scene.soft
                font.pixelSize: 34
            }
        }

        Rectangle {
            visible: !lobby.upright
            Layout.fillWidth: true
            Layout.preferredHeight: headRow.implicitHeight + (lobby.compact ? 24 : 28)
            radius: lobby.compact ? 20 : 24
            color: scene.a(scene.panel, 0.9)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)

            GridLayout {
                id: headRow
                /** The icon, the titles and who is in the voice chat; the switch beside them or below. */
                readonly property int firstLine: (brandIcon.visible ? 1 : 0) + 1 + (voicePill.visible ? 1 : 0)
                anchors.fill: parent
                anchors.leftMargin: lobby.compact ? 18 : 24
                anchors.rightMargin: lobby.compact ? 14 : 18
                anchors.topMargin: lobby.compact ? 12 : 14
                anchors.bottomMargin: lobby.compact ? 12 : 14
                columns: lobby.narrow ? firstLine : firstLine + 1
                columnSpacing: lobby.compact ? 16 : 22
                rowSpacing: 14

                Image {
                    id: brandIcon
                    visible: scene.d.showBrand !== false
                    Layout.preferredWidth: lobby.compact ? 40 : 50
                    Layout.preferredHeight: Layout.preferredWidth
                    sourceSize: Qt.size(112, 112)
                    source: "qrc:/icons/ui/app-icon.svg"
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 120
                    spacing: 2

                    T {
                        Layout.fillWidth: true
                        text: scene.heading(scene.texts.lobby_title)
                        font.pixelSize: (lobby.compact ? 30 : 36) * scene.faceSize
                        font.weight: scene.faceOn ? scene.face.weight : Font.ExtraBold
                        font.family: scene.faceOn ? scene.face.family : scene.family
                        font.letterSpacing: scene.faceOn ? scene.face.tracking : 0
                    }

                    T {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: [scene.d.roomTitle || "", scene.texts.lobby_line || ""].filter((x) => x).join(" · ")
                        color: scene.soft
                        font.pixelSize: lobby.compact ? 17 : 20
                        font.weight: Font.DemiBold
                    }
                }

                // Who is in the voice chat (green keeps its meaning)
                Rectangle {
                    id: voicePill
                    visible: (scene.d.inVoice || 0) > 0
                    Layout.preferredHeight: lobby.compact ? 40 : 46
                    Layout.preferredWidth: voiceRow.implicitWidth + (lobby.compact ? 30 : 38)
                    radius: height / 2
                    color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.12)
                    border.width: 1
                    border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.45)

                    Row {
                        id: voiceRow
                        anchors.centerIn: parent
                        spacing: 10

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 12
                            height: 12
                            radius: 6
                            color: scene.good
                        }

                        T {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("%1 in voice chat").arg(scene.d.inVoice || 0)
                            color: "#d7fbe9"
                            font.pixelSize: lobby.compact ? 17 : 20
                        }
                    }
                }

                // The layouts, on this computer's screen only
                ColumnLayout {
                    visible: scene.interactive
                    Layout.columnSpan: lobby.narrow ? headRow.firstLine : 1
                    Layout.alignment: lobby.narrow ? Qt.AlignLeft : Qt.AlignRight
                    spacing: 6

                    Rectangle {
                        Layout.alignment: lobby.narrow ? Qt.AlignLeft : Qt.AlignRight
                        Layout.preferredHeight: lobby.compact ? 44 : 48
                        Layout.preferredWidth: choiceRow.implicitWidth + 8
                        radius: height / 2
                        color: scene.a(scene.shade, 0.7)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.12)

                        Row {
                            id: choiceRow
                            anchors.centerIn: parent
                            spacing: 2

                            Repeater {
                                model: lobby.choices

                                Rectangle {
                                    id: choice
                                    required property var modelData
                                    required property int index
                                    readonly property bool chosen: lobby.layoutMode === modelData.id
                                    readonly property bool outlined: lobby.navShown && lobby.navChoice === index
                                    readonly property color inkHere: chosen ? scene.ink : (choiceMouse.containsMouse ? scene.inkSoft : scene.soft)
                                    height: lobby.compact ? 36 : 40
                                    width: choiceLine.implicitWidth + (lobby.compact ? 28 : 36)
                                    radius: height / 2
                                    color: chosen ? scene.a(scene.accentDeep, choiceMouse.pressed ? 0.75 : 0.95)
                                         : choiceMouse.pressed ? scene.a(scene.accent, 0.22)
                                         : choiceMouse.containsMouse ? scene.a(scene.accent, 0.14) : "transparent"
                                    border.width: chosen ? 1 : 0
                                    border.color: scene.a(scene.accent, 0.7)

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: -4
                                        radius: height / 2
                                        color: "transparent"
                                        visible: choice.outlined
                                        border.width: 3
                                        border.color: scene.highlight
                                    }

                                    Row {
                                        id: choiceLine
                                        anchors.centerIn: parent
                                        spacing: 10

                                        // The layout as a small drawing of itself
                                        Item {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 22
                                            height: 16
                                            visible: choice.modelData.id !== "talker"

                                            Repeater {
                                                model: choice.modelData.id === "grid" ? [[0, 0, 10, 7], [12, 0, 10, 7], [0, 9, 10, 7], [12, 9, 10, 7]]
                                                     : [[0, 0, 14, 16], [16, 0, 6, 7], [16, 9, 6, 7]]

                                                Rectangle {
                                                    required property var modelData
                                                    x: modelData[0]
                                                    y: modelData[1]
                                                    width: modelData[2]
                                                    height: modelData[3]
                                                    radius: 2
                                                    color: choice.inkHere
                                                }
                                            }
                                        }

                                        C.Icon {
                                            anchors.verticalCenter: parent.verticalCenter
                                            visible: choice.modelData.id === "talker"
                                            iconName: "mic"
                                            size: 20
                                            color: choice.inkHere
                                        }

                                        T {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: choice.modelData.name
                                            color: choice.inkHere
                                            font.pixelSize: lobby.compact ? 17 : 20
                                        }
                                    }

                                    MouseArea {
                                        id: choiceMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            lobby.navShown = false;
                                            lobby.choose(choice.modelData.id);
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // What the layout does and how to get back: the switch's explaining line
                    T {
                        Layout.alignment: lobby.narrow ? Qt.AlignLeft : Qt.AlignRight
                        Layout.maximumWidth: lobby.narrow ? lobby.width - 140 : lobby.width * 0.42
                        visible: !lobby.compact || lobby.height > 640
                        color: scene.dim
                        font.pixelSize: lobby.compact ? 15 : 16
                        font.weight: Font.DemiBold
                        horizontalAlignment: lobby.narrow ? Text.AlignLeft : Text.AlignRight
                        text: lobby.layoutMode === "one" ? qsTr("One person big. Click them again or press Esc for everybody.")
                            : lobby.layoutMode === "talker" ? qsTr("Who talks is big. Click someone to keep them big.")
                            : qsTr("Everybody alike. Click someone to see them big.")
                    }
                }
            }
        }

        // ------------------------------------------------------------ the people

        Item {
            id: stage
            Layout.fillWidth: true
            Layout.fillHeight: true
            onWidthChanged: lobby.relayout(false)
            onHeightChanged: lobby.relayout(false)

            Repeater {
                model: seats

                Item {
                    id: tile
                    required property int slot
                    required property string name
                    required property string avatarUrl
                    required property string camUrl
                    required property bool camera
                    required property bool host
                    required property bool live
                    required property bool muted
                    required property bool talking
                    required property bool gone

                    readonly property var r: lobby.place[slot] || null
                    readonly property bool big: !!r && !!r.big
                    /** Placed once: from then on it moves to new places instead of jumping. */
                    property bool placed: false
                    onRChanged: if (r && !placed) Qt.callLater(() => { tile.placed = true; })
                    readonly property bool outlined: lobby.navShown && lobby.navChoice < 0 && lobby.navSlot === slot
                    readonly property real tileRadius: Math.max(10, Math.min(28, Math.min(width, height) * 0.09))
                    /** The name plate's height: smaller tiles, smaller plates. */
                    readonly property real plate: Math.max(26, Math.min(big ? 64 : 54, height * 0.16))
                    property bool shownYet: false

                    x: r ? r.x : 0
                    y: r ? r.y : 0
                    width: r ? r.w : 0
                    height: r ? r.h : 0
                    z: big ? 1 : 0
                    opacity: shownYet && !gone && r ? 1 : 0
                    scale: !shownYet || gone ? 0.94 : (tileMouse.pressed ? 0.985 : 1)
                    Component.onCompleted: {
                        shownYet = true;
                        if (r)
                            placed = true;
                    }

                    Behavior on x { enabled: lobby.moving && tile.placed; NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: lobby.moving && tile.placed; NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                    Behavior on width { enabled: lobby.moving && tile.placed; NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                    Behavior on height { enabled: lobby.moving && tile.placed; NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 260 } }
                    Behavior on scale { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

                    // A dark edge first, so that the ring and the outline stand out on any picture
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: tile.tileRadius + 3
                        color: scene.a(scene.shade, 0.55)
                    }

                    // Who talks: a green ring and a soft glow (green keeps its meaning in every look)
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -9
                        radius: tile.tileRadius + 9
                        color: "transparent"
                        border.width: 6
                        border.color: Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.28)
                        visible: tile.talking
                    }

                    Rectangle {
                        id: face
                        anchors.fill: parent
                        radius: tile.tileRadius
                        color: scene.a(scene.panel, 0.96)
                        clip: true

                        // The webcam, with the tile's round corners
                        Image {
                            id: cam
                            anchors.fill: parent
                            visible: false
                            layer.enabled: true
                            cache: false
                            fillMode: Image.PreserveAspectCrop
                            // Webcams of the session: the picture's number goes up with every frame
                            source: !tile.camera ? ""
                                  : tile.camUrl.indexOf("image://coplaycam/") === 0 ? "image://coplaycam/" + tile.slot + "/" + scene.camSerial
                                  : tile.camUrl
                        }

                        Rectangle {
                            id: camMask
                            anchors.fill: parent
                            radius: tile.tileRadius
                            visible: false
                            layer.enabled: true
                        }

                        MultiEffect {
                            anchors.fill: parent
                            source: cam
                            visible: tile.camera && cam.status === Image.Ready
                            maskEnabled: true
                            maskSource: camMask
                            maskThresholdMin: 0.5
                            maskSpreadAtMin: 1.0
                        }

                        // Without a webcam: the picture, or the initial in the look's colours
                        Item {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -tile.plate * 0.3
                            visible: !tile.camera || cam.status !== Image.Ready
                            width: Math.max(28, Math.min(tile.big ? 280 : 200, tile.height * (tile.big ? 0.46 : 0.5), tile.width * 0.6))
                            height: width

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: -Math.max(3, parent.width * 0.03)
                                radius: width / 2
                                color: "transparent"
                                border.width: Math.max(2, parent.width * 0.025)
                                border.color: tile.talking ? scene.good : scene.a(scene.accent, 0.55)
                            }

                            Rectangle {
                                anchors.fill: parent
                                radius: width / 2
                                visible: !tile.avatarUrl || picture.status !== Image.Ready
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: scene.accentDeep }
                                    GradientStop { position: 1.0; color: Qt.darker(scene.accentDeep, 1.35) }
                                }

                                T {
                                    anchors.centerIn: parent
                                    text: (tile.name || "?").trim().charAt(0).toUpperCase() || "?"
                                    color: scene.ink
                                    font.pixelSize: Math.round(parent.height * 0.44)
                                    font.weight: Font.ExtraBold
                                }
                            }

                            // Their own picture as a circle
                            Image {
                                id: picture
                                anchors.fill: parent
                                visible: false
                                source: tile.avatarUrl
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 320
                                sourceSize.height: 320
                                layer.enabled: true
                            }

                            Rectangle {
                                id: circle
                                anchors.fill: parent
                                radius: width / 2
                                visible: false
                                layer.enabled: true
                            }

                            MultiEffect {
                                anchors.fill: parent
                                source: picture
                                visible: !!tile.avatarUrl && picture.status === Image.Ready
                                maskEnabled: true
                                maskSource: circle
                                maskThresholdMin: 0.5
                                maskSpreadAtMin: 1.0
                            }
                        }

                        // The name plate: on a shade, so that it reads on any webcam
                        Rectangle {
                            x: Math.round(tile.plate * 0.42)
                            y: parent.height - Math.round(tile.plate * 0.38) - height
                            height: tile.plate
                            width: Math.min(plateRow.implicitWidth + tile.plate * 0.66, parent.width - tile.plate * 0.84)
                            radius: height / 2
                            color: scene.a(scene.shade, 0.78)
                            visible: tile.width > 70

                            Row {
                                id: plateRow
                                anchors.verticalCenter: parent.verticalCenter
                                x: tile.plate * 0.3
                                spacing: tile.plate * 0.22
                                width: Math.min(implicitWidth, parent.width - tile.plate * 0.5)

                                C.Icon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    iconName: tile.muted ? "mic-off" : "mic"
                                    size: Math.round(tile.plate * 0.42)
                                    // Green and red keep their meaning
                                    color: tile.talking ? scene.good : (tile.muted ? scene.bad : scene.inkSoft)
                                }

                                T {
                                    id: plateName
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: tile.name
                                    font.pixelSize: Math.round(tile.plate * 0.48)
                                    width: Math.min(implicitWidth, tile.width - tile.plate * 1.3 - (tag.visible ? tag.width + tile.plate * 0.22 : 0) - tile.plate * 0.64)
                                }

                                // The host's mark in the look's colour; LIVE keeps its red
                                Rectangle {
                                    id: tag
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: (tile.host || tile.live) && tile.width > 150
                                    height: Math.round(tile.plate * 0.56)
                                    width: tagText.implicitWidth + height * 0.7
                                    radius: height * 0.36
                                    color: tile.live ? "#e91916" : scene.a(scene.accentDeep, 0.95)
                                    border.width: tile.live ? 0 : 1
                                    border.color: scene.a(scene.accent, 0.7)

                                    T {
                                        id: tagText
                                        anchors.centerIn: parent
                                        text: tile.live ? qsTr("LIVE") : qsTr("HOST")
                                        color: tile.live ? "white" : scene.ink
                                        font.pixelSize: Math.max(10, Math.round(tile.plate * 0.3))
                                        font.weight: Font.ExtraBold
                                        font.letterSpacing: 1.4
                                    }
                                }
                            }
                        }
                    }

                    // The tile's edge: green while they talk, the look's accent under the pointer
                    Rectangle {
                        anchors.fill: parent
                        radius: tile.tileRadius
                        color: "transparent"
                        border.width: tile.talking ? Math.max(3, Math.min(6, tile.height * 0.025)) : (tileMouse.containsMouse ? 3 : 1)
                        border.color: tile.talking ? scene.good : (tileMouse.containsMouse ? scene.a(scene.accent, 0.9) : Qt.rgba(1, 1, 1, 0.12))
                    }

                    // Keys and a controller: the tile they are on
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -7
                        radius: tile.tileRadius + 7
                        color: "transparent"
                        visible: tile.outlined
                        border.width: 4
                        border.color: scene.highlight
                    }

                    MouseArea {
                        id: tileMouse
                        anchors.fill: parent
                        enabled: scene.interactive && !tile.gone
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onPositionChanged: lobby.navShown = false
                        onClicked: {
                            lobby.navShown = false;
                            lobby.navSlot = tile.slot;
                            lobby.activate(tile.slot);
                        }
                    }
                }
            }
        }

        // For a moment when it comes up: what this screen is and how to get to the menu. It
        // takes a row of its own; once it has faded, the people move into the room it leaves.
        Item {
            id: noteRow
            /** The note shows (6 seconds), and its row is there (a moment longer, while it fades). */
            property bool up: lobby.scene.note.length > 0
            property bool open: up
            Layout.fillWidth: true
            Layout.preferredHeight: note.height
            visible: open

            Rectangle {
                id: note
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                opacity: noteRow.up ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 380 } }
                height: lobby.compact ? 50 : 58
                width: Math.min(parent.width - 40, noteText.implicitWidth + 56)
                radius: height / 2
                color: scene.a(scene.shade, 0.9)
                border.width: 1
                border.color: scene.a(scene.accent, 0.6)

                T {
                    id: noteText
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 40)
                    text: lobby.scene.note
                    color: scene.inkSoft
                    font.pixelSize: lobby.compact ? 18 : 21
                }
            }

            Timer {
                interval: 6000
                running: noteRow.up
                onTriggered: noteRow.up = false
            }

            Timer {
                interval: 420
                running: !noteRow.up && noteRow.open
                onTriggered: {
                    // The people move into the room, as when somebody comes or goes
                    lobby.moving = true;
                    movingTimer.restart();
                    noteRow.open = false;
                }
            }
        }

        // ------------------------------------------------------------ the foot, for viewers
        // A pill as wide as what it says: the game that comes next and how to join

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: 58
            Layout.preferredWidth: Math.min(lobby.width - 112, footRow.implicitWidth + 52)
            visible: scene.viewers && !lobby.compact
            radius: height / 2
            color: scene.a(scene.panel, 0.9)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)
            clip: true

            Row {
                id: footRow
                anchors.centerIn: parent
                spacing: 16

                Image {
                    visible: !!scene.d.gamePicture
                    anchors.verticalCenter: parent.verticalCenter
                    width: 64
                    height: 36
                    fillMode: Image.PreserveAspectCrop
                    source: scene.d.gamePicture || ""
                }

                Text {
                    visible: !!scene.d.game
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.StyledText
                    font.family: scene.family
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                    color: scene.soft
                    text: qsTr("Next up: %1").arg("<font color=\"" + scene.ink + "\"><b>" + scene.escaped(scene.d.game || "") + "</b></font>")
                }

                Rectangle {
                    visible: !!scene.d.game
                    anchors.verticalCenter: parent.verticalCenter
                    width: 5
                    height: 5
                    radius: 2.5
                    color: scene.dim
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.StyledText
                    font.family: scene.family
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                    color: scene.soft
                    text: scene.joinWhat() + (scene.joinWhere() ? "<font color=\"" + scene.ink + "\">" + scene.escaped(scene.joinWhere()) + "</font>" : "")
                }
            }
        }
    }
}
