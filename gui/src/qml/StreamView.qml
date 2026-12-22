import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C
import "scenes"
import "connect" as Connect

Item {
    id: view
    objectName: "streamView"

    readonly property var hostWindow: view.Window.window
    // What the stream's own windows (the stream menu and its questions with the OpenGL renderer,
    // the chat, friends, the display options, the reconnect note) belong to, and what gets the
    // keys back when they close. hostWindow is this scene's window, which is never on screen:
    // macOS keeps a window that belongs to it in front of the game anyway, elsewhere it has to be
    // the real stream window, as the display found out (StreamHudWindow). Belonging to the hidden
    // one, the menu did not show over the game on Windows, and the question when ending the
    // session (which holds every key and click until it is answered) stayed out of sight.
    readonly property var streamWindow: Qt.platform.os === "osx" ? hostWindow : Chiaki.window
    /** The stream menu, while it is open in a window of its own (some renderers); else null. */
    readonly property var menuWindow: separateMenuWindow.visible ? separateMenuWindow : null
    property bool sessionError: false
    property bool sessionLoading: true
    /** The console was woken first (AutoConnectView): the connecting screen keeps its "Waking it" step. */
    property bool afterWake: false
    property list<Item> restoreFocusItems
    readonly property bool useSeparateMenuWindow: Chiaki.window.runtimeRendererBackend === 1
    // No picture of the console on this computer in this session: a host who plays on the TV
    // (controller only), or a guest who joined with the controller only. The session says so;
    // the setting behind it may have changed since it started and does not apply to guests.
    readonly property bool pictureOff: !!Chiaki.session && Chiaki.session.pictureOff
    readonly property bool soundOff: !!Chiaki.session && Chiaki.session.soundOff
    /** The same as pictureOff, for handlers that run before that binding has caught up. */
    function sessionPictureOff() {
        return !!Chiaki.session && Chiaki.session.pictureOff;
    }
    /**
     * Just talk: no picture ever comes, so nothing is loading (the lobby or the plain view shows
     * at once, and takes the keys); for handlers that run before talkOnly has caught up.
     */
    function sessionTalkOnly() {
        return !!Chiaki.session && Chiaki.session.coplayTalkOnly;
    }
    readonly property bool streamStatsVisible: Chiaki.settings.showStreamStats && Chiaki.session && !(menuController.open || menuController.closing) && !sessionLoading && !sessionError && !view.pictureOff && !view.talkOnly
    property int separateMenuX: 0
    property int separateMenuY: 0
    property int separateMenuWidth: 0
    property int separateMenuHeight: 0
    property int separateStatsX: 0
    property int separateStatsY: 0
    property int separateStatsWidth: 0
    property int separateStatsHeight: 0
    property int separateDialogX: 0
    property int separateDialogY: 0
    property bool sessionStopDialogActive: false
    property bool sessionPinDialogActive: false
    // Where the stream is on the screen, for the webcams that float on top of it
    property int streamGlobalX: 0
    property int streamGlobalY: 0
    readonly property var camPlayers: {
        if (!Chiaki.session || !Chiaki.session.coplayActive)
            return [];
        return Chiaki.session.coplayPlayers.filter((p) => p.camera);
    }

    /** How often this view holds the input: not at all any more once the window has let go of everything. */
    property int holds: 0

    function grabInput(item) {
        holds++;
        Chiaki.window.grabInput();
        restoreFocusItems.push(hostWindow ? hostWindow.activeFocusItem : null);
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function releaseInput() {
        // Only its own: a view that goes after its session must not take the input from what lies over the next
        if (holds > 0) {
            holds--;
            Chiaki.window.releaseInput();
        }
        let item = restoreFocusItems.pop();
        // A question of the window (Main.qml) that lies over it all keeps the keys
        if (item && item.visible && !root.asking)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function updateSeparateMenuGeometry() {
        if (!hostWindow)
            return;
        const topLeft = view.mapToGlobal(0, 0);
        streamGlobalX = Math.round(topLeft.x);
        streamGlobalY = Math.round(topLeft.y);
        if (useSeparateMenuWindow) {
            // The menu's window covers the game picture: the menu lays itself out inside it
            separateMenuX = Math.round(topLeft.x);
            separateMenuY = Math.round(topLeft.y);
            separateMenuWidth = Math.round(view.width);
            separateMenuHeight = Math.round(view.height);
            separateStatsX = Math.round(topLeft.x);
            separateStatsY = Math.round(topLeft.y);
            separateStatsWidth = Math.round(view.width);
            separateStatsHeight = Math.round(view.height);
        }
    }

    function updateSeparateDialogGeometry(width, height) {
        if (!useSeparateMenuWindow || !hostWindow)
            return;
        // In the middle of the game picture where it is on the screen, as the menu's window is
        // placed. The scene's own window (hostWindow) is never on screen, so its x and y say
        // nothing about where the stream window is (nobody moves it along)
        const topLeft = view.mapToGlobal(0, 0);
        separateDialogX = Math.round(topLeft.x + (view.width - width) / 2);
        separateDialogY = Math.round(topLeft.y + (view.height - height) / 2);
    }

    function updateOverlayInteractionActive() {
        Chiaki.window.setOverlayInteractionActive(
            menuController.open ||
            menuController.closing ||
            sessionStopDialogActive ||
            separateSessionStopWindow.visible ||
            sessionPinDialogActive ||
            separateSessionPinWindow.visible ||
            // Arranging the display inside this scene: it has to keep being drawn
            (hudInline && !!view.hud && view.hud.editing)
        );
    }

    StackView.onActivating: {
        Chiaki.window.keepVideo = true;
        sessionError = false;
        errorTitle = "";
        errorText = "";
        errorDetail = "";
        notePeer();
        sessionLoading = !(Chiaki.window.loadingTransitionComplete || view.sessionPictureOff() || view.sessionTalkOnly());
    }
    StackView.onDeactivated: Chiaki.window.keepVideo = false

    Component.onCompleted: {
        updateSeparateMenuGeometry();
        updateOverlayInteractionActive();
        Chiaki.window.setStatsOverlayActive(streamStatsVisible);
    }
    onStreamStatsVisibleChanged: {
        if (Chiaki.window)
            Chiaki.window.setStatsOverlayActive(streamStatsVisible);
    }
    onWidthChanged: updateSeparateMenuGeometry()
    onHeightChanged: updateSeparateMenuGeometry()
    onUseSeparateMenuWindowChanged: updateSeparateMenuGeometry()

    Connections {
        target: view.hostWindow
        function onXChanged() { view.updateSeparateMenuGeometry() }
        function onYChanged() { view.updateSeparateMenuGeometry() }
        function onWidthChanged() { view.updateSeparateMenuGeometry() }
        function onHeightChanged() { view.updateSeparateMenuGeometry() }
        function onVisibilityChanged() { view.updateSeparateMenuGeometry() }
    }

    QtObject {
        id: menuController
        property bool closing: false
        property bool open: false
        /** It holds the input (view.grabInput): once, also when a page lay over it and it shows again. */
        property bool holding: false

        function hold(item) {
            if (holding)
                return;
            holding = true;
            view.grabInput(item);
        }

        property real lastToggleTime: 0
        function toggle() {
            var now = Date.now();
            if (now - lastToggleTime < 200)
                return;
            lastToggleTime = now;
            if (open)
                close();
            else {
                if (useSeparateMenuWindow) {
                    view.updateSeparateMenuGeometry();
                    hold(null);
                }
                // Opened again while it slid out: that slide never ends (its hidden() never comes),
                // and a closing left standing made every later close() do nothing
                closing = false;
                open = true;
            }
            view.updateOverlayInteractionActive();
        }

        function close() {
            if (!open || closing)
                return;
            closing = true;
            open = false;
            if (holding) {
                holding = false;
                view.releaseInput();
            }
            view.updateOverlayInteractionActive();
        }
    }

    // ------------------------------------------------------------ the connecting screen

    /** Why the session ended, when it did not work: the failed state of the connecting screen. */
    property string errorTitle: ""
    property string errorText: ""
    /** The technical reason, quietly under the text (QmlBackend quitWords()). */
    property string errorDetail: ""
    /**
     * Who this session is with, for the connecting screen: kept after the session is gone, which
     * the failed state still names. Taken when the session comes (notePeer()).
     */
    property var peer: ({ device: "ps5", guest: false, host: "", title: "", subtitle: "", reach: "", cover: "" })

    function notePeer() {
        const s = Chiaki.session;
        if (!s)
            return;
        const ps = s.ps5 ? "PS5" : "PS4";
        if (s.coplayGuest) {
            const hostPlayer = (s.coplayPlayers || []).find((p) => p.host);
            const host = s.nickname || (hostPlayer && hostPlayer.name) || qsTr("the host");
            const room = s.coplayJoinedRoom || {};
            const source = s.coplayHostSource;
            const game = room.game || s.coplayRoomGame || "";
            const title = room.title || s.coplayRoomTitle || "";
            const parts = [game, title !== game ? title : ""].filter((x) => x.length > 0);
            peer = {
                device: source > 0 ? "screen" : s.ps5 ? "ps5" : "ps4",
                guest: true,
                host: host,
                title: qsTr("Joining %1’s room").arg(host),
                subtitle: parts.length ? parts.join(" · ")
                        : source > 0 ? qsTr("%1’s computer").arg(host) : qsTr("%1’s %2").arg(host).arg(ps),
                reach: qsTr("%1 let you in").arg(host),
                cover: room.cover ? room.cover + "?w=480" : ""
            };
        } else if (s.gameComputer) {
            const name = s.gameComputerName || qsTr("your game computer");
            peer = {
                device: s.gameComputerKind || "tower",
                guest: false,
                host: "",
                title: qsTr("Connecting to %1").arg(name),
                subtitle: qsTr("Game computer · %1").arg(root.gameComputerKindName(s.gameComputerKind)),
                reach: qsTr("Reaching the game computer"),
                cover: ""
            };
        } else if (s.pcSource) {
            const kind = s.pcSourceKind;
            const what = kind === "window" ? qsTr("a window") : kind === "screen" ? qsTr("a screen")
                       : kind === "device" ? qsTr("a capture card") : "";
            peer = {
                device: "screen",
                guest: false,
                host: "",
                title: s.pcSourceName ? qsTr("Sharing %1").arg(s.pcSourceName) : qsTr("Sharing this computer"),
                subtitle: what ? qsTr("This computer · %1").arg(what) : qsTr("This computer"),
                reach: kind === "window" ? qsTr("Finding the window") : kind === "screen" ? qsTr("Finding the screen")
                     : kind === "device" ? qsTr("Finding the capture card") : qsTr("Finding it"),
                cover: ""
            };
        } else {
            // The address stays off the screen in streamer mode
            const address = Chiaki.settings.streamerMode ? "" : s.host;
            peer = {
                device: s.ps5 ? "ps5" : "ps4",
                guest: false,
                host: "",
                title: s.nickname ? qsTr("Connecting to %1").arg(s.nickname) : qsTr("Connecting to your %1").arg(ps),
                subtitle: address ? ps + " · " + address : s.host ? ps : qsTr("%1 · over the internet").arg(ps),
                reach: qsTr("Reaching the console"),
                cover: ""
            };
        }
    }

    readonly property bool sessionConnected: !!Chiaki.session && Chiaki.session.connected
    /** The keys of a shortcut ("L1+R1+Options", "⌘O"), one cap each. */
    function keysOf(shortcut) {
        if (shortcut === "⌘O")
            return ["⌘", "O"];
        return shortcut.split("+").map((k) => k.trim()).filter((k) => k.length > 0);
    }
    /** What the connecting screen's foot names: the stream menu, and the D-pad touch switch. */
    readonly property var connectHints: {
        const hints = [{ keys: keysOf(view.menuKeys), label: qsTr("Stream menu") }];
        if (Chiaki.settings.dpadTouchEnabled)
            hints.push({ keys: keysOf(Chiaki.settings.stringForDpadShortcut()), label: qsTr("Swipe with the D-pad") });
        return hints;
    }

    /**
     * A game computer switches between Game Mode and Desktop Mode (coplay::GcSwitching), the session
     * stays: the connecting screen is up until the picture is back. 5: the host's link to it dropped
     * and the app comes back (from 1.0.0), the room stays.
     */
    readonly property int gcSwitching: !!Chiaki.session ? Chiaki.session.gameComputerSwitching : 0
    /** A game computer that was asleep: woken, the session starts once it answers. */
    readonly property bool gcWaking: !!Chiaki.session && !!Chiaki.session.gameComputerWaking
    readonly property string gcName: !!Chiaki.session && Chiaki.session.gameComputerName ? Chiaki.session.gameComputerName
                                                                                          : qsTr("The game computer")

    /** The connecting screen is up: while it connects, the picture is off, or when it did not work. */
    readonly property bool connectShown: sessionError || gcSwitching > 0
                 || ((sessionLoading || view.pictureOff) && !view.talkOnly && !view.consoleAsleep && !!Chiaki.session)
    /** The window is on the screen: the scenes move only then. */
    readonly property bool windowShown: Chiaki.window.visibility !== Window.Hidden && Chiaki.window.visibility !== Window.Minimized

    // What the screen shows while the session starts, and once it has (connect/ConnectScene.qml).
    // It fades into the game with a slight zoom once the first picture is on the screen.
    Item {
        id: connectView
        anchors.fill: parent
        opacity: view.connectShown ? 1 : 0
        scale: view.connectShown ? 1 : 1.035
        visible: opacity > 0

        Behavior on opacity { NumberAnimation { duration: 500; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 500; easing.type: Easing.OutCubic } }

        Loader {
            anchors.fill: parent
            active: connectView.visible
            sourceComponent: Component {
                Connect.ConnectScene {
                    id: connectScene
                    readonly property bool guest: view.peer.guest
                    // No picture here: the controller only, once the console is reached
                    readonly property bool controllerOnly: view.pictureOff && !view.sessionError && view.sessionConnected
                    readonly property int switching: view.sessionError ? 0 : view.gcSwitching
                    mode: view.sessionError ? "failed"
                        : switching > 0 ? "connecting"
                        : controllerOnly ? "controller"
                        : guest ? "joining"
                        : view.sessionConnected ? "starting" : "connecting"
                    device: view.peer.device
                    hostName: view.peer.host
                    cover: guest && !view.sessionError ? view.peer.cover : ""
                    title: view.sessionError ? view.errorTitle
                         : switching === 5 ? (guest ? qsTr("Reconnecting to the game computer") : qsTr("Reconnecting to %1").arg(view.gcName))
                         : switching === 1 ? qsTr("Switching to Desktop Mode")
                         : switching === 2 ? qsTr("Switching to Game Mode")
                         : switching === 3 ? qsTr("Choose what to share")
                         : view.gcWaking ? qsTr("Waking %1").arg(view.gcName)
                         : switching > 0 ? qsTr("Switching modes")
                         : controllerOnly ? (view.soundOff ? qsTr("Controller only") : qsTr("Picture off"))
                         : view.peer.title
                    detail: view.sessionError ? view.errorDetail : ""
                    subtitle: view.sessionError ? view.errorText
                            : switching === 5 ? (guest ? qsTr("The host's connection to its game computer dropped. You stay in the room: the picture comes back as soon as it answers.")
                                                       : qsTr("The connection to %1 dropped. You and your friends stay in the room: the picture comes back as soon as it answers, within a minute.").arg(view.gcName))
                            : switching === 3 ? qsTr("%1 is in Desktop Mode and asks on its own screen what to share. Somebody there chooses once; it remembers it.").arg(view.gcName)
                            : switching > 0 ? qsTr("%1 changes modes. You stay connected: the picture comes back in a moment.").arg(view.gcName)
                            : view.gcWaking ? qsTr("It was asleep: the app woke it over the network. It connects by itself as soon as it is up.")
                            : controllerOnly ? view.pictureOffText
                            : view.peer.subtitle
                    // After a wake the waking screen's three steps go on, the first one done
                    readonly property bool woke: view.afterWake && !guest
                    steps: switching === 5 ? [qsTr("Reaching it again"), qsTr("The picture comes")]
                         : switching === 3 ? [qsTr("Somebody chooses there"), qsTr("The picture comes")]
                         : switching > 0 ? [qsTr("Switching modes"), qsTr("The picture comes")]
                         : view.gcWaking ? [qsTr("Waking it"), qsTr("Reaching it"), qsTr("Starting the picture")]
                         : view.sessionError || controllerOnly ? []
                         : guest ? [view.peer.reach, qsTr("The picture comes")]
                         : (woke ? [qsTr("Waking it")] : []).concat([view.peer.reach, view.pictureOff ? (view.soundOff ? qsTr("Controller only") : qsTr("Picture off")) : qsTr("Starting the picture")])
                    step: switching > 0 ? 0 : (woke ? 1 : 0) + (guest || view.sessionConnected ? 1 : 0)
                    note: view.soundOff && !view.pictureOff && !view.sessionError ? qsTr("Sound is switched off for this computer") : ""
                    hints: view.sessionError ? [] : view.connectHints
                    action: !view.sessionError ? "" : guest ? qsTr("Back") : qsTr("Back to your consoles")
                    onActionClicked: root.showMainView()

                    FrameAnimation {
                        running: connectView.visible && view.windowShown
                        onTriggered: connectScene.t += Math.min(frameTime, 0.1)
                    }
                }
            }
        }

        // When it did not work: Return, Escape, or a controller's Cross or Circle go back
        Item {
            id: failedKeys
            visible: view.sessionError
            onVisibleChanged: if (visible) view.grabInput(null)
            /** Not under a question of the window (Main.qml): that has the keys until it is closed. */
            readonly property bool takesKeys: visible && !root.asking
            onTakesKeysChanged: if (takesKeys) Qt.callLater(takeKeys)
            function takeKeys() {
                if (takesKeys)
                    forceActiveFocus(Qt.TabFocusReason);
            }
            Keys.onReturnPressed: root.showMainView()
            Keys.onEnterPressed: root.showMainView()
            Keys.onEscapePressed: root.showMainView()
        }
    }

    /** Picture off or controller only: what it means here, and how to get the picture (the stream menu's keys are at the foot). */
    readonly property string pictureOffText: {
        if (Chiaki.session && Chiaki.session.coplayGuest)
            return qsTr("Controller only: no picture and sound here. Your controller plays along.")
                + "\n" + qsTr("To get picture and sound: stream menu → Picture and sound.");
        const what = view.soundOff ? qsTr("The game is on your TV. This computer sends your controller and feeds the overlays.")
                                   : qsTr("The picture is switched off for this computer.");
        const friends = Chiaki.session && Chiaki.session.coplayActive ? "\n" + qsTr("Friends who join still get picture and sound.") : "";
        return what + friends + "\n" + qsTr("To get picture and sound back, switch off \"Controller only\" under Play Together before you connect.");
    }

    // The console shows something Remote Play may not pass on (a video app, a film): what it is
    // and the way out, in the card of every box. It holds the keys and the controller until then.
    Item {
        id: cantDisplayMessage
        anchors.fill: parent
        opacity: Chiaki.window.hasVideo && Chiaki.session && Chiaki.session.cantDisplay ? 1.0 : 0.0
        visible: opacity
        // Hidden, its button must not have the keys: a game's Cross would press it
        enabled: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 250 } }

        onVisibleChanged: {
            if (visible) {
                menuController.close();
                view.grabInput(null);
            } else {
                view.releaseInput();
            }
        }
        /** Not under a question of the window (Main.qml): that has the keys until it is closed. */
        readonly property bool takesKeys: visible && !root.asking
        onTakesKeysChanged: if (takesKeys) Qt.callLater(takeKeys)
        function takeKeys() {
            if (takesKeys)
                goToHomeButton.forceActiveFocus(Qt.TabFocusReason);
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(460, parent.width - 32)
            height: cantColumn.implicitHeight + 48
            radius: 22
            gradient: Gradient {
                GradientStop { position: 0; color: "#231d45" }
                GradientStop { position: 1; color: "#17132f" }
            }
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.11)

            Column {
                id: cantColumn
                x: 24
                y: 24
                width: parent.width - 48
                spacing: 14

                Row {
                    spacing: 14
                    width: parent.width

                    Rectangle {
                        width: 46
                        height: 46
                        radius: 15
                        color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.14)
                        border.width: 1
                        border.color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.38)

                        C.Icon {
                            anchors.centerIn: parent
                            size: 22
                            iconName: "shield"
                            color: C.Theme.wait
                        }
                    }

                    Column {
                        width: parent.width - 60
                        spacing: 3
                        anchors.verticalCenter: parent.verticalCenter

                        Text {
                            width: parent.width
                            textFormat: Text.PlainText
                            text: qsTr("Remote Play").toUpperCase()
                            color: C.Theme.wait
                            font.pixelSize: 11
                            font.weight: Font.ExtraBold
                            font.letterSpacing: 1.4
                        }
                        Text {
                            width: parent.width
                            text: qsTr("This can’t be shown here")
                            wrapMode: Text.WordWrap
                            color: C.Theme.text
                            font.pixelSize: 19
                            font.weight: Font.ExtraBold
                        }
                    }
                }

                Text {
                    width: parent.width
                    text: qsTr("The console shows something protected, such as a video app or a film, which Remote Play does not pass on. Go to its home screen to play on.")
                    wrapMode: Text.WordWrap
                    lineHeight: 1.3
                    color: C.Theme.textSoft
                    font.pixelSize: 15
                }

                C.PillButton {
                    id: goToHomeButton
                    anchors.right: parent.right
                    kind: "primary"
                    iconName: "home"
                    text: qsTr("Go to the home screen")
                    onClicked: Chiaki.sessionGoHome()
                    Keys.onReturnPressed: clicked()
                    Keys.onEscapePressed: clicked()
                }
            }
        }
    }

    // The connection is weak (StreamSession's weakConnection, coplay/weaknote.h: over the last ten
    // seconds more lost than Settings › Sound & Wi-Fi's share, and frames lost for it): a note at the top
    // in the middle, as the apps and the page have it, out of the corners the statistics and the display use;
    // under the note about a caught mouse while that shows
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: caughtNote.visible ? 112 : 64
        height: 40
        width: lossRow.implicitWidth + 32
        radius: 20
        color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.88)
        border.width: 1
        border.color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.55)
        opacity: Chiaki.session && Chiaki.session.weakConnection ? 1.0 : 0.0
        visible: opacity
        Accessible.role: Accessible.StaticText
        Accessible.name: lossText.text

        Behavior on opacity { NumberAnimation { duration: 400 } }

        Row {
            id: lossRow
            anchors.centerIn: parent
            spacing: 8

            C.Icon {
                anchors.verticalCenter: parent.verticalCenter
                size: 16
                iconName: "wifi"
                color: C.Theme.wait
            }
            Text {
                id: lossText
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Weak connection")
                color: "#fde4a8"
                font.pixelSize: 14
                font.bold: true
            }
        }
    }

    Component {
        id: menuContentComponent

        StreamMenuContent {
            anchors.fill: parent
            shown: menuController.open
            onHidden: {
                menuController.closing = false;
                view.updateOverlayInteractionActive();
            }
            onCloseRequested: menuController.close()
            onDisplaySettingsRequested: {
                menuController.close();
                root.openDisplaySettings();
            }
            onPlaceboSettingsRequested: {
                menuController.close();
                root.openPlaceboSettings();
            }
            onDisplayPanelRequested: {
                menuController.close();
                settingsWindow.page = "overlays";
            }
            onChatRequested: {
                menuController.close();
                chatPanel.open = true;
            }
            onFriendsRequested: {
                menuController.close();
                friendsWindow.open = true;
            }
            onMusicRequested: {
                menuController.close();
                musicWindow.open = true;
            }
            onQueueRequested: {
                menuController.close();
                queueWindow.open = true;
            }
            onVoiceSettingsRequested: {
                menuController.close();
                settingsWindow.page = "voice";
            }
            onStyleSettingsRequested: {
                menuController.close();
                settingsWindow.page = "style";
            }
            // Share something else, the room staying: the Host page over the game, in its switching way
            onSourceRequested: {
                menuController.close();
                root.showHostDialog({ switching: true });
            }
            onKeysSettingsRequested: {
                menuController.close();
                settingsWindow.page = "keyboard";
            }
            onControllersSettingsRequested: {
                menuController.close();
                settingsWindow.page = "controllers";
            }
            onLiveSettingsRequested: {
                menuController.close();
                settingsWindow.page = "live";
            }
            onStreamPageRequested: (page) => {
                menuController.close();
                settingsWindow.page = page;
            }
            onArrangeRequested: {
                menuController.close();
                view.hud.editing = true;
            }
            onMainViewRequested: root.showMainView()
        }
    }

    /** Nobody shares a game ("Just talk" on the Host page): voices, webcams and the chat only. */
    readonly property bool talkOnly: !!Chiaki.session && Chiaki.session.coplayTalkOnly
    /** Viewers see the scenes: the app's own live stream, or OBS through the overlay. */
    readonly property bool scenesWatched: Chiaki.live.live || !!Chiaki.settings.overlayEnabled
    /** The live stream's two pictures are drawn: for a place that takes them, or for the preview windows. */
    readonly property bool drawsWide: (Chiaki.live.live && Chiaki.live.wide) || Chiaki.live.previewWide
    readonly property bool drawsUpright: (Chiaki.live.live && Chiaki.live.upright) || Chiaki.live.previewUpright
    /** What opens the stream menu here, for the lines that name it. */
    readonly property string menuKeys: Chiaki.controllers.length ? Chiaki.settings.stringForStreamMenuShortcut()
                                                                 : (Qt.platform.os === "osx" ? "⌘O" : "Ctrl+O")

    // A stream scene chosen in the stream menu (Starting soon, Be right back, ...) on this
    // screen too, as the viewers see it, under the stream menu. Not the Technical difficulties
    // the app puts up by itself while getting a lost connection back: that state shows here
    // anyway. Over a game it needs a renderer other than OpenGL (the note says it there); in
    // Just talk there is no game picture, so OpenGL draws it too. Just talk opens on the lobby
    // by itself (LiveScenes), for the host and every guest, in their own look.
    readonly property bool localSceneUp: (!useSeparateMenuWindow || view.talkOnly) && !!Chiaki.scenes
                 && Chiaki.scenes.current !== "" && Chiaki.scenes.current !== "game"
    /** The lobby on this screen takes clicks and taps on its people, and in Just talk the keys too. */
    readonly property bool lobbyTakesInput: view.localSceneUp && Chiaki.scenes.current === "lobby"
                 && !view.sessionLoading && !view.sessionError && view.StackView.status === StackView.Active
    onLobbyTakesInputChanged: updateSceneInput()
    onTalkOnlyChanged: {
        // A guest learns it from the host's first state: no picture is coming
        if (talkOnly && !sessionError)
            sessionLoading = false;
        updateSceneInput();
    }
    // Gone after the next session's view is there, it must not take that one's: only what it has still
    Component.onDestruction: {
        if (lobbyTakesInput)
            Chiaki.window.setSceneInput(false, false);
        for (; holds > 0; holds--)
            Chiaki.window.releaseInput();
    }

    /** Nothing lies over the picture, of this view or of the window (Main.qml): what does has the keys until it goes. */
    readonly property bool uncovered: holds === 0 && !root.overGame && !root.cardOpen
    onUncoveredChanged: if (uncovered) Qt.callLater(updateSceneInput)

    function updateSceneInput() {
        Chiaki.window.setSceneInput(lobbyTakesInput, lobbyTakesInput && talkOnly);
        // Arrows, Return and Escape, and a controller's buttons, for its people
        if (lobbyTakesInput && talkOnly && localSceneLoader.item && uncovered)
            localSceneLoader.item.sceneItem.forceActiveFocus();
    }

    Loader {
        id: localSceneLoader
        anchors.fill: parent
        active: view.localSceneUp
        onLoaded: view.updateSceneInput()
        sourceComponent: Component {
            Rectangle {
                readonly property Item sceneItem: localScene
                color: localScene.ground

                StreamScene {
                    id: localScene
                    // The lobby fills the window and stays readable in a small one (its people
                    // lay themselves out in any size); the other scenes are 16:9 in the middle
                    readonly property bool fills: scene === "lobby"
                    readonly property real fit: fills ? Math.max(0.5, Math.min(parent.width / 1920, parent.height / 1080))
                                                      : Math.min(parent.width / 1920, parent.height / 1080)
                    width: fills ? parent.width / fit : 1920
                    height: fills ? parent.height / fit : 1080
                    x: fills ? 0 : (parent.width - 1920 * fit) / 2
                    y: fills ? 0 : (parent.height - 1080 * fit) / 2
                    scale: fit
                    transformOrigin: Item.TopLeft
                    scene: Chiaki.scenes ? Chiaki.scenes.current : ""
                    interactive: view.lobbyTakesInput
                    viewers: view.scenesWatched
                    note: !view.talkOnly || !fills ? ""
                        : view.scenesWatched ? qsTr("Your viewers see this too · %1 opens the stream menu, other scenes are in it").arg(view.menuKeys)
                        : qsTr("No game is shared · %1 opens the stream menu").arg(view.menuKeys)
                    enabled: interactive
                }
            }
        }
    }

    // The console sleeps and the room stays: who may wakes it in the stream menu. The connecting
    // screen, asleep, and while it is woken
    readonly property bool consoleAsleep: !!Chiaki.session && Chiaki.session.coplayConsoleAsleep
    Loader {
        id: asleepView
        anchors.fill: parent
        active: view.consoleAsleep
        sourceComponent: Component {
            Connect.ConnectScene {
                id: asleepScene
                readonly property bool waking: !!Chiaki.session && Chiaki.session.coplayWaking
                mode: waking ? "waking" : "asleep"
                device: view.peer.device
                title: waking ? qsTr("Waking the console…") : qsTr("The console is asleep")
                subtitle: waking ? qsTr("The room stays while it wakes.")
                        : Chiaki.session && Chiaki.session.coplayMayWake
                          ? qsTr("The room stays. To play on, wake the console: %1 opens the stream menu.").arg(view.menuKeys)
                          : qsTr("The room stays. The host can wake the console.")
                steps: waking ? [qsTr("Waking it"), qsTr("Reaching the console"), qsTr("Starting the picture")] : []
                step: 0
                hints: [{ keys: view.keysOf(view.menuKeys), label: qsTr("Stream menu") }]

                FrameAnimation {
                    running: asleepView.visible && view.windowShown
                    onTriggered: asleepScene.t += Math.min(frameTime, 0.1)
                }
            }
        }
    }

    // Nobody shares a game ("Just talk" on the Host page) and the plain view is chosen (stream
    // menu → Scenes): voices, webcams and the chat only. Gives way to any scene.
    Rectangle {
        anchors.fill: parent
        visible: view.talkOnly && !view.localSceneUp
        color: "#07060f"

        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - 48, 560)
            spacing: 14

            C.Icon {
                Layout.alignment: Qt.AlignHCenter
                iconName: "chat"
                size: 56
                color: "#c4b5fd"
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: 26
                font.bold: true
                color: "white"
                text: qsTr("Just talking")
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                font.pixelSize: 17
                color: "#d4d4e8"
                textFormat: Text.PlainText
                text: qsTr("No game is shared. Voice chat, webcams and the chat work as in a game: %1 opens the stream menu, where Scenes shows the lobby again.").arg(view.menuKeys)
            }
        }
    }

    // The menu over the whole game picture: it slides its parts in and out by itself, and
    // says when it is gone (onHidden above)
    Item {
        id: menuView
        anchors.fill: parent
        visible: !useSeparateMenuWindow && (menuController.open || menuController.closing)
        enabled: !useSeparateMenuWindow && menuController.open
        onVisibleChanged: {
            // Not one that only slides out still, shown again as a page over it goes
            if (visible && menuController.open)
                menuController.hold(inlineMenuContent.item ? inlineMenuContent.item.initialFocusItem : null);
        }

        Loader {
            id: inlineMenuContent
            anchors.fill: parent
            active: !useSeparateMenuWindow
            sourceComponent: menuContentComponent
        }
    }

    // What is shown on top of the game picture: players, webcams, controllers.
    //
    // On macOS it sits in a see-through window of its own (StreamHudWindow), which costs the
    // stream nothing. On Windows such a window shows nothing, so everywhere else the display
    // is part of this scene, which the app lays over the game like the stream menu
    // (Chiaki.hudInline). That needs the Vulkan renderer: with OpenGL a scene that changes
    // while the game is drawn comes out garbled, which is why the stream menu is a window
    // there too, and so the display stays a window with OpenGL on every system.
    readonly property bool hudInline: Chiaki.hudInline && !useSeparateMenuWindow
    readonly property bool hudAllowed: !menuController.open && !menuController.closing && !view.localSceneUp
                 && !view.sessionLoading && !view.sessionError
                 && Chiaki.window.visibility !== Window.Hidden
                 && Chiaki.window.visibility !== Window.Minimized
                 && view.StackView.status === StackView.Active
    /** The display, whichever way it is shown; `hud.editing = true` starts arranging. */
    readonly property Item hud: hudInline ? inlineHud.item : (hudWindow ? hudWindow.hud : null)

    Loader {
        id: inlineHud
        anchors.fill: parent
        active: view.hudInline
        sourceComponent: Component {
            StreamHud {
                // Not "view: view": in here that name is this object's own property
                view: inlineHud.parent
                chatOpen: chatPanel.open
                allowed: view.hudAllowed
                // Arranging needs the mouse and the keys, which otherwise all go to the game
                onEditingChanged: {
                    if (editing)
                        view.grabInput(this);
                    else
                        view.releaseInput();
                    view.updateOverlayInteractionActive();
                }
            }
        }
    }

    // The browser sources (Chiaki.sources, docs/live-streaming.md): one web page each, shown on the stream's
    // pictures and, if wanted, over the game on the streamer's own screen (with OpenGL nothing can be drawn over it)
    WebPages {
        id: webPages
        wide: view.drawsWide && !useSeparateMenuWindow
        upright: view.drawsUpright && !useSeparateMenuWindow
        screen: !useSeparateMenuWindow
        Component.onCompleted: Chiaki.sources.drawing = true
        Component.onDestruction: Chiaki.sources.drawing = false
    }

    Loader {
        active: !useSeparateMenuWindow && Chiaki.sources.onScreen
        anchors.fill: parent
        sourceComponent: Component {
            Item {
                WebLayer {
                    readonly property real fit: Math.min(parent.width / 1920, parent.height / 1080)
                    picture: "screen"
                    pages: webPages
                    sceneUp: view.localSceneUp
                    x: (parent.width - 1920 * fit) / 2
                    y: (parent.height - 1080 * fit) / 2
                    scale: fit
                    transformOrigin: Item.TopLeft
                    enabled: false
                }
            }
        }
    }

    // Going live (Chiaki.live): the display once more, laid out like the one on screen but
    // 16:9, and drawn into a picture of the stream's size that the app lays over the game
    // picture of the stream (QmlMainWindow::captureLiveFrame). It never shows on screen:
    // `hideSource` keeps it out of this scene and the tiny item below only keeps Qt drawing it.
    // Qt draws it only with Vulkan (with OpenGL this scene must not change while playing).
    Loader {
        id: liveOverlayLoader
        anchors.fill: parent
        /** A stream scene (Starting soon, Be right back, ...) takes the place of the game picture. */
        readonly property bool sceneUp: !!Chiaki.scenes && Chiaki.scenes.shown !== "game"
        /** A Twitch alert is up: it goes on top of whatever the stream shows. */
        readonly property bool alertUp: !!Chiaki.alerts && !!Chiaki.alerts.current.kind
        active: view.drawsWide && !useSeparateMenuWindow && (!!Chiaki.live.values.overlays || sceneUp || alertUp || Chiaki.sources.onWide)
        onSceneUpChanged: if (active) Chiaki.window.setLiveScene(sceneUp)
        onActiveChanged: Chiaki.window.setLiveScene(active && sceneUp)
        sourceComponent: Component {
            Item {
                id: liveOverlay

                Item {
                    id: liveCanvas
                    // The same size on screen as the display the player sees, as wide as 16:9 makes it
                    height: Math.max(360, view.height)
                    width: Math.round(height * 16 / 9)

                    StreamHud {
                        id: liveHud
                        anchors.fill: parent
                        view: liveOverlayLoader.parent
                        broadcast: true
                        allowed: !!Chiaki.live.values.overlays && !liveOverlayLoader.sceneUp
                        // Never takes a click or a key
                        enabled: false
                    }

                    StreamScene {
                        visible: liveOverlayLoader.sceneUp
                        scene: Chiaki.scenes ? Chiaki.scenes.shown : ""
                        scale: liveCanvas.height / 1080
                        transformOrigin: Item.TopLeft
                        enabled: false
                    }

                    // Web pages: over the cards and those that stay over a scene too, under the alerts
                    WebLayer {
                        picture: "wide"
                        pages: webPages
                        sceneUp: liveOverlayLoader.sceneUp
                        scale: liveCanvas.height / 1080
                        transformOrigin: Item.TopLeft
                    }

                    StreamAlert {
                        scale: liveCanvas.height / 1080
                        transformOrigin: Item.TopLeft
                        enabled: false
                    }
                }

                ShaderEffectSource {
                    id: liveTexture
                    sourceItem: liveCanvas
                    hideSource: true
                    live: true
                    recursive: false
                    textureSize: Chiaki.live.streamSize
                    format: ShaderEffectSource.RGBA8
                    // Drawn as one pixel that nobody can make out; without it Qt would not draw the picture
                    x: parent.width - 1
                    y: parent.height - 1
                    width: 1
                    height: 1
                    opacity: 0.01
                    Component.onCompleted: Chiaki.window.setLiveOverlay(liveTexture)
                    Component.onDestruction: Chiaki.window.setLiveOverlay(null)
                }
            }
        }
    }

    // The upright picture of the stream (TikTok, YouTube Shorts), the same way: its own display,
    // scenes and alerts (UprightStage.qml), while a place takes one. It also says where the game goes.
    Loader {
        id: uprightOverlayLoader
        anchors.fill: parent
        readonly property bool sceneUp: liveOverlayLoader.sceneUp
        active: view.drawsUpright && !useSeparateMenuWindow
        onSceneUpChanged: if (active) Chiaki.window.setLiveScene(sceneUp, true)
        onActiveChanged: Chiaki.window.setLiveScene(active && sceneUp, true)
        sourceComponent: Component {
            Item {
                UprightStage {
                    id: uprightCanvas
                    scene: Chiaki.scenes ? Chiaki.scenes.shown : "game"
                    pages: webPages
                    enabled: false
                }

                ShaderEffectSource {
                    id: uprightTexture
                    sourceItem: uprightCanvas
                    hideSource: true
                    live: true
                    recursive: false
                    textureSize: Chiaki.live.uprightSize
                    format: ShaderEffectSource.RGBA8
                    // As above: one pixel that nobody can make out, beside the wide one's
                    x: parent.width - 2
                    y: parent.height - 1
                    width: 1
                    height: 1
                    opacity: 0.01
                    Component.onCompleted: Chiaki.window.setLiveOverlay(uprightTexture, true)
                    Component.onDestruction: Chiaki.window.setLiveOverlay(null, true)
                }
            }
        }
    }

    // Twitch alerts on the streamer's own screen too, if they want (Settings → Alerts)
    Loader {
        active: !useSeparateMenuWindow && !!Chiaki.alerts && !!Chiaki.alerts.values.on_screen
        anchors.fill: parent
        sourceComponent: Component {
            Item {
                StreamAlert {
                    anywhere: true
                    // As wide as 16:9 makes it, in the middle
                    readonly property real fit: Math.min(parent.width / 1920, parent.height / 1080)
                    x: (parent.width - 1920 * fit) / 2
                    scale: fit
                    transformOrigin: Item.TopLeft
                    enabled: false
                }
            }
        }
    }

    // While a scene is up, the streamer sees which one and how to get back to the game. Just
    // talk's lobby says it for a moment itself (its note), not over its head the whole time; the
    // other scenes say the way back.
    Rectangle {
        // Not over the stream menu, whose Scenes button says it there
        visible: ((liveOverlayLoader.active && liveOverlayLoader.sceneUp) || view.localSceneUp)
                 && !menuController.open && !menuController.closing
                 && (!view.talkOnly || (!!Chiaki.scenes && Chiaki.scenes.current !== "lobby"))
        anchors.horizontalCenter: parent.horizontalCenter
        y: 16
        height: 40
        width: sceneNote.implicitWidth + 40
        radius: 20
        color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.88)
        border.width: 1
        border.color: Qt.rgba(245 / 255, 185 / 255, 66 / 255, 0.55)

        Text {
            id: sceneNote
            anchors.centerIn: parent
            color: "#fde4a8"
            font.pixelSize: 14
            font.bold: true
            textFormat: Text.PlainText
            text: {
                const id = Chiaki.scenes ? Chiaki.scenes.shown : "";
                const list = Chiaki.scenes ? Chiaki.scenes.scenes : [];
                const found = list.find((s) => s.id === id);
                // Shown here as well: only the way back is news
                if (view.localSceneUp && id === Chiaki.scenes.current && view.talkOnly && !view.scenesWatched)
                    return qsTr("Back to the lobby: %1 opens the stream menu → Scenes → Lobby").arg(view.menuKeys);
                if (view.localSceneUp && id === Chiaki.scenes.current && view.talkOnly)
                    return qsTr("Your viewers see this too · Other scenes: stream menu → Scenes");
                if (view.localSceneUp && id === Chiaki.scenes.current)
                    return qsTr("Your viewers see this too · Back to the game: stream menu → Scenes → The game");
                return qsTr("Viewers see: %1").arg(found ? found.name : id);
            }
        }
    }

    // The mouse was just caught for aiming: for a moment, how to get it back
    Rectangle {
        id: caughtNote
        property bool shown: false

        visible: opacity > 0
        opacity: shown && Chiaki.keyMouse.caught && !menuController.open ? 1 : 0
        anchors.horizontalCenter: parent.horizontalCenter
        // Under the note about a scene, if that is up too
        y: 64
        height: 40
        width: caughtText.implicitWidth + 40
        radius: 20
        color: Qt.rgba(14 / 255, 11 / 255, 30 / 255, 0.88)
        border.width: 1
        border.color: Qt.rgba(140 / 255, 82 / 255, 1, 0.6)

        Behavior on opacity {
            NumberAnimation { duration: 200 }
        }

        Text {
            id: caughtText
            // The stream menu's shortcut on the keyboard, the one that still works while the mouse is caught
            readonly property string menuKeys: Qt.platform.os === "osx" ? "⌘O" : qsTr("Ctrl+O")
            anchors.centerIn: parent
            color: "#e7dcff"
            font.pixelSize: 14
            font.bold: true
            textFormat: Text.PlainText
            text: Chiaki.keyMouse.catchKey.length > 0
                  ? qsTr("The mouse aims · %1 lets it go · %2 opens the menu").arg(Chiaki.keyMouse.catchKey).arg(menuKeys)
                  : qsTr("The mouse aims · %1 opens the menu and lets it go").arg(menuKeys)
        }

        Timer {
            id: caughtTimer
            interval: 6000
            onTriggered: caughtNote.shown = false
        }

        Connections {
            target: Chiaki.keyMouse

            function onCaughtChanged() {
                caughtNote.shown = Chiaki.keyMouse.caught;
                if (Chiaki.keyMouse.caught)
                    caughtTimer.restart();
            }
        }
    }

    Loader {
        id: hudWindowLoader
        active: !view.hudInline
        sourceComponent: Component {
            StreamHudWindow {
                view: hudWindowLoader.parent
            }
        }
        onLoaded: {
            item.hud.chatOpen = Qt.binding(() => chatPanel.open);
            item.hud.allowed = Qt.binding(() => view.hudAllowed);
        }
    }
    readonly property var hudWindow: hudWindowLoader.item

    // Remote desktop: who may control this computer (or the game computer), above every window, with Stop
    Loader {
        active: !!Chiaki.session && Chiaki.session.coplayHosting && Chiaki.session.coplayDesktopGuests.length > 0
        sourceComponent: Component {
            RemoteDesktopBar {}
        }
    }

    // Play Together text chat, from the stream menu or with Ctrl+T (⌘T)
    StreamChatPanel {
        id: chatPanel
        view: view
    }

    // Friends, from the stream menu: beside the picture, as the chat. Its settings open in
    // front of the game too, as the other settings pages there
    StreamFriendsWindow {
        id: friendsWindow
        view: view
        onSettingsRequested: settingsWindow.page = "friends"
        onPlaceRequested: (page) => settingsWindow.page = page
    }

    // The host's own music, from the room panel: beside the picture, as the friends
    StreamMusicWindow {
        id: musicWindow
        view: view
    }

    /** On the game's own monitor the previews stay in front, of the stream menu's window too. */
    function previewsForward() {
        for (const it of [widePreview.item, uprightPreview.item, viewersChat.item]) {
            if (it && it.inFront && it.visible)
                it.raise();
        }
    }

    // What goes out live, wide and upright, each in a window for another monitor (the stream menu's Go live)
    Loader {
        id: widePreview
        active: Chiaki.live.previewWide
        sourceComponent: Component {
            LivePreviewWindow {
                view: widePreview.parent
                upright: false
            }
        }
    }

    Loader {
        id: uprightPreview
        active: Chiaki.live.previewUpright
        sourceComponent: Component {
            LivePreviewWindow {
                view: uprightPreview.parent
                upright: true
            }
        }
    }

    // The viewers' chat of every platform (Chiaki.streamChat), from the stream menu's Go live or the settings
    Loader {
        id: viewersChat
        active: Chiaki.streamChat.window
        sourceComponent: Component {
            StreamChatWindow {
                view: viewersChat.parent
            }
        }
    }

    // The streamer's viewer queue, from the room panel: beside the picture, as the music
    ViewerQueueWindow {
        id: queueWindow
        view: view
    }

    // Voice & webcam, Keyboard & mouse and Controllers, opened from the stream menu
    StreamSettingsWindow {
        id: settingsWindow
        view: view
        onArrangeRequested: view.hud.editing = true
    }

    // The display options, opened from the stream menu
    // The connection was lost and the app is getting it back by itself (Chiaki.reconnecting).
    // A window of its own like the webcams, so that it shows with every renderer. It leaves
    // the keyboard and the controller to the game; the stream menu's close button ends the
    // session during this time as well.
    Window {
        id: reconnectBanner
        transientParent: view.streamWindow
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
        color: "transparent"
        width: reconnectRow.implicitWidth + 32
        height: 44
        x: view.streamGlobalX + Math.round((view.width - width) / 2)
        y: view.streamGlobalY + 20
        visible: Chiaki.reconnecting
                 && Chiaki.window.visibility !== Window.Hidden
                 && Chiaki.window.visibility !== Window.Minimized
                 && view.StackView.status === StackView.Active

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: Qt.rgba(0.04, 0.04, 0.08, 0.88)
            border.color: Qt.rgba(1, 1, 1, 0.18)

            RowLayout {
                id: reconnectRow
                anchors.centerIn: parent
                spacing: 10

                Connect.DotPulse {
                    Layout.alignment: Qt.AlignVCenter
                    running: reconnectBanner.visible
                }

                Label {
                    textFormat: Text.PlainText
                    text: Chiaki.reconnectStatus
                    color: "white"
                    font.pixelSize: 14
                }

                Rectangle {
                    Layout.leftMargin: 6
                    implicitWidth: reconnectCancelLabel.implicitWidth + 24
                    implicitHeight: 28
                    radius: height / 2
                    color: reconnectCancelArea.pressed ? Qt.rgba(1, 1, 1, 0.32)
                         : reconnectCancelArea.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.12)

                    Label {
                        id: reconnectCancelLabel
                        anchors.centerIn: parent
                        text: Chiaki.session && Chiaki.session.coplayGuest ? qsTr("Leave") : qsTr("Cancel")
                        color: "white"
                        font.pixelSize: 13
                        font.bold: true
                    }

                    MouseArea {
                        id: reconnectCancelArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: Chiaki.cancelReconnect()
                    }
                }
            }
        }
    }

    // A new release came out during this session (Chiaki.updateFound, asked every few hours): said
    // here for a few seconds without taking the keyboard or the controller from the game; the
    // question itself waits for the session's end (Main.qml), and the stream menu keeps the note.
    // A window of its own like the reconnect banner, so that it shows with every renderer.
    Window {
        id: updateBanner
        property string version: ""
        property bool shown: false
        transientParent: view.streamWindow
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
        color: "transparent"
        width: updateRow.implicitWidth + 32
        height: 44
        x: view.streamGlobalX + Math.round((view.width - width) / 2)
        y: view.streamGlobalY + 20
        // Not over the stream menu: its own line says it there (and its buttons stay free)
        visible: shown && !Chiaki.reconnecting && !menuController.open && !menuController.closing
                 && Chiaki.window.visibility !== Window.Hidden
                 && Chiaki.window.visibility !== Window.Minimized
                 && view.StackView.status === StackView.Active

        Connections {
            target: Chiaki

            function onUpdateFound(version) {
                if (!Chiaki.session)
                    return;
                updateBanner.version = version;
                updateBanner.shown = true;
                updateBannerTimer.restart();
            }
        }

        Timer {
            id: updateBannerTimer
            interval: 12000
            onTriggered: updateBanner.shown = false
        }

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: Qt.rgba(0.04, 0.04, 0.08, 0.88)
            border.color: Qt.rgba(0, 242 / 255, 1, 0.45)

            RowLayout {
                id: updateRow
                anchors.centerIn: parent
                spacing: 10

                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 9
                    implicitHeight: 9
                    radius: 4.5
                    color: "#8ef6ff"
                }

                Label {
                    textFormat: Text.PlainText
                    text: qsTr("ControlTogether %1 is out").arg(updateBanner.version)
                    color: "white"
                    font.pixelSize: 14
                    font.bold: true
                }

                Label {
                    text: qsTr("Update after this session")
                    color: Qt.rgba(1, 1, 1, 0.7)
                    font.pixelSize: 13
                }

                Rectangle {
                    Layout.leftMargin: 2
                    implicitWidth: 28
                    implicitHeight: 28
                    radius: height / 2
                    color: updateCloseArea.pressed ? Qt.rgba(1, 1, 1, 0.32)
                         : updateCloseArea.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.12)

                    Label {
                        anchors.centerIn: parent
                        text: "×"
                        color: "white"
                        font.pixelSize: 16
                        font.bold: true
                    }

                    MouseArea {
                        id: updateCloseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: updateBanner.shown = false
                    }
                }
            }
        }
    }

    // Hosting: the link to send while nobody is here yet, and what helps when a friend could not get in
    // (FirstFriendCard.qml). A window of its own like the banners above, so that it shows with every
    // renderer; it leaves the keys and the controller to the game.
    Window {
        id: firstFriendNote
        readonly property var session: Chiaki.session && Chiaki.session.coplayHosting ? Chiaki.session : null
        /** Closed by hand: the link not again this session; a friend who could not get in, until the next one. */
        property bool linkClosed: false
        property int unreachedClosed: 0
        readonly property int friends: session ? session.coplayPlayers.length - 1 : 0
        readonly property bool failed: !!session && session.coplayUnreached > unreachedClosed
        readonly property bool wanted: !!session && session.connected && (failed || (!linkClosed && !session.coplayHadFriend))
        transientParent: view.streamWindow
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
        color: "transparent"
        width: friendCard.width
        height: Math.max(1, friendCard.height)
        x: view.streamGlobalX + Math.max(12, view.width - width - 24)
        y: view.streamGlobalY + 24
        visible: wanted && !Chiaki.reconnecting && !menuController.open && !menuController.closing
                 && !view.sessionLoading && !view.sessionError
                 && Chiaki.window.visibility !== Window.Hidden
                 && Chiaki.window.visibility !== Window.Minimized
                 && view.StackView.status === StackView.Active
        // Somebody got in since: whoever could not before, or another; the words are old news
        onFriendsChanged: if (friends > 0 && session) unreachedClosed = session.coplayUnreached

        function dismiss() {
            if (failed)
                unreachedClosed = session ? session.coplayUnreached : 0;
            else
                linkClosed = true;
        }
        // A controller cannot reach the card's ×: opening the stream menu, which has the link and says
        // what helps, closes it then (as on a TV)
        readonly property bool menuOpen: menuController.open
        onMenuOpenChanged: if (menuOpen && wanted && Chiaki.controllers.length > 0) dismiss()

        Connections {
            target: Chiaki

            function onSessionChanged() {
                // Each session counts anew, also the one that takes a lost one's place
                firstFriendNote.unreachedClosed = 0;
                if (!Chiaki.session)
                    firstFriendNote.linkClosed = false;
            }
        }

        FirstFriendCard {
            id: friendCard
            width: Math.min(470, Math.max(260, view.width - 24))
            session: firstFriendNote.session
            failed: firstFriendNote.failed
            onClosed: firstFriendNote.dismiss()
        }
    }

    // The note that a clip was kept (ClipNote.qml, docs/clips.md), right after Save clip. A window of its own like the
    // ones above: it shows with every renderer and takes clicks, never the keys or the controller
    Window {
        id: clipNoteWindow
        transientParent: view.streamWindow
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
        color: "transparent"
        width: Math.max(1, clipNote.width)
        height: Math.max(1, clipNote.height)
        x: view.streamGlobalX + Math.round((view.width - width) / 2)
        y: view.streamGlobalY + 64
        visible: clipNote.visible && !Chiaki.reconnecting
                 && Chiaki.window.visibility !== Window.Hidden
                 && Chiaki.window.visibility !== Window.Minimized
                 && view.StackView.status === StackView.Active

        Connections {
            target: Chiaki.clips
            function onSaved(clip) {
                clipNote.show(clip, 0);
            }
            function onSaveFailed(why) {
                if (view.hud)
                    view.hud.say(why);
            }
        }

        ClipNote {
            id: clipNote
            playing: true
            // The app's own pages are behind a stream that OpenGL draws
            canOpen: !view.useSeparateMenuWindow
            room: view.width
            onOpen: (id) => root.showClip(id)
        }
    }

    // Somebody opened the companion with the code from the settings (CompanionAsk.qml), and that page is closed again:
    // the question over the game, as the note above
    Window {
        transientParent: view.streamWindow
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.NoDropShadowWindowHint
        color: "transparent"
        width: Math.max(320, Math.min(620, view.width - 32))
        height: companionAsk.implicitHeight
        x: view.streamGlobalX + Math.round((view.width - width) / 2)
        y: view.streamGlobalY + 64
        visible: companionAsk.wanted && settingsWindow.page !== "companion" && !Chiaki.reconnecting
                 && Chiaki.window.visibility !== Window.Hidden
                 && Chiaki.window.visibility !== Window.Minimized
                 && view.StackView.status === StackView.Active

        CompanionAsk {
            id: companionAsk
            anchors.fill: parent
        }
    }

    // The scenes' small pictures, while a companion shows them. With OpenGL nothing is drawn beside the game
    Loader {
        active: !useSeparateMenuWindow && !!Chiaki.companionPictures && Chiaki.companionPictures.scenesWanted
        sourceComponent: Component {
            CompanionScenes {}
        }
    }

    StreamMenuWindow {
        id: separateMenuWindow
        transientParent: view.streamWindow
        x: separateMenuX
        y: separateMenuY
        width: separateMenuWidth > 0 ? separateMenuWidth : view.width
        height: separateMenuHeight > 0 ? separateMenuHeight : view.height
        open: useSeparateMenuWindow && menuController.open
        closing: useSeparateMenuWindow && menuController.closing
        onCameForward: view.previewsForward()
        onCloseRequested: menuController.close()
        onDisplaySettingsRequested: {
            menuController.close();
            root.openDisplaySettings();
        }
        onPlaceboSettingsRequested: {
            menuController.close();
            root.openPlaceboSettings();
        }
        onMainViewRequested: root.showMainView()
        onDisplayPanelRequested: {
            menuController.close();
            settingsWindow.page = "overlays";
        }
        onChatRequested: {
            menuController.close();
            chatPanel.open = true;
        }
        onFriendsRequested: {
            menuController.close();
            friendsWindow.open = true;
        }
        onVoiceSettingsRequested: {
            menuController.close();
            settingsWindow.page = "voice";
        }
        onStyleSettingsRequested: {
            menuController.close();
            settingsWindow.page = "style";
        }
        onSourceRequested: {
            menuController.close();
            root.showHostDialog({ switching: true });
        }
        onKeysSettingsRequested: {
            menuController.close();
            settingsWindow.page = "keyboard";
        }
        onControllersSettingsRequested: {
            menuController.close();
            settingsWindow.page = "controllers";
        }
        onLiveSettingsRequested: {
            menuController.close();
            settingsWindow.page = "live";
        }
        onStreamPageRequested: (page) => {
            menuController.close();
            settingsWindow.page = page;
        }
        onMusicRequested: {
            menuController.close();
            musicWindow.open = true;
        }
        onQueueRequested: {
            menuController.close();
            queueWindow.open = true;
        }
        onArrangeRequested: {
            menuController.close();
            view.hud.editing = true;
        }
        onCloseAnimationFinished: {
            // The menu's window goes first, then the game's window is activated: activated while
            // the menu's was still up, the keys went to nothing once it hid (Windows: Ctrl+O and
            // the game's keys did nothing until the window was clicked)
            menuController.closing = false;
            view.updateOverlayInteractionActive();
            Qt.callLater(() => {
                if (view.streamWindow && !menuController.open)
                    view.streamWindow.requestActivate();
            });
        }
    }

    // Ending the session with a console: rest mode or left on (SessionStopDialog)
    SessionStopDialog {
        id: sessionStopDialog
        onAboutToShow: {
            sessionStopDialogActive = true;
            view.grabInput(null);
            view.updateOverlayInteractionActive();
        }
        onClosed: {
            view.releaseInput();
            sessionStopDialogActive = false;
            view.updateOverlayInteractionActive();
            if (closeAction)
                Chiaki.stopSession(closeAction === 1);
        }
    }

    // The same question where the menu has a window of its own (OpenGL): a window over the game
    // picture, as the menu's, with the box in it
    Window {
        id: separateSessionStopWindow
        visible: false
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: "transparent"
        transientParent: view.streamWindow
        modality: Qt.ApplicationModal

        onVisibleChanged: {
            if (visible) {
                const topLeft = view.mapToGlobal(0, 0);
                x = Math.round(topLeft.x);
                y = Math.round(topLeft.y);
                width = Math.round(view.width);
                height = Math.round(view.height);
                requestActivate();
                view.grabInput(null);
                separateStopDialog.open();
            } else {
                // Closed from outside (the session ended): no answer
                if (separateStopDialog.opened)
                    separateStopDialog.close();
            }
            view.updateOverlayInteractionActive();
        }

        SessionStopDialog {
            id: separateStopDialog
            onClosed: {
                const action = closeAction;
                closeAction = 0;
                separateSessionStopWindow.visible = false;
                view.releaseInput();
                view.updateOverlayInteractionActive();
                if (action)
                    Chiaki.stopSession(action === 1);
            }
        }
    }

    // The console asks for the user's passcode (SessionPinDialog), over the game
    SessionPinDialog {
        id: sessionPinDialog
        consoleName: Chiaki.session && Chiaki.session.nickname ? Chiaki.session.nickname : ""
        onAboutToShow: {
            sessionPinDialogActive = true;
            view.grabInput(null);
            view.updateOverlayInteractionActive();
        }
        onClosed: {
            view.releaseInput();
            sessionPinDialogActive = false;
            view.updateOverlayInteractionActive();
        }
        onPinEntered: (pin) => Chiaki.enterPin(pin)
        onCancelled: Chiaki.stopSession(false)
    }

    // The same where the menu has a window of its own (OpenGL): a window over the game picture
    Window {
        id: separateSessionPinWindow
        visible: false
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: "transparent"
        transientParent: view.streamWindow
        modality: Qt.ApplicationModal

        onVisibleChanged: {
            if (visible) {
                const topLeft = view.mapToGlobal(0, 0);
                x = Math.round(topLeft.x);
                y = Math.round(topLeft.y);
                width = Math.round(view.width);
                height = Math.round(view.height);
                requestActivate();
                view.grabInput(null);
                separatePinDialog.open();
            } else if (separatePinDialog.opened) {
                separatePinDialog.close();
            }
            view.updateOverlayInteractionActive();
        }

        SessionPinDialog {
            id: separatePinDialog
            consoleName: sessionPinDialog.consoleName
            onPinEntered: (pin) => Chiaki.enterPin(pin)
            onCancelled: Chiaki.stopSession(false)
            onClosed: {
                separateSessionPinWindow.visible = false;
                view.releaseInput();
                view.updateOverlayInteractionActive();
            }
        }
    }

    Connections {
        target: Chiaki

        function onSessionChanged() {
            if (!Chiaki.session) {
                // When it did not work, the connecting screen says why until Back is chosen
                if (!view.sessionError)
                    root.showMainView();
            } else {
                sessionError = false;
                errorTitle = "";
                errorText = "";
                errorDetail = "";
                view.notePeer();
                sessionLoading = !(Chiaki.window.loadingTransitionComplete || view.sessionPictureOff() || view.sessionTalkOnly());
            }
        }

        function onSessionError(title, text, detail) {
            view.notePeer();
            sessionError = true;
            sessionLoading = false;
            errorTitle = title;
            errorText = text;
            errorDetail = detail || "";
        }

        function onSessionPinDialogRequested() {
            if (sessionPinDialog.opened || separateSessionPinWindow.visible)
                return;
            menuController.close();
            if (useSeparateMenuWindow)
                separateSessionPinWindow.visible = true;
            else
                sessionPinDialog.open();
            Chiaki.window.requestOverlayUpdate();
        }

        function onSessionStopDialogRequested() {
            if (sessionStopDialog.opened || separateSessionStopWindow.visible)
                return;
            menuController.close();
            if (useSeparateMenuWindow)
                separateSessionStopWindow.visible = true;
            else
                sessionStopDialog.open();
            Chiaki.window.requestOverlayUpdate();
        }
    }

    Connections {
        target: Chiaki.window

        function onInputHoldsDropped() {
            view.holds = 0;
        }

        function onLoadingTransitionCompleteChanged() {
            if (Chiaki.window.loadingTransitionComplete) {
                sessionLoading = false;
                Chiaki.window.noteLoadingTransitionComplete();
                Chiaki.window.requestOverlayUpdate();
            } else if (Chiaki.session) {
                sessionLoading = !view.sessionPictureOff() && !view.sessionTalkOnly();
            }
        }

        function onMenuRequested() {
            if (sessionPinDialog.opened || sessionStopDialog.opened || separateSessionPinWindow.visible || separateSessionStopWindow.visible)
                return;
            // Under a page or a question of the main window (Main.overGame) the menu would open unseen
            if (root.overGame && !menuController.open)
                return;
            menuController.toggle();
            Chiaki.window.requestOverlayUpdate();
        }

        function onChatRequested() {
            if (menuController.open)
                menuController.close();
            chatPanel.open = !chatPanel.open;
        }
    }
    Connections {
        target: Chiaki

        function onSessionChanged() {
            if (!Chiaki.session)
                menuController.close();
        }
    }
    Connections {
        target: Chiaki.session

        function onConnectedChanged() {
            if (view.sessionPictureOff() || view.sessionTalkOnly())
                sessionLoading = false;
        }
    }
}
