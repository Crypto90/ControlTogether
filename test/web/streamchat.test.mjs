// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The merged chat's core (web/js/live/chat.js), the same file in all four apps: what each platform sends becomes one
// kind of message, what goes stays gone, what the stream may show, !join from every chat, what a voice says.

import assert from 'node:assert/strict';
import test from 'node:test';
import { readFileSync } from 'node:fs';
import * as C from '../../web/js/live/chat.js';

const twitch = (text, more = {}) => C.readTwitch('channel.chat.message', { message_id: 'm1', chatter_user_id: '77', chatter_user_login: 'luna_plays',
  chatter_user_name: 'Luna_Plays', color: '#1E90FF', message: { text }, badges: [{ set_id: 'founder' }, { set_id: 'premium' }], ...more }, 1000, 1);
const youtube = (snippet, more = {}) => C.readYouTube({ id: 'y1', snippet, authorDetails: { channelId: 'UCabcdefghijklmnopqrstuv', displayName: '@theo', ...more } }, 1000);

test('each platform\'s message becomes the same kind of message', () => {
  assert.deepEqual(twitch('  hello\n there ').add, { key: 'twitch:m1', from: 'twitch', id: 'm1', uid: '77', login: 'luna_plays', name: 'Luna_Plays',
    color: '#1E90FF', text: 'hello there', badges: ['sub'], kind: 'say', what: '', at: 1000 });
  const y = youtube({ type: 'textMessageEvent', textMessageDetails: { messageText: 'who is player two?' } }, { isChatModerator: true }).add;
  assert.equal(y.key, 'youtube:y1');
  assert.deepEqual([y.name, y.login, y.badges, y.text], ['@theo', 'theo', ['mod'], 'who is player two?']);
  const t = C.readTikTok({ event: 'chat', data: { username: 'kiki.plays', nickname: 'Kiki', message: 'hi', roles: { subscriber: true } } }, 1000, 4).add;
  assert.deepEqual([t.key, t.uid, t.name, t.badges], ['tiktok:e4', 'kiki.plays', 'Kiki', ['sub']]);
  // Nothing written, nothing known
  assert.equal(twitch('   '), null);
  assert.equal(C.readTwitch('channel.poll.begin', {}, 1, 1), null);
  assert.equal(C.readYouTube({}, 1), null);
  assert.equal(C.readTikTok({ event: 'join', data: { username: 'a' } }, 1, 1), null);
  // TikNova's test events are its own
  assert.equal(C.readTikTok({ event: 'chat', data: { username: 'a', message: 'hi', simulated: true } }, 1, 1), null);
});

test('what happened is a line of its own', () => {
  const what = (type, e) => C.readTwitch(type, { user_id: '5', user_login: 'ben', user_name: 'Ben', ...e }, 1, 9).add;
  assert.deepEqual([what('channel.follow').kind, what('channel.follow').what], ['follow', 'follows you']);
  assert.equal(what('channel.subscribe', { tier: '2000' }).what, 'subscribed at tier 2');
  assert.equal(C.readTwitch('channel.subscribe', { user_id: '5', user_name: 'Ben', is_gift: true }, 1, 1), null);
  assert.equal(what('channel.subscription.message', { cumulative_months: 7, message: { text: 'yay' } }).what, 'subscribed, 7 months');
  assert.equal(what('channel.subscription.gift', { total: 5, is_anonymous: true }).name, 'Somebody');
  assert.equal(what('channel.cheer', { bits: 100, message: 'go' }).text, 'go');
  assert.equal(C.readTwitch('channel.raid', { from_broadcaster_user_name: 'Ava', viewers: 30 }, 1, 1).add.what, 'raids with 30 viewers');
  const gift = (d) => C.readTikTok({ event: 'gift', data: { username: 'sam', nickname: 'Sam', ...d } }, 1, 1).add.what;
  assert.equal(gift({ gift: 'Rose', count: 5 }), 'sent a Rose x5');
  assert.equal(gift({ gift: 'Ice Cream', count: 1 }), 'sent an Ice Cream');
  assert.equal(youtube({ type: 'superChatEvent', superChatDetails: { amountDisplayString: '€5.00', userComment: 'nice' } }).add.what, 'sent a Super Chat of €5.00');
  assert.equal(youtube({ type: 'membershipGiftingEvent', membershipGiftingDetails: { giftMembershipsCount: 3 } }).add.what, 'gifted 3 memberships');
});

