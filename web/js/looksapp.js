// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins in the phone, tablet and TV apps (looks.html, mobile/): the page's own page of
// that name (skinsdialog.js: the stage, the Controller shape, the free colours, the supporter key)
// with what only the apps have, as the desktop app's SkinsPage.qml: the project's skins to wear,
// try on and choose, and codes bought on Ko-fi. The app does what needs keys and files: it checks
// supporter keys and skin files, keeps this installation's key and owner token, fetches from the
// looks server without a page's Origin, and takes one's look into the next session.
//
// With ?part=style it is Settings › Your style instead (the desktop's StylePage.qml): one's nameplate, entrance
// and emotes, without the controller.
//
//   page -> app  {type: 'call', id, name, args}  answered with ctLooksDone(id, result):
//                  identity -> {owner, inst}       this installation's owner token and public key
//                  fetch {url, body} -> {status, text}   to the looks server (POST with a body, else GET)
//                  skinFile {id, version} -> {ok, data}  a skin's file, kept and checked by the app
//                  checkSupporter {key} -> {valid, until, why}
//                  setLook {kind, colour, colourDs4, colourXb, shape, skin, version, supporterKey}
//                  setProofs {proofs}             the looks server's proofs of what this installation bought
//                  setPlate {id}                  one's nameplate ('' for none): friends and the next session see it
//                  setEntrance {id}               the entrance one arrives in ('' for Pop in), from the next session on
//                  entranceFile {id} -> {ok, data}  a premium entrance's file, fetched and checked by the app
//                                                 (ct_entrance_check), for the stage that shows it
//                  emoteSettings -> {packs, pack, wheel}  the emote packs one may send, the one the keys and the
//                                                 controller send from, and emotes from the controller on or off
//                  setEmotePack {id}, setEmoteWheel {on}  Your style's choices, for every session (and the one now)
//                  emotePackFile {id} -> {ok, data}  a premium emote pack's file, fetched and checked by the app
//                                                 (ct_emote_pack_check), for its pictures here (also the shop's)
//                  openSettings {page}            another page of the app's Settings ("style", "skins")
//                  open {url}                     a link (Ko-fi), outside the app
//                  redeemed {code, ok, note}      what ctLooks.redeem() said (a gift from a friend: the app
//                                                 hands it on to the friends page, ctFriends.giftOpened)
//                {type: 'close'}
//                {type: 'plateArtWanted', id, part}  what decorates a nameplate's ring (platesart.js): the app
//                                                fetches its file ("base" or "large"), checks it
//                                                (ct_plate_art_check) and hands it over with ctLooks.plateArt(base64)
//   app -> page  ctLooks.pad({buttons, l2, r2, lx, ly, rx, ry}), ctLooks.held(kind),
//                ctLooks.redeem(code)            a code to redeem now (a friend's gift), shown at Bought on Ko-fi
//                ctLooks.plateArt(base64)        a nameplate's pictures file, checked by the app (after a plateArtWanted)
//                ctLooks.back() -> bool          the remote's Back: the page's window on top closes (as
//                                                Escape); false when none was open (the app's Back then)

import { el } from './dom.js';
import './insettings.js';
import { group, pill, row } from './setparts.js';
import { Skins } from './skins.js';
import { SkinsDialog } from './skinsdialog.js';
import { SkinPadView } from './skinpad.js';
import { readSkinBody } from './skinrender.js';
import { REDEEMED_KEY, nextLook, parseList } from './live/lookpacks.js';
import { parseSets, withSet } from './skinsets.js';
import { teaserCard } from './live/lookcards.js';
import { cancelDialog, moveIn, topDialog } from './padnav.js';
import { KofiLink, stateOf, whatOfPurchase } from './kofilink.js';
import { addPlates, allPlates, nameplateOf, sold } from './nameplates.js';
import { plateFrame, plateName } from './plateview.js';
import { addCheckedPlateArt, setPlateArtSource } from './platesart.js';
import { KEY_ENTRANCE, entranceGroup, entranceIdForm, wearableEntrances } from './entrancechooser.js';
import { addEntrance, readEntranceBody, setEntranceSource } from './entrancefiles.js';
import { entranceEarned } from './entrancemotion.js';
import { keepOwned, ownedFrom, ownedOfProofs } from './ownedhere.js';
import { addEmotePack, onEmotePacks, readEmotePackBody, setEmotePackSource, wantEmotePack } from './emotepacks.js';
import { emotesGroup } from './styledialog.js';

/** Which part of the page: Controller skins, or Settings › Your style (?part=style). */
const PART = new URLSearchParams(location.search).get('part') === 'style' ? 'style' : 'skins';
import { ShopView } from './shopview.js';
import { GiftSource } from './friends/giftview.js';

const LOOKS_URL = 'https://gamernova.net/api/psrpt_looks.php';
const KOFI_SHOP = 'https://ko-fi.com/crypto90/shop';
const KOFI_PACK = 'https://ko-fi.com/s/d33b0bdbf8';
const KEY_SKIN = 'ct.skins.skin';
const KEY_OWNED = 'ct.skins.owned';
const KEY_CODES = 'ct.skins.codes';
const KEY_FROM_CODE = 'ct.supporter.fromCode';
const KEY_PROOFS_AT = 'ct.skins.proofsAt';
const KEY_PLATE = 'ct.skins.plate';
const KEY_PLATES = 'ct.skins.plates';
const KEY_ENTRANCES = 'ct.skins.entrances';
/** What the looks server's proofs name (ownedhere.js), kept for the list of what this app owns. */
const KEY_PROVEN = 'ct.skins.proven';

/**
 * What the looks server's proofs say this installation owns of a kind ("plate:<id>", "entrance:<id>"): read
 * from the proofs' own words for the list here; the app checks each proof's signature before a session
 * shows it (ct_plate_owned and ct_session_set_plate, ct_entrance_owned and ct_session_set_entrance).
 */
function idsOfProofs(proofs, kind) {
  const out = new Set();
  const item = new RegExp(`^${kind}:([a-z0-9][a-z0-9-]{0,31})$`);
  for (const proof of Array.isArray(proofs) ? proofs : []) {
    const parts = typeof proof === 'string' && proof.startsWith('psrpt-o1.') ? proof.slice(9).split('.') : [];
    if (parts.length !== 2) continue;
    try {
      const payload = JSON.parse(atob(parts[0].replace(/-/g, '+').replace(/_/g, '/')));
      const m = typeof payload.item === 'string' ? item.exec(payload.item) : null;
      if (m && !(payload.exp && payload.exp * 1000 < Date.now())) out.add(m[1]);
    } catch (e) {
      // not one
    }
  }
  return [...out];
}

