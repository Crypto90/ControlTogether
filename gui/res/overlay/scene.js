// Stream scenes for OBS: /scene/<id> shows that scene, /scene/current the one chosen in
// the app's stream menu (nothing while the game is shown). The data comes from the app
// (LiveScenes) over feed.js. Names and texts come from other players and from
// the streamer: they only ever go in as text, never as HTML.
'use strict';

const stage = document.getElementById('stage');
const wanted = (location.pathname.split('/')[2] || 'current').toLowerCase();
// ?demo=1: made-up players and a public room, to set a scene up in OBS without a session
const demo = new URLSearchParams(location.search).get('demo') === '1';
const demoStart = Date.now();
// ?upright=1: the scenes standing upright, 1080 x 1920, for the upright picture of a live stream on a phone
// (docs/live-streaming.md), as qml/scenes/StreamScene.qml has them
const upright = new URLSearchParams(location.search).get('upright') === '1';
const STAGE_W = upright ? 1080 : 1920;
const STAGE_H = upright ? 1920 : 1080;
document.documentElement.classList.toggle('upright', upright);
let data = null;
let builtKey = '';

// ------------------------------------------------------------------ the stage

function fit() {
  const scale = Math.min(window.innerWidth / STAGE_W, window.innerHeight / STAGE_H);
  stage.style.transform = `scale(${scale})`;
  stage.style.left = `${(window.innerWidth - STAGE_W * scale) / 2}px`;
  stage.style.top = `${(window.innerHeight - STAGE_H * scale) / 2}px`;
}
window.addEventListener('resize', fit);
fit();

function el(tag, cls, text) {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined && text !== null) e.textContent = String(text);
  return e;
}

function svg(markup, size) {
  // Only drawings of this file, never anything that came in
  const ns = 'http://www.w3.org/2000/svg';
  const s = document.createElementNS(ns, 'svg');
  s.setAttribute('width', size);
  s.setAttribute('height', size);
  s.setAttribute('viewBox', '0 0 24 24');
  s.setAttribute('fill', 'none');
  s.setAttribute('stroke-width', '2');
  s.setAttribute('stroke-linecap', 'round');
  s.setAttribute('stroke-linejoin', 'round');
  s.setAttribute('aria-hidden', 'true');
  s.innerHTML = markup;
  return s;
}

const ICON_MIC = '<rect x="9" y="3" width="6" height="11" rx="3"></rect><path d="M5 11a7 7 0 0 0 14 0"></path><path d="M12 18v3"></path>';
const ICON_CLOCK = '<circle cx="12" cy="12" r="9"></circle><path d="M12 7v5l3 2"></path>';
const ICON_WIFI = '<path d="M2 8.5a15 15 0 0 1 20 0"></path><path d="M5 12a10.5 10.5 0 0 1 14 0"></path><path d="M8.5 15.5a5.5 5.5 0 0 1 7 0"></path><circle cx="12" cy="19" r="1"></circle>';
const ICON_CAL = '<rect x="3" y="5" width="18" height="16" rx="3"></rect><path d="M3 10h18"></path><path d="M8 3v4"></path><path d="M16 3v4"></path>';

// Whether the app's name and icon show in the corner: a supporter may hide them (showBrand)
let showBrand = true;

function brand(big) {
  if (!showBrand) return el('div', 'brand-none');
  const b = el('div', big ? 'brand big' : 'brand');
  const img = el('img');
  img.src = '/scene/logo.svg';
  img.alt = 'ControlTogether';
  b.append(img, el('span', '', 'ControlTogether'));
  return b;
}

function avatar(p, extra) {
  if (p.avatarUrl) {
    const img = el('img', 'avatar' + (extra ? ' ' + extra : ''));
    img.src = p.avatarUrl;
    img.alt = '';
    return img;
  }
  return el('div', 'avatar initial' + (extra ? ' ' + extra : ''), p.initial || '?');
}

function stack(players, max) {
  const s = el('div', 'stack');
  for (const p of players.slice(0, max)) s.append(avatar(p));
  return s;
}

/** "A", "A and B", "A, B and C" */
function names(list) {
  if (list.length <= 1) return list.join('');
  return list.slice(0, -1).join(', ') + ' and ' + list[list.length - 1];
}

function textIf(cls, text) {
  return text ? el('div', cls, text) : null;
}

function joinText(d) {
  if (d.joinMode === 'web') return ['Join from your browser, no download: ', d.joinShown];
  if (d.joinMode === 'app') return [d.joinLink ? 'Get the app and join with: ' : 'Get the app and find the room: ', d.joinShown];
  return ['Ask in the chat for an invite.', ''];
}

// ------------------------------------------------------------------ the scenes

