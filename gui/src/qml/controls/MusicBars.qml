import QtQuick

// Little bars that dance while the room's music plays, and rest low while it is paused.
Row {
    id: bars
    property bool playing: false
    property color color: "#00f2ff"
    property int barWidth: 3
    property int barHeight: 14

    spacing: Math.max(1, Math.round(barWidth * 0.66))
    height: barHeight

    Repeater {
        model: 4

        Rectangle {
            id: bar
            required property int index
            // Each bar its own pace, so that they never move in step
            readonly property var pattern: [[0.35, 1.0, 0.55, 0.85], [0.8, 0.4, 1.0, 0.5], [0.5, 0.9, 0.3, 1.0], [0.9, 0.55, 0.75, 0.35]][index]
            readonly property int pace: [420, 360, 480, 390][index]
            property real level: 0.3
            width: bars.barWidth
            height: Math.max(2, Math.round(bars.barHeight * level))
            anchors.bottom: parent.bottom
            radius: width / 2
            color: bars.color
            opacity: bars.playing ? 1 : 0.55

            Behavior on opacity { NumberAnimation { duration: 250 } }

            SequentialAnimation on level {
                running: bars.playing
                loops: Animation.Infinite
                NumberAnimation { to: bar.pattern[0]; duration: bar.pace; easing.type: Easing.InOutSine }
                NumberAnimation { to: bar.pattern[1]; duration: bar.pace; easing.type: Easing.InOutSine }
                NumberAnimation { to: bar.pattern[2]; duration: bar.pace; easing.type: Easing.InOutSine }
                NumberAnimation { to: bar.pattern[3]; duration: bar.pace; easing.type: Easing.InOutSine }
            }

            // Paused: down, softly
            NumberAnimation on level {
                running: !bars.playing
                to: 0.25
                duration: 300
                easing.type: Easing.OutCubic
            }
        }
    }
}