/** The nameplates the looks server's proofs say this installation owns ("plate:<id>"). */
export function platesOfProofs(proofs) {
  return idsOfProofs(proofs, 'plate');
}

/** The entrances the looks server's proofs say this installation owns ("entrance:<id>"; never Pop in). */
export function entrancesOfProofs(proofs) {
  return idsOfProofs(proofs, 'entrance').filter(entranceIdForm);
}
const FAMILIES = [['look', 'From our looks'], ['friends', 'Earned with friends'], ['matching', 'Matching, for friends'], ['classic', 'Inspired by classics'], ['own', 'Our own']];
const EARNED_NOTE = 'Never sold, not even to supporters: the controller skin of the Kindred set, yours with all of the set once three friends you invited to ControlTogether have played with you.';
const EARNED_HOW = 'Earned, never sold: invite three friends, and once they have played with you, it is yours.';
/** A skin earned, never sold (Kindred, of Bring your friends' set): never chosen with credits either. */
const earned = (s) => !!s && s.earned === true;
const MATCHING_NOTE = 'Sets of skins that belong together, for two or for four. One item brings a code for each of you, and every code holds the whole set: each picks a skin of it, and you match in every session.';

/** A matching skin: one of a set, had only with its set (a code for each friend). */
const inSet = (s) => !!s && typeof s.set === 'string' && s.set.length > 0;
/** A set's item on Ko-fi, as the shop has it: 5 € for two, 9 € for four. */
const setPrice = (of) => (of === 4 ? '9 €' : '5 €');
const setUrl = (s) => (s && s.setKofi ? `https://ko-fi.com/s/${s.setKofi}` : KOFI_SHOP);

/** The sets of a list of skins, in the list's order: [{set, name, of, kofi, about, members}]. */
export function setsOf(list) {
  const out = [];
  const at = new Map();
  for (const s of list) {
    if (!inSet(s)) continue;
    if (!at.has(s.set)) {
      at.set(s.set, out.length);
      out.push({ set: s.set, name: s.setName || s.set, of: s.setOf || 2, kofi: s.setKofi || '', about: s.setAbout || '', members: [] });
    }
    out[at.get(s.set)].members.push(s);
  }
  return out;
}

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (window.CtNative) {
    window.CtNative.post(JSON.stringify(message));
  }
}

let seq = 0;
const waiting = new Map();
window.ctLooksDone = (id, result) => {
  const done = waiting.get(id);
  if (!done) return;
  waiting.delete(id);
  done(typeof result === 'string' ? JSON.parse(result || 'null') : result);
};

// The app fetches and checks the nameplates' pictures (the web view may not check their signature);
// the frames draw themselves again once they are here (plateview.js, onPlateArt)
setPlateArtSource((id, part) => post({ type: 'plateArtWanted', id, part }));

function call(name, args = {}) {
  return new Promise((resolve) => {
    const id = ++seq;
    waiting.set(id, resolve);
    post({ type: 'call', id, name, args });
    setTimeout(() => {
      if (waiting.delete(id)) resolve(null);
    }, 30000);
  });
}

function bytes(base64) {
  const text = atob(base64 || '');
  const out = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
  return out;
}

const form = (fields) => Object.entries(fields).map(([k, v]) => encodeURIComponent(k) + '=' + encodeURIComponent(v)).join('&');

/** A Ko-fi code as typed: "XXXX-XXXX-XXXX-XXXX", or "" when it is none. */
function shopCode(text) {
  const t = String(text || '').toUpperCase().replace(/[^0-9A-Z]/g, '');
  return /^[2-9A-HJ-NP-Z]{16}$/.test(t) ? t.match(/.{4}/g).join('-') : '';
}

// The page checks supporter keys itself where its web view can, else here, through the app
globalThis.ctCheckSupporterKey = async (key) => (await call('checkSupporter', { key })) || { valid: false, why: 'The key could not be checked.' };

/** One's look as the page keeps it, and in the apps also a skin of the project's. */
class AppSkins extends Skins {
  get skin() {
    return this.get(KEY_SKIN, '');
  }

  setSkin(id) {
    this.set(KEY_SKIN, id || null);
    if (id) this.set('psrpt.skins.mine', null);
    this.changed();
  }

  setMine(value) {
    this.set(KEY_SKIN, null);
    super.setMine(value);
  }

  setOwnColour(shape, folder) {
    this.set(KEY_SKIN, null);
    super.setOwnColour(shape, folder);
  }

  get owned() {
    try {
      const list = JSON.parse(this.get(KEY_OWNED, '[]'));
      return Array.isArray(list) ? list.filter((x) => typeof x === 'string') : [];
    } catch (e) {
      return [];
    }
  }

  addOwned(ids) {
    const all = new Set(this.owned);
    for (const id of ids || []) if (typeof id === 'string') all.add(id);
    this.set(KEY_OWNED, JSON.stringify([...all]));
  }

  /** code -> skins it may still choose */
  get codes() {
    try {
      const c = JSON.parse(this.get(KEY_CODES, '{}'));
      return c && typeof c === 'object' ? c : {};
    } catch (e) {
      return {};
    }
  }

  setCode(code, credits) {
    const c = this.codes;
    c[code] = Math.max(0, Number(credits) || 0);
    this.set(KEY_CODES, JSON.stringify(c));
  }

  /** A supporter key, or a Ko-fi code typed into its field: the code is redeemed instead. */
  async setSupporterKey(key) {
    const code = shopCode(key);
    if (code) {
      const said = await page.redeem(code);
      return { valid: false, why: said };
    }
    this.set(KEY_FROM_CODE, null);
    return super.setSupporterKey(key);
  }
}

const skins = new AppSkins();
// A premium entrance's drawings and sound for the stage: its file from the app, fetched and checked there
// (the web view cannot check Ed25519), as the phones' display gets it (hudapp.js)
setEntranceSource(async (id) => {
  const f = await call('entranceFile', { id });
  const read = f && f.ok ? await readEntranceBody(bytes(f.data)) : null;
  if (read && read.entrance && read.entrance.id === id) addEntrance(read.entrance);
});

