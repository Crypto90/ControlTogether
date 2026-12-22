// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Browser sources in the phone, tablet and TV apps (web/js/live/sources.js): the same cases as the desktop's
// test/websources.cpp, which come out the same. What a page says of its sound is taken apart by the core and tested
// there with the desktop's cases too (mobile/core/test/ctlive_test.cpp); TikNova answers only on its own computer.

import assert from 'node:assert/strict';
import { test } from 'node:test';

import { changedSource, draggedBy, fitSource, movedSources, newSource, onSpot, onlyMine, placedOn, placedSource, pulledBy, readSources, showsOn, sizedTo,
  sourceAddress, sourceName, sourcesUnder, SPOTS, spotOf, startSource, stateLine, titleOf, writeSources } from '../../web/js/live/sources.js';

const rect = (r) => [r.x, r.y, r.w, r.h].map((n) => Math.round(n * 1000) / 1000);

test('addresses', () => {
  for (const [typed, opened] of [
    ['https://streamelements.com/overlay/abc/def', 'https://streamelements.com/overlay/abc/def'],
    ['  streamelements.com/overlay/abc?x=1#y ', 'https://streamelements.com/overlay/abc?x=1#y'],
    ['localhost:5000/overlay/chat', 'http://localhost:5000/overlay/chat'],
    ['127.0.0.1:8080', 'http://127.0.0.1:8080'],
    ['192.168.1.20/goal', 'http://192.168.1.20/goal'],
    ['nas.local:81/x', 'http://nas.local:81/x'],
    ['example.com:8443/x', 'https://example.com:8443/x'],
    ['example.com?x=1', 'https://example.com?x=1'],
    ['https://example.com/', 'https://example.com/'],
  ]) assert.equal(sourceAddress(typed), opened);
  for (const bad of ['', '   ', 'hello', 'two words.com', 'file:///etc/passwd', 'javascript:alert(1)', 'data:text/html,x', 'about:blank',
    'chrome://settings', 'https://', 'http:///x', 'http:///example.com/x', 'ftp://example.com/x', 'https://1', null, undefined, 'a.example/'.repeat(500)]) {
    assert.equal(sourceAddress(bad), '', String(bad).slice(0, 40));
  }
});

