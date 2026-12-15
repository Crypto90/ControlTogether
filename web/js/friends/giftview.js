// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Gifts in the friends panel, as the app draws them (GiftPicture.qml, GiftCard.qml, GiftSheet.qml):
// the picture of what a gift is on its design, the card in a chat (wrapped for whoever gets it until
// it is opened), and the sheet that gives one: pick it, buy it on Ko-fi, paste the code from Ko-fi's
// e-mail, wrap it, send it. The rules are gift.js's.
//
// The project's looks server answers the list, a look's preview, a skin's file and peek. In a
// browser the page asks it itself (its origin is allowed there); in the phone and TV apps the app
// asks for it (`fetch` of the panel), as for the friends server.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { readSkinFile } from '../skinrender.js';
import { SkinPadView } from '../skinpad.js';
import { DEFAULT_LOOKS_URL } from '../servers.js';
import { DESIGNS, catalogue, codeIn, fits, kindOf, idOf, kofiUrl, normalCode, whatOfPeek } from './gift.js';
import { whatOfPurchase } from '../kofilink.js';
import { addPlates, drawFrame, nameplateOf } from '../nameplates.js';
import { emotePicture, onEmotePacks, wantEmotePack } from '../emotepacks.js';
import { EMOTE_PACKS } from '../emotemotion.js';

/** The designs' two colours of their words (GiftPicture.qml): a nameplate's picture is drawn in them. */
const DESIGN_WORDS = { winter: ['#9fe1ff', '#d7c8ff'], ginger: ['#fff4e3', '#ffc98f'], neon: ['#59e3ff', '#c08bff'] };
import { parseSets, withSet } from '../skinsets.js';

/** The designs' names, as the app's sheet says them. */
export const DESIGN_NAMES = { winter: 'Winter night', ginger: 'Gingerbread', neon: 'Neon' };

/**
 * The looks server for gifts: the list of what is out, pictures, and peek. `fetch` as the panel's
 * (the apps' own, or the browser's).
 */
export class GiftSource {
  constructor(fetchFn = null, url = DEFAULT_LOOKS_URL) {
    this.fetch = fetchFn || ((u, init) => globalThis.fetch(u, init));
    this.url = url;
    this.listed = null;
    this.listing = null;
    this.pictures = new Map();
    this.onChange = null;
  }

  /** {looks, skins, plates, emotes} as the server lists them; {looks: [], skins: []} without an answer. */
  list() {
    if (this.listed) return Promise.resolve(this.listed);
    if (!this.listing) {
      this.listing = (async () => {
        try {
          const r = await this.fetch(`${this.url}?v=1`, { method: 'GET' });
          const a = r.ok ? JSON.parse(await r.text()) : null;
          const arr = (v) => (Array.isArray(v) ? v.filter((x) => x && typeof x === 'object') : []);
          // A matching skin with its set's name, size and Ko-fi item (a set the list does not have is none)
          const sets = a && a.ok ? parseSets(a) : {};
          this.listed = a && a.ok ? { looks: arr(a.looks), skins: arr(a.skins).map((s) => withSet(s, sets)), plates: arr(a.plates), emotes: arr(a.emotes) } : null;
          // The looks' own nameplates, drawn from these data (nameplates.js)
          if (a && a.ok) addPlates(a.plates);
        } catch (e) {
          this.listed = null;
        }
        this.listing = null;
        if (this.listed && this.onChange) this.onChange();
        return this.listed || { looks: [], skins: [] };
      })();
    }
    return this.listing;
  }

  /** Everything that can be given, as far as the list is here (the year and any four always). */
  items() {
    return catalogue(this.listed, this.pieces());
  }

