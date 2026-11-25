// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// How an alert card comes and goes, and what flies around it (docs/stream-scenes.md, "Alerts
// in a look"). One script for both drawings of the alerts: StreamAlert.qml imports it, and the
// OBS page loads it as /alertmotion.js (gui/res/overlay/alerts.js). Nothing in here runs an
// animation of its own: where the card is, how it is turned and how much of it shows, where
// each particle is, are all worked out from the milliseconds since the card came (or began to
// go), so that the app's stream and OBS draw the same at the same moment.
//
// Plain functions and `var` at the top: the same file runs in Qt's JavaScript and in a browser.
// The particles' shapes are SVG paths in a box of -50..50, made of lines and cubic curves only
// (no arcs), filled; each has up to three layers in its colour, lighter, darker or white.

/* exported ENTRANCES, PARTICLES, inMs, outMs, card, mainText, textLength, typedText, still, shakes,
   shake, halo, rest, particleCount, particleShape, particleColor, particle, tint, seg, skinLayout, skinMain, skinTop,
   fitScale, skinMoves, bigScale, motion, backdrop, burstDot, block, blockCount, hexMix */

var ENTRANCES = ['slide', 'pop', 'drop', 'rise', 'zoom', 'swing', 'flicker', 'glitch', 'wipe', 'typewriter'];
var PARTICLES = ['sparkles', 'stars', 'snow', 'petals', 'embers', 'bubbles', 'pixels', 'sparks', 'confetti', 'notes',
    'leaves', 'raindrops', 'bats', 'glints', 'bolts', 'none'];

// ------------------------------------------------------------------ small things

function clamp(x, a, b) {
    return x < a ? a : x > b ? b : x;
}

/** How far `t` is through [a, b]: 0 before, 1 after. */
function seg(t, a, b) {
    return clamp((t - a) / (b - a), 0, 1);
}

function outBack(k, s) {
    var o = s === undefined ? 1.70158 : s;
    var x = k - 1;
    return 1 + (o + 1) * x * x * x + o * x * x;
}

function outCubic(k) {
    var x = 1 - k;
    return 1 - x * x * x;
}

function inCubic(k) {
    return k * k * k;
}

function inQuad(k) {
    return k * k;
}

function inOutCubic(k) {
    return k < 0.5 ? 4 * k * k * k : 1 - Math.pow(-2 * k + 2, 3) / 2;
}

function outExpo(k) {
    return k >= 1 ? 1 : 1 - Math.pow(2, -10 * k);
}

function outBounce(k) {
    var n = 7.5625, d = 2.75;
    if (k < 1 / d)
        return n * k * k;
    if (k < 2 / d) {
        k -= 1.5 / d;
        return n * k * k + 0.75;
    }
    if (k < 2.5 / d) {
        k -= 2.25 / d;
        return n * k * k + 0.9375;
    }
    k -= 2.625 / d;
    return n * k * k + 0.984375;
}

/** The same "random" number for (i, k) everywhere, 0..1: an integer hash, no Math.random(). */
function rnd(i, k) {
    var h = (Math.imul(i + 1, 374761393) + Math.imul(k + 1, 668265263)) | 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    h = h ^ (h >>> 16);
    return (h >>> 0) / 4294967296;
}

function wrap(v, n) {
    return ((v % n) + n) % n;
}

/** A value of `frames` = [[ms, value], ...] held until the next one. */
function steps(frames, k) {
    var v = frames[0][1];
    for (var i = 0; i < frames.length && frames[i][0] <= k; i++)
        v = frames[i][1];
    return v;
}

// ------------------------------------------------------------------ the card

/**
 * Each entrance's times at speed 1, in ms: how long the card takes to come and to go. The
 * typewriter writes on after it has come: 38 ms a letter, at most 1100 ms.
 */
var TIMES = {
    slide: [260, 260], pop: [420, 240], drop: [720, 380], rise: [560, 360], zoom: [480, 320],
    swing: [1100, 420], flicker: [760, 480], glitch: [560, 420], wipe: [620, 460], typewriter: [200, 420],
    unroll: [720, 460], stamp: [560, 380], flip: [640, 420], assemble: [940, 640], mist: [820, 520]
};

function known(entrance) {
    return TIMES[entrance] ? entrance : 'slide';
}

function typeMs(len) {
    return Math.min(1100, 38 * Math.max(0, len || 0));
}

/** How long the card takes to come, in ms at `speed`; `len`: the length of its title (typewriter). */
function inMs(entrance, speed, len) {
    var e = known(entrance);
    return (TIMES[e][0] + (e === 'typewriter' ? typeMs(len) : 0)) / (speed || 1);
}

function outMs(entrance, speed) {
    return TIMES[known(entrance)][1] / (speed || 1);
}

/** The card at rest. */
function rest() {
    return {
        o: 1, x: 0, y: 0, s: 1, sx: 1, sy: 1, r: 0, oy: 0.5,
        clipL: 0, clipR: 1, edge: 0, ghost: 0, scan: -1, typed: 1, caret: false,
        clipT: 0, clipB: 1, rods: 0, burst: -1, rotY: 0, blocks: -1, blur: 0
    };
}

/**
 * The card `ms` after it began to come (out false) or to go (out true), at `speed`:
 *   o        opacity
 *   x, y     where it is, in px from where it rests
 *   s        its size (1: as it is), sx and sy on top of that, across and up
 *   r        turned by, in degrees
 *   oy       where it turns and grows: 0 its top edge, 0.5 its middle, 1 its bottom edge,
 *            always in the middle across
 *   clipL, clipR   what shows of it, from the left: 0..1 of its width and a margin of 80 px
 *            on each side (0 and 1: all of it)
 *   edge     the wipe's bright edge, 0..1 (at clipR when it comes, clipL when it goes)
 *   ghost    the glitch's two coloured ghosts, px to each side (0: none)
 *   scan     a glitch's bar across it, 0..1 of its height (below 0: none)
 *   typed    how much of its title is written (0..1); caret: the typing caret after it
 *   clipT, clipB   what shows of it from the top: 0..1 of its height (unroll)
 *   rods     the two rods of an unrolling scroll at clipT and clipB, 0..1
 *   burst    a stamp's burst of dust, 0..1 of its time (below 0: none); see burstDot()
 *   rotY     turned about its upright middle line, degrees, seen in perspective (flip)
 *   blocks   ms into its assembling (below 0: none); see block()
 *   blur     out of focus by, px (mist)
 */
function card(entrance, ms, out, speed, len) {
    var e = known(entrance);
    var k = Math.max(0, ms) * (speed || 1);
    var c = rest();
    var j, p;
    if (!out) {
        if (k >= TIMES[e][0] + (e === 'typewriter' ? typeMs(len) : 0))
            return c;
        switch (e) {
        case 'slide':
            // The app's own: down a little with an overshoot, fading in
            c.o = seg(k, 0, 220);
            c.y = -40 * (1 - outBack(seg(k, 0, 260)));
            break;
        case 'pop':
            c.o = seg(k, 0, 140);
            c.s = 0.55 + 0.45 * outBack(seg(k, 0, 420), 2.6);
            break;
        case 'drop':
            // Falls from above and bounces, squashed a little where it lands
            p = seg(k, 0, 720);
            c.o = seg(k, 0, 120);
            c.y = -300 * (1 - outBounce(p));
            j = Math.exp(-Math.pow((p - 0.3636) / 0.045, 2)) + 0.4 * Math.exp(-Math.pow((p - 0.7273) / 0.035, 2));
            c.sy = 1 - 0.08 * j;
            c.sx = 1 + 0.05 * j;
            c.oy = 1;
            break;
        case 'rise':
            p = outCubic(seg(k, 0, 560));
            c.o = seg(k, 0, 320);
            c.y = 90 * (1 - p);
            c.s = 0.96 + 0.04 * p;
            break;
        case 'zoom':
            // From the viewer onto the stream
            c.o = seg(k, 0, 160);
            c.s = 1 + 1.2 * (1 - outExpo(seg(k, 0, 480)));
            break;
        case 'swing':
            // Hung from its top edge, swinging out
            c.o = seg(k, 0, 160);
            c.oy = 0;
            c.y = -30 * (1 - outCubic(seg(k, 0, 300)));
            c.r = -16 * Math.exp(-k / 260) * Math.cos(2 * Math.PI * k / 760) * (1 - seg(k, 900, 1100));
            break;
        case 'flicker':
            // A neon sign coming on
            c.o = steps([[0, 0], [60, 0.9], [90, 0.1], [170, 1], [200, 0.2], [260, 0.85], [330, 0.35], [360, 1], [450, 0.6], [520, 1]], k);
            break;
        case 'glitch':
            j = Math.floor(k / 40);
            p = 1 - seg(k, 0, 560);
            c.o = steps([[0, 0], [40, 1], [80, 0.45], [120, 1], [200, 0.7], [240, 1]], k);
            c.x = (rnd(j, 1) * 2 - 1) * 30 * p;
            c.sx = 1 + (rnd(j, 2) - 0.5) * 0.08 * p;
            c.ghost = k < 500 ? 4 + 10 * p * (0.5 + rnd(j, 3)) : 0;
            c.scan = k < 480 && rnd(j, 5) > 0.3 ? rnd(j, 4) : -1;
            break;
        case 'wipe':
            c.clipR = inOutCubic(seg(k, 0, 620));
            c.edge = Math.min(1, 6 * c.clipR, 6 * (1 - c.clipR));
            break;
        case 'typewriter':
            c.o = seg(k, 0, 180);
            c.s = 0.97 + 0.03 * outCubic(seg(k, 0, 260));
            c.typed = typeMs(len) > 0 ? seg(k, 200, 200 + typeMs(len)) : 1;
            c.caret = true;
            break;
        case 'unroll':
            // Opens from its middle line like a scroll, a rod at each edge
            p = outCubic(seg(k, 40, 620));
            c.o = seg(k, 0, 60);
            c.clipT = 0.5 - 0.5 * p;
            c.clipB = 0.5 + 0.5 * p;
            c.rods = 1 - seg(k, 560, 720);
            break;
        case 'stamp':
            // Down hard from above, larger, then a squash and a burst of dust where it lands
            p = seg(k, 0, 200);
            c.o = seg(k, 0, 90);
            c.s = 1.75 - 0.75 * inQuad(p);
            c.y = -70 * (1 - inQuad(p));
            j = Math.sin(Math.PI * seg(k, 200, 330));
            c.sy = 1 - 0.07 * j;
            c.sx = 1 + 0.045 * j;
            c.oy = 1;
            c.burst = k >= 200 ? seg(k, 200, 560) : -1;
            break;
        case 'flip':
            c.o = seg(k, 0, 120);
            c.rotY = 88 * (1 - outBack(seg(k, 0, 640), 1.3));
            break;
        case 'assemble':
            // Blocks fly together into its shape, then it is there
            c.blocks = k;
            c.o = seg(k, 600, 880);
            break;
        case 'mist':
            p = outCubic(seg(k, 0, 760));
            c.o = Math.min(1, seg(k, 0, 600) * 1.1);
            c.blur = 18 * (1 - p);
            c.x = -46 * (1 - p);
            c.s = 1.04 - 0.04 * p;
            break;
        }
        return c;
    }
    if (k >= TIMES[e][1]) {
        c.o = 0;
        return c;
    }
    switch (e) {
    case 'slide':
        c.o = 1 - seg(k, 0, 220);
        c.y = -40 * outBack(seg(k, 0, 260));
        break;
    case 'pop':
        c.s = 1 + 0.06 * seg(k, 0, 70) - 0.36 * inCubic(seg(k, 70, 240));
        c.o = 1 - seg(k, 90, 240);
        break;
    case 'drop':
        p = seg(k, 0, 380);
        c.y = 170 * inQuad(p);
        c.r = 5 * inQuad(p);
        c.o = 1 - seg(k, 120, 380);
        break;
    case 'rise':
        p = seg(k, 0, 360);
        c.y = -60 * inCubic(p);
        c.o = 1 - p;
        break;
    case 'zoom':
        c.s = 1 + 0.6 * inCubic(seg(k, 0, 320));
        c.o = 1 - seg(k, 60, 320);
        break;
    case 'swing':
        p = seg(k, 0, 420);
        c.oy = 0;
        c.r = 12 * inQuad(p);
        c.y = 90 * inQuad(p);
        c.o = 1 - seg(k, 100, 420);
        break;
    case 'flicker':
        c.o = steps([[0, 1], [50, 0.3], [100, 0.9], [170, 0.1], [230, 0.7], [280, 0], [340, 0.4], [380, 0]], k);
        break;
    case 'glitch':
        // Jitters, then goes out like an old screen: to a line, then nothing
        j = Math.floor(k / 40);
        p = seg(k, 0, 260);
        if (k < 260) {
            c.x = (rnd(j, 6) * 2 - 1) * 26 * p;
            c.ghost = 4 + 12 * p * (0.5 + rnd(j, 7));
            c.scan = rnd(j, 9) > 0.35 ? rnd(j, 8) : -1;
            c.o = rnd(j, 10) > 0.8 ? 0.5 : 1;
        } else {
            p = seg(k, 260, 400);
            c.sy = Math.max(0.012, 1 - outCubic(p));
            c.sx = 1 + 0.15 * p;
            c.o = 1 - seg(k, 380, 420);
        }
        break;
    case 'wipe':
        c.clipL = inOutCubic(seg(k, 0, 460));
        c.edge = Math.min(1, 6 * c.clipL, 6 * (1 - c.clipL));
        break;
    case 'typewriter':
        // Erased again, then gone
        c.typed = 1 - seg(k, 0, 260);
        c.caret = k < 260;
        c.o = 1 - seg(k, 260, 420);
        break;
    case 'unroll':
        // Rolled up again to its middle line
        p = inCubic(seg(k, 0, 400));
        c.clipT = 0.5 * p;
        c.clipB = 1 - 0.5 * p;
        c.rods = seg(k, 0, 60);
        c.o = 1 - seg(k, 380, 460);
        break;
    case 'stamp':
        p = outCubic(seg(k, 0, 380));
        c.s = 1 + 0.25 * p;
        c.y = -40 * p;
        c.o = 1 - seg(k, 80, 380);
        break;
    case 'flip':
        c.rotY = -88 * inCubic(seg(k, 0, 420));
        c.o = 1 - seg(k, 300, 420);
        break;
    case 'assemble':
        c.blocks = k;
        c.o = 1 - seg(k, 0, 180);
        break;
    case 'mist':
        p = inQuad(seg(k, 0, 520));
        c.blur = 18 * p;
        c.x = 56 * p;
        c.o = 1 - seg(k, 60, 520);
        break;
    }
    return c;
}