test('a page, its places and what is kept of it', () => {
  assert.equal(newSource([], 'not an address'), null);
  let s = newSource([], 'https://overlays.example.com/sub-train?token=secret');
  assert.match(s.id, /^[a-z0-9]{10}$/);
  assert.ok(showsOn(s, 'wide') && !showsOn(s, 'upright'));
  // Its address is nowhere but where it is asked for
  assert.equal(sourceName(s), 'overlays.example.com');
  assert.equal(titleOf(s, 'overlays.example.com/sub-train?token=secret'), '');
  assert.equal(titleOf(s, 'sub-train?token=secret'), '');
  s = { ...s, title: titleOf(s, 'Sub train') };
  assert.equal(sourceName(s), 'Sub train');
  s = changedSource(s, 'name', '  My   train ');
  assert.equal(sourceName(s), 'My train');
  assert.deepEqual(rect(s.wide), [0, 0, 1920, 1080]);

  s = placedSource(s, 'wide', 1700, -20, 960);
  assert.deepEqual(rect(s.wide), [1700, -20, 960, 540]);
  s = placedSource(s, 'wide', 5000, 5000, 960);
  assert.ok(s.wide.x <= 1860 && s.wide.y <= 1020);
  s = placedSource(s, 'wide', -5000, -5000, 1);
  assert.ok(s.wide.w === 40 && s.wide.x + s.wide.w >= 40);
  s = placedSource(s, 'wide', NaN, 0, NaN);
  assert.equal(s.wide.w, 1920);

  // For the upright picture alone it takes that picture's shape, and goes back
  s = changedSource(s, 'where', 'upright');
  assert.deepEqual(s.page, [1080, 1920]);
  assert.deepEqual(rect(s.upright), [0, 0, 1080, 1920]);
  assert.ok(!showsOn(s, 'wide') && showsOn(s, 'upright'));
  s = changedSource(s, 'where', 'both');
  assert.ok(showsOn(s, 'wide') && showsOn(s, 'upright'));
  assert.deepEqual(s.page, [1920, 1080]);
  assert.equal(changedSource(s, 'where', 'nowhere'), null);
  assert.equal(changedSource(s, 'colour', 1), null);

  // One's own size stays, whatever it shows on
  s = changedSource(changedSource(s, 'width', 600), 'height', 300);
  s = changedSource(s, 'where', 'upright');
  assert.deepEqual(s.page, [600, 300]);
  const r = startSource(s.page, 'upright');
  assert.ok(Math.abs(r.w / r.h - 2) < 0.01 && r.x >= 0 && r.x + r.w <= 1080 && r.y >= 150 && r.y + r.h <= 1180);

  assert.equal(changedSource(s, 'volume', 150).volume, 150);
  assert.equal(changedSource(s, 'volume', 900).volume, 200);
  s = changedSource(changedSource(changedSource(s, 'where', 'both'), 'screen', true), 'volume', 150);
  assert.equal(changedSource(s, 'address', 'nonsense'), null);
  const other = changedSource(s, 'address', 'example.org/two');
  assert.equal(other.address, 'https://example.org/two');
  assert.equal(other.title, '');

  const two = newSource([s], 'example.com/2');
  assert.deepEqual(movedSources([s, two], two.id, 1).map((x) => x.id), [s.id, two.id]);
  assert.deepEqual(movedSources([s, two], two.id, -1).map((x) => x.id), [two.id, s.id]);
  assert.equal(newSource(Array(40).fill(s), 'example.com/2'), null);

  s = changedSource(changedSource(s, 'scenes', true), 'where', 'wide');
  const [again] = readSources(writeSources([s]));
  assert.deepEqual({ ...again, wide: rect(again.wide), upright: rect(again.upright).slice(0, 3) },
    { ...s, wide: rect(s.wide), upright: rect(s.upright).slice(0, 3).map(Math.round) });
});

test('what is broken in it is left out or put right', () => {
  for (const odd of ['', 'nonsense', '{}', '[1, null, {}]', '[{"id":"a"}]', '[{"id":"a","address":"file:///x"}]', undefined]) {
    assert.deepEqual(readSources(odd), []);
  }
  const [odd] = readSources('[{"id":"a","address":"https://a.example/","page":[0,-5],"wide":[1e300,0,-4,2],"volume":9000,"where":"moon"}]');
  assert.equal(odd.volume, 200);
  assert.equal(odd.where, 'wide');
  assert.equal(odd.page[0], 50);
  assert.ok(odd.wide.w >= 40);
  assert.equal(readSources('[{"id":"a","address":"a.example"},{"id":"a","address":"b.example"}]').length, 1);
  // The desktop's TikNova overlays stay as they are, should the settings ever come here
  const nova = '[{"id":"n","on":true,"where":"both","page":[1920,1080],"wide":[0,0,1920,1080],"upright":[0,276,1080,608],"sound":true,"volume":100,'
    + '"overlay":"alerts","options":{"big":5}}]';
  assert.deepEqual(JSON.parse(writeSources(readSources(nova))), JSON.parse(nova));
});

test('on whose picture it is', () => {
  const s = newSource([], 'a.example/x');
  const mine = changedSource(s, 'where', 'screen');
  assert.ok(onlyMine(mine, 'wide') && placedOn(mine, 'wide') && !showsOn(mine, 'wide') && !placedOn(mine, 'upright'));
  const too = changedSource(changedSource(s, 'where', 'upright'), 'screen', true);
  assert.ok(onlyMine(too, 'wide') && placedOn(too, 'wide') && !showsOn(too, 'wide') && showsOn(too, 'upright') && !onlyMine(too, 'upright'));
  const wide = changedSource(s, 'screen', true);
  assert.ok(!onlyMine(wide, 'wide') && showsOn(wide, 'wide') && !placedOn(wide, 'upright'));
  assert.ok(!placedOn(changedSource(mine, 'on', false), 'wide'));
});

