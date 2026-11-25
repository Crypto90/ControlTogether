// Twitch alerts for OBS: the card of the app's stream alerts (qml/scenes/StreamAlert.qml),
// one at a time, with its sound. The data comes from the app (LiveAlerts) as server-sent
// events. Names and messages come from viewers: they only ever go in as text.
//
// A look dresses the alerts (docs/stream-scenes.md, "Alerts in a look"): the data's `style`
// has the card's colours and how cards come and go and what flies around them. How they move
// is /alertmotion.js (qml/scenes/AlertMotion.js), the very script the app's own stream moves
// its cards with, so that both look and move the same.
'use strict';
/* global card, inMs, outMs, mainText, textLength, typedText, still, shakes, shake, halo, particleCount,
   particleShape, particleColor, particle, tint, seg, skinLayout, skinMoves, fitScale, skinTop, motion, backdrop, burstDot, block,
   blockCount */

const stage = document.getElementById('stage');
const SVG = 'http://www.w3.org/2000/svg';
/** How the cards look and move now (LiveAlerts style): the look's, or the app's own. */
let style = {};
let styleKey = null;
/** The card up: {a, data, wrap, body, shade, layer, parts, halo, ghosts, scan, edge, phase ('in' or 'out'), at, since}. */
let shown = null;
/** The next one, once the card up has gone. */
let pending = null;
let raf = 0;
/** The last alert whose sound played. */
let heard = null;

function fit() {
  const scale = Math.min(window.innerWidth / 1920, window.innerHeight / 1080);
  stage.style.transform = `scale(${scale})`;
}
window.addEventListener('resize', fit);
fit();

function el(tag, cls, text) {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined && text !== null) e.textContent = String(text);
  return e;
}

function rgba(hex, a) {
  const n = parseInt(hex.slice(1), 16);
  return `rgba(${n >> 16}, ${(n >> 8) & 255}, ${n & 255}, ${a})`;
}

/** The card's colours by what they colour (LiveAlerts style.card), as --a-<name> and --a-<name>-rgb. */
const CARD_COLORS = {
  panel: 'panel', bubble: 'bubble', bubbleTint: 'bubble-tint', faceA: 'face-a', faceB: 'face-b', emblemA: 'emblem-a',
  ink: 'ink', letter: 'letter', body: 'body', soft: 'soft', moreInk: 'more-ink', shade: 'shade', times: 'times', timesInk: 'times-ink', ring: 'ring',
  frame: 'frame', timebar: 'timebar', grad: 'grad',
};

/** The style into the page (only #rrggbb); true when it changed. */
function applyStyle(next) {
  const s = next && typeof next === 'object' ? next : {};
  const key = JSON.stringify(s);
  if (key === styleKey) return false;
  styleKey = key;
  style = s;
  const colors = s.card || {};
  const root = document.documentElement.style;
  const put = (name, c) => {
    if (typeof c !== 'string' || !/^#[0-9a-fA-F]{6}$/.test(c)) {
      root.removeProperty(`--a-${name}`);
      root.removeProperty(`--a-${name}-rgb`);
      return;
    }
    root.setProperty(`--a-${name}`, c);
    root.setProperty(`--a-${name}-rgb`, [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)).join(','));
  };
  // A skin's font, for the alerts only, from the overlay server
  const skin = s.skin || {};
  let face = document.getElementById('skin-font');
  if (skin.on && skin.fontUrl) {
    if (!face) {
      face = document.createElement('style');
      face.id = 'skin-font';
      document.head.append(face);
    }
    face.textContent = `@font-face { font-family: "PSRPT Skin"; src: url("${skin.fontUrl}"); }`;
  } else if (face) {
    face.remove();
  }
  for (const [role, name] of Object.entries(CARD_COLORS)) {
    if (['frame', 'timebar', 'grad'].includes(role)) {
      const list = Array.isArray(colors[role]) ? colors[role] : [];
      for (let i = 0; i < 4; i++) put(`${name}-${i}`, list[i]);
    } else {
      put(name, colors[role]);
    }
  }
  return true;
}

/** One of the app's icons: as it is without a look; with one in `tint`'s colours (top to bottom). */
function icon(name, size, tint) {
  if (style.look && tint) {
    const t = el('div', 'tinted');
    t.style.width = t.style.height = `${size}px`;
    t.style.maskImage = t.style.webkitMaskImage = `url("/twitch/${name}.svg")`;
    t.style.backgroundImage = `linear-gradient(180deg, ${tint[0]}, ${tint[1]})`;
    return t;
  }
  const i = el('img');
  i.src = `/twitch/${name}.svg`;
  i.alt = '';
  i.width = size;
  i.height = size;
  return i;
}

/** Between two colours: t = 0 the first, 1 the second. */
function mix(a, b, t) {
  const x = parseInt(a.slice(1), 16), y = parseInt(b.slice(1), 16);
  const c = (s) => Math.round(((x >> s) & 255) * (1 - t) + ((y >> s) & 255) * t);
  return `rgb(${c(16)}, ${c(8)}, ${c(0)})`;
}

