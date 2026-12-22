// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The pieces the app's settings pages are made of (gui/src/qml/controls: SettingsGroup,
// SettingsRow, Toggle, Segmented, ValueSlider, PillButton, PopupCard), for the windows of
// this page that are one of the app's settings pages: the same sizes, colours and behaviour,
// so that whoever knows the app finds the same thing here.

import { button, el } from './dom.js';
import { icon } from './menu.js';

/** The small capital heading over a group. */
export const label = (text) => el('h3', 'set-label', text);

/** A group of settings: a heading and its rows on one card, a thin line between two rows. */
export function group(title, rows) {
  const g = el('section', 'set-group');
  if (title) g.append(label(title));
  const card = el('div', 'set-card');
  card.append(...rows);
  g.append(card);
  g.card = card;
  return g;
}

/**
 * One setting: what it is and what it does on the left, its control on the right; where the
 * row is too narrow for both, the control goes under the text.
 * @param {{title: string, subtitle?: string, sub?: boolean, textMin?: number, controls?: Node[], switch?: HTMLInputElement}} o
 *   sub: belongs to the row above (set in); switch: an on/off switch, which a click on the text flips too
 */
export function row(o) {
  const r = el(o.switch ? 'label' : 'div', 'set-row' + (o.sub ? ' sub' : ''));
  const text = el('span', 'set-text');
  if (o.textMin) text.style.setProperty('--text-min', o.textMin + 'px');
  r.title_ = el('b', '', o.title);
  r.subtitle = el('small', '', o.subtitle || '');
  r.subtitle.hidden = !o.subtitle;
  text.append(r.title_, r.subtitle);
  const controls = el('span', 'set-controls');
  controls.append(...(o.switch ? [o.switch] : o.controls || []));
  r.append(text, controls);
  /** Greyed out and out of reach, with the row it belongs to. */
  r.setEnabled = (on) => {
    r.classList.toggle('off', !on);
    r.inert = !on;
  };
  r.setSubtitle = (words) => {
    r.subtitle.textContent = words;
    r.subtitle.hidden = !words;
  };
  return r;
}

/** An on/off switch: purple when on. */
export function toggle(name, on, onChange) {
  const input = el('input', 'switch');
  input.type = 'checkbox';
  input.setAttribute('role', 'switch');
  input.setAttribute('aria-label', name);
  input.checked = !!on;
  input.addEventListener('change', () => onChange(input.checked));
  return input;
}

/** A few choices side by side, one of them chosen; the arrow keys go from one to the next. */
export function segmented(name, labels, chosen, onChoose) {
  const seg = el('span', 'set-seg');
  seg.setAttribute('role', 'radiogroup');
  seg.setAttribute('aria-label', name);
  const buttons = labels.map((text, index) => {
    const b = button('', text, () => onChoose(index));
    b.setAttribute('role', 'radio');
    b.addEventListener('keydown', (e) => {
      const to = e.key === 'ArrowLeft' ? index - 1 : e.key === 'ArrowRight' ? index + 1 : -1;
      if (to < 0 || to >= buttons.length) return;
      e.preventDefault();
      buttons[to].focus();
    });
    return b;
  });
  seg.append(...buttons);
  seg.set = (index) => buttons.forEach((b, i) => {
    b.classList.toggle('chosen', i === index);
    b.setAttribute('aria-checked', i === index ? 'true' : 'false');
  });
  seg.set(chosen);
  return seg;
}

