// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Nameplates (docs/controller-skins.md "Nameplates"): a frame around a player's picture and the
// colour of their name, together, as everybody sees them: in the friends list, at the players in a
// session, on the pictures of a game night. Each is drawn from a few numbers (its colours, what
// decorates its ring, how that moves), the same in every app (the app's controls/Nameplate.qml draws
// these with the same numbers), so a nameplate is a few bytes on the wire, never a picture.
//
// drawFrame(ctx, plate, cx, cy, r, t): the frame around a picture of radius r at (cx, cy), t seconds
// into its motion (0 for a still picture); fillName(ctx, plate, text, x, y): the name in its colours.
// Only what the browser's canvas and the app's QML Canvas both draw alike, in JavaScript the app's
// engine reads too (no spread of objects or arguments): the app loads this very file
// (gui/src/qml/controls/nameplates.mjs, a copy word for word: test/web/nameplates.test.mjs).

/**
 * The nameplates: id -> {name, ring (the frame's colours, clockwise from the top), glow (its light),
 * text (the name's colours, left to right), deco (what sits on the ring: DECO below), accent (the
 * decoration's own colours), exclusive (never sold: Kindred, of Bring your friends' set)}.
 */
export const NAMEPLATES = {
  aurora: { name: 'Aurora', ring: ['#00f2ff', '#8c52ff', '#f0469b', '#ffd166', '#00f2ff'], glow: 'rgba(140, 82, 255, 0.65)',
    text: ['#7cf7ff', '#b89bff', '#ff8cc6'], deco: 'shimmer', accent: ['#ffffff'] },
  laurel: { name: 'Gold Laurel', ring: ['#fff1b8', '#e8b64c', '#a8741a', '#e8b64c', '#fff1b8'], glow: 'rgba(232, 182, 76, 0.55)',
    text: ['#fff1b8', '#f0c45a', '#d99a2b'], deco: 'laurel', accent: ['#e8b64c', '#fff1b8'] },
  neon: { name: 'Neon Pulse', ring: ['#00f2ff', '#00f2ff', '#ff2bd6', '#ff2bd6', '#00f2ff'], glow: 'rgba(0, 242, 255, 0.75)',
    text: ['#5ff8ff', '#ff6be3'], deco: 'double', accent: ['#ff2bd6'] },
  ember: { name: 'Ember', ring: ['#ffd36e', '#ff7a2f', '#e3262f', '#ff7a2f', '#ffd36e'], glow: 'rgba(255, 106, 47, 0.6)',
    text: ['#ffd36e', '#ff7a2f', '#ff4b3e'], deco: 'sparks', accent: ['#ffd36e', '#ff7a2f'] },
  frost: { name: 'Frost', ring: ['#ffffff', '#bfe9ff', '#6cc4ff', '#bfe9ff', '#ffffff'], glow: 'rgba(140, 210, 255, 0.6)',
    text: ['#ffffff', '#b8e6ff', '#7fcbff'], deco: 'crystals', accent: ['#ffffff', '#bfe9ff'] },
  pixel: { name: 'Pixel', ring: ['#39ff8f', '#39ff8f', '#ffe14d', '#ff5e9c', '#39ff8f'], glow: 'rgba(57, 255, 143, 0.5)',
    text: ['#39ff8f', '#ffe14d', '#ff5e9c'], deco: 'steps', accent: ['#39ff8f', '#ffe14d', '#ff5e9c'] },
  galaxy: { name: 'Galaxy', ring: ['#1b0f4a', '#5b2bd6', '#c06bff', '#3c7bff', '#1b0f4a'], glow: 'rgba(120, 80, 255, 0.7)',
    text: ['#c9b5ff', '#8fb3ff', '#ffffff'], deco: 'stars', accent: ['#ffffff', '#cfe0ff'] },
  sweetheart: { name: 'Sweetheart', ring: ['#ff9ac7', '#ff4f8b', '#d81b60', '#ff4f8b', '#ff9ac7'], glow: 'rgba(255, 79, 139, 0.6)',
    text: ['#ffc2dc', '#ff6fa3'], deco: 'hearts', accent: ['#ff4f8b', '#ffc2dc'] },
  sakura: { name: 'Sakura', ring: ['#ffe4ef', '#ffb3cf', '#f48fb1', '#ffb3cf', '#ffe4ef'], glow: 'rgba(255, 179, 207, 0.55)',
    text: ['#ffe4ef', '#ff9fc2'], deco: 'petals', accent: ['#ffc6dc', '#ff9fc2'] },
  deepsea: { name: 'Deep Sea', ring: ['#00e5ff', '#0091ea', '#01579b', '#0091ea', '#00e5ff'], glow: 'rgba(0, 170, 255, 0.6)',
    text: ['#9ff4ff', '#3fc3ff'], deco: 'bubbles', accent: ['#c9fbff'] },
  thunder: { name: 'Thunder', ring: ['#fff59d', '#ffd400', '#3d5afe', '#ffd400', '#fff59d'], glow: 'rgba(255, 212, 0, 0.6)',
    text: ['#fff59d', '#ffd400', '#8ea2ff'], deco: 'bolts', accent: ['#ffe94d', '#ffffff'] },
  royal: { name: 'Royal', ring: ['#ffd76a', '#7b2ff7', '#4a148c', '#7b2ff7', '#ffd76a'], glow: 'rgba(123, 47, 247, 0.6)',
    text: ['#ffe28a', '#c59bff'], deco: 'crown', accent: ['#ffd76a', '#ff4f8b'] },
  orbit: { name: 'Orbit', ring: ['#9be7ff', '#4dd0e1', '#26a69a', '#4dd0e1', '#9be7ff'], glow: 'rgba(77, 208, 225, 0.55)',
    text: ['#c8f6ff', '#6fe0ea'], deco: 'orbit', accent: ['#ff8a65', '#ffe0b2'] },
  slime: { name: 'Slime', ring: ['#ccff90', '#76ff03', '#33b800', '#76ff03', '#ccff90'], glow: 'rgba(118, 255, 3, 0.55)',
    text: ['#e2ffb8', '#8dff3a'], deco: 'drips', accent: ['#76ff03', '#b2ff59'] },
  jungle: { name: 'Jungle', ring: ['#a5d66f', '#43a047', '#1b5e20', '#43a047', '#a5d66f'], glow: 'rgba(67, 160, 71, 0.55)',
    text: ['#c5e8a0', '#66bb6a'], deco: 'vines', accent: ['#66bb6a', '#2e7d32', '#ff8a80'] },
  turbo: { name: 'Turbo', ring: ['#ffffff', '#ff1744', '#ffffff', '#ff1744', '#ffffff'], glow: 'rgba(255, 23, 68, 0.55)',
    text: ['#ffffff', '#ff5a6e'], deco: 'checker', accent: ['#ffffff', '#111111', '#ff1744'] },
  rhythm: { name: 'Rhythm', ring: ['#ea80fc', '#7c4dff', '#18ffff', '#7c4dff', '#ea80fc'], glow: 'rgba(124, 77, 255, 0.6)',
    text: ['#f3b0ff', '#6ff8ff'], deco: 'notes', accent: ['#ffffff', '#18ffff'] },
  jewel: { name: 'Jewel', ring: ['#e0f7fa', '#80deea', '#ce93d8', '#80deea', '#e0f7fa'], glow: 'rgba(206, 147, 216, 0.55)',
    text: ['#ffffff', '#d7b4ff', '#9ff0ff'], deco: 'gems', accent: ['#ff4081', '#40c4ff', '#69f0ae', '#ffd740'] },
  winter: { name: 'Winter', ring: ['#ffffff', '#e3f2fd', '#90caf9', '#e3f2fd', '#ffffff'], glow: 'rgba(187, 222, 251, 0.6)',
    text: ['#ffffff', '#bbdefb'], deco: 'snow', accent: ['#ffffff'] },
  kitty: { name: 'Kitty', ring: ['#ffd1e8', '#ff8fc7', '#b388ff', '#ff8fc7', '#ffd1e8'], glow: 'rgba(255, 143, 199, 0.55)',
    text: ['#ffd1e8', '#d4b3ff'], deco: 'ears', accent: ['#ff8fc7', '#ffd1e8'] },
  imp: { name: 'Imp', ring: ['#ff8a80', '#ff1744', '#7f0000', '#ff1744', '#ff8a80'], glow: 'rgba(255, 23, 68, 0.6)',
    text: ['#ff9e9e', '#ff3d5a'], deco: 'horns', accent: ['#ff1744', '#ff8a80'] },
  angel: { name: 'Angel', ring: ['#ffffff', '#fff8e1', '#ffe082', '#fff8e1', '#ffffff'], glow: 'rgba(255, 236, 179, 0.7)',
    text: ['#ffffff', '#ffe9a8'], deco: 'halo', accent: ['#ffe082', '#ffffff'] },
  glitch: { name: 'Glitch', ring: ['#ffffff', '#00ffd5', '#ffffff', '#ff2a6d', '#ffffff'], glow: 'rgba(0, 255, 213, 0.5)',
    text: ['#00ffd5', '#ffffff', '#ff2a6d'], deco: 'glitch', accent: ['#00ffd5', '#ff2a6d'] },
  sunburst: { name: 'Sunburst', ring: ['#fff3c4', '#ffb300', '#ff6f00', '#ffb300', '#fff3c4'], glow: 'rgba(255, 179, 0, 0.6)',
    text: ['#fff3c4', '#ffb300', '#ff8a3d'], deco: 'rays', accent: ['#ffcc33', '#fff3c4'] },
  // Bring your friends' own (docs/friends.md): four lights, the one who brought them and the three who
  // came, linked by threads, gathering now and then
  kindred: { name: 'Kindred', ring: ['#ffd59a', '#ffb84d', '#f0469b', '#8c52ff', '#ffd59a'], glow: 'rgba(255, 184, 77, 0.6)',
    text: ['#ffd59a', '#ff8cc6', '#b89bff'], deco: 'kindred', accent: ['#ffb84d', '#f0469b', '#8c52ff', '#4dd0e1'], exclusive: true },
};