/** Who it is about: the viewer's initial with the emblem as a badge, the emblem, or the hype level. */
function face(a) {
  const c1 = a.color || '#8c52ff';
  const c2 = a.color2 || '#f0469b';
  const box = el('div', 'face');
  const ring = el('div', 'ring');
  ring.style.backgroundImage = `linear-gradient(180deg, ${c1}, ${c2})`;
  const inside = el('div', 'inside ' + (a.face || 'initial'));
  if (a.face === 'emblem') {
    inside.append(icon(a.icon, 104, [c1, c2]));
  } else if (a.face === 'level') {
    inside.append(el('div', 'lvl', 'LEVEL'), el('div', 'lvln', a.level || 1));
  } else {
    inside.append(document.createTextNode(a.initial || '?'));
  }
  ring.append(inside);
  box.append(ring);
  if ((a.face || 'initial') === 'initial') {
    const badge = el('div', 'badge' + (a.icon === 'star-badge' ? ' star' : ''));
    if (a.icon !== 'star-badge') badge.style.borderColor = c1;
    badge.append(icon(a.icon, a.icon === 'star-badge' ? 84 : 50, [c1, c2]));
    if (a.icon === 'star-badge' && a.count > 0) {
      const n = el('div', 'n', a.count);
      if (a.count > 99) n.style.fontSize = '20px';
      badge.append(n);
    }
    if (a.kind === 'gift' && a.count > 0) badge.append(el('div', 'times', `×${a.count}`));
    box.append(badge);
  }
  return box;
}

/** The "2 more coming up" pill: initials (or emblems) of the next ones. */
function more(data) {
  const box = el('div', 'more');
  const who = el('div', 'heads');
  for (const n of data.next || []) {
    const dot = el('span');
    if (n.face === 'initial') {
      dot.textContent = n.initial || '';
      dot.style.background = rgba(n.color || '#cdb6ff', 0.9);
    } else {
      dot.style.background = 'var(--a-panel)';
      dot.append(icon(n.icon, 20, [n.color || '#cdb6ff', n.color || '#cdb6ff']));
    }
    who.append(dot);
  }
  box.append(who, document.createTextNode(data.waiting === 1 ? '1 more coming up' : `${data.waiting} more coming up`));
  return box;
}

/** The bar that runs down while the alert is up. */
function timeBar(a, data, cls, from, to) {
  const time = el('div', cls);
  const fill = el('div');
  if (from) fill.style.backgroundImage = `linear-gradient(90deg, ${from}, ${to || from})`;
  const seconds = a.seconds || 6;
  // Since the app showed it, also while the card before went
  const spent = Math.min(seconds * 1000, (data.shownMs || 0) + Math.max(0, performance.now() - (data.at === undefined ? performance.now() : data.at)));
  fill.style.width = `${100 - (spent / (seconds * 10))}%`;
  fill.style.transition = `width ${seconds * 1000 - spent}ms linear`;
  time.append(fill);
  // Starts running down once it is on the page
  requestAnimationFrame(() => requestAnimationFrame(() => { fill.style.width = '0%'; }));
  return time;
}

/** The kind's own card of "All alerts": its emblem large on top, then what happened. */
function setCard(a, data) {
  const c1 = a.color || '#8c52ff';
  const ink = a.ink || '#d8c6ff';
  const wrap = el('div', 'alert set');
  const box = el('div', 'setcard');
  box.style.borderColor = rgba(c1, 0.55);
  box.style.backgroundImage = `radial-gradient(360px 220px at 50% 0%, ${rgba(c1, a.kind === 'follow' ? 0.22 : 0.28)}, ${rgba(c1, 0)} 75%)`;
  box.style.boxShadow = `0 0 50px ${rgba(c1, Math.min(1, 0.3 * halo(style.glow).shadow))}, 0 24px 60px rgba(0,0,0,0.5)`;

  const emblem = el('div', 'emblem');
  if (a.kind === 'hype') {
    emblem.append(el('div', 'lvl', 'LEVEL'), el('div', 'lvln', a.level || 1));
    emblem.classList.add('level');
  } else {
    const big = String(a.emblem || '').endsWith('-big');
    emblem.append(icon(a.emblem, big ? 132 : 104, [c1, a.color2 || c1]));
    if (a.kind === 'resub') {
      const share = Math.max(1, Math.min(12, a.bars || 1)) / 12;
      const ring = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
      ring.setAttribute('class', 'ring');
      ring.setAttribute('width', '132');
      ring.setAttribute('height', '132');
      ring.setAttribute('viewBox', '0 0 120 120');
      const c = document.createElementNS(ring.namespaceURI, 'circle');
      for (const [k, v] of [['cx', 60], ['cy', 60], ['r', 54], ['fill', 'none'], ['stroke-width', 7], ['stroke-linecap', 'round'],
        ['stroke-dasharray', `${(339.3 * share).toFixed(1)} 340`], ['transform', 'rotate(-90 60 60)']]) c.setAttribute(k, v);
      c.style.stroke = 'var(--a-ring)';
      ring.append(c);
      emblem.append(ring);
    }
    if ((a.kind === 'sub' || a.kind === 'resub') && a.count > 0) {
      const n = el('div', 'n', a.count);
      n.style.top = a.kind === 'sub' ? '46px' : '47px';
      emblem.append(n);
    }
    if (a.kind === 'gift' && a.count > 0) emblem.append(el('div', 'times', `×${a.count}`));
  }
  box.append(emblem);

  const label = el('div', 'sc-label', a.setLabel || a.label || '');
  label.style.color = ink;
  box.append(label);
  if (a.big) {
    const big = el('div', 'bigrow');
    const u = el('span', 'u', a.bigUnit || '');
    u.style.color = ink;
    big.append(el('span', 'v', a.big), u);
    box.append(big);
  } else if (a.kind !== 'hype') {
    const title = el('div', 'sc-who' + (a.titleGradient ? ' gradient' : ''), a.title || a.name || '');
    if ((a.title || a.name || '').length > 18 && !a.titleGradient) title.classList.add('long');
    box.append(title);
  }
  if (a.stat) {
    const row = el('div', 'statrow');
    const v = el('span', 'v', a.stat);
    v.style.color = mix(c1, '#ffffff', 0.35);
    const u = el('span', 'u', a.statUnit || '');
    u.style.color = ink;
    row.append(v, u);
    box.append(row);
  }
  if (typeof a.segments === 'number') {
    const steps = el('div', 'sc-steps');
    const level = a.level || 1;
    const first = Math.max(1, level - 2);
    for (let i = 0; i < 5; i++) {
      const step = first + i;
      const fill = step <= level ? 1 : (step === level + 1 ? a.segments : 0);
      const s = el('span');
      const from = mix('#f0469b', '#f5a35a', Math.min(1, i * 0.22));
      const to = mix('#f36a86', '#f5a35a', Math.min(1, (i + 1) * 0.22));
      if (fill >= 1) s.style.backgroundImage = `linear-gradient(90deg, ${from}, ${to})`;
      else if (fill > 0) s.style.backgroundImage = `linear-gradient(90deg, ${from} ${Math.round(fill * 100)}%, rgba(255,255,255,0.10) ${Math.round(fill * 100)}%)`;
      steps.append(s);
    }
    box.append(steps);
  }
  if (!a.stat && a.detail) box.append(el('div', 'sc-line' + (['bits', 'points', 'hype'].includes(a.kind) ? ' strong' : '') + (a.kind === 'bits' ? ' bits' : ''), a.detail));
  if (a.note) box.append(el('div', 'sc-note', a.note));
  box.append(timeBar(a, data, 'cardbar', a.bar1 || c1, a.bar2 || c1));
  wrap.append(box);
  if (data.waiting > 0) wrap.append(more(data));
  return wrap;
}

