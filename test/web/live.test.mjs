// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live in the apps (web/js/live/): the desktop's producers as the live pages port them, with
// the desktop's numbers and words: viewers' text, the alerts' queue, the Twitch elements, the scenes'
// data, Twitch's EventSub messages, viewer actions and the looks' styles; and that what the pages
// load from the desktop (its OBS pages, icons and sounds) is where the apps copy it from.
// Run: node --experimental-default-type=module --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';

import { clean, money, timeMs, tier, roomLogin } from '../../web/js/live/text.js';
import { KINDS, LiveAlerts, alertDefaults, soundLevel, startNow } from '../../web/js/live/alerts.js';
import { ELEMENTS, TwitchElements, elementDefaults } from '../../web/js/live/elements.js';
import { LiveScenes, sceneDefaults, Speaker } from '../../web/js/live/scenes.js';
import { SUBSCRIPTIONS, TwitchClient, form } from '../../web/js/live/twitch.js';
import { ViewerActions, cleanAction, padOf, BUTTONS } from '../../web/js/live/actions.js';
import { DEFAULT_COLORS, mix, readable, resolvedAlertStyle } from '../../web/js/live/looks.js';
import { liveDefaults } from '../../web/js/live/store.js';

const root = new URL('../../', import.meta.url);
const read = (path) => readFileSync(new URL(path, root), 'utf8');

/** Settings with the desktop's defaults, and what is set kept. */
function values(extra = {}) {
  const stored = Object.assign({}, liveDefaults(), extra);
  const get = (k) => stored[k];
  const set = (k, v) => { stored[k] = v; };
  return { get, set, stored };
}

test("viewers' text: one line, no control characters, hidden words, cut with an ellipsis", () => {
  assert.equal(clean('  hi\tthere\n\u0007you  ', 50), 'hi there you');
  assert.equal(clean('a​b', 50), 'a b');
  assert.equal(clean('You are a Badword, badword!', 50, ['badword']), 'You are a *******, *******!');
  assert.equal(clean('abcdefghij', 5), 'abcd…');
  assert.equal(money({ value: 124000, decimal_places: 2, currency: 'EUR' }), '€1,240');
  assert.equal(money({ value: 1050, decimal_places: 2, currency: 'usd' }), '$10.50');
  assert.equal(money({ value: 500, decimal_places: 0, currency: 'CHF' }), '500 CHF');
  assert.equal(timeMs('2026-12-03T10:00:00.123456789Z'), Date.parse('2026-12-03T10:00:00.123Z'));
  assert.equal(timeMs('1700000000'), 1700000000000);
  assert.equal(timeMs(''), 0);
  assert.equal(tier('2000'), 'Tier 2');
  assert.equal(tier(''), 'Tier 1');
  assert.equal(roomLogin('Luna_Plays'), 'luna_plays');
  assert.equal(roomLogin('no way'), '');
});

function makeAlerts(extra = {}, scene = 'game', knows = false) {
  const v = values(extra);
  const sounds = [];
  const pages = [];
  let now = 1000;
  const a = new LiveAlerts({ values: v.get, now: () => now, onSound: (s) => sounds.push(s), onPage: () => pages.push(JSON.parse(JSON.stringify(a.page()))),
    sceneShown: () => scene, knowsUpright: () => knows });
  return { a, sounds, pages, v, tick: (ms) => { now += ms; a.tick(); }, setScene: (s) => { scene = s; } };
}

test('alerts come one after the other, with the desktop words, sounds and times', () => {
  const { a, sounds, pages, tick } = makeAlerts();
  a.onTwitchEvent('channel.follow', { user_name: 'luna_plays' });
  a.onTwitchEvent('channel.cheer', { user_name: 'sunny_k', bits: 500, message: 'Do the jump\nagain!' });
  assert.equal(a.shown.kind, 'follow');
  assert.equal(a.shown.label, 'New follower');
  assert.equal(a.shown.detail, 'Welcome to the room!');
  assert.equal(a.shown.initial, 'L');
  assert.equal(a.shown.seconds, 6);
  assert.equal(a.queue.length, 1);
  assert.deepEqual(sounds[0], { src: 'builtin:follow', volume: 64, here: false, stream: true, on: 'wide' });
  const p = pages[pages.length - 1];
  assert.equal(p.waiting, 1);
  assert.equal(p.next[0].icon, 'gem');
  assert.equal(p.style.entrance, 'slide');
  assert.equal(p.style.card.panel, '#120f27');
  tick(5999);
  assert.equal(a.shown.kind, 'follow');
  tick(1);
  assert.equal(a.shown.kind, 'bits');
  assert.equal(a.shown.big, '500');
  assert.equal(a.shown.bigUnit, 'bits');
  assert.equal(a.shown.message, 'Do the jump again!');
  assert.equal(a.shown.wide, true);
  assert.equal(sounds[1].src, 'builtin:bits');
  a.runTimer(false);
});

