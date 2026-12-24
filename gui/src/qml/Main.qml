import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material

import org.streetpea.chiaking

import "controls"

Item {
    id: root
    property list<Item> restoreFocusItems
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

    /**
     * Something of this window lies over the running game: a page on top of the stream view (the Host page to share
     * something else), or one of the window's own questions and panels (a click in the tray). What the stream view
     * opens itself holds the input itself.
     */
    readonly property bool overGame: !!Chiaki.session && (stack.depth > 1 || asking)
    /** One of the window's own questions and panels is open. */
    readonly property bool asking: infoDialog.visible || confirmDialog.visible || sessionOverDialog.visible || friendsPanel.visible
        || ownShop.visible || gameComputerUpdateDialog.visible || weeklyLookNotice.visible || supportNotice.visible
        || gameNight.visible || bringEarned.visible || (!!clipDialog && clipDialog.visible)
    onOverGameChanged: holdInput(overGame)
    /** Mouse, touch, keys and controller are its own meanwhile and the game gets nothing: held once, however much is open. */
    property bool holdingInput: false

    function holdInput(on) {
        if (on === holdingInput)
            return;
        holdingInput = on;
        if (on)
            Chiaki.window.grabInput();
        else
            Chiaki.window.releaseInput();
    }

    /** Display, Renderer or Colour mapping from the stream menu is open: a card that holds the input itself (grabInput). */
    readonly property bool cardOpen: displaySettingsRect.opacity > 0 || placeboSettingsRect.opacity > 0 || colorMappingSettingsRect.opacity > 0

    Connections {
        target: Chiaki.window

        // What lies over the next game is held anew. Not from onSessionChanged: the window lets go only after that
        function onInputHoldsDropped() {
            if (root.cardOpen)
                Chiaki.window.grabInput();
            root.holdingInput = false;
            root.holdInput(root.overGame);
        }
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
            displaySettingsRect.opacity = 1.0;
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
            placeboSettingsRect.opacity = 1.0;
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
        // From a page over the game or over the connecting screen, not back to that: its session is gone
        if (stack.depth > 1 && !!stack.get(0) && stack.get(0).objectName === "mainView")
            stack.pop(stack.get(0));
        else
            stack.replace(stack.get(0), mainViewComponent);
    }

    function showStreamView() {
        // A notice from before is not for the game picture
        infoDialog.close();
        weeklyLookNotice.close();
        // After waking the console its connecting screen goes on with the same three steps
        const woke = !!stack.get(0) && stack.get(0).objectName === "autoConnectView";
        stack.replace(stack.get(0), streamViewComponent, { afterWake: woke });
    }

    /** Where a console registered through PSN is wanted: the Host page's choice, when it began there; else null. */
    property var hostAfterPsn: null

    function showPsnView() {
        const host = stack.find((item) => item.hostPage === true);
        hostAfterPsn = host ? { picked: host.picked } : null;
        stack.replace(stack.get(0), psnViewComponent, {}, StackView.Immediate)
    }

    /** Registered through PSN: back to where that was asked for, the start page or the Host page. */
    function psnRegistered() {
        const host = hostAfterPsn;
        hostAfterPsn = null;
        showMainView();
        if (host)
            showHostDialog(host);
    }

    function showManualHostDialog() {
        stack.push(manualHostDialogComponent);
    }

    /**
     * Host: a session friends join, set up before it starts. { switching: true }: while hosting, over the
     * game, to share something else in the same room (QmlBackend::switchSource).
     */
    function showHostDialog(properties) {
        stack.push(hostDialogComponent, properties || {});
    }

    /** Join: with an invite (page 0) or from the public rooms (page 1). */
    function showJoinDialog(page = 0) {
        stack.push(joinDialogComponent, { page: page });
        if (page === 1)
            Chiaki.settings.coplayRefreshRooms();
    }

    /**
     * A question over the window (ConfirmDialog.qml): its answers named by what they do.
     * options: { kind, kicker, icon, yes, no, danger, size, xCancels, choice } (ConfirmDialog.ask).
     */
    function showConfirmDialog(title, text, callback, rejectCallback = null, options = null) {
        confirmDialog.restoreFocusItem = Window.window.activeFocusItem;
        confirmDialog.ask(title, text, callback, rejectCallback, options);
    }

    /**
     * A note over the window, with OK. options: { kind ("info", "warning", "done", "danger"), kicker,
     * icon, ok (the button's word), detail (a technical reason, shown on its own line), detailLabel (what
     * that line is instead of the reason) }.
     */
    function showInfoDialog(title, text, options = null) {
        const o = options || {};
        infoDialog.title = title;
        infoDialog.text = text;
        infoDialog.kind = o.kind || "info";
        infoDialog.kicker = o.kicker || "";
        infoDialog.iconName = o.icon || "";
        infoDialog.primaryText = o.ok || qsTr("OK");
        infoDialog.detail = o.detail || "";
        infoDialog.detailLabel = o.detailLabel || qsTr("Reason");
        infoDialog.size = o.size || "medium";
        infoDialog.restoreFocusItem = Window.window.activeFocusItem;
        infoDialog.open();
    }

    function showRendererFallbackDialog(reason) {
        showInfoDialog(qsTr("Drawing with OpenGL"),
                       qsTr("Vulkan isn't available on this computer, so ControlTogether switched to OpenGL. Everything works as before."),
                       { kicker: qsTr("Picture"), icon: "monitor", detail: reason });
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
                colorMappingSettingsRect.opacity = 1.0;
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

    /** The command that installs controltogether-host on its own on Linux and SteamOS (scripts/install-controltogether-host.sh.in). */
    readonly property string gameComputerInstallCommand: "curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash"

    /**
     * How a game computer older than this app is updated where it does not do it itself: by
     * its system. `updates`: it updates itself, but this app is not paired with it.
     */
    function showGameComputerUpdateHelp(name, system, version, updates, withApp) {
        const older = qsTr("%1 has controltogether-host %2, this app is %3.").arg(name).arg(version || "?").arg(Qt.application.version);
        let text = older + "\n\n";
        let command = "";
        if (withApp) {
            // It said so itself: it came with the app there, before 0.9.8 the app was updated by hand
            text += system === "linux"
                ? qsTr("Its game computer came with the app there. Open ControlTogether on %1 (on a Steam Deck or Steam Machine: in Desktop Mode) and update it under Settings › Updates & logs. From 0.9.8 on, Update here does that from afar.").arg(name)
                : qsTr("Its game computer came with the app there. Open ControlTogether on %1 and update it under Settings › Updates & logs. From 0.9.8 on, Update here does that from afar.").arg(name);
        } else if (updates) {
            text += qsTr("It updates itself: pair this app with it, and Update here asks it to, once nobody plays on it. Or, on %1 itself, run its update command.").arg(name);
            command = "~/.local/share/psrpt-host/psrpt-host.AppImage update";
        } else if (system === "windows") {
            text += qsTr("Update the app on %1: controltogether-host comes with it, and the app's update stops it and starts the new one.").arg(name);
        } else if (system === "macos") {
            text += qsTr("Update the app on %1: controltogether-host comes with it, and moves to the new version once nobody plays on it, at the latest with the next login there.").arg(name);
        } else {
            text += qsTr("On %1, open a terminal (on a Steam Deck: Konsole, in Desktop Mode) and run this once. It installs controltogether-host on its own, which updates itself from then on; the pairing stays. (Or update the app there, if controltogether-host came with it.)").arg(name);
            command = gameComputerInstallCommand;
        }
        gameComputerUpdateDialog.title = qsTr("Update %1").arg(name);
        gameComputerUpdateDialog.facts = [qsTr("It has %1").arg(version || "?"), qsTr("This app is %1").arg(Qt.application.version)];
        gameComputerUpdateDialog.text = text.substring(older.length + 2);
        gameComputerUpdateDialog.steps = [];
        gameComputerUpdateDialog.commandHeading = "";
        gameComputerUpdateDialog.note = "";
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
        gameComputerUpdateDialog.title = name ? qsTr("Make %1 a game computer").arg(name) : qsTr("Play on your Steam Deck or PC");
        gameComputerUpdateDialog.facts = [];
        gameComputerUpdateDialog.text = qsTr("Play its games from here, like a console's, also with friends: make %1 a game computer.").arg(there);
        gameComputerUpdateDialog.steps = [
            qsTr("Open ControlTogether on %1 (on a Steam Deck: in Desktop Mode).").arg(there),
            qsTr("Settings › Game computer: switch on Use this computer as a game computer."),
            qsTr("It shows up here by itself. Choose Pair, and type the PIN it shows.")
        ];
        gameComputerUpdateDialog.commandHeading = qsTr("No app there? SteamOS and Linux");
        gameComputerUpdateDialog.note = qsTr("In a terminal (on a Steam Deck: Konsole). On Windows and a Mac, install the app there: the game computer comes with it.");
        gameComputerUpdateDialog.command = gameComputerInstallCommand;
        gameComputerUpdateDialog.restoreFocusItem = Window.window.activeFocusItem;
        gameComputerUpdateDialog.open();
    }

    function showSteamShortcutDialog() {
        stack.push(steamShortcutDialogComponent);
    }

    function showPSNTokenDialog(psnurl, expired) {
        stack.push(psnTokenDialogComponent, {psnurl: psnurl, expired: expired});
    }

    function showControllerMappingDialog() {
        stack.push(controllerMappingDialogComponent)
    }

    /**
     * The shop for oneself: on one shelf ("sets", "looks", "plates", "emotes", "skins", "more"; "" all),
     * or at one thing's page (what: "look:<id>", "skin:<id>", ...), or at its memberships (what: "memberships").
     */
    function showShop(only = "", what = "") {
        ownShop.show({ mode: "me", only: only, what: what,
                       who: { name: Chiaki.settings.coplayName || "", picture: Chiaki.settings.coplayAvatarUrl || "", plate: Chiaki.skins ? Chiaki.skins.plate || "" : "" } });
    }

    /** Where a piece bought is worn: a look (and its whole set) in Stream scenes, skins and nameplates in Controller skins. */
    function wearPiece(what) {
        const kind = String(what || "").split(":")[0];
        if (kind === "look" || kind === "set" || kind === "lookskin")
            showSettingsDialog("scenes");
        else if (kind === "plate" || kind === "emotes" || kind === "entrance")
            showSettingsDialog("style");
        else if (kind === "skin" || kind === "match" || kind === "four" || kind === "year" || kind === "member")
            showSettingsDialog("skins");
    }

    /** Friends: the panel with the lists, or at a friend's chat (their fingerprint). */
    function showFriends(fp = "") {
        friendsPanel.show(fp);
    }

    /** A Ko-fi purchase (Settings › Supporter › Bought on Ko-fi) given to a friend: their gift sheet with it picked. */
    function giveFromPurchase(f, ref) {
        friendsPanel.show(f.fp);
        friendsPanel.giveGift(f, ref);
    }

    // Something new bought on Ko-fi with the linked address (docs/kofi-link.md): said once, at the foot
    property int kofiNewSaid: 0
    Connections {
        target: Chiaki.settings
        function onKofiChanged() {
            const n = Chiaki.settings.kofiNew;
            if (n > root.kofiNewSaid && !Chiaki.session)
                toast.show(qsTr("New from Ko-fi"), qsTr("%n purchase(s) waiting under Settings › Supporter › Bought on Ko-fi: use it here or give it to a friend.", "", n));
            root.kofiNewSaid = n;
        }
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
            showInfoDialog(qsTr("You are in a session"), qsTr("Leave this session first, then join %1.").arg(room.title || qsTr("your friend's")),
                           { kicker: qsTr("Play Together"), icon: "people" });
            return;
        }
        stack.push(joinDialogComponent, { page: 0, startInvite: room.invite, startTitle: room.title || "",
                                          startGame: room.game || "", startCover: room.cover || "" });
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

    // Display, Renderer and Colour mapping from the stream menu: a card in front of the game,
    // at the top so that the picture they change stays in sight under it
    PanelFrame {
        id: placeboSettingsRect
        opacity: 0.0
        visible: opacity && !useSeparateStreamSettingsWindows
        height: Math.min(650, root.height - 40)
        width: Math.min(1200, root.width - 48)
        anchors.top: parent.top
        anchors.topMargin: 20
        anchors.horizontalCenter: parent.horizontalCenter
        Loader {
            anchors.fill: parent
            id: placeboSettingsLoader
            sourceComponent: placeboSettingsDialogComponent
        }
    }
    PanelFrame {
        id: displaySettingsRect
        opacity: 0.0
        anchors.top: parent.top
        anchors.topMargin: 20
        anchors.horizontalCenter: parent.horizontalCenter
        height: Math.min(500, root.height - 40)
        width: Math.min(1200, root.width - 48)
        visible: opacity && !useSeparateStreamSettingsWindows
        Loader {
            anchors.fill: parent
            id: displaySettingsLoader
            sourceComponent: displaySettingsDialogComponent
        }
    }
    PanelFrame {
        id: colorMappingSettingsRect
        anchors.top: parent.top
        anchors.topMargin: 20
        anchors.horizontalCenter: parent.horizontalCenter
        opacity: 0.0
        height: Math.min(600, root.height - 40)
        width: Math.min(1200, root.width - 48)
        visible: opacity && !useSeparateStreamSettingsWindows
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
        color: Theme.ground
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
        color: Theme.ground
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
        color: Theme.ground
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
    // The viewers' chat without a session, opened from the settings; in a session it is StreamView.qml's
    Loader {
        active: Chiaki.streamChat.window && !Chiaki.session
        sourceComponent: Component {
            StreamChatWindow {}
        }
    }

    // What went wrong or what happened, at the foot of the window for a few seconds (Chiaki's error())
    Toast {
        id: toast
    }

    // A note over the window (showInfoDialog): OK, Return, Escape or the × closes it
    ModalDialog {
        id: infoDialog
        /** A technical reason on its own line under the sentence. */
        property string detail: ""
        property string detailLabel: ""
        kind: "info"
        primaryText: qsTr("OK")

        DetailLine {
            visible: infoDialog.detail.length > 0
            label: infoDialog.detailLabel
            detail: infoDialog.detail
        }
    }

    // A guest's session is over because the host ended it or removed them (Chiaki.coplaySessionOver):
    // said on a card that stays, with Join again, as on the page for web browsers. Shown once the
    // stream has gone. Return or Cross joins again, Escape or Circle is OK.
    ModalDialog {
        id: sessionOverDialog
        /** What the session was joined with: an invite, a page's link or a room link. */
        property string invite: ""
        /** Said while the stream was still on the screen: opens once it has gone. */
        property bool pending: false

        function showNow() {
            pending = false;
            open();
        }

        kind: "neutral"
        iconName: "door"
        kicker: qsTr("Play Together")
        primaryText: qsTr("Join again")
        secondaryText: qsTr("OK")
        // OK only closes, as Escape and the × do
        onPrimaryChosen: {
            const invite = sessionOverDialog.invite;
            Qt.callLater(() => {
                if (Chiaki.session)
                    return;
                stack.push(joinDialogComponent, invite ? { page: 0, startInvite: invite, startTitle: "" } : { page: 0 });
            });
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

    // The shop for oneself (Shop.qml; the friends panel has its own for gifts)
    ShopPopup {
        id: ownShop
        onWear: (what) => root.wearPiece(what)
    }

    ConfirmDialog {
        id: confirmDialog
    }

    GameComputerUpdateDialog {
        id: gameComputerUpdateDialog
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

    /** This week's look: the newest of the project's looks out within the last 7 days, or null. */
    readonly property var weeklyLook: (Chiaki.scenes ? Chiaki.scenes.storeLooks || [] : []).find((l) => l.isNew) || null

    /** This week's look's window, at any time (the start page's head): as on its Friday, then not again by itself. */
    function showWeeklyLook() {
        const look = root.weeklyLook;
        if (!look || weeklyLookNotice.visible)
            return;
        const next = Chiaki.scenes.nextLook || {};
        weeklyLookNotice.look = { id: look.id, name: look.name, previewUrl: look.previewUrl || "", accent: look.accent || "",
                                  hint: next.hint || "", weekday: next.weekday || "" };
        weeklyLookNotice.open();
        Chiaki.scenes.weeklyNoticeShown(look.id);
    }

    function showWeeklyLookNotice() {
        const look = Chiaki.scenes ? Chiaki.scenes.weeklyNotice : null;
        if (!look || !look.id || Chiaki.session || weeklyLookNotice.visible || supportNotice.visible || stack.depth > 1
            || !stack.currentItem || stack.currentItem.objectName !== "mainView" || confirmDialog.visible || infoDialog.visible
            || sessionOverDialog.visible || friendsPanel.visible)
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

    // The app made a new private invite by itself: strangers may have had the one before, from the viewer queue or by
    // the room link. Said once, on the start page, after that session or when the app opens next
    function sayNewInvite() {
        if (!Chiaki.settings.coplayNewInviteUnsaid || Chiaki.session || Chiaki.window.visibility === Window.Hidden
            || Chiaki.window.visibility === Window.Minimized || !stack.currentItem || stack.currentItem.objectName !== "mainView" || toast.shown
            || confirmDialog.visible || infoDialog.visible || sessionOverDialog.visible || supportNotice.visible || weeklyLookNotice.visible)
            return;
        toast.show(qsTr("You have a new private invite"),
                   qsTr("Strangers may have the one before, from the viewer queue or your room link, so it no longer works. Friends in your Friends list get in through your status. Send the new one to everybody else."));
        Chiaki.settings.coplayNewInviteSaid();
    }

    Timer {
        interval: 1500
        repeat: true
        running: !!Chiaki.settings.coplayNewInviteUnsaid && !Chiaki.session
        onTriggered: root.sayNewInvite()
    }

    // The card after a good session (SupportNotice.qml): half an hour or more with somebody, host or
    // guest, at most once in 30 days and never to a supporter (Chiaki.settings.supportNoticeDue), on
    // the start page once the session's own card and every question are gone. Who was there is
    // gathered while it runs: the session's list goes with it.
    property double supportSessionStart: 0
    property var supportPeople: []
    property var supportPending: null
    // Your game night (gamenight.h, GameNight.qml): the evening's pictures once it is over, oneself as the
    // session last showed us, the game and what it ran on
    property var nightPending: null
    property var nightSelf: null
    property string nightGame: ""
    property string nightConsole: ""

    SupportNotice {
        id: supportNotice
        onSupport: Qt.openUrlExternally("https://ko-fi.com/crypto90")
        onSkins: root.showSettingsDialog("skins")
        onGift: root.showFriends("")
        property bool nightChosen: false
        onOpened: nightChosen = false
        onNight: {
            nightChosen = true;
            root.showGameNight();
        }
        // Closed without the evening's pictures: the note offers them still
        onClosed: if (nightReady && !nightChosen) gameNightNote.show()
    }

    GameNight {
        id: gameNight
    }

    GameNightNote {
        id: gameNightNote
        onOpen: root.showGameNight()
    }

    // Clips (docs/clips.md): the note that one was kept, and the page to cut it and make its video, which is made
    // when it first opens (a start need not wait for it)
    property var clipDialog: null
    Component {
        id: clipDialogComponent
        ClipDialog {
            onOpened: {
                clipNote.hide();
                root.sessionClips = [];
            }
        }
    }

    ClipNote {
        id: clipNote
        above: gameNightNote
        onOpen: (id) => root.showClip(id)
    }

    // Somebody opened the companion with the code from the settings, and that page is closed again. Over the game the
    // question is the stream view's (StreamView.qml)
    CompanionAsk {
        z: 32
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        width: Math.min(620, parent.width - 32)
        height: implicitHeight
        visible: wanted && !!stack.currentItem && stack.currentItem.objectName !== "streamView" && stack.currentItem.page !== "companion"
    }

    /** One of the kept clips, the newest without an id. */
    function showClip(id) {
        const kept = Chiaki.clips.kept;
        if (kept.length === 0)
            return;
        if (!clipDialog)
            clipDialog = clipDialogComponent.createObject(root);
        clipDialog.show(id || kept[0].id);
    }

    /** The clips of this session that nobody has opened yet: said once more when it is over. */
    property var sessionClips: []

    Binding {
        target: Chiaki.clips
        property: "game"
        value: root.nightGame
    }

    Connections {
        target: Chiaki.clips
        // Over the game the note is the stream view's (StreamView.qml)
        function onSaved(clip) {
            root.sessionClips = [clip].concat(root.sessionClips);
        }
    }

    Connections {
        target: Chiaki
        function onSessionChanged() {
            if (Chiaki.session || Chiaki.reconnecting)
                return;
            const left = root.sessionClips.filter((c) => Chiaki.clips.kept.some((k) => k.id === c.id));
            root.sessionClips = [];
            if (left.length > 0)
                clipNote.show(left[0], left.length);
            else
                clipNote.hide();
        }
    }

    /** The evening's pictures to pick from: the note's Open, or the card's way to them. */
    function showGameNight() {
        if (!root.nightPending)
            return;
        gameNight.evening = root.nightPending;
        gameNight.open();
    }

    /** A player as the session lists them, with their controller as last seen (a free colour, or a skin by its store id). */
    function nightPerson(p, before) {
        const out = Object.assign({}, before || {}, { name: p.name || "", avatarUrl: p.avatarUrl || (before ? before.avatarUrl : "") });
        const shape = p.controller === 4 ? "ds4" : p.controller === 2 ? "xb" : "ds";
        if (p.look === "colour")
            Object.assign(out, { pad: { kind: "colour", colour: p.lookColour || "", shape: shape,
                own: shape === "xb" ? p.lookColourXb || "" : shape === "ds4" ? p.lookColourDs4 || "" : "" }, store: "" });
        else if (p.look === "skin" && p.skin)
            Object.assign(out, { pad: { kind: "skin", id: "", shape: shape }, store: p.skin });
        if (p.plate)
            out.plate = p.plate;
        return out;
    }

    function gatherSupportPeople() {
        const players = Chiaki.session ? Chiaki.session.coplayPlayers || [] : [];
        const list = root.supportPeople.slice();
        // For the game night: oneself, the game and what it runs on
        if (Chiaki.session) {
            const s = Chiaki.session;
            const joined = s.coplayJoinedRoom || {};
            const game = s.coplayHosting ? s.coplayRoomGame || "" : joined.game || "";
            if (game)
                root.nightGame = game;
            const source = s.coplayHosting ? (s.pcSource ? 1 : 0) : s.coplayHostSource;
            root.nightConsole = source === 1 ? "PC" : source === 2 ? "Xbox" : s.ps5 ? "PS5" : "PS4";
            for (const p of players) {
                if (p.you)
                    root.nightSelf = root.nightPerson(p, root.nightSelf);
            }
        }
        for (const p of players) {
            if (p.you || !p.name)
                continue;
            let at = list.findIndex((q) => q.name === p.name);
            if (at < 0)
                at = list.push({ name: p.name, avatarUrl: p.avatarUrl || "" }) - 1;
            else if (!list[at].avatarUrl && p.avatarUrl)
                list[at] = Object.assign({}, list[at], { avatarUrl: p.avatarUrl });
            // Their controller as last seen (SupportNotice draws it in front of their picture): a free
            // colour, or a skin by its file in the app's store, on the shape of the controller they hold
            const shape = p.controller === 4 ? "ds4" : p.controller === 2 ? "xb" : "ds";
            if (p.look === "colour")
                list[at] = Object.assign({}, list[at], { pad: { kind: "colour", colour: p.lookColour || "", shape: shape,
                    own: shape === "xb" ? p.lookColourXb || "" : shape === "ds4" ? p.lookColourDs4 || "" : "" }, store: "" });
            else if (p.look === "skin" && p.skin)
                list[at] = Object.assign({}, list[at], { pad: { kind: "skin", id: "", shape: shape }, store: p.skin });
            // Their nameplate round the picture and in the name on the evening's cards
            if (p.plate)
                list[at] = Object.assign({}, list[at], { plate: p.plate });
        }
        root.supportPeople = list;
    }

    Timer {
        interval: 15000
        repeat: true
        triggeredOnStart: true
        running: !!Chiaki.session
        onTriggered: root.gatherSupportPeople()
    }

    // Bring your friends (docs/friends.md): every half minute of a session, who else is in it,
    // counted with the friends who came through one's link and the one one came through
    Timer {
        interval: 30000
        repeat: true
        running: !!Chiaki.session && !!Chiaki.friends
        onTriggered: {
            const players = Chiaki.session ? Chiaki.session.coplayPlayers || [] : [];
            const names = players.filter((p) => !p.you && p.name).map((p) => p.name);
            if (names.length > 0)
                Chiaki.friends.played(names, 30000);
        }
    }

    // The Kindred set became one's: said once (Put it on: the code redeemed, Controller skins)
    BringEarnedDialog {
        id: bringEarned
        onPutOn: (code) => {
            if (Chiaki.settings && Chiaki.settings.redeemCode)
                Chiaki.settings.redeemCode(code, "shop");
            root.showSettingsDialog("skins");
        }
    }

    Connections {
        target: Chiaki.friends
        function onChanged() {
            const i = Chiaki.friends.invite || {};
            // Not into a running game: it opens by itself
            if (Chiaki.session || !i.rewarded || !i.code || Chiaki.settings.bringShown())
                return;
            Chiaki.settings.setBringShown();
            bringEarned.friends = (Chiaki.friends.bring || {}).brought || [];
            bringEarned.code = i.code;
            bringEarned.open();
        }
    }

    function supportSessionChanged() {
        if (Chiaki.session && root.supportSessionStart === 0) {
            root.supportSessionStart = Date.now();
            root.supportPeople = [];
            // A new evening: its moments from the start, the last one's pictures go
            Chiaki.gameNight.start();
            root.nightPending = null;
            root.nightSelf = null;
            root.nightGame = "";
            root.nightConsole = "";
            gameNightNote.hide();
            return;
        }
        if (Chiaki.session || Chiaki.reconnecting || root.supportSessionStart === 0)
            return;
        const minutes = Math.floor((Date.now() - root.supportSessionStart) / 60000);
        const people = root.supportPeople;
        root.supportSessionStart = 0;
        root.supportPeople = [];
        // A good evening (half an hour or more with somebody): its pictures; a short one, or alone, none
        if (minutes >= 30 && people.length > 0 && !Chiaki.window.directStream) {
            const n = Chiaki.gameNight.finish();
            if (n && n.minutes !== undefined) {
                const self = root.nightSelf || { name: Chiaki.settings.coplayName || qsTr("You"), avatarUrl: "" };
                root.nightPending = Object.assign({}, n, { people: [self].concat(people), game: root.nightGame,
                    consoleName: root.nightConsole, day: new Date() });
            }
        } else
            Chiaki.gameNight.discard();
        if (minutes >= 30 && people.length > 0 && !Chiaki.window.directStream && Chiaki.settings.supportNoticeDue())
            root.supportPending = { minutes: minutes, people: people };
    }

    function showSupportNotice() {
        if ((!root.supportPending && !root.nightNoteDue) || Chiaki.session || supportNotice.visible || weeklyLookNotice.visible || stack.depth > 1
            || !stack.currentItem || stack.currentItem.objectName !== "mainView" || confirmDialog.visible || infoDialog.visible
            || sessionOverDialog.visible || friendsPanel.visible || gameNight.visible)
            return;
        const pending = root.supportPending;
        root.supportPending = null;
        const night = root.nightNoteDue;
        root.nightNoteDue = false;
        if (!pending || !Chiaki.settings.supportNoticeDue()) {
            // The evening's pictures alone: the note at the foot of the window
            if (night && root.nightPending)
                gameNightNote.show();
            return;
        }
        supportNotice.minutes = pending.minutes;
        supportNotice.people = pending.people;
        supportNotice.nightReady = !!root.nightPending;
        supportNotice.open();
        Chiaki.settings.supportNoticeShown();
    }
    /** The note of the evening's pictures is still to show (once, after the session). */
    property bool nightNoteDue: false
    onNightPendingChanged: if (root.nightPending) root.nightNoteDue = true

    Timer {
        interval: 1500
        repeat: true
        running: !!root.supportPending || root.nightNoteDue
        onTriggered: root.showSupportNotice()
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

    // A newer release than this build (Chiaki.checkForUpdate() runs a moment after the start and
    // every few hours after). Asked on the start page only: a game in progress is not interrupted
    // for it; the stream shows a short note (StreamView) and the question waits for the session's end.
    property string updateAfterSession: ""

    function askUpdate(version) {
        // Where the app can put the new version in place itself, the page that does it and
        // says what is new; otherwise the download page, as before
        // "Skip this version" is what the other answer did all along; the × only closes (asked again next start)
        const updateText = qsTr("You have %1. Everybody in a session needs the same version, so tell your friends too.").arg(Qt.application.version);
        if (Chiaki.updater.possible) {
            root.showConfirmDialog(qsTr("ControlTogether %1 is out").arg(version), updateText,
                () => root.showSettingsDialog("updates"),
                () => Chiaki.skipUpdate(),
                { kind: "app", kicker: qsTr("Update"), yes: qsTr("See what's new"), no: qsTr("Skip this version"), xCancels: false });
            return;
        }
        root.showConfirmDialog(qsTr("ControlTogether %1 is out").arg(version), updateText,
            () => Chiaki.openUpdatePage(),
            () => Chiaki.skipUpdate(),
            { kind: "app", kicker: qsTr("Update"), yes: qsTr("Open the download page"), no: qsTr("Skip this version"), xCancels: false });
    }

    Connections {
        target: Chiaki

        function onUpdateFound(version) {
            if (Chiaki.session) {
                root.updateAfterSession = version;
                return;
            }
            root.askUpdate(version);
        }

        function onSessionChanged() {
            root.supportSessionChanged();
            if (!Chiaki.session && !Chiaki.reconnecting && root.updateAfterSession.length > 0) {
                const version = root.updateAfterSession;
                root.updateAfterSession = "";
                Qt.callLater(() => root.askUpdate(version));
            }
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
            toast.show(title, text);
        }

        // Sharing this computer or a game computer ended while it started, before a stream view
        // came to say why: on a card that stays until OK, with the technical reason below
        function onSessionStartFailed(title, text, detail) {
            root.showInfoDialog(title, text, { kind: "warning", detail: detail });
        }

        function onRegistDialogRequested(host, ps5, duid) {
            if(!duid)
                showRegistDialog(host, ps5);
            else
            {
                // The other answer registers by hand (with the console's number): the × only closes
                root.showConfirmDialog(qsTr("Register it by itself?"),
                    ps5 ? qsTr("With your PSN account the app registers the console by itself. Or register it by hand, with the number the console shows.")
                        : qsTr("With your PSN account the app registers the console by itself, if it is the main PS4 of that account. Or register it by hand, with the number the console shows."),
                    () => root.autoRegister(true, host, ps5), () => root.autoRegister(false, host, ps5),
                    { kicker: qsTr("Your consoles"), icon: "console", yes: qsTr("Register by itself"), no: qsTr("Register by hand"), xCancels: false });
            }
        }

        function onGameComputerPinShown(id, name, onScreen, seconds) {
            root.showGameComputerPairDialog(id, name, onScreen, seconds);
        }

        function onGameComputerPairFailed(id, text) {
            // Without the PIN page open (it says so itself): the start page's notice
            if (!(stack.currentItem && stack.currentItem.gcId === id))
                root.showInfoDialog(qsTr("Not paired"), text, { kind: "warning", kicker: qsTr("Game computer") });
        }

        // A game computer's answer to Update on its card
        function onGameComputerUpdateAnswer(id, name, answer, text) {
            const entry = Chiaki.hosts.find(h => h.gameComputer && h.gcId === id) || {};
            const gc = { kicker: qsTr("Game computer"), icon: "monitor" };
            if (answer === 1)
                root.showInfoDialog(qsTr("Updating %1").arg(name),
                    entry.system === "linux" || !entry.system
                        ? qsTr("%1 looks for the newest version now and puts it in place once nobody plays on it. Then it starts anew, which takes a moment: its card shows the new version.").arg(name)
                        : qsTr("%1 looks for the newest version of the app now and puts it in place once nobody plays on it, as the app's own Update does there. Then it starts anew, which takes a moment: its card shows the new version.").arg(name),
                    { kind: "done", kicker: gc.kicker });
            else if (answer === 2)
                root.showGameComputerUpdateHelp(name, entry.system || "", entry.version || "", false, true);
            else if (answer === -1)
                root.showInfoDialog(qsTr("Update %1").arg(name), qsTr("%1 does not know this app any more: pair again, then Update.").arg(name), { kind: "warning", kicker: gc.kicker });
            else if (answer === 0)
                root.showInfoDialog(qsTr("Update %1").arg(name), qsTr("%1 does not answer. Is controltogether-host running there?").arg(name), { kind: "warning", kicker: gc.kicker });
            else
                root.showInfoDialog(qsTr("Update %1").arg(name), text || qsTr("%1 cannot update itself right now.").arg(name), { kind: "warning", kicker: gc.kicker });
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
        AutoConnectView {
            // showStreamView() asks whether the stream follows a wake
            objectName: "autoConnectView"
        }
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
