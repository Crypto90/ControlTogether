// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The places a live stream goes to on the phones (web/js/live/places.js), the desktop's rules
// (gui/src/livecontroller.cpp): the list as kept, what a place still needs, a new one, a copied key; and what the
// settings page says of the alerts on the upright picture and where a drag puts the game.
// Run: node --experimental-default-type=module --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { readFileSync } from 'node:fs';

import { YOUTUBE_SERVER, ago, changedPlace, copied, keyProblem, mbits, missing, newPlace, readPlaces, upload, whereTo, writePlaces } from '../../web/js/live/places.js';
import { uprightAlerts, uprightAlertsLine } from '../../web/js/live/streamingpage.js';
import { draggedTo } from '../../web/js/live/uprightpreview.js';
import { uprightCut } from '../../web/js/live/uprighthud.js';
import { liveDefaults } from '../../web/js/live/store.js';

const values = (over = {}) => {
  const all = Object.assign(liveDefaults(), over);
  return (key) => all[key];
};

test('before the first time: the one place of the versions before, with its address', () => {
  assert.deepEqual(readPlaces(values()), [{ id: 'twitch', service: 'twitch', name: 'Twitch', shape: 'wide', server: '', on: true }]);
  const own = readPlaces(values({ 'live/service': 'custom', 'live/server': 'rtmps://live.example.com/app' }));
  assert.deepEqual(own.map((p) => [p.id, p.name, p.on]), [['twitch', 'Twitch', false], ['custom', 'live.example.com', true]]);
});

test('the list as kept: what is no place is left out, unknown words are held to what there is', () => {
  const list = readPlaces(values({ 'live/places': JSON.stringify([
    { id: 'a', service: 'tiktok', name: 'T', shape: 'upright', server: 'rtmp://x', on: true }, { id: 'a', service: 'twitch' }, { id: '../b' }, null, 7,
    { id: 'c', service: 'mixer', shape: 'round', on: 'yes' }]) }));
  assert.deepEqual(list, [{ id: 'a', service: 'tiktok', name: 'T', shape: 'upright', server: 'rtmp://x', on: true },
    { id: 'c', service: 'other', name: '', shape: 'wide', server: '', on: false }]);
  assert.deepEqual(readPlaces(values({ 'live/places': writePlaces(list) })), list);
  assert.deepEqual(readPlaces(values({ 'live/places': '[]' })), [], 'all of them removed stays so');
});

test('what a place still needs', () => {
  const at = (service, server = '') => ({ service, server });
  assert.equal(missing(at('twitch'), false), 'Needs its stream key');
  assert.equal(missing(at('twitch'), true), '');
  assert.equal(missing(at('youtube'), true), '', `its address is known (${YOUTUBE_SERVER})`);
  assert.equal(missing(at('tiktok'), true), 'Needs its stream URL');
  assert.equal(missing(at('tiktok', 'https://x'), true), 'Its stream URL must start with rtmp:// or rtmps://');
  assert.equal(missing(at('other', 'rtmp://x/y'), false), '', 'another service may have the key in its address');
});

test('a new place: its own name, upright for TikTok, never the key of one that was there before', () => {
  const first = newPlace([], 'tiktok');
  assert.deepEqual([first.id, first.name, first.shape, first.on], ['tiktok', 'TikTok', 'upright', true]);
  const second = newPlace([first], 'tiktok', () => false, () => 'abc');
  assert.deepEqual([second.id, second.name], ['abc', 'TikTok 2']);
  assert.equal(newPlace([], 'twitch', (id) => id === 'twitch', () => 'abc').id, 'abc', 'a key is still kept under that name');
  assert.deepEqual([newPlace([], 'elsewhere').service, newPlace([], 'elsewhere').name], ['other', 'My service']);
});

test('one thing of a place changed', () => {
  const p = newPlace([], 'twitch');
  assert.equal(changedPlace(p, 'name', '  ').name, 'Twitch', 'a name stays when it is emptied');
  assert.equal(changedPlace(p, 'name', 'x'.repeat(60)).name.length, 40);
  assert.equal(changedPlace(p, 'shape', 'upright').shape, 'upright');
  assert.equal(changedPlace(p, 'on', false).on, false);
  assert.equal(p.on, true, 'the one before is not touched');
});

