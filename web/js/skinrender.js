// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins (docs/controller-skins.md): a skin file read and checked, and turned into the
// pictures a controller is stacked from on the game picture, in the page and in the OBS overlay.
// The app does the same in C++ (gui/src/skins.cpp), to the byte: test/web/skinrender.test.mjs and
// test/skins.cpp check both against the same file.
//
// A file is "PSKN", the format (1), an Ed25519 signature with the project's content key, then the
// skin's JSON as Qt's qCompress writes it (its length, big endian, then zlib). The JSON holds, for
// each controller shape (ds the PS5 one, ds4 the PS4 one, xb the Xbox one), the drawing as pieces
// of SVG: what lies behind the shell (back), the controller at rest (front), what lies over
// everything (top), each control pressed (press), the stick caps (caps, capsOn: pressed in), and one
// list of gradients and patterns they share (defs). Only a small part of SVG is allowed: shapes,
// groups, gradients and patterns, a list of attributes, no text, no links, no scripts, no styles.

/** The project's content key for skins (base64url, 32 bytes); empty: this page draws no skins. */
export const SKIN_PUBLIC_KEY = 'kF57pEeza3fAG7yGRxYH6Y5x5u-fBM2wB0jsH2KrLA0';

export const SKIN_FORMAT = 1;
export const SKIN_SHAPES = ['ds', 'ds4', 'xb'];
/** What can be pressed, by its name in a skin (the names of the app's controller state). */
export const SKIN_PRESSABLE = ['l2', 'r2', 'l1', 'r1', 'touchpad', 'share', 'options', 'up', 'down', 'left', 'right',
  'cross', 'circle', 'square', 'triangle', 'home'];
/** A skin travels like a player's picture (coplay's kMaxSkinSize). */
export const MAX_SKIN_FILE = 48 * 1024;
export const MAX_SKIN_BODY = 1024 * 1024;
const HEADER = 4 + 1 + 64;

const ELEMENTS = new Set(['path', 'rect', 'circle', 'ellipse', 'line', 'polyline', 'polygon', 'g',
  'linearGradient', 'radialGradient', 'stop', 'pattern']);
const ATTRIBUTES = new Set(['id', 'd', 'x', 'y', 'x1', 'y1', 'x2', 'y2', 'cx', 'cy', 'r', 'rx', 'ry', 'fx', 'fy', 'width', 'height',
  'points', 'fill', 'fill-opacity', 'fill-rule', 'stroke', 'stroke-width', 'stroke-opacity', 'stroke-linecap', 'stroke-linejoin',
  'stroke-dasharray', 'stroke-dashoffset', 'stroke-miterlimit', 'opacity', 'transform', 'offset', 'stop-color', 'stop-opacity',
  'gradientUnits', 'gradientTransform', 'spreadMethod', 'patternUnits', 'patternContentUnits', 'patternTransform', 'shape-rendering']);
const VALUE = /^[A-Za-z0-9 #().,%-]*$/;
const REF = /url\(#([A-Za-z0-9_]+)\)/g;
const DEF = /^<(linearGradient|radialGradient|pattern) id="([A-Za-z0-9_]+)"/;

const CLOSE = /<\/([A-Za-z]+)>/y;
const OPEN = /<([A-Za-z]+)/y;
const ATTR = /([A-Za-z][A-Za-z0-9-]*)="([^"<>&]*)"/y;

/** '' if a piece of a skin's drawing is only what skins may draw; why not otherwise. */
export function checkFragment(text) {
  if (typeof text !== 'string') return 'not text';
  const open = [];
  let i = 0;
  const n = text.length;
  const at = (re) => {
    re.lastIndex = i;
    return re.exec(text);
  };
  while (i < n) {
    const c = text[i];
    if (c === ' ' || c === '\n' || c === '\t' || c === '\r') {
      i++;
      continue;
    }
    if (c !== '<') return 'text in the drawing';
    const close = at(CLOSE);
    if (close) {
      if (open.pop() !== close[1]) return 'a tag closed out of order';
      i += close[0].length;
      continue;
    }
    const tag = at(OPEN);
    if (!tag || !ELEMENTS.has(tag[1])) return 'an element skins may not have: ' + (tag ? tag[1] : text.slice(i, i + 10));
    i += tag[0].length;
    for (;;) {
      while (i < n && text[i] === ' ') i++;
      if (text.startsWith('/>', i)) {
        i += 2;
        break;
      }
      if (text[i] === '>') {
        open.push(tag[1]);
        i++;
        break;
      }
      const attr = at(ATTR);
      if (!attr) return 'a broken attribute in ' + tag[1];
      if (!ATTRIBUTES.has(attr[1])) return 'an attribute skins may not have: ' + attr[1];
      const value = attr[2];
      if (!VALUE.test(value) || value.replace(REF, '').includes('url(')) return 'a value skins may not have in ' + attr[1];
      i += attr[0].length;
    }
  }
  return open.length ? 'a tag left open' : '';
}

