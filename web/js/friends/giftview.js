// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Gifts in the friends panel, as the app draws them (GiftPicture.qml, GiftCard.qml): the picture of
// what a gift is on its design, and the card in a chat (wrapped for whoever gets it until it is
// opened). They are picked, bought and wrapped in the shop (../shopview.js). The rules are gift.js's.
//
// The project's looks server answers the list, a look's preview, a skin's file and peek. In a
// browser the page asks it itself (its origin is allowed there); in the phone and TV apps the app
// asks for it (`fetch` of the panel), as for the friends server.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { readSkinFile } from '../skinrender.js';
import { SkinPadView } from '../skinpad.js';
import { DEFAULT_LOOKS_URL } from '../servers.js';
import { DESIGNS, catalogue, fits, kindOf, idOf, memberOf, memberSign, normalCode, whatOfPeek } from './gift.js';
import { addPlates, drawFrame, nameplateOf } from '../nameplates.js';
import { plateArt } from '../platesart.js';
import { emotePicture, onEmotePacks, wantEmotePack } from '../emotepacks.js';
import { ENTRANCE_SECONDS, entranceFrame } from '../entrancemotion.js';
import { drawEntrance } from '../entrancedraw.js';
import { entranceArt, entranceReady, onEntrances, wantEntrance } from '../entrancefiles.js';
import { plateName } from '../plateview.js';
import { packOf } from '../emotemotion.js';
import { Lanes, whenNear, whileSeen, whileSeenAndHeld } from '../inview.js';

/** The designs' two colours of their words (GiftPicture.qml): a nameplate's picture is drawn in them. */
const DESIGN_WORDS = { winter: ['#9fe1ff', '#d7c8ff'], ginger: ['#fff4e3', '#ffc98f'], neon: ['#59e3ff', '#c08bff'] };
import { parseSets, withSet } from '../skinsets.js';

/** A list is asked again after this long at the latest, and on a new UTC day (GiftSource.stale()). */
const LIST_AGAIN_MS = 6 * 3600 * 1000;
const DAY_MS = 24 * 3600 * 1000;

/** The designs' names, as the app's sheet says them. */
export const DESIGN_NAMES = { winter: 'Winter night', ginger: 'Gingerbread', neon: 'Neon' };

/**
 * The looks server for gifts: the list of what is out, pictures, peek, and marking a gift sent. `fetch` as the panel's
 * (the apps' own, or the browser's).
 */
export class GiftSource {
  constructor(fetchFn = null, url = DEFAULT_LOOKS_URL) {
    this.fetch = fetchFn || ((u, init) => globalThis.fetch(u, init));
    this.url = url;
    this.listed = null;
    this.listing = null;
    /** When the list came (ms), and when asking for it last failed: a list from before today's looks is asked again. */
    this.listedAt = 0;
    this.failedAt = 0;
    this.now = () => Date.now();
    this.pictures = new Map();
    /** Pictures and skins' files, a few at a time, the latest asked first (where one looks now). */
    this.lanes = new Lanes(4);
    this.onChange = null;
  }

  /**
   * Whether the list is worth asking for again: it came before the UTC day began (a look comes out at 00:00 UTC
   * with its skin, nameplate, emotes and entrance, and the phone apps keep this page open for days), or more than
   * six hours ago; not within a minute of a failed try.
   */
  stale() {
    if (!this.listed) return true;
    const now = this.now();
    if (now - this.failedAt < 60 * 1000) return false;
    return now - this.listedAt > LIST_AGAIN_MS || Math.floor(now / DAY_MS) !== Math.floor(this.listedAt / DAY_MS);
  }

  /**
   * {looks, skins, plates, emotes, entrances, next} as the server lists them; {looks: [], skins: []} without an answer.
   * A list from before today is asked again: its callers draw with the new one once it is here.
   */
  list() {
    if (this.listed && !this.stale()) return Promise.resolve(this.listed);
    if (!this.listing) {
      this.listing = (async () => {
        let fresh = null;
        try {
          const r = await this.fetch(`${this.url}?v=1`, { method: 'GET' });
          const a = r.ok ? JSON.parse(await r.text()) : null;
          const arr = (v) => (Array.isArray(v) ? v.filter((x) => x && typeof x === 'object') : []);
          // A matching skin with its set's name, size and Ko-fi item (a set the list does not have is none)
          const sets = a && a.ok ? parseSets(a) : {};
          fresh = a && a.ok ? { looks: arr(a.looks), skins: arr(a.skins).map((s) => withSet(s, sets)), plates: arr(a.plates), emotes: arr(a.emotes),
            entrances: arr(a.entrances), memberships: arr(a.memberships),
            // The next look: its day and hint, nothing that names it (the shop's "Next look")
            next: a.next && typeof a.next === 'object' ? a.next : null } : null;
          // The looks' own nameplates, drawn from these data (nameplates.js)
          if (fresh) addPlates(a.plates);
        } catch (e) {
          fresh = null;
        }
        // No answer: the list from before stays (none: none)
        if (fresh) {
          this.listed = fresh;
          this.listedAt = this.now();
        } else {
          this.failedAt = this.now();
        }
        this.listing = null;
        if (fresh && this.onChange) this.onChange();
        return this.listed || { looks: [], skins: [] };
      })();
    }
    return this.listing;
  }

