// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the page's friends panel shows (web/js/friends/view.js), worked out without a browser:
// the same rules and words as the app's FriendsPanel.qml, InviteCard.qml and its Friends button.
// Run: node --experimental-default-type=module --test test/web/*.test.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import * as V from '../../web/js/friends/view.js';
import { notificationsLine } from '../../web/js/generaldialog.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');

test('the Friends button: what is new, who is online, its words', () => {
  const fr = {
    enabled: true,
    unread: 3,
    requests: [{ incoming: true }, { incoming: false }, { incoming: true }],
    friends: [{ state: 'online' }, { state: 'offline' }, { state: 'web' }, { state: 'busy' }],
  };
  assert.equal(V.incomingCount(fr.requests), 2);
  assert.equal(V.newsCount(fr), 5);
  assert.equal(V.onlineCount(fr), 3);
  // Switched off: nothing to show
  assert.equal(V.newsCount({ ...fr, enabled: false }), 0);
  assert.equal(V.onlineCount({ ...fr, enabled: false }), 0);
  assert.equal(V.newsCount(null), 0);
  assert.equal(V.badgeText(7), '7');
  assert.equal(V.badgeText(99), '99');
  assert.equal(V.badgeText(100), '99+');
  assert.equal(V.buttonTip(2, 5), 'Friends: 2 new');
  assert.equal(V.buttonTip(0, 1), 'Friends: 1 online');
  assert.equal(V.buttonTip(0, 0), 'Friends');
  assert.deepEqual(V.tabLabels(1, 4), ['Friends (1 new)', 'Chats (4)']);
  assert.deepEqual(V.tabLabels(0, 0), ['Friends', 'Chats']);
});

test('a friend\'s line: what they do says the most', () => {
  assert.equal(V.stateText(null), 'Offline');
  assert.equal(V.stateText({ state: 'offline', activity: 'Playing' }), 'Offline');
  assert.equal(V.stateText({ state: 'online', activity: 'Playing Astro Bot on PS5' }), 'Playing Astro Bot on PS5');
  assert.equal(V.stateText({ state: 'online', room: { title: 'Friday racing' } }), 'Hosting Friday racing');
  assert.equal(V.stateText({ state: 'away' }), 'Away');
  assert.equal(V.stateText({ state: 'busy' }), 'Busy');
  assert.equal(V.stateText({ state: 'web' }), 'Online in a web browser');
  assert.equal(V.stateText({ state: 'online' }), 'Online');
  assert.deepEqual(['online', 'web', 'away', 'busy', 'offline', ''].map(V.stateTone), ['good', 'good', 'wait', 'bad', 'off', 'off']);
  assert.equal(V.ownPresence('invisible'), 'offline');
  assert.equal(V.ownPresence('busy'), 'busy');
  assert.equal(V.initialOf(' mara'), 'M');
  assert.equal(V.initialOf(''), '?');
  assert.equal(V.initialOf(null), '?');
});

test('requests and times, as the lists and the chat say them', () => {
  assert.equal(V.requestLine({ incoming: true, text: 'Hi, Kim here' }), '“Hi, Kim here”');
  assert.equal(V.requestLine({ incoming: true, text: '' }), 'wants to be your friend');
  assert.equal(V.requestLine({ incoming: false, unsent: true }), 'Not sent: the friends server did not take it');
  assert.equal(V.requestLine({ incoming: false }), 'Waiting for an answer');

  const now = new Date(2026, 10, 23, 21, 30).getTime();
  assert.equal(V.timeText(new Date(2026, 10, 23, 9, 5).getTime(), now), '09:05');
  assert.equal(V.timeText(new Date(2026, 10, 3, 21, 7).getTime(), now), '3 Nov 21:07');
  assert.equal(V.timeText(new Date(2025, 0, 1, 0, 0).getTime(), now), '1 Jan 00:00');
  assert.equal(V.messageTime({ state: 'failed', at: now }, now), 'Not sent');
  assert.equal(V.messageTime({ state: 'sending', at: now }, now), 'Sending…');
  assert.equal(V.messageTime({ state: 'sent', at: now }, now), '21:30');
  assert.equal(V.messageTime({ at: now }, now), '21:30');
});

