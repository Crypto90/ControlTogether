// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The display on top of the game picture: who is playing, their webcams, what
// everybody presses and what the console gets out of it. A port of the app's
// gui/src/qml/StreamHud.qml and controls/PadView.qml, piece by piece: the same
// four elements with a switch, a place and a size each, the same looks, the
// same notes, the same arrange mode. What it looks like is in css/game.css.


/** The app's move arrows (gui/res/twitch/move.svg) on the title of an element while arranging. */
const MOVE_ICON = '<svg width="12" height="12" viewBox="0 0 120 120" aria-hidden="true" focusable="false"><path d="M60 10 V110 M10 60 H110 M60 10 L40 30 M60 10 L80 30 M60 110 L40 90 M60 110 L80 90 M10 60 L30 40 M10 60 L30 80 M110 60 L90 40 M110 60 L90 80" stroke="#04262a" stroke-width="12" fill="none" stroke-linecap="round"/></svg>';
import { button, el } from './dom.js';
import { EmoteLayer } from './emotes.js';
import { EntranceLayer } from './entrances.js';
import { SkinPadView } from './skinpad.js';
import { shapeForController } from './skinrender.js';
import { PAD_BITS, PAD_SHAPES, padFolder } from './padshapes.js';
import { plateFrame, plateName } from './plateview.js';

// ------------------------------------------------------------------ one controller

/** Skins that bring every picture themselves; the others borrow all but body and face buttons from the white one. */
const COMPLETE_SKINS = new Set(['PS5', 'PS5 (black)', 'PS5 (cosmic red)']);
/** The free colours a player's own look may name (the folders of their pictures). */
const FREE = new Set(['PS5', 'PS5 (30th anniversary)', 'PS5 (black)', 'PS5 (chroma indigo)', 'PS5 (chroma pearl)',
  'PS5 (chroma teal)', 'PS5 (cobalt blue)', 'PS5 (cosmic red)', 'PS5 (galactic purple)', 'PS5 (gray camouflage)',
  'PS5 (nova pink)', 'PS5 (starlight blue)', 'PS5 (sterling silver)', 'PS5 (volcanic red)']);

function spriteUrl(skin, file) {
  const own = file === 'base.png' || file === 'button.png' || COMPLETE_SKINS.has(skin);
  return `url("pad/${encodeURIComponent(own ? skin : 'PS5')}/${file}")`;
}

const BIT = {
  cross: 1 << 0, circle: 1 << 1, square: 1 << 2, triangle: 1 << 3,
  left: 1 << 4, right: 1 << 5, up: 1 << 6, down: 1 << 7,
  l1: 1 << 8, r1: 1 << 9, l3: 1 << 10, r3: 1 << 11,
  options: 1 << 12, share: 1 << 13, touchpad: 1 << 14, ps: 1 << 15,
};

/**
 * A DualSense that shows what is being pressed, drawn with the sprites of
 * CryptoPad's PS5 skins at the places of its ps5-controller.css.
 */
export class PadView {
  /** @param {number} factor size relative to the sprites' own 807 x 651 */
  constructor(skin = 'PS5', factor = 0.2) {
    this.skin = '';
    this.el = el('div', 'pad');
    this.el.style.width = Math.round(807 * factor) + 'px';
    this.el.style.height = Math.round(651 * factor) + 'px';
    this.inner = el('div', 'pad-inner');
    this.inner.style.transform = `scale(${factor})`;
    this.el.append(this.inner);
    this.sprites = [];
    const sprite = (file, x, y, w, h, clipX = 0, clipY = 0, parent = this.inner) => {
      const s = el('div', 'pad-sprite');
      s.style.left = x + 'px';
      s.style.top = y + 'px';
      s.style.width = w + 'px';
      s.style.height = h + 'px';
      s.style.backgroundPosition = `${-clipX}px ${-clipY}px`;
      s.dataset.file = file;
      parent.append(s);
      this.sprites.push(s);
      return s;
    };
    const group = (x, y) => {
      const g = el('div', 'pad-group');
      g.style.left = x + 'px';
      g.style.top = y + 'px';
      this.inner.append(g);
      return g;
    };
    sprite('base.png', 0, 0, 807, 651);
    // Triggers fade in with how far they are pulled
    this.lt = sprite('trigger.png', 94, 0, 111, 108, 0, 0);
    this.rt = sprite('trigger.png', 94 + 619 - 111, 0, 111, 108, 113, 0);
    this.lb = sprite('bumper.png', 93, 114, 110, 35);
    this.rb = sprite('bumper.png', 93 + 620 - 110, 114, 110, 35);
    this.rb.style.transform = 'scaleX(-1)';
    this.touchpad = sprite('touchpad.png', 237, 118, 333, 177);
    this.meta = sprite('meta.png', 378, 356, 51, 40);
    // Create and Options
    this.share = sprite('back_start.png', 195, 140, 27, 57, 0, 0);
    this.options = sprite('back_start.png', 195 + 416 - 27, 140, 27, 57, 28, 0);
    // Cross, Circle, Square, Triangle
    const face = group(573, 178);
    this.face = [
      [sprite('button.png', 61, 123, 58, 58, 0, 0, face), BIT.cross, 0],
      [sprite('button.png', 123, 62, 58, 58, 59, 0, face), BIT.circle, 1],
      [sprite('button.png', 0, 61, 58, 58, 118, 0, face), BIT.square, 2],
      [sprite('button.png', 61, 0, 58, 58, 177, 0, face), BIT.triangle, 3],
    ];
    // Directional pad: only the pressed directions are drawn
    const dpad = group(71, 196);
    this.up = sprite('face.png', 46, 0, 52, 63, 0, 68, dpad);
    this.down = sprite('face.png', 46, 81, 52, 63, 54, 68, dpad);
    this.left = sprite('face.png', -1, 47, 64, 52, 108, 68, dpad);
    this.right = sprite('face.png', 81, 46, 63, 52, 175, 68, dpad);
    const sticks = group(220, 333);
    this.ls = sprite('stick.png', 0, 0, 100, 100, 0, 0, sticks);
    this.rs = sprite('stick.png', 267, 0, 100, 100, 0, 0, sticks);
    this.last = null;
    this.setSkin(skin);
    this.update(null);
  }

