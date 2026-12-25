// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The player's Twitch account in the apps, as the desktop app's TwitchClient (gui/src/twitch.cpp):
// logging in with Twitch's device code (the app shows a code, the player confirms it on
// twitch.tv/activate; nobody sees a password), and what happens on the channel, as Twitch's
// EventSub sends it over a WebSocket. Nothing passes through a server of the project's: the
// requests go through the app ({type:'http'}, so that Twitch answers without a page's Origin), the
// WebSocket straight from the page. The tokens are kept by the app in the system's store
// ({type:'secret', name:'twitch'}); the settings only note who is logged in. The app is a public
// client: the desktop's id is built in, there is no secret. Never logs a token.

/** The project's id at Twitch (PSRPT_TWITCH_CLIENT_ID in gui/CMakeLists.txt). */
export const CLIENT_ID = 'r6c2otmrwul0sevqxk9nb9fzmnlkwk';

/** What the app asks to see: read only, except its own channel point rewards and what the player writes in the chat. */
export const SCOPES = 'moderator:read:followers channel:read:subscriptions bits:read '
  + 'channel:read:redemptions channel:manage:redemptions channel:read:hype_train channel:read:polls '
  + 'channel:read:predictions channel:read:goals channel:read:charity moderator:read:shoutouts channel:read:ads '
  + 'user:read:chat user:write:chat';

/** [type, version, condition]: b broadcaster, bm broadcaster and moderator, bu broadcaster and user, to raids to us. */
export const SUBSCRIPTIONS = [
  ['channel.follow', '2', 'bm'], ['channel.subscribe', '1', 'b'], ['channel.subscription.message', '1', 'b'],
  ['channel.subscription.gift', '1', 'b'], ['channel.cheer', '1', 'b'], ['channel.raid', '1', 'to'],
  ['channel.channel_points_custom_reward_redemption.add', '1', 'b'], ['channel.channel_points_automatic_reward_redemption.add', '2', 'b'],
  ['channel.hype_train.begin', '2', 'b'], ['channel.hype_train.progress', '2', 'b'], ['channel.hype_train.end', '2', 'b'],
  ['channel.poll.begin', '1', 'b'], ['channel.poll.progress', '1', 'b'], ['channel.poll.end', '1', 'b'],
  ['channel.prediction.begin', '1', 'b'], ['channel.prediction.progress', '1', 'b'], ['channel.prediction.lock', '1', 'b'],
  ['channel.prediction.end', '1', 'b'], ['channel.goal.begin', '1', 'b'], ['channel.goal.progress', '1', 'b'],
  ['channel.goal.end', '1', 'b'], ['channel.charity_campaign.donate', '1', 'b'], ['channel.charity_campaign.start', '1', 'b'],
  ['channel.charity_campaign.progress', '1', 'b'], ['channel.charity_campaign.stop', '1', 'b'], ['channel.shoutout.receive', '1', 'bm'],
  ['channel.ad_break.begin', '1', 'b'], ['stream.online', '1', 'b'], ['stream.offline', '1', 'b'],
  ['channel.chat.message', '1', 'bu'], ['channel.chat.message_delete', '1', 'bu'], ['channel.chat.clear_user_messages', '1', 'bu'],
  ['channel.chat.clear', '1', 'bu'],
];

/** The words of the Twitch page for each kind of event. */
export const EVENT_NAMES = {
  'channel.follow': 'Follows', 'channel.subscribe': 'Subscriptions', 'channel.subscription.message': 'Resubs',
  'channel.subscription.gift': 'Gift subs', 'channel.cheer': 'Bits', 'channel.raid': 'Raids',
  'channel.channel_points_custom_reward_redemption.add': 'Channel points: your rewards',
  'channel.channel_points_automatic_reward_redemption.add': "Channel points: Twitch's own",
  'channel.hype_train.begin': 'Hype train starts', 'channel.hype_train.progress': 'Hype train levels', 'channel.hype_train.end': 'Hype train ends',
  'channel.poll.begin': 'Polls start', 'channel.poll.progress': 'Poll votes', 'channel.poll.end': 'Polls end',
  'channel.prediction.begin': 'Predictions start', 'channel.prediction.progress': 'Prediction points',
  'channel.prediction.lock': 'Predictions close', 'channel.prediction.end': 'Predictions end',
  'channel.goal.begin': 'Goals start', 'channel.goal.progress': 'Goal progress', 'channel.goal.end': 'Goals end',
  'channel.charity_campaign.donate': 'Charity donations', 'channel.charity_campaign.start': 'Charity campaigns start',
  'channel.charity_campaign.progress': 'Charity campaign totals', 'channel.charity_campaign.stop': 'Charity campaigns end',
  'channel.chat.message': 'Chat messages', 'channel.chat.message_delete': 'Deleted chat messages',
  'channel.chat.clear_user_messages': 'Chat of banned viewers', 'channel.chat.clear': 'Cleared chat',
  'channel.shoutout.receive': 'Shoutouts', 'channel.ad_break.begin': 'Ad breaks', 'stream.online': 'Going live',
  'stream.offline': 'Going offline',
};

