// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The look of the stream scenes and alerts, as the desktop app cleans and resolves it
// (gui/src/scenepacks.cpp: Roles, DefaultColors, AlertStyle, SkinStyle, TypefaceStyle,
// ResolvedAlertStyle): the app's own look exactly, and a look pack's where one is installed.
// What a look leaves out, or sets to something not known, stays the app's own. No DOM.

export const ROLES = ['ground', 'groundDeep', 'groundRaised', 'panel', 'shade', 'ink', 'inkSoft', 'body', 'lilac', 'soft',
  'dim', 'label', 'brandText', 'accent', 'accentDeep', 'accent2', 'gradA', 'gradB', 'highlight', 'highlightText'];

/** The app's own look, as the scenes were drawn before looks existed. */
export const DEFAULT_COLORS = {
  ground: '#0c0a1d', groundDeep: '#0a0918', groundRaised: '#0f0c22', panel: '#15122b', shade: '#080614', ink: '#f3f1ff',
  inkSoft: '#e7e4fa', body: '#cfc9ec', lilac: '#ddd0ff', soft: '#b9b4d6', dim: '#8f8aad', label: '#a9b0ff',
  brandText: '#cdb6ff', accent: '#8c52ff', accentDeep: '#7a3cf5', accent2: '#f0469b', gradA: '#a77bff', gradB: '#f0469b',
  highlight: '#00f2ff', highlightText: '#b8f9ff',
};

export const ALERT_SOUNDS = ['follow', 'subscribe', 'resub', 'giftsubs', 'bits', 'raid', 'channelpoints', 'hypetrain', 'poll',
  'prediction', 'goal', 'charity', 'shoutout', 'adbreak', 'chat'];
export const ALERT_ENTRANCES = ['slide', 'pop', 'drop', 'rise', 'zoom', 'swing', 'flicker', 'glitch', 'wipe', 'typewriter',
  'unroll', 'stamp', 'flip', 'assemble', 'mist'];
export const ALERT_PARTICLES = ['sparkles', 'stars', 'snow', 'petals', 'embers', 'bubbles', 'pixels', 'sparks', 'confetti',
  'notes', 'leaves', 'raindrops', 'bats', 'glints', 'bolts', 'none'];
export const ALERT_KINDS = ['follow', 'sub', 'resub', 'gift', 'bits', 'raid', 'points', 'hype', 'poll', 'prediction', 'goal',
  'charity', 'shoutout', 'ad'];
export const SKIN_LAYOUTS = ['card', 'banner', 'plaque', 'badge', 'screen'];

const MAX_SKIN_FRAME_SIDE = 2560;
const FACE_ADVANCES = 224;
const ICON_MOTIONS = ['none', 'spin', 'bob', 'pulse', 'swing', 'flicker'];
const DECOR_MOTIONS = ['none', 'spin', 'sway', 'bob', 'flicker', 'pulse', 'flash', 'drift', 'swing'];
const ANCHORS = ['top-left', 'top', 'top-right', 'left', 'right', 'bottom-left', 'bottom', 'bottom-right', 'center', 'behind'];
const BARS = ['line', 'thick', 'dots', 'segments', 'none'];
const BACKDROPS = ['none', 'vignette', 'rays', 'flash', 'fog', 'scanlines', 'spotlight', 'glow'];

const isObject = (v) => !!v && typeof v === 'object' && !Array.isArray(v);
const obj = (v) => (isObject(v) ? v : {});
export const isColor = (v) => typeof v === 'string' && /^#[0-9a-fA-F]{6}$/.test(v);
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const boolOr = (v, def) => (typeof v === 'boolean' ? v : def);

function num(o, key, def, lo, hi) {
  const v = o[key];
  return typeof v === 'number' && Number.isFinite(v) ? clamp(v, lo, hi) : def;
}
function choice(o, key, known, def) {
  const v = o[key];
  return known.includes(v) ? v : def;
}
/** A skin's colour: "#rrggbb", or one of the look's roles by name; anything else `def`. */
function skinColor(v, def = '') {
  if (isColor(v)) return v.toLowerCase();
  if (typeof v === 'string' && ROLES.includes(v)) return v;
  return def;
}
function insets(v, def, high) {
  let four = [def, def, def, def];
  if (typeof v === 'number') four = [v, v, v, v];
  else if (Array.isArray(v) && v.length === 4 && v.every((x) => typeof x === 'number')) four = v.map((x) => Math.trunc(x));
  return four.map((x) => clamp(Math.trunc(x), 0, high));
}
function kindList(v) {
  const out = [];
  for (const k of Array.isArray(v) ? v : []) if (ALERT_KINDS.includes(k) && !out.includes(k)) out.push(k);
  return out;
}
function line(v, most) {
  return String(typeof v === 'string' ? v : '').replace(/[\p{Cc}\p{Cf}]/gu, ' ').replace(/\s+/g, ' ').trim().slice(0, most);
}

