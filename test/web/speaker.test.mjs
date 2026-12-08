// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "Only the webcam of who is talking" (Settings › Overlays, the HUD key cams_speaker), as the
// overlay on the game picture follows it in the browser page, the OBS overlay and the apps for
// phones, tablets and TVs (web/js/hud.js, Hud.followSpeaker and Hud.setTalking), with two and three
// webcams and a clock of its own. What it must do:
//   - before anybody talked: the first webcam;
//   - somebody else with a webcam talks: theirs, but not more often than every 1.5 s;
//   - the one shown keeps the place while they talk, and after they stop until somebody else talks;
//   - somebody without a webcam talking changes nothing;
//   - the one shown leaves (camera off): the first webcam again;
//   - the overlay is built again only when the one shown changes.
// Run: node --experimental-default-type=module --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { Hud } from '../../web/js/hud.js';

/** The part of a Hud that followSpeaker and setTalking use: players, who talks, and counters. */
function overlay(players) {
  const h = Object.create(Hud.prototype);
  h.players = players;
  h.talking = new Set();
  h.speaker = -1;
  h.speakerSince = 0;
  // the settings: only the one key (a Hud reads them from its PresetSettings)
  Object.defineProperty(h, 'cfg', { value: { cams_speaker: true }, writable: true });
  h.builds = 0;
  h.buildCams = function () {
    this.builds++;
    this.followSpeaker();
  };
  h.refreshTalking = function () {};
  return h;
}

const ALEX = { slot: 0, name: 'Alex', camera: true };
const MIKA = { slot: 1, name: 'Mika', camera: true };
const LEO = { slot: 2, name: 'Leo', camera: true };
const AVA = { slot: 3, name: 'Ava', camera: false };

test('before anybody talked, the first webcam is shown', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA]);
  h.followSpeaker();
  assert.equal(h.speaker, 0);
});

test('two webcams: the one of who talks, and it stays after they stop', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA]);
  h.followSpeaker();
  t.mock.timers.tick(2000);
  h.setTalking(new Set([1]));          // Mika talks
  assert.equal(h.speaker, 1);
  assert.equal(h.builds, 1, 'built again once, for Mika');
  t.mock.timers.tick(800);
  h.setTalking(new Set());             // Mika stops: still Mika
  assert.equal(h.speaker, 1);
  t.mock.timers.tick(5000);
  h.setTalking(new Set());
  assert.equal(h.speaker, 1);
  assert.equal(h.builds, 1, 'nothing built while nothing changed');
  h.setTalking(new Set([0]));          // Alex talks: Alex
  assert.equal(h.speaker, 0);
  assert.equal(h.builds, 2);
});

test('no more often than every 1.5 s', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA]);
  h.followSpeaker();
  t.mock.timers.tick(2000);
  h.setTalking(new Set([1]));          // Mika
  h.setTalking(new Set());
  t.mock.timers.tick(600);
  h.setTalking(new Set([0]));          // Alex answers at once: Mika stays for now
  assert.equal(h.speaker, 1);
  t.mock.timers.tick(500);
  h.setTalking(new Set([0]));          // 1.1 s: still Mika
  assert.equal(h.speaker, 1);
  t.mock.timers.tick(400);
  h.setTalking(new Set([0]));          // 1.5 s: Alex
  assert.equal(h.speaker, 0);
});

test('while the one shown talks, another one talking does not take the place', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA, LEO]);
  h.followSpeaker();
  t.mock.timers.tick(2000);
  h.setTalking(new Set([1]));          // Mika
  t.mock.timers.tick(3000);
  h.setTalking(new Set([1, 2]));       // Leo joins in while Mika talks: Mika stays
  assert.equal(h.speaker, 1);
  h.setTalking(new Set([2]));          // Mika stops, Leo goes on: Leo
  assert.equal(h.speaker, 2);
});

