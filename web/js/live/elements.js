// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The Twitch elements on the stream, as the desktop app's TwitchElements
// (gui/src/twitchelements.cpp): latest follower, sub, gift subs, bits, raid and channel point
// redemption; top cheerer, this stream's counts, viewers and uptime; follower and sub goals, hype
// train, poll, prediction, charity and ad break (only while they run); the recent events in one
// line, and the Twitch chat. Drawn by the desktop's own OBS page (gui/res/overlay/twitch.js) from
// page(). "Latest" ones are remembered across streams (twitch_latest/*). No DOM.
//
// What the elements show (data), by key:
//   follower {name, at} · subscriber {name, tier, months} · gift {name, count, total} · bits {name, bits}
//   raid {name, viewers} · redemption {name, reward, cost} · topcheer {name, bits, avatar, stream}
//   session {followers, subs, bits} · viewers (-1 unknown) · since (ms, 0 when not live)
//   goal_follow, goal_sub {current, target, text} · hype {level, progress, goal, top, ends}
//   poll {title, choices: [{title, votes}], total, ends, done}
//   prediction {title, outcomes: [{title, points, users}], locks, locked, winner, done}
//   charity {name, current, target} · adbreak {next, until} · recent [{kind, name, text}] newest first
//   chat [{id, uid, name, color, text, badges}]

import { blockedWords, clean, hashText, money, tier, timeMs } from './text.js';

/** Each element: its group, emblem, and first place (gui/src/twitchelements.cpp's kElements, clear of the overlay's cards). */
export const ELEMENTS = [
  ['follower', 'latest', 'heart', true, 1.0, 0.085, 'Latest follower', 'The newest follower’s name'],
  ['subscriber', 'latest', 'star', true, 1.0, 0.193, 'Latest subscriber', 'Newest sub with tier and months'],
  ['gift', 'latest', 'gift', false, 0.62, 0.21, 'Latest gift subs', 'Who gifted last, and how many'],
  ['bits', 'latest', 'gem', true, 1.0, 0.301, 'Latest bits', 'Who cheered last, and how much'],
  ['raid', 'latest', 'raid', false, 0.62, 0.315, 'Latest raid', 'Who raided last, with how many'],
  ['redemption', 'latest', 'points', false, 0.62, 0.42, 'Latest redemption', 'Last reward and who took it'],
  ['topcheer', 'counters', 'crown', false, 0.62, 0.0, 'Top cheerer', 'Most bits this stream or all time'],
  ['session', 'counters', 'star', false, 0.62, 0.105, 'This stream', 'New followers, subs and bits this stream'],
  ['viewers', 'counters', 'viewer', true, 1.0, 0.0, 'Viewers', 'How many watch right now'],
  ['uptime', 'counters', 'clock', true, 1.0, 0.06, 'Uptime', 'How long you have been live'],
  ['goal_follow', 'live', 'target', true, 0.5, 0.836, 'Follower goal', 'Your follower goal as a bar'],
  ['goal_sub', 'live', 'star', true, 0.5, 1.0, 'Sub goal', 'Your sub goal as a bar'],
  ['hype', 'live', 'hype', true, 0.0, 0.655, 'Hype train', 'Level, progress and time left'],
  ['poll', 'live', 'poll', true, 1.0, 0.535, 'Poll', 'The question and live results'],
  ['prediction', 'live', 'prediction', true, 1.0, 0.99, 'Prediction', 'Both outcomes with points and odds'],
  ['charity', 'live', 'charity', true, 0.5, 0.673, 'Charity', 'Raised so far and the target'],
  ['adbreak', 'live', 'ad', true, 1.0, 0.738, 'Ad break', 'Countdown, and when you are back'],
  ['recent', 'all', 'recent', false, 0.0, 1.0, 'Recent events', 'The last events in one line'],
  ['chat', 'all', 'chat', true, 0.0, 0.387, 'Twitch chat', 'Chat messages on the game picture'],
].map(([id, group, icon, show, x, y, name, what]) => ({ id, group, icon, show, x, y, name, what }));

const REMEMBERED = ['follower', 'subscriber', 'gift', 'bits', 'raid', 'redemption', 'top_all'];