class Page {
  constructor() {
    this.list = null; // the looks server's skins: [{id, name, version, family, kofi, about}]
    this.earnedLooks = new Set();
    this.listError = '';
    this.read = new Map(); // id -> the skin, read (null while it is fetched)
    this.tryOn = '';
    this.note = '';
    this.identity = null;
    // Purchases linked by e-mail (docs/kofi-link.md): listed, and used here without a code
    this.kofi = new KofiLink((fields) => this.server(fields));
    this.looksNames = {};
    /** The looks server's entrances ({id, name, look, earned, kofi}), for the entrance's tiles. */
    this.listedEntrances = [];
    this.pad = null;
    this.held = 0;
    this.dialog = new SkinsDialog({ open: true, addEventListener() {} }, document.getElementById('skins-body'), skins, {
      onChange: () => this.changed(),
      heldKind: () => this.held,
      ownPad: () => this.pad,
      stageView: (shape) => this.stageView(shape),
      skinChosen: () => !!this.worn,
      extraGroups: () => this.groups(),
    });
  }

  /** The skin worn: one's choice, while it is one's own and its file is here. */
  get worn() {
    const id = skins.skin;
    return id && this.owns(id) ? id : '';
  }

  owns(id) {
    // A supporter has every skin, but an earned one (Kindred, an earned look's skin) only as anybody else
    // does: by its code's proof
    const skin = (this.list || []).find((x) => x.id === id);
    const earnedOne = id === 'kindred' || earned(skin) || !!(skin && this.earnedLooks.has(skin.look));
    return (skins.supporter && !earnedOne) || skins.owned.includes(id);
  }

  credits() {
    return Object.values(skins.codes).reduce((a, b) => a + (Number(b) || 0), 0);
  }

  changed() {
    this.draw();
    this.push();
    this.noteOwned();
  }

  /** The things the proofs name, kept with those of earlier proofs. */
  keepProven(proofs) {
    const had = this.proven;
    const now = [...new Set([...had, ...ownedOfProofs(proofs)])];
    if (now.length !== had.length) skins.set(KEY_PROVEN, JSON.stringify(now));
  }

  get proven() {
    try {
      const v = JSON.parse(skins.get(KEY_PROVEN, '[]'));
      return Array.isArray(v) ? v.filter((x) => typeof x === 'string') : [];
    } catch (e) {
      return [];
    }
  }

  /** The looks redeemed here, by their ids. */
  get redeemedLooks() {
    try {
      const v = JSON.parse(skins.get(REDEEMED_KEY, '[]'));
      return Array.isArray(v) ? v.filter((id) => typeof id === 'string') : [];
    } catch (e) {
      return [];
    }
  }

  /** What this app owns: for its friends panel to tell the friends (ownedhere.js), and the shop's "Yours". */
  ownedNow() {
    const o = ownedFrom({ skins: skins.owned, looks: this.redeemedLooks, plates: this.ownedPlates, supporter: !!skins.supporter });
    return { items: [...new Set([...o.items, ...this.proven])].sort(), all: o.all };
  }

  noteOwned() {
    keepOwned(this.ownedNow());
  }

  /**
   * The shop for oneself (shopview.js): on a shelf, or at one thing's page. Its list, pictures and
   * peeks come through the app (call fetch, binary for pictures), as the rest of this page's.
   */
  openShop(only = '', what = '') {
    if (!this.shop) {
      const fetchFn = async (url, init = {}) => {
        const r = await call('fetch', { url: String(url), body: init.body ? String(init.body) : '', binary: !!init.binary });
        const status = r ? Number(r.status) || 0 : 0;
        return { ok: status >= 200 && status < 300, status, text: async () => (r && r.text) || '',
          arrayBuffer: async () => (r && r.base64 ? bytes(r.base64).buffer : new ArrayBuffer(0)) };
      };
      this.shop = new ShopView({
        source: new GiftSource(fetchFn, LOOKS_URL),
        open: (url) => call('open', { url }),
        kofi: this.kofi,
        redeem: async (code) => {
          const text = await this.redeem(code);
          return { ok: !this.noteFailed, text };
        },
        use: async (ref) => {
          await this.usePurchase(ref);
          return { answer: { ok: !this.noteFailed } };
        },
        owns: (w) => this.ownedNow().items.includes(w),
        supporter: () => !!skins.supporter,
        wear: () => this.changed(),
        closed: () => this.changed(),
      });
      document.body.append(this.shop.el);
    }
    this.shop.start({ mode: 'me', only, what, who: this.me || null });
    // Your name and picture, for the nameplates, whole sets and entrances (the app's own; again: they may have changed)
    call('me').then((m) => {
      const me = m && (m.name || m.avatar) ? { name: String(m.name || ''), picture: /^data:image\/(jpeg|png);base64,/.test(m.avatar || '') ? m.avatar : '' } : null;
      if (!me || (this.me && this.me.name === me.name && this.me.picture === me.picture)) return;
      this.me = me;
      if (this.shop && this.shop.setWho) this.shop.setWho(me);
    });
  }

  draw() {
    if (PART === 'style') {
      document.getElementById('skins-body').replaceChildren(...this.groups());
      return;
    }
    this.dialog.draw();
  }

  /** One's look for the next session, to the app. */
  async push() {
    const id = this.worn;
    const entry = id && this.list ? this.list.find((s) => s.id === id) : null;
    const look = id && entry ? { kind: 2, skin: id, version: entry.version } : { ...(await skins.ownLook()), skin: '', version: 0 };
    call('setLook', {
      kind: look.kind || 0,
      colour: look.colour || '',
      colourDs4: look.colourDs4 || '',
      colourXb: look.colourXb || '',
      shape: skins.shape,
      skin: look.skin || '',
      version: look.version || 0,
      supporterKey: skins.supporterKey,
    });
  }

  stageView(shape) {
    const id = this.tryOn || this.worn;
    const skin = id ? this.read.get(id) : null;
    return skin ? new SkinPadView(skin, shape, 0.4) : null;
  }

  // ------------------------------------------------------------ the looks server

  async server(fields) {
    if (!this.identity) this.identity = await call('identity');
    const id = this.identity || {};
    const r = await call('fetch', { url: LOOKS_URL, body: form({ v: 1, owner: id.owner || '', inst: id.inst || '', ...fields }) });
    let answer = null;
    try {
      answer = r && r.text ? JSON.parse(r.text) : null;
    } catch (e) {
      answer = null;
    }
    return { status: r ? r.status : 0, answer };
  }

