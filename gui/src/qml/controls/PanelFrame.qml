import QtQuick
import QtQuick.Effects

// A page in front of the game (Display, Renderer, Colour mapping from the stream menu, Main.qml):
// in the card of every box, with its round corners and edge. What is put in is cut to the corners.
Item {
    id: frame

    default property alias content: inner.data
    property real radius: 22

    Item {
        id: inner
        anchors.fill: parent
        layer.enabled: frame.visible
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
    }

    Rectangle {
        id: mask
        anchors.fill: parent
        radius: frame.radius
        visible: false
        layer.enabled: true
    }

    Rectangle {
        anchors.fill: parent
        radius: frame.radius
        color: "transparent"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.11)
    }
}