test('alerts: minimums, kinds switched off, at most 50 waiting, held during Be right back', () => {
  const { a, setScene, tick } = makeAlerts({ 'alerts/bits_min': 100 });
  a.onTwitchEvent('channel.cheer', { user_name: 'x', bits: 50 });
  assert.equal(a.shown, null);
  a.onTwitchEvent('channel.poll.begin', { title: 'Q', choices: [] });
  assert.equal(a.shown, null, 'polls are off at first');
  setScene('brb');
  for (let i = 0; i < 60; i++) a.onTwitchEvent('channel.follow', { user_name: `v${i}` });
  assert.equal(a.shown, null, 'waiting during Be right back');
  assert.equal(a.queue.length, 50);
  assert.equal(a.queue[0].data.name, 'v10');
  setScene('game');
  tick(50);
  assert.equal(a.shown.name, 'v10');
  a.clear();
  assert.equal(a.queue.length, 0);
  assert.equal(a.shown, null);
  a.runTimer(false);
});

test('alerts: a Test shows a kind that is off and is heard here; sounds follow the settings', () => {
  const { a, sounds, v } = makeAlerts({ 'alerts/poll_on': false, 'alerts/poll_sound': 'own:mine.ogg', 'alerts/sound_volume': 50 });
  a.test('poll');
  assert.equal(a.shown.kind, 'poll');
  assert.equal(a.shown.test, true);
  assert.equal(a.shown.detail, 'Warden · Hydra · Mimic');
  assert.deepEqual(sounds[0], { src: 'own:mine.ogg', volume: 40, here: true, stream: true, on: 'wide' });
  assert.equal(a.values('alerts/poll_on'), false, 'the setting stays as it was');
  v.set('alerts/follow_sound', 'none');
  assert.equal(soundLevel(v.get, 'follow'), 0);
  assert.equal(a.soundSrc('follow'), '');
  assert.equal(a.soundSrc('chat'), 'builtin:chat');
  a.runTimer(false);
});

test('alerts: which picture each kind shows on, one after the other on each, both at the same moment', () => {
  // The same cases as alertlanes.h's in test/livestream.cpp
  assert.deepEqual(startNow([], 0), []);
  assert.deepEqual(startNow([1, 1], 0), [0]);
  assert.deepEqual(startNow([1, 1, 2], 0), [0, 2]);
  assert.deepEqual(startNow([1, 2], 1), [1]);
  assert.deepEqual(startNow([2, 1], 3), []);
  assert.deepEqual(startNow([3, 1], 0), [0]);
  assert.deepEqual(startNow([3, 1, 2], 1), []);
  assert.deepEqual(startNow([2, 3, 1], 0), [0]);

  const { a, sounds, tick } = makeAlerts({ 'alerts/raid_where': 'upright', 'alerts/bits_where': 'both' }, 'game', true);
  const name = (shape) => a.page(shape).current.name || '';
  a.onTwitchEvent('channel.follow', { user_name: 'one' });
  a.onTwitchEvent('channel.raid', { from_broadcaster_user_name: 'two', viewers: 9 });
  assert.equal(name('wide'), 'one', "Twitch's on the wide picture");
  assert.equal(name('upright'), 'two', 'a raid where it was sent');
  assert.deepEqual(sounds.map((s) => s.on), ['wide', 'upright']);
  a.onTwitchEvent('channel.cheer', { user_name: 'three', bits: 500 });
  a.onTwitchEvent('channel.follow', { user_name: 'four' });
  assert.equal(a.page('wide').waiting, 2);
  assert.equal(a.page('upright').waiting, 1);
  assert.equal(a.pending(), 4);
  tick(6000);
  assert.equal(name('wide'), '', 'free, but the one for both waits for the upright picture and is not passed');
  assert.equal(name('upright'), 'two');
  tick(a.lanes[1].ms);
  assert.equal(name('wide'), 'three');
  assert.equal(name('upright'), 'three');
  assert.equal(a.pending(), 2);
  assert.equal(sounds.length, 3, 'one sound for both');
  assert.equal(sounds[2].on, 'both');
  a.skip();
  assert.equal(name('wide'), 'four');
  assert.equal(name('upright'), '');
  a.clear();
  assert.equal(a.pending(), 0);
  a.runTimer(false);
});

test('alerts: without an upright picture in the stream all of them show on the wide one', () => {
  const { a } = makeAlerts({ 'alerts/follow_where': 'upright' });
  a.onTwitchEvent('channel.follow', { user_name: 'one' });
  assert.equal(a.page('wide').current.name, 'one');
  a.clear();
  a.runTimer(false);
});

