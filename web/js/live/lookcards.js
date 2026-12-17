// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Stream scenes › Look in the phone, tablet and TV apps, drawn as the desktop's
// ScenesPage.qml draws it: the app's own look and the installed ones as cards (New this week, Not
// tried yet, In use, locked with why), the project's looks newest first (Install, Update, 3 € on
// Ko-fi, With its skin 5 €), next week's look first by its tease, hint and day alone (TeaserCard,
// leading nowhere), More looks, Install new looks by themselves, the countdown with Tell me on
// <weekday>, and Redeem a code. The skins page's teaser of next week's skin (SkinsPage.qml SkinTeaser)
// is drawn here too. Styles: css/lookweek.css (linked from here: the pages allow no inline styles).

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { group, pill, row, toggle } from '../setparts.js';
import { KOFI_POSTS, KOFI_SHOP, autoInstall, day, weekday } from './lookpacks.js';

/**
 * The line under Install new looks by themselves (ScenesPage.qml: "Each Friday's look comes into this
 * list on its own while you're a supporter. You choose when to use it."): the weekday is the one the
 * next look's day falls on, else the newest look's on the list, so that only the server's dates decide
 * it; the desktop's own word while the list is not here.
 */
export function byThemselvesLine(next, storeList = []) {
  const newest = (storeList || []).map((l) => String(l.from || '')).filter((f) => day(f)).sort().pop();
  const name = (next && next.weekday) || (newest ? weekday(newest) : '') || 'Friday';
  return `Each ${name}'s look comes into this list on its own while you're a supporter. You choose when to use it.`;
}

/** The yellow of what is still to come. */
export const SOON = '#ffe04a';

/** css/lookweek.css, once per page. */
export function lookStyles() {
  if (typeof document === 'undefined' || document.getElementById('ct-lookweek')) return;
  const link = document.createElement('link');
  link.id = 'ct-lookweek';
  link.rel = 'stylesheet';
  link.href = 'css/lookweek.css';
  document.head.append(link);
}

const SVG = 'http://www.w3.org/2000/svg';
/** A heart and a bell, as the app's icons draw them (the page's own set has neither). */
function ownIcon(name, size) {
  const svg = document.createElementNS(SVG, 'svg');
  svg.setAttribute('class', 'micon');
  svg.setAttribute('width', String(size));
  svg.setAttribute('height', String(size));
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('fill', 'none');
  svg.setAttribute('stroke', 'currentColor');
  svg.setAttribute('stroke-width', '2');
  svg.setAttribute('stroke-linecap', 'round');
  svg.setAttribute('stroke-linejoin', 'round');
  svg.setAttribute('aria-hidden', 'true');
  const path = document.createElementNS(SVG, 'path');
  path.setAttribute('d', name === 'heart'
    ? 'M12 20.5s-7.5-4.6-9.2-9.3C1.6 7.8 3.8 4.5 7.2 4.5c2 0 3.6 1.1 4.8 2.8 1.2-1.7 2.8-2.8 4.8-2.8 3.4 0 5.6 3.3 4.4 6.7-1.7 4.7-9.2 9.3-9.2 9.3z'
    : 'M6 16V11a6 6 0 0 1 12 0v5l1.5 2h-15L6 16zM10 20.5a2 2 0 0 0 4 0');
  svg.append(path);
  return svg;
}
const anyIcon = (name, size) => (name === 'heart' || name === 'bell' ? ownIcon(name, size) : icon(name, size));

/** Dark letters on a light colour, white ones on a dark colour (ScenesPage inkOn). */
export function inkOn(hex) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16) / 255;
  return 0.2126 * v(0) + 0.7152 * v(1) + 0.0722 * v(2) > 0.55 ? '#1d0e05' : '#ffffff';
}

/** Qt.tint(accent, white at 25 %): the ribbon's fill and the kicker's colour. */
export function lighter(hex) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => Math.round(parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16) * 0.75 + 255 * 0.25).toString(16).padStart(2, '0');
  return `#${v(0)}${v(1)}${v(2)}`;
}