function starting(d) {
  const s = el('div', 'scene starting');
  const top = el('div', 'row');
  const pill = el('div', 'pill neutral');
  pill.append(el('span', 'dot wait'), document.createTextNode('Stream starts soon'));
  top.append(brand(true), el('div', 'grow'), pill);

  const main = el('div', 'main');
  const left = el('div', 'left');
  left.append(el('div', 'label', 'Live in'));
  const count = el('div', 'countdown', d.countdown);
  count.dataset.bind = 'countdown';
  left.append(count);
  const h1 = el('h1', 'grad', d.texts.starting_title);
  left.append(h1);
  const line = textIf('line', d.texts.starting_line);
  if (line) left.append(line);

  const right = el('div', 'right');
  const room = el('div', 'card room-card');
  const head = el('div', 'head');
  head.append(el('div', 'small-label', 'In the room'));
  const c = el('div', 'count');
  c.append(el('b', '', d.playerCount));
  c.append(document.createTextNode(d.maxPlayers > 0 ? ` / ${d.maxPlayers} players` : (d.playerCount === 1 ? ' player' : ' players')));
  head.append(c);
  room.append(head);
  for (const p of d.players.slice(0, 6)) {
    const r = el('div', 'player-row');
    r.dataset.slot = p.slot;
    r.append(avatar(p), el('div', 'name', p.name));
    if (p.live) r.append(el('div', 'tag live', 'LIVE'));
    else if (p.host) r.append(el('div', 'tag host', 'HOST'));
    room.append(r);
  }
  right.append(room);
  const along = el('div', 'card brand-card along');
  along.append(el('div', 't', 'Want to play along?'));
  const [what, where] = joinText(d);
  const dd = el('div', 'd', what);
  if (where) dd.append(el('b', '', where));
  along.append(dd);
  right.append(along);
  main.append(left, right);

  const bottom = el('div', 'row');
  const bar = el('div', 'bar');
  const fill = el('div');
  fill.dataset.width = 'progress';
  fill.style.width = `${Math.round((d.progress || 0) * 100)}%`;
  bar.append(fill);
  bottom.append(bar);
  if (d.channelLine) bottom.append(el('div', 'foot', d.channelLine));

  s.append(top, main, bottom);
  return s;
}

// The lobby: everybody as tiles, laid out as the app's own screen has it (Chiaki.scenes'
// lobbyLayout: all alike, who talks big, or one person big). The tiles stay with their people
// and move to new places (updateLobby()), so that webcams keep running; the same layouts as
// the app (qml/scenes/LobbyLayout.js) and the browser page (web/js/lobbylayout.js).
const ICON_MIC_OFF = '<path d="M3 3l18 18"></path><path d="M9 9v2a3 3 0 0 0 5.1 2.1"></path><path d="M15 9.3V6a3 3 0 0 0-5.7-1.3"></path><path d="M5 11a7 7 0 0 0 11.4 5.4"></path><path d="M19 11a7 7 0 0 1-.4 2.3"></path><path d="M12 18v3"></path>';

function lobby(d) {
  const s = el('div', 'scene lobby');
  const top = el('div', 'lobby-head');
  const img = el('img');
  img.src = '/scene/logo.svg';
  img.alt = 'ControlTogether';
  img.style.cssText = 'width:56px;height:56px;border-radius:14px';
  const titles = el('div', 'titles');
  titles.append(el('div', 't', d.texts.lobby_title));
  const sub = [d.roomTitle, d.texts.lobby_line].filter((x) => x).join(' · ');
  if (sub) titles.append(el('div', 's', sub));
  top.append(...(showBrand ? [img] : []), titles, el('div', 'grow'));
  const pill = el('div', 'pill good voice');
  const count = el('span');
  count.dataset.voice = '';
  pill.append(el('span', 'dot good'), count);
  top.append(pill);

  const tiles = el('div', 'tiles');
  tiles.dataset.lobby = '';

  const bar = el('div', 'bottom-bar');
  if (d.gamePicture) {
    const pic = el('img');
    pic.src = d.gamePicture;
    pic.alt = '';
    bar.append(pic);
  }
  if (d.game) {
    const g = el('div', '', 'Next up: ');
    g.append(el('b', '', d.game));
    bar.append(g);
  }
  bar.append(el('div', 'grow'));
  const [what, where] = joinText(d);
  const j = el('div', 'j', what);
  if (where) j.append(el('b', '', where));
  bar.append(j);

  s.append(top, tiles, bar);
  return s;
}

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

/** A tile's inside: the webcam or the picture (the initial in the look's colours), and the name plate. */
function lobbyTileInside(t, p) {
  t.replaceChildren();
  if (p.camUrl) {
    const cam = el('img', 'cam');
    if (events.cam) events.cam(cam, p.slot);
    else cam.src = p.camUrl; // the apps for phones put the pictures in
    cam.alt = `Webcam of ${p.name}`;
    t.append(cam);
  } else {
    t.append(avatar(p));
  }
  const plate = el('div', 'nameplate');
  const mic = svg(ICON_MIC, 22);
  mic.setAttribute('class', 'mic on');
  const off = svg(ICON_MIC_OFF, 22);
  off.setAttribute('class', 'mic off');
  plate.append(mic, off, el('div', 'n', p.name));
  if (p.live) plate.append(el('div', 'r live', 'LIVE'));
  else if (p.host) plate.append(el('div', 'r', 'HOST'));
  t.append(plate);
}