/**
 * Dot i of a stamp's burst (14 of them) at `p` (0..1 of it), from the card's lower edge outwards,
 * in the card's own px (`w`, `h` its size): {x, y, d (diameter), o}.
 */
function burstDot(i, p, w, h) {
    var f = i / 13, side = f < 0.5 ? -1 : 1;
    var reach = 50 + 90 * rnd(i, 21);
    var e = outCubic(p);
    return {
        x: f * w + side * reach * e * (0.4 + Math.abs(f - 0.5) * 1.6),
        y: h - 4 - (18 + 40 * rnd(i, 22)) * e + 30 * p * p,
        d: (8 + 10 * rnd(i, 23)) * (1 + 1.6 * e),
        o: 0.7 * Math.pow(1 - p, 1.4)
    };
}

var BLOCK_COLS = 10, BLOCK_ROWS = 4;

function blockCount() {
    return BLOCK_COLS * BLOCK_ROWS;
}

/**
 * Block i of an assembling card `k` ms (at speed) into its coming (or going, when `out`), in the
 * card's own px: {x, y, w, h, r (degrees), o}. They fly from all around into a grid on the card.
 */
function block(i, k, out, w, h) {
    var col = i % BLOCK_COLS, row = Math.floor(i / BLOCK_COLS);
    var bw = w / BLOCK_COLS, bh = h / BLOCK_ROWS;
    var gx = col * bw, gy = row * bh;
    var dx = (rnd(i, 31) - 0.5) * 520 + (col - BLOCK_COLS / 2) * 22, dy = (rnd(i, 32) - 0.5) * 260 - 90;
    var delay = 260 * rnd(i, 33);
    var p, o;
    if (!out) {
        p = outCubic(seg(k, delay, delay + 440));
        o = seg(k, delay, delay + 120) * (1 - seg(k, 660, 900));
    } else {
        p = 1 - inCubic(seg(k, 120 + delay * 0.8, 120 + delay * 0.8 + 380));
        o = seg(k, 0, 90) * (1 - seg(k, 420 + delay * 0.5, 640));
    }
    var sc = 0.35 + 0.65 * p;
    return {
        x: gx + dx * (1 - p) + (1 - sc) * bw / 2, y: gy + dy * (1 - p) + (1 - sc) * bh / 2,
        w: bw * sc, h: bh * sc, r: (rnd(i, 34) - 0.5) * 220 * (1 - p), o: o
    };
}

/**
 * The line the typewriter writes: the big number, or the title or name; none for a hype
 * train's own card, which has no such line.
 */
function mainText(a) {
    if (!a)
        return '';
    if (a.big)
        return String(a.big);
    if (!a.wide && a.kind === 'hype')
        return '';
    return String(a.title || a.name || '');
}

/**
 * The letters of a text, a character outside the BMP (an emoji) as one: by hand, because Qt's
 * Array.from() of a string splits such a pair where a browser's does not.
 */
function letters(text) {
    var s = String(text || ''), out = [];
    for (var i = 0; i < s.length; i++) {
        var c = s.charCodeAt(i);
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < s.length) {
            var d = s.charCodeAt(i + 1);
            if (d >= 0xdc00 && d < 0xe000) {
                out.push(s.substr(i, 2));
                i++;
                continue;
            }
        }
        out.push(s.charAt(i));
    }
    return out;
}

/** Its length in letters (an emoji is one). */
function textLength(text) {
    return letters(text).length;
}

/** What shows of `text` when `typed` (0..1) of it is written, with the caret after it. */
function typedText(text, typed, caret) {
    var all = letters(text);
    var shown = typed >= 1 ? all.join('') : all.slice(0, Math.ceil(clamp(typed, 0, 1) * all.length)).join('');
    return caret ? shown + '|' : shown;
}

/**
 * Nothing more moves `ms` after the card began to come: it has come and shaken, and its
 * particles stand still (the app's own sparkles) or there are none. Drawing can rest then.
 */
function still(entrance, particles, ms, speed, len) {
    return (particles === 'sparkles' || particles === 'none') && ms > inMs(entrance, speed, len) + 700 / (speed || 1);
}

/** The big ones shake when the look wants it: raids, hype trains, five gifted subs or more. */
function shakes(a) {
    return !!a && (a.kind === 'raid' || a.kind === 'hype' || (a.kind === 'gift' && (a.count || 0) >= 5));
}

/** The shake, `ms` after the card has come: {x (px), r (degrees)}; still after 640 ms. */
function shake(ms, speed) {
    var k = Math.max(0, ms) * (speed || 1);
    if (ms <= 0 || k >= 640)
        return { x: 0, r: 0 };
    var d = Math.exp(-k / 170) * (1 - seg(k, 560, 640));
    return { x: 18 * d * Math.sin(2 * Math.PI * k / 72), r: 1.2 * d * Math.sin(2 * Math.PI * k / 96) };
}

/**
 * The halo behind a card for `glow` 0..1: shadow, the strength of its coloured shadow against
 * the app's own (1 at 0.5, the default; 2 at 1); wide, a wide glow behind it from 0.5 on (0..1).
 */
function halo(glow) {
    var g = glow === undefined ? 0.5 : glow;
    return { shadow: clamp(g * 2, 0, 2), wide: clamp((g - 0.5) * 2, 0, 1) };
}

// ------------------------------------------------------------------ shapes

function fmt(n) {
    return String(Math.round(n * 100) / 100);
}

/** An ellipse as four cubic curves, turned by `deg`, clockwise on screen. */
function ellipse(cx, cy, rx, ry, deg) {
    var k = 0.5522847498, a = (deg || 0) * Math.PI / 180, co = Math.cos(a), si = Math.sin(a);
    function p(x, y) {
        return fmt(cx + x * co - y * si) + ' ' + fmt(cy + x * si + y * co);
    }
    return 'M' + p(rx, 0) + ' C' + p(rx, ry * k) + ' ' + p(rx * k, ry) + ' ' + p(0, ry)
        + ' C' + p(-rx * k, ry) + ' ' + p(-rx, ry * k) + ' ' + p(-rx, 0)
        + ' C' + p(-rx, -ry * k) + ' ' + p(-rx * k, -ry) + ' ' + p(0, -ry)
        + ' C' + p(rx * k, -ry) + ' ' + p(rx, -ry * k) + ' ' + p(rx, 0) + ' Z';
}

/** A polygon, always clockwise on screen, so that parts of one layer add up and never cut holes. */
function poly(pts) {
    var area = 0, i;
    for (i = 0; i < pts.length; i++) {
        var a = pts[i], b = pts[(i + 1) % pts.length];
        area += a[0] * b[1] - b[0] * a[1];
    }
    var list = area < 0 ? pts.slice().reverse() : pts;
    var d = 'M' + fmt(list[0][0]) + ' ' + fmt(list[0][1]);
    for (i = 1; i < list.length; i++)
        d += ' L' + fmt(list[i][0]) + ' ' + fmt(list[i][1]);
    return d + ' Z';
}

function rect(x, y, w, h) {
    return poly([[x, y], [x + w, y], [x + w, y + h], [x, y + h]]);
}

/** Points turned by `deg` around (cx, cy), then moved by (dx, dy). */
function turn(pts, deg, cx, cy, dx, dy) {
    var a = deg * Math.PI / 180, co = Math.cos(a), si = Math.sin(a), out = [];
    for (var i = 0; i < pts.length; i++) {
        var x = pts[i][0] - cx, y = pts[i][1] - cy;
        out.push([cx + x * co - y * si + (dx || 0), cy + x * si + y * co + (dy || 0)]);
    }
    return out;
}

function scaled(pts, f) {
    var out = [];
    for (var i = 0; i < pts.length; i++)
        out.push([pts[i][0] * f, pts[i][1] * f]);
    return out;
}

function star(points, outer, inner) {
    var pts = [];
    for (var i = 0; i < points * 2; i++) {
        var a = -Math.PI / 2 + i * Math.PI / points, r = i % 2 ? inner : outer;
        pts.push([r * Math.cos(a), r * Math.sin(a)]);
    }
    return poly(pts);
}

