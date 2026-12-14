// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your game night (docs/supporters.md "Your game night"): while a session runs, the page notes its
// best moments (highlights.js) and keeps a picture of the game for each, and one of the game as it
// was; when it ends after a good while with somebody, it offers four pictures to keep or to share
// (recap.js): the evening, and its three best moments. Everything stays in this browser: the
// pictures are made here, kept in memory until the page closes or the next session starts, and go
// nowhere unless the player saves or shares one.

import { button, el } from './dom.js';
import { Highlights, KEPT, STEP_MS, leadMs } from './highlights.js';
import { HIGHLIGHT_WORDS, atText, drawHighlight, drawNumbers, drawRecap, lengthText } from './recap.js';

/** How often a picture of the game is taken while it runs (the last few are kept, for a moment's lead). */
const FRAME_EVERY_MS = 1000;
/** How often the game card's picture is taken anew: at the end it is at most this old. */
const GAME_FRAME_EVERY_MS = 5 * 60 * 1000;

/** A picture kept as JPEG: small enough for eight of them in memory. */
async function toBlob(bitmap) {
  if (!bitmap) return null;
  const c = document.createElement('canvas');
  c.width = bitmap.width;
  c.height = bitmap.height;
  c.getContext('2d').drawImage(bitmap, 0, 0);
  return new Promise((resolve) => c.toBlob((b) => resolve(b), 'image/jpeg', 0.86));
}

async function fromBlob(blob) {
  if (!blob) return null;
  try {
    return await createImageBitmap(blob);
  } catch (e) {
    return null;
  }
}

/** The words of a moment, with the name it is about: "Nova lost it", "Everybody laughed". */
export function momentWords(kind, name) {
  const who = name || 'Somebody';
  if (kind === 'lostIt') return `${who} lost it`;
  if (kind === 'bigMoment') return `${who}'s big moment`;
  if (kind === 'joined') return `${who} joined the party`;
  return HIGHLIGHT_WORDS[kind] || HIGHLIGHT_WORDS.loud;
}

export class GameNight {
  /** @param {() => Promise<ImageBitmap|null>} grab a picture of the game as it is now (VideoPlayer.grab) */
  constructor(grab) {
    this.grab = grab;
    this.running = false;
  }

  /** A session starts: everything of the last one goes. */
  start(now = Date.now()) {
    this.highlights = new Highlights();
    this.startedAt = now;
    this.ring = [];
    this.frames = new Map();
    this.gameFrame = null;
    this.gameFrameAt = 0;
    this.lastFrameAt = 0;
    this.names = new Map();
    this.running = true;
  }

  /**
   * Every half second while it runs: who is there ({id, name, controller}), how loud each voice was
   * (levels: Map id -> 0..1), the buttons each pressed (presses: Map id -> count), the emotes sent.
   */
  sample(players, levels, presses, emotes = [], now = Date.now()) {
    if (!this.running) return;
    for (const p of players) if (p.name) this.names.set(p.id, p.name);
    const at = now - this.startedAt;
    if (now - this.lastFrameAt >= FRAME_EVERY_MS) {
      this.lastFrameAt = now;
      this.takeFrame(at);
    }
    const id = this.highlights.step(at, players.map((p) => ({ id: p.id, voice: levels.get(p.id) || 0,
      presses: presses.get(p.id) || 0, controller: !!p.controller })), emotes);
    if (id) this.keepFrame(id, at);
    // Pictures of moments no longer kept go
    const kept = new Set(this.highlights.kept.map((m) => m.id));
    for (const k of [...this.frames.keys()]) if (!kept.has(k)) this.frames.delete(k);
  }

  async takeFrame(at) {
    const bmp = await this.grab();
    if (!bmp || !this.running) return;
    this.ring.push({ at, bmp });
    while (this.ring.length > 4) this.ring.shift().bmp.close?.();
    if (!this.gameFrame || at - this.gameFrameAt >= GAME_FRAME_EVERY_MS) {
      this.gameFrameAt = at;
      this.gameFrame = await toBlob(bmp);
    }
  }

