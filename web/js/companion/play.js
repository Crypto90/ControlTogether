// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Play: for whoever plays along without streaming. Whose turn it is, the emotes, one's own microphone and webcam.
// And the buttons of one's own, on every device: which ones is kept in this browser.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { big, group, groups, reicon, rows, say } from './parts.js';
import { doors, streams } from './live.js';
import { pressable } from './more.js';
import { people } from './room.js';

export const play = {
  id: 'play',
  name: 'Play',
  icon: 'gamepad',
  parts: ['room', 'session', 'emotes', 'emote.', 'clips', 'app'],
  sees: ['emotes'],
  shown: (app) => !!app.get('session') && !streams(app),

  make(app) {
    const root = el('div', 'c-page c-columns');
    const left = el('div', 'c-column');
    const right = el('div', 'c-column');
    const turn = doors(app);
    const mine = el('div', 'c-quick');
    const mic = big('mic', 'Mic on', () => app.flipMic());
    const cam = big('camera', 'Webcam off', () => app.do('camera', { on: !app.get('session').camera.on }));
    const clip = big('clip', 'Save clip', () => app.do('clip', {}, 'Clip saved'), 'go');
    mine.append(mic, cam, clip);
    const emotes = group('Emotes', 'Everybody in the room sees them');
    const packs = el('div', 'c-packs');
    emotes.root.append(packs);
    left.append(turn.root, mine, emotes.root);
    const here = group('In the room', '');
    const who = people(app);
    here.root.append(who.root);
    right.append(here.root);
    root.append(left, right);
    return {
      root,
      draw() {
        const s = app.get('session');
        if (!s) return;
        turn.draw();
        mic.hidden = !s.mic || !app.can('mic');
        if (!mic.hidden) {
          say(mic.words, s.mic.on ? 'Mic on' : 'Mic off');
          reicon(mic, s.mic.on ? 'mic' : 'mic-off');
          mic.classList.toggle('off', !s.mic.on);
        }
        cam.hidden = !s.camera || !app.can('camera');
        if (!cam.hidden) say(cam.words, s.camera.on ? 'Webcam on' : 'Webcam off');
        const c = app.get('clips');
        clip.hidden = !c || !c.wanted || !app.can('clip');
        const list = app.get('emotes') || [];
        emotes.root.hidden = !list.length || !app.can('emote');
        // The packs one below the other, each with its name where there is more than one
        const all = groups(list, (e) => e.pack, (e) => e.packName);
        rows(packs, all, (p) => p.id, () => {
          const box = el('div');
          const name = el('h3', 'c-sub');
          const grid = el('div', 'c-emotes');
          box.append(name, grid);
          return { root: box, name, grid };
        }, (box, p) => {
          say(box.name, p.name);
          box.name.hidden = all.length < 2;
          rows(box.grid, p.items, (e) => String(e.index), (e) => {
            const b = button('c-emote', '', () => app.do('emote', { pack: e.pack, index: e.index }));
            const picture = el('img');
            picture.alt = '';
            b.append(picture, el('small', '', e.name));
            return { root: b, picture };
          }, (row, e) => {
            const pic = app.get(`emote.${e.pack}.${e.index}`) || '';
            row.picture.hidden = !pic;
            if (pic && row.picture.src !== pic) row.picture.src = pic;
          });
        });
        here.root.hidden = !app.get('room');
        who.draw();
      },
      tick() { turn.tick(); },
    };
  },
};

const DECK = 'ct-companion-buttons';
/** Until somebody chose: what most need at once. */
const FIRST = ['scene:', 'clip', 'mic', 'round-over', 'next-turn', 'emote:', 'alert-skip'];
const FIRST_MOST = 12;

/** The ids of the chosen buttons; null while nobody chose. */
export function keptDeck(storage) {
  try {
    const list = JSON.parse(storage.getItem(DECK) || 'null');
    return Array.isArray(list) ? list.filter((x) => typeof x === 'string') : null;
  } catch {
    return null;
  }
}

