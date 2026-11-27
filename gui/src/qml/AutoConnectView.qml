import QtQuick
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "connect" as Connect

// Waiting for a console to wake up (or to be found, when the app was started to connect to one):
// the connecting screen, waking. Escape, a right click or a controller's Circle cancel after a
// moment; the session starts by itself once the console answers.
Item {
    id: view
    property bool allowClose: false
    property bool textVisible: false
    property bool cancelling: false
    property bool timedOut: false

    /** The session that waits for its console, if there is one yet. */
    readonly property var waiting: Chiaki.session
    readonly property string consoleName: waiting && waiting.nickname ? waiting.nickname : ""

    function stop() {
        if (!allowClose)
            return;
        Chiaki.stopAutoConnect();
        root.showMainView();
    }

    function cancel() {
        if(!allowClose)
            return;
        view.textVisible = false;
        view.cancelling = true;
        failTimer.start();
    }

    Keys.onEscapePressed: view.timedOut ? view.back() : view.cancel()
    Keys.onReturnPressed: if (view.timedOut) view.back()
    Keys.onEnterPressed: if (view.timedOut) view.back()

    /** It did not wake: back to the consoles, when the user is ready (as every failed screen). */
    function back() {
        Chiaki.stopAutoConnect();
        root.showMainView();
    }

    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: view.cancel()
    }

    MouseArea {
        anchors.fill: parent
        enabled: view.allowClose
        acceptedButtons: Qt.RightButton
        onClicked: view.cancel()
    }

    Connect.ConnectScene {
        id: scene
        anchors.fill: parent
        mode: view.timedOut ? "failed" : "waking"
        device: view.waiting && !view.waiting.ps5 ? "ps4" : "ps5"
        title: view.timedOut ? qsTr("The console didn’t wake up")
             : view.cancelling ? qsTr("Cancelling…")
             : view.consoleName ? qsTr("Waking %1…").arg(view.consoleName) : qsTr("Waiting for your console…")
        subtitle: view.timedOut ? qsTr("It did not answer in time. Check that it is in rest mode with Remote Play allowed, and that it is on this network.")
                : qsTr("A console in rest mode takes a few seconds to wake.")
        steps: view.timedOut ? [] : [qsTr("Waking it"), qsTr("Reaching the console"), qsTr("Starting the picture")]
        step: 0
        hints: view.textVisible ? [{ keys: [Chiaki.controllers.length ? (root.controllerButton("circle").includes("deck") ? "B" : "Circle") : "Esc"],
                                     label: qsTr("Cancel") }] : []
        action: view.timedOut ? qsTr("Back to your consoles") : ""
        onActionClicked: view.back()

        FrameAnimation {
            running: view.visible && Chiaki.window.visibility !== Window.Hidden && Chiaki.window.visibility !== Window.Minimized
            onTriggered: scene.t += Math.min(frameTime, 0.1)
        }
    }

    Timer {
        interval: 1500
        running: true
        onTriggered: {
            view.allowClose = true
            view.textVisible = true
        }
    }

    Timer {
        id: failTimer
        interval: 2000
        running: false
        onTriggered: view.stop();
    }

    Connections {
        target: Chiaki

        function onWakeupStartFailed() {
            // The failed screen says why and waits for Back (Return, Escape, Cross or Circle)
            view.textVisible = false;
            view.allowClose = false;
            view.timedOut = true;
            view.forceActiveFocus();
        }
    }
}