function mirrored(d) {
    // An SVG path of absolute M, L, C and Z with every x negated
    return d.replace(/(-?\d+(?:\.\d+)?) (-?\d+(?:\.\d+)?)/g, function (m, x, y) {
        return fmt(-parseFloat(x)) + ' ' + y;
    });
}

var SPARKLE = 'M0 -50 L14 -14 L50 0 L14 14 L0 50 L-14 14 L-50 0 L-14 -14 Z';

/** Six arms with two branches each and a hexagon in the middle. */
function snowflake() {
    var d = poly(turn([[0, -9], [7.8, -4.5], [7.8, 4.5], [0, 9], [-7.8, 4.5], [-7.8, -4.5]], 0, 0, 0));
    var arm = [[-3.2, -6], [3.2, -6], [3.2, -48], [-3.2, -48]];
    var branch = [[-2.6, 0], [2.6, 0], [2.6, -17], [-2.6, -17]];
    // Two branches half way out, two shorter ones near the tip
    var branches = [[27, 1, 42], [27, 1, -42], [39, 0.62, 40], [39, 0.62, -40]];
    for (var i = 0; i < 6; i++) {
        d += ' ' + poly(turn(arm, i * 60, 0, 0));
        for (var b = 0; b < branches.length; b++)
            d += ' ' + poly(turn(turn(scaled(branch, branches[b][1]), branches[b][2], 0, 0, 0, -branches[b][0]), i * 60, 0, 0));
    }
    return d;
}

var BOLT = [[10, -50], [-19, 5], [-2, 5], [-13, 50], [23, -10], [5, -10], [19, -50]];

var MAPLE_RIGHT = [[0, -50], [9, -29], [24, -40], [21, -18], [46, -23], [34, -4], [43, 10], [18, 8], [22, 26], [4, 18], [2, 22], [2, 48]];

function maple() {
    var pts = MAPLE_RIGHT.slice();
    for (var i = MAPLE_RIGHT.length - 1; i >= 1; i--)
        pts.push([-MAPLE_RIGHT[i][0], MAPLE_RIGHT[i][1]]);
    return poly(pts);
}

function veins(lines, w) {
    // Thin quads from (x1, y1) to (x2, y2), wider at the start
    var d = '';
    for (var i = 0; i < lines.length; i++) {
        var l = lines[i], dx = l[2] - l[0], dy = l[3] - l[1], n = Math.sqrt(dx * dx + dy * dy) || 1;
        var nx = -dy / n, ny = dx / n;
        d += (d ? ' ' : '') + poly([[l[0] + nx * w, l[1] + ny * w], [l[2] + nx * w * 0.3, l[3] + ny * w * 0.3],
            [l[2] - nx * w * 0.3, l[3] - ny * w * 0.3], [l[0] - nx * w, l[1] - ny * w]]);
    }
    return d;
}

var BAT_WING_UP = 'M-5 -2 C-12 -16 -26 -30 -49 -33 C-45 -27 -44 -21 -46 -13 C-40 -16 -34 -15 -31 -9 C-25 -13 -18 -11 -14 -4 C-11 -6 -8 -4 -5 5 Z';
var BAT_WING_DOWN = 'M-5 -4 C-16 -7 -33 -3 -49 13 C-43 12 -38 15 -36 22 C-32 17 -26 17 -22 21 C-20 14 -14 11 -10 13 C-9 7 -7 2 -5 5 Z';

var SHAPES = {};

/**
 * The shape of particle i of a kind: {layers: [{d, tone, a, rule, frame}]}, at most three, in a
 * box of -50..50. tone: "c" its colour, "light", "dark" or "white"; a: its opacity; rule:
 * "evenodd" for a ring, else parts add up; frame: shown only in that frame (a bat's wings).
 */
function particleShape(kind, i) {
    var v = variant(kind, i);
    var key = kind + ':' + v;
    if (!SHAPES[key])
        SHAPES[key] = makeShape(kind, v);
    return SHAPES[key];
}

/** Which of a kind's shapes particle i has; the sides alternate with i, so these go by pairs. */
function variant(kind, i) {
    var pair = Math.floor(i / 2);
    switch (kind) {
    case 'snow': return pair % 4 === 0 ? 1 : 0;
    case 'confetti': return i % 3;
    case 'notes': return pair % 2;
    case 'leaves': return pair % 2;
    default: return 0;
    }
}

function L(d, tone, a, extra) {
    var l = { d: d, tone: tone, a: a === undefined ? 1 : a, rule: 'nonzero', frame: -1 };
    if (extra) {
        if (extra.rule) l.rule = extra.rule;
        if (extra.frame !== undefined) l.frame = extra.frame;
    }
    return l;
}

function makeShape(kind, v) {
    switch (kind) {
    case 'sparkles':
        return { layers: [L(SPARKLE, 'c')] };
    case 'stars':
        return { layers: [L(star(5, 50, 21), 'c'), L(star(5, 22, 9.5), 'light', 0.85)] };
    case 'snow':
        if (v === 1)
            return { layers: [L(snowflake(), 'c', 0.95), L(ellipse(0, 0, 5, 5), 'white', 0.8)] };
        return { layers: [L(ellipse(0, 0, 44, 44), 'c', 0.16), L(ellipse(0, 0, 27, 27), 'c', 0.95), L(ellipse(-6, -7, 9, 9), 'white', 0.55)] };
    case 'petals':
        return { layers: [
            L('M-7 -46 L0 -35 L7 -46 C24 -42 34 -20 30 2 C26 24 12 42 0 48 C-12 42 -26 24 -30 2 C-34 -20 -24 -42 -7 -46 Z', 'c'),
            L(ellipse(-4, -6, 5, 24, 8), 'light', 0.5),
            L(ellipse(0, 36, 9, 10), 'dark', 0.28)] };
    case 'embers':
        return { layers: [L(ellipse(0, 0, 50, 50), 'c', 0.13), L(ellipse(0, 0, 26, 26), 'c', 0.55), L(ellipse(0, 0, 14, 14), 'light', 1)] };
    case 'bubbles':
        return { layers: [
            L(ellipse(0, 0, 47, 47), 'c', 0.14),
            L(ellipse(0, 0, 47, 47) + ' ' + ellipse(0, 0, 42, 42), 'light', 0.85, { rule: 'evenodd' }),
            L(ellipse(-20, -22, 11, 5.5, -45) + ' ' + ellipse(-32, -5, 3.5, 3.5), 'white', 0.85)] };
    case 'pixels':
        return { layers: [L(rect(-50, -50, 100, 100), 'c'), L(rect(-50, -50, 34, 34), 'light', 0.8), L(rect(16, 16, 34, 34), 'dark', 0.45)] };
    case 'sparks':
        return { layers: [
            L('M-50 0 C-10 -2 30 -6 44 -5 C52 -4 52 4 44 5 C30 6 -10 2 -50 0 Z', 'c'),
            L('M-24 0 C0 -1 30 -2.6 43 -2.2 C47 -2 47 2 43 2.2 C30 2.6 0 1 -24 0 Z', 'white', 0.95)] };
    case 'confetti':
        if (v === 1)
            return { layers: [L('M-50 -10 C-30 -30 -10 10 10 -10 C30 -30 40 -18 50 -14 L50 2 C40 -2 30 -14 10 6 C-10 26 -30 -14 -50 6 Z', 'c')] };
        if (v === 2)
            return { layers: [L(ellipse(0, 0, 34, 34), 'c'), L(ellipse(-9, -10, 12, 8, -40), 'light', 0.55)] };
        return { layers: [L(rect(-30, -50, 60, 100), 'c'), L(rect(-30, -50, 60, 24), 'light', 0.3)] };
    case 'notes':
        if (v === 1)
            return { layers: [
                L(ellipse(-26, 34, 15, 10.5, -22) + ' ' + ellipse(20, 25, 15, 10.5, -22) + ' ' + rect(-14, -35, 5, 67) + ' '
                  + rect(32, -46, 5, 70) + ' ' + poly([[-14, -37], [37, -48], [37, -35], [-14, -24]]), 'c'),
                L(ellipse(-30, 31, 5, 3, -22) + ' ' + ellipse(16, 22, 5, 3, -22), 'white', 0.45)] };
        return { layers: [
            L(ellipse(-12, 30, 17, 12, -22) + ' ' + rect(0, -46, 6, 74)
              + ' M6 -46 C10 -34 26 -29 28 -13 C29 -5 26 3 22 9 C24 -1 22 -10 16 -16 C13 -19 9 -21 6 -22 Z', 'c'),
            L(ellipse(-17, 26, 6, 3.5, -22), 'white', 0.45)] };
    case 'leaves':
        if (v === 1)
            return { layers: [L(maple(), 'c'), L(veins([[0, 20, 0, -40], [0, 16, 34, -18], [0, 16, -34, -18], [0, 18, 18, 22], [0, 18, -18, 22]], 1.8), 'dark', 0.45)] };
        return { layers: [
            L('M0 -50 C22 -34 30 -6 20 18 C14 32 6 40 0 44 C-6 40 -14 32 -20 18 C-30 -6 -22 -34 0 -50 Z ' + rect(-1.6, 40, 3.2, 10), 'c'),
            L(veins([[0, 44, 0, -44], [0, 18, 15, 4], [0, 18, -15, 4], [0, -2, 14, -16], [0, -2, -14, -16], [0, -20, 9, -32], [0, -20, -9, -32]], 1.6), 'dark', 0.45),
            L(ellipse(-10, -14, 4, 14, 20), 'light', 0.3)] };
    case 'raindrops':
        return { layers: [
            L('M0 -50 C1.5 -20 5 22 5 34 C5 46 -5 46 -5 34 C-5 22 -1.5 -20 0 -50 Z', 'c', 0.9),
            L('M-1.4 32 C-1.4 26 -0.8 4 -0.2 -24 C0.2 4 0.4 26 0.4 32 Z', 'white', 0.55)] };
    case 'bats':
        return { layers: [
            L(ellipse(0, 6, 8, 15) + ' ' + ellipse(0, -11, 7.5, 7) + ' ' + poly([[-7, -13], [-8, -25], [-1, -16]]) + ' '
              + poly([[7, -13], [8, -25], [1, -16]]), 'c'),
            L(BAT_WING_UP + ' ' + mirrored(BAT_WING_UP), 'c', 1, { frame: 0 }),
            L(BAT_WING_DOWN + ' ' + mirrored(BAT_WING_DOWN), 'c', 1, { frame: 1 })] };
    case 'glints':
        return { layers: [
            L(ellipse(0, 0, 24, 24), 'c', 0.45),
            L('M0 -50 C2 -8 8 -2 50 0 C8 2 2 8 0 50 C-2 8 -8 2 -50 0 C-8 -2 -2 -8 0 -50 Z', 'light'),
            L(ellipse(0, 0, 5, 5), 'white')] };
    case 'bolts':
        return { layers: [L(ellipse(0, 0, 50, 50), 'c', 0.22, { frame: 1 }), L(poly(BOLT), 'c'), L(poly(scaled(BOLT, 0.55)), 'white', 0.9)] };
    }
    return { layers: [] };
}