/** The settings of the elements with their defaults (the desktop's "twitch_elements/<key>"). */
export function elementDefaults() {
  const d = {};
  for (const e of ELEMENTS) {
    d[`twitch_elements/${e.id}_show`] = e.show;
    d[`twitch_elements/${e.id}_x`] = e.x;
    d[`twitch_elements/${e.id}_y`] = e.y;
    d[`twitch_elements/${e.id}_scale`] = 100;
  }
  d['twitch_elements/uptime_joined'] = true;
  d['twitch_elements/topcheer_span'] = 'stream';
  return d;
}

/** The made-up channel of the designs, to see and place the elements while arranging. */
export function sample() {
  return {
    sample: true,
    follower: { name: 'luna_plays', at: 120000 },
    subscriber: { name: 'pixelwolf', tier: 'Tier 1', months: 6 },
    gift: { name: 'nightowl', count: 5, total: 25 },
    bits: { name: 'sunny_k', bits: 500 },
    raid: { name: 'tobi_tv', viewers: 42 },
    redemption: { name: 'mira', reward: 'Jump!', cost: 500 },
    topcheer: { name: 'sunny_k', bits: 2500, avatar: '', stream: true },
    session: { followers: 12, subs: 3, bits: 2400 },
    viewers: 1284,
    since: (2 * 3600 + 14 * 60 + 5) * 1000,
    goal_follow: { current: 412, target: 500, text: 'next goal: a full no-hit run' },
    goal_sub: { current: 37, target: 50, text: 'at 50 we play the hardest mode' },
    hype: { level: 3, progress: 720, goal: 1000, top: 'nightowl', ends: 161000 },
    poll: { title: 'Which boss do we fight next?', choices: [{ title: 'Fire Golem', votes: 553 }, { title: 'Ice Queen', votes: 317 },
      { title: 'Shadow Twins', votes: 154 }], total: 1024, ends: 48000, done: false },
    prediction: { title: 'Will Nova beat the boss first try?', outcomes: [{ title: 'Yes', points: 48200, users: 310 },
      { title: 'No', points: 29500, users: 190 }], locks: 72000, locked: false, winner: -1, done: false },
    charity: { name: '[YOUR CAUSE]', current: '€1,240', target: '€2,000', progress: 0.62 },
    adbreak: { next: 260000, until: 0 },
    recent: [
      { kind: 'follow', name: 'luna_plays', text: 'followed' },
      { kind: 'sub', name: 'pixelwolf', text: 'subscribed · 6 months' },
      { kind: 'bits', name: 'sunny_k', text: 'cheered 500' },
      { kind: 'raid', name: 'tobi_tv', text: 'raided with 42' },
      { kind: 'points', name: 'mira', text: 'redeemed Jump!' },
      { kind: 'gift', name: 'nightowl', text: 'gifted 5 subs' },
    ],
    chat: [
      { id: 's1', name: 'kirobyte', color: '#FF7F50', text: 'that dodge was clean', badges: ['sub'] },
      { id: 's2', name: 'luna_plays', color: '#1E90FF', text: 'first time here, love the co-op setup!', badges: [] },
      { id: 's3', name: 'sunny_k', color: '#DAA520', text: 'do the jump again', badges: ['sub', 'bits'] },
      { id: 's4', name: 'modbot', color: '#34D399', text: 'Welcome luna_plays! Be nice, have fun.', badges: ['mod'] },
      { id: 's5', name: 'pixelwolf', color: '#FF69B4', text: 'Mia carrying this run', badges: ['sub'] },
    ],
  };
}

const PALETTE = ['#FF0000', '#0000FF', '#008000', '#B22222', '#FF7F50', '#9ACD32', '#FF4500', '#2E8B57', '#DAA520', '#D2691E',
  '#5F9EA0', '#1E90FF', '#FF69B4', '#8A2BE2', '#00FF7F'];

export class TwitchElements {
  /**
   * @param {{values: function(string): any, set: function(string, any): void, now?: function(): number,
   *   helix?: function(string, string, object=): Promise<{status: number, data: object}>, onChange?: function(): void,
   *   look?: function(): string, setTimeout?: function, setInterval?: function, clearInterval?: function}} o
   */
  constructor(o) {
    this.values = o.values;
    this.set = o.set;
    this.now = o.now || (() => Date.now());
    this.helix = o.helix || (async () => ({ status: 0, data: {} }));
    this.onChange = o.onChange || (() => {});
    this.look = o.look || (() => 'transparent');
    this.later = o.setTimeout || ((fn, ms) => setTimeout(fn, ms));
    this.every = o.setInterval || ((fn, ms) => setInterval(fn, ms));
    this.stopEvery = o.clearInterval || ((t) => clearInterval(t));
    this.current = {};
    this.loggedIn = false;
    this.userId = '';
    this.twitchLive = false;
    this.appLive = false;
    this.polledOnce = false;
    this.streamBits = new Map();
    this.streamBitsNames = new Map();
    this.avatarFor = '';
    this.serials = new Map();
    this.serial = 0;
    this.pollTimer = null;
    this.pollMs = 60000;
    this.load();
  }

