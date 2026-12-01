// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The screen between being let in and the first picture, as the app's connecting screen
// (gui/src/qml/connect/ConnectScene.qml): the app's ground with two drifting glows and dust, the
// app's icon on the left, the host's console or computer on the right in its light, an arc of
// dots between them that carries pulses across, and below what happens now. The same screen
// while the host's console sleeps or is woken, with the controller only, and when the
// connection is lost. It fades into the game once the first picture is on the screen.
//
// What it shows is worked out by connectPhase() and connectView(), which test/web checks; the
// class draws it. The dots move with requestAnimationFrame while the screen is up and the page
// is seen, everything else with CSS; with less motion wanted, nothing travels and the screen
// only breathes.

const SVGNS = 'http://www.w3.org/2000/svg';
const DOTS = 27;
const BRAND_FROM = [0x8c, 0x52, 0xff];
const CYAN = [0x00, 0xf2, 0xff];
/** What a drawing's width is to its height, until the picture says it itself. */
const ASPECT = { ps5: 512 / 136, ps4: 512 / 86, screen: 4 / 3 };

/** A game shared from a computer with no picture: the host only talks ("Just talk" in the app). */
export function isTalk(stream) {
  return !!stream && stream.source === 1 && !stream.width && !stream.height;
}

/** The drawing of where the host's game comes from: its PS5 or PS4, or a computer's screen. */
export function deviceOf(stream) {
  if (!stream) return 'ps5';
  if (stream.source === 1 || stream.source === 2) return 'screen';
  return stream.ps5 ? 'ps5' : 'ps4';
}

/** The keys of a shortcut, one cap each: "L1+R1+Options", "Ctrl+O", "⌘O". */
export function keysOf(shortcut) {
  if (shortcut === '⌘O') return ['⌘', 'O'];
  return String(shortcut || '').split('+').map((k) => k.trim()).filter((k) => k.length > 0);
}

