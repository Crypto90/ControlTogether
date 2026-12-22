// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's side in the browser (web/js/companion/): its messages, as coplay/src/companion.cpp takes and makes them.

import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { CompanionLink, Joiner, appNumber, appProof, hello, parseLink, pieces } from '../../web/js/companion/link.js';

const read = (path) => readFileSync(new URL(`../../${path}`, import.meta.url), 'utf8');

test('a message goes in pieces the channel carries, and comes back whole', () => {
  for (const text of ['', 'x', 'ü'.repeat(4000), 'y'.repeat(1100), 'z'.repeat(1101)]) {
    const parts = pieces(text);
    assert.equal(parts[0][0] & 1, 1);
    assert.equal(parts.at(-1)[0] & 2, 2);
    assert.ok(parts.every((p) => p.length <= 1101));
    const joiner = new Joiner();
    joiner.take(new Uint8Array([1, 65])); // one that never ended is forgotten
    const got = parts.map((p) => joiner.take(p));
    assert.equal(got.pop(), text);
    assert.ok(got.every((g) => g === null));
  }
  assert.equal(new Joiner().take(new Uint8Array([2, 65])), null);
  // Pieces of nothing fill no memory, however many
  const joiner = new Joiner(10);
  joiner.take(new Uint8Array([1, 65]));
  for (let i = 0; i < 1000; i++) assert.equal(joiner.take(new Uint8Array([0])), null);
  assert.equal(joiner.parts.length, 1);
  assert.equal(joiner.take(new Uint8Array([2, 66])), 'AB');
});

test('the first message says who it is, a line each, and nothing secret', () => {
  assert.equal(hello({ random: 'r', name: 'Mika\'s\ntablet', kind: 'tablet' }), 'hello\n1\ncode\n\nr\nMika\'s tablet\ntablet');
  assert.equal(hello({ token: 'secret', id: 'id1', random: 'r', name: '', kind: 'phone' }), 'hello\n1\ntoken\nid1\nr\nCompanion\nphone');
});

test('the app shows that it is the one, as the core makes it', async () => {
  const app = new Uint8Array(32);
  const device = new Uint8Array(32);
  app[0] = 1;
  device[0] = 2;
  const proof = await appProof('the code', '0123456789abcdef', app, device);
  assert.ok(read('coplay/test/tests.cpp').includes(`proof == "${proof}"`), proof);
  assert.notEqual(proof, await appProof('the code', '0123456789abcdef', device, app));
  assert.equal(await appProof('', '0123456789abcdef', app, device), '');
  assert.ok(read('coplay/test/tests.cpp').includes(`CompanionNumber(proof) == "${appNumber(proof)}"`));
  assert.deepEqual([appNumber('AAAA'), appNumber('')], ['00', '']);
});