const finite = (v) => typeof v === 'number' && Number.isFinite(v);

/** '' if a skin's JSON is a skin, with nothing but allowed drawing; why not otherwise. */
export function checkSkin(skin) {
  if (!skin || typeof skin !== 'object' || Array.isArray(skin)) return 'not a skin';
  if (skin.format !== SKIN_FORMAT) return 'a skin of another format';
  if (typeof skin.id !== 'string' || !/^[a-z0-9][a-z0-9-]{1,38}[a-z0-9]$/.test(skin.id)) return 'no id';
  if (typeof skin.name !== 'string' || !skin.name || skin.name.length > 40) return 'no name';
  if (!Number.isInteger(skin.version) || skin.version < 1) return 'no version';
  if (typeof skin.press !== 'string' || !/^#[0-9a-fA-F]{6}$/.test(skin.press)) return 'no press colour';
  if (!skin.shapes || typeof skin.shapes !== 'object') return 'no shapes';
  for (const id of SKIN_SHAPES) {
    const sh = skin.shapes[id];
    if (!sh || typeof sh !== 'object') return 'no ' + id + ' shape';
    if (!Array.isArray(sh.vb) || sh.vb.length !== 4 || !sh.vb.every(finite) || sh.vb[2] <= 0 || sh.vb[3] <= 0) return id + ': no view box';
    if (!Array.isArray(sh.defs)) return id + ': no defs';
    for (const def of sh.defs) {
      if (typeof def !== 'string' || !DEF.test(def)) return id + ': a def without an id';
    }
    if (!Array.isArray(sh.caps) || sh.caps.length !== 2 || !Array.isArray(sh.capsOn) || sh.capsOn.length !== 2) return id + ': no stick caps';
    if (!Array.isArray(sh.sticks) || sh.sticks.length !== 2 || !sh.sticks.every((p) => Array.isArray(p) && p.length === 2 && p.every(finite))) return id + ': no sticks';
    if (!finite(sh.travel) || sh.travel < 0 || sh.travel > 100) return id + ': no travel';
    if (!sh.press || typeof sh.press !== 'object' || Array.isArray(sh.press)) return id + ': no presses';
    for (const name of Object.keys(sh.press)) {
      if (!SKIN_PRESSABLE.includes(name)) return id + ': a press of nothing: ' + name;
    }
    const pieces = [sh.back, sh.front, sh.top === undefined ? '' : sh.top, ...sh.defs, ...sh.caps, ...sh.capsOn, ...Object.values(sh.press)];
    for (const piece of pieces) {
      const why = checkFragment(piece);
      if (why) return id + ': ' + why;
    }
  }
  return '';
}

/** The pictures a controller of this shape is stacked from, bottom first, without the empty ones. */
export function spriteNames(skin, shapeId) {
  const sh = skin.shapes[shapeId];
  const p = (name) => 'press.' + name;
  const order = ['back', p('l2'), p('r2'), p('l1'), p('r1'), 'front', p('touchpad'), p('share'), p('options'),
    p('up'), p('down'), p('left'), p('right'), p('cross'), p('circle'), p('square'), p('triangle'), p('home'),
    'cap0', 'cap0on', 'cap1', 'cap1on', 'top'];
  return order.filter((name) => spriteBody(sh, name) !== '');
}

function spriteBody(sh, name) {
  let body;
  if (name === 'back' || name === 'front' || name === 'top') body = sh[name];
  else if (name.startsWith('press.')) body = Object.prototype.hasOwnProperty.call(sh.press, name.slice(6)) ? sh.press[name.slice(6)] : '';
  else if (/^cap[01]$/.test(name)) body = sh.caps[Number(name[3])];
  else if (/^cap[01]on$/.test(name)) body = sh.capsOn[Number(name[3])];
  return typeof body === 'string' ? body : '';
}

/** A number as the app writes it (gui/src/skins.cpp): the shortest that reads back the same. */
function num(v) {
  return String(v);
}

/**
 * One picture of a controller as an SVG document: the piece and only the defs it uses (also
 * through other defs). '' for a picture this shape does not have.
 */
export function spriteSvg(skin, shapeId, name) {
  const sh = skin.shapes[shapeId];
  if (!sh) return '';
  const body = spriteBody(sh, name);
  if (!body) return '';
  const want = new Set();
  for (const m of body.matchAll(REF)) want.add(m[1]);
  const ids = sh.defs.map((def) => DEF.exec(def)[2]);
  // Defs use defs: follow them until nothing more is added
  for (let changed = true; changed;) {
    changed = false;
    sh.defs.forEach((def, k) => {
      if (!want.has(ids[k])) return;
      for (const m of def.matchAll(REF)) {
        if (!want.has(m[1])) {
          want.add(m[1]);
          changed = true;
        }
      }
    });
  }
  const defs = sh.defs.filter((def, k) => want.has(ids[k])).join('');
  return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="' + sh.vb.map(num).join(' ') + '"><defs>' + defs + '</defs>' + body + '</svg>';
}

function fromB64u(text) {
  const b = atob(String(text).replace(/-/g, '+').replace(/_/g, '/'));
  return Uint8Array.from(b, (ch) => ch.charCodeAt(0));
}

/**
 * A skin file read: {skin} if it is the project's and a skin, {error} otherwise.
 * @param {Uint8Array} bytes
 * @param {string} [publicKey] base64url; the project's by default
 */
export async function readSkinFile(bytes, publicKey = SKIN_PUBLIC_KEY) {
  if (!publicKey) return { error: 'this page knows no controller skins' };
  if (!(bytes instanceof Uint8Array) || bytes.length < HEADER + 6 || bytes.length > MAX_SKIN_FILE) return { error: 'this is not a controller skin' };
  if (String.fromCharCode(bytes[0], bytes[1], bytes[2], bytes[3]) !== 'PSKN' || bytes[4] !== SKIN_FORMAT) return { error: 'this is not a controller skin' };
  const body = bytes.subarray(HEADER);
  const length = ((body[0] << 24) >>> 0) + (body[1] << 16) + (body[2] << 8) + body[3];
  if (!length || length > MAX_SKIN_BODY) return { error: 'this is not a controller skin' };
  let key;
  try {
    key = await crypto.subtle.importKey('raw', fromB64u(publicKey), { name: 'Ed25519' }, false, ['verify']);
  } catch (e) {
    return { error: 'this browser cannot check controller skins' };
  }
  const message = new Uint8Array(5 + body.length);
  message.set(bytes.subarray(0, 5), 0);
  message.set(body, 5);
  let good = false;
  try {
    good = await crypto.subtle.verify({ name: 'Ed25519' }, key, bytes.subarray(5, HEADER), message);
  } catch (e) {
    good = false;
  }
  if (!good) return { error: 'this skin was not made by the project' };
  return readSkinBody(bytes);
}

/**
 * A skin file's contents, without checking its signature: only for a file that was checked
 * already, as the phone and TV apps do natively (mobile/core ct_skin_check()) for web views that
 * cannot check Ed25519 themselves.
 */
export async function readSkinBody(bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.length < HEADER + 6 || bytes.length > MAX_SKIN_FILE) return { error: 'this is not a controller skin' };
  const body = bytes.subarray(HEADER);
  const length = ((body[0] << 24) >>> 0) + (body[1] << 16) + (body[2] << 8) + body[3];
  if (!length || length > MAX_SKIN_BODY) return { error: 'this is not a controller skin' };
  let json;
  try {
    const stream = new Blob([body.subarray(4)]).stream().pipeThrough(new DecompressionStream('deflate'));
    const out = new Uint8Array(await new Response(stream).arrayBuffer());
    if (out.length !== length) return { error: 'this skin is damaged' };
    json = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(out));
  } catch (e) {
    return { error: 'this skin is damaged' };
  }
  const why = checkSkin(json);
  return why ? { error: 'this skin is damaged: ' + why } : { skin: json };
}

/** The shape a player's controller is drawn as: their own (PS5, PS4, Xbox), the PS5 one for any other. */
export function shapeForController(kind) {
  // coplay's ControllerKind (protocol.h): 1 DualSense, 2 Xbox, 3 another, 4 DualShock 4
  return kind === 4 ? 'ds4' : kind === 2 ? 'xb' : 'ds';
}