  get blocked() {
    return blockedWords(this.values('alerts/blocked'));
  }

  clean(text, max) {
    return clean(text, max, this.blocked);
  }

  name(e, key = 'user_name') {
    if (e.is_anonymous) return 'Anonymous';
    let n = e[key] || '';
    if (!n) n = e.user_login || '';
    return this.clean(n || 'Somebody', 25);
  }

  /** Logged in to Twitch and live, there or with the app's own stream: the elements show. */
  active() {
    return this.loggedIn && (this.twitchLive || this.appLive);
  }

  load() {
    for (const key of REMEMBERED) {
      const o = this.values(`twitch_latest/${key}`);
      if (o && typeof o === 'object' && Object.keys(o).length) this.current[key] = o;
    }
    const s = this.values('twitch_latest/session');
    if (s && typeof s === 'object' && Object.keys(s).length) {
      this.current.session = s;
      const top = s.top || {};
      if (top.uid) {
        this.streamBits.set(top.uid, Number(top.bits) | 0);
        this.streamBitsNames.set(top.uid, top.name || '');
      }
    }
    this.current.viewers = -1;
    this.current.since = 0;
  }

  remember(id) {
    this.set(`twitch_latest/${id}`, this.current[id] || {});
  }

  /** The top cheerer of the span chosen, then the page anew. */
  changed() {
    let top = {};
    if (this.values('twitch_elements/topcheer_span') === 'all') {
      top = Object.assign({}, this.current.top_all || {}, { stream: false });
    } else {
      let best = '';
      let most = 0;
      for (const [uid, bits] of this.streamBits) {
        if (bits > most) {
          most = bits;
          best = uid;
        }
      }
      if (best) top = { uid: best, name: this.streamBitsNames.get(best) || '', bits: most, stream: true };
    }
    if (top.name) {
      const uid = top.uid || '';
      if (uid === this.avatarFor) top.avatar = this.current.avatar || '';
      else if (uid && this.values('twitch_elements/topcheer_show')) this.fetchAvatar(uid);
      this.current.topcheer = top;
    } else {
      delete this.current.topcheer;
    }
    this.onChange();
  }

  /** Settings, data and made-up data for the OBS page (/twitch/data). */
  page() {
    const places = {};
    for (const e of ELEMENTS) {
      places[e.id] = {
        on: !!this.values(`twitch_elements/${e.id}_show`),
        x: Number(this.values(`twitch_elements/${e.id}_x`)) || 0,
        y: Number(this.values(`twitch_elements/${e.id}_y`)) || 0,
        scale: Math.max(40, Math.min(250, Number(this.values(`twitch_elements/${e.id}_scale`)) | 0)),
      };
    }
    return { look: this.look(), joined: !!this.values('twitch_elements/uptime_joined'), places, active: this.active(),
      data: this.current, sample: sample() };
  }

  /** A setting changed (Store on the desktop). */
  settingChanged(key) {
    if (key === 'twitch_elements/adbreak_show' && this.values(key)) this.poll();
    if (key === 'twitch_elements/topcheer_span' || key === 'twitch_elements/topcheer_show') {
      this.changed();
      this.fetchLeaderboard();
      return;
    }
    this.onChange();
  }

  /** Every element back to its first place and size. */
  resetPlaces() {
    for (const e of ELEMENTS) {
      this.set(`twitch_elements/${e.id}_x`, e.x);
      this.set(`twitch_elements/${e.id}_y`, e.y);
      this.set(`twitch_elements/${e.id}_scale`, 100);
    }
    this.set('twitch_elements/uptime_joined', true);
  }