  /** A look's own pieces the list names (gift.js catalogue()): the looks' nameplates and the emote packs. */
  pieces() {
    const l = this.listed;
    if (!l) return [];
    const str = (v) => (typeof v === 'string' ? v : '');
    return [
      ...(l.plates || []).map((p) => ({ kind: 'plate', id: str(p.id), name: str(p.name), look: str(p.look) })),
      ...(l.emotes || []).map((p) => ({ kind: 'emotes', id: str(p.id), name: str(p.name), look: str(p.look), kofi: str(p.kofi), earned: p.earned === true })),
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

  /** The bytes of a look's preview or a skin's file, kept for the page's life; null without them. */
  async bytes(query) {
    if (this.pictures.has(query)) return this.pictures.get(query);
    const p = (async () => {
      try {
        const r = await this.fetch(`${this.url}?v=1&${query}`, { method: 'GET', binary: true });
        if (!r.ok) return null;
        return new Uint8Array(await r.arrayBuffer());
      } catch (e) {
        return null;
      }
    })();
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
 */
export function giftPicture(source, what, design = 'winter', className = '') {
  const box = el('div', `gift-pic ${DESIGNS.includes(design) ? design : 'winter'} ${className}`.trim());
  box.setAttribute('aria-hidden', 'true');
  const kind = kindOf(what);
  const id = idOf(what);
  const sign = (text) => {
    const s = el('span', 'gift-words', text);
    box.replaceChildren(s);
  };
  if (kind === 'four') sign('4');
  else if (kind === 'year') sign('♥');
  else if (kind) box.append(icon('gift', 28, 'gift-sign'));
  if (!source || !kind || kind === 'four' || kind === 'year') return box;
  const list = source.listed || { looks: [], skins: [] };
  const skins = list.skins || [];
  const skin = kind === 'skin' ? skins.find((s) => s.id === id) : kind === 'lookskin' || kind === 'set' ? skins.find((s) => s.look === id) : null;
  const members = kind === 'match' ? skins.filter((s) => s.set === id) : [];
  // The look behind: its own, its set's, or the look a nameplate or emote pack is of
  const pieceLook = kind === 'plate' ? (list.plates || []).find((p) => p.id === id)?.look || nameplateOf(id)?.look || ''
    : kind === 'emotes' ? (list.emotes || []).find((p) => p.id === id)?.look || '' : '';
  const lookId = kind === 'look' || kind === 'lookskin' || kind === 'set' || kind === 'entrance' ? id : typeof pieceLook === 'string' ? pieceLook : '';
  const load = async () => {
    if (kind === 'plate') plateIn(box, id, design);
    if (kind === 'emotes') emotesIn(box, id);
    if (members.length) {
      const read = await Promise.all(members.map((s) => source.skin(s.id)));
      if (read.every(Boolean)) {
        const h = box.clientHeight || 56;
        const w = box.clientWidth || 72;
        const n = read.length;
        // each controller as wide as the set fits: a pair side by side, four overlapping (GiftPicture.qml)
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
        box.querySelector('.gift-sign')?.remove();
        box.append(set);
      }
      return;
    }
    if (lookId) {
      const url = await source.preview(lookId);
      if (url && box.isConnected !== false) {
        const img = el('img', 'gift-preview');
        img.alt = '';
        img.src = url;
        box.querySelector('.gift-sign')?.remove();
        box.prepend(img);
        box.classList.toggle('dim', kind !== 'look');
        box.classList.toggle('dimmer', kind === 'plate' || kind === 'emotes');
      }
    }
    if (skin) {
      const read = await source.skin(skin.id);
      if (read) {
        const h = box.clientHeight || 56;
        const w = box.clientWidth || 72;
        const share = kind === 'skin' ? 0.8 : 0.62;
        const factor = Math.min(w * share, h * 0.92 * 868 / 672) / 807;
        const pad = new SkinPadView(read, 'ds', factor);
        pad.el.classList.add('gift-skin');
        box.querySelector('.gift-sign')?.remove();
        box.append(pad.el);
      }
    }
  };
  // Pictures once they come into view: a list of every skin and look asks for them a few at a time
  if (typeof IntersectionObserver === 'function') {
    const seen = new IntersectionObserver((entries) => {
      if (!entries.some((e) => e.isIntersecting)) return;
      seen.disconnect();
      load();
    }, { rootMargin: '200px' });
    seen.observe(box);
  } else load();
  return box;
}

/** A nameplate round a picture in the design's colours, moving a little while it is on the page. */
function plateIn(box, id, design) {
  const plate = nameplateOf(id);
  if (!plate) return;
  const w = box.clientWidth || 72;
  const h = box.clientHeight || 56;
  const scale = Math.min(2, globalThis.devicePixelRatio || 1);
  const canvas = el('canvas', 'gift-plate');
  canvas.width = Math.round(w * scale);
  canvas.height = Math.round(h * scale);
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  const r = Math.min(w, h) * 0.19;
  const [a, b] = DESIGN_WORDS[design] || DESIGN_WORDS.winter;
  const draw = (t) => {
    ctx.setTransform(scale, 0, 0, scale, 0, 0);
    ctx.clearRect(0, 0, w, h);
    const cx = w / 2;
    const cy = h / 2;
    // The picture: the design's colours, a head and shoulders, quietly
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.clip();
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
    ctx.restore();
    drawFrame(ctx, plate, cx, cy, r, t);
  };
  draw(0.6);
  box.querySelector('.gift-sign')?.remove();
  box.append(canvas);
  // Moving while shown and nobody asked for less motion
  if (typeof requestAnimationFrame !== 'function' || globalThis.matchMedia?.('(prefers-reduced-motion: reduce)').matches) return;
  const start = performance.now();
  const step = (now) => {
    if (!canvas.isConnected) return;
    draw(0.6 + (now - start) / 1000);
    requestAnimationFrame(step);
  };
  requestAnimationFrame(step);
}

/** Three of an emote pack's emotes, the middle one in front, once the pack's pictures are here. */
function emotesIn(box, packId) {
  const pack = EMOTE_PACKS.find((p) => p.id === packId);
  if (!pack) return;
  const show = () => {
    const urls = pack.emotes.slice(0, 3).map((e) => emotePicture(packId, e.id));
    if (urls.some((u) => !u) || !box.isConnected) return false;
    const row = el('div', 'gift-emotes');
    urls.forEach((u, i) => {
      const img = el('img', `gift-emote e${i}`);
      img.alt = '';
      img.src = u;
      row.append(img);
    });
    box.querySelector('.gift-sign')?.remove();
    box.append(row);
    return true;
  };
  if (show()) return;
  const off = onEmotePacks(() => {
    if (show() || !box.isConnected) off?.();
  });
  wantEmotePack(packId);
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
      year: 'Every look and every skin for a year, new ones too',
      set: 'The look with its controller skin, nameplate, emotes and entrance', plate: 'A nameplate round their picture and name',
      emotes: '8 emotes for them to send in every session', entrance: 'How they arrive in every session',
    }[kind] || '';
  }
  return {
    skin: 'A controller skin, yours for good', look: 'A look for your stream scenes', lookskin: 'A look and its controller skin',
    match: `Matching controller skins: pick yours, and you match ${person || 'them'}`, four: 'Pick any four controller skins you like',
    year: 'Every look and every skin for a year, new ones too',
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
 * phone and TV apps open it; a browser shows where), onOpen, onUse, onCopy, source}.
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
      : kind === 'four' ? 'Choose your 4' : kind === 'match' ? 'Pick yours' : kind === 'look' || kind === 'set' ? 'See it in Stream scenes' : kind === 'year' ? 'See your skins' : 'Wear it';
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
  c.append(top, body);
  return c;
}

/**
 * The sheet that gives a friend a gift (GiftSheet.qml): a face of the panel. What was picked and
 * typed stays per friend while the page is open (and in this browser's storage, so that coming
 * back from Ko-fi finds it).
 */
export class GiftSheet {
  /**
   * @param {object} o {source: GiftSource, send: (fp, gift) => Promise<boolean>, back: () => void,
   *   sent: (fp) => void, open: (url) => void (a link outside: the apps open it themselves),
   *   kofi: KofiLink (../kofilink.js: the linked Ko-fi purchases, given without a code), or null,
   *   field, pillButton, iconButton: the panel's own makers}
   */
  constructor(o) {
    this.o = o;
    this.friend = null;
    this.step = 'pick';
    this.item = null;
    this.code = '';
    this.peeked = null;
    this.peeking = false;
    this.design = 'winter';
    this.face = this.build();
    o.source.onChange = () => this.render();
  }

