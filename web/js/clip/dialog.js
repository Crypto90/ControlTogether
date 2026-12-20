// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your clip (docs/clips.md), as the app's gui/src/qml/ClipDialog.qml: one of the kept clips to cut, wide or
// upright, with what is in it and where, and its video. draw.js draws the preview the way make.js makes the
// video; what is chosen is scene.js's `look`. The phone and TV apps show this page too (clipapp.js), with the
// clips the app kept.

import { button, el } from '../dom.js';
import { allPacks } from '../emotemotion.js';
import { emotePicture, onEmotePacks, wantEmotePack } from '../emotepacks.js';
import { icon } from '../menu.js';
import { plateFrame, plateName } from '../plateview.js';
import { segmented, slider, toggle } from '../setparts.js';
import { CLIP_RATE, FORMAT, PIECE, mixClip } from './core.js';
import { ClipRender, sizeFor } from './draw.js';
import { cannotMake, makeVideo } from './make.js';
import * as S from './scene.js';

const STRIP = 12;
const SHORTEST = 1000;
const PLAY = '<svg width="26" height="26" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true"><path d="M8 5.5v13l10.500-6.500z"/></svg>';

const time = (ms) => {
  const s = Math.round(ms / 1000);
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
};

/** "Nova, Leo and Mia". */
export function othersOf(clip) {
  const names = clip.people().filter((p) => !p.self && !p.leftOut && p.name).map((p) => p.name);
  return names.length > 1 ? `${names.slice(0, -1).join(', ')} and ${names[names.length - 1]}` : names[0] || '';
}

