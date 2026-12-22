// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's parts and presses in the phones' live stream (web/js/live/companion.js), in the desktop app's words.

import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { LiveCompanion, PRESSES } from '../../web/js/live/companion.js';
import { StreamChat } from '../../web/js/live/chat.js';
import { LiveAlerts } from '../../web/js/live/alerts.js';
import { LiveSettings } from '../../web/js/live/store.js';

const read = (path) => readFileSync(new URL(`../../${path}`, import.meta.url), 'utf8');

function make(extra = {}) {
  const settings = new LiveSettings(() => {});
  const posts = [];
  const did = [];
  const o = {
    values: settings.get, set: settings.set,
    scenes: { scene: 'game', shown() { return this.scene; }, show(id) { this.scene = id; }, restartCountdown() { did.push('countdown'); } },
    alerts: new LiveAlerts({ values: settings.get }),
    elements: { current: {} },
    chat: new StreamChat({}),
    platforms: () => [{ id: 'twitch', name: 'Twitch', state: 'on', line: 'nova', writes: true }],
    queueLink: () => 'https://q',
    send: async (text) => { did.push(`send ${text}`); return text === 'no' ? 'Twitch did not take it.' : ''; },
    testChat: () => did.push('test'),
    redeemed: () => [],
    picture: async (url) => `data:${url}`,
    post: (m) => posts.push(m),
    setTimeout: (fn) => { posts.timer = fn; },
    ...extra,
  };
  return { c: new LiveCompanion(o), o, settings, posts, did };
}

test('whoever comes gets everything, afterwards what changed', () => {
  const { c, o, posts } = make();
  c.changed();
  assert.equal(posts.length, 0); // nobody is there
  c.watch(true);
  assert.deepEqual(Object.keys(posts[0].parts), ['scenes', 'alerts', 'overlays', 'looks', 'chat']);
  assert.deepEqual(posts[0].can, PRESSES);
  assert.deepEqual(posts[0].messages, []);
  c.say();
  assert.equal(posts.length, 1);
  o.elements.current.viewers = 12;
  c.changed();
  c.changed();
  posts.timer();
  assert.equal(posts.length, 2);
  assert.deepEqual(Object.keys(posts[1].parts), ['scenes']);
  assert.equal(posts[1].parts.scenes.viewers, 12);
  assert.ok(!('can' in posts[1]) && !('messages' in posts[1]));
});

test('the presses do what they say', async () => {
  const { c, o, settings, did } = make();
  assert.equal(await c.press('scene', { id: 'brb' }), '');
  assert.equal(o.scenes.scene, 'brb');
  assert.match(await c.press('scene', { id: 'nowhere' }), /no such scene/);
  assert.equal(o.scenes.scene, 'brb');
  await c.press('countdown');
  await c.press('alert-pause', { on: true });
  assert.equal(c.alerts().paused, true);
  await c.press('alert-test', { kind: 'follow' });
  assert.equal(c.alerts().waiting, 1);
  await c.press('alert-pause', { on: false });
  assert.match(c.alerts().now, /^luna_plays · ./);
  assert.equal(c.alerts().waiting, 0);
  o.alerts.clear();
  assert.equal(c.alerts().now, '');
  assert.equal(await c.press('overlay', { id: 'element:recent', on: true }), '');
  assert.equal(settings.get('twitch_elements/recent_show'), true);
  assert.match(await c.press('overlay', { id: 'element:nothing', on: true }), /no such/);
  assert.equal(await c.press('overlay', { id: 'live:overlays', on: false }), '');
  assert.equal(c.overlays()[0].on, false);
  assert.equal(await c.press('chat-send', { text: '  hello ' }), '');
  assert.equal(await c.press('chat-send', { text: 'no' }), 'Twitch did not take it.');
  assert.equal(await c.press('chat-send', { text: '  ' }), '');
  await c.press('chat-test');
  assert.deepEqual(did, ['countdown', 'send hello', 'send no', 'test']);
  assert.match(await c.press('fly', {}), /does not know/);
});

