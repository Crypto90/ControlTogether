// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What lies over the game in the upright picture of the live stream (docs/live-streaming.md), 1080 x 1920, on the
// phones: the people with their webcams and controllers, the viewer queue's card, emotes and entrances, as the
// desktop app's qml/scenes/UprightHud.qml. The places are uprightlayout.js, the same as the desktop's. The game
// itself is drawn by the app under the page, where onGame() says.

import { el } from '../dom.js';
import { EmoteView } from '../emotes.js';
import { EMOTE_SECONDS, emoteOf, floatFrame } from '../emotemotion.js';
import { EntranceLayer } from '../entrances.js';
import { ENTRANCE_ACCENTS, playerPadView } from '../hud.js';
import { UPRIGHT_CHAT, UPRIGHT_H, UPRIGHT_W, uprightLayout } from './uprightlayout.js';

/** Where across the picture the emotes rise, one after the other. */
const LANES = [0.3, 0.66, 0.48, 0.78, 0.22, 0.58, 0.4, 0.7];
const EMOTE_SIZE = 190;

const playerName = (p) => p.name || `Player ${p.slot + 1}`;
const at = (value, fallback) => (Number.isFinite(Number(value)) && value !== null && value !== '' ? Number(value) : fallback);

/** The settings of the upright picture, as uprightLayout() and the app's drawing take them. */
export function uprightChoices(values) {
  const v = (key) => values(`live/upright_${key}`);
  return {
    layout: ['friends', 'whole', 'game'].includes(v('layout')) ? v('layout') : 'friends',
    webcams: v('webcams') !== false,
    controllers: v('controllers') !== false,
    queue: v('queue') !== false,
    chat: v('chat') !== false,
    clear: v('clear') !== false,
    x: Math.min(100, Math.max(0, at(v('x'), 50))),
    y: Math.min(100, Math.max(0, at(v('y'), 50))),
    zoom: Math.min(200, Math.max(100, at(v('zoom'), 100))),
  };
}

/** Where the app draws the game, all of it 0..1 of the picture ({type:'upright-game'}, js/live/bridge.js). */
export function uprightGame(lay, choices) {
  const g = lay.game;
  return {
    x: g.x / UPRIGHT_W, y: g.y / UPRIGHT_H, w: g.w / UPRIGHT_W, h: g.h / UPRIGHT_H, whole: lay.whole, blurred: lay.blurred,
    zoom: choices.zoom / 100, fx: choices.x / 100, fy: choices.y / 100,
  };
}

/**
 * What of a 16 x 9 game shows in a place of the shape w x h: {x, y, w, h} in its units, as the app cuts it
 * (Cut() in uprightpicture.cpp). fx, fy: the middle of the part, 0..1, held inside the game.
 */
export function uprightCut(w, h, zoom, fx, fy) {
  const shape = w / Math.max(1, h);
  const cw = Math.min(16, 9 * shape) / Math.max(1, zoom);
  const ch = cw / shape;
  return { x: Math.max(0, Math.min(16 - cw, fx * 16 - cw / 2)), y: Math.max(0, Math.min(9 - ch, fy * 9 - ch / 2)), w: cw, h: ch };
}

/** How wide a controller is drawn on a tile: a third of a webcam, never tiny, never huge; alone, as the tile lets it. */
export function padWidth(tile, camera) {
  return camera ? Math.min(230, Math.max(96, tile.w * 0.34), tile.h * 0.62) : Math.min(260, tile.w * 0.86, (tile.h - 60) * 1.24);
}

