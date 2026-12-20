// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The right side's stage (docs/shop.md "The right side"; the desktop app's is ShopStage.qml): what a thing of the
// shop is, shown the same way for every kind of it. On top the piece itself, large and moving, with its sound's
// button on it (where the picture is, never further down); under it, for a look, the row of its pieces: a tap shows
// one, and what the chosen way to get the look does not hold is dimmed; then what there is more of that piece: a
// look's scenes, a pack's eight emotes, a skin on each controller, what a membership brings. Looking never chooses,
// and nothing sounds by itself.

import { button, el } from './dom.js';
import { icon } from './menu.js';
import { idOf, kindOf } from './friends/gift.js';
import { giftPicture, skinsFan } from './friends/giftview.js';
import { SkinPadView } from './skinpad.js';
import { demoPad } from './padshapes.js';
import { memberArt } from './memberart.js';
import { EmoteView } from './emotes.js';
import { packOf } from './emotemotion.js';
import { wantEmotePack, onEmotePacks } from './emotepacks.js';
import { hearing } from './hearing.js';
import { stageStart, theirWords } from './shopmodel.js';

const SCENES = [['lobby', 'Lobby'], ['brb', 'Be right back'], ['play', 'Play with us'], ['difficulties', 'Technical difficulties'],
  ['ending', 'Thanks for watching'], ['alerts', 'Its alerts']];
const SHAPES = [['ds', 'PS5'], ['ds4', 'PS4'], ['xb', 'Xbox']];
/** How long a scene stands, and an emote. */
const SCENE_MS = 3200;
const EMOTE_S = 1.3;

const calm = () => typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;

export class ShopStage {
  /**
   * @param {object} o
   *   source: GiftSource (friends/giftview.js)
   *   music(look, show, button): a look's music or its alerts' sounds, on or off (button.playing(on) follows)
   *   stopMusic()
   */
  constructor(o) {
    this.o = o;
    this.at = '';
    this.el = el('div', 'shop-show');
    // always as high, whatever stands on it: what is under it never jumps while one looks from piece to piece
    this.stage = el('div', 'shop-stage');
    const seen = el('div', 'shop-stage-view');
    this.layers = el('div', 'shop-stage-layers');
    this.tag = el('span', 'shop-stage-tag');
    this.sounds = el('div', 'shop-stage-sounds');
    seen.append(this.layers, this.tag, this.sounds);
    this.more = el('div', 'shop-stage-more');
    this.stage.append(seen, this.more);
    this.rail = el('div', 'shop-rail');
    this.rail.setAttribute('role', 'group');
    this.rail.setAttribute('aria-label', 'Its pieces: look at each');
    this.about = el('p', 'shop-stage-about');
    this.points = el('ul', 'shop-points');
    this.el.append(this.stage, this.rail, this.about, this.points);
  }

  /**
   * What the page is about now.
   * @param {object} s {pieces: stagePieces(), what: the chosen item ('' with none yet), look: the server's look or null,
   *   friend: a gift shop, name, picture: who the pieces are shown on, design: the paper's colours,
   *   art: a membership's picture (memberart.js) or '', points: what it brings}
   */
  show(s) {
    const page = [s.look ? s.look.id : '', s.pieces.map((p) => p.what).join(), s.name, s.picture].join('|');
    const chosen = [page, s.what, s.design, s.art].join('|');
    const sameThing = this.page === page && this.s && this.s.what === s.what;
    this.s = s;
    if (this.page !== page) {
      this.page = page;
      this.makeRail();
    }
    if (this.chosen !== chosen) {
      this.chosen = chosen;
      // only the paper changed: the piece looked at stays
      this.view(sameThing && this.at ? this.at : stageStart(s.what));
    }
    this.mark();
  }

  /** The page closed: nothing moves or sounds any more. */
  hide() {
    this.still();
    this.page = this.chosen = this.at = '';
    this.layers.replaceChildren();
    this.rail.replaceChildren();
  }

  still() {
    cancelAnimationFrame(this.raf);
    clearInterval(this.timer);
    this.raf = this.timer = 0;
    if (this.stopWatch) this.stopWatch();
    this.stopWatch = null;
    this.o.stopMusic();
    hearing.stop();
  }

  // ---------------------------------------------------- the row of its pieces

  makeRail() {
    const { pieces, design, name, picture } = this.s;
    this.rail.hidden = !pieces.length;
    this.tiles = pieces.map((p) => {
      const b = button('shop-tile', '', () => {
        if (this.at !== p.key) this.view(p.key);
        this.mark();
      });
      b.append(giftPicture(this.o.source, p.what, design, 'shop-tile-pic', { name, picture }), el('span', '', p.name));
      b.dataset.key = p.key;
      return b;
    });
    this.rail.replaceChildren(...this.tiles);
  }

