// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Chat: the viewers' (js/live/chatwindow.js, the same as beside the game) and the room's own, each with its field.

import { appendWithLinks, button, el } from '../dom.js';
import { icon } from '../menu.js';
import { ChatWindow } from '../live/chatwindow.js';
import { rows, say } from './parts.js';

const SIZE = 'ct-companion-letters';

/** The viewers' chat, on the Chat page and beside the Live page on a wide screen. */
export function viewersChat(app) {
  const win = new ChatWindow({
    act: (what) => {
      const { do: press, ...rest } = what;
      app.do(`chat-${press}`, rest);
    },
    art: (name) => `../img/platforms/${name}.svg`,
    size: Number(app.kept.getItem(SIZE)) || 0,
    onSize: (n) => app.kept.setItem(SIZE, String(n)),
    copy: (text) => {
      if (navigator.clipboard) navigator.clipboard.writeText(text).then(() => app.toast('Copied'), () => {});
    },
  });
  return {
    root: win.root,
    draw() {
      const chat = app.get('chat');
      if (chat) win.show(Object.assign({}, chat, { messages: app.store.lines }));
    },
  };
}

/** The room's chat: the people who play and watch along. */
export function roomChat(app) {
  const root = el('div', 'c-roomchat');
  const list = el('div', 'c-lines');
  list.setAttribute('role', 'log');
  const empty = el('p', 'c-soft', 'Nobody in the room has written yet.');
  const form = el('form', 'c-write');
  const field = el('input');
  field.type = 'text';
  field.maxLength = 200;
  field.placeholder = 'Write to the room';
  field.setAttribute('aria-label', 'Write to the room');
  field.autocomplete = 'off';
  const send = button('c-button icon', '');
  send.type = 'submit';
  send.append(icon('send', 20));
  send.setAttribute('aria-label', 'Send');
  form.append(field, send);
  form.addEventListener('submit', (e) => {
    e.preventDefault();
    const text = field.value.trim();
    if (!text) return;
    app.do('say', { text }).then((error) => { if (!error) field.value = ''; });
  });
  root.append(list, empty, form);
  return {
    root,
    draw() {
      const lines = app.get('roomchat') || [];
      const end = list.scrollHeight - list.scrollTop - list.clientHeight < 40;
      rows(list, lines, (m) => String(m.seq), (m) => {
        const line = el('p', 'c-line');
        const who = el('b', '', m.name);
        const words = el('span');
        appendWithLinks(words, String(m.text || ''));
        line.append(who, words);
        return { root: line, words };
      }, (row, m) => {
        row.root.classList.toggle('mine', !!m.mine);
        if (m.gone) say(row.words, 'Message taken back');
      });
      empty.hidden = lines.length > 0;
      form.hidden = !app.can('say');
      if (end) list.scrollTop = list.scrollHeight;
    },
  };
}

export const chat = {
  id: 'chat',
  name: 'Chat',
  icon: 'chat',
  parts: ['chat', 'chat.lines', 'roomchat', 'app'],
  shown: (app) => !!app.get('chat') || !!app.get('roomchat'),

  make(app) {
    const root = el('div', 'c-page c-chat');
    const viewers = viewersChat(app);
    const room = roomChat(app);
    const pick = el('div', 'c-tabs');
    pick.setAttribute('role', 'tablist');
    let which = '';
    const tabs = [['viewers', 'Viewers'], ['room', 'Room']].map(([id, name]) => {
      const b = button('c-tab', name, () => {
        which = id;
        page.draw();
      });
      b.setAttribute('role', 'tab');
      pick.append(b);
      return [id, b];
    });
    root.append(pick, viewers.root, room.root);
    const page = {
      root,
      draw() {
        const both = !!app.get('chat') && !!app.get('roomchat');
        const now = both ? which || 'viewers' : app.get('chat') ? 'viewers' : 'room';
        pick.hidden = !both;
        for (const [id, b] of tabs) b.setAttribute('aria-selected', id === now ? 'true' : 'false');
        viewers.root.hidden = now !== 'viewers';
        room.root.hidden = now !== 'room';
        if (now === 'viewers') viewers.draw();
        else room.draw();
      },
    };
    return page;
  },
};
