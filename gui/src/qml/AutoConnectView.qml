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

    Keys.onEscapePressed: view.cancel()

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
        title: view.timedOut ? qsTr("Timed out waiting for console")
             : view.cancelling ? qsTr("Cancelling connection...")
             : view.consoleName ? qsTr("Waking %1…").arg(view.consoleName) : qsTr("Waiting for console...")
        subtitle: view.timedOut ? qsTr("Exiting...") : qsTr("A console in rest mode takes a few seconds to wake.")
        steps: view.timedOut ? [] : [qsTr("Waking it"), qsTr("Reaching the console"), qsTr("Starting the picture")]
        step: 0
        hints: view.textVisible ? [{ keys: [Chiaki.controllers.length ? (root.controllerButton("circle").includes("deck") ? "B" : "Circle") : "Esc"],
                                     label: qsTr("Cancel") }] : []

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
            view.textVisible = false;
            view.timedOut = true;
            failTimer.start();
        }
    }
}
