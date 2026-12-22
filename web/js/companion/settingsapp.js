// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Companion in the phone, tablet and TV apps (companionsettings.html): settings.js filling the page.
//
//   app -> page  ctCompanion.state(json)      what ct_companion's callback "state" said (the last one too, at "ready")
//                ctCompanion.shown(on)        the page is on the screen, or left: the code lives only that long
//                ctCompanion.streamer(on)     Streamer mode: the code only after a press
//                ctCompanion.back() -> bool   a name being written is left, false when none was
//   page -> app  {type: 'ready'}, {type: 'companion', do, …} (to ct_companion_page as it is), {type: 'copy', text},
//                {type: 'share', text}, {type: 'close'}

import '../insettings.js';
import { moveIn } from '../padnav.js';
import { CompanionSettings } from './settings.js';

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) window.webkit.messageHandlers.ct.postMessage(message);
  else if (window.CtNative) window.CtNative.post(JSON.stringify(message));
}

const page = new CompanionSettings(document.getElementById('companion-settings'), {
  say: (m) => post({ type: 'companion', ...m }),
  copy: (text) => post({ type: 'copy', text }),
  open: (text) => post({ type: 'share', text }),
  openWords: 'Send the link',
});

window.ctCompanion = {
  state(json) { page.set(typeof json === 'string' ? JSON.parse(json) : json); },
  shown(on) { page.show(!!on); },
  streamer(on) { page.setHidden(!!on); },
  back() {
    if (!page.renaming) return false;
    page.renaming = '';
    page.draw();
    return true;
  },
};

document.getElementById('done').addEventListener('click', () => post({ type: 'close' }));

// A TV's remote and a controller's d-pad: from one control to the nearest, as the app's own pages
window.addEventListener('keydown', (e) => {
  const dir = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' }[e.key];
  if (!dir || e.defaultPrevented) return;
  const a = document.activeElement;
  if (a && a.tagName === 'INPUT' && a.type === 'text' && (dir === 'left' || dir === 'right')) return;
  if (a && a.tagName === 'SELECT' && (dir === 'up' || dir === 'down')) return;
  if (moveIn(document.querySelector('main'), dir)) e.preventDefault();
});

post({ type: 'ready' });
