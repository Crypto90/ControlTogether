// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins: the app's settings page of that name (gui/src/qml/settings/SkinsPage.qml), with
// the same group and words, as far as the page has it: the Controller shape and one's own controller
// as everybody sees it, in a free colour. The project's skins are chosen in the app only (a decision
// of 2026-11-27): the page says so and leads to the app; it still draws the others' skins in a
// session. The supporter key stays here, for the heart next to one's name (docs/controller-skins.md).

import { el } from './dom.js';
import { FREE_COLOURS, SHAPES } from './skins.js';
import { freePadView } from './hud.js';
import { shapeOfKind } from './padshapes.js';
import { group, pill, row, segmented } from './setparts.js';

/** Where the app is downloaded: the project's website, which picks the download for the system. */
const APP_DOWNLOAD = 'https://psremoteplaytogether.gamernova.net/#download';

/** A free colour's name for people: "PS5 (cosmic red)" is "Cosmic Red", as the app says it. */
const colourName = (c) => (c === 'PS5' ? 'White' : String(c).replace('PS5 (', '').replace(')', '')
  .split(' ').map((w) => (/^[a-z]/.test(w) ? w[0].toUpperCase() + w.slice(1) : w)).join(' '));

/** "a PS5 controller", as the app's SkinsPage.qml shapeName() says it. */
const shapeName = (shape) => (shape === 'ds4' ? 'a PS4 controller' : shape === 'xb' ? 'an Xbox controller' : 'a PS5 controller');

export class SkinsDialog {
  /**
   * @param {HTMLDialogElement} dialog
   * @param {HTMLElement} body where everything but the title and "Close" goes
   * @param {import('./skins.js').Skins} skins
   * @param {object} h
   * @param {() => void} h.onChange one's own look changed: for the next session
   * @param {() => number} [h.heldKind] the kind of the controller held now (pad.js), 0 for none
   */
  constructor(dialog, body, skins, h) {
    this.dialog = dialog;
    this.body = body;
    this.skins = skins;
    this.h = h;
    skins.onChange = () => {
      if (this.dialog.open) this.draw();
    };
  }

  show() {
    this.draw();
    if (this.dialog.showModal) this.dialog.showModal();
    else this.dialog.setAttribute('open', '');
    this.skins.refresh();
  }

  /** What everybody sees one's controller as now: the chosen shape, or the one held (PS5 for none). */
  get shape() {
    const held = this.h.heldKind ? this.h.heldKind() : 0;
    return this.skins.shape || (held ? shapeOfKind(held) : 'ds');
  }

  draw() {
    const skins = this.skins;
    const held = this.h.heldKind ? this.h.heldKind() : 0;
    const chosen = skins.shape;
    // ---- the skin: as the app's page, the shape first, then the free colours
    const shapeRow = row({
      title: 'Controller shape',
      textMin: 150,
      subtitle: chosen
        ? `Everybody sees ${shapeName(chosen)}, whatever you hold, in your skin or colour. From your next session.`
        : held
          ? `Everybody sees the controller you hold, in your skin or colour: now ${shapeName(this.shape)}.`
          : 'Everybody sees the controller you hold, in your skin or colour. Any other controller is shown as a PS5 one.',
      controls: [segmented('Controller shape', ['Automatic', 'PS5', 'PS4', 'Xbox'], Math.max(0, SHAPES.indexOf(chosen)), (index) => {
        skins.setShape(SHAPES[index]);
        this.h.onChange();
      })],
    });
    const skinsRow = row({
      title: 'Skins',
      textMin: 150,
      subtitle: 'The project\'s skins are chosen in the app, under Settings → Controller skins. Here you see them on the others in a session.',
      controls: [pill('ghost', 'Get the app', 'external', () => window.open(APP_DOWNLOAD, '_blank', 'noopener'))],
    });
    const g = group('Skin', [shapeRow, skinsRow]);
    g.card.append(el('h4', 'skin-section', 'Free colours · for everybody'));
    const grid = el('div', 'skin-grid');
    grid.append(...[''].concat(FREE_COLOURS.map((c) => 'colour:' + c)).map((v) => this.freeCard(v)));
    g.card.append(grid);

    // ---- the supporter key: the heart next to one's name (in the app on its Supporter page)
    const key = el('input', 'gfield');
    key.type = 'password';
    key.placeholder = 'psrpt-s1.…';
    key.setAttribute('aria-label', 'Supporter key');
    key.value = skins.supporterKey;
    const thanks = 'Thank you! The others see the heart next to your name.';
    const keyRow = row({ title: 'Supporter key', textMin: 200, subtitle: skins.supporter ? thanks
      : 'With the key of a membership on Ko-fi, the others see the heart next to your name. The app shows yours under Settings → Supporter.' });
    key.addEventListener('change', async () => {
      const check = await skins.setSupporterKey(key.value);
      keyRow.setSubtitle(check.valid ? thanks : check.why || '');
      this.h.onChange();
    });
    keyRow.querySelector('.set-controls').append(key);

    this.body.replaceChildren(g, group('Supporter', [keyRow]));
  }

  /** A card as the app draws one (SkinsPage.qml): the picture, and a bar with the name and what a click does. */
  cardShell(picture, name, line, { chosen = false, onClick = null } = {}) {
    const card = el('button', 'skin-card' + (chosen ? ' chosen' : ''));
    card.type = 'button';
    card.disabled = !onClick;
    const pic = el('div', 'skin-card-picture');
    if (picture) pic.append(picture);
    const bar = el('div', 'skin-card-bar');
    bar.append(el('b', 'skin-card-name', name), el('small', 'skin-card-line', (chosen ? '✓ ' : '') + line));
    card.append(pic, bar);
    card.setAttribute('aria-label', `${name}. ${line}`);
    if (onClick) card.addEventListener('click', onClick);
    return card;
  }

  /** A free choice: as each of them chooses, or a free colour, on the shape everybody sees. */
  freeCard(value) {
    const colour = value.startsWith('colour:') ? value.slice(7) : '';
    const inUse = this.skins.mine === value;
    const pad = freePadView(this.shape, colour, 0.2).el;
    let picture = pad;
    if (!colour) {
      picture = el('div', 'skin-card-any');
      picture.append(pad, el('span', 'skin-card-question', '?'));
    }
    return this.cardShell(picture, colour ? colourName(colour) : 'As each of them chooses', inUse ? 'In use' : 'Use · free', {
      chosen: inUse,
      onClick: inUse ? null : () => {
        this.skins.setMine(value);
        this.h.onChange();
      },
    });
  }
}