export class UprightHud {
  /**
   * @param {HTMLElement} root 1080 x 1920 CSS px
   * @param {{values: function(string): any, one: function(): string, entrances: function(): boolean,
   *   skinOf: function(object): object|null, onGame: function(object): void, onLay: function(object): void}} o
   *   one: one controller colour for all ('' each their own); entrances: whether they are shown at all;
   *   onGame: where the app draws the game, at each change; onLay: the new layout (for the alerts)
   */
  constructor(root, o) {
    this.root = root;
    this.o = o;
    this.players = [];
    this.shared = false;
    this.talking = new Set();
    this.padStates = {};
    this.cams = new Map();
    this.queue = null;
    this.playing = true;
    this.known = null;
    this.gameSent = '';
    this.tiles = new Map();
    this.pads = new Map();
    root.classList.add('uhud');
    this.people = el('div', 'uhud-people');
    this.card = el('div', 'uhud-card');
    this.card.hidden = true;
    this.lines = el('div', 'uhud-chat');
    this.big = el('div', 'uhud-big');
    this.big.hidden = true;
    this.said = null;
    this.lively = el('div', 'uhud-lively');
    this.entrances = new EntranceLayer();
    // The wide picture's page or the display on screen has the sound
    this.entrances.muted = true;
    this.entrances.atY = 0.4;
    this.entrances.unit = (w, h) => Math.min(h * 0.24, w / 8);
    this.emotes = el('div', 'uhud-emotes');
    this.lively.append(this.entrances.el, this.emotes);
    root.append(this.people, this.lines, this.card, this.lively, this.big);
    this.flying = [];
    this.count = 0;
    this.frame = 0;
    this.update();
  }

  get wantPads() {
    return this.playing && this.choices.controllers && this.lay.tiles.length > 0;
  }

  /** @param {object[]} players as Hud.setPlayers()'s; shared: a room, not one's own console alone */
  setPlayers(players, shared) {
    this.arrive(players, shared);
    this.players = players;
    this.shared = shared;
    this.update();
  }

  setPlaying(on) {
    if (this.playing === on) return;
    this.playing = on;
    this.root.hidden = !on;
    if (!on) {
      this.entrances.clear();
      for (const f of [...this.flying]) this.land(f);
    }
    this.update();
  }

  setTalking(talking) {
    this.talking = talking;
    for (const [slot, t] of this.tiles) t.el.classList.toggle('talking', talking.has(slot));
  }

  setPadStates(states) {
    this.padStates = states;
    for (const [slot, view] of this.pads) view.update(states[String(slot)] || null);
  }

  setCamFrame(slot, url) {
    if (url) this.cams.set(slot, url);
    else this.cams.delete(slot);
    const t = this.tiles.get(slot);
    if (!t || !t.cam) return;
    if (url) t.cam.src = url;
    t.cam.hidden = !url;
  }

  /** The viewer queue's card: {title, shown, qr (an image's address)} or null. */
  setQueue(queue) {
    const key = JSON.stringify(queue || null);
    if (key === this.queueKey) return;
    this.queueKey = key;
    this.queue = queue;
    this.update();
  }

  /** A setting changed, or skins and pictures came. */
  update() {
    this.choices = uprightChoices(this.o.values);
    const c = this.choices;
    this.lay = uprightLayout({
      layout: c.layout, people: this.players.length, cameras: this.players.some((p) => !!p.camera),
      webcams: c.webcams, controllers: c.controllers, clear: c.clear, card: !!this.queue && c.queue,
    });
    const game = uprightGame(this.lay, c);
    const key = JSON.stringify(game);
    if (key !== this.gameSent) {
      this.gameSent = key;
      this.o.onGame(game);
    }
    // From the game's top to the chat the apps lay over it
    this.lively.style.top = `${this.lay.game.y}px`;
    this.lively.style.height = `${UPRIGHT_CHAT - this.lay.game.y}px`;
    this.lively.hidden = c.layout === 'game';
    this.buildPeople();
    this.buildCard();
    this.buildChat();
    this.o.onLay(this.lay);
  }

  buildPeople() {
    this.tiles.clear();
    this.pads.clear();
    const lay = this.lay;
    this.people.replaceChildren(...lay.tiles.map((place, i) => this.tile(this.players[i], place)));
    this.people.classList.toggle('faces', lay.camera);
    this.people.style.setProperty('--r', `${lay.radius}px`);
    this.setTalking(this.talking);
    this.setPadStates(this.padStates);
  }

