// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your style: the app's settings page of that name (gui/src/qml/settings/StylePage.qml), how one shows up to
// friends and in every session apart from the controller (Controller skins): a nameplate round one's picture,
// how one arrives (an entrance) and one's emotes. emotesGroup() is the Emotes group of the phone and TV apps'
// page (looksapp.js, looks.html?part=style) and of the page's own dialog (StyleDialog, as far as a browser
// has it: the nameplate is the app's, the entrance a supporter's, the packs the free one and a supporter's).

import { el } from './dom.js';
import { icon } from './menu.js';
import { group, pill, row, toggle } from './setparts.js';
import { packOf } from './emotemotion.js';
import { EmoteSounds, EmoteView } from './emotes.js';
import { emotePicture } from './emotepacks.js';

/** Emotes from the controller (Create held, then the D-pad or a face button), on unless switched off here. */
export const EMOTE_WHEEL_KEY = 'psrpt.emoteWheel';

export function emoteWheelOn() {
  try {
    return localStorage.getItem(EMOTE_WHEEL_KEY) !== '0';
  } catch (e) {
    return true;
  }
}

export function setEmoteWheelOn(on) {
  try {
    localStorage.setItem(EMOTE_WHEEL_KEY, on ? '1' : '0');
  } catch (e) {
    // a browser that keeps nothing: for this visit
  }
}

const calm = () => typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;

/** One of one's packs: three of its emotes, its name, In use or Use. */
function packTile(id, chosen, choose) {
  const pack = packOf(id);
  const on = id === chosen;
  const b = el('button', 'pack-tile' + (on ? ' chosen' : ''));
  b.type = 'button';
  b.setAttribute('role', 'radio');
  b.setAttribute('aria-checked', on ? 'true' : 'false');
  const faces = el('span', 'pack-faces');
  for (const x of pack ? pack.emotes.slice(0, 3) : []) {
    const url = emotePicture(id, x.id);
    if (!url) continue;
    const img = el('img', '');
    img.alt = '';
    img.src = url;
    faces.append(img);
  }
  b.append(faces, el('b', 'pack-name', pack ? pack.name : id), el('small', 'pack-line', on ? 'In use' : 'Use'));
  b.addEventListener('click', () => {
    if (!on) choose(id);
  });
  return b;
}

/** The pack's eight on a stage, one after another playing (the one under the pointer at once), while it is on the page. */
function emoteStage(chosen) {
  const pack = packOf(chosen);
  const stage = el('div', 'emote-stage');
  stage.setAttribute('aria-label', `The emotes of ${pack ? pack.name : chosen}`);
  let hover = -1;
  let t = 0;
  const views = (pack ? pack.emotes : []).map((x, i) => {
    const cell = el('span', 'emote-cell');
    const v = new EmoteView(52);
    v.set(chosen, x.id, i);
    cell.append(v.el, el('small', '', String(i + 1)));
    cell.addEventListener('pointerenter', () => {
      hover = i;
      t = 0;
    });
    cell.addEventListener('pointerleave', () => {
      if (hover === i) hover = -1;
    });
    stage.append(cell);
    return v;
  });
  if (!views.length) stage.append(el('span', 'emote-wait', `${chosen} is on its way…`));
  let last = 0;
  const still = calm();
  const step = (now) => {
    // gone from the page (drawn anew): its clock stops
    if (last && !stage.isConnected) return;
    requestAnimationFrame(step);
    if (last && now - last < 30) return;
    t += last ? Math.min(0.1, (now - last) / 1000) : 0;
    last = now;
    const alive = hover >= 0 ? hover : Math.floor(t / 1.3) % Math.max(1, views.length);
    views.forEach((v, i) => v.draw(i === alive && !still ? t % 1.3 : -1));
  };
  requestAnimationFrame(step);
  return stage;
}