  /** What a code's answer gives (redeem and choose answer the same): as the desktop app takes it. */
  take(code, a) {
    skins.addOwned(a.skins);
    // Its looks stay installable here, also once removed (Settings › Stream scenes › Look › From the project)
    if (Array.isArray(a.looks) && a.looks.length) {
      const had = (() => {
        try {
          const v = JSON.parse(skins.get(REDEEMED_KEY, '[]'));
          return Array.isArray(v) ? v : [];
        } catch (e) {
          return [];
        }
      })();
      skins.set(REDEEMED_KEY, JSON.stringify([...new Set([...had, ...a.looks.filter((id) => typeof id === 'string')])]));
    }
    skins.setCode(code, a.skin_credits || 0);
    if (Array.isArray(a.proofs) && a.proofs.length) {
      call('setProofs', { proofs: a.proofs });
      this.keepPlates(platesOfProofs(a.proofs));
      this.keepEntrances(entrancesOfProofs(a.proofs));
      this.keepProven(a.proofs);
    }
    if (Array.isArray(a.plates)) this.keepPlates(a.plates.filter((id) => typeof id === 'string' && /^[a-z0-9][a-z0-9-]{0,31}$/.test(id)));
    if (Array.isArray(a.entrances)) this.keepEntrances(a.entrances.filter(entranceIdForm));
    if (a.member === 'active' && a.key && (!skins.supporter || skins.get(KEY_FROM_CODE, ''))) {
      skins.set(KEY_FROM_CODE, '1');
      super_setKey(a.key);
    }
  }

  failure(status, a) {
    const c = a && a.code;
    if (c === 'full') return 'This code is in use on as many installations as it may be. Use it there, or move it here from the desktop app.';
    if (c === 'replaced' || status === 410) return 'This code was replaced by a new one: look for it in your e-mail.';
    if (c === 'none') return 'This code has no choices left.';
    if (c === 'covered') return 'This skin is yours already.';
    if (status === 404) return 'There is no such code, or the skin is not out yet.';
    if (status === 429) return 'Too many tries today. Try again tomorrow.';
    if (!status) return 'The looks server could not be reached.';
    return (a && a.error) || 'That did not work.';
  }

  async redeem(code) {
    const { status, answer } = await this.server({ action: 'redeem', code });
    this.noteFailed = !answer || !answer.ok;
    if (!answer || !answer.ok) {
      this.note = this.failure(status, answer);
    } else {
      this.take(code, answer);
      const n = (answer.skins || []).length;
      const credits = answer.skin_credits || 0;
      this.note = answer.member === 'active' ? 'Your membership is in: every skin is yours, and the others see the heart next to your name.'
        : credits ? `Redeemed: choose ${credits} skin${credits === 1 ? '' : 's'} below.`
          : n ? `Redeemed: ${n} skin${n === 1 ? ' is' : 's are'} yours.` : 'Redeemed.';
      if (Array.isArray(answer.looks) && answer.looks.length) {
        this.note += ' Your looks wait under Settings › Stream scenes › Look › From the project.';
      }
    }
    this.changed();
    return this.note;
  }

  async choose(id) {
    const code = Object.keys(skins.codes).find((c) => skins.codes[c] > 0);
    if (!code) return;
    // A purchase used through the e-mail link has no code here: chosen by its ref
    const which = code.startsWith('ref:') ? { ref: code.slice(4) } : { code };
    const { status, answer } = await this.server({ action: 'choose', ...which, skin: id });
    if (!answer || !answer.ok) {
      this.note = this.failure(status, answer);
    } else {
      this.take(code, answer);
      this.tryOn = '';
      skins.setSkin(id);
      this.note = 'It is yours now.';
    }
    this.changed();
  }

  /** On opening: codes with choices left again (another installation may have chosen), proofs now and then. */
  async sync() {
    for (const [code, credits] of Object.entries(skins.codes)) {
      if (!(credits > 0)) continue;
      const { answer } = await this.server(code.startsWith('ref:') ? { action: 'use', ref: code.slice(4) } : { action: 'redeem', code });
      if (answer && answer.ok) this.take(code, answer);
    }
    if (this.kofi.linked) await this.kofi.refresh();
    const at = Number(skins.get(KEY_PROOFS_AT, '0')) || 0;
    if ((skins.owned.length || Object.keys(skins.codes).length || skins.supporter || this.ownedPlates.length || this.ownedEntrances.length)
      && Date.now() - at > 6 * 3600 * 1000) {
      // With the supporter key (to the project's own server only): also the supporter's proof, which a
      // Hello carries instead of the key; the app keeps it with the others
      const { answer } = await this.server({ action: 'proof', ...(skins.supporter ? { key: skins.supporterKey } : {}) });
      if (answer && answer.ok && Array.isArray(answer.proofs) && answer.proofs.length) {
        call('setProofs', { proofs: answer.proofs });
        this.keepPlates(platesOfProofs(answer.proofs));
        this.keepEntrances(entrancesOfProofs(answer.proofs));
        this.keepProven(answer.proofs);
        skins.set(KEY_PROOFS_AT, String(Date.now()));
      }
    }
    this.changed();
  }

  async load() {
    const r = await call('fetch', { url: LOOKS_URL + '?v=1' });
    try {
      const a = JSON.parse(r && r.text);
      // A matching skin with its set's name, size and Ko-fi item (a set the list does not have is none)
      const sets = parseSets(a);
      this.list = Array.isArray(a.skins) ? a.skins.filter((s) => s && typeof s.id === 'string').map((s) => withSet(s, sets)) : [];
      // The looks' own nameplates, out with their looks (nameplates.js draws them from these data)
      addPlates(a.plates);
      // The entrances out: the apps' own and the looks' own (entrancechooser.js)
      this.listedEntrances = Array.isArray(a.entrances) ? a.entrances.filter((e) => e && typeof e.id === 'string') : [];
      for (const l of Array.isArray(a.looks) ? a.looks : []) if (l && typeof l.id === 'string') this.looksNames[l.id] = String(l.name || l.id);
      // Earned looks (Kindred): their skins are never a supporter's
      this.earnedLooks = new Set((Array.isArray(a.looks) ? a.looks : []).filter((l) => l && l.earned === true).map((l) => l.id));
      // The skin of next week's look: its tease and the look's day and hint, nothing that names it
      this.nextRaw = parseList(a).next;
      this.listError = '';
    } catch (e) {
      this.list = this.list || [];
      this.listError = 'The list of skins could not be reached.';
    }
    this.draw();
    // Each skin's file, for its picture: a few at a time, the one worn first
    const queue = [...this.list].sort((a, b) => (b.id === skins.skin) - (a.id === skins.skin));
    const next = async () => {
      const s = queue.shift();
      if (!s) return;
      if (!this.read.has(s.id)) {
        this.read.set(s.id, null);
        const f = await call('skinFile', { id: s.id, version: s.version });
        const read = f && f.ok ? await readSkinBody(bytes(f.data)) : null;
        if (read && read.skin) {
          this.read.set(s.id, read.skin);
          // its card filled in place (the page drawn anew only for the skin worn or tried on: its stage)
          if (!this.fillCard(s.id) || s.id === skins.skin || s.id === this.tryOn) this.scheduleDraw();
        } else {
          this.read.delete(s.id);
        }
      }
      await next();
    };
    await Promise.all([next(), next(), next(), next()]);
    this.push();
  }

