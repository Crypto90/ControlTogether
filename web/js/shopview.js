// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The shop (docs/shop.md), as the page and the phone and TV apps draw it (the desktop app's is
// Shop.qml, the same choices from shopmodel.js): browsed like a store, a look's own page with each
// way to get it, then bought on Ko-fi. For a friend it ends wrapped and sent in their chat (the gift
// sheet it replaces, friends/gift.js for the rules); for oneself, redeemed here. Over everything,
// the whole window on a phone.

import { button, el } from './dom.js';
import { icon } from './menu.js';
import { DESIGNS, codeIn, kindOf, idOf, kofiUrl, memberOf, monthsWords, normalCode } from './friends/gift.js';
import { DESIGN_NAMES, giftPicture } from './friends/giftview.js';
import { whatOfPurchase } from './kofilink.js';
import { SkinPadView } from './skinpad.js';
import { plateFrame } from './plateview.js';
import { memberArt, newestLooks } from './memberart.js';
import { KOFI_TIERS, MEMBERSHIPS, OPTION_WORDS, SHELVES, counts, isNew, lookPage, memberLengths, memberTiers, membershipView, mineOf, newest, shelves, tierOf, timedLine } from './shopmodel.js';
import { nextLook } from './live/lookpacks.js';
import { SetShow } from './setshow.js';
import { EmoteView } from './emotes.js';
import { packOf } from './emotemotion.js';
import { wantEmotePack, onEmotePacks } from './emotepacks.js';
import { hearing } from './hearing.js';
import { watch, whileSeen } from './inview.js';

const DRAFTS = 'ct.gift.drafts';
const MONTHS = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'];

/** "11 December" of a day "2026-12-11". */
function dayWords(from) {
  const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(from || '');
  return m ? `${Number(m[3])} ${MONTHS[Number(m[2]) - 1]}` : '';
}

/** Today as the shop counts days: YYYY-MM-DD in UTC, as the looks server's. */
function today() {
  return new Date().toISOString().slice(0, 10);
}

/** A pill button of the page's own kind. */
function pill(cls, words, iconName, onClick) {
  const b = button(`pill ${cls}`.trim(), '', onClick);
  b.set = (w, name = iconName) => b.replaceChildren(...(name ? [icon(name, 17)] : []), el('span', '', w));
  b.set(words);
  return b;
}

/** A field with its input (the page's own look). */
function field(placeholder, max) {
  const wrap = el('label', 'shop-field');
  const input = el('input');
  input.type = 'text';
  input.placeholder = placeholder;
  input.maxLength = max;
  input.spellcheck = false;
  wrap.append(input);
  wrap.input = input;
  return wrap;
}

export class ShopView {
  /**
   * @param {object} o
   *   source: GiftSource (friends/giftview.js): the list, items(), peek, pictures
   *   open(url): a link outside (the apps open it themselves)
   *   kofi: KofiLink (kofilink.js) or null: linked purchases, given or used without a code
   *   For a friend: send(fp, gift) => Promise<bool>, sent(fp)
   *   For oneself: redeem(code) => Promise<{ok, text}>, owns(what) => bool, supporter() => bool,
   *     wear(what): where a piece is worn, use(ref) of a linked purchase (kofi.use)
   *   closed(): the shop closed
   */
  constructor(o) {
    this.o = o;
    this.mode = 'friend';
    this.friend = null;
    this.who = null;
    this.only = '';
    this.heroAt = 0;
    this.page = null;
    this.item = null;
    this.code = '';
    this.peeked = null;
    this.peeking = false;
    this.design = 'winter';
    this.purchaseRef = '';
    this.note = '';
    this.done = '';
    this.el = this.build();
    this.el.hidden = true;
  }

  get open() {
    return !this.el.hidden;
  }

  /**
   * Opens the shop.
   * @param {object} a {mode: 'friend' | 'me', friend: {fp, name} for a friend, who: {name, picture, plate}
   *   (whose picture the look's nameplate goes round), only: a shelf, what: an item to open at once}.
   *   A friend's owned: {items: ["look:<id>", "skin:<id>", ...], all} as their apps told it, or null
   */
  /** Whose name and picture the nameplates, whole sets and entrances show, once known (the phones' app tells it). */
  setWho(who) {
    this.who = who || null;
    if (this.el.hidden) return;
    this.hero.dataset.key = '';
    this.render();
  }

  start(a) {
    this.mode = a.mode === 'me' ? 'me' : 'friend';
    this.friend = a.friend || null;
    this.who = a.who || null;
    this.only = a.only || '';
    this.search.input.value = '';
    this.page = null;
    this.reset();
    this.el.hidden = false;
    if (this.o.kofi && this.o.kofi.linked) this.o.kofi.refresh().then(() => this.render());
    const draft = this.mode === 'friend' && this.friend ? this.drafts()[this.friend.fp] : null;
    this.o.source.list().then(() => {
      if (this.el.hidden) return;
      // at its memberships (Settings › Supporter in the apps): there, once drawn
      if (a.what === 'memberships') requestAnimationFrame(() => this.body.scrollTo({ top: Math.max(0, this.members.getBoundingClientRect().top
        - this.body.getBoundingClientRect().top + this.body.scrollTop - 12) }));
      else if (a.what) this.openItem(a.what);
      else if (draft && (draft.what || draft.code)) this.fromDraft(draft);
      this.render();
    });
    this.render();
    this.startHero();
    // The shop itself takes the keys (a phone's keyboard stays down)
    requestAnimationFrame(() => this.el.querySelector('.shop-box').focus());
  }

  close() {
    if (this.mode === 'friend') this.keep();
    this.el.hidden = true;
    clearInterval(this.heroTimer);
    this.stopMusic();
    hearing.stop();
    if (this.heroShow) this.heroShow.stop();
    if (this.o.closed) this.o.closed();
  }

  reset() {
    this.item = null;
    this.code = '';
    this.peeked = null;
    this.peeking = false;
    this.design = 'winter';
    this.purchaseRef = '';
    this.note = '';
    this.done = '';
    this.sending = false;
    if (this.codeField) {
      this.codeField.input.value = '';
      this.noteField.input.value = '';
    }
  }

  // ---------------------------------------------------- drafts: coming back from Ko-fi finds the gift

  drafts() {
    try {
      const d = JSON.parse(localStorage.getItem(DRAFTS) || '{}');
      return d && typeof d === 'object' ? d : {};
    } catch (e) {
      return {};
    }
  }

  keep() {
    if (this.mode !== 'friend' || !this.friend) return;
    const d = this.drafts();
    d[this.friend.fp] = { what: this.item ? this.item.what : '', code: this.code || this.codeField.input.value.slice(0, 200), design: this.design,
      note: this.noteField.input.value, at: Date.now() };
    // A week at most: a draft is for coming back from Ko-fi
    for (const [k, v] of Object.entries(d)) if (!v || Date.now() - (v.at || 0) > 7 * 86400000) delete d[k];
    try {
      localStorage.setItem(DRAFTS, JSON.stringify(d));
    } catch (e) {
      // Storage full or off: it lasts while the page is open
    }
  }

  forget() {
    const d = this.drafts();
    if (this.friend) delete d[this.friend.fp];
    try {
      localStorage.setItem(DRAFTS, JSON.stringify(d));
    } catch (e) {
      // nothing to forget then
    }
  }

  fromDraft(d) {
    this.design = DESIGNS.includes(d.design) ? d.design : 'winter';
    this.noteField.input.value = d.note || '';
    this.codeField.input.value = d.code || '';
    if (d.what) this.openItem(d.what, true);
    else this.openCode();
    this.typed();
  }

  // ---------------------------------------------------- what the shop holds

