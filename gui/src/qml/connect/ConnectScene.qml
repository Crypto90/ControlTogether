pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import QtQuick.Effects

import "../controls" as C

// The screen while a session starts: this app on the left, what it connects to on the right, a
// line of light between them that carries pulses across, and below what happens now. The same
// scene while a console is woken or sleeps, while joining a friend (their game's picture far
// behind, blurred), with the controller only, and when it did not work.
//
// Drawn from `t` (seconds) alone, so that filmshot can film it (scripts/connect/stage.qml); the
// stream view drives `t` while the scene is on screen. Cheap while the stream's renderer starts:
// blurs only on what stands still (each is drawn once), the rest moves, fades and scales.
Item {
    id: s
    property real t: 0
    /**
     * "connecting", "starting" (connected, the picture comes), "joining" (a friend let us in, the
     * picture comes), "waking", "asleep" (a console sleeps, the room stays), "controller" (no
     * picture on this computer), "failed".
     */
    property string mode: "connecting"
    /** ps5, ps4, a game computer's kind (steammachine, steamdeck, minipc, tower, laptop, macbook, macmini), or screen. */
    property string device: "ps5"
    property string title: ""
    property string subtitle: ""
    /** Failed: the technical reason, small and quiet under the subtitle, for whoever helps. */
    property string detail: ""
    /** The steps below the title, and which one is now (those before are done). */
    property var steps: []
    property int step: 0
    /** [{keys: ["⌘", "O"], label: "Stream menu"}] */
    property var hints: []
    /** An amber note above the hints, or "". */
    property string note: ""
    /** Joining: the game's picture (Sony's image server), far behind and blurred; "" for none. */
    property url cover: ""
    /** Joining: the host's name, for their initial on the device. */
    property string hostName: ""
    property string family: jakarta.font.family
    /** "failed": what the button says; it sends actionClicked(). */
    property string action: ""
    /** No travelling pulses and nothing drifting, only a gentle breathing (less motion wanted). */
    property bool calm: false

    signal actionClicked()

    /** One step of the layout; everything is laid out in these, relative to the window. */
    readonly property real u: Math.min(width / 960, height / 540)
    /** The same for words and what holds them: never so small that it cannot be read. */
    readonly property real tu: Math.max(u, 0.95)

    readonly property color ground: C.Theme.ground
    readonly property color card: C.Theme.card
    readonly property color brandFrom: C.Theme.brandFrom
    readonly property color brandTo: C.Theme.brandTo
    readonly property color cyan: C.Theme.focus
    readonly property bool failed: mode === "failed"
    readonly property bool waking: mode === "waking"
    readonly property bool asleep: mode === "asleep"
    readonly property bool starting: mode === "starting"
    readonly property bool joining: mode === "joining"
    readonly property bool controllerOnly: mode === "controller"
    /** The console does not answer yet: dimmed, with a moon on it. */
    readonly property bool resting: waking || asleep
    /** Pulses travel along the line. */
    readonly property bool pulsing: !failed && !starting && !asleep && !calm
    /** Seconds a pulse takes across. */
    readonly property real period: waking ? 2.8 : starting ? 1.0 : controllerOnly ? 2.4 : 1.6
    /** The time for what drifts: standing still when calm. */
    readonly property real mt: calm ? 0 : t
    /** Where the two pulses are along the line now (see pulseAt). */
    readonly property real p0: pulseAt(0)
    readonly property real p1: pulseAt(1)

    readonly property string deviceFile: device === "ps5" || device === "ps4" ? "console-" + device
        : device === "screen" ? "pc-screen"
        : ["steamdeck", "steammachine", "minipc", "tower", "laptop", "macbook", "macmini"].indexOf(device) >= 0 ? "gc-" + device
        : "gc-tower"

    function rnd(i, k) { const x = Math.sin(i * 127.1 + k * 311.7) * 43758.5453; return x - Math.floor(x); }
    function frac(x) { return x - Math.floor(x); }
    function clamp01(x) { return Math.max(0, Math.min(1, x)); }
    function col(c) { return Qt.lighter(c, 1.0); }
    function mix(a, b, f) { const x = col(a), y = col(b); return Qt.rgba(x.r + (y.r - x.r) * f, x.g + (y.g - x.g) * f, x.b + (y.b - x.b) * f, 1); }
    function alpha(c, a) { const x = col(c); return Qt.rgba(x.r, x.g, x.b, a); }
    /** Where pulse k of two is along the line, from a little before 0 to a little after 1. */
    function pulseAt(k) { return frac(t / period + k / 2) * 1.15 - 0.075; }
    /** How lit the dot at `f` along the line is now, 0 to 1. */
    function dotLit(f) {
        if (failed)
            return 0;
        if (starting)
            return calm ? 0.8 : 0.55 + 0.45 * (0.5 + 0.5 * Math.sin(t * 5 - f * 9));
        if (asleep)
            return 0.10 + 0.10 * (0.5 + 0.5 * Math.sin(t * 2 * Math.PI / 4.5 - f * 3));
        if (calm)
            return 0.30 + 0.22 * (0.5 + 0.5 * Math.sin(t * 2 * Math.PI / 3.2));
        const d0 = f - p0, d1 = f - p1, w = 2 * 0.055 * 0.055;
        return Math.min(1, Math.exp(-(d0 * d0) / w) + Math.exp(-(d1 * d1) / w)) * (waking ? 0.7 : 1);
    }

    clip: true

    FontLoader {
        id: jakarta
        source: "qrc:/fonts/PlusJakartaSans.ttf"
    }

    // ------------------------------------------------------------ the ground

    Rectangle {
        anchors.fill: parent
        color: s.ground
    }

    // A friend's game, far behind and blurred: blurred once, the picture then only drifts
    Item {
        id: coverLayer
        anchors.fill: parent
        visible: s.cover.toString().length > 0 && coverImage.status === Image.Ready
        opacity: 0.34
        scale: 1.08 + 0.02 * Math.sin(s.mt * 2 * Math.PI / 21)
        layer.enabled: visible

        Image {
            id: coverImage
            anchors.fill: parent
            source: s.cover
            visible: false
            fillMode: Image.PreserveAspectCrop
            sourceSize.width: 480
            asynchronous: true
        }
        MultiEffect {
            anchors.fill: parent
            source: coverImage
            blurEnabled: true
            blur: 1.0
            blurMax: 64
            saturation: -0.2
        }
    }

    // A soft light of one colour: a disc whose gradient stays as it is, moved about as a whole
    component Glow: Shape {
        id: g
        property color tint
        property real r
        property real cx
        property real cy
        x: cx - r
        y: cy - r
        width: 2 * r
        height: 2 * r
        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient {
                centerX: g.r; centerY: g.r; centerRadius: g.r
                focalX: g.r; focalY: g.r
                GradientStop { position: 0; color: g.tint }
                GradientStop { position: 0.55; color: s.alpha(g.tint, g.tint.a * 0.35) }
                GradientStop { position: 1; color: "transparent" }
            }
            startX: 0; startY: 0
            PathLine { x: g.width; y: 0 }
            PathLine { x: g.width; y: g.height }
            PathLine { x: 0; y: g.height }
            PathLine { x: 0; y: 0 }
        }
    }

    // Two glows of the app's colours, slowly going round
    Glow {
        tint: s.alpha(s.failed ? "#6b4a8f" : s.brandFrom, s.failed ? 0.22 : s.resting ? 0.26 : 0.34)
        r: s.width * 0.55
        cx: s.width * (0.30 + 0.05 * Math.sin(s.mt * 2 * Math.PI / 17))
        cy: s.height * (0.36 + 0.06 * Math.cos(s.mt * 2 * Math.PI / 19))
    }
    Glow {
        tint: s.alpha(s.failed ? C.Theme.bad : s.brandTo, s.failed ? 0.12 : s.resting ? 0.14 : 0.20)
        r: s.width * 0.48
        cx: s.width * (0.74 + 0.05 * Math.cos(s.mt * 2 * Math.PI / 23))
        cy: s.height * (0.62 + 0.05 * Math.sin(s.mt * 2 * Math.PI / 13))
    }
    // and the light the device stands in
    Glow {
        visible: !s.failed
        tint: s.alpha(s.cyan, s.starting ? 0.13 : s.resting ? 0.035 : 0.06)
        r: 240 * s.u
        cx: deviceEnd.x + deviceEnd.width / 2
        cy: deviceEnd.y + deviceEnd.height / 2
    }

    // Dust in the light, rising slowly
    Repeater {
        model: 64
        Rectangle {
            required property int index
            readonly property real r1: s.rnd(index, 1)
            readonly property real r2: s.rnd(index, 2)
            readonly property real speed: 0.010 + 0.018 * s.rnd(index, 3)
            readonly property real r6: 0.8 + s.rnd(index, 6)
            readonly property real size: (1 + 1.8 * s.rnd(index, 4)) * s.u
            width: size; height: size; radius: size / 2
            color: s.rnd(index, 5) > 0.7 ? "#ddd0ff" : "white"
            x: r1 * s.width + 14 * s.u * Math.sin(s.mt * 0.3 + index)
            y: s.frac(r2 - s.mt * speed) * (s.height + 20) - 10
            opacity: (0.10 + 0.32 * (0.5 + 0.5 * Math.sin(s.mt * r6 + index * 1.7))) * (s.failed ? 0.5 : 1)
        }
    }

    // Darker at the edges
    Shape {
        anchors.fill: parent
        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient {
                centerX: s.width / 2; centerY: s.height * 0.46; centerRadius: s.width * 0.72
                focalX: centerX; focalY: centerY
                GradientStop { position: 0.45; color: "transparent" }
                GradientStop { position: 1; color: s.alpha(s.ground, 0.85) }
            }
            startX: 0; startY: 0
            PathLine { x: s.width; y: 0 }
            PathLine { x: s.width; y: s.height }
            PathLine { x: 0; y: s.height }
            PathLine { x: 0; y: 0 }
        }
    }

    // ------------------------------------------------------------ the two ends and the line

    readonly property real midY: height * 0.36
    readonly property real gap: 236 * u

    // This app; with the controller only, the controller that goes across
    Item {
        id: appEnd
        width: 112 * s.u; height: width
        x: s.width / 2 - s.gap - width / 2
        y: s.midY - height / 2 + 3 * s.u * Math.sin(s.mt * 2 * Math.PI / 4.2)

        // the app icon's own corner (204 of its 896)
        readonly property real corner: width * 0.2277

        // its ring of the app's two colours, close around the icon
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3 * s.u
            radius: appEnd.corner + 3 * s.u
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: s.brandFrom }
                GradientStop { position: 1; color: s.brandTo }
            }
            opacity: s.failed ? 0.35 : 0.9
        }
        Rectangle {
            anchors.fill: parent
            radius: appEnd.corner
            color: s.card
        }
        // the icon is its own tile: it fills the ring
        Image {
            anchors.fill: parent
            visible: !s.controllerOnly
            sourceSize: Qt.size(512, 512)
            smooth: true
            mipmap: true
            source: "qrc:/icons/ui/app-icon.svg"
        }
        Image {
            anchors.centerIn: parent
            visible: s.controllerOnly
            width: 56 * s.u; height: width
            sourceSize: Qt.size(128, 128)
            source: "qrc:/icons/ui/gamepad.svg"
        }
    }

    // What it connects to
    Item {
        id: deviceEnd
        width: 250 * s.u; height: 150 * s.u
        x: s.width / 2 + s.gap - width / 2
        y: s.midY - height / 2

        // the light it stands in: a soft disc under it, and its reflection on the floor (both
        // blurred once: they only fade)
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 1.18; height: width; radius: width / 2
            opacity: s.failed ? 0.35 : s.resting ? 0.6 : 0.9 + 0.1 * Math.sin(s.mt * 2 * Math.PI / 2.4)
            gradient: Gradient {
                GradientStop { position: 0.0; color: s.alpha("#5b3fb0", 0.0) }
                GradientStop { position: 0.5; color: s.alpha(s.failed ? "#3a3350" : s.starting ? "#3fa7d6" : "#6d4bd1", 0.28) }
                GradientStop { position: 1.0; color: s.alpha("#5b3fb0", 0.0) }
            }
            layer.enabled: true
            layer.effect: MultiEffect { blurEnabled: true; blur: 1.0; blurMax: 64 }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height / 2 + deviceImage.paintedHeight / 2 + 10 * s.u
            width: deviceImage.paintedWidth * 0.92; height: 12 * s.u; radius: height / 2
            color: s.alpha(s.failed ? "#3a3350" : s.starting ? s.cyan : "#8c6bff", s.failed ? 0.25 : s.resting ? 0.3 : 0.45)
            layer.enabled: true
            layer.effect: MultiEffect { blurEnabled: true; blur: 1.0; blurMax: 32 }
        }
        // a quiet ring each time a pulse arrives
        Repeater {
            model: 2
            Rectangle {
                required property int index
                readonly property real age: s.frac(s.frac(s.t / s.period + index / 2) - 0.9348) / 0.6
                visible: s.pulsing && age < 1
                anchors.centerIn: parent
                width: deviceEnd.width * (0.5 + 0.42 * age); height: width
                radius: width / 2
                color: "transparent"
                border.width: Math.max(1, 1.3 * s.u * (1 - age))
                border.color: s.alpha("#c4b5fd", (1 - age) * (s.waking ? 0.10 : 0.18))
            }
        }
        // The drawing with its edge in the light, so that a black console stands out of the dark:
        // one picture, made once for each state, that floats and fades
        Item {
            id: deviceLit
            anchors.fill: parent
            anchors.margins: -32 * s.u
            opacity: s.failed ? 0.45 : s.resting ? 0.5 + (s.waking ? 0.25 * (0.5 + 0.5 * Math.sin(s.t * 2 * Math.PI / 2.8)) : 0) : 1
            transform: Translate { y: -4 * s.u * Math.sin(s.mt * 2 * Math.PI / 4.2 + 1.3) }
            layer.enabled: true

            Image {
                id: deviceImage
                anchors.centerIn: parent
                width: deviceEnd.width * 0.86; height: deviceEnd.height * 0.8
                fillMode: Image.PreserveAspectFit
                sourceSize.width: 600
                source: "qrc:/icons/" + s.deviceFile + ".svg"
                visible: false
            }
            MultiEffect {
                anchors.fill: deviceImage
                source: deviceImage
                shadowEnabled: true
                shadowColor: s.failed ? "#4a4360" : s.starting ? "#7fe9ff" : "#b99cff"
                shadowBlur: 0.55
                shadowOpacity: s.failed ? 0.5 : s.resting ? 0.75 : 0.95
                shadowHorizontalOffset: 0
                shadowVerticalOffset: 0
                shadowScale: 1.02
            }
        }
        // Waking or asleep: a moon on it; joining: whose it is
        Rectangle {
            visible: s.resting || (s.joining && s.hostName.length > 0)
            width: 40 * s.u; height: width; radius: width / 2
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.rightMargin: 8 * s.u
            color: s.joining ? "transparent" : s.card
            border.color: s.alpha("white", 0.16)
            gradient: s.joining ? hostGradient : null
            Gradient {
                id: hostGradient
                GradientStop { position: 0; color: "#22d3ee" }
                GradientStop { position: 1; color: "#6366f1" }
            }
            Image {
                visible: s.resting
                anchors.centerIn: parent
                width: 20 * s.u; height: width
                sourceSize: Qt.size(64, 64)
                source: "qrc:/icons/ui/moon.svg"
            }
            Text {
                visible: s.joining
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: s.hostName.length ? s.hostName[0].toUpperCase() : ""
                color: "white"
                font.family: s.family
                font.pixelSize: 19 * s.u
                font.weight: Font.ExtraBold
            }
        }
    }

    // The line of light: dots along an arc, lit by the pulses going across. It starts beside this
    // app's card and ends where the device's drawing starts.
    readonly property real ax: appEnd.x + appEnd.width + 22 * u
    readonly property real bx: deviceEnd.x + deviceEnd.width / 2 - deviceImage.paintedWidth / 2 - 14 * u
    readonly property real lift: 56 * u
    function linePoint(f) {
        const cxp = (ax + bx) / 2, cyp = midY - lift;
        const a = (1 - f) * (1 - f), b = 2 * (1 - f) * f, c = f * f;
        return Qt.point(a * ax + b * cxp + c * bx, a * midY + b * cyp + c * midY);
    }
    Repeater {
        model: 27
        Item {
            id: dot
            required property int index
            readonly property real f: index / 26
            readonly property point p: s.linePoint(f)
            // the gap where it broke
            readonly property bool broken: s.failed && Math.abs(f - 0.5) < 0.09
            readonly property real lit: s.dotLit(f)
            readonly property real d: (3.4 + 2.6 * lit) * s.u
            visible: !broken
            x: p.x; y: p.y

            Rectangle {
                x: -dot.d / 2; y: -dot.d / 2
                width: dot.d; height: dot.d; radius: dot.d / 2
                color: s.failed ? "#5b5677" : s.mix(s.brandFrom, s.cyan, dot.f)
                opacity: s.failed ? 0.7 : 0.22 + 0.78 * dot.lit
                // whiter where the light is
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "white"
                    opacity: dot.lit * 0.35
                    visible: opacity > 0.01
                }
            }
        }
    }
    // the head of each pulse, a soft light that goes from purple to cyan on the way
    component Blob: Shape {
        id: b
        property color tint
        property real r: 22 * s.u
        x: -r; y: -r
        width: 2 * r; height: 2 * r
        ShapePath {
            strokeWidth: -1
            fillGradient: RadialGradient {
                centerX: b.r; centerY: b.r; centerRadius: b.r
                focalX: b.r; focalY: b.r
                GradientStop { position: 0; color: s.alpha(b.tint, 0.85) }
                GradientStop { position: 0.4; color: s.alpha(b.tint, 0.32) }
                GradientStop { position: 1; color: "transparent" }
            }
            startX: 0; startY: 0
            PathLine { x: b.width; y: 0 }
            PathLine { x: b.width; y: b.height }
            PathLine { x: 0; y: b.height }
            PathLine { x: 0; y: 0 }
        }
    }
    Repeater {
        model: 2
        Item {
            id: head
            required property int index
            readonly property real f: index === 0 ? s.p0 : s.p1
            readonly property point p: s.linePoint(s.clamp01(f))
            visible: s.pulsing && f > 0 && f < 1
            x: p.x; y: p.y
            opacity: (s.waking ? 0.25 : 0.5) * Math.sin(Math.PI * s.clamp01(f))
            Blob { tint: s.brandFrom; opacity: 1 - head.f }
            Blob { tint: s.cyan; opacity: head.f }
        }
    }
    // where it broke
    Rectangle {
        visible: s.failed
        readonly property point p: s.linePoint(0.5)
        width: 34 * s.u; height: width; radius: width / 2
        x: p.x - width / 2; y: p.y - height / 2
        color: s.alpha(C.Theme.bad, 0.16)
        border.color: s.alpha(C.Theme.bad, 0.6)
        border.width: Math.max(1, 1.2 * s.u)
        Image {
            anchors.centerIn: parent
            width: 16 * s.u; height: width
            sourceSize: Qt.size(48, 48)
            source: "qrc:/icons/ui/close.svg"
        }
    }

    // ------------------------------------------------------------ what happens now

    Column {
        id: words
        anchors.horizontalCenter: parent.horizontalCenter
        // Under the two ends, and never into the note and the keys at the foot
        y: Math.max(deviceEnd.y + deviceEnd.height + 8 * s.u, Math.min(s.height * 0.565, foot.y - 16 * s.tu - height))
        width: Math.min(s.width - 32, 720 * s.tu)
        spacing: 8 * s.tu

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: s.title
            color: C.Theme.text
            font.family: s.family
            font.pixelSize: 30 * s.tu
            font.weight: Font.ExtraBold
            font.letterSpacing: -0.3 * s.tu
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: text.length > 0
            textFormat: Text.PlainText
            text: s.subtitle
            color: C.Theme.textSoft
            font.family: s.family
            font.pixelSize: 15 * s.tu
            font.weight: Font.DemiBold
            lineHeight: 1.15
            wrapMode: Text.WordWrap
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: s.failed && text.length > 0
            textFormat: Text.PlainText
            text: s.detail
            color: C.Theme.textDim
            font.family: s.family
            font.pixelSize: 12 * s.tu
            wrapMode: Text.WordWrap
        }

        Item { width: 1; height: 8 * s.tu; visible: s.steps.length > 0 }

        // The steps: done ones green, this one breathing, the next ones quiet
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 14 * s.tu
            visible: s.steps.length > 0
            Repeater {
                model: s.steps
                Row {
                    id: stepRow
                    required property int index
                    required property var modelData
                    readonly property bool done: index < s.step
                    readonly property bool now: index === s.step
                    spacing: 8 * s.tu
                    Rectangle {
                        visible: stepRow.index > 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: 26 * s.tu; height: Math.max(1, 1.2 * s.tu)
                        color: s.alpha("white", stepRow.done || stepRow.now ? 0.30 : 0.12)
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 16 * s.tu; height: width; radius: width / 2
                        color: stepRow.done ? C.Theme.good : stepRow.now ? s.brandFrom : "transparent"
                        border.width: stepRow.done || stepRow.now ? 0 : 1.4 * s.tu
                        border.color: s.alpha("white", 0.25)
                        scale: stepRow.now && !s.calm ? 1 + 0.12 * Math.sin(s.t * 2 * Math.PI / 1.2) : 1
                        Rectangle {
                            visible: stepRow.now && !s.calm
                            anchors.centerIn: parent
                            width: parent.width * (1.6 + 0.5 * s.frac(s.t / 1.2)); height: width; radius: width / 2
                            color: "transparent"
                            border.width: 1.2 * s.tu
                            border.color: s.alpha(s.brandFrom, 0.6 * (1 - s.frac(s.t / 1.2)))
                        }
                        Image {
                            visible: stepRow.done
                            anchors.centerIn: parent
                            width: 10 * s.tu; height: width
                            sourceSize: Qt.size(32, 32)
                            source: "qrc:/icons/ui/check.svg"
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        text: stepRow.modelData
                        color: stepRow.now ? C.Theme.text : stepRow.done ? C.Theme.textSoft : C.Theme.textDim
                        font.family: s.family
                        font.pixelSize: 13 * s.tu
                        font.weight: stepRow.now ? Font.Bold : Font.DemiBold
                    }
                }
            }
        }

        // When it did not work: the way back
        Item { width: 1; height: 10 * s.tu; visible: s.action.length > 0 }
        Rectangle {
            visible: s.action.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            width: backRow.implicitWidth + 36 * s.tu; height: 44 * s.tu
            radius: height / 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: C.Theme.buttonFrom }
                GradientStop { position: 1; color: C.Theme.buttonTo }
            }
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: "white"
                opacity: backArea.pressed ? 0.16 : backArea.containsMouse ? 0.08 : 0
            }
            Row {
                id: backRow
                anchors.centerIn: parent
                spacing: 10 * s.tu
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: s.action
                    color: "white"
                    font.family: s.family
                    font.pixelSize: 15 * s.tu
                    font.weight: Font.ExtraBold
                }
                Keycap { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Enter"); light: true }
            }
            MouseArea {
                id: backArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: s.actionClicked()
            }
        }
    }

    // ------------------------------------------------------------ at the foot: a note and the keys

    component Keycap: Rectangle {
        property alias text: capText.text
        property bool light: false
        implicitWidth: Math.max(24 * s.tu, capText.implicitWidth + 14 * s.tu)
        implicitHeight: 24 * s.tu
        width: implicitWidth; height: implicitHeight
        radius: 7 * s.tu
        color: light ? s.alpha("white", 0.18) : C.Theme.raised
        border.color: s.alpha("white", light ? 0.30 : 0.16)
        border.width: 1
        // its lower edge, a little darker: a key, not a button
        Rectangle {
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            anchors.margins: 1
            height: 3 * s.tu
            radius: parent.radius
            color: s.alpha("black", parent.light ? 0.12 : 0.30)
        }
        Text {
            id: capText
            textFormat: Text.PlainText
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -1 * s.tu
            color: "white"
            font.family: s.family
            font.pixelSize: 12 * s.tu
            font.weight: Font.Bold
        }
    }

    Column {
        id: foot
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(16, 30 * s.u)
        spacing: 14 * s.tu

        Rectangle {
            visible: s.note.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            width: noteRow.implicitWidth + 26 * s.tu; height: 32 * s.tu
            radius: height / 2
            color: s.alpha(C.Theme.wait, 0.12)
            border.color: s.alpha(C.Theme.wait, 0.45)
            Row {
                id: noteRow
                anchors.centerIn: parent
                spacing: 8 * s.tu
                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 15 * s.tu; height: width
                    sourceSize: Qt.size(48, 48)
                    source: "qrc:/icons/ui/speaker-off.svg"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: s.note
                    color: "#fde2a8"
                    font.family: s.family
                    font.pixelSize: 13 * s.tu
                    font.weight: Font.Bold
                }
            }
        }

        // The keys: a row while they fit, one under the other where they do not
        Flow {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitHintsWidth, s.width - 32)
            readonly property real implicitHintsWidth: {
                let w = 0;
                for (let i = 0; i < hintRepeater.count; ++i) {
                    const item = hintRepeater.itemAt(i);
                    if (item)
                        w += item.implicitWidth + (i > 0 ? spacing : 0);
                }
                return w;
            }
            spacing: 26 * s.tu
            Repeater {
                id: hintRepeater
                model: s.hints
                Row {
                    id: hintRow
                    required property var modelData
                    spacing: 5 * s.tu
                    Repeater {
                        model: hintRow.modelData.keys
                        Keycap { required property string modelData; text: modelData }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 4 * s.tu
                        textFormat: Text.PlainText
                        text: hintRow.modelData.label
                        color: C.Theme.textSoft
                        font.family: s.family
                        font.pixelSize: 13 * s.tu
                        font.weight: Font.DemiBold
                    }
                }
            }
        }
    }
}