  scheduleDraw() {
    if (this.drawTimer) return;
    this.drawTimer = setTimeout(() => {
      this.drawTimer = 0;
      this.draw();
    }, 600);
  }

  // ------------------------------------------------------------ the groups

  groups() {
    if (PART === 'style') return [this.platesGroup(), this.entrancesGroup(), this.emotesGroup()];
    return [this.skinsGroup(), this.styleLinkGroup(), this.codesGroup()];
  }

  /** Controller skins: one's nameplate, entrance and emotes are on Your style, a page of their own. */
  styleLinkGroup() {
    return group('Nameplate, entrance and emotes', [row({
      title: 'Your style',
      textMin: 150,
      subtitle: 'Your nameplate, how you arrive in a session and your emotes have a page of their own.',
      controls: [pill('ghost', 'Open Your style', '', () => call('openSettings', { page: 'style' }))],
    })]);
  }

  // ------------------------------------------------------------ the emotes

  /** What the app keeps of one's emotes: the packs one may send, the one in use, emotes from the controller. */
  async loadEmotes() {
    const r = await call('emoteSettings');
    const packs = r && Array.isArray(r.packs) && r.packs.length ? r.packs.filter((id) => typeof id === 'string') : ['free'];
    this.emotes = { packs: packs.includes('free') ? packs : ['free', ...packs], pack: (r && r.pack) || 'free', wheel: !r || r.wheel !== false };
    for (const id of this.emotes.packs) wantEmotePack(id);
    this.draw();
  }

  emotesGroup() {
    const e = this.emotes || { packs: ['free'], pack: 'free', wheel: true };
    return emotesGroup({
      packs: e.packs,
      chosen: e.pack,
      choose: (id) => {
        if (!this.emotes) return;
        this.emotes.pack = id;
        call('setEmotePack', { id });
        this.draw();
      },
      wheel: e.wheel,
      setWheel: (on) => {
        e.wheel = on;
        call('setEmoteWheel', { on });
      },
      shop: () => this.openShop('emotes'),
    });
  }

  // ------------------------------------------------------------ the nameplate

  /** The nameplates bought here (by their proofs, or a code's answer); a supporter has every one. */
  get ownedPlates() {
    try {
      const v = JSON.parse(skins.get(KEY_PLATES, '[]'));
      return Array.isArray(v) ? v.filter((id) => typeof id === 'string' && /^[a-z0-9][a-z0-9-]{0,31}$/.test(id)) : [];
    } catch (e) {
      return [];
    }
  }

  keepPlates(ids) {
    if (!ids.length) return;
    skins.set(KEY_PLATES, JSON.stringify([...new Set([...this.ownedPlates, ...ids])]));
  }

  ownsPlate(id) {
    // A supporter has every one sold; Kindred (Bring your friends) only by its proof
    return !id || (skins.supporter && sold(id)) || this.ownedPlates.includes(id);
  }

  /** The nameplate worn: one's choice, while it is one's own. */
  get plate() {
    const id = skins.get(KEY_PLATE, '');
    return nameplateOf(id) && this.ownsPlate(id) ? id : '';
  }

  setPlate(id) {
    skins.set(KEY_PLATE, id);
    call('setPlate', { id });
    this.draw();
  }

  platesGroup() {
    const supporter = skins.supporter;
    const rows = [row({
      title: 'Your nameplate',
      textMin: 150,
      subtitle: supporter ? 'A frame round your picture and your name in its colours: your friends see it, and everybody you play with. As a supporter every nameplate is yours.'
        : 'A frame round your picture and your name in its colours: your friends see it, and everybody you play with. Yours show here; every one is in the Shop.',
      controls: [pill(supporter ? 'ghost' : 'brand', 'Shop', 'gift', () => this.openShop('plates'))],
    })];
    const g = group('Nameplate', rows);
    const grid = el('div', 'plate-grid');
    grid.setAttribute('role', 'radiogroup');
    grid.setAttribute('aria-label', 'Your nameplate');
    const worn = this.plate;
    // One's own (the apps' and the looks' the server listed): the others are in the shop
    for (const id of ['', ...Object.keys(allPlates())]) if (!id || this.ownsPlate(id)) grid.append(this.plateTile(id, worn));
    g.card.append(grid);
    return g;
  }

  plateTile(id, worn) {
    const owned = this.ownsPlate(id);
    const chosen = worn === id;
    const plate = nameplateOf(id);
    const name = plate ? plate.name : 'None';
    const b = el('button', 'plate-tile' + (chosen ? ' chosen' : '') + (owned ? '' : ' locked'));
    b.type = 'button';
    b.setAttribute('role', 'radio');
    b.setAttribute('aria-checked', chosen ? 'true' : 'false');
    const earned = !!id && !sold(id);
    b.setAttribute('aria-label', owned ? name : earned ? `${name}, not yours yet: bring three friends` : `${name}, not yours yet: 2 € on Ko-fi`);
    const face = el('span', 'plate-face');
    const disc = el('span', 'plate-disc');
    face.append(disc);
    const frame = plateFrame(id, 52, { hover: b });
    if (frame) face.append(frame);
    const label = plateName(el('b', 'plate-name', name), id);
    const line = el('small', 'plate-line', chosen ? 'In use' : owned ? 'Use' : earned ? 'Bring 3 friends' : '2 € · Ko-fi');
    b.append(face, label, line);
    b.addEventListener('click', () => {
      if (owned) {
        if (!chosen) this.setPlate(id);
      } else if (!earned) this.openShop('', `plate:${id}`);
    });
    return b;
  }

  // ------------------------------------------------------------ the entrance

  /** The entrances bought or earned here (by their proofs, or a code's answer); a supporter has every one but Kindred. */
  get ownedEntrances() {
    try {
      const v = JSON.parse(skins.get(KEY_ENTRANCES, '[]'));
      return Array.isArray(v) ? v.filter(entranceIdForm) : [];
    } catch (e) {
      return [];
    }
  }

  keepEntrances(ids) {
    if (!ids.length) return;
    skins.set(KEY_ENTRANCES, JSON.stringify([...new Set([...this.ownedEntrances, ...ids])]));
  }