  items() {
    return this.o.source.items();
  }

  /**
   * Who owns what here: oneself (the app's), or the friend (what their apps told their friends,
   * docs/friends-protocol.md "Owned"); null when a friend told nothing.
   */
  owner() {
    if (this.mode === 'me') return { owns: (w) => !!(this.o.owns && this.o.owns(w)), supporter: !!(this.o.supporter && this.o.supporter()) };
    const f = this.friend;
    if (!f || !f.owned) return null;
    const have = new Set(Array.isArray(f.owned.items) ? f.owned.items : []);
    return { owns: (w) => have.has(w), supporter: f.owned.all === true };
  }

  /** Whether something is one's own already, or the friend's: "yours", "included" or "". */
  mine(what) {
    const who = this.owner();
    return who ? mineOf(this.items(), what, who) : '';
  }

  /** The words of something owned already: one's own, or the friend's. */
  mineWords(mine) {
    if (!mine) return '';
    if (this.mode === 'me') return mine === 'included' ? 'Included' : 'Yours';
    return 'Has it';
  }

  model() {
    const listed = this.o.source.listed;
    const o = { looks: listed ? listed.looks : [], today: today(), words: this.search.input.value, only: this.only };
    const who = this.owner();
    if (who) {
      o.owns = who.owns;
      o.supporter = who.supporter;
    }
    return o;
  }

  /** Opens a card's page: a look's (that way chosen) or an item's own. */
  openItem(what, keepCode = false) {
    const items = this.items();
    const it = items.find((i) => i.what === what);
    if (!it) return;
    const look = ['set', 'look', 'lookskin'].includes(kindOf(what)) ? idOf(what) : it.option ? it.look : '';
    const tier = tierOf(items, what);
    this.page = look ? { look } : tier ? { tier } : { what };
    if (!keepCode) this.reset();
    this.item = it;
    this.purchaseRef = '';
    if (this.code) this.check();
    this.keep();
    this.render();
    this.pageBox.scrollTop = 0;
  }

  /** A code bought before, without picking here: the page of the code alone, then what it holds. */
  openCode() {
    this.page = { code: true };
    this.item = null;
    this.render();
    requestAnimationFrame(() => this.codeField.input.focus());
  }

  closePage() {
    if (this.page && this.mode === 'friend') this.keep();
    hearing.stop();
    this.page = null;
    this.render();
  }

  // ---------------------------------------------------- building

  build() {
    const root = el('div', 'shop');
    root.setAttribute('role', 'dialog');
    root.setAttribute('aria-modal', 'true');
    const veil = el('div', 'shop-veil');
    veil.addEventListener('click', () => this.close());
    const box = el('div', 'shop-box');
    box.tabIndex = -1;
    root.append(veil, box);
    root.addEventListener('keydown', (e) => {
      if (e.key !== 'Escape') return;
      e.preventDefault();
      e.stopPropagation();
      if (this.page) this.closePage();
      else this.close();
    });

    // ---- the head: whose shop, a search, close
    const head = el('div', 'shop-head');
    const title = el('div', 'shop-title');
    const bow = el('span', 'shop-bow');
    bow.append(icon('gift', 18));
    this.titleWords = el('span', '', 'Gift shop');
    title.append(bow, this.titleWords);
    this.forChip = el('div', 'shop-for');
    this.search = field('Search looks, skins, emotes…', 60);
    this.search.classList.add('shop-search');
    const lens = el('span', 'shop-lens');
    lens.innerHTML = '<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" aria-hidden="true"><circle cx="11" cy="11" r="6.5"/><path d="m16 16 4.5 4.5"/></svg>';
    this.search.prepend(lens);
    this.search.input.setAttribute('aria-label', 'Search the shop');
    this.search.input.addEventListener('input', () => this.renderShelves());
    this.closeButton = button('shop-close', '', () => this.close());
    this.closeButton.append(icon('close', 18));
    this.closeButton.setAttribute('aria-label', 'Close the shop');
    head.append(title, this.forChip, el('span', 'shop-space'), this.search, this.closeButton);

    this.chips = el('div', 'shop-chips');
    this.chips.setAttribute('role', 'tablist');

    // ---- the shop itself
    this.body = el('div', 'shop-body');
    // The two ways to get things, first: single pieces once, or everything with a membership (renderMembers)
    this.ways = el('div', 'shop-ways');
    this.hero = el('div', 'shop-hero');
    this.next = el('div', 'shop-next-look');
    this.members = el('section', 'shop-members');
    this.bought = el('div', 'shop-bought-list');
    this.linkBox = this.buildLink();
    this.shelvesBox = el('div', 'shop-shelves');
    this.body.append(this.ways, this.hero, this.next, this.members, this.bought, this.linkBox, this.shelvesBox);

    // ---- a look's or an item's page
    this.pageVeil = el('div', 'shop-page-veil');
    this.pageVeil.addEventListener('click', () => this.closePage());
    this.pageBox = el('div', 'shop-page');
    this.pageBox.setAttribute('role', 'dialog');
    this.buildPage();

    box.append(head, this.chips, this.body, this.pageVeil, this.pageBox);
    return root;
  }

  /** Linking the Ko-fi e-mail (docs/kofi-link.md): what is bought shows up here without a code. */
  buildLink() {
    const box = el('div', 'shop-link');
    this.linkNote = el('p', '');
    const row = el('div', 'shop-row-line');
    this.linkField = field('Your Ko-fi e-mail address', 254);
    this.linkGo = pill('small ghost', 'Send a number', 'link', async () => {
      const k = this.o.kofi;
      this.linkGo.disabled = true;
      if (k.waiting) await k.confirm(this.linkField.input.value);
      else await k.link(this.linkField.input.value);
      this.linkField.input.value = '';
      this.linkGo.disabled = false;
      this.render();
    });
    row.append(this.linkField, this.linkGo);
    box.append(this.linkNote, row);
    return box;
  }