  /** @param {string} skin folder name of a PS5 skin, e.g. "PS5", "PS5 (black)" */
  setSkin(skin) {
    if (skin === this.skin) return;
    this.skin = skin;
    for (const s of this.sprites) s.style.backgroundImage = spriteUrl(skin, s.dataset.file);
  }

  /** @param {{buttons: number, l2: number, r2: number, lx: number, ly: number, rx: number, ry: number}|null} pad */
  update(pad) {
    const p = pad || { buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
    const l = this.last;
    if (l && l.buttons === p.buttons && l.l2 === p.l2 && l.r2 === p.r2 && l.lx === p.lx && l.ly === p.ly
      && l.rx === p.rx && l.ry === p.ry) return;
    this.last = { buttons: p.buttons, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry };
    const down = (bit) => (p.buttons & bit) !== 0;
    const show = (node, on) => {
      node.style.visibility = on ? 'visible' : 'hidden';
    };
    this.lt.style.opacity = String((p.l2 || 0) / 255);
    this.rt.style.opacity = String((p.r2 || 0) / 255);
    show(this.lb, down(BIT.l1));
    show(this.rb, down(BIT.r1));
    show(this.touchpad, down(BIT.touchpad));
    show(this.meta, down(BIT.ps));
    show(this.share, down(BIT.share));
    show(this.options, down(BIT.options));
    for (const [node, bit, column] of this.face) {
      node.style.backgroundPosition = `${-column * 59}px ${down(bit) ? -59 : 0}px`;
    }
    show(this.up, down(BIT.up));
    show(this.down, down(BIT.down));
    show(this.left, down(BIT.left));
    show(this.right, down(BIT.right));
    const stick = (node, x, y, pressed) => {
      const vx = Math.max(-1, Math.min(1, (x || 0) / 32767));
      const vy = Math.max(-1, Math.min(1, (y || 0) / 32767));
      const moved = Math.sqrt(vx * vx + vy * vy) >= 0.12;
      node.style.backgroundPosition = `${pressed ? -102 : 0}px 0px`;
      node.style.transform = moved ? `translate(${vx * 22}px, ${vy * 22}px)` : '';
    };
    stick(this.ls, p.lx, p.ly, down(BIT.l3));
    stick(this.rs, p.rx, p.ry, down(BIT.r3));
  }
}

/**
 * The PS4 or the Xbox controller in a free colour, as the app's PadShape.qml draws it: CryptoPad's
 * pictures laid out by padshapes.js, as wide as PadView so that all stand side by side.
 */
export class ShapePadView {
  /**
   * @param {string} shape "ds4" or "xb"
   * @param {string} folder the pictures' folder (padFolder()), e.g. "Xbox (white)"
   * @param {number} factor size relative to PadView's 807 pixels in width
   */
  constructor(shape, folder, factor = 0.2) {
    this.layout = PAD_SHAPES[shape] || PAD_SHAPES.xb;
    this.folder = folder;
    const width = Math.round(807 * factor);
    this.el = el('div', 'pad');
    this.el.style.width = width + 'px';
    this.el.style.height = Math.round(width * this.layout.h / this.layout.w) + 'px';
    this.inner = el('div', 'pad-inner');
    this.inner.style.width = this.layout.w + 'px';
    this.inner.style.height = this.layout.h + 'px';
    this.inner.style.transform = `scale(${width / this.layout.w})`;
    this.el.append(this.inner);
    const url = (file) => `url("pad/${encodeURIComponent(folder)}/${file}")`;
    const base = el('div', 'pad-sprite');
    Object.assign(base.style, { left: '0px', top: '0px', width: this.layout.w + 'px', height: this.layout.h + 'px',
      backgroundImage: url('base.svg'), backgroundSize: '100% 100%' });
    this.inner.append(base);
    this.parts = this.layout.parts.map((part) => {
      const node = el('div', 'pad-sprite');
      Object.assign(node.style, { left: part.x + 'px', top: part.y + 'px', width: part.w + 'px', height: part.h + 'px',
        backgroundImage: url(part.file) });
      if (part.fit) Object.assign(node.style, { backgroundSize: 'contain', backgroundPosition: 'center' });
      this.inner.append(node);
      return { part, node };
    });
    this.last = null;
    this.update(null);
  }