  tile(p, place) {
    const lay = this.lay;
    const t = el('div', 'uhud-tile');
    t.style.cssText = `left:${place.x}px;top:${place.y}px;width:${place.w}px;height:${place.h}px`;
    const parts = { el: t, cam: null };
    if (lay.camera) {
      const face = el('div', 'uhud-face');
      const size = Math.min(place.w, place.h) * 0.5;
      const picture = el('div', 'uhud-avatar', p.avatarUrl ? '' : playerName(p).trim().charAt(0).toUpperCase() || '?');
      picture.style.cssText = `width:${size}px;height:${size}px;font-size:${size * 0.46}px;margin-top:${-place.h * 0.1}px`;
      if (p.avatarUrl) picture.style.backgroundImage = `url("${p.avatarUrl}")`;
      face.append(picture);
      if (p.camera) {
        const cam = el('img', 'uhud-cam');
        cam.alt = '';
        const url = this.cams.get(p.slot);
        cam.hidden = !url;
        if (url) cam.src = url;
        face.append(cam);
        parts.cam = cam;
      }
      // Under the name and the controller, so that both read on any webcam
      const shade = el('div', 'uhud-shade');
      shade.style.height = `${Math.min(110, place.h * 0.4)}px`;
      face.append(shade);
      t.append(face);
    }
    const hasPad = this.choices.controllers && (p.controller === undefined || p.controller !== 0);
    const wide = padWidth(place, lay.camera);
    if (hasPad && wide > 20) {
      const view = playerPadView(p, '', { one: this.o.one(), skinOf: this.o.skinOf, factor: wide / 807 });
      const high = parseFloat(view.el.style.height) || wide * 0.8;
      const box = el('div', 'uhud-pad');
      const x = lay.camera ? place.w - wide - 14 : (place.w - wide) / 2;
      const y = lay.camera ? place.h - high - 6 : Math.max(0, place.h - high - 58);
      box.style.cssText = `left:${x}px;top:${y}px`;
      box.append(view.el);
      t.append(box);
      this.pads.set(p.slot, view);
    }
    const room = lay.camera && hasPad ? place.w - wide - 40 : place.w - 24;
    if (room > 50) {
      const name = el('div', 'uhud-name', playerName(p));
      name.style.maxWidth = `${room}px`;
      name.style.fontSize = `${place.w > 420 ? 34 : place.w > 300 ? 28 : 24}px`;
      t.append(name);
    }
    this.tiles.set(p.slot, parts);
    return t;
  }

  buildCard() {
    const q = this.queue;
    this.card.hidden = !q || !this.choices.queue;
    if (this.card.hidden) return;
    this.card.style.left = `${this.lay.card.x}px`;
    this.card.style.top = `${this.lay.card.y - 178}px`;
    if (this.cardShown === this.queueKey) return;
    this.cardShown = this.queueKey;
    // Who watches on a phone cannot scan what the phone shows: the address comes first
    const words = el('div', 'uhud-card-words');
    words.append(el('div', 't', q.title), el('div', 'u', q.shown), el('div', 's', 'Or scan it from another screen'));
    const parts = [words];
    if (q.qr) {
      const qr = el('img');
      qr.src = q.qr;
      qr.alt = '';
      parts.unshift(qr);
    }
    this.card.replaceChildren(...parts);
  }

  /** The viewers' chat: what the Twitch elements' page shows on the wide picture ({chat, chat_signs, chat_live, chat_big}). */
  setChat(data, active) {
    const d = data || {};
    const said = { lines: active || d.chat_live ? (d.chat || []).slice(-4) : [], signs: d.chat_signs !== false, big: d.chat_big || null };
    const key = JSON.stringify(said);
    if (key === this.saidKey) return;
    this.saidKey = key;
    this.said = said;
    this.buildChat();
  }

  /** An alert shows on this picture: it comes where the chat stands, which steps aside for it, as for the big message. */
  setAlertUp(up) {
    if (up === this.alertUp) return;
    this.alertUp = up;
    this.chatAside();
  }

  chatAside() {
    const big = !!(this.said && this.said.big && this.said.big.key) && this.playing;
    this.lines.classList.toggle('aside', !!this.alertUp || big);
    this.big.classList.toggle('aside', !!this.alertUp);
  }

