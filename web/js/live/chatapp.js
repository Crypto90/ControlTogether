// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// livechat.html: the viewers' chat beside the game in the phone, tablet and TV apps, while live (chatwindow.js draws
// it). The chat itself is the stream page's (lead.js): the app carries it here and the presses back (bridge.js).

import { on, post } from './bridge.js';
import { ChatWindow } from './chatwindow.js';
import { LiveSettings } from './store.js';
import { icon } from '../menu.js';
import { moveIn } from '../padnav.js';

const settings = new LiveSettings();
let win = null;
let waiting = null;

function make() {
  win = new ChatWindow({
    act: (what) => post(Object.assign({ type: 'chat-do' }, what)),
    art: (name) => `/twitch/${name}.svg`,
    size: Number(settings.get('chat/size')) || 0,
    onSize: (n) => settings.set('chat/size', String(n)),
    copy: (text) => post({ type: 'copy', text }),
  });
  document.getElementById('chat').replaceChildren(win.root);
  // While something is written here, a keyboard and a controller belong to it, not to the game (the app holds them)
  const typing = (yes) => post({ type: 'chat-typing', on: yes });
  win.root.addEventListener('focusin', (e) => { if (e.target.tagName === 'INPUT') typing(true); });
  win.root.addEventListener('focusout', (e) => { if (e.target.tagName === 'INPUT') typing(false); });
  if (waiting) win.show(waiting);
  win.toEnd();
}

on('settings', (all) => {
  settings.load(all);
  if (!win) make();
});
let voiceProblem = '';
on('chatNow', (now) => {
  waiting = now;
  // This device cannot read out loud
  if (win && (now.voice || '') !== voiceProblem) {
    voiceProblem = now.voice || '';
    win.setProblem(voiceProblem);
  }
  if (win) win.show(now);
});
on('chatSent', (problem) => {
  if (win) win.setProblem(String(problem || ''));
});

for (const [id, name, type] of [['settings', 'sliders', 'chat-settings'], ['close', 'close', 'close']]) {
  const b = document.getElementById(id);
  b.append(icon(name, 20));
  b.addEventListener('click', () => post({ type }));
}

// A TV's remote and a controller's d-pad: from one control to the nearest
window.addEventListener('keydown', (e) => {
  const dir = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' }[e.key];
  if (!dir || e.defaultPrevented) return;
  const a = document.activeElement;
  if (a && a.tagName === 'INPUT' && a.value && (dir === 'left' || dir === 'right')) return;
  if (moveIn(document.querySelector('main'), dir)) e.preventDefault();
});

post({ type: 'ready', page: 'chat' });
