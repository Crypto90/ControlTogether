// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Twitch login of the apps for phones (web/js/live/twitch.js) against a stand-in for Twitch: access tokens
// run out, a refresh token works once, the network and Twitch fail for a while. The desktop's twitch.cpp keeps
// the same rules (test/twitch.cpp).
// Run: node --test test/web

import assert from 'node:assert/strict';
import test from 'node:test';

import { SUBSCRIPTIONS, TwitchClient } from '../../web/js/live/twitch.js';

const settle = async () => { for (let i = 0; i < 60; i++) await new Promise((r) => { setImmediate(r); }); };

/** Twitch, and the app around the page: its settings and its store of secrets, which other pages share. */
class StandIn {
  constructor() {
    this.access = 'a0';
    this.refresh = 'r0';
    this.number = 0;
    this.kept = { access: 'a0', refresh: 'r0' };
    this.settings = { 'twitch/login': 'nova', 'twitch/user_id': '42' };
    this.sockets = [];
    this.off = false;
    this.validateStatus = 0;
    this.tokenStatus = 0;
    this.once = {};
    this.always = {};
    this.forget();
  }

  forget() {
    this.validates = 0;
    this.renewals = 0;
    this.refused = 0;
    this.calls = [];
    this.asked = {};
  }

  runOut() { this.access = 'gone'; }

  answer(url, headers, body) {
    if (this.off) return [0, ''];
    const token = (headers.Authorization || '').split(' ')[1];
    if (url.endsWith('/oauth2/validate')) {
      this.validates++;
      if (this.validateStatus) return [this.validateStatus, {}];
      return token === this.access ? [200, { login: 'nova', user_id: '42', scopes: ['user:write:chat'] }] : [401, { message: 'invalid access token' }];
    }
    if (url.endsWith('/oauth2/device')) return [200, { device_code: 'd', user_code: 'ABCD', interval: 5, expires_in: 1800 }];
    if (url.endsWith('/oauth2/token')) {
      const form = new URLSearchParams(body);
      const device = form.has('device_code');
      if (!device) this.renewals++;
      if (this.tokenStatus) return [this.tokenStatus, {}];
      if (!device && form.get('refresh_token') !== this.refresh) {
        this.refused++;
        return [400, { message: 'Invalid refresh token' }];
      }
      this.number++;
      this.access = `a${this.number}`;
      this.refresh = `r${this.number}`;
      return [200, { access_token: this.access, refresh_token: this.refresh }];
    }
    this.calls.push(url);
    if (token !== this.access || url.endsWith('/never')) return [401, { message: 'Invalid OAuth token' }];
    const { type } = JSON.parse(body || '{}');
    if (!type) return [200, { data: [] }];
    this.asked[type] = (this.asked[type] || 0) + 1;
    const instead = this.once[type] || this.always[type];
    delete this.once[type];
    return instead ? [instead, { message: 'no' }] : [202, {}];
  }

  page() {
    const twitch = this;
    const client = new TwitchClient({
      http: async (method, url, headers, body) => {
        const [status, data] = this.answer(url, headers, body);
        await new Promise((r) => { setImmediate(r); });
        return { status, body: JSON.stringify(data) };
      },
      values: (k) => this.settings[k],
      set: (k, v) => { this.settings[k] = v; },
      loadTokens: async () => this.kept,
      saveTokens: (t) => { this.kept = t; },
      WebSocket: class {
        constructor() {
          twitch.sockets.push(this);
          setImmediate(() => {
            if (twitch.off) this.onclose();
            else if (this.onmessage) {
              this.onmessage({ data: JSON.stringify({ metadata: { message_type: 'session_welcome' },
                payload: { session: { id: `s${twitch.sockets.length}`, keepalive_timeout_seconds: 7200 } } }) });
            }
          });
        }

        close() { this.closed = true; }
      },
    });
    return client;
  }
}