test('somebody without a webcam talking changes nothing', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA, AVA]);
  h.followSpeaker();
  t.mock.timers.tick(2000);
  h.setTalking(new Set([3]));          // Ava has no webcam
  assert.equal(h.speaker, 0);
  assert.equal(h.builds, 0);
});

test('the one shown switches the camera off: the first webcam again', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA, LEO]);
  h.followSpeaker();
  t.mock.timers.tick(2000);
  h.setTalking(new Set([2]));          // Leo
  assert.equal(h.speaker, 2);
  h.players = [ALEX, MIKA, { ...LEO, camera: false }];
  h.followSpeaker();
  assert.equal(h.speaker, 0);
});

test('switched off, talking builds nothing again', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = overlay([ALEX, MIKA]);
  h.cfg = { cams_speaker: false };
  t.mock.timers.tick(2000);
  h.setTalking(new Set([1]));
  assert.equal(h.builds, 0);
});

// ---- The desktop app's own overlay (gui/src/qml/StreamHud.qml) has the same rule in QML. Its followSpeaker
// is plain JavaScript: it is read from the QML file as it is and run here with the same moments, so that both
// keep to one rule.


function qmlFollowSpeaker() {
  const qml = readFileSync(new URL('../../gui/src/qml/StreamHud.qml', import.meta.url), 'utf8');
  const start = qml.indexOf('function followSpeaker() {');
  assert.ok(start >= 0, 'StreamHud.qml has followSpeaker');
  let depth = 0;
  let end = start;
  for (let i = qml.indexOf('{', start); i < qml.length; i++) {
    if (qml[i] === '{') depth++;
    else if (qml[i] === '}' && --depth === 0) { end = i; break; }
  }
  const body = qml.slice(qml.indexOf('{', start) + 1, end);
  // the QML item's properties are its scope; a function made here is not strict, so "with" may give it one
  // eslint-disable-next-line no-new-func
  return new Function('scope', `with (scope) {${body}}`);
}

/** The QML item's part: its webcams, who talks (by place, as strings), and whose webcam is shown since when. */
function qmlOverlay(players) {
  const run = qmlFollowSpeaker();
  const item = { camPlayers: players.filter((p) => p.camera), talking: {}, speakerSlot: -1, speakerSince: 0, Date };
  item.talk = (...slots) => {
    item.talking = Object.fromEntries(slots.map((s) => [String(s), true]));
    run(item);                         // onTalkingChanged
  };
  item.follow = () => run(item);
  return item;
}

test('desktop (StreamHud.qml): the same rule, with two and three webcams', (t) => {
  t.mock.timers.enable({ apis: ['Date'], now: 100000 });
  const h = qmlOverlay([ALEX, MIKA, LEO, AVA]);
  h.follow();
  assert.equal(h.speakerSlot, 0, 'first webcam before anybody talked');
  t.mock.timers.tick(2000);
  h.talk(1);
  assert.equal(h.speakerSlot, 1, 'Mika talks: Mika');
  h.talk();
  assert.equal(h.speakerSlot, 1, 'Mika stops: still Mika');
  t.mock.timers.tick(600);
  h.talk(0);
  assert.equal(h.speakerSlot, 1, 'Alex at 0.6 s: not yet');
  t.mock.timers.tick(900);
  h.talk(0);
  assert.equal(h.speakerSlot, 0, 'Alex at 1.5 s: Alex');
  t.mock.timers.tick(3000);
  h.talk(0, 2);
  assert.equal(h.speakerSlot, 0, 'Leo joins while Alex talks: Alex stays');
  h.talk(2);
  assert.equal(h.speakerSlot, 2, 'Alex stops, Leo goes on: Leo');
  t.mock.timers.tick(3000);
  h.talk(3);
  assert.equal(h.speakerSlot, 2, 'Ava (no webcam) talks: nothing changes');
  h.camPlayers = [ALEX, MIKA];         // Leo switches his camera off
  h.follow();                          // onCamPlayersChanged
  assert.equal(h.speakerSlot, 0, 'the one shown leaves: the first webcam');
});
