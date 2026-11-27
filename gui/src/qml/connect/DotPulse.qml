pragma ComponentBehavior: Bound

import QtQuick

import "../controls" as C

// Something is under way, small: five dots from purple to cyan with a light going across, as the
// line of the connecting screen (ConnectScene) carries its pulses. Runs only while it is shown.
Item {
    id: pulse
    /** The size of a dot at rest; the row is about five times as wide. */
    property real dot: 5
    property bool running: visible
    /** Where the light is, 0 to 1 and a little beyond, so that it comes in and goes out. */
    property real phase: 0

    implicitWidth: 5 * dot + 4 * dot * 0.9
    implicitHeight: dot * 2

    NumberAnimation on phase {
        from: 0
        to: 1
        duration: 1300
        loops: Animation.Infinite
        running: pulse.running
    }

    Row {
        anchors.centerIn: parent
        spacing: pulse.dot * 0.9
        Repeater {
            model: 5
            Item {
                id: one
                required property int index
                readonly property real f: index / 4
                readonly property real lit: {
                    const d = f - (pulse.phase * 1.5 - 0.25);
                    return Math.exp(-(d * d) / (2 * 0.12 * 0.12));
                }
                width: pulse.dot
                height: pulse.dot * 2

                Rectangle {
                    anchors.centerIn: parent
                    width: pulse.dot * (0.8 + 0.5 * one.lit)
                    height: width
                    radius: width / 2
                    color: Qt.rgba(C.Theme.brandFrom.r + (C.Theme.focus.r - C.Theme.brandFrom.r) * one.f,
                                   C.Theme.brandFrom.g + (C.Theme.focus.g - C.Theme.brandFrom.g) * one.f,
                                   C.Theme.brandFrom.b + (C.Theme.focus.b - C.Theme.brandFrom.b) * one.f, 1)
                    opacity: 0.3 + 0.7 * one.lit
                }
            }
        }
    }
}