  /** @param {{buttons: number, l2: number, r2: number, lx: number, ly: number, rx: number, ry: number}|null} pad */
  update(pad) {
    const p = pad || { buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
    const l = this.last;
    if (l && l.buttons === p.buttons && l.l2 === p.l2 && l.r2 === p.r2 && l.lx === p.lx && l.ly === p.ly
      && l.rx === p.rx && l.ry === p.ry) return;
    this.last = { buttons: p.buttons, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry };
    const down = (name) => (p.buttons & (PAD_BITS[name] || 0)) !== 0;
    for (const { part, node } of this.parts) {
      const stick = part.how === 'stick';
      const pressed = stick ? down(part.on === 'l' ? 'l3' : 'r3') : (part.how === 'show' || part.how === 'press') && down(part.on);
      if (part.how === 'show') node.style.visibility = pressed ? 'visible' : 'hidden';
      if (part.how === 'fade') node.style.opacity = String(((part.on === 'l2' ? p.l2 : p.r2) || 0) / 255);
      if (!part.fit) {
        const x = pressed && part.px !== undefined ? part.px : part.cx || 0;
        const y = pressed && part.py !== undefined ? part.py : part.cy || 0;
        node.style.backgroundPosition = `${-x}px ${-y}px`;
      }
      node.style.top = (part.y + (pressed && part.dy ? part.dy : 0)) + 'px';
      let transform = part.flip ? 'scaleX(-1)' : '';
      if (stick) {
        const vx = Math.max(-1, Math.min(1, ((part.on === 'l' ? p.lx : p.rx) || 0) / 32767));
        const vy = Math.max(-1, Math.min(1, ((part.on === 'l' ? p.ly : p.ry) || 0) / 32767));
        if (Math.sqrt(vx * vx + vy * vy) >= 0.12) transform = `translate(${vx * 22}px, ${vy * 22}px)`;
      }
      node.style.transform = transform;
    }
  }
}

/**
 * A free colour on a shape: the PS5 controller (PadView) or the PS4 or Xbox one (ShapePadView), in the
 * colour or the nearest of its own ("" for none: the plain controller).
 */
export function freePadView(shape, colour, factor = 0.2, own = '') {
  return shape === 'ds4' || shape === 'xb' ? new ShapePadView(shape, padFolder(shape, colour, own), factor)
    : new PadView(padFolder('ds', colour), factor);
}

/**
 * A player's controller on the shape of the controller they hold (or `shape`, the console's own): in the one colour
 * for everybody (`one`, '' for none), in their skin (`skinOf`), or in their free colour.
 */
export function playerPadView(player, shape = '', { one = '', skinOf = null, factor = 0.2 } = {}) {
  const drawn = shape || shapeForController(player ? player.controller : 0);
  if (!one && player && player.look === 'skin' && skinOf) {
    const skin = skinOf(player);
    if (skin) return new SkinPadView(skin, drawn, factor);
  }
  const colour = one || (player && player.look === 'colour' && FREE.has(player.lookColour) ? player.lookColour : '');
  // Their own colour for the PS4 or the Xbox controller (since 0.9.8); the one colour for all goes by the nearest
  const own = one || !player || player.look !== 'colour' ? ''
    : drawn === 'ds4' ? player.lookColourDs4 || '' : drawn === 'xb' ? player.lookColourXb || '' : '';
  return freePadView(drawn, colour, factor, own);
}

// ------------------------------------------------------------------ small pieces

/** A player's picture as a circle, or their initial on the gradient; a ring around it for "is talking". */
function avatar(size, ringWidth) {
  const a = el('div', 'hud-avatar');
  a.style.width = size + 'px';
  a.style.height = size + 'px';
  const face = el('div', 'hud-avatar-face');
  // The ring is the border; the face keeps one pixel of air to it
  const inset = ringWidth > 0 ? ringWidth + 1 : 0;
  face.style.inset = (inset - ringWidth) + 'px';
  face.style.fontSize = Math.round((size - inset * 2) * 0.46) + 'px';
  a.style.borderWidth = ringWidth + 'px';
  a.append(face);
  let plateId = '';
  let frame = null;
  return {
    el: a,
    set(url, name) {
      face.style.backgroundImage = url ? `url("${url}")` : '';
      face.classList.toggle('picture', !!url);
      face.textContent = url ? '' : ((name || '?').trim().charAt(0).toUpperCase() || '?');
    },
    ring(color) {
      a.style.borderColor = color || 'transparent';
    },
    /** Their nameplate's frame round the picture (plateview.js), moving gently; '' for none. */
    plate(id) {
      const want = typeof id === 'string' ? id : '';
      if (want === plateId) return;
      plateId = want;
      if (frame) {
        frame.stop();
        frame.remove();
      }
      frame = plateFrame(want, size, { always: true, fps: 24 });
      if (frame) a.append(frame);
    },
  };
}

const SVG = 'http://www.w3.org/2000/svg';

/** A plug, for a controller on its cable: two prongs, the body, the cord. */
function plug() {
  const s = document.createElementNS(SVG, 'svg');
  s.setAttribute('viewBox', '0 0 16 12');
  s.setAttribute('class', 'hud-plug');
  s.setAttribute('aria-hidden', 'true');
  s.innerHTML = '<path d="M1 4.5h3M1 7.5h3"/><rect x="4" y="2.5" width="5" height="7" rx="1.6"/><path d="M9 6h2.5a2.5 2.5 0 0 0 2.5-2.5V2"/>';
  return s;
}

function battery() {
  const b = el('div', 'hud-battery');
  const cell = el('div', 'hud-battery-cell');
  const fill = el('div', 'hud-battery-fill');
  cell.append(fill, el('div', 'hud-battery-nub'));
  const cord = plug();
  const text = el('span');
  b.append(cell, cord, text);
  return {
    el: b,
    /** @param {number} level 0..100, 254 = on a cable, 255 = unknown */
    set(level, enabled) {
      b.hidden = !enabled || level === 255 || level === undefined;
      const cable = level > 100;
      cell.hidden = cable;
      cord.style.display = cable ? '' : 'none';
      fill.style.width = Math.max(2, 16 * (level / 100)) + 'px';
      fill.style.background = level <= 20 ? 'var(--hud-red)' : level <= 50 ? '#f5b942' : 'var(--hud-green)';
      text.textContent = cable ? 'cable' : level + ' %';
    },
  };
}

/** Whether a player has a controller to draw: one of any kind, the keyboard or the controls on the screen. */
const hasPad = (p) => p.controller === undefined || p.controller !== 0;

const playerName = (p) => p.name || `Player ${p.slot + 1}`;

// ------------------------------------------------------------------ the display

/** A colour a seat, for an entrance's name until nameplates give one (StreamHud.qml's). */
export const ENTRANCE_ACCENTS = ['#5ff0ff', '#ff5fa2', '#34d399', '#ffd84d', '#c77dff', '#8c52ff', '#ff8a3d', '#4dd0e1'];

export class Hud {
  /**
   * @param {HTMLElement} root fills the game picture
   * @param {import('./presets.js').PresetSettings} settings
   */
  constructor(root, settings) {
    this.root = root;
    this.settings = settings;
    /** A player's skin read and checked, or null (set by app.js, which fetches them in the session). */
    this.skinOf = null;
    this.players = [];
    this.shared = false;
    this.exclusive = false;
    this.talking = new Set();
    /** Only the webcam of who is talking: whose it is, and since when (followSpeaker). */
    this.speaker = -1;
    this.speakerSince = 0;
    this.padStates = {};
    this.camUrls = new Map();
    this.editing = false;
    this.chatOpen = false;
    this.known = null;
    this.knownReady = false;
    /** @type {function(boolean): void} */
    this.onEditingChange = null;
    /** @type {function(): void} what has to be asked of the host has changed */
    this.onWantChange = null;
    this.elements = new Map();
    this.padViews = new Map();
    this.wantedPads = false;
    /** This player is live now (the apps say so): NOT IN STREAM on whoever asked to be left out. */
    this.meLive = false;

    root.classList.add('hud');
    this.veil = el('div', 'hud-veil');
    this.veil.hidden = true;
    this.layer = el('div', 'hud-layer');
    this.toasts = el('div', 'hud-toasts');
    this.notes = el('div', 'hud-notes');
    this.card = this.buildCard();
    // Who comes in arrives over the picture in their entrance (entrances.js, docs/entrances.md)
    this.entrances = new EntranceLayer();
    root.append(this.veil, this.layer, this.entrances.el, this.toasts, this.notes, this.card);

    this.playersEl = this.element('players', 'Players');
    this.camsEl = this.element('cams', 'Webcams');
    this.padsEl = this.element('pads', "Everybody's controller");
    this.combinedEl = this.element('combined', 'What the console gets');
    this.ownPads = new Map(); // slot -> element, while every controller is placed by itself
    // Emotes: at the players' names and over the picture, and the controller's wheel (emotes.js)
    this.emoteLayer = new EmoteLayer(root, {
      chipOf: (slot) => {
        const chip = (this.chips || []).find((c) => c.slot === slot);
        return chip && !chip.avatar.el.hidden && !this.playersEl.outer.hidden ? chip.avatar.el : null;
      },
      nameOf: (slot) => {
        const p = this.players.find((x) => x.slot === slot);
        return p ? playerName(p) : `Player ${slot + 1}`;
      },
    });

    this.onKey = (e) => {
      if (this.editing && e.key === 'Escape') {
        e.preventDefault();
        this.setEditing(false);
      }
    };
    window.addEventListener('keydown', this.onKey);
    this.resizer = typeof ResizeObserver === 'function' ? new ResizeObserver(() => this.layout()) : null;
    if (this.resizer) this.resizer.observe(root);
    window.addEventListener('resize', () => this.layout());
    this.rebuild();
  }

