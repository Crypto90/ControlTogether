// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Supporters' room links (server/links/psrpt_links.php, docs/supporters.md): an address such as
// https://play.gamernova.net/#r=nico that always leads to the session its owner hosts right
// now. The page asks the room links where it leads and joins that invite, as the app does
// (gui/src/supporterlinks.cpp).

import { DEFAULT_LINKS_URL } from './servers.js';

const NAME = /^[a-z0-9][a-z0-9-]{1,22}[a-z0-9]$/;

/** The name in a room link ("…#r=nico", "#r=nico", "r=nico"); '' if the text is none. */
export function roomLinkName(text) {
  const m = /(?:^|#)r=([a-z0-9-]{3,24})(?:[&?]|$)/.exec(String(text ?? '').trim());
  const name = m ? m[1] : '';
  return NAME.test(name) && !name.includes('--') ? name : '';
}

/**
 * Where a room link leads right now: {ok, live, invite, web} or {ok: false, error}.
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
  if (!answer.live || typeof answer.invite !== 'string') {
    return { ok: true, live: false, error: `Nobody hosts on the room link "${name}" right now. Try again when they have started.` };
  }
  return { ok: true, live: true, invite: answer.invite, web: typeof answer.web === 'string' ? answer.web : '' };
}
