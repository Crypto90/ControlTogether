// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One's entrance (docs/entrances.md), chosen under Controller skins as the app's SkinsPage.qml does it:
// the group "Entrance", a small stage on which the entrance under the pointer (or the one worn) plays as
// everybody sees one arrive, and a tile for Pop in and for each entrance one can wear, the others locked.
// The page (skinsdialog.js: a supporter has every one but Kindred) and the phones' web view (looksapp.js:
// also those bought, by their proofs) use it alike; whoever uses it keeps the choice and sends it.

import { el } from './dom.js';
import { group, row } from './setparts.js';
import { ENTRANCE_SECONDS, entranceFrame, entranceOf } from './entrancemotion.js';
import { entranceArt, entranceArtUrl, entranceFont, entranceReady, onEntrances, wantEntrance } from './entrancefiles.js';
import { drawEntrance } from './entrancedraw.js';
import { hearing } from './hearing.js';
import { watch } from './inview.js';

/** Where the choice is kept ('' for Pop in), on the page and in the phones' web view alike. */
export const KEY_ENTRANCE = 'ct.skins.entrance';
const ID = /^[a-z0-9][a-z0-9-]{0,31}$/;
/** After an entrance on the stage, a moment of rest before it plays again. */
const REST = 1.2;

/** Whether `id` can be an entrance one wears (coplay EntranceIdForm): never Pop in, which is everybody's. */
export function entranceIdForm(id) {
  return typeof id === 'string' && ID.test(id) && id !== 'hello';
}

/**
 * The entrances one can wear, after Pop in, from the looks server's list (`listed`: its "entrances", {id, name,
 * look, earned, kofi}): those of no look in its order (the premium ones, Kindred), then the looks' own by name.
 * @return {{id: string, name: string, earned: boolean, look: string, kofi: string}[]}
 */
export function wearableEntrances(listed) {
  const kofiOf = (e) => (typeof e.kofi === 'string' && /^[a-z0-9]{1,40}$/i.test(e.kofi) ? e.kofi.toLowerCase() : '');
  const looks = [];
  for (const e of Array.isArray(listed) ? listed : []) {
    if (!e || !entranceIdForm(e.id) || e.id === 'hello') continue;
    if (looks.some((x) => x.id === e.id)) continue;
    looks.push({
      id: e.id,
      name: typeof e.name === 'string' && e.name.trim() ? e.name.trim().slice(0, 40) : e.id,
      earned: e.earned === true,
      look: typeof e.look === 'string' && ID.test(e.look) ? e.look : '',
      kofi: kofiOf(e),
    });
  }
  const own = looks.filter((e) => !e.look);
  return own.concat(looks.filter((e) => e.look).sort((a, b) => a.name.localeCompare(b.name)));
}

/**
 * A small stage on which one entrance plays over and over, with one's picture and name, as everybody sees
 * one arrive: drawn while it is on the screen, quiet (its sound only when one is chosen: entranceGroup()).
 */
export class EntranceStage {
  constructor({ name = 'You', picture = '' } = {}) {
    this.el = el('div', 'entrance-stage');
    this.canvas = document.createElement('canvas');
    this.canvas.setAttribute('aria-hidden', 'true');
    this.waiting = el('span', 'entrance-stage-wait');
    this.caption = el('div', 'entrance-stage-caption');
    this.el.append(this.canvas, this.waiting, this.caption);
    this.el.setAttribute('role', 'img');
    this.name = name || 'You';
    this.img = null;
    if (picture) {
      this.img = new Image();
      this.img.src = picture;
    }
    this.id = 'hello';
    this.start = 0;
    this.raf = 0;
    this.idle = 0;
    // drawn only while it is on the screen (scrolled to, its page shown)
    this.seen = typeof IntersectionObserver !== 'function';
    this.stopSeeing = watch(this.el, (on) => {
      this.seen = on;
      if (on) this.kick();
    });
    this.stopWaiting = onEntrances(() => this.kick());
  }

  /** Plays entrance `id` from its start (its file fetched first, if it is not here yet). */
  show(id, label = '') {
    this.id = entranceIdForm(id) ? id : 'hello';
    this.start = performance.now();
    if (this.id !== 'hello') wantEntrance(this.id);
    this.el.setAttribute('aria-label', `${label || entranceOf(this.id).name}, as everybody sees you arrive`);
    this.kick();
  }

  kick() {
    if (!this.raf && typeof requestAnimationFrame === 'function') this.raf = requestAnimationFrame((t) => this.tick(t));
  }

  tick(t) {
    this.raf = 0;
    // Gone with its window, or not on the screen: no more frames until it is shown again
    if (!this.el.isConnected) {
      this.stopWaiting();
      this.stopSeeing();
      return;
    }
    // scrolled away: no frames until it is seen again (watch() starts it)
    if (!this.seen) return;
    if (!this.el.getClientRects().length) {
      // hidden (its window closed, its page not shown): looked at again in a while
      if (!this.idle) {
        this.idle = setTimeout(() => {
          this.idle = 0;
          this.kick();
        }, 500);
      }
      return;
    }
    const ready = entranceReady(this.id);
    this.waiting.textContent = ready ? '' : `${entranceOf(this.id).id === this.id ? entranceOf(this.id).name : this.id} is on its way…`;
    const elapsed = ((t - this.start) / 1000) % (ENTRANCE_SECONDS + REST);
    this.draw(ready && elapsed <= ENTRANCE_SECONDS ? elapsed : null);
    this.raf = requestAnimationFrame((x) => this.tick(x));
  }