  static DRAFTS = 'ct.gift.drafts';

  drafts() {
    try {
      const d = JSON.parse(localStorage.getItem(GiftSheet.DRAFTS) || '{}');
      return d && typeof d === 'object' ? d : {};
    } catch (e) {
      return {};
    }
  }

  keep() {
    if (!this.friend) return;
    const d = this.drafts();
    d[this.friend.fp] = { what: this.item ? this.item.what : '', code: this.code || this.codeField.input.value.slice(0, 200), design: this.design,
      note: this.noteField.input.value, at: Date.now() };
    // A week at most: a draft is for coming back from Ko-fi
    for (const [k, v] of Object.entries(d)) if (!v || Date.now() - (v.at || 0) > 7 * 86400000) delete d[k];
    try {
      localStorage.setItem(GiftSheet.DRAFTS, JSON.stringify(d));
    } catch (e) {
      // Storage full or off: it lasts while the page is open
    }
  }

  forget() {
    const d = this.drafts();
    if (this.friend) delete d[this.friend.fp];
    try {
      localStorage.setItem(GiftSheet.DRAFTS, JSON.stringify(d));
    } catch (e) {
      // nothing to forget then
    }
  }

  start(friend) {
    this.friend = friend;
    this.step = 'pick';
    this.item = null;
    this.purchaseRef = '';
    this.giveNote = '';
    if (this.o.kofi && this.o.kofi.linked) this.o.kofi.refresh().then(() => this.render());
    this.code = '';
    this.peeked = null;
    this.peeking = false;
    this.design = 'winter';
    this.search.input.value = '';
    this.codeField.input.value = '';
    this.noteField.input.value = '';
    const d = this.drafts()[friend.fp];
    this.o.source.list().then(() => {
      if (this.friend !== friend) return;
      // The shop is here: a draft's gift is in it now, and its code is asked about for it
      if (d && d.what && !this.item) {
        this.item = this.o.source.items().find((i) => i.what === d.what) || null;
        if (this.item && this.code) this.check();
      }
      this.render();
    });
    if (d) {
      this.design = DESIGNS.includes(d.design) ? d.design : 'winter';
      this.noteField.input.value = d.note || '';
      this.codeField.input.value = d.code || '';
      this.item = this.o.source.items().find((i) => i.what === d.what) || null;
      this.step = d.what || d.code ? 'code' : 'pick';
      this.typed();
    }
    this.render();
  }

