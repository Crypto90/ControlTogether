// Where everything goes in the upright picture of a live stream (docs/live-streaming.md): the same in the desktop
// app (gui/src/qml/scenes/UprightLayout.js) and on the phones (this file). The part between the two "shared" lines
// is the same text in both, but for "export"; test/web/uprightlayout.test.mjs checks it.

// ---- upright layout (shared) begin
/** The picture, and what TikTok and YouTube lay over a live stream on a phone: about, neither says it. */
export const UPRIGHT_W = 1080;
export const UPRIGHT_H = 1920;
/** Above: the streamer's name, how many watch, the way out. */
export const UPRIGHT_TOP = 150;
/** From here down on the left: the chat. Below UPRIGHT_FOOT: where one writes, and the buttons. */
export const UPRIGHT_CHAT = 1180;
export const UPRIGHT_FOOT = 1740;
export const UPRIGHT_CHAT_RIGHT = 860;

/** How n people share a box w x h without a gap at its edges: how many are in each row. */
export function uprightRows(n, w, h) {
  let best = [Math.max(0, n)];
  let bestScore = Infinity;
  for (let rows = 1; rows <= n; rows++) {
    const base = Math.floor(n / rows);
    const extra = n % rows;
    const off = (columns) => Math.abs(Math.log((w / columns) / (h / rows) / 1.4));
    // The row with the fewest has the widest tiles, the one with the most the narrowest
    const score = Math.max(off(base), off(extra > 0 ? base + 1 : base));
    if (score < bestScore) {
      bestScore = score;
      best = [];
      for (let r = 0; r < rows; r++) best.push(r < extra ? base + 1 : base);
    }
  }
  return best;
}

/** The tiles of n people in a box, filled from edge to edge, `gap` between them. */
export function uprightTiles(n, x, y, w, h, gap) {
  const out = [];
  if (n <= 0) return out;
  const rows = uprightRows(n, w, h);
  const th = (h - (rows.length - 1) * gap) / rows.length;
  rows.forEach((columns, r) => {
    const tw = (w - (columns - 1) * gap) / columns;
    for (let c = 0; c < columns; c++) out.push({ x: x + c * (tw + gap), y: y + r * (th + gap), w: tw, h: th });
  });
  return out;
}

/**
 * Where everything goes in the upright picture (1080 x 1920) while the game shows.
 *
 * o: layout "friends" (the people above, the game below), "whole" (all of the game, the people above) or "game"
 * (nothing else); people (how many), cameras (one of them has a webcam on), webcams and controllers (wanted),
 * clear (keep faces, alerts and the queue's card out of what the apps lay over it).
 *
 * Gives: game {x, y, w, h}, whole and blurred (how it is drawn there), tiles (one for each of the people, in
 * order), radius (theirs), camera (the tiles show webcams and pictures; else controllers alone), alert {x, y, w}
 * (its middle at the top), card {x, y} (the queue's: its left and bottom edge), chat {x, y, w, h} (the viewers' chat:
 * its left and bottom edge, how wide it may be and how high; above the queue's card while that shows, o.card).
 */
export function uprightLayout(o) {
  const top = o.clear ? UPRIGHT_TOP : 0;
  const low = o.clear ? UPRIGHT_CHAT : 1640;
  const whole = o.layout === "whole";
  const people = o.layout === "game" || (!o.webcams && !o.controllers) ? 0 : Math.min(16, o.people || 0);
  // Webcams are worth the room; pictures of the people or controllers alone need less
  let high = 0;
  if (people > 0) high = o.webcams && o.cameras ? (whole ? 470 : 590) : people > 4 ? 380 : 250;
  // The queue's card is 178 high; the chat stands on it, or where it would
  const chat = (foot, from) => {
    const y = foot - (o.card ? 194 : 0);
    return { x: 40, y: y, w: 780, h: y - Math.max(from, UPRIGHT_TOP) - 24 };
  };
  if (whole) {
    const inset = 40;
    const gameH = UPRIGHT_W * 9 / 16;
    // With nobody above, the game is in the middle of what is free
    const gameY = high > 0 ? top + 20 + high + 24 : top + Math.max(0, (low - top - gameH) / 2);
    return {
      game: { x: 0, y: gameY, w: UPRIGHT_W, h: gameH },
      whole: true,
      blurred: true,
      tiles: uprightTiles(people, inset, top + 20, UPRIGHT_W - 2 * inset, high, 16),
      radius: 28,
      camera: !!o.webcams,
      alert: { x: UPRIGHT_W / 2, y: gameY + 24, w: 860 },
      card: { x: 40, y: Math.max(low, gameY + gameH) - 20 },
      chat: chat(Math.max(low, gameY + gameH) - 20, gameY)
    };
  }
  const gameY = high > 0 ? top + high + 8 : 0;
  return {
    game: { x: 0, y: gameY, w: UPRIGHT_W, h: UPRIGHT_H - gameY },
    whole: false,
    // Above the people: a blurred strip of the game, under what the app writes there
    blurred: true,
    tiles: uprightTiles(people, 0, top, UPRIGHT_W, high, 8),
    radius: 0,
    camera: !!o.webcams,
    alert: { x: UPRIGHT_W / 2, y: Math.max(gameY, UPRIGHT_TOP) + 28, w: 860 },
    card: { x: 40, y: low - 20 },
    chat: chat(low - 20, gameY)
  };
}

/**
 * A scene (Starting soon, Just talk, ...) standing upright: `box`, where its words and people go, in the part the apps
 * leave free; and where the look's wide picture goes, `picture`, cut at the picture's sides. `spot` is the look's own
 * say, {x, top}: x, which part of the picture's width stands in the middle (0 to 1); top, whether its art hangs from
 * the upper edge, with the words below it, instead of standing on the right with the words above it.
 */
export function uprightScene(spot) {
  const s = spot || {};
  const at = typeof s.x === 'number' ? Math.min(1, Math.max(0, s.x)) : 0.73;
  const y = s.top ? 0 : 780;
  const h = s.top ? 1500 : UPRIGHT_H - y;
  const w = Math.round(h * 16 / 9);
  const from = s.top ? 400 : UPRIGHT_TOP + 20;
  return {
    top: !!s.top,
    box: { x: 48, y: from, w: UPRIGHT_W - 96, h: UPRIGHT_CHAT - 40 - from },
    picture: { x: Math.round(Math.max(UPRIGHT_W - w, Math.min(0, UPRIGHT_W / 2 - at * w))), y: y, w: w, h: h }
  };
}
// ---- upright layout (shared) end