test('nobody but the app that showed it is the one gets the code or the token', () => {
  const make = (options) => {
    const b = { seen: [], said: [], connects: 0 };
    b.link = new CompanionLink(options, { state: (name, why) => b.seen.push(why ? `${name} ${why}` : name), welcome: (w) => b.seen.push(w.token), message() {} });
    b.link.connect = () => { b.connects++; };
    b.link.start();
    b.take = (text) => b.link.take(text, 'the proof', (t) => b.said.push(t));
    return b;
  };
  // With a code: whatever a stranger says, it hears nothing, and "come in" counts for nothing
  let b = make({ code: 'the code' });
  b.take('wait');
  b.take('ok\nid\ntoken\neverything');
  assert.deepEqual([b.seen, b.said, b.link.open], [[], [], false]);
  b.take('app\nanother proof');
  assert.deepEqual([b.seen, b.said], [['refused code'], []]);
  b = make({ code: 'the code' });
  b.take('app\nthe proof');
  assert.deepEqual(b.said, ['secret\nthe code']);
  b.take('app\nthe proof'); // said once
  assert.equal(b.said.length, 1);
  b.take('ok\nid\ntok\nlook');
  assert.deepEqual(b.seen, ['tok', 'open']);

  // Known: a stranger gets no token, and the device goes on looking for its app; a "no" of anybody forgets nothing
  b = make({ token: 'tok', id: 'id' });
  b.take('app\nanother proof');
  assert.deepEqual([b.seen, b.said], [['lost'], []]);
  b.link.end();
  for (const no of ['token', 'full', 'denied', 'version']) {
    b = make({ token: 'tok', id: 'id' });
    b.take(`no\n${no}`);
    assert.deepEqual([b.seen, b.said, b.link.ended, b.link.token], [[no === 'version' ? 'unknown version' : 'unknown token'], [], false, 'tok']);
    b.link.end();
  }
  b = make({ token: 'tok', id: 'id' });
  b.take('app\nthe proof');
  assert.deepEqual(b.said, ['secret\ntok']);
  b.take('no\ntoken');
  assert.deepEqual(b.seen, ['refused forgotten']);

  // Scanned again it comes in as the device it is; not known any more, it asks with the new code, after a press here:
  // somebody with an old picture can make a link with a code of their own
  b = make({ token: 'tok', id: 'id', code: 'the code' });
  b.take('no\ntoken');
  assert.deepEqual([b.seen, b.connects, b.link.token], [['unknown token'], 1, 'tok']);
  b.link.anew();
  assert.deepEqual([b.connects, b.link.token], [2, '']);
  b.take('app\nthe proof');
  assert.deepEqual(b.said, ['secret\nthe code']);
  // The app itself says that it forgot this device: no press is needed
  b = make({ token: 'tok', id: 'id', code: 'the code' });
  b.take('app\nthe proof');
  b.take('no\ntoken');
  assert.deepEqual([b.seen, b.connects, b.link.token], [[], 2, '']);
});

test('the link of the QR code', () => {
  const key = 'yIn_mSg6XiIh29W7uS5Cnw';
  const link = parseLink(`#${key}?p=CODE-1_2&meet=example.org/meet.php&stun=off`);
  assert.equal(Buffer.from(link.secret).toString('base64url'), key);
  assert.equal(link.code, 'CODE-1_2');
  assert.equal(link.meetUrl, 'https://example.org/meet.php');
  assert.equal(link.stun, 'off');
  assert.equal(parseLink(key).code, '');
  assert.equal(parseLink('#short?p=x'), null);
  assert.equal(parseLink(''), null);
});

test('the answers of the app, and what is tried again', (t) => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  const seen = [];
  const link = new CompanionLink({ code: 'c' }, {
    state: (name, detail) => seen.push(detail ? `${name} ${detail}` : name),
    welcome: (w) => seen.push(w),
    message: (m) => seen.push(m),
  });
  let connects = 0;
  link.connect = () => { connects++; };
  link.start();
  const comes = (rights) => {
    link.take('app\nx', 'x', () => {});
    link.take(`ok\nid1\ntok\n${rights}`);
  };
  link.take('app\nx', 'x', () => {});
  link.take('wait');
  link.take('ok\nid1\ntok\nstream');
  link.take('{"a":1}');
  assert.deepEqual(seen, ['waiting', { id: 'id1', token: 'tok', rights: 'stream' }, 'open', '{"a":1}']);
  // Lost: again by itself, sooner when the page comes to the front
  seen.length = 0;
  link.again();
  assert.deepEqual(seen, ['lost']);
  t.mock.timers.tick(499);
  assert.equal(connects, 1);
  t.mock.timers.tick(1);
  assert.equal(connects, 2);
  link.again();
  link.hurry();
  assert.equal(connects, 3);
  t.mock.timers.tick(60000);
  assert.equal(connects, 3);
  // Forgotten at the app: the end
  comes('look');
  seen.length = 0;
  link.take('no\ntoken');
  assert.deepEqual(seen, ['refused forgotten']);
  t.mock.timers.tick(60000);
  assert.equal(connects, 3);
  // A new device whose code does not count has nothing to try again with
  const other = new CompanionLink({ code: 'old' }, { state: (name, detail) => seen.push(`${name} ${detail}`), welcome() {}, message() {} });
  other.connect = () => {};
  other.start();
  other.take('no\ncode');
  assert.equal(seen.at(-1), 'refused code');
});