/** A value on a line, with the number beside it. `format` writes the number. */
export function slider(name, { min, max, step, value, width = 230, valueWidth = 52, format }, onMove) {
  const wrap = el('span', 'set-slider');
  wrap.style.width = width + 'px';
  const input = el('input');
  input.type = 'range';
  input.min = String(min);
  input.max = String(max);
  input.step = String(step);
  input.value = String(value);
  input.setAttribute('aria-label', name);
  const shown = el('output', '', '');
  shown.style.width = valueWidth + 'px';
  const draw = () => {
    const v = Number(input.value);
    // How much of the line is behind the handle, for the colour on it
    const low = Number(input.min);
    input.style.setProperty('--at', ((v - low) / (Number(input.max) - low)) * 100 + '%');
    shown.textContent = format(v);
    input.setAttribute('aria-valuetext', shown.textContent);
  };
  input.addEventListener('input', () => {
    draw();
    onMove(Number(input.value));
  });
  wrap.append(input, shown);
  wrap.set = (v) => {
    input.value = String(v);
    draw();
  };
  wrap.setEnabled = (on) => {
    input.disabled = !on;
    wrap.classList.toggle('off', !on);
  };
  draw();
  return wrap;
}

/** A rounded button: "primary" starts something, "ghost" is everything else. */
export function pill(kind, text, iconName, onClick, { small = true, iconAfter = false } = {}) {
  const b = button(`pill ${kind}${small ? ' small' : ''}`, '', onClick);
  b.set = (newKind, newText, newIcon) => {
    b.className = `pill ${newKind}${small ? ' small' : ''}`;
    const parts = [];
    if (newIcon) parts.push(icon(newIcon, small ? 15 : 18));
    if (newText) parts.push(el('span', '', newText));
    b.replaceChildren(...(iconAfter ? parts.reverse() : parts));
  };
  b.set(kind, text, iconName);
  return b;
}

const ASK_ICONS = { question: 'help', info: 'info', warning: 'alert', danger: 'trash', done: 'check', neutral: 'help' };
const ASK_KINDS = Object.keys(ASK_ICONS);

/**
 * What a question shows, as the app's box (gui/src/qml/controls/ModalDialog.qml) would: its kind
 * and the badge's icon, the small line above the title, the paragraphs, and the answers named by
 * what they do (the first red where it can't be undone). `dismiss`: the ×, Escape and Circle are
 * an answer of their own (nothing happens), not the second answer, as the app's cancelWith "close".
 * @param {string} title
 * @param {string} text paragraphs apart by a blank line
 * @param {{kind?: string, kicker?: string, icon?: string, yes?: string, no?: string, danger?: boolean,
 *   size?: 'small'|'medium'|'wide', focus?: 'yes'|'no', dismiss?: boolean}} [o]
 */
export function askShape(title, text, o = {}) {
  const kind = ASK_KINDS.includes(o.kind) ? o.kind : 'question';
  const paragraphs = String(text || '').split(/\n\s*\n/).map((t) => t.trim()).filter((t) => t.length > 0);
  const length = paragraphs.join(' ').length;
  return {
    kind,
    icon: o.icon || ASK_ICONS[kind],
    kicker: o.kicker || '',
    title: String(title || ''),
    paragraphs,
    // As the app's ConfirmDialog: long texts wide, a title alone small
    size: o.size || (length > 260 ? 'wide' : length > 0 ? 'medium' : 'small'),
    yes: o.yes || 'Continue',
    no: o.no || 'Cancel',
    danger: o.danger !== undefined ? !!o.danger : kind === 'danger',
    focus: o.focus === 'no' ? 'no' : 'yes',
    dismiss: !!o.dismiss,
  };
}

/**
 * A question in front of everything, in the app's card: a badge for its kind, the small line
 * above the title, a × (as Cancel), and the answers named by what they do. Escape cancels; a
 * click beside the card does nothing. Resolves to true for the first answer, false for the
 * second, and with `dismiss` null for the ×, Escape and Circle (else false).
 * @param {string} title
 * @param {string} text
 * @param {Parameters<typeof askShape>[2]} [o]
 */