function textStyle(v, defCase, defTracking, defWeight, gradient) {
  const o = obj(v);
  const t = {
    case: choice(o, 'case', ['upper', 'lower', 'none'], defCase),
    tracking: num(o, 'tracking', defTracking, -2, 12),
    weight: Math.round(num(o, 'weight', defWeight, 100, 900)),
    size: num(o, 'size', 1, 0.7, 1.6),
    italic: boolOr(o.italic, false),
    color: skinColor(o.color),
  };
  const outline = obj(o.outline);
  t.outline = { color: skinColor(outline.color, '#000000'), width: num(outline, 'width', 0, 0, 6) };
  const shadow = obj(o.shadow);
  t.shadow = { color: skinColor(shadow.color, '#000000'), alpha: num(shadow, 'alpha', 0, 0, 1), x: num(shadow, 'x', 0, -20, 20),
    y: num(shadow, 'y', 2, -20, 20), blur: num(shadow, 'blur', 4, 0, 24) };
  const glow = obj(o.glow);
  t.glow = { color: skinColor(glow.color, 'accent'), blur: num(glow, 'blur', 0, 0, 32) };
  if (gradient) {
    const g = Array.isArray(o.gradient) ? o.gradient : [];
    const a = g.length === 2 ? skinColor(g[0]) : '';
    const b = g.length === 2 ? skinColor(g[1]) : '';
    t.gradient = a && b ? [a, b] : [];
  }
  return t;
}

/** The look's face on the scenes' headings (scenepacks::TypefaceStyle). */
export function typefaceStyle(typeface) {
  const o = obj(typeface);
  return {
    given: isObject(typeface) && boolOr(o.given, true),
    scenes: boolOr(o.scenes, false),
    case: choice(o, 'case', ['upper', 'lower', 'none'], 'none'),
    tracking: num(o, 'tracking', 0, -2, 12),
    size: num(o, 'size', 1, 0.8, 1.25),
    weight: Math.round(num(o, 'weight', 700, 100, 900)),
  };
}

