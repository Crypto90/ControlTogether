import QtQuick

import org.streetpea.chiaking

import "UprightLayout.js" as Layout

// Everything the app lays over the game in the upright picture of the live stream (docs/live-streaming.md),
// 1080 x 1920: the people and the queue's card (UprightHud.qml), or a stream scene standing upright, and the
// Twitch alerts on top. The wide picture has its own (StreamView.qml); both change scenes at the same moment.
Item {
    id: stage

    /** The scene that shows, "game" for none. */
    property string scene: "game"
    readonly property bool sceneUp: scene.length > 0 && scene !== "game"
    /** The settings page's picture of it: people of its own, no alerts, and nothing is told to the app. */
    property bool preview: false
    property var previewPeople: []
    property string onlyLayout: ""
    readonly property alias lay: hud.lay
    /** The browser sources that run (WebPages.qml), if any. */
    property Item pages: null

    width: Layout.UPRIGHT_W
    height: Layout.UPRIGHT_H

    UprightHud {
        id: hud
        visible: !stage.sceneUp
        playing: !stage.sceneUp
        preview: stage.preview
        previewPeople: stage.previewPeople
        onlyLayout: stage.onlyLayout
        alertUp: !stage.preview && !!(Chiaki.alerts.currentUpright || ({})).kind
    }

    Loader {
        active: stage.sceneUp
        sourceComponent: StreamScene {
            upright: true
            scene: stage.scene
            enabled: false
        }
    }

    // The web pages lie over the people and the game, under the alerts
    Loader {
        active: !!stage.pages && Chiaki.sources.onUpright
        sourceComponent: WebLayer {
            picture: "upright"
            pages: stage.pages
            sceneUp: stage.sceneUp
        }
    }

    // An alert comes at the top of the game, larger than on the wide picture (this one is watched on a phone), but
    // never so large that the chat would cover it
    Item {
        id: alertPlace
        readonly property var at: stage.sceneUp ? ({ x: Layout.UPRIGHT_W / 2, y: Layout.UPRIGHT_TOP + 20, w: 860 }) : hud.lay.alert
        readonly property real from: stage.sceneUp ? 0 : hud.lay.game.y
        y: from
        width: parent.width
        height: parent.height - from
        clip: true
        visible: !stage.preview

        Loader {
            active: alertPlace.visible
            sourceComponent: StreamAlert {
                id: alert
                upright: true
                readonly property real room: Layout.UPRIGHT_CHAT - alertPlace.at.y
                readonly property real fit: Math.max(0.6, Math.min(1.35, alertPlace.at.w / Math.max(1, cardWidth), room / Math.max(1, cardHeight)))
                x: alertPlace.at.x - 960 * fit
                y: alertPlace.at.y - alertPlace.from - cardTop * fit
                scale: fit
                transformOrigin: Item.TopLeft
                enabled: false
            }
        }
    }
}