/** Whether a nameplate is sold (on Ko-fi), not only earned (Kindred). */
export function sold(id) {
  return Object.prototype.hasOwnProperty.call(NAMEPLATES, id) && !NAMEPLATES[id].exclusive;
}

/** A nameplate by its id, or null. */
export function nameplateOf(id) {
  return typeof id === 'string' && Object.prototype.hasOwnProperty.call(NAMEPLATES, id) ? Object.assign({ id }, NAMEPLATES[id]) : null;
}

// ------------------------------------------------------------------ small shapes

/**
 * An oval at (x, y), turned by `turn`, added to the path (begun before): the browser's ellipse() and
 * the app's QML Canvas take different numbers, this the same everywhere.
 */
function oval(ctx, x, y, rx, ry, turn = 0) {
  ctx.save();
  ctx.translate(x, y);
  ctx.rotate(turn);
  ctx.scale(rx, ry);
  ctx.moveTo(1, 0);
  ctx.arc(0, 0, 1, 0, Math.PI * 2);
  ctx.restore();
}

/** A gradient round (cx, cy) from `start` (the browser's conic one; the app's QML Canvas: its conical one). */
function roundGradient(ctx, start, cx, cy, rr) {
  if (typeof ctx.createConicGradient === 'function') return ctx.createConicGradient(start, cx, cy);
  if (typeof ctx.createConicalGradient === 'function') return ctx.createConicalGradient(cx, cy, -start);
  return ctx.createLinearGradient(cx - rr, cy - rr, cx + rr, cy + rr);
}