/** The lobby's tiles to everybody here, in their places; called with every piece of data. */
function updateLobby(d) {
  const box = stage.querySelector('[data-lobby]');
  if (!box) return;
  const voice = stage.querySelector('[data-voice]');
  if (voice) {
    voice.textContent = `${d.inVoice || 0} in voice chat`;
    voice.parentElement.hidden = !(d.inVoice > 0);
  }
  const players = (d.players || []).slice(0, 17);
  const have = new Map([...box.children].map((t) => [t.dataset.slot, t]));
  const mode = d.lobbyLayout || 'grid';
  const big = mode === 'one' ? d.lobbyFocus : (mode === 'talker' ? d.speaker : -1);
  const gap = players.length > 9 ? 18 : upright ? 20 : 28;
  const places = lobbyPlaces(players.map((p) => p.slot), box.clientWidth, box.clientHeight, mode, big, gap);
  for (const p of players) {
    let t = have.get(String(p.slot));
    have.delete(String(p.slot));
    const key = JSON.stringify([p.name, p.avatarUrl, p.camUrl, p.host, p.live, p.initial]);
    if (!t) {
      t = el('div', 'tile new');
      t.dataset.slot = p.slot;
      box.append(t);
      // In place first, then in sight: it fades in where it belongs
      requestAnimationFrame(() => requestAnimationFrame(() => t.classList.remove('new')));
    }
    t.classList.remove('gone');
    if (t.dataset.key !== key) {
      t.dataset.key = key;
      lobbyTileInside(t, p);
    }
    const r = places[p.slot];
    if (r) {
      const plate = Math.max(26, Math.min(r.big ? 64 : 54, r.h * 0.16));
      t.style.left = `${r.x}px`;
      t.style.top = `${r.y}px`;
      t.style.width = `${r.w}px`;
      t.style.height = `${r.h}px`;
      t.style.setProperty('--plate', `${plate}px`);
      t.style.setProperty('--r', `${Math.max(10, Math.min(28, Math.min(r.w, r.h) * 0.09))}px`);
      t.style.setProperty('--av', `${Math.max(28, Math.min(r.big ? 280 : 200, r.h * (r.big ? 0.46 : 0.5), r.w * 0.6))}px`);
      t.classList.toggle('big', !!r.big);
      t.classList.toggle('small', r.w <= 150);
    }
  }
  // Who left fades where they were
  for (const t of have.values()) {
    if (t.classList.contains('gone')) continue;
    t.classList.add('gone');
    setTimeout(() => { if (t.classList.contains('gone')) t.remove(); }, 320);
  }
}

function brb(d) {
  const s = el('div', 'scene brb');
  if (d.gamePicture) {
    const back = el('img', 'backdrop');
    back.src = d.gamePicture;
    back.alt = '';
    s.append(back);
  }
  s.append(el('div', 'vignette'));
  const layer = el('div', 'layer');
  layer.append(brand(false));
  const center = el('div', 'center');
  const pill = el('div', 'pill wait');
  const clock = svg(ICON_CLOCK, 24);
  clock.setAttribute('stroke', '#f5b942');
  pill.append(clock, document.createTextNode(`Back in about ${d.breakMinutes} min`));
  center.append(pill, el('h1', 'grad', d.texts.brb_title));
  const line = textIf('big-line', d.texts.brb_line);
  if (line) center.append(line);
  layer.append(center);
  const bottom = el('div', 'row');
  bottom.style.justifyContent = 'center';
  if (d.players.length) {
    const who = el('div', 'who');
    who.append(stack(d.players, 5), el('div', 'n', names(d.players.map((p) => p.name))));
    if (d.game) who.append(el('div', 'sep'), el('div', 'g', d.game));
    bottom.append(who);
  }
  layer.append(bottom);
  s.append(layer);
  return s;
}