test('an invite in a chat: open now, probably over, or not known', () => {
  const now = 1_000_000_000_000;
  const card = { invite: 'psrpt://join/abc' };
  const theirs = { join: card, mine: false, at: now - 60000 };
  const hosting = { fp: 'f', room: { invite: 'psrpt://join/abc' } };
  // Their status carries the same invite
  assert.equal(V.liveFor(theirs, hosting, '', now), 'open');
  // Another session, or none: not known while it is young, probably over when it is old
  assert.equal(V.liveFor(theirs, { fp: 'f', room: { invite: 'psrpt://join/other' } }, '', now), '');
  assert.equal(V.liveFor(theirs, { fp: 'f', room: null }, '', now), '');
  assert.equal(V.liveFor({ ...theirs, at: now - V.INVITE_OLD_MS - 1 }, null, '', now), 'old');
  assert.equal(V.liveFor({ ...theirs, at: now - V.INVITE_OLD_MS }, null, '', now), '');
  // An own invite is open while this device hosts it: a browser never does
  const mine = { join: card, mine: true, at: now - 60000 };
  assert.equal(V.liveFor(mine, hosting, '', now), '');
  assert.equal(V.liveFor(mine, null, 'psrpt://join/abc', now), 'open');
  // No invite: nothing to say
  assert.equal(V.liveFor({ text: 'hi', at: 0 }, hosting, '', now), '');
});

test('the places of a session and the invite card\'s words', () => {
  assert.deepEqual(V.places({ players: 2, max: 4 }), { places: 4, taken: 2 });
  assert.deepEqual(V.places({ players: 9, max: 4 }), { places: 4, taken: 4 });
  assert.deepEqual(V.places({ players: 3, max: 40 }), { places: 16, taken: 3 });
  assert.deepEqual(V.places({}), { places: 0, taken: 0 });
  assert.deepEqual(V.places(null), { places: 0, taken: 0 });
  assert.equal(V.placesText(2, 4), '2 / 4 · 2 free');
  assert.equal(V.placesText(1, 3), '1 / 3 · 2 free');
  assert.equal(V.placesText(4, 4), 'Full: 4 / 4');

  assert.deepEqual(['ps5', 'ps4', 'pc', 'xbox', 'wii', undefined].map(V.consoleName), ['PS5', 'PS4', 'PC', 'Xbox', '', '']);
  // The Host page's words (Who controls, Who gets in), as the rooms' badges and the app's InviteCard.qml
  assert.equal(V.controlText({ control: 'all' }), 'Together');
  assert.equal(V.controlText({ control: 'turns' }), 'One at a time');
  assert.equal(V.controlText({ control: 'host' }), 'Only me');
  assert.equal(V.controlText({ control: 'each' }), 'Each their own');
  assert.equal(V.controlText({ control: 'all', talk: true }), '');
  assert.equal(V.controlText({}), '');
  assert.deepEqual(V.controlWords({ control: 'host' }), ['Only me', 'Only the host plays; the others watch.']);
  assert.deepEqual(V.controlWords({ control: 'all' }), ['Together', 'Everybody\'s buttons count at the same time.']);
  assert.equal(V.doorText({ policy: 'ask' }), 'Ask to join');
  assert.equal(V.doorText({ policy: 'ask', talk: true }), 'Ask to join');
  assert.equal(V.doorText({ policy: 'open', talk: true }), 'Join and talk');
  assert.equal(V.doorText({ policy: 'watch' }), 'Join as viewers');
  assert.equal(V.doorText({ policy: 'open' }), 'Join and play');
  assert.equal(V.doorText({}), '');
  assert.deepEqual(V.doorWords({ policy: 'watch' }), ['Join as viewers', 'You watch until the host lets you play.']);
  assert.deepEqual(V.doorWords({}), ['', '']);
  assert.equal(V.inviteLine({ talk: true, game: 'X' }), 'Just talking, no game');
  assert.equal(V.inviteLine({ game: 'Night Circuit 9', host: 'Jonas' }), 'Night Circuit 9');
  assert.equal(V.inviteLine({ host: 'Jonas' }), 'Hosted by Jonas');
  assert.equal(V.inviteLine({}), '');
  assert.equal(V.inviteWho(false, 'Jonas'), 'Jonas invites you');
  assert.equal(V.inviteWho(true, 'Lea'), 'You invited Lea');
  assert.equal(V.inviteInitial({ game: 'night circuit', title: 'Friday' }), 'N');
  assert.equal(V.inviteInitial({ title: 'Friday' }), 'F');
  assert.equal(V.inviteInitial({}), '?');
});