/** "New this week" on a card. */
function ribbon(accent) {
  const fill = lighter(accent);
  const r = el('span', 'lw-ribbon');
  r.style.background = fill;
  r.style.color = inkOn(fill);
  r.append(el('i', 'lw-ribbon-dot'), el('span', '', 'New this week'));
  return r;
}

/** The second line of a card: the day (dim) and what it says next to it. */
function dayLine(day, text, color) {
  const line = el('small', 'lw-line');
  if (day) line.append(el('span', 'lw-day', `${day} · `));
  const t = el('span', '', text);
  if (color) t.style.color = color;
  line.append(t);
  return line;
}

function picture(src, dim) {
  const img = el('img', 'lw-picture');
  img.alt = '';
  img.decoding = 'async';
  img.loading = 'lazy';
  img.hidden = true;
  img.addEventListener('load', () => { img.hidden = false; });
  img.src = src;
  if (dim) img.style.opacity = String(dim);
  return img;
}

/**
 * Next week's look ahead of its day (ScenesPage TeaserCard), or its skin (SkinsPage SkinTeaser,
 * `skin`): the tease blurred, or the app's colours without one; a veil; "Coming <weekday>"; a "?" and
 * the hint; what and when. Nothing to click: the server keeps the name and pictures until that day.
 * @param {object} next nextLook(): {tease, skinTease, hint, day, date, weekday, when}
 * @param {{skin?: boolean, comesByItself?: boolean, supporter?: boolean}} o
 */
export function teaserCard(next, o = {}) {
  lookStyles();
  const tease = o.skin ? next.skinTease : next.tease;
  const card = el('div', `lw-card lw-teaser${o.skin ? ' lw-skin' : ''}`);
  card.setAttribute('role', 'img');
  const when = o.skin ? (o.supporter ? `yours ${next.when || ''}` : next.when || '') : o.comesByItself ? 'comes by itself' : next.when || '';
  card.setAttribute('aria-label', o.skin
    ? `A skin with next week's look, ${next.date || ''}, ${next.when || ''}. A hint: ${next.hint || ''}`
    : `Next week's look, ${next.date || ''}, ${when}. A hint: ${next.hint || ''}`);
  const art = el('div', 'lw-teaser-art');
  if (tease) {
    const img = el('img', 'lw-tease');
    img.alt = '';
    img.src = tease;
    art.append(img);
  } else {
    art.append(el('div', 'lw-tease-none'));
  }
  art.append(el('div', 'lw-veil'), el('div', 'lw-veil-middle'));
  const soon = el('span', 'lw-soon');
  soon.append(icon('clock', 11), el('span', '', `Coming ${next.weekday || ''}`));
  const clue = el('div', 'lw-clue');
  clue.append(el('b', 'lw-question', '?'), el('i', 'lw-hint', `“${next.hint || ''}”`));
  const bar = el('div', 'lw-bar');
  const line = el('small', 'lw-line');
  if (o.skin && next.day) line.append(el('span', 'lw-day', `${next.day} · `));
  const w = el('span', 'lw-when', when);
  line.append(w);
  bar.append(el('b', 'lw-name', o.skin ? "With next week's look" : "Next week's look"), line);
  card.append(art, soon, clue, bar);
  return card;
}

/**
 * The whole Look group of Settings › Stream scenes.
 * @param {{values: function(string): *, set: function(string, *): void, store: import('./lookstore.js').LookStore,
 *   bind: function(function(): void): void, open: function(string): void, openSkins: function(): void}} h
 *   open: a link outside the app (Ko-fi); openSkins: Settings › Controller skins, at Bought on Ko-fi
 */
