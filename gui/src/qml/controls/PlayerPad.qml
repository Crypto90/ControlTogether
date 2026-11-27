import QtQuick

// A player's controller on the game picture (docs/controller-skins.md): in their skin on the shape
// they hold (SkinPad), or in their free colour (PadView), as they chose it for everybody. The viewer
// may instead have one colour for all on their own screen (`oneColour`).
Item {
    id: playerPad

    /** The player as the session lists them ({look, lookColour, skin, controller}), or null. */
    property var player: null
    /** { b, l2, r2, lx, ly, rx, ry }, or null. */
    property var pad: null
    property real factor: 0.2
    /** "" for each player's own look; else the one free colour everybody is drawn in here. */
    property string oneColour: ""
    /** The free colours there are (Chiaki.settings.overlaySkins). */
    property var colours: []

    function shapeOf(kind) {
        // coplay's ControllerKind (protocol.h): 1 DualSense, 2 Xbox, 3 another, 4 DualShock 4
        return kind === 4 ? "ds4" : kind === 2 ? "xb" : "ds";
    }

    readonly property bool skinned: oneColour === "" && !!player && player.look === "skin" && !!player.skin && skinPad.ready
    readonly property string colour: oneColour !== "" ? oneColour
        : player && player.look === "colour" && colours.indexOf(player.lookColour) >= 0 ? player.lookColour : "PS5"

    width: skinned ? skinPad.width : padView.width
    height: skinned ? skinPad.height : padView.height

    SkinPad {
        id: skinPad
        visible: playerPad.skinned
        store: playerPad.oneColour === "" && playerPad.player && playerPad.player.look === "skin" ? (playerPad.player.skin || "") : ""
        shape: playerPad.shapeOf(playerPad.player ? playerPad.player.controller : 0)
        pad: playerPad.pad
        factor: playerPad.factor
    }

    PadView {
        id: padView
        visible: !playerPad.skinned
        skin: playerPad.colour
        pad: playerPad.pad
        factor: playerPad.factor
    }
}