  get cfg() {
    return this.settings.values;
  }

  get plain() {
    return this.cfg.style !== 'glass' && this.cfg.style !== 'solid';
  }

  get padSkin() {
    const skin = this.cfg.skin;
    return skin && skin !== 'auto' && String(skin).startsWith('PS5') ? skin : 'PS5';
  }

  /**
   * One colour for everybody on this screen, or '' for each player's own look (their skin or free
   * colour, docs/controller-skins.md): "auto" and "own" are their own, a colour's name is one for all.
   */
  get oneColour() {
    const skin = this.cfg.skin;
    return skin && skin !== 'auto' && skin !== 'own' && String(skin).startsWith('PS5') ? skin : '';
  }

  /**
   * A player's controller as it is drawn here, on the shape of the controller they hold (or
   * `shape`, the console's own): in their skin, their free colour, or the one colour.
   */
  padViewFor(player, shape = '') {
    return playerPadView(player, shape, { one: this.oneColour, skinOf: this.skinOf, factor: 0.2 });
  }

  get camPlayers() {
    return this.players.filter((p) => !!p.camera);
  }

  /** Whether everybody's inputs are needed right now: a guest only gets them when it asks. */
  get wantPads() {
    return this.editing || ((this.cfg.pads_show || this.cfg.combined_show) && this.players.length > 0);
  }

  // ------------------------------------------------------------ building blocks