  ownsEntrance(id) {
    if (!id) return true;
    // A supporter has every one sold; Kindred (Bring your friends), or one the server marks earned, only by its proof
    const listed = (this.listedEntrances || []).find((e) => e.id === id);
    const earned = entranceEarned(id) || !!(listed && listed.earned === true);
    return (skins.supporter && !earned) || this.ownedEntrances.includes(id);
  }

  /** The entrance worn: one's choice, while it is one's own; '' for Pop in. */
  get entrance() {
    const id = skins.get(KEY_ENTRANCE, '');
    return entranceIdForm(id) && this.ownsEntrance(id) ? id : '';
  }

  setEntrance(id) {
    skins.set(KEY_ENTRANCE, id);
    call('setEntrance', { id });
    this.draw();
  }

  entrancesGroup() {
    const supporter = skins.supporter;
    return entranceGroup({
      chosen: this.entrance,
      owns: (id) => this.ownsEntrance(id),
      list: wearableEntrances(this.listedEntrances),
      choose: (id) => this.setEntrance(id),
      get: (e) => this.openShop('', `entrance:${e.id}`),
      subtitle: supporter ? 'How you arrive when you come into a session: your picture and your name on its banner, with its light and its sound. As a supporter every entrance is yours; Kindred comes with Bring your friends.'
        : 'How you arrive when you come into a session: your picture and your name on its banner, with its light and its sound. Pop in is everybody\'s; the others 2 € each on Ko-fi, yours for good, or every one while you\'re a supporter.',
      controls: [pill('ghost', 'Shop', 'gift', () => this.openShop('entrances'))],
    });
  }

  skinsGroup() {
    const supporter = skins.supporter;
    const credits = this.credits();
    const intro = row({
      title: "The project's skins",
      textMin: 150,
      subtitle: supporter ? 'Every skin is yours as a supporter. Everybody in your sessions sees the one you wear.'
        : credits ? `You may choose ${credits} more skin${credits === 1 ? '' : 's'} with your code: try one on, then choose it. It stays yours.`
          : 'Your skins, on your controller in every session. Every skin is in the Shop: each 3 €, any four for 9 €, matching sets with a code for each friend 5 € for two or 9 € for four.',
      controls: [pill(supporter ? 'ghost' : 'brand', 'Shop', 'gift', () => this.openShop('skins'))],
    });
    const rows = [intro];
    const trying = this.tryOn ? (this.list || []).find((s) => s.id === this.tryOn) : null;
    if (trying) {
      const controls = [];
      if (earned(trying)) {
        // Earned by bringing friends: nothing to buy or choose
      } else if (inSet(trying)) {
        // A matching skin comes with its set: a code for each friend (the set's page in the shop)
        if (!this.owns(trying.id)) controls.push(pill('ghost', trying.setOf === 4 ? 'All four · 9 €' : 'Both · 5 €', 'gift', () => this.openShop('', `match:${trying.set}`)));
      } else {
        if (credits > 0 && !this.owns(trying.id)) controls.push(pill('primary', `Choose it · ${credits} left`, '', () => this.confirmChoose(trying)));
        if (!this.owns(trying.id)) controls.push(pill('ghost', 'Get it · 3 €', 'gift', () => this.openShop('', `skin:${trying.id}`)));
      }
      controls.push(pill('ghost', 'Take it off', '', () => {
        this.tryOn = '';
        this.draw();
      }));
      const codes = earned(trying) && !this.owns(trying.id) ? ` ${EARNED_HOW}`
        : inSet(trying) && !this.owns(trying.id) ? ` ${trying.setName}: ${trying.setOf === 4 ? 'four codes, one for you and three to give' : 'two codes, one for you and one to give'}.` : '';
      rows.push(row({ title: `Trying on ${trying.name}`, subtitle: (trying.about || 'On the stage above, on the controller everybody sees.') + codes, textMin: 150, controls }));
    }
    if (trying && this.confirming === trying.id) {
      rows.push(row({
        title: `Choose ${trying.name}?`,
        subtitle: "It becomes yours for good, on every installation of your code. This can't be changed.",
        textMin: 150,
        controls: [
          pill('primary', 'Choose it', 'check', () => {
            this.confirming = '';
            this.choose(trying.id);
          }),
          pill('ghost', 'Cancel', '', () => {
            this.confirming = '';
            this.draw();
          }),
        ],
      }));
    }
    if (this.note) rows.push(row({ title: '', subtitle: this.note }));
    const g = group('Controller skins', rows);
    if (this.list === null) g.card.append(el('p', 'skin-section-note', 'Looking for the skins…'));
    else if (this.listError) g.card.append(el('p', 'skin-section-note', this.listError));
    const nextSkin = nextLook(this.nextRaw);
    // One's own; with skins still to choose by a code, every one (tried on, then chosen); the rest is in the shop
    const shown = (sk) => credits > 0 || this.owns(sk.id);
    if (this.list && this.list.length && !this.list.some(shown)) {
      g.card.append(el('p', 'skin-section-note', 'No skins of your own yet. Browse them all in the Shop.'));
    }
    for (const [family, title] of FAMILIES) {
      const list = (this.list || []).filter((s) => (s.family || 'own') === family && shown(s));
      // The looks' skins start with the one of next week's look, teased, as the Look page does
      const teased = family === 'look' && !!nextSkin && !!nextSkin.skinTease;
      if (!list.length && !teased) continue;
      g.card.append(el('h4', 'skin-section', title));
      if (family === 'friends') g.card.append(el('p', 'skin-section-note', EARNED_NOTE));
      if (family === 'matching') {
        // By their set: the set first (its item: a code for each friend), then its skins
        g.card.append(el('p', 'skin-section-note', MATCHING_NOTE));
        for (const set of setsOf(list)) {
          if (set.about) g.card.append(el('p', 'skin-set-note', `${set.name} · ${set.about}`));
          const grid = el('div', 'skin-grid');
          grid.append(this.setCard(set), ...set.members.map((s) => this.card(s, credits)));
          g.card.append(grid);
        }
        continue;
      }
      const grid = el('div', 'skin-grid');
      if (teased) grid.append(teaserCard(nextSkin, { skin: true, supporter }));
      grid.append(...list.map((s) => this.card(s, credits)));
      g.card.append(grid);
    }
    return g;
  }

  /**
   * A skin's picture, drawn only once its card comes near the screen: dozens of skins drawn at once
   * are too much for a TV stick or a small phone.
   */
  lazyPicture(skin, shape) {
    const box = el('div', 'skin-card-wait');
    const draw = () => {
      if (box.firstChild) return;
      box.className = 'skin-card-lazy';
      box.append(new SkinPadView(skin, shape, 0.2).el);
    };
    if (typeof IntersectionObserver !== 'function') {
      draw();
      return box;
    }
    const seen = new IntersectionObserver((entries) => {
      if (!entries.some((e) => e.isIntersecting)) return;
      seen.disconnect();
      draw();
    }, { rootMargin: '300px 0px' });
    seen.observe(box);
    return box;
  }