// ------------------------------------------------------------------ a look's skin

/** A picture of the card: the app's icon, or the look's own from this server. */
function srcOf(src) {
  const skin = style.skin || {};
  return src.startsWith('skin:') ? `${skin.base || '/alerts/skin/'}${src.slice(5)}?v=${encodeURIComponent(skin.v || '')}` : `/twitch/${src.slice(4)}.svg`;
}

function place(e, it) {
  e.style.left = `${it.x}px`;
  e.style.top = `${it.y}px`;
  e.style.width = `${it.w}px`;
  e.style.height = `${it.h}px`;
  return e;
}

/** A text of the skin: its effects (outline, glow, shadow) under it, its fill on top. */
function skinText(it) {
  const m = Math.ceil(Math.max(it.outline ? it.outline.width : 0, it.glow ? it.glow.blur : 0,
    it.shadow ? it.shadow.blur + Math.max(Math.abs(it.shadow.x), Math.abs(it.shadow.y)) : 0)) + 2;
  const box = place(el('div', 'st'), { x: it.x - m, y: it.y - m, w: it.w + 2 * m, h: it.h + 2 * m });
  const family = it.font === 'skin' ? '"PSRPT Skin", "Plus Jakarta Sans", sans-serif' : '"Plus Jakarta Sans", system-ui, sans-serif';
  const set = (e) => {
    const st = e.style;
    st.padding = `${m}px`;
    st.fontFamily = family;
    st.fontSize = `${it.s}px`;
    st.lineHeight = `${it.lh}px`;
    st.fontWeight = String(it.weight);
    st.letterSpacing = `${it.tracking}px`;
    st.textAlign = it.align;
    st.fontStyle = it.italic ? 'italic' : 'normal';
    if (it.lines > 1) {
      e.classList.add('wrap');
      st.webkitLineClamp = String(it.lines);
    }
    // An amount is never cut (it was made to fit)
    if (it.number) e.classList.add('number');
    e.textContent = it.text;
    return e;
  };
  const shadows = [];
  if (it.outline) {
    for (let k = 0; k < 16; k++) {
      const ang = (k * Math.PI) / 8;
      shadows.push(`${(Math.cos(ang) * it.outline.width).toFixed(2)}px ${(Math.sin(ang) * it.outline.width).toFixed(2)}px 0 ${it.outline.color}`);
    }
  }
  if (it.glow) shadows.push(`0 0 ${it.glow.blur}px ${it.glow.color}`, `0 0 ${it.glow.blur / 2}px ${it.glow.color}`);
  if (it.shadow) shadows.push(`${it.shadow.x}px ${it.shadow.y}px ${it.shadow.blur}px ${rgba(it.shadow.color, it.shadow.alpha)}`);
  const layers = [];
  if (shadows.length) {
    const under = set(el('div', 'stl'));
    under.style.color = 'transparent';
    under.style.textShadow = shadows.join(', ');
    layers.push(under);
  }
  const over = set(el('div', 'stl'));
  if (it.grad) {
    over.style.backgroundImage = `linear-gradient(90deg, ${it.grad[0]}, ${it.grad[1]})`;
    over.style.webkitBackgroundClip = 'text';
    over.style.backgroundClip = 'text';
    over.style.color = 'transparent';
  } else {
    over.style.color = rgba(it.color, it.a);
  }
  layers.push(over);
  box.append(...layers);
  return { box, layers };
}

/** A bar of the skin: how long the alert stays, as a line, a thick one, dots or segments. */
function skinBar(it) {
  const box = place(el('div', 'sbar'), it);
  const parts = [];
  const r = Math.min(it.r, it.h / 2);
  if (it.style === 'dots' || it.style === 'segments') {
    const n = it.style === 'dots' ? 12 : 10;
    const gap = it.style === 'dots' ? (it.w - n * it.h) / (n - 1) : 6;
    const pw = it.style === 'dots' ? it.h : (it.w - gap * (n - 1)) / n;
    for (let i = 0; i < n; i++) {
      const p = el('div');
      p.style.cssText = `position:absolute;left:${i * (pw + gap)}px;top:0;width:${pw}px;height:${it.h}px;border-radius:${it.style === 'dots' ? it.h / 2 : r}px;`;
      p.dataset.on = mix(it.c1, it.c2, i / (n - 1));
      box.append(p);
      parts.push(p);
    }
  } else {
    box.style.borderRadius = `${r}px`;
    box.style.background = 'rgba(255,255,255,0.08)';
    const f = el('div');
    f.style.cssText = `height:100%;border-radius:${r}px;background-image:linear-gradient(90deg, ${it.c1}, ${it.c2});`;
    box.append(f);
    parts.push(f);
  }
  return { box, parts, style: it.style };
}