  /** The picture of a moment: from the kept ones the one nearest to its lead before it. */
  async keepFrame(id, at) {
    const m = this.highlights.kept.find((k) => k.id === id);
    const want = at - leadMs(m ? m.kind : '');
    let best = null;
    for (const f of this.ring) if (!best || Math.abs(f.at - want) < Math.abs(best.at - want)) best = f;
    if (!best) return;
    const blob = await toBlob(best.bmp);
    if (blob && this.highlights.kept.some((k) => k.id === id)) this.frames.set(id, blob);
  }

  /** The session is over: the evening's pictures to offer ({minutes, moments}), or null. */
  async end(now = Date.now()) {
    if (!this.running) return null;
    const at = now - this.startedAt;
    const last = this.highlights.end(at);
    if (last) await this.keepFrame(last, at);
    this.running = false;
    // The best three first, then every other moment kept ("More moments")
    const moments = [];
    for (const m of this.highlights.best(KEPT)) {
      const blob = this.frames.get(m.id);
      if (!blob) continue;
      moments.push({ kind: m.kind, minute: Math.round(m.at / 60000), words: momentWords(m.kind, this.names.get(m.who)), blob });
    }
    for (const f of this.ring) f.bmp.close?.();
    this.ring = [];
    // The evening in numbers, each player with the name they had
    const numbers = this.highlights.numbers();
    numbers.players = numbers.players.map((t) => ({ ...t, name: this.names.get(t.id) || '' }));
    return { minutes: Math.round(at / 60000), gameBlob: this.gameFrame, moments, numbers };
  }
}

/** A canvas as a PNG file. */
function canvasFile(canvas, name) {
  return new Promise((resolve) => canvas.toBlob((b) => resolve(b ? new File([b], name, { type: 'image/png' }) : null), 'image/png'));
}

/**
 * "Your game night": the four pictures side by side to pick from, Save picture and Share. `night`:
 * {minutes, game, console, when, people (oneself first, as recap.js takes them), logo, gameBlob,
 * moments (GameNight.end())}. Arrows move between the pictures and the answers, as a controller does.
 */