  /** A place dragged on the page: "<id>_x" or "<id>_y" with 0..1. */
  setPlace(key, value) {
    const m = /^([a-z_]+)_(x|y)$/.exec(key);
    if (!m || !ELEMENTS.some((e) => e.id === m[1]) || !(value >= 0 && value <= 1)) return false;
    this.set(`twitch_elements/${key}`, value);
    return true;
  }

  /** Logged in or out (TwitchClient's state). */
  setLoggedIn(on, userId = '') {
    this.userId = userId;
    if (on === this.loggedIn) return;
    this.loggedIn = on;
    if (on) {
      this.restartPoll();
      this.fetchStart();
    } else {
      if (this.pollTimer) this.stopEvery(this.pollTimer);
      this.pollTimer = null;
      this.twitchLive = false;
      for (const key of ['goal_follow', 'goal_sub', 'hype', 'poll', 'prediction', 'charity', 'adbreak', 'chat']) delete this.current[key];
      this.current.viewers = -1;
      this.changed();
    }
  }

  /** The app's own stream is on air (or not): the uptime counts from now, and Twitch is asked sooner. */
  setAppLive(on) {
    this.appLive = on;
    if (on && !this.current.since) {
      this.current.since = this.now();
      this.changed();
    } else if (!on && !this.twitchLive && this.current.since) {
      this.current.since = 0;
      this.changed();
    }
    const ms = on && !this.twitchLive ? 20000 : 60000;
    if (ms !== this.pollMs) {
      this.pollMs = ms;
      if (this.loggedIn) this.restartPoll();
    }
    this.onChange();
  }

  restartPoll() {
    if (this.pollTimer) this.stopEvery(this.pollTimer);
    this.pollTimer = this.every(() => this.poll(), this.pollMs);
  }

  addRecent(kind, name, text) {
    const list = (this.current.recent || []).slice();
    list.unshift({ kind, name, text });
    while (list.length > 12) list.pop();
    this.current.recent = list;
  }

  clearLater(key, ms) {
    const mine = ++this.serial;
    this.serials.set(key, mine);
    this.later(() => {
      if (this.serials.get(key) !== mine) return;
      delete this.current[key];
      this.changed();
    }, ms);
  }

  setStreamStart(ms) {
    if (ms <= 0) return;
    this.current.since = ms;
    const s = Object.assign({}, this.current.session || {});
    if (s.since !== ms) {
      const fresh = { since: ms, followers: 0, subs: 0, bits: 0 };
      this.current.session = fresh;
      this.streamBits.clear();
      this.streamBitsNames.clear();
      this.set('twitch_latest/session', fresh);
    }
  }