/**
 * Your style's Emotes: the pack one sends (its eight playing, one's packs to choose, the others in the shop),
 * their sounds (kept on this device, psrpt.emoteSounds, as the picker's switch) and emotes from the controller.
 * @param {object} o
 * @param {string[]} o.packs the packs one may send, the free one first
 * @param {string} o.chosen the one in use
 * @param {(id: string) => void} o.choose another one chosen
 * @param {boolean} o.wheel emotes from the controller on
 * @param {(on: boolean) => void} o.setWheel
 * @param {() => void} o.shop the shop's emote packs
 * @param {string} [o.subtitle] the words of "Your emote pack"
 */
export function emotesGroup(o) {
  const chosen = o.packs.includes(o.chosen) ? o.chosen : 'free';
  const g = group('Emotes', [row({
    title: 'Your emote pack',
    textMin: 150,
    subtitle: o.subtitle || 'The eight emotes you send from React in the stream menu and from your controller. In a session you can change it there too.',
    controls: [pill('ghost', 'Shop', 'gift', o.shop)],
  })]);
  const grid = el('div', 'pack-grid');
  grid.setAttribute('role', 'radiogroup');
  grid.setAttribute('aria-label', 'Your emote pack');
  for (const id of o.packs) grid.append(packTile(id, chosen, o.choose));
  const more = el('button', 'pack-tile more');
  more.type = 'button';
  const faces = el('span', 'pack-faces');
  faces.append(icon('gift', 24));
  more.append(faces, el('b', 'pack-name', 'More packs'), el('small', 'pack-line', 'In the shop'));
  more.addEventListener('click', o.shop);
  grid.append(more);
  g.card.append(emoteStage(chosen), grid);
  const sounds = new EmoteSounds();
  g.card.append(row({
    title: 'Emote sounds',
    textMin: 150,
    subtitle: 'Hear the emotes and the entrances in a session, yours and everybody\'s. Off, they only show.',
    switch: toggle('Emote sounds', sounds.on, (on) => {
      sounds.on = on;
    }),
  }), row({
    title: 'Emotes from your controller',
    textMin: 150,
    subtitle: 'Hold Create (Share or View) and press the D-pad for 1 to 4 or a face button for 5 to 8; L1 and R1 change the pack. Create on its own still goes to the game.',
    switch: toggle('Emotes from your controller', o.wheel, o.setWheel),
  }));
  return g;
}

/**
 * The page's Your style: the nameplate (chosen in the app), the entrance (the Controller skins dialog's: Pop in,
 * a supporter's every one) and the emotes.
 */
export class StyleDialog {
  /**
   * @param {HTMLDialogElement} dialog
   * @param {HTMLElement} body
   * @param {object} h
   * @param {() => HTMLElement} h.entrances the entrance group (SkinsDialog.entrancesGroup())
   * @param {() => string[]} h.packs the packs one may send
   * @param {() => string} h.pack the one in use
   * @param {(id: string) => void} h.choosePack
   * @param {(on: boolean) => void} h.setWheel emotes from the controller switched
   * @param {() => void} h.shop the shop's emote packs
   * @param {() => string} h.appDownload where the app is
   */
  constructor(dialog, body, h) {
    this.dialog = dialog;
    this.body = body;
    this.h = h;
  }

  show() {
    this.draw();
    if (!this.dialog.open) this.dialog.showModal();
  }

  draw() {
    if (!this.dialog.open && this.body.childElementCount) return;
    const plate = group('Nameplate', [row({
      title: 'Your nameplate',
      textMin: 150,
      subtitle: 'A frame round your picture and your name in its colours: your friends see it, and everybody you play with. You choose it in the app, under Settings › Your style.',
      controls: [pill('ghost', 'Get the app', 'download', () => window.open(this.h.appDownload(), '_blank', 'noopener'))],
    })]);
    this.body.replaceChildren(plate, this.h.entrances(), emotesGroup({
      packs: this.h.packs(),
      chosen: this.h.pack(),
      choose: (id) => {
        this.h.choosePack(id);
        this.draw();
      },
      wheel: emoteWheelOn(),
      setWheel: (on) => {
        setEmoteWheelOn(on);
        this.h.setWheel(on);
      },
      shop: () => {
        this.dialog.close();
        this.h.shop();
      },
      subtitle: 'The eight emotes you send from React in the stream menu, with the keys 1 to 8 and from your controller. In a session you can change it there too.',
    }));
  }
}