test('a browser in a friend\'s session: its status, and the session for the join flow', () => {
  assert.equal(V.guestActivity('Astro Bot'), 'Playing Astro Bot with friends');
  assert.equal(V.guestActivity(' '), 'In a session with friends');
  assert.equal(V.guestActivity(undefined), 'In a session with friends');
  const room = V.roomOfCard({ invite: 'psrpt://join/x', web: 'https://page/#x', title: 'Friday racing', game: 'Night Circuit 9',
    console: 'ps5', policy: 'ask', control: 'all', players: 2, max: 4 }, 'Jonas');
  assert.deepEqual(room, { invite: 'psrpt://join/x', title: 'Friday racing', host: 'Jonas', game: 'Night Circuit 9', cover: '',
    console: 'ps5', control: 'all', policy: 'ask', web: true, talk: false, players: 2, max: 4 });
  // What the card says wins over the name in the list; a session without a game has no way of playing
  const talk = V.roomOfCard({ invite: 'psrpt://join/y', host: 'Lea H.', talk: true, control: 'all' }, 'Lea');
  assert.equal(talk.host, 'Lea H.');
  assert.equal(talk.title, 'A session');
  assert.equal(talk.control, '');
  assert.equal(talk.talk, true);
  assert.equal(V.roomOfCard({ invite: 'psrpt://join/z' }, '').host, 'A friend');
});

test('an app that hosts: its status in the desktop\'s words, and the session friends may join from it', () => {
  const card = { invite: 'psrpt://join/h', web: 'https://page/#h', title: 'Friday racing', host: 'Jonas', game: 'Night Circuit 9',
    console: 'ps5', policy: 'ask', control: 'turns', players: 2, max: 8 };
  assert.equal(V.hostActivity(card), 'Playing Night Circuit 9 with friends (2 / 8)');
  assert.equal(V.hostActivity({ ...card, game: '' }), 'Hosting Friday racing (2 / 8 players)');
  assert.equal(V.hostActivity({ ...card, talk: true }), 'Just talking (2 / 8)');
  assert.equal(V.hostActivity({ invite: 'psrpt://join/h' }), 'Hosting a session (1 / 1 players)');
  // Friends join from the status while there is room and it is not closed
  assert.deepEqual(V.hostedRoom(card), card);
  assert.equal(V.hostedRoom({ ...card, locked: true }), null);
  assert.equal(V.hostedRoom({ ...card, players: 8 }), null);
  assert.equal(V.hostedRoom({ ...card, invite: '' }), null);
  assert.equal(V.hostedRoom(null), null);
  assert.equal('locked' in V.hostedRoom({ ...card, locked: false }), false);
  // The chat's button
  assert.equal(V.inviteButtonText(card), 'Invite to Friday racing');
  assert.equal(V.inviteButtonText({ invite: 'psrpt://join/h' }), 'Invite to my session');
});