  build() {
    const f = el('section', 'fr-face fr-sheet gift-sheet');
    const head = el('div', 'fr-chat-head');
    this.title = el('b', 'fr-sheet-title');
    head.append(this.o.iconButton('back', 'Back', () => {
      if (this.step === 'code' && !this.code) {
        this.step = 'pick';
        this.render();
        return;
      }
      this.keep();
      this.o.back();
    }), this.title);
    const scroll = el('div', 'fr-scroll');
    const col = el('div', 'fr-sheet-col');

    // ---- what to give
    this.pickBox = el('div', 'gift-pick');
    this.intro = el('p', 'fr-soft');
    const searchRow = el('div', 'gift-row');
    this.search = this.o.field(null, 'Search skins and looks', 60);
    this.search.input.addEventListener('input', () => this.renderList());
    searchRow.append(this.search, this.o.pillButton('', 'I have a code', '', () => {
      this.item = null;
      this.step = 'code';
      this.render();
      this.codeField.input.focus();
    }));
    this.list = el('div', 'gift-list');
    this.list.setAttribute('role', 'list');
    // Linked Ko-fi purchases nobody uses yet (docs/kofi-link.md), or the way to link them
    this.bought = el('div', 'gift-list');
    this.linkBox = el('div', 'gift-link');
    this.linkNote = el('p', 'fr-soft small');
    const linkRow = el('div', 'gift-row');
    this.linkField = this.o.field(null, 'Your Ko-fi e-mail address', 254);
    this.linkGo = this.o.pillButton('', 'Send a number', 'link', async () => {
      const k = this.o.kofi;
      this.linkGo.disabled = true;
      if (k.waiting) await k.confirm(this.linkField.input.value);
      else await k.link(this.linkField.input.value);
      this.linkField.input.value = '';
      this.linkGo.disabled = false;
      this.render();
    });
    linkRow.append(this.linkField, this.linkGo);
    this.linkBox.append(this.linkNote, linkRow);
    this.pickBox.append(this.intro, this.bought, this.linkBox, searchRow, this.list);

    // ---- buy, paste, wrap, send
    this.codeBox = el('div', 'gift-code');
    this.chosen = el('div', 'gift-chosen');
    this.fromPurchase = el('p', 'fr-soft small');
    this.fromPurchase.textContent = 'From your Ko-fi purchases: no code to paste. Its gift\'s code is made as you send it, and the code from Ko-fi\'s e-mail stops working then.';
    this.giveSaid = el('p', 'gift-status bad');
    this.buyTitle = step(1, 'Buy it on Ko-fi');
    this.buy = this.o.pillButton('brand', 'Buy on Ko-fi', 'enter', () => {
      if (this.item) this.o.open(kofiUrl(this.item.what, this.item.kofi || ''));
    }, false);
    this.buy.classList.add('gift-wide');
    this.buyNote = el('p', 'fr-soft small');
    this.codeTitle = step(2, 'Paste the code from the e-mail');
    const codeRow = el('div', 'gift-row');
    this.codeField = this.o.field(null, 'ABCD-EFGH-JKLM-NPQR', 2000);
    this.codeField.input.autocapitalize = 'characters';
    this.codeField.input.addEventListener('input', () => this.typed());
    const paste = this.o.pillButton('', 'Paste', 'copy', async () => {
      try {
        const text = await navigator.clipboard.readText();
        this.codeField.input.value = text;
        this.typed();
      } catch (e) {
        this.codeField.input.focus();
      }
    });
    codeRow.append(this.codeField, paste);
    this.status = el('p', 'gift-status');
    this.instead = this.o.pillButton('primary', '', '', () => {
      this.item = this.holdsItem();
      this.check();
      this.keep();
      this.render();
    });
    this.pickWhat = this.o.pillButton('primary', 'Pick what it is', '', () => {
      this.step = 'pick';
      this.render();
    });
    this.wrapTitle = step(3, 'Wrap it');
    this.papers = el('div', 'gift-papers');
    this.paperButtons = DESIGNS.map((d) => {
      const b = button('gift-paper', '', () => {
        this.design = d;
        this.keep();
        this.render();
      });
      b.append(giftPicture(null, '', d), el('span', '', DESIGN_NAMES[d]));
      b.setAttribute('aria-label', DESIGN_NAMES[d]);
      b.dataset.design = d;
      this.papers.append(b);
      return b;
    });
    this.noteField = this.o.field(null, 'A few words (optional)', 200);
    this.noteField.input.addEventListener('input', () => this.keep());
    this.send = this.o.pillButton('brand', 'Send the gift', 'gift', () => this.sendIt(), false);
    this.send.classList.add('gift-wide', 'gift-send');
    this.sendNote = el('p', 'fr-soft small');
    this.codeRow = codeRow;
    this.codeBox.append(this.chosen, this.fromPurchase, this.buyTitle, this.buy, this.buyNote, this.codeTitle, codeRow, this.status, this.instead,
      this.pickWhat, this.wrapTitle, this.papers, this.noteField, this.send, this.sendNote);

    col.append(this.pickBox, this.codeBox);
    scroll.append(col);
    f.append(head, el('div', 'fr-rule'), scroll);
    return f;
  }