const ID_URL = 'https://id.twitch.tv';
const API_URL = 'https://api.twitch.tv/helix';
const EVENTSUB_URL = 'wss://eventsub.wss.twitch.tv/ws';
/** Twitch asks every app to check its logins once an hour. */
const CHECK_MS = 3600000;

/** A form as application/x-www-form-urlencoded. */
export function form(fields) {
  return Object.entries(fields).map(([k, v]) => `${encodeURIComponent(k)}=${encodeURIComponent(v)}`).join('&');
}

function parse(text) {
  try {
    const o = JSON.parse(text || '{}');
    return o && typeof o === 'object' ? o : {};
  } catch (e) {
    return {};
  }
}

/** No network, too many requests or a problem of Twitch's: no answer to the question, later there may be one. */
const passing = (status) => status === 0 || status === 429 || status >= 500;
/** 2, 4, 8, ... seconds, at most a minute. */
const waitMs = (tries) => Math.min(60, 2 << Math.min(tries, 5)) * 1000;
/** What such a status is called where the player looks. */
const passingText = (status) => (status === 0 || status === 200 ? 'Twitch cannot be reached right now.' : `Twitch has a problem right now (${status}).`);

export class TwitchClient {
  /**
   * @param {{http: function(string, string, object, string): Promise<{status: number, body: string}>,
   *   WebSocket?: function, values: function(string): any, set: function(string, any): void,
   *   loadTokens: function(): Promise<object|null>, saveTokens: function(object|null): void,
   *   onChange?: function(): void, onEvent?: function(string, object): void, events?: boolean,
   *   now?: function(): number, open?: function(string): void}} o
   */
  constructor(o) {
    this.http = o.http;
    this.WS = o.WebSocket || (typeof WebSocket === 'function' ? WebSocket : null);
    this.values = o.values;
    this.set = o.set;
    this.loadTokens = o.loadTokens;
    this.saveTokens = o.saveTokens;
    this.onChange = o.onChange || (() => {});
    this.onEvent = o.onEvent || (() => {});
    this.wantEvents = o.events !== false;
    this.now = o.now || (() => Date.now());
    this.access = '';
    this.refreshToken = '';
    this.login = String(this.values('twitch/login') || '');
    this.userId = String(this.values('twitch/user_id') || '');
    this.deviceCode = '';
    this.userCode = '';
    this.verifyUrl = '';
    this.codeExpires = 0;
    this.pollTimer = null;
    this.socket = null;
    this.events = 'off';
    this.sessionId = '';
    this.moving = false;
    this.keepaliveMs = 20000;
    this.keepaliveTimer = null;
    this.reconnectTimer = null;
    this.reconnectTries = 0;
    this.checkTimer = null;
    /** Each kind of event: {type, ok, problem, again}; again: missing for the moment, asked for again. */
    this.subs = [];
    this.subscribeAgain = [];
    this.subscribeTimer = null;
    this.subscribeTries = 0;
    this.channelLive = false;
    this.error = '';
    this.refreshing = null;
  }

  /** "logged_out", "code" (waiting for the player) or "logged_in". */
  get state() {
    if (this.access || (this.login && this.userId && !this.deviceCode)) return 'logged_in';
    if (this.deviceCode) return 'code';
    return 'logged_out';
  }

  /** The login to show in the public room list now: live, logged in and switched on; else "". */
  roomStream() {
    if (!this.channelLive || !this.login || !this.values('twitch/show_in_rooms')) return '';
    return this.login.toLowerCase();
  }

  fail(message) {
    this.error = message;
    this.onChange();
  }

  async post(url, fields) {
    const r = await this.http('POST', url, { 'Content-Type': 'application/x-www-form-urlencoded' }, form(fields));
    return { status: r.status, data: parse(r.body) };
  }

  // ------------------------------------------------------------ logging in