  buildChat() {
    const at = this.lay.chat;
    const said = this.said || { lines: [], big: null };
    this.lines.hidden = !this.choices.chat || said.lines.length === 0;
    this.lines.style.cssText = `left:${at.x}px;bottom:${UPRIGHT_H - at.y}px;width:${at.w}px`;
    const known = ['twitch', 'youtube', 'tiktok'];
    const sign = (from) => {
      const i = el('img', 'uhud-sign');
      i.src = `/twitch/from-${from}.svg`;
      i.alt = '';
      return i;
    };
    this.lines.replaceChildren(...(this.lines.hidden ? [] : said.lines).map((m, i) => {
      const line = el('div', `uhud-line${m.what ? ` happened is-${String(m.kind).replace(/[^a-z]/g, '')}` : ''}`);
      line.style.opacity = said.lines.length - i >= 4 ? '0.7' : '';
      if (said.signs && known.includes(m.from)) line.append(sign(m.from));
      const words = el('span', 'uhud-words');
      const name = el('b', '', m.name);
      if (/^#[0-9A-Fa-f]{6}$/.test(m.color || '')) name.style.color = m.color;
      words.append(name);
      if (m.what) words.append(el('span', 'what', m.what), document.createTextNode(m.text ? `: ${m.text}` : ''));
      else words.append(document.createTextNode(m.text));
      line.append(words);
      return line;
    }));
    // An older line that would reach into the people above is left out
    let high = 0;
    for (const line of [...this.lines.children].reverse()) {
      high += line.offsetHeight + 10;
      if (high - 10 > at.h && line !== this.lines.lastElementChild) line.style.opacity = '0';
    }
    // One message, large, where the alerts come: the streamer chose it
    const m = said.big;
    this.big.hidden = !m || !m.key;
    this.big.style.top = `${this.lay.alert.y}px`;
    this.chatAside();
    if (this.big.hidden) return;
    const words = el('div', 'uhud-big-words');
    words.append(el('div', 'n', m.name), el('div', 't', m.text || m.what || ''));
    this.big.replaceChildren(...(known.includes(m.from) ? [sign(m.from)] : []), words);
  }

  // ------------------------------------------------------------ emotes and entrances, over the game

  get lives() {
    return this.playing && this.shared && this.choices.layout !== 'game';
  }

  /** Somebody's emote ({slot, id, pack, index}): it rises over the game. */
  emote(e) {
    const known = this.lives ? emoteOf(e.pack, e.index) : null;
    if (!known) return;
    this.count++;
    const view = new EmoteView(EMOTE_SIZE);
    view.set(e.pack, known.emote.id, (e.id * 7919 + e.slot * 131) | 0);
    const box = el('div', 'uhud-emote');
    const p = this.players.find((x) => x.slot === e.slot);
    const label = el('div', 'uhud-emote-name', p ? playerName(p) : `Player ${e.slot + 1}`);
    box.append(view.el, label);
    this.emotes.append(box);
    this.flying.push({ box, label, view, start: performance.now(), lane: LANES[this.count % LANES.length] });
    while (this.flying.length > 12) this.land(this.flying[0]);
    if (!this.frame) this.frame = requestAnimationFrame(() => this.fly());
  }

  land(f) {
    f.box.remove();
    this.flying = this.flying.filter((x) => x !== f);
  }

  fly() {
    this.frame = 0;
    const now = performance.now();
    const high = UPRIGHT_CHAT - this.lay.game.y;
    for (const f of [...this.flying]) {
      const t = (now - f.start) / 1000;
      if (t >= EMOTE_SECONDS) {
        this.land(f);
        continue;
      }
      const lift = floatFrame(t);
      f.view.draw(t);
      f.box.style.left = `${Math.round(UPRIGHT_W * f.lane - EMOTE_SIZE / 2)}px`;
      f.box.style.top = `${Math.round(high * 0.55 - EMOTE_SIZE / 2 + lift.y * EMOTE_SIZE)}px`;
      f.box.style.transform = `scale(${lift.s})`;
      f.box.style.opacity = String(lift.o);
      f.label.style.opacity = String(lift.label);
    }
    if (this.flying.length) this.frame = requestAnimationFrame(() => this.fly());
  }

  /** Who came in since the last time arrives in their entrance; not for everybody who was there before. */
  arrive(players, shared) {
    if (!shared) {
      this.known = null;
      this.entrances.clear();
      return;
    }
    const now = new Set(players.map((p) => p.slot));
    if (this.known) {
      for (const p of players) {
        if (this.known.has(p.slot) || !this.lives || !this.o.entrances()) continue;
        this.entrances.play({ entrance: p.entrance || 'hello', name: playerName(p), picture: p.avatarUrl || '',
          accent: ENTRANCE_ACCENTS[p.slot % ENTRANCE_ACCENTS.length], seed: p.slot * 7 });
      }
    }
    if (players.length > 0) this.known = now;
  }
}