  /** One of the things that can be shown, placed and sized. */
  element(key, title, showKey) {
    const e = {
      key,
      title,
      showKey: showKey || key + '_show',
      hasContent: false,
      available: true,
      dragX: -1,
      dragY: -1,
      outer: el('div', 'hud-el'),
      holder: el('div', 'hud-holder'),
      frame: el('div', 'hud-frame'),
      tools: el('div', 'hud-tools'),
    };
    // The app's title pill: the move arrows and the element's name
    e.titleEl = el('div', 'hud-tool-title');
    e.titleEl.innerHTML = MOVE_ICON;
    e.titleEl.append(el('span', '', title));
    e.toggle = button('hud-tool', 'Hide');
    const smaller = button('hud-tool', '−');
    const larger = button('hud-tool', '+');
    e.tools.append(e.titleEl, e.toggle, smaller, larger);
    e.frame.append(e.tools);
    e.outer.append(e.holder, e.frame);
    this.layer.append(e.outer);
    this.elements.set(key, e);

    e.toggle.addEventListener('click', () => this.settings.set(e.showKey, !this.cfg[e.showKey]));
    smaller.addEventListener('click', () => this.resize(e, -10));
    larger.addEventListener('click', () => this.resize(e, 10));
    for (const b of [e.toggle, smaller, larger]) b.addEventListener('pointerdown', (ev) => ev.stopPropagation());

    // Arrange mode: a frame to grab
    let grabX = 0;
    let grabY = 0;
    let pointer = -1;
    e.frame.addEventListener('pointerdown', (ev) => {
      if (!this.editing || ev.button > 0) return;
      const r = this.root.getBoundingClientRect();
      grabX = ev.clientX - r.left - e.x;
      grabY = ev.clientY - r.top - e.y;
      pointer = ev.pointerId;
      e.frame.setPointerCapture(pointer);
      e.frame.classList.add('grabbed');
      ev.preventDefault();
    });
    e.frame.addEventListener('pointermove', (ev) => {
      if (ev.pointerId !== pointer) return;
      const r = this.root.getBoundingClientRect();
      e.dragX = Math.max(12, Math.min(r.width - e.w - 12, ev.clientX - r.left - grabX));
      e.dragY = Math.max(12, Math.min(r.height - e.h - 12, ev.clientY - r.top - grabY));
      this.place(e);
    });
    const release = (ev) => {
      if (ev.pointerId !== pointer) return;
      pointer = -1;
      e.frame.classList.remove('grabbed');
      if (e.dragX < 0) return;
      const freeX = Math.max(1, this.root.clientWidth - e.w - 24);
      const freeY = Math.max(1, this.root.clientHeight - e.h - 24);
      const x = (e.dragX - 12) / freeX;
      const y = (e.dragY - 12) / freeY;
      e.dragX = -1;
      e.dragY = -1;
      this.settings.set(e.key + '_x', x);
      this.settings.set(e.key + '_y', y);
      this.layout();
    };
    e.frame.addEventListener('pointerup', release);
    e.frame.addEventListener('pointercancel', release);
    e.frame.addEventListener('wheel', (ev) => {
      if (!this.editing) return;
      ev.preventDefault();
      this.resize(e, ev.deltaY < 0 ? 10 : -10);
    }, { passive: false });
    return e;
  }

  sizeOf(e) {
    // fit: smaller where the apps' controller on the screen leaves little room (ctHud.insets), 1 elsewhere
    return Math.max(0.4, Math.min(2.5, (this.cfg[e.key + '_scale'] || 100) / 100)) * (this.fit || 1);
  }

  resize(e, step) {
    this.settings.set(e.key + '_scale', Math.max(40, Math.min(250, Math.round(this.sizeOf(e) * 100) + step)));
  }

  /** The app's bar while arranging: one line, Reset and Done, low on the picture. */
  buildCard() {
    const card = el('div', 'hud-card');
    card.hidden = true;
    const reset = button('hud-card-reset', 'Reset', () => this.settings.resetPlacement());
    reset.title = 'Everything back to its first place and size';
    const done = button('hud-card-done', 'Done', () => this.setEditing(false));
    card.append(el('span', 'hud-card-title', 'Arranging – drag anything where you want it'), reset, done);
    return card;
  }

  // ------------------------------------------------------------ what is shown

  /**
   * Everybody in the session.
   * @param {object[]} players each {slot, name, host, canControl, inControl, muted, silenced, battery, avatarUrl, camera}
   * @param {boolean} exclusive not everybody controls at once, so "in control" says something
   */
  setPlayers(players, exclusive, consoleShape = '') {
    const before = this.wantPads;
    /** The shape of the console's own controller ("ds", "ds4"), "" for a computer's game. */
    this.consoleShape = consoleShape;
    this.players = players;
    this.shared = players.length > 0;
    this.exclusive = this.shared && exclusive;
    this.notice();
    this.rebuild();
    if (before !== this.wantPads && this.onWantChange) this.onWantChange();
  }

  /**
   * Taking turns: whose turn, its clock and who is next (turns.js turnTags()), or null. While
   * the clock runs only its text changes; whose turn it is and who is next draw the chips again.
   */
  setTurns(t) {
    const before = this.turns;
    this.turns = t;
    const same = before && t && before.holder === t.holder && before.next === t.next && before.soon === t.soon;
    if (same && this.turnTag && this.turnTag.isConnected) {
      this.turnTag.textContent = t.text;
      this.turnTag.className = 'hud-tag-turn' + (t.tone ? ' ' + t.tone : '');
      return;
    }
    if (!before && !t) return;
    this.turnTag = null;
    this.rebuild();
  }

  /** Who came and who went, as short notes; not for everybody who was already there. */
  notice() {
    if (!this.shared) {
      this.known = null;
      this.knownReady = false;
      return;
    }
    const now = new Map(this.players.map((p) => [p.slot, playerName(p)]));
    // Who comes in arrives in their entrance, which says who it is; a note only without one
    if (this.knownReady) {
      for (const p of this.players) {
        if (this.known.has(p.slot)) continue;
        this.arrive(p, this.cfg.entrances !== false);
        if (this.cfg.entrances === false && this.cfg.notices) this.toast(`${playerName(p)} joined`, true);
      }
    }
    if (this.knownReady && this.cfg.notices) {
      for (const [slot, name] of this.known) if (!now.has(slot)) this.toast(`${name} left`, false);
    }
    this.known = now;
    if (this.players.length > 0) this.knownReady = true;
  }

