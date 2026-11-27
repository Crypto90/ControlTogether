// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Who invites, as an invite link says ("#KEY?n=Name&c=ps5"): the app's Join page
// (gui/src/qml/JoinDialog.qml hostOf) reads the name and the console as the page does
// (web/js/meet.js parseInvite), down to the cleaning of the name.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const meet = await import(path.join(root, 'web', 'js', 'meet.js'));

/** The app's hostOf, taken out of the QML and run as plain JavaScript. */
function appHostOf() {
  const qml = fs.readFileSync(path.join(root, 'gui/src/qml/JoinDialog.qml'), 'utf8');
  const a = qml.indexOf('    function hostOf(text) {');
  const b = qml.indexOf('    /** Who invites, from the link in the field. */');
  assert.ok(a > 0 && b > a, 'hostOf in JoinDialog.qml');
  return new Function(qml.slice(a, b).replace('function hostOf', 'return function hostOf'))();
}

test('the app reads who invites from a link as the page does', () => {
  const hostOf = appHostOf();
  const key = 'AAECAwQFBgcICQoLDA0ODw';
  const links = [
    `https://play.gamernova.net/#${key}?n=Crypto90&c=ps5`,
    `https://play.gamernova.net/#${key}&n=Lea%20M%C3%BCller%20%26%20Co&c=pc&meet=m.example.org/m.php`,
    `https://play.gamernova.net/#${key}?meet=m.example.org/m.php&stun=off&n=%E2%80%8F%E2%81%A6x%20%20y&c=xbox`,
    `https://play.gamernova.net/#${key}?n=${'A'.repeat(40)}&c=n64`,
    `https://play.gamernova.net/#${key}?n=%E0%A4%A&c=ps4`,
    `https://play.gamernova.net/#${key}`,
    `https://play.controltogether.com/#${key}?n=Crypto90&c=ps5`,
    key,
  ];
  for (const link of links) {
    const p = meet.parseInvite(link);
    const page = p ? { name: p.hostName || '', console: p.console || '' } : { name: '', console: '' };
    assert.deepEqual(hostOf(link), page, link);
  }
  assert.deepEqual(hostOf(links[0]), { name: 'Crypto90', console: 'ps5' });
});