test('alerts: the chat sound at most every 1.5 s, on stream only when wanted', () => {
  const { a, sounds, tick } = makeAlerts({ 'alerts/chat_stream': true });
  a.onChatMessage();
  a.onChatMessage();
  assert.equal(sounds.length, 1);
  assert.deepEqual(sounds[0], { src: 'builtin:chat', volume: 48, here: true, stream: true, on: 'both' });
  assert.equal(a.chatCount, 1);
  tick(1500);
  a.onChatMessage();
  assert.equal(sounds.length, 2);
  a.runTimer(false);
});

test('alerts: every kind of the desktop, each with its emblem and sound there to load', () => {
  assert.equal(KINDS.length, 14);
  for (const k of KINDS) {
    assert.ok(existsSync(new URL(`gui/res/twitch/${k.icon}.svg`, root)), k.icon);
    if (k.emblem) assert.ok(existsSync(new URL(`gui/res/twitch/${k.emblem}.svg`, root)), k.emblem);
    assert.ok(existsSync(new URL(`gui/res/sounds/${k.sound}.flac`, root)), k.sound);
  }
  for (const s of ['chat', 'music-starting', 'music-brb', 'music-ending']) assert.ok(existsSync(new URL(`gui/res/sounds/${s}.flac`, root)), s);
  const d = alertDefaults();
  assert.equal(d['alerts/ad_on'], false);
  assert.equal(d['alerts/follow_on'], true);
  assert.equal(d['alerts/bits_min'], 100);
  assert.equal(d['alerts/raid_min'], 2);
});