  /** Which tile is looked at, and which ones the chosen way holds. */
  mark() {
    const { pieces, friend } = this.s;
    const at = pieces.find((p) => p.key === this.at);
    (this.tiles || []).forEach((b, i) => {
      const p = pieces[i];
      if (!p) return;
      b.classList.toggle('on', p.key === this.at);
      b.classList.toggle('out', !p.inside);
      b.setAttribute('aria-pressed', String(p.key === this.at));
      b.setAttribute('aria-label', p.inside ? p.name : `${p.name}, not part of your choice`);
    });
    this.about.hidden = !at;
    if (at) {
      const words = [el('b', '', at.key === 'set' ? 'The whole set' : at.name), el('span', '', friend ? theirWords(at.line) : at.line)];
      if (!at.inside) words.push(el('em', '', 'Not part of your choice'));
      this.about.replaceChildren(...words);
    }
  }

  // ---------------------------------------------------- the stage

  /** Shows one piece ('set', 'look', 'skin', ... or the item's own kind): the one before fades under it. */
  view(key) {
    this.still();
    this.at = key;
    const s = this.s;
    const p = s.pieces.find((x) => x.key === key);
    const what = p ? p.what : s.what;
    const kind = kindOf(what);
    this.sounds.replaceChildren();
    this.more.replaceChildren();
    // the band for more of it (its scenes, its eight, the controllers) there from the start: the piece is drawn beside it
    const look = kind === 'look' && s.look && s.look.preview !== false && !s.art;
    this.more.hidden = !look && kind !== 'skin' && kind !== 'emotes';
    this.points.hidden = true;
    this.say('');
    const layer = el('div', 'shop-stage-layer');
    const before = [...this.layers.children];
    this.layers.append(layer);
    if (before.length) {
      layer.classList.add('come');
      setTimeout(() => before.forEach((x) => x.remove()), 260);
    }
    if (s.art) this.membership(layer);
    else if (look) this.scenes(layer, s.look);
    else if (kind === 'skin') this.skin(layer, idOf(what));
    else if (kind === 'emotes') this.emotes(layer, idOf(what));
    else if (kind === 'entrance') this.entrance(layer, what);
    else if (kind === 'four') this.four(layer);
    else {
      layer.append(this.picture(what));
      // the whole set has its look's music too
      if (kind === 'set' && s.look) this.musicButtons(s.look, ['music']);
    }
  }

  picture(what, animate = true) {
    const s = this.s;
    return giftPicture(this.o.source, what, s.design, 'shop-big', { animate, name: s.name, picture: s.picture });
  }

  /** The small word on the stage: which scene, which emote. */
  say(words) {
    this.tag.textContent = words;
    this.tag.hidden = !words;
  }

  /** A sound's button, on the stage: it says what it plays, and Stop while it does. */
  soundButton(words, iconName, label, toggle) {
    const b = button('shop-sound', '', toggle);
    b.playing = (on) => b.replaceChildren(icon(on ? 'pause' : iconName, 15), el('span', '', on ? 'Stop' : words));
    b.playing(false);
    b.setAttribute('aria-label', label);
    this.sounds.append(b);
    return b;
  }

  /** With the emote sounds off (Your style) an emote or an entrance cannot be heard: the button says so. */
  hearButton(label, toggle) {
    const b = this.soundButton('Hear it', 'speaker', label, toggle);
    if (!hearing.on) {
      b.disabled = true;
      b.replaceChildren(icon('speaker', 15), el('span', '', 'Emote sounds are off'));
      b.title = 'Your style, Emote sounds';
    }
    return b;
  }

  musicButtons(look, shows) {
    const has = Array.isArray(look.shows) ? look.shows : [];
    if (shows.includes('music') && has.includes('music')) {
      const b = this.soundButton('Music', 'music', 'Listen to a piece of its music', () => this.o.music(look.id, 'music', b));
    }
    if (shows.includes('sounds') && has.includes('sounds')) {
      const b = this.soundButton('Alerts', 'speaker', 'Hear its alerts', () => this.o.music(look.id, 'sounds', b));
    }
  }

  /** A look's ground behind a piece, dimmed; the paper's colours until it is here, or without one. */
  ground(layer) {
    const box = el('div', `gift-pic ${this.s.design} shop-big`);
    layer.append(box);
    const look = this.s.look || this.lookOf(this.s.what);
    if (look) {
      this.o.source.show(look.id, 'ground').then((url) => {
        if (!url || !layer.isConnected) return;
        const img = el('img', 'shop-stage-ground');
        img.alt = '';
        img.onload = () => img.classList.add('here');
        img.src = url;
        box.append(img);
      });
    }
    return box;
  }