/** The card as the look's skin draws it (skinLayout() of alertmotion.js). */
function skinElement(a, data) {
  const lay = skinLayout(a, style, data.waiting || 0, data.next || []);
  const wrap = el('div', 'alert skin');
  wrap.style.left = `${(1920 - lay.w) / 2}px`;
  // A skin may ask for room above the card (margin.top)
  wrap.style.top = `${skinTop(style)}px`;
  wrap.style.width = `${lay.w}px`;
  wrap.style.height = `${lay.h}px`;
  wrap.append(place(el('div', 'skinbox'), { x: 0, y: 0, w: lay.w, h: lay.h }));
  const dyn = { main: [], imgs: [], bars: [], lay };
  for (const it of lay.items) {
    let e;
    if (it.t === 'box') {
      e = place(el('div', 'sb'), it);
      e.style.borderRadius = `${it.r}px`;
      if (it.grad) {
        e.style.backgroundImage = `linear-gradient(${it.grad.dir === 'h' ? '90deg' : '180deg'}, ${it.grad.stops.map((g) => `${rgba(g[1], g[2] * it.a)} ${g[0] * 100}%`).join(', ')})`;
      } else {
        e.style.background = rgba(it.fill, it.a);
      }
      if (it.sw) e.style.border = `${it.sw}px solid ${rgba(it.stroke, it.sa)}`;
      if (it.shadow) e.style.boxShadow = `0 ${it.shadow.y}px ${it.shadow.blur}px ${rgba(it.shadow.color, it.shadow.a)}`;
    } else if (it.t === 'glow') {
      e = place(el('div', 'sb'), it);
      e.style.backgroundImage = `radial-gradient(closest-side, ${rgba(it.color, it.a)}, ${rgba(it.color, 0)} 70%)`;
    } else if (it.t === 'nine') {
      e = place(el('div', 'sb nine'), it);
      const [t, r, b, l] = it.slice;
      e.style.borderWidth = `${t * it.scale}px ${r * it.scale}px ${b * it.scale}px ${l * it.scale}px`;
      e.style.borderImage = `url("${srcOf(it.src)}") ${t} ${r} ${b} ${l} fill ${it.edges === 'round' ? 'round' : 'stretch'}`;
    } else if (it.t === 'tile') {
      e = place(el('div', 'sb'), it);
      e.style.backgroundImage = `url("${srcOf(it.src)}")`;
      e.style.backgroundSize = `${it.tw}px ${it.th}px`;
      e.style.opacity = String(it.a);
      e.style.borderRadius = `${it.r}px`;
    } else if (it.t === 'img' && it.tint) {
      // An app's icon in the kind's colours of the look
      e = place(el('div', 'si tinted'), it);
      e.style.maskImage = e.style.webkitMaskImage = `url("${srcOf(it.src)}")`;
      e.style.backgroundImage = `linear-gradient(180deg, ${it.tint[0]}, ${it.tint[1]})`;
      e.style.transformOrigin = it.origin === 'top' ? '50% 0' : '50% 50%';
      dyn.imgs.push({ e, it });
    } else if (it.t === 'img') {
      e = place(el('img', 'si'), it);
      e.src = srcOf(it.src);
      e.alt = '';
      e.style.transformOrigin = it.origin === 'top' ? '50% 0' : '50% 50%';
      dyn.imgs.push({ e, it });
    } else if (it.t === 'text') {
      const t = skinText(it);
      e = t.box;
      if (it.main) dyn.main.push({ it, layers: t.layers });
    } else if (it.t === 'path') {
      e = document.createElementNS(SVG, 'svg');
      e.setAttribute('class', 'sp');
      e.style.left = `${it.x}px`;
      e.style.top = `${it.y}px`;
      const path = document.createElementNS(SVG, 'path');
      path.setAttribute('d', it.d);
      path.setAttribute('fill', it.fill);
      path.setAttribute('fill-opacity', String(it.a));
      path.setAttribute('transform', `scale(${it.scale})`);
      e.append(path);
    } else if (it.t === 'bar') {
      const b = skinBar(it);
      e = b.box;
      dyn.bars.push(b);
    } else if (it.t === 'lines') {
      e = place(el('div', 'sb'), it);
      e.style.backgroundImage = `repeating-linear-gradient(180deg, ${rgba(it.color, it.a)} 0 1px, transparent 1px ${it.gap}px)`;
    }
    if (e) wrap.append(e);
  }
  wrap.dyn = dyn;
  return wrap;
}