/** A game's picture from Sony's image server, a little larger, for far behind; '' for anything else. */
export function bigCover(url) {
  if (typeof url !== 'string' || !/^https:\/\/image\.api\.playstation\.com\/[^\s"'<>?]{1,400}(\?w=\d+)?$/.test(url)) return '';
  return `${url.replace(/\?w=\d+$/, '')}?w=480`;
}

/**
 * What the screen shows now: 'failed', 'asleep', 'waking', 'switching', 'controller', 'joining', or
 * '' for nothing. `s`: {failed, stage (the stage is up), talk, asleep, waking, switching (the
 * host's game computer switches between Game Mode and Desktop Mode), picture (this browser shows
 * the picture), pictureSeen (a picture was drawn since joining or waking)}.
 */
export function connectPhase(s) {
  if (s.failed) return 'failed';
  if (!s.stage || s.talk) return '';
  if (s.asleep) return s.waking ? 'waking' : 'asleep';
  if (s.switching) return 'switching';
  if (!s.picture) return 'controller';
  return s.pictureSeen ? '' : 'joining';
}

/** From one phase to the next: 'fade' (into the game), 'hide', 'show' or '' (nothing changes). */
export function connectChange(from, to) {
  if (to) return 'show';
  if (!from) return '';
  return from === 'joining' || from === 'switching' ? 'fade' : 'hide';
}

/**
 * The words and the drawing for a phase, in the app's words. `info`: {host, game, title, cover,
 * stream (its gcSwitching says which way a game computer switches), menuKeys, mayWake,
 * controllerOnly, failure: {title, text}, retry (Join again is there)}.
 */
export function connectView(phase, info = {}) {
  const host = info.host || 'the host';
  const device = deviceOf(info.stream);
  const menu = { keys: keysOf(info.menuKeys || 'Ctrl+O'), label: 'Stream menu' };
  const base = { mode: phase, device, title: '', subtitle: '', steps: [], step: 0, hints: [menu], hostName: '', cover: '', actions: [] };
  switch (phase) {
  case 'joining': {
    const game = info.game || '';
    const title = info.title && info.title !== game ? info.title : '';
    const parts = [game, title].filter((x) => x.length > 0);
    return {
      ...base,
      title: `Joining ${host}’s room`,
      subtitle: parts.length ? parts.join(' · ') : device === 'screen' ? `${host}’s computer` : `${host}’s ${device === 'ps4' ? 'PS4' : 'PS5'}`,
      steps: [`${host} let you in`, 'The picture comes'],
      step: 1,
      hostName: info.host || '',
      cover: bigCover(info.cover),
    };
  }
  case 'asleep':
    return {
      ...base,
      title: 'The console is asleep',
      subtitle: info.mayWake ? `The room stays. To play on, wake the console: ${info.menuKeys || 'Ctrl+O'} opens the stream menu.`
        : 'The room stays. The host can wake the console.',
    };
  case 'waking':
    return {
      ...base,
      title: 'Waking the console…',
      subtitle: 'The room stays while it wakes.',
      steps: ['Waking it', 'Reaching the console', 'Starting the picture'],
    };
  case 'switching': {
    // As the app's switching screen (StreamView.qml): the room stays, the picture comes back
    const way = info.stream ? info.stream.gcSwitching : 0;
    // From 0.9.10: the host's app comes back to its game computer after a drop (proto.js GC_RECONNECTING)
    if (way === 5) {
      return {
        ...base,
        title: 'Reconnecting to the game computer',
        subtitle: 'The host\'s connection to its game computer dropped. You stay in the room: the picture comes back as soon as it answers.',
        steps: ['Reaching it again', 'The picture comes'],
        step: 0,
      };
    }
    return {
      ...base,
      title: way === 1 ? 'Switching to Desktop Mode' : way === 2 ? 'Switching to Game Mode'
        : way === 3 ? 'Choose what to share' : 'Switching modes',
      subtitle: way === 3
        ? 'The game computer is in Desktop Mode and asks on its own screen what to share. Somebody there chooses once; it remembers it.'
        : 'The game computer changes modes. You stay connected: the picture comes back in a moment.',
      steps: ['Switching modes', 'The picture comes'],
      step: 0,
    };
  }
  case 'controller':
    return {
      ...base,
      title: 'Controller only',
      subtitle: info.controllerOnly
        ? 'Controller only: no picture and sound here. Your controller plays along.\nTo get picture and sound: stream menu → Picture and sound.'
        : 'This browser cannot show the picture. Your controller plays along.',
    };
  case 'failed': {
    const failure = info.failure || {};
    return {
      ...base,
      title: failure.title || 'The connection was lost',
      subtitle: failure.text || '',
      hints: [],
      actions: [
        ...(info.retry ? [{ id: 'retry', label: 'Join again', key: 'Enter', primary: true }] : []),
        { id: 'back', label: 'Back', key: info.retry ? 'Esc' : 'Enter', primary: !info.retry },
      ],
    };
  }
  default:
    return base;
  }
}

/** Something is under way, small: five dots from purple to cyan with a light going across (the app's DotPulse). */
export function dotPulse() {
  const dots = document.createElement('span');
  dots.className = 'dot-pulse';
  dots.setAttribute('aria-hidden', 'true');
  for (let i = 0; i < 5; i++) dots.append(document.createElement('i'));
  return dots;
}

function mix(a, b, f) {
  return `rgb(${a.map((v, i) => Math.round(v + (b[i] - v) * f)).join(',')})`;
}

function frac(x) {
  return x - Math.floor(x);
}

function clamp01(x) {
  return Math.max(0, Math.min(1, x));
}

function node(tag, cls = '', text = '') {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text) e.textContent = text;
  return e;
}

function svg(tag, attrs = {}) {
  const e = document.createElementNS(SVGNS, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, String(v));
  return e;
}

function keycap(text, light = false) {
  return node('kbd', light ? 'cn-key light' : 'cn-key', text);
}

/** The screen itself, in an element of the stage. `onAction(id)`: a button of the failed state. */
export class ConnectScreen {
  constructor(root, { onAction = () => {} } = {}) {
    this.root = root;
    this.onAction = onAction;
    this.phase = '';
    this.view = null;
    this.t = 0;
    this.raf = 0;
    this.last = 0;
    this.fadeTimer = 0;
    const query = typeof matchMedia === 'function' ? matchMedia('(prefers-reduced-motion: reduce)') : null;
    this.calm = !!query && query.matches;
    if (query && query.addEventListener) {
      query.addEventListener('change', () => {
        this.calm = query.matches;
        this.root.classList.toggle('calm', this.calm);
        this.run();
      });
    }
    this.build();
    this.root.classList.toggle('calm', this.calm);
    if (typeof ResizeObserver === 'function') new ResizeObserver(() => this.layout()).observe(this.root);
    document.addEventListener('visibilitychange', () => this.run());
  }

  build() {
    const r = this.root;
    r.replaceChildren();
    r.setAttribute('role', 'status');

    // The ground: a friend's game far behind, two glows, dust, darker at the edges
    const back = node('div', 'cn-back');
    this.coverBox = node('div', 'cn-cover');
    this.coverImg = node('img');
    this.coverImg.alt = '';
    this.coverImg.decoding = 'async';
    this.coverImg.addEventListener('load', () => this.coverBox.classList.add('ready'));
    this.coverImg.addEventListener('error', () => this.coverBox.classList.remove('ready'));
    this.coverBox.append(this.coverImg);
    const dust = node('div', 'cn-dust');
    for (let i = 0; i < 48; i++) {
      const d = node('i');
      const rnd = (k) => frac(Math.sin(i * 127.1 + k * 311.7) * 43758.5453);
      d.style.setProperty('--x', `${(rnd(1) * 100).toFixed(2)}%`);
      d.style.setProperty('--y', `${(rnd(2) * 100).toFixed(2)}%`);
      d.style.setProperty('--s', (1 + 1.8 * rnd(4)).toFixed(2));
      d.style.setProperty('--rise', `${(36 + 64 * rnd(3)).toFixed(1)}s`);
      d.style.setProperty('--twinkle', `${(4 + 4 * rnd(6)).toFixed(1)}s`);
      d.style.setProperty('--at', `${(-rnd(2) * 90).toFixed(1)}s`);
      if (rnd(5) > 0.7) d.className = 'lilac';
      dust.append(d);
    }
    back.append(this.coverBox, node('div', 'cn-glow a'), node('div', 'cn-glow b'), node('div', 'cn-glow c'), dust, node('div', 'cn-vignette'));

    // This app, and what it connects to
    this.app = node('div', 'cn-app');
    this.icon = node('img', 'cn-icon');
    this.icon.src = 'img/logo.svg';
    this.icon.alt = '';
    this.app.append(this.icon);
    this.device = node('div', 'cn-device');
    this.disc = node('div', 'cn-disc');
    this.floor = node('div', 'cn-floor');
    this.lit = node('div', 'cn-lit');
    this.picture = node('img', 'cn-picture');
    this.picture.alt = '';
    this.picture.addEventListener('load', () => this.layout());
    this.lit.append(this.picture);
    this.badge = node('div', 'cn-badge');
    this.device.append(this.disc, this.floor, this.lit, this.badge);

    // The line of light: its dots, the pulses' heads, the rings where they arrive, the break
    this.line = svg('svg', { class: 'cn-line', 'aria-hidden': 'true' });
    const defs = svg('defs');
    for (const [id, c] of [['cn-head-a', BRAND_FROM], ['cn-head-b', CYAN]]) {
      const g = svg('radialGradient', { id });
      g.append(svg('stop', { offset: '0', 'stop-color': mix(c, c, 0), 'stop-opacity': '0.85' }),
        svg('stop', { offset: '0.4', 'stop-color': mix(c, c, 0), 'stop-opacity': '0.32' }),
        svg('stop', { offset: '1', 'stop-color': mix(c, c, 0), 'stop-opacity': '0' }));
      defs.append(g);
    }
    this.line.append(defs);
    this.rings = [0, 1].map(() => this.line.appendChild(svg('circle', { class: 'cn-ring', fill: 'none' })));
    this.dots = [];
    const dotsGroup = svg('g', { class: 'cn-dots' });
    for (let i = 0; i < DOTS; i++) {
      const f = i / (DOTS - 1);
      const g = svg('g');
      const dot = svg('circle', { fill: mix(BRAND_FROM, CYAN, f) });
      const core = svg('circle', { fill: '#ffffff', opacity: 0 });
      g.append(dot, core);
      dotsGroup.append(g);
      this.dots.push({ f, g, dot, core, x: 0, y: 0 });
    }
    this.line.append(dotsGroup);
    this.heads = [0, 1].map(() => {
      const g = svg('g', { class: 'cn-head' });
      const a = svg('circle', { fill: 'url(#cn-head-a)' });
      const b = svg('circle', { fill: 'url(#cn-head-b)' });
      g.append(a, b);
      this.line.append(g);
      return { g, a, b };
    });
    this.brokenMark = svg('g', { class: 'cn-broken' });
    this.brokenMark.append(svg('circle', { class: 'cn-broken-disc' }), svg('path', { class: 'cn-broken-x' }));
    this.line.append(this.brokenMark);

    // What happens now
    this.words = node('div', 'cn-words');
    this.titleEl = node('h2', 'cn-title');
    this.subEl = node('p', 'cn-sub');
    this.stepsEl = node('ol', 'cn-steps');
    this.actionsEl = node('div', 'cn-actions');
    this.words.append(this.titleEl, this.subEl, this.stepsEl, this.actionsEl);

    // At the foot: the keys
    this.foot = node('div', 'cn-foot');

    r.append(back, this.line, this.app, this.device, this.words, this.foot);
  }

  /** Shows a view of connectView(); a phase of its own name (or '' to go). */
  set(phase, view) {
    const change = connectChange(this.phase, phase);
    if (change === 'show') this.show(phase, view);
    else if (change === 'fade') this.fade();
    else if (change === 'hide') this.hide();
  }

  get shown() {
    return !this.root.hidden && !this.root.classList.contains('leaving');
  }

  /** The way back when it did not work (its first button), for the keys and a controller. */
  get firstAction() {
    return this.phase === 'failed' ? this.actionsEl.querySelector('button') : null;
  }

  show(phase, view) {
    clearTimeout(this.fadeTimer);
    const key = JSON.stringify(view);
    if (phase === this.phase && key === this.shownKey && !this.root.hidden && !this.root.classList.contains('leaving')) return;
    this.shownKey = key;
    const was = this.phase;
    this.phase = phase;
    this.view = view;
    this.root.classList.remove('leaving');
    this.root.dataset.mode = view.mode;
    this.root.hidden = false;

    // The cover only once it has come, and only Sony's
    if (view.cover && this.coverImg.getAttribute('src') !== view.cover) {
      this.coverBox.classList.remove('ready');
      this.coverImg.src = view.cover;
    } else if (!view.cover) {
      this.coverBox.classList.remove('ready');
      this.coverImg.removeAttribute('src');
    }
    // With the controller only, the controller goes across instead of the app's icon
    const icon = view.mode === 'controller' ? 'img/gamepad.svg' : 'img/logo.svg';
    if (this.icon.getAttribute('src') !== icon) this.icon.src = icon;
    const file = view.device === 'screen' ? 'pc-screen' : `console-${view.device}`;
    if (this.picture.getAttribute('src') !== `img/${file}.svg`) this.picture.src = `img/${file}.svg`;
    this.badge.textContent = view.mode === 'joining' && view.hostName ? view.hostName.trim().charAt(0).toUpperCase() : '';
    this.badge.className = `cn-badge ${view.mode === 'asleep' || view.mode === 'waking' ? 'moon' : this.badge.textContent ? 'host' : ''}`;

    this.titleEl.textContent = view.title;
    this.subEl.textContent = view.subtitle;
    this.subEl.hidden = !view.subtitle;
    this.stepsEl.replaceChildren(...view.steps.map((text, i) => {
      const li = node('li', i < view.step ? 'done' : i === view.step ? 'now' : '');
      li.append(node('span', 'cn-step-dot'), node('span', 'cn-step-text', text));
      return li;
    }));
    this.stepsEl.hidden = !view.steps.length;
    this.actionsEl.replaceChildren(...view.actions.map((a) => {
      const b = node('button', a.primary ? 'cn-action primary' : 'cn-action');
      b.type = 'button';
      b.append(node('span', '', a.label), keycap(a.key, a.primary));
      b.addEventListener('click', () => this.onAction(a.id));
      return b;
    }));
    this.actionsEl.hidden = !view.actions.length;
    this.foot.replaceChildren(...view.hints.map((h) => {
      const row = node('div', 'cn-hint');
      for (const k of h.keys) row.append(keycap(k));
      row.append(node('span', 'cn-hint-text', h.label));
      return row;
    }));
    this.layout();
    this.run();
    if (phase === 'failed' && was !== 'failed' && this.firstAction) this.firstAction.focus({ preventScroll: true });
  }

  /** The first picture is on the screen: into the game, with a slight zoom (a plain fade with less motion). */
  fade() {
    this.phase = '';
    this.shownKey = '';
    if (this.root.hidden) return;
    this.root.classList.add('leaving');
    clearTimeout(this.fadeTimer);
    this.fadeTimer = setTimeout(() => this.hide(), this.calm ? 650 : 520);
  }

  hide() {
    clearTimeout(this.fadeTimer);
    this.phase = '';
    this.shownKey = '';
    this.root.hidden = true;
    this.root.classList.remove('leaving');
    this.run();
  }

  /** Where everything goes, relative to the stage: as the app's scene lays itself out. */
  layout() {
    if (this.root.hidden || !this.view) return;
    const W = this.root.clientWidth;
    const H = this.root.clientHeight;
    if (!W || !H) return;
    // As the app's scene; on a phone held upright the two ends fill its width instead
    const u = W < H ? Math.min(W / 760, H / 540) : Math.min(W / 960, H / 540);
    // Words never get smaller than readable
    const tu = Math.max(u, 0.95);
    const style = this.root.style;
    style.setProperty('--u', `${u}px`);
    style.setProperty('--tu', `${tu}px`);
    style.setProperty('--h', `${H}px`);
    this.u = u;
    const midY = H * 0.36;
    const gap = 236 * u;
    const appSize = 112 * u;
    const appX = W / 2 - gap - appSize / 2;
    this.app.style.left = `${appX}px`;
    this.app.style.top = `${midY - appSize / 2}px`;
    const dw = 250 * u;
    const dh = 150 * u;
    const dcx = W / 2 + gap;
    this.device.style.left = `${dcx - dw / 2}px`;
    this.device.style.top = `${midY - dh / 2}px`;
    // The drawing as it is painted in its box: the line ends where it starts
    const aspect = this.picture.naturalWidth && this.picture.naturalHeight
      ? this.picture.naturalWidth / this.picture.naturalHeight : ASPECT[this.view.device] || 2;
    const pw = Math.min(dw * 0.86, dh * 0.8 * aspect);
    const ph = pw / aspect;
    style.setProperty('--pw', `${pw}px`);
    style.setProperty('--ph', `${ph}px`);
    this.line.setAttribute('viewBox', `0 0 ${W} ${H}`);
    this.line.setAttribute('width', W);
    this.line.setAttribute('height', H);
    const ax = appX + appSize + 22 * u;
    const bx = dcx - pw / 2 - 14 * u;
    const lift = 56 * u;
    this.point = (f) => {
      const cx = (ax + bx) / 2;
      const cy = midY - lift;
      const a = (1 - f) * (1 - f);
      const b = 2 * (1 - f) * f;
      const c = f * f;
      return [a * ax + b * cx + c * bx, a * midY + b * cy + c * midY];
    };
    const broken = this.view.mode === 'failed';
    for (const d of this.dots) {
      [d.x, d.y] = this.point(d.f);
      for (const c of [d.dot, d.core]) {
        c.setAttribute('cx', d.x.toFixed(1));
        c.setAttribute('cy', d.y.toFixed(1));
      }
      d.g.style.display = broken && Math.abs(d.f - 0.5) < 0.09 ? 'none' : '';
    }
    for (const h of this.heads) for (const c of [h.a, h.b]) c.setAttribute('r', (22 * u).toFixed(1));
    for (const ring of this.rings) {
      ring.setAttribute('cx', dcx.toFixed(1));
      ring.setAttribute('cy', midY.toFixed(1));
    }
    const [mx, my] = this.point(0.5);
    const disc = this.brokenMark.firstChild;
    disc.setAttribute('cx', mx.toFixed(1));
    disc.setAttribute('cy', my.toFixed(1));
    disc.setAttribute('r', (17 * u).toFixed(1));
    const x = 4.5 * u;
    this.brokenMark.lastChild.setAttribute('d', `M${mx - x} ${my - x}L${mx + x} ${my + x}M${mx + x} ${my - x}L${mx - x} ${my + x}`);
    // The words under the two ends, never into the keys at the foot
    const footTop = H - Math.max(16, 30 * u) - this.foot.offsetHeight;
    const top = Math.max(midY + dh / 2 + 8 * u, Math.min(H * 0.565, footTop - 16 * tu - this.words.offsetHeight));
    this.words.style.top = `${top}px`;
    this.draw();
  }

  /** The dots, the pulses' heads and the rings, at `t`: what the app's scene draws there. */
  draw() {
    if (!this.view || !this.point) return;
    const mode = this.view.mode;
    const u = this.u;
    const waking = mode === 'waking';
    const pulsing = !this.calm && (mode === 'joining' || mode === 'waking' || mode === 'controller');
    const period = waking ? 2.8 : mode === 'controller' ? 2.4 : 1.6;
    const t = this.t;
    const pulseAt = (k) => frac(t / period + k / 2) * 1.15 - 0.075;
    const p = [pulseAt(0), pulseAt(1)];
    const w = 2 * 0.055 * 0.055;
    for (const d of this.dots) {
      let lit;
      if (mode === 'failed') lit = 0;
      else if (mode === 'asleep') lit = 0.10 + 0.10 * (0.5 + 0.5 * Math.sin(t * 2 * Math.PI / 4.5 - d.f * 3));
      else if (!pulsing) lit = 0.4;
      else lit = Math.min(1, Math.exp(-((d.f - p[0]) ** 2) / w) + Math.exp(-((d.f - p[1]) ** 2) / w)) * (waking ? 0.7 : 1);
      d.dot.setAttribute('r', ((3.4 + 2.6 * lit) * u / 2).toFixed(2));
      d.dot.setAttribute('opacity', mode === 'failed' ? '0.7' : (0.22 + 0.78 * lit).toFixed(3));
      d.core.setAttribute('r', ((3.4 + 2.6 * lit) * u / 2).toFixed(2));
      d.core.setAttribute('opacity', (lit * 0.35 * (0.22 + 0.78 * lit)).toFixed(3));
    }
    this.heads.forEach((h, k) => {
      const f = p[k];
      const on = pulsing && f > 0 && f < 1;
      h.g.style.display = on ? '' : 'none';
      if (!on) return;
      const [x, y] = this.point(clamp01(f));
      h.g.setAttribute('transform', `translate(${x.toFixed(1)} ${y.toFixed(1)})`);
      h.g.setAttribute('opacity', ((waking ? 0.25 : 0.5) * Math.sin(Math.PI * clamp01(f))).toFixed(3));
      h.a.setAttribute('opacity', (1 - f).toFixed(3));
      h.b.setAttribute('opacity', clamp01(f).toFixed(3));
    });
    this.rings.forEach((ring, k) => {
      const age = frac(frac(t / period + k / 2) - 0.9348) / 0.6;
      const on = pulsing && age < 1;
      ring.style.display = on ? '' : 'none';
      if (!on) return;
      ring.setAttribute('r', (250 * u * (0.5 + 0.42 * age) / 2).toFixed(1));
      ring.setAttribute('stroke-width', Math.max(1, 1.3 * u * (1 - age)).toFixed(2));
      ring.setAttribute('stroke-opacity', ((1 - age) * (waking ? 0.10 : 0.18)).toFixed(3));
    });
  }

  /** The dots move while the screen is up, the page is seen and motion is fine; never otherwise. */
  run() {
    const moving = !this.root.hidden && !document.hidden && !this.calm && !!this.view
      && this.view.mode !== 'failed' && !(this.root.closest('[hidden]'));
    if (moving && !this.raf) {
      this.last = 0;
      const step = (now) => {
        this.raf = 0;
        if (this.root.hidden || document.hidden) return;
        if (this.last) this.t += Math.min(0.1, (now - this.last) / 1000);
        this.last = now;
        this.draw();
        this.raf = requestAnimationFrame(step);
      };
      this.raf = requestAnimationFrame(step);
    } else if (!moving && this.raf) {
      cancelAnimationFrame(this.raf);
      this.raf = 0;
      this.draw();
    } else if (!moving) {
      this.draw();
    }
  }
}