  /** With the saved login, if there is one. */
  async start() {
    if (!this.login) return;
    const t = await this.loadTokens();
    this.access = (t && t.access) || '';
    this.refreshToken = (t && t.refresh) || '';
    if (!this.access) {
      this.setLoggedOut('The Twitch login is gone from the password store. Log in again.');
      return;
    }
    await this.validate();
  }

  async logIn() {
    this.cancelLogIn();
    this.error = '';
    const r = await this.post(`${ID_URL}/oauth2/device`, { client_id: CLIENT_ID, scopes: SCOPES });
    if (r.status !== 200 || !r.data.device_code) {
      this.fail(`Twitch did not start the login (${r.data.message || r.status}).`);
      return;
    }
    this.deviceCode = r.data.device_code;
    this.userCode = r.data.user_code || '';
    this.verifyUrl = r.data.verification_uri || '';
    this.codeExpires = this.now() + (Number(r.data.expires_in) || 1800) * 1000;
    const every = Math.max(2, Number(r.data.interval) || 5) * 1000;
    this.pollTimer = setInterval(() => this.pollToken(), every);
    this.onChange();
  }

  cancelLogIn() {
    if (this.pollTimer) clearInterval(this.pollTimer);
    this.pollTimer = null;
    this.deviceCode = '';
    this.userCode = '';
    this.verifyUrl = '';
    this.onChange();
  }

  async pollToken() {
    if (!this.deviceCode) return;
    if (this.now() > this.codeExpires) {
      this.cancelLogIn();
      this.fail('The code ran out. Log in again.');
      return;
    }
    const code = this.deviceCode;
    const r = await this.post(`${ID_URL}/oauth2/token`, { client_id: CLIENT_ID, scopes: SCOPES, device_code: code,
      grant_type: 'urn:ietf:params:oauth:grant-type:device_code' });
    if (this.deviceCode !== code) return;
    if (r.status === 200 && r.data.access_token) {
      if (this.pollTimer) clearInterval(this.pollTimer);
      this.pollTimer = null;
      this.access = r.data.access_token;
      this.refreshToken = r.data.refresh_token || '';
      this.deviceCode = '';
      this.userCode = '';
      this.verifyUrl = '';
      this.storeTokens();
      await this.validate();
      return;
    }
    const message = r.data.message || '';
    // Not confirmed yet, or no answer right now: the code still counts
    if (message === 'authorization_pending' || message === 'slow_down' || passing(r.status)) return;
    this.cancelLogIn();
    this.fail(`Twitch did not log you in (${message || r.status}).`);
  }

  /** Checks the login, then connects to the events if they are not there; `again`: with an access token just renewed. */
  async validate(again = false) {
    clearTimeout(this.checkTimer);
    this.checkTimer = null;
    if (!this.access) return;
    this.checkTimer = setTimeout(() => this.validate(), CHECK_MS);
    const token = this.access;
    const r = await this.http('GET', `${ID_URL}/oauth2/validate`, { Authorization: `OAuth ${token}` }, '');
    const o = parse(r.body);
    if (!this.access) return; // logged out meanwhile
    if (r.status === 401 && !again) {
      const renewal = await this.refresh(token);
      if (renewal === 'done') await this.validate(true);
      else if (renewal === 'later') this.checkLater(0);
      else if (this.access) this.setLoggedOut('Twitch ended the login. Log in again.');
      return;
    }
    if (r.status !== 200 || !o.user_id) {
      this.checkLater(r.status);
      return;
    }
    this.login = o.login || '';
    this.userId = o.user_id;
    // A login from before 1.4.5 may not write in the chat: log in again for it
    this.canWrite = (o.scopes || []).includes('user:write:chat');
    this.set('twitch/login', this.login);
    this.set('twitch/user_id', this.userId);
    this.error = '';
    this.onChange();
    if (this.wantEvents && this.events !== 'on' && this.events !== 'connecting') this.connect();
  }

  /** Twitch did not say whether the login holds: it stays, and is checked again soon. */
  checkLater(status) {
    // The events go on as long as they come; the next check is an hour away at most
    if (this.events === 'on') return;
    this.fail(passingText(status));
    this.scheduleReconnect();
  }