function star(ctx, x, y, outer, inner, points = 5, turn = 0) {
  ctx.beginPath();
  for (let i = 0; i < points * 2; i++) {
    const r = i % 2 ? inner : outer;
    const a = turn - Math.PI / 2 + (i * Math.PI) / points;
    if (i) ctx.lineTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
    else ctx.moveTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
  }
  ctx.closePath();
}

function heart(ctx, x, y, s) {
  ctx.beginPath();
  ctx.moveTo(x, y + s * 0.35);
  ctx.bezierCurveTo(x - s * 1.1, y - s * 0.35, x - s * 0.45, y - s * 1.05, x, y - s * 0.45);
  ctx.bezierCurveTo(x + s * 0.45, y - s * 1.05, x + s * 1.1, y - s * 0.35, x, y + s * 0.35);
  ctx.closePath();
}

function around(cx, cy, r, a) {
  return [cx + Math.cos(a) * r, cy + Math.sin(a) * r];
}

/** A soft dot of light. */
function glint(ctx, x, y, s, colour = 'rgba(255, 255, 255, 0.95)') {
  const g = ctx.createRadialGradient(x, y, 0, x, y, s);
  g.addColorStop(0, colour);
  g.addColorStop(1, 'rgba(255, 255, 255, 0)');
  ctx.fillStyle = g;
  ctx.beginPath();
  ctx.arc(x, y, s, 0, Math.PI * 2);
  ctx.fill();
}

// ------------------------------------------------------------------ what sits on the ring