test("the desktop's OBS pages the live pages load are there to copy", () => {
  for (const f of ['scene.js', 'scene.css', 'alerts.js', 'alerts.css', 'twitch.js', 'twitch.css']) {
    assert.ok(existsSync(new URL(`gui/res/overlay/${f}`, root)), f);
  }
  assert.ok(existsSync(new URL('gui/src/qml/scenes/AlertMotion.js', root)));
  for (const page of ['livescene.html', 'livealerts.html', 'livetwitch.html']) {
    const html = read(`web/${page}`);
    assert.match(html, /js\/live\/obsshim\.js/);
    assert.match(html, /live\/obs\//);
  }
  // The scene page reads which scene from its address: the shim puts it at /scene/current
  assert.match(read('gui/res/overlay/scene.js'), /location\.pathname\.split\('\/'\)\[2\]/);
});

function makeElements(extra = {}) {
  const v = values(extra);
  const timers = [];
  let now = 5000;
  const calls = [];
  const e = new TwitchElements({ values: v.get, set: v.set, now: () => now,
    helix: async (method, path) => { calls.push(`${method} ${path}`); return { status: 200, data: { data: [] } }; },
    setTimeout: (fn, ms) => timers.push({ fn, ms }), setInterval: () => 1, clearInterval: () => {} });
  return { e, v, timers, calls, advance: (ms) => { now += ms; } };
}

test('Twitch elements: latest ones remembered, this stream counted, recent events newest first', () => {
  const { e, v } = makeElements();
  e.onTwitchEvent('channel.follow', { user_name: 'luna_plays' });
  e.onTwitchEvent('channel.subscription.gift', { user_name: 'nightowl', total: 5, cumulative_total: 25, tier: '1000' });
  e.onTwitchEvent('channel.cheer', { user_name: 'sunny_k', user_id: '7', bits: 300 });
  e.onTwitchEvent('channel.cheer', { user_name: 'sunny_k', user_id: '7', bits: 200 });
  const d = e.current;
  assert.deepEqual(d.follower, { name: 'luna_plays', at: 5000 });
  assert.deepEqual(v.stored['twitch_latest/follower'], d.follower);
  assert.deepEqual(d.gift, { name: 'nightowl', count: 5, total: 25 });
  assert.equal(d.session.followers, 1);
  assert.equal(d.session.subs, 5);
  assert.equal(d.session.bits, 500);
  assert.deepEqual(d.session.top, { uid: '7', name: 'sunny_k', bits: 500 });
  assert.deepEqual(d.topcheer, { uid: '7', name: 'sunny_k', bits: 500, stream: true });
  assert.deepEqual(d.recent.map((r) => r.text), ['cheered 200', 'cheered 300', 'gifted 5 subs', 'followed']);
});

test('Twitch elements: the merged chat is one of them, and shows without a login at Twitch; a poll stays a little', () => {
  const { e, timers } = makeElements();
  // The lines come ready from chat.js (test/web/streamchat.test.mjs)
  e.setChat([{ from: 'tiktok', name: 'Kiki', text: 'hi' }], true, null, false);
  assert.equal(e.page().data.chat.length, 1);
  assert.equal(e.page().active, false);
  assert.equal(e.page().data.chat_live, false);
  e.setChat([{ from: 'tiktok', name: 'Kiki', text: 'hi' }], true, null, true);
  assert.equal(e.page().data.chat_live, true);
  assert.ok(e.page().sample.chat.every((m) => ['twitch', 'youtube', 'tiktok'].includes(m.from)));
  e.onTwitchEvent('channel.poll.end', { title: 'Q', status: 'completed', choices: [{ title: 'a', votes: 3 }, { title: 'b', votes: 1 }] });
  assert.equal(e.current.poll.total, 4);
  assert.equal(e.current.poll.done, true);
  const clear = timers.find((t) => t.ms === 20000);
  assert.ok(clear);
  clear.fn();
  assert.equal(e.current.poll, undefined);
});

test('Twitch elements: places as fractions, the page as the OBS page reads it', () => {
  const { e, v } = makeElements();
  assert.equal(ELEMENTS.length, 19);
  assert.equal(e.setPlace('poll_x', 0.25), true);
  assert.equal(v.stored['twitch_elements/poll_x'], 0.25);
  assert.equal(e.setPlace('nothing_x', 0.25), false);
  assert.equal(e.setPlace('poll_y', 1.5), false);
  const p = e.page();
  assert.equal(p.places.follower.on, true);
  assert.equal(p.places.gift.on, false);
  assert.equal(p.places.poll.x, 0.25);
  assert.equal(p.active, false);
  assert.equal(p.sample.viewers, 1284);
  e.setLoggedIn(true, '42');
  e.setAppLive(true);
  assert.equal(e.page().active, true);
  assert.equal(e.current.since, 5000);
  assert.equal(elementDefaults()['twitch_elements/topcheer_span'], 'stream');
});

function makeScenes(extra = {}) {
  const v = values(extra);
  let now = 1764756000000;
  const s = new LiveScenes({ values: v.get, set: v.set, now: () => now, qr: async (t) => `<svg>${t}</svg>` });
  return { s, v, advance: (ms) => { now += ms; } };
}

const STATE = {
  you: 1, mode: 'together',
  players: [
    { slot: 0, name: 'Nova', host: true, media: 1 | 16 },
    { slot: 1, name: 'Leo', media: 1 | 4 },
    { slot: 2, name: 'Mia', media: 32 | 4 | 1, avatar: 'abc' },
  ],
};

test('scenes: whoever asked to be left out is Player N, without picture or webcam; texts fill themselves in', () => {
  const { s } = makeScenes({ 'scenes/channel': 'novaplays' });
  s.session = { kind: 'guest', game: 'Astro Bot', startedAt: 1764756000000 - 75 * 60000, ownName: 'Leo' };
  s.state = STATE;
  s.avatarUrl = () => 'blob:x';
  s.camUrl = (slot) => `cam${slot}`;
  s.refresh();
  const d = JSON.parse(s.page());
  assert.deepEqual(d.players.map((p) => p.name), ['Nova', 'Leo', 'Player 3']);
  assert.equal(d.players[2].avatarUrl, '');
  assert.equal(d.players[2].camUrl, '');
  assert.equal(d.players[1].camUrl, 'cam1');
  assert.equal(d.players[0].live, true);
  assert.equal(d.texts.starting_line, 'Tonight: Astro Bot');
  assert.equal(d.texts.lobby_line, 'Hosted by Nova');
  assert.equal(d.texts.brb_line, 'Leo is away for a moment. The others are still in the room.');
  assert.equal(d.channelLine, 'twitch.tv/novaplays');
  assert.equal(d.nextLine, '');
  assert.equal(d.togetherText, '1 h 15 min');
  assert.equal(d.joinMode, 'invite');
  assert.deepEqual(d.steps, ['Ask in the chat for an invite.', 'Nova sends it to you.', 'Open it with ControlTogether or in your browser.']);
  assert.equal(d.connection[0].what, 'Host');
  assert.equal(d.inVoice, 3);
  assert.equal(d.theme.colors.ground, DEFAULT_COLORS.ground);
});

// test/streampeople.cpp has the same for the computers' apps
test('scenes: Thanks for watching names everybody once, by the name streams may show now, and nobody the host removed', () => {
  const { s } = makeScenes();
  s.session = { kind: 'host' };
  const nova = { slot: 0, name: 'Nova', host: true, media: 0 };
  const seen = (players, removed) => {
    s.state = { you: 0, players: [nova, ...players], removed };
    s.refresh();
    return JSON.parse(s.page()).seenNames;
  };
  const mia = { slot: 1, name: 'Mia', media: 0 };
  assert.deepEqual(seen([mia, { slot: 2, name: 'Leo', media: 0 }]), ['Nova', 'Mia', 'Leo']);
  // Asked to be left out later: only the number; another name: the new one
  assert.deepEqual(seen([{ ...mia, media: 32 }, { slot: 2, name: 'Leo B', media: 0 }]), ['Nova', 'Player 2', 'Leo B']);
  assert.equal(JSON.parse(s.page()).seenCount, 3);
  assert.deepEqual(seen([mia]), ['Nova', 'Mia', 'Leo B']);
  // Left by their name, back in another place, and by then they want none shown; also with the lost connection still there
  assert.deepEqual(seen([]), ['Nova', 'Mia', 'Leo B']);
  assert.deepEqual(seen([{ slot: 3, name: 'Mia', media: 32 }]), ['Nova', 'Player 4', 'Leo B']);
  seen([{ slot: 2, name: 'Leo B', media: 0 }, { slot: 5, name: 'Leo B', media: 32 }]);
  assert.deepEqual(seen([{ slot: 5, name: 'Leo B', media: 32 }]), ['Nova', 'Player 4', 'Player 6']);
  // Removed by the host, also while left out; let in again under that name: there again
  const rude = { slot: 1, name: 'Rude', media: 0 };
  assert.ok(seen([rude], []).includes('Rude'));
  assert.deepEqual(seen([], ['Rude']), ['Nova', 'Player 4', 'Player 6']);
  assert.ok(seen([rude], ['Rude']).includes('Rude'));
  assert.ok(seen([{ slot: 1, name: 'Other', media: 32 }], ['Rude']).includes('Player 2'));
  assert.deepEqual(seen([], ['Rude', 'Other']), ['Nova', 'Player 4', 'Player 6']);
  // The connection is made again: who was there stays
  s.state = null;
  s.session = { kind: 'host', reconnecting: true };
  s.refresh();
  assert.deepEqual(JSON.parse(s.page()).seenNames, ['Nova', 'Player 4', 'Player 6']);
});

test('scenes: a line whose placeholder has nothing to say is left out', () => {
  const { s } = makeScenes();
  s.session = { kind: 'console', game: '' };
  s.state = { you: 0, players: [{ slot: 0, name: 'Nova', host: true, media: 0 }] };
  s.refresh();
  const d = JSON.parse(s.page());
  assert.equal(d.texts.starting_line, '');
  assert.equal(d.texts.starting_title, 'Starting soon');
  assert.equal(d.connection[0].what, 'Console');
});

test('scenes: a public room with browsers shows the page and its QR code; the countdown runs', async () => {
  const { s, advance } = makeScenes({ 'scenes/countdown_minutes': 2 });
  s.session = { kind: 'host', game: 'Astro Bot', room: { title: 'Late night', public: true, browsers: true, maxPlayers: 5, policy: 0 } };
  s.state = STATE;
  s.show('starting');
  let d = JSON.parse(s.page());
  assert.equal(d.scene, 'starting');
  assert.equal(d.countdown, '02:00');
  assert.equal(d.joinMode, 'web');
  assert.equal(d.joinShown, 'play.controltogether.com');
  assert.equal(d.steps[1], 'Pick “Late night” under Public rooms.');
  assert.equal(d.freePlaces, 2);
  await new Promise((r) => setTimeout(r, 0));
  d = JSON.parse(s.page());
  assert.ok(d.qr.startsWith('data:image/svg+xml'));
  advance(61000);
  s.refresh();
  d = JSON.parse(s.page());
  assert.equal(d.countdown, '00:59');
  advance(60000);
  s.refresh();
  assert.equal(JSON.parse(s.page()).countdownDone, true);
});

test('scenes: the viewer queue\'s card, for the host, for a guest who runs the queue, and for nobody else', () => {
  const line = Array.from({ length: 5 }, (_, i) => ({ name: `v${i}` }));
  const queue = { on: true, link: 'https://play.controltogether.com/r/nova', seats: 2, playing: [{ name: 'luna' }], line };
  const card = (session, readsChat = false) => {
    const { s } = makeScenes();
    s.session = session;
    s.readsChat = readsChat;
    s.state = STATE;
    s.refresh();
    return JSON.parse(s.page());
  };
  // The host itself
  let d = card({ kind: 'host', room: { queue } });
  assert.equal(d.queue.title, 'Play with Nova');
  assert.equal(d.joinMode, 'queue');
  assert.equal(d.queue.more, 2);
  // A guest the host lets run it (from 1.4.2): that guest's own name; the line is cut, the count is not
  d = card({ kind: 'guest', ownName: 'Leo', room: { queue: { ...queue, remote: true, hostName: 'Nova', lineCount: 140 } } });
  assert.equal(d.queue.title, 'Play with Leo');
  assert.equal(d.joinMode, 'queue');
  assert.deepEqual(d.queue.next, ['v0', 'v1', 'v2']);
  assert.equal(d.queue.more, 137);
  // The host's own stream meanwhile: the guest's name, whose viewers they are
  d = card({ kind: 'host', room: { queue: { ...queue, managerSlot: 1, managerName: 'Leo' } } });
  assert.equal(d.queue.title, 'Play with Leo');
  assert.equal(d.queue.chat, false);
  // "!join" only where a chat is read: one's own; on the host's stream meanwhile that guest's, as the host's app heard
  d = card({ kind: 'host', room: { queue } }, true);
  assert.equal(d.queue.then, 'Then type !join and the code from the page in chat');
  assert.equal(d.steps[1], 'Type !join and the code from the page in chat.');
  d = card({ kind: 'guest', ownName: 'Leo', room: { queue: { ...queue, remote: true, hostName: 'Nova', chatRead: true } } }, true);
  assert.equal(d.queue.then, 'Then type !join and the code from the page in chat');
  const managed = { ...queue, managerSlot: 1, managerName: 'Leo' };
  d = card({ kind: 'host', room: { queue: { ...managed, chatRead: true } } });
  assert.equal(d.queue.then, 'Then type !join and the code from the page in Leo\'s chat');
  d = card({ kind: 'host', room: { queue: { ...managed, chatRead: false } } }, true);
  assert.equal(d.queue.then, 'Keep the page open: it joins by itself when it is your turn');
  // Who is in the room and asked to be left out of streams has no name on the card either (Mia, place 2)
  d = card({ kind: 'host', room: { queue: { ...queue, managerSlot: 2, managerName: 'Mia', chatRead: true, playing: [{ name: 'mia_m', slot: 2 }, { name: 'luna', slot: 0 }] } } });
  assert.equal(d.queue.title, 'Play with Player 3');
  assert.equal(d.queue.then, 'Then type !join and the code from the page in Player 3\'s chat');
  assert.deepEqual(d.queue.playing, ['Player 3', 'luna']);
  // A host before 1.4.5 only says whose Twitch chat
  d = card({ kind: 'host', room: { queue: { ...managed, chatOf: 'leo_tv' } } });
  assert.equal(d.queue.chat, true);
  // Any other guest: no card
  d = card({ kind: 'guest', ownName: 'Leo', room: { queue } });
  assert.deepEqual(d.queue, {});
  assert.notEqual(d.joinMode, 'queue');
});

test('scenes: Technical difficulties by itself while the connection is made again; Just talk opens on the lobby', () => {
  const { s } = makeScenes();
  s.session = { kind: 'guest', reconnecting: true };
  s.refresh();
  assert.equal(s.shown(), 'difficulties');
  s.session = { kind: 'guest', justTalk: true };
  s.refresh();
  assert.equal(s.shown(), 'lobby');
  s.show('game');
  s.refresh();
  assert.equal(s.shown(), 'game', 'only once a session');
});

test("scenes: the music is the scene's own track, or the player's files", () => {
  const { s, v } = makeScenes();
  s.show('brb');
  assert.deepEqual(s.music(), { scene: 'brb', src: ['builtin:music-brb'], fallback: 'builtin:music-brb', shuffle: false, volume: 70 });
  v.set('scenes/music_brb_source', 'own');
  v.set('scenes/music_brb_files', ['own:a.mp3', 'own:b.flac']);
  assert.deepEqual(s.music().src, ['own:a.mp3', 'own:b.flac']);
  s.show('play');
  assert.equal(s.music(), null);
  assert.equal(sceneDefaults()['scenes/music_starting_volume'], 70);
});

test('the lobby: who talks is big, on to another one only after a moment', () => {
  const sp = new Speaker();
  sp.update([2], [1, 2, 3], 0);
  assert.equal(sp.slot, 2);
  sp.update([3], [1, 2, 3], 1000);
  assert.equal(sp.slot, 2);
  sp.update([3], [1, 2, 3], 1600);
  assert.equal(sp.slot, 3);
  sp.update([], [1, 2], 2000);
  assert.equal(sp.slot, -1);
});

class FakeSocket {
  constructor(url) {
    this.url = url;
    FakeSocket.made.push(this);
  }

  close() { this.closed = true; }
}
FakeSocket.made = [];

test("Twitch: EventSub's welcome subscribes to the desktop's events; notifications come through", async () => {
  const v = values({ 'twitch/login': 'nova', 'twitch/user_id': '42' });
  const requests = [];
  const events = [];
  const client = new TwitchClient({
    values: v.get, set: v.set, WebSocket: FakeSocket,
    http: async (method, url, headers, body) => {
      requests.push({ method, url, headers, body });
      if (url.endsWith('/oauth2/validate')) return { status: 200, body: JSON.stringify({ login: 'nova', user_id: '42' }) };
      return { status: 202, body: '{}' };
    },
    loadTokens: async () => ({ access: 'secret-access', refresh: 'secret-refresh' }),
    saveTokens: () => {},
    onEvent: (type, e) => events.push([type, e]),
  });
  await client.start();
  assert.equal(client.state, 'logged_in');
  const socket = FakeSocket.made[FakeSocket.made.length - 1];
  assert.equal(socket.url, 'wss://eventsub.wss.twitch.tv/ws');
  socket.onmessage({ data: JSON.stringify({ metadata: { message_type: 'session_welcome' },
    payload: { session: { id: 'S1', keepalive_timeout_seconds: 10 } } }) });
  assert.equal(client.events, 'on');
  await new Promise((r) => setTimeout(r, 0));
  const subs = requests.filter((r) => r.url.endsWith('/eventsub/subscriptions'));
  assert.equal(subs.length, SUBSCRIPTIONS.length);
  const raid = JSON.parse(subs.find((r) => JSON.parse(r.body).type === 'channel.raid').body);
  assert.deepEqual(raid.condition, { to_broadcaster_user_id: '42' });
  const follow = JSON.parse(subs.find((r) => JSON.parse(r.body).type === 'channel.follow').body);
  assert.deepEqual(follow.condition, { broadcaster_user_id: '42', moderator_user_id: '42' });
  assert.equal(follow.transport.session_id, 'S1');
  assert.equal(subs[0].headers['Client-Id'], 'r6c2otmrwul0sevqxk9nb9fzmnlkwk');
  assert.equal(subs[0].headers.Authorization, 'Bearer secret-access');
  socket.onmessage({ data: JSON.stringify({ metadata: { message_type: 'notification', subscription_type: 'stream.online' },
    payload: { event: { started_at: '2026-12-03T10:00:00Z' } } }) });
  assert.equal(client.channelLive, true);
  v.set('twitch/show_in_rooms', true);
  assert.equal(client.roomStream(), 'nova');
  assert.equal(events[0][0], 'stream.online');
  // Twitch moves the connection: the new address, the same subscriptions
  socket.onmessage({ data: JSON.stringify({ metadata: { message_type: 'session_reconnect' },
    payload: { session: { reconnect_url: 'wss://eventsub.wss.twitch.tv/ws?reconnect=1' } } }) });
  const next = FakeSocket.made[FakeSocket.made.length - 1];
  assert.notEqual(next, socket);
  assert.equal(socket.closed, true);
  const before = requests.length;
  next.onmessage({ data: JSON.stringify({ metadata: { message_type: 'session_welcome' }, payload: { session: { id: 'S2' } } }) });
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(requests.length, before, 'no new subscriptions after a move');
  client.close();
});

test('Twitch: the device code login asks with the desktop scopes, as a form', async () => {
  assert.equal(form({ a: 'x y', b: 'ä' }), 'a=x%20y&b=%C3%A4');
  const v = values();
  const sent = [];
  const client = new TwitchClient({ values: v.get, set: v.set, WebSocket: FakeSocket,
    http: async (method, url, headers, body) => {
      sent.push({ url, headers, body });
      return { status: 200, body: JSON.stringify({ device_code: 'D', user_code: 'ABCD-EFGH', verification_uri: 'https://www.twitch.tv/activate?x', interval: 5, expires_in: 1800 }) };
    },
    loadTokens: async () => null, saveTokens: () => {} });
  await client.logIn();
  assert.equal(client.state, 'code');
  assert.equal(client.userCode, 'ABCD-EFGH');
  assert.equal(sent[0].url, 'https://id.twitch.tv/oauth2/device');
  assert.equal(sent[0].headers['Content-Type'], 'application/x-www-form-urlencoded');
  assert.match(decodeURIComponent(sent[0].body), /user:read:chat/);
  client.close();
});

test('Twitch: writing in the chat, only with a login that allows it', async () => {
  const v = values();
  const sent = [];
  let scopes = ['user:read:chat'];
  let answer = { data: [{ is_sent: true }] };
  const client = new TwitchClient({ values: v.get, set: v.set, WebSocket: FakeSocket,
    http: async (method, url, headers, body) => {
      sent.push({ method, url, body });
      return { status: 200, body: JSON.stringify(url.includes('/validate') ? { login: 'nova', user_id: '42', scopes } : answer) };
    },
    loadTokens: async () => ({ access: 'A', refresh: 'R' }), saveTokens: () => {} });
  client.access = 'A';
  await client.validate(false);
  // A login from before 1.4.5 reads only
  assert.match(await client.sendChat('hi'), /no chat the app can write in/);
  scopes = ['user:read:chat', 'user:write:chat'];
  await client.validate(false);
  assert.equal(await client.sendChat('  hi\n all '), '');
  const last = sent[sent.length - 1];
  assert.equal(last.method, 'POST');
  assert.match(last.url, /\/chat\/messages$/);
  assert.deepEqual(JSON.parse(last.body), { broadcaster_id: '42', sender_id: '42', message: 'hi all' });
  answer = { data: [{ is_sent: false, drop_reason: { message: 'Too fast.' } }] };
  assert.equal(await client.sendChat('again'), 'Too fast.');
  client.close();
});

test('viewer actions: the action that fits, cooldowns, the limit per minute, the press', async () => {
  const v = values({ 'twitch_actions/enabled': true });
  const presses = [];
  const helix = [];
  let now = 100000;
  const actions = new ViewerActions({ values: v.get, set: v.set, now: () => now, userId: () => '42', loggedIn: () => true, hasGame: () => true,
    helix: async (m, p, b) => { helix.push([m, p, b]); return { status: 200, data: {} }; }, press: (pad, ms) => presses.push([pad, ms]) });
  v.set('twitch_actions/list', [
    cleanAction({ id: 'a', trigger: 'bits', min: 100, input: 'cross', cooldown: 0, hold: 50 }),
    cleanAction({ id: 'b', trigger: 'bits', min: 500, input: 'ls_up', cooldown: 0, hold: 50 }),
    cleanAction({ id: 'c', trigger: 'points', reward: 'R1', input: 'triangle', hold: 50 }),
  ]);
  actions.onTwitchEvent('channel.cheer', { user_name: 'x', bits: 600 });
  assert.deepEqual(presses[0], [{ buttons: 0, l2: 0, r2: 0, lx: 0, ly: -0x7fff, rx: 0, ry: 0 }, 50]);
  await new Promise((r) => setTimeout(r, 250));
  actions.onTwitchEvent('channel.channel_points_custom_reward_redemption.add', { id: 'RED', user_name: 'y', reward: { id: 'R1' } });
  assert.equal(presses[presses.length - 1][0].buttons, BUTTONS.triangle);
  await new Promise((r) => setTimeout(r, 250));
  // The rewards' own sync may come in between on a busy machine: look for the redemption's answer
  const fulfilled = ['PATCH', '/channel_points/custom_rewards/redemptions?broadcaster_id=42&reward_id=R1&id=RED', { status: 'FULFILLED' }];
  assert.ok(helix.some((h) => JSON.stringify(h) === JSON.stringify(fulfilled)), JSON.stringify(helix));
  v.set('twitch_actions/per_minute', 1);
  now += 61000;
  actions.onTwitchEvent('channel.cheer', { user_name: 'x', bits: 150 });
  actions.onTwitchEvent('channel.cheer', { user_name: 'x', bits: 150 });
  assert.match(actions.lastText, /not run: Too many at once/);
  assert.deepEqual(padOf('r2'), { buttons: 0, l2: 0, r2: 255, lx: 0, ly: 0, rx: 0, ry: 0 });
  assert.equal(cleanAction({ input: 'nope' }).title, 'Press ✕');
  await new Promise((r) => setTimeout(r, 250));
});

test("looks: the app's own alert style exactly, and a look's colours mixed as the desktop does", () => {
  const own = resolvedAlertStyle(null);
  assert.equal(own.look, false);
  assert.equal(own.entrance, 'slide');
  assert.equal(own.particles, 'sparkles');
  assert.deepEqual(own.particleColors, ['#ffd6e8', '#b8f9ff', '#efe7ff', '#fde4a8']);
  assert.equal(own.skin.on, false);
  assert.equal(own.skin.layout, 'plaque');
  assert.deepEqual(own.skin.frame.slice, [48, 48, 48, 48]);
  assert.equal(own.skin.chip.text, '#ffffff');
  const look = resolvedAlertStyle({ id: 'neon', version: 2, colors: { panel: '#000000', accent: '#ffffff', accent2: '#ff0000' },
    alerts: { entrance: 'pop', speed: 9, kinds: { follow: ['#111111', '#222222', '#333333'], nope: ['#1', '#2', '#3'] } } });
  assert.equal(look.entrance, 'pop');
  assert.equal(look.speed, 1.6);
  assert.deepEqual(Object.keys(look.kinds), ['follow']);
  assert.equal(look.card.bubble, mix('#000000', '#ffffff', 0.2));
  assert.equal(look.card.bubble, '#333333');
  assert.equal(look.card.timesInk, readable('#ff0000', DEFAULT_COLORS.shade));
  assert.equal(look.skin.v, 'neon-2');
});

test('settings: every desktop key with its default', () => {
  const d = liveDefaults();
  assert.equal(d['live/quality'], '720p30');
  assert.equal(d['live/video_kbps'], 0);
  assert.equal(d['live/leave_me_out'], false);
  assert.equal(d['twitch/show_in_rooms'], false);
  assert.equal(d['twitch_actions/per_minute'], 6);
  assert.equal(d['scenes/starting_title'], 'Starting soon');
  assert.equal(d['twitch_elements/follower_x'], 1.0);
});
