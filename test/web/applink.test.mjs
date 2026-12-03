// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The apps on the page (web/js/applink.js): which devices are a phone or tablet the apps run on
// (only there does an invite get "Open in the app" and "Get the app" lead to the apps' page), and
// the controltogether:// link of an invite, which the apps open: the same invite, read back by the
// page itself (and by the app: coplay::DecodeInvite, supporter::NameInLink, ct_room_link_name).
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { APPS_PAGE, COMPUTER_DOWNLOAD, appDownload, appLink, onPhoneOrTablet } from '../../web/js/applink.js';
import { base64UrlEncode } from '../../web/js/bytes.js';
import { DEFAULT_MEET_URL, parseInvite } from '../../web/js/meet.js';
import { roomLinkName } from '../../web/js/roomlinks.js';

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', 'web');
const KEY = base64UrlEncode(new Uint8Array(16).map((_, i) => i + 1));

// What the browsers say of themselves
const PHONES = {
  'Chrome on an Android phone': { userAgent: 'Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Mobile Safari/537.36', platform: 'Linux armv81', maxTouchPoints: 5, userAgentData: { mobile: true } },
  'Chrome on an Android tablet': { userAgent: 'Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36', platform: 'Linux aarch64', maxTouchPoints: 10, userAgentData: { mobile: false } },
  'Firefox on Android': { userAgent: 'Mozilla/5.0 (Android 14; Mobile; rv:133.0) Gecko/133.0 Firefox/133.0', platform: 'Linux aarch64', maxTouchPoints: 5 },
  'Samsung Internet': { userAgent: 'Mozilla/5.0 (Linux; Android 14; SM-X710) AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/26.0 Chrome/122.0.0.0 Safari/537.36', platform: 'Linux aarch64', maxTouchPoints: 10 },
  'Silk on a Fire TV': { userAgent: 'Mozilla/5.0 (Linux; Android 9; AFTKA Build/PS7633) AppleWebKit/537.36 (KHTML, like Gecko) Silk/131.3.5 like Chrome/131.0.0.0 Safari/537.36', platform: 'Linux armv8l', maxTouchPoints: 0 },
  'Safari on an iPhone': { userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_1 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.1 Mobile/15E148 Safari/604.1', platform: 'iPhone', maxTouchPoints: 5 },
  'Chrome on an iPhone': { userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_1 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) CriOS/131.0.6778.73 Mobile/15E148 Safari/604.1', platform: 'iPhone', maxTouchPoints: 5 },
  'Safari on an iPad, as an iPad': { userAgent: 'Mozilla/5.0 (iPad; CPU OS 15_8 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/15.6 Mobile/15E148 Safari/604.1', platform: 'iPad', maxTouchPoints: 5 },
  'Safari on an iPad, as a Mac': { userAgent: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.1 Safari/605.1.15', platform: 'MacIntel', maxTouchPoints: 5 },
};
const COMPUTERS = {
  'Safari on a Mac': { userAgent: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.1 Safari/605.1.15', platform: 'MacIntel', maxTouchPoints: 0 },
  'Chrome on a Mac': { userAgent: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36', platform: 'MacIntel', maxTouchPoints: 0, userAgentData: { mobile: false } },
  'Edge on a Windows laptop with a touch screen': { userAgent: 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36 Edg/131.0.0.0', platform: 'Win32', maxTouchPoints: 10, userAgentData: { mobile: false } },
  'Firefox on Linux': { userAgent: 'Mozilla/5.0 (X11; Linux x86_64; rv:133.0) Gecko/20100101 Firefox/133.0', platform: 'Linux x86_64', maxTouchPoints: 0 },
  'Chrome on a Steam Deck': { userAgent: 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36', platform: 'Linux x86_64', maxTouchPoints: 10, userAgentData: { mobile: false } },
  'a Chromebook with a touch screen': { userAgent: 'Mozilla/5.0 (X11; CrOS x86_64 14541.0.0) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36', platform: 'Linux x86_64', maxTouchPoints: 10, userAgentData: { mobile: false } },
  'nothing known': {},
};

test('phones, tablets and TVs with Android, iPhones and iPads are where the apps run', () => {
  for (const [name, nav] of Object.entries(PHONES)) {
    assert.equal(onPhoneOrTablet(nav), true, name);
    assert.equal(appDownload(nav), APPS_PAGE, name);
  }
});

test('a computer is none, touch screen or not', () => {
  for (const [name, nav] of Object.entries(COMPUTERS)) {
    assert.equal(onPhoneOrTablet(nav), false, name);
    assert.equal(appDownload(nav), COMPUTER_DOWNLOAD, name);
  }
  assert.equal(onPhoneOrTablet(null), false);
});

test('the addresses are the website\'s short one for the apps and its download', () => {
  assert.equal(APPS_PAGE, 'https://controltogether.com/app');
  assert.equal(COMPUTER_DOWNLOAD, 'https://controltogether.com/#download');
});

test('a friend\'s link becomes the same invite for the app, found at the meeting point', () => {
  const text = `https://play.controltogether.com/#${KEY}?n=Crypto90&c=ps5`;
  const invite = parseInvite(text);
  invite.text = text;
  const link = appLink(invite);
  assert.equal(link, `controltogether://-/${KEY}`, 'the host\'s name and console are the page\'s words only');
  // Read back as the same invite
  const back = parseInvite(link);
  assert.equal(base64UrlEncode(back.secret), KEY);
  assert.equal(back.meetUrl, DEFAULT_MEET_URL);
  // The older address and the key alone, the same
  for (const other of [`https://play.gamernova.net/#${KEY}`, `#${KEY}`, KEY]) {
    const i = parseInvite(other);
    i.text = other;
    assert.equal(appLink(i), link, other);
  }
});

test('another meeting point goes along, without its https://', () => {
  const text = `https://play.controltogether.com/#${KEY}?n=Ann&meet=meet.example.org/m.php&stun=off`;
  const invite = parseInvite(text);
  invite.text = text;
  const link = appLink(invite);
  assert.equal(link, `controltogether://-/${KEY}?meet=meet.example.org/m.php`);
  const back = parseInvite(link);
  assert.equal(base64UrlEncode(back.secret), KEY);
  assert.equal(back.meetUrl, 'https://meet.example.org/m.php');
});

test('a meeting point without HTTPS (trying things out on one\'s own machine) is nothing the app could join', () => {
  const text = `http://127.0.0.1:8080/#${KEY}?meet=http://127.0.0.1:9000/m.php`;
  const invite = parseInvite(text, true);
  invite.text = text;
  assert.equal(appLink(invite), '');
});

test('an invite of the app stays itself, under the new scheme', () => {
  for (const [text, link] of [
    [`psrpt://203.0.113.7:9410/${KEY}?meet=meet.example.org/m.php`, `controltogether://203.0.113.7:9410/${KEY}?meet=meet.example.org/m.php`],
    [`controltogether://[2001:db8::1]:9410/${KEY}`, `controltogether://[2001:db8::1]:9410/${KEY}`],
    [`  psrpt://-/${KEY}\n`, `controltogether://-/${KEY}`],
  ]) {
    const invite = parseInvite(text);
    invite.text = text;
    assert.equal(appLink(invite), link, text);
    assert.equal(base64UrlEncode(parseInvite(link).secret), KEY);
  }
});

test('a supporter\'s room link stays a room link: the app looks up where it leads', () => {
  const invite = parseInvite(`https://play.controltogether.com/#${KEY}?n=Nico`);
  invite.text = `https://play.controltogether.com/#${KEY}?n=Nico`;
  invite.roomLink = 'nico';
  const link = appLink(invite);
  assert.equal(link, 'controltogether://r/nico');
  assert.equal(roomLinkName(link), 'nico');
  invite.roomLink = 'Crypto90';
  assert.equal(appLink(invite), 'controltogether://r/crypto90');
});

test('nothing to open: no invite, or one cut short', () => {
  assert.equal(appLink(null), '');
  assert.equal(appLink({}), '');
  assert.equal(appLink({ text: 'hello', secret: new Uint8Array(4) }), '');
  // A friend link is for the friends, not a session
  assert.equal(appLink({ text: 'controltogether://friend/abc.def' }), '');
});

test('the page has Open in the app under Join, hidden until a phone shows an invite, and Get the app at its foot', () => {
  const page = fs.readFileSync(path.join(web, 'index.html'), 'utf8');
  const you = page.indexOf('id="you"');
  const dock = page.indexOf('id="join-dock"');
  const row = page.indexOf('id="join-app"');
  assert.ok(you > 0 && dock > you && row > dock, 'Open in the app comes after Join, inside "You join as"');
  assert.match(page, /<div id="join-app" class="join-app" hidden>/);
  assert.match(page, /<a id="join-app-open" class="join-app-open">[\s\S]*?Open in the app/);
  assert.ok(!page.includes('id="join-app-get"'), 'one Get the app on the page: the footer\'s');
  assert.match(page, /<a id="get-app" class="pill-link" href="https:\/\/controltogether\.com\/#download"[^>]*>Get the app<\/a>/);
});
