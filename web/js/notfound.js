// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// For 404.html, which GitHub Pages answers every address with that has no file. A supporter's
// room link, "…/r/<name>" (docs/supporters.md), lands there wherever no server answers it first:
// on crypto90.github.io/ControlTogether/, and on play.controltogether.com or play.gamernova.net
// wherever their edge does not send /r/ to the room's preview (server/links/psrpt_room_preview.php). It goes on to the page as
// "#r=<name>", in the same folder, which looks the link up (roomlinks.js). Any other address
// keeps the words of 404.html.

import { roomLinkPage } from './roomlinks.js';

const target = roomLinkPage(location.pathname);
if (target) {
  const text = document.getElementById('notfound');
  if (text) text.textContent = 'Opening the room link…';
  location.replace(target);
}