/** A colour "#rrggbb" in a tone: "c" as it is, "light" towards white, "dark" towards black, "white". */
function tint(hex, tone) {
    if (tone === 'white')
        return '#ffffff';
    if (tone !== 'light' && tone !== 'dark')
        return hex;
    var n = parseInt(hex.slice(1), 16), to = tone === 'light' ? 255 : 0, f = tone === 'light' ? 0.55 : 0.45;
    var c = function (s) {
        var v = Math.round(((n >> s) & 255) * (1 - f) + to * f);
        return (v < 16 ? '0' : '') + v.toString(16);
    };
    return '#' + c(16) + c(8) + c(0);
}

// ------------------------------------------------------------------ particles

var COUNTS = {
    sparkles: 6, stars: 16, snow: 30, petals: 22, embers: 28, bubbles: 16, pixels: 30, sparks: 32, confetti: 36,
    notes: 14, leaves: 16, raindrops: 36, bats: 9, glints: 16, bolts: 10, none: 0
};

function particleCount(kind) {
    return COUNTS[kind] === undefined ? 0 : COUNTS[kind];
}

/** The app's own sparkles of the design: centre, size (the sparkle's reach) and opacity, never moving. */
var SPARKLES = [[430, 145, 25, 0.95], [470, 344, 14, 0.8], [1488, 127, 31, 0.95], [1530, 317, 17, 0.85], [1420, 431, 11, 0.7], [520, 460, 10, 0.6]];
var SPARKLE_COLORS = [0, 1, 2, 3, 0, 2];

/** Particle i's colour of `colors` (1 to 4 "#rrggbb"). */
function particleColor(kind, i, colors) {
    var n = colors && colors.length ? colors.length : 0;
    if (!n)
        return '#ffffff';
    return colors[(kind === 'sparkles' ? SPARKLE_COLORS[i % 6] : i) % n];
}

/** A place beside the card, left or right of it. */
function beside(i, box, near, far) {
    var d = near + rnd(i, 11) * (far - near);
    return { x: i % 2 ? box.x + box.w + d : box.x - d, y: box.y - 30 + rnd(i, 12) * (box.h + 100) };
}

/**
 * Across one of the card's sides (left for even i, right for odd): a little over its edge out
 * to 340 px from it, wrapped there as `x` (any number) runs on.
 */
function sideX(i, x, box) {
    var a = i % 2 ? box.x + box.w - 30 : Math.max(20, box.x - 340);
    var b = i % 2 ? Math.min(1900, box.x + box.w + 340) : box.x + 30;
    return a + wrap(x, b - a);
}

/** Faded in from `top` and out towards `bottom` over `f` px. */
function edges(y, top, bottom, f) {
    return clamp((y - top) / f, 0, 1) * clamp((bottom - y) / f, 0, 1);
}

/**
 * Particle i of a kind, `ms` after the card came, at `speed`, around the card resting at `box`
 * ({x, y, w, h} on the 1920 x 1080 stage): {x, y (its centre), r (degrees), s (its size: 1 for
 * a box of 100 px), sx, sy (on top of it: a flip, a squash), o (opacity), frame (0 or 1)}.
 * They stay in the top 620 px of the stage, behind the card.
 */
function particle(kind, i, ms, speed, box) {
    var t = Math.max(0, ms) * (speed || 1) / 1000;
    var TAU = 2 * Math.PI;
    var bottom = Math.min(620, box.y + box.h + 190);
    var q = { x: 0, y: 0, r: 0, s: 1, sx: 1, sy: 1, o: 1, frame: 0 };
    var r1 = rnd(i, 1), r2 = rnd(i, 2), r3 = rnd(i, 3), r4 = rnd(i, 4), r5 = rnd(i, 5), r6 = rnd(i, 6);
    var p, u, v, h, w;
    switch (kind) {
    case 'sparkles':
        p = SPARKLES[i % 6];
        q.x = p[0];
        q.y = p[1];
        q.s = p[2] / 50;
        q.o = p[3];
        break;
    case 'stars':
        // Twinkling where they are, floating a little
        p = beside(i, box, 40, 280);
        w = Math.sin(TAU * (t * (0.45 + 0.6 * r4) + r5));
        q.x = p.x + 5 * Math.sin(TAU * (t * 0.21 + r6));
        q.y = p.y + 7 * Math.sin(TAU * (t * 0.3 + r3));
        q.s = (0.2 + 0.24 * r1) * (0.82 + 0.22 * w);
        q.r = 18 * r2 - 9 + 10 * Math.sin(TAU * (t * 0.15 + r3));
        q.o = (0.55 + 0.45 * (0.5 + 0.5 * w)) * seg(t, r6 * 0.5, r6 * 0.5 + 0.35);
        break;
    case 'snow':
        // Falling slowly and swaying; the crystals larger and turning
        h = bottom + 80;
        w = variant(kind, i) === 1;
        v = w ? 26 + 18 * r2 : 34 + 34 * r2;
        q.y = -40 + wrap(r1 * h + v * t, h);
        q.x = sideX(i, r3 * 400 + 6 * t, box) + (12 + 16 * r4) * Math.sin(TAU * (t * (0.14 + 0.2 * r5) + r6));
        q.s = w ? 0.26 + 0.16 * r5 : 0.08 + 0.09 * r5;
        q.r = w ? 360 * r6 + (r4 > 0.5 ? 1 : -1) * 22 * t : 0;
        q.o = (0.6 + 0.4 * r4) * edges(q.y, -40, bottom, 50);
        break;
    case 'petals':
        // Carried by a breeze from the left, tumbling
        h = bottom + 80;
        v = 34 + 30 * r2;
        q.y = -40 + wrap(r1 * h + v * t, h);
        q.x = sideX(i, r3 * 400 + (30 + 30 * r4) * t, box) + 14 * Math.sin(TAU * (t * 0.35 + r5));
        q.s = 0.26 + 0.16 * r5;
        q.r = 360 * r6 + 50 * t * (r4 > 0.4 ? 1 : -1) + 30 * Math.sin(TAU * (t * 0.5 + r1));
        w = Math.cos(TAU * (t * (0.3 + 0.3 * r2) + r3));
        q.sx = (w < 0 ? -1 : 1) * (0.35 + 0.65 * Math.abs(w));
        q.o = 0.95 * edges(q.y, -40, bottom, 50);
        break;
    case 'embers':
        // Rising from below the card, flickering, smaller and fainter as they go
        h = box.y + box.h + 60 + 90 * r5;
        v = 55 + 60 * r2;
        u = wrap(r1 * h + v * t, h + 30);
        q.y = h - u;
        p = u / (h + 30);
        q.x = sideX(i, r3 * 400, box) + 22 * Math.sin(TAU * (t * (0.3 + 0.4 * r4) + r6)) + 30 * p * (r4 - 0.5);
        q.s = (0.24 + 0.18 * r5) * (1 - 0.5 * p);
        q.o = (0.7 + 0.3 * Math.sin(TAU * (t * (5 + 4 * r6) + r1)) * Math.sin(TAU * (t * 2.3 + r2))) * clamp(p * 8, 0, 1) * clamp((1 - p) * 3, 0, 1);
        break;
    case 'bubbles':
        // Rising with a wobble, bursting at the top
        h = box.y + box.h + 120;
        v = 36 + 36 * r2;
        u = wrap(r1 * (h + 40) + v * t, h + 40);
        q.y = h - u;
        p = u / (h + 40);
        q.x = sideX(i, r3 * 400, box) + (14 + 12 * r4) * Math.sin(TAU * (t * (0.35 + 0.4 * r5) + r6));
        w = Math.sin(TAU * (t * 1.6 + r4));
        q.s = (0.14 + 0.26 * r5) * (1 + 0.35 * seg(p, 0.9, 1));
        q.sx = 1 + 0.06 * w;
        q.sy = 1 - 0.06 * w;
        q.o = 0.9 * clamp(p * 10, 0, 1) * (1 - seg(p, 0.9, 1));
        break;
    case 'pixels':
        // 8-bit: rising a step of 8 px at a time on an 8 px grid, blinking now and then
        h = box.y + box.h + 100;
        v = 40 + 50 * r2;
        u = wrap(r1 * h + v * t, h + 20);
        q.y = Math.round((h - u) / 8) * 8;
        q.x = Math.round(sideX(i, r3 * 400, box) / 8) * 8;
        q.s = [0.08, 0.12, 0.16][i % 3];
        p = u / (h + 20);
        q.o = (Math.floor(t * 6 + r4 * 5) % 6 === 0 ? 0.35 : 1) * clamp(p * 10, 0, 1) * clamp((1 - p) * 5, 0, 1);
        break;
    case 'sparks':
        // Bursting from the card's sides, falling away as they fade
        w = 1.3 + 0.8 * r5;
        u = wrap(t + r1 * w, w);
        if (u > 0.75) {
            q.o = 0;
            break;
        }
        p = (Math.floor((t + r1 * w) / w) + i) | 0;
        var side = i % 2, a = (side ? 0 : 180) + (rnd(p, 13) * 100 - 50) * (side ? 1 : -1);
        var speedPx = 260 + 260 * rnd(p, 14), g = 900;
        var vx = Math.cos(a * Math.PI / 180) * speedPx, vy = Math.sin(a * Math.PI / 180) * speedPx;
        var ox = side ? box.x + box.w - 6 : box.x + 6, oy = box.y + 20 + rnd(p, 15) * (box.h - 40);
        q.x = ox + vx * u;
        q.y = oy + vy * u + 0.5 * g * u * u;
        q.r = Math.atan2(vy + g * u, vx) * 180 / Math.PI;
        q.s = 0.32 + 0.14 * r3;
        q.sx = 0.6 + 0.6 * clamp(Math.sqrt(vx * vx + (vy + g * u) * (vy + g * u)) / 520, 0, 1);
        q.o = (1 - Math.pow(u / 0.75, 2)) * (q.y < 620 ? 1 : 0);
        break;
    case 'confetti':
        // Falling and tumbling, every piece its own way
        h = bottom + 80;
        v = 60 + 50 * r2;
        q.y = -40 + wrap(r1 * h + v * t, h);
        q.x = sideX(i, r3 * 400 + 10 * t * (r6 - 0.5), box) + 16 * Math.sin(TAU * (t * (0.3 + 0.4 * r5) + r4));
        q.s = i % 3 === 1 ? 0.28 + 0.1 * r5 : 0.2 + 0.08 * r5;
        q.r = 360 * r6 + (r4 > 0.5 ? 1 : -1) * (90 + 210 * r5) * t;
        w = Math.cos(TAU * (t * (0.8 + 0.8 * r2) + r3));
        q.sx = (w < 0 ? -1 : 1) * Math.max(0.1, Math.abs(w));
        q.o = edges(q.y, -40, bottom, 40);
        break;
    case 'notes':
        // Floating up beside the card, rocking to the beat
        h = box.y + box.h + 80;
        v = 40 + 28 * r2;
        u = wrap(r1 * (h + 40) + v * t, h + 40);
        q.y = h - u;
        p = u / (h + 40);
        w = i % 2 ? 1 : -1;
        q.x = (w > 0 ? box.x + box.w + 40 + r3 * 220 : box.x - 40 - r3 * 220) + 22 * Math.sin(TAU * (t * (0.25 + 0.2 * r4) + r5));
        q.s = 0.32 + 0.18 * r5;
        q.r = 14 * Math.sin(TAU * (t * 0.9 + r6));
        q.o = 0.95 * clamp(p * 6, 0, 1) * clamp((1 - p) * 4, 0, 1);
        break;
    case 'leaves':
        // Falling and rocking side to side, as leaves do
        h = bottom + 80;
        v = 38 + 26 * r2;
        w = TAU * (t * (0.32 + 0.22 * r4) + r5);
        q.y = -40 + wrap(r1 * h + v * t, h) + 8 * Math.abs(Math.sin(w));
        q.x = sideX(i, r3 * 400 + 8 * t, box) + (28 + 26 * r6) * Math.sin(w);
        q.s = 0.36 + 0.16 * r6;
        q.r = 72 * r1 - 36 + 38 * Math.cos(w) + (r2 > 0.5 ? 180 : 0);
        q.sx = 0.86 + 0.14 * Math.cos(2 * w);
        q.o = edges(q.y, -40, bottom, 50);
        break;
    case 'raindrops':
        // Falling fast and slanting with the wind
        h = bottom + 120;
        v = 640 + 320 * r2;
        u = wrap(r1 * h + v * t, h);
        q.y = -60 + u;
        q.x = sideX(i, r3 * 400 + 0.22 * u, box);
        q.r = -12.4;
        q.s = 0.24 + 0.24 * r5;
        q.sx = 0.9;
        q.o = (0.35 + 0.4 * r4) * edges(q.y, -60, bottom, 50);
        break;
    case 'bats':
        // Across the whole stage, both ways, fluttering up and down, flapping
        w = i % 2 ? 1 : -1;
        h = 2120;
        v = 120 + 110 * r2;
        u = wrap(r1 * h + v * t, h);
        q.x = w > 0 ? -100 + u : 2020 - u;
        q.y = 40 + r3 * Math.max(60, Math.min(520, box.y + box.h + 120) - 40) + 20 * Math.sin(TAU * (t * (0.5 + 0.4 * r4) + r5))
            + 7 * Math.sin(TAU * (t * 2.3 + r6));
        q.s = 0.44 + 0.24 * r5;
        q.r = 8 * Math.cos(TAU * (t * (0.5 + 0.4 * r4) + r5)) * w;
        q.frame = Math.floor(t * (8 + 3 * r4) + r6 * 2) % 2;
        q.o = 0.95;
        break;
    case 'glints':
        // Light catching the card's edges: a flash, now here, now there
        w = 1.2 + 0.9 * r5;
        u = wrap(t + r1 * w, w);
        p = u / 0.85;
        if (p >= 1) {
            q.o = 0;
            break;
        }
        var edge = i % 4, d = 8 + 26 * r2;
        q.x = edge === 0 ? box.x - d : edge === 1 ? box.x + box.w + d : box.x + 30 + r3 * (box.w - 60);
        q.y = edge === 2 ? box.y - d * 0.6 : edge === 3 ? box.y + box.h + d * 0.6 : box.y + 20 + r3 * (box.h - 40);
        q.s = (0.55 + 0.4 * r4) * Math.pow(Math.sin(Math.PI * p), 1.2);
        q.r = 45 * p;
        q.o = Math.sin(Math.PI * p);
        break;
    case 'bolts':
        // Flashing beside the card, now and then
        w = 1.4 + 1.2 * r5;
        u = wrap(t + r1 * w, w);
        if (u >= 0.34) {
            q.o = 0;
            break;
        }
        p = beside(i + 14 * Math.floor((t + r1 * w) / w), box, 40, 210);
        q.x = p.x;
        q.y = Math.max(40, Math.min(560, p.y));
        q.s = 0.52 + 0.3 * r2;
        q.r = (i % 2 ? 14 : -14) + 16 * r3 - 8;
        q.sx = i % 2 ? 1 : -1;
        q.o = steps([[0, 1], [70, 0.15], [120, 1], [210, 0.55], [270, 0.9], [300, 0.3]], u * 1000) * (u < 0.33 ? 1 : 0);
        // The flash of light only as it strikes
        q.frame = u < 0.07 || (u >= 0.12 && u < 0.16) ? 1 : 0;
        break;
    default:
        q.o = 0;
    }
    return q;
}