/** A backdrop behind the card for its kind (the skin's `backdrop`), drawn once; step() moves it. */
function backdropElement(a) {
  const skin = style.skin || {};
  const b = skin.backdrop || {};
  const box = el('div', 'skin-back');
  if (!skin.on || !b.type || b.type === 'none' || (b.kinds && b.kinds.length && b.kinds.indexOf(a.kind) < 0)) return box;
  const c = b.color || '#8c52ff';
  const k = b.strength === undefined ? 0.6 : b.strength;
  box.dataset.type = b.type;
  if (b.type === 'vignette') {
    box.style.backgroundImage = `radial-gradient(1382px 778px at 50% 50%, ${rgba(c, 0)} 50%, ${rgba(c, 0.75 * k)} 100%)`;
  } else if (b.type === 'glow') {
    box.style.backgroundImage = `radial-gradient(900px 420px at 50% 300px, ${rgba(c, 0.5 * k)}, ${rgba(c, 0)} 100%)`;
  } else if (b.type === 'spotlight') {
    box.style.backgroundImage = `radial-gradient(760px 480px at 50% 300px, ${rgba(c, 0.14 * k)} 0%, ${rgba('#000000', 0)} 55%, ${rgba('#000000', 0.62 * k)} 100%)`;
  } else if (b.type === 'scanlines') {
    box.style.backgroundImage = `repeating-linear-gradient(180deg, ${rgba('#000000', 0.28 * k)} 0 1px, transparent 1px 4px)`;
    const roll = el('div', 'roll');
    roll.style.backgroundImage = `linear-gradient(180deg, ${rgba(c, 0)}, ${rgba(c, 0.1 * k)}, ${rgba(c, 0)})`;
    box.append(roll);
  } else if (b.type === 'flash') {
    box.style.background = mix(c, '#ffffff', 0.55);
  } else if (b.type === 'rays') {
    const svg = document.createElementNS(SVG, 'svg');
    svg.setAttribute('width', '1920');
    svg.setAttribute('height', '1080');
    // In the frame's own coordinates, the whole picture turned about its middle (step())
    svg.setAttribute('class', 'rays');
    svg.innerHTML = `<defs><radialGradient id="rayfade" gradientUnits="userSpaceOnUse" cx="960" cy="300" r="1400"><stop offset="0" stop-color="${c}" stop-opacity="${0.34 * k}"/><stop offset="1" stop-color="${c}" stop-opacity="0"/></radialGradient></defs>`;
    for (let i = 0; i < 16; i++) {
      const p = document.createElementNS(SVG, 'path');
      const a0 = (i * 22.5 - 3.5) * Math.PI / 180, a1 = (i * 22.5 + 3.5) * Math.PI / 180;
      p.setAttribute('d', `M960 300 L${(960 + 1400 * Math.cos(a0)).toFixed(1)} ${(300 + 1400 * Math.sin(a0)).toFixed(1)} L${(960 + 1400 * Math.cos(a1)).toFixed(1)} ${(300 + 1400 * Math.sin(a1)).toFixed(1)} Z`);
      p.setAttribute('fill', 'url(#rayfade)');
      svg.append(p);
    }
    box.append(svg);
  } else if (b.type === 'fog') {
    for (let i = 0; i < 3; i++) {
      const f = el('div', 'fog');
      f.style.backgroundImage = `radial-gradient(closest-side, ${rgba(c, 0.38 * k)}, ${rgba(c, 0)} 100%)`;
      box.append(f);
    }
  }
  return box;
}

function cardElement(a, data) {
  if (style.skin && style.skin.on) return skinElement(a, data);
  if (!a.wide) return setCard(a, data);
  const c1 = a.color || '#8c52ff';
  const c2 = a.color2 || '#f0469b';
  const ink = a.ink || '#d8c6ff';
  const wrap = el('div', 'alert');
  const frame = el('div', 'frame');
  frame.style.boxShadow = `0 0 60px ${rgba(c1, Math.min(1, 0.45 * halo(style.glow).shadow))}, 0 30px 80px rgba(0,0,0,0.55)`;
  const inner = el('div', 'inner');
  inner.style.backgroundImage = `radial-gradient(700px 300px at 18% 0%, ${rgba(c1, 0.30)}, ${rgba(c1, 0)} 70%), radial-gradient(600px 260px at 100% 100%, ${rgba(c2, 0.18)}, ${rgba(c2, 0)} 70%)`;
  inner.append(el('div', 'rings'));

  const top = el('div', 'top');
  const words = el('div', 'words');
  const labelRow = el('div', 'labelrow');
  const kind = el('div', 'kind', a.label || '');
  kind.style.color = ink;
  labelRow.append(kind);
  if (a.chip) {
    const chip = el('div', 'chiprow', a.chip);
    chip.style.background = rgba(c1, 0.22);
    chip.style.border = `1px solid ${rgba(c1, 0.6)}`;
    labelRow.append(chip);
  }
  words.append(labelRow);

  if (a.big) {
    const big = el('div', 'big');
    const u = el('div', 'u', a.bigUnit || '');
    u.style.color = ink;
    big.append(el('div', 'v', a.big), u);
    words.append(big);
  } else {
    const title = el('div', 'title' + (a.titleGradient ? ' gradient' : ''), a.title || a.name || '');
    if ((a.title || '').length > 28) title.classList.add('long');
    words.append(title);
  }

  const detailRow = el('div', 'detailrow');
  if (a.stat) {
    const v = el('div', 'stat', a.stat);
    v.style.color = mix(c1, '#ffffff', 0.35);
    const u = el('div', 'statunit', a.statUnit || '');
    u.style.color = ink;
    detailRow.append(v, u);
  } else if (a.detail) {
    detailRow.append(el('div', 'detail' + (a.bars > 0 ? ' short' : ''), a.detail));
  }
  if (a.bars > 0) {
    const bars = el('div', 'bars');
    for (let i = 0; i < 12; i++) {
      const b = el('span');
      if (i < a.bars) b.style.background = mix('#c4a6ff', '#f0469b', i / 12);
      bars.append(b);
    }
    detailRow.append(bars);
  }
  if (typeof a.progress === 'number' && a.progress >= 0) {
    const p = el('div', 'prog');
    const f = el('div');
    f.style.width = `${Math.max(6, Math.round(a.progress * 100))}%`;
    f.style.backgroundImage = `linear-gradient(90deg, ${c1}, ${c2})`;
    p.append(f);
    detailRow.append(p);
  }
  if (detailRow.childNodes.length) words.append(detailRow);
  if (typeof a.segments === 'number') {
    const steps = el('div', 'steps');
    const level = a.level || 1;
    const first = Math.max(1, level - 2);
    for (let i = 0; i < 5; i++) {
      const step = first + i;
      const fill = step <= level ? 1 : (step === level + 1 ? a.segments : 0);
      const s = el('span');
      const from = mix('#f0469b', '#f5a35a', Math.min(1, i * 0.22));
      const to = mix('#f36a86', '#f5a35a', Math.min(1, (i + 1) * 0.22));
      if (fill >= 1) s.style.backgroundImage = `linear-gradient(90deg, ${from}, ${to})`;
      else if (fill > 0) s.style.backgroundImage = `linear-gradient(90deg, ${from} ${Math.round(fill * 100)}%, rgba(255,255,255,0.10) ${Math.round(fill * 100)}%)`;
      steps.append(s);
    }
    words.append(steps);
  }
  if (a.note) words.append(el('div', 'note', a.note));
  top.append(face(a), words);
  inner.append(top);

  if (a.message) {
    const say = el('div', 'say' + (a.messageTint ? ' tint' : ''));
    say.append(el('div', 'tip'), el('div', 'text', a.message));
    inner.append(say);
  }

  inner.append(timeBar(a, data, 'timebar'));

  frame.append(inner);
  wrap.append(frame);
  if (data.waiting > 0) wrap.append(more(data));
  return wrap;
}

