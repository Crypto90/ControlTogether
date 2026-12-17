// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins: the app's settings page of that name (gui/src/qml/settings/SkinsPage.qml), with
// the same group and words, as far as the page has it: the Controller shape and one's own controller
// as everybody sees it, in a free colour. The project's skins are chosen in the app only (a decision
// of 2026-11-27): the page says so and leads to the app; it still draws the others' skins in a
// session. The supporter key stays here, for the heart next to one's name (docs/controller-skins.md).
// One's entrance (docs/entrances.md) is chosen here too: Pop in, or as a supporter every entrance but
// Kindred (their proof covers them; the page has no proofs of its own, so nothing bought or earned).

import { el } from './dom.js';
import { FREE_COLOURS, SHAPES } from './skins.js';
import { freePadView } from './hud.js';
import { colourName, demoPad, padFolder, shapeColours, shapeOfKind } from './padshapes.js';
import { group, pill, row, segmented, toggle } from './setparts.js';
// Get the app: the project's website, the download for the system, or the apps' page on a phone
import { appDownload } from './applink.js';
import { KEY_ENTRANCE, entranceGroup, entranceIdForm, wearableEntrances } from './entrancechooser.js';
import { entranceList } from './entrancefiles.js';
import { entranceEarned } from './entrancemotion.js';

const KOFI_SHOP = 'https://ko-fi.com/crypto90/shop';

