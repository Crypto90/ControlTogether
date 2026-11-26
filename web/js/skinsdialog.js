// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins: the app's settings page of that name (gui/src/qml/settings/SkinsPage.qml), with
// the same groups and words, as far as a browser has them: one's own controller as everybody sees it
// (a free colour or a skin), the released skins by family, drawn from their files, a code's skins to
// choose (each choice confirmed, for good), and what the app keeps on other pages: Redeem a code and
// the supporter key, since the page has no Supporter page (docs/controller-skins.md).

import { el } from './dom.js';
import { SkinPadView } from './skinpad.js';
import { FREE_COLOURS, comingDay } from './skins.js';
import { PadView } from './hud.js';
import { icon } from './menu.js';
import { ask, group, pill, row, segmented } from './setparts.js';

const FAMILIES = [
  { key: 'look', title: 'From our looks', note: 'Each in the spirit of one of our stream looks, and out on the same day as its look. A look does not include its skin; its item on Ko-fi has it as an option.' },
  { key: 'classic', title: 'Inspired by classics', note: 'Real controllers and colours of their time, never copied: our own names, no logos.' },
  { key: 'own', title: 'Our own', note: 'Materials no controller is made of.' },
];

/** A free colour's name for people: "PS5 (cosmic red)" is "Cosmic Red", as the app says it. */
const colourName = (c) => (c === 'PS5' ? 'White' : String(c).replace('PS5 (', '').replace(')', '')
  .split(' ').map((w) => (/^[a-z]/.test(w) ? w[0].toUpperCase() + w.slice(1) : w)).join(' '));
const SHAPES = [['ds', 'PS5'], ['ds4', 'PS4'], ['xb', 'Xbox']];

export class SkinsDialog {
  /**
   * @param {HTMLDialogElement} dialog
   * @param {HTMLElement} body where everything but the title and "Close" goes
   * @param {import('./skins.js').Skins} skins
   * @param {object} h
   * @param {() => void} h.onChange one's own look changed: for the next session
   */
  constructor(dialog, body, skins, h) {
    this.dialog = dialog;
    this.body = body;
    this.skins = skins;
    this.h = h;
    this.note = '';
    /** Which controller the cards show the skins on, here only: "ds", "ds4" or "xb". */
    this.shape = 'ds';
    skins.onChange = () => {
      if (this.dialog.open) this.draw();
    };
  }

  show() {
    this.draw();
    if (this.dialog.showModal) this.dialog.showModal();
    else this.dialog.setAttribute('open', '');
    this.skins.refresh().then(() => this.fetchFiles());
  }

  /** The files of the listed skins, for their pictures: one after the other. */
  async fetchFiles() {
    for (const s of this.skins.list) {
      if (!this.dialog.open) return;
      if (!this.skins.files.has(s.id)) await this.skins.file(s.id);
    }
  }

  shown() {
    const mine = this.skins.mine;
    if (mine.startsWith('colour:')) return { kind: 'colour', colour: mine.slice(7) };
    if (mine.startsWith('skin:') && this.skins.isOwned(mine.slice(5)) && this.skins.files.has(mine.slice(5))) return { kind: 'skin', id: mine.slice(5) };
    return { kind: 'none' };
  }

  setMine(value) {
    this.skins.setMine(value);
    this.h.onChange();
  }

