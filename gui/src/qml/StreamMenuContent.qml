import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C
import "picturewords.js" as PictureWords

// The stream menu (⌘O / Ctrl+O, or the controller combo), laid over the game picture:
// the connection and the two ways out along the top, Play Together in a panel at the
// side (PlayTogetherBar), and sound, picture, quality and overlays in a dock along the
// bottom. Shown inside the stream window, or with some renderers in a window of its own
// that covers the game picture (StreamMenuWindow). Every control can be reached with the
// arrow keys / D-pad; Escape or Circle goes back to the game.
FocusScope {
    id: streamMenu

    // As the pages have it: the menu lies in a popup or in a window of its own, where nothing hands it down
    Material.theme: Material.Dark
    Material.accent: "#8c52ff"
    Material.primary: "#161230"
    Material.background: "#0d0b1f"

    /** Gets the focus when the menu opens. */
    readonly property Item initialFocusItem: resumeButton
    /** Bind to whether the menu is open: it slides in and out by itself. */
    property bool shown: false

    /** The menu has slid out after `shown` went false. */
    signal hidden()
    signal closeRequested()
    signal displaySettingsRequested()
    signal placeboSettingsRequested()
    signal displayPanelRequested()
    signal mainViewRequested()
    signal chatRequested()
    signal friendsRequested()
    signal musicRequested()
    signal queueRequested()
    /** A settings page in front of the game (StreamSettingsWindow.qml): Voice & webcam, Keyboard & mouse, Controllers. */
    signal voiceSettingsRequested()
    /** Your style (the emotes' settings), from React. */
    signal styleSettingsRequested()
    signal sourceRequested()
    signal keysSettingsRequested()
    signal controllersSettingsRequested()
    /** Live streaming: where the stream goes and how it looks. */
    signal liveSettingsRequested()
    /** A page about what viewers see: "scenes", "sources", "alerts" (StreamSettingsWindow.qml). */
    signal streamPageRequested(string page)
    /** Drag the things on the game picture into place. */
    signal arrangeRequested()

    readonly property var session: Chiaki.session
    readonly property bool connected: !!session && session.connected
    readonly property bool guest: !!session && session.coplayGuest
    readonly property bool together: !!session && session.coplayActive
    readonly property bool hosting: together && session.coplayHosting
    readonly property bool padConnected: Chiaki.controllers.length > 0
    /** The game's picture shows on this computer: not controller only. */
    readonly property bool pictureShown: !!session && !session.pictureOff
    /** Which picture the host sends this guest, and why, in the page's words (streamsession_picture.cpp). */
    readonly property var hostPicture: PictureWords.pictureWords(guest ? session.coplayPicture : null)

    // ------------------------------------------------------------ where things go

    readonly property int margin: 16
    /** Too narrow for the panel beside the game: it takes the width between top bar and dock. */
    readonly property bool narrow: width < 800
    readonly property bool panelShown: !!session
    readonly property int panelWidth: narrow ? width - 2 * margin : Math.round(Math.max(368, Math.min(420, width * 0.2875)))
    /** What the panel takes from the width of the top bar and the dock. */
    readonly property int sideWidth: panelShown && !narrow ? panelWidth + margin : 0

    // Slides in and out
    property real reveal: shown ? 1 : 0
    Behavior on reveal {
        NumberAnimation {
            duration: 220
            easing.type: Easing.OutCubic
            onRunningChanged: {
                if (!running && !streamMenu.shown)
                    streamMenu.hidden();
            }
        }
    }

    onShownChanged: {
        // A place that needs the player (a stream key that stopped working): the live panel is open at once
        livePanel.active = shown && Chiaki.live.live && Object.values(Chiaki.live.placeStates).some((s) => s.state === "failed" || s.state === "missing");
        if (!shown)
            closeMenus();
    }

    function setVolume(v) {
        Chiaki.settings.audioVolume = Math.max(0, Math.min(128, Math.round(v)));
    }

    function setZoom(v) {
        const z = Math.max(-1, Math.min(4, Math.round(v * 100) / 100));
        Chiaki.window.ZoomFactor = z;
        Chiaki.settings.sZoomFactor = z;
    }

    function leave() {
        if (Chiaki.session)
            Chiaki.window.close(); // asks first, depending on the settings
        else
            mainViewRequested();
    }

    function closeMenus() {
        // The menu goes (Escape, Ctrl+O): the mode question with it, unanswered
        if (gcModeQuestion.opened) {
            gcModeQuestion.chosen = false;
            gcModeQuestion.close();
        }
        if (gcPowerQuestion.opened) {
            gcPowerQuestion.chosen = false;
            gcPowerQuestion.close();
        }
        if (gcGamesBox.opened) {
            gcGamesBox.chosen = -1;
            gcGamesBox.close();
        }
        gcMenu.close();
        panel.closeMenus();
        controllerMenu.close();
        overlaysMenu.close();
        qualityCombo.popup.close();
    }

    // ------------------------------------------------------------ keys and controller
    //
    // Up and Down move along the focus chain (each control does that itself, see
    // controls/FocusChain.qml), and so do Left and Right where a control leaves them to us.
    // The chain runs: End session, Back to game, the panel from top to bottom, the dock from
    // left to right. Back to game gets the focus first; Down from it goes into the panel and
    // Right to End session, so that the way out is never one key away by accident.

    property point lastFocusPoint: Qt.point(0, 0)
    property bool lastFocusRing: false
    /** What had the focus last: when it goes away, the focus goes to what is closest. */
    property Item lastFocusItem: null

    function contains(item) {
        for (let p = item; p; p = p.parent) {
            if (p === streamMenu)
                return true;
        }
        return false;
    }

    /** The window's root, or something else the menu sits in: the focus fell out of the menu. */
    function isAbove(item) {
        for (let p = streamMenu.parent; p; p = p.parent) {
            if (p === item)
                return true;
        }
        return false;
    }

    function focusItem(item) {
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function step(item, forward) {
        const next = item.nextItemInFocusChain(forward);
        if (next && next !== leaveButton && contains(next))
            focusItem(next);
    }

    /**
     * The focus is on something that went away (a button that hid, a knock that was
     * answered), or it fell out of the menu when one of its lists closed: it goes to
     * whatever is closest to where it was, with the ring if the ring was showing.
     */
    function recoverFocus() {
        const w = streamMenu.Window.window;
        if (!shown || !w)
            return;
        const now = w.activeFocusItem;
        if (now && now !== streamMenu && !isAbove(now) && now.visible)
            return;
        let best = null;
        let bestDistance = Infinity;
        let item = leaveButton;
        for (let i = 0; i < 300 && item; ++i) {
            if (contains(item) && item.visible && item.enabled) {
                const c = item.mapToItem(streamMenu, item.width / 2, item.height / 2);
                const d = Math.pow(c.x - lastFocusPoint.x, 2) + Math.pow(c.y - lastFocusPoint.y, 2);
                if (d < bestDistance) {
                    best = item;
                    bestDistance = d;
                }
            }
            item = item.nextItemInFocusChain(true);
            if (item === leaveButton)
                break;
        }
        const target = best || resumeButton;
        target.forceActiveFocus(lastFocusRing ? Qt.TabFocusReason : Qt.OtherFocusReason);
    }

    function focusMoved() {
        const w = streamMenu.Window.window;
        if (!shown || !w)
            return;
        const item = w.activeFocusItem;
        if (item && item !== streamMenu && contains(item)) {
            lastFocusItem = item;
            lastFocusPoint = item.mapToItem(streamMenu, item.width / 2, item.height / 2);
            lastFocusRing = item.visualFocus === true;
            panel.ensureVisible(item);
        } else if (!item || item === streamMenu || isAbove(item)) {
            recoverTimer.restart();
        }
    }

    // After the layouts have caught up with what came and went, so that "closest" is right
    Timer {
        id: recoverTimer
        interval: 50
        onTriggered: streamMenu.recoverFocus()
    }

    Connections {
        target: streamMenu.Window.window
        ignoreUnknownSignals: true
        function onActiveFocusItemChanged() { streamMenu.focusMoved(); }
    }

    // Qt leaves the focus on a button that hides: it would go on from there unseen
    Connections {
        target: streamMenu.lastFocusItem
        ignoreUnknownSignals: true
        function onVisibleChanged() {
            if (streamMenu.lastFocusItem && !streamMenu.lastFocusItem.visible)
                recoverTimer.restart();
        }
    }

    Keys.onPressed: (event) => {
        const key = event.key;
        if (key === Qt.Key_Escape || key === Qt.Key_Menu) {
            streamMenu.closeRequested();
            event.accepted = true;
            return;
        }
        if (key !== Qt.Key_Left && key !== Qt.Key_Right && key !== Qt.Key_Up && key !== Qt.Key_Down)
            return;
        event.accepted = true;
        const w = streamMenu.Window.window;
        const item = w ? w.activeFocusItem : null;
        if (!item || item === streamMenu || !streamMenu.contains(item) || !item.visible) {
            streamMenu.lastFocusRing = true;
            streamMenu.recoverFocus();
            return;
        }
        // Writing: the arrows move in the text
        if (item.readOnly === false && item.cursorPosition !== undefined)
            return;
        if (item === resumeButton || item === leaveButton) {
            if (key === Qt.Key_Right && item === resumeButton)
                streamMenu.focusItem(leaveButton);
            else if (key === Qt.Key_Left && item === leaveButton)
                streamMenu.focusItem(resumeButton);
            else if (key === Qt.Key_Down)
                streamMenu.step(resumeButton, true);
            return;
        }
        if (key === Qt.Key_Left || key === Qt.Key_Right)
            streamMenu.step(item, key === Qt.Key_Right);
    }

    // ------------------------------------------------------------ building blocks

    /** A button of the dock: an icon, or a word with an icon, 36 px high. */
    component DockButton: AbstractButton {
        id: db
        property string iconName
        /** Says what it does in a tooltip and to screen readers. */
        property string tip
        // `checked` shows a switch that is on (the console's microphone); a click does not change it
        /** Opens a list. */
        property bool chevron: false
        property bool firstInFocusChain: false
        property bool lastInFocusChain: false

        implicitHeight: 36
        implicitWidth: text.length > 0 ? dbRow.implicitWidth + 22 : 36
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        font.pixelSize: 13
        font.weight: Font.Bold
        opacity: enabled ? 1 : 0.45
        Accessible.name: tip.length > 0 ? tip : text
        ToolTip.visible: hovered && tip.length > 0
        ToolTip.text: tip
        ToolTip.delay: 600

        Keys.onPressed: (event) => C.FocusChain.handle(db, event)

        background: Item {
            Rectangle {
                anchors.fill: parent
                radius: 10
                color: db.checked ? Qt.rgba(122 / 255, 60 / 255, 245 / 255, db.hovered ? 0.45 : 0.35)
                     : Qt.rgba(1, 1, 1, db.down ? 0.14 : db.hovered ? 0.11 : (db.text.length > 0 ? 0.05 : 0.07))
                border.width: db.checked || db.text.length > 0 ? 1 : 0
                border.color: db.checked ? Qt.rgba(140 / 255, 82 / 255, 1, 0.7) : Qt.rgba(1, 1, 1, 0.12)
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -4
                radius: 14
                color: "transparent"
                border.width: 2
                border.color: C.Theme.focus
                visible: db.visualFocus
            }
        }

        contentItem: Item {
            Row {
                id: dbRow
                anchors.centerIn: parent
                spacing: 6

                C.Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: db.iconName.length > 0
                    iconName: db.iconName
                    size: db.text.length > 0 ? 15 : 17
                    color: db.checked ? "#ffffff" : db.text.length > 0 ? "#cdb6ff" : "#d9d5f2"
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: text.length > 0
                    textFormat: Text.PlainText
                    text: db.text
                    font: db.font
                    color: C.Theme.text
                }

                C.Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: db.chevron
                    iconName: "chevron-down"
                    size: 14
                    color: C.Theme.textSoft
                }
            }
        }
    }

    /** A thin upright line between the groups of the dock. */
    component DockLine: Item {
        implicitWidth: 3
        implicitHeight: 36

        Rectangle {
            anchors.centerIn: parent
            width: 1
            height: 26
            color: Qt.rgba(1, 1, 1, 0.12)
        }
    }

    /** A bar to drag, for the mouse: the buttons beside it are for the keys and the controller. */
    component DockSlider: C.Slider {
        id: ds
        focusPolicy: Qt.NoFocus
        implicitWidth: 88
        implicitHeight: 36
        padding: 0

        background: Rectangle {
            x: ds.leftPadding
            y: ds.topPadding + ds.availableHeight / 2 - height / 2
            width: ds.availableWidth
            height: 6
            radius: 3
            color: Qt.rgba(1, 1, 1, 0.14)

            Rectangle {
                width: ds.visualPosition * parent.width
                height: parent.height
                radius: 3
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: C.Theme.brandFrom }
                    GradientStop { position: 1.0; color: C.Theme.brandTo }
                }
            }
        }

        handle: Rectangle {
            x: ds.leftPadding + ds.visualPosition * (ds.availableWidth - width)
            y: ds.topPadding + ds.availableHeight / 2 - height / 2
            width: 14
            height: 14
            radius: 7
            color: "#ffffff"
            border.color: C.Theme.brandFrom
            border.width: ds.pressed ? 4 : 2
        }
    }

    // ------------------------------------------------------------ the game, dimmed

    Rectangle {
        anchors.fill: parent
        opacity: streamMenu.reveal
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(6 / 255, 4 / 255, 16 / 255, 0.30) }
            GradientStop { position: 0.55; color: Qt.rgba(6 / 255, 4 / 255, 16 / 255, 0.45) }
            GradientStop { position: 1.0; color: Qt.rgba(6 / 255, 4 / 255, 16 / 255, streamMenu.panelShown && !streamMenu.narrow ? 0.78 : 0.45) }
        }
    }

    // ------------------------------------------------------------ top: the connection, and the ways out

    Item {
        id: topBar
        x: streamMenu.margin
        y: streamMenu.margin
        width: streamMenu.width - 2 * streamMenu.margin - streamMenu.sideWidth
        readonly property bool oneRow: connection.implicitWidth + 10 + exits.implicitWidth <= width
        height: oneRow ? 44 : 96
        opacity: streamMenu.reveal
        transform: Translate { y: (1 - streamMenu.reveal) * -16 }

        Rectangle {
            id: connection
            width: Math.min(implicitWidth, topBar.width)
            height: 44
            implicitWidth: Math.ceil(connectionRow.implicitWidth) + 24
            radius: 22
            color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.88)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)

            RowLayout {
                id: connectionRow
                anchors {
                    left: parent.left
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                    leftMargin: 14
                    rightMargin: 8
                }
                spacing: 10

                Item {
                    id: stateDot
                    readonly property bool waiting: Chiaki.reconnecting || !streamMenu.connected
                                                    || (!!streamMenu.session && streamMenu.session.gameComputerSwitching === 5)
                    Layout.preferredWidth: 17
                    Layout.preferredHeight: 17

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: stateDot.waiting ? Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.18) : Qt.rgba(52 / 255, 211 / 255, 153 / 255, 0.18)
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        width: 9
                        height: 9
                        radius: 4.5
                        color: stateDot.waiting ? C.Theme.wait : C.Theme.good

                        SequentialAnimation on opacity {
                            running: stateDot.waiting && (Chiaki.reconnecting || !!streamMenu.session)
                            loops: Animation.Infinite
                            alwaysRunToEnd: true
                            NumberAnimation { to: 0.3; duration: 600 }
                            NumberAnimation { to: 1.0; duration: 600 }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.maximumWidth: implicitWidth
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                    textFormat: Text.PlainText
                    text: {
                        if (!streamMenu.session)
                            return qsTr("Not connected");
                        if (Chiaki.reconnecting)
                            return Chiaki.reconnectStatus;
                        // A game computer's link dropped, the app comes back to it (the room stays)
                        if (streamMenu.session.gameComputerSwitching === 5)
                            return streamMenu.guest ? qsTr("Reconnecting to the game computer…")
                                                    : qsTr("Reconnecting to %1…").arg(streamMenu.session.gameComputerName);
                        const where = Chiaki.settings.streamerMode ? qsTr("hidden") : streamMenu.session.host;
                        if (streamMenu.guest) {
                            // A guest plays at a friend's: their name says more than an address (and is
                            // the same on the page for browsers, which has no address to show)
                            const host = (streamMenu.session.coplayPlayers || []).find((p) => p.host);
                            const at = host && host.name ? host.name : where;
                            return streamMenu.connected ? qsTr("Playing at %1").arg(at) : qsTr("Joining %1…").arg(at);
                        }
                        if (streamMenu.hosting && streamMenu.connected)
                            return qsTr("Hosting on %1").arg(where);
                        return streamMenu.connected ? qsTr("Connected to %1").arg(where) : qsTr("Connecting to %1…").arg(where);
                    }
                }

                C.Badge {
                    visible: streamMenu.connected
                    tone: "play"
                    text: qsTr("%1 Mbps").arg(streamMenu.connected ? streamMenu.session.measuredBitrate.toFixed(1) : "0")
                }

                C.Badge {
                    readonly property real loss: streamMenu.connected && isFinite(streamMenu.session.averagePacketLoss) ? streamMenu.session.averagePacketLoss * 100 : 0
                    visible: streamMenu.connected
                    tone: loss >= 1 ? "bad" : "neutral"
                    text: qsTr("%1 % loss").arg(loss.toFixed(1))
                }

                C.Badge {
                    visible: streamMenu.connected && Chiaki.window.droppedFrames > 0
                    tone: "bad"
                    text: qsTr("%1 dropped").arg(Chiaki.window.droppedFrames)
                }

                // Which picture the host sends (a host that offers a choice says so)
                C.Badge {
                    visible: streamMenu.hostPicture.badge.length > 0
                    tone: streamMenu.hostPicture.smaller ? "wait" : "neutral"
                    text: streamMenu.hostPicture.badge
                }

                // Going live: on air (red), on its way (amber), or why it stopped
                C.Badge {
                    readonly property var stats: Chiaki.live.stats
                    visible: Chiaki.live.live || Chiaki.live.state === "failed"
                    dot: true
                    tone: Chiaki.live.state === "live" ? "bad" : "wait"
                    text: {
                        switch (Chiaki.live.state) {
                        case "live": {
                            const secs = stats.seconds || 0;
                            const time = Math.floor(secs / 60) + ":" + String(secs % 60).padStart(2, "0");
                            let parts = [qsTr("LIVE %1").arg(time), qsTr("%1 Mbps").arg(((stats.kbps || 0) / 1000).toFixed(1))];
                            if (stats.dropped > 0)
                                parts.push(qsTr("%1 left out").arg(stats.dropped));
                            return parts.join(" · ");
                        }
                        case "connecting":
                            return qsTr("Going live…");
                        case "reconnecting":
                            return qsTr("Live: connecting again…");
                        default:
                            return qsTr("Not live: %1").arg(stats.error || qsTr("the stream stopped"));
                        }
                    }
                }
            }
        }

        // End session first in the focus chain, but on the right: see the keys above
        Row {
            id: exits
            x: topBar.width - width
            y: topBar.oneRow ? 0 : 52
            spacing: 10
            layoutDirection: Qt.RightToLeft

            C.PillButton {
                id: leaveButton
                kind: "danger"
                iconName: "leave"
                font.pixelSize: 14
                firstInFocusChain: true
                lastInFocusChain: true
                text: streamMenu.session ? (streamMenu.guest ? qsTr("Leave") : qsTr("End session")) : qsTr("Main screen")
                onClicked: streamMenu.leave()
            }

            AbstractButton {
                id: resumeButton
                readonly property bool firstInFocusChain: true
                readonly property bool lastInFocusChain: true
                implicitHeight: C.Theme.touch
                implicitWidth: resumeRow.implicitWidth + 26
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                text: qsTr("Back to game")
                font.pixelSize: 14
                font.weight: Font.ExtraBold
                Accessible.name: text

                Keys.onPressed: (event) => C.FocusChain.handle(resumeButton, event)
                onClicked: streamMenu.closeRequested()

                background: Item {
                    Rectangle {
                        anchors.fill: parent
                        radius: height / 2
                        color: C.Theme.text
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: height / 2
                        color: "#000000"
                        opacity: resumeButton.down ? 0.14 : resumeButton.hovered ? 0.07 : 0
                    }

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -4
                        radius: height / 2
                        color: "transparent"
                        border.width: 2
                        border.color: C.Theme.focus
                        visible: resumeButton.visualFocus
                    }
                }

                contentItem: Item {
                    Row {
                        id: resumeRow
                        anchors.verticalCenter: parent.verticalCenter
                        x: 18
                        spacing: 8

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            textFormat: Text.PlainText
                            text: resumeButton.text
                            font: resumeButton.font
                            color: C.Theme.textOnLight
                        }

                        // What also goes back: Escape, or Circle on the controller
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            implicitWidth: streamMenu.padConnected ? 24 : escText.implicitWidth + 14
                            implicitHeight: 22
                            radius: 7
                            color: Qt.rgba(42 / 255, 19 / 255, 102 / 255, 0.12)

                            Text {
                                id: escText
                                anchors.centerIn: parent
                                visible: !streamMenu.padConnected
                                font.pixelSize: 11
                                font.weight: Font.ExtraBold
                                color: C.Theme.textOnLight
                                text: qsTr("Esc")
                            }

                            Image {
                                anchors.centerIn: parent
                                visible: streamMenu.padConnected
                                width: 16
                                height: 16
                                sourceSize: Qt.size(32, 32)
                                source: streamMenu.padConnected && typeof root !== "undefined" && root.controllerButton ? root.controllerButton("moon") : ""
                            }
                        }
                    }
                }
            }

            // Going live from here, to one place or several (set up under Settings → Live streaming): the panel below
            C.PillButton {
                id: liveButton
                visible: !!streamMenu.session
                kind: Chiaki.live.live ? "danger" : "ghost"
                iconName: "broadcast"
                font.pixelSize: 14
                firstInFocusChain: true
                lastInFocusChain: true
                text: Chiaki.live.state === "live" ? qsTr("Live") : Chiaki.live.live ? qsTr("Going live…") : qsTr("Go live")
                Accessible.description: Chiaki.live.live ? qsTr("Every place you stream to, and Stop") : qsTr("Streams what you see and hear")
                onClicked: {
                    livePanel.active = !livePanel.active;
                    if (livePanel.item && visualFocus)
                        livePanel.item.firstItem.forceActiveFocus(Qt.TabFocusReason);
                }
            }

            // Something funny happened: the last seconds as a clip (docs/clips.md)
            C.PillButton {
                id: clipButton
                visible: !!streamMenu.session && Chiaki.clips.wanted
                iconName: "clip"
                font.pixelSize: 14
                firstInFocusChain: true
                lastInFocusChain: true
                enabled: !Chiaki.clips.saving
                text: qsTr("Save clip")
                Accessible.description: qsTr("Keeps the last %1, to make a video of them").arg(Chiaki.clips.words(Chiaki.clips.seconds))
                // Back to the game, where the note says it, as in every app
                onClicked: {
                    Chiaki.clips.save();
                    streamMenu.closeRequested();
                }

                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: (Chiaki.settings.clipKeyText ? qsTr("Keeps the last %1. %2, or hold Create and press R3").arg(Chiaki.clips.words(Chiaki.clips.seconds)).arg(Chiaki.settings.clipKeyText)
                                                           : qsTr("Keeps the last %1. Or hold Create and press R3").arg(Chiaki.clips.words(Chiaki.clips.seconds)))
            }
        }
    }

    // The places a live stream goes to, under its button; by itself where one of them needs the player
    Loader {
        id: livePanel
        active: false
        z: 5
        x: Math.max(topBar.x, topBar.x + topBar.width - width)
        y: topBar.y + topBar.height + 10
        width: Math.min(440, topBar.width)
        opacity: streamMenu.reveal
        sourceComponent: Component {
            LivePanel {
                maximumHeight: streamMenu.height - livePanel.y - streamMenu.margin
                onSettingsRequested: streamMenu.liveSettingsRequested()
                onCloseRequested: {
                    livePanel.active = false;
                    streamMenu.focusItem(liveButton);
                }
            }
        }
    }

    // The dock's Desktop Mode / Game Mode, asked inside the menu (its window, or the view): the
    // menu has mouse and keys meanwhile, and once it is answered the menu closes as it always does,
    // which gives the keys back to the game (a window of its own for the question kept them)
    GameComputerModeDialog {
        id: gcModeQuestion
        onClosed: {
            if (!chosen)
                return;
            chosen = false;
            if (streamMenu.session)
                streamMenu.session.gameComputerSwitchMode();
            streamMenu.closeRequested();
        }
    }

    // The game computer's Sleep, Restart and Shut down, asked as the mode is; the session ends with them
    GameComputerPowerDialog {
        id: gcPowerQuestion
        onClosed: {
            if (!chosen)
                return;
            chosen = false;
            if (streamMenu.session)
                streamMenu.session.gameComputerPower(action);
            streamMenu.closeRequested();
        }
    }

    // A Steam game there, or Big Picture: once chosen, the menu closes and the game comes in the picture
    GameComputerGamesDialog {
        id: gcGamesBox
        session: streamMenu.session
        onClosed: {
            if (chosen < 0 || !streamMenu.session)
                return;
            streamMenu.session.gameComputerLaunch(chosen);
            chosen = -1;
            streamMenu.closeRequested();
        }
    }

    // ------------------------------------------------------------ the side: Play Together

    PlayTogetherBar {
        id: panel
        visible: streamMenu.panelShown
        // the app's shop (Main.showShop, docs/shop.md): the emote picker's More and a pack's Get
        shopAvailable: typeof root !== "undefined" && !!root.showShop
        onShopRequested: (shelf, item) => { if (typeof root !== "undefined" && root.showShop) root.showShop(shelf, item); }
        x: streamMenu.narrow ? streamMenu.margin : streamMenu.width - streamMenu.margin - width
        y: streamMenu.narrow ? topBar.y + topBar.height + 12 : streamMenu.margin
        width: streamMenu.panelWidth
        readonly property int room: Math.max(120, (streamMenu.narrow ? dock.y - 12 - (pictureLine.visible ? pictureLine.height + 6 : 0)
            : streamMenu.height - streamMenu.margin) - y)
        height: active ? room : Math.min(room, wantedHeight)
        tileColumns: Math.max(2, Math.floor((width - 2 * inset + 8) / 168))
        opacity: streamMenu.reveal
        transform: Translate { x: streamMenu.narrow ? 0 : (1 - streamMenu.reveal) * 40; y: streamMenu.narrow ? (1 - streamMenu.reveal) * 16 : 0 }
        onChatRequested: streamMenu.chatRequested()
        onEmoteSent: streamMenu.closeRequested()
        onFriendsRequested: streamMenu.friendsRequested()
        onMusicRequested: streamMenu.musicRequested()
        onQueueRequested: streamMenu.queueRequested()
        onVoiceSettingsRequested: streamMenu.voiceSettingsRequested()
        onStyleSettingsRequested: streamMenu.styleSettingsRequested()
        onSourceRequested: streamMenu.sourceRequested()
    }

    // ------------------------------------------------------------ which picture from the host, and why

    Label {
        id: pictureLine
        visible: streamMenu.hostPicture.line.length > 0
        x: streamMenu.margin + 6
        y: (madeBy.visible ? madeBy.y : dock.y) - height - 6
        width: Math.min(implicitWidth, dock.room - 12)
        elide: Text.ElideRight
        opacity: 0.9 * streamMenu.reveal
        font.pixelSize: 12
        font.weight: Font.Bold
        color: C.Theme.text
        textFormat: Text.PlainText
        text: streamMenu.hostPicture.line
    }

    // ------------------------------------------------------------ who makes this, quietly above the dock

    Label {
        id: madeBy
        visible: !streamMenu.narrow
        x: streamMenu.margin + 6
        y: dock.y - height - 8
        width: Math.min(implicitWidth, dock.room - 12)
        elide: Text.ElideRight
        opacity: 0.85 * streamMenu.reveal
        textFormat: Text.StyledText
        font.pixelSize: 12
        color: C.Theme.textDim
        linkColor: C.Theme.headingSoft
        // A newer release, found while this app runs: a quiet note here, the question after the session
        text: (Chiaki.updateVersion.length > 0
               ? qsTr("ControlTogether %1 · <font color=\"#8ef6ff\">%2 is out, update after this session</font> · powered by %3 · %4")
                 .arg(Qt.application.version).arg(Chiaki.updateVersion)
               : qsTr("ControlTogether %1 · powered by %2 · %3").arg(Qt.application.version))
              .arg("<a href=\"https://gamernova.net/\">GamerNova.net</a>")
              .arg("<a href=\"https://ko-fi.com/crypto90\"><font color=\"#ff8a87\">♥ Support</font></a>")
        onLinkActivated: (link) => Qt.openUrlExternally(link)

        HoverHandler {
            cursorShape: madeBy.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
    }

    // ------------------------------------------------------------ bottom: sound, picture, quality, overlays

    Rectangle {
        id: dock
        x: streamMenu.margin
        y: streamMenu.height - streamMenu.margin - height
        readonly property int room: streamMenu.width - 2 * streamMenu.margin - streamMenu.sideWidth
        width: Math.min(room, Math.ceil(dockFlow.lineWidth) + 21)
        height: dockFlow.height + 16
        radius: 18
        color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.92)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.10)
        opacity: streamMenu.reveal
        transform: Translate { y: (1 - streamMenu.reveal) * 24 }

        Flow {
            id: dockFlow
            x: 10
            y: 8
            width: dock.width - 20
            spacing: 6
            /** The width of the dock on one line, with the lines between the groups. */
            readonly property real lineWidth: soundGroup.implicitWidth + pictureGroup.implicitWidth
                + (zoomGroup.visible ? zoomGroup.implicitWidth + spacing : 0)
                + (hostPictureGroup.visible ? hostPictureGroup.implicitWidth + spacing : 0)
                + qualityGroup.implicitWidth + viewGroup.implicitWidth + moreGroup.implicitWidth + 3 * 3 + 7 * spacing
            /** It wraps: no lines between the groups then. */
            readonly property bool wrapped: lineWidth > width + 0.5

            // Sound: the game's volume
            Row {
                id: soundGroup
                spacing: 4

                DockButton {
                    id: volDown
                    iconName: "minus"
                    tip: qsTr("Quieter")
                    onClicked: streamMenu.setVolume(Chiaki.settings.audioVolume - 8)
                }

                DockSlider {
                    anchors.verticalCenter: parent.verticalCenter
                    from: 0
                    to: 128
                    stepSize: 1
                    value: Chiaki.settings.audioVolume
                    onMoved: Chiaki.settings.audioVolume = value
                }

                DockButton {
                    id: volUp
                    iconName: "plus"
                    tip: qsTr("Louder")
                    onClicked: streamMenu.setVolume(Chiaki.settings.audioVolume + 8)
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 42
                    horizontalAlignment: Text.AlignRight
                    rightPadding: 2
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                    textFormat: Text.PlainText
                    text: Math.round(Chiaki.settings.audioVolume / 128 * 100) + " %"
                }
            }

            DockLine {
                visible: !dockFlow.wrapped
            }

            // Picture: fit, zoom or stretch
            Row {
                id: pictureGroup

                C.Segmented {
                    id: pictureMode
                    implicitHeight: 36
                    readonly property var modes: [ChiakiWindow.VideoMode.Normal, ChiakiWindow.VideoMode.Zoom, ChiakiWindow.VideoMode.Stretch]
                    model: [qsTr("Fit"), qsTr("Zoom"), qsTr("Stretch")]
                    currentIndex: Math.max(0, modes.indexOf(Chiaki.window.videoMode))
                    onActivated: (index) => Chiaki.window.videoMode = modes[index]
                }
            }

            // How far to zoom in, while zooming
            Row {
                id: zoomGroup
                visible: Chiaki.window.videoMode == ChiakiWindow.VideoMode.Zoom
                spacing: 6

                DockButton {
                    id: zoomOut
                    iconName: "minus"
                    tip: qsTr("Zoom out")
                    onClicked: streamMenu.setZoom(Chiaki.window.ZoomFactor - 0.1)
                }

                DockSlider {
                    anchors.verticalCenter: parent.verticalCenter
                    from: -1
                    to: 4
                    stepSize: 0.01
                    value: Chiaki.window.ZoomFactor
                    onMoved: streamMenu.setZoom(value)
                }

                DockButton {
                    id: zoomIn
                    iconName: "plus"
                    tip: qsTr("Zoom in")
                    onClicked: streamMenu.setZoom(Chiaki.window.ZoomFactor + 0.1)
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 13
                    font.weight: Font.ExtraBold
                    color: C.Theme.text
                    textFormat: Text.PlainText
                    text: {
                        const z = Chiaki.window.ZoomFactor;
                        if (z === -1)
                            return qsTr("No black bars");
                        return (z >= 0 ? z + 1 : z).toFixed(2) + " ×";
                    }
                }
            }

            // Which picture the host sends: Auto, its console's own, or a smaller one it makes
            Row {
                id: hostPictureGroup
                visible: streamMenu.hostPicture.offered

                C.Segmented {
                    implicitHeight: 36
                    Accessible.name: qsTr("Picture from the host")
                    Accessible.description: qsTr("Auto takes the original while your connection carries it")
                    model: PictureWords.PICTURE_CHOICES
                    currentIndex: Chiaki.settings.coplayPicture
                    onActivated: (index) => {
                        Chiaki.settings.coplayPicture = index;
                        if (streamMenu.session)
                            streamMenu.session.setCoPlayPictureChoice(index);
                    }
                }
            }

            DockLine {
                visible: !dockFlow.wrapped
            }

            // Quality and smoother motion: how the picture is drawn
            Row {
                id: qualityGroup
                spacing: 6

                C.ComboBox {
                    id: qualityCombo
                    // As wide as what is chosen; the list stays as wide as its longest entry
                    implicitWidth: Math.ceil(qualityMetrics.advanceWidth(displayText)) + 56
                    implicitHeight: 36
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    // The text field inside brings its own 12 px on the left
                    leftPadding: 0
                    rightPadding: 30
                    topInset: 0
                    bottomInset: 0
                    Accessible.name: qsTr("Quality")
                    // VideoPreset: Fast (not offered), Default, HighQuality, HighQualitySpatial,
                    // HighQualityAdvancedSpatial, Custom
                    model: [qsTr("Default"), qsTr("High quality"), qsTr("HQ + spatial"),
                            qsTr("HQ + advanced spatial"), qsTr("Custom")]
                    currentIndex: Math.max(0, Chiaki.window.videoPreset - 1)
                    onActivated: (index) => {
                        Chiaki.window.videoPreset = index + 1;
                        Chiaki.settings.videoPreset = index + 1;
                    }
                    // The dock is at the bottom: the list opens upwards, inside the window
                    popup.y: -popup.height - 6

                    background: Rectangle {
                        implicitWidth: 100
                        implicitHeight: 36
                        radius: 10
                        color: Qt.rgba(1, 1, 1, qualityCombo.hovered ? 0.09 : 0.05)
                        border.width: qualityCombo.visualFocus ? 2 : 1
                        border.color: qualityCombo.visualFocus ? C.Theme.focus : Qt.rgba(1, 1, 1, 0.12)
                    }
                    indicator: C.Icon {
                        x: qualityCombo.width - width - 10
                        y: (qualityCombo.height - height) / 2
                        iconName: "chevron-down"
                        size: 14
                        color: C.Theme.textSoft
                    }
                    FontMetrics {
                        id: qualityMetrics
                        font: qualityCombo.font
                    }
                    popup.background: Rectangle {
                        radius: 12
                        color: C.Theme.popup
                        border.width: 1
                        border.color: C.Theme.lineStrong
                    }
                }

                DockButton {
                    id: placeboButton
                    visible: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.Custom
                    text: qsTr("Placebo…")
                    onClicked: streamMenu.placeboSettingsRequested()
                }

                // Smoother motion (Settings → Picture), at once: blended or made pictures in between,
                // only on this screen (docs/frame-generation.md)
                DockButton {
                    id: motionButton
                    iconName: "motion"
                    text: qsTr("Smoother motion")
                    chevron: true
                    onClicked: panel.openMenu(motionMenu, motionButton, "above", streamMenu)

                    C.Menu {
                        id: motionMenu
                        property var placement: null
                        onAboutToShow: if (placement) placement()
                        padding: 6
                        font.pixelSize: 14
                        background: PlayTogetherBar.MenuGround {}

                        // SmoothMotion: Off, Blend, Generate; the same words as Settings → Picture
                        Instantiator {
                            model: [
                                { text: qsTr("Off"), detail: qsTr("Every picture as it comes, no delay") },
                                { text: qsTr("Blend pictures"), detail: qsTr("Softer motion, almost no delay") },
                                { text: qsTr("Generate pictures (preview)"), detail: qsTr("Moves like 60 from 30, about half a picture later") }
                            ]
                            delegate: PlayTogetherBar.MenuEntry {
                                required property int index
                                required property var modelData
                                text: modelData.text
                                detail: modelData.detail
                                chosen: Chiaki.settings.smoothMotion === index
                                onTriggered: Chiaki.settings.smoothMotion = index
                            }
                            onObjectAdded: (index, object) => motionMenu.insertItem(index, object)
                            onObjectRemoved: (index, object) => motionMenu.removeItem(object)
                        }
                    }
                }
            }

            // The controller, and what is shown on the game picture and to viewers: a row of its own,
            // so that a narrow dock wraps here rather than letting the row run past its edge
            Row {
                id: viewGroup
                spacing: 6

                // The controller: how strongly it rumbles, and its settings pages in front of the game,
                // as the page for web browsers has them in its stream menu
                DockButton {
                    id: controllerButton
                    iconName: "gamepad"
                    text: qsTr("Controller")
                    chevron: true
                    onClicked: panel.openMenu(controllerMenu, controllerButton, "above", streamMenu)

                    C.Menu {
                        id: controllerMenu
                        property var placement: null
                        onAboutToShow: if (placement) placement()
                        padding: 6
                        font.pixelSize: 14
                        background: PlayTogetherBar.MenuGround {}

                        // Settings → Controllers → Rumble strength (Chiaki.settings.rumbleHapticsIntensity, 0 off … 5)
                        Instantiator {
                            model: [qsTr("Rumble off"), qsTr("Rumble very weak"), qsTr("Rumble weak"), qsTr("Rumble normal"),
                                    qsTr("Rumble strong"), qsTr("Rumble very strong")]
                            delegate: PlayTogetherBar.MenuEntry {
                                required property int index
                                required property string modelData
                                text: modelData
                                chosen: Chiaki.settings.rumbleHapticsIntensity === index
                                onTriggered: Chiaki.settings.rumbleHapticsIntensity = index
                            }
                            onObjectAdded: (index, object) => controllerMenu.insertItem(index, object)
                            onObjectRemoved: (index, object) => controllerMenu.removeItem(object)
                        }

                        PlayTogetherBar.MenuLine {}

                        PlayTogetherBar.MenuEntry {
                            iconName: "gamepad"
                            text: qsTr("Controllers…")
                            onTriggered: streamMenu.controllersSettingsRequested()
                        }

                        PlayTogetherBar.MenuEntry {
                            iconName: "keyboard"
                            text: qsTr("Keyboard & mouse…")
                            onTriggered: streamMenu.keysSettingsRequested()
                        }

                        // A phone or tablet beside the game that does what this menu does
                        PlayTogetherBar.MenuEntry {
                            iconName: "tablet"
                            text: qsTr("Companion on a phone or tablet…")
                            onTriggered: streamMenu.streamPageRequested("companion")
                        }
                    }
                }

                DockButton {
                    id: overlaysButton
                    iconName: "layers"
                    text: qsTr("Overlays")
                    chevron: true
                    onClicked: panel.openMenu(overlaysMenu, overlaysButton, "above", streamMenu)

                    C.Menu {
                        id: overlaysMenu
                        property var placement: null
                        onAboutToShow: if (placement) placement()
                        padding: 6
                        font.pixelSize: 14
                        background: PlayTogetherBar.MenuGround {}

                        // What is shown on the game picture: switch between the saved arrangements
                        Instantiator {
                            model: Chiaki.hud ? Chiaki.hud.presets : []
                            delegate: PlayTogetherBar.MenuEntry {
                                required property int index
                                required property string modelData
                                text: modelData
                                chosen: !!Chiaki.hud && Chiaki.hud.active === index
                                onTriggered: Chiaki.hud.active = index
                            }
                            onObjectAdded: (index, object) => overlaysMenu.insertItem(index, object)
                            onObjectRemoved: (index, object) => overlaysMenu.removeItem(object)
                        }

                        PlayTogetherBar.MenuLine {}

                        PlayTogetherBar.MenuEntry {
                            iconName: "layers"
                            text: qsTr("Arrange")
                            onTriggered: streamMenu.arrangeRequested()
                        }

                        PlayTogetherBar.MenuEntry {
                            // What is shown at all, on the game picture and in OBS
                            iconName: "sliders"
                            text: qsTr("Options…")
                            onTriggered: streamMenu.displayPanelRequested()
                        }

                        PlayTogetherBar.MenuEntry {
                            // Web pages in the stream, as in OBS
                            iconName: "browser"
                            text: qsTr("Browser sources…")
                            onTriggered: streamMenu.streamPageRequested("sources")
                        }
                    }
                }

                // Stream scenes: what viewers see instead of the game (Starting soon, Be right
                // back, ...), in the app's own live stream and in OBS (/scene/current). In Just
                // talk (no game shared) always, for the host and every guest: the lobby and the
                // others on this screen, and the plain view
                DockButton {
                    id: sceneButton
                    readonly property string shownId: Chiaki.scenes ? Chiaki.scenes.current : "game"
                    readonly property bool talkOnly: !!Chiaki.session && Chiaki.session.coplayTalkOnly
                    readonly property bool watched: Chiaki.live.live || !!Chiaki.settings.overlayEnabled
                    /** In Just talk without viewers: the scenes that mean something on one's own screen. */
                    readonly property var talkScenes: ["game", "lobby", "starting", "brb", "ending"]
                    visible: !!Chiaki.scenes && (watched || talkOnly)
                    iconName: "broadcast"
                    // Lit while a scene is up; which one, the menu and the note at the top say
                    text: qsTr("Scenes")
                    checked: shownId !== "game"
                    chevron: true
                    onClicked: panel.openMenu(scenesMenu, sceneButton, "above", streamMenu)

                    C.Menu {
                        id: scenesMenu
                        property var placement: null
                        onAboutToShow: if (placement) placement()
                        padding: 6
                        font.pixelSize: 14
                        background: PlayTogetherBar.MenuGround {}

                        Instantiator {
                            model: !Chiaki.scenes ? [] : Chiaki.scenes.scenes.filter((s) => sceneButton.watched || !sceneButton.talkOnly
                                                                                     || sceneButton.talkScenes.indexOf(s.id) >= 0)
                            delegate: PlayTogetherBar.MenuEntry {
                                required property int index
                                required property var modelData
                                // Without a game, "The game" is the plain view: voices, webcams, the chat
                                text: modelData.id === "game" && sceneButton.talkOnly ? qsTr("Plain view") : modelData.name
                                chosen: !!Chiaki.scenes && Chiaki.scenes.current === modelData.id
                                onTriggered: Chiaki.scenes.show(modelData.id)
                            }
                            onObjectAdded: (index, object) => scenesMenu.insertItem(index, object)
                            onObjectRemoved: (index, object) => scenesMenu.removeItem(object)
                        }

                        PlayTogetherBar.MenuLine {}

                        PlayTogetherBar.MenuEntry {
                            iconName: "refresh"
                            text: qsTr("Start the countdown again")
                            onTriggered: Chiaki.scenes.restartCountdown()
                        }

                        PlayTogetherBar.MenuEntry {
                            iconName: "sliders"
                            text: qsTr("Options…")
                            onTriggered: streamMenu.streamPageRequested("scenes")
                        }
                    }
                }

                // Twitch alerts: what is up now and waiting, and a pause
                DockButton {
                    id: alertsButton
                    readonly property int waiting: Chiaki.alerts ? Chiaki.alerts.pending : 0
                    visible: !!Chiaki.twitch && Chiaki.twitch.state === "logged_in"
                    iconName: "heart"
                    text: waiting > 0 ? qsTr("Alerts · %1").arg(waiting) : qsTr("Alerts")
                    checked: !!Chiaki.alerts && Chiaki.alerts.paused
                    chevron: true
                    onClicked: panel.openMenu(alertsMenu, alertsButton, "above", streamMenu)

                    C.Menu {
                        id: alertsMenu
                        property var placement: null
                        onAboutToShow: if (placement) placement()
                        padding: 6
                        font.pixelSize: 14
                        background: PlayTogetherBar.MenuGround {}

                        PlayTogetherBar.MenuEntry {
                            enabled: !!Chiaki.alerts && Chiaki.alerts.showing
                            iconName: "forward"
                            text: qsTr("Skip this alert")
                            onTriggered: Chiaki.alerts.skip()
                        }

                        PlayTogetherBar.MenuEntry {
                            enabled: alertsButton.waiting > 0
                            iconName: "trash"
                            text: qsTr("Clear all (%1)").arg(alertsButton.waiting)
                            onTriggered: Chiaki.alerts.clear()
                        }

                        PlayTogetherBar.MenuEntry {
                            iconName: Chiaki.alerts && Chiaki.alerts.paused ? "play" : "moon"
                            text: Chiaki.alerts && Chiaki.alerts.paused ? qsTr("Show alerts again") : qsTr("Hold alerts for now")
                            onTriggered: Chiaki.alerts.paused = !Chiaki.alerts.paused
                        }

                        PlayTogetherBar.MenuEntry {
                            visible: !!Chiaki.viewerActions && Chiaki.viewerActions.enabled
                            height: visible ? implicitHeight : 0
                            iconName: "close"
                            text: qsTr("Stop viewer actions")
                            onTriggered: Chiaki.viewerActions.stopAll()
                        }

                        PlayTogetherBar.MenuLine {}

                        PlayTogetherBar.MenuEntry {
                            iconName: "heart"
                            text: qsTr("Test an alert")
                            onTriggered: Chiaki.alerts.test("follow")
                        }

                        PlayTogetherBar.MenuEntry {
                            iconName: "sliders"
                            text: qsTr("Options…")
                            onTriggered: streamMenu.streamPageRequested("alerts")
                        }
                    }
                }
            }

            DockLine {
                visible: !dockFlow.wrapped
            }

            // The console's microphone, and how the stream is shown on this screen
            Row {
                id: moreGroup
                spacing: 6

                DockButton {
                    id: muteButton
                    // The console's own microphone; a game computer's "ControlTogether microphone",
                    // where it has one (Linux and SteamOS). Voice chat has its own switch in the panel
                    readonly property bool toGameComputer: !!streamMenu.session && streamMenu.session.gameComputer
                    readonly property string computerName: toGameComputer && streamMenu.session.gameComputerName
                                                           ? streamMenu.session.gameComputerName : qsTr("the game computer")
                    visible: !streamMenu.guest && (!toGameComputer || streamMenu.session.gameComputerTakesMic)
                    enabled: streamMenu.connected
                    checked: streamMenu.connected && !streamMenu.session.muted
                    iconName: checked ? "mic" : "mic-off"
                    tip: toGameComputer ? (checked ? qsTr("Microphone on %1: on").arg(computerName) : qsTr("Microphone on %1: off").arg(computerName))
                                        : (checked ? qsTr("Console mic on") : qsTr("Console mic off"))
                    onClicked: streamMenu.session.muted = !streamMenu.session.muted
                }

                DockButton {
                    id: controllerOffButton
                    // This player's controller out of the game and off everybody's display, and back
                    // (session.coplayControllerOff). Not for the host of "This computer": its own
                    // controllers reach the game on that computer directly. A game computer's host
                    // has them over the network, as a console's: there it is (all of them here)
                    readonly property bool off: streamMenu.connected && streamMenu.session.coplayControllerOff
                    readonly property bool several: streamMenu.connected && streamMenu.session.gameComputer
                                                    && (streamMenu.session.gameComputerPlayers || []).length > 1
                    visible: streamMenu.connected
                             && !(streamMenu.session.pcSource && !streamMenu.session.gameComputer && !streamMenu.guest)
                             && (streamMenu.padConnected || Chiaki.settings.keyboardEnabled || off)
                    iconName: "gamepad"
                    text: off ? (several ? qsTr("Connect controllers") : qsTr("Connect controller"))
                              : (several ? qsTr("Disconnect controllers") : qsTr("Disconnect controller"))
                    tip: off ? qsTr("Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play.")
                             : several ? qsTr("All controllers here stop playing and leave everybody's display, until you connect them again.")
                             : qsTr("Your controller stops playing and leaves everybody's display, until you connect it again.")
                    onClicked: streamMenu.session.coplayControllerOff = !off
                }

                DockButton {
                    id: mouseAimButton
                    // Mouse and keyboard as a controller: whether the mouse aims while playing.
                    // Its keys and how it aims are under Settings → Keyboard & mouse
                    visible: Chiaki.settings.keyboardEnabled
                    checked: Chiaki.keyMouse.aim
                    iconName: "keyboard"
                    text: qsTr("Mouse aims")
                    // Control the game computer has them while it is on (the room panel says so too)
                    tip: !!streamMenu.session && streamMenu.session.gameComputer && streamMenu.session.gameComputerDesktop
                         ? qsTr("Control the game computer has your mouse and keyboard now: they aim and play once you switch it off")
                         : !checked ? qsTr("Aim with the mouse and walk with the keys, as in a game on a computer")
                         : Chiaki.keyMouse.catchKey.length > 0
                           ? qsTr("While you play, the mouse is caught and aims. %1 lets it go and catches it again.").arg(Chiaki.keyMouse.catchKey)
                           : qsTr("While you play, the mouse is caught and aims. This menu lets it go.")
                    onClicked: Chiaki.keyMouse.aim = !Chiaki.keyMouse.aim
                }

                // A SteamOS game computer: to Desktop Mode and back to Game Mode from here
                // (session.gameComputerMode); the session stays while it switches. For a guest
                // only where the host lets friends switch it
                DockButton {
                    id: gcModeButton
                    readonly property int mode: streamMenu.session ? streamMenu.session.gameComputerMode : 0
                    readonly property string there: streamMenu.session && streamMenu.session.gameComputerName
                                                    ? streamMenu.session.gameComputerName : qsTr("the game computer")
                    visible: streamMenu.connected && mode > 0
                    // Not while it switches; while its desktop waits for a choice there, back to Game Mode
                    enabled: !!streamMenu.session && (streamMenu.session.gameComputerSwitching === 0
                                                      || streamMenu.session.gameComputerSwitching === 3)
                    iconName: mode === 1 ? "monitor" : "gamepad"
                    text: mode === 1 ? qsTr("Desktop Mode") : qsTr("Game Mode")
                    tip: mode === 1 ? qsTr("Switch %1 to Desktop Mode").arg(there) : qsTr("Switch %1 to Game Mode").arg(there)
                    onClicked: {
                        gcModeQuestion.toDesktop = mode === 1;
                        gcModeQuestion.there = there;
                        gcModeQuestion.open();
                    }
                }

                // The host's game computer: Big Picture and Steam's games there, and sleep, restart or
                // shut it down (session.gameComputerCanLaunch / gameComputerCanPower). Never for a guest
                DockButton {
                    id: gcButton
                    readonly property string there: streamMenu.session && streamMenu.session.gameComputerName
                                                    ? streamMenu.session.gameComputerName : qsTr("the game computer")
                    readonly property bool canLaunch: streamMenu.connected && !streamMenu.guest && streamMenu.session.gameComputerCanLaunch
                    readonly property bool canPower: streamMenu.connected && !streamMenu.guest && streamMenu.session.gameComputerCanPower
                    visible: canLaunch || canPower
                    iconName: "power"
                    text: qsTr("Game computer")
                    chevron: true
                    onClicked: panel.openMenu(gcMenu, gcButton, "above", streamMenu)

                    C.Menu {
                        id: gcMenu
                        property var placement: null
                        onAboutToShow: if (placement) placement()
                        padding: 6
                        font.pixelSize: 14
                        background: PlayTogetherBar.MenuGround {}

                        PlayTogetherBar.MenuEntry {
                            visible: gcButton.canLaunch
                            iconName: "tv"
                            text: qsTr("Start Big Picture")
                            detail: qsTr("Steam's big screen on %1").arg(gcButton.there)
                            onTriggered: {
                                streamMenu.session.gameComputerLaunch(0);
                                streamMenu.closeRequested();
                            }
                        }

                        PlayTogetherBar.MenuEntry {
                            visible: gcButton.canLaunch
                            iconName: "play"
                            text: qsTr("Start a game…")
                            detail: qsTr("One of Steam's games installed there")
                            onTriggered: {
                                gcGamesBox.there = gcButton.there;
                                gcGamesBox.open();
                            }
                        }

                        PlayTogetherBar.MenuLine {
                            visible: gcButton.canLaunch && gcButton.canPower
                        }

                        PlayTogetherBar.MenuEntry {
                            visible: gcButton.canPower
                            iconName: "moon"
                            text: qsTr("Sleep")
                            detail: streamMenu.session && streamMenu.session.gameComputerWakes
                                    ? qsTr("Ends the session; the app wakes it next time")
                                    : qsTr("Ends the session; wake it there to play again")
                            onTriggered: gcButton.ask(1)
                        }

                        PlayTogetherBar.MenuEntry {
                            visible: gcButton.canPower
                            iconName: "refresh"
                            text: qsTr("Restart")
                            detail: qsTr("Ends the session; back in a minute or two")
                            onTriggered: gcButton.ask(2)
                        }

                        PlayTogetherBar.MenuEntry {
                            visible: gcButton.canPower
                            iconName: "power"
                            danger: true
                            text: qsTr("Shut down")
                            detail: qsTr("Ends the session; switch it on there to play again")
                            onTriggered: gcButton.ask(3)
                        }
                    }

                    function ask(action) {
                        gcPowerQuestion.action = action;
                        gcPowerQuestion.there = there;
                        gcPowerQuestion.wakes = !!streamMenu.session && streamMenu.session.gameComputerWakes;
                        gcPowerQuestion.friends = !!streamMenu.session
                            && (streamMenu.session.coplayPlayers || []).filter((p) => !p.host).length > 0;
                        gcPowerQuestion.open();
                    }
                }

                // The stream window full screen and back, as F11 or a double click on the picture
                DockButton {
                    id: fullscreenButton
                    visible: streamMenu.pictureShown
                    checked: Chiaki.window.visibility === Window.FullScreen
                    iconName: "fullscreen"
                    tip: checked ? qsTr("Leave full screen") : qsTr("Full screen")
                    onClicked: Chiaki.window.toggleFullscreen()
                }

                // Settings → Sound & Wi-Fi → Stream statistics while playing, at hand: off, compact,
                // detailed, off
                DockButton {
                    id: statsButton
                    visible: streamMenu.pictureShown
                    checked: Chiaki.settings.streamStatsLevel > 0
                    iconName: "stats"
                    // The key that shows or hides them, where there is one (Settings → Sound & Wi-Fi)
                    readonly property string keyNote: Chiaki.settings.streamStatsKeyText
                        ? "\n" + qsTr("%1 shows or hides them").arg(Chiaki.settings.streamStatsKeyText) : ""
                    tip: (Chiaki.settings.streamStatsLevel === 1 ? qsTr("Stream statistics: compact (next: detailed)")
                         : Chiaki.settings.streamStatsLevel === 2 ? qsTr("Stream statistics: detailed (next: off)")
                         : qsTr("Stream statistics (next: compact)")) + keyNote
                    onClicked: Chiaki.settings.streamStatsLevel = (Chiaki.settings.streamStatsLevel + 1) % 3
                }

                DockButton {
                    id: displaySettingsButton
                    iconName: "sliders"
                    tip: qsTr("Display settings")
                    lastInFocusChain: true
                    onClicked: streamMenu.displaySettingsRequested()
                }
            }
        }
    }
}