  /** An EventSub notification. */
  onTwitchEvent(type, e) {
    e = e || {};
    const now = this.now();
    const session = Object.assign({}, this.current.session || {});
    const count = (key, add) => { session[key] = (Number(session[key]) | 0) + add; };
    let sessionChanged = false;
    if (type === 'channel.follow') {
      const name = this.name(e);
      this.current.follower = { name, at: now };
      this.remember('follower');
      count('followers', 1);
      sessionChanged = true;
      this.addRecent('follow', name, 'followed');
    } else if (type === 'channel.subscribe') {
      if (e.is_gift) return;
      const name = this.name(e);
      this.current.subscriber = { name, tier: tier(e.tier), months: 1 };
      this.remember('subscriber');
      count('subs', 1);
      sessionChanged = true;
      this.addRecent('sub', name, `subscribed · ${tier(e.tier)}`);
    } else if (type === 'channel.subscription.message') {
      const name = this.name(e);
      const months = Math.max(1, e.cumulative_months == null ? 1 : Number(e.cumulative_months) | 0);
      this.current.subscriber = { name, tier: tier(e.tier), months };
      this.remember('subscriber');
      count('subs', 1);
      sessionChanged = true;
      this.addRecent('sub', name, `subscribed · ${months} months`);
    } else if (type === 'channel.subscription.gift') {
      const name = this.name(e);
      const total = Math.max(1, e.total == null ? 1 : Number(e.total) | 0);
      this.current.gift = { name, count: total, total: Number(e.cumulative_total) | 0 };
      this.remember('gift');
      count('subs', total);
      sessionChanged = true;
      this.addRecent('gift', name, total === 1 ? 'gifted a sub' : `gifted ${total} subs`);
    } else if (type === 'channel.cheer') {
      const name = this.name(e);
      const bits = Math.max(0, Number(e.bits) | 0);
      this.current.bits = { name, bits };
      this.remember('bits');
      count('bits', bits);
      sessionChanged = true;
      if (!e.is_anonymous) {
        const uid = e.user_id || e.user_login || name;
        this.streamBits.set(uid, (this.streamBits.get(uid) || 0) + bits);
        this.streamBitsNames.set(uid, name);
        let best = '';
        for (const [u, b] of this.streamBits) if (!best || b > this.streamBits.get(best)) best = u;
        session.top = { uid: best, name: this.streamBitsNames.get(best) || '', bits: this.streamBits.get(best) || 0 };
      }
      this.addRecent('bits', name, `cheered ${bits}`);
      this.later(() => this.fetchLeaderboard(), 15000);
    } else if (type === 'channel.raid') {
      const name = this.name(e, 'from_broadcaster_user_name');
      const viewers = Math.max(0, Number(e.viewers) | 0);
      this.current.raid = { name, viewers };
      this.remember('raid');
      this.addRecent('raid', name, `raided with ${viewers}`);
    } else if (type === 'channel.channel_points_custom_reward_redemption.add'
      || type === 'channel.channel_points_automatic_reward_redemption.add') {
      const name = this.name(e);
      const reward = e.reward || {};
      let title = reward.title || '';
      if (!title) title = String(reward.type || '').replace(/_/g, ' ');
      title = this.clean(title, 40);
      this.current.redemption = { name, reward: title, cost: Number(reward.cost) | 0 };
      this.remember('redemption');
      this.addRecent('points', name, `redeemed ${title}`);
    } else if (type.startsWith('channel.hype_train.')) {
      this.onHype(e, type.endsWith('.end'));
    } else if (type.startsWith('channel.poll.')) {
      this.onPoll(e, type.endsWith('.end'));
    } else if (type.startsWith('channel.prediction.')) {
      this.onPrediction(e, type.slice(19));
    } else if (type.startsWith('channel.goal.')) {
      this.onGoal(e, type.endsWith('.end'));
    } else if (type === 'channel.charity_campaign.donate') {
      this.addRecent('charity', this.name(e), `donated ${money(e.amount)}`);
    } else if (type.startsWith('channel.charity_campaign.')) {
      this.onCharity(e, type.endsWith('.stop'));
    } else if (type === 'channel.shoutout.receive') {
      this.addRecent('shoutout', this.name(e, 'from_broadcaster_user_name'), 'gave you a shoutout');
    } else if (type === 'channel.ad_break.begin') {
      const secs = Math.max(0, Number(e.duration_seconds) | 0);
      let start = timeMs(e.started_at);
      if (start <= 0) start = now;
      const ad = Object.assign({}, this.current.adbreak || {});
      ad.until = start + secs * 1000;
      ad.next = 0;
      this.current.adbreak = ad;
      this.later(() => this.poll(), secs * 1000 + 5000);
    } else if (type === 'stream.online') {
      this.twitchLive = true;
      this.setStreamStart(timeMs(e.started_at) > 0 ? timeMs(e.started_at) : now);
      this.pollMs = 60000;
      if (this.loggedIn) this.restartPoll();
      this.later(() => this.poll(), 2000);
    } else if (type === 'stream.offline') {
      this.twitchLive = false;
      this.current.viewers = -1;
      if (!this.appLive) this.current.since = 0;
      delete this.current.adbreak;
    } else if (type === 'channel.chat.message') {
      this.onChat(e);
    } else if (type === 'channel.chat.message_delete' || type === 'channel.chat.clear_user_messages' || type === 'channel.chat.clear') {
      const id = e.message_id || '';
      const uid = e.target_user_id || '';
      const kept = type === 'channel.chat.clear' ? [] : (this.current.chat || [])
        .filter((m) => !((id && m.id === id) || (uid && m.uid === uid)));
      this.current.chat = kept;
    } else {
      return;
    }
    if (sessionChanged) {
      this.current.session = session;
      this.set('twitch_latest/session', session);
    }
    this.changed();
  }

  onHype(e, ended) {
    if (ended) {
      delete this.current.hype;
      this.serials.delete('hype');
      return;
    }
    const top = (e.top_contributions || []).map((c) => this.clean((c && c.user_name) || '', 25)).filter((n) => n);
    this.current.hype = {
      level: Math.max(1, e.level == null ? 1 : Number(e.level) | 0),
      progress: Math.max(0, Number(e.progress) | 0),
      goal: Math.max(1, e.goal == null ? 1 : Number(e.goal) | 0),
      top: top.length ? top[0] : '',
      ends: timeMs(e.expires_at),
    };
    this.serials.delete('hype');
  }

