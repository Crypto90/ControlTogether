import QtQuick
import QtQuick.Effects
import QtQuick.Shapes

import org.streetpea.chiaking

import "../controls" as C
import "AlertMotion.js" as M

// The alert on top of the stream (Chiaki.alerts.current), 1920 x 1080 like the scenes, at
// the top centre with "N more coming up" under it. An alert with something to read (a
// resub's or a cheer's message, a reward's text) is the wide card of the design "Alert on
// stream"; every other one is its kind's own card of "All alerts", with its emblem and
// colour. The same cards are the OBS page /alerts (res/overlay/alerts.js). Names and
// messages come from viewers: plain text only.
//
// A look dresses them (docs/stream-scenes.md, "Alerts in a look"; Chiaki.alerts.style): the
// card's colours, how it comes and goes, and what flies around it. How they move is
// AlertMotion.js, the very script the OBS page moves its cards with: everything is worked
// out from the time since the card came, so that both look and move the same.
Item {
    id: root
    width: 1920
    height: 1080

    /** The alert drawn: the one up, or the one going. A new one comes once it has gone. */
    property var a: ({})
    property var waitingAlert: null
    /** "in" (coming, then up), "out" (going) or "" (none), since phaseAt; up since `since`. */
    property string phase: ""
    property real phaseAt: 0
    property real since: 0
    /** The clock, in ms; it runs while a card is drawn. */
    property real clock: 0
    /** False: holds still at `clock`, as set from outside (for still pictures of a moment). */
    property bool moving: true
    readonly property bool up: !!a.kind

    /** How the cards look and move: the look's, or the app's own (LiveAlerts style). */
    readonly property var style: Chiaki.alerts ? (Chiaki.alerts.style || ({})) : ({})
    readonly property var cardColors: style.card || ({})
    readonly property string entrance: style.entrance || "slide"
    readonly property real speed: style.speed || 1
    readonly property string particleKind: style.particles || "sparkles"
    readonly property var particleColors: style.particleColors && style.particleColors.length ? style.particleColors : ["#ffffff"]
    readonly property var halo: M.halo(style.glow === undefined ? 0.5 : style.glow)
    function cardColor(name, fallback) {
        return cardColors[name] || fallback;
    }
    function cardList(name, i, fallback) {
        return cardColors[name] && cardColors[name][i] ? cardColors[name][i] : fallback;
    }
    readonly property color panel: cardColor("panel", "#120f27")
    readonly property color bubble: cardColor("bubble", "#2a2350")
    readonly property color bubbleTint: cardColor("bubbleTint", "#3a2f2a")
    readonly property color faceA: cardColor("faceA", "#3a2a7a")
    readonly property color faceB: cardColor("faceB", "#1a1436")
    readonly property color emblemA: cardColor("emblemA", "#1d1838")
    readonly property color cardInk: cardColor("ink", "#f3f1ff")
    readonly property color letter: cardColor("letter", "#efe7ff")
    readonly property color body: cardColor("body", "#cfc9ec")
    readonly property color soft: cardColor("soft", "#b9b4d6")
    readonly property color moreInk: cardColor("moreInk", "#e7e4fa")
    readonly property color shade: cardColor("shade", "#080614")
    readonly property color times: cardColor("times", "#f0469b")
    /** The count chip's text: white without a look, else whatever reads on its ground (LiveAlerts). */
    readonly property color timesInk: cardColor("timesInk", "#ffffff")
    readonly property color ring: cardColor("ring", "#a77bff")
    readonly property color frame0: cardList("frame", 0, "#00f2ff")
    readonly property color frame1: cardList("frame", 1, "#8c52ff")
    readonly property color frame2: cardList("frame", 2, "#f0469b")
    readonly property color frame3: cardList("frame", 3, "#f5b942")
    readonly property color timebar0: cardList("timebar", 0, "#00f2ff")
    readonly property color timebar1: cardList("timebar", 1, "#8c52ff")
    readonly property color timebar2: cardList("timebar", 2, "#f0469b")
    readonly property color grad0: cardList("grad", 0, "#a77bff")
    readonly property color grad1: cardList("grad", 1, "#f0469b")

    /** The line the typewriter writes, and how much of it shows now. */
    readonly property string mainText: engine ? M.skinMain(a) : M.mainText(a)
    readonly property int mainLength: M.textLength(mainText)
    /** The card now (AlertMotion.js, card()): where, how turned, how much of it shows. */
    readonly property var cs: {
        const ms = clock - phaseAt;
        const c = M.card(entrance, ms, phase === "out", speed, mainLength);
        // The big ones shake once they are there, if the look wants it
        if (phase === "in" && style.shake && M.shakes(a)) {
            const k = M.shake(ms - M.inMs(entrance, speed, mainLength), speed);
            c.x += k.x;
            c.r += k.r;
        }
        return c;
    }
    readonly property string shownMain: M.typedText(mainText, cs.typed, cs.caret)
    /** What is behind the card fades in and out with it, as the sparkles always did. */
    readonly property real fade: phase === "out" ? 1 - M.seg(clock - phaseAt, 0, 220 / speed) : M.seg(clock - since, 0, 220 / speed)

    function tick() {
        if (moving)
            clock = Date.now();
    }
    /** The alert the app shows now: comes, stays (anew with what changed) or goes. */
    function receive(next) {
        const n = next || ({});
        if (!n.kind) {
            waitingAlert = null;
            if (up && phase !== "out")
                leave();
            return;
        }
        if (up && a.id === n.id && phase !== "out") {
            a = n;
            return;
        }
        if (up) {
            waitingAlert = n;
            if (phase !== "out")
                leave();
            return;
        }
        come(n);
    }
    function come(n) {
        tick();
        a = n;
        phase = "in";
        phaseAt = clock;
        since = clock;
    }
    function leave() {
        tick();
        phase = "out";
        phaseAt = clock;
    }
    function advance() {
        tick();
        if (phase === "out" && clock - phaseAt >= M.outMs(entrance, speed)) {
            a = ({});
            phase = "";
            if (waitingAlert) {
                const n = waitingAlert;
                waitingAlert = null;
                come(n);
            }
        }
    }
    onClockChanged: if (!moving) advance()

    Connections {
        target: Chiaki.alerts
        function onCurrentChanged() {
            root.receive(Chiaki.alerts.current);
        }
    }
    Component.onCompleted: receive(Chiaki.alerts ? Chiaki.alerts.current : ({}))

    /** Nothing moves any more (the app's own sparkles, the card up): the clock rests until something changes. */
    readonly property bool still: phase === "in" && !M.skinMoves(style, a) && M.still(entrance, particleKind, clock - phaseAt, speed, mainLength)

    // ---- a look's skin (AlertMotion.js, skinLayout()): the card drawn from primitives at their places
    readonly property bool engine: up && !!(style.skin && style.skin.on)
    readonly property var lay: engine ? M.skinLayout(a, style, Chiaki.alerts ? Chiaki.alerts.waiting : 0, Chiaki.alerts ? Chiaki.alerts.next : []) : null
    /** The big kinds of the skin are drawn larger, from the card's top edge; never past the alerts' 620 px. */
    readonly property real big: M.fitScale(style, a, lay ? lay.h : 0)
    readonly property var skin: style.skin || ({})
    readonly property var backdropStyle: skin.backdrop || ({})
    readonly property string backdropType: engine && backdropStyle.type && backdropStyle.type !== "none"
                                           && (!backdropStyle.kinds || !backdropStyle.kinds.length || backdropStyle.kinds.indexOf(a.kind) >= 0) ? backdropStyle.type : ""
    readonly property var bd: M.backdrop(backdropType, clock - since)
    function srcOf(src) {
        return src.indexOf("skin:") === 0 ? (skin.base || "") + src.slice(5) : "qrc:/twitch/" + src.slice(4) + ".svg";
    }
    function rgbaOf(hex, alpha) {
        const c = Qt.color(hex || "#000000");
        return Qt.rgba(c.r, c.g, c.b, alpha);
    }
    /** Rows of 1 px every `gap` px, as one path. */
    function linesPath(w, h, gap) {
        let d = "";
        for (let y = 0; y < h; y += gap)
            d += "M0 " + y + " h" + w + " v1 h" + (-w) + " Z ";
        return d || "M0 0";
    }

    FrameAnimation {
        running: root.moving && (root.up || !!root.waitingAlert) && !root.still
        onTriggered: root.advance()
    }
    readonly property color c1: a.color || "#8c52ff"
    readonly property color c2: a.color2 || "#f0469b"
    readonly property color ink: a.ink || "#d8c6ff"
    readonly property string face: a.face || "initial"
    /** The wide card ("Alert on stream"), or the kind's own card ("All alerts"). */
    readonly property bool wide: !!a.wide

    FontLoader {
        id: jakarta
        source: "qrc:/fonts/PlusJakartaSans.ttf"
    }
    readonly property string family: jakarta.status === FontLoader.Ready ? jakarta.font.family : ""

    function alpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a);
    }

    component T: Text {
        color: root.cardInk
        font.family: root.family
        font.weight: Font.ExtraBold
        textFormat: Text.PlainText
        elide: Text.ElideRight
        maximumLineCount: 1
    }

    // ---- the skin's primitives (see AlertMotion.js, skinLayout()); each takes its item from the Loader
    component SkinLine: Text {
        property var it: ({})
        width: it.w
        height: it.h
        font.family: it.font === "skin" && root.skin.fontFamily ? root.skin.fontFamily : root.family
        font.pixelSize: it.s || 20
        font.weight: it.weight || 700
        font.italic: !!it.italic
        font.letterSpacing: it.tracking || 0
        lineHeight: it.lh || 24
        lineHeightMode: Text.FixedHeight
        textFormat: Text.PlainText
        wrapMode: (it.lines || 1) > 1 ? Text.Wrap : Text.NoWrap
        maximumLineCount: it.lines || 1
        // An amount is never cut (it was made to fit); names end in an ellipsis only as the last resort
        elide: it.number ? Text.ElideNone : Text.ElideRight
        horizontalAlignment: it.align === "center" ? Text.AlignHCenter : it.align === "right" ? Text.AlignRight : Text.AlignLeft
    }

    component SkinText: Item {
        id: st
        readonly property var it: parent ? parent.it : ({})
        readonly property string shown: it.main ? M.typedText(it.text, root.cs.typed, root.cs.caret) : (it.text || "")
        x: it.x
        y: it.y
        width: it.w
        height: it.h
        // Its shadow, its glow, its outline (16 copies around it), then its fill: as the OBS page's text-shadow
        SkinLine {
            visible: !!st.it.shadow
            it: st.it
            x: st.it.shadow ? st.it.shadow.x : 0
            y: st.it.shadow ? st.it.shadow.y : 0
            text: st.shown
            color: st.it.shadow ? root.rgbaOf(st.it.shadow.color, st.it.shadow.alpha) : "transparent"
            layer.enabled: visible && st.it.shadow.blur > 0
            layer.effect: MultiEffect { blurEnabled: true; blurMax: 32; blur: st.it.shadow ? Math.min(1, st.it.shadow.blur / 32) : 0 }
        }
        SkinLine {
            visible: !!st.it.glow
            it: st.it
            text: st.shown
            color: st.it.glow ? st.it.glow.color : "transparent"
            layer.enabled: visible
            layer.effect: MultiEffect { blurEnabled: true; blurMax: 32; blur: st.it.glow ? Math.min(1, st.it.glow.blur / 32) : 0; brightness: 0.15 }
        }
        Repeater {
            model: st.it.outline ? 16 : 0
            SkinLine {
                required property int index
                it: st.it
                x: Math.cos(index * Math.PI / 8) * st.it.outline.width
                y: Math.sin(index * Math.PI / 8) * st.it.outline.width
                text: st.shown
                color: st.it.outline.color
            }
        }
        SkinLine {
            id: fill
            visible: !st.it.grad
            it: st.it
            text: st.shown
            color: st.it.grad ? "transparent" : root.rgbaOf(st.it.color, st.it.a === undefined ? 1 : st.it.a)
        }
        // A gradient through its letters
        Rectangle {
            id: gradFill
            visible: false
            width: st.width
            height: st.height
            layer.enabled: !!st.it.grad
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: st.it.grad ? st.it.grad[0] : "white" }
                GradientStop { position: 1; color: st.it.grad ? st.it.grad[1] : "white" }
            }
        }
        SkinLine {
            id: gradMask
            visible: false
            it: st.it
            text: st.shown
            color: "white"
            layer.enabled: !!st.it.grad
        }
        MultiEffect {
            visible: !!st.it.grad
            width: st.width
            height: st.height
            source: gradFill
            maskEnabled: true
            maskSource: gradMask
        }
    }

    component SkinBox: Rectangle {
        id: sbox
        readonly property var it: parent ? parent.it : ({})
        readonly property var stops: it.grad ? it.grad.stops : [[0, it.fill, 1]]
        function stopAt(i) { return stops[Math.min(i, stops.length - 1)]; }
        x: it.x
        y: it.y
        width: it.w
        height: it.h
        radius: it.r || 0
        border.width: it.sw || 0
        border.color: it.sw ? root.rgbaOf(it.stroke, it.sa) : "transparent"
        gradient: Gradient {
            orientation: sbox.it.grad && sbox.it.grad.dir === "h" ? Gradient.Horizontal : Gradient.Vertical
            GradientStop { position: sbox.stopAt(0)[0]; color: root.rgbaOf(sbox.stopAt(0)[1], sbox.stopAt(0)[2] * sbox.it.a) }
            GradientStop { position: sbox.stopAt(1)[0]; color: root.rgbaOf(sbox.stopAt(1)[1], sbox.stopAt(1)[2] * sbox.it.a) }
            GradientStop { position: sbox.stopAt(2)[0]; color: root.rgbaOf(sbox.stopAt(2)[1], sbox.stopAt(2)[2] * sbox.it.a) }
            GradientStop { position: sbox.stopAt(3)[0]; color: root.rgbaOf(sbox.stopAt(3)[1], sbox.stopAt(3)[2] * sbox.it.a) }
        }
        layer.enabled: !!it.shadow
        layer.effect: MultiEffect {
            shadowEnabled: true
            blurMax: 64
            shadowBlur: sbox.it.shadow ? Math.min(1, sbox.it.shadow.blur / 64) : 0
            // MultiEffect's shadow is denser than the OBS page's box-shadow of the same blur
            shadowColor: sbox.it.shadow ? root.rgbaOf(sbox.it.shadow.color, sbox.it.shadow.a * 0.7) : "transparent"
            shadowVerticalOffset: sbox.it.shadow ? sbox.it.shadow.y : 0
        }
    }

    component SkinGlow: Glow {
        readonly property var it: parent ? parent.it : ({})
        x: it.x
        y: it.y - (it.w - it.h) / 2
        size: it.w
        squash: it.h / it.w
        color: root.rgbaOf(it.color, it.a)
    }

    component SkinNine: Item {
        id: nine
        readonly property var it: parent ? parent.it : ({})
        x: it.x
        y: it.y
        width: it.w
        height: it.h
        BorderImage {
            width: nine.width / nine.it.scale
            height: nine.height / nine.it.scale
            scale: nine.it.scale
            transformOrigin: Item.TopLeft
            source: root.srcOf(nine.it.src)
            cache: false
            smooth: true
            border.top: nine.it.slice[0]
            border.right: nine.it.slice[1]
            border.bottom: nine.it.slice[2]
            border.left: nine.it.slice[3]
            horizontalTileMode: nine.it.edges === "round" ? BorderImage.Round : BorderImage.Stretch
            verticalTileMode: nine.it.edges === "round" ? BorderImage.Round : BorderImage.Stretch
        }
    }

    component SkinTile: Item {
        id: tile
        readonly property var it: parent ? parent.it : ({})
        x: it.x
        y: it.y
        width: it.w
        height: it.h
        opacity: it.a
        Image {
            id: tiles
            anchors.fill: parent
            visible: !(tile.it.r > 0)
            fillMode: Image.Tile
            source: root.srcOf(tile.it.src)
            sourceSize: Qt.size(Math.max(1, Math.round(tile.it.tw)), Math.max(1, Math.round(tile.it.th)))
            cache: false
            layer.enabled: tile.it.r > 0
        }
        // Rounded, as the ground under it
        Rectangle {
            id: tileMask
            anchors.fill: parent
            radius: tile.it.r || 0
            visible: false
            layer.enabled: tile.it.r > 0
        }
        MultiEffect {
            visible: tile.it.r > 0
            anchors.fill: parent
            source: tiles
            maskEnabled: true
            maskSource: tileMask
        }
    }

    component SkinImg: Image {
        readonly property var it: parent ? parent.it : ({})
        readonly property var mo: M.motion(it.motion || "none", root.clock - root.since, it.period, it.phase, it.reverse)
        x: it.x + mo.x
        y: it.y + mo.y
        width: it.w
        height: it.h
        rotation: (it.rotate || 0) + mo.r
        scale: mo.s
        opacity: mo.o
        transformOrigin: it.origin === "top" ? Item.Top : Item.Center
        source: root.srcOf(it.src || "app:heart")
        sourceSize: Qt.size(Math.round(it.w * 2), Math.round(it.h * 2))
        fillMode: Image.PreserveAspectFit
        cache: (it.src || "").indexOf("skin:") !== 0
        smooth: true
        mipmap: true
    }

    component SkinPath: Shape {
        id: spath
        readonly property var it: parent ? parent.it : ({})
        x: it.x
        y: it.y
        scale: it.scale || 1
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: -1
            strokeColor: "transparent"
            fillColor: root.rgbaOf(spath.it.fill, spath.it.a)
            PathSvg { path: spath.it.d || "M0 0" }
        }
    }

    component SkinBar: Item {
        id: sbar
        readonly property var it: parent ? parent.it : ({})
        readonly property real remaining: Chiaki.alerts && root.phase !== "out" ? Chiaki.alerts.left : 0
        readonly property bool parts: it.style === "dots" || it.style === "segments"
        readonly property int n: it.style === "dots" ? 12 : 10
        readonly property real gap: it.style === "dots" ? (it.w - n * it.h) / (n - 1) : 6
        readonly property real pw: it.style === "dots" ? it.h : (it.w - gap * (n - 1)) / n
        readonly property real r: Math.min(it.r === undefined ? 99 : it.r, it.h / 2)
        x: it.x
        y: it.y
        width: it.w
        height: it.h
        Rectangle {
            visible: !sbar.parts
            anchors.fill: parent
            radius: sbar.r
            color: Qt.rgba(1, 1, 1, 0.08)
            Rectangle {
                width: parent.width * sbar.remaining
                height: parent.height
                radius: sbar.r
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: sbar.it.c1 || "#ffffff" }
                    GradientStop { position: 1; color: sbar.it.c2 || "#ffffff" }
                }
            }
        }
        Repeater {
            model: sbar.parts ? sbar.n : 0
            Rectangle {
                required property int index
                x: index * (sbar.pw + sbar.gap)
                width: sbar.pw
                height: sbar.it.h
                radius: sbar.it.style === "dots" ? sbar.it.h / 2 : sbar.r
                color: index < Math.ceil(sbar.remaining * sbar.n) ? M.hexMix(sbar.it.c1, sbar.it.c2, index / (sbar.n - 1)) : Qt.rgba(1, 1, 1, 0.1)
            }
        }
    }

    component SkinLines: Shape {
        id: slines
        readonly property var it: parent ? parent.it : ({})
        x: it.x
        y: it.y
        width: it.w
        height: it.h
        ShapePath {
            strokeWidth: -1
            strokeColor: "transparent"
            fillColor: root.rgbaOf(slines.it.color, slines.it.a)
            PathSvg { path: root.linesPath(slines.it.w, slines.it.h, slines.it.gap || 4) }
        }
    }

    /** A full-frame soft ellipse for the backdrops: radii rx, ry at (cx, cy), up to four stops [[at, colour, alpha]]. */
    component BackRadial: Shape {
        id: br
        property real cx: 960
        property real cy: 300
        property real rx: 900
        property real ry: 420
        property var stops: []
        readonly property real side: 4000
        function stopAt(i) { return stops.length ? stops[Math.min(i, stops.length - 1)] : [0, "#000000", 0]; }
        x: cx - side / 2
        y: cy - side / 2
        width: side
        height: side
        transform: Scale { origin.x: br.side / 2; origin.y: br.side / 2; yScale: br.ry / br.rx }
        ShapePath {
            strokeWidth: -1
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: br.side / 2
                centerY: br.side / 2
                centerRadius: br.rx
                focalX: br.side / 2
                focalY: br.side / 2
                GradientStop { position: br.stopAt(0)[0]; color: root.rgbaOf(br.stopAt(0)[1], br.stopAt(0)[2]) }
                GradientStop { position: br.stopAt(1)[0]; color: root.rgbaOf(br.stopAt(1)[1], br.stopAt(1)[2]) }
                GradientStop { position: br.stopAt(2)[0]; color: root.rgbaOf(br.stopAt(2)[1], br.stopAt(2)[2]) }
            }
            PathRectangle { x: 0; y: 0; width: br.side; height: br.side }
        }
    }

    /** One layer of a particle's shape (AlertMotion.js, particleShape()) in its colour. */
    component Layer: ShapePath {
        id: layerPath
        property var layer: null
        property string base: "#ffffff"
        property int frame: 0
        readonly property color tone: Qt.color(M.tint(base, layer ? layer.tone : "c"))
        strokeColor: "transparent"
        strokeWidth: -1
        fillRule: layer && layer.rule === "evenodd" ? ShapePath.OddEvenFill : ShapePath.WindingFill
        fillColor: !layer || (layer.frame >= 0 && layer.frame !== frame) ? "transparent" : Qt.rgba(tone.r, tone.g, tone.b, layer.a)
        PathSvg {
            path: layerPath.layer ? layerPath.layer.d : "M0 0"
        }
    }

    /**
     * One of the app's icons: as it is without a look; with one in the kind's colours of that look
     * (tintFrom at the top to tintTo at the bottom), as the OBS page's masked gradient.
     */
    component Icon: Item {
        id: icon
        property string name
        property int size: 84
        property bool tinted: !!root.style.look
        property color tintFrom: root.c1
        property color tintTo: root.c2
        width: size
        height: size
        Image {
            id: iconImage
            anchors.fill: parent
            visible: !icon.tinted
            sourceSize: Qt.size(icon.size * 2, icon.size * 2)
            source: icon.name ? "qrc:/twitch/" + icon.name + ".svg" : ""
            layer.enabled: icon.tinted
        }
        Rectangle {
            id: iconTint
            anchors.fill: parent
            visible: false
            layer.enabled: icon.tinted
            gradient: Gradient {
                GradientStop { position: 0; color: icon.tintFrom }
                GradientStop { position: 1; color: icon.tintTo }
            }
        }
        MultiEffect {
            visible: icon.tinted
            anchors.fill: parent
            source: iconTint
            maskEnabled: true
            maskSource: iconImage
            // Along the icon's own alpha, as a CSS mask (its faint parts stay faint)
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
    }

    /** The skin's picture of an app's icon in the kind's colours (it.tint), as Icon. */
    component SkinTint: Icon {
        readonly property var it: parent ? parent.it : ({})
        x: it.x
        y: it.y
        size: it.w
        name: it.src ? it.src.slice(4) : ""
        tinted: true
        tintFrom: it.tint ? it.tint[0] : "white"
        tintTo: it.tint ? it.tint[1] : "white"
    }

    // The skin's backdrop for this kind, behind everything while the card is up
    Item {
        id: backdrop
        readonly property color tone: root.backdropStyle.color || "#8c52ff"
        readonly property real k: root.backdropStyle.strength === undefined ? 0.6 : root.backdropStyle.strength
        visible: root.backdropType !== ""
        width: 1920
        height: 1080
        clip: true
        opacity: root.backdropType === "flash" ? root.fade * root.bd.flash * 0.55 * k : root.fade
        BackRadial {
            visible: root.backdropType === "vignette"
            cx: 960; cy: 540; rx: 1382; ry: 778
            stops: [[0, backdrop.tone, 0], [0.5, backdrop.tone, 0], [1, backdrop.tone, 0.75 * backdrop.k]]
        }
        BackRadial {
            visible: root.backdropType === "glow"
            rx: 900; ry: 420
            stops: [[0, backdrop.tone, 0.5 * backdrop.k], [1, backdrop.tone, 0]]
        }
        BackRadial {
            visible: root.backdropType === "spotlight"
            rx: 760; ry: 480
            stops: [[0, backdrop.tone, 0.14 * backdrop.k], [0.55, "#000000", 0], [1, "#000000", 0.62 * backdrop.k]]
        }
        Rectangle {
            visible: root.backdropType === "flash"
            anchors.fill: parent
            color: M.hexMix(String(backdrop.tone), "#ffffff", 0.55)
        }
        Shape {
            visible: root.backdropType === "scanlines"
            ShapePath {
                strokeWidth: -1
                strokeColor: "transparent"
                fillColor: Qt.rgba(0, 0, 0, 0.28 * backdrop.k)
                PathSvg { path: root.backdropType === "scanlines" ? root.linesPath(1920, 1080, 4) : "M0 0" }
            }
        }
        Rectangle {
            visible: root.backdropType === "scanlines"
            y: ((root.clock - root.since) / 1000 * 140) % 1200 - 120
            width: 1920
            height: 120
            gradient: Gradient {
                GradientStop { position: 0; color: root.alpha(backdrop.tone, 0) }
                GradientStop { position: 0.5; color: root.alpha(backdrop.tone, 0.1 * backdrop.k) }
                GradientStop { position: 1; color: root.alpha(backdrop.tone, 0) }
            }
        }
        // Light rays turning slowly behind the card
        Shape {
            visible: root.backdropType === "rays"
            x: 960
            y: 300
            rotation: root.bd.turn
            transformOrigin: Item.TopLeft
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: -1
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: 0; centerY: 0; centerRadius: 1400; focalX: 0; focalY: 0
                    GradientStop { position: 0; color: root.alpha(backdrop.tone, 0.34 * backdrop.k) }
                    GradientStop { position: 1; color: root.alpha(backdrop.tone, 0) }
                }
                PathSvg {
                    path: {
                        let d = "";
                        for (let i = 0; i < 16; i++) {
                            const a0 = (i * 22.5 - 3.5) * Math.PI / 180, a1 = (i * 22.5 + 3.5) * Math.PI / 180;
                            d += "M0 0 L" + (1400 * Math.cos(a0)).toFixed(1) + " " + (1400 * Math.sin(a0)).toFixed(1) + " L"
                                 + (1400 * Math.cos(a1)).toFixed(1) + " " + (1400 * Math.sin(a1)).toFixed(1) + " Z ";
                        }
                        return d;
                    }
                }
            }
        }
        // A band of fog drifting along under the card
        Repeater {
            model: root.backdropType === "fog" ? 3 : 0
            BackRadial {
                required property int index
                cx: (((index * 760 + root.bd.fog) % 2660) - 370) + 550
                cy: card.y + card.height - 40 + (index % 2) * 70 + 180
                rx: 550
                ry: 180
                stops: [[0, backdrop.tone, 0.38 * backdrop.k], [1, backdrop.tone, 0]]
            }
        }
    }

    // Darker behind the card, so it reads on any game picture
    Rectangle {
        visible: root.up
        opacity: root.fade
        width: parent.width
        height: 620
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.alpha(root.shade, 0.62) }
            GradientStop { position: 1.0; color: root.alpha(root.shade, 0) }
        }
    }

    // What flies around the card: the look's particles (the app's own: its six sparkles),
    // behind it in the top 620 px, drawn as shapes
    Item {
        id: particles
        visible: root.up
        opacity: root.fade
        width: 1920
        height: 620
        readonly property var box: root.big !== 1 ? ({ x: card.x - (root.big - 1) * card.width / 2, y: card.y, w: card.width * root.big, h: card.height * root.big })
                                                   : ({ x: card.x, y: card.y, w: card.width, h: card.height })
        readonly property real ms: root.clock - root.since

        Repeater {
            model: root.up ? M.particleCount(root.particleKind) : 0

            Item {
                id: particle
                required property int index
                readonly property var layers: M.particleShape(root.particleKind, index).layers
                readonly property string base: M.particleColor(root.particleKind, index, root.particleColors)
                readonly property var q: M.particle(root.particleKind, index, particles.ms, root.speed, particles.box)
                x: q.x - 50
                y: q.y - 50
                width: 100
                height: 100
                rotation: q.r
                scale: q.s
                opacity: q.o
                transform: Scale { origin.x: 50; origin.y: 50; xScale: particle.q.sx; yScale: particle.q.sy }

                Shape {
                    x: 50
                    y: 50
                    preferredRendererType: Shape.CurveRenderer
                    Layer { layer: particle.layers[0] || null; base: particle.base; frame: particle.q.frame }
                    Layer { layer: particle.layers[1] || null; base: particle.base; frame: particle.q.frame }
                    Layer { layer: particle.layers[2] || null; base: particle.base; frame: particle.q.frame }
                }
            }
        }
    }

    Item {
        id: card
        x: root.engine ? (1920 - root.lay.w) / 2 : (root.wide ? 470 : (1920 - 440) / 2)
        // A skin may ask for room above the card (margin.top)
        y: root.engine ? M.skinTop(root.style) : 64
        width: root.engine ? root.lay.w : (root.wide ? 980 : 440)
        height: root.engine ? root.lay.h : (root.wide ? frame.height : setFrame.height)
        visible: root.up
        opacity: root.cs.o
        transform: [
            // The skin's big kinds larger, from its top edge; then where the entrance has it
            Scale {
                origin.x: card.width / 2
                origin.y: 0
                xScale: root.big
                yScale: root.big
            },
            Scale {
                origin.x: card.width / 2
                origin.y: root.cs.oy * card.height
                xScale: root.cs.s * root.cs.sx
                yScale: root.cs.s * root.cs.sy
            },
            Rotation {
                origin.x: card.width / 2
                origin.y: root.cs.oy * card.height
                angle: root.cs.r
            },
            // A flip: turned about its upright middle line, in perspective
            Rotation {
                origin.x: card.width / 2
                origin.y: root.cs.oy * card.height
                axis { x: 0; y: 1; z: 0 }
                angle: root.cs.rotY
            },
            Translate {
                x: root.cs.x
                y: root.cs.y
            }
        ]

        // The wipe shows it from one side: only what is between from and to (80 px beyond its edges)
        Item {
            id: clipper
            readonly property real from: -80 + root.cs.clipL * (card.width + 160)
            readonly property real to: -80 + root.cs.clipR * (card.width + 160)
            readonly property bool wiping: root.cs.clipL > 0 || root.cs.clipR < 1
            // Unrolling: only what is between its top and bottom edge as far as they have opened
            readonly property bool rolling: root.cs.clipT > 0 || root.cs.clipB < 1
            x: wiping ? from : -400
            y: rolling ? root.cs.clipT * card.height : -300
            width: wiping ? Math.max(0, to - from) : card.width + 800
            height: rolling ? Math.max(0, (root.cs.clipB - root.cs.clipT) * card.height) : card.height + 600
            clip: wiping || rolling
            // Mist: out of focus
            layer.enabled: root.cs.blur > 0.3
            // As CSS blur(): its value is a sigma, about a third of what MultiEffect reaches
            layer.effect: MultiEffect { blurEnabled: true; blurMax: 64; blur: Math.min(1, root.cs.blur * 3 / 64) }

        Item {
            x: -clipper.x
            y: -clipper.y
            width: card.width
            height: card.height

        // A look with much glow: a wide halo in the kind's colour
        Glow {
            visible: root.halo.wide > 0
            x: -160
            y: -140 - (size - (card.height + 280)) / 2
            size: card.width + 320
            squash: (card.height + 280) / (card.width + 320)
            color: root.alpha(root.c1, 0.5 * root.halo.wide)
        }

        // The glitch's two coloured ghosts, to each side
        Repeater {
            model: 2
            Rectangle {
                required property int index
                x: (index === 0 ? -1 : 1) * root.cs.ghost
                width: card.width
                height: card.height
                radius: root.engine ? root.lay.radius : (root.wide ? 44 : 30)
                color: root.alpha(index === 0 ? root.frame0 : root.frame2, 0.85)
                opacity: root.cs.ghost > 0 ? 0.6 : 0
                visible: root.cs.ghost > 0
            }
        }

        // The gradient frame of the design, with a glow in the kind's colour
        Rectangle {
            id: frame
            visible: root.wide && !root.engine
            width: parent.width
            height: body.implicitHeight + 40 + 34 + 6
            radius: 44
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: root.frame0 }
                GradientStop { position: 0.38; color: root.frame1 }
                GradientStop { position: 0.72; color: root.frame2 }
                GradientStop { position: 1.0; color: root.frame3 }
            }
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: root.alpha(root.c1, Math.min(1, 0.42 * root.halo.shadow))
                shadowBlur: 1.0
                shadowScale: 1.04
                shadowVerticalOffset: 10
            }

            Rectangle {
                id: inner
                anchors.fill: parent
                anchors.margins: 3
                radius: 41
                color: root.panel
                clip: true

                // Glows in the kind's two colours (the design's radial gradients)
                Glow {
                    x: 176 - 700
                    y: -700
                    size: 1400
                    squash: 300 / 700
                    color: root.alpha(root.c1, 0.30)
                }
                Glow {
                    x: parent.width - 600
                    y: parent.height - 600
                    size: 1200
                    squash: 260 / 600
                    color: root.alpha(root.c2, 0.18)
                }

                // The two rings of the app's icon, faint, in the corner
                Shape {
                    x: parent.width - 270
                    y: -20
                    opacity: 0.12
                    ShapePath {
                        strokeColor: "white"
                        strokeWidth: 16
                        fillColor: "transparent"
                        PathAngleArc { centerX: 110; centerY: 100; radiusX: 78; radiusY: 78; startAngle: 0; sweepAngle: 360 }
                    }
                    ShapePath {
                        strokeColor: "white"
                        strokeWidth: 16
                        fillColor: "transparent"
                        PathAngleArc { centerX: 196; centerY: 100; radiusX: 78; radiusY: 78; startAngle: 0; sweepAngle: 360 }
                    }
                }

                Column {
                    id: body
                    x: 48
                    y: 40
                    width: parent.width - 96
                    spacing: 24

                    Row {
                        width: parent.width
                        spacing: 36

                        // Who it is about: the viewer's initial with the emblem as a badge,
                        // the emblem itself, or the hype train's level
                        Item {
                            id: faceBox
                            width: 176
                            height: 176

                            Rectangle {
                                anchors.fill: parent
                                radius: 88
                                gradient: Gradient {
                                    orientation: Gradient.Vertical
                                    GradientStop { position: 0.0; color: root.c1 }
                                    GradientStop { position: 1.0; color: root.c2 }
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    radius: width / 2
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: root.face === "initial" ? root.faceA : root.emblemA }
                                        GradientStop { position: 1.0; color: root.face === "initial" ? root.faceB : root.panel }
                                    }

                                    T {
                                        visible: root.face === "initial"
                                        anchors.centerIn: parent
                                        text: root.a.initial || "?"
                                        font.pixelSize: 76
                                        color: root.letter
                                    }

                                    Icon {
                                        visible: root.face === "emblem"
                                        anchors.centerIn: parent
                                        name: root.face === "emblem" ? (root.a.icon || "") : ""
                                        size: 104
                                    }

                                    Column {
                                        visible: root.face === "level"
                                        anchors.centerIn: parent
                                        spacing: 4
                                        T {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            font.pixelSize: 18
                                            font.letterSpacing: 18 * 0.2
                                            color: "#ffd6e8"
                                            text: qsTr("LEVEL")
                                        }
                                        C.GradientText {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            from: "#f0469b"
                                            to: "#f5b942"
                                            font.family: root.family
                                            font.pixelSize: 76
                                            font.weight: Font.ExtraBold
                                            font.letterSpacing: -3
                                            text: root.a.level || 1
                                        }
                                    }
                                }
                            }

                            // The badge: the sub star with the months, or the kind's emblem on a dark disc
                            Item {
                                visible: root.face === "initial"
                                x: parent.width - 70
                                y: parent.height - 78
                                width: 84
                                height: 84

                                Rectangle {
                                    visible: root.a.icon !== "star-badge"
                                    anchors.fill: parent
                                    radius: 42
                                    color: root.panel
                                    border.width: 4
                                    border.color: root.c1
                                }
                                Icon {
                                    anchors.centerIn: parent
                                    name: root.face === "initial" ? (root.a.icon || "") : ""
                                    size: root.a.icon === "star-badge" ? 84 : 50
                                }
                                T {
                                    visible: root.a.icon === "star-badge" && (root.a.count || 0) > 0
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 22
                                    font.pixelSize: (root.a.count || 0) > 99 ? 20 : 28
                                    text: root.a.count || ""
                                }
                                // Gifts: how many
                                Rectangle {
                                    visible: root.a.kind === "gift" && (root.a.count || 0) > 0
                                    x: parent.width - width + 18
                                    y: -16
                                    height: 38
                                    width: giftCount.implicitWidth + 22
                                    radius: 19
                                    color: root.times
                                    border.width: 3
                                    border.color: root.panel
                                    T {
                                        id: giftCount
                                        anchors.centerIn: parent
                                        color: root.timesInk
                                        font.pixelSize: 22
                                        text: "×" + (root.a.count || 0)
                                    }
                                }
                            }
                        }

                        Column {
                            width: parent.width - 176 - 36
                            anchors.verticalCenter: faceBox.verticalCenter
                            spacing: 10

                            Row {
                                spacing: 14
                                T {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.a.label || ""
                                    font.pixelSize: 22
                                    font.letterSpacing: 22 * 0.24
                                    font.capitalization: Font.AllUppercase
                                    color: root.ink
                                }
                                Rectangle {
                                    visible: !!root.a.chip
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 34
                                    width: chipText.implicitWidth + 28
                                    radius: 17
                                    color: root.alpha(root.c1, 0.22)
                                    border.width: 1
                                    border.color: root.alpha(root.c1, 0.6)
                                    T {
                                        id: chipText
                                        anchors.centerIn: parent
                                        text: root.a.chip || ""
                                        font.pixelSize: 18
                                        color: root.letter
                                    }
                                }
                            }

                            // The big line: bits, a reward, a question, or the viewer's name
                            Row {
                                visible: !!root.a.big
                                spacing: 14
                                T {
                                    id: bigText
                                    text: root.a.big ? root.shownMain : ""
                                    font.pixelSize: 92
                                    font.letterSpacing: -3
                                    color: "#ffd27a"
                                }
                                T {
                                    anchors.baseline: bigText.baseline
                                    text: root.a.bigUnit || ""
                                    font.pixelSize: 30
                                    color: root.ink
                                }
                            }
                            T {
                                visible: !root.a.big && !root.a.titleGradient
                                width: parent.width
                                text: root.shownMain
                                font.pixelSize: (root.a.title || "").length > 28 ? 56 : 92
                                font.letterSpacing: -3
                                lineHeight: 0.98
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                            }
                            C.GradientText {
                                visible: !!root.a.titleGradient
                                width: Math.min(implicitWidth, parent.width)
                                from: root.grad0
                                to: root.grad1
                                font.family: root.family
                                font.pixelSize: 92
                                font.weight: Font.ExtraBold
                                font.letterSpacing: -3
                                text: root.a.titleGradient ? root.shownMain : ""
                            }

                            Row {
                                spacing: 16
                                topPadding: 4

                                // A number: raid viewers, a donation
                                T {
                                    id: statText
                                    visible: !!root.a.stat
                                    text: root.a.stat || ""
                                    font.pixelSize: 44
                                    color: Qt.lighter(root.c1, 1.25)
                                }
                                T {
                                    visible: !!root.a.stat
                                    anchors.baseline: statText.baseline
                                    width: Math.min(implicitWidth, 560)
                                    text: root.a.statUnit || ""
                                    font.pixelSize: 22
                                    font.weight: Font.Bold
                                    color: root.ink
                                }
                                T {
                                    visible: text.length > 0 && !root.a.stat
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(implicitWidth, (root.a.bars || 0) > 0 ? 420 : 640)
                                    text: root.a.detail || ""
                                    font.pixelSize: 26
                                    font.weight: Font.Bold
                                    color: root.body
                                }

                                // A resub's months, as bars
                                Row {
                                    visible: (root.a.bars || 0) > 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 5
                                    Repeater {
                                        model: 12
                                        Rectangle {
                                            required property int index
                                            width: 14
                                            height: 22
                                            radius: 4
                                            color: index < (root.a.bars || 0) ? Qt.tint("#c4a6ff", Qt.rgba(240 / 255, 70 / 255, 155 / 255, index / 12)) : Qt.rgba(1, 1, 1, 0.10)
                                        }
                                    }
                                }

                                // A goal's progress
                                Rectangle {
                                    visible: root.a.progress !== undefined && root.a.progress >= 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 260
                                    height: 16
                                    radius: 8
                                    color: Qt.rgba(1, 1, 1, 0.10)
                                    Rectangle {
                                        width: Math.max(16, parent.width * (root.a.progress || 0))
                                        height: parent.height
                                        radius: 8
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0.0; color: root.c1 }
                                            GradientStop { position: 1.0; color: root.c2 }
                                        }
                                    }
                                }
                            }

                            // A hype train's five steps
                            Row {
                                id: steps
                                visible: root.a.segments !== undefined
                                spacing: 6
                                readonly property int level: root.a.level || 1
                                readonly property int first: Math.max(1, level - 2)
                                Repeater {
                                    model: 5
                                    Rectangle {
                                        required property int index
                                        readonly property int step: steps.first + index
                                        readonly property real fill: step <= steps.level ? 1 : (step === steps.level + 1 ? (root.a.segments || 0) : 0)
                                        width: 96
                                        height: 16
                                        radius: 8
                                        color: Qt.rgba(1, 1, 1, 0.10)
                                        clip: true
                                        Rectangle {
                                            visible: parent.fill > 0
                                            width: Math.max(16, parent.width * parent.fill)
                                            height: 16
                                            radius: 8
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0; color: Qt.tint("#f0469b", Qt.rgba(245 / 255, 165 / 255, 90 / 255, index * 0.22)) }
                                                GradientStop { position: 1; color: Qt.tint("#f36a86", Qt.rgba(245 / 255, 165 / 255, 90 / 255, (index + 1) * 0.22)) }
                                            }
                                        }
                                    }
                                }
                            }

                            T {
                                visible: !!root.a.note
                                text: root.a.note || ""
                                font.pixelSize: 22
                                font.weight: Font.DemiBold
                                color: root.soft
                            }
                        }
                    }

                    // What the viewer wrote
                    Item {
                        visible: !!root.a.message
                        x: 212
                        width: parent.width - 212
                        height: bubble.height

                        Rectangle {
                            x: 34
                            y: -9
                            width: 20
                            height: 20
                            rotation: 45
                            radius: 3
                            color: bubble.color
                        }

                        Rectangle {
                            id: bubble
                            width: parent.width
                            height: messageText.implicitHeight + 40
                            radius: 24
                            color: root.a.messageTint ? root.bubbleTint : root.bubble

                            T {
                                id: messageText
                                x: 28
                                y: 20
                                width: parent.width - 56
                                wrapMode: Text.WordWrap
                                maximumLineCount: 3
                                lineHeight: 1.1
                                text: root.a.message || ""
                                font.pixelSize: 30
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    // How long it stays
                    Rectangle {
                        width: parent.width
                        height: 6
                        radius: 3
                        color: Qt.rgba(1, 1, 1, 0.08)

                        Rectangle {
                            width: parent.width * (Chiaki.alerts && root.phase !== "out" ? Chiaki.alerts.left : 0)
                            height: 6
                            radius: 3
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: root.timebar0 }
                                GradientStop { position: 0.45; color: root.timebar1 }
                                GradientStop { position: 1.0; color: root.timebar2 }
                            }
                        }
                    }
                }
            }
        }

        // The kind's own card of "All alerts": its emblem large on top, then what happened
        Rectangle {
            id: setFrame
            visible: !root.wide && !root.engine
            width: 440
            height: setColumn.implicitHeight + 24 + 26
            radius: 30
            color: root.panel
            border.width: 1.5
            border.color: root.alpha(root.c1, 0.55)
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: root.alpha(root.c1, Math.min(1, 0.35 * root.halo.shadow))
                shadowBlur: 1.0
                shadowVerticalOffset: 8
            }

            Item {
                anchors.fill: parent
                anchors.margins: 1.5
                clip: true
                Glow {
                    x: 218 - 360
                    y: -360
                    size: 720
                    squash: 220 / 360
                    color: root.alpha(root.c1, root.a.kind === "follow" ? 0.22 : 0.28)
                }
            }

            Column {
                id: setColumn
                x: 28
                y: 24
                width: parent.width - 56
                spacing: 8

                // The emblem: large, with its number; a hype train's level
                Item {
                    width: parent.width
                    height: 132

                    Column {
                        visible: root.a.kind === "hype"
                        anchors.centerIn: parent
                        spacing: 12
                        T {
                            anchors.horizontalCenter: parent.horizontalCenter
                            font.pixelSize: 18
                            font.letterSpacing: 18 * 0.2
                            color: "#ffd6e8"
                            text: qsTr("LEVEL")
                        }
                        C.GradientText {
                            anchors.horizontalCenter: parent.horizontalCenter
                            from: "#f0469b"
                            to: "#f5b942"
                            font.family: root.family
                            font.pixelSize: 76
                            font.weight: Font.ExtraBold
                            font.letterSpacing: -3
                            text: root.a.level || 1
                        }
                    }

                    Icon {
                        id: bigEmblem
                        visible: root.a.kind !== "hype"
                        anchors.centerIn: parent
                        // The kinds without an emblem of their own in the design show their element's icon
                        size: String(root.a.emblem || "").endsWith("-big") ? 132 : 104
                        name: root.a.kind !== "hype" ? (root.a.emblem || "") : ""
                    }

                    // A resub: how far into the year of months, as a ring
                    Shape {
                        visible: root.a.kind === "resub"
                        x: (parent.width - 132) / 2
                        width: 132
                        height: 132
                        ShapePath {
                            strokeColor: root.ring
                            strokeWidth: 7 * 1.1
                            capStyle: ShapePath.RoundCap
                            fillColor: "transparent"
                            PathAngleArc {
                                centerX: 66; centerY: 66; radiusX: 59.4; radiusY: 59.4; startAngle: -90
                                sweepAngle: 360 * Math.max(1, Math.min(12, root.a.bars || 1)) / 12
                            }
                        }
                    }

                    // The number on a sub's star, a resub's months
                    T {
                        visible: (root.a.kind === "sub" || root.a.kind === "resub") && (root.a.count || 0) > 0
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: root.a.kind === "sub" ? 46 : 47
                        font.pixelSize: (root.a.count || 0) > 99 ? 24 : 30
                        text: root.a.count || ""
                    }

                    // Gift subs: how many
                    Rectangle {
                        visible: root.a.kind === "gift" && (root.a.count || 0) > 0
                        x: parent.width / 2 + 66 + 10 - width
                        y: 0
                        height: 44
                        width: giftTimes.implicitWidth + 24
                        radius: 22
                        color: root.times
                        T {
                            id: giftTimes
                            anchors.centerIn: parent
                            color: root.timesInk
                            font.pixelSize: 24
                            text: "×" + (root.a.count || 0)
                        }
                    }
                }

                T {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: 16
                    font.letterSpacing: 16 * 0.22
                    font.capitalization: Font.AllUppercase
                    color: root.ink
                    text: root.a.setLabel || root.a.label || ""
                }

                // Bits: how many
                Row {
                    visible: !!root.a.big
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    T {
                        id: setBig
                        font.pixelSize: 52
                        font.letterSpacing: -1.5
                        color: "#ffd27a"
                        text: root.a.big ? root.shownMain : ""
                    }
                    T {
                        anchors.baseline: setBig.baseline
                        font.pixelSize: 22
                        color: root.ink
                        text: root.a.bigUnit || ""
                    }
                }

                // Who, or what (a reward, a question)
                T {
                    visible: !root.a.big && root.a.kind !== "hype" && !root.a.titleGradient
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    lineHeight: 1.05
                    font.pixelSize: (root.a.title || root.a.name || "").length > 18 ? 30 : 40
                    font.letterSpacing: -0.8
                    text: root.shownMain
                }
                C.GradientText {
                    visible: !!root.a.titleGradient
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, parent.width)
                    from: root.grad0
                    to: root.grad1
                    font.family: root.family
                    font.pixelSize: 44
                    font.weight: Font.ExtraBold
                    font.letterSpacing: -0.9
                    text: root.a.titleGradient && !root.wide ? root.shownMain : ""
                }

                // A number: raid viewers, a donation
                Row {
                    visible: !!root.a.stat
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    T {
                        id: setStat
                        font.pixelSize: 44
                        color: Qt.lighter(root.c1, 1.25)
                        text: root.a.stat || ""
                    }
                    T {
                        anchors.baseline: setStat.baseline
                        width: Math.min(implicitWidth, setColumn.width - setStat.width - 10)
                        font.pixelSize: 20
                        font.weight: Font.Bold
                        color: root.ink
                        text: root.a.statUnit || ""
                    }
                }

                // A hype train's five steps
                Row {
                    id: setSteps
                    visible: root.a.segments !== undefined
                    width: parent.width
                    spacing: 6
                    readonly property int level: root.a.level || 1
                    readonly property int first: Math.max(1, level - 2)
                    Repeater {
                        model: 5
                        Rectangle {
                            required property int index
                            readonly property int step: setSteps.first + index
                            readonly property real fill: step <= setSteps.level ? 1 : (step === setSteps.level + 1 ? (root.a.segments || 0) : 0)
                            width: (setSteps.width - 24) / 5
                            height: 16
                            radius: 8
                            color: Qt.rgba(1, 1, 1, 0.10)
                            clip: true
                            Rectangle {
                                visible: parent.fill > 0
                                width: Math.max(16, parent.width * parent.fill)
                                height: 16
                                radius: 8
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: Qt.tint("#f0469b", Qt.rgba(245 / 255, 165 / 255, 90 / 255, index * 0.22)) }
                                    GradientStop { position: 1; color: Qt.tint("#f36a86", Qt.rgba(245 / 255, 165 / 255, 90 / 255, (index + 1) * 0.22)) }
                                }
                            }
                        }
                    }
                }

                // What it means: "Welcome to the room!", "from sunny_k", "72 % to level 4"
                T {
                    readonly property bool strong: ["bits", "points", "hype"].indexOf(root.a.kind) >= 0
                    visible: !root.a.stat && text.length > 0
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    font.pixelSize: root.a.kind === "bits" ? 22 : 20
                    font.weight: strong ? Font.Bold : Font.DemiBold
                    color: strong ? root.cardInk : root.soft
                    text: root.a.detail || ""
                }
                T {
                    visible: !!root.a.note
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    color: root.soft
                    text: root.a.note || ""
                }

                Item { width: 1; height: 10 }

                // The card's bar in its colour: how long it stays
                Rectangle {
                    width: parent.width
                    height: 5
                    radius: 3
                    color: Qt.rgba(1, 1, 1, 0.08)
                    Rectangle {
                        width: parent.width * (Chiaki.alerts && root.phase !== "out" ? Chiaki.alerts.left : 0)
                        height: 5
                        radius: 3
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: root.a.bar1 || root.c1 }
                            GradientStop { position: 1; color: root.a.bar2 || root.c1 }
                        }
                    }
                }
            }
        }

        // More waiting: their initials (or emblems), and how many
        Rectangle {
            visible: (Chiaki.alerts ? Chiaki.alerts.waiting : 0) > 0 && !root.engine
            anchors.horizontalCenter: parent.horizontalCenter
            y: card.height + 18
            height: 46
            width: moreRow.implicitWidth + 30
            radius: 23
            color: root.alpha(root.shade, 0.72)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.12)

            Row {
                id: moreRow
                x: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 12

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: -10
                    Repeater {
                        model: Chiaki.alerts ? Chiaki.alerts.next : []
                        Rectangle {
                            required property var modelData
                            width: 30
                            height: 30
                            radius: 15
                            color: modelData.face === "initial" ? root.alpha(Qt.color(modelData.color || "#cdb6ff"), 0.9) : root.panel
                            border.width: 2
                            border.color: root.panel
                            T {
                                visible: parent.modelData.face === "initial"
                                anchors.centerIn: parent
                                font.pixelSize: 14
                                color: root.panel
                                text: parent.modelData.initial || ""
                            }
                            Icon {
                                visible: parent.modelData.face !== "initial"
                                anchors.centerIn: parent
                                tintFrom: parent.modelData.color || root.c1
                                tintTo: parent.modelData.color || root.c1
                                size: 20
                                name: parent.modelData.face !== "initial" ? (parent.modelData.icon || "") : ""
                            }
                        }
                    }
                }

                T {
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: 19
                    font.weight: Font.Bold
                    color: root.moreInk
                    text: {
                        const n = Chiaki.alerts ? Chiaki.alerts.waiting : 0;
                        return n === 1 ? qsTr("1 more coming up") : qsTr("%1 more coming up").arg(n);
                    }
                }
            }
        }

        // The card as the look's skin draws it
        Repeater {
            model: root.lay ? root.lay.items : []
            Loader {
                required property var modelData
                readonly property var it: modelData
                sourceComponent: modelData.t === "box" ? skinBox : modelData.t === "glow" ? skinGlow : modelData.t === "nine" ? skinNine
                    : modelData.t === "tile" ? skinTile : modelData.t === "img" ? (modelData.tint ? skinTint : skinImg) : modelData.t === "text" ? skinText
                    : modelData.t === "path" ? skinPath : modelData.t === "bar" ? skinBar : modelData.t === "lines" ? skinLines : null
            }
        }

        // A glitch's bar across it
        Rectangle {
            visible: root.cs.scan >= 0
            y: root.cs.scan * card.height - 4
            width: card.width
            height: 8
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0) }
                GradientStop { position: 0.2; color: Qt.rgba(1, 1, 1, 0.55) }
                GradientStop { position: 0.5; color: root.alpha(root.frame0, 0.7) }
                GradientStop { position: 0.8; color: Qt.rgba(1, 1, 1, 0.55) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
            }
        }
        }
        }

        // The wipe's bright edge: a line with two wider, fainter ones around it
        Item {
            visible: root.cs.edge > 0
            opacity: root.cs.edge
            x: (root.phase === "out" ? clipper.from : clipper.to) - 3
            y: -14
            width: 6
            height: card.height + 28
            Repeater {
                model: [[26, 0.15], [14, 0.35]]
                Rectangle {
                    id: edgeGlow
                    required property var modelData
                    x: (6 - modelData[0]) / 2
                    width: modelData[0]
                    height: parent.height
                    radius: width / 2
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: root.alpha(root.frame0, 0) }
                        GradientStop { position: 0.18; color: root.alpha(root.frame0, edgeGlow.modelData[1]) }
                        GradientStop { position: 0.82; color: root.alpha(root.frame0, edgeGlow.modelData[1]) }
                        GradientStop { position: 1.0; color: root.alpha(root.frame0, 0) }
                    }
                }
            }
            Rectangle {
                width: 6
                height: parent.height
                radius: 3
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0) }
                    GradientStop { position: 0.18; color: "#ffffff" }
                    GradientStop { position: 0.5; color: root.frame0 }
                    GradientStop { position: 0.82; color: "#ffffff" }
                    GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
                }
            }
        }
    }

    // An unrolling scroll's two rods, a stamp's dust where it lands, the blocks a card is built from:
    // at the card's resting place, outside its turns and squashes
    Repeater {
        model: root.up && root.cs.rods > 0 ? 2 : 0
        Rectangle {
            required property int index
            x: card.x - 14
            y: card.y + (index === 0 ? root.cs.clipT * card.height - 6 : root.cs.clipB * card.height - 4)
            width: card.width + 28
            height: 10
            radius: 5
            opacity: root.cs.rods
            gradient: Gradient {
                GradientStop { position: 0; color: "#ffffff" }
                GradientStop { position: 0.45; color: root.frame1 }
                GradientStop { position: 1; color: root.frame2 }
            }
        }
    }
    Repeater {
        model: root.up && root.cs.burst >= 0 ? 14 : 0
        Glow {
            required property int index
            readonly property var d: M.burstDot(index, root.cs.burst, card.width, card.height)
            x: card.x + d.x - d.d / 2
            y: card.y + d.y - d.d / 2
            size: d.d
            opacity: d.o
            color: root.alpha(root.body, 0.55)
        }
    }
    Repeater {
        model: root.up && root.cs.blocks >= 0 ? M.blockCount() : 0
        Rectangle {
            required property int index
            readonly property var b: M.block(index, root.cs.blocks, root.phase === "out", card.width, card.height)
            x: card.x + b.x
            y: card.y + b.y
            width: b.w
            height: b.h
            rotation: b.r
            opacity: b.o
            radius: 4
            color: root.panel
            border.width: 2
            border.color: root.frame1
        }
    }

    Component { id: skinBox; SkinBox {} }
    Component { id: skinGlow; SkinGlow {} }
    Component { id: skinNine; SkinNine {} }
    Component { id: skinTile; SkinTile {} }
    Component { id: skinImg; SkinImg {} }
    Component { id: skinTint; SkinTint {} }
    Component { id: skinText; SkinText {} }
    Component { id: skinPath; SkinPath {} }
    Component { id: skinBar; SkinBar {} }
    Component { id: skinLines; SkinLines {} }

    /** A soft glow of one colour fading out, as wide as size and squashed in height. */
    component Glow: Shape {
        id: glow
        property color color
        property real size: 1000
        property real squash: 1
        width: size
        height: size
        transform: Scale { origin.y: glow.size / 2; yScale: glow.squash }
        ShapePath {
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: glow.size / 2
                centerY: glow.size / 2
                centerRadius: glow.size / 2
                focalX: glow.size / 2
                focalY: glow.size / 2
                GradientStop { position: 0; color: glow.color }
                GradientStop { position: 0.7; color: Qt.rgba(glow.color.r, glow.color.g, glow.color.b, 0) }
            }
            PathRectangle { x: 0; y: 0; width: glow.size; height: glow.size }
        }
    }
}