export function firstDeck(all) {
  const out = [];
  for (const start of FIRST) for (const b of all) if (b.id === start || (start.endsWith(':') && b.id.startsWith(start))) out.push(b.id);
  return out.slice(0, FIRST_MOST);
}

/** `id` one place on or back; the list as it was where that is not possible. */
export function moved(list, id, by) {
  const i = list.indexOf(id);
  const j = i + by;
  if (i < 0 || j < 0 || j >= list.length) return list;
  const out = list.slice();
  [out[i], out[j]] = [out[j], out[i]];
  return out;
}

export const buttons = {
  id: 'buttons',
  name: 'My buttons',
  short: 'Buttons',
  icon: 'deck',
  parts: ['live', 'clips', 'session', 'queue', 'alerts', 'room', 'emotes', 'music', 'overlays', 'app', 'scene.', 'emote.'],
  sees: ['scenes', 'emotes'],
  shown: (app) => !!app.get('app') && pressable(app).length > 0,

  make(app) {
    const root = el('div', 'c-page');
    const head = group('My buttons', 'Kept on this device');
    const edit = button('c-button small', 'Change');
    head.head.append(edit);
    const deck = el('div', 'c-deck');
    head.root.append(deck);
    const more = group('Add', 'A press puts it above');
    const rest = el('div', 'c-deck');
    more.root.append(rest);
    root.append(head.root, more.root);
    let editing = false;
    edit.addEventListener('click', () => {
      editing = !editing;
      page.draw();
    });

    const save = (list) => {
      app.kept.setItem(DECK, JSON.stringify(list));
      page.draw();
    };
    const chosen = (all) => keptDeck(app.kept) || firstDeck(all);

    const tile = (press) => (b) => {
      const root_ = el('div', 'c-tile');
      const go = button('c-tile-go', '', () => press(root_.item));
      const picture = el('img');
      picture.alt = '';
      const kind = el('small');
      const name = el('b');
      const mark = el('i');
      go.append(picture, mark, kind, name);
      const tools = el('div', 'c-tile-tools');
      for (const [sign, cls, label, what] of [['back', '', 'One place back', () => save(moved(chosen(pressable(app)), b.id, -1))],
        ['trash', '', 'Take away', () => save(chosen(pressable(app)).filter((id) => id !== b.id))],
        ['back', ' on-one', 'One place on', () => save(moved(chosen(pressable(app)), b.id, 1))]]) {
        const t = button(`c-button icon${cls}`, '', what);
        t.append(icon(sign, 16));
        t.setAttribute('aria-label', label);
        tools.append(t);
      }
      root_.append(go, tools);
      return { root: root_, picture, mark, kind, name, tools };
    };
    const words = (row, b, tools) => {
      row.root.item = b;
      say(row.kind, b.kind);
      say(row.name, b.name);
      row.root.classList.toggle('on', !!b.on);
      row.mark.hidden = !!b.picture;
      if (row.mark.dataset.sign !== b.sign) {
        row.mark.dataset.sign = b.sign;
        row.mark.replaceChildren(icon(b.sign, 26));
      }
      row.picture.hidden = !b.picture;
      row.picture.classList.toggle('whole', b.kind === 'Emote');
      if (b.picture && row.picture.src !== b.picture) row.picture.src = b.picture;
      row.tools.hidden = !tools;
    };
    const page = {
      root,
      draw() {
        const all = pressable(app);
        const ids = chosen(all);
        const mine = ids.map((id) => all.find((b) => b.id === id)).filter(Boolean);
        say(edit, editing ? 'Done' : 'Change');
        rows(deck, mine, (b) => b.id, tile((b) => { if (!editing) b.press(); }), (row, b) => words(row, b, editing));
        more.root.hidden = !editing;
        rows(rest, editing ? all.filter((b) => !ids.includes(b.id)) : [], (b) => b.id, tile((b) => save([...chosen(pressable(app)), b.id])), (row, b) => words(row, b, false));
      },
    };
    return page;
  },
};
