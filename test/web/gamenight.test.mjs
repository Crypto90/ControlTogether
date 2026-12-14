// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your game night (web/js/gamenight.js, recap.js): the words of a moment with the name it is about,
// the evening's kind awards, and how times read on the pictures.
// Run: node --test test/web

import test from 'node:test';
import assert from 'node:assert/strict';

import { momentWords } from '../../web/js/gamenight.js';
import { atText, awards, lengthText } from '../../web/js/recap.js';

test('a moment\'s words: with the name it is about, the others for everybody', () => {
  assert.equal(momentWords('lostIt', 'Nova'), 'Nova lost it');
  assert.equal(momentWords('bigMoment', 'Leo'), 'Leo\'s big moment');
  assert.equal(momentWords('joined', 'Mia'), 'Mia joined the party');
  assert.equal(momentWords('lostIt', ''), 'Somebody lost it');
  assert.equal(momentWords('laugh', 'Nova'), 'Everybody laughed');
  assert.equal(momentWords('calm'), 'The calm before the storm');
  assert.equal(momentWords('nothing-known'), 'It got loud');
});

test('awards: each to whoever stood out, only where it means something', () => {
  const names = { 1: 'Alex', 2: 'Nova', 3: 'Leo' };
  const nameOf = (id) => names[id];
  const won = awards({ players: [
    { id: 1, talkMs: 31 * 60000, presses: 3912, emotes: 1, loudest: 0.2 },
    { id: 2, talkMs: 38 * 60000, presses: 2210, emotes: 9, loudest: 0.8 },
    { id: 3, talkMs: 22 * 60000, presses: 4812, emotes: 2, loudest: 0.4 },
  ] }, nameOf);
  assert.deepEqual(won.map((a) => [a.title, a.name]),
    [['Button wizard', 'Leo'], ['Loudest laugh', 'Nova'], ['Most to say', 'Nova'], ['Emote star', 'Nova']]);
  assert.equal(won[0].line, '4,812 buttons');
  // A quiet evening: no award that says nothing
  assert.deepEqual(awards({ players: [{ id: 1, talkMs: 30000, presses: 10, emotes: 0, loudest: 0.1 }] }, nameOf), []);
  assert.deepEqual(awards(null, nameOf), []);
});

test('times as the pictures say them', () => {
  assert.equal(lengthText(102), '1 h 42 min');
  assert.equal(lengthText(120), '2 h');
  assert.equal(lengthText(45), '45 min');
  assert.equal(lengthText(0), '1 min');
  assert.equal(atText(72), '1:12 in');
  assert.equal(atText(9), '9 min in');
});
