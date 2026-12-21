// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Supporters' room links (server/links/psrpt_links.php, docs/supporters.md): an address such as
// https://play.controltogether.com/r/nico that always leads to the session its owner hosts right
// now. The page asks the room links where it leads and joins that invite, as the app does
// (gui/src/supporterlinks.cpp).
//
// Opened in a browser, "/r/nico" reaches a server first: on play.controltogether.com and
// play.gamernova.net (the address of such links from 0.8.1 to 0.9.0) the room's
// preview for chat apps (server/links/psrpt_room_preview.php), elsewhere the page's 404.html
// (js/notfound.js). Both send the browser on to the page as "#r=nico", which is also what
// room links of 0.8.0 and before say.

import { DEFAULT_LINKS_URL } from './servers.js';

const NAME = /^[a-z0-9][a-z0-9-]{1,22}[a-z0-9]$/;

/**
 * The name in a room link: an address whose path ends in "/r/nico" ("https://play.controltogether.com/r/nico",
 * "/r/nico", "r/nico"), or the form before 0.8.1 ("…#r=nico", "#r=nico", "r=nico"); '' if the text is none.
 * The path counts only before a "?" or "#": an invite may carry an address of its own behind them.
 * Typed with capitals ("/r/Nico", as a room's preview spells its owner's name) it is the same link.
 */
export function roomLinkName(text) {
  const t = String(text ?? '').trim();
  const m = /(?:^|\/)r\/([A-Za-z0-9-]{3,24})\/?$/.exec(t.split(/[?#]/)[0]) || /(?:^|#)r=([A-Za-z0-9-]{3,24})(?:[&?]|$)/.exec(t);
  const name = m ? m[1].toLowerCase() : '';
  return NAME.test(name) && !name.includes('--') ? name : '';
}

/**
 * Where a room link's address in the browser leads: "<the page>#r=<name>" for a path that ends in
 * "/r/<name>" (with the page's own folder before it, as on crypto90.github.io/ControlTogether/),
 * or '' for any other path. For 404.html (js/notfound.js), which GitHub Pages answers unknown paths with.
 * @param {string} pathname location.pathname
 */
export function roomLinkPage(pathname) {
  const m = /^((?:\/[A-Za-z0-9._~-]+)*\/)r\/([A-Za-z0-9-]{3,24})\/?$/.exec(String(pathname ?? ''));
  const name = m ? m[2].toLowerCase() : '';
  if (!m || !NAME.test(name) || name.includes('--')) return '';
  return `${m[1]}#r=${name}`;
}

/**
 * Where a room link leads right now: {ok, live, invite, web}, {ok, live: false, queue} while its streamer's
 * viewer queue is on (docs/viewer-queue.md: get in line there, no invite), or {ok: false, error}.
 * @param {string} name
 * @param {string} [url] the room links (a server of one's own, for trying things out)
 */
export async function resolveRoomLink(name, url = DEFAULT_LINKS_URL, fetcher = fetch) {
  let answer;
  try {
    const r = await fetcher(`${url}?v=1&name=${encodeURIComponent(name)}`, { cache: 'no-store' });
    answer = await r.json();
  } catch (e) {
    return { ok: false, error: 'The room link could not be looked up. Check your connection and try again.' };
  }
  if (!answer || answer.ok !== true) {
    const error = answer && typeof answer.error === 'string' ? answer.error : 'The room link could not be looked up.';
    return { ok: false, error: error === 'no such room link' ? `There is no room link "${name}".`
      : error === 'the support behind this room link has ended' ? `The room link "${name}" is not in use any more.` : error };
  }
  if (typeof answer.queue === 'string' && /^[0-9a-f]{16}$/.test(answer.queue)) {
    return { ok: true, live: false, queue: answer.queue };
  }
  if (!answer.live || typeof answer.invite !== 'string') {
    return { ok: true, live: false, error: `Nobody hosts on the room link "${name}" right now. Try again when they have started.` };
  }
  return { ok: true, live: true, invite: answer.invite, web: typeof answer.web === 'string' ? answer.web : '' };
}