/** Each decoration: (ctx, plate, cx, cy, r (the picture), rr (the ring's middle), w (its width), t). */
const DECO = {
  kindred(ctx, p, cx, cy, r, rr, w, t) {
    // Four lights round the top, now spread, now gathered close (a breath every four seconds)
    const breath = 0.5 - 0.5 * Math.cos(((t * 0.25) % 1) * Math.PI * 2);
    const near = breath * breath;
    const gap = Math.PI * 0.42 * (1 - near) + 0.3 * near;
    const middle = -Math.PI / 2 + Math.sin(t * 0.5) * 0.35;
    const out = rr + w * 0.95;
    const at = [0, 1, 2, 3].map((i) => middle + (i - 1.5) * gap);
    // The threads between them, just outside the ring
    ctx.save();
    ctx.lineCap = 'round';
    ctx.shadowColor = p.glow;
    ctx.shadowBlur = w * 1.2;
    for (let i = 0; i < 3; i++) {
      const [x0, y0] = around(cx, cy, out, at[i]);
      const [x1, y1] = around(cx, cy, out, at[i + 1]);
      const g = ctx.createLinearGradient(x0, y0, x1, y1);
      g.addColorStop(0, p.accent[i]);
      g.addColorStop(1, p.accent[i + 1]);
      ctx.strokeStyle = g;
      ctx.lineWidth = Math.max(1, w * 0.3);
      ctx.globalAlpha = 0.85;
      ctx.beginPath();
      ctx.arc(cx, cy, out, at[i], at[i + 1]);
      ctx.stroke();
    }
    ctx.globalAlpha = 1;
    // The lights: a colour each, a white heart of light
    for (let i = 0; i < 4; i++) {
      const [x, y] = around(cx, cy, out, at[i]);
      const s = w * (0.8 + 0.1 * Math.sin(t * 3 + i * 1.7));
      ctx.fillStyle = p.accent[i];
      ctx.shadowColor = p.accent[i];
      ctx.shadowBlur = w * 1.6;
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.shadowBlur = 0;
      glint(ctx, x - s * 0.25, y - s * 0.25, s * 0.75);
    }
    // Gathered: a small heart rises over them
    if (near > 0.6) {
      // It grows as it rises, and is there whole only where they are closest
      const k = Math.min(1, (near - 0.6) / 0.35);
      const [hx, hy] = around(cx, cy, out + w * (1.8 + k), middle);
      ctx.globalAlpha = Math.min(1, k * 1.6);
      ctx.fillStyle = '#ff8cc6';
      ctx.shadowColor = 'rgba(255, 140, 198, 0.9)';
      ctx.shadowBlur = w * 1.5;
      heart(ctx, hx, hy + w * 0.4, w * (0.6 + 0.9 * k));
      ctx.fill();
    }
    ctx.restore();
  },
  shimmer(ctx, p, cx, cy, r, rr, w, t) {
    const [x, y] = around(cx, cy, rr, -Math.PI / 2 + t * 1.4);
    glint(ctx, x, y, w * 2.4);
  },
  double(ctx, p, cx, cy, r, rr, w, t) {
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = w * 0.35;
    ctx.globalAlpha = 0.75 + 0.25 * Math.sin(t * 4);
    ctx.shadowColor = p.accent[0];
    ctx.shadowBlur = w * 2;
    ctx.beginPath();
    ctx.arc(cx, cy, rr + w * 1.1, 0, Math.PI * 2);
    ctx.stroke();
  },
  laurel(ctx, p, cx, cy, r, rr, w) {
    for (const side of [-1, 1]) {
      for (let i = 0; i < 6; i++) {
        const a = Math.PI / 2 + side * (0.25 + i * 0.22);
        const [x, y] = around(cx, cy, rr + w * 0.6, a);
        ctx.save();
        ctx.translate(x, y);
        ctx.rotate(a + (side > 0 ? -0.9 : 0.9) + Math.PI / 2);
        ctx.fillStyle = i % 2 ? p.accent[1] : p.accent[0];
        ctx.beginPath();
        oval(ctx, 0, 0, w * 0.55, w * 1.15, 0);
        ctx.fill();
        ctx.restore();
      }
    }
  },
  sparks(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 5; i++) {
      const k = (t * 0.5 + i / 5) % 1;
      const a = -Math.PI / 2 + (i - 2) * 0.35;
      const x = cx + Math.cos(a) * rr + Math.sin(i * 7 + k * 6) * w * 0.6;
      const y = cy + Math.sin(a) * rr - k * r * 0.55;
      ctx.globalAlpha = 1 - k;
      ctx.fillStyle = p.accent[i % 2];
      ctx.beginPath();
      ctx.arc(x, y, w * (0.45 - k * 0.25), 0, Math.PI * 2);
      ctx.fill();
    }
  },
  crystals(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 4; i++) {
      const a = -Math.PI / 4 + i * (Math.PI / 2);
      const [x, y] = around(cx, cy, rr, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a);
      // A shard of ice, longer outwards, catching the light now and then
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      ctx.moveTo(w * 2.2, 0);
      ctx.lineTo(0, w * 0.55);
      ctx.lineTo(-w * 0.9, 0);
      ctx.lineTo(0, -w * 0.55);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = p.accent[0];
      ctx.beginPath();
      ctx.moveTo(w * 2.2, 0);
      ctx.lineTo(0, -w * 0.55);
      ctx.lineTo(w * 0.3, 0);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
      if (((t * 0.7 + i * 0.25) % 1) < 0.18) {
        const [gx, gy] = around(cx, cy, rr + w * 1.6, a);
        glint(ctx, gx, gy, w * 1.4);
      }
    }
  },
  stars(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 7; i++) {
      const a = -Math.PI / 2 + i * 0.9 + t * 0.15;
      const d = rr + w * (1.3 + (i % 3) * 0.7);
      const [x, y] = around(cx, cy, d, a);
      const tw = 0.55 + 0.45 * Math.sin(t * 3 + i * 1.7);
      ctx.globalAlpha = tw;
      ctx.fillStyle = p.accent[i % 2];
      ctx.shadowColor = '#ffffff';
      ctx.shadowBlur = w * 1.5;
      star(ctx, x, y, w * (0.55 + (i % 2) * 0.35) * (0.7 + tw * 0.3), w * 0.2, 4, i);
      ctx.fill();
    }
  },
  hearts(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 5; i++) {
      const a = -Math.PI / 2 + i * ((Math.PI * 2) / 5) + Math.sin(t * 2 + i) * 0.06;
      const [x, y] = around(cx, cy, rr + w * 0.15, a);
      const beat = 1 + 0.15 * Math.max(0, Math.sin(t * 6 + i));
      ctx.fillStyle = p.accent[i % 2];
      ctx.shadowColor = p.glow;
      ctx.shadowBlur = w * 1.4;
      heart(ctx, x, y + w * 0.35, w * 1.6 * beat);
      ctx.fill();
    }
  },
  petals(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.25 + i / 6) % 1;
      const a = -Math.PI * 0.15 + i * 0.32;
      const [x0, y0] = around(cx, cy, rr, a);
      const x = x0 + k * r * 0.5 + Math.sin(k * 7 + i) * w;
      const y = y0 + k * r * 0.7;
      ctx.save();
      ctx.globalAlpha = 1 - k * 0.8;
      ctx.translate(x, y);
      ctx.rotate(k * 4 + i);
      ctx.fillStyle = p.accent[i % 2];
      ctx.beginPath();
      ctx.moveTo(0, -w * 0.9);
      ctx.quadraticCurveTo(w * 0.8, -w * 0.2, 0, w * 0.9);
      ctx.quadraticCurveTo(-w * 0.8, -w * 0.2, 0, -w * 0.9);
      ctx.fill();
      ctx.restore();
    }
  },
  bubbles(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.35 + i / 6) % 1;
      const [x0, y0] = around(cx, cy, rr + w * 0.4, 0.15 + i * 0.12);
      const x = x0 + Math.sin(k * 6 + i) * w * 0.8;
      const y = y0 - k * r * 1.1;
      const s = w * (0.6 + (i % 3) * 0.3);
      ctx.globalAlpha = 1 - k * 0.85;
      ctx.fillStyle = 'rgba(160, 240, 255, 0.18)';
      ctx.strokeStyle = p.accent[0];
      ctx.lineWidth = Math.max(1.2, w * 0.22);
      ctx.beginPath();
      ctx.arc(x, y, s, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      glint(ctx, x - s * 0.35, y - s * 0.35, s * 0.55);
    }
  },
  bolts(ctx, p, cx, cy, r, rr, w, t) {
    for (const side of [-1, 1]) {
      const flash = ((t * 0.8 + (side > 0 ? 0.5 : 0)) % 1) < 0.12 ? 1.4 : 1;
      const [x, y] = around(cx, cy, rr + w * 0.6, side > 0 ? -0.55 : Math.PI + 0.55);
      ctx.save();
      ctx.translate(x, y);
      ctx.scale(side * flash, flash);
      ctx.fillStyle = p.accent[0];
      ctx.shadowColor = p.accent[1];
      ctx.shadowBlur = w * 2.5 * flash;
      ctx.beginPath();
      ctx.moveTo(w * 0.2, -w * 1.9);
      ctx.lineTo(w * 1.3, -w * 1.9);
      ctx.lineTo(w * 0.6, -w * 0.3);
      ctx.lineTo(w * 1.5, -w * 0.3);
      ctx.lineTo(-w * 0.3, w * 2.1);
      ctx.lineTo(w * 0.25, w * 0.25);
      ctx.lineTo(-w * 0.6, w * 0.25);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
    }
  },
  crown(ctx, p, cx, cy, r, rr, w, t) {
    const y = cy - rr - w * 0.4;
    const s = w * 1.7;
    ctx.fillStyle = p.accent[0];
    ctx.shadowColor = p.glow;
    ctx.shadowBlur = w * 1.2;
    ctx.beginPath();
    ctx.moveTo(cx - s * 1.5, y + s * 0.4);
    ctx.lineTo(cx - s * 1.6, y - s * 0.9);
    ctx.lineTo(cx - s * 0.7, y - s * 0.15);
    ctx.lineTo(cx, y - s * 1.25);
    ctx.lineTo(cx + s * 0.7, y - s * 0.15);
    ctx.lineTo(cx + s * 1.6, y - s * 0.9);
    ctx.lineTo(cx + s * 1.5, y + s * 0.4);
    ctx.closePath();
    ctx.fill();
    ctx.shadowBlur = 0;
    ctx.fillStyle = p.accent[1];
    for (const dx of [-1.6, 0, 1.6]) {
      ctx.beginPath();
      ctx.arc(cx + dx * s * (dx ? 1 : 1), y - s * (dx ? 0.9 : 1.25), s * 0.22, 0, Math.PI * 2);
      ctx.fill();
    }
    glint(ctx, cx - s * 0.6 + ((t * 0.6) % 1) * s * 1.2, y - s * 0.2, s * 0.6, 'rgba(255, 255, 255, 0.8)');
  },
  orbit(ctx, p, cx, cy, r, rr, w, t) {
    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(-0.35);
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.35)';
    ctx.lineWidth = Math.max(1, w * 0.18);
    ctx.beginPath();
    oval(ctx, 0, 0, rr + w * 1.6, (rr + w * 1.6) * 0.38, 0);
    ctx.stroke();
    const a = t * 1.1;
    const x = Math.cos(a) * (rr + w * 1.6);
    const y = Math.sin(a) * (rr + w * 1.6) * 0.38;
    // In front of the picture on the lower half of its way, as a planet goes round
    const g = ctx.createRadialGradient(x - w * 0.3, y - w * 0.3, 0, x, y, w * 1.1);
    g.addColorStop(0, p.accent[1]);
    g.addColorStop(1, p.accent[0]);
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.arc(x, y, w * 1.05, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
  },
  drips(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 5; i++) {
      const a = Math.PI / 2 + (i - 2) * 0.32;
      const [x, y] = around(cx, cy, rr, a);
      const len = w * (1.2 + ((Math.sin(t * 1.3 + i * 2) + 1) / 2) * 1.6 + (i % 2) * 0.6);
      ctx.fillStyle = p.accent[i % 2];
      ctx.beginPath();
      ctx.moveTo(x - w * 0.45, y);
      ctx.lineTo(x - w * 0.3, y + len);
      ctx.arc(x, y + len, w * 0.42, Math.PI, 0, true);
      ctx.lineTo(x + w * 0.45, y);
      ctx.closePath();
      ctx.fill();
      glint(ctx, x - w * 0.15, y + len - w * 0.1, w * 0.25);
    }
  },
  vines(ctx, p, cx, cy, r, rr, w, t) {
    ctx.strokeStyle = p.accent[1];
    ctx.lineWidth = Math.max(1, w * 0.3);
    ctx.beginPath();
    for (let i = 0; i <= 60; i++) {
      const a = (i / 60) * Math.PI * 2;
      const d = rr + Math.sin(a * 7) * w * 0.6;
      const [x, y] = around(cx, cy, d, a);
      if (i) ctx.lineTo(x, y);
      else ctx.moveTo(x, y);
    }
    ctx.stroke();
    for (let i = 0; i < 9; i++) {
      const a = (i / 9) * Math.PI * 2 + 0.2;
      const [x, y] = around(cx, cy, rr + w * 0.9, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a + Math.sin(t * 2 + i) * 0.2);
      ctx.fillStyle = p.accent[0];
      ctx.beginPath();
      oval(ctx, 0, 0, w * 0.9, w * 0.45, 0);
      ctx.fill();
      ctx.restore();
    }
    // One flower
    const [fx, fy] = around(cx, cy, rr + w * 0.4, -Math.PI * 0.8);
    ctx.fillStyle = p.accent[2];
    for (let k = 0; k < 5; k++) {
      const [px, py] = around(fx, fy, w * 0.6, (k / 5) * Math.PI * 2 + t * 0.4);
      ctx.beginPath();
      ctx.arc(px, py, w * 0.5, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.fillStyle = '#fff59d';
    ctx.beginPath();
    ctx.arc(fx, fy, w * 0.35, 0, Math.PI * 2);
    ctx.fill();
  },
  checker(ctx, p, cx, cy, r, rr, w, t) {
    // A racing ring of black and white, and speed lines behind it
    const n = 24;
    for (let i = 0; i < n; i++) {
      const a0 = (i / n) * Math.PI * 2 + t * 0.6;
      ctx.strokeStyle = i % 2 ? p.accent[1] : p.accent[0];
      ctx.lineWidth = w * 0.9;
      ctx.beginPath();
      ctx.arc(cx, cy, rr + w * 0.9, a0, a0 + (Math.PI * 2) / n);
      ctx.stroke();
    }
    ctx.strokeStyle = p.accent[2];
    ctx.lineCap = 'round';
    ctx.lineWidth = Math.max(1, w * 0.3);
    for (let i = 0; i < 3; i++) {
      const y = cy - r * 0.35 + i * r * 0.35;
      const run = ((t * 1.5 + i * 0.3) % 1) * w * 2;
      ctx.beginPath();
      ctx.moveTo(cx - rr - w * (2.2 + i) - run, y);
      ctx.lineTo(cx - rr - w * 1.2 - run, y);
      ctx.stroke();
    }
  },
  notes(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 3; i++) {
      const k = (t * 0.4 + i / 3) % 1;
      const [x0, y0] = around(cx, cy, rr + w, -0.3 + i * 0.25);
      const x = x0 + k * w * 2 + Math.sin(k * 6) * w * 0.5;
      const y = y0 - k * r * 0.8;
      ctx.globalAlpha = 1 - k;
      ctx.fillStyle = p.accent[i % 2];
      ctx.strokeStyle = p.accent[i % 2];
      ctx.lineWidth = Math.max(1, w * 0.25);
      ctx.beginPath();
      oval(ctx, x, y, w * 0.55, w * 0.4, -0.4);
      ctx.fill();
      ctx.beginPath();
      ctx.moveTo(x + w * 0.45, y);
      ctx.lineTo(x + w * 0.45, y - w * 1.8);
      ctx.quadraticCurveTo(x + w * 1.3, y - w * 1.4, x + w * 1.1, y - w * 0.8);
      ctx.stroke();
    }
  },
  gems(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 4; i++) {
      const a = -Math.PI / 2 + i * (Math.PI / 2);
      const [x, y] = around(cx, cy, rr, a);
      const s = w * 1.15;
      ctx.fillStyle = p.accent[i];
      ctx.shadowColor = p.accent[i];
      ctx.shadowBlur = w * 1.5;
      ctx.beginPath();
      ctx.moveTo(x, y - s);
      ctx.lineTo(x + s * 0.85, y);
      ctx.lineTo(x, y + s);
      ctx.lineTo(x - s * 0.85, y);
      ctx.closePath();
      ctx.fill();
      ctx.shadowBlur = 0;
      ctx.fillStyle = 'rgba(255, 255, 255, 0.55)';
      ctx.beginPath();
      ctx.moveTo(x, y - s);
      ctx.lineTo(x + s * 0.4, y - s * 0.2);
      ctx.lineTo(x - s * 0.4, y - s * 0.2);
      ctx.closePath();
      ctx.fill();
      if (((t * 0.5 + i * 0.25) % 1) < 0.15) glint(ctx, x + s * 0.3, y - s * 0.4, s);
    }
  },
  snow(ctx, p, cx, cy, r, rr, w, t) {
    for (let i = 0; i < 6; i++) {
      const k = (t * 0.2 + i / 6) % 1;
      const a = -Math.PI / 2 + (i - 2.5) * 0.55;
      const [x0, y0] = around(cx, cy, rr + w * 1.2, a);
      const x = x0 + Math.sin(k * 6 + i) * w * 0.6;
      const y = y0 + k * w * 3;
      const s = w * (0.6 + (i % 3) * 0.25);
      ctx.globalAlpha = 1 - k * 0.6;
      ctx.strokeStyle = p.accent[0];
      ctx.lineWidth = Math.max(1, w * 0.18);
      for (let j = 0; j < 3; j++) {
        const b = (j / 3) * Math.PI + k;
        ctx.beginPath();
        ctx.moveTo(x - Math.cos(b) * s, y - Math.sin(b) * s);
        ctx.lineTo(x + Math.cos(b) * s, y + Math.sin(b) * s);
        ctx.stroke();
      }
    }
  },
  ears(ctx, p, cx, cy, r, rr, w, t) {
    const twitch = Math.max(0, Math.sin(t * 2.5)) ** 8 * 0.25;
    for (const side of [-1, 1]) {
      const a = -Math.PI / 2 + side * 0.62;
      const [x, y] = around(cx, cy, rr, a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a + Math.PI / 2 + side * twitch);
      const s = w * 2.1;
      ctx.fillStyle = p.ring[1];
      ctx.beginPath();
      ctx.moveTo(-s * 0.75, s * 0.2);
      ctx.quadraticCurveTo(-s * 0.2, -s * 1.3, 0, -s * 1.4);
      ctx.quadraticCurveTo(s * 0.2, -s * 1.3, s * 0.75, s * 0.2);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = p.accent[1];
      ctx.beginPath();
      ctx.moveTo(-s * 0.38, s * 0.05);
      ctx.quadraticCurveTo(0, -s * 0.95, s * 0.38, s * 0.05);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
    }
  },
  horns(ctx, p, cx, cy, r, rr, w, t) {
    for (const side of [-1, 1]) {
      const a = -Math.PI / 2 + side * 0.55;
      const [x, y] = around(cx, cy, rr, a);
      const g = ctx.createLinearGradient(x, y, x + side * w * 2, y - w * 3);
      g.addColorStop(0, p.accent[0]);
      g.addColorStop(1, p.accent[1]);
      ctx.fillStyle = g;
      ctx.shadowColor = p.glow;
      ctx.shadowBlur = w * (1 + 0.5 * Math.sin(t * 3));
      ctx.beginPath();
      ctx.moveTo(x - side * w * 1.3, y + w * 0.6);
      ctx.quadraticCurveTo(x - side * w * 0.2, y - w * 2.2, x + side * w * 2.6, y - w * 4.2);
      ctx.quadraticCurveTo(x + side * w * 0.9, y - w * 1.6, x + side * w * 1.4, y + w * 0.7);
      ctx.closePath();
      ctx.fill();
      // A light along its edge
      ctx.strokeStyle = 'rgba(255, 220, 220, 0.6)';
      ctx.lineWidth = Math.max(1, w * 0.18);
      ctx.beginPath();
      ctx.moveTo(x - side * w * 0.6, y - w * 0.2);
      ctx.quadraticCurveTo(x + side * w * 0.2, y - w * 2.2, x + side * w * 2.4, y - w * 3.9);
      ctx.stroke();
    }
  },
  halo(ctx, p, cx, cy, r, rr, w, t) {
    const y = cy - rr - w * 2.2 + Math.sin(t * 2) * w * 0.4;
    ctx.strokeStyle = p.accent[0];
    ctx.lineWidth = w * 0.6;
    ctx.shadowColor = p.accent[0];
    ctx.shadowBlur = w * 3;
    ctx.beginPath();
    oval(ctx, cx, y, r * 0.62, r * 0.17, 0);
    ctx.stroke();
    ctx.shadowBlur = 0;
    glint(ctx, cx + Math.cos(t * 1.5) * r * 0.62, y + Math.sin(t * 1.5) * r * 0.17, w * 1.4);
  },
  glitch(ctx, p, cx, cy, r, rr, w, t) {
    // The ring twice more, shifted in its two colours, jumping now and then
    const jump = ((t * 1.7) % 1) < 0.15 ? 1.6 : 0.9;
    ctx.globalCompositeOperation = 'lighter';
    ctx.lineWidth = w * 0.7;
    ctx.strokeStyle = p.accent[0];
    ctx.beginPath();
    ctx.arc(cx - w * 0.6 * jump, cy, rr, 0, Math.PI * 2);
    ctx.stroke();
    ctx.strokeStyle = p.accent[1];
    ctx.beginPath();
    ctx.arc(cx + w * 0.6 * jump, cy + w * 0.2 * jump, rr, 0, Math.PI * 2);
    ctx.stroke();
    ctx.globalCompositeOperation = 'source-over';
    // Slices of the ring pushed sideways, and broken bars beside it
    for (let i = 0; i < 3; i++) {
      const a = ((t * 0.7 + i * 0.37) % 1) * Math.PI * 2;
      const [x, y] = around(cx, cy, rr, a);
      ctx.fillStyle = p.accent[i % 2];
      ctx.fillRect(x - w * 0.9 + (i % 2 ? w : -w) * jump, y - w * 0.3, w * 1.8, w * 0.6);
    }
    ctx.fillStyle = p.accent[Math.floor(t * 3) % 2];
    const by = cy - rr * 0.6 + ((t * 0.9) % 1) * rr * 1.2;
    ctx.fillRect(cx + rr + w * 0.4, by, w * 2.4 * jump, w * 0.45);
    ctx.fillRect(cx - rr - w * 2.6, by + w * 2.5, w * 1.8 * jump, w * 0.4);
  },
  rays(ctx, p, cx, cy, r, rr, w, t) {
    const n = 16;
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2 + t * 0.25;
      const len = w * (i % 2 ? 1.1 : 1.9) * (0.85 + 0.15 * Math.sin(t * 3 + i));
      const [x0, y0] = around(cx, cy, rr + w * 0.7, a);
      const [x1, y1] = around(cx, cy, rr + w * 0.7 + len, a);
      ctx.strokeStyle = p.accent[i % 2];
      ctx.lineCap = 'round';
      ctx.lineWidth = Math.max(1, w * (i % 2 ? 0.3 : 0.45));
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      ctx.stroke();
    }
  },
};