  /**
   * A new access token in place of `used`, which got a 401: 'done', 'refused' (Twitch ended the login) or
   * 'later'. A refresh token works once: one request, and everybody who needs its answer waits for it. Another
   * page may have used it: its new one then.
   */
  refresh(used) {
    if (this.access && this.access !== used) return Promise.resolve('done'); // renewed since that request was sent
    if (!this.refreshing) {
      this.refreshing = (async () => {
        const once = this.refreshToken;
        if (!once) return 'refused';
        const r = await this.post(`${ID_URL}/oauth2/token`, { client_id: CLIENT_ID, grant_type: 'refresh_token', refresh_token: once });
        const changed = () => this.refreshToken !== once; // logged out, or logged in anew, meanwhile
        if (changed()) return this.access ? 'done' : 'refused';
        if (r.status === 200 && r.data.access_token) {
          this.access = r.data.access_token;
          this.refreshToken = r.data.refresh_token || once;
          this.storeTokens();
          return 'done';
        }
        if (r.status !== 400 && r.status !== 401) return 'later';
        // The other page's may take a moment to be kept
        for (const wait of [0, 1500]) {
          if (wait) await new Promise((resolve) => { setTimeout(resolve, wait); });
          const t = await this.loadTokens();
          if (changed()) return this.access ? 'done' : 'refused';
          if (t && t.refresh && t.refresh !== once && t.access) {
            this.access = t.access;
            this.refreshToken = t.refresh;
            return 'done';
          }
        }
        this.setLoggedOut('Twitch ended the login. Log in again.');
        return 'refused';
      })().finally(() => { this.refreshing = null; });
    }
    return this.refreshing;
  }

  storeTokens() {
    this.saveTokens({ access: this.access, refresh: this.refreshToken, login: this.login, userId: this.userId });
  }

  async logOut() {
    if (this.access) this.post(`${ID_URL}/oauth2/revoke`, { client_id: CLIENT_ID, token: this.access }).catch(() => {});
    this.setLoggedOut('');
  }

  setLoggedOut(error) {
    this.stopEvents();
    this.saveTokens(null);
    this.access = '';
    this.refreshToken = '';
    this.login = '';
    this.userId = '';
    this.set('twitch/login', '');
    this.set('twitch/user_id', '');
    this.channelLive = false;
    this.error = error;
    this.onChange();
  }

  // ------------------------------------------------------------ the API