  /** Somebody came in: their entrance (Pop in unless they wear another), their name, picture and a colour. */
  arrive(p, shown) {
    const who = {
      entrance: p.entrance || 'hello',
      name: playerName(p),
      picture: p.avatarUrl || '',
      accent: ENTRANCE_ACCENTS[p.slot % ENTRANCE_ACCENTS.length],
      seed: p.slot * 7 + Date.now() % 97,
    };
    if (shown) this.entrances.play(who);
    // For clips, which can show it later, also where it is not shown now (clip/clips.js)
    if (this.onArrive) this.onArrive(p.slot, who);
  }

  /** Whether entrances play their sounds (they follow the emotes' sound switch). */
  setEntranceSounds(on) {
    this.entrances.muted = !on;
  }

  /** @param {Set<number>} talking the places of those who are heard right now */
  setTalking(talking) {
    this.talking = talking;
    if (this.cfg.cams_speaker && this.followSpeaker()) this.buildCams();
    this.refreshTalking();
  }

  /**
   * Only the webcam of who is talking: who that is now. The one shown stays while they talk and after they stop
   * until somebody else with a webcam talks (no more often than every 1.5 s); before anybody talked, the first
   * webcam. True when it changed.
   */
  followSpeaker() {
    const cams = this.camPlayers.map((p) => p.slot);
    const before = this.speaker;
    if (!cams.includes(this.speaker)) this.speaker = cams.length > 0 ? cams[0] : -1;
    const now = Date.now();
    const talker = cams.find((slot) => this.talking.has(slot));
    if (talker !== undefined && talker !== this.speaker && !this.talking.has(this.speaker)
      && now - (this.speakerSince || 0) >= 1500) {
      this.speaker = talker;
    }
    if (this.speaker !== before) this.speakerSince = now;
    return this.speaker !== before;
  }

  /**
   * Where a player's controller is drawn, -1 (the left edge) to 1 (the right edge): their presses are heard from
   * there (presssounds.js). Only the console's controller shown: everybody from it.
   */
  padPlace(slot) {
    const view = this.padViews.get(String(slot)) || this.padViews.get('combined');
    const r = view && view.el ? view.el.getBoundingClientRect() : null;
    const w = (typeof window !== 'undefined' && window.innerWidth) || 0;
    if (!r || !r.width || !w) return 0;
    return Math.max(-1, Math.min(1, ((r.left + r.width / 2) / w) * 2 - 1));
  }

  /** @param {object} states place -> what that player presses, and "combined" for what the console gets */
  setPadStates(states) {
    this.padStates = states;
    for (const [key, view] of this.padViews) view.update(states[key] || null);
  }

  /** The newest picture of a player's webcam; an empty address takes it away. */
  setCamFrame(slot, url) {
    if (url) this.camUrls.set(slot, url);
    else this.camUrls.delete(slot);
    const img = this.camsEl.holder.querySelector(`img[data-slot="${slot}"]`);
    if (img && url) img.src = url;
  }

  /** The settings, or which preset is selected, have changed. */
  settingsChanged() {
    const before = this.wantedPads;
    this.rebuild();
    if (before !== this.wantPads && this.onWantChange) this.onWantChange();
  }

  setEditing(on) {
    if (on === this.editing) return;
    this.editing = on;
    this.root.classList.toggle('editing', on);
    this.veil.hidden = !on;
    this.card.hidden = !on;
    this.rebuild();
    if (this.onEditingChange) this.onEditingChange(on);
    if (this.onWantChange) this.onWantChange();
  }

  // ------------------------------------------------------------ the elements

  rebuild() {
    const cfg = this.cfg;
    this.wantedPads = this.wantPads;
    this.root.classList.toggle('plain', this.plain);
    this.root.classList.toggle('glass', cfg.style === 'glass');
    this.root.classList.toggle('solid', cfg.style === 'solid');
    this.padViews.clear();

    this.buildPlayers();
    this.buildCams();
    this.buildPads();
    this.buildCombined();
    this.buildOwnPads();
    this.setPadStates(this.padStates);
    this.refreshTalking();
    this.layout();
  }

