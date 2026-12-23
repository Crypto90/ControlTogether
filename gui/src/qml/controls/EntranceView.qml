import QtQuick
import QtQuick.Shapes
import QtQuick.Effects

import "entrancemotion.js" as Motion

// An entrance (docs/entrances.md): somebody arriving over the game picture in the way they chose, at
// a moment of its motion. `elapsed` is the time since it began; whoever shows it runs that up
// (StreamHud) or sets it (scripts/appshot). The motion is the page's (web/js/entrancemotion.js), so
// it looks the same everywhere; this draws what it gives: light, the entrance's drawings, its banner
// with the player's picture and name, its bits. It fills its parent; the entrance's middle stands at
// (atX, atY) of it.
Item {
    id: view

    property string entrance: "hello"
    property real elapsed: -1
    property int seed: 0
    /** Whose entrance: their name, picture and colour. */
    property string name: ""
    property string picture: ""
    property color accent: "#8c52ff"
    property real atX: 0.5
    property real atY: 0.32
    /** The banner's height in pixels; everything else is measured in it. */
    property real unit: 66
    /** The url of one of the entrance's drawings: a function (entrance, piece). */
    property var art: null
    /** The look's own typeface (a family loaded from the entrance's file) for a title in the font "look". */
    property string lookFont: ""
    /**
     * One of many (the shop's cards, Your style's tiles): its drawings read without holding up the app, each shown a
     * moment later. In a session they are there at once (false).
     */
    property bool quick: false

    readonly property var frame: elapsed < 0 || elapsed > Motion.ENTRANCE_SECONDS ? null
        : Motion.entranceFrame(entrance, elapsed, seed, name, accent.toString())
    readonly property real u: unit
    readonly property bool pixelArt: entrance === "pixel"
    visible: !!frame

    function artUrl(piece) {
        return view.art ? view.art(view.entrance, piece) : "";
    }

    // ---------------------------------------------------------------- pieces, one kind each

    /** A soft light: a colour fading out from its middle (an ellipse w x h). */
    component Glow: Shape {
        id: glow
        required property var p
        property real u: 66
        readonly property real d: Math.max(1, p.w * u)
        property color c: p.c || "white"
        x: p.x * u - d / 2
        y: p.y * u - d / 2
        width: d
        height: d
        opacity: p.o
        transform: Scale { origin.x: glow.d / 2; origin.y: glow.d / 2; yScale: glow.p.w > 0 ? glow.p.h / glow.p.w : 1 }
        ShapePath {
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: glow.d / 2
                centerY: glow.d / 2
                centerRadius: glow.d / 2
                focalX: centerX
                focalY: centerY
                GradientStop { position: 0; color: Qt.rgba(glow.c.r, glow.c.g, glow.c.b, 1) }
                GradientStop { position: 0.22; color: Qt.rgba(glow.c.r, glow.c.g, glow.c.b, 0.62) }
                GradientStop { position: 0.5; color: Qt.rgba(glow.c.r, glow.c.g, glow.c.b, 0.22) }
                GradientStop { position: 1; color: Qt.rgba(glow.c.r, glow.c.g, glow.c.b, 0) }
            }
            startX: 0
            startY: 0
            PathLine { x: glow.d; y: 0 }
            PathLine { x: glow.d; y: glow.d }
            PathLine { x: 0; y: glow.d }
            PathLine { x: 0; y: 0 }
        }
    }

    /** A cone of light from (x1, y1) to (x2, y2), soft at its sides: three cones over each other. */
    component Shaft: Item {
        id: shaft
        required property var p
        property real u: 66
        property color c: p.c || "white"
        readonly property real ax: (p.x2 - p.x1)
        readonly property real ay: (p.y2 - p.y1)
        readonly property real len: Math.max(0.001, Math.hypot(ax, ay))
        readonly property real nx: -ay / len
        readonly property real ny: ax / len
        opacity: p.o
        Repeater {
            model: [1, 0.86, 0.72, 0.58, 0.44]
            Shape {
                id: cone
                required property real modelData
                readonly property real k: modelData
                ShapePath {
                    strokeColor: "transparent"
                    fillGradient: LinearGradient {
                        x1: shaft.p.x1 * shaft.u
                        y1: shaft.p.y1 * shaft.u
                        x2: shaft.p.x2 * shaft.u
                        y2: shaft.p.y2 * shaft.u
                        GradientStop { position: 0; color: Qt.rgba(shaft.c.r, shaft.c.g, shaft.c.b, 0.26) }
                        GradientStop { position: 0.75; color: Qt.rgba(shaft.c.r, shaft.c.g, shaft.c.b, 0.2) }
                        GradientStop { position: 1; color: Qt.rgba(shaft.c.r, shaft.c.g, shaft.c.b, 0.07) }
                    }
                    startX: (shaft.p.x1 + shaft.nx * shaft.p.w1 / 2 * cone.k) * shaft.u
                    startY: (shaft.p.y1 + shaft.ny * shaft.p.w1 / 2 * cone.k) * shaft.u
                    PathLine { x: (shaft.p.x2 + shaft.nx * shaft.p.w2 / 2 * cone.k) * shaft.u; y: (shaft.p.y2 + shaft.ny * shaft.p.w2 / 2 * cone.k) * shaft.u }
                    PathLine { x: (shaft.p.x2 - shaft.nx * shaft.p.w2 / 2 * cone.k) * shaft.u; y: (shaft.p.y2 - shaft.ny * shaft.p.w2 / 2 * cone.k) * shaft.u }
                    PathLine { x: (shaft.p.x1 - shaft.nx * shaft.p.w1 / 2 * cone.k) * shaft.u; y: (shaft.p.y1 - shaft.ny * shaft.p.w1 / 2 * cone.k) * shaft.u }
                }
            }
        }
    }

    /** A streak of light: bright at its head, fading along its tail. */
    component Streak: Shape {
        id: streak
        required property var p
        property real u: 66
        property color c: p.c || "white"
        readonly property real hx: p.x * u
        readonly property real hy: p.y * u
        readonly property real a: (p.r + 180) * Math.PI / 180
        readonly property real tx: hx + Math.cos(a) * p.len * u
        readonly property real ty: hy + Math.sin(a) * p.len * u
        readonly property real hw: Math.max(0.6, p.w * u / 2)
        readonly property real nx: -Math.sin(a)
        readonly property real ny: Math.cos(a)
        opacity: p.o
        ShapePath {
            strokeColor: "transparent"
            fillGradient: LinearGradient {
                x1: streak.hx
                y1: streak.hy
                x2: streak.tx
                y2: streak.ty
                GradientStop { position: 0; color: Qt.rgba(streak.c.r, streak.c.g, streak.c.b, 1) }
                GradientStop { position: 0.3; color: Qt.rgba(streak.c.r, streak.c.g, streak.c.b, 0.7) }
                GradientStop { position: 1; color: Qt.rgba(streak.c.r, streak.c.g, streak.c.b, 0) }
            }
            startX: streak.hx - Math.cos(streak.a) * streak.hw
            startY: streak.hy - Math.sin(streak.a) * streak.hw
            PathLine { x: streak.hx + streak.nx * streak.hw; y: streak.hy + streak.ny * streak.hw }
            PathLine { x: streak.tx; y: streak.ty }
            PathLine { x: streak.hx - streak.nx * streak.hw; y: streak.hy - streak.ny * streak.hw }
        }
    }

    /** An arc (a whole ring from 0 to 360). */
    component Ring: Shape {
        id: ring
        required property var p
        property real u: 66
        opacity: p.o
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: ring.p.c || "white"
            strokeWidth: Math.max(0.5, ring.p.w * ring.u)
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: ring.p.x * ring.u
                centerY: ring.p.y * ring.u
                radiusX: Math.max(0.1, ring.p.d * ring.u / 2)
                radiusY: Math.max(0.1, ring.p.d * ring.u / 2)
                startAngle: ring.p.a0 === undefined ? 0 : ring.p.a0
                sweepAngle: ring.p.a1 === undefined ? 360 : ring.p.a1 - ring.p.a0
            }
        }
    }

    /** A line through points. */
    component Line: Shape {
        id: line
        required property var p
        property real u: 66
        opacity: p.o
        preferredRendererType: Shape.CurveRenderer
        readonly property var points: {
            const out = [];
            const q = line.p.pts || [];
            for (let i = 0; i + 1 < q.length; i += 2)
                out.push(Qt.point(q[i] * line.u, q[i + 1] * line.u));
            return out;
        }
        ShapePath {
            strokeColor: line.p.c || "white"
            strokeWidth: Math.max(0.5, line.p.w * line.u)
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathPolyline { path: line.points }
        }
    }

    /** A piece of confetti: a little card turning in the air. */
    component Confetti: Rectangle {
        id: conf
        required property var p
        property real u: 66
        width: p.s * u
        height: p.s * u * 0.46
        x: p.x * u - width / 2
        y: p.y * u - height / 2
        radius: height * 0.18
        color: Qt.darker(p.c || "white", p.dk || 1)
        rotation: p.r
        opacity: p.o
        transform: Scale { origin.x: conf.width / 2; origin.y: conf.height / 2; xScale: conf.p.sx === undefined ? 1 : conf.p.sx }
    }

    /** A star of light: four points, white in its middle, a glow round it. */
    component Glint: Item {
        id: glint
        required property var p
        property real u: 66
        property color c: p.c || "white"
        readonly property real d: Math.max(1, p.s * u)
        x: p.x * u
        y: p.y * u
        opacity: p.o
        function scaled(path, k) {
            return path.replace(/-?\d+(\.\d+)?/g, (n) => (parseFloat(n) * k).toFixed(2));
        }
        Glow { p: ({ x: 0, y: 0, w: glint.p.s * 1.1, h: glint.p.s * 1.1, c: glint.c.toString(), o: 0.55 }); u: glint.u }
        Shape {
            x: -glint.d / 2
            y: -glint.d / 2
            width: glint.d
            height: glint.d
            rotation: glint.p.r || 0
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: glint.d / 2
                    centerY: glint.d / 2
                    centerRadius: glint.d / 2
                    focalX: glint.d / 2
                    focalY: glint.d / 2
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 0.35; color: Qt.lighter(glint.c, 1.3) }
                    GradientStop { position: 1; color: glint.c }
                }
                PathSvg { path: glint.scaled("M12 0 Q13.4 10.6 24 12 Q13.4 13.4 12 24 Q10.6 13.4 0 12 Q10.6 10.6 12 0 Z", glint.d / 24) }
            }
        }
    }

    /** A soft round dot of light. */
    component Dot: Glow {
        id: dot
        required property var src
        p: ({ x: dot.src.x, y: dot.src.y, w: dot.src.s, h: dot.src.s, c: dot.src.c, o: dot.src.o })
    }

    /** A bulb: warm when lit, its glow round it; dull when not. */
    component Bulb: Item {
        id: bulb
        required property var p
        property real u: 66
        readonly property real on: Math.max(0, (p.o - 0.3) / 0.7)
        x: p.x * u
        y: p.y * u
        Glow { p: ({ x: 0, y: 0, w: bulb.p.s * 2.6, h: bulb.p.s * 2.6, c: bulb.p.c, o: 0.75 * bulb.on }); u: bulb.u }
        Rectangle {
            readonly property real d: bulb.p.s * bulb.u * 0.62
            x: -d / 2
            y: -d / 2
            width: d
            height: d
            radius: d / 2
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.tint("#8a5c16", Qt.rgba(1, 0.98, 0.9, bulb.on)) }
                GradientStop { position: 1; color: Qt.tint("#4a2e08", Qt.rgba(1, 0.85, 0.5, bulb.on)) }
            }
        }
    }

    /** A heart. */
    component Heart: Shape {
        id: heart
        required property var p
        property real u: 66
        readonly property real d: Math.max(1, p.s * u)
        x: p.x * u - d / 2
        y: p.y * u - d / 2
        width: d
        height: d
        rotation: p.r || 0
        opacity: p.o
        preferredRendererType: Shape.CurveRenderer
        function scaled(path, k) {
            return path.replace(/-?\d+(\.\d+)?/g, (n) => (parseFloat(n) * k).toFixed(2));
        }
        ShapePath {
            strokeColor: Qt.lighter(heart.p.c || "white", 1.35)
            strokeWidth: Math.max(0.8, heart.d * 0.06)
            fillColor: heart.p.c || "white"
            PathSvg { path: heart.scaled("M12 21 C6 17 1 13 1 8 C1 4.5 3.7 2 7 2 C9.2 2 11 3.2 12 5 C13 3.2 14.8 2 17 2 C20.3 2 23 4.5 23 8 C23 13 18 17 12 21 Z", heart.d / 24) }
        }
    }

    /** One of the entrance's drawings. */
    component Art: Image {
        id: art
        required property var p
        property real u: 66
        property var url: null
        property bool pixelArt: false
        property bool quick: false
        asynchronous: quick
        width: p.w * u
        height: p.h * u
        x: p.x * u - width / 2
        y: p.y * u - height / 2
        rotation: p.r || 0
        opacity: p.o === undefined ? 1 : p.o
        source: url && p.a ? url(p.a) : ""
        smooth: !pixelArt
        mipmap: !pixelArt
        // a size for each drawing that does not change while it moves, so it is drawn once
        sourceSize.width: pixelArt ? ({ coin: 12, star: 9, frame: 24, scanlines: 570 })[p.a] || 256
            : Math.ceil((({ rays: 9, splash: 6.8, "cloud-a": 4.6, "cloud-b": 5.4, "cloud-a-lit": 4.6, "cloud-b-lit": 5.4,
                laurel: 2.3, crown: 1.1, frame: 1.6, ring: 1.6, heart: 1.8, seal: 0.8, shuriken: 0.7, smoke: 2.4,
                petal: 0.3, "bolt-a": 1.6, "bolt-b": 1.6 })[p.a] || 2) * u * 2)
        transform: Scale {
            origin.x: art.width / 2
            origin.y: art.height / 2
            xScale: art.p.sx === undefined ? 1 : art.p.sx
            yScale: art.p.sy === undefined ? 1 : art.p.sy
        }
    }

    /** A list of pieces, drawn kind by kind (lights first, bits last); the number of each kind's
     *  delegates grows in steps, so they are not made anew every frame. */
    component Pieces: Item {
        id: pieces
        property var list: []
        property real u: 66
        property var url: null
        property bool pixelArt: false
        property bool quick: false
        readonly property var none: ({ x: 0, y: 0, w: 0, h: 0, s: 0, o: 0, r: 0, c: "#000000", pts: [], len: 0, d: 0,
            x1: 0, y1: 0, x2: 0, y2: 0, w1: 0, w2: 0, a: "", k: "" })
        readonly property var kinds: {
            const o = { glow: [], shaft: [], art: [], ring: [], streak: [], line: [], confetti: [], dot: [], glint: [], bulb: [], pix: [], heart: [] };
            for (const p of pieces.list || [])
                (p.a ? o.art : (o[p.k] || o.dot)).push(p);
            return o;
        }
        function cap(n) {
            return n === 0 ? 0 : Math.ceil(n / 8) * 8;
        }
        Repeater {
            model: pieces.cap(pieces.kinds.glow.length)
            Glow { required property int index; p: pieces.kinds.glow[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.glow.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.shaft.length)
            Shaft { required property int index; p: pieces.kinds.shaft[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.shaft.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.art.length)
            Art {
                required property int index
                p: pieces.kinds.art[index] || pieces.none
                u: pieces.u
                url: pieces.url
                pixelArt: pieces.pixelArt
                quick: pieces.quick
                visible: index < pieces.kinds.art.length
            }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.ring.length)
            Ring { required property int index; p: pieces.kinds.ring[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.ring.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.streak.length)
            Streak { required property int index; p: pieces.kinds.streak[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.streak.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.line.length)
            Line { required property int index; p: pieces.kinds.line[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.line.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.confetti.length)
            Confetti { required property int index; p: pieces.kinds.confetti[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.confetti.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.dot.length)
            Dot { required property int index; src: pieces.kinds.dot[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.dot.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.glint.length)
            Glint { required property int index; p: pieces.kinds.glint[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.glint.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.bulb.length)
            Bulb { required property int index; p: pieces.kinds.bulb[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.bulb.length }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.pix.length)
            Rectangle {
                required property int index
                readonly property var p: pieces.kinds.pix[index] || pieces.none
                visible: index < pieces.kinds.pix.length
                width: p.s * pieces.u
                height: width
                x: p.x * pieces.u - width / 2
                y: p.y * pieces.u - height / 2
                color: p.c
                opacity: p.o
            }
        }
        Repeater {
            model: pieces.cap(pieces.kinds.heart.length)
            Heart { required property int index; p: pieces.kinds.heart[index] || pieces.none; u: pieces.u; visible: index < pieces.kinds.heart.length }
        }
    }

    // ---------------------------------------------------------------- the scene

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: view.frame ? view.frame.dim : 0
        visible: opacity > 0
    }
    Shape {
        id: vignette
        anchors.fill: parent
        opacity: view.frame ? view.frame.vig : 0
        visible: opacity > 0
        ShapePath {
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: vignette.width * view.atX
                centerY: vignette.height * view.atY
                centerRadius: Math.max(vignette.width, vignette.height) * 0.75
                focalX: centerX
                focalY: centerY
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.45; color: Qt.rgba(0, 0, 0, 0.05) }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.85) }
            }
            startX: 0
            startY: 0
            PathLine { x: vignette.width; y: 0 }
            PathLine { x: vignette.width; y: vignette.height }
            PathLine { x: 0; y: vignette.height }
            PathLine { x: 0; y: 0 }
        }
    }

    Item {
        id: stage
        x: view.width * view.atX + (view.frame ? view.frame.shake.x * view.u : 0)
        y: view.height * view.atY + (view.frame ? view.frame.shake.y * view.u : 0)

        Pieces { list: view.frame ? view.frame.back : []; u: view.u; url: view.artUrl; pixelArt: view.pixelArt; quick: view.quick }

        Item {
            id: group
            readonly property var g: view.frame ? view.frame.group : ({ x: 0, y: 0, r: 0, s: 1, o: 0 })
            x: g.x * view.u
            y: g.y * view.u
            rotation: g.r
            scale: g.s
            opacity: g.o
            visible: opacity > 0.001

            Pieces { list: view.frame ? view.frame.gback : []; u: view.u; url: view.artUrl; pixelArt: view.pixelArt; quick: view.quick }

            // ------------------------------------------------ the plate
            Item {
                id: plate
                readonly property var pd: view.frame ? view.frame.plate : null
                readonly property real pw: pd ? pd.w * view.u : 0
                readonly property real ph: pd ? pd.h * view.u : 0
                readonly property real margin: view.u * 0.6
                x: pd ? pd.x * view.u : 0
                visible: !!pd && pd.o > 0.001

                Item {
                    id: shown
                    x: -plate.pw / 2
                    y: -plate.ph / 2
                    width: plate.pw
                    height: plate.ph
                    opacity: plate.pd ? plate.pd.o : 0
                    transform: Scale {
                        origin.x: shown.width / 2
                        origin.y: shown.height / 2
                        xScale: plate.pd ? plate.pd.sx : 1
                        yScale: plate.pd ? plate.pd.sy : 1
                    }

                    // copies of it beside it (a hologram's colours coming apart)
                    Repeater {
                        model: plate.pd ? plate.pd.ghosts.length : 0
                        Image {
                            required property int index
                            readonly property var gh: plate.pd.ghosts[index]
                            x: gh.dx * view.u
                            y: gh.dy * view.u
                            width: plate.pw
                            height: plate.ph
                            opacity: gh.o
                            source: view.artUrl(gh.a)
                            asynchronous: view.quick
                            sourceSize.width: Math.ceil(plate.pw * 2)
                        }
                    }

                    // the drawing, shown as far as it has come, a shadow under it
                    Item {
                        id: cut
                        readonly property real reveal: plate.pd ? Math.max(0, Math.min(1, plate.pd.reveal)) : 0
                        readonly property bool fromCenter: plate.pd && plate.pd.from === "center"
                        clip: true
                        x: fromCenter ? plate.pw * (1 - reveal) / 2 : -plate.margin
                        y: -plate.margin
                        width: fromCenter ? plate.pw * reveal : plate.pw * reveal + plate.margin
                        height: plate.ph + plate.margin * 2
                        Item {
                            x: -cut.x
                            y: plate.margin
                            width: plate.pw
                            height: plate.ph
                            Image {
                                id: plateArt
                                anchors.fill: parent
                                source: plate.pd ? view.artUrl(plate.pd.a) : ""
                                asynchronous: view.quick
                                sourceSize.width: view.pixelArt ? 118 : Math.ceil(plate.pw * 2)
                                sourceSize.height: view.pixelArt ? 28 : Math.ceil(plate.ph * 2)
                                smooth: !view.pixelArt
                                visible: false
                                layer.enabled: true
                                layer.smooth: !view.pixelArt
                            }
                            // the drawing again, only as the lights' mask: the shadow below pads plateArt's
                            // layer for its blur, and a padded layer as a mask squeezes the lights into a box
                            // inside the plate
                            Image {
                                id: plateMask
                                anchors.fill: parent
                                source: plateArt.source
                                sourceSize: plateArt.sourceSize
                                asynchronous: view.quick
                                smooth: plateArt.smooth
                                visible: false
                                layer.enabled: true
                                layer.smooth: plateArt.layer.smooth
                            }
                            MultiEffect {
                                anchors.fill: plateArt
                                source: plateArt
                                shadowEnabled: true
                                shadowColor: "black"
                                shadowOpacity: 0.6
                                shadowBlur: 0.8
                                blurMax: 40
                                shadowVerticalOffset: view.u * 0.08
                            }
                            // a light sweeping over it and a colour over it, both only on the drawing
                            Item {
                                id: lights
                                anchors.fill: parent
                                visible: false
                                layer.enabled: true
                                readonly property var sheen: plate.pd ? plate.pd.sheen : null
                                readonly property var wash: plate.pd ? plate.pd.wash : null
                                // a slanted glint: a bright narrow band, a thin line beside it
                                Repeater {
                                    model: [[0, 0.7, 0.85], [0.55, 0.16, 0.7]]
                                    Rectangle {
                                        required property var modelData
                                        readonly property real bw: view.u * modelData[1]
                                        // by its opacity alone: inside a hidden layered item a child that turns
                                        // visible never redraws the layer, so a sweep that starts later never came
                                        readonly property bool on: !!lights.sheen && lights.sheen.o > 0 && lights.sheen.p > 0 && lights.sheen.p < 1
                                        x: -view.u * 1.5 + (plate.pw + view.u * 2.5) * (lights.sheen ? lights.sheen.p : 0) + modelData[0] * view.u
                                        y: -plate.ph
                                        width: bw
                                        height: plate.ph * 3
                                        rotation: 24
                                        opacity: on ? lights.sheen.o * modelData[2] : 0
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0; color: "transparent" }
                                            GradientStop { position: 0.5; color: "white" }
                                            GradientStop { position: 1; color: "transparent" }
                                        }
                                    }
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    color: lights.wash ? lights.wash.c : "white"
                                    opacity: lights.wash ? lights.wash.o : 0
                                }
                            }
                            MultiEffect {
                                anchors.fill: parent
                                source: lights
                                maskEnabled: true
                                maskSource: plateMask
                                visible: (!!lights.sheen && lights.sheen.o > 0 && lights.sheen.p > 0 && lights.sheen.p < 1)
                                    || (!!lights.wash && lights.wash.o > 0.001)
                            }
                        }
                    }

                    // a light on the edge being shown
                    Repeater {
                        model: cut.fromCenter ? 2 : 1
                        Item {
                            required property int index
                            readonly property real ex: cut.fromCenter ? (index === 0 ? cut.x : cut.x + cut.width) : plate.pw * cut.reveal
                            visible: !!plate.pd && plate.pd.edge.o > 0
                            x: ex
                            y: plate.ph / 2
                            Glow { p: ({ x: 0, y: 0, w: 0.5, h: plate.pd ? plate.pd.h * 1.5 : 1, c: plate.pd ? plate.pd.edge.c : "white", o: 0.9 }); u: view.u }
                            Rectangle {
                                x: -1.5
                                y: -plate.ph * 0.62
                                width: 3
                                height: plate.ph * 1.24
                                radius: 1.5
                                gradient: Gradient {
                                    GradientStop { position: 0; color: "transparent" }
                                    GradientStop { position: 0.5; color: "white" }
                                    GradientStop { position: 1; color: "transparent" }
                                }
                            }
                        }
                    }
                }
            }

            Pieces { list: view.frame ? view.frame.gmid : []; u: view.u; url: view.artUrl; pixelArt: view.pixelArt; quick: view.quick }

            // ------------------------------------------------ the picture
            Item {
                id: avatar
                readonly property var ad: view.frame ? view.frame.avatar : null
                readonly property real d: ad ? ad.d * view.u : 0
                x: ad ? ad.x * view.u : 0
                y: ad ? ad.y * view.u : 0
                scale: ad ? ad.s : 0
                rotation: ad ? ad.r : 0
                opacity: ad ? ad.o : 0
                visible: opacity > 0.001 && scale > 0.001

                Glow { p: ({ x: 0, y: 0.05, w: 1.9, h: 1.9, c: "#000000", o: 0.45 }); u: view.u }
                Item {
                    x: -avatar.d / 2
                    y: -avatar.d / 2
                    width: avatar.d
                    height: avatar.d
                    readonly property bool square: !!avatar.ad && avatar.ad.shape === "square"
                    readonly property int pixels: avatar.ad ? avatar.ad.pixels : 0
                    Rectangle {
                        anchors.fill: parent
                        radius: parent.square ? 0 : width / 2
                        visible: face.status !== Image.Ready
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#8c52ff" }
                            GradientStop { position: 1; color: "#f0469b" }
                        }
                        Text {
                            anchors.centerIn: parent
                            color: "white"
                            font.pixelSize: Math.round(parent.height * 0.46)
                            font.weight: Font.Black
                            textFormat: Text.PlainText
                            text: (view.name || "?").trim().charAt(0).toUpperCase()
                        }
                    }
                    Image {
                        id: face
                        anchors.fill: parent
                        source: view.picture
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.width: parent.pixels > 0 ? parent.pixels : 256
                        sourceSize.height: parent.pixels > 0 ? parent.pixels : 256
                        smooth: parent.pixels === 0
                        visible: false
                        layer.enabled: true
                        layer.smooth: parent.pixels === 0
                    }
                    Rectangle {
                        id: faceShape
                        anchors.fill: parent
                        radius: parent.square ? 0 : width / 2
                        visible: false
                        layer.enabled: true
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: face
                        maskEnabled: true
                        maskSource: faceShape
                        visible: face.status === Image.Ready
                    }
                }
                // its ring, drawn round it
                Shape {
                    id: avatarRing
                    readonly property var rd: avatar.ad ? avatar.ad.ring : null
                    visible: !!rd && rd.w > 0 && rd.p > 0 && rd.o > 0
                    opacity: rd ? rd.o : 0
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: avatarRing.rd ? avatarRing.rd.c : "white"
                        strokeWidth: avatarRing.rd ? Math.max(1, avatarRing.rd.w * view.u) : 1
                        fillColor: "transparent"
                        capStyle: ShapePath.RoundCap
                        PathAngleArc {
                            radiusX: avatar.d / 2 + (avatarRing.rd ? avatarRing.rd.w * view.u / 2 : 0)
                            radiusY: radiusX
                            startAngle: -90
                            sweepAngle: avatarRing.rd ? 360 * avatarRing.rd.p : 0
                        }
                    }
                }
            }

            // ------------------------------------------------ the name
            Item {
                id: title
                readonly property var td: view.frame ? view.frame.title : null
                readonly property bool pixelFont: !!td && td.font === "pixel"
                readonly property string family: !!td && td.font === "look" && view.lookFont ? view.lookFont : ""
                readonly property var chars: Array.from(view.name || "")
                readonly property real baseSize: td ? td.size * view.u : 10
                readonly property real fit: Math.min(1, (Motion.LAYOUT.title.max * view.u) / Math.max(1, natural.advanceWidth + chars.length * (td ? td.track * view.u : 0)))
                readonly property real px: baseSize * (pixelFont ? 1 : fit)
                readonly property real pad: view.u * 0.7
                readonly property var pixelLetters: pixelFont ? Motion.pixelText(view.name) : null
                readonly property real cell: pixelFont && pixelLetters ? Math.min(px * 0.105, (Motion.LAYOUT.title.max * view.u) / Math.max(1, pixelLetters.w)) : 0
                x: td ? td.x * view.u : 0
                y: td ? td.y * view.u : 0
                opacity: td ? td.o : 0
                visible: opacity > 0.001

                TextMetrics {
                    id: natural
                    font.pixelSize: title.baseSize
                    font.weight: title.family ? Font.Normal : Font.Black
                    font.family: title.family || Qt.application.font.family
                    text: view.name
                }

                // the line above the name
                Item {
                    readonly property var sd: title.td ? title.td.sub : null
                    readonly property real sy: (Motion.LAYOUT.sub.y - Motion.LAYOUT.title.y) * view.u
                    x: sd ? sd.dx * view.u : 0
                    y: sy + (sd ? sd.dy * view.u : 0)
                    opacity: sd ? sd.o : 0
                    visible: opacity > 0.001
                    Text {
                        visible: !!parent.sd && parent.sd.font !== "pixel"
                        y: -height / 2
                        textFormat: Text.PlainText
                        text: parent.sd ? parent.sd.text : ""
                        color: parent.sd ? parent.sd.c : "white"
                        font.pixelSize: Motion.LAYOUT.sub.size * view.u
                        font.weight: title.family ? Font.Normal : Font.Bold
                        font.family: title.family || Qt.application.font.family
                        font.letterSpacing: parent.sd ? parent.sd.track * view.u : 0
                    }
                    Item {
                        id: subPixels
                        readonly property var sd: parent.sd
                        visible: !!sd && sd.font === "pixel"
                        readonly property var txt: visible ? Motion.pixelText(sd.text) : null
                        readonly property real c: Motion.LAYOUT.sub.size * view.u * 0.15
                        y: -c * 3.5
                        Repeater {
                            model: subPixels.txt ? subPixels.txt.letters : []
                            Item {
                                id: subLetter
                                required property var modelData
                                x: modelData.x * subPixels.c
                                Repeater {
                                    model: subLetter.modelData.cells
                                    Rectangle {
                                        required property var modelData
                                        x: modelData[0] * subPixels.c
                                        y: modelData[1] * subPixels.c
                                        width: subPixels.c + 0.3
                                        height: subPixels.c + 0.3
                                        color: subPixels.sd ? subPixels.sd.c : "white"
                                    }
                                }
                            }
                        }
                    }
                }

                // the letters and their effects, made anew when the name changes between a typeface and the pixel
                // font: a layer kept across that change stayed empty (a pixel entrance after another showed no
                // name, and every pixel entrance's film, which starts before it)
                Repeater {
                    model: [title.pixelFont]
                    Item {
                        required property var modelData
                        // the letters, drawn once into a layer: its glow, its shadow, then its fill through it
                        Item {
                            id: letters
                            x: -title.pad
                            y: -title.px * 0.6 - title.pad
                            width: (title.pixelFont && title.pixelLetters ? title.pixelLetters.w * title.cell : row.width) + title.pad * 2 + title.px
                            height: title.px * 1.2 + title.pad * 2
                            visible: false
                            layer.enabled: true
                            layer.smooth: !title.pixelFont

                            Row {
                                id: row
                                opacity: title.pixelFont ? 0 : 1
                                x: title.pad
                                y: title.pad
                                spacing: title.td ? title.td.track * view.u : 0
                                Repeater {
                                    id: letterRepeater
                                    model: title.pixelFont ? 0 : title.chars.length
                                    Text {
                                        id: letter
                                        required property int index
                                        readonly property var ld: title.td && title.td.letters[index] ? title.td.letters[index] : null
                                        // a letter keeps its own width while another stands in for it
                                        width: real.advanceWidth
                                        height: title.px * 1.2
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        textFormat: Text.PlainText
                                        text: ld && ld.ch ? ld.ch : title.chars[index]
                                        color: "white"
                                        font.pixelSize: title.px
                                        font.weight: title.family ? Font.Normal : Font.Black
                                        font.family: title.family || Qt.application.font.family
                                        opacity: ld ? ld.o : 1
                                        transform: [
                                            Scale { origin.x: letter.width / 2; origin.y: letter.height * 0.6; xScale: letter.ld ? letter.ld.s : 1; yScale: letter.ld ? letter.ld.s : 1 },
                                            Rotation { origin.x: letter.width / 2; origin.y: letter.height * 0.6; angle: letter.ld ? letter.ld.r : 0 },
                                            Translate { x: letter.ld ? letter.ld.dx * view.u : 0; y: letter.ld ? letter.ld.dy * view.u : 0 }
                                        ]
                                        TextMetrics {
                                            id: real
                                            font: letter.font
                                            text: title.chars[letter.index]
                                        }
                                    }
                                }
                            }
                            // the name in the pixel font
                            Item {
                                opacity: title.pixelFont ? 1 : 0
                                x: title.pad
                                y: title.pad + title.px * 0.6 - title.cell * 3.5
                                Repeater {
                                    model: title.pixelFont && title.pixelLetters ? title.pixelLetters.letters.length : 0
                                    Item {
                                        id: pl
                                        required property int index
                                        readonly property var gd: title.pixelLetters.letters[index]
                                        readonly property var ld: title.td && title.td.letters[index] ? title.td.letters[index] : null
                                        x: gd.x * title.cell + (ld ? ld.dx * view.u : 0)
                                        y: ld ? ld.dy * view.u : 0
                                        opacity: ld ? ld.o : 1
                                        Repeater {
                                            model: pl.gd.cells
                                            Rectangle {
                                                required property var modelData
                                                x: modelData[0] * title.cell
                                                y: modelData[1] * title.cell
                                                width: title.cell + 0.4
                                                height: title.cell + 0.4
                                                color: "white"
                                            }
                                        }
                                    }
                                }
                            }
                            // the cursor after the letters typed
                            Rectangle {
                                readonly property var cd: title.td ? title.td.cursor : null
                                readonly property int at: cd ? Math.min(cd.at, title.chars.length) : 0
                                // shown by its opacity, not `visible`: inside the hidden layered item a child
                                // that turns visible never redraws the layer, so a blinking cursor never came
                                opacity: !!cd && cd.o > 0 ? 1 : 0
                                x: title.pad + (title.pixelFont && title.pixelLetters
                                    ? (at > 0 ? title.pixelLetters.letters[at - 1].x * title.cell + 6 * title.cell : 0)
                                    : (at > 0 && letterRepeater.itemAt(at - 1) ? letterRepeater.itemAt(at - 1).x + letterRepeater.itemAt(at - 1).width + row.spacing : 0))
                                y: title.pad + title.px * 0.6 - height / 2
                                width: title.pixelFont ? title.cell * 5 : title.px * 0.42
                                height: title.pixelFont ? title.cell * 7 : title.px * 0.78
                                color: "white"
                            }
                        }

                        // the glow round the letters
                        MultiEffect {
                            readonly property var gd: title.td ? title.td.glow : null
                            x: letters.x
                            y: letters.y
                            width: letters.width
                            height: letters.height
                            source: letters
                            visible: !!gd && gd.o > 0
                            opacity: gd ? gd.o : 0
                            colorization: 1
                            colorizationColor: gd ? gd.c : "white"
                            autoPaddingEnabled: false
                            blurEnabled: true
                            blurMax: 32
                            blur: gd ? Math.min(1, gd.r * view.u / 22) : 0
                        }
                        // its shadow
                        MultiEffect {
                            readonly property var sd: title.td ? title.td.shadow : null
                            x: letters.x + (sd ? sd.dx * view.u : 0)
                            y: letters.y + (sd ? sd.dy * view.u : 0)
                            width: letters.width
                            height: letters.height
                            source: letters
                            visible: !!sd && sd.o > 0
                            opacity: sd ? sd.o : 0
                            colorization: 1
                            colorizationColor: sd ? sd.c : "black"
                            autoPaddingEnabled: false
                            blurEnabled: !title.pixelFont
                            blurMax: 8
                            blur: 0.25
                        }
                        // the letters' colours, top to bottom
                        Item {
                            id: fill
                            readonly property var fd: title.td ? title.td.fill : ["#ffffff", "#ffffff"]
                            x: letters.x
                            y: letters.y
                            width: letters.width
                            height: letters.height
                            visible: false
                            layer.enabled: true
                            Rectangle {
                                width: parent.width
                                height: title.pad + title.px * 0.2
                                color: fill.fd[0]
                            }
                            Rectangle {
                                y: title.pad + title.px * 0.2
                                width: parent.width
                                height: title.px * 0.8
                                gradient: Gradient {
                                    GradientStop { position: 0; color: fill.fd[0] }
                                    GradientStop { position: fill.fd.length > 2 ? 1 / (fill.fd.length - 1) : 1; color: fill.fd[1] }
                                    GradientStop { position: fill.fd.length > 3 ? 2 / 3 : 1; color: fill.fd[Math.min(2, fill.fd.length - 1)] }
                                    GradientStop { position: 1; color: fill.fd[fill.fd.length - 1] }
                                }
                            }
                            Rectangle {
                                y: title.pad + title.px
                                width: parent.width
                                height: parent.height - y
                                color: fill.fd[fill.fd.length - 1]
                            }
                        }
                        MultiEffect {
                            x: letters.x
                            y: letters.y
                            width: letters.width
                            height: letters.height
                            source: fill
                            maskEnabled: true
                            maskSource: letters
                            // a letter's own opacity through the mask (the default makes any of it whole), as the page's
                            // canvas draws it
                            maskThresholdMin: 0.5
                            maskSpreadAtMin: 1
                        }
                    }
                }
            }

            Pieces { list: view.frame ? view.frame.gfront : []; u: view.u; url: view.artUrl; pixelArt: view.pixelArt; quick: view.quick }
        }

        Pieces { list: view.frame ? view.frame.front : []; u: view.u; url: view.artUrl; pixelArt: view.pixelArt; quick: view.quick }
    }

    Rectangle {
        anchors.fill: parent
        color: view.frame ? view.frame.flash.c : "white"
        opacity: view.frame ? view.frame.flash.o : 0
        visible: opacity > 0.001
    }
}
