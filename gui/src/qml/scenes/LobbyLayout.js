.pragma library

// A copy of web/js/lobbylayout.js for QML (SceneLobby.qml): the part between the "shared" lines
// is the same text there and in res/overlay/scene.js, without "export" (test/web/lobbylayout.test.mjs).

// ---- lobby layout (shared) begin
/** Tiles between square-ish and wide: webcams look right in them, pictures sit in the middle. */
const LOBBY_MIN_ASPECT = 0.8;
const LOBBY_MAX_ASPECT = 1.9;
/** Of two grids with tiles of about the same size, the one nearer this shape wins. */
const LOBBY_BEST_ASPECT = 1.6;

/** The best grid for n tiles in width x height: columns, rows and the size of each tile. */
function lobbyGridFit(n, width, height, gap) {
  let best = null;
  for (let c = 1; c <= Math.max(1, n); c++) {
    const r = Math.ceil(n / c);
    const cw = (width - (c - 1) * gap) / c;
    const ch = (height - (r - 1) * gap) / r;
    if (cw <= 0 || ch <= 0) continue;
    let w = cw;
    let h = ch;
    if (w / h > LOBBY_MAX_ASPECT) w = h * LOBBY_MAX_ASPECT;
    else if (w / h < LOBBY_MIN_ASPECT) h = w / LOBBY_MIN_ASPECT;
    // Larger tiles win, a little less the further they are from 16:10; then fewer empty places
    const shape = 1 - 0.25 * Math.abs(Math.log(w / h / LOBBY_BEST_ASPECT));
    const score = w * h * shape - (c * r - n) * 0.001;
    if (!best || score > best.score) best = { columns: c, rows: r, w, h, score };
  }
  return best || { columns: 1, rows: 1, w: Math.max(0, width), h: Math.max(0, height), score: 0 };
}

/**
 * The tiles of `slots` in a grid inside the box, into `out` (slot -> {x, y, w, h}). Rows hold
 * the same number or one more (17: 5, 4, 4, 4), each row in the middle.
 */
function lobbyGrid(slots, x, y, width, height, gap, out) {
  const n = slots.length;
  if (n === 0) return out;
  const fit = lobbyGridFit(n, width, height, gap);
  const rows = fit.rows;
  const base = Math.floor(n / rows);
  const extra = n % rows;
  const top = y + (height - (rows * fit.h + (rows - 1) * gap)) / 2;
  let i = 0;
  for (let row = 0; row < rows; row++) {
    const k = row < extra ? base + 1 : base;
    const left = x + (width - (k * fit.w + (k - 1) * gap)) / 2;
    for (let j = 0; j < k; j++, i++) {
      out[slots[i]] = { x: left + j * (fit.w + gap), y: top + row * (fit.h + gap), w: fit.w, h: fit.h, big: false };
    }
  }
  return out;
}

/**
 * Where everybody goes. mode: "grid", or "talker" / "one" with `big` (a slot) shown big; a big
 * slot that is not among `slots` gives the grid. Returns slot -> {x, y, w, h, big}.
 */
function lobbyPlaces(slots, width, height, mode, big, gap) {
  const out = {};
  const n = slots.length;
  if (n === 0 || width <= 0 || height <= 0) return out;
  if (mode === 'grid' || n === 1 || slots.indexOf(big) < 0) return lobbyGrid(slots, 0, 0, width, height, gap, out);
  const others = slots.filter((s) => s !== big);
  // Beside in a wide window, below in one that stands upright; wider for more people
  const beside = width / height >= 1.15;
  const share = others.length <= 3 ? 0.2 : (others.length <= 8 ? 0.26 : 0.32);
  const stripGap = Math.max(6, Math.round(gap * 0.6));
  let bigBox;
  if (beside) {
    const strip = Math.max(Math.min(width * 0.45, 150), width * share);
    bigBox = { x: 0, y: 0, w: width - strip - gap, h: height };
    lobbyGrid(others, width - strip, 0, strip, height, stripGap, out);
  } else {
    const strip = Math.max(Math.min(height * 0.45, 110), height * share);
    bigBox = { x: 0, y: 0, w: width, h: height - strip - gap };
    lobbyGrid(others, 0, height - strip, width, strip, stripGap, out);
  }
  let w = bigBox.w;
  let h = bigBox.h;
  if (w / h > LOBBY_MAX_ASPECT) w = h * LOBBY_MAX_ASPECT;
  else if (w / h < 1) h = w;
  out[big] = { x: bigBox.x + (bigBox.w - w) / 2, y: bigBox.y + (bigBox.h - h) / 2, w, h, big: true };
  return out;
}

/** The order in which keys and a controller go through the tiles: big first, then as placed. */
function lobbyOrder(places) {
  return Object.keys(places).map(Number).sort((a, b) => {
    const pa = places[a];
    const pb = places[b];
    if (pa.big !== pb.big) return pa.big ? -1 : 1;
    return Math.abs(pa.y - pb.y) > 1 ? pa.y - pb.y : pa.x - pb.x;
  });
}

/**
 * From the tile `from` in a direction ("left", "right", "up", "down"): the nearest tile that
 * way, or -1. Nearness counts the way across twice, so that Down goes to the row below.
 */
function lobbyStep(places, from, direction) {
  const a = places[from];
  if (!a) return -1;
  const ax = a.x + a.w / 2;
  const ay = a.y + a.h / 2;
  let best = -1;
  let bestCost = Infinity;
  for (const key of Object.keys(places)) {
    const slot = Number(key);
    if (slot === from) continue;
    const b = places[key];
    const dx = b.x + b.w / 2 - ax;
    const dy = b.y + b.h / 2 - ay;
    const along = direction === 'left' ? -dx : direction === 'right' ? dx : direction === 'up' ? -dy : dy;
    const across = direction === 'left' || direction === 'right' ? Math.abs(dy) : Math.abs(dx);
    if (along <= 1) continue;
    const cost = along + across * 2;
    if (cost < bestCost) {
      bestCost = cost;
      best = slot;
    }
  }
  return best;
}
// ---- lobby layout (shared) end