function play(d) {
  const s = el('div', 'scene play');
  const left = el('div', 'left');
  left.append(brand(false), el('h1', 'grad', d.texts.play_title));
  const line = textIf('line', d.texts.play_line);
  if (line) left.append(line);
  const steps = el('div', 'steps');
  (d.steps || []).forEach((text, i) => {
    const st = el('div', 'step');
    st.append(el('div', 'n', i + 1), el('div', 't', text));
    steps.append(st);
  });
  left.append(steps);

  const right = el('div', 'right');
  const card = el('div', 'game-card');
  const pic = el('div', 'pic');
  if (d.gamePicture) {
    const img = el('img');
    img.src = d.gamePicture;
    img.alt = 'Live picture of the game';
    pic.append(img);
  }
  const chip = el('div', 'live-chip');
  chip.append(el('span'), document.createTextNode('Live'));
  pic.append(chip);
  card.append(pic);
  const body = el('div', 'body');
  body.append(el('div', 't', d.roomTitle || (d.hostName ? `${d.hostName}'s session` : 'Our session')));
  if (d.game) body.append(el('div', 's', d.hostName ? `${d.hostName} plays ${d.game}` : d.game));
  const chips = el('div', 'chips');
  chips.append(el('div', 'chip tone-play', d.mixText));
  if (d.public) chips.append(el('div', 'chip tone-door', d.policyText));
  if (d.browsers) chips.append(el('div', 'chip tone-web', 'Browsers welcome'));
  body.append(chips);
  const places = el('div', 'places');
  places.append(stack(d.players, 5));
  const p = el('div', 'p');
  if (d.freePlaces >= 0) {
    p.append(el('b', '', d.freePlaces === 1 ? '1 place free' : `${d.freePlaces} places free`));
    p.append(document.createTextNode(` · ${d.playerCount} / ${d.maxPlayers} players`));
  } else {
    p.append(document.createTextNode(`${d.playerCount} playing`));
  }
  places.append(p);
  body.append(places);
  card.append(body);
  right.append(card);

  const box = el('div', 'card brand-card qr-box');
  if (d.qr) {
    const qr = el('img');
    qr.src = d.qr;
    qr.alt = 'QR code to the room';
    const t = el('div');
    t.style.cssText = 'display:flex;flex-direction:column;gap:6px';
    // An address breaks after a slash, not in the middle of a word
    const u = el('div', 'u');
    (d.joinShown || '').split('/').forEach((part, i, all) => {
      u.append(document.createTextNode(part + (i < all.length - 1 ? '/' : '')));
      if (i < all.length - 1) u.append(document.createElement('wbr'));
    });
    t.append(el('div', 'k', d.queue && d.queue.title ? d.queue.title : 'Scan, or open'), u);
    // The viewer queue: how to get in line, who plays and who is next
    if (d.queue && d.queue.title) {
      t.append(el('div', 'q-then', d.queue.then));
      if ((d.queue.playing || []).length) t.append(el('div', 'q-line', 'Playing: ' + d.queue.playing.join(', ')));
      if ((d.queue.next || []).length) t.append(el('div', 'q-line', 'Next: ' + d.queue.next.join(', ') + (d.queue.more ? ` +${d.queue.more}` : '')));
    }
    box.append(qr, t);
  } else {
    const t = el('div');
    t.append(el('div', 'k', 'Want in?'), el('div', 'u', 'Ask in the chat for an invite'));
    box.append(t);
  }
  right.append(box);

  s.append(left, right);
  return s;
}

function difficulties(d) {
  const s = el('div', 'scene difficulties');
  s.append(brand(false));
  const center = el('div', 'center');
  center.style.gap = '24px';
  const wifi = svg(ICON_WIFI, 96);
  wifi.setAttribute('stroke', '#f5b942');
  wifi.setAttribute('stroke-width', '1.6');
  center.append(wifi, el('h1', '', d.texts.difficulties_title));
  const line = textIf('big-line', d.texts.difficulties_line);
  if (line) center.append(line);
  const rows = el('div', 'card rows');
  for (const r of d.connection || []) {
    const row = el('div', 'state-row');
    row.append(el('span', `dot ${r.tone}`), el('div', 'w', r.what), el('div', `s ${r.tone}`, r.state));
    rows.append(row);
  }
  s.append(center, rows);
  const foot = textIf('footer-line', d.texts.difficulties_footer);
  if (foot) s.append(foot);
  return s;
}

function ending(d) {
  const s = el('div', 'scene ending');
  s.append(brand(false));
  const center = el('div', 'center');
  center.append(el('h1', 'grad', d.texts.ending_title));
  const stats = [];
  if (d.game) stats.push(['Played', d.game]);
  stats.push(['Together for', d.togetherText]);
  stats.push(['Players', d.seenCount === 1 ? '1 player' : `${d.seenCount} players`]);
  const grid = el('div', 'stats');
  grid.style.gridTemplateColumns = `repeat(${stats.length}, minmax(0, 1fr))`;
  for (const [l, v] of stats) {
    const c = el('div', 'card stat');
    c.append(el('div', 'l', l), el('div', 'v', v));
    grid.append(c);
  }
  center.append(grid);
  if (d.seenNames && d.seenNames.length) {
    const played = el('div', 'played');
    played.append(stack(d.players, 6), el('div', 't', `Played by ${names(d.seenNames)}`));
    center.append(played);
  }
  const bottom = el('div', 'row');
  bottom.style.gap = '24px';
  if (d.nextLine) {
    const c = el('div', 'end-chip brand-chip');
    const cal = svg(ICON_CAL, 26);
    cal.style.stroke = 'var(--brand-text)';
    c.append(cal, document.createTextNode(d.nextLine));
    bottom.append(c);
  }
  if (d.channelLine) bottom.append(el('div', 'end-chip plain', `Follow ${d.channelLine}`));
  bottom.append(el('div', 'grow'));
  if (d.joinMode === 'web') bottom.append(el('div', 'foot', `Play together: ${d.joinShown}`));
  s.append(center, bottom);
  return s;
}

// ------------------------------------------------------------------ the scenes standing upright