  buildPlayers() {
    const cfg = this.cfg;
    const e = this.playersEl;
    e.hasContent = this.players.length > 0 && (this.shared || cfg.solo);
    const grid = el('div', 'hud-players' + (cfg.vertical ? ' vertical' : ''));
    this.chips = [];
    for (const p of this.players) {
      const control = p.inControl && this.exclusive;
      const chip = el('div', 'hud-chip' + (control ? ' control' : ''));
      chip.style.opacity = this.exclusive && !p.inControl ? '0.7' : '';
      const a = avatar(34, 2);
      a.set(p.avatarUrl || '', p.name || '');
      a.el.hidden = !cfg.avatars;
      if (cfg.avatars) a.plate(p.plate || '');
      const column = el('div', 'hud-chip-text');
      const name = plateName(el('div', 'hud-chip-name', playerName(p)), p.plate || '');
      name.hidden = !cfg.names;
      const tags = el('div', 'hud-chip-tags');
      if (p.player > 0) tags.append(el('span', 'hud-tag-player', `P${p.player}`));
      if (p.host) tags.append(el('span', 'hud-tag-host', 'HOST'));
      if (p.supporter) tags.append(el('span', 'hud-tag-supporter', '♥'));
      if (p.live) tags.append(el('span', 'hud-tag-live', 'LIVE'));
      // We are live and this player asked to be left out of streams: not in ours
      if (this.meLive && p.noStreams && !p.you) tags.append(el('span', 'hud-tag-muted hud-tag-out', 'NOT IN STREAM'));
      // Taking turns: the clock of whose turn it is, and who comes next (turns.js turnTags())
      const t = this.turns;
      let turnTag = null;
      if (t && t.holder === p.slot) {
        turnTag = el('span', 'hud-tag-turn' + (t.tone ? ' ' + t.tone : ''), t.text);
        tags.append(turnTag);
      }
      if (t && t.next === p.slot) tags.append(el('span', 'hud-tag-next' + (t.soon ? ' soon' : ''), 'NEXT'));
      if (turnTag) this.turnTag = turnTag;
      if (this.shared && (p.watching !== undefined ? p.watching : !p.canControl)) tags.append(el('span', 'hud-tag-watching', 'WATCHING'));
      if (p.muted || p.silenced) tags.append(el('span', 'hud-tag-muted', 'MUTED'));
      const b = battery();
      b.set(p.battery, cfg.battery);
      tags.append(b.el);
      column.append(name, tags);
      chip.append(a.el, column, el('div', 'hud-chip-end'));
      grid.append(chip);
      this.chips.push({ slot: p.slot, avatar: a, name, control });
    }
    e.holder.replaceChildren(grid);
  }

  buildCams() {
    const cfg = this.cfg;
    const e = this.camsEl;
    let cams = this.camPlayers;
    e.hasContent = cams.length > 0;
    // Only the webcam of who is talking (cams_speaker)
    if (cfg.cams_speaker && cams.length > 1 && !this.editing) {
      this.followSpeaker();
      cams = cams.filter((p) => p.slot === this.speaker);
    }
    const row = el('div', 'hud-cams');
    this.camTiles = [];
    // In arrange mode without a webcam running: a stand-in to place
    const list = cams.length > 0 ? cams : (this.editing ? [{ slot: -1, name: 'Webcam' }] : []);
    for (const p of list) {
      const tile = el('div', 'hud-cam');
      const img = document.createElement('img');
      img.alt = '';
      img.dataset.slot = String(p.slot);
      const url = this.camUrls.get(p.slot);
      if (url) img.src = url;
      tile.append(img);
      const label = el('div', 'hud-cam-name', p.name || '');
      label.hidden = !cfg.names;
      tile.append(label);
      row.append(tile);
      this.camTiles.push({ slot: p.slot, tile });
    }
    e.holder.replaceChildren(row);
  }

  /** A controller with the player's name below it. */
  padColumn(key, name, labelClass, dim, player, shape = '') {
    const column = el('div', 'hud-pad');
    const view = this.padViewFor(player, shape);
    view.el.style.opacity = dim ? '0.55' : '';
    this.padViews.set(key, view);
    const label = el('div', 'hud-pad-name ' + labelClass, name);
    label.hidden = !this.cfg.names;
    column.append(view.el, label);
    return column;
  }

  buildPads() {
    const e = this.padsEl;
    // Nobody to draw a controller of who has none
    const players = this.players.filter(hasPad);
    e.hasContent = players.length > 0;
    e.available = !this.cfg.pads_separate;
    const row = el('div', 'hud-pads');
    if (e.available) {
      for (const p of players) {
        const control = p.inControl && this.exclusive;
        row.append(this.padColumn(String(p.slot), playerName(p), control ? 'control' : '', this.exclusive && !p.inControl, p));
      }
    }
    e.holder.replaceChildren(row);
  }

  buildCombined() {
    const e = this.combinedEl;
    e.hasContent = this.players.length > 0;
    // The controller the console gets, in the host's look
    // The console's own controller (a DualSense, a DualShock 4); a computer's game gets the host's
    e.holder.replaceChildren(this.padColumn('combined', 'Console', 'console', false, this.players.find((p) => p.host) || null, this.consoleShape));
  }

  /** Each player's controller by itself, with a place and a size of its own. */
  buildOwnPads() {
    const wanted = this.cfg.pads_separate ? this.players.filter(hasPad) : [];
    const slots = new Set(wanted.map((p) => p.slot));
    for (const [slot, e] of this.ownPads) {
      if (slots.has(slot)) continue;
      e.outer.remove();
      this.elements.delete(e.key);
      this.ownPads.delete(slot);
    }
    for (const p of wanted) {
      let e = this.ownPads.get(p.slot);
      if (!e) {
        e = this.element('pad' + p.slot, playerName(p), 'pads_show');
        this.ownPads.set(p.slot, e);
      }
      e.title = playerName(p);
      e.titleEl.textContent = e.title;
      e.hasContent = true;
      const control = p.inControl && this.exclusive;
      e.holder.replaceChildren(this.padColumn(String(p.slot), e.title, control ? 'control' : '', this.exclusive && !p.inControl, p));
    }
  }

  refreshTalking() {
    const lights = !!this.cfg.talking;
    for (const chip of this.chips || []) {
      const talking = lights && this.talking.has(chip.slot);
      chip.avatar.ring(talking ? 'var(--hud-green)' : '');
      chip.name.classList.toggle('talking', talking);
      chip.name.classList.toggle('control', !talking && this.plain && chip.control);
    }
    for (const cam of this.camTiles || []) cam.tile.classList.toggle('talking', lights && this.talking.has(cam.slot));
  }

  // ------------------------------------------------------------ places and sizes

