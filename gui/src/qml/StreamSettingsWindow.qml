import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// One page of the settings while a game is running, opened from the stream menu: Voice & webcam
// (the panel's "Voice & webcam…"), Keyboard & mouse and Controllers (the dock's Controller list),
// as the page for web browsers opens them from its stream menu, Friends & chats (the friends
// beside the game, StreamFriendsWindow.qml) and Overlays & OBS (Overlays › Options…, with Arrange).
// A window of its own in front of the game picture, so that it shows with every renderer and
// takes the keyboard while it is open; the game gets it back when it closes.
// The pages are the settings window's own (settings/*.qml), told that they are in a session.
//
// While it is open it also holds the controller, as the stream menu does and as the page for web
// browsers does with its windows over the game: the game gets an idle pad, and the controller
// moves through the page (Up and Down along its controls, Cross presses, Circle closes).
Window {
    id: win

    /** The stream view: gives the place of the game picture on screen. */
    required property Item view
    /** The page shown, by the settings window's keys: "voice", "keyboard", "controllers", "friends", "skins", "style", "overlays", "live" or another of the stream's; "" when closed. */
    property string page: ""

    readonly property var pages: ({
        voice: { title: qsTr("Voice & webcam"), file: "settings/VoicePage.qml" },
        keyboard: { title: qsTr("Keyboard & mouse"), file: "settings/KeyboardPage.qml" },
        controllers: { title: qsTr("Controllers"), file: "settings/ControllersPage.qml" },
        companion: { title: qsTr("Companion"), file: "settings/CompanionPage.qml" },
        friends: { title: qsTr("Friends & chats"), file: "settings/FriendsPage.qml" },
        // A friend's gift: where it is worn
        skins: { title: qsTr("Controller skins"), file: "settings/SkinsPage.qml" },
        // The stream menu's React: one's emote pack, its sounds, emotes from the controller (and a gift to wear)
        style: { title: qsTr("Your style"), file: "settings/StylePage.qml" },
        // The stream menu's Overlays › Options…: what shows on the game picture and in OBS
        overlays: { title: qsTr("Overlays & OBS"), file: "settings/OverlaysPage.qml" },
        // The stream menu's Go live: where the stream goes and how it looks. With it all that viewers see
        // (`stream`), one beside the other: each can be changed while live
        live: { title: qsTr("Live streaming"), file: "settings/StreamingPage.qml", stream: true },
        scenes: { title: qsTr("Stream scenes"), file: "settings/ScenesPage.qml", stream: true },
        sources: { title: qsTr("Browser sources"), file: "settings/BrowserSourcesPage.qml", stream: true },
        chat: { title: qsTr("Chat"), file: "settings/ChatPage.qml", stream: true },
        alerts: { title: qsTr("Alerts"), file: "settings/AlertsPage.qml", stream: true },
        twitch: { title: qsTr("Twitch"), file: "settings/TwitchPage.qml", stream: true },
        twitch_elements: { title: qsTr("Twitch elements"), file: "settings/TwitchElementsPage.qml", stream: true },
        vieweractions: { title: qsTr("Viewer actions"), file: "settings/ViewerActionsPage.qml", stream: true }
    })
    readonly property var streamPages: Object.keys(pages).filter((k) => pages[k].stream)

    /** Overlays & OBS's Arrange: the window closes and the display's things can be dragged on the game. */
    signal arrangeRequested()
    readonly property var shown: pages[page] || null

    function close() {
        page = "";
    }

    /** This window holds the controller (StreamView.grabInput) while it shows. */
    property bool holding: false

    function hold(on) {
        if (on === holding)
            return;
        holding = on;
        if (on)
            view.grabInput(null);
        else
            view.releaseInput();
    }

    function inside(item, ancestor) {
        for (let p = item; p; p = p.parent) {
            if (p === ancestor)
                return true;
        }
        return false;
    }

    /** The keys and the controller start at the page's first control. */
    function focusFirst() {
        const first = flick.contentItem.nextItemInFocusChain(true);
        if (first && inside(first, flick))
            first.forceActiveFocus(Qt.TabFocusReason);
    }

    /** The control with the keys on it (or its row) stays in view. */
    function keepInView(item) {
        if (!item || !inside(item, flick.contentItem))
            return;
        let row = item;
        for (let p = item; p && p !== flick.contentItem; p = p.parent) {
            if (p.isSettingRow === true) {
                row = p;
                break;
            }
        }
        const top = row.mapToItem(flick.contentItem, 0, 0).y;
        const bottom = top + row.height;
        const max = Math.max(0, flick.contentHeight - flick.height);
        if (top - 12 < flick.contentY)
            flick.contentY = Math.max(0, Math.min(max, top - 12));
        else if (bottom + 12 > flick.contentY + flick.height)
            flick.contentY = Math.max(0, Math.min(max, bottom + 12 - flick.height));
    }

    onActiveFocusItemChanged: keepInView(activeFocusItem)

    transientParent: view.streamWindow
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    width: Math.max(360, Math.min(view.width - 60, 980))
    height: Math.max(300, Math.min(view.height - 60, 780))
    x: view.streamGlobalX + Math.round((view.width - width) / 2)
    y: view.streamGlobalY + Math.round((view.height - height) / 2)
    visible: !!shown && !!Chiaki.session

    onVisibleChanged: {
        hold(visible);
        if (visible) {
            // In front of the display on the game picture, which is a window too
            raise();
            requestActivate();
        } else {
            page = "";
            if (view.streamWindow)
                view.streamWindow.requestActivate();
        }
    }

    // A key or mouse button chosen on the Keyboard & mouse page is taken here too
    Component.onCompleted: Chiaki.keyMouse.listenIn(win)

    Shortcut {
        sequence: StandardKey.Cancel
        // Not while the Keyboard & mouse page waits for a key: Escape keeps the old one there
        enabled: !Chiaki.keyMouse.listening
        onActivated: win.close()
    }

    // The card of every box (controls/ModalDialog.qml)
    Rectangle {
        id: frame
        anchors.fill: parent
        radius: 22
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(35 / 255, 29 / 255, 69 / 255, 0.98) }
            GradientStop { position: 0.42; color: Qt.rgba(27 / 255, 23 / 255, 53 / 255, 0.98) }
            GradientStop { position: 1; color: Qt.rgba(23 / 255, 19 / 255, 47 / 255, 0.98) }
        }
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.11)
        clip: true

        Material.theme: Material.Dark
        Material.accent: "#8c52ff"
        Material.primary: "#161230"
        Material.background: "#0d0b1f"

        // A controller's Circle is an Escape the app makes, which the shortcut above does not see;
        // what no control took closes the window (not while a key is being chosen)
        Keys.onEscapePressed: (event) => {
            if (!Chiaki.keyMouse.listening)
                win.close();
            event.accepted = true;
        }
        // Up or Down while nothing has the keys: into the page again
        Keys.onPressed: (event) => {
            if ((event.key === Qt.Key_Up || event.key === Qt.Key_Down) && !win.inside(win.activeFocusItem, flick.contentItem)) {
                win.focusFirst();
                event.accepted = true;
            }
        }

        /** For a link on one page to another (ControllersPage's "Keyboard & mouse"), as the settings window has it. */
        function openPage(key, rowTitle, byKeys) {
            if (win.pages[key])
                win.page = key;
        }

        RowLayout {
            id: header
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                leftMargin: 22
                rightMargin: 12
                topMargin: 10
            }
            height: 48

            // The small line of a box: where this comes from
            Text {
                Layout.fillWidth: true
                text: qsTr("Settings · changes apply at once").toUpperCase()
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: C.Theme.headingSoft
                font.pixelSize: 11
                font.weight: Font.ExtraBold
                font.letterSpacing: 1.4
            }

            C.IconButton {
                small: true
                round: true
                iconName: "close"
                tip: qsTr("Close")
                focusPolicy: Qt.NoFocus
                onClicked: win.close()
            }
        }

        // Everything about the stream, one page beside the other
        Flow {
            id: tabs
            visible: !!win.shown && !!win.shown.stream
            anchors {
                left: parent.left
                right: parent.right
                top: header.bottom
                leftMargin: 18
                rightMargin: 18
            }
            spacing: 8

            Repeater {
                model: win.streamPages

                C.ChipToggle {
                    required property string modelData
                    text: win.pages[modelData].title
                    checked: win.page === modelData
                    onToggled: {
                        checked = Qt.binding(() => win.page === modelData);
                        win.page = modelData;
                    }
                }
            }
        }

        Flickable {
            id: flick
            anchors {
                left: parent.left
                right: parent.right
                top: tabs.visible ? tabs.bottom : header.bottom
                bottom: parent.bottom
                margins: 18
                topMargin: tabs.visible ? 14 : 0
            }
            contentWidth: width
            contentHeight: loader.height + 18
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
            }

            Loader {
                id: loader
                width: flick.width - 14
                height: item ? item.implicitHeight : 0
                active: win.visible
                source: win.shown ? win.shown.file : ""
                onLoaded: {
                    item.width = Qt.binding(() => loader.width);
                    if (item.inSession !== undefined)
                        item.inSession = true;
                    // Keyboard & mouse asks before it replaces every key, Friends & chats before it
                    // switches off or makes a new link: in this window, not behind it
                    if (item.confirm !== undefined) {
                        item.confirm = function(title, text, callback, options) {
                            confirmDialog.restoreFocusItem = win.activeFocusItem;
                            confirmDialog.ask(title, text, callback, null, options);
                        };
                    }
                    // Overlays & OBS: Arrange on the game picture
                    if (item.arrangeRequested !== undefined) {
                        item.arrangeRequested.connect(() => {
                            win.close();
                            win.arrangeRequested();
                        });
                    }
                    // Friends & chats says how a backup went
                    if (item.inform !== undefined) {
                        item.inform = function(title, text, options) {
                            const o = options || {};
                            infoCard.title = title;
                            infoCard.text = text;
                            infoCard.kind = o.kind || "info";
                            infoCard.kicker = o.kicker || "";
                            infoCard.iconName = o.icon || "";
                            infoCard.restoreFocusItem = win.activeFocusItem;
                            infoCard.open();
                        };
                    }
                    flick.contentY = 0;
                    // The keys and the controller start at the page's first control
                    Qt.callLater(win.focusFirst);
                }
            }
        }

        ConfirmDialog {
            id: confirmDialog
        }

        // A note in front of the game, with OK (Main.qml's info note, here)
        C.ModalDialog {
            id: infoCard
            kind: "info"
            primaryText: qsTr("OK")
        }
    }
}