  /** A skin's card waiting for its file: its picture now (once it comes near the screen). Whether one was there. */
  fillCard(id) {
    const skin = this.read.get(id);
    const wait = skin ? [...document.querySelectorAll('.skin-card-wait[data-skin]')].find((e) => e.dataset.skin === id) : null;
    if (!wait) return false;
    wait.replaceWith(this.lazyPicture(skin, this.dialog.shape));
    return true;
  }

  card(s, credits) {
    const skin = this.read.get(s.id);
    const shape = this.dialog.shape;
    let picture = skin ? this.lazyPicture(skin, shape) : null;
    if (!picture) {
      // a quiet placeholder until its file comes (mobileapp.css)
      picture = el('div', 'skin-card-wait');
      picture.dataset.skin = s.id;
    }
    const owned = this.owns(s.id);
    const inUse = this.worn === s.id;
    const line = inUse ? 'In use' : owned ? 'Use' : this.tryOn === s.id ? 'Trying on'
      : earned(s) ? 'Try it on · bring 3 friends'
        : inSet(s) ? (s.setOf === 4 ? 'Try it on · for four' : 'Try it on · for two')
        : credits > 0 && !skins.supporter ? 'Try it on · choose it' : 'Try it on · 3 €';
    return this.dialog.cardShell(picture, s.name, line, {
      chosen: inUse,
      // its file may come after the card is drawn: asked at the click
      onClick: inUse ? null : () => {
        if (!this.read.get(s.id)) return;
        if (owned) {
          this.tryOn = '';
          skins.setSkin(s.id);
          this.note = '';
          this.push();
        } else {
          this.tryOn = s.id;
          this.note = '';
          this.draw();
        }
      },
    });
  }

  /**
   * A set of matching skins as one card, two cards wide (as the app's SetCard): its skins side by
   * side, a pair turned to each other, four fanned out as a hand of cards; its name, and what its
   * item on Ko-fi brings. The whole card is its item on Ko-fi.
   */
  setCard(set) {
    const card = el('button', 'skin-card skin-set-card');
    card.type = 'button';
    const pic = el('div', `skin-set-picture of-${set.members.length > 2 ? 4 : 2}`);
    set.members.forEach((s, i) => {
      const skin = this.read.get(s.id);
      const slot = el('div', 'skin-set-pad');
      const at = i - (set.members.length - 1) / 2;
      slot.style.setProperty('--i', String(at));
      slot.style.setProperty('--a', String(Math.abs(at)));
      if (skin) slot.append(new SkinPadView(skin, this.dialog.shape, set.members.length > 2 ? 0.17 : 0.2).el);
      pic.append(slot);
    });
    const all = set.members.every((s) => this.owns(s.id));
    const line = all ? `Yours · to give: ${setPrice(set.of)} for ${set.of === 4 ? 'four' : 'two'} codes`
      : `${setPrice(set.of)} · a code for you, ${set.of === 4 ? 'three' : 'one'} to give`;
    const bar = el('div', 'skin-card-bar');
    const head = el('b', 'skin-card-name', set.name);
    head.append(el('span', 'skin-set-for', set.of === 4 ? 'For four' : 'For two'));
    bar.append(head, el('small', `skin-card-line${all ? '' : ' to-buy'}`, line));
    card.append(pic, bar);
    card.setAttribute('aria-label', `${set.name}. ${line}`);
    // The set's page in the shop: for oneself, or to give (its codes are one for each friend)
    card.addEventListener('click', () => this.openShop('', `match:${set.set}`));
    return card;
  }

  /** As the desktop app asks first: a choice cannot be undone. */
  confirmChoose(s) {
    this.confirming = s.id;
    this.draw();
  }

  /** A linked purchase used here: taken as its code's answer would be ("ref:<ref>" in place of the code). */
  async usePurchase(ref) {
    const { status, answer } = await this.kofi.use(ref);
    this.noteFailed = !answer || !answer.ok;
    if (this.noteFailed) this.note = this.failure(status, answer);
    else {
      this.take(`ref:${ref}`, answer);
      this.note = answer.skin_credits ? `It's yours here: choose ${answer.skin_credits} skin${answer.skin_credits === 1 ? '' : 's'} below.` : 'It\'s yours here.';
    }
    await this.kofi.refresh();
    this.changed();
  }

  /** A purchase's name: its skins' and looks' names, a pack, a membership. */
  purchaseName(p) {
    if (p.member) return `Membership: ${p.member}`;
    const skinName = (id) => ((this.list || []).find((s) => s.id === id) || {}).name || id;
    // One of a set's codes: the set's name, as its gift says it
    const ofSet = p.set ? (this.list || []).find((s) => s.set === p.set) : null;
    if (ofSet) return `${ofSet.setName}: matching skins`;
    if (p.looks.length) return p.looks.map((id) => this.looksNames[id] || id).join(', ') + (p.skins.length ? ` with ${p.skins.map(skinName).join(', ')}` : '');
    if (p.skin_credits) {
      const n = p.skin_credits + p.skins.length;
      return n === 1 ? 'One controller skin of your choice' : `Any ${n} controller skins`;
    }
    return p.skins.map(skinName).join(', ') || 'A Ko-fi purchase';
  }

  /** Your e-mail (docs/kofi-link.md): the address once, a number, then the purchases and kept gifts. */
  kofiRows() {
    const k = this.kofi;
    const rows = [];
    const field = el('input', 'gfield');
    field.setAttribute('aria-label', k.waiting ? 'Number from the e-mail' : 'Your Ko-fi e-mail address');
    field.placeholder = k.waiting ? 'Number from the e-mail' : 'Your Ko-fi e-mail address';
    field.inputMode = k.waiting ? 'numeric' : 'email';
    const go = pill('primary', k.waiting ? 'Link' : 'Send a number', '', async () => {
      go.disabled = true;
      if (k.waiting) await k.confirm(field.value);
      else await k.link(field.value);
      this.draw();
    });
    const controls = k.linked ? [pill('ghost', 'Unlink', '', async () => {
      await k.unlink();
      this.draw();
    })] : [field, go, ...(k.waiting ? [pill('ghost', 'Another address', '', () => {
      k.restart();
      this.draw();
    })] : [])];
    rows.push(row({
      title: 'Your e-mail',
      textMin: 150,
      subtitle: k.note || (k.linked ? `Linked to ${k.email || 'your address'}. What you buy on Ko-fi with it, and the gifts friends gave you, show up here by themselves. No account, no password: only this device knows the address.`
        : 'Link the address you pay with on Ko-fi, and your purchases show up here without codes. Gifts from friends stay yours with it too, with any address of yours. A number comes to it once; no account, no password.'),
      controls,
    }));
    if (k.linked) {
      for (const p of k.shown()) {
        const can = !p.here && !p.given && p.used < p.most;
        rows.push(row({
          title: (p.isNew ? '✨ ' : '') + this.purchaseName(p),
          sub: true,
          subtitle: stateOf(p) + (p.used === 0 && !p.given && whatOfPurchase(p) ? ' · give it from Friends › a friend › Give a gift' : ''),
          controls: can ? [pill('primary', 'Use it here', '', () => this.usePurchase(p.ref))] : [],
        }));
      }
      k.seen();
    }
    return rows;
  }