  /** The look a piece bought on its own is of (its skin's, its pack's), for the ground behind it. */
  lookOf(what) {
    const list = this.o.source.listed;
    if (!list) return null;
    const rows = { skin: list.skins, emotes: list.emotes, entrance: list.entrances }[kindOf(what)] || [];
    const one = rows.find((x) => x.id === idOf(what));
    return (one && one.look && (list.looks || []).find((l) => l.id === one.look)) || null;
  }

  // ---- a look: its scenes one after another, its alerts; each a tap away

  scenes(layer, look) {
    const src = this.o.source;
    const shows = Array.isArray(look.shows) ? look.shows : [];
    const scenes = [['', 'Starting soon']].concat(SCENES.filter(([n]) => shows.includes(n)));
    const box = el('div', `gift-pic ${this.s.design} shop-big wait`);
    layer.append(box);
    const strip = el('div', 'shop-strip');
    let now = -1;
    const show = (i, byHand) => {
      if (byHand) {
        clearInterval(this.timer);
        this.timer = 0;
      }
      if (i === now || !scenes[i].ready) return;
      now = i;
      const img = el('img', 'shop-scene');
      img.alt = '';
      img.src = scenes[i].url;
      const old = [...box.querySelectorAll('.shop-scene')];
      box.append(img);
      box.classList.remove('wait');
      // the new one over the old, which goes once it is covered: no flicker between them
      setTimeout(() => old.forEach((x) => x.remove()), 450);
      [...strip.children].forEach((c, k) => {
        c.classList.toggle('on', k === i);
        c.setAttribute('aria-pressed', String(k === i));
      });
      this.say(scenes[i][1]);
    };
    scenes.forEach((scene, i) => {
      const b = button('shop-strip-one', '', () => show(i, true));
      b.setAttribute('aria-label', scene[1]);
      const img = el('img', '');
      img.alt = '';
      b.append(img);
      strip.append(b);
      (scene[0] ? src.show(look.id, scene[0]) : src.preview(look.id)).then((url) => {
        if (!url) {
          b.hidden = true;
          return;
        }
        img.onload = () => {
          scene.url = url;
          scene.ready = true;
          b.classList.add('here');
          if (i === 0 && now < 0 && layer.isConnected) show(0);
        };
        img.src = url;
      });
    });
    this.more.append(strip);
    this.more.hidden = scenes.length < 2;
    if (scenes.length > 1) {
      if (!calm()) {
        this.timer = setInterval(() => {
          for (let k = 1; k < scenes.length; k++) {
            const i = (now + k) % scenes.length;
            if (scenes[i].ready) return show(i);
          }
        }, SCENE_MS);
      }
    }
    this.musicButtons(look, ['music', 'sounds']);
  }

  // ---- a controller skin, playing by itself, on each controller it is drawn for

  skin(layer, id) {
    const box = this.ground(layer);
    box.classList.add('wait');
    const hold = el('div', 'shop-stage-skin');
    box.append(hold);
    this.o.source.skin(id).then((skin) => {
      if (!skin || !layer.isConnected) return;
      box.classList.remove('wait');
      let pad = null;
      const draw = (shape) => {
        const w = box.clientWidth || 430;
        const h = box.clientHeight || 230;
        pad = new SkinPadView(skin, shape, Math.min(w * 0.62, h * 0.84 * 868 / 672) / 807);
        hold.replaceChildren(pad.el);
        this.shape = shape;
      };
      const shapes = SHAPES.filter(([k]) => skin.shapes[k]);
      draw(shapes.some(([k]) => k === this.shape) ? this.shape : 'ds');
      if (shapes.length > 1) {
        const row = el('div', 'shop-shapes');
        const marks = shapes.map(([k, words]) => {
          const b = button(`shop-shape${this.shape === k ? ' on' : ''}`, words, () => {
            draw(k);
            marks.forEach((x) => x.classList.toggle('on', x === b));
          });
          return b;
        });
        row.append(el('span', '', 'On each controller'), ...marks);
        this.more.replaceChildren(row);
      }
      if (calm()) return;
      const start = performance.now();
      const step = (t) => {
        if (!layer.isConnected) return;
        this.raf = requestAnimationFrame(step);
        const p = demoPad(3 + (t - start) / 1000);
        pad.update({ buttons: p.b, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry });
        hold.style.transform = `translateY(${(4 * Math.sin((t - start) / 900)).toFixed(1)}px) rotate(${(-3 + 1.5 * Math.sin((t - start) / 1400)).toFixed(2)}deg)`;
      };
      this.raf = requestAnimationFrame(step);
    });
  }