  /** A call to Helix: path like "/channel_points/custom_rewards". Resolves {status, data}. */
  async helix(method, path, body, again = false) {
    const token = this.access;
    const headers = { 'Client-Id': CLIENT_ID, Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' };
    const r = await this.http(method, API_URL + path, headers, body ? JSON.stringify(body) : '');
    if (r.status === 401 && !again) {
      // The access token ran out: the new one, and the same call once more
      const renewal = await this.refresh(token);
      if (renewal === 'done') return this.helix(method, path, body, true);
      if (renewal === 'later') return { status: 0, data: {} };
    }
    return { status: r.status, data: parse(r.body) };
  }

  /** Writes in the channel's chat as the player; gives '' or what went wrong (as the desktop's SendChat). */
  async sendChat(text) {
    const line = text.replace(/\s+/g, ' ').trim().slice(0, 500);
    if (!line) return '';
    if (!this.userId || !this.canWrite) return 'There is no chat the app can write in.';
    const r = await this.helix('POST', '/chat/messages', { broadcaster_id: this.userId, sender_id: this.userId, message: line });
    if (r.status !== 200) return r.status === 0 ? 'Twitch cannot be reached right now.' : `Twitch did not take the message (${r.status}).`;
    const o = ((r.data || {}).data || [])[0] || {};
    if (o.is_sent !== false) return '';
    return String((o.drop_reason || {}).message || 'Twitch did not show the message.').slice(0, 200);
  }

  // ------------------------------------------------------------ events

  connect() {
    if (!this.access || !this.userId || !this.WS) return;
    this.moving = false;
    clearTimeout(this.reconnectTimer);
    this.closeSocket();
    this.events = 'connecting';
    this.onChange();
    this.open(EVENTSUB_URL);
  }

  open(url) {
    let s;
    try {
      s = new this.WS(url);
    } catch (e) {
      this.scheduleReconnect();
      return;
    }
    const previous = this.socket;
    this.socket = s;
    s.onmessage = (m) => { if (this.socket === s) this.onMessage(typeof m.data === 'string' ? m.data : ''); };
    s.onclose = () => { if (this.socket === s) this.scheduleReconnect(); };
    s.onerror = () => {};
    // Twitch's move: the old one goes once the new one is there
    if (previous && this.moving) {
      previous.onclose = null;
      previous.onmessage = null;
      try { previous.close(); } catch (e) { /* gone */ }
    }
  }

  closeSocket() {
    if (!this.socket) return;
    const s = this.socket;
    this.socket = null;
    s.onclose = null;
    s.onmessage = null;
    try { s.close(); } catch (e) { /* gone */ }
  }

  stopEvents() {
    clearTimeout(this.reconnectTimer);
    clearTimeout(this.keepaliveTimer);
    clearTimeout(this.checkTimer);
    clearTimeout(this.subscribeTimer);
    this.reconnectTimer = null;
    this.keepaliveTimer = null;
    this.checkTimer = null;
    this.subscribeTimer = null;
    this.sessionId = '';
    this.closeSocket();
    this.events = 'off';
    this.subs = [];
  }

  scheduleReconnect() {
    clearTimeout(this.keepaliveTimer);
    // What was asked for went with the connection
    clearTimeout(this.subscribeTimer);
    this.subscribeTimer = null;
    this.sessionId = '';
    if (!this.access) return;
    this.closeSocket();
    this.events = 'error';
    this.onChange();
    clearTimeout(this.reconnectTimer);
    // The login first, then the events: the access token may have run out meanwhile
    this.reconnectTimer = setTimeout(() => this.validate(), waitMs(this.reconnectTries++));
  }

  /** One message of EventSub. */
  onMessage(text) {
    const msg = parse(text);
    const metadata = msg.metadata || {};
    const payload = msg.payload || {};
    const kind = metadata.message_type || '';
    const session = payload.session || {};
    const keepalive = Number(session.keepalive_timeout_seconds) || 0;
    if (keepalive > 0) this.keepaliveMs = (keepalive + 10) * 1000;
    clearTimeout(this.keepaliveTimer);
    this.keepaliveTimer = setTimeout(() => this.scheduleReconnect(), this.keepaliveMs);
    if (kind === 'session_welcome') {
      this.reconnectTries = 0;
      this.sessionId = session.id || '';
      this.events = 'on';
      this.error = '';
      this.onChange();
      // A welcome after Twitch's own "reconnect" keeps the subscriptions; any other needs them anew
      if (!this.moving) this.subscribe(this.sessionId);
      this.moving = false;
    } else if (kind === 'session_reconnect') {
      const url = session.reconnect_url || '';
      if (/^wss?:\/\//.test(url)) {
        this.moving = true;
        this.open(url);
      }
    } else if (kind === 'notification') {
      const type = metadata.subscription_type || '';
      const event = payload.event || {};
      if (type === 'stream.online' || type === 'stream.offline') {
        this.channelLive = type === 'stream.online';
        this.onChange();
      }
      this.onEvent(type, event);
    } else if (kind === 'revocation') {
      const sub = payload.subscription || {};
      this.setSubscription(sub.type || '', false, sub.status || '');
    }
  }

  /** Asks for every kind of event, or for `only` these once more. */
  subscribe(session, only) {
    if (!only) {
      this.subs = [];
      this.subscribeAgain = [];
      this.subscribeTries = 0;
      clearTimeout(this.subscribeTimer);
      this.subscribeTimer = null;
    }
    for (const [type, version, which] of SUBSCRIPTIONS) {
      if (only && !only.includes(type)) continue;
      const condition = {};
      if (which === 'to') condition.to_broadcaster_user_id = this.userId;
      else condition.broadcaster_user_id = this.userId;
      if (which === 'bm') condition.moderator_user_id = this.userId;
      if (which === 'bu') condition.user_id = this.userId;
      const body = { type, version, condition, transport: { method: 'websocket', session_id: session } };
      this.helix('POST', '/eventsub/subscriptions', body).then((r) => {
        if (session !== this.sessionId) return;
        if (r.status === 202 || r.status === 200 || r.status === 409) this.setSubscription(type, true, '');
        else if (passing(r.status)) {
          this.setSubscription(type, false, passingText(r.status), true);
          this.subscribeAgain.push(type);
          this.subscribeTimer = this.subscribeTimer || setTimeout(() => {
            this.subscribeTimer = null;
            this.subscribe(this.sessionId, this.subscribeAgain.splice(0));
          }, waitMs(this.subscribeTries++));
        } else this.setSubscription(type, false, (r.data && r.data.message) || String(r.status));
      });
    }
  }

  setSubscription(type, ok, problem, again = false) {
    const s = this.subs.find((x) => x.type === type);
    if (s) {
      s.ok = ok;
      s.problem = problem;
      s.again = again;
    } else {
      this.subs.push({ type, ok, problem, again });
    }
    this.onChange();
  }

  close() {
    this.stopEvents();
    if (this.pollTimer) clearInterval(this.pollTimer);
    this.pollTimer = null;
  }
}
