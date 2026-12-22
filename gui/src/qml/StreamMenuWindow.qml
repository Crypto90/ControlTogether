import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

import org.streetpea.chiaking

// The stream menu in a window of its own, for the renderers where it cannot be part of the
// stream window's scene. It covers the whole game picture, so that the menu's lists and the
// player menu open inside it wherever there is room; the menu slides in and out inside it.
Window {
    id: streamMenuWindow

    property bool open: false
    property bool closing: false

    signal closeRequested()
    signal displaySettingsRequested()
    signal placeboSettingsRequested()
    signal mainViewRequested()
    signal displayPanelRequested()
    signal chatRequested()
    signal friendsRequested()
    signal voiceSettingsRequested()
    signal styleSettingsRequested()
    signal sourceRequested()
    signal keysSettingsRequested()
    signal controllersSettingsRequested()
    signal liveSettingsRequested()
    signal streamPageRequested(string page)
    signal musicRequested()
    signal queueRequested()
    signal arrangeRequested()
    signal closeAnimationFinished()
    /** It lies in front of the stream's other windows now: it was opened, or clicked. */
    signal cameForward()

    visible: open || closing
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    modality: Qt.NonModal

    function focusInitialItem() {
        requestActivate();
        content.initialFocusItem.forceActiveFocus(Qt.TabFocusReason);
    }

    onVisibleChanged: {
        if (visible)
            focusTimer.restart();
    }

    onActiveChanged: {
        if (active && visible)
            focusTimer.restart();
    }

    // Only while the menu is open: this window belongs to the stream window, and once it had been
    // shown its shortcuts took these keys from the stream window too (Ctrl+O then did nothing at
    // all on Windows with OpenGL, and Escape never reached the game)
    Shortcut {
        sequence: StandardKey.Cancel
        enabled: streamMenuWindow.open
        onActivated: streamMenuWindow.closeRequested()
    }

    Shortcut {
        sequence: "Ctrl+O"
        enabled: streamMenuWindow.open
        // Once for each press: the key held a moment longer must not close the menu that this
        // very press opened (it repeats, and this window has the keys once it is open)
        autoRepeat: false
        onActivated: {
            if (streamMenuWindow.open)
                streamMenuWindow.closeRequested();
        }
    }

    // The big chat, as in the stream window (the panel's chat says so)
    Shortcut {
        sequence: "Ctrl+T"
        enabled: streamMenuWindow.open && !!Chiaki.session && Chiaki.session.coplayActive
        onActivated: streamMenuWindow.chatRequested()
    }

    Timer {
        id: focusTimer
        interval: 0
        repeat: false
        onTriggered: {
            if (streamMenuWindow.visible) {
                streamMenuWindow.focusInitialItem();
                streamMenuWindow.cameForward();
            }
        }
    }

    // Sees every press and takes none
    Item {
        anchors.fill: parent
        z: 1

        PointHandler {
            acceptedButtons: Qt.AllButtons
            onActiveChanged: {
                if (active)
                    streamMenuWindow.cameForward();
            }
        }
    }

    StreamMenuContent {
        id: content
        anchors.fill: parent
        focus: true
        shown: streamMenuWindow.open
        onHidden: streamMenuWindow.closeAnimationFinished()
        onCloseRequested: streamMenuWindow.closeRequested()
        onDisplaySettingsRequested: streamMenuWindow.displaySettingsRequested()
        onPlaceboSettingsRequested: streamMenuWindow.placeboSettingsRequested()
        onDisplayPanelRequested: streamMenuWindow.displayPanelRequested()
        onMainViewRequested: streamMenuWindow.mainViewRequested()
        onChatRequested: streamMenuWindow.chatRequested()
        onFriendsRequested: streamMenuWindow.friendsRequested()
        onVoiceSettingsRequested: streamMenuWindow.voiceSettingsRequested()
        onStyleSettingsRequested: streamMenuWindow.styleSettingsRequested()
        onSourceRequested: streamMenuWindow.sourceRequested()
        onKeysSettingsRequested: streamMenuWindow.keysSettingsRequested()
        onControllersSettingsRequested: streamMenuWindow.controllersSettingsRequested()
        onLiveSettingsRequested: streamMenuWindow.liveSettingsRequested()
        onStreamPageRequested: (page) => streamMenuWindow.streamPageRequested(page)
        onMusicRequested: streamMenuWindow.musicRequested()
        onQueueRequested: streamMenuWindow.queueRequested()
        onArrangeRequested: streamMenuWindow.arrangeRequested()
    }
}