  holdsItem() {
    const h = this.peeked ? this.peeked.holds || '' : '';
    return h ? this.o.source.items().find((i) => i.what === h) || null : null;
  }

  typed() {
    const text = this.codeField.input.value;
    const found = codeIn(text) || normalCode(text);
    if (found !== this.code) {
      this.code = found;
      this.peeked = null;
      this.peeking = false;
      if (found) this.check();
    }
    this.keep();
    this.render();
  }

  /** Asks what the code holds for the gift picked now; an answer for another code or gift is not taken. */
  async check() {
    const code = this.code;
    const what = this.item ? this.item.what : '';
    if (!code) return;
    this.peeking = true;
    this.peeked = null;
    this.render();
    const a = await this.o.source.peek(code, what);
    if (code !== this.code || what !== (this.item ? this.item.what : '')) return;
    this.peeking = false;
    this.peeked = a;
    // A code bought without picking here first: it says what it is, and is asked again for it
    if (!this.item) {
      this.item = this.holdsItem();
      if (this.item) {
        this.keep();
        this.check();
        return;
      }
    }
    this.render();
  }

  canSend() {
    if (this.purchaseRef) return !!this.item && !this.sending;
    const f = this.peeked ? this.peeked.fits : '';
    return !!this.item && this.code.length === 19 && !this.peeking && !['other', 'unknown', 'replaced', 'bad'].includes(f);
  }

