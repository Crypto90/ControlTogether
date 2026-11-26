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
        confirm: function(title, text, callback) {
            confirmDialog.title = title;
            confirmDialog.text = text;
            confirmDialog.callback = callback;
            confirmDialog.rejectCallback = null;
            confirmDialog.restoreFocusItem = win.activeFocusItem;
            confirmDialog.open();
        }
        inform: function(title, text) {
            infoCard.title = title;
            infoText.text = text;
            infoCard.restoreFocusItem = win.activeFocusItem;
            infoCard.open();
        }
        openSettings: function() {
            win.open = false;
            win.settingsRequested();
        }
    }

    ConfirmDialog {
        id: confirmDialog
    }

    // A note in front of the game, with OK (Main.qml's info note, here)
    C.PopupCard {
        id: infoCard
        property Item restoreFocusItem
        onOpened: infoText.forceActiveFocus(Qt.TabFocusReason)
        onClosed: {
            if (restoreFocusItem)
                restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
            infoText.focus = false;
        }

        ColumnLayout {
            spacing: 20

            Text {
                id: infoText
                textFormat: Text.PlainText
                Layout.preferredWidth: Math.min(implicitWidth, win.width - 96)
                wrapMode: Text.WordWrap
                lineHeight: 1.2
                color: C.Theme.textSoft
                font.pixelSize: 14
                Keys.onEscapePressed: infoCard.close()
                Keys.onReturnPressed: infoCard.close()
            }

            C.GlyphButton {
                Layout.alignment: Qt.AlignRight
                text: qsTr("OK")
                primary: true
                glyph: root.controllerButton("cross")
                onClicked: infoCard.close()
            }
        }
    }
}