  draw(elapsed) {
    const c = this.canvas;
    const w = c.clientWidth;
    const h = c.clientHeight;
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(h * dpr)) {
      c.width = Math.round(w * dpr);
      c.height = Math.round(h * dpr);
    }
    const ctx = c.getContext('2d');
    if (!ctx) return;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, c.width, c.height);
    if (elapsed === null || !w || !h) return;
    ctx.scale(dpr, dpr);
    const id = this.id;
    // the banner a fifth of the stage's height, never so wide that it leaves it (as the app's stage)
    const u = Math.min(h * 0.2, w / 7.4);
    drawEntrance(ctx, entranceFrame(id, elapsed, 3, this.name, '#8c52ff'), {
      w, h, u, atY: 0.5, name: this.name, picture: this.img && this.img.complete && this.img.naturalWidth ? this.img : null,
      pixelArt: id === 'pixel', art: (piece) => entranceArt(id, piece), lookFont: entranceFont(id),
    });
  }
}

/**
 * The group "Entrance": what it is, the stage, and the tiles.
 * @param {object} o
 * @param {string} o.chosen the entrance worn ('' for Pop in)
 * @param {(id: string) => boolean} o.owns whether one may wear it
 * @param {object[]} o.list wearableEntrances()
 * @param {(id: string) => void} o.choose wear it from the next session on ('' for Pop in)
 * @param {(e: object) => void} [o.get] where one not one's own is had (Ko-fi; nothing for Kindred)
 * @param {string} o.subtitle the line under "Your entrance"
 * @param {HTMLElement[]} [o.controls] beside it (the Ko-fi shop)
 * @param {string} [o.name] one's name on the stage
 * @param {string} [o.picture] one's picture on the stage
 */
export function entranceGroup(o) {
  const g = group('Entrance', [row({ title: 'Your entrance', textMin: 150, subtitle: o.subtitle, controls: o.controls || [] })]);
  const stage = new EntranceStage({ name: o.name, picture: o.picture });
  const getIt = el('button', 'pill ghost small entrance-get', 'Get it on Ko-fi');
  getIt.type = 'button';
  stage.caption.append(el('b', 'entrance-stage-name'), getIt);
  const tiles = [{ id: '', name: 'Pop in', earned: false }].concat(o.list || []);
  let shown = null;
  const show = (e) => {
    shown = e;
    const owned = !e.id || o.owns(e.id);
    const worn = (e.id || '') === (o.chosen || '');
    stage.caption.firstChild.textContent = e.name + (worn ? ' · In use' : '');
    getIt.hidden = owned || e.earned || !o.get;
    stage.show(e.id || 'hello', e.name);
  };
  getIt.addEventListener('click', () => {
    if (shown && o.get) o.get(shown);
  });
  const grid = el('div', 'entrance-grid');
  grid.setAttribute('role', 'radiogroup');
  grid.setAttribute('aria-label', 'Your entrance');
  for (const e of tiles) {
    const owned = !e.id || o.owns(e.id);
    const chosen = (e.id || '') === (o.chosen || '');
    const b = el('button', 'entrance-tile' + (chosen ? ' chosen' : '') + (owned ? '' : ' locked'));
    b.type = 'button';
    b.setAttribute('role', 'radio');
    b.setAttribute('aria-checked', chosen ? 'true' : 'false');
    b.setAttribute('aria-label', owned ? e.name : e.earned ? `${e.name}, not yours yet: bring three friends` : `${e.name}, not yours yet: 2 € on Ko-fi`);
    // Its banner, as small as a tile takes it (the colour of the entrance until its drawing is here)
    const banner = el('span', 'entrance-banner');
    banner.style.setProperty('--entrance-colour', entranceOf(e.id || 'hello').color || '#8c52ff');
    const url = entranceArtUrl(e.id || 'hello', 'plate');
    if (url) {
      const img = el('img');
      img.alt = '';
      img.src = url;
      banner.append(img);
      banner.classList.add('with-art');
    }
    const line = el('small', 'entrance-line', chosen ? 'In use' : owned ? 'Use' : e.earned ? 'Bring 3 friends' : '2 € · Ko-fi');
    b.append(banner, el('b', 'entrance-name', e.name), line);
    // Under the pointer or the keyboard's focus: on the stage. One's own is put on; another is only tried
    b.addEventListener('pointerenter', () => show(e));
    b.addEventListener('focus', () => show(e));
    // chosen (or tried): it arrives again with its sound (asked for by this click, never on the pointer alone)
    b.addEventListener('click', () => {
      show(e);
      hearing.entrance(e.id || 'hello');
      if (owned && !chosen) o.choose(e.id || '');
    });
    grid.append(b);
  }
  g.card.append(stage.el, grid);
  show(tiles.find((e) => (e.id || '') === (o.chosen || '')) || tiles[0]);
  return g;
}