  draw() {
    const skins = this.skins;
    const shown = this.shown();
    const byId = new Map(skins.list.map((s) => [s.id, s]));
    const parts = [];
    // ---- the skin: as the Look page lists looks, a row that says how, then cards
    const credits = skins.supporter ? [] : skins.credits;
    const shapeSeg = segmented('Shown on', SHAPES.map(([, label]) => label), SHAPES.findIndex(([k]) => k === this.shape), (index) => {
      this.shape = SHAPES[index][0];
      this.draw();
    });
    const rows = [
      row({ title: 'Skins', textMin: 150, subtitle: skins.supporter
        ? 'Every skin covers the PS5, the PS4 and the Xbox controller, on the one you hold. As a supporter every skin is yours, also the new ones.'
        : 'Every skin covers the PS5, the PS4 and the Xbox controller, on the one you hold. The project\'s skins are 3 € each on Ko-fi and stay yours for good, or every one while you\'re a supporter.' }),
      row({ title: 'Shown on', sub: true, textMin: 150, controls: [shapeSeg], subtitle: this.shape === 'ds'
        ? 'Every skin covers the three controllers: everybody sees yours on the one you hold.'
        : 'Every skin covers the three controllers. The free colours are drawn as the PS5 controller on every game picture.' }),
    ];
    if (skins.problem || this.note) {
      const again = pill('ghost', 'Try again', 'refresh', () => skins.refresh().then(() => this.fetchFiles()));
      again.hidden = !skins.problem;
      rows.push(row({ title: skins.problem ? 'Not all skins are here' : 'Done', subtitle: skins.problem || this.note, sub: true, controls: [again], textMin: 150 }));
    }
    for (const c of credits) {
      rows.push(row({ title: c.left === 1 ? '1 skin to choose' : `${c.left} skins to choose`, sub: true, textMin: 150,
        subtitle: `From your code ending in ${c.end}. Choose them one by one, any time, from the skins below that are not yours yet. A choice is for good.` }));
    }
    const g = group('Skin', rows);
    const section = (title, note, cards) => {
      g.card.append(el('h4', 'skin-section', title));
      if (note) g.card.append(el('p', 'skin-family-note', note));
      const grid = el('div', 'skin-grid');
      grid.append(...cards);
      g.card.append(grid);
    };
    // Free for everybody, first, as the Look page shows the app's own look first
    section('Free colours · for everybody', '', [''].concat(FREE_COLOURS.map((c) => 'colour:' + c)).map((v) => this.freeCard(v)));
    // One's own skins (for a supporter only the one in use), then where more come from
    const ownTop = skins.supporter ? skins.list.filter((s) => skins.mine === 'skin:' + s.id) : skins.list.filter((s) => skins.isOwned(s.id));
    const mineCards = ownTop.map((s) => this.card(s, credits));
    if (!skins.supporter) mineCards.push(this.moreCard());
    if (mineCards.length) section(skins.supporter ? 'Your skin' : 'Your skins', '', mineCards);
    // The project's skins, by family; the looks' skins end with the one of next week's look, teased
    for (const family of FAMILIES) {
      const members = skins.list.filter((s) => (s.family || 'own') === family.key && !ownTop.includes(s));
      const teased = family.key === 'look' && skins.nextSkin ? [this.teaserCard(skins.nextSkin)] : [];
      if (!members.length && !teased.length) continue;
      section(skins.supporter ? `${family.title}, included for you` : family.title, family.note, members.map((s) => this.card(s, credits)).concat(teased));
    }
    parts.push(g);
    // ---- codes and the supporter key: in the app on its Supporter page
    const code = el('input', 'gfield');
    code.placeholder = 'ABCD-EFGH-JKLM-NPQR';
    code.setAttribute('aria-label', 'Code');
    code.autocapitalize = 'characters';
    const redeemRow = row({ title: 'Redeem a code', textMin: 200,
      subtitle: 'Bought a skin, a look with its skin, skins to choose, or a membership on Ko-fi? Enter the code from the e-mail of your order. It works on up to three of your computers and browsers.' });
    const redeem = pill('primary', 'Redeem', 'check', async () => {
      redeem.disabled = true;
      const a = await skins.redeem(code.value);
      redeem.disabled = false;
      redeemRow.setSubtitle(a.ok ? (a.skin_credits > 0 ? `Redeemed. You may choose ${a.skin_credits} controller skin${a.skin_credits === 1 ? '' : 's'} above.`
        : (a.skins || []).length ? 'Redeemed. Your controller skins wait above.' : a.member === 'active' ? 'Redeemed: your supporter key is in place.' : 'The code brought no controller skins.')
        : `The code could not be redeemed: ${a.error}`);
      if (a.ok) code.value = '';
    });
    redeemRow.querySelector('.set-controls').append(code, redeem);
    const key = el('input', 'gfield');
    key.type = 'password';
    key.placeholder = 'psrpt-s1.…';
    key.setAttribute('aria-label', 'Supporter key');
    key.value = skins.supporterKey;
    const keyRow = row({ title: 'Supporter key', textMin: 200, subtitle: skins.supporter
      ? 'Thank you! Every skin is yours, and the others see the heart next to your name.'
      : 'With a key from a membership on Ko-fi every skin is yours. It is checked here, in your browser.' });
    key.addEventListener('change', async () => {
      const check = await skins.setSupporterKey(key.value);
      keyRow.setSubtitle(check.valid ? 'Thank you! Every skin is yours, and the others see the heart next to your name.' : check.why || '');
      this.h.onChange();
    });
    keyRow.querySelector('.set-controls').append(key);
    parts.push(group('Bought on Ko-fi', [redeemRow, keyRow]));

    this.body.replaceChildren(...parts);
  }