test('the backup: its file name and its passphrase', () => {
  assert.equal(V.backupFileName(new Date(2026, 10, 3)), 'ControlTogether friends 2026-11-03.psrpt-backup');
  assert.equal(V.passphraseProblem('save', 'short', 'short'), 'The passphrase needs at least 8 characters.');
  assert.equal(V.passphraseProblem('save', 'long enough', 'long enougH'), 'The two passphrases are not the same.');
  assert.equal(V.passphraseProblem('save', 'long enough', 'long enough'), '');
  // Opening asks once
  assert.equal(V.passphraseProblem('restore', 'long enough', ''), '');
  assert.equal(V.passphraseProblem('restore', '1234567', ''), 'The passphrase needs at least 8 characters.');
});

test('notifications while the page is closed: where a browser can have them', () => {
  const all = { serviceWorker: true, push: true, notification: true };
  const chrome = 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36';
  const iphone = 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_2 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.2 Mobile/15E148 Safari/604.1';
  const mac = 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.2 Safari/605.1.15';
  assert.equal(V.pushSupport({ ua: chrome, platform: 'Win32', ...all }), 'ok');
  assert.equal(V.pushSupport({ ua: chrome, platform: 'Win32', serviceWorker: true, push: false, notification: true }), 'none');
  // An iPhone or iPad: only for the page on the home screen
  assert.equal(V.pushSupport({ ua: iphone, platform: 'iPhone', ...all }), 'home');
  assert.equal(V.pushSupport({ ua: iphone, platform: 'iPhone', standalone: true, ...all }), 'ok');
  assert.equal(V.pushSupport({ ua: iphone, platform: 'iPhone', standalone: true }), 'none');
  // An iPad says it is a Mac, but has a touch screen
  assert.equal(V.pushSupport({ ua: mac, platform: 'MacIntel', touchPoints: 5, ...all }), 'home');
  assert.equal(V.pushSupport({ ua: mac, platform: 'MacIntel', touchPoints: 0, ...all }), 'ok');
});

test('a chat\'s row, its muted line and its ⋯ menu: as the app has them', () => {
  // Nothing new: no badge, the last line dimmed
  assert.deepEqual(V.chatRowEnd({ unread: 0, mentions: 0, muted: false }), { loud: false, badge: '', quiet: false });
  assert.deepEqual(V.chatRowEnd({ unread: 3, mentions: 0, muted: false }), { loud: true, badge: '3', quiet: false });
  // Up to 99, in any chat
  assert.equal(V.chatRowEnd({ unread: 150, mentions: 0, muted: false }).badge, '99+');
  // A mention of this player: "@", also in a chat that is not muted
  assert.deepEqual(V.chatRowEnd({ unread: 4, mentions: 1, muted: false }), { loud: true, badge: '@', quiet: false });
  assert.deepEqual(V.chatRowEnd({ unread: 4, mentions: 1, muted: true }), { loud: true, badge: '@', quiet: false });
  // Muted: counted, dimmed, and the last line does not stand out
  assert.deepEqual(V.chatRowEnd({ unread: 4, mentions: 0, muted: true }), { loud: false, badge: '4', quiet: true });

  assert.equal(V.mutedText(0), '');
  assert.equal(V.mutedText(8640000000000000), 'Muted');
  assert.equal(V.mutedText(new Date(2026, 10, 25, 21, 30).getTime()), 'Muted until 21:30');
  assert.equal(V.mutedText(new Date(2026, 10, 26, 7, 5).getTime()), 'Muted until 07:05');

  const labels = (c) => V.chatMenuEntries(c).map(([label]) => label);
  // The app's order: Members, Mute, Plan, a gift and Safety code (a friend), then Report and what ends the chat
  assert.deepEqual(labels({ group: false, friend: true, muted: false }), ['Mute for 1 hour', 'Mute for 8 hours', 'Mute until I turn it back on',
    'Plan a time…', 'Give a gift…', 'Safety code…', 'Report…', 'Remove as friend…', 'Block…']);
  assert.deepEqual(labels({ group: true, friend: false, muted: true }), ['Members…', 'Unmute', 'Plan a time…', 'Report…', 'Leave group…']);
  assert.deepEqual(V.chatMenuEntries({ group: true, friend: false, muted: false }).map(([, what]) => what),
    ['members', 'mute1', 'mute8', 'muteForever', 'plan', 'report', 'leave']);
});