const on = (client) => client.subs.filter((s) => s.ok).length;
const again = (client) => client.subs.filter((s) => s.again).map((s) => s.type);
const drop = (client) => client.socket.onclose();

/** A page with its login and its events, on a clock the test moves. */
async function started(t, twitch = new StandIn()) {
  t.mock.timers.enable({ apis: ['setTimeout', 'setInterval'] });
  const client = twitch.page();
  t.after(() => client.close());
  await client.start();
  await settle();
  return { twitch, client };
}

test('Twitch: after the access token ran out and the connection dropped, one renewal brings every event back', async (t) => {
  const { twitch, client } = await started(t);
  assert.equal(on(client), SUBSCRIPTIONS.length);
  twitch.forget();
  twitch.runOut();
  drop(client);
  assert.equal(client.events, 'error');
  t.mock.timers.tick(2000);
  await settle();
  assert.equal(client.events, 'on');
  assert.equal(on(client), SUBSCRIPTIONS.length);
  assert.deepEqual([twitch.validates, twitch.renewals, twitch.refused, twitch.calls.length], [2, 1, 0, SUBSCRIPTIONS.length]);
  assert.deepEqual([twitch.kept.access, twitch.kept.refresh], [twitch.access, twitch.refresh]);
});

test('Twitch: calls that find the token run out wait for one renewal and are repeated once', async (t) => {
  const { twitch, client } = await started(t);
  twitch.forget();
  twitch.runOut();
  const all = await Promise.all(Array.from({ length: 12 }, (_, i) => client.helix('GET', `/thing${i}`)));
  assert.deepEqual(all.map((r) => r.status), Array(12).fill(200));
  assert.deepEqual([twitch.renewals, twitch.refused, twitch.calls.length], [1, 0, 24]);
  // One whose 401 is of an older token: repeated with the one there is
  assert.equal(await client.refresh('a0'), 'done');
  assert.equal(twitch.renewals, 1);
  // One that is refused whatever the token
  twitch.forget();
  assert.equal((await client.helix('GET', '/never')).status, 401);
  assert.deepEqual([twitch.calls.length, twitch.renewals], [2, 1]);
});

test('Twitch: the login stays when Twitch or the network fails, and is used once they answer', async (t) => {
  const { twitch, client } = await started(t);
  for (const status of [503, 429, 500]) {
    twitch.runOut();
    twitch.tokenStatus = status;
    assert.equal((await client.helix('GET', '/thing')).status, 0);
    assert.equal(client.state, 'logged_in');
    assert.equal(twitch.kept.refresh, twitch.refresh);
    twitch.tokenStatus = 0;
    assert.equal((await client.helix('GET', '/thing')).status, 200);
  }
  for (const status of [503, 429]) {
    const other = new StandIn();
    other.validateStatus = status;
    const page = other.page();
    t.after(() => page.close());
    await page.start();
    assert.equal(page.state, 'logged_in');
    assert.match(page.error, new RegExp(String(status)));
    assert.equal(other.kept.access, 'a0');
    other.validateStatus = 0;
    t.mock.timers.tick(2000);
    await settle();
    assert.equal(on(page), SUBSCRIPTIONS.length);
    assert.equal(page.error, '');
  }
});

test('Twitch: started without a network and with a token that ran out', async (t) => {
  const twitch = new StandIn();
  twitch.off = true;
  twitch.runOut();
  const { client } = await started(t, twitch);
  assert.equal(client.state, 'logged_in');
  assert.equal(client.error, 'Twitch cannot be reached right now.');
  twitch.off = false;
  t.mock.timers.tick(2000);
  await settle();
  assert.equal(on(client), SUBSCRIPTIONS.length);
  assert.equal(client.canWrite, true);
  assert.deepEqual([twitch.renewals, twitch.refused], [1, 0]);
});