export function lookGroup(h) {
  lookStyles();
  const { values, store } = h;
  let problem = '';

  const looksRow = row({ title: 'Looks', textMin: 150, controls: [pill('ghost', 'Install a look…', 'download', async () => {
    problem = await store.installFile();
    draw();
  })] });
  const installedFlow = el('div', 'lw-flow');
  const storeBox = el('div', 'lw-store');
  const storeHead = el('p', 'lw-store-head');
  const storeProblem = el('p', 'lw-store-problem');
  const storeFlow = el('div', 'lw-flow');
  storeBox.append(storeHead, storeProblem, storeFlow);

  const byThemselves = toggle('Install new looks by themselves', autoInstall(values), (on) => h.set('looks/auto_install', on));
  const byThemselvesRow = row({ title: 'Install new looks by themselves', textMin: 200, switch: byThemselves,
    subtitle: byThemselvesLine(null, []) });

  const countdown = el('div', 'lw-countdown');
  const redeemRow = row({ title: 'Redeem a code', textMin: 200,
    subtitle: 'Bought a look on Ko-fi? Enter the code from the e-mail of your order under Settings › Controller skins › Bought on Ko-fi: its looks then wait here, under From the project.',
    controls: [pill('ghost', 'Redeem a code', 'enter', () => h.openSkins())] });

  const g = group('Look', [looksRow, installedFlow, storeBox, byThemselvesRow, countdown, redeemRow]);
  g.id = 'live-look-group';
  g.insertBefore(el('p', 'set-note lw-note', 'Colours, a background and music of their own, in your stream and in OBS alike.'), g.card);

  function lookCard(l, byId) {
    const chosen = store.lookInUse() === l.id;
    const s = byId[l.id] || {};
    const locked = !!l.locked;
    const fresh = !!s.ribbon && !locked && !chosen;
    const accent = s.accent || (l.colors || {}).accent || '#00f2ff';
    const card = button(`lw-card lw-look${chosen ? ' chosen' : ''}${fresh ? ' fresh' : ''}${locked ? ' locked' : ''}`, '', () => {
      if (!locked) store.setLook(l.id);
    });
    card.style.setProperty('--accent', accent);
    card.style.background = (l.colors || {}).ground || '#0c0a1d';
    card.setAttribute('aria-label', fresh ? `${l.name}. New this week` : l.name);
    if (l.previewUrl) card.append(picture(l.previewUrl, locked ? 0.3 : 1));
    else {
      const dots = el('div', 'lw-swatches');
      if (locked) dots.style.opacity = '0.3';
      for (const role of ['accent', 'accent2', 'ink']) {
        const d = el('i', 'lw-swatch');
        d.style.background = (l.colors || {})[role] || '#ffffff';
        dots.append(d);
      }
      card.append(dots);
    }
    if (fresh) card.append(ribbon(accent));
    const bar = el('div', 'lw-bar');
    if (!locked) {
      bar.append(el('b', 'lw-name', l.name));
      bar.append(dayLine(fresh ? s.day || '' : '', chosen ? 'In use' : fresh ? 'Not tried yet' : l.author || '',
        chosen || fresh ? '' : 'var(--text-soft, #b9b4d6)'));
      card.append(bar);
    } else {
      // Locked: a lock, why in plain words, and the look's own item on Ko-fi
      const box = el('div', 'lw-locked');
      const head = el('div', 'lw-locked-head');
      head.append(icon('lock', 13), el('b', 'lw-name', l.name));
      const why = el('small', 'lw-locked-why', "Included while you're a supporter. Renew your membership on Ko-fi, or buy this look on its own.");
      const buy = pill('ghost', '3 € on Ko-fi', 'link', (e) => {
        e.stopPropagation();
        h.open(s.shopUrl || KOFI_SHOP);
      });
      box.append(head, why, buy);
      card.append(box);
      card.setAttribute('aria-description', why.textContent);
    }
    if (l.id) {
      const remove = button('lw-remove', '', (e) => {
        e.stopPropagation();
        store.removeLook(l.id);
      });
      remove.setAttribute('aria-label', 'Remove this look');
      remove.title = 'Remove this look';
      remove.append(icon('trash', 14));
      card.append(remove);
    }
    return card;
  }

  function storeCard(s, lookSkins) {
    const locked = !!s.locked;
    // A supporter has every look but an earned one (Kindred); a buyer the ones a code redeemed here covers
    const owned = (store.supporter && !locked && !s.earned) || !!s.owned;
    const actionText = s.busy ? 'Installing…' : !owned ? (s.earned ? 'Bring 3 friends' : '3 € on Ko-fi') : s.update ? 'Update' : 'Install';
    const skin = lookSkins[s.id] || null;
    const withSkin = !owned && !!skin && !skin.owned;
    const card = button(`lw-card lw-store-card${s.isNew ? ' fresh' : ''}`, '', () => {
      if (owned) store.installStoreLook(s.id);
      else if (!s.earned) (h.openShop ? h.openShop('', `look:${s.id}`) : h.open(s.shopUrl || KOFI_SHOP));
    });
    card.disabled = !!s.busy;
    card.style.setProperty('--accent', s.accent || '#00f2ff');
    card.setAttribute('aria-label', `${s.name}. ${s.isNew ? 'New this week. ' : ''}${s.day ? `${s.day}. ` : ''}${actionText}`);
    const more = (locked ? "Included while you're a supporter. Renew your membership on Ko-fi, or buy this look on its own. " : '')
      + (withSkin ? `Or 5 € together with its controller skin ${skin.name}.` : '');
    if (more) card.setAttribute('aria-description', more.trim());
    if (s.previewUrl) {
      store.preview(s);
      card.append(picture(s.previewUrl, s.busy || locked ? 0.5 : 1));
    }
    if (s.isNew) card.append(ribbon(s.accent));
    if (withSkin) {
      const chip = el('span', 'lw-with-skin');
      chip.append(icon('gamepad', 12), el('span', '', 'With its skin 5 €'));
      card.append(chip);
    }
    const bar = el('div', 'lw-bar');
    bar.append(el('b', 'lw-name', s.name));
    const line = el('div', 'lw-line-row');
    if (locked) line.append(icon('lock', 12));
    line.append(dayLine(s.day || '', actionText, owned ? '' : '#ffb3d4'));
    bar.append(line);
    card.append(bar);
    return card;
  }

  function moreLooks() {
    const supporter = store.supporter;
    const card = button('lw-card lw-more', '', () => (supporter ? h.open(KOFI_POSTS) : h.openShop ? h.openShop('looks', '') : h.open(KOFI_SHOP)));
    const title = supporter ? 'Your looks on Ko-fi' : 'The shop';
    const line = supporter ? 'Every look is included for you, and a new one comes every week.' : 'Every look in the shop: 3 € each, or a whole set for 9 €.';
    card.setAttribute('aria-label', `${title}. ${line}`);
    const badge = el('span', 'lw-more-badge');
    badge.append(anyIcon(supporter ? 'heart' : 'plus', 22));
    card.append(badge, el('b', 'lw-more-title', title), el('small', 'lw-more-line', line));
    return card;
  }

  function countdownBox(next) {
    const days = next.days || 0;
    const left = el('div', 'lw-count');
    if (days > 0) left.append(el('b', 'lw-count-number', String(days)));
    else left.append(icon('clock', 22));
    left.append(el('small', '', !days ? 'today' : days === 1 ? 'day' : 'days'));
    const text = el('p', 'lw-count-text');
    const date = el('b', '', next.date || '');
    const by = store.comesByItself();
    const [a, b] = by
      ? ["Next week's look installs itself on ", ', ready for your stream. One hint until then: the card above.']
      : ["Next week's look comes on ", '. One hint until then: the card above. Its name and pictures stay on the server, locked, until that morning.'];
    text.append(a, date, b);
    countdown.replaceChildren(left, text);
    if (!by) {
      // A notice in the app the day it comes, also without stream scenes
      const on = !!values('looks/tell_me');
      const tell = pill(on ? 'primary' : 'ghost', `Tell me on ${next.weekday || ''}`, '', () => h.set('looks/tell_me', !on));
      tell.replaceChildren(anyIcon(on ? 'check' : 'bell', 15), el('span', '', `Tell me on ${next.weekday || ''}`));
      tell.setAttribute('aria-pressed', on ? 'true' : 'false');
      countdown.append(tell);
    }
  }

  function draw() {
    const supporter = store.supporter;
    const locked = store.lockedLook();
    looksRow.setSubtitle(problem || (locked
      ? `Your scenes and alerts show the app's own look for now: “${locked.name}” came with your membership and needs a valid supporter key (Settings › Supporter). It comes back by itself once you're a supporter again.`
      : supporter
        ? "Packs come as one .psrptpack file each. As a supporter you install the project's looks right here, and a new one comes every week; they work while you're a supporter."
        : "Packs come as one .psrptpack file each. The project's looks are 3 € each on Ko-fi, or 5 € together with their controller skin, and stay yours for good, installed here with the code from the e-mail; or every one while you're a supporter."));

    const storeList = store.store();
    const byId = {};
    for (const s of storeList) byId[s.id] = s;
    const next = store.next();
    const installed = store.installed();
    const chosenId = store.lookInUse();
    // The installed looks that are new this week and never chosen: first, newest first
    const fresh = installed.filter((l) => !l.locked && (byId[l.id] || {}).ribbon && l.id !== chosenId)
      .sort((a, b) => String(byId[b.id].from || '').localeCompare(String(byId[a.id].from || '')));
    const rest = installed.filter((l) => !fresh.some((f) => f.id === l.id));
    // One's own to install (a supporter's: every one sold; an earned one by its code); the rest is in the shop
    const missing = storeList.filter((l) => (!l.installed || l.update) && (l.owned || (store.supporter && !l.locked && !l.earned)));
    const own = { id: '', name: 'ControlTogether', author: "The app's own", previewUrl: '',
      colors: { ground: '#0c0a1d', accent: '#8c52ff', accent2: '#f0469b', ink: '#f3f1ff' } };
    const cards = [own, ...fresh].map((l) => lookCard(l, byId));
    // Next week's look, here when From the project shows nothing (a supporter who has every look)
    if (next && missing.length === 0) cards.push(teaserCard(next, { comesByItself: store.comesByItself() }));
    cards.push(...rest.map((l) => lookCard(l, byId)));
    if (!supporter) cards.push(moreLooks());
    installedFlow.replaceChildren(...cards);

    // The project's looks not here yet, or newer: newest first, next week's first
    const lookSkins = {};
    const ownedSkins = ownedSkinIds();
    for (const s of store.skins) {
      if (s.family === 'look' && s.look) lookSkins[s.look] = Object.assign({}, s, { owned: supporter || ownedSkins.includes(s.id) });
    }
    storeBox.hidden = !(missing.length > 0 || store.problem);
    storeHead.textContent = supporter ? 'From the project, included for you · newest first' : 'From the project · newest first';
    storeProblem.textContent = store.problem;
    storeProblem.hidden = !store.problem;
    const storeCards = [];
    if (next) storeCards.push(teaserCard(next, { comesByItself: store.comesByItself() }));
    storeCards.push(...missing.map((s) => storeCard(s, lookSkins)));
    storeFlow.replaceChildren(...storeCards);
    storeFlow.hidden = storeCards.length === 0 || missing.length === 0;

    byThemselvesRow.hidden = !supporter;
    byThemselvesRow.subtitle.textContent = byThemselvesLine(next, storeList);
    byThemselves.checked = autoInstall(values);
    countdown.hidden = !next;
    if (next) countdownBox(next);
  }

  h.bind(draw);
  g.draw = draw;
  return g;
}

/** The controller skins this device owns (the Controller skins page keeps them, js/skins.js). */
export function ownedSkinIds() {
  try {
    const v = JSON.parse((typeof localStorage !== 'undefined' && localStorage.getItem('ct.skins.owned')) || '[]');
    return Array.isArray(v) ? v.filter((x) => typeof x === 'string') : [];
  } catch (e) {
    return [];
  }
}
