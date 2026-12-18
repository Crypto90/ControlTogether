import QtQuick
import QtQuick.Window

import org.streetpea.chiaking

// A controller in a player's skin (docs/controller-skins.md), on the shape of the controller they
// hold: the skin's pictures stacked (image://skin/<id>/<shape>/<picture>, gui/src/skinprovider.cpp),
// each control's pressed picture shown while it is pressed, the triggers as far as they are pulled,
// the stick caps where the sticks are. The same as PadView for the free colours, the same size.
Item {
    id: skinPad

    /** { b: buttons, l2, r2, lx, ly, rx, ry } as the session reports it, or null. */
    property var pad: null
    /** The skin's id in skins::Store (a player's "skin"). */
    property string store: ""
    /** "ds" (PS5), "ds4" (PS4) or "xb" (Xbox): the controller the player holds. */
    property string shape: "ds"
    /** Size relative to PadView's 807 pixels in width, so that both stand side by side. */
    property real factor: 0.22
    /**
     * Only the pictures that show now are read (a page of many, as Controller skins' cards): a pressed
     * one would come a moment after its press. Off on the game picture, where each must be there at once.
     */
    property bool onlyShown: false

    readonly property var info: store ? Chiaki.skins.describe(store) : ({})
    readonly property var drawn: info && info.shapes ? info.shapes[shape] || null : null
    readonly property var viewBox: drawn ? drawn.vb : [0, 0, 868, 672]
    readonly property real unit: width / viewBox[2]
    readonly property int buttons: pad ? (pad.b || 0) : 0
    /** Whether the skin could be drawn at all (its file is here and has this shape). */
    readonly property bool ready: drawn !== null
    /** Whether its pictures at rest are drawn (a card shows it once they are, a placeholder until then). */
    readonly property bool loaded: ready && restCount > 0 && restLoaded >= restCount
    property int restLoaded: 0
    readonly property int restCount: drawn ? drawn.sprites.filter((n) => skinPad.atRest(n)).length : 0
    function atRest(name) {
        return name === "back" || name === "front" || name === "top" || name === "cap0" || name === "cap1";
    }
    onStoreChanged: restLoaded = 0
    onShapeChanged: restLoaded = 0

    // Bits of the controller state, the same as PadView's
    readonly property var bits: ({
        "cross": 1 << 0, "circle": 1 << 1, "square": 1 << 2, "triangle": 1 << 3,
        "left": 1 << 4, "right": 1 << 5, "up": 1 << 6, "down": 1 << 7,
        "l1": 1 << 8, "r1": 1 << 9, "l3": 1 << 10, "r3": 1 << 11,
        "options": 1 << 12, "share": 1 << 13, "touchpad": 1 << 14, "home": 1 << 15
    })

    function down(name) {
        return (buttons & (bits[name] || 0)) !== 0;
    }

    function axis(value) {
        return Math.max(-1, Math.min(1, (value || 0) / 32767));
    }

    /** How far a stick's cap moves, in pixels: a little dead zone as PadView has. */
    function travel(x, y, which) {
        const vx = axis(x), vy = axis(y);
        if (Math.sqrt(vx * vx + vy * vy) < 0.12)
            return 0;
        return (which === "x" ? vx : vy) * (drawn ? drawn.travel : 20) * unit;
    }

    function shown(name) {
        if (name === "back" || name === "front" || name === "top")
            return true;
        if (name === "press.l2")
            return !!pad && (pad.l2 || 0) > 2;
        if (name === "press.r2")
            return !!pad && (pad.r2 || 0) > 2;
        if (name.startsWith("press."))
            return down(name.slice(6));
        if (name === "cap0")
            return !down("l3");
        if (name === "cap0on")
            return down("l3");
        if (name === "cap1")
            return !down("r3");
        if (name === "cap1on")
            return down("r3");
        return false;
    }

    width: Math.round(807 * factor)
    height: Math.round(width * viewBox[3] / viewBox[2])

    Repeater {
        model: skinPad.drawn ? skinPad.drawn.sprites : []

        Image {
            required property string modelData
            readonly property bool leftCap: modelData === "cap0" || modelData === "cap0on"
            readonly property bool rightCap: modelData === "cap1" || modelData === "cap1on"
            width: skinPad.width
            height: skinPad.height
            source: skinPad.onlyShown && !skinPad.shown(modelData) ? ""
                    : "image://skin/" + skinPad.store + "/" + skinPad.shape + "/" + modelData
            sourceSize.width: Math.ceil(skinPad.width * Screen.devicePixelRatio)
            sourceSize.height: Math.ceil(skinPad.height * Screen.devicePixelRatio)
            asynchronous: true
            smooth: true
            onStatusChanged: if (status === Image.Ready && skinPad.atRest(modelData)) skinPad.restLoaded++
            visible: skinPad.shown(modelData)
            opacity: modelData === "press.l2" ? (skinPad.pad ? (skinPad.pad.l2 || 0) / 255 : 0)
                     : modelData === "press.r2" ? (skinPad.pad ? (skinPad.pad.r2 || 0) / 255 : 0) : 1
            transform: Translate {
                x: !skinPad.pad ? 0 : leftCap ? skinPad.travel(skinPad.pad.lx, skinPad.pad.ly, "x")
                   : rightCap ? skinPad.travel(skinPad.pad.rx, skinPad.pad.ry, "x") : 0
                y: !skinPad.pad ? 0 : leftCap ? skinPad.travel(skinPad.pad.lx, skinPad.pad.ly, "y")
                   : rightCap ? skinPad.travel(skinPad.pad.rx, skinPad.pad.ry, "y") : 0
            }
        }
    }
}