test('Twitch: events it cannot give at the moment are asked for again, those it refuses are not', async (t) => {
  const twitch = new StandIn();
  twitch.once = { 'channel.follow': 503, 'channel.cheer': 429 };
  twitch.always = { 'channel.poll.begin': 403 };
  const { client } = await started(t, twitch);
  assert.deepEqual(again(client), ['channel.follow', 'channel.cheer']);
  t.mock.timers.tick(2000);
  await settle();
  assert.deepEqual(again(client), []);
  assert.deepEqual(client.subs.filter((s) => !s.ok).map((s) => [s.type, s.problem]), [['channel.poll.begin', 'no']]);
  t.mock.timers.tick(60000);
  await settle();
  assert.deepEqual([twitch.asked['channel.follow'], twitch.asked['channel.poll.begin'], twitch.asked['stream.online']], [2, 1, 1]);
});

test('Twitch: the login is checked every hour, on the same connection', async (t) => {
  const { twitch, client } = await started(t);
  twitch.forget();
  twitch.runOut();
  t.mock.timers.tick(3600000);
  await settle();
  assert.deepEqual([twitch.validates, twitch.renewals, twitch.sockets.length], [2, 1, 1]);
  twitch.validateStatus = 503;
  t.mock.timers.tick(3600000);
  await settle();
  assert.equal(client.events, 'on');
  assert.equal(on(client), SUBSCRIPTIONS.length);
  assert.equal(twitch.validates, 3);
});

test('Twitch: only its own no ends the login, and not when the other page was first', async (t) => {
  const { twitch, client } = await started(t);
  // The settings beside the stream: the same login, whose new tokens take a moment to be kept
  const kept = twitch.kept;
  twitch.runOut();
  twitch.refresh = 'r9';
  const call = client.helix('GET', '/thing');
  await settle();
  assert.equal(client.state, 'logged_in');
  assert.equal(twitch.kept, kept);
  twitch.access = 'a9';
  twitch.kept = { access: 'a9', refresh: 'r9' };
  t.mock.timers.tick(1500);
  assert.equal((await call).status, 200);
  assert.equal(client.refreshToken, 'r9');

  twitch.runOut();
  twitch.refresh = 'gone';
  const calls = Promise.all([1, 2, 3].map((i) => client.helix('GET', `/thing${i}`)));
  await settle();
  t.mock.timers.tick(1500);
  assert.deepEqual((await calls).map((r) => r.status), [401, 401, 401]);
  assert.equal(client.state, 'logged_out');
  assert.equal(client.error, 'Twitch ended the login. Log in again.');
  assert.equal(twitch.kept, null);
  assert.equal(twitch.settings['twitch/login'], '');
  twitch.forget();
  t.mock.timers.tick(7200000);
  await settle();
  assert.deepEqual([twitch.validates, twitch.renewals, twitch.calls.length], [0, 0, 0]);
});

test('Twitch: a code counts on while Twitch does not answer, and the login is kept at once', async (t) => {
  const twitch = new StandIn();
  twitch.settings = {};
  twitch.kept = null;
  const { client } = await started(t, twitch);
  assert.equal(client.state, 'logged_out');
  await client.logIn();
  assert.equal(client.state, 'code');
  twitch.tokenStatus = 503;
  t.mock.timers.tick(5000);
  await settle();
  assert.equal(client.state, 'code');
  twitch.off = true;
  t.mock.timers.tick(5000);
  await settle();
  assert.equal(client.state, 'code');
  twitch.off = false;
  twitch.tokenStatus = 0;
  twitch.validateStatus = 503;
  t.mock.timers.tick(5000);
  await settle();
  assert.equal(client.state, 'logged_in');
  assert.equal(twitch.kept.access, twitch.access);
  twitch.validateStatus = 0;
  t.mock.timers.tick(2000);
  await settle();
  assert.equal(client.login, 'nova');
  assert.equal(on(client), SUBSCRIPTIONS.length);
});
