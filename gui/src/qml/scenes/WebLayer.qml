import QtQuick

import org.streetpea.chiaking

// The browser sources on one picture, each at its place there: "wide" (1920 x 1080), "upright" (1080 x 1920) or
// "screen", the streamer's own (its places are those of the wide picture). Later ones lie on top.
Item {
    id: board

    required property string picture
    /** The WebPages that run them. */
    required property Item pages
    /** A stream scene covers the game: only those that stay are seen. */
    property bool sceneUp: false
    /** The settings' wide picture: also those that only the streamer's own screen shows, to put them in place. */
    property bool mine: false

    width: picture === "upright" ? 1080 : 1920
    height: picture === "upright" ? 1920 : 1080
    clip: true

    Repeater {
        model: Chiaki.sources

        ShaderEffect {
            required property string sourceId
            required property bool on
            required property string where
            required property bool screen
            required property bool scenes
            required property rect wide
            required property rect upright
            readonly property rect at: board.picture === "upright" ? upright : wide
            readonly property var now: board.pages.textures[sourceId] || null
            property var source: null

            visible: on && !!now && (!board.sceneUp || scenes)
                && (board.picture === "screen" ? screen || where === "screen" : where === "both" || where === board.picture
                    || (board.mine && (where === "screen" || (screen && where === "upright"))))
            x: at.x
            y: at.y
            width: at.width
            height: at.height
            // The last one is kept until there is another: a visible effect without a source complains
            onNowChanged: if (now) source = now
            Component.onCompleted: source = now
            // Drawn straight as it is: the picture is see-through already
            blending: true
        }
    }
}
