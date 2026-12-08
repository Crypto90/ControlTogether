import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// Friends during a session: the friends panel (FriendsPanel.qml) in a window of its own beside
// the game picture, like the chat (StreamChatPanel.qml), so that it shows with every renderer and
// takes the keyboard while it is open; the game gets it back when it closes.
//
// While it is open it also holds the controller, as the stream menu does and as the page for web
// browsers does with its windows over the game: the game gets an idle pad, and the controller
// moves through the panel (Up, Down, Cross, Circle closes). Its questions (Block, Remove, Report,
// Leave, Safety code) are asked here, in front of the game, not in the main window behind it.
Window {
    id: win

    /** The stream view: gives the place of the game picture on screen. */
    required property Item view
    property bool open: false
    /** Friends settings: the settings over the game (StreamSettingsWindow.qml, its Friends & chats page). */
    signal settingsRequested()
    /** A settings page to open in front of the game (a gift's skins or scenes). */
    signal placeRequested(string page)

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

    transientParent: view.streamWindow
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    width: Math.min(460, Math.max(320, view.width - 40))
    height: Math.max(360, view.height - 80)
    x: view.streamGlobalX + view.width - width - 20
    y: view.streamGlobalY + 40
    visible: open && !!Chiaki.session

    onVisibleChanged: hold(visible)

    onOpenChanged: {
        if (open) {
            raise();
            requestActivate();
            panel.show("");
            // The keys and the controller start at the panel's first control
            Qt.callLater(() => {
                if (win.open && !panel.chat)
                    panel.focusFirst();
            });
        } else {
            panel.close();
            if (view.streamWindow)
                view.streamWindow.requestActivate();
        }
    }

    FriendsPanel {
        id: panel
        parent: win.contentItem
        modal: false
        dim: false
        onClosed: win.open = false
        confirm: function(title, text, callback, options) {
            confirmDialog.restoreFocusItem = win.activeFocusItem;
            confirmDialog.ask(title, text, callback, null, options);
        }
        inform: function(title, text, options) {
            const o = options || {};
            infoCard.title = title;
            infoCard.text = text;
            infoCard.kind = o.kind || "info";
            infoCard.kicker = o.kicker || "";
            infoCard.iconName = o.icon || "";
            infoCard.restoreFocusItem = win.activeFocusItem;
            infoCard.open();
        }
        openSettings: function() {
            win.open = false;
            win.settingsRequested();
        }
        // Controller skins open in front of the game; Stream scenes only outside a session
        openPlace: function(page) {
            if (page !== "skins") {
                panel.inform(qsTr("Stream scenes"), qsTr("Your new look waits under Settings › Stream scenes › Look, once you are out of the session."),
                             { kicker: qsTr("Gift"), icon: "gift" });
                return;
            }
            win.open = false;
            win.placeRequested(page);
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