  // ---- an emote pack: the one playing large, the eight under it, each a tap away with its sound

  emotes(layer, id) {
    const box = this.ground(layer);
    const big = new EmoteView(120);
    big.el.classList.add('shop-stage-emote');
    box.append(big.el);
    const draw = () => {
      const pack = packOf(id);
      if (!pack || !layer.isConnected) return false;
      big.setSize(Math.round((box.clientHeight || 230) * 0.56));
      let t = 0;
      let at = -1;
      // Hear it: the eight with their sounds, once through; a tap: that one with its sound
      let run = false;
      let heard = 0;
      const stop = () => {
        run = false;
        hear.playing(false);
      };
      const hear = this.hearButton('Hear the emotes with their sounds', () => {
        if (run) {
          stop();
          hearing.stop();
          return;
        }
        this.o.stopMusic();
        run = true;
        heard = 0;
        t = 0;
        at = -1;
        hear.playing(true);
      });
      const row = el('div', 'shop-eight');
      const set = (i) => {
        at = i;
        big.set(id, pack.emotes[i].id, i);
        this.say(pack.emotes[i].name || '');
        cells.forEach((c, k) => c.classList.toggle('on', k === i));
      };
      const cells = pack.emotes.map((x, i) => {
        const cell = button('shop-eight-one', '', () => {
          if (run) stop();
          this.o.stopMusic();
          t = i * EMOTE_S + 0.001;
          set(i);
          hearing.emote(id, x.id);
        });
        cell.setAttribute('aria-label', `${x.name || x.id}: hear it`);
        const v = new EmoteView(36);
        v.set(id, x.id, i);
        v.draw(-1);
        cell.append(v.el);
        return cell;
      });
      row.append(...cells);
      this.more.replaceChildren(row);
      set(0);
      let last = 0;
      const step = (now) => {
        if (!layer.isConnected) return;
        this.raf = requestAnimationFrame(step);
        t += last ? Math.min(0.1, (now - last) / 1000) : 0;
        last = now;
        // asked for less motion: the next one only when asked for
        const next = calm() && !run ? at : Math.floor(t / EMOTE_S) % cells.length;
        if (next !== at) {
          set(next);
          if (run) {
            if (heard >= cells.length || !hearing.on) {
              stop();
            } else {
              heard++;
              hearing.emote(id, pack.emotes[next].id);
            }
          }
        }
        big.draw(t % EMOTE_S);
      };
      this.raf = requestAnimationFrame(step);
      return true;
    };
    if (draw()) return;
    this.stopWatch = onEmotePacks(() => {
      if (draw() && this.stopWatch) {
        this.stopWatch();
        this.stopWatch = null;
      }
    });
    wantEmotePack(id);
  }

  // ---- an entrance: arriving again and again, with its sound when asked

  entrance(layer, what) {
    const pic = this.picture(what, 'loop');
    layer.append(pic);
    const hear = this.hearButton('Hear the entrance with its sound', () => {
      if (hearing.playing) {
        hearing.stop();
        return;
      }
      this.o.stopMusic();
      if (pic.replay) pic.replay();
      hearing.entrance(idOf(what));
    });
    if (!hear.disabled) this.stopWatch = hearing.onChange((playing) => hear.playing(playing));
  }

  // ---- any four skins: four of them, as a hand of cards

  four(layer) {
    const box = el('div', `gift-pic ${this.s.design} shop-big wait`);
    layer.append(box);
    const list = this.o.source.listed;
    const sold = list ? (list.skins || []).filter((x) => x.kofi && !x.earned && !x.set).slice(-4) : [];
    Promise.all(sold.map((x) => this.o.source.skin(x.id))).then((read) => {
      const skins = read.filter(Boolean);
      box.classList.remove('wait');
      if (layer.isConnected) box.append(skins.length === 4 ? skinsFan(box, skins) : el('span', 'gift-words', '4'));
    });
  }

  // ---- a membership: its picture from the shop's cards, and what it brings

  membership(layer) {
    const { art, points, design } = this.s;
    const list = this.o.source.listed;
    const box = el('div', `gift-pic ${design} shop-big moving`);
    const hold = el('div', 'shop-stage-member');
    hold.append(memberArt(art, this.o.source, (list && list.looks) || []));
    box.append(hold);
    layer.append(box);
    if (!points || !points.length) return;
    this.points.replaceChildren(...points.map((words) => {
      const li = el('li', '');
      li.append(icon('check', 15), el('span', '', words));
      return li;
    }));
    this.points.hidden = false;
  }
}
