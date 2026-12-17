import QtQuick
import QtQuick.Shapes
import org.streetpea.chiaking

import "emotemotion.js" as Motion

// One emote (the free pack's picture from the app's resources, qrc:/emotes/free; a premium pack's from
// its signed file, Chiaki.emotes, once it is here) at a moment of its motion: the picture moved, squashed and turned, and the bits flying off it
// (sparks, tears, embers, hearts, ...). `elapsed` is the time since it was sent; whoever shows
// it runs that up (StreamHud) or sets it (the picker, the pictures of scripts/appshot). The
// motion is the page's (web/js/emotemotion.js), so it looks the same everywhere.
Item {
    id: view

    property string pack: "free"
    property string emote: "gg"
    /** Seconds since it was sent; a negative time shows it at rest (the picker). */
    property real elapsed: -1
    /** Throws the bits another way: each emote that is sent gets its own. */
    property int seed: 0
    property real size: 96

    width: size
    height: size

    readonly property var frame: elapsed < 0 ? ({ x: 0, y: 0, sx: 1, sy: 1, r: 0, o: 1, fx: [] })
                                             : Motion.emoteFrame(pack, emote, elapsed, seed)
    readonly property var bits: frame.fx
    /** The stickers' bits have a white edge, the neon signs' and the pixels' none. */
    readonly property bool edged: Motion.bitsEdged(pack)

    function alpha(c, a) {
        const q = Qt.tint(c, "transparent");
        return Qt.rgba(q.r, q.g, q.b, a);
    }

    // The bits' drawings, on a 24 x 24 grid
    readonly property var paths: ({
        spark: "M12 0 Q13.8 10.2 24 12 Q13.8 13.8 12 24 Q10.2 13.8 0 12 Q10.2 10.2 12 0 Z",
        heart: "M12 21 C6 17 1 13 1 8 C1 4.5 3.7 2 7 2 C9.2 2 11 3.2 12 5 C13 3.2 14.8 2 17 2 C20.3 2 23 4.5 23 8 C23 13 18 17 12 21 Z",
        tear: "M12 1 C15 6 19 10 19 14 A7 7 0 0 1 5 14 C5 10 9 6 12 1 Z",
        zig: "M2 12 L7 5 L12 19 L17 5 L22 12",
        puff: "M5 17 C1 17 1 11 5 11 C5 6 11 4 13 8 C15 4 22 6 20 11 C24 11 24 17 20 17 Z",
        zee: "M5 5 H19 L5 19 H19"
    })

    // Rings and glows behind the picture, everything else in front of it
    component Bit: Item {
        id: bit
        required property int index
        property bool front: true
        readonly property var b: view.bits.length > index ? view.bits[index] : null
        readonly property bool behind: !!b && (b.k === "ring" || b.k === "glow")
        readonly property bool shown: !!b && behind !== front
        readonly property real px: shown ? b.s * view.size : 0
        visible: shown && b.o > 0.01
        x: shown ? view.width / 2 + b.x * view.size - px / 2 : 0
        y: shown ? view.height / 2 + b.y * view.size - px / 2 : 0
        width: px
        height: px
        opacity: shown ? Math.max(0, Math.min(1, b.o)) : 0
        rotation: shown ? b.r : 0

        // A dot, an ember (a dot with a glow), a ring
        Rectangle {
            visible: bit.shown && (bit.b.k === "dot" || bit.b.k === "ember")
            anchors.centerIn: parent
            width: parent.width * 1.9
            height: width
            radius: width / 2
            color: bit.shown ? bit.b.c : "transparent"
            opacity: 0.2
        }
        Rectangle {
            visible: bit.shown && (bit.b.k === "dot" || bit.b.k === "ember" || bit.b.k === "ring")
            anchors.fill: parent
            radius: width / 2
            color: !bit.shown || bit.b.k === "ring" ? "transparent" : bit.b.k === "ember" ? "#fff3c4" : bit.b.c
            border.width: !bit.shown ? 0 : bit.b.k === "ring" ? Math.max(2, view.size * 0.035) : bit.b.k === "ember" ? Math.max(1, parent.width * 0.22) : 0
            border.color: bit.shown ? bit.b.c : "transparent"
        }
        // A square pixel, sharp (Pixel Party)
        Rectangle {
            visible: bit.shown && bit.b.k === "pixel"
            anchors.fill: parent
            antialiasing: false
            color: bit.shown ? bit.b.c : "transparent"
        }
        // A short stroke (motion lines, confetti)
        Rectangle {
            visible: bit.shown && bit.b.k === "line"
            anchors.centerIn: parent
            width: Math.max(2, parent.width * 0.3)
            height: parent.height
            radius: width / 2
            color: bit.shown ? bit.b.c : "transparent"
            border.width: view.edged ? Math.max(1, width * 0.18) : 0
            border.color: "white"
        }
        // A soft glow in the emote's colour, behind it (the neon signs)
        Shape {
            visible: bit.shown && bit.b.k === "glow"
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: bit.px / 2
                    centerY: bit.px / 2
                    centerRadius: bit.px / 2
                    focalX: centerX
                    focalY: centerY
                    GradientStop { position: 0; color: bit.shown ? view.alpha(bit.b.c, 0.55) : "transparent" }
                    GradientStop { position: 1; color: bit.shown ? view.alpha(bit.b.c, 0) : "transparent" }
                }
                PathAngleArc { centerX: bit.px / 2; centerY: bit.px / 2; radiusX: bit.px / 2; radiusY: bit.px / 2; startAngle: 0; sweepAngle: 360 }
            }
        }
        // Sparks, hearts, tears, zigzags, steam: drawn on 24 x 24, outlined as the stickers are
        Shape {
            id: glyph
            readonly property bool drawn: bit.shown && !!view.paths[bit.b.k]
            visible: drawn
            width: 24
            height: 24
            anchors.centerIn: parent
            scale: bit.px / 24
            preferredRendererType: Shape.CurveRenderer
            readonly property string d: drawn ? view.paths[bit.b.k] : "M0 0"
            readonly property bool stroked: drawn && (bit.b.k === "zig" || bit.b.k === "puff" || bit.b.k === "zee")
            // hearts and tears keep their own colours, but where a pack's data colours them (emotemotion.js "tinted")
            readonly property color tint: !drawn ? "transparent" : bit.b.tinted ? bit.b.c : bit.b.k === "heart" ? "#ff4f7b" : bit.b.k === "tear" ? "#4fb8ff" : bit.b.c
            // the white edge (free pack) or the glow (neon)
            ShapePath {
                strokeColor: !glyph.drawn || (!view.edged && !glyph.stroked) ? "transparent"
                             : view.edged ? "white" : view.alpha(glyph.tint, 0.35)
                strokeWidth: glyph.stroked ? 6 : 3
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: glyph.d }
            }
            ShapePath {
                strokeColor: glyph.stroked ? glyph.tint : "transparent"
                strokeWidth: 2.6
                fillColor: glyph.stroked ? "transparent" : glyph.tint
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: glyph.d }
            }
        }
    }

    Repeater {
        model: 16
        Bit { front: false }
    }

    Image {
        id: picture
        anchors.centerIn: parent
        width: view.size
        height: view.size
        sourceSize: Qt.size(Math.ceil(view.size * 2), Math.ceil(view.size * 2))
        smooth: true
        mipmap: true
        // A premium pack's on its way: no picture, the bits play meanwhile (revision: it follows them in)
        source: !view.pack || !view.emote ? "" : view.pack === "free" ? "qrc:/emotes/free/" + view.emote + ".svg"
              : Chiaki.emotes ? (Chiaki.emotes.revision, Chiaki.emotes.picture(view.pack, view.emote)) : ""
        opacity: Math.max(0, Math.min(1, view.frame.o))
        transform: [
            Scale {
                origin.x: view.size / 2
                origin.y: view.size / 2
                xScale: view.frame.sx
                yScale: view.frame.sy
            },
            Rotation {
                origin.x: view.size / 2
                origin.y: view.size / 2
                angle: view.frame.r
            },
            Translate {
                x: view.frame.x * view.size
                y: view.frame.y * view.size
            }
        ]
    }

    Repeater {
        model: 16
        Bit { front: true }
    }
}