/** "PS5 controller", as the app's SkinsPage.qml controllerTitle() says it. */
const controllerTitle = (shape) => (shape === 'ds4' ? 'PS4 controller' : shape === 'xb' ? 'Xbox controller' : 'PS5 controller');
const controllerWord = (shape) => (shape === 'ds4' ? 'PS4' : shape === 'xb' ? 'Xbox' : 'PS5');
/** The stage's controller: 807 pixels wide at 1, as every drawing of one. */
const STAGE_FACTOR = 0.4;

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
   * @param {() => object} [h.ownPad] what the controller held does now ({buttons, l2, r2, lx, ly, rx, ry}), for the stage
   * The phone and TV apps (mobile/, js/looksapp.js), where the project's skins are chosen too:
   * @param {(shape: string) => object|null} [h.stageView] the stage's controller in the skin worn or tried on
   * @param {() => boolean} [h.skinChosen] a skin is one's look: no free colour is in use
   * @param {() => HTMLElement[]} [h.extraGroups] the groups after the free colours (the skins, Bought on Ko-fi)
   * The page:
   * @param {() => string} [h.ownName] one's name and picture (a url), for the entrance's stage
   * @param {() => string} [h.ownPicture]
   * @param {() => void} [h.openStyle] Your style (styledialog.js), where the entrance is chosen
   * @param {() => void} [h.styleChanged] the entrance chosen anew: Your style draws it again
   */
  constructor(dialog, body, skins, h) {
    this.dialog = dialog;
    this.body = body;
    this.skins = skins;
    this.h = h;
    /** Demo (as in the app and CryptoPad): the stage's controller plays by itself. For this visit only. */
    this.demo = false;
    /** The looks server's entrances (entrancefiles.js entranceList), once it has answered. */
    this.listedEntrances = [];
    this.stageView = null;
    this.stageFrame = 0;
    skins.onChange = () => {
      if (this.dialog.open) this.draw();
    };
    dialog.addEventListener('close', () => this.stopStage());
  }

  /** The stage's controller moves, once a frame, while the window is open. */
  runStage() {
    if (this.stageFrame) return;
    const step = () => {
      this.stageFrame = 0;
      if (!this.dialog.open || !this.stageView) return;
      const d = this.demo ? demoPad(performance.now() / 1000) : null;
      const pad = d ? { buttons: d.b, l2: d.l2, r2: d.r2, lx: d.lx, ly: d.ly, rx: d.rx, ry: d.ry }
        : this.h.ownPad ? this.h.ownPad() : null;
      this.stageView.update(pad);
      this.stageFrame = requestAnimationFrame(step);
    };
    this.stageFrame = requestAnimationFrame(step);
  }

  stopStage() {
    if (this.stageFrame) cancelAnimationFrame(this.stageFrame);
    this.stageFrame = 0;
  }

  /** The stage (as the app's): one's controller, large, in one's colour on the shape everybody sees. */
  stage() {
    const box = el('div', 'skin-stage');
    const mine = this.skins.mine;
    const colour = mine ? mine.slice(7) : '';
    const shape = this.shape;
    const own = mine ? this.skins.ownColour(shape) : '';
    const view = (this.h.stageView && this.h.stageView(shape)) || freePadView(shape, colour, STAGE_FACTOR, own);
    this.stageView = view;
    const padBox = el('div', 'skin-stage-pad');
    padBox.append(view.el);
    const held = this.h.heldKind ? this.h.heldKind() : 0;
    const status = el('span', 'skin-stage-status' + (this.demo ? ' demo' : held ? ' held' : ''),
      this.demo ? 'Demo: the controller plays by itself' : held ? 'Your controller' : 'No controller connected');
    box.append(padBox, status);
    box.setAttribute('role', 'img');
    box.setAttribute('aria-label', 'Your controller as everybody sees it');
    return box;
  }

  show() {
    this.draw();
    if (this.dialog.showModal) this.dialog.showModal();
    else this.dialog.setAttribute('open', '');
    this.skins.refresh();
    // The page: the looks' own entrances too, once the looks server has listed them
    if (!this.h.extraGroups) {
      entranceList().then((listed) => {
        this.listedEntrances = [...listed.values()];
        if (this.dialog.open) this.draw();
      }).catch(() => {});
    }
  }

  /**
   * The entrance worn on the page: one's choice while one may wear it here (a supporter's, never Kindred);
   * '' for Pop in. What a session's Hello carries (app.js), with the supporter's proof.
   */
  get entrance() {
    const id = this.skins.get(KEY_ENTRANCE, '');
    return entranceIdForm(id) && this.ownsEntrance(id) ? id : '';
  }

  ownsEntrance(id) {
    if (!id) return true;
    const listed = this.listedEntrances.find((e) => e && e.id === id);
    return this.skins.supporter && !entranceEarned(id) && !(listed && listed.earned === true);
  }

  /** The page's entrance group (as the app's, under the nameplate there): Pop in, a supporter's every one. */
  entrancesGroup() {
    const supporter = this.skins.supporter;
    return entranceGroup({
      chosen: this.entrance,
      owns: (id) => this.ownsEntrance(id),
      list: wearableEntrances(this.listedEntrances),
      choose: (id) => {
        this.skins.set(KEY_ENTRANCE, id);
        this.h.onChange();
        this.draw();
        if (this.h.styleChanged) this.h.styleChanged();
      },
      get: (e) => window.open(e.kofi ? `https://ko-fi.com/s/${e.kofi}` : KOFI_SHOP, '_blank', 'noopener'),
      subtitle: supporter
        ? 'How you arrive when you come into a session: your picture and your name on its banner, with its light and its sound. As a supporter every entrance is yours; Kindred comes with Bring your friends, in the app.'
        : 'How you arrive when you come into a session: your picture and your name on its banner, with its light and its sound. Pop in is everybody\'s. With a supporter key every other one is yours here too; one bought on Ko-fi you wear from the app.',
      name: (this.h.ownName && this.h.ownName()) || 'You',
      picture: (this.h.ownPicture && this.h.ownPicture()) || '',
    });
  }

  /** One's nameplate, entrance and emotes: on Your style, a page of their own (as the app's). */
  styleLinkGroup() {
    return group('Nameplate, entrance and emotes', [row({
      title: 'Your style',
      textMin: 150,
      subtitle: 'Your nameplate, how you arrive in a session and your emotes have a page of their own.',
      controls: [pill('ghost', 'Open Your style', '', () => this.h.openStyle && this.h.openStyle())],
    })]);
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
      controls: [pill('ghost', 'Get the app', 'download', () => window.open(appDownload(), '_blank', 'noopener'))],
    });
    const demoRow = row({
      title: 'Demo',
      textMin: 150,
      subtitle: 'Your controller plays by itself on this stage: to see your colour move without a controller.',
      switch: toggle('Demo', this.demo, (on) => {
        this.demo = on;
        this.draw();
      }),
    });
    const app = !!this.h.extraGroups;
    const g = group('Skin', app ? [shapeRow, demoRow] : [shapeRow, demoRow, skinsRow]);
    g.card.prepend(this.stage());
    g.card.append(el('h4', 'skin-section', 'Free colours · for everybody'));
    g.card.append(el('p', 'skin-section-note', 'Each controller in its own real colours, free for everybody. Pick one for each: everybody sees the one of the controller you show.'));
    // One picker for each controller, the one drawn now first (as the app and CryptoPad order them)
    const drawn = this.shape;
    for (const shape of [drawn].concat(['ds', 'ds4', 'xb'].filter((x) => x !== drawn))) g.card.append(...this.colourPicker(shape, drawn));

    // ---- the supporter key: the heart next to one's name (in the app on its Supporter page)
    const key = el('input', 'gfield');
    key.type = 'password';
    key.placeholder = 'psrpt-s1.…';
    key.setAttribute('aria-label', 'Supporter key');
    key.value = skins.supporterKey;
    const thanks = 'Thank you! The others see the heart next to your name.';
    const keyRow = row({ title: 'Supporter key', textMin: 200, subtitle: skins.supporter ? thanks
      : app ? 'With the key of a membership on Ko-fi, the others see the heart next to your name, and every skin is yours.'
        : 'With the key of a membership on Ko-fi, the others see the heart next to your name. The app shows yours under Settings → Supporter.' });
    key.addEventListener('change', async () => {
      const check = await skins.setSupporterKey(key.value);
      keyRow.setSubtitle(check.valid ? thanks : check.why || '');
      this.h.onChange();
    });
    keyRow.querySelector('.set-controls').append(key);

    this.body.replaceChildren(g, ...(app ? this.h.extraGroups() : [this.styleLinkGroup()]), group('Supporter', [keyRow]));
    this.runStage();
  }

  /** One controller's colours: its heading, what is in use, and the cards. */
  colourPicker(shape, drawn) {
    const skins = this.skins;
    const head = el('h5', 'skin-controller', controllerTitle(shape));
    if (shape === drawn) head.append(el('span', 'skin-drawn-now', 'drawn now'));
    const follows = shape !== 'ds' && !skins.ownColour(shape);
    const lead = shape === 'ds' ? 'Fourteen colours of the PS5 controller.'
      : shape === 'ds4' ? 'The PS4 controller in its fifteen colours.' : 'The Xbox controller in its seventeen colours.';
    const note = el('p', 'skin-section-note', shape === 'ds' ? lead
      : follows ? `${lead} Until you pick one, it is the one nearest to your PS5 colour: now ${colourName(padFolder(shape, skins.colourDs))}.`
        : `${lead} Your own pick.`);
    const parts = [head, note];
    if (shape !== 'ds' && !follows) {
      const back = el('button', 'skin-follow', 'Follow my PS5 colour instead');
      back.type = 'button';
      back.addEventListener('click', () => {
        skins.setOwnColour(shape, '');
        this.h.onChange();
      });
      parts.push(back);
    }
    const grid = el('div', 'skin-grid');
    const values = shape === 'ds' ? [''].concat(FREE_COLOURS.map((c) => 'colour:' + c)) : shapeColours(shape).map((f) => 'own:' + f);
    grid.append(...values.map((v) => this.freeCard(v, shape)));
    parts.push(grid);
    return parts;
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

  /**
   * A free choice for one controller (as the app's FreeCard): on the PS5 controller as each of them
   * chooses or one of its colours; on the PS4 and the Xbox controller one of theirs, in use where it
   * is one's own pick, or the nearest of one's PS5 colour while one follows that.
   */
  freeCard(value, shape = 'ds') {
    const skins = this.skins;
    const colour = value.startsWith('colour:') ? value.slice(7) : '';
    const folder = value.startsWith('own:') ? value.slice(4) : colour;
    const skinOn = this.h.skinChosen ? this.h.skinChosen() : false;
    const usesColour = !skinOn && !!skins.mine;
    const nearest = shape !== 'ds' && usesColour && !skins.ownColour(shape) && padFolder(shape, skins.colourDs) === folder;
    const inUse = shape === 'ds' ? !skinOn && skins.mine === value : usesColour && (skins.ownColour(shape) === folder || nearest);
    const pad = shape === 'ds' ? freePadView('ds', colour, 0.2).el : freePadView(shape, skins.colourDs, 0.2, folder).el;
    let picture = pad;
    if (!folder) {
      picture = el('div', 'skin-card-any');
      picture.append(pad, el('span', 'skin-card-question', '?'));
    }
    const card = this.cardShell(picture, folder ? colourName(folder) : 'As each of them chooses',
      nearest ? 'In use · nearest' : inUse ? 'In use' : 'Use · free', {
        chosen: inUse,
        onClick: inUse && !nearest ? null : () => {
          if (shape === 'ds') skins.setMine(value);
          else skins.setOwnColour(shape, folder);
          this.h.onChange();
        },
      });
    if (folder) card.title = `The ${controllerWord(shape)} controller in ${colourName(folder)}`;
    return card;
  }
}