  buildPage() {
    const p = this.pageBox;
    this.pagePicture = el('div', 'shop-page-picture');
    const back = button('shop-page-back', '', () => this.closePage());
    back.append(icon('back', 18));
    back.setAttribute('aria-label', 'Back to the shop');
    this.pageIn = el('div', 'shop-page-in');
    this.pageTitle = el('h2', '');
    this.pageSub = el('p', 'shop-page-sub');
    this.options = el('div', 'shop-options');
    this.options.setAttribute('role', 'radiogroup');
    this.mineSaid = el('div', 'shop-mine-said');
    this.partSaid = el('p', 'shop-part-said');
    // What it is, more of it: a look's scenes, its alerts and a piece of its music; a pack's eight emotes
    this.whatYouGet = el('div', 'shop-get');

    const step = (n, words) => {
      const s = el('div', 'shop-step');
      s.append(el('i', 'shop-step-n', String(n)), el('span', '', words));
      return s;
    };
    this.fromPurchase = el('p', 'shop-note');
    this.fromPurchase.textContent = 'From your Ko-fi purchases: no code to paste. Its gift\'s code is made as you send it, and the code from Ko-fi\'s e-mail stops working then.';
    this.buyStep = step(1, 'Buy it on Ko-fi');
    this.buy = pill('shop-buy shop-wide', 'Buy on Ko-fi', 'enter', () => {
      if (this.item) this.o.open(kofiUrl(this.item.what, this.item.kofi || ''));
    });
    this.buyNote = el('p', 'shop-note');
    this.codeStep = step(2, 'Paste the code from Ko-fi\'s e-mail');
    const codeRow = el('div', 'shop-row-line shop-wide');
    this.codeField = field('ABCD-EFGH-JKLM-NPQR', 2000);
    this.codeField.classList.add('shop-code');
    this.codeField.input.autocapitalize = 'characters';
    this.codeField.input.addEventListener('input', () => this.typed());
    const paste = pill('small ghost', 'Paste', 'copy', async () => {
      try {
        this.codeField.input.value = await navigator.clipboard.readText();
        this.typed();
      } catch (e) {
        this.codeField.input.focus();
      }
    });
    codeRow.append(this.codeField, paste);
    this.codeRow = codeRow;
    this.status = el('p', 'shop-status');
    this.instead = pill('small ghost shop-wide', '', '', () => {
      const h = this.holdsItem();
      if (h) this.openItem(h.what, true);
    });
    // For a friend: wrap it and send it
    this.wrapStep = step(3, 'Wrap it and send it');
    this.papers = el('div', 'shop-papers shop-wide');
    this.paperButtons = DESIGNS.map((d) => {
      const b = button('shop-paper', '', () => {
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
    this.noteField = field('A few words (optional)', 200);
    this.noteField.classList.add('shop-wide');
    this.noteField.input.addEventListener('input', () => this.keep());
    this.send = pill('shop-buy shop-wide', 'Send the gift', 'gift', () => this.sendIt());
    this.sendNote = el('p', 'shop-note');
    // For oneself on a page that redeems nothing (a browser): the code goes into the app
    this.inAppStep = step(2, 'Redeem the code in the ControlTogether app');
    this.inAppNote = el('p', 'shop-note');
    this.inAppNote.textContent = 'Settings → Supporter → Bought on Ko-fi, on up to six of your devices. Codes from Ko-fi work in CryptoPad too.';
    // For oneself: redeem it here
    this.redeemStep = step(3, 'Redeem it here');
    this.redeemButton = pill('shop-buy shop-wide', 'Redeem', 'check', () => this.redeemIt());
    this.said = el('p', 'shop-status');
    this.wearButton = pill('ghost shop-wide', 'Wear it', '', () => {
      if (this.o.wear && this.item) this.o.wear(this.item.what);
      this.close();
    });

    this.pageIn.append(this.pageTitle, this.pageSub, this.options, this.whatYouGet, this.mineSaid, this.partSaid, this.fromPurchase, this.buyStep, this.buy, this.buyNote,
      this.codeStep, codeRow, this.status, this.instead, this.wrapStep, this.papers, this.noteField, this.send, this.sendNote,
      this.inAppStep, this.inAppNote, this.redeemStep, this.redeemButton, this.said, this.wearButton);
    p.append(this.pagePicture, back, this.pageIn);
  }

  // ---------------------------------------------------- the code: what it holds, then give or redeem it

  holdsItem() {
    const h = this.peeked ? this.peeked.holds || '' : '';
    return h ? this.items().find((i) => i.what === h) || null : null;
  }

  typed() {
    const text = this.codeField.input.value;
    const found = codeIn(text) || normalCode(text);
    if (found !== this.code) {
      this.code = found;
      this.peeked = null;
      this.peeking = false;
      this.done = '';
      if (found) this.check();
    }
    this.keep();
    this.render();
  }

  /** Asks what the code holds for the item chosen now; an answer for another code or item is not taken. */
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
    // A code bought without picking here first: it says what it is, and its page opens
    if (!this.item) {
      const h = this.holdsItem();
      if (h) {
        this.openItem(h.what, true);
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
        this.note = given.reason === 'used' ? 'This purchase is in use already, so it can\'t be given.'
          : given.reason === 'given' ? 'This purchase was given before.' : `It could not be given: ${given.error}`;
        this.render();
        return;
      }
      code = given.code;
    }
    const ok = await this.o.send(this.friend.fp, { code, what: this.item.what, name: this.item.name, design: this.design,
      note: this.noteField.input.value.trim() });
    this.sending = false;
    if (!ok) {
      this.render();
      return;
    }
    if (this.o.kofi) await this.o.kofi.noteGiven(code, this.friend.name || '');
    this.forget();
    this.el.hidden = true;
    clearInterval(this.heroTimer);
    if (this.o.sent) this.o.sent(this.friend.fp);
  }

  /** The shop for oneself on a page that redeems nothing (a browser): to look and buy, the code goes into the app. */
  browsing() {
    return this.mode === 'me' && !this.o.redeem;
  }

  canRedeem() {
    const f = this.peeked ? this.peeked.fits : '';
    return this.code.length === 19 && !this.peeking && !this.sending && !['unknown', 'replaced', 'bad'].includes(f);
  }

  async redeemIt() {
    if (!this.canRedeem() || !this.o.redeem) return;
    this.sending = true;
    this.render();
    const a = await this.o.redeem(this.code);
    this.sending = false;
    this.done = a && a.ok ? 'yours' : '';
    this.note = (a && a.text) || (a && a.ok ? 'Redeemed: it\'s yours now.' : 'It could not be redeemed.');
    this.render();
  }

  /** A linked purchase nobody uses yet: given to the friend without a code, or used here. */
  async takePurchase(p, item) {
    if (this.mode === 'friend') {
      this.page = item.option || ['set', 'look', 'lookskin'].includes(kindOf(item.what)) ? { look: item.look || idOf(item.what) }
        : tierOf(this.items(), item.what) ? { tier: tierOf(this.items(), item.what) } : { what: item.what };
      this.reset();
      this.item = item;
      this.purchaseRef = p.ref;
      this.render();
      return;
    }
    const a = this.o.use ? await this.o.use(p.ref) : null;
    this.note = a && a.answer && a.answer.ok ? `${item.name}: yours here now.` : 'It could not be used here.';
    if (this.o.kofi) await this.o.kofi.refresh();
    this.render();
  }

  // ---------------------------------------------------- drawing

  render() {
    if (this.el.hidden) return;
    const friend = this.mode === 'friend';
    const name = friend ? (this.friend && this.friend.name) || 'your friend' : 'you';
    this.titleWords.textContent = friend ? 'Gift shop' : 'Shop';
    this.forChip.replaceChildren();
    if (this.who && this.who.picture) this.forChip.append(this.avatar(30, this.who.plate || ''));
    this.forChip.append(el('span', '', 'for'), el('b', '', friend ? name : 'you'));
    this.renderChips();
    this.renderHero();
    this.renderNext();
    this.renderMembers();
    this.renderBought();
    this.renderShelves();
    this.renderPage();
  }

  avatar(size, plate) {
    const a = el('span', 'fr-avatar shop-avatar');
    a.style.setProperty('--size', `${size}px`);
    const face = el('span', 'fr-pic picture');
    if (this.who && this.who.picture) face.style.backgroundImage = `url("${String(this.who.picture).replace(/"/g, '%22')}")`;
    else face.textContent = ((this.who && this.who.name) || '?').slice(0, 1).toUpperCase();
    a.append(face);
    const f = plate ? plateFrame(plate, size, { always: true }) : null;
    if (f) a.append(f);
    return a;
  }

  renderChips() {
    const n = counts(this.items(), Object.assign({ memberships: this.mode === 'me' ? 'mine' : 'gift' }, this.model()));
    const chips = [['', 'All', 0]].concat(SHELVES.filter((s) => n[s.key]).map((s) => [s.key, this.mode === 'me' ? s.tabMine || s.titleMine : s.title, n[s.key]]));
    this.chips.replaceChildren(...chips.map(([key, words, count]) => {
      const b = button(`shop-chip${this.only === key ? ' on' : ''}`, '', () => {
        this.only = key;
        this.body.scrollTop = 0;
        this.render();
      });
      b.setAttribute('role', 'tab');
      b.setAttribute('aria-selected', String(this.only === key));
      b.append(el('span', '', words));
      if (count) b.append(el('small', '', String(count)));
      return b;
    }), ...(this.browsing() ? [] : [(() => {
      const b = button('shop-chip shop-code-chip', '', () => this.openCode());
      b.append(icon('enter', 15), el('span', '', this.mode === 'me' ? 'Redeem a code' : 'I have a code'));
      return b;
    })()]));
  }

  /** The newest looks, large, one after another. */
  renderHero() {
    const all = newest(this.items(), this.o.source.listed ? this.o.source.listed.looks : [], 3);
    const words = this.search.input.value.trim();
    this.hero.hidden = !all.length || !!this.only || !!words;
    if (this.hero.hidden) return;
    this.heroAt = this.heroAt % all.length;
    const h = all[this.heroAt];
    const key = `${h.look}|${this.mode}|${this.who ? this.who.picture : ''}`;
    if (this.hero.dataset.key === key) return;
    this.hero.dataset.key = key;
    const pic = el('div', 'shop-hero-pic');
    const words_ = el('div', 'shop-hero-words');
    const kicker = el('div', 'shop-kicker');
    kicker.append(el('i'), el('span', '', isNew(h.from, today()) ? 'New this week' : h.from ? `Out since ${dayWords(h.from)}` : 'In the shop'));
    const pieces = el('div', 'shop-pieces');
    const has = h.options.map((i) => kindOf(i.what));
    for (const [k, w] of [['look', 'Look'], ['lookskin', 'Skin'], ['plate', 'Nameplate'], ['emotes', '8 emotes'], ['entrance', 'Entrance']]) {
      if (!has.includes(k)) continue;
      const s = el('span', 'shop-piece');
      s.append(el('i'), el('span', '', w));
      pieces.append(s);
    }
    const first = h.options[0];
    const mine = this.mine(first.what);
    const act = el('div', 'shop-hero-act');
    const main = pill('shop-buy', '', 'gift', () => this.openItem(first.what));
    const whole = kindOf(first.what) === 'set';
    const friendName = (this.friend && this.friend.name) || 'Your friend';
    main.set(mine ? (this.mode === 'me' ? (mine === 'included' ? 'Included for you' : 'Yours already') : `${friendName} has it`)
      : `${this.mode === 'me' ? 'Get' : 'Give'} ${whole ? 'the whole set' : 'it'} · ${first.price}`, mine ? 'check' : this.mode === 'me' ? 'enter' : 'gift');
    act.append(main);
    if (h.options.length > 1) act.append(pill('ghost', 'Pick a piece', '', () => this.openItem(h.options[Math.min(1, h.options.length - 1)].what)));
    const title = el('h2', '', h.name);
    words_.append(kicker, title, pieces, act);
    // The look's whole set at once, as this week's look's window shows it (setshow.js)
    const show = el('div', 'shop-hero-show');
    const lookInfo = (this.o.source.listed ? this.o.source.listed.looks : []).find((l) => l.id === h.look) || { id: h.look };
    const skin = this.o.source.skinOfLook(h.look);
    if (this.heroShow) this.heroShow.stop();
    this.heroShow = new SetShow({ id: h.look, accent: lookInfo.colors ? lookInfo.colors.accent : '' }, {
      skin: skin ? this.o.source.skin(skin.id).then((read) => (read ? Object.assign({ name: skin.name }, read) : null)) : Promise.resolve(null),
      me: { name: this.shownName(), picture: this.shownPicture() },
      free: 0.4,
    });
    show.append(this.heroShow.el);
    // Its background without any words where the server has it, else its Starting soon. The last look's stays
    // until the new one is decoded, which then fades in over it (no empty banner between them)
    const before = this.heroPicture || '';
    if (before) pic.style.backgroundImage = `url("${before}")`;
    this.o.source.show(h.look, 'ground').then((url) => url || this.o.source.preview(h.look)).then((url) => {
      if (!url || url === before) return;
      const img = new Image();
      img.src = url;
      (typeof img.decode === 'function' ? img.decode() : Promise.resolve()).catch(() => {}).then(() => {
        if (!pic.isConnected) return;
        this.heroPicture = url;
        if (!before) {
          pic.style.backgroundImage = `url("${url}")`;
          return;
        }
        const coming = el('div', 'shop-hero-pic-coming');
        coming.style.backgroundImage = `url("${url}")`;
        pic.append(coming);
        requestAnimationFrame(() => requestAnimationFrame(() => coming.classList.add('on')));
        setTimeout(() => {
          pic.style.backgroundImage = `url("${url}")`;
          coming.remove();
        }, 900);
      });
    });
    if (Array.isArray(lookInfo.shows) && lookInfo.shows.includes('music')) {
      const listen = pill('ghost shop-hero-listen', 'Listen', 'music', () => this.toggleMusic(h.look, listen));
      act.append(listen);
    }
    const dots = el('div', 'shop-hero-dots');
    all.forEach((x, i) => {
      const d = button(`shop-dot${i === this.heroAt ? ' on' : ''}`, '', () => {
        this.heroAt = i;
        this.hero.dataset.key = '';
        this.renderHero();
        this.startHero();
      });
      d.setAttribute('aria-label', x.name);
      dots.append(d);
    });
    if (all.length < 2) dots.hidden = true;
    this.hero.replaceChildren(pic, show, words_, dots);
    requestAnimationFrame(() => this.heroShow && this.heroShow.start());
    // still while the shop is scrolled past it
    if (this.stopHeroSeen) this.stopHeroSeen();
    const heroShow = this.heroShow;
    this.stopHeroSeen = watch(this.hero, (on) => heroShow.seen(on));
  }

  /** The next look, still to come: its day and hint, nothing that names it (its skin and pieces neither). */
  renderNext() {
    const listed = this.o.source.listed;
    const n = listed && listed.next ? nextLook(listed.next) : null;
    this.next.hidden = !n || !!this.only || !!this.search.input.value.trim();
    if (this.next.hidden) return;
    const all = this.mode === 'me' && this.o.supporter && this.o.supporter();
    const side = this.mode === 'friend' ? `Give it from ${n.weekday}` : all ? `Yours on ${n.weekday}` : '';
    this.next.replaceChildren(icon('calendar', 18), el('span', 'shop-next-words', `Next look ${n.when} (${n.day})${n.hint ? ` · ${n.hint}` : ''}`),
      ...(side ? [el('small', '', side)] : []));
  }

  /**
   * Everything, every week (shopmodel.js MEMBERSHIPS, membershipView()): for oneself the three tiers on Ko-fi and the
   * year, a supporter's too (to change the tier, or to see what there is); a gift shop offers the year alone (Ko-fi
   * gives no tier to another). Also on the tab "Memberships".
   */
  renderMembers() {
    const supporter = this.mode === 'me' && !!(this.o.supporter && this.o.supporter());
    const view = membershipView({ only: this.only, search: this.search.input.value, friend: this.mode === 'friend', supporter });
    const year = this.items().find((i) => i.what === 'year') || null;
    const tiers = memberTiers(this.items());
    const looks = this.o.source && this.o.source.listed ? this.o.source.listed.looks || [] : [];
    // The newest looks are part of it: the shop can be open before the looks server's list is here, and the cards show them
    const key = JSON.stringify([view, year ? year.price : '', tiers.map((t) => [t.key, t.lengths.map((l) => l.price)]), this.mode === 'friend' && this.friend ? this.friend.name : '', newestLooks(looks, 3)]);
    this.ways.hidden = !view || !!this.only;
    this.members.hidden = !view;
    if (!view || this.members.dataset.key === key) return;
    this.members.dataset.key = key;
    this.renderWays(view, year, tiers);
    const head = (title, line) => {
      const h = el('div', 'shop-members-head');
      h.append(el('h3', '', title), el('p', '', line));
      return h;
    };
    const yearCard = (words) => {
      const b = button('shop-member year', '', () => this.openItem('year'));
      b.append(memberArt('year', this.o.source, looks));
      b.append(el('span', 'shop-member-name', words), el('span', 'shop-member-price', year ? year.price : '40 \u20ac'),
        el('span', 'shop-member-per', 'once, for a year'),
        el('span', 'shop-member-line', 'Every look, skin, nameplate, emote pack and entrance for a year, new ones too: one payment, no renewal'));
      const go = el('span', 'shop-member-go');
      go.append(icon(this.mode === 'friend' ? 'gift' : 'enter', 15), el('span', '', this.mode === 'friend' ? 'Give it' : 'See it'));
      b.append(go);
      return b;
    };
    if (view === 'gift') {
      const name = (this.friend && this.friend.name) || 'your friend';
      const row = el('div', `shop-members-row${tiers.length ? '' : ' one'}`);
      // Each tier for a time (memberTiers(): what the server's list offers), its lengths on its page; and the year
      for (const t of tiers) {
        const b = button(`shop-member ${t.key}`, '', () => this.openItem(t.lengths[0].what));
        b.setAttribute('aria-label', `${t.name} for ${name}, from ${t.lengths[0].price}`);
        b.append(memberArt(t.key, this.o.source, looks));
        const title = el('span', 'shop-member-name', t.name);
        if (t.mark) title.append(el('i', '', ` ${t.mark}`));
        b.append(title, el('span', 'shop-member-price', t.lengths[0].price), el('span', 'shop-member-per', `for ${monthsWords(memberOf(t.lengths[0].what).months)}, or longer`),
          el('span', 'shop-member-line', timedLine(t.line, true)));
        const go = el('span', 'shop-member-go');
        go.append(icon('gift', 15), el('span', '', 'Choose how long'));
        b.append(go);
        row.append(b);
      }
      row.append(yearCard(`A year of everything for ${name}`));
      if (tiers.length) this.watchMembers();
      this.members.replaceChildren(tiers.length
        ? head('A membership', `For a month, a quarter, half a year or a year, paid once: it ends by itself, and its time begins when ${name} redeems it.`)
        : head('Everything, for a year', `Every look and piece there is, and each new one every Friday, for ${name}.`), row);
      return;
    }
    const row = el('div', 'shop-members-row');
    for (const m of MEMBERSHIPS) {
      const b = button(`shop-member ${m.key}`, '', () => this.o.open(KOFI_TIERS));
      b.setAttribute('aria-label', `${m.name}, ${m.price} ${m.per}, on Ko-fi`);
      b.append(memberArt(m.key, this.o.source, looks));
      if (m.key === 'supporter' && view === 'offer') b.append(el('span', 'shop-member-badge', 'Recommended'));
      const name = el('span', 'shop-member-name', m.name);
      if (m.mark) name.append(el('i', '', ` ${m.mark}`));
      b.append(name, el('span', 'shop-member-price', m.price), el('span', 'shop-member-per', m.per), el('span', 'shop-member-line', m.line));
      const points = el('ul', 'shop-member-points');
      for (const p of m.points) points.append(el('li', '', p));
      const go = el('span', 'shop-member-go');
      go.append(icon('enter', 15), el('span', '', view === 'member' ? 'See it on Ko-fi' : 'Join on Ko-fi'));
      b.append(points, go);
      row.append(b);
    }
    row.append(yearCard('A year of everything'));
    this.watchMembers();
    // The same tiers for a time, paid once: nothing that renews by itself
    let once = null;
    if (tiers.length) {
      once = el('div', 'shop-members-once');
      once.append(el('span', '', 'Rather pay once? For 1, 3, 6 or 12 months, without a renewal:'), ...tiers.map((t) => {
        const b = pill('small ghost', `${t.name}, from ${t.lengths[0].price}`, 'enter', () => this.openItem(t.lengths[0].what));
        return b.el || b;
      }));
    }
    this.members.replaceChildren(view === 'member'
      ? head('Memberships', 'Yours is running, so everything is yours already. To change it, choose another tier on Ko-fi.')
      : head('Everything, every week', 'While your membership runs, every look and piece there is is yours, each new one every Friday; when it ends, what you bought on its own stays. Or a year at once.'), row, ...(once ? [once] : []));
  }

  /** The memberships' pictures move while the section is seen (memberart.js, `.moving`), never with less motion asked for. */
  watchMembers() {
    if (this.membersWatched) return;
    this.membersWatched = true;
    whileSeen(this.members, () => this.members.classList.add('moving'), () => this.members.classList.remove('moving'));
  }

  /**
   * The bar at the shop's top: the two ways, side by side, each leading to its part (the shelves, the memberships);
   * a supporter's says everything is theirs; a gift shop's, one piece or a year of everything.
   */
  renderWays(view, year, tiers = []) {
    // where the part is within the shop's scrolling body, whatever lies between
    const go = (target) => this.body.scrollTo({ top: Math.max(0, target.getBoundingClientRect().top - this.body.getBoundingClientRect().top
      + this.body.scrollTop - 12), behavior: 'smooth' });
    const way = (cls, iconName, title, line, action, words) => {
      const b = button(`shop-way ${cls}`, '', action);
      const mark = el('span', 'shop-way-icon');
      mark.append(icon(iconName, 20));
      const w = el('span', 'shop-way-words');
      w.append(el('b', '', title), el('span', '', line));
      b.append(mark, w);
      if (words) {
        const g = el('span', 'shop-way-go', words);
        g.append(icon('chevron-down', 14));
        b.append(g);
      }
      return b;
    };
    if (view === 'member') {
      this.ways.replaceChildren(way('member', 'heart', 'You\'re a supporter \u2665: everything is yours',
        'Every look, skin, nameplate, emote pack and entrance, and each new one every Friday, while your membership runs.', () => go(this.members), 'Memberships'));
      return;
    }
    if (view === 'gift') {
      const name = (this.friend && this.friend.name) || 'your friend';
      this.ways.replaceChildren(
        way('single', 'gift', 'Give one piece', `A look, a skin, a nameplate, emotes or an entrance, ${name}'s for good`, () => go(this.shelvesBox), 'Below'),
        way('all', 'heart', tiers.length ? `A membership \u00b7 from ${tiers[0].lengths[0].price}` : `A year of everything \u00b7 ${year ? year.price : '40 \u20ac'}`, `Every look and piece there is for ${name}, new ones every Friday`, () => go(this.members), 'Below'));
      return;
    }
    this.ways.replaceChildren(
      way('single', 'gift', 'Buy single pieces', 'Pay once, yours for good: from 2 \u20ac a piece, a look\'s whole set 9 \u20ac', () => go(this.shelvesBox), 'Browse'),
      way('all', 'heart', 'Unlock everything \u00b7 from 4 \u20ac a month', 'Every look, skin, nameplate, emote pack and entrance while your membership runs, new ones every Friday', () => go(this.members), 'Memberships'));
  }

  startHero() {
    clearInterval(this.heroTimer);
    if (globalThis.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches) return;
    this.heroTimer = setInterval(() => {
      if (this.el.hidden || this.page || this.music || this.hero.matches(':hover') || this.hero.contains(document.activeElement)) return;
      this.heroAt++;
      this.hero.dataset.key = '';
      this.renderHero();
    }, 14000);
  }

  /** Linked Ko-fi purchases nobody uses yet: given without a code, or used here; or how to link them. */
  renderBought() {
    // A browser uses no purchase for itself (browsing()): linked purchases are for giving, from a friend
    const k = this.browsing() ? null : this.o.kofi;
    this.linkBox.hidden = !k || k.linked || !!this.only;
    if (k && !k.linked) {
      this.linkNote.textContent = k.note || 'Link your Ko-fi e-mail, and what you buy shows up here without a code. A number comes to it once; no account, no password.';
      this.linkField.input.placeholder = k.waiting ? 'Number from the e-mail' : 'Your Ko-fi e-mail address';
      this.linkField.input.inputMode = k.waiting ? 'numeric' : 'email';
      this.linkGo.set(k.waiting ? 'Link' : 'Send a number', k.waiting ? 'check' : 'link');
    }
    const out = [];
    const items = this.items();
    for (const p of k && k.linked && !this.only ? k.shown() : []) {
      const what = whatOfPurchase(p);
      if (p.used !== 0 || p.given || !what) continue;
      const item = items.find((i) => i.what === what && (!p.member || p.member_waits))
        || { what, name: p.member ? `Membership: ${p.member}` : 'A Ko-fi purchase', line: '', price: '', kofi: '' };
      const row = el('div', 'shop-bought');
      const words = el('div', 'shop-bought-words');
      words.append(el('b', '', item.name), el('span', '', this.mode === 'me' ? 'Bought on Ko-fi, not used yet' : 'Bought on Ko-fi, not used yet: give it without a code'));
      const go = pill('small ghost', this.mode === 'me' ? 'Use it here' : 'Give it', this.mode === 'me' ? 'check' : 'gift', () => this.takePurchase(p, item));
      row.append(giftPicture(this.o.source, what, 'neon'), words, go);
      out.push(row);
    }
    this.bought.replaceChildren(...out);
    this.bought.hidden = !out.length;
  }

  card(c, wide) {
    const b = button(`shop-card${wide ? ' wide' : ''}`, '', () => this.openItem(c.choose || c.what));
    b.setAttribute('aria-label', `${c.name}, ${c.mine ? this.mineWords(c.mine) : c.price}`);
    // Still until pointed at or focused: a whole row of moving cards flickers (the item page and the banner move)
    b.append(giftPicture(this.o.source, c.what, c.kind === 'emotes' ? 'neon' : c.kind === 'four' ? 'ginger' : c.kind === 'year' ? 'neon' : 'winter', '',
      { animate: 'hover', name: this.shownName(), picture: this.shownPicture() }));
    const tag = el('span', `shop-tag${c.mine ? ' mine' : ''}`, c.mine ? this.mineWords(c.mine) : c.price);
    b.append(tag);
    if (c.isNew) b.append(el('span', 'shop-new', 'NEW'));
    const w = el('span', 'shop-card-words');
    w.append(el('b', '', c.name), el('small', '', c.line));
    b.append(w);
    return b;
  }

  renderShelves() {
    const list = shelves(this.items(), this.model());
    // Drawn anew only when what they show changed: a render for a typed letter or a page opened leaves the cards
    // (and their pictures) as they are
    const key = JSON.stringify([this.only, this.mode, this.shownName(), this.shownPicture(), !!this.o.source.listed, list.map((s) => [s.key, s.title, s.line,
      s.cards.map((c) => `${c.what}|${c.choose || ''}|${c.name}|${c.line}|${c.price}|${c.mine || ''}|${c.isNew ? 1 : 0}`)])]);
    if (this.shelvesBox.dataset.key === key) return;
    this.shelvesBox.dataset.key = key;
    const out = [];
    for (const s of list) {
      const sec = el('section', 'shop-shelf');
      const head = el('div', 'shop-shelf-head');
      head.append(el('h3', '', this.mode === 'me' ? SHELVES.find((x) => x.key === s.key).titleMine : s.title), el('span', '', s.line));
      const wide = s.key === 'sets' || s.key === 'more';
      if (this.only) {
        const grid = el('div', `shop-grid${wide ? ' wide' : ''}`);
        grid.append(...s.cards.map((c) => this.card(c, wide)));
        sec.append(head, grid);
      } else {
        const all = button('shop-all', '', () => {
          this.only = s.key;
          this.body.scrollTop = 0;
          this.render();
        });
        all.append(el('span', '', `See all ${s.cards.length}`), icon('chevron-down', 14, 'shop-all-arrow'));
        head.append(all);
        const row = el('div', 'shop-row');
        row.append(...s.cards.map((c) => this.card(c, wide)));
        const next = button('shop-next', '', () => row.scrollBy({ left: row.clientWidth * 0.8, behavior: 'smooth' }));
        next.append(icon('chevron-down', 18));
        next.setAttribute('aria-label', `More ${s.title.toLowerCase()}`);
        sec.append(head, row, next);
      }
      out.push(sec);
    }
    if (!out.length) out.push(el('p', 'shop-empty', this.o.source.listed ? 'Nothing by that name' : 'Opening the shop…'));
    this.shelvesBox.replaceChildren(...out);
  }

  /** The name on the pictures of a nameplate and an entrance: the friend's for a gift, else one's own. */
  shownName() {
    return this.mode === 'friend' ? (this.friend && this.friend.name) || 'Your friend' : (this.who && this.who.name) || 'You';
  }

  /** The picture the nameplates, whole sets and entrances show (the banner and every card alike), '' for their initial. */
  shownPicture() {
    return this.who && this.who.picture ? this.who.picture : '';
  }

  /**
   * What you get, more of it: a look's scenes, two by two, its alerts and a piece of its music; a pack's eight emotes
   * (Hear it: the eight with their sounds once through, a tap: one with its sound); an entrance's Hear it (it arrives
   * again on the picture above, with its sound). Sound only when asked, never by itself.
   */
  renderGet(look, it) {
    const box = this.whatYouGet;
    const key = `${look ? look.id : ''}|${it ? it.what : ''}`;
    if (box.dataset.key === key) return;
    box.dataset.key = key;
    this.stopMusic();
    hearing.stop();
    if (this.packTimer) cancelAnimationFrame(this.packTimer);
    if (this.stopHearWatch) this.stopHearWatch();
    this.stopHearWatch = null;
    box.replaceChildren();
    box.hidden = true;
    const src = this.o.source;
    let headed = false;
    const head = () => {
      if (headed) return [];
      headed = true;
      return [el('div', 'shop-get-head', 'What you get')];
    };
    if (look && look.preview) {
      const names = [['lobby', 'Lobby'], ['brb', 'Be right back'], ['play', 'Play with us'], ['difficulties', 'Technical difficulties'], ['ending', 'Thanks for watching']];
      const shows = Array.isArray(look.shows) ? look.shows : [];
      const scenes = [['', 'Starting soon']].concat(names.filter(([n]) => shows.includes(n)));
      if (scenes.length > 1 || shows.includes('alerts') || shows.includes('music')) {
        box.hidden = false;
        const grid = el('div', 'shop-get-scenes');
        for (const [n, words] of scenes) {
          const cell = el('figure', 'shop-get-scene');
          const img = el('img', '');
          img.alt = words;
          img.loading = 'lazy';
          cell.append(img, el('figcaption', '', words));
          grid.append(cell);
          (n ? src.show(look.id, n) : src.preview(look.id)).then((url) => {
            if (url) img.src = url;
          });
        }
        box.append(...head(), grid);
        if (shows.includes('alerts')) {
          const alerts = el('img', 'shop-get-alerts');
          alerts.alt = 'Its alerts';
          src.show(look.id, 'alerts').then((url) => {
            if (url) alerts.src = url;
          });
          box.append(alerts);
        }
        // a piece of its music, and its alerts' sounds one after another (where the looks server has them)
        const heard = el('div', 'shop-listen-row');
        if (shows.includes('music')) {
          const listen = pill('small ghost shop-listen', 'Listen to its music', 'music', () => this.toggleMusic(look.id, listen));
          heard.append(listen);
        }
        if (shows.includes('sounds')) {
          const alerts = pill('small ghost shop-listen shop-listen-sounds', 'Hear its alerts', 'speaker', () => this.toggleMusic(look.id, alerts, 'sounds'));
          heard.append(alerts);
        }
        if (heard.childElementCount) box.append(heard);
      }
    }
    const kind = it ? kindOf(it.what) : '';
    if (kind === 'emotes') {
      const id = idOf(it.what);
      const packBox = el('div', 'shop-get-pack');
      box.append(packBox);
      const draw = () => {
        const pack = packOf(id);
        if (!pack || box.dataset.key !== key) return false;
        box.hidden = false;
        const stage = el('div', 'emote-stage');
        // Hear it: the eight with their sounds, once through; a tap: that one with its sound
        let t = 0;
        let alive = -1;
        let run = false;
        let heard = 0;
        const hearRow = this.hearRow(() => {
          if (run) {
            run = false;
            hearing.stop();
          } else {
            this.stopMusic();
            t = 0;
            alive = -1;
            heard = 0;
            run = true;
          }
          hearRow.set(run);
        }, 'Or tap an emote.');
        const views = pack.emotes.map((x, i) => {
          const cell = button('emote-cell', '', () => {
            run = false;
            this.stopMusic();
            hearRow.set(false);
            t = i * 1.3 + 0.001;
            alive = i;
            hearing.emote(id, x.id);
          });
          cell.setAttribute('aria-label', `${x.name || x.id}: hear it`);
          // the eight fit a phone's width too
          const v = new EmoteView(globalThis.matchMedia && matchMedia('(max-width: 420px)').matches ? 34 : 40);
          v.set(id, x.id, i);
          cell.append(v.el, el('small', '', String(i + 1)));
          stage.append(cell);
          return v;
        });
        packBox.replaceChildren(...head(), stage, hearRow.el);
        let last = 0;
        const step = (now) => {
          if (!stage.isConnected) return;
          this.packTimer = requestAnimationFrame(step);
          t += last ? Math.min(0.1, (now - last) / 1000) : 0;
          last = now;
          const at = Math.floor(t / 1.3) % views.length;
          if (at !== alive) {
            alive = at;
            if (run) {
              // once through, then quiet again
              if (heard >= views.length || !hearing.on) {
                run = false;
                hearRow.set(false);
              } else {
                heard++;
                hearing.emote(id, pack.emotes[at].id);
              }
            }
          }
          views.forEach((v, i) => v.draw(i === at ? t % 1.3 : -1));
        };
        this.packTimer = requestAnimationFrame(step);
        return true;
      };
      if (!draw()) {
        const off = onEmotePacks(() => {
          if (draw() || box.dataset.key !== key) off();
        });
        wantEmotePack(id);
      }
    }
    if (kind === 'entrance') {
      const id = idOf(it.what);
      box.hidden = false;
      const hearRow = this.hearRow(() => {
        if (hearing.playing) {
          hearing.stop();
          return;
        }
        this.stopMusic();
        const pic = this.pagePicture.querySelector('.gift-pic');
        if (pic && pic.replay) pic.replay();
        hearing.entrance(id);
      }, '');
      this.stopHearWatch = hearing.onChange((playing) => hearRow.set(playing));
      box.append(...head(), hearRow.el);
    }
  }

  /**
   * Hear it, beside its words (`more`, while the sounds are on): `toggle` plays or stops; set(on) shows Stop while it
   * plays. With the emote sounds off (Your style) it says so and plays nothing.
   */
  hearRow(toggle, more) {
    const row = el('div', 'shop-hear');
    const on = hearing.on;
    const b = pill('small ghost shop-hear-it', 'Hear it', 'speaker', toggle);
    b.disabled = !on;
    const words = el('small', 'shop-hear-words', on ? more : 'Emote sounds are off: Your style, Emote sounds.');
    row.append(b, words);
    return {
      el: row,
      set: (playing) => b.set(playing ? 'Stop' : 'Hear it', playing ? 'pause' : 'speaker'),
    };
  }

  /**
   * A piece of a look's music, or its alerts' sounds one after another (show "sounds"), here only (a second click,
   * another's or the shop closing stops it); one sound at a time with the previews (hearing.js).
   */
  async toggleMusic(id, button, show = 'music') {
    if (this.music && this.music.look === id && this.music.show === show) {
      this.stopMusic();
      return;
    }
    this.stopMusic();
    hearing.stop();
    const url = await this.o.source.show(id, show);
    if (!url) return;
    const audio = new Audio(url);
    audio.volume = 0.7;
    this.music = { look: id, audio, button, show };
    button.set(show === 'sounds' ? 'Stop' : 'Stop the music', 'pause');
    audio.addEventListener('ended', () => this.stopMusic());
    audio.play().catch(() => this.stopMusic());
  }

  stopMusic() {
    if (!this.music) return;
    this.music.audio.pause();
    const b = this.music.button;
    if (b.classList.contains('shop-listen-sounds')) b.set('Hear its alerts', 'speaker');
    else b.set(b.classList.contains('shop-hero-listen') ? 'Listen' : 'Listen to its music', 'music');
    this.music = null;
  }

  renderPage() {
    const open = !!this.page;
    this.pageBox.hidden = this.pageVeil.hidden = !open;
    this.el.querySelector('.shop-box').classList.toggle('paged', open);
    if (!open) return;
    const friend = this.mode === 'friend';
    const name = friend ? (this.friend && this.friend.name) || 'your friend' : '';
    const items = this.items();
    const it = this.item;
    const tier = this.page.tier ? MEMBERSHIPS.find((m) => m.key === this.page.tier) : null;
    const options = this.page.look ? lookPage(items, this.page.look) : tier ? memberLengths(items, tier.key) : [];
    const lookInfo = this.page.look && this.o.source.listed ? this.o.source.listed.looks.find((l) => l.id === this.page.look) : null;
    // The picture of what is chosen
    const key = `${it ? it.what : ''}|${this.design}|${this.shownPicture()}`;
    if (this.pagePicture.dataset.key !== key) {
      this.pagePicture.dataset.key = key;
      this.pagePicture.replaceChildren(giftPicture(this.o.source, it ? it.what : '', friend ? this.design : 'winter', 'shop-big', { animate: true, name: this.shownName(), picture: this.shownPicture() }));
    }
    this.pageTitle.textContent = this.page.code ? (friend ? 'Give a code you bought' : 'Redeem a code') : lookInfo ? lookInfo.name : tier ? tier.name : it ? it.name : '';
    this.pageSub.textContent = this.page.code ? (friend ? `Paste it: the shop sees what it holds, and it goes to ${name} wrapped.` : 'Paste the code from Ko-fi\'s e-mail: the shop sees what it holds.')
      : lookInfo ? (isNew(lookInfo.from, today()) ? `This week's look, out since ${dayWords(lookInfo.from)}` : lookInfo.from ? `Out since ${dayWords(lookInfo.from)}` : 'A look for the stream scenes')
        : tier ? `${timedLine(tier.line, friend)}. Paid once, it ends by itself${friend ? `, and its time begins when ${name} redeems it` : ''}.` : it ? `${it.price} · ${it.line}` : '';
    // Each way to get a look
    this.options.hidden = options.length < 2;
    this.options.replaceChildren(...options.map((op) => {
      const k = kindOf(op.what);
      const on = it && it.what === op.what;
      const mine = this.mine(op.what);
      const b = button(`shop-option${on ? ' on' : ''}${mine ? ' mine' : ''}`, '', () => {
        if (this.purchaseRef) return;
        this.item = op;
        this.peeked = null;
        if (this.code) this.check();
        this.keep();
        this.render();
      });
      b.setAttribute('role', 'radio');
      b.setAttribute('aria-checked', String(!!on));
      const words = OPTION_WORDS[k] || (tier ? { name: monthsWords(memberOf(op.what).months), line: op.what === 'year' ? 'The best price' : '' } : { name: op.name, line: op.line });
      const w = el('span', 'shop-option-words');
      w.append(el('b', '', words.name));
      if (words.line) w.append(el('small', '', friend ? words.line : words.line.replace('they arrive', 'you arrive')));
      b.append(el('span', 'shop-radio'), w, el('span', 'shop-option-price', mine ? this.mineWords(mine) : op.price));
      b.disabled = !!this.purchaseRef && !on;
      return b;
    }));
    this.renderGet(lookInfo, it);
    // One's own already: nothing to buy
    const mine = it ? this.mine(it.what) : '';
    this.mineSaid.hidden = !mine;
    this.mineSaid.replaceChildren(icon('check', 16), el('span', '', !friend ? (mine === 'included' ? 'Included for you as a supporter.' : 'This is yours already.')
      : mine === 'included' ? `${name} has everything as a supporter.` : `${name} has this already. Pick something else for them.`));
    // Some pieces of a look owned already: the whole set would bring them twice, so the rest is named
    const PIECE_WORDS = { look: 'the look', plate: 'the nameplate', emotes: 'the emotes', entrance: 'the entrance' };
    const pieceKinds = ['look', 'plate', 'emotes', 'entrance'];
    const had = options.filter((op) => pieceKinds.includes(kindOf(op.what)) && this.mine(op.what));
    const rest = options.filter((op) => pieceKinds.includes(kindOf(op.what)) && !this.mine(op.what));
    const skinOf = options.find((op) => kindOf(op.what) === 'set' || kindOf(op.what) === 'lookskin');
    const hasSkin = skinOf && skinOf.skin && this.owner() ? this.owner().owns(`skin:${skinOf.skin}`) : false;
    const partly = !mine && it && ['set', 'lookskin'].includes(kindOf(it.what)) && (had.length > 0 || hasSkin);
    this.partSaid.hidden = !partly;
    if (partly) {
      const have = had.map((op) => PIECE_WORDS[kindOf(op.what)]).concat(hasSkin ? ['the controller skin'] : []);
      const list = (a) => (a.length > 1 ? `${a.slice(0, -1).join(', ')} and ${a[a.length - 1]}` : a[0] || '');
      const who = friend ? `${name} has` : 'You have';
      const left = rest.map((op) => `${OPTION_WORDS[kindOf(op.what)].name} · ${op.price}`);
      this.partSaid.textContent = `${who} ${list(have)} already.${left.length ? ` On their own: ${left.join(', ')}.` : ''}`;
    }
    const buying = !!it && !mine && !this.purchaseRef && !this.done;
    const fromPurchase = !!this.purchaseRef;
    this.fromPurchase.hidden = !fromPurchase;
    for (const e of [this.buyStep, this.buy, this.buyNote]) e.hidden = !buying;
    const codeShown = !mine && !fromPurchase && !this.done && !this.browsing();
    this.codeStep.hidden = this.codeRow.hidden = !codeShown;
    this.codeStep.querySelector('.shop-step-n').textContent = this.page.code || !it ? '1' : '2';
    if (it && buying) {
      this.buy.set(`Buy on Ko-fi · ${it.price}`, 'enter');
      this.buy.classList.toggle('quiet', !!this.code);
      // A matching set's item brings a code for each friend (every code the whole set)
      this.buyNote.textContent = kindOf(it.what) === 'match'
        ? (friend ? `Ko-fi e-mails you ${it.of === 4 ? 'four codes' : 'two codes'} after paying: one is yours, ${it.of === 4 ? 'each of the others goes to a friend. Paste one of those here.' : `the other goes to ${name}. Paste that one here.`}`
          : `Ko-fi e-mails you ${it.of === 4 ? 'four codes' : 'two codes'} after paying: redeem one here, give the ${it.of === 4 ? 'others to your friends' : 'other to your friend'}.`)
        : `${it.option ? `On Ko-fi, choose “${it.option}”. ` : ''}Ko-fi e-mails you the code after paying${friend ? ': don\'t redeem it yourself, it\'s theirs.' : '.'}`;
    }
    // What the code holds
    const f = this.peeked ? this.peeked.fits : '';
    const holds = this.holdsItem();
    const typed = this.codeField.input.value.trim();
    this.status.className = `shop-status ${f === 'ok' ? 'good' : f === 'used' || this.peeking ? 'soft' : 'bad'}`;
    this.status.textContent = !codeShown ? '' : this.peeking ? 'Looking at the code…'
      : this.code.length !== 19 ? (typed.length >= 16 ? 'That\'s no code: a code has 16 letters and digits.' : '')
        : f === 'ok' ? `✓ The code for ${it ? it.name : 'this'}, not used yet.`
          : f === 'used' ? (friend ? `This code is in use already: ${name} would share it with whoever uses it now (it works on six installations).`
            : 'This code is in use already; it works on six installations.')
            : f === 'other' ? (holds ? `This code is for ${holds.name}.` : 'This code is for something else.')
              : f === 'unknown' ? 'This code isn\'t known. Check it against the e-mail.'
                : f === 'replaced' ? 'This code was replaced by a newer one. Use the code from the newest e-mail.' : '';
    this.status.hidden = !this.status.textContent;
    this.instead.hidden = !(codeShown && f === 'other' && holds);
    if (holds) this.instead.set(`It's ${holds.name}: take that`, '');
    // For a friend: wrap and send
    const wrapping = friend && !!it && !mine;
    for (const e of [this.wrapStep, this.papers, this.noteField, this.send, this.sendNote]) e.hidden = !wrapping;
    this.wrapStep.querySelector('.shop-step-n').textContent = fromPurchase ? '1' : '3';
    if (wrapping) {
      for (const b of this.paperButtons) b.classList.toggle('on', b.dataset.design === this.design);
      this.noteField.input.placeholder = `A few words for ${name} (optional)`;
      this.send.set(this.sending && fromPurchase ? 'Wrapping…' : `Send the gift to ${name}`, 'gift');
      this.send.disabled = !this.canSend();
      this.send.classList.toggle('quiet', !this.canSend());
      this.sendNote.textContent = `It goes into your chat, sealed like every message. ${name} opens it with one click and gets it on up to six of their devices.`;
    }
    // For oneself: redeem (on a page that redeems nothing: in the app)
    this.inAppStep.hidden = this.inAppNote.hidden = !(this.browsing() && it && !mine);
    const redeeming = !friend && !mine && !this.done && !this.browsing();
    this.redeemStep.hidden = this.redeemButton.hidden = !redeeming;
    this.redeemStep.querySelector('.shop-step-n').textContent = this.page.code || !it ? '2' : '3';
    this.redeemButton.set(this.sending ? 'Redeeming…' : 'Redeem', 'check');
    this.redeemButton.disabled = !this.canRedeem();
    this.redeemButton.classList.toggle('quiet', !this.canRedeem());
    this.said.textContent = this.note || '';
    this.said.className = `shop-status ${this.done ? 'good' : 'bad'}`;
    this.said.hidden = !this.note;
    this.wearButton.hidden = friend || !it || !(mine || this.done) || !this.o.wear;
    this.wearButton.set(['emotes', 'entrance'].includes(kindOf(it ? it.what : '')) ? 'See it' : 'Wear it', '');
  }
}
