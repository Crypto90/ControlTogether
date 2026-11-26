// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page's connecting screen (web/js/connectscreen.js), as the app's (qml/connect/ConnectScene.qml):
// which state it shows when, with which words, and that the first picture fades it into the game.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { bigCover, connectChange, connectPhase, connectView, deviceOf, isTalk, keysOf } from '../../web/js/connectscreen.js';

const PS5 = { codec: 1, width: 1920, height: 1080, fps: 60, ps5: true, source: 0, asleep: false };
const PS4 = { ...PS5, ps5: false, codec: 0 };
const COMPUTER = { ...PS5, source: 1 };
const TALK = { codec: 0, width: 0, height: 0, fps: 0, ps5: false, source: 1, asleep: false };

/** Let in, on the stage, the picture on its way. */
const JOINED = { failed: false, stage: true, talk: false, asleep: false, waking: false, picture: true, pictureSeen: false };

test('let in, the screen waits for the first picture, then fades into the game', () => {
  const before = connectPhase(JOINED);
  assert.equal(before, 'joining');
  const after = connectPhase({ ...JOINED, pictureSeen: true });
  assert.equal(after, '');
  assert.equal(connectChange(before, after), 'fade', 'the first picture fades it out, with the slight zoom');
  assert.equal(connectChange('', ''), '', 'nothing to do once it is gone');
  assert.equal(connectChange('', 'joining'), 'show');
});

test('other ways out of it go at once, without the fade', () => {
  assert.equal(connectChange('asleep', ''), 'hide');
  assert.equal(connectChange('controller', ''), 'hide');
  assert.equal(connectChange('failed', ''), 'hide');
  // Leaving the stage for the front page
  assert.equal(connectPhase({ ...JOINED, stage: false }), '');
});

test('which state: failed first, then asleep or waking, the controller only, joining', () => {
  assert.equal(connectPhase({ ...JOINED, failed: true, stage: false }), 'failed', 'also once the session is gone');
  assert.equal(connectPhase({ ...JOINED, asleep: true }), 'asleep');
  assert.equal(connectPhase({ ...JOINED, asleep: true, waking: true }), 'waking');
  assert.equal(connectPhase({ ...JOINED, asleep: true, pictureSeen: true }), 'asleep', 'a picture seen before does not hide it');
  assert.equal(connectPhase({ ...JOINED, picture: false }), 'controller');
  assert.equal(connectPhase({ ...JOINED, picture: false, pictureSeen: true }), 'controller');
});

test('Just talk never gets stuck on it: no picture comes there', () => {
  assert.ok(isTalk(TALK));
  assert.ok(!isTalk(COMPUTER) && !isTalk(PS5) && !isTalk(null));
  assert.equal(connectPhase({ ...JOINED, talk: true }), '');
  assert.equal(connectPhase({ ...JOINED, talk: true, picture: false }), '');
  assert.equal(connectPhase({ ...JOINED, talk: true, asleep: true }), '');
});

test('joining: the app\'s title, the game and the room\'s title, and the two steps', () => {
  const v = connectView('joining', { host: 'Mara', game: 'Neon Rally', title: 'Friday racing', stream: PS5, menuKeys: 'Ctrl+O' });
  assert.equal(v.mode, 'joining');
  assert.equal(v.title, 'Joining Mara’s room');
  assert.equal(v.subtitle, 'Neon Rally · Friday racing');
  assert.deepEqual(v.steps, ['Mara let you in', 'The picture comes']);
  assert.equal(v.step, 1, 'let in is done, the picture is what comes now');
  assert.equal(v.hostName, 'Mara');
  assert.equal(v.device, 'ps5');
  assert.deepEqual(v.hints, [{ keys: ['Ctrl', 'O'], label: 'Stream menu' }]);
  assert.deepEqual(v.actions, []);
});

test('joining with nothing known of the room: whose console it is', () => {
  assert.equal(connectView('joining', { host: 'Lea', stream: PS4 }).subtitle, 'Lea’s PS4');
  assert.equal(connectView('joining', { host: 'Lea', stream: COMPUTER }).subtitle, 'Lea’s computer');
  // A room titled like its game says it once
  assert.equal(connectView('joining', { host: 'Lea', game: 'Forest Quest', title: 'Forest Quest', stream: PS5 }).subtitle, 'Forest Quest');
  const nameless = connectView('joining', { stream: PS5 });
  assert.equal(nameless.title, 'Joining the host’s room');
  assert.equal(nameless.hostName, '', 'no initial without a name');
});

