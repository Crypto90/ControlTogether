// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The viewers' chat for the streamer's own eyes (docs/live-streaming.md, "One chat for every platform"), as the
// desktop's window (gui/src/qml/StreamChatWindow.qml): every message with the sign of its platform, one platform or
// all, the last gift on top so that none is missed, and for a chosen message: big on the stream, hidden there, the
// queue's link to that viewer, copied. Only the drawing and the presses; where the chat is read, and what a press
// does, is the page's that holds it (chatapp.js in the apps).

import { button, el } from '../dom.js';
import { icon } from '../menu.js';

const NAMES = { twitch: 'Twitch', youtube: 'YouTube', tiktok: 'TikTok' };
const BADGES = { sub: 'star', bits: 'gem', mod: 'mod', vip: 'vip', broadcaster: 'broadcaster' };
const MARKED = ['follow', 'sub', 'gift', 'paid', 'raid'];
const SIZES = ['A', 'A+', 'A++'];

export class ChatWindow {
  /**
   * @param {{act: function(object): void, art: function(string): string, size: number, onSize: function(number): void,
   *   copy: function(string): void}} o
   *   act: {do: 'big', key} ('' takes it away), {do: 'hide', key, on}, {do: 'send', text}, {do: 'test'};
   *   art: the address of a sign or a badge ("from-twitch", "star")
   */
  constructor(o) {
    this.o = o;
    this.from = 'all';
    this.size = Math.max(0, Math.min(2, Number(o.size) || 0));
    this.chosen = '';
    this.now = { messages: [], counts: {}, big: '', platforms: [], link: '' };
    this.lines = new Map();

    this.root = el('section', 'chatwin');
    this.filters = el('div', 'chatwin-filters');
    this.filters.setAttribute('role', 'radiogroup');
    this.filters.setAttribute('aria-label', 'Whose chat');
    this.filterOf = {};
    for (const which of ['all', 'twitch', 'youtube', 'tiktok']) {
      const b = button('chatwin-filter', '', () => {
        this.from = which;
        this.draw();
        this.toEnd();
      });
      b.setAttribute('role', 'radio');
      b.setAttribute('aria-label', which === 'all' ? 'Every chat' : NAMES[which]);
      b.append(which === 'all' ? el('b', '', 'All') : this.sign(`from-${which}`), el('span', 'n', '0'));
      this.filterOf[which] = b;
      this.filters.append(b);
    }
    this.letters = button('chatwin-size', SIZES[this.size], () => {
      this.size = (this.size + 1) % 3;
      o.onSize(this.size);
      const end = this.atEnd();
      this.sized();
      if (end) this.toEnd();
    });
    this.letters.setAttribute('aria-label', 'Size of the letters');
    this.filters.append(this.letters);

    this.gift = el('div', 'chatwin-gift');
    this.gift.hidden = true;

    this.list = el('div', 'chatwin-list');
    this.list.setAttribute('role', 'list');
    this.list.setAttribute('aria-label', 'Messages');
    this.empty = el('div', 'chatwin-empty');
    this.emptyText = el('p');
    this.empty.append(icon('chat', 30), this.emptyText, button('chatwin-pill', 'Try it with test messages', () => o.act({ do: 'test' })));
    this.newest = button('chatwin-pill light chatwin-newest', 'Newest', () => this.toEnd());
    const middle = el('div', 'chatwin-middle');
    middle.append(this.list, this.empty, this.newest);
    this.list.addEventListener('scroll', () => { this.newest.hidden = this.atEnd(); }, { passive: true });

    this.bar = el('div', 'chatwin-chosen');
    this.bar.hidden = true;
    this.problem = el('p', 'chatwin-problem');
    this.problem.setAttribute('role', 'status');
    this.problem.hidden = true;

    this.field = el('input', 'chatwin-field');
    this.field.type = 'text';
    this.field.maxLength = 500;
    this.field.autocomplete = 'off';
    this.field.enterKeyHint = 'send';
    this.sendButton = button('chatwin-send', '', () => this.send());
    this.sendButton.setAttribute('aria-label', 'Send');
    this.sendButton.append(icon('send', 20));
    this.field.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' && !e.isComposing) this.send();
    });
    this.field.addEventListener('input', () => this.writable());
    const write = el('div', 'chatwin-write');
    write.append(this.field, this.sendButton);

    this.root.append(this.filters, this.gift, middle, this.bar, this.problem, write);
    this.sized();
    this.draw();
  }

  sign(name) {
    const i = el('img');
    i.src = this.o.art(name);
    i.alt = '';
    return i;
  }

  sized() {
    this.letters.textContent = SIZES[this.size];
    this.root.dataset.size = String(this.size);
  }

  atEnd() {
    return this.list.scrollHeight - this.list.scrollTop - this.list.clientHeight < 30;
  }

  toEnd() {
    this.list.scrollTop = this.list.scrollHeight;
    this.newest.hidden = true;
  }

  /** {messages, counts, big (its key), platforms: [{id, name, state, line, writes}], link (the queue's, '' while off)} */
  show(now) {
    this.now = Object.assign({ messages: [], counts: {}, big: '', platforms: [], link: '' }, now);
    this.draw();
  }

  draw() {
    const { messages, counts, big, platforms } = this.now;
    for (const which of Object.keys(this.filterOf)) {
      const b = this.filterOf[which];
      b.querySelector('.n').textContent = String(counts[which] || 0);
      b.setAttribute('aria-checked', which === this.from ? 'true' : 'false');
      b.classList.toggle('chosen', which === this.from);
      // YouTube and TikTok only where something comes from them, Twitch as soon as it is connected
      b.hidden = which !== 'all' && !counts[which] && !platforms.some((p) => p.id === which) && which !== this.from;
    }

    const end = this.atEnd();
    const shown = this.from === 'all' ? messages : messages.filter((m) => m.from === this.from);
    const keys = new Set(shown.map((m) => m.key));
    for (const [key, line] of this.lines) {
      if (keys.has(key)) continue;
      line.remove();
      this.lines.delete(key);
    }
    // They only ever come at the end; a filter taken away brings older ones back in between
    let before = this.list.firstElementChild;
    for (const m of shown) {
      let line = this.lines.get(m.key);
      if (!line) {
        line = this.line(m);
        this.lines.set(m.key, line);
      }
      if (line === before) before = before.nextElementSibling;
      else this.list.insertBefore(line, before);
      line.classList.toggle('off', !!m.hidden);
      line.classList.toggle('big', m.key === big);
      line.classList.toggle('picked', m.key === this.chosen);
      line.setAttribute('aria-pressed', m.key === this.chosen ? 'true' : 'false');
    }
    if (end) this.toEnd();
    else this.newest.hidden = shown.length === 0;

    this.empty.hidden = shown.length > 0;
    this.emptyText.textContent = platforms.some((p) => p.state === 'on') ? 'Nobody has written yet. What your viewers write shows here.'
      : 'No chat is connected yet. Settings › Chat shows how each one comes in.';

    const gifts = messages.filter((m) => m.kind === 'gift' || m.kind === 'paid' || m.kind === 'sub');
    const last = gifts[gifts.length - 1];
    this.gift.hidden = !last;
    if (last && this.giftKey !== last.key) {
      this.gift.className = `chatwin-gift is-${last.kind}`;
      this.gift.replaceChildren(icon('gift', 18), el('span', '', `${last.name} ${last.what}`), this.sign(`from-${last.from}`));
    }
    this.giftKey = last ? last.key : '';
    this.drawChosen();
    this.writable();
  }

  line(m) {
    const marked = MARKED.includes(m.kind);
    const line = button(`chatwin-line${marked ? ` marked is-${m.kind}` : ''}`, '', () => {
      this.chosen = this.chosen === m.key ? '' : m.key;
      this.draw();
    });
    line.setAttribute('aria-label', `${NAMES[m.from] || ''}, ${m.name}: ${marked ? `${m.what} ` : ''}${m.text}`);
    const words = el('span', 'words');
    const name = el('b', '', m.name);
    if (/^#[0-9A-Fa-f]{6}$/.test(m.color || '')) name.style.color = m.color;
    words.append(name);
    if (marked) words.append(el('span', 'what', m.what), document.createTextNode(m.text ? `: ${m.text}` : ''));
    else words.append(document.createTextNode(m.text));
    line.append(this.sign(`from-${m.from}`), ...(m.badges || []).filter((b) => BADGES[b]).map((b) => this.sign(BADGES[b])), words);
    return line;
  }

  drawChosen() {
    const m = this.now.messages.find((x) => x.key === this.chosen) || null;
    if (!m) this.chosen = '';
    this.bar.hidden = !m;
    const key = m ? JSON.stringify([m.key, m.hidden, this.now.big === m.key, this.now.link, this.now.platforms]) : '';
    if (key === this.barKey) return;
    this.barKey = key;
    this.root.classList.toggle('choosing', !!m);
    if (!m) return;
    const there = this.now.big === m.key;
    const pill = (kind, name, text, onClick) => {
      const b = button(`chatwin-pill ${kind}`, '', onClick);
      b.append(icon(name, 16), el('span', '', text));
      return b;
    };
    const show = pill('primary', 'monitor', there ? 'Take it off the stream' : 'Show big', () => this.o.act({ do: 'big', key: there ? '' : m.key }));
    show.disabled = !there && !!m.hidden;
    const pills = [show, pill('', m.hidden ? 'eye' : 'block', m.hidden ? 'Show again' : 'Hide on the stream',
      () => this.o.act({ do: 'hide', key: m.key, on: !m.hidden }))];
    // The queue lets nobody in who has not opened its page: the link is what the viewer needs
    if (this.now.link && this.now.platforms.some((p) => p.id === m.from && p.writes)) {
      pills.push(pill('', 'people', 'Send the queue\'s link', () => {
        this.o.act({ do: 'send', text: `@${m.login || m.name} Play with us, get in line here: ${this.now.link}` });
        this.drop();
      }));
    }
    pills.push(pill('', 'copy', 'Copy', () => {
      this.o.copy(m.text || m.what);
      this.drop();
    }));
    const row = el('div', 'pills');
    row.append(...pills);
    this.bar.replaceChildren(el('b', '', `${m.name} on ${NAMES[m.from]}`), row);
    // The bar takes room from the list: the message it is about stays in sight
    const line = this.lines.get(m.key);
    if (line && line.scrollIntoView) line.scrollIntoView({ block: 'nearest' });
  }

  drop() {
    this.chosen = '';
    this.draw();
  }

  writable() {
    const to = this.now.platforms.filter((p) => p.writes).map((p) => p.name);
    this.field.disabled = to.length === 0;
    this.field.placeholder = to.length ? `Write to ${to.join(' and ')}` : 'Writing works on Twitch, once you are logged in there';
    this.field.setAttribute('aria-label', this.field.placeholder);
    this.sendButton.disabled = to.length === 0 || !this.field.value.trim();
  }

  send() {
    const text = this.field.value.trim();
    if (!text || this.field.disabled) return;
    this.o.act({ do: 'send', text });
    this.field.value = '';
    this.writable();
  }

  /** What went wrong with writing, '' for nothing. */
  setProblem(text) {
    this.problem.textContent = text || '';
    this.problem.hidden = !text;
  }
}
