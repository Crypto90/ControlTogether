// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The highlights of a game night: the page's rule (web/js/highlights.js) picks the same moments as the
// apps' (coplay/include/coplay/highlights.h) from the same made-up evenings (highlight-vectors.json,
// written by highlight-vectors.cpp with the app's own code; the evenings are made here the same way).
// Run: node --test test/web

import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { Highlights, KEPT, STEP_MS, leadMs } from '../../web/js/highlights.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const V = JSON.parse(fs.readFileSync(path.join(here, 'highlight-vectors.json'), 'utf8'));

/** highlight-vectors.cpp's Dice: whole-number steps, exact divisions, the same numbers. */
function dice(seed) {
  let s = seed >>> 0;
  return () => {
    s = (Math.imul(s, 1664525) + 1013904223) >>> 0;
    return (s >>> 8) / 16777216;
  };
}

/** highlight-vectors.cpp's Evening(), line by line. */
function evening(seed, minutes, ids, events) {
  const next = dice(seed);
  const out = [];
  let present = ids.slice();
  for (const [, e] of events) {
    if (e.startsWith('join:')) present = present.filter((id) => id !== Number(e.slice(5)));
  }
  for (let at = 0; at < minutes * 60000; at += STEP_MS) {
    const sec = Math.floor(at / 1000);
    const st = { at, players: [], emotes: [] };
    for (const [t, e] of events) {
      if (e.startsWith('join:') && sec === t && at % 1000 === 0) present.push(Number(e.slice(5)));
    }
    for (const id of present) {
      const p = { id, controller: id !== 4, voice: 0, presses: 0 };
      p.voice = next() < 0.3 ? 0.04 + 0.08 * next() : 0.01 * next();
      p.presses = next() < 0.25 ? 1 : 0;
      for (const [t, e] of events) {
        if (e === 'laugh' && sec >= t && sec < t + 3) p.voice = 0.4 + 0.3 * next();
        if (e === `shout:${id}` && sec >= t && sec < t + 2) p.voice = 0.6 + 0.2 * next();
        if (e === 'rush' && sec >= t && sec < t + 20 && p.controller) p.presses = 2 + Math.floor(3 * next());
        if (e === 'quiet' && sec >= t - 30 && sec < t) p.voice = 0;
        if (e === 'quiet' && sec >= t && sec < t + 2) p.voice = 0.3 + 0.2 * next();
      }
      st.players.push(p);
    }
    for (const [t, e] of events) {
      if ((e === 'gg' || e === 'wow' || e === 'heart') && sec === t && at % 1000 === 0 && present.length >= 2) {
        st.emotes.push({ id: present[0], name: e }, { id: present[1], name: e });
      }
    }
    out.push(st);
  }
  return out;
}

for (const c of V) {
  test(`the same moments as the apps: ${c.name}`, () => {
    const steps = evening(c.seed, c.minutes, c.ids, c.events);
    const h = new Highlights();
    const keep = [];
    steps.forEach((s, i) => {
      const id = h.step(s.at, s.players, s.emotes);
      if (id) keep.push([i, id]);
    });
    assert.deepEqual(keep, c.keep, 'a picture kept at the same steps');
    const end = steps.length ? steps[steps.length - 1].at + STEP_MS : 0;
    assert.equal(h.end(end), c.last, 'the last round');
    assert.deepEqual(h.best(3).map((m) => ({ id: m.id, kind: m.kind, at: m.at, score: Number(m.score.toFixed(4)), who: m.who })),
      c.best.map((m) => ({ ...m, score: Number(m.score.toFixed(4)) })));
    assert.deepEqual(h.best(KEPT).map((m) => m.id), c.all, 'all kept ones, in the order they are offered');
    const n = h.numbers();
    assert.deepEqual({ length: n.lengthMs, laughs: n.laughs, quiet: n.longestQuietMs, curve: n.curve,
      players: n.players.map((t) => ({ id: t.id, talk: t.talkMs, presses: t.presses, emotes: t.emotes, loudest: Number(t.loudest.toFixed(4)) })) },
    c.numbers, 'the evening in numbers');
  });
}

test('what makes a moment: everybody laughing, then a shout that is one player\'s own', () => {
  const h = new Highlights();
  const quiet = (at) => [1, 2, 3].map((id) => ({ id, voice: 0.03, presses: 0, controller: true }));
  let at = 0;
  for (; at < 120000; at += STEP_MS) h.step(at, quiet(at));
  // Three voices loud at once: a laugh
  let laughId = 0;
  for (let i = 0; i < 6; i++, at += STEP_MS) laughId ||= h.step(at, [1, 2, 3].map((id) => ({ id, voice: 0.6, presses: 0, controller: true })));
  assert.ok(laughId > 0);
  assert.equal(h.kept.find((m) => m.id === h.kept[h.kept.length - 1].id).kind, 'laugh');
  // A while later one of them shouts: named
  for (; at < 420000; at += STEP_MS) h.step(at, quiet(at));
  let shout = 0;
  for (let i = 0; i < 4; i++, at += STEP_MS) {
    shout ||= h.step(at, [{ id: 1, voice: 0.03, presses: 0, controller: true }, { id: 2, voice: 0.8, presses: 0, controller: true },
      { id: 3, voice: 0.03, presses: 0, controller: true }]);
  }
  const named = h.kept.find((m) => m.kind === 'lostIt');
  assert.ok(shout > 0 && named && named.who === 2);
  assert.equal(leadMs('laugh'), 1500);
  assert.equal(leadMs('rush'), 0);
});

test('moments of the same stretch: the better one stays, at least three minutes apart', () => {
  const h = new Highlights();
  const loud = (v) => [1, 2, 3].map((id) => ({ id, voice: v, presses: 0, controller: false }));
  let at = 0;
  for (; at < 60000; at += STEP_MS) h.step(at, loud(0.03));
  for (let i = 0; i < 6; i++, at += STEP_MS) h.step(at, loud(0.3));
  for (; at < 120000; at += STEP_MS) h.step(at, loud(0.03));
  for (let i = 0; i < 6; i++, at += STEP_MS) h.step(at, loud(0.9));
  const near = h.kept.filter((m) => m.at >= 60000 && m.at < 130000);
  assert.equal(near.length, 1, 'one moment of the stretch');
  assert.ok(near[0].at >= 120000, 'the louder one');
  for (let i = 0; i < h.kept.length; i++) {
    for (let j = i + 1; j < h.kept.length; j++) assert.ok(Math.abs(h.kept[i].at - h.kept[j].at) >= 180000);
  }
});
