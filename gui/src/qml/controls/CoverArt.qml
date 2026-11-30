import QtQuick
import QtQuick.Effects

// A track's cover with round corners, or, without one, a tile of the app's colours with a note on
// it: the music player, its list and the card of what plays (NowPlaying.qml).
Item {
    id: art
    property string source: ""
    property real radius: Math.round(width * 0.16)
    /** A soft glow of the cover's colours under it (the player's big cover). */
    property bool glow: false

    implicitWidth: 64
    implicitHeight: 64

    readonly property bool ready: picture.status === Image.Ready && source.length > 0

    // The glow: the cover itself, tiny and stretched, which makes it soft without a blur, in a
    // shape rounder than the cover
    Item {
        visible: art.glow && art.ready
        anchors.centerIn: parent
        anchors.verticalCenterOffset: art.height * 0.06
        width: art.width * 1.22
        height: art.height * 1.22

        Image {
            id: glowPicture
            anchors.fill: parent
            source: art.glow ? art.source : ""
            sourceSize: Qt.size(8, 8)
            smooth: true
            visible: false
            layer.enabled: true
        }
        Rectangle {
            id: glowShape
            anchors.fill: parent
            radius: width * 0.42
            visible: false
            layer.enabled: true
        }
        MultiEffect {
            anchors.fill: parent
            source: glowPicture
            maskEnabled: true
            maskSource: glowShape
            opacity: 0.5
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: art.radius
        visible: !art.ready
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#7a3cf5" }
            GradientStop { position: 0.55; color: "#b23fd0" }
            GradientStop { position: 1.0; color: "#00b8d4" }
        }

        // A little light from the top left
        Rectangle {
            anchors.fill: parent
            radius: art.radius
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.22) }
                GradientStop { position: 0.6; color: Qt.rgba(1, 1, 1, 0) }
            }
        }

        Icon {
            anchors.centerIn: parent
            iconName: "music"
            size: Math.max(14, Math.round(art.width * 0.42))
            color: "white"
            opacity: 0.92
        }
    }

    Image {
        id: picture
        anchors.fill: parent
        source: art.source
        fillMode: Image.PreserveAspectCrop
        sourceSize.width: Math.max(64, Math.ceil(art.width * 2))
        sourceSize.height: Math.max(64, Math.ceil(art.height * 2))
        asynchronous: true
        visible: false
        layer.enabled: true
    }

    Rectangle {
        id: mask
        anchors.fill: parent
        radius: art.radius
        visible: false
        layer.enabled: true
    }

    MultiEffect {
        anchors.fill: parent
        source: picture
        maskEnabled: true
        maskSource: mask
        visible: art.ready
    }

    // A thin edge, so that a dark cover does not melt into the dark ground
    Rectangle {
        anchors.fill: parent
        radius: art.radius
        color: "transparent"
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.1)
    }
}
