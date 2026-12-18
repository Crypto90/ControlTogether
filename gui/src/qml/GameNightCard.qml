import QtQuick
import QtQuick.Effects

import org.streetpea.chiaking

import "controls" as C
import "controls/nameplates.mjs" as Plates

// A picture of a game night (gamenight.h), 1080 x 1350, as the page's web/js/recap.js draws it, to
// the pixel where it can: the evening's card (the game as it was, how long, everybody), a moment's
// card (the game in that moment, large, what made it one), and the evening in numbers (how lively
// each minute was, who talked and pressed how much, its little awards). The ground, the pictures of
// the game and every word are drawn on a canvas in recap.js's geometry; the people's pictures, their
// controllers (controls/PadBadge.qml) and the app's icon are items over it. grabToImage() makes the
// picture to keep or to copy.
Item {
    id: card

    /** "evening", "moment" or "numbers". */
    property string kind: "evening"
    /** The game's picture: the evening's (kind "evening") or the moment's (a data: address), or "". */
    property string frame: ""
    property string game: ""
    /** "PS5", "PS4", "Xbox", "PC" or "". */
    property string consoleName: ""
    property int minutes: 0
    property date day: new Date()
    /** Everybody, oneself first: [{name, avatarUrl, pad, store, plate}] (pad: controls/PadBadge.qml; plate: controls/Nameplate.qml). */
    property var people: []
    // A moment's card
    property string momentKind: ""
    property string words: ""
    property int minute: 0
    property int rank: 1
    /** The evening in numbers: {curve, laughs, longestQuietMs, players: [{id, name, talkMs, presses, emotes, loudest}]}. */
    property var numbers: null
    /** The highlights as stars on the curve: [{kind, minute}]. */
    property var stars: []

    width: 1080
    height: 1350

    readonly property color ground: "#0c0a1d"
    readonly property color textColour: "#f3f1ff"
    readonly property color soft: "#b9b4d6"
    readonly property color brandFrom: "#8c52ff"
    readonly property color brandTo: "#f0469b"
    readonly property string family: jakarta.status === FontLoader.Ready ? jakarta.font.family : "sans-serif"

    FontLoader {
        id: jakarta
        source: "qrc:/fonts/PlusJakartaSans.ttf"
    }

    // ---- words as recap.js says them

    function lengthText(m) {
        const v = Math.max(1, Math.round(Number(m) || 0));
        const h = Math.floor(v / 60);
        const r = v % 60;
        return h ? (r ? h + " h " + r + " min" : h + " h") : v + " min";
    }
    function atText(m) {
        const v = Math.max(0, Math.round(Number(m) || 0));
        return v >= 60 ? Math.floor(v / 60) + ":" + String(v % 60).padStart(2, "0") + " in" : v + " min in";
    }
    function dayText() {
        return card.day.toLocaleDateString(Qt.locale("en_GB"), "dddd d MMMM");
    }
    readonly property var highlightWords: ({
        laugh: "Everybody laughed", loud: "It got loud", lostIt: "Somebody lost it", calm: "The calm before the storm",
        rush: "The wildest minute", allHands: "All hands on deck", bigMoment: "A big moment", gg: "GG all round",
        cheer: "Everybody cheered", surprise: "Nobody saw that coming", crew: "The whole crew",
        joined: "Somebody joined the party", last: "The last round"
    })
    readonly property var starWords: ({
        laugh: "laughed", loud: "loud", lostIt: "lost it", calm: "storm", rush: "wild", allHands: "all hands",
        bigMoment: "big moment", gg: "GG", cheer: "cheers", surprise: "wow", crew: "all here", joined: "joined", last: "last round"
    })

    /** The evening's little awards (recap.js awards()): [{title, name, line}]. */
    function awards() {
        const out = [];
        const players = card.numbers && card.numbers.players ? card.numbers.players : [];
        const top = (key, least) => {
            let best = null;
            for (const p of players)
                if (p[key] >= least && (!best || p[key] > best[key]))
                    best = p;
            return best;
        };
        const nameOf = (p) => p.name || "Somebody";
        const presses = top("presses", 50);
        if (presses)
            out.push({ title: "Button wizard", name: nameOf(presses), line: Number(presses.presses).toLocaleString(Qt.locale("en_GB"), "f", 0) + " buttons" });
        const laugh = top("loudest", 0.3);
        if (laugh)
            out.push({ title: "Loudest laugh", name: nameOf(laugh), line: "the room heard it" });
        const talk = top("talkMs", 60000);
        if (talk)
            out.push({ title: "Most to say", name: nameOf(talk), line: lengthText(talk.talkMs / 60000) + " of talking" });
        const emotes = top("emotes", 3);
        if (emotes)
            out.push({ title: "Emote star", name: nameOf(emotes), line: emotes.emotes + " emotes" });
        return out.slice(0, 4);
    }
    function tallyOf(p) {
        const list = card.numbers && card.numbers.players ? card.numbers.players : [];
        for (const t of list)
            if (t.name && t.name === p.name)
                return t;
        return { talkMs: 0, presses: 0 };
    }

    // ---- where things stand (recap.js's numbers)

    readonly property int fx: 48
    readonly property int fy: 48
    readonly property int fw: width - 96
    readonly property int fh: kind === "moment" ? Math.round(fw * 4 / 5) : Math.round(fw * 9 / 16)
    readonly property var shown: (people || []).slice(0, kind === "numbers" ? 5 : 6)
    readonly property int face: kind === "evening" ? (shown.length > 4 ? 120 : 144) : (shown.length > 4 ? 100 : 116)
    readonly property int peopleTop: kind === "evening" ? fy + fh + 248 : fy + fh + 122
    readonly property int slot: Math.round(face * (shown.length > 4 ? 1.14 : 1.36))
    function slotX(i) {
        const gap = shown.length > 4 ? 18 : 40;
        const total = shown.length * slot + (shown.length - 1) * gap;
        return (width - total) / 2 + i * (slot + gap);
    }
    // The evening in numbers: the curve's box, the rows
    readonly property int gx: 72
    readonly property int gy: 236
    readonly property int gw: width - 144
    readonly property int gh: 300
    readonly property int rowTop: gy + gh + 92
    readonly property int rowH: shown.length > 4 ? 66 : 78

    TextMetrics {
        id: brandName
        font.family: card.family
        font.pixelSize: 36
        font.weight: Font.ExtraBold
        text: "ControlTogether"
    }
    readonly property real footX: (width - (56 + 18 + brandName.advanceWidth)) / 2

    onKindChanged: art.requestPaint()
    onFrameChanged: {
        if (frame !== "")
            art.loadImage(frame);
        art.requestPaint();
    }
    onPeopleChanged: art.requestPaint()
    onNumbersChanged: art.requestPaint()
    onWordsChanged: art.requestPaint()
    onFamilyChanged: art.requestPaint()

    // The game's picture's own size (the canvas draws the part of it that covers the box)
    Image {
        id: frameSize
        visible: false
        source: card.frame
        readonly property real frameW: sourceSize.width
        readonly property real frameH: sourceSize.height
        onStatusChanged: if (status === Image.Ready) art.requestPaint()
    }

    Canvas {
        id: art
        anchors.fill: parent
        renderTarget: Canvas.Image
        smooth: true
        antialiasing: true
        onImageLoaded: requestPaint()
        Component.onCompleted: if (card.frame !== "") loadImage(card.frame)

        function font(weight, size) {
            return weight + " " + size + "px \"" + card.family + "\"";
        }
        function roundRect(ctx, x, y, w, h, r) {
            ctx.beginPath();
            ctx.moveTo(x + r, y);
            ctx.arcTo(x + w, y, x + w, y + h, r);
            ctx.arcTo(x + w, y + h, x, y + h, r);
            ctx.arcTo(x, y + h, x, y, r);
            ctx.arcTo(x, y, x + w, y, r);
            ctx.closePath();
        }
        function fit(ctx, text, max) {
            let t = String(text || "");
            if (ctx.measureText(t).width <= max)
                return t;
            while (t.length > 1 && ctx.measureText(t + "…").width > max)
                t = t.slice(0, -1);
            return t + "…";
        }
        function brandGradient(ctx, x0, x1) {
            const g = ctx.createLinearGradient(x0, 0, x1, 0);
            g.addColorStop(0, card.brandFrom);
            g.addColorStop(1, card.brandTo);
            return g;
        }
        function ground(ctx) {
            ctx.fillStyle = card.ground;
            ctx.fillRect(0, 0, card.width, card.height);
            const glow = (x, y, r, colour) => {
                const g = ctx.createRadialGradient(x, y, 0, x, y, r);
                g.addColorStop(0, colour);
                g.addColorStop(1, Qt.rgba(12 / 255, 10 / 255, 29 / 255, 0));
                ctx.fillStyle = g;
                ctx.fillRect(0, 0, card.width, card.height);
            };
            glow(140, 760, 620, Qt.rgba(140 / 255, 82 / 255, 1, 0.30));
            glow(980, 1180, 560, Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.22));
        }
        function gamePicture(ctx, x, y, w, h, r, shadeFrom) {
            ctx.save();
            roundRect(ctx, x, y, w, h, r);
            ctx.clip();
            const band = ctx.createLinearGradient(0, y, 0, y + h);
            band.addColorStop(0, card.brandFrom);
            band.addColorStop(1, card.brandTo);
            ctx.fillStyle = band;
            ctx.fillRect(x, y, w, h);
            if (card.frame !== "" && isImageLoaded(card.frame) && frameSize.frameW > 0 && frameSize.frameH > 0) {
                // object-fit: cover, the part taken never past the picture's edge
                const iw = frameSize.frameW, ih = frameSize.frameH;
                const s = Math.max(w / iw, h / ih);
                const sw = Math.min(iw, Math.floor(w / s)), sh = Math.min(ih, Math.floor(h / s));
                ctx.drawImage(card.frame, Math.floor((iw - sw) / 2), Math.floor((ih - sh) / 2), sw, sh, x, y, w, h);
            }
            const shade = ctx.createLinearGradient(0, y + h * shadeFrom, 0, y + h);
            shade.addColorStop(0, Qt.rgba(6 / 255, 5 / 255, 16 / 255, 0));
            shade.addColorStop(1, Qt.rgba(6 / 255, 5 / 255, 16 / 255, 0.85));
            ctx.fillStyle = shade;
            ctx.fillRect(x, y, w, h);
            ctx.restore();
            ctx.strokeStyle = Qt.rgba(1, 1, 1, 0.12);
            ctx.lineWidth = 2;
            roundRect(ctx, x + 1, y + 1, w - 2, h - 2, r - 1);
            ctx.stroke();
        }
        function chip(ctx, text, x, y, size, brand) {
            ctx.font = font(800, size);
            const h = Math.round(size * 1.75);
            const w = ctx.measureText(text).width + size * 1.3;
            ctx.fillStyle = brand ? brandGradient(ctx, x, x + w) : Qt.rgba(1, 1, 1, 0.16);
            roundRect(ctx, x, y, w, h, h / 2);
            ctx.fill();
            ctx.fillStyle = "#ffffff";
            ctx.textAlign = "left";
            ctx.textBaseline = "middle";
            ctx.fillText(text, x + size * 0.65, y + h / 2 + 1);
            return w;
        }
        // Letters set apart (a canvas here has no letter spacing of its own): one by one, centred
        function kicker(ctx, text, y, size) {
            ctx.font = font(800, size);
            ctx.textBaseline = "alphabetic";
            ctx.textAlign = "left";
            const spacing = Math.round(size / 5);
            let width = 0;
            for (const ch of text)
                width += ctx.measureText(ch).width + spacing;
            let x = card.width / 2 - width / 2;
            const g = ctx.createLinearGradient(x, 0, x + width, 0);
            g.addColorStop(0, "#a77bff");
            g.addColorStop(1, card.brandTo);
            ctx.fillStyle = g;
            for (const ch of text) {
                ctx.fillText(ch, x, y);
                x += ctx.measureText(ch).width + spacing;
            }
        }
        function shadowText(ctx, text, x, y, blur) {
            ctx.shadowColor = Qt.rgba(0, 0, 0, 0.6);
            ctx.shadowBlur = blur;
            ctx.fillText(text, x, y);
            ctx.shadowBlur = 0;
            ctx.shadowColor = "transparent";
        }
        function footer(ctx) {
            const foot = card.height - 72;
            ctx.textBaseline = "alphabetic";
            ctx.textAlign = "left";
            ctx.font = font(800, 36);
            ctx.fillStyle = card.textColour;
            ctx.fillText("ControlTogether", card.footX + 56 + 18, foot - 4);
            ctx.textAlign = "center";
            ctx.font = font(600, 24);
            ctx.fillStyle = card.soft;
            ctx.fillText("Play together online, free · controltogether.com", card.width / 2, foot + 44);
        }
        function peopleNames(ctx) {
            ctx.textAlign = "center";
            ctx.textBaseline = "alphabetic";
            ctx.font = font(700, Math.round(card.face * 0.23));
            for (let i = 0; i < card.shown.length; i++) {
                const cx = card.slotX(i) + card.slot / 2;
                // In their nameplate's colours, as the page's recap.js draws it (nameplates.mjs fillName)
                const name = card.shown[i].name || "";
                if (Chiaki.skins)
                    Plates.addPlatesOf(Chiaki.skins.platesRevision, () => Chiaki.skins.servedPlates || []);
                Plates.fillName(ctx, name ? Plates.nameplateOf(card.shown[i].plate || "") : null, fit(ctx, name || "A friend", card.slot + 10),
                    cx, card.peopleTop + card.face + card.face * 0.52, card.textColour);
            }
        }

        function evening(ctx) {
            gamePicture(ctx, card.fx, card.fy, card.fw, card.fh, 36, 0.45);
            let tx = card.fx + 40;
            const ty = card.fy + card.fh - 44;
            if (card.consoleName !== "")
                tx += chip(ctx, card.consoleName, tx, ty - 34, 26, false) + 18;
            if (card.game !== "") {
                ctx.font = font(800, 58);
                ctx.fillStyle = "#ffffff";
                ctx.textAlign = "left";
                ctx.textBaseline = "alphabetic";
                shadowText(ctx, fit(ctx, card.game, card.fx + card.fw - 40 - tx), tx, ty + 6, 18);
            }
            kicker(ctx, ("GAME NIGHT · " + dayText()).toUpperCase(), card.fy + card.fh + 92, 26);
            ctx.font = font(800, 72);
            ctx.fillStyle = card.textColour;
            ctx.textAlign = "center";
            ctx.fillText(lengthText(card.minutes) + " together", card.width / 2, card.fy + card.fh + 176);
            peopleNames(ctx);
        }

        function moment(ctx) {
            gamePicture(ctx, card.fx, card.fy, card.fw, card.fh, 36, 0.5);
            const r = card.rank || 1;
            chip(ctx, "★  " + (r <= 3 ? "HIGHLIGHT " + r : "MOMENT") + " · " + atText(card.minute).toUpperCase(), card.fx + 36, card.fy + 36, 24, true);
            ctx.font = font(800, 76);
            ctx.fillStyle = "#ffffff";
            ctx.textAlign = "left";
            ctx.textBaseline = "alphabetic";
            const said = card.words !== "" ? card.words : (card.highlightWords[card.momentKind] || card.highlightWords.loud);
            shadowText(ctx, fit(ctx, said, card.fw - 80), card.fx + 40, card.fy + card.fh - 52, 22);
            const line = [card.game, card.consoleName, dayText()].filter((s) => !!s).join(" · ");
            kicker(ctx, line.toUpperCase(), card.fy + card.fh + 72, 24);
            peopleNames(ctx);
        }

        function inNumbers(ctx) {
            kicker(ctx, ("THE EVENING IN NUMBERS · " + dayText()).toUpperCase(), 104, 24);
            ctx.font = font(800, 64);
            ctx.fillStyle = card.textColour;
            ctx.textAlign = "center";
            ctx.textBaseline = "alphabetic";
            const title = card.game !== "" ? lengthText(card.minutes) + " of " + card.game : lengthText(card.minutes) + " together";
            ctx.fillText(fit(ctx, title, card.width - 120), card.width / 2, 182);

            // How lively each minute was: a soft hill in the brand's colours, the highlights as stars on it
            const gx = card.gx, gy = card.gy, gw = card.gw, gh = card.gh;
            const curve = card.numbers && card.numbers.curve && card.numbers.curve.length ? card.numbers.curve : [0];
            const n = curve.length;
            const px = (i) => gx + (n === 1 ? gw / 2 : (gw * i) / (n - 1));
            const py = (v) => gy + gh - (gh * Math.max(0, Math.min(100, v))) / 100;
            roundRect(ctx, gx - 24, gy - 24, gw + 48, gh + 76, 28);
            ctx.fillStyle = Qt.rgba(1, 1, 1, 0.04);
            ctx.fill();
            const path = () => {
                ctx.beginPath();
                ctx.moveTo(px(0), py(curve[0]));
                for (let i = 1; i < n; i++) {
                    const mid = (px(i - 1) + px(i)) / 2;
                    ctx.bezierCurveTo(mid, py(curve[i - 1]), mid, py(curve[i]), px(i), py(curve[i]));
                }
            };
            path();
            ctx.lineTo(px(n - 1), gy + gh);
            ctx.lineTo(px(0), gy + gh);
            ctx.closePath();
            const fill = ctx.createLinearGradient(0, gy, 0, gy + gh);
            fill.addColorStop(0, Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.55));
            fill.addColorStop(1, Qt.rgba(140 / 255, 82 / 255, 1, 0.05));
            ctx.fillStyle = fill;
            ctx.fill();
            path();
            const line = ctx.createLinearGradient(gx, 0, gx + gw, 0);
            line.addColorStop(0, "#a77bff");
            line.addColorStop(1, card.brandTo);
            ctx.strokeStyle = line;
            ctx.lineWidth = 5;
            ctx.lineJoin = "round";
            ctx.stroke();
            // Time along the bottom
            ctx.font = font(600, 20);
            ctx.fillStyle = card.soft;
            ctx.textAlign = "center";
            const every = n > 90 ? 30 : n > 30 ? 15 : 5;
            for (let m = 0; m < n; m += every)
                ctx.fillText(m >= 60 ? Math.floor(m / 60) + ":" + String(m % 60).padStart(2, "0") : m + " min", px(m), gy + gh + 36);
            // The stars, with a word
            for (const s of card.stars || []) {
                const i = Math.max(0, Math.min(n - 1, Math.round(s.minute)));
                const x = px(i);
                const y = py(curve[i]) - 10;
                ctx.fillStyle = "#ffffff";
                ctx.font = font(800, 34);
                ctx.shadowColor = Qt.rgba(240 / 255, 70 / 255, 155 / 255, 0.9);
                ctx.shadowBlur = 16;
                ctx.fillText("★", x, y);
                ctx.shadowBlur = 0;
                ctx.shadowColor = "transparent";
                ctx.font = font(700, 20);
                ctx.fillStyle = card.textColour;
                ctx.fillText(card.starWords[s.kind] || "", x, y - 34);
            }

            // Everybody: name, how long they talked, how many buttons
            const tallies = card.numbers && card.numbers.players ? card.numbers.players : [];
            let maxTalk = 1, maxPress = 1;
            for (const t of tallies) {
                maxTalk = Math.max(maxTalk, t.talkMs || 0);
                maxPress = Math.max(maxPress, t.presses || 0);
            }
            ctx.font = font(700, 20);
            ctx.fillStyle = card.soft;
            ctx.textAlign = "left";
            ctx.textBaseline = "alphabetic";
            ctx.fillText("TALKED", 470, card.rowTop - 14);
            ctx.fillText("BUTTONS", 770, card.rowTop - 14);
            for (let i = 0; i < card.shown.length; i++) {
                const p = card.shown[i];
                const y = card.rowTop + i * card.rowH;
                const cy = y + card.rowH / 2 - 4;
                const face = card.rowH - 22;
                ctx.font = font(700, 28);
                ctx.fillStyle = card.textColour;
                ctx.textAlign = "left";
                ctx.textBaseline = "middle";
                ctx.fillText(fit(ctx, p.name || "A friend", 210), 72 + face + 62, cy);
                const t = tallyOf(p);
                const bar = (x, w, value, max, said) => {
                    ctx.fillStyle = Qt.rgba(1, 1, 1, 0.07);
                    roundRect(ctx, x, cy - 13, w, 26, 13);
                    ctx.fill();
                    ctx.fillStyle = brandGradient(ctx, x, x + w);
                    roundRect(ctx, x, cy - 13, Math.max(26, (w * value) / max), 26, 13);
                    ctx.fill();
                    ctx.font = font(700, 20);
                    ctx.fillStyle = card.textColour;
                    ctx.fillText(said, x + w + 14, cy + 1);
                };
                bar(470, 160, t.talkMs || 0, maxTalk, lengthText((t.talkMs || 0) / 60000));
                bar(770, 140, t.presses || 0, maxPress, Number(t.presses || 0).toLocaleString(Qt.locale("en_GB"), "f", 0));
            }
            ctx.textBaseline = "alphabetic";

            // The awards, and a few numbers of the evening
            const won = awards();
            const ay = card.rowTop + card.shown.length * card.rowH + 40;
            const aw = (card.width - 96 - (won.length - 1) * 16) / Math.max(1, won.length);
            for (let i = 0; i < won.length; i++) {
                const a = won[i];
                const x = 48 + i * (aw + 16);
                ctx.fillStyle = Qt.rgba(1, 1, 1, 0.05);
                roundRect(ctx, x, ay, aw, 112, 22);
                ctx.fill();
                ctx.strokeStyle = Qt.rgba(167 / 255, 123 / 255, 1, 0.35);
                ctx.lineWidth = 2;
                roundRect(ctx, x + 1, ay + 1, aw - 2, 110, 21);
                ctx.stroke();
                // The title with its letters set apart, centred in the box
                ctx.font = font(800, 18);
                const title = a.title.toUpperCase();
                let tw = 0;
                for (const ch of title)
                    tw += ctx.measureText(ch).width + 3;
                let lx = x + aw / 2 - tw / 2;
                ctx.textAlign = "left";
                ctx.fillStyle = "#cdb6ff";
                for (const ch of title) {
                    ctx.fillText(ch, lx, ay + 34);
                    lx += ctx.measureText(ch).width + 3;
                }
                ctx.textAlign = "center";
                ctx.font = font(800, 30);
                ctx.fillStyle = card.textColour;
                ctx.fillText(fit(ctx, a.name, aw - 24), x + aw / 2, ay + 70);
                ctx.font = font(600, 18);
                ctx.fillStyle = card.soft;
                ctx.fillText(fit(ctx, a.line, aw - 24), x + aw / 2, ay + 96);
            }
            const facts = [];
            const laughs = card.numbers ? card.numbers.laughs || 0 : 0;
            if (laughs)
                facts.push(laughs === 1 ? "everybody laughed once" : "everybody laughed " + laughs + " times");
            const quiet = card.numbers ? card.numbers.longestQuietMs || 0 : 0;
            if (quiet >= 60000)
                facts.push("the longest quiet: " + lengthText(quiet / 60000));
            if (facts.length) {
                ctx.textAlign = "center";
                ctx.font = font(600, 24);
                ctx.fillStyle = card.soft;
                const said = facts.join(" · ");
                ctx.fillText(said.charAt(0).toUpperCase() + said.slice(1), card.width / 2, Math.min(card.height - 170, ay + (won.length ? 160 : 20)));
            }
        }

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            ground(ctx);
            if (card.kind === "moment")
                moment(ctx);
            else if (card.kind === "numbers")
                inNumbers(ctx);
            else
                evening(ctx);
            footer(ctx);
        }
    }

    // ---- everybody: pictures and controllers over the canvas

    // The evening's and a moment's cards: a row of pictures, the controller in front of each
    Repeater {
        model: card.kind === "numbers" ? [] : card.shown
        Item {
            id: who
            required property var modelData
            required property int index
            readonly property real cx: card.slotX(index) + card.slot / 2
            readonly property real cy: card.peopleTop + card.face / 2
            readonly property real ring: Math.max(3, card.face / 22)

            C.Avatar {
                x: who.cx - card.face / 2 - who.ring - 2
                y: who.cy - card.face / 2 - who.ring - 2
                width: card.face + 2 * (who.ring + 2)
                height: width
                source: who.modelData.avatarUrl || ""
                name: who.modelData.name || ""
                ringColor: card.ground
                ringWidth: who.ring
            }

            // Their nameplate round the picture, as the page draws it (recap.js people())
            C.Nameplate {
                x: who.cx - width / 2
                y: who.cy - height / 2
                radius: card.face / 2 + 2
                plateId: who.modelData.plate || ""
            }

            C.PadBadge {
                readonly property bool skin: !!who.modelData.pad && who.modelData.pad.kind === "skin"
                width: Math.round(card.face * (skin ? 1.02 : 0.9))
                x: who.cx + card.face * 0.4 - width / 2
                y: who.cy + card.face * 0.3 - height / 2
                rotation: -10
                pad: who.modelData.pad || null
                store: who.modelData.store || ""
                visible: ready
                layer.enabled: visible
                layer.effect: MultiEffect {
                    shadowEnabled: true
                    shadowColor: Qt.rgba(0, 0, 0, 0.55)
                    shadowVerticalOffset: card.face / 22
                    shadowBlur: 0.5
                }
            }
        }
    }

    // The evening in numbers: a picture and a controller at the start of each row
    Repeater {
        model: card.kind === "numbers" ? card.shown : []
        Item {
            id: row
            required property var modelData
            required property int index
            readonly property real cy: card.rowTop + index * card.rowH + card.rowH / 2 - 4
            readonly property real face: card.rowH - 22

            C.Avatar {
                x: 72
                y: row.cy - row.face / 2
                width: row.face
                height: row.face
                source: row.modelData.avatarUrl || ""
                name: row.modelData.name || ""
            }

            C.PadBadge {
                readonly property bool skin: !!row.modelData.pad && row.modelData.pad.kind === "skin"
                width: skin ? 64 : 56
                x: 72 + row.face + 18 - width / 2
                y: row.cy + 8 - height / 2
                rotation: -10
                pad: row.modelData.pad || null
                store: row.modelData.store || ""
                visible: ready
            }
        }
    }

    // The app's icon in the footer, with round corners
    Item {
        x: card.footX
        y: card.height - 72 - 44
        width: 56
        height: 56
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: iconMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        Image {
            anchors.fill: parent
            source: C.Theme.iconBase + "app-icon.svg"
            sourceSize.width: 112
            sourceSize.height: 112
        }
    }

    Rectangle {
        id: iconMask
        width: 56
        height: 56
        radius: 14
        visible: false
        layer.enabled: true
    }
}
