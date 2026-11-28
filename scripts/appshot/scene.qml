import QtQuick
import "../../gui/src/qml/scenes" as Scenes

// One of the app's stream scenes (gui/src/qml/scenes/StreamScene.qml), 1920 x 1080, as the app's
// own live stream shows it, with the scene data of qml/org/streetpea/chiaking/Chiaki.qml.
// render.sh sets page=scene:<id> (starting, lobby, brb, play, difficulties, ending).
Item {
    id: stage
    property real t: 0
    property string page: "scene:starting"
    Scenes.StreamScene {
        scene: stage.page.split(":")[1] || "starting"
        viewers: true
        scale: stage.width / 1920
        transformOrigin: Item.TopLeft
    }
}
