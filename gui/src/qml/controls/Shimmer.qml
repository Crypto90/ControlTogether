import QtQuick

// A piece still on its way (a premium piece's picture, skin, nameplate, emotes or entrance): a quiet placeholder of
// its size with a soft light passing over it, never a box in a colour of its own, fading out as the piece shows (the
// page's friends.css .gift-pic.wait). Lay it over the piece; it lets clicks through.
Rectangle {
    id: wait

    /** Still waiting: once false it fades out. */
    property bool waiting: true

    color: "#17142e"
    clip: true
    opacity: waiting ? 1 : 0
    visible: opacity > 0.01
    Behavior on opacity {
        NumberAnimation { duration: 320; easing.type: Easing.OutQuad }
    }

    Rectangle {
        id: band
        width: Math.max(40, wait.width * 0.6)
        height: wait.height
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0) }
            GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.055) }
            GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
        }
        NumberAnimation on x {
            running: wait.visible && wait.waiting
            loops: Animation.Infinite
            from: -band.width
            to: wait.width + band.width * 0.6
            duration: 1600
            easing.type: Easing.InOutSine
        }
    }
}
