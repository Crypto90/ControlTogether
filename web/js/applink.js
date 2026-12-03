// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The apps for phones, tablets and TVs (mobile/), offered by the page only where they run: on a
// phone or tablet an invite or room link gets "Open in the app", which hands the same invite to the
// app as "controltogether://…" (the scheme the Android and iOS apps open, mobile/README.md), and
// "Get the app" leads to the apps' page instead of the download for computers. Joining in the
// browser stays first and as it is.

import { DEFAULT_MEET_URL } from './servers.js';
import { roomLinkName } from './roomlinks.js';
import { base64UrlEncode } from './bytes.js';

/** The apps' page on the project's website: what they are and how to install them on each device. */
export const APPS_PAGE = 'https://controltogether.com/app';
/** The download for computers, on the same website: it picks the file for the visitor's system. */
export const COMPUTER_DOWNLOAD = 'https://controltogether.com/#download';

/**
 * Whether the page runs on a phone or tablet the apps are made for: Android (phones, tablets, TVs),
 * iPhone, iPad and iPod touch, also an iPad that says it is a Mac (iPadOS's Safari does: a Mac has no
 * touch screen). Not a computer, whatever its screen: Windows, macOS, Linux and ChromeOS, touch
 * screens included.
 * @param {{userAgent?: string, platform?: string, maxTouchPoints?: number, userAgentData?: {mobile?: boolean}}} [nav]
 */
export function onPhoneOrTablet(nav = typeof navigator === 'undefined' ? {} : navigator) {
  const ua = String((nav && nav.userAgent) || '');
  if (/CrOS/.test(ua)) return false;
  if (nav && nav.userAgentData && nav.userAgentData.mobile === true) return true;
  if (/Android|iPhone|iPad|iPod/.test(ua)) return true;
  return String((nav && nav.platform) || '') === 'MacIntel' && Number(nav.maxTouchPoints) > 1;
}

/**
 * The same invite as the apps open it: "controltogether://r/<name>" for a supporter's room link
 * (the app looks up where it leads, as the page does), an invite of the app as it is under the new
 * scheme, and the page's own link ("https://…/#KEY?n=…&c=…&meet=…") as "controltogether://-/KEY",
 * with "?meet=" where it names another meeting point than the default (the host is found there, as
 * with a public room's invite; the host's name and console are words for the page only). '' for
 * what the apps could not join: no invite, or a meeting point without HTTPS (trying things out on
 * this machine).
 * @param {{text?: string, roomLink?: string, secret?: Uint8Array, meetUrl?: string}|null} invite as js/app.js keeps it (parseInvite, openRoomLink)
 */
export function appLink(invite) {
  if (!invite) return '';
  const room = invite.roomLink ? roomLinkName(`r/${invite.roomLink}`) : '';
  if (room) return `controltogether://r/${room}`;
  const text = String(invite.text || '').trim();
  const own = /^(?:psrpt|controltogether):\/\/([^\s#]+)$/.exec(text);
  if (own && !own[1].startsWith('friend/') && !own[1].startsWith('link/')) return `controltogether://${own[1]}`;
  if (!(invite.secret instanceof Uint8Array) || invite.secret.length !== 16) return '';
  const meet = invite.meetUrl || DEFAULT_MEET_URL;
  if (meet !== DEFAULT_MEET_URL && !/^https:\/\/[A-Za-z0-9._~\/:%\[\]-]+$/.test(meet)) return '';
  return `controltogether://-/${base64UrlEncode(invite.secret)}${meet === DEFAULT_MEET_URL ? '' : `?meet=${meet.slice(8)}`}`;
}

/**
 * Where "Get the app" leads: the apps' page on a phone or tablet, the download for computers
 * elsewhere.
 * @param {Parameters<typeof onPhoneOrTablet>[0]} [nav]
 */
export function appDownload(nav) {
  return onPhoneOrTablet(nav) ? APPS_PAGE : COMPUTER_DOWNLOAD;
}
