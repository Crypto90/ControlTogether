import QtQuick

import "padshapes.js" as Shapes

// A player's controller on the game picture (docs/controller-skins.md), on the shape of the controller
// they hold (PS5, PS4 or Xbox, or the one they chose under Controller shape): in their skin (SkinPad),
// or in their free colour, the PS5 one in PadView, the PS4 and the Xbox one in PadShape in the nearest
// colour they come in. The viewer may instead have one colour for all on their own screen (`oneColour`).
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
    /** "" for the shape of the controller the player holds; else this one ("ds", "ds4", "xb"). */
    property string shapeOverride: ""
    /** The free colours' pictures read in the background (PadView, PadShape); a skin's always are (SkinPad). */
    property bool asynchronous: false

    function shapeOf(kind) {
        return Shapes.shapeOfKind(kind);
    }

    readonly property string shape: shapeOverride !== "" ? shapeOverride : shapeOf(player ? player.controller : 0)
    readonly property bool skinned: oneColour === "" && !!player && player.look === "skin" && !!player.skin && skinPad.ready
    /** The free colour chosen ("" for none: the plain controller of the shape). */
    readonly property string colour: oneColour !== "" ? oneColour
        : player && player.look === "colour" && colours.indexOf(player.lookColour) >= 0 ? player.lookColour : ""
    readonly property bool shaped: !skinned && shape !== "ds"
    readonly property Item shown: skinned ? skinPad : shaped ? padShape : padView

    width: shown.width
    height: shown.height

    SkinPad {
        id: skinPad
        visible: playerPad.skinned
        store: playerPad.oneColour === "" && playerPad.player && playerPad.player.look === "skin" ? (playerPad.player.skin || "") : ""
        shape: playerPad.shape
        pad: playerPad.pad
        factor: playerPad.factor
    }

    PadView {
        id: padView
        visible: !playerPad.skinned && !playerPad.shaped
        skin: Shapes.padFolder("ds", playerPad.colour)
        asynchronous: playerPad.asynchronous
        pad: playerPad.pad
        factor: playerPad.factor
    }

    // No size of its own: a Loader with one would squeeze the drawing to it
    Loader {
        id: padShape
        active: playerPad.shaped
        visible: active

        sourceComponent: PadShape {
            shape: playerPad.shape
            // Their own colour for this controller (since 0.9.8), else the nearest of their PS5 one;
            // the viewer's one colour for all goes by the nearest
            folder: Shapes.padFolder(playerPad.shape, playerPad.colour,
                                     playerPad.oneColour !== "" || !playerPad.player || playerPad.player.look !== "colour" ? ""
                                     : playerPad.shape === "ds4" ? (playerPad.player.lookColourDs4 || "")
                                     : playerPad.shape === "xb" ? (playerPad.player.lookColourXb || "") : "")
            pad: playerPad.pad
            factor: playerPad.factor
            asynchronous: playerPad.asynchronous
        }
    }
}
