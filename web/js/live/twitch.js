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
    this.subs = [];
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
    await this.validate(false);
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
      await this.validate(true);
      return;
    }
    const message = r.data.message || '';
    if (message === 'authorization_pending' || message === 'slow_down') return;
    this.cancelLogIn();
    this.fail(`Twitch did not log you in (${message || r.status}).`);
  }

  async validate(fresh) {
    const r = await this.http('GET', `${ID_URL}/oauth2/validate`, { Authorization: `OAuth ${this.access}` }, '');
    const o = parse(r.body);
    if (r.status === 401 && this.refreshToken) {
      if (await this.refresh()) await this.validate(true);
      else this.setLoggedOut('Twitch ended the login. Log in again.');
      return;
    }
    if (r.status !== 200) {
      if (r.status === 0) {
        // No internet right now: the login stays, and it is tried again later
        this.fail('Twitch cannot be reached right now.');
        this.scheduleReconnect(() => this.validate(fresh));
        return;
      }
      this.setLoggedOut(`Twitch did not take the login (${r.status}). Log in again.`);
      return;
    }
    this.login = o.login || '';
    this.userId = o.user_id || '';
    // A login from before 1.4.5 may not write in the chat: log in again for it
    this.canWrite = (o.scopes || []).includes('user:write:chat');
    this.set('twitch/login', this.login);
    this.set('twitch/user_id', this.userId);
    if (fresh) this.storeTokens();
    this.error = '';
    this.onChange();
    if (this.wantEvents) this.connect();
  }

  /** A new access token; a refresh token works once, so another page may have used it: its new one then. */
  refresh() {
    if (!this.refreshing) {
      this.refreshing = (async () => {
        if (!this.refreshToken) return false;
        const used = this.refreshToken;
        const r = await this.post(`${ID_URL}/oauth2/token`, { client_id: CLIENT_ID, grant_type: 'refresh_token', refresh_token: used });
        if (r.status === 200 && r.data.access_token) {
          this.access = r.data.access_token;
          this.refreshToken = r.data.refresh_token || used;
          this.storeTokens();
          return true;
        }
        const t = await this.loadTokens();
        if (t && t.refresh && t.refresh !== used && t.access) {
          this.access = t.access;
          this.refreshToken = t.refresh;
          return true;
        }
        return false;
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
  async helix(method, path, body) {
    const headers = { 'Client-Id': CLIENT_ID, Authorization: `Bearer ${this.access}`, 'Content-Type': 'application/json' };
    const r = await this.http(method, API_URL + path, headers, body ? JSON.stringify(body) : '');
    if (r.status === 401 && this.refreshToken) {
      if (!(await this.refresh())) return { status: 401, data: {} };
      return this.helix(method, path, body);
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
    this.reconnectTimer = null;
    this.keepaliveTimer = null;
    this.closeSocket();
    this.events = 'off';
    this.subs = [];
  }

  scheduleReconnect(then) {
    clearTimeout(this.keepaliveTimer);
    if (!this.access) return;
    this.closeSocket();
    this.events = 'error';
    this.onChange();
    // 2, 4, 8, ... seconds, at most a minute
    const wait = Math.min(60, 2 << Math.min(this.reconnectTries, 5));
    this.reconnectTries++;
    clearTimeout(this.reconnectTimer);
    this.reconnectTimer = setTimeout(() => (then ? then() : this.connect()), wait * 1000);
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

  subscribe(session) {
    this.subs = [];
    for (const [type, version, which] of SUBSCRIPTIONS) {
      const condition = {};
      if (which === 'to') condition.to_broadcaster_user_id = this.userId;
      else condition.broadcaster_user_id = this.userId;
      if (which === 'bm') condition.moderator_user_id = this.userId;
      if (which === 'bu') condition.user_id = this.userId;
      const body = { type, version, condition, transport: { method: 'websocket', session_id: session } };
      this.helix('POST', '/eventsub/subscriptions', body).then((r) => {
        if (session !== this.sessionId) return;
        if (r.status === 202 || r.status === 200 || r.status === 409) this.setSubscription(type, true, '');
        else this.setSubscription(type, false, (r.data && r.data.message) || String(r.status));
      });
    }
  }

  setSubscription(type, ok, problem) {
    const s = this.subs.find((x) => x.type === type);
    if (s) {
      s.ok = ok;
      s.problem = problem;
    } else {
      this.subs.push({ type, ok, problem });
    }
    this.onChange();
  }

  close() {
    this.stopEvents();
    if (this.pollTimer) clearInterval(this.pollTimer);
    this.pollTimer = null;
  }
}