test('a copied key: one word, no address', () => {
  assert.equal(keyProblem(' live_123_abc '), '');
  assert.equal(keyProblem(''), 'Nothing is copied yet.');
  assert.match(keyProblem('RTMPS://a/b'), /stream URL/);
  assert.match(keyProblem('two words'), /does not look like/);
});

test('TikTok: whichever of the two was copied, or both at once', () => {
  assert.deepEqual(copied(' rtmp://push.example.com/game/ '), { url: 'rtmp://push.example.com/game/', key: '' });
  assert.deepEqual(copied('stream-123?expire=1&sign=ab'), { url: '', key: 'stream-123?expire=1&sign=ab' });
  assert.deepEqual(copied('rtmps://a.example/live\nstream-123'), { url: 'rtmps://a.example/live', key: 'stream-123' });
  assert.deepEqual(copied('Server URL rtmps://a.example/live'), { url: 'rtmps://a.example/live', key: '' }, 'words around it are no key');
  for (const nothing of ['', 'https://livecenter.tiktok.com/producer', 'some words here', 'x'.repeat(301), 'rtmp://a/b rtmp://c/d']) {
    assert.deepEqual(copied(nothing), { url: '', key: '' }, nothing.slice(0, 40));
  }
  assert.match(keyProblem('https://livecenter.tiktok.com/producer'), /does not look like/, 'the address of the page is no key');
});

test('the desktop tells them apart with the same lines', () => {
  const block = (path) => /\/\/ ---- what was copied \(shared\)\n([^]*?)\/\/ ---- what was copied \(shared\) end/
    .exec(readFileSync(new URL(path, import.meta.url), 'utf8'))[1].replace('export function', 'function');
  assert.equal(block('../../web/js/live/places.js'), block('../../gui/src/qml/settings/livepaste.js'));
});

test('names, upload and times for reading', () => {
  const on = (name, shape = 'wide') => ({ name, shape, on: true });
  assert.equal(whereTo([on('Twitch'), on('YouTube'), { name: 'Off', on: false }, on('TikTok')]), 'Twitch, YouTube and TikTok');
  assert.equal(upload([on('a'), on('b', 'upright')], values({ 'live/quality': '1080p60' })), 6000 + 160 + 4000 + 160);
  assert.equal(upload([on('a')], values({ 'live/video_kbps': 2500 })), 2660);
  assert.equal(mbits(10320), '10.3');
  assert.equal(mbits(6000), '6');
  const now = 1e12;
  assert.equal(ago(now - 5000, now), 'Pasted just now.');
  assert.equal(ago(now - 90 * 60000, now), 'Pasted an hour ago.');
  assert.equal(ago(now - 72 * 3600000, now), 'Pasted 3 days ago.');
  assert.equal(ago(0, now), '');
});

test('which alerts show on the upright picture, in one line', () => {
  assert.deepEqual(uprightAlerts(values()), [], "Twitch's are on the wide one at first");
  assert.match(uprightAlertsLine([]), /^None shows here/);
  const two = uprightAlerts(values({ 'alerts/follow_where': 'both', 'alerts/raid_where': 'upright', 'alerts/poll_where': 'upright' }));
  assert.deepEqual(two, ['Follows', 'Raids'], 'polls are off');
  assert.equal(uprightAlertsLine(two), 'Follows, Raids: shown here, at the top of the game.');
  assert.equal(uprightAlertsLine(['A', 'B', 'C', 'D', 'E']), 'A, B and 3 more show here, at the top of the game.');
});

test('dragging the game in the preview: it comes along, never past its edges', () => {
  const part = uprightCut(1080, 1080, 1, 0.5, 0.5);
  assert.deepEqual(draggedTo(part, 0, 0), { x: 50, y: 50 });
  assert.equal(draggedTo(part, 3.5, 0).x, 28, 'to the right shows what is further left');
  assert.equal(draggedTo(part, 99, 0).x, 28);
  assert.equal(draggedTo(part, -99, 0).x, 72);
  assert.deepEqual(draggedTo(uprightCut(1080, 1080, 2, 0.5, 0.5), 0, 99), { x: 50, y: 25 });
});