/** A video's file name: the game, the day, the format. */
export function videoName(clip, format, when = new Date(clip.madeMs)) {
  const two = (n) => String(n).padStart(2, '0');
  const game = (clip.game || 'Clip').replace(/[\\/:*?"<>|\u0000-\u001f]/g, '').trim() || 'Clip';
  return `${game} ${when.getFullYear()}-${two(when.getMonth() + 1)}-${two(when.getDate())} ${two(when.getHours())}.${two(when.getMinutes())}${format === FORMAT.Upright ? ' upright' : ''}.mp4`;
}

/**
 * @param {object} o
 * @param {() => Array<{id: string, thumb: string, seconds: number}>} o.kept the kept clips, the newest first
 * @param {(id: string) => Promise<import('./core.js').Clip>} o.load
 * @param {(id: string) => void} o.remove
 * @param {string} o.id the one to open
 * @param {boolean} o.supporter
 * @param {string} o.look what was chosen last (a string from onLook)
 * @param {(look: string) => void} o.onLook
 * @param {() => string[]} [o.packs] the emote packs one has (their ids): those can be put into a clip
 * @param {((blob: Blob, name: string) => Promise<string>)|null} o.save saves the video; what to say then
 * @param {((blob: Blob, name: string) => Promise<string>)|null} o.share hands it to the system's share sheet, where there is one
 * @param {object} [o.sink] who makes the sound and the file (make.js); the video is what its end() gives then
 * @param {string} [o.cannot] what to say where no video can be made, instead of the page's words
 * @param {string} [o.logo]
 * @param {() => AudioContext|null} o.audio
 * @param {HTMLElement} [o.page] a page of its own (the phone apps) instead of a dialog over the game
 * @param {() => void} [o.onClose]
 * @param {(problem: string) => void} [o.onOpened] the clip is on the page, or why not
 */
export function openClipDialog(o) {
  const d = el(o.page ? 'div' : 'dialog', `dialog modal-card clip-dialog${o.page ? ' clip-page' : ''}`);
  d.setAttribute('aria-labelledby', 'clip-title');
  const badge = el('div', 'modal-badge app');
  const logo = el('img', '');
  logo.src = o.logo || 'img/logo.svg';
  logo.alt = '';
  badge.append(logo);
  const kicker = el('div', 'modal-kicker', '\u00a0');
  const h = el('h2', '', 'Your clip');
  h.id = 'clip-title';
  const titles = el('div', 'modal-titles');
  titles.append(kicker, h);
  const x = button('modal-x', '×', () => close());
  x.setAttribute('aria-label', 'Close');
  const head = el('div', 'modal-head');
  head.append(badge, titles, x);

  let look = S.readLook(o.look, o.supporter);
  const keep = () => o.onLook(S.keepLook(look));
  /** What is taken hold of in the picture: {what: "pads"|"cams"|"added", index}, or null. */
  let held = null;

  // ---- the clip itself
  const box = el('div', 'clip-view');
  const canvas = el('canvas', 'clip-picture');
  const playButton = button('clip-play', '', () => (playing ? pause() : play()));
  playButton.innerHTML = PLAY;
  playButton.setAttribute('aria-label', 'Play');
  const over = el('div', 'clip-making');
  const overText = el('b', '');
  const overBar = el('i', '');
  const bar = el('div', 'clip-bar');
  bar.append(overBar);
  over.append(overText, bar);
  over.hidden = true;
  const problem = el('p', 'clip-problem');
  problem.hidden = true;
  const grab = el('div', 'clip-grab');
  const grabName = el('b', '');
  const grabSize = el('i', '');
  grab.append(grabName, grabSize);
  grab.hidden = true;
  box.append(canvas, grab, playButton, problem, over);

  // ---- what of it
  const cut = el('div', 'clip-cut');
  const fromText = el('span', 'clip-time');
  const toText = el('span', 'clip-time end');
  const track = el('div', 'clip-track');
  const strip = el('div', 'clip-strip');
  const shadeA = el('i', 'clip-shade');
  const shadeB = el('i', 'clip-shade');
  const frameBox = el('i', 'clip-frame');
  const needle = el('i', 'clip-needle');
  const ends = [0, 1].map((i) => {
    const e = button('clip-end', '');
    e.setAttribute('role', 'slider');
    e.setAttribute('aria-label', i ? 'Where the clip ends' : 'Where the clip begins');
    return e;
  });
  track.append(strip, shadeA, shadeB, frameBox, needle, ...ends);
  cut.append(fromText, track, toText);

  // ---- what it becomes
  const side = el('div', 'clip-side');
  const choices = (cls, label) => {
    const g = el('div', cls);
    g.setAttribute('role', 'radiogroup');
    g.setAttribute('aria-label', label);
    return g;
  };
  const formats = choices('clip-formats', 'Format');
  const formatButtons = [['Wide', 'YouTube, TV', 'w'], ['Upright', 'Shorts, Reels', 'u']].map(([title, words, shape], i) => {
    const b = button('clip-choice', '', () => {
      look.format = i;
      changed();
    });
    const t = el('span', '');
    t.append(el('b', '', title), el('small', '', words));
    b.append(el('i', 'clip-shape ' + shape), t);
    b.setAttribute('role', 'radio');
    formats.append(b);
    return b;
  });
  const layouts = choices('clip-layouts', 'Layout');
  const layoutButtons = ['Friends', 'Whole game', 'Game only'].map((title, i) => {
    const b = button('clip-choice clip-layout', '', () => {
      look.layout = i;
      changed();
    });
    const c = el('canvas', '');
    c.width = 162;
    c.height = 288;
    b.append(c, el('b', '', title));
    b.setAttribute('role', 'radio');
    layouts.append(b);
    b.picture = c;
    return b;
  });
  // ---- what is in it: four pages of choices, on a phone a fifth for the two above
  const shapes = el('div', 'clip-pane');
  shapes.append(formats, layouts);
  const TABS = ['Layout', 'People', 'Picture', 'Extras', 'Sound'];
  const tabs = segmented('What of the clip', TABS, 1, (i) => showTab(i));
  tabs.classList.add('clip-tabs');
  const pane = el('div', 'clip-pane clip-page-of');
  side.append(shapes, tabs, pane);
  const compact = typeof matchMedia === 'function' ? matchMedia('(max-width: 820px), (max-height: 520px)') : { matches: false, addEventListener: () => {}, removeEventListener: () => {} };
  let tab = compact.matches ? 0 : 1;
  /** Brings every choice on the page up to date, without making any anew (the keys and fingers stay where they are). */
  let updates = [];

  function showTab(i) {
    tab = i;
    place();
    drawPane();
    pane.scrollTop = 0;
  }

  const part = (name, title, ...rows) => {
    const p = el('section', 'clip-part');
    const top = el('header', '');
    top.append(icon(name, 18), el('span', '', title));
    p.append(top, ...rows.filter(Boolean));
    return p;
  };
  const row = (title, control, shown) => {
    const l = el('div', 'clip-row');
    l.append(el('span', '', title), control);
    if (shown) updates.push(() => { l.hidden = !shown(); });
    return l;
  };
  /** A number of the look on a line; `of`: what is stored for what is shown. */
  const line = (title, [low, high], get, set, { step = 5, percent = true, sound = false, shown } = {}) => {
    const c = slider(title, { min: Math.round(low * 100), max: Math.round(high * 100), step, value: Math.round(get() * 100), width: 218, valueWidth: 46,
      format: (v) => (percent ? `${Math.round(v)} %` : '') }, (v) => {
      set(v / 100);
      changed(sound);
    });
    updates.push(() => c.set(Math.round(get() * 100)));
    return row(title, c, shown);
  };
  const choice = (name, labels, get, set, shown) => {
    const c = segmented(name, labels, get(), (i) => {
      set(i);
      changed();
    });
    updates.push(() => c.set(get()));
    if (shown) updates.push(() => { c.hidden = !shown(); });
    return c;
  };
  /** A small picture of the picture: the six places something can stand. */
  const spots = (name, get, set) => {
    const g = el('div', 'clip-spots');
    g.setAttribute('role', 'radiogroup');
    g.setAttribute('aria-label', name);
    const all = ['top left', 'top middle', 'top right', 'bottom left', 'bottom middle', 'bottom right'].map((words, i) => {
      const b = button('', '', () => {
        set(i);
        changed();
      });
      b.setAttribute('role', 'radio');
      b.setAttribute('aria-label', words);
      b.title = words[0].toUpperCase() + words.slice(1);
      g.append(b);
      return b;
    });
    updates.push(() => {
      g.classList.toggle('u', look.format === FORMAT.Upright);
      all.forEach((b, i) => {
        b.classList.toggle('on', get() === i);
        b.setAttribute('aria-checked', String(get() === i));
      });
    });
    return g;
  };
  const switchLine = (name, title, words) => {
    const t = toggle(title, look[name], (on) => {
      look[name] = on;
      changed(true);
    });
    const r = el('label', 'clip-switch');
    const w = el('span', '');
    w.append(el('b', '', title), el('small', '', words));
    r.append(w, t);
    updates.push(() => { t.checked = look[name]; });
    return r;
  };
  const take = (what, index = -1) => { held = { what, index }; };

  // ---- People: who is in it with what, and their names
  function peoplePane() {
    const { people, cams } = render.over.info;
    const slots = people.map((p) => p.slot);
    const voices = new Set(clip.pieces.filter((p) => p.kind === PIECE.Audio && p.track >= 16).map((p) => p.track - 16));
    const things = [['cam', 'camera', 'Webcam', (p) => cams.includes(p.slot)], ['pad', 'gamepad', 'Controller', (p) => !!p.pad], ['voice', 'mic', 'Voice', (p) => voices.has(p.slot)]]
      .filter(([, , , has]) => people.some(has));
    const who = el('div', 'clip-who');
    who.style.setProperty('--things', things.length);
    const cell = (what, name, label, on, press) => {
      const b = button('clip-has', '', () => {
        press();
        changed(what === 'voice');
      });
      b.append(icon(name, 20));
      b.title = label;
      b.setAttribute('aria-label', label);
      updates.push(() => {
        const v = on();
        b.classList.toggle('no', v === 0);
        b.classList.toggle('some', v === 0.5);
        b.setAttribute('aria-pressed', v === 1 ? 'true' : v === 0 ? 'false' : 'mixed');
      });
      return b;
    };
    if (things.length) {
      who.append(el('span', ''), ...things.map(([, , title]) => el('span', 'hd', title)));
      if (people.length > 1) {
        who.append(el('div', 'p all', 'Everybody'), ...things.map(([what, name, title, has]) => {
          const those = people.filter(has).map((p) => p.slot);
          return cell(what, name, `Everybody: ${title}`, () => S.howMany(look, what, those), () => S.setAll(look, what, S.howMany(look, what, those) !== 1));
        }), el('i', 'rule'));
      }
      for (const p of people) {
        const r = el('div', 'p');
        const face = el('span', 'clip-face');
        const picture = render.art.face(p.slot);
        if (picture) {
          const c = el('canvas', '');
          c.width = c.height = 64;
          const side = Math.min(picture.width, picture.height);
          c.getContext('2d').drawImage(picture, (picture.width - side) / 2, (picture.height - side) / 2, side, side, 0, 0, 64, 64);
          face.append(c);
        } else face.append(el('span', 'none', p.name ? Array.from(p.name)[0].toUpperCase() : '?'));
        const ring = p.plate ? plateFrame(p.plate, 30) : null;
        if (ring) face.append(ring);
        const name = el('b', '', p.name || 'Player');
        updates.push(() => {
          if (ring) ring.hidden = look.names !== S.PLATES;
          plateName(name, look.names === S.PLATES ? p.plate : '');
        });
        const words = el('span', 'names');
        words.append(name);
        if (p.self) words.append(el('small', '', 'You'));
        r.append(face, words);
        who.append(r, ...things.map(([what, icons, title, has]) => (has(p)
          ? cell(what, icons, `${p.name}: ${title}`, () => (S.hasOn(look, what, p.slot) ? 1 : 0), () => S.setOn(look, what, p.slot, !S.hasOn(look, what, p.slot), slots))
          : el('span', 'nothing', '–'))));
      }
    }
    const list = el('section', 'clip-part');
    list.append(who);
    return [things.length ? list : null, part('people', 'Names', choice('Names', ['With nameplate', 'Plain', 'Off'], () => look.names, (i) => { look.names = i; }))];
  }

  // ---- Picture: what one sees of the game, and where the webcams and controllers stand
  function picturePane() {
    const { people, cams } = render.over.info;
    const upright = () => look.format === FORMAT.Upright;
    const key = (k) => S.padKey(look, k);
    const inRow = () => !S.padsOnCams(look);
    const hint = el('p', 'clip-hint', 'Drag the game in the picture to choose what you see of it.');
    updates.push(() => {
      const can = render.over.canMoveGame(look);
      hint.hidden = !can.x && !can.y;
    });
    const out = [part('monitor', 'Game',
      line('Zoom', S.ZOOM, () => look.zoom, (v) => { look.zoom = v; }),
      line('Height', S.HEIGHT, () => look.height, (v) => { look.height = v; }, { step: 1, shown: () => upright() && look.layout === S.FRIENDS }),
      line('Left to right', [0, 1], () => look.x, (v) => { look.x = v; }, { step: 1, percent: false, shown: () => render.over.canMoveGame(look).x }),
      line('Top to bottom', [0, 1], () => look.y, (v) => { look.y = v; }, { step: 1, percent: false, shown: () => render.over.canMoveGame(look).y }),
      hint)];
    if (cams.length) {
      const p = part('camera', 'Webcams',
        row('Place', spots('Where the webcams are', () => look.camsAt, (i) => {
          look.camsAt = i;
          take('cams');
        })),
        line('Size', S.SIZE, () => look.camsSize, (v) => {
          look.camsSize = v;
          take('cams');
        }));
      updates.push(() => { p.hidden = upright(); });
      out.push(p);
    }
    if (people.some((p) => p.pad)) {
      out.push(part('gamepad', 'Controllers',
        cams.length ? row('Where', choice('Where the controllers are', ['On each webcam', 'In a row'], () => (look[key('padsOwn')] ? 0 : 1), (i) => {
          look[key('padsOwn')] = i === 0;
          held = i ? { what: 'pads', index: -1 } : null;
        }), () => !(upright() && look.layout === S.GAME)) : null,
        row('Place', spots('Where the controllers stand', () => look[key('padsAt')], (i) => {
          look[key('padsAt')] = i;
          take('pads');
        }), inRow),
        line('Size', S.SIZE, () => look[key('padsSize')], (v) => {
          look[key('padsSize')] = v;
          held = inRow() ? { what: 'pads', index: -1 } : null;
        })));
    }
    return out;
  }

  // ---- Extras: one's own line, the emotes and entrances of the session, emotes of one's own
  function extrasPane() {
    const { emotes, entrances } = render.over.info;
    const words = el('input', 'clip-text');
    words.type = 'text';
    words.maxLength = S.TEXT_LENGTH;
    words.placeholder = 'For example: Wait for it…';
    words.setAttribute('aria-label', 'Your text');
    words.value = look.text;
    words.addEventListener('input', () => {
      look.text = words.value;
      changed();
    });
    const out = [part('chat', 'Your text', words,
      row('Place', choice('Where the text stands', ['Top', 'Middle', 'Bottom'], () => look.textAt, (i) => { look.textAt = i; }), () => !!look.text.trim()),
      row('Shown', choice('When the text shows', ['Whole clip', 'First 3 seconds'], () => (look.textFirst ? 1 : 0), (i) => { look.textFirst = i === 1; }), () => !!look.text.trim()))];

    const mine = new Set(o.packs ? o.packs() : ['free']);
    const packs = allPacks().filter((p) => mine.has(p.id));
    let pack = packs.find((p) => p.id === lastPack) || packs[0];
    const picture = (p, e) => {
      const img = el('img', '');
      img.alt = '';
      const set = () => {
        const url = emotePicture(p.id, e.id);
        if (url) img.src = url;
        return !!url;
      };
      if (!set()) {
        const stop = onEmotePacks((id) => { if (id === p.id && set()) stop(); });
        wantEmotePack(p.id);
      }
      return img;
    };
    const tiles = el('div', 'clip-emotes');
    const bar = el('div', 'clip-packs');
    const showPack = () => {
      lastPack = pack.id;
      for (const b of bar.children) b.classList.toggle('on', b.dataset.pack === pack.id);
      tiles.replaceChildren(...pack.emotes.map((e, i) => {
        const b = button('clip-emote', '', () => {
          pause();
          const n = S.addEmote(look, pack.id, i, at);
          if (n < 0) return;
          take('added', n);
          // Its motion comes out of nothing: a moment later it is there to be moved
          at = Math.min(length, at + 700);
          changed(true);
          place();
        });
        b.title = e.name;
        b.setAttribute('aria-label', `Add ${e.name}`);
        b.append(picture(pack, e));
        return b;
      }));
    };
    for (const p of packs.length > 1 ? packs : []) {
      const b = button('clip-pack', '', () => {
        pack = p;
        showPack();
      });
      b.dataset.pack = p.id;
      b.title = p.name;
      b.setAttribute('aria-label', p.name);
      b.append(picture(p, p.emotes[0]));
      bar.append(b);
    }
    if (pack) showPack();
    const added = el('div', 'clip-added');
    const of = () => (held && held.what === 'added' ? look.added[held.index] : null);
    updates.push(() => {
      added.hidden = !look.added.length;
      added.replaceChildren(...look.added.map((e, i) => {
        const p = allPacks().find((x) => x.id === e.pack);
        const one = el('div', 'clip-added-one' + (of() === e ? ' on' : ''));
        const go = button('', '', () => {
          pause();
          take('added', i);
          at = Math.min(length, e.ms + 700);
          changed();
          place();
        });
        go.setAttribute('aria-label', `${p ? p.emotes[e.index].name : 'Emote'} at ${time(e.ms)}`);
        if (p) go.append(picture(p, p.emotes[e.index]));
        go.append(el('small', '', time(e.ms)));
        const gone = button('clip-added-x', '×', () => {
          look.added.splice(i, 1);
          held = null;
          changed(true);
        });
        gone.setAttribute('aria-label', 'Take it out again');
        one.append(go, gone);
        return one;
      }));
      for (const b of tiles.children) b.disabled = look.added.length >= S.MOST_ADDED;
    });
    out.push(part('heart', 'Emotes',
      emotes.length ? switchLine('emotes', 'Thrown in the game', emotes.length === 1 ? 'One, when it was thrown' : `${emotes.length}, when each was thrown`) : null,
      el('p', 'clip-hint', 'Add one of yours at this moment of the clip, then drag it where you want it.'),
      packs.length > 1 ? bar : null, tiles, added,
      row('Place', spots('Where the emote is', () => -1, (i) => Object.assign(of(), S.spotOf(i))), () => !!of()),
      line('Size', S.EMOTE_SIZE, () => (of() ? of().size : 1), (v) => { if (of()) of().size = v; }, { shown: () => !!of() })));
    if (entrances.length || o.supporter) {
      const more = el('section', 'clip-part plain');
      if (entrances.length) more.append(switchLine('entrances', 'Entrances', 'Who came in while the clip runs'));
      if (o.supporter) more.append(switchLine('mark', 'Made with ControlTogether', 'Small in a corner of the picture'));
      out.push(more);
    }
    return out;
  }
  let lastPack = 'free';

  // ---- Sound: how loud each is
  function soundPane() {
    const { emotes, entrances } = render.over.info;
    const loud = (title, k, shown) => line(title, [S.VOLUME[0] / 100, S.VOLUME[1] / 100], () => look[k] / 100, (v) => { look[k] = Math.round(v * 100); }, { sound: true, shown });
    const voices = clip.pieces.some((p) => p.kind === PIECE.Audio && p.track >= 16);
    return [part('speaker', 'Sound', loud('Game', 'game'), voices ? loud('Voices', 'voice') : null,
      loud('Emotes', 'extra', () => look.added.length > 0 || (look.emotes && emotes.length > 0) || (look.entrances && entrances.length > 0)))];
  }

  function drawPane() {
    tabs.set(tab);
    d.classList.toggle('clip-compact', compact.matches);
    d.classList.toggle('clip-layout-page', compact.matches && tab === 0);
    updates = [];
    const of = [() => [], peoplePane, picturePane, extrasPane, soundPane][tab];
    pane.replaceChildren(...(render ? of() : []).filter(Boolean));
    refresh();
  }

  const narrowed = () => {
    if (!compact.matches && tab === 0) tab = 1;
    // The kept clips: under the picture, in a small window with the layouts
    (compact.matches ? shapes : main).append(shelf);
    drawPane();
  };
  compact.addEventListener('change', narrowed);

  const stage = el('div', 'clip-stage');
  stage.append(box, cut);
  const shelf = el('div', 'clip-shelf');
  const main = el('div', 'clip-main');
  main.append(stage, side, shelf);
  const said = el('p', 'clip-said');
  said.setAttribute('role', 'status');
  const body = el('div', 'modal-body clip-body');
  body.append(main);

  const stopOrClose = button('modal-btn secondary', 'Close', () => (making ? (making.stopped = true) : close()));
  const saveButton = o.save ? button(`modal-btn ${o.share ? 'secondary' : 'primary'}`, 'Save video', () => make(o.save)) : null;
  const shareButton = o.share ? button('modal-btn primary', 'Share…', () => make(o.share)) : null;
  const foot = el('div', 'modal-foot');
  foot.append(stopOrClose, ...[saveButton, shareButton].filter(Boolean));
  // What it says stands over the answers, where one sees it without scrolling
  d.append(head, body, said, foot);

  // ------------------------------------------------------------------ the open clip
  let clip = null;
  let render = null;
  let opened = '';
  let turn = 0; // another clip was opened meanwhile
  let length = 0;
  let from = 0;
  let to = 0;
  let at = 0;
  let playing = null;
  let making = null;
  let made = null; // {key, blob}: the same video saved and then shared is made once
  let drawing = false;
  let wanted = false;
  let mix = null;

  async function show() {
    wanted = true;
    if (drawing || !render) return;
    drawing = true;
    const mine = render;
    while (wanted && mine === render) {
      wanted = false;
      const size = box.getBoundingClientRect();
      const dpr = Math.min(2, window.devicePixelRatio || 1);
      const [w, hh] = sizeFor(look.format, Math.max(320, size.width * dpr), Math.max(320, size.height * dpr));
      // Drawn beside it and shown whole: a canvas that changes its size is empty for a moment
      const next = show.canvas || (show.canvas = document.createElement('canvas'));
      if (next.width !== w || next.height !== hh) {
        next.width = w;
        next.height = hh;
      }
      try {
        await mine.draw(next.getContext('2d', { alpha: false }), clip.startMs + at, look, w, hh, clip.startMs + from);
      } catch (e) {
        break;
      }
      if (mine !== render) break;
      if (canvas.width !== w || canvas.height !== hh) {
        canvas.width = w;
        canvas.height = hh;
      }
      canvas.getContext('2d', { alpha: false }).drawImage(next, 0, 0);
      canvas.dataset.format = look.format === FORMAT.Wide ? 'wide' : 'upright';
    }
    drawing = false;
    if (wanted && render) show();
  }

  function place() {
    showGrab();
    const part = (ms) => `${length ? ms / length * 100 : 0}%`;
    fromText.textContent = length ? time(from) : '';
    toText.textContent = length ? time(to) : '';
    shadeA.style.width = part(from);
    shadeB.style.left = part(to);
    frameBox.style.left = part(from);
    frameBox.style.width = part(to - from);
    needle.style.left = part(at);
    ends[0].style.left = part(from);
    ends[1].style.left = part(to);
    ends.forEach((e, i) => {
      e.setAttribute('aria-valuemin', '0');
      e.setAttribute('aria-valuemax', String(Math.round(length / 1000)));
      e.setAttribute('aria-valuenow', String(Math.round((i ? to : from) / 1000)));
      e.setAttribute('aria-valuetext', time(i ? to : from));
    });
  }

  function refresh() {
    formatButtons.forEach((b, i) => {
      b.classList.toggle('on', look.format === i);
      b.setAttribute('aria-checked', String(look.format === i));
    });
    layoutButtons.forEach((b, i) => {
      b.classList.toggle('on', look.layout === i);
      b.setAttribute('aria-checked', String(look.layout === i));
    });
    layouts.hidden = look.format !== FORMAT.Upright;
    const busy = !!making;
    if (render) for (const f of updates) f();
    const can = render ? render.over.canMoveGame(look) : { x: false, y: false };
    box.classList.toggle('drag', can.x || can.y);
    showGrab();
    for (const b of [saveButton, shareButton]) if (b) b.disabled = busy || !render || !!cannot;
    stopOrClose.textContent = busy ? 'Stop' : 'Close';
    playButton.hidden = !render || !!playing || busy;
    over.hidden = !busy;
    body.classList.toggle('busy', busy);
  }

  function changed(sound = false) {
    keep();
    made = null;
    said.textContent = '';
    said.classList.remove('good');
    refresh();
    show();
    if (sound) {
      mix = null;
      // A slider says it many times a second: the new sound once it rests
      clearTimeout(soundSoon);
      if (playing) soundSoon = setTimeout(() => playing && startSound(playing), 150);
    }
  }
  let soundSoon = 0;

  /** The frame round what one has taken hold of, where the picture has it now. */
  function showGrab() {
    if (held && held.what === 'added' && !look.added[held.index]) held = null;
    const b = render && held && !playing && !making ? render.over.box(look, held.what, held.index, clip.startMs + at) : null;
    grab.hidden = !b;
    if (!b) return;
    const c = canvas.getBoundingClientRect();
    const o2 = box.getBoundingClientRect();
    const [w, h] = look.format === FORMAT.Wide ? [1920, 1080] : [1080, 1920];
    // The canvas is fitted into its box: the picture is in the middle of it
    const k = Math.min(c.width / w, c.height / h);
    const x = c.left - o2.left + (c.width - w * k) / 2 + b.x * k;
    const y = c.top - o2.top + (c.height - h * k) / 2 + b.y * k;
    Object.assign(grab.style, { left: `${x - 6}px`, top: `${y - 6}px`, width: `${b.w * k + 12}px`, height: `${b.h * k + 12}px` });
    grab.classList.toggle('low', y < 34);
    grabName.textContent = held.what === 'pads' ? 'Controllers' : held.what === 'cams' ? 'Webcams' : 'Emote';
  }

  function seek(ms) {
    at = Math.max(0, Math.min(length, ms));
    if (playing) {
      pause();
      play();
    }
    place();
    show();
  }

  function setEnd(i, ms) {
    if (i) to = Math.max(Math.min(length, from + SHORTEST), Math.min(length, ms));
    else from = Math.max(0, Math.min(to - SHORTEST, ms));
    made = null;
    pause();
    seek(i ? to : from);
  }

  // ------------------------------------------------------------------ playing
  function play() {
    if (!render || playing) return;
    if (at < from || at >= to - 30) at = from;
    const run = { source: null, audio: o.audio(), from: at, started: performance.now() };
    playing = run;
    startSound(run);
    const step = () => {
      if (playing !== run) return;
      at = run.from + performance.now() - run.started;
      if (at >= to) {
        pause();
        at = from;
      }
      place();
      show();
      if (playing === run) requestAnimationFrame(step);
    };
    requestAnimationFrame(step);
    refresh();
  }

  function silence(run) {
    if (!run.source) return;
    try {
      run.source.stop();
    } catch (e) {
      // it had ended
    }
    run.source = null;
  }

  /** The sound of what is chosen now, from where the picture is: mixed first where it is not yet. */
  async function startSound(run) {
    if (!run.audio) return;
    if (!mix) {
      const of = clip;
      const mine = {};
      mix = mine;
      const samples = mixClip(of, of.startMs, of.endMs, await render.sound(look));
      if (mix !== mine || of !== clip) return;
      mix = run.audio.createBuffer(2, Math.max(1, samples.length / 2), CLIP_RATE);
      for (let c = 0; c < 2; c++) {
        const plane = mix.getChannelData(c);
        for (let i = 0; i < plane.length; i++) plane[i] = samples[i * 2 + c] / 32768;
      }
    }
    // Still being mixed for this run
    if (playing !== run || typeof mix.getChannelData !== 'function') return;
    const now = run.from + performance.now() - run.started;
    if (now >= to) return;
    silence(run);
    run.source = run.audio.createBufferSource();
    run.source.buffer = mix;
    run.source.connect(run.audio.destination);
    run.source.start(0, now / 1000, (to - now) / 1000);
  }

  function pause() {
    if (!playing) return;
    silence(playing);
    playing = null;
    refresh();
  }

  // ------------------------------------------------------------------ opening one
  async function open(id) {
    if (id === opened) return;
    const mine = ++turn;
    pause();
    if (render) render.close();
    render = null;
    clip = null;
    opened = id;
    mix = null;
    made = null;
    held = null;
    // What belongs to one clip only: its exceptions, what one sees of the game, the text, the added emotes
    look = S.readLook(S.keepLook(look), o.supporter);
    drawPane();
    length = from = to = at = 0;
    said.textContent = '';
    problem.hidden = true;
    kicker.textContent = '\u00a0';
    box.classList.add('wait');
    strip.replaceChildren();
    showShelf();
    place();
    refresh();
    let next = null;
    let r = null;
    try {
      next = await o.load(id);
      r = new ClipRender(next, o.icon);
      await r.open();
    } catch (e) {
      if (r) r.close();
      if (mine !== turn) return;
      box.classList.remove('wait');
      problem.textContent = r && e && e.message ? e.message : 'This clip cannot be read any more.';
      problem.hidden = false;
      if (o.onOpened) o.onOpened(problem.textContent);
      return;
    }
    if (mine !== turn) {
      r.close();
      return;
    }
    clip = next;
    render = r;
    length = to = clip.length;
    box.classList.remove('wait');
    const who = othersOf(clip);
    kicker.textContent = clip.game && who ? `${clip.game} with ${who}` : who ? `With ${who}` : clip.game || '\u00a0';
    place();
    drawPane();
    // The finished video is what one came for: its button has the keys and the controller once it can be pressed
    if (!d.contains(document.activeElement) || document.activeElement === x || document.activeElement === d) (shareButton || saveButton).focus();
    show();
    small(mine, next);
    if (o.onOpened) o.onOpened('');
  }

  /** The small pictures, from a decoder of their own: each layout, then along the clip. */
  async function small(mine, of) {
    const r = new ClipRender(of, o.icon);
    try {
      await r.open();
      const plain = Object.assign(S.usualLook(), { format: FORMAT.Upright, mark: false, emotes: false, entrances: false });
      // In one go from its beginning to its end: a clip is only decoded forwards
      for (let i = 0; i < STRIP; i++) {
        for (const [k, b] of i === STRIP / 2 ? layoutButtons.entries() : []) {
          if (mine === turn) await r.draw(b.picture.getContext('2d'), of.startMs + of.length / 2, { ...plain, layout: k }, 162, 288);
        }
        if (mine !== turn) return;
        const c = el('canvas', '');
        c.width = 160;
        c.height = 90;
        await r.draw(c.getContext('2d'), of.startMs + of.length * (2 * i + 1) / (2 * STRIP), { ...plain, format: FORMAT.Wide, cams: false, pads: false, names: S.NO_NAMES }, 160, 90);
        if (mine === turn) strip.append(c);
      }
    } catch (e) {
      // the page works without them
    } finally {
      r.close();
    }
  }

  function showShelf() {
    const kept = o.kept();
    shelf.replaceChildren();
    shelf.hidden = kept.length < 2;
    if (kept.length < 2) return;
    const row = el('div', 'clip-kept');
    for (const k of kept) {
      const one = el('div', 'clip-one' + (k.id === opened ? ' on' : ''));
      const pick = button('clip-pick', '', () => !making && open(k.id));
      const img = el('img', '');
      if (k.thumb) img.src = k.thumb;
      img.dataset.clip = k.id;
      img.alt = '';
      pick.append(img, el('small', '', time(k.seconds * 1000)));
      pick.setAttribute('aria-label', `A clip of ${k.seconds} seconds`);
      const gone = button('clip-remove', '×', () => {
        if (making) return;
        const list = o.kept();
        const i = list.findIndex((c) => c.id === k.id);
        const then = list[i + 1] || list[i - 1];
        o.remove(k.id);
        if (k.id !== opened) showShelf();
        else if (then) open(then.id);
        else close();
      });
      gone.setAttribute('aria-label', 'Remove this clip');
      gone.title = 'Remove this clip';
      one.append(pick, gone);
      row.append(one);
    }
    shelf.append(el('b', '', 'Your clips'), row);
  }

  // ------------------------------------------------------------------ the video
  async function make(then) {
    if (!render || making) return;
    pause();
    const mine = clip;
    const name = videoName(clip, look.format);
    const key = JSON.stringify([opened, from, to, look]);
    said.textContent = '';
    said.classList.remove('good');
    try {
      if (!made || made.key !== key) {
        making = { stopped: false };
        const run = making;
        overText.textContent = 'Making the video…';
        overBar.style.width = '2%';
        refresh();
        // The pressed button is off now: the keys, the remote and the controller have Stop meanwhile
        stopOrClose.focus();
        const blob = await makeVideo(mine, { fromMs: mine.startMs + from, toMs: mine.startMs + to, look: JSON.parse(JSON.stringify(look)) }, (part) => {
          overText.textContent = `Making the video… ${Math.round(part * 100)} %`;
          overBar.style.width = `${Math.max(2, part * 100)}%`;
        }, run, o.icon, o.sink || null);
        making = null;
        refresh();
        if (!blob) return;
        made = { key, blob };
      }
      const words = await then(made.blob, name);
      if (words) {
        said.textContent = words;
        said.classList.add('good');
      }
    } catch (e) {
      making = null;
      said.textContent = e && e.message ? e.message : 'The video could not be made.';
    }
    refresh();
    const pressed = then === o.share ? shareButton : saveButton;
    if (d.isConnected && (document.activeElement === stopOrClose || !d.contains(document.activeElement))) pressed.focus();
  }

  function close() {
    if (making) making.stopped = true;
    if (!o.page && d.open) d.close();
    else finish();
  }

  function finish() {
    turn++;
    pause();
    if (render) render.close();
    render = null;
    removeEventListener('resize', show);
    compact.removeEventListener('change', narrowed);
    clearTimeout(soundSoon);
    d.remove();
    if (o.onClose) o.onClose();
  }

  // ------------------------------------------------------------------ fingers, mouse, keys
  const along = (e) => {
    const r = track.getBoundingClientRect();
    return (e.clientX - r.left) / r.width * length;
  };
  ends.forEach((e, i) => {
    e.addEventListener('pointerdown', (ev) => {
      if (!length || making) return;
      ev.stopPropagation();
      e.setPointerCapture(ev.pointerId);
      e.dragging = true;
    });
    e.addEventListener('pointermove', (ev) => e.dragging && setEnd(i, along(ev)));
    for (const name of ['pointerup', 'pointercancel']) e.addEventListener(name, () => { e.dragging = false; });
    e.addEventListener('keydown', (ev) => {
      const by = ev.key === 'ArrowLeft' ? -500 : ev.key === 'ArrowRight' ? 500 : 0;
      if (!by || !length || making) return;
      ev.preventDefault();
      ev.stopPropagation();
      setEnd(i, (i ? to : from) + by);
    });
  });
  let scrubbing = false;
  track.addEventListener('pointerdown', (ev) => {
    if (!length || making) return;
    track.setPointerCapture(ev.pointerId);
    scrubbing = true;
    seek(along(ev));
  });
  track.addEventListener('pointermove', (ev) => scrubbing && seek(along(ev)));
  for (const name of ['pointerup', 'pointercancel']) track.addEventListener(name, () => { scrubbing = false; });

  // A tap plays and pauses. In a clip that stands still the webcams, the controllers and added emotes can be taken
  // and dragged; everywhere else the game is, where not all of it shows. Two fingers, or the wheel, zoom it
  const fingers = new Map();
  let grip = null;
  const pointOf = (ev) => {
    const c = canvas.getBoundingClientRect();
    const [w, h] = look.format === FORMAT.Wide ? [1920, 1080] : [1080, 1920];
    const k = Math.min(c.width / w, c.height / h) || 1;
    return { x: (ev.clientX - c.left - (c.width - w * k) / 2) / k, y: (ev.clientY - c.top - (c.height - h * k) / 2) / k, w, h };
  };
  const apart = () => {
    const [a, b] = fingers.values();
    return Math.hypot(a.clientX - b.clientX, a.clientY - b.clientY) || 1;
  };
  const sizeKey = () => (held.what === 'cams' ? 'camsSize' : S.padKey(look, 'padsSize'));
  box.addEventListener('pointerdown', (ev) => {
    if (!render || making || ev.target.closest('button')) return;
    box.setPointerCapture(ev.pointerId);
    fingers.set(ev.pointerId, ev);
    if (fingers.size === 2) {
      grip = { what: 'zoom', apart: apart(), zoom: look.zoom, moved: true };
      return;
    }
    const p = pointOf(ev);
    const resize = ev.target === grabSize && held;
    const on = resize ? held : playing ? { what: 'game', index: -1 } : render.over.at(look, p.x, p.y, clip.startMs + at);
    const e = on.what === 'added' ? look.added[on.index] : null;
    grip = { what: on.what, index: on.index, resize: !!resize, p, x: look.x, y: look.y, moved: false,
      size: resize ? (e ? e.size : look[sizeKey()]) : 1, box: resize ? render.over.box(look, held.what, held.index, clip.startMs + at) : null,
      dx: e ? e.x * p.w - p.x : 0, dy: e ? e.y * p.h - p.y : 0 };
  });
  box.addEventListener('pointermove', (ev) => {
    if (!grip) return;
    if (fingers.has(ev.pointerId)) fingers.set(ev.pointerId, ev);
    if (grip.what === 'zoom') {
      if (fingers.size === 2) look.zoom = Math.max(S.ZOOM[0], Math.min(S.ZOOM[1], grip.zoom * apart() / grip.apart));
    } else {
      const p = pointOf(ev);
      const far = Math.hypot(p.x - grip.p.x, p.y - grip.p.y) * canvas.getBoundingClientRect().width / p.w;
      if (!grip.moved && far < 6) return;
      if (!grip.moved && grip.what !== 'game') held = { what: grip.what, index: grip.index };
      grip.moved = true;
      const e = grip.what === 'added' ? look.added[grip.index] : null;
      if (grip.resize) {
        // As much larger as the corner is further from the middle of the frame
        const middle = { x: grip.box.x + grip.box.w / 2, y: grip.box.y + grip.box.h / 2 };
        const by = Math.hypot(p.x - middle.x, p.y - middle.y) / (Math.hypot(grip.p.x - middle.x, grip.p.y - middle.y) || 1);
        const [low, high] = e ? S.EMOTE_SIZE : S.SIZE;
        const size = Math.max(low, Math.min(high, grip.size * by));
        if (e) e.size = size;
        else look[sizeKey()] = size;
      } else if (e) {
        e.x = Math.max(0.03, Math.min(0.97, (p.x + grip.dx) / p.w));
        e.y = Math.max(0.03, Math.min(0.97, (p.y + grip.dy) / p.h));
      } else if (grip.what === 'game') render.over.moveGame(look, grip.x, grip.y, p.x - grip.p.x, p.y - grip.p.y);
      else look[grip.what === 'cams' ? 'camsAt' : S.padKey(look, 'padsAt')] = S.placeAt(p.x / p.w, p.y / p.h);
    }
    changed();
  });
  const letGo = (ev, cancelled) => {
    fingers.delete(ev.pointerId);
    const was = grip;
    if (!fingers.size) grip = null;
    if (!was || was.moved || cancelled || was.resize) return;
    // A tap: on something that can be taken it is taken; on the game what one had is let go, or it plays
    if (was.what !== 'game') {
      held = { what: was.what, index: was.index };
      showTab(was.what === 'added' ? 3 : 2);
    } else if (held && !playing) {
      held = null;
      refresh();
    } else if (playing) pause();
    else play();
  };
  box.addEventListener('pointerup', (ev) => letGo(ev, false));
  box.addEventListener('pointercancel', (ev) => letGo(ev, true));
  box.addEventListener('wheel', (ev) => {
    if (!render || making) return;
    ev.preventDefault();
    look.zoom = Math.max(S.ZOOM[0], Math.min(S.ZOOM[1], look.zoom * Math.exp(-ev.deltaY * (ev.ctrlKey ? 0.01 : 0.002))));
    changed();
  }, { passive: false });

  // The arrows go from one thing to the next, as a controller's and a remote's do
  d.addEventListener('keydown', (e) => {
    e.stopPropagation();
    if (e.key === 'Escape' && making) {
      e.preventDefault();
      making.stopped = true;
      return;
    }
    if (e.defaultPrevented) return;
    if ((e.key === 'Delete' || e.key === 'Backspace') && held && held.what === 'added' && e.target.type !== 'text') {
      look.added.splice(held.index, 1);
      held = null;
      changed(true);
      e.preventDefault();
      return;
    }
    const back = e.key === 'ArrowLeft' || e.key === 'ArrowUp';
    if (!back && e.key !== 'ArrowRight' && e.key !== 'ArrowDown') return;
    // A line's and a text's own: up and down go on
    if ((e.target.type === 'range' || e.target.type === 'text') && (e.key === 'ArrowLeft' || e.key === 'ArrowRight')) return;
    const all = Array.from(d.querySelectorAll('button, input')).filter((b) => !b.disabled && b.offsetParent && !b.classList.contains('clip-end'));
    const i = all.indexOf(document.activeElement);
    const next = all[Math.max(0, Math.min(all.length - 1, i < 0 ? 0 : i + (back ? -1 : 1)))];
    if (next) {
      next.focus();
      next.scrollIntoView({ block: 'nearest' });
    }
    e.preventDefault();
  });
  d.addEventListener('cancel', (e) => {
    if (making) e.preventDefault();
  });
  if (!o.page) d.addEventListener('close', finish);

  let cannot = '';
  cannotMake().then((words) => {
    cannot = words && o.cannot ? o.cannot : words;
    if (cannot) said.textContent = cannot;
    if (cannot && o.onOpened) o.onOpened(cannot);
    refresh();
  });
  addEventListener('resize', show);
  narrowed();
  (o.page || document.body).append(d);
  if (!o.page) d.showModal();
  open(o.id);
  (shareButton || saveButton).focus();
  return {
    element: d,
    close,
    open,
    /** The answer one came for has the focus; where no video can be made, Close. */
    focus: () => [shareButton, saveButton, stopOrClose].find((b) => b && !b.disabled).focus(),
    /** A phone's Back: a video under way is stopped, then the page closes. */
    back: () => {
      if (making) making.stopped = true;
      else close();
    },
  };
}