// ------------------------------------------------------------------ skins

// A look's skin (docs/stream-scenes.md, "Alert skins") draws the card as a list of primitives,
// laid out here once per alert in the card's own px and drawn the same by both renderers:
//   box    {x, y, w, h, r, fill, a, grad: {dir: "h"|"v", stops: [[0..1, "#rrggbb", alpha]]},
//           stroke, sa, sw, shadow: {color, a, blur, y}}
//   glow   {x, y, w, h, color, a}: a soft ellipse fading out
//   nine   {x, y, w, h, src, slice: [t, r, b, l], scale}: the skin's frame
//   tile   {x, y, w, h, src, tw, th, a}: the skin's texture, tw x th each tile
//   img    {x, y, w, h, src, motion, period, phase, rotate, origin: "center"|"top"}
//   text   {x, y, w, h, s, lh, lines, text, role, weight, color, a, align, tracking, italic,
//           font: "app"|"skin", outline, shadow, glow, grad, main}
//   path   {x, y, scale, d, fill, a}
//   bar    {x, y, w, h, style, r, c1, c2}: how long the alert stays, filled by what is left
//   lines  {x, y, w, h, gap, color, a}: scanlines
// src is "app:<icon>" (res/twitch/<icon>.svg) or "skin:<file>" (the look's own picture).

function hexMix(a, b, t) {
    var x = parseInt(a.slice(1), 16), y = parseInt(b.slice(1), 16);
    var c = function (s) {
        var v = Math.round(((x >> s) & 255) * (1 - t) + ((y >> s) & 255) * t);
        return (v < 16 ? '0' : '') + v.toString(16);
    };
    return '#' + c(16) + c(8) + c(0);
}

/** About how wide a text is at `size`, before tracking; the same guess in both renderers. */
function estWidth(text, size, weight) {
    var w = 0, t = String(text || '');
    for (var i = 0; i < t.length; i++) {
        var ch = t.charAt(i);
        if ('iIl.,:;|!\'`'.indexOf(ch) >= 0) w += 0.27;
        else if (ch === ' ') w += 0.28;
        else if ('mwMW@'.indexOf(ch) >= 0) w += 0.86;
        else if (ch >= 'A' && ch <= 'Z') w += 0.66;
        else if (ch >= '0' && ch <= '9') w += 0.6;
        else if (ch.charCodeAt(0) > 0x2000) w += 0.95;
        else w += 0.54;
    }
    return w * size * ((weight || 400) >= 700 ? 1.05 : 1);
}

/**
 * The advance widths of a look's face (font.advances: U+0020 … U+00FF in 1/1000 em, measured from
 * the face when the pack was made), or null when the pack has none.
 */
function faceAdvances(skin) {
    var adv = skin && skin.font ? skin.font.advances : null;
    return adv && adv.length === 224 ? adv : null;
}

/** How wide a text is at `size`: from the face's own widths `adv` where it has them, else guessed. */
function textWidth(text, size, weight, adv) {
    if (!adv)
        return estWidth(text, size, weight);
    var w = 0, t = String(text || '');
    for (var i = 0; i < t.length; i++) {
        var c = t.charCodeAt(i), v = c >= 32 && c < 256 ? adv[c - 32] : 0;
        w += v > 0 ? v / 1000 : estWidth(t.charAt(i), 1, weight);
    }
    return w * size;
}

/**
 * A text that takes two lines, with its break chosen so both read well: at the space that makes the
 * two lines most alike; without one, after a _ - . / that leaves neither line longer than 70 % of the
 * text; else at the letter nearest the middle. Never a line wider than `width`. Without it a long
 * name broke where the first line was full and left a letter or two below.
 */
function balanceTwo(text, size, weight, adv, width, tracking) {
    var t = String(text || '');
    if (t.length < 2 || t.indexOf('\n') >= 0)
        return t;
    var tr = tracking || 0, total = textWidth(t, size, weight, adv) + tr * t.length, spaceW = textWidth(' ', size, weight, adv) + tr;
    var best = [-1, -1, -1], cost = [1e9, 1e9, 1e9], acc = 0;
    for (var i = 1; i < t.length; i++) {
        acc += textWidth(t.charAt(i - 1), size, weight, adv) + tr;
        var space = t.charAt(i) === ' ';
        var right = total - acc - (space ? spaceW : 0);
        if (Math.max(acc, right) * 1.03 > width)
            continue;
        var c = Math.abs(acc - right);
        // 0: at a space, 1: after a separator, 2: anywhere
        var tier = space ? 0 : '_-./'.indexOf(t.charAt(i - 1)) >= 0 && Math.max(acc, right) <= total * 0.7 ? 1 : 2;
        if (c < cost[tier]) {
            cost[tier] = c;
            best[tier] = i;
        }
    }
    var at = best[0] >= 0 ? best[0] : best[1] >= 0 ? best[1] : best[2];
    if (at < 0)
        return t;
    return t.slice(0, at) + '\n' + t.slice(t.charAt(at) === ' ' ? at + 1 : at);
}

/** The largest size up to `base` (and not below `least`) at which a line fits `width`. */
function fitSize(text, base, least, width, tracking, weight, adv) {
    var n = textLength(text);
    var one = textWidth(text, 1, weight, adv) * (adv ? 1.03 : 1);
    if (one <= 0)
        return base;
    return Math.max(least, Math.min(base, (width - (tracking || 0) * n) / one));
}

/** How many lines a text takes in `width` at `size`, at most `most` (`adv`: the face's widths, or null). */
function lineCount(text, size, width, weight, most, adv) {
    var words = String(text || '').split(/\s+/), lines = 1, x = 0, space = textWidth(' ', size, weight, adv);
    for (var i = 0; i < words.length; i++) {
        var w = textWidth(words[i], size, weight, adv) * (adv ? 1.03 : 1.06);
        if (x > 0 && x + space + w > width) {
            lines++;
            x = 0;
        } else if (x > 0) {
            x += space;
        }
        if (x + w > width) {
            // A word longer than a line (a name without spaces) breaks inside, as the renderers do
            var extra = Math.ceil((x + w) / width) - 1;
            lines += extra;
            x = x + w - extra * width;
        } else {
            x += w;
        }
    }
    return Math.max(1, Math.min(most, lines));
}

function caseOf(text, c) {
    return c === 'upper' ? String(text).toUpperCase() : c === 'lower' ? String(text).toLowerCase() : String(text);
}

/** The kinds a list names (empty: all). */
function forKind(kinds, kind) {
    return !kinds || !kinds.length || kinds.indexOf(kind) >= 0;
}

/** The icon of a kind: the skin's own picture, or the app's. */
function iconSrc(a, skin) {
    var files = skin.files || {};
    if (files.icons && files.icons.indexOf(a.kind) >= 0)
        return 'skin:skin-icon-' + a.kind + '.png';
    var app = a.emblem || a.icon || 'heart';
    return 'app:' + (a.kind === 'hype' ? 'hype' : app);
}

/** The big line of a skin's card: the amount, or the title or name (a hype train's title too). */
function skinMain(a) {
    if (!a)
        return '';
    return a.big ? String(a.big) : String(a.title || a.name || '');
}