test('a device that is not known goes on trying, without a word', (t) => {
  t.mock.timers.enable({ apis: ['setTimeout'] });
  const seen = [];
  const link = new CompanionLink({ token: 'tok', id: 'id' }, { state: (name) => seen.push(name), welcome() {}, message() {} });
  let quiet = 0;
  link.connect = () => { if (link.quiet) quiet++; };
  link.start();
  link.take('no\ntoken');
  t.mock.timers.tick(10000);
  assert.deepEqual([seen, quiet], [['unknown'], 1]);
  // The real one answers
  link.take('app\nx', 'x', () => {});
  link.take('ok\nid\ntok\nlook');
  assert.deepEqual([seen, link.quiet], [['unknown', 'open'], false]);
});

/** What the desktop app offers (gui/src/appcompanion.cpp), and what the page knows. */
test('every press on the page is one the app knows, and the other way round', () => {
  const app = read('gui/src/appcompanion.cpp');
  const can = new Set();
  for (const [, list] of app.slice(app.indexOf('QStringList AppCompanion::Can()'), app.indexOf('void AppCompanion::Act(')).matchAll(/add\(\{([^}]*)\}\)/g)) {
    for (const [, name] of list.matchAll(/"([^"]+)"/g)) can.add(name);
  }
  assert.ok(can.size > 40);
  const page = readdirSync(new URL('../../web/js/companion/', import.meta.url)).map((f) => read(`web/js/companion/${f}`)).join('\n');
  const asked = new Set([...page.matchAll(/\bcan\('([^']+)'\)/g)].map((m) => m[1]));
  const pressed = new Set([...page.matchAll(/\.do\('([^']+)'/g)].map((m) => m[1]));
  for (const name of [...asked, ...pressed]) assert.ok(can.has(name), `the app knows no "${name}"`);
  // The viewers' chat makes its names itself (chat.js: `chat-${press}`), the end button takes them (app.js)
  for (const name of can) {
    if (name.startsWith('chat-') || name === 'end' || name === 'end-sleep') continue;
    assert.ok(pressed.has(name), `nothing on the page does "${name}"`);
  }
  // Each of them has its place in one of the app's lists of rights, or needs them all; and does something
  const does = app.slice(app.indexOf('QString AppCompanion::Do('));
  const hosts = read('gui/src/sessionautomation.cpp');
  for (const name of can) assert.ok(does.includes(`"${name}"`) || hosts.includes(`"${name}"`), `"${name}" does nothing`);
});

test('the example names only parts the app has', () => {
  const app = read('gui/src/appcompanion.cpp');
  const parts = [...app.slice(app.indexOf('static const QStringList parts'), app.indexOf('return parts;')).matchAll(/"([^"]+)"/g)].map((m) => m[1]);
  const example = read('test/web/companion-demo.jsonl').split('\n').filter(Boolean).map((line) => JSON.parse(line));
  const named = example.filter((m) => m.t === 'set').map((m) => m.name);
  assert.deepEqual(named.filter((n) => n !== 'app' && !parts.includes(n)), []);
  assert.deepEqual(parts.filter((n) => !named.includes(n)), []);
});

test('the signs of the platforms are the app\'s', () => {
  for (const file of readdirSync(new URL('../../web/img/platforms/', import.meta.url))) assert.equal(read(`web/img/platforms/${file}`), read(`gui/res/twitch/${file}`), file);
});

test('the settings page says what the desktop\'s says, and the core knows its words', () => {
  const page = read('web/js/companion/settings.js');
  const plain = (text) => text.replace(/&quot;|"|“|”|’|'/g, '');
  const desktop = plain(read('gui/src/qml/settings/CompanionPage.qml') + read('gui/src/qml/CompanionAsk.qml') + read('gui/src/companionhost.cpp'));
  const words = [...page.slice(page.indexOf('export const RIGHTS'), page.indexOf('const kindIcon')).matchAll(/'([A-Z][^']+)'/g)].map((m) => m[1]);
  assert.ok(words.length > 12);
  for (const w of words) assert.ok(desktop.includes(plain(w)), w);
  const core = read('mobile/core/src/ctcompanion.cpp');
  const takes = core.slice(core.indexOf('void ct_companion_page('), core.indexOf('void ct_companion_look('));
  for (const [, what] of page.slice(page.indexOf('export function askCard')).matchAll(/do: '([a-z]+)'/g)) assert.ok(takes.includes(`"${what}"`), what);
});
