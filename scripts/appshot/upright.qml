import QtQuick
import org.streetpea.chiaking
import "../../gui/src/qml/scenes" as Scenes

// The upright picture of the live stream (docs/live-streaming.md), 1080 x 1920, as TikTok gets it: the game cut
// as the app cuts it (uprightpicture.cpp), UprightHud.qml over it, or a scene standing upright.
// page=upright:<what>[:<people>[:<layout>[:zones][:lively]]], <what> "game" or a scene; e.g. upright:game:4:friends:zones
Item {
    id: stage
    property real t: 0
    property string page: "upright:game:4:friends"
    readonly property var parts: page.split(":")
    /** A look for the scenes: its theme as JSON (LiveScenes::theme). */
    property string theme: ""
    onThemeChanged: Chiaki.scenes.theme = JSON.parse(theme)
    /** An alert that is up: its data as JSON (LiveAlerts::currentUpright). */
    property string alert: ""
    onAlertChanged: Chiaki.alerts.currentUpright = JSON.parse(alert)
    readonly property string what: parts[1] || "game"

    // lively: Nova's fire and Leo's GG rise while somebody comes in
    Timer {
        running: stage.parts.indexOf("lively") > 0
        interval: 400
        onTriggered: {
            Chiaki.crowd += 1;
            Chiaki.session.coplayEmote({ slot: 1, id: 7, pack: "free", emote: "fire", index: 2, mine: false });
            Chiaki.session.coplayEmote({ slot: 2, id: 3, pack: "free", emote: "gg", index: 0, mine: false });
        }
    }

    Item {
        width: 1080
        height: 1920
        scale: stage.width / 1080
        transformOrigin: Item.TopLeft
        clip: true

        Rectangle {
            anchors.fill: parent
            color: "#000000"
        }

        // The blurred copy, about
        Image {
            anchors.fill: parent
            visible: stage.what === "game"
            source: "data/game/tower.jpg"
            sourceSize: Qt.size(48, 27)
            fillMode: Image.PreserveAspectCrop
            smooth: true
            opacity: 0.45
        }

        Item {
            visible: stage.what === "game"
            x: hud.lay.game.x
            y: hud.lay.game.y
            width: hud.lay.game.w
            height: hud.lay.game.h
            clip: true

            Image {
                anchors.fill: parent
                source: "data/game/tower.jpg"
                fillMode: hud.lay.whole ? Image.PreserveAspectFit : Image.PreserveAspectCrop
            }
        }

        Scenes.UprightStage {
            id: hud
            scene: stage.what
        }

        // About what the apps lay over it
        Item {
            anchors.fill: parent
            visible: stage.parts.indexOf("zones") > 0

            Rectangle { width: 1080; height: 150; color: Qt.rgba(1, 0.4, 0.4, 0.28) }
            Rectangle { y: 1180; width: 860; height: 560; color: Qt.rgba(1, 0.4, 0.4, 0.28) }
            Rectangle { y: 1740; width: 1080; height: 180; color: Qt.rgba(1, 0.4, 0.4, 0.4) }
        }
    }
}