test('browser sources and the upright chat, where there are any', async () => {
  const { c, settings } = make();
  assert.ok(!c.overlays().some((x) => x.id === 'live:upright_chat' || x.id.startsWith('source:')));
  settings.set('live/places', JSON.stringify([{ id: 'a', service: 'tiktok', name: 'TikTok', on: true, shape: 'upright', server: '' }]));
  settings.set('sources/list', JSON.stringify([{ id: 's1', address: 'https://example.org/tips', on: true, name: 'Tip jar' }, { id: 's2', overlay: 'chat', on: true }]));
  assert.equal(c.overlays().find((x) => x.id === 'live:upright_chat').on, true);
  assert.deepEqual(c.overlays().filter((x) => x.id.startsWith('source:')).map((x) => [x.id, x.name, x.on]), [['source:s1', 'Tip jar', true]]);
  await c.press('overlay', { id: 'source:s1', on: false });
  assert.equal(c.overlays().find((x) => x.id === 'source:s1').on, false);
  assert.equal(JSON.parse(settings.get('sources/list')).length, 2);
});

test('the looks that may be used, their pictures once they are made', async () => {
  const { c, settings, posts } = make();
  const look = (id, name, licensee) => ({ id, name, version: 1, licensee, colors: { accent: '#112233', accent2: '#445566' }, files: ['preview.jpg'] });
  settings.set('scenes/installed_looks', { coffee: look('coffee', 'Coffee', ''), gold: look('gold', 'Gold', '0123456789abcdef') });
  c.watch(true);
  assert.deepEqual(c.looks().list.map((l) => l.id), ['', 'coffee']); // a membership's waits for its key
  await new Promise((r) => setImmediate(r));
  if (c.looks().list[1].pic) assert.match(c.looks().list[1].pic, /^data:\/look\/coffee\//);
  assert.equal(await c.press('look', { id: 'coffee' }), '');
  assert.equal(c.looks().now, 'coffee');
  assert.match(await c.press('look', { id: 'gold' }), /not here/);
  assert.ok(posts.length >= 1);
});

test('no chat, no page for it', () => {
  const { c } = make({ platforms: () => [{ id: 'twitch', name: 'Twitch', state: 'off', writes: false }] });
  assert.equal(c.chat(), null);
  assert.ok(!c.can().includes('chat-send'));
});

test('the presses are the desktop app\'s, and its words too', () => {
  const app = read('gui/src/appcompanion.cpp');
  for (const what of PRESSES) assert.ok(app.includes(`"${what}"`), what);
  const { c } = make();
  for (const o of c.overlays().filter((x) => x.id.startsWith('live:'))) assert.ok(app.includes(o.name) && app.includes(o.sub), o.name);
});

// ---- the display on one's own picture, and the emotes (web/js/companion/display.js)

test('the display\'s part, in the desktop app\'s words', async () => {
  globalThis.window = globalThis.window || { addEventListener() {} };
  const { HUD_KEYS, HUD_PRESETS, PresetSettings } = await import('../../web/js/presets.js');
  const { displayOverlays, displayPart, pressDisplay, emotesPart } = await import('../../web/js/companion/display.js');
  const app = read('gui/src/appcompanion.cpp');
  const settings = new PresetSettings('hud-test', HUD_KEYS, HUD_PRESETS);
  for (const o of displayOverlays(settings)) assert.ok(app.includes(`{ "${o.id.slice(4)}", tr("${o.name}") }`), o.id);
  assert.equal(pressDisplay(settings, 'overlay', { id: 'hud:pads_show', on: true }), '');
  assert.equal(displayOverlays(settings).find((o) => o.id === 'hud:pads_show').on, true);
  assert.match(pressDisplay(settings, 'overlay', { id: 'hud:skin', on: true }), /no such/);
  assert.equal(displayPart(settings).now, 0);
  assert.equal(pressDisplay(settings, 'display', { index: 6 }), '');
  assert.equal(displayPart(settings).now, 6);
  assert.equal(displayOverlays(settings).find((o) => o.id === 'hud:players_show').on, false);
  pressDisplay(settings, 'display', { index: 99 });
  assert.equal(displayPart(settings).now, 6);
  const emotes = emotesPart(['free', 'not-here']);
  assert.equal(emotes.length, 8);
  assert.deepEqual(emotes[0], { pack: 'free', packName: 'Free', index: 0, id: 'gg', name: 'GG' });
  for (const e of emotes) assert.ok(app.includes(`{ "${e.id}", tr("${e.name}") }`), e.id);
});
