// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Where the page finds its servers by default, in one place (the app's are PSRPT_SERVER_BASE and
// PSRPT_PAGE_URL in CMakeLists.txt). The servers on gamernova.net are for this project's own page
// and app, and refuse other pages: a fork or a service built on this page sets its own here and
// runs the PHP files of server/ itself (README.md, "Forks and your own servers").

export const SERVER_BASE = 'https://gamernova.net/api/';
// The page's main address since 0.9.1. The same page is also at https://play.gamernova.net/ (the
// main address from 0.7.0 to 0.9.0, kept for good as the fallback) and at
// https://crypto90.github.io/ControlTogether/ (GitHub Pages, which both addresses pass on).
export const PAGE_URL = 'https://play.controltogether.com/';
/**
 * The address before PAGE_URL, which stays as the fallback: links of 0.7.0 to 0.9.0 lead there.
 * The same as PAGE_URL, or empty, for a page with one address only.
 */
export const OLD_PAGE_URL = 'https://play.gamernova.net/';

export const DEFAULT_MEET_URL = SERVER_BASE + 'psrpt_meet.php';
export const DEFAULT_ROOMS_URL = SERVER_BASE + 'psrpt_rooms.php';
export const DEFAULT_FRIENDS_URL = SERVER_BASE + 'psrpt_friends.php';
/** Supporters' room links (server/links). */
export const DEFAULT_LINKS_URL = SERVER_BASE + 'psrpt_links.php';
/** The project's looks and controller skins (server/looks): the page asks only for skins and codes. */
export const DEFAULT_LOOKS_URL = SERVER_BASE + 'psrpt_looks.php';
/** Streamers' viewer queues (server/queue, docs/viewer-queue.md). */
export const DEFAULT_QUEUE_URL = SERVER_BASE + 'psrpt_queue.php';
/** The project's public key for supporter keys (PSRPT_SUPPORTER_PUBKEY in CMakeLists.txt). */
export const SUPPORTER_PUBLIC_KEY = '3T_eRiJiscwiP1dkxhdM6wJTb8vELICk5DXUoJSozdU';