  /** A card as the app draws one (SkinsPage.qml): the picture, and a bar with the name and what a click does. */
  cardShell(picture, name, line, { chosen = false, buy = false, onClick = null } = {}) {
    const card = el('button', 'skin-card' + (chosen ? ' chosen' : ''));
    card.type = 'button';
    card.disabled = !onClick;
    const pic = el('div', 'skin-card-picture');
    if (picture) pic.append(picture);
    const bar = el('div', 'skin-card-bar');
    bar.append(el('b', 'skin-card-name', name), el('small', 'skin-card-line' + (buy ? ' buy' : ''), (chosen ? '✓ ' : '') + line));
    card.append(pic, bar);
    card.setAttribute('aria-label', `${name}. ${line}`);
    if (onClick) card.addEventListener('click', onClick);
    return card;
  }

  card(s, credits) {
    const skins = this.skins;
    const f = skins.files.get(s.id);
    const owned = skins.isOwned(s.id);
    const chosen = skins.mine === 'skin:' + s.id;
    const choosable = !owned && credits.length > 0;
    const picture = f ? new SkinPadView(f.skin, this.shape, 0.2).el : el('span', 'skin-card-wait', 'Fetching…');
    const line = !f ? 'Fetching…' : chosen ? 'In use' : owned ? 'Use' : choosable ? 'Choose with your code' : '3 € on Ko-fi';
    const onClick = !f || chosen ? null
      : owned ? () => this.setMine('skin:' + s.id)
      : choosable ? async () => {
        const yes = await ask(`Choose ${s.name}?`,
          `It takes one of the skins to choose of your code ending in ${credits[0].end}, and becomes yours for good, on all the computers and browsers of that code. This can't be changed.`);
        if (!yes) return;
        const a = await skins.choose(credits[0].end, s.id);
        this.note = a.ok ? 'Yours for good.' : `It could not be chosen: ${a.error}`;
        this.draw();
      }
      : () => window.open(s.kofi ? 'https://ko-fi.com/s/' + s.kofi : 'https://ko-fi.com/crypto90/shop', '_blank', 'noopener');
    return this.cardShell(picture, s.name, line, { chosen, buy: !owned && !choosable && !!f, onClick });
  }

  /** A free choice: as each of them chooses, or a free colour (always the PS5 controller, as on the game picture). */
  freeCard(value) {
    const colour = value.startsWith('colour:') ? value.slice(7) : '';
    const inUse = this.skins.mine === value;
    const pad = new PadView(colour || 'PS5', 0.2).el;
    let picture = pad;
    if (!colour) {
      picture = el('div', 'skin-card-any');
      picture.append(pad, el('span', 'skin-card-question', '?'));
    }
    return this.cardShell(picture, colour ? colourName(colour) : 'As each of them chooses', inUse ? 'In use' : 'Use · free',
      { chosen: inUse, onClick: inUse ? null : () => this.setMine(value) });
  }

  /**
   * The skin of next week's look, ahead of its day, as the app teases it (SkinsPage.qml's SkinTeaser):
   * its tease blurred where a skin's controller stands, a "?" and the look's hint, and when it comes,
   * with its look. Nothing to click: the server keeps its name and picture until then.
   */
  teaserCard(next) {
    const when = comingDay(next.from);
    const card = el('div', 'skin-card skin-card-teaser');
    card.setAttribute('role', 'img');
    card.setAttribute('aria-label', `A skin with next week's look, ${when.date}, ${when.when}. A hint: ${next.hint}`);
    const tease = el('img', 'skin-card-tease');
    tease.alt = '';
    tease.src = next.tease;
    const soon = el('span', 'skin-card-soon');
    soon.append(icon('clock', 12), el('span', '', `Coming ${when.weekday}`));
    const clue = el('div', 'skin-card-clue');
    clue.append(el('b', 'skin-card-mark', '?'), el('i', 'skin-card-hint', `“${next.hint}”`));
    const line = el('small', 'skin-card-line skin-card-when');
    line.append(el('span', 'skin-card-day', `${when.day} · `), this.skins.supporter ? `yours ${when.when}` : when.when);
    const bar = el('div', 'skin-card-bar');
    bar.append(el('b', 'skin-card-name', 'With next week\'s look'), line);
    card.append(tease, soon, clue, bar);
    return card;
  }

  /** Where more skins come from, as the Look page's "More looks". */
  moreCard() {
    const card = el('button', 'skin-card skin-card-more');
    card.type = 'button';
    const plus = el('span', 'skin-card-plus', '+');
    card.append(plus, el('b', 'skin-card-name', 'More skins'), el('small', 'skin-card-more-line', '3 € each, or every one while you\'re a supporter.'));
    card.addEventListener('click', () => window.open('https://ko-fi.com/crypto90/shop', '_blank', 'noopener'));
    return card;
  }
}
