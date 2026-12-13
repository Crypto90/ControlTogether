// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The public rooms as the page lists them (web/js/rooms.js): the app's four orders,
// full rooms last whatever the order, and before that the rooms a browser can join;
// among those, supporters' rooms first.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { fetchRooms, filterRooms } from '../../web/js/rooms.js';

function room(title, players, max, since, extra = {}) {
  return { title, game: '', host: 'H', lang: 'en', console: 'ps5', players, max, since, full: players >= max, web: true,
    compatible: true, policy: 'open', twitch: [], ...extra };
}

const rooms = [
  room('a', 2, 4, 600),
  room('b', 3, 4, 60),
  room('c', 1, 6, 3000),
  room('full', 4, 4, 10),
  room('app only', 5, 8, 100, { web: false }),
];

test('the four orders of the app, full rooms last', () => {
  const titles = (sort) => filterRooms(rooms, { sort }).map((r) => r.title);
  assert.deepEqual(titles(0), ['b', 'a', 'c', 'app only', 'full']);
  assert.deepEqual(titles(1), ['c', 'a', 'b', 'app only', 'full']);
  assert.deepEqual(titles(2), ['b', 'a', 'c', 'app only', 'full']);
  assert.deepEqual(titles(3), ['c', 'a', 'b', 'app only', 'full']);
  // an order that does not exist is the first one
  assert.deepEqual(titles(9), titles(0));
});

test('the filters still apply', () => {
  assert.deepEqual(filterRooms(rooms, { hideFull: true }).map((r) => r.title), ['b', 'a', 'c', 'app only']);
  assert.deepEqual(filterRooms(rooms, { search: 'app' }).map((r) => r.title), ['app only']);
});

test('supporters\' rooms first among the ones a browser can join, in every order; full rooms still last', () => {
  const withSupporters = [
    ...rooms,
    room('supporter', 1, 6, 5, { supporter: true }),
    room('supporter, app only', 1, 6, 5, { supporter: true, web: false }),
    room('supporter, full', 4, 4, 5, { supporter: true }),
  ];
  const titles = (sort) => filterRooms(withSupporters, { sort }).map((r) => r.title);
  assert.deepEqual(titles(0), ['supporter', 'b', 'a', 'c', 'supporter, app only', 'app only', 'supporter, full', 'full']);
  assert.deepEqual(titles(3), ['supporter', 'c', 'a', 'b', 'supporter, app only', 'app only', 'supporter, full', 'full']);
  // without supporters the order is the one of before
  assert.deepEqual(filterRooms(rooms, { sort: 0 }).map((r) => r.title), ['b', 'a', 'c', 'app only', 'full']);
});

test('a room is a supporter\'s only when the list says true', async () => {
  const listed = (extra) => ({ id: '0123456789abcdef', title: 'T', lang: 'en', game: '', host: 'H', players: 1, max: 4, policy: 'ask',
    control: 'all', web: true, invite: 'psrpt://-/AAAAAAAAAAAAAAAAAAAAAA', proto: 0, since: 1, ...extra });
  const before = globalThis.fetch;
  globalThis.fetch = async () => ({ json: async () => ({ v: 1, ok: true, poll: 15000, rooms: [
    listed({ supporter: true }), listed({ supporter: 1 }), listed({ supporter: 'true' }), listed({}),
  ] }) });
  try {
    const { rooms: read } = await fetchRooms('https://example.org/psrpt_rooms.php');
    assert.deepEqual(read.map((r) => r.supporter), [true, false, false, false]);
  } finally {
    globalThis.fetch = before;
  }
});

test('a room\'s host controller: only one the page can draw, checked as a friend\'s', async () => {
  const listed = (extra) => ({ id: '0123456789abcdef', title: 'T', lang: 'en', game: '', host: 'H', players: 1, max: 4, policy: 'ask',
    control: 'all', web: true, invite: 'psrpt://-/AAAAAAAAAAAAAAAAAAAAAA', proto: 0, since: 1, ...extra });
  const before = globalThis.fetch;
  globalThis.fetch = async () => ({ json: async () => ({ v: 1, ok: true, poll: 15000, rooms: [
    listed({ pad: { kind: 'skin', id: 'night-drive', shape: 'ds4' } }),
    listed({ pad: { kind: 'colour', colour: 'PS5 (cosmic red)', own: 'Xbox (white)', shape: 'xb' } }),
    listed({ pad: { kind: 'colour', colour: 'Gold' } }), listed({ pad: { kind: 'skin', id: '../x' } }), listed({ pad: 'skin' }), listed({}),
  ] }) });
  try {
    const { rooms: read } = await fetchRooms('https://example.org/psrpt_rooms.php');
    assert.deepEqual(read.map((r) => r.pad), [
      { kind: 'skin', id: 'night-drive', shape: 'ds4' },
      { kind: 'colour', colour: 'PS5 (cosmic red)', own: 'Xbox (white)', shape: 'xb' },
      null, null, null, null,
    ]);
  } finally {
    globalThis.fetch = before;
  }
});