// Where the words and the look's picture go: uprightScene() of qml/scenes/UprightLayout.js (and the phones'
// web/js/live/uprightlayout.js), the same text (test/web/uprightlayout.test.mjs)
const UPRIGHT_W = 1080;
const UPRIGHT_H = 1920;
const UPRIGHT_TOP = 150;
const UPRIGHT_CHAT = 1180;

// ---- upright scene (shared) begin
/**
 * A scene (Starting soon, Just talk, ...) standing upright: `box`, where its words and people go, in the part the apps
 * leave free; and where the look's wide picture goes, `picture`, cut at the picture's sides. `spot` is the look's own
 * say, {x, top}: x, which part of the picture's width stands in the middle (0 to 1); top, whether its art hangs from
 * the upper edge, with the words below it, instead of standing on the right with the words above it.
 */
function uprightScene(spot) {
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
// ---- upright scene (shared) end

/** The look's own picture of the data, or '' (only what the app serves as one). */
function lookPicture(d) {
  const background = (d.theme && d.theme.background) || '';
  return background.startsWith('/scene/look/background') ? background : '';
}

/** A scene standing upright: its ground, the look's picture where its spot says, and a body for the words. */
function standing(d, id) {
  const at = uprightScene((d.theme && d.theme.upright) || {});
  const s = el('div', `scene up up-${id}`);
  const picture = lookPicture(d);
  if (picture) {
    const pic = el('div', 'up-pic');
    pic.style.cssText = `left:${at.picture.x}px;top:${at.picture.y}px;width:${at.picture.w}px;height:${at.picture.h}px`;
    pic.style.backgroundImage = `url("${picture}")`;
    // It comes out of the ground where it begins, and goes into it where it ends before the frame does
    const fade = el('div', at.top ? 'up-fade out' : 'up-fade in');
    if (at.top) fade.style.top = `${at.picture.h - 520}px`;
    else fade.style.top = `${at.picture.y}px`;
    s.append(pic, fade);
  } else {
    s.classList.add('glows');
  }
  const box = el('div', 'up-box');
  // A little above the middle: the picture has its own room below
  const h = at.box.h - (at.top || id === 'lobby' ? 0 : 90);
  box.style.cssText = `left:${at.box.x}px;top:${at.box.y}px;width:${at.box.w}px;height:${h}px`;
  const body = el('div', 'up-body');
  box.append(body);
  s.append(box);
  return [s, body];
}

/** The scene's heading: smaller for a long one of the streamer's own, two lines of about the same length for a middling one. */
function upTitle(text, cls) {
  const t = String(text || '');
  const h = el('h1', cls === undefined ? 'grad' : cls, t);
  h.style.setProperty('--size', `${t.length > 30 ? 84 : t.length > 18 ? 108 : 128}px`);
  if (t.length > 16 && t.length <= 30) h.classList.add('narrow');
  return h;
}

function upFaces(d, size) {
  const s = stack(d.players || [], 6);
  s.classList.add('up-faces');
  s.style.setProperty('--face', `${size}px`);
  return s;
}

function startingUpright(d) {
  const [s, b] = standing(d, 'starting');
  b.append(el('div', 'up-label', 'Live in'));
  const count = el('div', 'up-count', d.countdown);
  count.dataset.bind = 'countdown';
  b.append(count, upTitle(d.texts.starting_title));
  const line = textIf('up-line', d.texts.starting_line);
  if (line) b.append(line);
  if (d.players.length) b.append(upFaces(d, 124), el('div', 'up-soft', `${d.players.length} in the room`));
  return s;
}

/** The lobby as everywhere, in the free part: its head in large words, its people placed by updateLobby(). */
function lobbyUpright(d) {
  const [s, b] = standing(d, 'lobby');
  const head = el('div', 'up-head');
  head.append(el('div', 't', d.texts.lobby_title));
  if (d.texts.lobby_line) head.append(el('div', 's', d.texts.lobby_line));
  const tiles = el('div', 'tiles');
  tiles.dataset.lobby = '';
  b.append(head, tiles);
  return s;
}

function brbUpright(d) {
  const [s, b] = standing(d, 'brb');
  const pill = el('div', 'pill wait up-pill');
  const clock = svg(ICON_CLOCK, 35);
  clock.setAttribute('stroke', '#f5b942');
  pill.append(clock, document.createTextNode(`Back in about ${d.breakMinutes} min`));
  b.append(pill, upTitle(d.texts.brb_title));
  const line = textIf('up-line', d.texts.brb_line);
  if (line) b.append(line);
  if (d.players.length) b.append(upFaces(d, 132), el('div', 'up-soft', names(d.players.map((p) => p.name))));
  return s;
}

function playUpright(d) {
  const [s, b] = standing(d, 'play');
  const queue = d.queue && d.queue.title ? d.queue : null;
  const address = !!d.joinShown && d.joinMode !== 'invite';
  b.append(upTitle(queue ? queue.title : d.texts.play_title));
  // Who watches on a phone cannot scan what the phone shows: the address comes first
  const card = el('div', 'card brand-card up-address');
  card.append(el('div', 'k', !address ? 'Want in?' : d.joinMode === 'app' ? 'Get the app' : 'Open in your browser'));
  const shown = address ? d.joinShown : 'Ask in the chat for an invite';
  const u = el('div', 'u', shown);
  // On one line, at most 60 px, however long it is (0.56 em a letter is about the font's width)
  u.style.fontSize = `${Math.max(30, Math.min(60, Math.floor(912 / (Math.max(1, shown.length) * 0.56))))}px`;
  card.append(u);
  const how = queue ? 'Get in line with your name' : address && d.roomTitle ? `Public rooms → “${d.roomTitle}”` : '';
  if (how) card.append(el('div', 'h', how));
  b.append(card);
  if (d.qr) {
    const row = el('div', 'up-qr');
    const qr = el('img');
    qr.src = d.qr;
    qr.alt = 'QR code to the room';
    const t = el('div');
    t.append(el('div', 'a', 'Or scan it'), el('div', 'b', 'from another screen'));
    row.append(qr, t);
    b.append(row);
  }
  const playing = queue ? queue.playing || [] : [];
  const next = queue ? queue.next || [] : [];
  if (playing.length) b.append(el('div', 'up-line small one', `Playing: ${playing.join(', ')}`));
  else if (d.texts.play_line) b.append(el('div', 'up-line small soft two', d.texts.play_line));
  if (next.length) b.append(el('div', 'up-line small soft one', `Next: ${next.join(', ')}${queue.more ? ` +${queue.more}` : ''}`));
  return s;
}

function difficultiesUpright(d) {
  const [s, b] = standing(d, 'difficulties');
  const wifi = svg(ICON_WIFI, 132);
  wifi.setAttribute('stroke', '#f5b942');
  b.append(wifi, upTitle(d.texts.difficulties_title));
  const line = textIf('up-line', d.texts.difficulties_line);
  if (line) b.append(line);
  const rows = el('div', 'card up-rows');
  for (const r of d.connection || []) {
    const row = el('div', 'state-row');
    row.append(el('span', `dot ${r.tone}`), el('div', 'w', r.what), el('div', `s ${r.tone}`, r.state));
    rows.append(row);
  }
  b.append(rows);
  const foot = textIf('up-line small soft', d.texts.difficulties_footer);
  if (foot) b.append(foot);
  return s;
}

function endingUpright(d) {
  const [s, b] = standing(d, 'ending');
  b.append(upTitle(d.texts.ending_title));
  if (d.game) b.append(el('div', 'up-line', `We played ${d.game}`));
  const stats = el('div', 'up-stats');
  for (const [l, v] of [['Together for', d.togetherText], ['Players', d.seenCount]]) {
    const c = el('div', 'card');
    c.append(el('div', 'l', l), el('div', 'v', v));
    stats.append(c);
  }
  b.append(stats);
  if (d.players.length) b.append(upFaces(d, 132));
  if (d.seenNames && d.seenNames.length) b.append(el('div', 'up-line small two', `Played by ${names(d.seenNames)}`));
  if (d.nextLine) b.append(el('div', 'up-line next', d.nextLine));
  return s;
}

const SCENES = upright
  ? { starting: startingUpright, lobby: lobbyUpright, brb: brbUpright, play: playUpright, difficulties: difficultiesUpright, ending: endingUpright }
  : { starting, lobby, brb, play, difficulties, ending };

// ------------------------------------------------------------------ keeping it up to date

/**
 * What decides the layout; the countdown and who talks change in place, and the lobby's people
 * too (updateLobby()), so that its webcams keep running while people come, go and move.
 */
function layoutKey(d, id) {
  if (id === 'lobby') {
    return JSON.stringify([id, d.texts, d.game, d.roomTitle, d.joinMode, d.joinShown, d.gamePicture, d.joinLink, d.showBrand]);
  }
  const players = (d.players || []).map((p) => [p.slot, p.name, p.avatarUrl, p.camUrl, p.host, p.live]);
  return JSON.stringify([id, players, d.texts, d.game, d.roomTitle, d.steps, d.joinMode, d.joinShown, d.qr,
    d.gamePicture, d.mixText, d.policyText, d.browsers, d.public, d.playerCount, d.maxPlayers, d.freePlaces,
    d.inVoice, d.breakMinutes, d.togetherText, d.seenNames, d.connection, d.nextLine, d.channelLine, d.hostName,
    d.joinLink, d.showBrand, d.queue]);
}

function render() {
  if (!data) return;
  if (!demo) music.update(wanted === 'current' ? data.scene : wanted, data.music);
  const id = wanted === 'current' ? data.scene : wanted;
  const make = SCENES[id];
  if (!make) {
    // The game: nothing on top of it
    stage.replaceChildren();
    builtKey = '';
    return;
  }
  const background = (data.theme && data.theme.background) || '';
  const key = layoutKey(data, id) + background + (upright ? JSON.stringify((data.theme && data.theme.upright) || {}) : '');
  if (key !== builtKey) {
    showBrand = data.showBrand !== false;
    const scene = make(data);
    // A look's own picture, under everything the scene draws
    if (!upright && lookPicture(data)) {
      const bg = el('div', 'look-bg');
      bg.style.backgroundImage = `url("${background}")`;
      scene.prepend(bg);
    }
    stage.replaceChildren(scene);
    builtKey = key;
  }
  if (id === 'lobby') updateLobby(data);
  for (const e of stage.querySelectorAll('[data-bind]')) e.textContent = data[e.dataset.bind];
  for (const e of stage.querySelectorAll('[data-width]')) e.style.width = `${Math.round((data[e.dataset.width] || 0) * 100)}%`;
  const bySlot = new Map((data.players || []).map((p) => [String(p.slot), p]));
  for (const e of stage.querySelectorAll('[data-slot]')) {
    const p = bySlot.get(e.dataset.slot);
    e.classList.toggle('talking', !!(p && p.talking));
    e.classList.toggle('muted', !!(p && p.muted));
    const a = e.querySelector('.avatar');
    if (a) a.classList.toggle('talking', !!(p && p.talking));
  }
}

function demoData(real) {
  const p = (slot, name, extra) => Object.assign({ slot, name, initial: name[0], voice: true, avatarUrl: '', camUrl: '' }, extra);
  const left = Math.max(0, 300 - Math.floor((Date.now() - demoStart) / 1000));
  const pad = (n) => (n < 10 ? '0' + n : '' + n);
  return Object.assign({}, real, {
    scene: wanted === 'current' ? 'starting' : wanted,
    players: [p(0, 'Nova', { host: true, talking: true }), p(1, 'Leo'), p(2, 'Mia'), p(3, 'Alex', { muted: true })],
    playerCount: 4, maxPlayers: 5, freePlaces: 1, inVoice: 4, hostName: 'Nova', ownName: 'Nova',
    game: 'Your game', roomTitle: 'Late night boss practice', public: true, browsers: true,
    mixText: 'Everybody plays together', policyText: 'Ask to join',
    joinMode: 'web', joinShown: 'play.controltogether.com', qr: '/scene/qr.svg?demo=1',
    steps: ['Open the link below in Chrome, Edge, Firefox or Safari.',
      'Pick “Late night boss practice” under Public rooms.',
      'Connect a controller and knock – Nova lets you in.'],
    countdown: `${pad(Math.floor(left / 60))}:${pad(left % 60)}`, progress: 1 - left / 300,
    breakMinutes: 5, togetherText: '2 h 14 min', seenNames: ['Nova', 'Leo', 'Mia', 'Alex'], seenCount: 4,
    connection: [{ what: 'Console', state: 'Reconnecting…', tone: 'wait' }, { what: 'Voice chat', state: 'Connected', tone: 'good' },
      { what: 'Players', state: '4 in the room', tone: 'good' }],
    channelLine: real.channelLine || 'twitch.tv/yourchannel', nextLine: real.nextLine || 'Next stream: Friday, 8 pm',
    gamePicture: '',
  });
}

let real = null;
/** The roles of a look (scenepacks.h): CSS variable names, and those that also come as r,g,b. */
const LOOK_ROLES = {
  ground: 'ground', groundDeep: 'ground-deep', groundRaised: 'ground-raised', panel: 'panel', shade: 'shade', ink: 'ink',
  inkSoft: 'ink-soft', body: 'body', lilac: 'lilac', soft: 'soft', dim: 'dim', label: 'label', brandText: 'brand-text',
  accent: 'accent', accentDeep: 'accent-deep', accent2: 'accent2', gradA: 'grad-a', gradB: 'grad-b', highlight: 'highlight',
  highlightText: 'highlight-text',
};
let lookKey = '';

/**
 * The look's face on the big headings (theme.typeface, docs/stream-scenes.md "Looks"): its font from
 * the overlay server, the app's own font for the glyphs it lacks.
 */
let faceKey = '';
function applyFace(face) {
  const f = face && face.on && face.url ? face : null;
  const key = f ? JSON.stringify(f) : '';
  if (key === faceKey) return;
  faceKey = key;
  const root = document.documentElement;
  let rule = document.getElementById('look-face');
  if (!f) {
    root.classList.remove('face');
    if (rule) rule.remove();
    return;
  }
  if (!rule) {
    rule = document.createElement('style');
    rule.id = 'look-face';
    document.head.append(rule);
  }
  rule.textContent = `@font-face { font-family: "PSRPT Face"; src: url("${f.url}"); }`;
  root.style.setProperty('--face-size', String(Math.min(1.25, Math.max(0.8, Number(f.size) || 1))));
  root.style.setProperty('--face-tracking', `${Math.min(12, Math.max(-2, Number(f.tracking) || 0))}px`);
  root.style.setProperty('--face-weight', String(Math.min(900, Math.max(100, Number(f.weight) || 700))));
  root.style.setProperty('--face-case', f.case === 'upper' ? 'uppercase' : f.case === 'lower' ? 'lowercase' : 'none');
  root.classList.add('face');
}

/** The look's colours into the page's variables (only what changed, and only #rrggbb). */
function applyLook(theme) {
  applyFace(theme && theme.typeface);
  const colors = (theme && theme.colors) || {};
  const key = JSON.stringify(colors);
  if (key === lookKey) return;
  lookKey = key;
  const root = document.documentElement.style;
  for (const [role, name] of Object.entries(LOOK_ROLES)) {
    const c = colors[role];
    if (typeof c !== 'string' || !/^#[0-9a-fA-F]{6}$/.test(c)) {
      root.removeProperty(`--${name}`);
      root.removeProperty(`--${name}-rgb`);
      continue;
    }
    root.setProperty(`--${name}`, c);
    root.setProperty(`--${name}-rgb`, [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)).join(','));
  }
}