export async function openGameNight(night, { kicker = '' } = {}) {
  const d = el('dialog', 'dialog modal-card game-night s-wide');
  d.setAttribute('aria-labelledby', 'game-night-title');
  const badge = el('div', 'modal-badge app');
  const logo = el('img', '');
  logo.src = 'img/logo.svg';
  logo.alt = '';
  badge.append(logo);
  const titles = el('div', 'modal-titles');
  const h = el('h2', '', 'Your game night');
  h.id = 'game-night-title';
  titles.append(el('div', 'modal-kicker', kicker || lengthText(night.minutes)), h);
  const head = el('div', 'modal-head');
  head.append(badge, titles);

  const best = Math.min(3, night.moments.length);
  const text = el('p', '', best
    ? `Pick a picture to keep or to share: the evening, its numbers, or one of its ${best === 1 ? 'best moment' : `${best} best moments`}.`
    : 'A picture of the evening, to keep or to share.');
  const picks = el('div', 'game-night-picks');
  const frame = await fromBlob(night.gameBlob);
  const cards = [{ words: 'The evening', draw: (c) => drawRecap(c, { ...night, frame }) }];
  // The evening in numbers, with the best three as stars on its curve
  if (night.numbers) {
    cards.push({ words: 'In numbers', draw: (c) => drawNumbers(c, night, night.numbers, night.moments.slice(0, 3)) });
  }
  const before = cards.length;
  for (const [i, m] of night.moments.entries()) {
    cards.push({ words: m.words, more: i >= 3, draw: async (c) => drawHighlight(c, night, { frame: await fromBlob(m.blob), kind: m.kind,
      minute: m.minute, rank: i + 1, words: m.words }) });
  }
  let chosen = 0;
  const canvases = [];
  const tiles = [];
  const tile = (card, i) => {
    const b = button('game-night-pick', '', () => choose(i));
    const c = document.createElement('canvas');
    c.setAttribute('aria-hidden', 'true');
    canvases[i] = c;
    b.append(c, el('small', '', card.words));
    b.setAttribute('aria-label', card.words);
    picks.append(b);
    card.draw(c);
    tiles[i] = b;
    return b;
  };
  cards.forEach((card, i) => {
    if (!card.more) tile(card, i);
  });
  // The other moments of the evening, in its order, on asking: the first four are the quick choice
  const rest = cards.map((card, i) => ({ card, i })).filter((x) => x.card.more)
    .sort((a, b) => night.moments[a.i - before].minute - night.moments[b.i - before].minute);
  const more = rest.length ? button('ghost small game-night-more', `More moments (${rest.length})`, () => {
    more.remove();
    for (const { card, i } of rest) tile(card, i);
    tiles[rest[0].i].focus();
  }) : null;
  const choose = (i) => {
    chosen = i;
    tiles.forEach((t, k) => {
      if (!t) return;
      t.classList.toggle('on', k === i);
      t.setAttribute('aria-pressed', String(k === i));
    });
  };
  choose(0);

  const body = el('div', 'modal-body');
  body.append(text, picks);
  if (more) body.append(more);
  const close = () => d.close();
  const fileName = () => `game-night-${(night.game || 'controltogether').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '')}.png`;
  const save = async () => {
    const file = await canvasFile(canvases[chosen], fileName());
    if (!file) return;
    const a = el('a');
    a.href = URL.createObjectURL(file);
    a.download = file.name;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 4000);
  };
  const share = async () => {
    const file = await canvasFile(canvases[chosen], fileName());
    if (!file) return;
    if (navigator.canShare && navigator.canShare({ files: [file] })) {
      try {
        await navigator.share({ files: [file], text: 'Our game night · controltogether.com' });
        return;
      } catch (e) {
        if (e && e.name === 'AbortError') return;
      }
    }
    // No sharing of files here (most computers' browsers): the picture is saved instead
    save();
  };
  const no = button('modal-btn secondary', 'Not now', close);
  const keep = button('modal-btn secondary', 'Save picture', save);
  const send = button('modal-btn primary', navigator.canShare ? 'Share…' : 'Save to share', share);
  const foot = el('div', 'modal-foot');
  foot.append(no, keep, send);
  d.append(head, body, foot);

  const answers = [no, keep, send];
  d.addEventListener('keydown', (e) => {
    e.stopPropagation();
    // The tiles in the order they stand
    const shown = [...picks.children];
    const at = shown.indexOf(document.activeElement);
    const ans = answers.indexOf(document.activeElement);
    if (e.key === 'ArrowLeft' && at > 0) shown[at - 1].focus();
    else if (e.key === 'ArrowRight' && at >= 0 && at < shown.length - 1) shown[at + 1].focus();
    else if (e.key === 'ArrowDown' && at >= 0) send.focus();
    else if (e.key === 'ArrowUp' && ans >= 0) tiles[chosen].focus();
    else if (e.key === 'ArrowLeft' && ans > 0) answers[ans - 1].focus();
    else if (e.key === 'ArrowRight' && ans >= 0 && ans < answers.length - 1) answers[ans + 1].focus();
    else return;
    e.preventDefault();
  });
  d.addEventListener('close', () => d.remove());
  document.body.append(d);
  d.showModal();
  tiles[0].focus();
  return d;
}

/**
 * The note on the front page after a good evening: "Your game night is ready", Open and a cross. It
 * goes by itself after a while, and at the next session.
 */
export function gameNightNote(onOpen) {
  const n = el('div', 'game-night-note');
  n.setAttribute('role', 'status');
  const words = el('div', 'game-night-note-words');
  words.append(el('b', '', 'Your game night is ready'), el('small', '', 'Pictures of the evening and its best moments, to keep or to share'));
  const open = button('primary small', 'Open', () => {
    n.remove();
    onOpen();
  });
  const x = button('icon-button small game-night-note-x', '×', () => n.remove());
  x.setAttribute('aria-label', 'Close');
  n.append(words, open, x);
  document.body.append(n);
  setTimeout(() => n.remove(), 60000);
  return n;
}

export { STEP_MS, atText };