test('notifications: what they say, as the app\'s tray says it, and the line on the game picture', () => {
  // Who wrote, and in which group; not what, unless the player wants the words
  assert.deepEqual(V.notifyText('message', { name: 'Mara', text: 'hi there' }), { title: 'Mara', body: 'New message' });
  assert.deepEqual(V.notifyText('message', { name: 'Mara', text: 'hi  there\n you' }, { group: 'Friday racing', words: true }),
    { title: 'Mara in Friday racing', body: 'hi there you' });
  assert.equal(V.notifyText('message', { name: 'Mara', text: 'x'.repeat(300) }, { words: true }).body.length, 200);
  assert.deepEqual(V.notifyText('message', { name: '', text: '' }, { words: true }), { title: 'A friend', body: 'New message' });
  assert.deepEqual(V.notifyText('request', { name: 'Tom' }), { title: 'Friend request', body: 'Tom wants to be your friend.' });
  assert.deepEqual(V.notifyText('request', {}), { title: 'Friend request', body: 'Somebody wants to be your friend.' });
  assert.deepEqual(V.notifyText('hosting', { name: 'Jonas', title: 'Friday racing' }), { title: 'Jonas is hosting', body: 'Friday racing' });
  assert.deepEqual(V.notifyText('hosting', { name: 'Jonas' }), { title: 'Jonas is hosting', body: 'Join from the friends list.' });

  assert.equal(V.noticeLine('message', { name: 'Mara', text: 'secret' }), 'Mara: New message');
  assert.equal(V.noticeLine('message', { name: 'Mara' }, { group: 'Friday racing' }), 'Mara in Friday racing: New message');
  assert.equal(V.noticeLine('message', { name: 'Mara', mention: true }), 'Mara mentioned you');
  assert.equal(V.noticeLine('message', { name: 'Mara', mention: true }, { group: 'Friday racing' }), 'Mara mentioned you in Friday racing');
  assert.equal(V.noticeLine('request', { name: 'Tom' }), 'Tom wants to be your friend.');
  assert.equal(V.noticeLine('hosting', { name: 'Jonas', title: 'Friday racing' }), 'Jonas is hosting: Friday racing');
  assert.equal(V.noticeLine('hosting', { name: 'Jonas' }), 'Jonas is hosting');
});

test('the Notifications row under General: the app\'s words, or what keeps them from this browser', () => {
  const app = 'Friend requests, new messages and friends who start hosting. Never while you are Busy; while you play, only on the game picture.';
  // The same line as the app's GeneralPage.qml
  const qml = fs.readFileSync(path.join(root, 'gui', 'src', 'qml', 'settings', 'GeneralPage.qml'), 'utf8');
  assert.ok(qml.includes(`qsTr("${app}")`));
  const n = { can: 'ok', shows: true, denied: false, on: false, problem: '' };
  assert.equal(notificationsLine(n), app);
  assert.equal(notificationsLine({ ...n, on: true }), app);
  // No pushes for a closed page here: only while it is open
  assert.equal(notificationsLine({ ...n, can: 'none' }), `${app} This browser shows them only while the page is open.`);
  assert.equal(notificationsLine({ ...n, can: 'home', shows: false }),
    'On an iPhone or iPad, add this page to your home screen first: Share, then Add to Home Screen (iOS 16.4 or later).');
  assert.equal(notificationsLine({ ...n, can: 'none', shows: false }), 'This browser shows no notifications from pages.');
  assert.equal(notificationsLine({ ...n, denied: true }), 'Notifications are blocked for this page. They can be allowed in the browser\'s settings for the site.');
  assert.equal(notificationsLine({ ...n, problem: 'Something went wrong.' }), 'Something went wrong.');
});