  onPoll(e, ended) {
    const choices = [];
    let total = 0;
    for (const c of e.choices || []) {
      const votes = Math.max(0, Number(c.votes) | 0);
      total += votes;
      choices.push({ title: this.clean(c.title || '', 40), votes });
    }
    if (ended && e.status === 'archived') {
      delete this.current.poll;
      return;
    }
    this.current.poll = { title: this.clean(e.title || '', 80), choices, total, ends: timeMs(e.ends_at), done: ended };
    this.serials.delete('poll');
    if (ended) this.clearLater('poll', 20000);
  }

  onPrediction(e, stage) {
    const ended = stage === 'end';
    if (ended && e.status === 'canceled') {
      delete this.current.prediction;
      return;
    }
    const outcomes = [];
    let winner = -1;
    for (const o of e.outcomes || []) {
      if (e.winning_outcome_id && o.id === e.winning_outcome_id) winner = outcomes.length;
      outcomes.push({ title: this.clean(o.title || '', 25), points: Number(o.channel_points) || 0, users: Number(o.users) | 0 });
    }
    this.current.prediction = { title: this.clean(e.title || '', 80), outcomes, locks: timeMs(e.locks_at),
      locked: stage === 'lock' || ended || !!e.locked_at, winner, done: ended };
    this.serials.delete('prediction');
    if (ended) this.clearLater('prediction', 20000);
  }

  onGoal(e, ended) {
    const kind = e.type || '';
    let key;
    if (kind === 'follow' || kind === 'follower') key = 'goal_follow';
    else if (kind.includes('subscription')) key = 'goal_sub';
    else return;
    this.current[key] = { current: Math.max(0, Number(e.current_amount) | 0),
      target: Math.max(1, e.target_amount == null ? 1 : Number(e.target_amount) | 0),
      text: this.clean(e.description || '', 60), reached: ended && !!e.is_achieved };
    this.serials.delete(key);
    if (ended) this.clearLater(key, e.is_achieved ? 20000 : 0);
  }

  onCharity(e, ended) {
    if (ended) {
      delete this.current.charity;
      return;
    }
    const got = e.current_amount || {};
    const target = e.target_amount || {};
    const a = Number(got.value) || 0;
    const b = Number(target.value) || 0;
    this.current.charity = { name: this.clean(e.charity_name || '', 40), current: money(got), target: b > 0 ? money(target) : '',
      progress: b > 0 ? Math.max(0, Math.min(1, a / b)) : 0 };
  }