  /** Everything that can be given, as far as the list is here (the year and any four always). */
  items() {
    return catalogue(this.listed, this.pieces());
  }

  /** A look's own pieces the list names (gift.js catalogue()): the looks' nameplates, the emote packs and the entrances. */
  pieces() {
    const l = this.listed;
    if (!l) return [];
    const str = (v) => (typeof v === 'string' ? v : '');
    return [
      ...(l.plates || []).map((p) => ({ kind: 'plate', id: str(p.id), name: str(p.name), look: str(p.look) })),
      ...(l.emotes || []).map((p) => ({ kind: 'emotes', id: str(p.id), name: str(p.name), look: str(p.look), kofi: str(p.kofi), earned: p.earned === true })),
      ...(l.entrances || []).filter((e) => e && e.id !== 'hello')
        .map((e) => ({ kind: 'entrance', id: str(e.id), name: str(e.name), look: str(e.look), kofi: str(e.kofi), earned: e.earned === true })),
    ];
  }

  /** {fits, holds, used} for a code and the gift picked (gift.js fits(), whatOfPeek()); fits "" without an answer. */
  async peek(code, what) {
    const c = normalCode(code);
    if (!c) return { fits: 'bad' };
    try {
      const r = await this.fetch(this.url, { method: 'POST', body: new URLSearchParams({ v: '1', action: 'peek', code: c }).toString(),
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
      if (r.status === 404) return { fits: 'unknown' };
      if (r.status === 410) return { fits: 'replaced' };
      const a = r.ok ? JSON.parse(await r.text()) : null;
      if (!a || a.ok !== true) return { fits: '' };
      return { fits: fits(what, a), holds: whatOfPeek(a), used: Number.isInteger(a.used) ? a.used : 0 };
    } catch (e) {
      // A server that does not know peek yet, or no answer: the gift goes without the check
      return { fits: '' };
    }
  }

  /**
   * Marks a code sent to a friend as a gift (action gift), so that the friend may keep it with their own
   * e-mail address once they open it (docs/kofi-link.md "Gifts kept"). Nothing to wait for: the same answer
   * whatever it finds, and an older server's 400 changes nothing.
   */
  async mark(code) {
    const c = normalCode(code);
    if (!c) return;
    try {
      await this.fetch(this.url, { method: 'POST', body: new URLSearchParams({ v: '1', action: 'gift', code: c }).toString(),
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
    } catch (e) {
      // No answer: the gift goes all the same, only the friend cannot keep it with an address
    }
  }

  /** The bytes of a look's preview or a skin's file, kept for the page's life; null without them. */
  async bytes(query) {
    if (this.pictures.has(query)) return this.pictures.get(query);
    const p = this.lanes.run(async () => {
      try {
        const r = await this.fetch(`${this.url}?v=1&${query}`, { method: 'GET', binary: true });
        if (!r.ok) return null;
        return new Uint8Array(await r.arrayBuffer());
      } catch (e) {
        return null;
      }
    });
    this.pictures.set(query, p);
    return p;
  }

  /** A look's preview as a blob: address, or "". */
  async preview(id) {
    const key = `preview=${encodeURIComponent(id)}`;
    const b = await this.bytes(key);
    if (!b || b.length < 4 || b[0] !== 0xff || b[1] !== 0xd8) return '';
    if (!this.previewUrls) this.previewUrls = new Map();
    if (!this.previewUrls.has(id)) this.previewUrls.set(id, URL.createObjectURL(new Blob([b], { type: 'image/jpeg' })));
    return this.previewUrls.get(id);
  }

  /**
   * More of a look for the shop (the server's "shows" of it: a scene, its background, its alerts, its music, its
   * alerts' sounds) as a blob: address, or "" where it has none.
   */
  async show(id, name) {
    const look = ((this.listed && this.listed.looks) || []).find((l) => l.id === id);
    if (!look || !Array.isArray(look.shows) || !look.shows.includes(name)) return '';
    const key = `preview=${encodeURIComponent(id)}&show=${encodeURIComponent(name)}`;
    const b = await this.bytes(key);
    const music = name === 'music' || name === 'sounds';
    if (!b || b.length < 4 || (!music && (b[0] !== 0xff || b[1] !== 0xd8))) return '';
    if (!this.showUrls) this.showUrls = new Map();
    if (!this.showUrls.has(key)) this.showUrls.set(key, URL.createObjectURL(new Blob([b], { type: music ? 'audio/mpeg' : 'image/jpeg' })));
    return this.showUrls.get(key);
  }

  /** The skin a look's whole set and its look with its skin bring: its own, or the one it was made for ("skin"). */
  skinOfLook(id) {
    const l = this.listed || { looks: [], skins: [] };
    const look = (l.looks || []).find((x) => x.id === id);
    return (l.skins || []).find((s) => s.look === id) || (look && look.skin ? (l.skins || []).find((s) => s.id === look.skin) : null)
      // an earned look's, of the same name and naming none (Kindred's: earned with friends)
      || (look && look.earned ? (l.skins || []).find((s) => s.id === id && s.earned) : null) || null;
  }

  /** A skin read and checked (skinrender.js), or null. */
  async skin(id) {
    if (!this.skins) this.skins = new Map();
    if (!this.skins.has(id)) {
      this.skins.set(id, (async () => {
        const b = await this.bytes(`skin=${encodeURIComponent(id)}`);
        const read = b ? await readSkinFile(b) : null;
        return read && read.skin ? read.skin : null;
      })());
    }
    return this.skins.get(id);
  }
}

/**
 * What a gift is, as a picture on its design: a skin on a controller, a look's preview, a set of
 * matching skins (a pair turned to each other, four fanned out as a hand of cards), the "4" of any
 * four, the heart of a year; a look's whole set as the look with its skin, a nameplate round a
 * picture over its look, three of an emote pack's emotes. `what` "" is the paper alone.
 *
 * Made once it comes near the screen (a list of every piece fills itself top to bottom), a quiet placeholder of its
 * size until its piece is drawn (never the design with an empty sign), then shown at once; it moves (o.animate) only
 * while it is seen, and with o.animate 'hover' (a list's card) only while its card is pointed at or focused. An entrance's picture has replay(): it arrives again (the shop's Hear it, with its sound).
 */
export function giftPicture(source, what, design = 'winter', className = '', o = {}) {
  const box = el('div', `gift-pic ${DESIGNS.includes(design) ? design : 'winter'} ${className}`.trim());
  box.setAttribute('aria-hidden', 'true');
  const kind = kindOf(what);
  const id = idOf(what);
  const sign = (text) => {
    const s = el('span', 'gift-words', text);
    box.replaceChildren(s);
  };
  if (kind === 'four') sign('4');
  else if (memberOf(what)) sign(memberSign(what));
  if (!source || !kind || kind === 'four' || memberOf(what)) {
    if (kind && kind !== 'four' && !memberOf(what)) box.append(icon('gift', 28, 'gift-sign'));
    return box;
  }
  // Waiting for its piece: the placeholder (friends.css .gift-pic.wait); the piece's own sign if none comes
  box.classList.add('wait');
  let settled = false;
  const shown = () => {
    settled = true;
    box.querySelector(':scope > .gift-sign')?.remove();
    box.classList.remove('wait');
  };
  const none = () => {
    if (settled) return;
    settled = true;
    box.append(icon('gift', 28, 'gift-sign'));
    box.classList.remove('wait');
  };
  const list = source.listed || { looks: [], skins: [] };
  const skins = list.skins || [];
  const skin = kind === 'skin' ? skins.find((s) => s.id === id) : kind === 'lookskin' || kind === 'set' ? source.skinOfLook(id) : null;
  const members = kind === 'match' ? skins.filter((s) => s.set === id) : [];
  // The look behind: its own, its set's, or the look a nameplate, an emote pack or an entrance is of
  const pieceLook = kind === 'plate' ? (list.plates || []).find((p) => p.id === id)?.look || nameplateOf(id)?.look || ''
    : kind === 'emotes' ? (list.emotes || []).find((p) => p.id === id)?.look || ''
      : kind === 'entrance' ? (list.entrances || []).find((e) => e.id === id)?.look || '' : '';
  const lookId = kind === 'look' || kind === 'lookskin' || kind === 'set' ? id : typeof pieceLook === 'string' ? pieceLook : '';
  const look = (list.looks || []).find((l) => l.id === lookId) || null;
  const name = o.name || 'You';
  // Who the nameplate, a whole set's and an entrance show (the shop's: one's own, or the friend's a gift is for, as its
  // banner): their picture, else their initial on the brand's colours; a quiet head and shoulders with no name either
  const face = o.picture ? faceOf(o.picture) : null;
  const person = { name, face, personal: !!face || (!!o.name && o.name !== 'You') };
  const load = async () => {
    const parts = [];
    if (kind === 'plate') parts.push(Promise.resolve(plateIn(box, id, design, { name, row: true, held: o.animate === 'hover', person })));
    if (kind === 'emotes') parts.push(emotesIn(box, id));
    if (kind === 'entrance') parts.push(entranceIn(box, id, look, person, o.animate || false));
    if (members.length) {
      const read = await Promise.all(members.map((s) => source.skin(s.id)));
      if (read.every(Boolean)) {
        const set = skinsFan(box, read);
        box.append(set);
        await padsDrawn(set);
        return true;
      }
      return false;
    }
    // The look's pictures: its scenes one after another (a look, a look with its skin), or its background without
    // words behind one of its pieces (a whole set, an emote pack, an entrance); never a scene's words behind a piece
    if (lookId && look && kind !== 'plate') {
      const scenes = kind === 'look' || kind === 'lookskin';
      // the first now; a look's other scenes as it first moves (slides())
      const first = scenes ? await source.preview(lookId) : (await source.show(lookId, 'ground')) || (kind === 'set' ? await source.preview(lookId) : '');
      if (first && box.isConnected !== false) {
        box.classList.toggle('dim', kind !== 'look');
        box.classList.toggle('dimmer', kind === 'emotes');
        const more = scenes && Array.isArray(look.shows) ? ['lobby', 'brb', 'play', 'difficulties', 'ending'].filter((n) => look.shows.includes(n)) : [];
        const wrap = slides(first, more.map((n) => () => source.show(lookId, n)), !!o.animate && scenes, id, o.animate === 'hover');
        box.prepend(wrap);
        parts.push(decoded(wrap.querySelector('img')));
      }
    }
    if (skin) {
      const read = await source.skin(skin.id);
      if (read) {
        const h = box.clientHeight || 56;
        const w = box.clientWidth || 72;
        const share = kind === 'skin' ? 0.8 : kind === 'set' ? 0.5 : 0.42;
        const tall = kind === 'skin' ? 0.92 : kind === 'set' ? 0.76 : 0.58;
        const factor = Math.min(w * share, h * tall * 868 / 672) / 807;
        const pad = new SkinPadView(read, 'ds', factor);
        pad.el.classList.add('gift-skin', `on-${kind}`);
        box.append(pad.el);
        parts.push(padsDrawn(pad.el));
      }
    }
    // A whole set: its nameplate small in a corner, three of its emotes in another
    if (kind === 'set') {
      // the look's own, or an earned look's of the same name, naming none (Kindred's)
      const earnedLook = (list.looks || []).some((l) => l.id === id && l.earned);
      const plate = (list.plates || []).find((p) => p.look === id) || (earnedLook ? (list.plates || []).find((p) => p.id === id && p.earned) : null);
      if (plate) plateIn(box, plate.id, design, { corner: true, person });
      const pack = (list.emotes || []).find((p) => p.look === id && p.id !== 'free') || (list.emotes || []).find((p) => p.id === id && p.id !== 'free');
      if (pack) emotesIn(box, pack.id, 'in-set');
    }
    return (await Promise.all(parts)).some(Boolean);
  };
  // Made once it comes near the screen: a list of every skin and look asks for its pictures a few at a time
  whenNear(box, () => {
    load().then((drawn) => (drawn ? shown() : none()), none);
    // a piece that does not come in a while (its file on its way, or none): its sign
    setTimeout(none, 15000);
  });
  return box;
}

/**
 * Several skins at once, for the size of `box`: a pair side by side, four overlapping as a hand of cards
 * (GiftPicture.qml): a set of matching skins, and any four of the shop's (shopstage.js).
 */
export function skinsFan(box, read) {
  const h = box.clientHeight || 56;
  const w = box.clientWidth || 72;
  const n = read.length;
  // each controller as wide as the set fits
  const each = n > 2 ? Math.min(w * 0.34, h * 0.62 * 868 / 672) : Math.min(w * 0.46, h * 0.8 * 868 / 672);
  const set = el('div', 'gift-set');
  set.style.cssText = 'position:relative;width:100%;height:100%';
  read.forEach((r, i) => {
    const at = i - (n - 1) / 2;
    const pad = new SkinPadView(r, 'ds', each / 807);
    pad.el.classList.add('gift-skin');
    const dx = at * (n > 2 ? each * 0.4 : each * 0.92);
    const dy = n > 2 ? Math.abs(at) * each * 0.03 - each * 0.04 : 0;
    pad.el.style.cssText += `;position:absolute;left:${(w - pad.width) / 2 + dx}px;top:${(h - pad.height) / 2 + dy}px;`
      + `transform:rotate(${at * (n > 2 ? 9 : 14)}deg);transform-origin:${n > 2 ? '50% 100%' : '50% 50%'};z-index:${i}`;
    set.append(pad.el);
  });
  return set;
}

/** A person's picture, loaded once for every card that shows it. */
const faces = new Map();
function faceOf(url) {
  if (!faces.has(url)) {
    const img = new Image();
    img.decoding = 'async';
    img.src = url;
    faces.set(url, img);
  }
  return faces.get(url);
}

/** Once an image is decoded (or failed): what is shown is shown whole. */
function decoded(img) {
  if (!img) return Promise.resolve(false);
  const done = img.decode ? img.decode().then(() => true, () => img.complete && img.naturalWidth > 0) : Promise.resolve(true);
  return Promise.race([done, new Promise((r) => setTimeout(() => r(true), 4000))]);
}

/** Once a skin's pictures (its sprites) are drawn. */
function padsDrawn(root) {
  return Promise.all([...root.querySelectorAll('img')].map(decoded)).then(() => true);
}

/**
 * A look's pictures taking turns (its scenes), each a little after another card's; one alone stays. The first is
 * there; each next one is asked for as the one before it shows, and they change only while the picture is seen.
 */
function slides(first, more, animate, seed, held = false) {
  const wrap = el('div', 'gift-slides');
  const img0 = el('img', 'gift-preview on');
  img0.alt = '';
  img0.src = first;
  wrap.append(img0);
  const imgs = [img0];
  // A scene shows once it is decoded: never half there
  const ready = (img) => decoded(img).then(() => { img.ready = true; });
  if (!more.length) return wrap;
  const dots = el('span', 'gift-dots');
  const dot = [first, ...more].map((_, i) => dots.appendChild(el('i', i === 0 ? 'on' : '')));
  wrap.append(dots);
  dots.hidden = !animate;
  if (!animate) return wrap;
  let at = 0;
  // a pace of its own (from its id, as GiftPicture.qml's), so that the cards do not all change at once
  let pace = 0;
  for (const ch of String(seed)) pace = (pace * 31 + ch.charCodeAt(0)) % 100003;
  const every = 2200 + pace % 1600;
  // the next scene asked for ahead of its turn, once
  const fetchNext = () => {
    const k = imgs.length;
    if (k > more.length || imgs[k - 1].next) return;
    imgs[k - 1].next = more[k - 1]().then((url) => {
      if (!url) return;
      const img = el('img', 'gift-preview');
      img.alt = '';
      img.src = url;
      ready(img);
      wrap.insertBefore(img, dots);
      imgs.push(img);
    });
  };
  let timer = 0;
  // The next scene fades in over the one showing, which stays as it is underneath until it is covered: no
  // flicker between them (both fading at once let the card's ground show through, until 1.3.5)
  const show = (i) => {
    if (i === at) return;
    const was = imgs[at];
    clearTimeout(was.leave);
    was.classList.remove('on');
    was.classList.add('was');
    was.leave = setTimeout(() => was.classList.remove('was'), 750);
    dot[at].classList.remove('on');
    at = i;
    clearTimeout(imgs[at].leave);
    imgs[at].classList.remove('was');
    imgs[at].classList.add('on');
    dot[at].classList.add('on');
  };
  const step = () => {
    fetchNext();
    if (imgs.length < 2) return;
    const total = more.length + 1;
    const next = (at + 1) % total;
    // its picture not here yet: it waits a turn
    if (next >= imgs.length || (next > 0 && !imgs[next].ready)) return;
    show(next);
  };
  // A card's (held): only while it is pointed at or focused, its first scene again after; else while it is seen
  (held ? whileSeenAndHeld : whileSeen)(wrap, () => {
    fetchNext();
    clearInterval(timer);
    if (held) step();
    timer = setInterval(step, held ? 1400 : every);
  }, () => {
    clearInterval(timer);
    if (held) show(0);
  });
  return wrap;
}

/**
 * An entrance's banner as everybody sees you arrive: at rest, or arriving again and again while it moves (pointed at).
 * box.replay() has it arrive once from its start. animate 'loop': by itself while it is seen (the shop's stage).
 * person: {name, face: their picture or null}. Resolves once it is drawn (false if it cannot be).
 */
function entranceIn(box, id, look, person, animate) {
  const { name, face } = person;
  return new Promise((resolve) => {
    const show = () => {
      if (!box.isConnected && box.dataset.drawn) return true;
      if (id !== 'hello' && !entranceReady(id)) return false;
      const w = box.clientWidth || 206;
      const h = box.clientHeight || 128;
      const dpr = Math.min(2, globalThis.devicePixelRatio || 1);
      const canvas = el('canvas', 'gift-entrance');
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
      const ctx = canvas.getContext('2d');
      if (!ctx) {
        resolve(false);
        return true;
      }
      const accent = (look && look.colors && look.colors.accent) || '#8c52ff';
      const draw = (t) => {
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        ctx.scale(dpr, dpr);
        drawEntrance(ctx, entranceFrame(id, Math.min(t, ENTRANCE_SECONDS - 0.01), 0, name, accent), {
          w, h, u: Math.min(h * 0.2, w / 7.6), atX: 0.5, atY: 0.5, name, picture: face, pixelArt: id === 'pixel', art: (piece) => entranceArt(id, piece),
        });
      };
      draw(2.0);
      // their picture once it is here
      if (face && !face.complete) face.addEventListener('load', () => draw(2.0), { once: true });
      box.append(canvas);
      box.dataset.drawn = '1';
      let raf = 0;
      let start = 0;
      let again = true;
      const loops = animate === 'loop' && typeof requestAnimationFrame === 'function' && !globalThis.matchMedia?.('(prefers-reduced-motion: reduce)').matches;
      const step = (now) => {
        if (!canvas.isConnected) return;
        const t = (now - start) / 1000;
        // asked once (replay): to its rest, then still (or on as before, on the stage)
        if (!again && loops && t > ENTRANCE_SECONDS) {
          again = true;
          start = now;
        } else if (!again && t > ENTRANCE_SECONDS) {
          draw(2.0);
          raf = 0;
          return;
        }
        draw(((now - start) / 1000) % (ENTRANCE_SECONDS + 1.4));
        raf = requestAnimationFrame(step);
      };
      const play = (loop) => {
        if (typeof requestAnimationFrame !== 'function') return;
        again = loop;
        start = performance.now();
        cancelAnimationFrame(raf);
        raf = requestAnimationFrame(step);
      };
      box.replay = () => play(false);
      if (loops) whileSeen(canvas, () => play(true), () => cancelAnimationFrame(raf));
      // Arriving again and again while pointed at (the shop's card)
      else if (animate && typeof requestAnimationFrame === 'function' && !globalThis.matchMedia?.('(prefers-reduced-motion: reduce)').matches) {
        const card = box.closest('.shop-card') || box;
        card.addEventListener('pointerenter', () => play(true));
        card.addEventListener('pointerleave', () => {
          cancelAnimationFrame(raf);
          raf = 0;
          draw(2.0);
        });
      }
      resolve(true);
      return true;
    };
    if (show()) return;
    const off = onEntrances(() => {
      if (show() || !box.isConnected) off?.();
    });
    wantEntrance(id);
  });
}

/**
 * A nameplate round a picture in the design's colours, moving a little while it is seen: alone with a name in its
 * colours and a line under it, as the friends list shows it (row), on its own colours; small in a whole set's corner
 * (corner). Whether it is drawn.
 */
function plateIn(box, id, design, o = {}) {
  const plate = nameplateOf(id);
  if (!plate) return false;
  const w = box.clientWidth || 72;
  const h = box.clientHeight || 56;
  const scale = Math.min(2, globalThis.devicePixelRatio || 1);
  const canvas = el('canvas', 'gift-plate');
  canvas.width = Math.round(w * scale);
  canvas.height = Math.round(h * scale);
  const ctx = canvas.getContext('2d');
  if (!ctx) return false;
  const corner = !!o.corner;
  const wide = !corner && o.row && w >= 160;
  const r = Math.min(w, h) * (corner ? 0.15 : 0.2);
  const cx = corner ? 12 + r * 1.2 : wide ? w * 0.3 : w / 2;
  const cy = corner ? h - 12 - r * 1.2 : h / 2;
  const [a, b] = DESIGN_WORDS[design] || DESIGN_WORDS.winter;
  if (o.row && Array.isArray(plate.ring) && plate.ring.length) {
    // on its own colours, softly (never a look's scene)
    const ring = plate.ring;
    box.style.setProperty('--plate-a', ring[0]);
    box.style.setProperty('--plate-b', ring[Math.min(2, ring.length - 1)]);
    box.classList.add('plate-ground');
  }
  const person = o.person || { name: o.name || 'You', face: null, personal: false };
  let at = 0.6;
  const draw = (t) => {
    at = t;
    ctx.setTransform(scale, 0, 0, scale, 0, 0);
    ctx.clearRect(0, 0, w, h);
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.clip();
    const face = person.face;
    if (face && face.complete && face.naturalWidth > 0) {
      // Their picture, cropped to a square
      const s = Math.min(face.naturalWidth, face.naturalHeight);
      ctx.drawImage(face, (face.naturalWidth - s) / 2, (face.naturalHeight - s) / 2, s, s, cx - r, cy - r, r * 2, r * 2);
    } else if (person.personal) {
      // Their initial on the brand's colours (the app's C.Avatar)
      const g = ctx.createLinearGradient(cx, cy - r, cx, cy + r);
      g.addColorStop(0, '#8c52ff');
      g.addColorStop(1, '#f0469b');
      ctx.fillStyle = g;
      ctx.fillRect(cx - r, cy - r, r * 2, r * 2);
      ctx.fillStyle = '#ffffff';
      ctx.font = `800 ${Math.round(r * 0.92)}px system-ui, sans-serif`;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText((person.name || '?').trim().charAt(0).toUpperCase(), cx, cy + r * 0.04);
    } else {
      // Nobody of their own: the design's colours, a head and shoulders, quietly
      const g = ctx.createLinearGradient(cx, cy - r, cx, cy + r);
      g.addColorStop(0, a);
      g.addColorStop(1, b);
      ctx.fillStyle = g;
      ctx.fillRect(cx - r, cy - r, r * 2, r * 2);
      ctx.fillStyle = 'rgba(255,255,255,0.55)';
      ctx.beginPath();
      ctx.arc(cx, cy - r * 0.24, r * 0.36, 0, Math.PI * 2);
      ctx.fill();
      ctx.beginPath();
      ctx.arc(cx, cy + r * 0.74, r * 0.66, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.restore();
    drawFrame(ctx, plate, cx, cy, r, t, plate ? plateArt(plate.id, r * scale > 43) : null, scale);
  };
  draw(0.6);
  // their picture once it is here
  if (person.face && !person.face.complete) person.face.addEventListener('load', () => draw(at), { once: true });
  box.append(canvas);
  if (wide) {
    const words = el('span', 'gift-plate-words');
    words.style.left = `${Math.round(cx + r * 1.45)}px`;
    const n = plateName(el('b', '', o.name || 'You'), id);
    n.style.fontSize = `${Math.round(Math.max(13, h * 0.15))}px`;
    words.append(n, el('small', '', 'Online'));
    box.append(words);
  }
  // Moving while it is seen (and nobody asked for less motion), 30 times a second as the app's
  if (typeof requestAnimationFrame !== 'function') return true;
  let raf = 0;
  let last = 0;
  let t = 0.6;
  const step = (now) => {
    raf = requestAnimationFrame(step);
    if (last && now - last < 30) return;
    t += last ? Math.min(0.1, (now - last) / 1000) : 0;
    last = now;
    draw(t);
  };
  (o.held ? whileSeenAndHeld : whileSeen)(canvas, () => {
    last = 0;
    raf = requestAnimationFrame(step);
  }, () => cancelAnimationFrame(raf));
  return true;
}

/**
 * Three of an emote pack's emotes, the middle one in front, once the pack's pictures are here (a whole set's in its
 * corner). Resolves once they are drawn.
 */
function emotesIn(box, packId, className = '') {
  return new Promise((resolve) => {
    // the pack's emotes come with its file (emotemotion.js packOf, once emotepacks.js has it)
    const show = () => {
      const pack = packOf(packId);
      if (!pack) return false;
      const urls = pack.emotes.slice(0, 3).map((e) => emotePicture(packId, e.id));
      if (urls.some((u) => !u) || !box.isConnected) return false;
      const row = el('div', `gift-emotes ${className}`.trim());
      const imgs = urls.map((u, i) => {
        const img = el('img', `gift-emote e${i}`);
        img.alt = '';
        img.src = u;
        row.append(img);
        return img;
      });
      box.append(row);
      Promise.all(imgs.map(decoded)).then(() => resolve(true));
      return true;
    };
    if (show()) return;
    const off = onEmotePacks(() => {
      if (show() || !box.isConnected) off?.();
    });
    wantEmotePack(packId);
  });
}

/** The ribbon and bow over a wrapped gift. */
function wrapping(design) {
  const w = el('div', `gift-wrap ${design}`);
  w.setAttribute('aria-hidden', 'true');
  for (let i = 0; i < 14; i++) {
    const star = el('i', 'gift-star');
    star.style.left = `${(i * 73 + 29) % 97}%`;
    star.style.top = `${(i * 41 + 17) % 93}%`;
    if (i % 3 === 0) star.classList.add('big');
    w.append(star);
  }
  w.append(el('i', 'gift-band down'), el('i', 'gift-band across'), el('i', 'gift-bow left'), el('i', 'gift-bow right'), el('i', 'gift-knot'));
  return w;
}

/** What a gift is, in a few words: for whoever got it, or for its giver (GiftCard.qml). */
function lineFor(kind, mine = false, person = '') {
  if (mine) {
    return {
      skin: 'A controller skin, theirs for good', look: 'A look for their stream scenes', lookskin: 'A look and its controller skin',
      match: 'Matching controller skins: now you match', four: 'Any four controller skins of their choice',
      year: 'Every look and every skin for a year, new ones too', member: 'Every look and every skin while it runs, new ones too',
      set: 'The look with its controller skin, nameplate, emotes and entrance', plate: 'A nameplate round their picture and name',
      emotes: '8 emotes for them to send in every session', entrance: 'How they arrive in every session',
    }[kind] || '';
  }
  return {
    skin: 'A controller skin, yours for good', look: 'A look for your stream scenes', lookskin: 'A look and its controller skin',
    match: `Matching controller skins: pick yours, and you match ${person || 'them'}`, four: 'Pick any four controller skins you like',
    year: 'Every look and every skin for a year, new ones too', member: 'Every look and every skin while it runs, new ones too',
    set: 'The look with its controller skin, nameplate, emotes and entrance', plate: 'A nameplate round your picture and name',
    emotes: '8 emotes to send in every session', entrance: 'How you arrive in every session',
  }[kind] || '';
}

function nameFor(gift) {
  if (gift.name) return gift.name;
  return { four: 'Any 4 controller skins', year: 'A year as a supporter' }[kindOf(gift.what)] || 'A gift';
}

/**
 * A gift in a chat (GiftCard.qml). o: {mine, person, opened, busy, note, failed, time, app (the
 * phone and TV apps open it; a browser shows where), onOpen, onUse, onCopy, source, kept (kept with
 * an e-mail address: true, false, null while not known), keeping, onKeep}.
 */
export function giftCard(gift, o) {
  const kind = kindOf(gift.what);
  const design = DESIGNS.includes(gift.design) ? gift.design : 'winter';
  const wrapped = !o.mine && !o.opened;
  const c = el('div', `gift-card ${design}${wrapped ? ' wrapped' : ''}`);
  const top = el('div', 'gift-top');
  top.append(giftPicture(o.source, gift.what, design, 'gift-big'));
  if (wrapped) top.append(wrapping(design));
  const body = el('div', 'gift-body');
  body.append(el('div', 'gift-kicker', o.mine ? `Your gift for ${o.person}` : `A gift from ${o.person}`),
    el('div', 'gift-name', wrapped ? 'Something for you' : nameFor(gift)),
    el('div', 'gift-line', wrapped ? 'Open it to see what it is.' : lineFor(kind, o.mine, o.person)));
  if (gift.note) body.append(el('div', 'gift-note', `“${gift.note}”`));
  if (o.note) body.append(el('div', `gift-said${o.failed ? ' bad' : ''}`, o.note));
  const foot = el('div', 'gift-foot');
  // Emotes and an entrance are simply there in every session: nothing to put on
  const usable = kind !== 'emotes' && kind !== 'entrance';
  if (!o.mine && !wrapped && !usable) {
    const state = el('span', 'gift-state good');
    state.append(icon('check', 14), el('span', '', 'Yours in every session'));
    foot.append(state);
  } else if (!o.mine) {
    const b = button(`${wrapped ? 'brand ' : ''}gift-go`, '', () => (wrapped ? o.onOpen() : o.onUse()));
    const words = o.busy ? 'Opening…' : wrapped ? (o.app ? 'Open the gift' : 'Open it in the app')
      : kind === 'four' ? 'Choose your 4' : kind === 'match' ? 'Pick yours' : kind === 'look' || kind === 'set' ? 'See it in Stream scenes' : kind === 'year' || kind === 'member' ? 'See your skins' : 'Wear it';
    if (wrapped) b.append(icon('gift', 16));
    b.append(el('span', '', words));
    b.disabled = !!o.busy;
    foot.append(b);
  } else {
    const state = el('span', `gift-state${o.opened ? ' good' : ''}`);
    state.append(icon(o.opened ? 'check' : 'gift', 14), el('span', '', o.opened ? `${o.person} opened it` : 'Not opened yet'));
    foot.append(state);
  }
  // Opened on another of this player's devices: this one redeems it too (six places a code)
  const again = !o.mine && o.opened && o.app ? button('gift-again', o.busy ? 'Opening…' : 'Open on this device too', () => o.onOpen()) : null;
  if (again) again.disabled = !!o.busy;
  const copy = button('icon-button small gift-copy', '', () => o.onCopy());
  copy.append(icon('copy', 16));
  copy.title = 'Copy the code';
  copy.setAttribute('aria-label', 'Copy the code');
  foot.append(copy, el('span', 'gift-time', o.time || ''));
  body.append(foot);
  if (again) body.append(again);
  // Opened in the app: kept with an e-mail address of the friend's own, it is theirs again on a new
  // device (docs/kofi-link.md "Gifts kept"); kept (true), not (false) or not known yet (null)
  if (!o.mine && o.opened && o.app && o.kept === true) {
    const kept = el('div', 'gift-kept good');
    kept.append(icon('shield', 14), el('span', '', 'Kept safe with your e-mail'));
    body.append(kept);
  } else if (!o.mine && o.opened && o.app && o.kept === false && o.onKeep) {
    const keep = button('gift-keep', '', () => o.onKeep());
    keep.append(icon('shield', 15), el('span', '', o.keeping ? 'Keeping it safe…' : 'Keep it safe'));
    keep.disabled = !!o.keeping;
    keep.title = 'Keep it with your e-mail address, so that it is yours again on a new device';
    body.append(keep, el('div', 'gift-keep-line', 'With your e-mail, it is yours again on a new phone or computer.'));
  }
  c.append(top, body);
  return c;
}