  place(e) {
    const W = this.root.clientWidth;
    const H = this.root.clientHeight;
    const cfg = this.cfg;
    e.x = e.dragX >= 0 ? e.dragX : Math.round((cfg[e.key + '_x'] || 0) * Math.max(0, W - e.w - 24) + 12);
    e.y = e.dragY >= 0 ? e.dragY : Math.round((cfg[e.key + '_y'] || 0) * Math.max(0, H - e.h - 24) + 12);
    // The apps' controller on the screen: a piece at the left that reaches down to its D-pad goes beside it
    const d = this.touchMode ? this.dpad : null;
    if (d && e.dragX < 0 && e.x < d.right && e.y + e.h > d.top && e.x + e.w / 2 < W / 2) {
      e.x = Math.round(Math.min(d.right + 8, Math.max(12, W - e.w - 12)));
    }
    e.outer.style.left = e.x + 'px';
    e.outer.style.top = e.y + 'px';
    // Its switches: above the frame, or below it where there is no room above;
    // starting at the left edge, or ending at the right one near the right border
    if (this.editing) {
      const toolsWidth = e.tools.offsetWidth;
      e.tools.classList.toggle('below', e.y < 44);
      e.tools.classList.toggle('from-right', e.x + toolsWidth > W - 12);
    }
  }

  layout() {
    const cfg = this.cfg;
    for (const e of this.elements.values()) {
      const on = !!cfg[e.showKey];
      // With the apps' controller on the screen (ctHud.insets) the controllers step aside: no corner is free
      // for them there, and one's own buttons on the screen light up as they are pressed
      const aside = this.touchMode && /^(pads|combined|pad\d+)$/.test(e.key);
      const wanted = e.available && on && e.hasContent && !aside;
      const visible = e.available && (this.editing || wanted);
      e.outer.hidden = !visible;
      if (!visible) continue;
      const size = this.sizeOf(e);
      e.holder.style.transform = `scale(${size})`;
      e.w = Math.max(this.editing ? 150 : 1, e.holder.offsetWidth * size);
      e.h = Math.max(this.editing ? 60 : 1, e.holder.offsetHeight * size);
      e.outer.style.width = e.w + 'px';
      e.outer.style.height = e.h + 'px';
      e.outer.style.opacity = String(this.editing ? (on ? 1 : 0.4) : (cfg.opacity || 100) / 100);
      e.toggle.textContent = on ? 'Hide' : 'Show';
      this.place(e);
    }
    this.placeNotes();
  }

  /** The chat's notes sit low, above whatever is shown down there where they are (everybody's controllers, say). */
  placeNotes() {
    const W = this.root.clientWidth;
    const H = this.root.clientHeight;
    const style = getComputedStyle(this.notes);
    const w = this.notes.offsetWidth || Math.min(460, W * 0.45);
    const centred = style.transform && style.transform !== 'none';
    const from = centred ? (W - w) / 2 : 18;
    let top = H;
    for (const e of this.elements.values()) {
      if (e.outer.hidden || !e.w) continue;
      const overlaps = e.x < from + w && e.x + e.w > from;
      if (overlaps && e.y + e.h > H * 0.6) top = Math.min(top, e.y);
    }
    this.notes.style.bottom = `${top < H ? Math.max(18, H - top + 8) : 18}px`;
  }

  // ------------------------------------------------------------ notes

  /** "Pixel joined", "Pixel left": at the top, for a few seconds. */
  toast(text, joined) {
    const t = el('div', 'hud-toast' + (joined ? ' joined' : ''));
    t.append(el('span', 'hud-toast-dot'), el('span', '', text));
    this.toasts.append(t);
    setTimeout(() => t.remove(), 4400);
  }

  /**
   * A new chat message, bottom left, for a few seconds.
   * @param {{slot: number, name: string, text: string, embed: object|null}} message
   */
  chatMessage(message) {
    if (!this.cfg.chat || this.chatOpen || this.editing) return;
    const player = this.players.find((p) => p.slot === message.slot);
    let text = message.text || '';
    if (!text && message.embed) text = message.embed.title || message.embed.url || '';
    const name = message.name || `Player ${message.slot + 1}`;
    const note = el('div', 'hud-note');
    const a = avatar(24, 0);
    a.set(player ? (player.avatarUrl || '') : '', name);
    const body = el('div', 'hud-note-text');
    body.append(el('b', '', name), '  ' + text + (message.embed ? '  🔗' : ''));
    note.append(a.el, body);
    this.notes.append(note);
    while (this.notes.children.length > 4) this.notes.firstElementChild.remove();
    setTimeout(() => note.remove(), 7700);
  }

  /**
   * Somebody's emote, ours too ({slot, id, pack, index}): at their name and over the picture; not
   * while arranging. @returns {{pack: object, emote: object}|null} what it is, null for one not known here
   */
  emote(e) {
    if (this.editing) return null;
    return this.emoteLayer.add(e);
  }

  /** The controller's emote wheel (controllers.js EmoteCombo.wheel(), with holdName and padKind). */
  setEmoteWheel(w) {
    this.emoteLayer.setWheel(w);
  }

  /** The session is over: nothing is left standing. */
  clear() {
    this.emoteLayer.clear();
    this.entrances.clear();
    this.players = [];
    this.shared = false;
    this.exclusive = false;
    this.known = null;
    this.knownReady = false;
    this.talking = new Set();
    this.padStates = {};
    this.camUrls.clear();
    this.toasts.replaceChildren();
    this.notes.replaceChildren();
    if (this.editing) this.setEditing(false);
    this.rebuild();
  }
}