function receive(json) {
  try {
    real = JSON.parse(json);
  } catch (e) {
    return;
  }
  data = demo ? demoData(real) : real;
  applyLook(data.theme);
  render();
}
if (demo) {
  setInterval(() => {
    if (real) {
      data = demoData(real);
      render();
    }
  }, 1000);
}

// ------------------------------------------------------------------ music

// Starting soon, Be right back and Thanks for watching have music: the app's own loop or the
// player's own files, at the level set in the app. A single track loops sample-exact (Web
// Audio, not <audio loop>); several play in order and start over. A scene change fades out
// and in over 1.5 s. The files come from the app by scene and number only.
const music = (() => {
  const FADE = 1.5;
  let ctx = null;
  let playing = null; // { key, scene, gain, source, list, at, stopped }

  const level = (v) => { const x = Math.max(0, Math.min(1, (v || 0) / 100)); return x * x; };

  async function load(scene, which) {
    const r = await fetch(`/music/${scene}/${which}`, { cache: 'no-store' });
    if (!r.ok) throw new Error('missing');
    return ctx.decodeAudioData(await r.arrayBuffer());
  }

  function fadeOut(p) {
    if (!p || p.stopped) return;
    p.stopped = true;
    const now = ctx.currentTime;
    p.gain.gain.cancelScheduledValues(now);
    p.gain.gain.setValueAtTime(p.gain.gain.value, now);
    p.gain.gain.linearRampToValueAtTime(0, now + FADE);
    setTimeout(() => { try { if (p.source) p.source.stop(); } catch (e) { /* already */ } p.gain.disconnect(); }, FADE * 1000 + 100);
  }

  async function playNext(p, volume) {
    // The player's files in order (one that cannot be played is skipped); the app's own if none can
    for (let tries = 0; tries < p.list.length && !p.stopped; tries++) {
      p.at = (p.at + 1) % p.list.length;
      if (p.at === 0 && p.shuffle) p.list.sort(() => Math.random() - 0.5);
      try {
        const buffer = await load(p.scene, p.list[p.at]);
        if (p.stopped) return;
        const source = ctx.createBufferSource();
        source.buffer = buffer;
        source.loop = p.list.length === 1;
        source.connect(p.gain);
        source.onended = () => { if (!p.stopped && p.source === source) playNext(p, volume); };
        p.source = source;
        source.start();
        return;
      } catch (e) {
        // the next one
      }
    }
    if (!p.stopped && p.list[0] !== 'builtin') {
      p.list = ['builtin'];
      p.at = -1;
      playNext(p, volume);
    }
  }

  function update(scene, all) {
    const m = scene && all && all[scene];
    const want = m && m.on ? m : null;
    const key = want ? `${scene}/${want.own}/${want.serial}` : '';
    if (!want) {
      fadeOut(playing);
      playing = null;
      return;
    }
    if (!ctx) {
      const Ctx = window.AudioContext || window.webkitAudioContext;
      if (!Ctx) return;
      ctx = new Ctx({ sampleRate: 48000 });
    }
    if (ctx.state === 'suspended') ctx.resume().catch(() => {});
    if (playing && playing.key === key) {
      // Only the level changed
      const now = ctx.currentTime;
      playing.gain.gain.cancelScheduledValues(now);
      playing.gain.gain.setValueAtTime(playing.gain.gain.value, now);
      playing.gain.gain.linearRampToValueAtTime(level(want.volume), now + 0.3);
      return;
    }
    fadeOut(playing);
    const gain = ctx.createGain();
    gain.gain.setValueAtTime(0, ctx.currentTime);
    gain.gain.linearRampToValueAtTime(level(want.volume), ctx.currentTime + FADE);
    gain.connect(ctx.destination);
    const list = want.own > 0 ? Array.from({ length: want.own }, (_, i) => String(i)) : ['builtin'];
    if (want.shuffle) list.sort(() => Math.random() - 0.5);
    playing = { key, scene, gain, source: null, list, at: -1, shuffle: !!want.shuffle, stopped: false };
    playNext(playing, want.volume);
  }

  return { update };
})();

fetch('/scene/data').then((r) => r.text()).then(receive).catch(() => {});
const events = window.psrptFeed('scene=1');
events.addEventListener('scene', (e) => receive(e.data));