// ------------------------------------------------------------------ coming and going

/** What flies around the card: the look's particles, each an SVG of its shape's layers. */
function particles(layer) {
  const kind = style.particles || 'sparkles';
  const colors = Array.isArray(style.particleColors) && style.particleColors.length ? style.particleColors : ['#ffffff'];
  const parts = [];
  layer.replaceChildren();
  for (let i = 0; i < particleCount(kind); i++) {
    const svg = document.createElementNS(SVG, 'svg');
    svg.setAttribute('class', 'pt');
    svg.setAttribute('width', '100');
    svg.setAttribute('height', '100');
    svg.setAttribute('viewBox', '-50 -50 100 100');
    svg.setAttribute('aria-hidden', 'true');
    const color = particleColor(kind, i, colors);
    const paths = [];
    for (const l of particleShape(kind, i).layers) {
      const path = document.createElementNS(SVG, 'path');
      path.setAttribute('d', l.d);
      path.setAttribute('fill', tint(color, l.tone));
      path.setAttribute('fill-opacity', String(l.a));
      if (l.rule === 'evenodd') path.setAttribute('fill-rule', 'evenodd');
      svg.append(path);
      paths.push({ el: path, frame: l.frame });
    }
    layer.append(svg);
    parts.push({ svg, paths, frame: -1 });
  }
  return { kind, parts };
}

/** The card's own extras: the wide halo, the glitch's two ghosts and its bar (drawn by the app: no viewer text). */
function extras(s) {
  s.body = s.wrap.firstElementChild;
  s.halo = el('div', 'halo');
  s.ghosts = [el('div', 'ghost'), el('div', 'ghost')];
  s.scan = el('div', 'scan');
  s.wrap.prepend(s.halo, s.ghosts[0], s.ghosts[1]);
  s.wrap.append(s.scan);
  s.dyn = s.wrap.dyn || null;
  s.title = s.dyn ? null : s.wrap.querySelector(s.a.big ? '.big .v, .bigrow .v' : '.title, .sc-who');
  s.text = s.dyn ? ((s.dyn.main[0] && s.dyn.main[0].it.text) || '') : mainText(s.a);
  s.radius = s.dyn ? s.dyn.lay.radius : (s.a.wide ? 44 : 30);
  s.typed = null;
  s.boxKey = '';
}

function come(data) {
  const a = data.current;
  const s = { a, data, phase: 'in', at: performance.now(), since: performance.now() };
  s.shade = el('div', 'shade');
  s.layer = el('div', 'particles');
  s.wrap = cardElement(a, data);
  s.edge = el('div', 'edge');
  s.back = backdropElement(a);
  // The entrances' own things outside the card: an unrolling scroll's rods, a stamp's dust, the blocks
  s.rods = [el('div', 'rod'), el('div', 'rod')];
  s.dust = el('div', 'dust');
  for (let i = 0; i < 14; i++) s.dust.append(el('div'));
  s.blocks = el('div', 'blocks');
  for (let i = 0; i < blockCount(); i++) s.blocks.append(el('div'));
  stage.replaceChildren(s.back, s.shade, s.layer, s.wrap, s.edge, s.rods[0], s.rods[1], s.dust, s.blocks);
  extras(s);
  s.particles = particles(s.layer);
  shown = s;
  frame();
}

/** The same alert anew (more waiting, a new look): the card again, where it is in its coming. */
function refresh(s, data, restyled) {
  s.data = data;
  s.a = data.current;
  const wrap = cardElement(s.a, data);
  s.wrap.replaceWith(wrap);
  s.wrap = wrap;
  extras(s);
  if (restyled) {
    s.particles = particles(s.layer);
    const back = backdropElement(s.a);
    s.back.replaceWith(back);
    s.back = back;
  }
  frame();
}

function leave() {
  shown.phase = 'out';
  shown.at = performance.now();
  frame();
}

/** Where the card rests and how large it is, for the particles and the extras. */
function boxOf(s) {
  return { x: s.wrap.offsetLeft, y: s.wrap.offsetTop, w: s.wrap.offsetWidth, h: s.body.offsetHeight };
}

