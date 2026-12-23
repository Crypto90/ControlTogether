import QtQuick
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "connect" as Connect

// Connecting to a console over the internet through PSN, or registering one with the PSN account:
// the connecting screen, with PSN's own steps (Reaching PSN, Linking the console, Connecting to it).
// Escape, a right click or a controller's Circle cancel while that can still be done; the stream
// view takes over once the connection stands. When it does not work, the screen says why and waits
// for Back (Return, Escape, Cross or Circle), as the stream view's failed screen does.
Item {
    id: view
    property bool allowClose: false
    property bool cancelling: false
    property bool registOnly: false
    property list<Item> restoreFocusItems

    /** "start", "internet", "linking", "data", "registered" or "failed". */
    property string phase: "start"
    property string failTitle: ""
    property string failText: ""
    property string failDetail: ""

    readonly property var session: Chiaki.session
    readonly property string consoleName: session && session.nickname ? session.nickname : ""
    readonly property bool failed: phase === "failed"

    function stop() {
        if (!allowClose)
            return;
        allowClose = false;
        cancelling = true;
        Chiaki.psnCancel(false);
    }

    function fail(title, text, detail) {
        failTitle = title;
        failText = text;
        failDetail = detail || "";
        phase = "failed";
        allowClose = false;
        grabInput(null);
    }

    /** How often this view holds the input: not at all any more once the window has let go of everything. */
    property int holds: 0

    function grabInput(item) {
        holds++;
        Chiaki.window.grabInput();
        restoreFocusItems.push(Window.window ? Window.window.activeFocusItem : null);
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function releaseInput() {
        if (holds > 0) {
            holds--;
            Chiaki.window.releaseInput();
        }
        let item = restoreFocusItems.pop();
        if (item && item.visible)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    // The window counts grabs: one left behind here (the failed screen holds the keys until Back)
    // would keep the next session's game from getting any
    Component.onDestruction: {
        for (; holds > 0; holds--)
            Chiaki.window.releaseInput();
    }

    Connections {
        target: Chiaki.window

        function onInputHoldsDropped() {
            view.holds = 0;
        }
    }

    Keys.onEscapePressed: view.stop()

    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: view.stop()
    }

    MouseArea {
        anchors.fill: parent
        enabled: view.allowClose
        acceptedButtons: Qt.RightButton
        onClicked: view.stop()
    }

    Connect.ConnectScene {
        id: scene
        anchors.fill: parent
        mode: view.failed ? "failed" : view.phase === "registered" ? "starting" : "connecting"
        device: view.session && !view.session.ps5 ? "ps4" : "ps5"
        title: view.failed ? view.failTitle
             : view.cancelling ? qsTr("Cancelling…")
             : view.phase === "registered" ? qsTr("Console registered")
             : view.registOnly ? qsTr("Registering your console")
             : view.consoleName ? qsTr("Connecting to %1").arg(view.consoleName) : qsTr("Connecting to your console")
        subtitle: view.failed ? view.failText
                : view.cancelling ? ""
                : view.phase === "registered" ? qsTr("It is ready to play on.")
                : view.phase === "internet" ? qsTr("Waiting for the internet connection…")
                : view.registOnly ? qsTr("Over the internet, with your PSN account. This takes a few seconds.")
                : qsTr("Over the internet, through PSN. This takes a few seconds.")
        detail: view.failed ? view.failDetail : ""
        steps: view.failed || view.cancelling ? []
             : view.registOnly ? [qsTr("Reaching PSN"), qsTr("Registering the console")]
             : [qsTr("Reaching PSN"), qsTr("Linking the console"), qsTr("Connecting to it")]
        step: view.phase === "registered" ? 2
            : view.phase === "data" ? 2
            : view.phase === "linking" ? 1 : 0
        hints: view.allowClose && !view.cancelling
               ? [{ keys: [Chiaki.controllers.length ? (root.controllerButton("circle").includes("deck") ? "B" : "Circle") : "Esc"],
                    label: qsTr("Cancel") }] : []
        action: view.failed ? qsTr("Back to your consoles") : ""
        onActionClicked: root.showMainView()

        FrameAnimation {
            running: view.visible && Chiaki.window.visibility !== Window.Hidden && Chiaki.window.visibility !== Window.Minimized
            onTriggered: scene.t += Math.min(frameTime, 0.1)
        }
    }

    // When it did not work: Return, Escape, or a controller's Cross or Circle go back
    Item {
        id: failedKeys
        /** Not under a question of the window (Main.qml): that has the keys until it is closed. */
        readonly property bool takesKeys: view.failed && !root.asking
        onTakesKeysChanged: if (takesKeys) Qt.callLater(takeKeys)
        function takeKeys() {
            if (takesKeys)
                forceActiveFocus(Qt.TabFocusReason);
        }
        Keys.onReturnPressed: root.showMainView()
        Keys.onEnterPressed: root.showMainView()
        Keys.onEscapePressed: root.showMainView()
    }

    Timer {
        id: closeTimer
        interval: 1500
        running: true
        onTriggered: view.allowClose = !view.failed && !view.cancelling
    }

    // Registered: a moment to read it, then back to where it was asked for (the start page, the Host page)
    Timer {
        id: doneTimer
        interval: 2000
        onTriggered: root.psnRegistered()
    }

    SessionPinDialog {
        id: sessionPinDialog
        consoleName: view.consoleName
        onAboutToShow: view.grabInput(null)
        onClosed: view.releaseInput()
        onPinEntered: (pin) => Chiaki.enterPin(pin)
        onCancelled: Chiaki.stopSession(false)
    }

    Connections {
        target: Chiaki

        function onConnectStateChanged()
        {
            switch(Chiaki.connectState)
            {
                case Chiaki.PsnConnectState.LinkingConsole:
                    view.phase = "linking";
                    view.allowClose = false;
                    break;
                case Chiaki.PsnConnectState.RegisteringConsole:
                    view.registOnly = true;
                    break;
                case Chiaki.PsnConnectState.RegistrationFinished:
                    view.phase = "registered";
                    doneTimer.restart();
                    break;
                case Chiaki.PsnConnectState.DataConnectionStart:
                    view.phase = "data";
                    view.allowClose = true;
                    break;
                case Chiaki.PsnConnectState.DataConnectionFinished:
                    view.allowClose = false;
                    break;
                case Chiaki.PsnConnectState.ConnectFailed:
                    if (view.cancelling)
                        root.showMainView();
                    else
                        view.fail(qsTr("Couldn’t connect over the internet"),
                                  qsTr("PSN could not set up the connection to your console. Try again in a moment."));
                    break;
                case Chiaki.PsnConnectState.ConnectFailedStart:
                    if (view.cancelling)
                        root.showMainView();
                    else
                        view.fail(qsTr("Couldn’t reach your console"),
                                  qsTr("PSN could not reach it. Check that it is on or in rest mode, with Remote Play allowed, and try again."));
                    break;
                case Chiaki.PsnConnectState.ConnectFailedConsoleUnreachable:
                    if (view.cancelling)
                        root.showMainView();
                    else
                        view.fail(qsTr("The connection didn’t get through"),
                                  qsTr("PSN found your console, but the connection to it was blocked on the way. Some networks do that, such as mobile data or a strict router."));
                    break;
                case Chiaki.PsnConnectState.WaitingForInternet:
                    view.phase = "internet";
                    break;
            }
        }

        function onSessionChanged()
        {
            // Gone without a word: back; with an error, the failed screen waits for Back
            if (!Chiaki.session && !view.failed && !doneTimer.running)
                root.showMainView();
        }

        function onSessionError(title, text, detail)
        {
            view.fail(title, text, detail);
        }

        function onSessionPinDialogRequested()
        {
            if (sessionPinDialog.opened)
                return;
            sessionPinDialog.open();
        }
    }
}
