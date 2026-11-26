import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material

import org.streetpea.chiaking

import "controls"

Item {
    id: root
    property list<Item> restoreFocusItems
    property bool initialAsk: false
    readonly property bool preferSeparateStreamSettingsWindows: Chiaki.window.runtimeRendererBackend === 1 && Chiaki.session
    property bool useSeparateStreamSettingsWindows: false
    // Colours of GamerNova.net
    Material.theme: Material.Dark
    Material.accent: "#8c52ff"
    Material.primary: "#161230"
    Material.background: "#0d0b1f"

    function controllerButton(name) {
        let type = "deck";
        for (let i = 0; i < Chiaki.controllers.length; ++i) {
            if (Chiaki.controllers[i].playStation) {
                type = "ps";
                break;
            }
        }
        return "image://svg/button-%1#%2".arg(type).arg(name);
    }
    function grabInput(item) {
        Chiaki.window.grabInput();
        restoreFocusItems.push(Window.window.activeFocusItem);
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function releaseInput() {
        Chiaki.window.releaseInput();
        let item = restoreFocusItems.pop();
        if (item && item.visible)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function autoRegister(auto, host, ps5) {
        if(auto)
            Chiaki.autoRegister()
        else
            showRegistDialog(host, ps5);
    }

    function openDisplaySettings() {
        useSeparateStreamSettingsWindows = preferSeparateStreamSettingsWindows;
        const loader = useSeparateStreamSettingsWindows ? separateDisplaySettingsLoader : displaySettingsLoader;
        if(loader.status == Loader.Ready)
        {
            if(placeboSettingsRect.opacity || displaySettingsRect.opacity || colorMappingSettingsRect.opacity)
                closeDialog();
            displaySettingsRect.opacity = 0.8;
            grabInput(loader);
            if (!loader.item.restoreFocusItem) {
                let item = loader.item.mainItem.nextItemInFocusChain();
                if (item)
                    item.forceActiveFocus(Qt.TabFocusReason);
            } else {
                loader.item.restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
                loader.item.restoreFocusItem = null;
            }
        }
    }
    function openPlaceboSettings() {
        if (!displaySettingsRect.opacity && !placeboSettingsRect.opacity && !colorMappingSettingsRect.opacity)
            useSeparateStreamSettingsWindows = preferSeparateStreamSettingsWindows;
        const loader = useSeparateStreamSettingsWindows ? separatePlaceboSettingsLoader : placeboSettingsLoader;
        if(loader.status == Loader.Ready)
        {
            if(placeboSettingsRect.opacity || displaySettingsRect.opacity || colorMappingSettingsRect.opacity)
                closeDialog();
            placeboSettingsRect.opacity = 0.8;
            grabInput(loader);
            if (!loader.item.restoreFocusItem) {
                let item = loader.item.mainItem.nextItemInFocusChain();
                if (item)
                    item.forceActiveFocus(Qt.TabFocusReason);
            } else {
                loader.item.restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
                loader.item.restoreFocusItem = null;
            }
        }
    }

    function closeDialog() {
       if(displaySettingsRect.opacity) {
        displaySettingsRect.opacity = 0.0;
        const loader = useSeparateStreamSettingsWindows ? separateDisplaySettingsLoader : displaySettingsLoader;
        loader.item.restoreFocusItem = Window.window.activeFocusItem;
        releaseInput();
        useSeparateStreamSettingsWindows = false;
       }
       else if(placeboSettingsRect.opacity) {
        placeboSettingsRect.opacity = 0.0;
        const loader = useSeparateStreamSettingsWindows ? separatePlaceboSettingsLoader : placeboSettingsLoader;
        loader.item.restoreFocusItem = Window.window.activeFocusItem;
        releaseInput();
        useSeparateStreamSettingsWindows = false;
       }
       else if(colorMappingSettingsRect.opacity) {
        releaseInput();
        colorMappingSettingsRect.opacity = 0.0;
        const loader = useSeparateStreamSettingsWindows ? separateColorMappingSettingsLoader : colorMappingSettingsLoader;
        loader.item.restoreFocusItem = Window.window.activeFocusItem;
        root.openPlaceboSettings();
       }
       else
        stack.pop();
    }

    function showMainView() {
        if(displaySettingsRect.opacity) {
            displaySettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separateDisplaySettingsLoader : displaySettingsLoader;
            loader.item.restoreFocusItem = Window.window.activeFocusItem;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        }
        else if(placeboSettingsRect.opacity) {
            placeboSettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separatePlaceboSettingsLoader : placeboSettingsLoader;
            loader.item.restoreFocusItem = Window.window.activeFocusItem;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        }
        else if(colorMappingSettingsRect.opacity) {
            colorMappingSettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separateColorMappingSettingsLoader : colorMappingSettingsLoader;
            loader.item.restoreFocusItem = Window.window.activeFocusItem;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        }
        if (stack.depth > 1)
            stack.pop(stack.get(0));
        else
            stack.replace(stack.get(0), mainViewComponent);
    }

    function showStreamView() {
        // A notice from before would stay on the game picture, where nothing can close it
        infoDialog.close();
        weeklyLookNotice.close();
        stack.replace(stack.get(0), streamViewComponent);
    }

    function showPsnView() {
        stack.replace(stack.get(0), psnViewComponent, {}, StackView.Immediate)
    }

    function showManualHostDialog() {
        stack.push(manualHostDialogComponent);
    }

    /** Host: a session friends join, set up before it starts. */
    function showHostDialog() {
        stack.push(hostDialogComponent);
    }

    /** Join: with an invite (page 0) or from the public rooms (page 1). */
    function showJoinDialog(page = 0) {
        stack.push(joinDialogComponent, { page: page });
        if (page === 1)
            Chiaki.settings.coplayRefreshRooms();
    }

    function showConfirmDialog(title, text, callback, rejectCallback = null) {
        confirmDialog.title = title;
        confirmDialog.text = text;
        confirmDialog.callback = callback;
        confirmDialog.rejectCallback = rejectCallback;
        confirmDialog.restoreFocusItem = Window.window.activeFocusItem;
        confirmDialog.open();
    }

    function showInfoDialog(title, text) {
        infoDialog.title = title;
        infoDialog.text = text;
        infoDialog.restoreFocusItem = Window.window.activeFocusItem;
        infoDialog.open();
    }

    function showRendererFallbackDialog(reason) {
        showInfoDialog(qsTr("Renderer Fallback"),
                       qsTr("Vulkan renderer is unavailable and PSRemotePlayTogether switched to OpenGL.\n\nReason: %1").arg(reason));
    }

    function showRemindDialog(title, text, remotePlay, callback) {
        remindDialog.title = title;
        remindDialog.text = text;
        remindDialog.remotePlay = remotePlay;
        remindDialog.callback = callback;
        remindDialog.restoreFocusItem = Window.window.activeFocusItem;
        remindDialog.open();
    }


    function showRegistDialog(host, ps5) {
        stack.push(registDialogComponent, {host: host, ps5: ps5});
    }

    /** The settings window, on a page ("general", "profile", "network", … as SettingsView.qml lists them),
     *  scrolled to a setting by its title if one is given. */
    function showSettingsDialog(page = "", row = "") {
        stack.push(settingsViewComponent, { page: page || "general", showRow: row });
    }

    function showPlaceboSettingsDialog() {
        stack.push(placeboSettingsDialogComponent);
    }

    function showPlaceboColorMappingDialog() {
        if(placeboSettingsRect.opacity)
        {
            root.closeDialog();
            useSeparateStreamSettingsWindows = preferSeparateStreamSettingsWindows;
            const loader = useSeparateStreamSettingsWindows ? separateColorMappingSettingsLoader : colorMappingSettingsLoader;
            if(loader.status == Loader.Ready)
            {
                grabInput(loader);
                colorMappingSettingsRect.opacity = 0.8;
                if (!loader.item.restoreFocusItem) {
                    let item = loader.item.mainItem.nextItemInFocusChain();
                    if (item)
                        item.forceActiveFocus(Qt.TabFocusReason);
                } else {
                    loader.item.restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
                    loader.item.restoreFocusItem = null;
                }
            }
        }
        else
            stack.push(placeboColorMappingDialogComponent);
    }

    /** The login PIN of a console: by its place on the start page, or by its ID (`consoleMac`) from the settings. */
    function showConsolePinDialog(consoleIndex, consoleMac) {
        stack.push(consolePinDialogComponent, {consoleIndex: consoleIndex, consoleMac: consoleMac || ""});
    }

    /** What kind of computer a game computer is, in words (its drawing shows it too). */
    function gameComputerKindName(kind) {
        switch (kind) {
        case "steamdeck": return qsTr("Steam Deck");
        case "steammachine": return qsTr("Steam Machine");
        case "minipc": return qsTr("Mini PC");
        case "laptop": return qsTr("Laptop");
        case "macmini": return qsTr("Mac");
        case "macbook": return qsTr("MacBook");
        case "tower": return qsTr("PC");
        default: return qsTr("Computer");
        }
    }

    /** A game computer (docs/game-computer.md): typing the PIN it shows, once. */
    function showGameComputerPairDialog(id, name, onScreen, seconds) {
        if (stack.currentItem && stack.currentItem.gcId === id && stack.currentItem.onScreen !== undefined)
            return;
        stack.push(gameComputerPairDialogComponent, {gcId: id, gcName: name, onScreen: onScreen, seconds: seconds});
    }

    /** What a game computer shares: its whole screen, or one of its windows or screens. */
    function showGameComputerShareDialog(id, name, current) {
        stack.push(gameComputerShareDialogComponent, {gcId: id, gcName: name, current: current || {}});
    }

    /** The command that installs psrpt-host on its own on Linux and SteamOS (scripts/install-psrpt-host.sh.in). */
    readonly property string gameComputerInstallCommand: "curl -fsSL https://github.com/Crypto90/PSRemotePlayTogether/releases/latest/download/install-psrpt-host.sh | bash"

    /**
     * How a game computer older than this app is updated where it does not do it itself: by
     * its system. `updates`: it updates itself, but this app is not paired with it.
     */
    function showGameComputerUpdateHelp(name, system, version, updates) {
        const older = qsTr("%1 has psrpt-host %2, this app is %3.").arg(name).arg(version || "?").arg(Qt.application.version);
        let text = older + "\n\n";
        let command = "";
        if (updates) {
            text += qsTr("It updates itself: pair this app with it, and Update here asks it to, once nobody plays on it. Or, on %1 itself, run its update command.").arg(name);
            command = "~/.local/share/psrpt-host/psrpt-host.AppImage update";
        } else if (system === "windows") {
            text += qsTr("Update the app on %1: psrpt-host comes with it, and the app's update stops it and starts the new one.").arg(name);
        } else if (system === "macos") {
            text += qsTr("Update the app on %1: psrpt-host comes with it, and moves to the new version once nobody plays on it, at the latest with the next login there.").arg(name);
        } else {
            text += qsTr("On %1, open a terminal (on a Steam Deck: Konsole, in Desktop Mode) and run this once. It installs psrpt-host on its own, which updates itself from then on; the pairing stays. (Or update the app there, if psrpt-host came with it.)").arg(name);
            command = gameComputerInstallCommand;
        }
        gameComputerUpdateDialog.title = qsTr("Update %1").arg(name);
        gameComputerUpdateDialog.text = text;
        gameComputerUpdateDialog.command = command;
        gameComputerUpdateDialog.restoreFocusItem = Window.window.activeFocusItem;
        gameComputerUpdateDialog.open();
    }

    /**
     * How another computer becomes a game computer (docs/game-computer.md): from the start page's
     * search card and the card of a computer where the app is open but is no game computer.
     * `name`: that computer's name, or "" for any.
     */
    function showGameComputerHowTo(name) {
        const there = name ? name : qsTr("your Steam Deck or PC");
        let text = qsTr("Play its games from here, like a console's, also with friends: make %1 a game computer.").arg(there) + "\n\n"
            + qsTr("1. Open PSRemotePlayTogether on %1 (on a Steam Deck: in Desktop Mode).").arg(there) + "\n"
            + qsTr("2. Settings › Game computer: switch on Use this computer as a game computer.") + "\n"
            + qsTr("3. It shows up here by itself. Choose Pair, and type the PIN it shows.") + "\n\n"
            + qsTr("No app there? On SteamOS and Linux this one command in a terminal (on a Steam Deck: Konsole) does it, without the app. On Windows and a Mac, install the app there: the game computer comes with it.");
        gameComputerUpdateDialog.title = name ? qsTr("Make %1 a game computer").arg(name) : qsTr("Play on your Steam Deck or PC");
        gameComputerUpdateDialog.text = text;
        gameComputerUpdateDialog.command = gameComputerInstallCommand;
        gameComputerUpdateDialog.restoreFocusItem = Window.window.activeFocusItem;
        gameComputerUpdateDialog.open();
    }

    function showSteamShortcutDialog(fromReminder) {
        stack.push(steamShortcutDialogComponent, {fromReminder: fromReminder});
    }

    function showPSNTokenDialog(psnurl, expired) {
        stack.push(psnTokenDialogComponent, {psnurl: psnurl, expired: expired});
    }

    function showControllerMappingDialog() {
        stack.push(controllerMappingDialogComponent)
    }

    /** Friends: the panel with the lists, or at a friend's chat (their fingerprint). */
    function showFriends(fp = "") {
        friendsPanel.show(fp);
    }

    /** A friend link (from the Join field): the friends, with the link looked up to add them. */
    function showFriendLink(link) {
        friendsPanel.showLink(link);
    }

    /** A friend's session from their status or a join card: joined like an invite. */
    function joinFriendRoom(room) {
        if (!room || !room.invite)
            return;
        if (Chiaki.session) {
            showInfoDialog(qsTr("You are in a session"), qsTr("Leave this session first, then join %1.").arg(room.title || qsTr("your friend's")));
            return;
        }
        stack.push(joinDialogComponent, { page: 0, startInvite: room.invite, startTitle: room.title || "" });
    }

    /** The intro film: what the app is for and how it works. "How it works" on the start page shows it again. */
    function showIntro() {
        stack.push(introViewComponent);
    }

    Component.onCompleted: {
        if (Chiaki.session)
            stack.replace(stack.get(0), streamViewComponent, {}, StackView.Immediate);
        else if (Chiaki.autoConnect)
            stack.replace(stack.get(0), autoConnectViewComponent, {}, StackView.Immediate);
        else if (Chiaki.settings.introState === "pending" && !Chiaki.window.directStream)
            // A new installation: the film first, once
            stack.push(introViewComponent, {}, StackView.Immediate);
    }

    NovaBackground {
        anchors.fill: parent
        visible: !Chiaki.window.hasVideo && !Chiaki.window.keepVideo
    }

    StackView {
        id: stack
        anchors.fill: parent
        hoverEnabled: false
        initialItem: mainViewComponent
        font.pixelSize: 20

        replaceEnter: Transition {
            PropertyAnimation {
                property: "opacity"
                from: 0.01
                to: 1.0
                duration: 200
            }
        }

        replaceExit: Transition {
            PropertyAnimation {
                property: "opacity"
                from: 1.0
                to: 0.0
                duration: 200
            }
        }
    }

    Rectangle {
        id: placeboSettingsRect
        opacity: 0.0
        visible: opacity && !useSeparateStreamSettingsWindows
        height: 650
        width: 1200
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        color: Material.background
        Loader {
            anchors.fill: parent
            id: placeboSettingsLoader
            sourceComponent: placeboSettingsDialogComponent
        }
    }
    Rectangle {
        id: displaySettingsRect
        opacity: 0.0
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        height: 500
        width: 1200
        visible: opacity && !useSeparateStreamSettingsWindows
        color: Material.background
        Loader {
            anchors.fill: parent
            id: displaySettingsLoader
            sourceComponent: displaySettingsDialogComponent
        }
    }
    Rectangle {
        id: colorMappingSettingsRect
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        opacity: 0.0
        height: 600
        width: 1200
        visible: opacity && !useSeparateStreamSettingsWindows
        color: Material.background
        Loader {
            anchors.fill: parent
            id: colorMappingSettingsLoader
            sourceComponent: placeboColorMappingDialogComponent
        }
    }

    Window {
        id: separateDisplaySettingsWindow
        visible: useSeparateStreamSettingsWindows && displaySettingsRect.opacity > 0.0
        transientParent: Chiaki.window
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: Material.background
        modality: Qt.NonModal
        x: Math.round(root.mapToGlobal(0, 0).x)
        y: Math.round(root.mapToGlobal(0, 0).y)
        width: Math.round(root.width)
        height: separateDisplaySettingsLoader.item ? Math.min(Math.round(root.height), Math.round(separateDisplaySettingsLoader.item.gridHeight + 140)) : 500
        onVisibleChanged: if (visible) requestActivate()

        Shortcut {
            sequence: "Ctrl+O"
            autoRepeat: false
            onActivated: root.closeDialog()
        }

        Shortcut {
            sequence: StandardKey.Cancel
            onActivated: root.closeDialog()
        }

        Loader {
            anchors.fill: parent
            id: separateDisplaySettingsLoader
            sourceComponent: displaySettingsDialogComponent
        }
    }

    Window {
        id: separatePlaceboSettingsWindow
        visible: useSeparateStreamSettingsWindows && placeboSettingsRect.opacity > 0.0
        transientParent: Chiaki.window
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: Material.background
        modality: Qt.NonModal
        x: Math.round(root.mapToGlobal(0, 0).x)
        y: Math.round(root.mapToGlobal(0, 0).y)
        width: Math.round(root.width)
        height: Math.min(Math.round(root.height), 650)
        onVisibleChanged: if (visible) requestActivate()

        Shortcut {
            sequence: "Ctrl+O"
            autoRepeat: false
            onActivated: root.closeDialog()
        }

        Shortcut {
            sequence: StandardKey.Cancel
            onActivated: root.closeDialog()
        }

        Loader {
            anchors.fill: parent
            id: separatePlaceboSettingsLoader
            sourceComponent: placeboSettingsDialogComponent
        }
    }

    Window {
        id: separateColorMappingSettingsWindow
        visible: useSeparateStreamSettingsWindows && colorMappingSettingsRect.opacity > 0.0
        transientParent: Chiaki.window
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: Material.background
        modality: Qt.NonModal
        x: Math.round(root.mapToGlobal(0, 0).x)
        y: Math.round(root.mapToGlobal(0, 0).y)
        width: Math.round(root.width)
        height: Math.min(Math.round(root.height), 600)
        onVisibleChanged: if (visible) requestActivate()

        Shortcut {
            sequence: "Ctrl+O"
            autoRepeat: false
            onActivated: root.closeDialog()
        }

        Shortcut {
            sequence: StandardKey.Cancel
            onActivated: root.closeDialog()
        }

        Loader {
            anchors.fill: parent
            id: separateColorMappingSettingsLoader
            sourceComponent: placeboColorMappingDialogComponent
        }
    }
    Rectangle {
        anchors {
            bottom: parent.bottom
            horizontalCenter: parent.horizontalCenter
            bottomMargin: 30
        }
        color: Material.accent
        width: errorLayout.width + 40
        height: errorLayout.height + 20
        radius: 8
        opacity: errorHideTimer.running ? 0.8 : 0.0

        Behavior on opacity { NumberAnimation { duration: 500 } }

        ColumnLayout {
            id: errorLayout
            anchors.centerIn: parent

            Label {
                id: errorTitleLabel
                Layout.alignment: Qt.AlignCenter
                font.bold: true
                font.pixelSize: 24
            }

            Label {
                id: errorTextLabel
                Layout.alignment: Qt.AlignCenter
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: 20
            }
        }

        Timer {
            id: errorHideTimer
            interval: 2000
        }
    }

    // A note over the window (showInfoDialog): OK, Return or Escape closes it
    PopupCard {
        id: infoDialog
        property alias text: infoDialogLabel.text
        property Item restoreFocusItem
        onOpened: infoDialogLabel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: {
            if (restoreFocusItem)
                restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
            infoDialogLabel.focus = false;
        }

        ColumnLayout {
            spacing: 20

            Text {
                id: infoDialogLabel
                textFormat: Text.PlainText
                Layout.preferredWidth: Math.min(implicitWidth, 480)
                wrapMode: Text.WordWrap
                lineHeight: 1.2
                color: Theme.textSoft
                font.pixelSize: 14
                Keys.onEscapePressed: infoDialog.close()
                Keys.onReturnPressed: infoDialog.close()
            }

            GlyphButton {
                Layout.alignment: Qt.AlignRight
                text: qsTr("OK")
                primary: true
                glyph: root.controllerButton("cross")
                onClicked: infoDialog.close()
            }
        }
    }

    // A guest's session is over because the host ended it or removed them (Chiaki.coplaySessionOver):
    // said on a card that stays, with Join again, as on the page for web browsers. Shown once the
    // stream has gone. Return or Cross joins again, Escape or Circle is OK.
    PopupCard {
        id: sessionOverDialog
        property alias text: sessionOverLabel.text
        /** What the session was joined with: an invite, a page's link or a room link. */
        property string invite: ""
        /** Said while the stream was still on the screen: opens once it has gone. */
        property bool pending: false

        function showNow() {
            pending = false;
            open();
        }

        onOpened: sessionOverLabel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: sessionOverLabel.focus = false

        ColumnLayout {
            spacing: 20

            Text {
                id: sessionOverLabel
                textFormat: Text.PlainText
                Layout.preferredWidth: Math.min(implicitWidth, 460)
                wrapMode: Text.WordWrap
                lineHeight: 1.2
                color: Theme.textSoft
                font.pixelSize: 14
                Keys.onEscapePressed: sessionOverDialog.close()
                Keys.onReturnPressed: sessionOverJoin.clicked()
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 10

                GlyphButton {
                    text: qsTr("OK")
                    glyph: root.controllerButton("moon")
                    onClicked: sessionOverDialog.close()
                }

                GlyphButton {
                    id: sessionOverJoin
                    text: qsTr("Join again")
                    primary: true
                    glyph: root.controllerButton("cross")
                    onClicked: {
                        const invite = sessionOverDialog.invite;
                        sessionOverDialog.close();
                        if (Chiaki.session)
                            return;
                        stack.push(joinDialogComponent, invite ? { page: 0, startInvite: invite, startTitle: "" } : { page: 0 });
                    }
                }
            }
        }
    }

    Connections {
        target: Chiaki

        function onCoplaySessionOver(title, text, invite) {
            sessionOverDialog.title = title;
            sessionOverDialog.text = text;
            sessionOverDialog.invite = invite;
            if (Chiaki.session)
                sessionOverDialog.pending = true;
            else
                sessionOverDialog.showNow();
        }

        function onSessionChanged() {
            if (!Chiaki.session && sessionOverDialog.pending)
                Qt.callLater(sessionOverDialog.showNow);
        }
    }

    FriendsPanel {
        id: friendsPanel
    }

    ConfirmDialog {
        id: confirmDialog
    }

    GameComputerUpdateDialog {
        id: gameComputerUpdateDialog
    }

    RemindDialog {
        id: remindDialog
    }

    // This week's look, once per look (Chiaki.scenes.weeklyNotice): on the start page only, never
    // during a session or over another question; until then it waits
    WeeklyLookNotice {
        id: weeklyLookNotice
        onSeeIt: {
            close();
            root.showSettingsDialog("scenes", qsTr("Looks"));
        }
    }

    function showWeeklyLookNotice() {
        const look = Chiaki.scenes ? Chiaki.scenes.weeklyNotice : null;
        if (!look || !look.id || Chiaki.session || weeklyLookNotice.visible || stack.depth > 1
            || !stack.currentItem || stack.currentItem.objectName !== "mainView" || confirmDialog.visible || infoDialog.visible
            || sessionOverDialog.visible || remindDialog.visible || friendsPanel.visible)
            return;
        weeklyLookNotice.look = look;
        weeklyLookNotice.open();
        Chiaki.scenes.weeklyNoticeShown(look.id);
    }

    Timer {
        interval: 2000
        repeat: true
        running: !!(Chiaki.scenes && Chiaki.scenes.weeklyNotice && Chiaki.scenes.weeklyNotice.id)
        onTriggered: root.showWeeklyLookNotice()
    }

    // The tray (tray.h) has opened the window: for a click on a notification (that chat, or the
    // friend who asked or hosts), or for a friend's room chosen under "Hosting now"
    Connections {
        target: Chiaki.tray

        function onOpenChatRequested(chat) {
            root.showFriends(chat);
        }

        function onJoinRequested(room) {
            root.joinFriendRoom(room);
        }
    }

    // A newer release than this build (Chiaki.checkForUpdate() runs a moment after the start).
    // Asked on the start page only: a game in progress is not interrupted for it.
    Connections {
        target: Chiaki

        function onUpdateFound(version) {
            if (Chiaki.session)
                return;
            // Where the app can put the new version in place itself, the page that does it and
            // says what is new; otherwise the download page, as before
            if (Chiaki.updater.possible) {
                root.showConfirmDialog(qsTr("Update available"),
                    qsTr("Version %1 of PSRemotePlayTogether is available; you have %2.\n\nEverybody in a session needs the same version, so tell your friends too.\n\nSee what is new and update?")
                        .arg(version).arg(Qt.application.version),
                    () => root.showSettingsDialog("updates"),
                    () => Chiaki.skipUpdate());
                return;
            }
            root.showConfirmDialog(qsTr("Update available"),
                qsTr("Version %1 of PSRemotePlayTogether is available; you have %2.\n\nEverybody in a session needs the same version, so tell your friends too.\n\nOpen the download page?")
                    .arg(version).arg(Qt.application.version),
                () => Chiaki.openUpdatePage(),
                () => Chiaki.skipUpdate());
        }
    }

    Connections {
        target: Chiaki

        function onSessionChanged() {
            // A session that takes the place of a lost one finds its stream view on screen
            if (Chiaki.session && !Chiaki.reconnecting)
                root.showStreamView();
        }

        function onShowPsnView() {
            root.showPsnView();
        }

        function onPsnCredsExpired() {
            Chiaki.settings.psnRefreshToken = ""
            Chiaki.settings.psnAuthToken = ""
            Chiaki.settings.psnAuthTokenExpiry = ""
            Chiaki.settings.psnAccountId = ""
            root.showPSNTokenDialog(true);
        }

        function onError(title, text) {
            errorTitleLabel.text = title;
            errorTextLabel.text = text;
            errorHideTimer.start();
        }

        function onRegistDialogRequested(host, ps5, duid) {
            if(!duid)
                showRegistDialog(host, ps5);
            else
            {
                if(ps5)
                    root.showConfirmDialog(qsTr("Registration Type"), qsTr("Would you like to use automatic registration?"), () => root.autoRegister(true, host, ps5), () => root.autoRegister(false, host, ps5))
                else
                    root.showConfirmDialog(qsTr("Registration Type"), qsTr("Would you like to use automatic registration (must be main PS4 console registered to your PSN)?"), () => root.autoRegister(true, host, ps5), () => root.autoRegister(false, host, ps5))
            }
        }

        function onGameComputerPinShown(id, name, onScreen, seconds) {
            root.showGameComputerPairDialog(id, name, onScreen, seconds);
        }

        function onGameComputerPairFailed(id, text) {
            // Without the PIN page open (it says so itself): the start page's notice
            if (!(stack.currentItem && stack.currentItem.gcId === id))
                root.showInfoDialog(qsTr("Pairing"), text);
        }

        // A game computer's answer to Update on its card
        function onGameComputerUpdateAnswer(id, name, answer, text) {
            const entry = Chiaki.hosts.find(h => h.gameComputer && h.gcId === id) || {};
            if (answer === 1)
                root.showInfoDialog(qsTr("Updating %1").arg(name),
                    qsTr("%1 looks for the newest version now and puts it in place once nobody plays on it. Then it starts anew, which takes a moment: its card shows the new version.").arg(name));
            else if (answer === 2)
                root.showGameComputerUpdateHelp(name, entry.system || "", entry.version || "", false);
            else if (answer === -1)
                root.showInfoDialog(qsTr("Update %1").arg(name), qsTr("%1 does not know this app any more: pair again, then Update.").arg(name));
            else if (answer === 0)
                root.showInfoDialog(qsTr("Update %1").arg(name), qsTr("%1 does not answer. Is psrpt-host running there?").arg(name));
            else
                root.showInfoDialog(qsTr("Update %1").arg(name), text || qsTr("%1 cannot update itself right now.").arg(name));
        }

        function onWakeupStartInitiated() {
            stack.replace(stack.get(0), autoConnectViewComponent, {}, StackView.Immediate);
        }
    }

    Component {
        id: mainViewComponent
        MainView {
            // For the notices that wait for the start page (showWeeklyLookNotice)
            objectName: "mainView"
        }
    }

    Component {
        id: streamViewComponent
        StreamView { }
    }

    Component {
        id: autoConnectViewComponent
        AutoConnectView { }
    }

    Component {
        id: psnViewComponent
        PsnView {}
    }

    Component {
        id: introViewComponent
        IntroView { }
    }

    Component {
        id: manualHostDialogComponent
        ManualHostDialog { }
    }

    Component {
        id: hostDialogComponent
        HostDialog { }
    }

    Component {
        id: joinDialogComponent
        JoinDialog { }
    }

    Component {
        id: settingsViewComponent
        SettingsView { }
    }

    Component {
        id: displaySettingsDialogComponent
        DisplaySettingsDialog { }
    }

    Component {
        id: placeboSettingsDialogComponent
        PlaceboSettingsDialog { }
    }

    Component {
        id: placeboColorMappingDialogComponent
        PlaceboColorMappingDialog { }
    }

    Component {
        id: gameComputerPairDialogComponent
        GameComputerPairDialog { }
    }

    Component {
        id: gameComputerShareDialogComponent
        GameComputerShareDialog { }
    }

    Component {
        id: consolePinDialogComponent
        ConsolePinDialog { }
    }

    Component {
        id: steamShortcutDialogComponent
        SteamShortcutDialog { }
    }

    Component {
        id: psnTokenDialogComponent
        PSNTokenDialog { }
    }

    Component {
        id: registDialogComponent
        RegistDialog { }
    }

    Component {
        id: controllerMappingDialogComponent
        ControllerMappingDialog { }
    }
}