function frame() {
  if (raf) return;
  raf = requestAnimationFrame(step);
}

function step() {
  raf = 0;
  const s = shown;
  if (!s) return;
  const now = performance.now();
  const entrance = style.entrance || 'slide';
  const speed = style.speed || 1;
  const ms = now - s.at;
  const out = s.phase === 'out';
  if (out && ms >= outMs(entrance, speed)) {
    shown = null;
    stage.replaceChildren();
    if (pending) {
      const next = pending;
      pending = null;
      come(next);
    }
    return;
  }
  const box = boxOf(s);
  const len = textLength(s.text);
  const c = card(entrance, ms, out, speed, len);
  // The big ones shake once they are there, if the look wants it
  if (!out && style.shake && shakes(s.a)) {
    const k = shake(ms - inMs(entrance, speed, len), speed);
    c.x += k.x;
    c.r += k.r;
  }

  const w = s.wrap.style;
  const big = s.dyn ? fitScale(style, s.a, box.h) : 1;
  w.opacity = String(c.o);
  w.transformOrigin = `${box.w / 2}px ${c.oy * box.h}px`;
  // In order (the last first): bigger for the big kinds, from its top edge; then the entrance
  w.transform = `translate(${c.x}px, ${c.y}px) perspective(1024px) rotateY(${c.rotY}deg) rotate(${c.r}deg) scale(${c.s * c.sx}, ${c.s * c.sy})`
    + (big !== 1 ? ` translate(0px, ${-c.oy * box.h}px) scale(${big}) translate(0px, ${c.oy * box.h}px)` : '');
  w.filter = c.blur > 0.3 ? `blur(${c.blur.toFixed(2)}px)` : '';
  const m = 80;
  const from = -m + c.clipL * (box.w + 2 * m);
  const to = -m + c.clipR * (box.w + 2 * m);
  const ctop = c.clipT * box.h, cbottom = c.clipB * box.h;
  const vertical = c.clipT > 0 || c.clipB < 1;
  w.clipPath = c.clipL > 0 || c.clipR < 1 || vertical
    ? `inset(${vertical ? ctop : -300}px ${c.clipL > 0 || c.clipR < 1 ? box.w - to : -300}px ${vertical ? box.h - cbottom : -300}px ${c.clipL > 0 || c.clipR < 1 ? from : -300}px)` : '';
  // An unrolling scroll's two rods at its edges
  for (let i = 0; i < 2; i++) {
    const r = s.rods[i].style;
    r.opacity = String(c.rods);
    if (c.rods > 0) {
      r.left = `${box.x - 14}px`;
      r.width = `${box.w + 28}px`;
      r.top = `${box.y + (i === 0 ? ctop - 6 : cbottom - 4)}px`;
    }
  }
  // A stamp's dust where it lands
  s.dust.style.display = c.burst >= 0 ? '' : 'none';
  if (c.burst >= 0) {
    for (let i = 0; i < 14; i++) {
      const d = burstDot(i, c.burst, box.w, box.h);
      const ds = s.dust.children[i].style;
      ds.left = `${box.x + d.x - d.d / 2}px`;
      ds.top = `${box.y + d.y - d.d / 2}px`;
      ds.width = ds.height = `${d.d}px`;
      ds.opacity = String(d.o);
    }
  }
  // The blocks it is built from
  s.blocks.style.display = c.blocks >= 0 ? '' : 'none';
  if (c.blocks >= 0) {
    for (let i = 0; i < blockCount(); i++) {
      const b = block(i, c.blocks, out, box.w, box.h);
      const bs = s.blocks.children[i].style;
      bs.left = `${box.x + b.x}px`;
      bs.top = `${box.y + b.y}px`;
      bs.width = `${b.w}px`;
      bs.height = `${b.h}px`;
      bs.transform = `rotate(${b.r}deg)`;
      bs.opacity = String(b.o);
    }
  }
  s.edge.style.opacity = String(c.edge);
  if (c.edge > 0) {
    s.edge.style.left = `${box.x + (out ? from : to) - 3}px`;
    s.edge.style.top = `${box.y - 14}px`;
    s.edge.style.height = `${box.h + 28}px`;
  }
  s.ghosts[0].style.transform = `translateX(${-c.ghost}px)`;
  s.ghosts[1].style.transform = `translateX(${c.ghost}px)`;
  s.ghosts[0].style.opacity = s.ghosts[1].style.opacity = c.ghost > 0 ? '0.6' : '0';
  s.scan.style.opacity = c.scan >= 0 ? '1' : '0';
  if (c.scan >= 0) s.scan.style.top = `${c.scan * box.h - 4}px`;
  if (s.title) {
    const text = typedText(s.text, c.typed, c.caret);
    if (text !== s.typed) {
      s.typed = text;
      s.title.textContent = text;
    }
  }
  const pms = now - s.since;
  if (s.dyn) {
    // The skin's moving parts: its main line typed, icons and decorations, the bar
    for (const t of s.dyn.main) {
      const text = typedText(t.it.text, c.typed, c.caret);
      if (text !== t.shown) {
        t.shown = text;
        for (const l of t.layers) l.textContent = text;
      }
    }
    for (const g of s.dyn.imgs) {
      const mo = motion(g.it.motion, pms, g.it.period, g.it.phase, g.it.reverse);
      g.e.style.transform = `translate(${mo.x}px, ${mo.y}px) rotate(${(g.it.rotate || 0) + mo.r}deg) scale(${mo.s})`;
      g.e.style.opacity = String(mo.o);
    }
    const seconds = s.a.seconds || 6;
    const left = Math.max(0, 1 - ((s.data.shownMs || 0) + (now - (s.data.at === undefined ? now : s.data.at))) / (seconds * 1000));
    for (const b of s.dyn.bars) {
      const on = out ? 0 : left;
      if (b.style === 'dots' || b.style === 'segments') {
        const n = b.parts.length;
        b.parts.forEach((p, i) => { p.style.background = i < Math.ceil(on * n) ? p.dataset.on : 'rgba(255,255,255,0.1)'; });
      } else {
        b.parts[0].style.width = `${on * 100}%`;
      }
    }
  }

  // The halo and the ghosts are as large as the card; its halo stronger with more glow
  const key = `${box.w}x${box.h}`;
  if (key !== s.boxKey) {
    s.boxKey = key;
    const radius = s.radius;
    for (const g of s.ghosts) {
      g.style.width = `${box.w}px`;
      g.style.height = `${box.h}px`;
      g.style.borderRadius = `${radius}px`;
    }
    s.ghosts[0].style.background = 'rgba(var(--a-frame-0-rgb), 0.85)';
    s.ghosts[1].style.background = 'rgba(var(--a-frame-2-rgb), 0.85)';
    s.scan.style.width = `${box.w}px`;
    s.halo.style.left = '-160px';
    s.halo.style.top = '-140px';
    s.halo.style.width = `${box.w + 320}px`;
    s.halo.style.height = `${box.h + 280}px`;
    s.halo.style.backgroundImage = `radial-gradient(closest-side, ${rgba(s.a.color || '#8c52ff', 0.5 * halo(style.glow).wide)}, ${rgba(s.a.color || '#8c52ff', 0)} 70%)`;
  }

  // What flies around it, fading in and out with it (220 ms, as the sparkles always did)
  const fade = out ? 1 - seg(ms, 0, 220 / speed) : seg(now - s.since, 0, 220 / speed);
  s.shade.style.opacity = String(fade);
  s.layer.style.opacity = String(fade);
  // The backdrop, while the card is up
  const bt = s.back.dataset.type;
  if (bt) {
    const bd = backdrop(bt, pms);
    s.back.style.opacity = String(bt === 'flash' ? fade * bd.flash * 0.55 * ((style.skin.backdrop || {}).strength || 0.6) : fade);
    if (bt === 'rays') s.back.firstChild.style.transform = `rotate(${bd.turn}deg)`;
    if (bt === 'fog') {
      [...s.back.children].forEach((f, i) => {
        f.style.left = `${((i * 760 + bd.fog) % 2660) - 370}px`;
        f.style.top = `${box.y + box.h - 40 + (i % 2) * 70}px`;
      });
    }
    if (bt === 'scanlines') s.back.firstChild.style.top = `${((pms / 1000) * 140) % 1200 - 120}px`;
  }
  // A big card: what flies around it goes around its larger size
  const pbox = big !== 1 ? { x: box.x - (big - 1) * box.w / 2, y: box.y, w: box.w * big, h: box.h * big } : box;
  const kind = s.particles.kind;
  for (let i = 0; i < s.particles.parts.length; i++) {
    const q = particle(kind, i, pms, speed, pbox);
    const p = s.particles.parts[i];
    p.svg.style.transform = `translate(${q.x - 50}px, ${q.y - 50}px) rotate(${q.r}deg) scale(${q.s * q.sx}, ${q.s * q.sy})`;
    p.svg.style.opacity = String(q.o);
    if (q.frame !== p.frame) {
      p.frame = q.frame;
      for (const path of p.paths) {
        if (path.frame >= 0) path.el.style.display = path.frame === q.frame ? '' : 'none';
      }
    }
  }
  // Once nothing moves any more (the app's own sparkles), the page rests until something changes
  if (!out && !(style.skin && style.skin.on) && still(entrance, kind, ms, speed, len)) return;
  frame();
}