  async sendIt() {
    if (!this.canSend() || this.sending) return;
    this.sending = true;
    let code = this.code;
    // A linked purchase: the server makes its gift's code now (the one from the e-mail stops working)
    if (this.purchaseRef) {
      this.render();
      const given = await this.o.kofi.give(this.purchaseRef);
      if (!given.code) {
        this.sending = false;
        this.giveNote = given.reason === 'used' ? 'This purchase is in use already, so it can\'t be given.'
          : given.reason === 'given' ? 'This purchase was given before.' : `It could not be given: ${given.error}`;
        this.render();
        return;
      }
      code = given.code;
    }
    const ok = await this.o.send(this.friend.fp, { code, what: this.item.what, name: this.item.name, design: this.design,
      note: this.noteField.input.value.trim() });
    this.sending = false;
    if (!ok) return;
    if (this.o.kofi) await this.o.kofi.noteGiven(code, this.friend.name || '');
    this.forget();
    this.o.sent(this.friend.fp);
  }

  /** The linked purchases nobody uses yet, to give without a code; or how to link them. */
  renderBought() {
    const k = this.o.kofi;
    this.linkBox.hidden = !k || k.linked;
    if (k && !k.linked) {
      this.linkNote.textContent = k.note || 'Link your Ko-fi e-mail, and what you buy shows up here without a code. A number comes to it once; no account, no password.';
      this.linkField.input.placeholder = k.waiting ? 'Number from the e-mail' : 'Your Ko-fi e-mail address';
      this.linkField.input.inputMode = k.waiting ? 'numeric' : 'email';
      this.linkGo.set(k.waiting ? 'Link' : 'Send a number', k.waiting ? 'check' : 'link');
    }
    const out = [];
    const items = this.o.source.items();
    for (const p of k && k.linked ? k.shown() : []) {
      const what = whatOfPurchase(p);
      if (p.used !== 0 || p.given || !what) continue;
      const item = items.find((i) => i.what === what && (what !== 'year' || !p.member))
        || { what, name: p.member ? `Membership: ${p.member}` : 'A Ko-fi purchase', line: '', price: '', kofi: '' };
      if (!out.length) out.push(el('h3', 'fr-heading', 'YOUR PURCHASES NOT USED YET'));
      const b = button('gift-item gift-mine', '', () => {
        this.item = item;
        this.purchaseRef = p.ref;
        this.code = '';
        this.peeked = null;
        this.peeking = false;
        this.giveNote = '';
        this.step = 'code';
        this.render();
      });
      b.setAttribute('aria-label', item.name);
      const words = el('span', 'gift-words-col');
      words.append(el('b', '', item.name), el('small', '', 'Bought already: no code to paste'));
      b.append(giftPicture(this.o.source, what, 'winter', 'gift-thumb'), words, icon('gift', 18));
      out.push(b);
    }
    this.bought.replaceChildren(...out);
    this.bought.hidden = !out.length;
  }

  renderList() {
    const words = this.search.input.value.trim().toLowerCase();
    const items = this.o.source.items().filter((i) => !words || `${i.name} ${i.line}`.toLowerCase().includes(words));
    const groupOf = (i) => (['four', 'year'].includes(kindOf(i.what)) ? 'BUNDLES' : kindOf(i.what) === 'match' ? 'MATCHING SKINS, TO MATCH WITH THEM'
      : kindOf(i.what) === 'skin' ? 'CONTROLLER SKINS' : 'LOOKS FOR THEIR STREAM');
    const out = [];
    let last = '';
    for (const it of items) {
      const g = groupOf(it);
      if (g !== last) out.push(el('h3', 'fr-heading', g));
      last = g;
      const b = button('gift-item', '', () => {
        this.item = it;
        this.purchaseRef = '';
        this.step = 'code';
        this.keep();
        if (this.code) this.check();
        this.render();
      });
      b.setAttribute('role', 'listitem');
      b.setAttribute('aria-label', `${it.name}, ${it.price}`);
      const words_ = el('span', 'gift-words-col');
      words_.append(el('b', '', it.name), el('small', '', it.line));
      b.append(giftPicture(this.o.source, it.what, 'winter', 'gift-thumb'), words_, el('span', 'gift-price', it.price));
      out.push(b);
    }
    if (!items.length) out.push(el('p', 'fr-soft gift-empty', this.o.source.listed || words ? 'Nothing by that name' : 'Loading the shop…'));
    this.list.replaceChildren(...out);
  }