test('a place from the list, and its size', () => {
  const page = [600, 300];
  for (const picture of ['wide', 'upright']) {
    const from = startSource(page, picture);
    for (let i = 1; i < SPOTS.length; i++) {
      const to = onSpot(from, picture, i);
      const at = fitSource(to, page, picture);
      assert.equal(spotOf(at, picture), i, `${picture} ${SPOTS[i]}`);
    }
    const larger = fitSource(sizedTo(from, picture, 70), page, picture);
    assert.ok(Math.abs(larger.x + larger.w / 2 - from.x - from.w / 2) < 1 && Math.abs(larger.y + larger.h / 2 - from.y - from.h / 2) < 1);
  }
  assert.equal(onSpot(startSource(page, 'wide'), 'wide', 0), null);
  // A page as large as the picture has no corners to go to: smaller first
  assert.equal(onSpot({ x: 0, y: 0, w: 1920, h: 1080 }, 'wide', 2).w, 768);
  assert.equal(spotOf({ x: 300, y: 333, w: 500, h: 250 }, 'wide'), 0);
});

test('dragged and pulled by hand', () => {
  const from = { x: 100, y: 100, w: 600, h: 300 };
  assert.deepEqual(draggedBy(from, 'wide', 50, 60, 20), { x: 150, y: 160, w: 600, guideX: -1, guideY: -1 });
  assert.deepEqual(draggedBy(from, 'wide', -90, -95, 20), { x: 0, y: 0, w: 600, guideX: 0, guideY: 0 });
  assert.deepEqual(draggedBy(from, 'wide', 565, 0, 20), { x: 660, y: 100, w: 600, guideX: 960, guideY: -1 });
  assert.deepEqual(draggedBy(from, 'wide', 1225, 685, 20), { x: 1320, y: 780, w: 600, guideX: 1919, guideY: 1079 });
  // The lower right corner outward: the upper left one stays
  assert.deepEqual(pulledBy(from, [600, 300], 'wide', 3, 200, 10, 5), { x: 100, y: 100, w: 800, guideX: -1, guideY: -1 });
  const up = pulledBy(from, [600, 300], 'wide', 0, 200, 10, 5);
  assert.deepEqual([up.x, up.y, up.w], [300, 200, 400]);
  assert.equal(pulledBy(from, [600, 300], 'wide', 3, 1218, 0, 5).guideX, 1919);
  assert.equal(pulledBy(from, [600, 300], 'wide', 3, -5000, 0, 5).w, 40);

  const list = readSources('[{"id":"big","address":"a.example"},{"id":"small","address":"b.example","page":[600,300],"wide":[100,100,600,300]},'
    + '{"id":"off","on":false,"address":"c.example","page":[60,60],"wide":[100,100,60,60]}]');
  assert.deepEqual(sourcesUnder(list, 'wide', 120, 120).map((s) => s.id), ['small', 'big']);
  assert.deepEqual(sourcesUnder(list, 'wide', 900, 900).map((s) => s.id), ['big']);
  assert.deepEqual(sourcesUnder(list, 'upright', 120, 120), []);
});

test('how it goes, in words', () => {
  const s = newSource([], 'a.example/x');
  assert.deepEqual(stateLine(s, null), { text: 'Shows on the wide picture', tone: 'good' });
  assert.equal(stateLine({ ...s, where: 'both', screen: true }, { state: 'ready' }).text, 'Shows on both pictures, and on your own screen');
  assert.equal(stateLine({ ...s, where: 'screen' }, null).text, 'Only on your own screen');
  assert.deepEqual(stateLine(s, { state: 'failed', note: 'No connection' }), { text: 'Does not load (No connection). It tries again by itself', tone: 'wait' });
  assert.equal(stateLine(s, { state: 'failed', note: '' }).text, 'Does not load. It tries again by itself');
  assert.equal(stateLine(s, { state: 'loading' }).text, 'Loading…');
  assert.equal(stateLine({ ...s, on: false }, { state: 'failed' }).text, 'Off');
});
