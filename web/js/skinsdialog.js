// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Controller skins: the app's settings page of that name (gui/src/qml/settings/SkinsPage.qml), with
// the same groups and words, as far as a browser has them: one's own controller as everybody sees it
// (a free colour or a skin), the released skins by family, drawn from their files, a code's skins to
// choose (each choice confirmed, for good), and what the app keeps on other pages: Redeem a code and
// the supporter key, since the page has no Supporter page (docs/controller-skins.md).

import { el, select } from './dom.js';
import { SkinPadView } from './skinpad.js';
import { FREE_COLOURS } from './skins.js';
import { ask, group, pill, row } from './setparts.js';

const FAMILIES = [
  { key: 'look', title: 'From our looks', note: 'Each in the spirit of one of our stream looks, and out on the same day as its look. A look does not include its skin; its item on Ko-fi has it as an option.' },
  { key: 'classic', title: 'Inspired by classics', note: 'Real controllers and colours of their time, never copied: our own names, no logos.' },
  { key: 'own', title: 'Our own', note: 'Materials no controller is made of.' },
];

const colourName = (c) => (c === 'PS5' ? 'White' : String(c).replace('PS5 (', '').replace(')', ''));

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

    // ---- your controller
    const title = shown.kind === 'skin' ? (byId.get(shown.id) || { name: 'Your skin' }).name
      : shown.kind === 'colour' ? `${colourName(shown.colour)}, a free colour` : 'As each of them chooses';
    const preview = el('div', 'skin-preview');
    if (shown.kind === 'skin') preview.append(new SkinPadView(skins.files.get(shown.id).skin, 'ds', 0.22).el);
    const values = [''].concat(FREE_COLOURS.map((c) => 'colour:' + c));
    const colour = select('gcombo', ['None: as each of them chooses'].concat(FREE_COLOURS.map(colourName)), (value, index) => this.setMine(values[index]));
    colour.setAttribute('aria-label', 'A free colour');
    colour.selectedIndex = Math.max(0, values.indexOf(skins.mine.startsWith('skin:') ? '' : skins.mine));
    const rows = [
      row({ title, subtitle: shown.kind === 'none'
        ? 'Everybody sees your controller in the colour they chose for themselves, as before. Choose a colour or a skin, and they see yours, on 0.8.1 and newer.'
        : 'Everybody in your sessions sees it on the shape of the controller you hold: on their game picture, in their stream and in OBS, on 0.8.1 and newer.',
      controls: [preview], textMin: 220 }),
      row({ title: 'A free colour', subtitle: 'Free for everybody. Or choose a skin below.', controls: [colour], textMin: 220 }),
    ];
    if (skins.problem || this.note) {
      const again = pill('ghost', 'Try again', 'refresh', () => skins.refresh().then(() => this.fetchFiles()));
      again.hidden = !skins.problem;
      rows.push(row({ title: skins.problem ? 'Not all skins are here' : 'Done', subtitle: skins.problem || this.note, sub: true, controls: [again], textMin: 220 }));
    }
    parts.push(group('Your controller', rows));

    // ---- skins to choose, or all of them for supporters
    const credits = skins.supporter ? [] : skins.credits;
    if (credits.length) {
      parts.push(group('Skins to choose', credits.map((c) => row({
        title: c.left === 1 ? '1 skin to choose' : `${c.left} skins to choose`,
        subtitle: `From your code ending in ${c.end}. Choose them one by one, any time, from the skins below that are not yours yet. A choice is for good.`,
        textMin: 220,
      }))));
    }
    if (skins.supporter) {
      parts.push(group('Every skin is yours', [row({ title: 'Thank you for your support',
        subtitle: 'With your supporter key every skin is yours, also the new ones, while you are a supporter.', textMin: 220 })]));
    }

    // ---- the skins by family
    for (const family of FAMILIES) {
      const members = skins.list.filter((s) => (s.family || 'own') === family.key);
      if (!members.length) continue;
      const grid = el('div', 'skin-grid');
      for (const s of members) grid.append(this.card(s, credits));
      const g = group(family.title, []);
      g.card.append(el('p', 'skin-family-note', family.note), grid);
      parts.push(g);
    }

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

  card(s, credits) {
    const skins = this.skins;
    const f = skins.files.get(s.id);
    const owned = skins.isOwned(s.id);
    const chosen = skins.mine === 'skin:' + s.id;
    const card = el('div', 'skin-card' + (chosen ? ' chosen' : ''));
    const picture = el('div', 'skin-card-picture');
    if (f) picture.append(new SkinPadView(f.skin, 'ds', 0.245).el);
    else picture.append(el('span', 'skin-card-wait', 'Fetching…'));
    card.append(picture, el('b', 'skin-card-name', s.name));
    const line = chosen ? 'Yours, and what everybody sees.'
      : owned ? (skins.supporter ? 'Included for you as a supporter.' : 'Yours for good.')
      : s.family === 'look' ? 'Included for supporters, or buy it on its own or with its look.'
      : 'Included for supporters, or buy it on its own.';
    card.append(el('small', 'skin-card-line', line));
    const buttons = el('div', 'skin-card-buttons');
    if (owned && !chosen) {
      const use = pill('ghost', 'Use', 'check', () => this.setMine('skin:' + s.id));
      use.disabled = !f;
      buttons.append(use);
    }
    if (!owned && credits.length) {
      buttons.append(pill('primary', 'Choose', 'plus', async () => {
        const yes = await ask(`Choose ${s.name}?`,
          `It takes one of the skins to choose of your code ending in ${credits[0].end}, and becomes yours for good, on all the computers and browsers of that code. This can't be changed.`);
        if (!yes) return;
        const a = await skins.choose(credits[0].end, s.id);
        this.note = a.ok ? 'Yours for good.' : `It could not be chosen: ${a.error}`;
        this.draw();
      }));
    }
    if (!owned) {
      buttons.append(pill('ghost', 'On Ko-fi', 'heart', () => window.open(s.kofi ? 'https://ko-fi.com/s/' + s.kofi : 'https://ko-fi.com/crypto90/shop', '_blank', 'noopener')));
    }
    card.append(buttons);
    return card;
  }
}
