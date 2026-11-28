import QtQuick
import "../../gui/src/qml/intro" as I

// The intro film's game picture alone, in one of its worlds (0 a PlayStation's, 1 a computer's,
// 2 an Xbox's), for the live pictures of the stand-in public rooms (render.sh: data/rooms/).
Item {
    id: stage
    property real t: 0
    property real world: 0
    I.IntroGame {
        anchors.fill: parent
        t: stage.t
        world: stage.world
    }
}