/** Where a skin's card rests: 64 px from the top, and the room it asks for above it. */
function skinTop(style) {
    var skin = (style && style.skin) || {};
    return 64 + (skin.on && skin.margin ? Math.max(0, Math.min(200, skin.margin.top || 0)) : 0);
}

/**
 * How large a card of height `h` is drawn: `big` for the big kinds, and never past the alerts'
 * 620 px (then smaller, to fit, at least half). This holds for every skin, also one that asks for
 * no room above its card, so a long message is drawn alike whichever look is on.
 */
function fitScale(style, a, h) {
    var b = bigScale(style, a);
    var skin = (style && style.skin) || {};
    if (!skin.on || !(h > 0))
        return b;
    var room = 620 - skinTop(style);
    return h * b > room ? Math.max(0.5, room / h) : b;
}

/** The card is drawn bigger for these kinds (`big` of the skin): the factor, 1 for the others. */
function bigScale(style, a) {
    var skin = (style && style.skin) || {};
    var big = skin.big || {};
    return skin.on && a && big.kinds && big.kinds.indexOf(a.kind) >= 0 ? (big.scale || 1) : 1;
}

/** Something of the skin keeps moving (an icon, a decoration, a backdrop): drawing never rests. */
function skinMoves(style, a) {
    var skin = (style && style.skin) || {};
    if (!skin.on || !a)
        return false;
    if (skin.icon && skin.icon.motion !== 'none')
        return true;
    var d = skin.decor || [];
    for (var i = 0; i < d.length; i++) {
        if (d[i].motion !== 'none' && forKind(d[i].kinds, a.kind))
            return true;
    }
    var b = skin.backdrop || {};
    return b.type !== 'none' && forKind(b.kinds, a.kind);
}

/**
 * A decoration's or an icon's motion `ms` after the card came: {x, y, r, s, o} on top of where
 * it is. flash never more than twice in two seconds, for those sensitive to flashing.
 */
function motion(kind, ms, period, phase, reverse) {
    var m = { x: 0, y: 0, r: 0, s: 1, o: 1 };
    var dir = reverse ? -1 : 1;
    var P = Math.max(0.3, period || 2);
    var u = ms / 1000 / P + (phase || 0), TAU = 2 * Math.PI;
    switch (kind) {
    // reverse: the other way round (two gears that mesh), a swing or sway starting the other way
    case 'spin': m.r = dir * 360 * u; break;
    case 'sway': m.r = dir * 9 * Math.sin(TAU * u); break;
    case 'bob': m.y = -7 * Math.sin(TAU * u); break;
    case 'pulse': m.s = 1 + 0.07 * Math.sin(TAU * u); break;
    case 'swing': m.r = dir * 13 * Math.sin(TAU * u); break;
    case 'drift': m.x = dir * 12 * Math.sin(TAU * u); m.y = 4 * Math.sin(2 * TAU * u); break;
    case 'flicker':
        // A candle: never quite still, now and then a dip
        var f = 0.55 * Math.sin(TAU * u * 3.1) * Math.sin(TAU * (u * 7.7 + 0.3)) + 0.45 * Math.sin(TAU * (u * 13.3 + 0.7));
        m.o = 0.8 + 0.2 * f;
        m.s = 1 + 0.035 * f;
        break;
    case 'flash':
        var q = ms / 1000 / Math.max(2, P) + (phase || 0);
        var x = q - Math.floor(q);
        m.o = 0.12 + 0.88 * Math.min(1, Math.exp(-Math.pow((x - 0.08) / 0.025, 2)) + 0.6 * Math.exp(-Math.pow((x - 0.2) / 0.025, 2)));
        break;
    }
    return m;
}

/** Where on the card an anchor is, in its own px. */
function anchorAt(anchor, w, h) {
    var ax = anchor.indexOf('left') >= 0 ? 0 : anchor.indexOf('right') >= 0 ? w : w / 2;
    var ay = anchor.indexOf('top') === 0 ? 0 : anchor.indexOf('bottom') === 0 ? h : h / 2;
    return { x: ax, y: ay };
}

/**
 * The backdrop now, `ms` after the card came: {o (0..1 of its strength), turn (degrees, rays),
 * fog (px, the band's drift), flash (0..1, one or two flashes only at the start)}.
 */
function backdrop(type, ms) {
    var t = ms / 1000;
    return {
        turn: 7 * t, fog: 60 * Math.sin(2 * Math.PI * t / 14) + 28 * t,
        flash: type === 'flash' ? Math.min(1, Math.exp(-Math.pow((t - 0.18) / 0.05, 2)) + 0.55 * Math.exp(-Math.pow((t - 0.42) / 0.05, 2))) : 0
    };
}

/** A text of the card set as the skin wants it (label, name, message), or as the app does. */
function textOf(role, text, box, base, opts, skin, defColor) {
    var st = (skin && skin[role]) || {};
    var o = opts || {};
    var useSkin = role === 'label' || role === 'name' || role === 'message';
    var size = base * (useSkin ? (st.size || 1) : 1);
    var weight = useSkin ? (st.weight || o.weight || 700) : (o.weight || 700);
    var tracking = useSkin ? (st.tracking === undefined ? (o.tracking || 0) : st.tracking) : (o.tracking || 0);
    var shown = useSkin ? caseOf(text, st['case'] || 'none') : String(text);
    var font = useSkin && skin && skin.fontFamily && skin.font && skin.font[role] ? 'skin' : 'app';
    // A look's face is measured with its own widths; without them it is guessed a little wider than the app's
    var adv = font === 'skin' ? faceAdvances(skin) : null;
    var k = font === 'skin' && !adv ? 1.18 : 1;
    if (o.fit)
        size = fitSize(shown, size, size * (o.least || 0.55), box.w / k, tracking, weight, adv);
    var lines = o.lines || 1;
    if (lines > 1)
        lines = lineCount(shown, size * k, box.w - tracking * 2, weight, lines, adv);
    var lh = Math.round(size * (o.lh || 1.22));
    return {
        t: 'text', x: box.x, y: box.y, w: box.w, h: lh * lines, s: Math.round(size * 10) / 10, lh: lh, lines: lines, text: shown,
        role: role, weight: weight, color: (useSkin && st.color) || defColor, a: o.a === undefined ? 1 : o.a, align: o.align || 'left',
        tracking: tracking, italic: useSkin ? !!st.italic : false, font: font,
        outline: useSkin && st.outline && st.outline.width > 0 ? st.outline : null,
        shadow: useSkin && st.shadow && st.shadow.alpha > 0 ? st.shadow : null,
        glow: useSkin && st.glow && st.glow.blur > 0 ? st.glow : null,
        grad: useSkin && st.gradient && st.gradient.length === 2 ? st.gradient : (o.grad || null), main: !!o.main
    };
}

/**
 * The card of an alert `a` in a skin (style.skin, resolved), laid out: {w, h, radius, items, layout}.
 * `waiting`, `next`: the "N more coming up" under it.
 */
