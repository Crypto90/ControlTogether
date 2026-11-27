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

    readonly property var hostWindow: view.Window.window
    // What the stream's own windows (the stream menu and its questions with the OpenGL renderer,
    // the chat, friends, the display options, the reconnect note) belong to, and what gets the
    // keys back when they close. hostWindow is this scene's window, which is never on screen:
    // macOS keeps a window that belongs to it in front of the game anyway, elsewhere it has to be
    // the real stream window, as the display found out (StreamHudWindow). Belonging to the hidden
    // one, the menu did not show over the game on Windows, and the question when ending the
    // session (which holds every key and click until it is answered) stayed out of sight.
    readonly property var streamWindow: Qt.platform.os === "osx" ? hostWindow : Chiaki.window
    property bool sessionError: false
    property bool sessionLoading: true
    property list<Item> restoreFocusItems
    readonly property bool useSeparateMenuWindow: Chiaki.window.runtimeRendererBackend === 1
    // No picture of the console on this computer in this session: a host who plays on the TV
    // (controller only), or a guest who joined with the controller only. The session says so;
    // the setting behind it may have changed since it started and does not apply to guests.
    readonly property bool pictureOff: !!Chiaki.session && Chiaki.session.pictureOff
    readonly property bool soundOff: !!Chiaki.session && Chiaki.session.soundOff
    // What leaving asks. A guest only gets to see it where the host lets guests decide about
    // its console, and is told what it means for the others.
    readonly property string sleepQuestion: {
        const s = Chiaki.session;
        if (!s || !s.coplayGuest)
            return qsTr("Do you want the Console to go into sleep mode?");
        const host = (s.coplayPlayers || []).find((p) => p.host);
        return qsTr("Put %1's console into sleep mode?\nThat ends the session for everybody.").arg(host && host.name ? host.name : qsTr("the host"));
    }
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

    function grabInput(item) {
        Chiaki.window.grabInput();
        restoreFocusItems.push(hostWindow ? hostWindow.activeFocusItem : null);
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function releaseInput() {
        Chiaki.window.releaseInput();
        let item = restoreFocusItems.pop();
        if (item && item.visible)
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
                    view.grabInput(null);
                }
                open = true;
            }
            view.updateOverlayInteractionActive();
        }

        function close() {
            if (!open || closing)
                return;
            closing = true;
            open = false;
            view.releaseInput();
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

    /** The connecting screen is up: while it connects, the picture is off, or when it did not work. */
    readonly property bool connectShown: sessionError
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
                    mode: view.sessionError ? "failed"
                        : controllerOnly ? "controller"
                        : guest ? "joining"
                        : view.sessionConnected ? "starting" : "connecting"
                    device: view.peer.device
                    hostName: view.peer.host
                    cover: guest && !view.sessionError ? view.peer.cover : ""
                    title: view.sessionError ? view.errorTitle
                         : controllerOnly ? (view.soundOff ? qsTr("Controller only") : qsTr("Picture off"))
                         : view.peer.title
                    detail: view.sessionError ? view.errorDetail : ""
                    subtitle: view.sessionError ? view.errorText
                            : controllerOnly ? view.pictureOffText
                            : view.peer.subtitle
                    steps: view.sessionError || controllerOnly ? []
                         : guest ? [view.peer.reach, qsTr("The picture comes")]
                         : [view.peer.reach, view.pictureOff ? (view.soundOff ? qsTr("Controller only") : qsTr("Picture off")) : qsTr("Starting the picture")]
                    step: guest || view.sessionConnected ? 1 : 0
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
            onVisibleChanged: if (visible) view.grabInput(failedKeys)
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

    ColumnLayout {
        id: cantDisplayMessage
        anchors.centerIn: parent
        opacity: Chiaki.window.hasVideo && Chiaki.session && Chiaki.session.cantDisplay ? 1.0 : 0.0
        visible: opacity
        spacing: 30

        Behavior on opacity { NumberAnimation { duration: 250 } }

        onVisibleChanged: {
            if (visible) {
                menuController.close();
                view.grabInput(goToHomeButton);
            } else {
                view.releaseInput();
            }
        }

        Label {
            Layout.alignment: Qt.AlignCenter
            text: qsTr("The screen contains content that can't be displayed using Remote Play.")
        }

        Button {
            id: goToHomeButton
            Layout.alignment: Qt.AlignCenter
            Layout.preferredHeight: 60
            text: qsTr("Go to Home Screen")
            Material.background: activeFocus ? parent.Material.accent : undefined
            Material.roundedScale: Material.SmallScale
            onClicked: Chiaki.sessionGoHome()
            Keys.onReturnPressed: clicked()
            Keys.onEscapePressed: clicked()
        }
    }

    RoundButton {
        anchors {
            right: parent.right
            top: parent.top
            margins: 40
        }
        icon.source: "qrc:/icons/discover-off-24px.svg"
        icon.width: 50
        icon.height: 50
        padding: 20
        checked: true
        opacity: networkIndicatorTimer.running ? 0.7 : 0.0
        visible: opacity
        Material.background: Material.accent

        Behavior on opacity { NumberAnimation { duration: 400 } }

        Timer {
            id: networkIndicatorTimer
            running: Chiaki.session?.averagePacketLoss > (Chiaki.settings.wifiDroppedNotif * 0.01)
            interval: 400
        }
    }

    Component {
        id: streamStatsContent
        Item {
            id: streamStatsContentRoot
            anchors.fill: parent
            ColumnLayout {
                anchors {
                    right: parent.right
                    verticalCenter: parent.verticalCenter
                    rightMargin: 5
                }

                Label {
                    Layout.alignment: Qt.AlignRight
                    text: "Mbps"
                    font.pixelSize: 18
                    visible: Chiaki.session ? true : false

                    Label {
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: parent.visible ? Chiaki.session.measuredBitrate.toFixed(1) : ""
                        color: Material.accent
                        font.bold: true
                        font.pixelSize: 28
                    }
                }

                // Which picture the host sends (a host that offers a choice says so), as on the page
                Label {
                    id: hostPictureStat
                    readonly property var picture: Chiaki.session && Chiaki.session.coplayGuest ? Chiaki.session.coplayPicture : ({})
                    readonly property var format: picture.step === "smaller" ? picture.smaller : picture.original
                    Layout.alignment: Qt.AlignRight
                    visible: !!picture.step
                    text: picture.step === "smaller" ? qsTr("smaller picture") : qsTr("original picture")
                    font.pixelSize: 15

                    Label {
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: hostPictureStat.format && hostPictureStat.format.height ? hostPictureStat.format.height + "p" : "–"
                        font.bold: true
                        color: "#90caf9"
                        font.pixelSize: 18
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("queue depth avg")
                    font.pixelSize: 15
                    opacity: Chiaki.session ? 1 : 0
                    visible: opacity > 0

                    Behavior on opacity { NumberAnimation { duration: 250 } }

                    Label {
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: parent.visible ? Chiaki.window.queueDepthAverage.toFixed(1) : ""
                        font.bold: true
                        color: "#90caf9"
                        font.pixelSize: 18
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("pending frame age")
                    font.pixelSize: 15
                    opacity: Chiaki.session ? 1 : 0
                    visible: opacity > 0

                    Behavior on opacity { NumberAnimation { duration: 250 } }

                    Label {
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: parent.visible ? qsTr("%1 ms").arg((Chiaki.window.pendingFrameAge * 1000.0).toFixed(0)) : ""
                        font.bold: true
                        color: "#90caf9"
                        font.pixelSize: 18
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignRight
                    id: statsPacketLossLabel
                    text: qsTr("packet loss")
                    font.pixelSize: 15
                    opacity: Chiaki.session ? 1 : 0
                    visible: opacity > 0

                    Behavior on opacity { NumberAnimation { duration: 250 } }

                    Label {
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: parent.visible ? "%1<font size=\"1\">%</font>".arg((((Chiaki.session && isFinite(Chiaki.session.averagePacketLoss)) ? Chiaki.session.averagePacketLoss : 0) * 100).toFixed(1)) : ""
                        font.bold: true
                        color: "#ef9a9a"
                        font.pixelSize: 18
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("dropped frames")
                    font.pixelSize: 15
                    opacity: Chiaki.session ? 1 : 0
                    visible: opacity > 0

                    Behavior on opacity { NumberAnimation { duration: 250 } }

                    Label {
                        id: statsDroppedFramesLabel
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: parent.visible ? Chiaki.window.droppedFrames : ""
                        color: "#ef9a9a"
                        font.bold: true
                        font.pixelSize: 18
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("lost frames")
                    font.pixelSize: 15
                    opacity: Chiaki.session ? 1 : 0
                    visible: opacity > 0

                    Behavior on opacity { NumberAnimation { duration: 250 } }

                    Label {
                        anchors {
                            right: parent.left
                            baseline: parent.baseline
                            rightMargin: 5
                        }
                        text: parent.visible ? ((Chiaki.session && isFinite(Chiaki.session.framesLost)) ? Chiaki.session.framesLost : 0) : ""
                        color: "#ef9a9a"
                        font.bold: true
                        font.pixelSize: 18
                    }
                }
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
                displayPanel.open = true;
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
            onKeysSettingsRequested: {
                menuController.close();
                settingsWindow.page = "keyboard";
            }
            onControllersSettingsRequested: {
                menuController.close();
                settingsWindow.page = "controllers";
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
    Component.onDestruction: Chiaki.window.setSceneInput(false, false)

    function updateSceneInput() {
        Chiaki.window.setSceneInput(lobbyTakesInput, lobbyTakesInput && talkOnly);
        // Arrows, Return and Escape, and a controller's buttons, for its people
        if (lobbyTakesInput && talkOnly && localSceneLoader.item && !menuController.open)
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
                    note: view.talkOnly && fills ? qsTr("No game is shared · %1 opens the stream menu").arg(view.menuKeys) : ""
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
            if (visible)
                view.grabInput(inlineMenuContent.item ? inlineMenuContent.item.initialFocusItem : null);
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
        active: Chiaki.live.live && !useSeparateMenuWindow && (!!Chiaki.live.values.overlays || sceneUp || alertUp)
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

    // Twitch alerts on the streamer's own screen too, if they want (Settings → Alerts)
    Loader {
        active: !useSeparateMenuWindow && !!Chiaki.alerts && !!Chiaki.alerts.values.on_screen
        anchors.fill: parent
        sourceComponent: Component {
            Item {
                StreamAlert {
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

    // While a scene is up, the streamer sees which one and how to get back to the game. In Just
    // talk without viewers the lobby says it for a moment itself; the other scenes say the way back.
    Rectangle {
        // Not over the stream menu, whose Scenes button says it there
        visible: ((liveOverlayLoader.active && liveOverlayLoader.sceneUp) || view.localSceneUp)
                 && !menuController.open && !menuController.closing
                 && (!view.talkOnly || view.scenesWatched || (!!Chiaki.scenes && Chiaki.scenes.current !== "lobby"))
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
    }

    // Voice & webcam, Keyboard & mouse and Controllers, opened from the stream menu
    StreamSettingsWindow {
        id: settingsWindow
        view: view
    }

    // The display options, opened from the stream menu
    StreamDisplayPanel {
        id: displayPanel
        view: view
        onArrangeRequested: view.hud.editing = true
    }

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

    StreamMenuWindow {
        id: separateMenuWindow
        transientParent: view.streamWindow
        x: separateMenuX
        y: separateMenuY
        width: separateMenuWidth > 0 ? separateMenuWidth : view.width
        height: separateMenuHeight > 0 ? separateMenuHeight : view.height
        open: useSeparateMenuWindow && menuController.open
        closing: useSeparateMenuWindow && menuController.closing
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
            displayPanel.open = true;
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
        onKeysSettingsRequested: {
            menuController.close();
            settingsWindow.page = "keyboard";
        }
        onControllersSettingsRequested: {
            menuController.close();
            settingsWindow.page = "controllers";
        }
        onArrangeRequested: {
            menuController.close();
            view.hud.editing = true;
        }
        onCloseAnimationFinished: {
            if (view.streamWindow)
                view.streamWindow.requestActivate();
            menuController.closing = false;
            view.updateOverlayInteractionActive();
        }
    }

    Popup {
        id: sessionStopDialog
        property int closeAction: 0
        parent: Overlay.overlay
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        modal: true
        padding: 30
        onAboutToShow: {
            closeAction = 0;
            sessionStopDialogActive = true;
            view.updateOverlayInteractionActive();
        }
        onClosed: {
            view.releaseInput();
            sessionStopDialogActive = false;
            view.updateOverlayInteractionActive();
            if (closeAction)
                Chiaki.stopSession(closeAction == 1);
        }

        ColumnLayout {
            Label {
                Layout.alignment: Qt.AlignCenter
                text: qsTr("Disconnect Session")
                font.bold: true
                font.pixelSize: 24
            }

            Label {
                Layout.topMargin: 10
                Layout.alignment: Qt.AlignCenter
                horizontalAlignment: Text.AlignHCenter
                text: view.sleepQuestion
                font.pixelSize: 20
            }

            RowLayout {
                Layout.topMargin: 30
                Layout.alignment: Qt.AlignCenter
                spacing: 30

                Button {
                    id: sleepButton
                    Layout.preferredWidth: 200
                    Layout.minimumHeight: 80
                    Layout.maximumHeight: 80
                    text: qsTr("Sleep")
                    font.pixelSize: 24
                    Material.roundedScale: Material.SmallScale
                    Material.background: activeFocus ? parent.Material.accent : undefined
                    KeyNavigation.right: noButton
                    Keys.onReturnPressed: clicked()
                    Keys.onEscapePressed: sessionStopDialog.close()
                    onVisibleChanged: if (visible) view.grabInput(sleepButton)
                    onClicked: {
                        sessionStopDialog.closeAction = 1;
                        sessionStopDialog.close();
                    }
                }

                Button {
                    id: noButton
                    Layout.preferredWidth: 200
                    Layout.minimumHeight: 80
                    Layout.maximumHeight: 80
                    text: qsTr("No")
                    font.pixelSize: 24
                    Material.roundedScale: Material.SmallScale
                    Material.background: activeFocus ? parent.Material.accent : undefined
                    KeyNavigation.left: sleepButton
                    Keys.onReturnPressed: clicked()
                    Keys.onEscapePressed: sessionStopDialog.close()
                    onClicked: {
                        sessionStopDialog.closeAction = 2;
                        sessionStopDialog.close();
                    }
                }
            }
        }
    }

    Window {
        id: separateSessionStopWindow
        property int closeAction: 0
        readonly property int dialogWidth: 700
        readonly property int dialogHeight: 260
        visible: false
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: "transparent"
        transientParent: view.streamWindow
        modality: Qt.ApplicationModal
        x: separateDialogX
        y: separateDialogY
        width: dialogWidth
        height: dialogHeight

        onVisibleChanged: {
            if (visible) {
                closeAction = 0;
                view.updateSeparateDialogGeometry(width, height);
                requestActivate();
                view.grabInput(separateSleepButton);
            } else {
                view.releaseInput();
                if (closeAction)
                    Chiaki.stopSession(closeAction === 1);
            }
            view.updateOverlayInteractionActive();
        }

        Rectangle {
            anchors.fill: parent
            radius: 12
            color: Material.background
            border.color: "#666666"
            border.width: 1
        }

        ColumnLayout {
            anchors.centerIn: parent

            Label {
                Layout.alignment: Qt.AlignCenter
                text: qsTr("Disconnect Session")
                font.bold: true
                font.pixelSize: 24
            }

            Label {
                Layout.topMargin: 10
                Layout.alignment: Qt.AlignCenter
                horizontalAlignment: Text.AlignHCenter
                text: view.sleepQuestion
                font.pixelSize: 20
            }

            RowLayout {
                Layout.topMargin: 30
                Layout.alignment: Qt.AlignCenter
                spacing: 30

                Button {
                    id: separateSleepButton
                    Layout.preferredWidth: 200
                    Layout.minimumHeight: 80
                    Layout.maximumHeight: 80
                    text: qsTr("Sleep")
                    font.pixelSize: 24
                    Material.roundedScale: Material.SmallScale
                    Material.background: activeFocus ? parent.Material.accent : undefined
                    KeyNavigation.right: separateNoButton
                    Keys.onReturnPressed: clicked()
                    Keys.onEscapePressed: separateSessionStopWindow.visible = false
                    onClicked: {
                        separateSessionStopWindow.closeAction = 1;
                        separateSessionStopWindow.visible = false;
                    }
                }

                Button {
                    id: separateNoButton
                    Layout.preferredWidth: 200
                    Layout.minimumHeight: 80
                    Layout.maximumHeight: 80
                    text: qsTr("No")
                    font.pixelSize: 24
                    Material.roundedScale: Material.SmallScale
                    Material.background: activeFocus ? parent.Material.accent : undefined
                    KeyNavigation.left: separateSleepButton
                    Keys.onReturnPressed: clicked()
                    Keys.onEscapePressed: separateSessionStopWindow.visible = false
                    onClicked: {
                        separateSessionStopWindow.closeAction = 2;
                        separateSessionStopWindow.visible = false;
                    }
                }
            }
        }
    }

    Dialog {
        id: sessionPinDialog
        parent: Overlay.overlay
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        title: qsTr("Console Login PIN")
        modal: true
        closePolicy: Popup.NoAutoClose
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAboutToShow: {
            standardButton(Dialog.Ok).enabled = Qt.binding(function() {
                return pinField.acceptableInput;
            });
            view.grabInput(pinField);
            sessionPinDialogActive = true;
            view.updateOverlayInteractionActive();
        }
        onClosed: {
            view.releaseInput();
            sessionPinDialogActive = false;
            view.updateOverlayInteractionActive();
        }
        onAccepted: Chiaki.enterPin(pinField.text)
        onRejected: Chiaki.stopSession(false)
        Material.roundedScale: Material.MediumScale

        TextField {
            id: pinField
            echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
            implicitWidth: 200
            validator: RegularExpressionValidator { regularExpression: /[0-9]{4}/ }
            Keys.onReturnPressed: {
                if(sessionPinDialog.standardButton(Dialog.Ok).enabled)
                    sessionPinDialog.standardButton(Dialog.Ok).clicked()
            }
        }
    }

    Window {
        id: separateSessionPinWindow
        readonly property int dialogWidth: 360
        readonly property int dialogHeight: 220
        visible: false
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: "transparent"
        transientParent: view.streamWindow
        modality: Qt.ApplicationModal
        x: separateDialogX
        y: separateDialogY
        width: dialogWidth
        height: dialogHeight

        onVisibleChanged: {
            if (visible) {
                separatePinField.text = "";
                view.updateSeparateDialogGeometry(width, height);
                requestActivate();
                view.grabInput(separatePinField);
            } else {
                view.releaseInput();
            }
            view.updateOverlayInteractionActive();
        }

        Rectangle {
            anchors.fill: parent
            radius: 12
            color: Material.background
            border.color: "#666666"
            border.width: 1
        }

        ColumnLayout {
            anchors {
                fill: parent
                margins: 24
            }

            Label {
                Layout.alignment: Qt.AlignCenter
                text: qsTr("Console Login PIN")
                font.bold: true
                font.pixelSize: 24
            }

            TextField {
                id: separatePinField
                Layout.topMargin: 20
                Layout.fillWidth: true
                echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                validator: RegularExpressionValidator { regularExpression: /[0-9]{4}/ }
                Keys.onReturnPressed: if (acceptableInput) separatePinOkButton.clicked()
                Keys.onEscapePressed: separateSessionPinWindow.visible = false
            }

            RowLayout {
                Layout.topMargin: 20
                Layout.alignment: Qt.AlignRight
                spacing: 16

                Button {
                    text: qsTr("Cancel")
                    Keys.onReturnPressed: clicked()
                    onClicked: {
                        separateSessionPinWindow.visible = false;
                        Chiaki.stopSession(false);
                    }
                }

                Button {
                    id: separatePinOkButton
                    text: qsTr("OK")
                    enabled: separatePinField.acceptableInput
                    Keys.onReturnPressed: clicked()
                    onClicked: {
                        const pin = separatePinField.text;
                        separateSessionPinWindow.visible = false;
                        Chiaki.enterPin(pin);
                    }
                }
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
