// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The viewers' chat beside the game (web/js/live/chatwindow.js) with a stand-in for the page's elements: whose messages
// show and in which order, what can be done with a chosen one, and where writing goes.

import assert from 'node:assert/strict';
import test from 'node:test';

class Element {
  constructor(tag) {
    this.tagName = tag.toUpperCase();
    this.children = [];
    this.parent = null;
    this.style = { setProperty() {} };
    this.dataset = {};
    this.attributes = {};
    this.listeners = {};
    this.names = new Set();
    this.words = '';
    this.value = '';
    this.scrollHeight = this.scrollTop = this.clientHeight = 0;
    this.classList = {
      add: (...n) => n.forEach((x) => this.names.add(x)), remove: (...n) => n.forEach((x) => this.names.delete(x)),
      contains: (n) => this.names.has(n), toggle: (n, on) => { if (on === undefined ? !this.names.has(n) : on) this.names.add(n); else this.names.delete(n); },
    };
  }
  get className() { return [...this.names].join(' '); }
  set className(v) { this.names = new Set(String(v).split(' ').filter(Boolean)); }
  get textContent() { return this.words + this.children.map((c) => c.textContent).join(''); }
  set textContent(v) { this.children = []; this.words = String(v); }
  get firstElementChild() { return this.children[0] || null; }
  get nextElementSibling() { const all = this.parent ? this.parent.children : []; return all[all.indexOf(this) + 1] || null; }
  setAttribute(k, v) { this.attributes[k] = String(v); }
  getAttribute(k) { return k in this.attributes ? this.attributes[k] : null; }
  removeAttribute(k) { delete this.attributes[k]; }
  addEventListener(type, f) { (this.listeners[type] ??= []).push(f); }
  fire(type, e = {}) { (this.listeners[type] || []).forEach((f) => f({ preventDefault() {}, stopPropagation() {}, target: this, ...e })); }
  click() { if (!this.disabled) this.fire('click'); }
  insertBefore(c, before) {
    c.remove();
    const at = before ? this.children.indexOf(before) : -1;
    if (at < 0) this.children.push(c); else this.children.splice(at, 0, c);
    c.parent = this;
    return c;
  }
  append(...all) { all.forEach((c) => this.insertBefore(typeof c === 'string' ? Object.assign(new Element('#text'), { words: c }) : c, null)); }
  appendChild(c) { return this.insertBefore(c, null); }
  replaceChildren(...all) { this.children = []; this.append(...all); }
  remove() { if (this.parent) this.parent.children.splice(this.parent.children.indexOf(this), 1); this.parent = null; }
  all() { return this.children.flatMap((c) => [c, ...c.all()]); }
  querySelector(s) { return this.all().find((e) => e.names.has(s.slice(1))) || null; }
}
globalThis.document = {
  createElement: (t) => new Element(t), createElementNS: (_, t) => new Element(t), createTextNode: (t) => Object.assign(new Element('#text'), { words: t }),
  querySelector: () => null, querySelectorAll: () => [], addEventListener() {}, documentElement: new Element('html'),
};
globalThis.window ??= { addEventListener() {}, matchMedia: () => ({ matches: false, addEventListener() {} }) };
const { ChatWindow } = await import('../../web/js/live/chatwindow.js');

const message = (key, from, name, text, more = {}) => ({ key, from, name, login: name.toLowerCase(), text, kind: 'say', what: '', badges: [], color: '', ...more });
const all = [
  message('t1', 'twitch', 'Luna', 'hello', { badges: ['sub', 'unheard of'], color: '#FFB545' }),
  message('k1', 'tiktok', 'kiki', 'nice'),
  message('k2', 'tiktok', 'sam', '', { kind: 'gift', what: 'sent a Rose x5' }),
  message('y1', 'youtube', 'Theo', 'who is player two?', { color: 'url(x)' }),
];
const counts = { all: 4, twitch: 1, tiktok: 2, youtube: 1 };
const twitch = { id: 'twitch', name: 'Twitch', state: 'on', line: 'mika_tv', writes: true };

function open(now) {
  const asked = [], copied = [], sizes = [];
  const win = new ChatWindow({ act: (w) => asked.push(w), art: (n) => `/twitch/${n}.svg`, size: 1, onSize: (n) => sizes.push(n), copy: (t) => copied.push(t) });
  if (now) win.show(now);
  const find = (name) => win.root.all().filter((e) => e.names.has(name));
  return { win, asked, copied, sizes, find, names: () => find('chatwin-line').map((l) => l.querySelector('.words').children[0].textContent),
    pill: (text) => win.bar.all().find((e) => e.names.has('chatwin-pill') && e.textContent === text) };
}