function skinLayout(a, style, waiting, next) {
    var skin = style.skin || {};
    var cc = style.card || {};
    var files = skin.files || {};
    var c1 = a.color || '#8c52ff', c2 = a.color2 || '#f0469b', kink = a.ink || '#d8c6ff';
    // The sizes the looks' art is drawn for (docs/stream-scenes.md, "Alert skins"). Without a layout
    // a skin is the tall plaque, as every alert of the app's own; "card" is the wide one (980 px)
    var layout = skin.layout || 'plaque';
    if (layout === 'card')
        layout = 'wide';
    var hasFrame = !!files.frame;
    var fr = skin.frame || { slice: [48, 48, 48, 48], pad: [36, 36, 36, 36], scale: 0.5, edges: 'stretch' };
    var W = { wide: 980, banner: 1240, plaque: 760, badge: 760, screen: 1000 }[layout] || 760;
    var pad = hasFrame ? fr.pad : {
        wide: [40, 48, 34, 48], banner: [30, 40, 28, 44], plaque: [36, 52, 34, 52], badge: [22, 56, 24, 56], screen: [64, 36, 30, 36] }[layout];
    var titleH = layout === 'screen' ? (hasFrame ? pad[0] : 50) : 0;
    var back = [], ground = [], content = [], front = [];
    var iconScale = (skin.icon && skin.icon.size) || 1;
    var iconMotion = (skin.icon && skin.icon.motion) || 'none', iconPeriod = (skin.icon && skin.icon.period) || 2;
    var main = skinMain(a);
    var label = a.setLabel || a.label || '';
    var detail = a.stat ? '' : (a.detail || '');
    var nameColor = cc.ink || '#f3f1ff';
    var nameGrad = a.titleGradient ? [cc.grad ? cc.grad[0] : '#a77bff', cc.grad ? cc.grad[1] : '#f0469b'] : null;
    var y, x, inner, it;

    function icon(cx, cy, size) {
        var src = iconSrc(a, skin);
        // An app's icon in the kind's colours of the look (a skin's own icon is drawn as it is)
        content.push({ t: 'img', x: cx - size / 2, y: cy - size / 2, w: size, h: size, src: src, motion: iconMotion, period: iconPeriod,
            phase: 0, rotate: 0, origin: iconMotion === 'swing' ? 'top' : 'center', role: 'icon',
            tint: style.look && src.indexOf('app:') === 0 ? [c1, c2] : null });
        // What the app adds to it: a gift's count, a sub's months, a hype train's level
        var chip = a.kind === 'gift' && a.count > 0 ? '×' + a.count : (a.kind === 'sub' || a.kind === 'resub') && a.count > 0 ? String(a.count)
            : a.kind === 'hype' ? 'LV ' + (a.level || 1) : '';
        if (chip) {
            var cs = Math.max(18, Math.round(size * 0.17));
            var cw = estWidth(chip, cs, 800) + cs * 1.1;
            // Its ground the skin's chip colour (else accent2), its text the skin's or one that reads on it
            var chipStyle = skin.chip || {};
            content.push({ t: 'box', x: cx + size * 0.5 - cw * 0.75, y: cy + size * 0.5 - cs * 1.55, w: cw, h: cs * 1.7, r: cs * 0.85,
                fill: chipStyle.color || cc.times || '#f0469b', a: 1, stroke: cc.panel || '#120f27', sa: 1, sw: 3 });
            content.push(textOf('chip', chip, { x: cx + size * 0.5 - cw * 0.75, y: cy + size * 0.5 - cs * 1.55 + cs * 0.85 - cs * 0.61, w: cw },
                cs, { weight: 800, align: 'center', lh: 1.22 }, skin, chipStyle.text || cc.timesInk || '#ffffff'));
        }
    }

    /** The lines under the name: a number with its unit, the detail, steps or progress, a note. */
    function details(x0, w0, size, align) {
        var h0 = 0;
        if (a.stat) {
            var ss = Math.round(size * 1.55);
            var sw = estWidth(a.stat, ss, 800), uw = Math.min(w0 - sw - 10, estWidth(a.statUnit || '', size, 700) + 4);
            var sx = align === 'center' ? x0 + (w0 - sw - 10 - uw) / 2 : x0;
            content.push(textOf('stat', a.stat, { x: sx, y: y, w: sw + 4 }, ss, { weight: 800, lh: 1.15 }, skin, hexMix(c1, '#ffffff', 0.35)));
            content.push(textOf('detail', a.statUnit || '', { x: sx + sw + 10, y: y + ss * 1.15 - size * 1.25, w: uw }, size,
                { weight: 700, lh: 1.25 }, skin, kink));
            h0 = ss * 1.15;
        } else if (detail) {
            it = textOf('detail', detail, { x: x0, y: y, w: w0 }, size, { weight: 700, align: align, lines: 2, lh: 1.25 }, skin,
                ['bits', 'points', 'hype'].indexOf(a.kind) >= 0 ? (cc.ink || '#f3f1ff') : (cc.body || '#cfc9ec'));
            content.push(it);
            h0 = it.h;
        }
        y += h0;
        // A hype train's steps, a goal's progress, a resub's months
        var row = 0;
        if (typeof a.segments === 'number') {
            var level = a.level || 1, first = Math.max(1, level - 2), segW = Math.min(96, (w0 - 24) / 5);
            var rx = align === 'center' ? x0 + (w0 - (segW * 5 + 24)) / 2 : x0;
            for (var i = 0; i < 5; i++) {
                var step = first + i, fill = step <= level ? 1 : (step === level + 1 ? a.segments : 0);
                content.push({ t: 'box', x: rx + i * (segW + 6), y: y + 10, w: segW, h: 14, r: 7, fill: '#ffffff', a: 0.1 });
                if (fill > 0)
                    content.push({ t: 'box', x: rx + i * (segW + 6), y: y + 10, w: Math.max(14, segW * fill), h: 14, r: 7, fill: c1, a: 1,
                        grad: { dir: 'h', stops: [[0, hexMix('#f0469b', '#f5a35a', Math.min(1, i * 0.22)), 1], [1, hexMix('#f36a86', '#f5a35a', Math.min(1, (i + 1) * 0.22)), 1]] } });
            }
            row = 24;
        } else if (typeof a.progress === 'number' && a.progress >= 0) {
            var pw = Math.min(300, w0), px = align === 'center' ? x0 + (w0 - pw) / 2 : x0;
            content.push({ t: 'box', x: px, y: y + 10, w: pw, h: 14, r: 7, fill: '#ffffff', a: 0.1 });
            content.push({ t: 'box', x: px, y: y + 10, w: Math.max(14, pw * a.progress), h: 14, r: 7, fill: c1, a: 1,
                grad: { dir: 'h', stops: [[0, c1, 1], [1, c2, 1]] } });
            row = 24;
        } else if (a.bars > 0) {
            var bx = align === 'center' ? x0 + (w0 - 12 * 19) / 2 : x0;
            for (var b = 0; b < 12; b++)
                content.push({ t: 'box', x: bx + b * 19, y: y + 10, w: 13, h: 20, r: 4, fill: b < a.bars ? hexMix('#c4a6ff', '#f0469b', b / 12) : '#ffffff',
                    a: b < a.bars ? 1 : 0.1 });
            row = 30;
        }
        y += row;
        if (a.note) {
            it = textOf('note', a.note, { x: x0, y: y + 6, w: w0 }, Math.round(size * 0.86), { weight: 600, align: align, lh: 1.3 }, skin, cc.soft || '#b9b4d6');
            content.push(it);
            y += it.h + 6;
        }
    }

    /** What the viewer wrote, in a bubble. */
    function message(x0, w0, size, align, most) {
        if (!a.message)
            return;
        y += 16;
        var t = textOf('message', a.message, { x: x0 + 24, y: y + 16, w: w0 - 48 }, size, { weight: 600, align: align, lines: most, lh: 1.32 }, skin,
            cc.ink || '#f3f1ff');
        content.push({ t: 'box', x: x0, y: y, w: w0, h: t.h + 32, r: 22, fill: a.messageTint ? (cc.bubbleTint || '#3a2f2a') : (cc.bubble || '#2a2350'),
            a: hasFrame ? 0.78 : 1 });
        content.push(t);
        y += t.h + 32;
    }

    function bar(x0, w0) {
        var st = (skin.bar && skin.bar.style) || 'line';
        if (st === 'none')
            return;
        var h0 = st === 'thick' ? 12 : st === 'line' ? (layout === 'wide' ? 6 : 5) : 10;
        y += 20;
        content.push({ t: 'bar', x: x0, y: y, w: w0, h: h0, style: st, r: skin.bar ? skin.bar.radius : 99, c1: a.bar1 || c1, c2: a.bar2 || c2 });
        y += h0;
    }

    /** The small line over the name: a little smaller rather than cut when a look's words and a count are long. */
    function labelText(x0, w0, size, align, tracking) {
        it = textOf('label', label, { x: x0, y: y, w: w0 }, size, { weight: 800, align: align, tracking: tracking, lh: 1.3, fit: true, least: 0.72 },
            skin, kink);
        content.push(it);
        y += it.h;
    }

    /**
     * The big line. An amount (bits) is never cut: it shrinks to fit beside its unit. A name or
     * title takes one line, shrinking to 80 %; then two lines, shrinking a little more; an
     * ellipsis only when even that is not enough.
     */
    function nameText(x0, w0, size, align, least) {
        if (a.big) {
            var unit = a.bigUnit || '';
            var us = Math.round(size * 0.34);
            var uw = unit ? estWidth(unit, us, 800) * 1.15 + 8 : 0;
            var avail = w0 - uw - (unit ? 14 : 0);
            var num = textOf('name', main, { x: x0, y: y, w: avail }, size, { weight: 800, align: 'left', fit: true, least: 0.3, lh: 1.14, main: true },
                skin, '#ffd27a');
            // Its width guessed on the generous side, a face's digits may be wider: never an ellipsis
            var nadv = num.font === 'skin' ? faceAdvances(skin) : null;
            var nw = Math.min(avail, (textWidth(num.text, num.s, num.weight, nadv) + num.tracking * textLength(num.text))
                * (num.font === 'skin' ? (nadv ? 1.06 : 1.25) : 1.1));
            var nx = align === 'center' ? x0 + (w0 - nw - (unit ? 14 : 0) - uw) / 2 : x0;
            num.x = nx;
            num.w = nw + 60;
            num.number = true;
            content.push(num);
            if (unit)
                content.push(textOf('unit', unit, { x: nx + nw + 14, y: y + num.h - us * 1.5, w: uw }, us, { weight: 800, lh: 1.3 }, skin, kink));
            y += num.h;
            return;
        }
        var t = textOf('name', main || '', { x: x0, y: y, w: w0 }, size, { weight: 800, align: align, lh: 1.14, main: true, grad: nameGrad }, skin, nameColor);
        var adv = t.font === 'skin' ? faceAdvances(skin) : null;
        var factor = t.font === 'skin' && !adv ? 1.18 : 1;
        var n = textLength(t.text);
        var unitWidth = textWidth(t.text, 1, t.weight, adv) * factor * (adv ? 1.03 : 1);
        var one = unitWidth > 0 ? (w0 - t.tracking * n) / unitWidth : t.s;
        if (one >= t.s * 0.8) {
            t.s = Math.round(Math.min(t.s, one) * 10) / 10;
        } else {
            var s2 = t.s * 0.8;
            while (s2 > t.s * (least || 0.4) && lineCount(t.text, s2 * factor, w0 - t.tracking * 2, t.weight, 3, adv) > 2)
                s2 *= 0.94;
            t.s = Math.round(s2 * 10) / 10;
            t.lines = 2;
            t.text = balanceTwo(t.text, t.s * factor, t.weight, adv, w0, t.tracking);
        }
        t.lh = Math.round(t.s * (t.lines > 1 ? 1.06 : 1.14));
        t.h = t.lh * t.lines;
        content.push(t);
        y += t.h;
    }

    // ---- the layouts
    var H, radius = 30, ribbon = null;
    if (layout === 'plaque') {
        inner = { x: pad[3], w: W - pad[1] - pad[3] };
        y = pad[0];
        var isz = Math.round(200 * iconScale);
        icon(W / 2, y + isz / 2, isz);
        y += isz + 12;
        labelText(inner.x, inner.w, 19, 'center', 3.5);
        y += 4;
        nameText(inner.x, inner.w, 66, 'center', 0.4);
        y += 4;
        details(inner.x, inner.w, 24, 'center');
        message(inner.x, inner.w, 26, 'center', 3);
        bar(inner.x, inner.w);
        H = y + pad[2];
        radius = 22;
    } else if (layout === 'wide' || layout === 'banner' || layout === 'screen') {
        var scr = layout === 'screen', wide = layout === 'wide';
        var isz2 = Math.round((scr ? 120 : wide ? 176 : 150) * iconScale);
        var tx = pad[3] + isz2 + (wide ? 36 : 32);
        inner = { x: tx, w: W - tx - pad[1] };
        // The words first, to centre the icon on them; in a window below its title bar
        y = scr ? titleH + 16 : pad[0];
        var top = y;
        labelText(inner.x, inner.w, wide ? 22 : 20, 'left', wide ? 5.3 : 4);
        // In a window the label goes up into the title bar (below): no room for it here
        y = scr ? top : y + 2;
        nameText(inner.x, inner.w, wide ? (textLength(main) > 28 ? 56 : 92) : scr ? 54 : 62, 'left', 0.45);
        y += 6;
        details(inner.x, inner.w, wide ? 26 : 24, 'left');
        var words = y - top;
        var iy = top + Math.max(0, (words - isz2) / 2);
        if (words < isz2) {
            // A short block of words sits in the middle of the icon's height
            var shift = (isz2 - words) / 2;
            for (var m = 0; m < content.length; m++)
                content[m].y += shift;
            y = top + isz2;
            iy = top;
        }
        icon(pad[3] + isz2 / 2, iy + isz2 / 2, isz2);
        message(wide ? pad[3] + isz2 + 36 : inner.x, wide ? W - pad[3] - isz2 - 36 - pad[1] : inner.w, wide ? 30 : 26, 'left', wide ? 3 : 2);
        bar(wide ? pad[3] : pad[3], W - pad[3] - pad[1]);
        H = y + pad[2];
        radius = wide ? 44 : scr ? 14 : 28;
    } else {
        // badge: a medallion (300 px) holding the icon, over the top third of a strip that holds
        // the label, the name, the detail and the bar; what the viewer wrote below it
        var D = 300;
        var rtop = 200;
        inner = { x: pad[3], w: W - pad[1] - pad[3] };
        y = Math.max(rtop + pad[0], D + 10);
        labelText(inner.x, inner.w, 17, 'center', 3.5);
        y += 2;
        nameText(inner.x, inner.w, 46, 'center', 0.45);
        y += 2;
        details(inner.x, inner.w, 22, 'center');
        bar(inner.x, inner.w);
        var rh = y + pad[2] - rtop;
        ribbon = { y: rtop, h: rh };
        y = rtop + rh;
        if (a.message) {
            message(40, W - 80, 24, 'center', 2);
            y += 8;
        }
        H = y;
        // The medallion over the strip's top: the skin's own picture, or a ring in the kind's colours
        if (files.medal) {
            content.unshift({ t: 'img', x: W / 2 - D / 2, y: 0, w: D, h: D, src: 'skin:skin-medal.png', motion: 'none', role: 'medal' });
        } else {
            content.unshift({ t: 'box', x: W / 2 - D / 2 + 12, y: 12, w: D - 24, h: D - 24, r: (D - 24) / 2, fill: cc.emblemA || '#1d1838', a: 1,
                grad: { dir: 'v', stops: [[0, cc.emblemA || '#1d1838', 1], [1, cc.panel || '#120f27', 1]] } });
            content.unshift({ t: 'box', x: W / 2 - D / 2, y: 0, w: D, h: D, r: D / 2, fill: c1, a: 1,
                grad: { dir: 'v', stops: [[0, c1, 1], [1, c2, 1]] }, shadow: { color: c1, a: 0.35, blur: 40, y: 6 } });
        }
        icon(W / 2, D / 2, Math.round(D * 0.6 * iconScale));
        radius = 18;
    }

    // ---- the ground: the skin's frame, or each layout's own
    var gx = 0, gy = 0, gw = W, gh = H;
    if (ribbon) {
        gy = ribbon.y;
        gh = ribbon.h;
    }
    if (hasFrame) {
        ground.push({ t: 'nine', x: gx, y: gy, w: gw, h: gh, src: 'skin:skin-frame.png', slice: fr.slice, scale: fr.scale, edges: fr.edges || 'stretch' });
    } else if (layout === 'wide') {
        ground.push({ t: 'box', x: 0, y: 0, w: W, h: H, r: 44, fill: cc.frame ? cc.frame[1] : '#8c52ff', a: 1,
            grad: { dir: 'h', stops: [[0, cc.frame[0], 1], [0.38, cc.frame[1], 1], [0.72, cc.frame[2], 1], [1, cc.frame[3], 1]] },
            shadow: { color: c1, a: 0.42, blur: 60, y: 10 } });
        ground.push({ t: 'box', x: 3, y: 3, w: W - 6, h: H - 6, r: 41, fill: cc.panel || '#120f27', a: 1 });
        ground.push({ t: 'glow', x: 176 - 700, y: -300, w: 1400, h: 600, color: c1, a: 0.3 });
        ground.push({ t: 'glow', x: W - 600, y: H - 260, w: 1200, h: 520, color: c2, a: 0.18 });
    } else if (layout === 'set') {
        ground.push({ t: 'box', x: 0, y: 0, w: W, h: H, r: 30, fill: cc.panel || '#120f27', a: 1, stroke: c1, sa: 0.55, sw: 1.5,
            shadow: { color: c1, a: 0.35, blur: 50, y: 8 } });
        ground.push({ t: 'glow', x: W / 2 - 360, y: -220, w: 720, h: 440, color: c1, a: a.kind === 'follow' ? 0.22 : 0.28 });
    } else if (layout === 'banner') {
        ground.push({ t: 'box', x: 0, y: 0, w: W, h: H, r: 28, fill: cc.panel || '#120f27', a: 1, stroke: c1, sa: 0.5, sw: 1.5,
            shadow: { color: c1, a: 0.32, blur: 48, y: 8 } });
        ground.push({ t: 'glow', x: -260, y: -H * 0.6, w: 760, h: H * 2.2, color: c1, a: 0.3 });
        ground.push({ t: 'box', x: 14, y: 18, w: 6, h: H - 36, r: 3, fill: c1, a: 1, grad: { dir: 'v', stops: [[0, c1, 1], [1, c2, 1]] } });
    } else if (layout === 'plaque') {
        ground.push({ t: 'box', x: 0, y: 0, w: W, h: H, r: 22, fill: cc.panel || '#120f27', a: 1, stroke: cc.frame ? cc.frame[1] : c1, sa: 0.9, sw: 2.5,
            shadow: { color: c1, a: 0.3, blur: 50, y: 10 } });
        ground.push({ t: 'glow', x: W / 2 - 420, y: -240, w: 840, h: 520, color: c1, a: 0.24 });
        ground.push({ t: 'box', x: 12, y: 12, w: W - 24, h: H - 24, r: 13, fill: '#000000', a: 0, stroke: cc.ink || '#f3f1ff', sa: 0.16, sw: 1 });
        // A small diamond at each corner of the inner rule
        var dm = 'M0 -9 L9 0 L0 9 L-9 0 Z';
        var corners = [[12, 12], [W - 12, 12], [12, H - 12], [W - 12, H - 12]];
        for (var k = 0; k < 4; k++)
            ground.push({ t: 'path', x: corners[k][0], y: corners[k][1], scale: 1, d: dm, fill: c1, a: 0.9 });
    } else if (layout === 'badge') {
        ground.push({ t: 'path', x: 0, y: gy, scale: 1, d: 'M-38 14 L30 14 L30 ' + (gh - 4) + ' L-38 ' + (gh - 4) + ' L-14 ' + ((gh + 10) / 2) + ' Z',
            fill: hexMix(c1, cc.panel || '#120f27', 0.45), a: 1 });
        ground.push({ t: 'path', x: W, y: gy, scale: 1, d: 'M38 14 L-30 14 L-30 ' + (gh - 4) + ' L38 ' + (gh - 4) + ' L14 ' + ((gh + 10) / 2) + ' Z',
            fill: hexMix(c1, cc.panel || '#120f27', 0.45), a: 1 });
        ground.push({ t: 'box', x: 0, y: gy, w: W, h: gh, r: 14, fill: cc.panel || '#120f27', a: 1, stroke: c1, sa: 0.65, sw: 2,
            shadow: { color: '#000000', a: 0.45, blur: 30, y: 10 } });
        ground.push({ t: 'glow', x: W / 2 - 320, y: gy - 120, w: 640, h: 300, color: c1, a: 0.22 });
    } else if (layout === 'screen') {
        ground.push({ t: 'box', x: 0, y: 0, w: W, h: H, r: 14, fill: cc.shade || '#080614', a: 0.94, stroke: cc.frame ? cc.frame[0] : c1, sa: 0.55, sw: 1.5,
            shadow: { color: cc.frame ? cc.frame[0] : c1, a: 0.3, blur: 44, y: 6 } });
        ground.push({ t: 'box', x: 1.5, y: 1.5, w: W - 3, h: 48, r: 12.5, fill: hexMix(cc.panel || '#120f27', cc.frame ? cc.frame[1] : c1, 0.35), a: 1 });
        ground.push({ t: 'box', x: 1.5, y: 30, w: W - 3, h: 20, r: 0, fill: hexMix(cc.panel || '#120f27', cc.frame ? cc.frame[1] : c1, 0.35), a: 1 });
        ground.push({ t: 'box', x: 0, y: 49.5, w: W, h: 1.5, r: 0, fill: cc.frame ? cc.frame[0] : c1, a: 0.5 });
        ground.push({ t: 'glow', x: W / 2 - 500, y: 50, w: 1000, h: H, color: cc.frame ? cc.frame[0] : c1, a: 0.1 });
    }
    if (files.texture) {
        // Over the frame's middle (inside its slice insets), at the texture's own scale
        var ins = hasFrame ? fr.slice.map(function (v) { return v * fr.scale; }) : [3, 3, 3, 3];
        var ts = (skin.texture && skin.texture.scale) || (hasFrame ? fr.scale : 0.5);
        ground.push({ t: 'tile', x: ins[3], y: gy + ins[0], w: W - ins[1] - ins[3], h: gh - ins[0] - ins[2], src: 'skin:' + files.texture.name,
            tw: files.texture.w * ts, th: files.texture.h * ts, a: skin.texture ? skin.texture.opacity : 0.35, r: hasFrame ? 0 : (ribbon ? 12 : radius - 3) });
    }
    if (layout === 'screen') {
        // Scanlines over the window's body; the label as its title, three lamps before it
        // Scanlines over the window's body: by default only without a frame of the skin's own
        var sl = skin.screen && typeof skin.screen.scanlines === 'boolean' ? skin.screen.scanlines : !hasFrame;
        if (sl)
            ground.push({ t: 'lines', x: 2, y: titleH + 2, w: W - 4, h: H - titleH - 4, gap: 4, color: '#000000', a: 0.22 });
        var lx = hasFrame ? pad[3] : 96;
        if (!hasFrame) {
            var lamps = [cc.frame ? cc.frame[2] : '#f0469b', cc.frame ? cc.frame[3] : '#f5b942', cc.frame ? cc.frame[0] : '#00f2ff'];
            for (var l = 0; l < 3; l++)
                ground.push({ t: 'box', x: 22 + l * 22, y: titleH / 2 - 7, w: 14, h: 14, r: 7, fill: lamps[l], a: 0.95 });
        }
        // In a window the label is its title: up there, centred in the title bar's height
        for (var q = 0; q < content.length; q++) {
            if (content[q].role === 'label') {
                var lab = content[q];
                lab.x = lx;
                lab.w = W - lx - pad[1];
                lab.y = titleH / 2 - lab.h / 2;
            }
        }
    }

    // ---- decorations, behind or in front, for this kind
    var decor = skin.decor || [];
    for (var di = 0; di < decor.length; di++) {
        var d = decor[di];
        if (!forKind(d.kinds, a.kind))
            continue;
        var at = anchorAt(d.anchor, W, H);
        var dw = d.w, dh = d.w * (d.ratio || 1);
        var item = { t: 'img', x: at.x + d.x - dw / 2, y: at.y + d.y - dh / 2, w: dw, h: dh, src: 'skin:' + d.file + '.png', motion: d.motion,
            period: d.period, phase: d.phase, rotate: d.rotate, origin: d.motion === 'swing' ? 'top' : 'center', role: 'decor', reverse: !!d.reverse };
        if (d.layer === 'back' || d.anchor === 'behind')
            back.push(item);
        else
            front.push(item);
    }

    // ---- more coming up, under the card
    var more = [];
    if (waiting > 0) {
        var words2 = waiting === 1 ? '1 more coming up' : waiting + ' more coming up';
        var heads = Math.min(3, (next || []).length);
        var tw = estWidth(words2, 19, 700) + 6;
        var pw2 = 10 + heads * 20 + (heads ? 10 + 12 : 10) + tw + 20;
        var px2 = (W - pw2) / 2, py = H + 18;
        more.push({ t: 'box', x: px2, y: py, w: pw2, h: 46, r: 23, fill: cc.shade || '#080614', a: 0.72, stroke: '#ffffff', sa: 0.12, sw: 1 });
        for (var hi = 0; hi < heads; hi++) {
            var n = next[hi];
            more.push({ t: 'box', x: px2 + 10 + hi * 20, y: py + 8, w: 30, h: 30, r: 15, fill: n.face === 'initial' ? (n.color || '#cdb6ff') : (cc.panel || '#120f27'),
                a: n.face === 'initial' ? 0.9 : 1, stroke: cc.panel || '#120f27', sa: 1, sw: 2 });
            if (n.face === 'initial')
                more.push(textOf('chip', n.initial || '', { x: px2 + 10 + hi * 20, y: py + 8 + 15 - 9, w: 30 }, 14, { weight: 800, align: 'center', lh: 1.28 },
                    skin, cc.panel || '#120f27'));
            else
                more.push({ t: 'img', x: px2 + 15 + hi * 20, y: py + 13, w: 20, h: 20, src: 'app:' + (n.icon || 'heart'), motion: 'none', role: 'head',
                    tint: style.look ? [n.color || c1, n.color || c1] : null });
        }
        more.push(textOf('more', words2, { x: px2 + 10 + heads * 20 + (heads ? 22 : 10), y: py + 23 - 12, w: tw }, 19, { weight: 700, lh: 1.26 }, skin,
            cc.moreInk || '#e7e4fa'));
    }
    return { w: W, h: H, radius: radius, layout: layout, items: back.concat(ground, content, front, more) };
}
