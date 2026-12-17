import QtQuick
import QtQuick.Window

import "padshapes.js" as Shapes

// The PS4 or the Xbox controller in a free colour, showing what is being pressed, as PadView draws
// the PS5 one: CryptoPad's pictures, laid out by the table in padshapes.js (the page's
// web/js/padshapes.js draws from the same one). As wide as PadView, so that all stand side by side.
Item {
    id: shapePad

    /** { b: buttons, l2, r2, lx, ly, rx, ry } as the session reports it, or null. */
    property var pad: null
    /** "ds4" (PS4) or "xb" (Xbox). */
    property string shape: "xb"
    /** The pictures' folder, e.g. "Xbox (white)": Shapes.padFolder(shape, colour). */
    property string folder: "Xbox"
    /** Size relative to PadView's 807 pixels in width. */
    property real factor: 0.22
    /**
     * Its pictures read in the background, for a page of many (Controller skins' cards): drawn as they
     * come, only those that show (no pressed ones while nothing is pressed), the body at the size drawn.
     */
    property bool asynchronous: false

    readonly property var layout: Shapes.PAD_SHAPES[shapePad.shape] || Shapes.PAD_SHAPES.xb
    readonly property string dir: "qrc:/overlay/cryptopad/static/images/" + shapePad.folder + "/"
    readonly property int buttons: pad ? (pad.b || 0) : 0

    function down(name) {
        return (buttons & (Shapes.PAD_BITS[name] || 0)) !== 0;
    }

    function axis(value) {
        return Math.max(-1, Math.min(1, (value || 0) / 32767));
    }

    width: Math.round(807 * factor)
    height: Math.round(width * layout.h / layout.w)

    Item {
        width: shapePad.layout.w
        height: shapePad.layout.h
        scale: shapePad.width / shapePad.layout.w
        transformOrigin: Item.TopLeft

        Image {
            width: shapePad.layout.w
            height: shapePad.layout.h
            source: shapePad.dir + "base.svg"
            sourceSize: shapePad.asynchronous ? Qt.size(Math.ceil(shapePad.width * Screen.devicePixelRatio),
                                                        Math.ceil(shapePad.height * Screen.devicePixelRatio)) : undefined
            asynchronous: shapePad.asynchronous
            smooth: true
            mipmap: true
        }

        Repeater {
            model: shapePad.layout.parts

            Item {
                id: part
                required property var modelData
                readonly property string how: modelData.how
                readonly property bool stick: how === "stick"
                readonly property bool pressed: stick ? shapePad.down(modelData.on === "l" ? "l3" : "r3")
                                                      : (how === "show" || how === "press") && shapePad.down(modelData.on)
                readonly property real valueX: !stick || !shapePad.pad ? 0 : shapePad.axis(modelData.on === "l" ? shapePad.pad.lx : shapePad.pad.rx)
                readonly property real valueY: !stick || !shapePad.pad ? 0 : shapePad.axis(modelData.on === "l" ? shapePad.pad.ly : shapePad.pad.ry)
                readonly property bool moved: Math.sqrt(valueX * valueX + valueY * valueY) >= 0.12

                x: modelData.x
                y: modelData.y + (pressed && modelData.dy ? modelData.dy : 0)
                width: modelData.w
                height: modelData.h
                clip: !modelData.fit
                visible: how === "show" ? pressed : true
                opacity: how !== "fade" ? 1 : !shapePad.pad ? 0 : (modelData.on === "l2" ? (shapePad.pad.l2 || 0) : (shapePad.pad.r2 || 0)) / 255
                transform: [
                    Scale {
                        origin.x: part.width / 2
                        xScale: part.modelData.flip ? -1 : 1
                    },
                    Translate {
                        x: part.moved ? part.valueX * 22 : 0
                        y: part.moved ? part.valueY * 22 : 0
                    }
                ]

                // The whole picture fitted into its place (the touchpad, the PS button)
                Image {
                    visible: !!part.modelData.fit
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectFit
                    source: part.modelData.fit && (!shapePad.asynchronous || part.visible && part.opacity > 0)
                            ? shapePad.dir + part.modelData.file : ""
                    asynchronous: shapePad.asynchronous
                    smooth: true
                    mipmap: true
                }

                // Or a piece of it: the picture moved so that the piece shows
                Image {
                    visible: !part.modelData.fit
                    x: -(part.pressed && part.modelData.px !== undefined ? part.modelData.px : part.modelData.cx || 0)
                    y: -(part.pressed && part.modelData.py !== undefined ? part.modelData.py : part.modelData.cy || 0)
                    source: part.modelData.fit || shapePad.asynchronous && !(part.visible && part.opacity > 0)
                            ? "" : shapePad.dir + part.modelData.file
                    asynchronous: shapePad.asynchronous
                    smooth: true
                    mipmap: true
                }
            }
        }
    }
}