  codesGroup() {
    const field = el('input', 'gfield');
    field.placeholder = 'XXXX-XXXX-XXXX-XXXX';
    field.setAttribute('aria-label', 'Code from Ko-fi');
    field.autocapitalize = 'characters';
    const go = pill('primary', 'Redeem', '', async () => {
      const code = shopCode(field.value);
      if (!code) {
        this.note = 'A code has sixteen letters and digits, as in the e-mail from Ko-fi.';
        this.draw();
        return;
      }
      go.disabled = true;
      await this.redeem(code);
    });
    const rows = [row({
      title: 'Code from Ko-fi',
      textMin: 150,
      subtitle: 'The code in your e-mail after buying a skin, a pack of four, or a membership.',
      controls: [field, go],
    })];
    for (const [code, credits] of Object.entries(skins.codes)) {
      if (code.startsWith('ref:') && !(credits > 0)) continue;
      rows.push(row({ title: code.startsWith('ref:') ? 'A Ko-fi purchase' : code, sub: true,
        subtitle: credits > 0 ? `${credits} skin${credits === 1 ? '' : 's'} left to choose` : 'Redeemed' }));
    }
    rows.push(...this.kofiRows());
    if (!skins.supporter) {
      rows.push(row({ title: 'Any four skins', sub: true, subtitle: 'A pack of four for 9 €: you choose them here.', controls: [pill('ghost', 'On Ko-fi', 'link', () => call('open', { url: KOFI_PACK }))] }));
    }
    return group('Bought on Ko-fi', rows);
  }
}

// The supporter key from a membership's code goes in by itself (Page.take)
const super_setKey = (key) => Skins.prototype.setSupporterKey.call(skins, key).then(() => page.changed());

const page = new Page();
window.ctLooks = {
  /** A nameplate's pictures file the app has fetched and checked (ct_plate_art_check), after a plateArtWanted. */
  plateArt(base64) {
    if (base64) addCheckedPlateArt(String(base64)).catch(() => {});
  },
  /** The shop for oneself (the Stream scenes page asks the app for it): on a shelf, or at one thing's page. */
  shop(only, what) {
    page.openShop(String(only || ''), String(what || ''));
  },
  pad(state) {
    page.pad = typeof state === 'string' ? JSON.parse(state) : state;
  },
  held(kind) {
    const before = page.held;
    page.held = Number(kind) || 0;
    if (before !== page.held) page.draw();
  },
  /**
   * The remote's Back (a TV's has no Escape): the page's window on top (a question, a code to type) closes as
   * Escape would close it. False when none is open: the app's own Back then (Settings', or the page closes).
   */
  back() {
    const d = topDialog();
    if (!d) return false;
    cancelDialog(d);
    return true;
  },
  /**
   * A code to redeem now: a friend's gift, opened in the friends page. Redeemed as one typed under
   * Bought on Ko-fi; what that said goes back to the app (call redeemed), and the page shows where
   * it went (the skins to choose for credits, the skins it brought).
   */
  async redeem(code) {
    const said = await page.redeem(String(code || ''));
    const ok = !page.noteFailed;
    call('redeemed', { code: String(code || ''), ok, note: said || '' });
    window.ctLooks.show(page.credits() > 0 ? 'Controller skins' : 'Bought on Ko-fi');
    return ok;
  },
  /** To a group by its title ("Controller skins"), once the list is there: the tests' way to it. */
  show(title) {
    // Once the skins' pictures are there (they come one by one), so that it stays in place
    let tries = 0;
    const go = () => {
      const h = [...document.querySelectorAll('.set-label')].find((e) => e.textContent.trim().toLowerCase() === String(title).toLowerCase());
      if (h) h.scrollIntoView({ block: 'start' });
      const waiting = page.list === null || [...page.read.values()].some((v) => v === null);
      if ((waiting || !h) && ++tries < 40) setTimeout(go, 1000);
    };
    go();
  },
};
document.getElementById('done').addEventListener('click', () => post({ type: 'close' }));
// Your style: its own title and words; emote packs come from the app, checked (also the shop's pictures)
setEmotePackSource((id) => {
  call('emotePackFile', { id }).then((r) => {
    if (!r || !r.ok || !r.data) return;
    readEmotePackBody(bytes(r.data)).then((read) => {
      if (read.pack) addEmotePack(read.pack);
    });
  });
});
onEmotePacks(() => page.scheduleDraw());
if (PART === 'style') {
  document.title = 'Your style';
  document.querySelector('.looks-head h2').textContent = 'Your style';
  document.querySelector('.looks-head p').textContent = 'How you show up to your friends and in every session: a nameplate round your picture and your name, how you arrive, and your emotes.';
  page.loadEmotes();
}
page.draw();
if (PART !== 'style') page.dialog.runStage();
skins.refresh().then(() => page.changed());
page.load().then(() => page.sync());
post({ type: 'ready' });

// A TV's remote and a controller's d-pad: from one control to the nearest, as the app's own pages (in an open
// window of the page only that). Not in a text field's cursor, on a slider or in a list's choice.
window.addEventListener('keydown', (e) => {
  const dirs = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' };
  const dir = dirs[e.key];
  if (!dir || e.defaultPrevented) return;
  const a = document.activeElement;
  const sideways = dir === 'left' || dir === 'right';
  if (a && a.tagName === 'INPUT' && (a.type === 'text' || a.type === 'range' || a.type === 'number') && sideways) return;
  if (a && a.tagName === 'SELECT' && !sideways) return;
  if (moveIn(topDialog() || document.querySelector('main'), dir)) e.preventDefault();
});
