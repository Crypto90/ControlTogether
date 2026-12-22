import QtQuick

import org.streetpea.chiaking

// The scenes' small pictures for a companion that shows them (Chiaki.companionPictures, docs/companion.md): each scene
// is made for a moment, out of sight, and its picture taken once its own pictures are there; then the next one. A round
// starts again with another look, and once in a while: the words change, and people come and go in the lobby.
Item {
    id: maker

    readonly property var ids: (Chiaki.scenes ? Chiaki.scenes.scenes : []).map((s) => s.id).filter((id) => id !== "game")
    property int at: -1

    // Drawn for its picture only: nothing of it is on the screen
    opacity: 0
    enabled: false
    width: 1920
    height: 1080

    function again() {
        at = -1;
        between.interval = 400;
        between.restart();
    }

    Component.onCompleted: again()

    Connections {
        target: Chiaki.scenes
        function onLookChanged() { maker.again(); }
    }

    Timer {
        id: between
        onTriggered: {
            if (maker.at + 1 < maker.ids.length) {
                maker.at++;
                ready.restart();
            } else {
                // The round is done: in a while it starts again
                maker.at = -1;
                interval = 30000;
                restart();
            }
        }
    }

    Loader {
        id: scene
        active: maker.at >= 0
        sourceComponent: StreamScene {
            scene: maker.ids[maker.at] || ""
            enabled: false
        }
    }

    // Its background and its people's pictures load beside the drawing
    Timer {
        id: ready
        interval: 900
        onTriggered: {
            const id = maker.ids[maker.at];
            const next = () => {
                between.interval = 60;
                between.restart();
            };
            if (!scene.item || !id || !scene.item.grabToImage((result) => {
                Chiaki.companionPictures.takeScene(id, result.image);
                next();
            }, Qt.size(640, 360)))
                next();
        }
    }
}