test('the game\'s picture behind only from Sony\'s image server, a little larger', () => {
  const sony = 'https://image.api.playstation.com/vulcan/ap/rnd/202301/0101/abc.png';
  assert.equal(bigCover(`${sony}?w=192`), `${sony}?w=480`);
  assert.equal(bigCover(sony), `${sony}?w=480`);
  assert.equal(bigCover('https://example.com/x.png'), '');
  assert.equal(bigCover('http://image.api.playstation.com/x.png'), '');
  assert.equal(bigCover('https://image.api.playstation.com/x.png?w=192&x=1'), '');
  assert.equal(bigCover(undefined), '');
  assert.equal(connectView('joining', { host: 'Mara', cover: `${sony}?w=192`, stream: PS5 }).cover, `${sony}?w=480`);
  assert.equal(connectView('joining', { host: 'Mara', cover: 'https://evil.example/a.png', stream: PS5 }).cover, '');
});

test('the device: the host\'s PS5 or PS4, or a computer\'s screen', () => {
  assert.equal(deviceOf(PS5), 'ps5');
  assert.equal(deviceOf(PS4), 'ps4');
  assert.equal(deviceOf(COMPUTER), 'screen');
  assert.equal(deviceOf({ ...PS5, source: 2 }), 'screen', 'the Xbox app on the host\'s computer');
  assert.equal(deviceOf(null), 'ps5');
});

test('the stream menu\'s shortcut, one key cap each', () => {
  assert.deepEqual(keysOf('⌘O'), ['⌘', 'O']);
  assert.deepEqual(keysOf('Ctrl+O'), ['Ctrl', 'O']);
  assert.deepEqual(keysOf('L1+R1+Options'), ['L1', 'R1', 'Options']);
  assert.deepEqual(keysOf('PS'), ['PS']);
  assert.deepEqual(keysOf(''), []);
  assert.deepEqual(connectView('joining', { host: 'Mara', stream: PS5, menuKeys: 'L1+R1+Options' }).hints[0].keys, ['L1', 'R1', 'Options']);
});

test('asleep and waking: the app\'s words, and who may wake it', () => {
  const may = connectView('asleep', { stream: PS5, mayWake: true, menuKeys: 'Ctrl+O' });
  assert.equal(may.title, 'The console is asleep');
  assert.equal(may.subtitle, 'The room stays. To play on, wake the console: Ctrl+O opens the stream menu.');
  assert.deepEqual(may.steps, []);
  assert.equal(connectView('asleep', { stream: PS5 }).subtitle, 'The room stays. The host can wake the console.');
  const waking = connectView('waking', { stream: PS5 });
  assert.equal(waking.title, 'Waking the console…');
  assert.deepEqual(waking.steps, ['Waking it', 'Reaching the console', 'Starting the picture']);
  assert.equal(waking.step, 0);
});

test('controller only: the app\'s words for no picture here', () => {
  const own = connectView('controller', { stream: PS5, controllerOnly: true });
  assert.equal(own.title, 'Controller only');
  assert.match(own.subtitle, /^Controller only: no picture and sound here\. Your controller plays along\.\nTo get picture and sound: stream menu → Picture and sound\.$/);
  assert.equal(connectView('controller', { stream: PS5, controllerOnly: false }).subtitle,
    'This browser cannot show the picture. Your controller plays along.');
  assert.equal(own.hints[0].label, 'Stream menu');
});

test('failed: why, and the page\'s way back (Join again with Return, Back with Escape)', () => {
  const v = connectView('failed', { stream: PS5, failure: { title: 'The connection was lost', text: 'The connection to the host was lost.' }, retry: true });
  assert.equal(v.title, 'The connection was lost');
  assert.equal(v.subtitle, 'The connection to the host was lost.');
  assert.deepEqual(v.steps, []);
  assert.deepEqual(v.hints, [], 'no keys at the foot: the buttons say them');
  assert.deepEqual(v.actions, [
    { id: 'retry', label: 'Join again', key: 'Enter', primary: true },
    { id: 'back', label: 'Back', key: 'Esc', primary: false },
  ]);
  // Without an invite to join again, Back is the one way
  assert.deepEqual(connectView('failed', { failure: { title: 'x', text: '' } }).actions, [
    { id: 'back', label: 'Back', key: 'Enter', primary: true },
  ]);
});