/** How a look draws the alert card itself (scenepacks::SkinStyle). */
export function skinStyle(skin) {
  const o = obj(skin);
  const s = {};
  s.given = isObject(skin) && boolOr(o.given, true);
  s.layout = choice(o, 'layout', SKIN_LAYOUTS, 'plaque');
  const frame = obj(o.frame);
  s.frame = { slice: insets(frame.slice, 48, MAX_SKIN_FRAME_SIDE / 2), pad: insets(frame.pad, 36, 240),
    scale: num(frame, 'scale', 0.5, 0.25, 1), edges: choice(frame, 'edges', ['stretch', 'round'], 'stretch') };
  const texture = obj(o.texture);
  const textureScale = num(texture, 'scale', 0, 0, 1);
  s.texture = { opacity: num(texture, 'opacity', 0.35, 0, 1), scale: textureScale > 0 ? Math.max(textureScale, 0.25) : 0 };
  const font = obj(o.font);
  const given = Array.isArray(font.advances) ? font.advances : [];
  const advances = given.length === FACE_ADVANCES ? given.map((v) => clamp(Number(v) || 0, 0, 3000)) : [];
  s.font = { label: boolOr(font.label, true), name: boolOr(font.name, true), message: boolOr(font.message, false), advances };
  s.label = textStyle(o.label, 'upper', 4, 800, false);
  s.name = textStyle(o.name, 'none', -1, 800, true);
  s.message = textStyle(o.message, 'none', 0, 600, false);
  const icon = obj(o.icon);
  s.icon = { size: num(icon, 'size', 1, 0.5, 1.6), motion: choice(icon, 'motion', ICON_MOTIONS, 'none'), period: num(icon, 'period', 2, 0.3, 20) };
  const bar = obj(o.bar);
  s.bar = { style: choice(bar, 'style', BARS, 'line'), radius: num(bar, 'radius', 99, 0, 99) };
  const decor = [];
  for (const v of Array.isArray(o.decor) ? o.decor : []) {
    const d = obj(v);
    let file = typeof d.file === 'string' ? d.file : '';
    if (file.endsWith('.png')) file = file.slice(0, -4);
    if (!/^skin-decor-[1-8]$/.test(file) || decor.length >= 8) continue;
    decor.push({ file, anchor: choice(d, 'anchor', ANCHORS, 'top-left'), x: num(d, 'x', 0, -1000, 1000), y: num(d, 'y', 0, -1000, 1000),
      w: num(d, 'w', 120, 4, 1600), rotate: num(d, 'rotate', 0, -360, 360), layer: choice(d, 'layer', ['front', 'back'], 'front'),
      motion: choice(d, 'motion', DECOR_MOTIONS, 'none'), period: num(d, 'period', 4, 0.3, 20), phase: num(d, 'phase', 0, 0, 1),
      kinds: kindList(d.kinds), reverse: boolOr(d.reverse, false) });
  }
  s.decor = decor;
  const titles = {};
  for (const [k, v] of Object.entries(obj(o.titles))) {
    const t = line(v, 32);
    if (ALERT_KINDS.includes(k) && t) titles[k] = t;
  }
  s.titles = titles;
  const backdrop = obj(o.backdrop);
  s.backdrop = { type: choice(backdrop, 'type', BACKDROPS, 'none'), color: skinColor(backdrop.color, 'accent'),
    strength: num(backdrop, 'strength', 0.6, 0, 1), kinds: kindList(backdrop.kinds) };
  const big = obj(o.big);
  s.big = { kinds: kindList(big.kinds), scale: num(big, 'scale', 1.15, 1, 1.5) };
  const chip = obj(o.chip);
  s.chip = { color: skinColor(chip.color), text: skinColor(chip.text) };
  s.margin = { top: num(obj(o.margin), 'top', 0, 0, 200) };
  const scan = obj(o.screen).scanlines;
  s.screen = { scanlines: typeof scan === 'boolean' ? scan : 'auto' };
  return s;
}

/** How cards come, go and what flies around them (scenepacks::AlertStyle). */
export function alertStyle(alerts) {
  const o = obj(alerts);
  const style = {};
  style.entrance = ALERT_ENTRANCES.includes(o.entrance) ? o.entrance : ALERT_ENTRANCES[0];
  style.particles = ALERT_PARTICLES.includes(o.particles) ? o.particles : ALERT_PARTICLES[0];
  const colors = [];
  for (const c of Array.isArray(o.particleColors) ? o.particleColors : []) if (isColor(c) && colors.length < 4) colors.push(c.toLowerCase());
  style.particleColors = colors;
  style.glow = num(o, 'glow', 0.5, 0, 1);
  style.speed = num(o, 'speed', 1, 0.6, 1.6);
  style.shake = boolOr(o.shake, false);
  const kinds = {};
  for (const [k, three] of Object.entries(obj(o.kinds))) {
    if (!ALERT_KINDS.includes(k) || !Array.isArray(three) || three.length !== 3 || !three.every(isColor)) continue;
    kinds[k] = three.map((c) => c.toLowerCase());
  }
  style.kinds = kinds;
  style.skin = skinStyle(o.skin);
  return style;
}

function channel(hex, i) {
  return parseInt(hex.slice(1 + i * 2, 3 + i * 2), 16) / 255;
}
function contrast(a, b) {
  const lum = (c) => {
    const lin = (v) => (v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4);
    return 0.2126 * lin(channel(c, 0)) + 0.7152 * lin(channel(c, 1)) + 0.0722 * lin(channel(c, 2));
  };
  const x = lum(a);
  const y = lum(b);
  return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
}
/** Text that reads on `ground`: white or the dark ink, whichever has more contrast, at least 4.5:1 (else black or white). */
export function readable(ground, dark) {
  const white = contrast(ground, '#ffffff');
  const ink = contrast(ground, dark);
  if (Math.max(white, ink) >= 4.5) return white >= ink ? '#ffffff' : dark;
  return contrast(ground, '#000000') > white ? '#000000' : '#ffffff';
}
/** Between two colours "#rrggbb": t = 0 the first, 1 the second (QColor::name: lower case). */
export function mix(a, b, t) {
  const hex = (i) => {
    const v = Math.round((channel(a, i) + (channel(b, i) - channel(a, i)) * t) * 255);
    return clamp(v, 0, 255).toString(16).padStart(2, '0');
  };
  return `#${hex(0)}${hex(1)}${hex(2)}`;
}