export function ask(title, text, o = {}) {
  const shape = askShape(title, text, o);
  return new Promise((resolve) => {
    const d = el('dialog', `dialog modal-card k-${shape.kind} s-${shape.size}`);
    const id = 'modal-' + Math.random().toString(36).slice(2, 10);
    d.setAttribute('aria-labelledby', id + '-t');
    if (shape.paragraphs.length) d.setAttribute('aria-describedby', id + '-b');

    const badge = el('div', `modal-badge ${shape.kind}`);
    badge.append(icon(shape.icon, 22));
    const titles = el('div', 'modal-titles');
    if (shape.kicker) titles.append(el('div', 'modal-kicker', shape.kicker));
    const h = el('h2', '', shape.title);
    h.id = id + '-t';
    titles.append(h);
    const x = button('modal-x', '', () => d.close(shape.dismiss ? 'dismiss' : 'no'));
    x.setAttribute('aria-label', 'Close');
    x.append(icon('close', 14));
    const head = el('div', 'modal-head');
    head.append(badge, titles, x);

    const body = el('div', 'modal-body');
    body.id = id + '-b';
    body.append(...shape.paragraphs.map((t) => el('p', '', t)));

    const no = button('modal-btn secondary', shape.no, () => d.close('no'));
    const yes = button(`modal-btn ${shape.danger ? 'danger' : 'primary'}`, shape.yes, () => d.close('yes'));
    const foot = el('div', 'modal-foot');
    foot.append(no, yes);

    d.append(head);
    if (shape.paragraphs.length) d.append(body);
    d.append(foot);
    d.addEventListener('close', () => {
      d.remove();
      resolve(d.returnValue === 'yes' ? true : d.returnValue === 'no' || !shape.dismiss ? false : null);
    });
    // Its own keys: Escape cancels, nothing behind it gets them
    d.addEventListener('keydown', (e) => e.stopPropagation());
    document.body.append(d);
    d.showModal();
    (shape.focus === 'no' ? no : yes).focus();
  });
}

/** A small menu under a button: `entries` are [text, onClick]. Closes on a choice, a click elsewhere or Escape. */
export function menuUnder(anchor, entries) {
  const m = el('div', 'set-menu');
  m.setAttribute('role', 'menu');
  const close = () => {
    m.remove();
    document.removeEventListener('pointerdown', outside, true);
    document.removeEventListener('keydown', keys, true);
    anchor.setAttribute('aria-expanded', 'false');
  };
  const outside = (e) => {
    if (!m.contains(e.target)) close();
  };
  const items = entries.map(([text, onClick]) => {
    const b = button('', text, () => {
      close();
      onClick();
    });
    b.setAttribute('role', 'menuitem');
    return b;
  });
  const keys = (e) => {
    if (e.key === 'Escape') {
      e.preventDefault();
      e.stopPropagation();
      close();
      anchor.focus();
    } else if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
      e.preventDefault();
      const at = items.indexOf(document.activeElement);
      items[(at + (e.key === 'ArrowDown' ? 1 : items.length - 1)) % items.length].focus();
    }
  };
  m.append(...items);
  anchor.after(m);
  anchor.setAttribute('aria-expanded', 'true');
  document.addEventListener('pointerdown', outside, true);
  document.addEventListener('keydown', keys, true);
  items[0].focus();
  return close;
}

/**
 * The question when a guest leaves where the host lets it put the console to rest, in the app's
 * words (SessionStopDialog.qml). From 0.8.1 a host lets only the last one out decide; an older
 * host lets everybody, and then rest mode ends it for the others still there.
 * @param {string} hostName
 * @param {boolean} alone no other guest is in the room
 * @returns {{title: string, text: string, o: Parameters<typeof askShape>[2]}}
 */
export function restQuestion(hostName, alone) {
  const host = String(hostName || '').trim();
  const whose = host ? `${host}’s` : 'the host’s';
  return {
    title: `Put ${whose} console into rest mode?`,
    text: alone ? `You’re the last one here. Rest mode ends the session for ${host || 'the host'} too.`
      : 'That ends the session for everybody in the room. Just leave, and the others play on without you.',
    o: {
      kind: alone ? 'question' : 'warning',
      icon: 'moon',
      kicker: host ? `Leaving ${host}’s room` : 'Leaving the room',
      yes: 'Rest mode',
      no: alone ? 'Leave it on' : 'Just leave',
      danger: !alone,
      dismiss: true,
    },
  };
}