  render() {
    if (!this.friend) return;
    const name = this.friend.name || 'your friend';
    this.title.textContent = `A gift for ${name}`;
    this.pickBox.hidden = this.step !== 'pick';
    this.codeBox.hidden = this.step !== 'code';
    if (this.step === 'pick') {
      this.intro.textContent = `Pick something from the Ko-fi shop. You pay for it on Ko-fi, Ko-fi e-mails you its code, and it goes to ${name} here, wrapped.`;
      this.renderBought();
      this.renderList();
      return;
    }
    const it = this.item;
    for (const e of [this.chosen, this.buyTitle, this.buy, this.buyNote, this.wrapTitle, this.papers, this.noteField, this.send, this.sendNote]) e.hidden = !it;
    // From a linked purchase: nothing to buy or paste
    const fromPurchase = !!this.purchaseRef;
    this.fromPurchase.hidden = !fromPurchase;
    for (const e of [this.buyTitle, this.buy, this.buyNote, this.codeTitle, this.codeRow]) if (fromPurchase) e.hidden = true;
    if (!fromPurchase) this.codeTitle.hidden = this.codeRow.hidden = false;
    this.wrapTitle.querySelector('.gift-step-n').textContent = fromPurchase ? '1' : '3';
    this.giveSaid.textContent = this.giveNote || '';
    this.giveSaid.hidden = !this.giveNote;
    if (!this.giveSaid.isConnected) this.send.after(this.giveSaid);
    if (it) {
      const words = el('span', 'gift-words-col');
      words.append(el('b', '', it.name), el('small', '', this.purchaseRef ? `Bought already${it.line ? ` · ${it.line}` : ''}` : `${it.price} · ${it.line}`));
      const change = this.o.pillButton('', 'Change', '', () => {
        this.step = 'pick';
        this.render();
      });
      this.chosen.replaceChildren(giftPicture(this.o.source, it.what, this.design, 'gift-thumb'), words, change);
      this.buy.set(`Buy on Ko-fi · ${it.price}`, 'enter');
      // The way on while there is no code yet; then the code's turn
      this.buy.classList.toggle('brand', !this.code);
      // Bought as an option of the look's item: which one to choose there; a matching set's codes
      this.buyNote.textContent = kindOf(it.what) === 'match'
        ? (it.of === 4 ? 'Ko-fi e-mails you four codes after paying: one is yours, each of the others goes to a friend. Paste one of those here.'
          : `Ko-fi e-mails you two codes after paying: one is yours, the other goes to ${name}. Paste that one here.`)
        : `${it.option ? `On Ko-fi, choose “${it.option}”. ` : ''}Ko-fi e-mails you the code after paying: don't redeem it yourself, it's theirs.`;
      this.noteField.input.placeholder = `A few words for ${name} (optional)`;
      this.send.set(this.sending && fromPurchase ? 'Wrapping…' : `Send the gift to ${name}`, 'gift');
      this.send.disabled = !this.canSend();
      this.sendNote.textContent = `It goes into your chat, sealed like every message. ${name} opens it with one click and gets it on up to six of their devices.`;
      for (const b of this.paperButtons) b.classList.toggle('on', b.dataset.design === this.design);
    }
    this.codeTitle.querySelector('.gift-step-n').textContent = it ? '2' : '1';
    const f = this.peeked ? this.peeked.fits : '';
    const holds = this.holdsItem();
    const typed = this.codeField.input.value.trim();
    this.status.className = `gift-status ${f === 'ok' ? 'good' : f === 'used' || this.peeking ? 'soft' : 'bad'}`;
    this.status.textContent = this.peeking ? 'Looking at the code…'
      : this.code.length !== 19 ? (typed.length >= 16 ? 'That\'s no code: a code has 16 letters and digits.' : '')
        : f === 'ok' ? `✓ The code for ${it ? it.name : 'this gift'}, not used yet.`
          : f === 'used' ? `This code is in use already: ${name} would share it with whoever uses it now (it works on six installations).`
            : f === 'other' ? (holds ? `This code is for ${holds.name}.` : 'This code is for something else.')
              : f === 'unknown' ? 'This code isn\'t known. Check it against the e-mail.'
                : f === 'replaced' ? 'This code was replaced by a newer one. Use the code from the newest e-mail.' : '';
    this.status.hidden = !this.status.textContent || fromPurchase;
    this.instead.hidden = !(f === 'other' && holds);
    if (holds) this.instead.set(`Give ${holds.name} instead`, '');
    this.pickWhat.hidden = !(!it && this.code.length === 19 && !this.peeking && !holds);
  }
}

function step(n, text) {
  const h = el('div', 'gift-step');
  h.append(el('span', 'gift-step-n', String(n)), el('b', '', text));
  return h;
}