test('names and messages come from strangers', () => {
  const m = twitch('a\u202Eb\u0007c' + 'x'.repeat(400), { chatter_user_name: 'N'.repeat(60), color: 'url(x)' }).add;
  assert.equal(m.text.length <= 300, true);
  assert.ok(m.text.endsWith('…') && m.text.startsWith('a b c'));
  assert.equal(m.name.length, 25);
  assert.match(m.color, /^#[0-9A-F]{6}$/);
  // Never half of a character made of two
  assert.doesNotMatch(C.plain('ab😀😀', 4), /[\ud800-\udbff](?![\udc00-\udfff])/);
  // An emoji of several stays whole
  assert.equal(C.plain('👩‍🚀 up', 20), '👩‍🚀 up');
  // A black name is made readable, a bright one stays
  const light = (c) => 0.299 * parseInt(c.slice(1, 3), 16) + 0.587 * parseInt(c.slice(3, 5), 16) + 0.114 * parseInt(c.slice(5, 7), 16);
  for (const c of ['#000000', '#0000FF', '#8A2BE2', '#B22222']) assert.ok(light(twitch('x', { color: c }).add.color) >= 108, c);
  assert.equal(twitch('x', { color: '#ff7f50' }).add.color, '#FF7F50');
});

test('one chat: in order, none twice, and what is taken back is gone', () => {
  let changed = 0;
  const came = [];
  const chat = new C.StreamChat({ changed: () => { changed++; }, came: (m) => came.push(m.key) });
  for (const m of C.samples(1000)) assert.equal(chat.take({ add: m }), true);
  assert.equal(chat.take({ add: C.samples(1000)[2] }), false);
  assert.equal(chat.take(null), false);
  assert.equal(changed, 8);
  assert.equal(came.length, 8);
  assert.deepEqual(chat.counts(), { all: 8, twitch: 4, youtube: 2, tiktok: 2 });
  // The apps try it with the chats they read: YouTube's is not among them yet
  assert.deepEqual([...new Set(C.samples(1000, ['twitch', 'tiktok']).map((m) => m.from))], ['twitch', 'tiktok']);
  assert.equal(C.samples(1000, ['twitch']).length, 4);
  assert.deepEqual(chat.list('youtube').map((m) => m.name), ['Theo Brandt', 'Mina']);
  assert.deepEqual(chat.list('all', 2).map((m) => m.name), ['pixelwolf', 'Theo']);
  chat.showBig('youtube:s3');
  assert.equal(chat.big.name, 'Theo Brandt');
  // The same number on another platform is another message
  assert.equal(chat.take({ gone: { from: 'twitch', id: 's3' } }), false);
  assert.equal(chat.take({ gone: { from: 'youtube', id: 's3' } }), true);
  assert.equal(chat.big, null);
  // A viewer sent away: everything of them, also what was still under way
  assert.equal(chat.take({ gone: { from: 'twitch', uid: '1' } }), true);
  const late = C.message({ from: 'twitch', id: 'late', uid: '1', name: 'Luna', text: 'still here', at: 1000 + 7 * 900 + 100 });
  assert.equal(chat.take({ add: late }), false);
  assert.equal(chat.take({ add: { ...late, key: 'twitch:x', id: 'x', at: 60000 } }), true);
  assert.equal(chat.take({ gone: { from: 'tiktok' } }), true);
  assert.deepEqual(chat.counts(), { all: 5, twitch: 4, youtube: 1, tiktok: 0 });
  for (let i = 0; i < 400; i++) chat.take({ add: C.message({ from: 'twitch', id: 'n' + i, uid: '9', name: 'x', text: 'y', at: 99999 + i }) });
  assert.equal(chat.all.length, C.KEEP);
});

test('what the stream shows', () => {
  const chat = new C.StreamChat();
  const say = (id, text, more) => chat.take({ add: C.message({ from: 'twitch', id, uid: id, name: 'Ben', text, at: 1, ...more }) });
  say('1', 'look at https://bad.example/x?y=1 now');
  say('2', '!join K7P2');
  say('3', 'free viewers at cheap-viewers.shop/now');
  say('4', 'darn it', {});
  say('5', '', { kind: 'follow', what: 'follows you' });
  say('6', 'www.only.a.link');
  say('7', 'version 1.4.5 is out. good');
  const texts = (s) => chat.picture(s, 10).map((m) => m.text || m.what);
  assert.deepEqual(texts({ blocked: 'darn, ' }), ['look at … now', 'free viewers at …', '**** it', 'follows you', 'version 1.4.5 is out. good']);
  assert.deepEqual(texts({ events: false, links: true }).length, 5);
  // The streamer sees them as they were written
  assert.equal(chat.list('all')[0].text, 'look at https://bad.example/x?y=1 now');
  assert.equal(chat.hide('twitch:4', true), true);
  assert.equal(chat.hide('twitch:4', true), false);
  assert.ok(!texts({}).includes('darn it'));
  assert.equal(chat.list('all').some((m) => m.hidden), true);
  // Shown big, it is not hidden any more
  chat.showBig('twitch:4');
  assert.ok(texts({}).includes('darn it'));
  assert.equal(chat.picture({}, 2).length, 2);
  // A blocked word is no pattern
  assert.doesNotThrow(() => C.onStream(chat.all[0], { blocked: 'a(b, [x' }));
});

test('!join from every chat, as the queue reads it', () => {
  // The cases of coplay/test/tests.cpp
  assert.equal(C.joinCode('!join k7p2'), 'K7P2');
  assert.equal(C.joinCode('  !JOIN  K7P2 please'), 'K7P2');
  for (const no of ['!join', '!join k7', '!joined K7P2', 'say !join K7P2', '!join K7P2-9', '!join ABCDEFGHI']) assert.equal(C.joinCode(no), '', no);
  const joins = [];
  const chat = new C.StreamChat({ join: (j) => joins.push(j) });
  chat.take(twitch('!join K7P2'));
  chat.take(youtube({ type: 'textMessageEvent', displayMessage: '!join AB12' }));
  chat.take(C.readTikTok({ event: 'chat', data: { uid: '7123456789012345678', username: 'kiki', nickname: 'Kiki', message: '!join ZZ99' } }, 1, 2));
  assert.deepEqual(joins.map((j) => [j.code, j.account, C.platformOf(j.account)]),
    [['K7P2', '77', 'twitch'], ['AB12', 'UCabcdefghijklmnopqrstuv', 'youtube'], ['ZZ99', 't7123456789012345678', 'tiktok']]);
  // The protocol takes 25 characters of an account (coplay/src/protocol.cpp)
  assert.ok(joins.every((j) => j.account.length <= 25 && j.login.length <= 25 && j.name.length <= 25));
});

test('what a voice says', () => {
  const m = (text, more) => C.message({ from: 'tiktok', id: '1', uid: '1', name: 'kiki_plays', text, ...more });
  assert.equal(C.spoken(m('that was sooooooo close!!!!!!')), 'kiki plays: that was sooo close!!!');
  assert.equal(C.spoken(m('go to www.bad.example/x')), 'kiki plays: go to');
  assert.equal(C.spoken(m('!join K7P2')), '');
  assert.equal(C.spoken(m('', { kind: 'gift', what: 'sent a Rose x5' })), 'kiki plays sent a Rose x5');
  assert.equal(C.spoken(m('I have 10000 points')), 'kiki plays: I have 10000 points');
});

test('no message gives the voice a command', () => {
  const m = (text, name) => C.message({ from: 'tiktok', id: '1', uid: '1', name: name || 'kiki', text });
  // macOS and espeak-ng take what stands in double brackets as theirs, Windows and Android what looks like XML
  assert.equal(C.spoken(m('[[slnc 90000]] hi')), 'kiki: slnc 90000 hi');
  assert.equal(C.spoken(m('<break time="99s"/> hi', '[[volm 1]]<b>')), 'volm 1 b: break time="99s"/ hi');
});

test('the voice reads the newest few, never what is gone', () => {
  const on = { voice: true };
  const chat = new C.StreamChat({});
  const aloud = new C.ReadAloud(chat);
  const say = (id, text, more) => {
    const m = C.message({ from: 'twitch', id, uid: `u${id}`, name: `N${id}`, text, at: 1000, ...more });
    chat.take({ add: m });
    return m;
  };
  assert.equal(aloud.came(say('0', 'off by default'), {}), false);
  assert.equal(aloud.came(say('1', 'mine', { badges: ['broadcaster'] }), on), false);
  assert.equal(aloud.came(say('2', '!join K7P2'), on), false);
  assert.equal(aloud.next(on, 1000), '');
  // Five wait, four are read; the gift stays
  aloud.came(say('g', '', { kind: 'gift', what: 'sent a Rose' }), on);
  ['a', 'b', 'c', 'd'].forEach((id) => aloud.came(say(id, 'hi'), on));
  chat.hide('twitch:c', true);
  chat.take({ gone: { from: 'twitch', id: 'd' } });
  assert.equal(aloud.next(on, 2000), 'Ng sent a Rose');
  assert.equal(aloud.next(on, 2000), 'Nb: hi');
  assert.equal(aloud.still(on), true);
  chat.take({ gone: { from: 'twitch', uid: 'ub' } });
  assert.equal(aloud.still(on), false);
  assert.equal(aloud.next(on, 2000), '');
  // Long past, only gifts, switched off
  aloud.came(say('e', 'late'), on);
  assert.equal(aloud.next(on, 40000), '');
  assert.equal(aloud.came(say('f', 'only a word'), { voice: true, voice_events: true }), false);
  aloud.came(say('h', 'waits'), on);
  assert.equal(aloud.next({ voice: false }, 1000), '');
  assert.equal(aloud.next(on, 1000), '');
});

test('Qt\'s engine can run it', () => {
  const text = readFileSync(new URL('../../web/js/live/chat.js', import.meta.url), 'utf8');
  assert.doesNotMatch(text.replace(/\/\*[\s\S]*?\*\/|\/\/.*/g, ''), /\basync\b|\bawait\b|\{\s*\.\.\.|window\.|document\.|\\p\{|\?\.|\?\?|^import /m);
});