/**
 * The alerts' style with the look's colours put in (scenepacks::ResolvedAlertStyle): `look` is an
 * installed look ({id, version, colors, alerts, skinFiles}) or null for the app's own.
 */
export function resolvedAlertStyle(look) {
  const on = !!look;
  const style = alertStyle(on ? look.alerts : null);
  style.look = on;
  const r = on ? Object.assign({}, DEFAULT_COLORS, obj(look.colors)) : DEFAULT_COLORS;
  const role = (name) => r[name] || '';
  let card;
  if (on) {
    const panel = role('panel');
    card = {
      panel, bubble: mix(panel, role('accent'), 0.2), bubbleTint: mix(panel, '#f5b942', 0.14), faceA: mix(panel, role('accent'), 0.36),
      faceB: mix(panel, role('accent'), 0.04), emblemA: mix(panel, role('ink'), 0.05), ink: role('ink'), letter: role('inkSoft'),
      body: role('body'), soft: role('soft'), moreInk: role('inkSoft'), shade: role('shade'),
      frame: [role('highlight'), role('accent'), role('accent2'), role('gradA')], timebar: [role('highlight'), role('accent'), role('accent2')],
      grad: [role('gradA'), role('gradB')], times: role('accent2'), ring: role('gradA'), timesInk: readable(role('accent2'), role('shade')),
    };
  } else {
    card = {
      panel: '#120f27', bubble: '#2a2350', bubbleTint: '#3a2f2a', faceA: '#3a2a7a', faceB: '#1a1436', emblemA: '#1d1838',
      ink: '#f3f1ff', letter: '#efe7ff', body: '#cfc9ec', soft: '#b9b4d6', moreInk: '#e7e4fa', shade: '#080614',
      frame: ['#00f2ff', '#8c52ff', '#f0469b', '#f5b942'], timebar: ['#00f2ff', '#8c52ff', '#f0469b'], grad: ['#a77bff', '#f0469b'],
      times: '#f0469b', ring: '#a77bff', timesInk: '#ffffff',
    };
  }
  style.card = card;
  if (style.particleColors.length === 0) {
    style.particleColors = on ? [role('accent'), role('accent2'), role('highlight'), role('gradA')]
      : ['#ffd6e8', '#b8f9ff', '#efe7ff', '#fde4a8'];
  }
  const skin = style.skin;
  const color = (v) => (ROLES.includes(v) ? r[v] : v);
  for (const key of ['label', 'name', 'message']) {
    const t = skin[key];
    t.color = color(t.color);
    for (const part of ['outline', 'shadow', 'glow']) t[part].color = color(t[part].color);
    if (t.gradient) t.gradient = t.gradient.map(color);
  }
  skin.backdrop.color = color(skin.backdrop.color);
  const chipGround = skin.chip.color ? color(skin.chip.color) : card.times;
  skin.chip = { color: chipGround, text: skin.chip.text ? color(skin.chip.text) : (on ? readable(chipGround, role('shade')) : '#ffffff') };
  const files = on ? obj(look.skinFiles) : {};
  const decorFiles = obj(files.decor);
  skin.decor = skin.decor.filter((d) => isObject(decorFiles[d.file])).map((d) => {
    const f = decorFiles[d.file];
    return Object.assign(d, { ratio: Number(f.w) > 0 ? Number(f.h) / Number(f.w) : 1 });
  });
  const has = { frame: 'frame' in files, medal: 'medal' in files };
  if (files.texture) {
    const size = Array.isArray(files.textureSize) ? files.textureSize : [];
    has.texture = { name: String(files.texture).split('/').pop(), w: size[0] | 0, h: size[1] | 0 };
  }
  has.icons = Object.keys(obj(files.icons));
  const decorSizes = {};
  for (const [k, v] of Object.entries(decorFiles)) decorSizes[k] = { w: obj(v).w, h: obj(v).h };
  has.decor = decorSizes;
  has.font = 'font' in files;
  skin.files = has;
  const anyFile = has.frame || has.medal || 'texture' in has || has.icons.length > 0 || Object.keys(decorSizes).length > 0 || has.font;
  skin.on = on && (skin.given || anyFile);
  skin.v = on ? `${look.id}-${look.version}` : '';
  style.skin = skin;
  return style;
}