/** The data from the app: a new alert comes once the one before has gone; none, the card goes. */
function update(data, restyled) {
  const a = data.current || {};
  if (!a.kind) {
    pending = null;
    if (shown && shown.phase !== 'out') leave();
    return;
  }
  if (shown && shown.a.id === a.id && shown.phase !== 'out') {
    refresh(shown, data, restyled);
    return;
  }
  // Heard at once, as in the app's stream; seen once the card before has gone
  if (a.id !== heard) {
    heard = a.id;
    if (data.volume > 0 && (data.shownMs || 0) < 1500) play(a.kind, data.volume, a.id);
  }
  if (shown) {
    pending = data;
    if (shown.phase !== 'out') leave();
    return;
  }
  come(data);
}

/** A sound of the app at a level 0..100 (the same curve as in the app: half way is a quarter). */
function play(kind, level, tag) {
  const sound = new Audio(`/alerts/sound/${encodeURIComponent(kind)}?v=${encodeURIComponent(tag)}`);
  const v = Math.max(0, Math.min(1, level / 100));
  sound.volume = v * v;
  sound.play().catch(() => {});
}

// Chat sounds the streamer wants on the stream: each new one once, none from before the page came
let chatSounds = null;
function chatSound(data) {
  const n = data.chatSounds || 0;
  if (chatSounds !== null && n > chatSounds && data.chatVolume > 0) play('chat', data.chatVolume, n);
  chatSounds = n;
}

function receive(json) {
  let data;
  try {
    data = JSON.parse(json);
  } catch (e) {
    return; // a broken message: wait for the next
  }
  data.at = performance.now();
  chatSound(data);
  update(data, applyStyle(data.style));
}

fetch('/alerts/data').then((r) => r.text()).then(receive).catch(() => {});
const events = new EventSource('/events?alerts=1');
events.addEventListener('alert', (e) => receive(e.data));
