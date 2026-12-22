// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The friends panel (web/js/friends/panel.js) with a stand-in for the page's elements and for the friends: what is
// being written belongs to its chat. It waits there while another chat is open, never goes to somebody else, and is
// gone once it is sent. The same as the app's (gui/src/qml/FriendsPanel.qml, test/qml/tst_chatdrafts.qml).
// And what Start new says when the browser does not open what the friends are in.

import assert from 'node:assert/strict';
import test from 'node:test';

class Element {
  constructor(tag) {
    this.tagName = tag.toUpperCase();
    this.children = [];
    this.parentElement = null;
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
  setAttribute(k, v) { this.attributes[k] = String(v); }
  getAttribute(k) { return k in this.attributes ? this.attributes[k] : null; }
  removeAttribute(k) { delete this.attributes[k]; }
  addEventListener(type, f) { (this.listeners[type] ??= []).push(f); }
  removeEventListener() {}
  fire(type, e = {}) { (this.listeners[type] || []).forEach((f) => f({ preventDefault() {}, stopPropagation() {}, target: this, ...e })); }
  focus() { document.activeElement = this; }
  showModal() {}
  close(value) { this.returnValue = value; this.fire('close'); }
  get lastElementChild() { return this.children.at(-1) || null; }
  insertBefore(c, before) {
    c.remove();
    const at = before ? this.children.indexOf(before) : -1;
    if (at < 0) this.children.push(c); else this.children.splice(at, 0, c);
    c.parentElement = this;
    return c;
  }
  append(...all) { all.forEach((c) => this.insertBefore(typeof c === 'string' ? Object.assign(new Element('#text'), { words: c }) : c, null)); }
  prepend(c) { this.insertBefore(c, this.children[0]); }
  appendChild(c) { return this.insertBefore(c, null); }
  replaceChildren(...all) { this.children = []; this.append(...all); }
  remove() { if (this.parentElement) this.parentElement.children.splice(this.parentElement.children.indexOf(this), 1); this.parentElement = null; }
  all() { return this.children.flatMap((c) => [c, ...c.all()]); }
  contains(e) { return e === this || this.all().includes(e); }
  closest() { return null; }
  querySelector(s) { return this.all().find((e) => e.names.has(s.slice(1))) || null; }
  querySelectorAll() { return []; }
  getContext() { return null; }
}
globalThis.document = {
  createElement: (t) => new Element(t), createElementNS: (_, t) => new Element(t), createTextNode: (t) => Object.assign(new Element('#text'), { words: t }),
  querySelector: () => null, querySelectorAll: () => [], getElementById: () => null, addEventListener() {}, removeEventListener() {},
  documentElement: new Element('html'), body: new Element('body'), activeElement: null, visibilityState: 'visible',
};
globalThis.window ??= { addEventListener() {}, matchMedia: () => ({ matches: false, addEventListener() {} }) };
globalThis.location ??= { hostname: 'localhost', search: '', hash: '', href: 'http://localhost/', origin: 'http://localhost', protocol: 'http:' };
const { FriendsPanel } = await import('../../web/js/friends/panel.js');

/** The panel open, with two friends and what one sent; nothing leaves this file. */
function opened() {
  const panel = new FriendsPanel({ fetch: async () => { throw new Error('no network in this test'); } });
  const sent = [];
  const messages = { nova: [{ id: 'm1', from: 'nova', name: 'Nova', text: 'Tonight?', at: Date.now() }], ravi: [] };
  Object.defineProperties(panel.fr, {
    enabled: { value: true },
    friends: { value: [{ fp: 'nova', name: 'Nova', state: 'online' }, { fp: 'ravi', name: 'Ravi', state: 'online' }] },
    messages: { value: (chat) => messages[chat] || [] },
    readers: { value: () => [] },
    group: { value: () => null },
    markRead: { value: () => {} },
    send: { value: (chat, text, reply) => sent.push([chat, text, reply]) },
  });
  panel.isOpen = true;
  const field = panel.messageInput;
  return { panel, sent, messages, field, reply: () => panel.chatInput.reply,
    type: (text) => { field.value = text; field.fire('input'); }, press: () => panel.chatInput.form.fire('submit') };
}

test('what was begun for one friend is not there for the next, and waits in its own chat', () => {
  const { panel, sent, field, type, press } = opened();
  panel.openChat('nova');
  type('secret for Nova');
  panel.openChat('ravi');
  assert.equal(field.value, '');
  press();
  assert.deepEqual(sent, [], 'nothing went to Ravi');
  type('hi Ravi');
  panel.openChat('nova');
  assert.equal(field.value, 'secret for Nova');
  assert.equal(panel.chatInput.sendButton.disabled, false);
  press();
  assert.deepEqual(sent, [['nova', 'secret for Nova', '']]);
  panel.openChat('ravi');
  assert.equal(field.value, 'hi Ravi');
  press();
  panel.openChat('nova');
  assert.equal(field.value, '', 'gone once sent');
  panel.openChat('ravi');
  assert.equal(field.value, '');
  assert.equal(sent.length, 2);
});

test('the message being answered stays with its chat, unless it has gone', () => {
  const { panel, sent, messages, type, press, reply } = opened();
  panel.openChat('nova');
  panel.chatInput.setReply({ id: 'm1', name: 'Nova', text: 'Tonight?' });
  type('yes');
  panel.openChat('ravi');
  assert.equal(reply(), null);
  type('for Ravi');
  press();
  panel.openChat('nova');
  assert.equal(reply().id, 'm1');
  press();
  assert.deepEqual(sent, [['ravi', 'for Ravi', ''], ['nova', 'yes', 'm1']]);
  panel.chatInput.setReply({ id: 'm1', name: 'Nova', text: 'Tonight?' });
  panel.openChat('ravi');
  messages.nova = [];
  panel.openChat('nova');
  assert.equal(reply(), null);
});

test('over the lists and by a notification: the same', async () => {
  const { panel, field, type } = opened();
  panel.openChat('nova');
  type('half a sen');
  panel.chat = '';
  panel.render();
  panel.started = Promise.resolve();
  panel.fr.refresh = () => {};
  await panel.show('ravi');
  assert.equal(field.value, '');
  await panel.show('nova');
  assert.equal(field.value, 'half a sen');
});

test('friends that can neither be read nor put aside: what helps, by where the panel is', async (t) => {
  // As a browser whose store for the page is damaged answers every time
  globalThis.indexedDB = { open: () => {
    const request = { error: new Error('Internal error opening backing store for indexedDB.open.') };
    setImmediate(() => request.onerror());
    return request;
  } };
  t.after(() => delete globalThis.indexedDB);
  const said = async (app) => {
    const panel = new FriendsPanel({ fetch: async () => { throw new Error('no network in this test'); }, app });
    await panel.start();
    assert.equal(panel.fr.unreadable, true);
    const answer = async (label) => {
      let asked;
      let found;
      for (let i = 0; i < 50 && !found; i++) {
        await new Promise((resolve) => setTimeout(resolve, 5));
        asked = document.body.children.at(-1);
        found = asked.all().find((e) => e.tagName === 'BUTTON' && e.textContent === label);
      }
      const words = asked.textContent;
      found.fire('click');
      return words;
    };
    const done = panel.askStartNew();
    await answer('Start new');
    const words = await answer('OK');
    await done;
    assert.ok(panel.fr.unreadable && !panel.fr.enabled, 'nothing was changed');
    assert.match(words, /Nothing was changed.*free space.*backup file or another device/s);
    return words;
  };
  const page = await said(undefined);
  assert.match(page, /browser's settings, localhost among the cookies and site data/);
  assert.doesNotMatch(page, /the app|consoles/);
  const android = await said('android');
  assert.match(android, /Clear storage or Clear data/);
  assert.match(android, /goes with it: consoles, settings, purchases/);
  const ios = await said('ios');
  assert.match(ios, /Delete App; Offload App keeps the data/);
  assert.doesNotMatch(android + ios, /browser/);
});