test('nobody wrote yet: it says so, and offers test messages', () => {
  const { win, asked, find } = open();
  assert.match(win.emptyText.textContent, /^No chat is connected yet/);
  assert.equal(win.empty.hidden, false);
  assert.equal(win.field.disabled, true);
  assert.equal(win.field.placeholder, 'Log in to Twitch to write here');
  assert.deepEqual(find('chatwin-filter').map((b) => b.hidden), [false, true, true, true], 'only All');
  win.show({ platforms: [twitch] });
  assert.match(win.emptyText.textContent, /^Nobody has written yet/);
  assert.deepEqual(find('chatwin-filter').map((b) => b.hidden), [false, false, true, true], 'Twitch as soon as it is connected');
  win.empty.all().find((e) => e.names.has('chatwin-pill')).click();
  assert.deepEqual(asked, [{ do: 'test' }]);
});

test('every message with the sign of its platform; one platform alone, and all of them back in their order', () => {
  const { win, find, names } = open({ messages: all, counts, platforms: [twitch] });
  assert.deepEqual(names(), ['Luna', 'kiki', 'sam', 'Theo']);
  const [luna, , sam, theo] = find('chatwin-line');
  assert.deepEqual(luna.all().filter((e) => e.tagName === 'IMG').map((i) => i.src), ['/twitch/from-twitch.svg', '/twitch/star.svg'], 'a badge it does not know is left out');
  assert.equal(luna.querySelector('.words').children[0].style.color, '#FFB545');
  assert.equal(theo.querySelector('.words').children[0].style.color, undefined, 'only a plain colour');
  assert.ok(sam.names.has('marked') && sam.names.has('is-gift'));
  assert.equal(sam.getAttribute('aria-label'), 'TikTok, sam: sent a Rose x5 ');
  assert.equal(win.gift.hidden, false);
  assert.match(win.gift.textContent, /sam sent a Rose x5/);
  const filter = (n) => find('chatwin-filter')[n].click();
  filter(3);
  assert.deepEqual(names(), ['kiki', 'sam']);
  win.show({ messages: [...all, message('t2', 'twitch', 'Ben', 'left')], counts, platforms: [twitch] });
  filter(0);
  assert.deepEqual(names(), ['Luna', 'kiki', 'sam', 'Theo', 'Ben']);
});

test('a chosen message: big, hidden, the queue\'s link, copied', () => {
  const now = { messages: all, counts, platforms: [twitch], big: '', link: 'https://play.example/mika' };
  const { win, asked, copied, find, pill } = open(now);
  const line = (n) => find('chatwin-line')[n];
  line(0).click();
  assert.equal(win.bar.hidden, false);
  assert.match(win.bar.textContent, /^Luna on Twitch/);
  pill('Show big').click();
  win.show({ ...now, big: 't1' });
  assert.ok(line(0).names.has('big'));
  pill('Take it off the stream').click();
  pill('Hide on the stream').click();
  assert.deepEqual(asked, [{ do: 'big', key: 't1' }, { do: 'big', key: '' }, { do: 'hide', key: 't1', on: true }]);
  win.show({ ...now, messages: [{ ...all[0], hidden: true }, ...all.slice(1)] });
  assert.ok(line(0).names.has('off'));
  assert.equal(pill('Show big').disabled, true, 'a hidden one is not shown big');
  pill('Show again').click();
  assert.deepEqual(asked.pop(), { do: 'hide', key: 't1', on: false });
  pill('Send the queue\'s link').click();
  assert.deepEqual(asked.pop(), { do: 'send', text: '@luna Play with us, get in line here: https://play.example/mika' });
  assert.equal(win.bar.hidden, true, 'done: nothing is chosen any more');
  line(2).click();
  assert.equal(pill('Send the queue\'s link'), undefined, 'nothing is written to TikTok');
  pill('Copy').click();
  assert.deepEqual(copied, ['sent a Rose x5']);
  line(1).click();
  win.show({ ...now, messages: all.slice(2) });
  assert.equal(win.bar.hidden, true, 'gone from the list: not chosen any more');
});

test('writing goes where it can go; what went wrong is said', () => {
  const { win, asked, sizes } = open({ messages: all, counts, platforms: [twitch] });
  assert.equal(win.field.placeholder, 'Write to Twitch');
  assert.equal(win.sendButton.disabled, true);
  win.field.value = '  hi all ';
  win.field.fire('input');
  assert.equal(win.sendButton.disabled, false);
  win.field.fire('keydown', { key: 'Enter', isComposing: true });
  assert.equal(asked.length, 0, 'Enter chooses a word there');
  win.field.fire('keydown', { key: 'Enter' });
  assert.deepEqual(asked, [{ do: 'send', text: 'hi all' }]);
  assert.equal(win.field.value, '');
  win.setProblem('Twitch did not take it.');
  assert.equal(win.problem.hidden, false);
  win.setProblem('');
  assert.equal(win.problem.hidden, true);
  assert.equal(win.root.dataset.size, '1');
  win.letters.click();
  win.letters.click();
  assert.deepEqual(sizes, [2, 0]);
});