  onChat(e) {
    const text = this.clean((e.message && e.message.text) || '', 200);
    if (!text) return;
    const badges = [];
    for (const v of e.badges || []) {
      const set = (v && v.set_id) || '';
      const b = set === 'broadcaster' ? 'broadcaster' : set === 'moderator' ? 'mod' : set === 'vip' ? 'vip'
        : (set === 'subscriber' || set === 'founder') ? 'sub' : set === 'bits' ? 'bits' : '';
      if (b && !badges.includes(b) && badges.length < 3) badges.push(b);
    }
    let color = e.color || '';
    if (!/^#[0-9A-Fa-f]{6}$/.test(color)) color = PALETTE[hashText(e.chatter_user_login || '') % PALETTE.length];
    const chat = (this.current.chat || []).slice();
    chat.push({ id: e.message_id || '', uid: e.chatter_user_id || '',
      name: this.clean(e.chatter_user_name || e.chatter_user_login || '', 25), color, text, badges });
    while (chat.length > 6) chat.shift();
    this.current.chat = chat;
  }

  onAds(reply) {
    const list = (reply && reply.data) || [];
    if (!list.length) return;
    const o = list[0];
    const ad = Object.assign({}, this.current.adbreak || {});
    const next = timeMs(o.next_ad_at);
    ad.next = next > this.now() ? next : 0;
    if ((ad.until || 0) < this.now()) ad.until = 0;
    this.current.adbreak = ad;
    this.changed();
  }

  // ------------------------------------------------------------ Twitch's API

  async poll() {
    if (!this.loggedIn) return;
    const uid = this.userId;
    const wanted = this.values('twitch_elements/viewers_show') || this.values('twitch_elements/uptime_show') || (this.appLive && !this.twitchLive);
    if (!wanted && this.polledOnce) return;
    this.polledOnce = true;
    const r = await this.helix('GET', `/streams?user_id=${encodeURIComponent(uid)}`);
    if (r.status === 200) {
      const list = (r.data && r.data.data) || [];
      if (!list.length) {
        if (this.twitchLive) {
          this.twitchLive = false;
          this.current.viewers = -1;
          if (!this.appLive) this.current.since = 0;
        }
      } else {
        const s = list[0];
        this.twitchLive = true;
        this.current.viewers = s.viewer_count == null ? -1 : Number(s.viewer_count) | 0;
        this.setStreamStart(timeMs(s.started_at));
        if (this.pollMs !== 60000) {
          this.pollMs = 60000;
          this.restartPoll();
        }
      }
      this.changed();
    }
    if (this.twitchLive && this.values('twitch_elements/adbreak_show')) {
      const a = await this.helix('GET', `/channels/ads?broadcaster_id=${encodeURIComponent(uid)}`);
      if (a.status === 200) this.onAds(a.data);
    }
  }

  /** What already runs when the login comes. */
  fetchStart() {
    const uid = encodeURIComponent(this.userId);
    this.poll();
    this.fetchLeaderboard();
    this.helix('GET', `/goals?broadcaster_id=${uid}`).then((r) => {
      if (r.status !== 200) return;
      for (const g of (r.data && r.data.data) || []) this.onGoal(g, false);
      this.changed();
    });
    this.helix('GET', `/polls?broadcaster_id=${uid}&first=1`).then((r) => {
      const list = (r.data && r.data.data) || [];
      if (r.status !== 200 || !list.length) return;
      const p = Object.assign({}, list[0]);
      if (p.status !== 'ACTIVE') return;
      p.ends_at = new Date(timeMs(p.started_at) + (Number(p.duration) | 0) * 1000).toISOString();
      this.onPoll(p, false);
      this.changed();
    });
    this.helix('GET', `/predictions?broadcaster_id=${uid}&first=1`).then((r) => {
      const list = (r.data && r.data.data) || [];
      if (r.status !== 200 || !list.length) return;
      const p = Object.assign({}, list[0]);
      if (p.status !== 'ACTIVE' && p.status !== 'LOCKED') return;
      p.locks_at = new Date(timeMs(p.created_at) + (Number(p.prediction_window) | 0) * 1000).toISOString();
      this.onPrediction(p, p.status === 'LOCKED' ? 'lock' : 'progress');
      this.changed();
    });
    this.helix('GET', `/charity/campaigns?broadcaster_id=${uid}`).then((r) => {
      const list = (r.data && r.data.data) || [];
      if (r.status !== 200 || !list.length) return;
      this.onCharity(list[0], false);
      this.changed();
    });
  }

  async fetchLeaderboard() {
    if (!this.loggedIn || !this.values('twitch_elements/topcheer_show') || this.values('twitch_elements/topcheer_span') !== 'all') return;
    const r = await this.helix('GET', '/bits/leaderboard?count=1&period=all');
    const list = (r.data && r.data.data) || [];
    if (r.status !== 200 || !list.length) return;
    const o = list[0];
    this.current.top_all = { uid: o.user_id || '', name: this.clean(o.user_name || '', 25), bits: Number(o.score) | 0 };
    this.remember('top_all');
    this.changed();
  }

  async fetchAvatar(uid) {
    if (!this.loggedIn || uid === this.avatarFor) return;
    this.avatarFor = uid;
    this.current.avatar = '';
    const r = await this.helix('GET', `/users?id=${encodeURIComponent(uid)}`);
    const list = (r.data && r.data.data) || [];
    if (r.status !== 200 || !list.length || this.avatarFor !== uid) return;
    // Pictures only from Twitch's own image servers
    let url;
    try {
      url = new URL(list[0].profile_image_url || '');
    } catch (err) {
      return;
    }
    if (url.protocol !== 'https:' || url.hostname !== 'static-cdn.jtvnw.net') return;
    this.current.avatar = url.toString();
    this.changed();
  }

  stop() {
    if (this.pollTimer) this.stopEvery(this.pollTimer);
    this.pollTimer = null;
  }
}