/**
 * The frame around a picture of radius `r` at (cx, cy), `t` seconds into its motion (0 for a still
 * picture): a ring in the nameplate's colours with its light, and what decorates it.
 */
export function drawFrame(ctx, plate, cx, cy, r, t = 0) {
  if (!plate) return;
  const w = Math.max(3, r * 0.16);
  const rr = r + w * 0.55;
  ctx.save();
  if (plate.deco === 'steps') {
    // A ring of little squares, as a game of old drew one
    const n = Math.max(16, Math.round(r * 0.9));
    ctx.shadowColor = plate.glow;
    ctx.shadowBlur = r * 0.25;
    for (let i = 0; i < n; i++) {
      const a = (i / n) * Math.PI * 2;
      ctx.fillStyle = plate.accent[(i + Math.floor(t * 6)) % plate.accent.length];
      const s = w * 0.95;
      ctx.fillRect(Math.round(cx + Math.cos(a) * rr - s / 2), Math.round(cy + Math.sin(a) * rr - s / 2), s, s);
    }
    ctx.restore();
    return;
  }
  // The ring, in its colours, turning slowly, with its light behind it
  ctx.shadowColor = plate.glow;
  ctx.shadowBlur = r * 0.45;
  const g = roundGradient(ctx, -Math.PI / 2 + t * 0.6, cx, cy, rr);
  plate.ring.forEach((c, i) => g.addColorStop(i / (plate.ring.length - 1), c));
  ctx.strokeStyle = g;
  ctx.lineWidth = w;
  ctx.beginPath();
  ctx.arc(cx, cy, rr, 0, Math.PI * 2);
  ctx.stroke();
  ctx.shadowBlur = 0;
  const deco = DECO[plate.deco];
  if (deco) {
    ctx.save();
    deco(ctx, plate, cx, cy, r, rr, w, t);
    ctx.restore();
  }
  ctx.restore();
}

/** The name in its nameplate's colours (or plain `fallback`), set already in ctx.font, at (x, y). */
export function fillName(ctx, plate, text, x, y, fallback = '#f3f1ff') {
  if (!plate) {
    ctx.fillStyle = fallback;
    ctx.fillText(text, x, y);
    return;
  }
  const w = ctx.measureText(text).width;
  const left = ctx.textAlign === 'center' ? x - w / 2 : ctx.textAlign === 'right' ? x - w : x;
  const g = ctx.createLinearGradient(left, 0, left + w, 0);
  plate.text.forEach((c, i) => g.addColorStop(plate.text.length === 1 ? 0 : i / (plate.text.length - 1), c));
  ctx.save();
  ctx.shadowColor = plate.glow;
  ctx.shadowBlur = 10;
  ctx.fillStyle = g;
  ctx.fillText(text, x, y);
  ctx.restore();
}
