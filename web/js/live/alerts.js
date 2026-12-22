// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Alerts for the live stream, as the desktop app's LiveAlerts (gui/src/livealerts.cpp): whatever
// Twitch tells about the channel as a card over the stream, one after the other, never two at once,
// with "N more coming up" (at most 50 waiting). Each kind can be switched off, has its own sound,
// volume, time on screen and a minimum, and a Test. The card is drawn by the desktop's own OBS page
// (gui/res/overlay/alerts.js) from pageJson(); the sound goes into the stream through the app
// ({type:'sound'}). Names and messages come from viewers: plain text, cut short, blocked words
// hidden. No DOM: the clock and the timer can be given, for tests.

import { blockedWords, clean, number, fixed, tier } from './text.js';
import { resolvedAlertStyle } from './looks.js';

/** Each kind: colours, emblem, face, the card's emblem and bar, seconds, minimum and the app's sound. */
export const KINDS = [
  { id: 'follow', color: '#00f2ff', color2: '#8c52ff', ink: '#8ff7ff', icon: 'heart', face: 'initial', emblem: 'follow-big', bar1: '#00f2ff', bar2: '#00f2ff', seconds: 6, minKey: '', minDefault: 0, sound: 'follow' },
  { id: 'sub', color: '#a77bff', color2: '#f0469b', ink: '#d8c6ff', icon: 'star-badge', face: 'initial', emblem: 'sub-big', bar1: '#c4a6ff', bar2: '#8c52ff', seconds: 8, minKey: '', minDefault: 0, sound: 'subscribe' },
  { id: 'resub', color: '#a77bff', color2: '#f0469b', ink: '#d8c6ff', icon: 'star-badge', face: 'initial', emblem: 'resub-big', bar1: '#c4a6ff', bar2: '#8c52ff', seconds: 9, minKey: '', minDefault: 0, sound: 'resub' },
  { id: 'gift', color: '#f0469b', color2: '#a77bff', ink: '#ffc3dd', icon: 'gift', face: 'initial', emblem: 'gift-big', bar1: '#f0469b', bar2: '#f0469b', seconds: 8, minKey: 'gift_min', minDefault: 1, sound: 'giftsubs' },
  { id: 'bits', color: '#f5b942', color2: '#f0469b', ink: '#fde4a8', icon: 'gem', face: 'initial', emblem: 'gem-big', bar1: '#f5b942', bar2: '#f5b942', seconds: 8, minKey: 'bits_min', minDefault: 100, sound: 'bits' },
  { id: 'raid', color: '#34d399', color2: '#00f2ff', ink: '#c6f6e2', icon: 'raid', face: 'initial', emblem: 'raid-big', bar1: '#34d399', bar2: '#34d399', seconds: 9, minKey: 'raid_min', minDefault: 2, sound: 'raid' },
  { id: 'points', color: '#8c52ff', color2: '#f0469b', ink: '#cdb6ff', icon: 'points', face: 'initial', emblem: 'points-big', bar1: '#8c52ff', bar2: '#f0469b', seconds: 6, minKey: '', minDefault: 0, sound: 'channelpoints' },
  { id: 'hype', color: '#f0469b', color2: '#f5b942', ink: '#ffc3dd', icon: 'hype', face: 'level', emblem: '', bar1: '#f0469b', bar2: '#f5b942', seconds: 8, minKey: '', minDefault: 0, sound: 'hypetrain' },
  { id: 'poll', color: '#60a5fa', color2: '#a9b0ff', ink: '#cfe3ff', icon: 'poll', face: 'emblem', emblem: 'poll', bar1: '#60a5fa', bar2: '#60a5fa', seconds: 7, minKey: '', minDefault: 0, sound: 'poll' },
  { id: 'prediction', color: '#818cf8', color2: '#f0469b', ink: '#d6dbff', icon: 'prediction', face: 'emblem', emblem: 'prediction', bar1: '#3b82f6', bar2: '#f0469b', seconds: 7, minKey: '', minDefault: 0, sound: 'prediction' },
  { id: 'goal', color: '#00f2ff', color2: '#34d399', ink: '#8ff7ff', icon: 'target', face: 'emblem', emblem: 'target', bar1: '#8ff7ff', bar2: '#00f2ff', seconds: 7, minKey: '', minDefault: 0, sound: 'goal' },
  { id: 'charity', color: '#fb7185', color2: '#f0469b', ink: '#ffd1d9', icon: 'charity', face: 'initial', emblem: 'charity', bar1: '#fda4af', bar2: '#fb7185', seconds: 8, minKey: 'charity_min', minDefault: 1, sound: 'charity' },
  { id: 'shoutout', color: '#00f2ff', color2: '#8c52ff', ink: '#8ff7ff', icon: 'shoutout', face: 'initial', emblem: 'shoutout', bar1: '#00f2ff', bar2: '#00f2ff', seconds: 7, minKey: '', minDefault: 0, sound: 'shoutout' },
  { id: 'ad', color: '#fbbf24', color2: '#f5b942', ink: '#fde68a', icon: 'ad', face: 'emblem', emblem: 'ad', bar1: '#fbbf24', bar2: '#fbbf24', seconds: 6, minKey: '', minDefault: 0, sound: 'adbreak' },
];
const FIND = new Map(KINDS.map((k) => [k.id, k]));

/** The kinds as the Alerts page lists them: {id, name, what, hasMin, minKey, minName}. */
export const KIND_NAMES = [
  ['follow', 'Follows', 'Somebody follows your channel.', ''],
  ['sub', 'Subscriptions', 'A new subscriber, or a gifted sub arrives.', ''],
  ['resub', 'Resubs', 'A subscriber shares how many months, with their message.', ''],
  ['gift', 'Gift subs', 'Somebody gifts subs to your community.', 'From this many subs'],
  ['bits', 'Bits', 'Somebody cheers with bits, with their message.', 'From this many bits'],
  ['raid', 'Raids', 'Another channel raids yours.', 'From this many viewers'],
  ['points', 'Channel points', 'Somebody redeems a reward of your channel.', ''],
  ['hype', 'Hype train', 'A hype train starts, reaches a new level or ends.', ''],
  ['poll', 'Polls', 'A poll starts or ends.', ''],
  ['prediction', 'Predictions', 'A prediction starts or ends.', ''],
  ['goal', 'Goals', 'A goal starts or is reached.', ''],
  ['charity', 'Charity', 'Somebody donates to your charity campaign.', 'From this much'],
  ['shoutout', 'Shoutouts', 'Another channel gives you a shoutout.', ''],
  ['ad', 'Ad breaks', 'An ad break starts: tells your viewers you are back right after.', ''],
].map(([id, name, what, minName]) => ({ id, name, what, hasMin: !!FIND.get(id).minKey, minKey: FIND.get(id).minKey, minName }));

/** The settings of the alerts with their defaults (the desktop's "alerts/<key>"). */
export function alertDefaults() {
  const d = {};
  const quiet = ['ad', 'poll', 'prediction', 'goal'];
  for (const k of KINDS) {
    d[`alerts/${k.id}_on`] = !quiet.includes(k.id);
    d[`alerts/${k.id}_sound`] = 'app';
    d[`alerts/${k.id}_volume`] = 80;
    d[`alerts/${k.id}_seconds`] = k.seconds;
    // Which picture of the stream: "wide", "upright" or "both". Twitch's on the wide one: TikTok's viewers do not know them
    d[`alerts/${k.id}_where`] = 'wide';
    if (k.minKey) d[`alerts/${k.minKey}`] = k.minDefault;
  }
  Object.assign(d, {
    'alerts/on_screen': false, 'alerts/sound_on': true, 'alerts/sound_volume': 80, 'alerts/chat_sound': true,
    'alerts/chat_volume': 60, 'alerts/chat_stream': false, 'alerts/hold_scenes': true, 'alerts/blocked': '',
  });
  return d;
}

/** What a Test shows of each kind: an EventSub notification of the made-up channel. */
export function testEvent(kind, values) {
  const v = (k) => values(`alerts/${k}`);
  switch (kind) {
    case 'follow': return ['channel.follow', { user_name: 'luna_plays' }];
    case 'sub': return ['channel.subscribe', { user_name: 'pixelwolf', tier: '1000' }];
    case 'resub': return ['channel.subscription.message', { user_name: 'kirobyte', tier: '1000', cumulative_months: 14, streak_months: 6,
      message: { text: 'Still the best co-op nights.' } }];
    case 'gift': return ['channel.subscription.gift', { user_name: 'nightowl', total: 5, cumulative_total: 25, tier: '1000' }];
    case 'bits': return ['channel.cheer', { user_name: 'sunny_k', bits: Math.max(500, Number(v('bits_min')) || 0), message: 'Do the jump again!' }];
    case 'raid': return ['channel.raid', { from_broadcaster_user_name: 'tobi_tv', viewers: Math.max(42, Number(v('raid_min')) || 0) }];
    case 'points': return ['channel.channel_points_custom_reward_redemption.add', { user_name: 'mira', reward: { title: 'Hydrate!', cost: 500 } }];
    case 'hype': return ['channel.hype_train.begin', { level: 3, progress: 720, goal: 1000,
      top_contributions: [{ user_name: 'nightowl' }, { user_name: 'sunny_k' }] }];
    case 'poll': return ['channel.poll.begin', { title: 'Which boss next?', choices: ['Warden', 'Hydra', 'Mimic'].map((title) => ({ title })) }];
    case 'prediction': return ['channel.prediction.begin', { title: 'Do we beat it first try?', outcomes: ['Yes', 'No'].map((title) => ({ title })) }];
    case 'goal': return ['channel.goal.begin', { description: '100 followers', current_amount: 72, target_amount: 100 }];
    case 'charity': return ['channel.charity_campaign.donate', { user_name: 'kindheart', charity_name: 'Your charity',
      amount: { value: 1000, decimal_places: 2, currency: 'EUR' } }];
    case 'shoutout': return ['channel.shoutout.receive', { from_broadcaster_user_name: 'bigstreamer', viewer_count: 840 }];
    case 'ad': return ['channel.ad_break.begin', { duration_seconds: 90 }];
    default: return null;
  }
}

/** A level 0..100 of the kind and all alerts' level together, 0..100 (LiveAlerts::Level). */
export function soundLevel(values, kind) {
  if (!values('alerts/sound_on')) return 0;
  const chat = kind === 'chat';
  if (!chat && values(`alerts/${kind}_sound`) === 'none') return 0;
  const own = Number(chat ? values('alerts/chat_volume') : values(`alerts/${kind}_volume`)) || 0;
  const all = Number(values('alerts/sound_volume')) || 0;
  return Math.trunc(Math.max(0, Math.min(100, own)) * Math.max(0, Math.min(100, all)) / 100);
}

/** The pictures of a stream an alert can show on, as bits, and by name (the desktop's alertlanes.h). */
const WIDE = 1;
const UPRIGHT = 2;
const BOTH = 3;
const PICTURES = ['', 'wide', 'upright', 'both'];

/**
 * The ones of `waiting` (the pictures of each, in the order they came) that start now, while `busy` pictures show
 * one: never two at once on a picture, in the order they came there; one for both comes on both at the same moment,
 * and nobody passes it on its own picture (alertlanes.h, StartNow()).
 */
export function startNow(waiting, busy) {
  const start = [];
  let taken = busy;
  for (let i = 0; i < waiting.length && taken !== BOTH; i++) {
    if (!(waiting[i] & taken)) start.push(i);
    taken |= waiting[i];
  }
  return start;
}

const lane = () => ({ shown: null, since: 0, ms: 0 });

export class LiveAlerts {
  /**
   * @param {{values: function(string): any, now?: function(): number, onPage?: function(): void,
   *   onSound?: function({src: string, volume: number, here: boolean, stream: boolean, on: string}): void,
   *   onChange?: function(): void, sceneShown?: function(): string, look?: object, knowsUpright?: function(): boolean}} o
   *   look: the look in use (resolved by the stage): {id, style (resolvedAlertStyle), sounds: {sound: file}}
   *   knowsUpright: whether the stream has an upright picture at all (a place that takes it); without one all show on
   *   the wide one. onSound's on: "wide", "upright" or "both", the pictures whose places hear it.
   */
  constructor(o) {
    this.values = o.values;
    this.now = o.now || (() => Date.now());
    this.onPage = o.onPage || (() => {});
    this.onSound = o.onSound || (() => {});
    this.onChange = o.onChange || (() => {});
    this.sceneShown = o.sceneShown || (() => 'game');
    this.knowsUpright = o.knowsUpright || (() => false);
    this.queue = [];
    /** What each picture shows: the wide one, the upright one. */
    this.lanes = [lane(), lane()];
    this.paused = false;
    this.serial = 0;
    this.testNext = false;
    this.hypeLevel = 0;
    this.chatSoundMs = -Infinity;
    this.chatCount = 0;
    this.timer = null;
    this.applyLook(o.look || null);
  }

  get blocked() {
    return blockedWords(this.values('alerts/blocked'));
  }

  /** A viewer's text made safe to show. */
  clean(text, max) {
    return clean(text, max, this.blocked);
  }

  /** The look in use changed: its style, colours and sounds from the next alert on, its colours at once. */
  setLook(look) {
    this.applyLook(look);
    this.update();
  }

  applyLook(look) {
    this.look = look;
    // What the look sets, resolved against its colours, the app's own for the rest
    const style = look && look.style ? JSON.parse(JSON.stringify(look.style)) : resolvedAlertStyle(null);
    this.lookKinds = style.kinds || {};
    delete style.kinds;
    this.lookTitles = style.skin && style.skin.on ? style.skin.titles || {} : {};
    this.lookSounds = (look && look.sounds) || {};
    const withSound = KINDS.filter((k) => this.lookSounds[k.sound]).map((k) => k.id);
    if (this.lookSounds.chat) withSound.push('chat');
    this.style = Object.assign(style, { lookName: (look && look.name) || '', lookSounds: withSound });
    for (const l of this.lanes) if (l.shown) this.dress(l.shown);
    for (const a of this.queue) this.dress(a.data);
  }

  /** An EventSub notification. */
  onTwitchEvent(type, e) {
    e = e || {};
    if (type === 'channel.chat.message') {
      if (e.chatter_user_id !== e.broadcaster_user_id) this.onChatMessage();
      return;
    }
    const name = (key = 'user_name') => {
      if (e.is_anonymous) return 'Anonymous';
      let n = e[key] || '';
      if (!n) n = e.user_login || '';
      return this.clean(n || 'Somebody', 25);
    };
    const values = this.values;
    const d = {};
    let kind = '';
    if (type === 'channel.follow') {
      kind = 'follow';
      d.label = 'New follower';
      d.name = name();
      d.detail = 'Welcome to the room!';
    } else if (type === 'channel.subscribe') {
      if (e.is_gift) return;
      kind = 'sub';
      d.label = 'Subscribed';
      d.chip = tier(e.tier);
      d.setLabelTail = ' · ' + d.chip;
      d.name = name();
      d.detail = 'First month – welcome aboard';
      d.count = 1;
    } else if (type === 'channel.subscription.message') {
      kind = 'resub';
      const months = e.cumulative_months == null ? 1 : Number(e.cumulative_months) | 0;
      const streak = Number(e.streak_months) | 0;
      d.label = 'Resub';
      d.labelTail = ` · ${months} months`;
      d.chip = tier(e.tier);
      d.name = name();
      d.detail = streak > 1 ? `${streak} months in a row` : `${months} months`;
      d.bars = Math.max(0, Math.min(12, streak > 1 ? streak : months));
      d.count = months;
      d.message = this.clean((e.message && e.message.text) || '', 200);
    } else if (type === 'channel.subscription.gift') {
      kind = 'gift';
      const total = e.total == null ? 1 : Number(e.total) | 0;
      if (total < (Number(values('alerts/gift_min')) || 0)) return;
      d.label = 'Gifted subs';
      d.chip = tier(e.tier);
      d.name = name();
      const cumulative = Number(e.cumulative_total) | 0;
      d.detail = cumulative > total ? `${total} subs to the community · ${cumulative} in total`
        : (total === 1 ? '1 sub to the community' : `${total} subs to the community`);
      d.count = total;
    } else if (type === 'channel.cheer') {
      kind = 'bits';
      const bits = Number(e.bits) | 0;
      if (bits < (Number(values('alerts/bits_min')) || 0)) return;
      d.label = 'Cheer';
      d.big = number(bits);
      d.bigUnit = bits === 1 ? 'bit' : 'bits';
      d.name = name();
      d.detail = `from ${d.name}`;
      d.message = this.clean(e.message || '', 200);
      d.messageTint = true;
    } else if (type === 'channel.raid') {
      kind = 'raid';
      const viewers = Number(e.viewers) | 0;
      if (viewers < (Number(values('alerts/raid_min')) || 0)) return;
      d.label = 'Raid incoming';
      d.name = name('from_broadcaster_user_name');
      d.stat = number(viewers);
      d.statUnit = viewers === 1 ? 'viewer coming in' : 'viewers coming in';
    } else if (type === 'channel.channel_points_custom_reward_redemption.add'
      || type === 'channel.channel_points_automatic_reward_redemption.add') {
      kind = 'points';
      const reward = e.reward || {};
      const cost = Number(reward.cost) | 0;
      d.label = 'Channel points';
      if (cost > 0) d.labelTail = ` · ${cost}`;
      let title = reward.title || '';
      if (!title) title = String(reward.type || '').replace(/_/g, ' ');
      d.title = this.clean(title, 40);
      d.titleGradient = true;
      d.name = name();
      d.detail = `${d.name} redeemed it`;
      let input = e.user_input || '';
      if (!input) input = (e.message && e.message.text) || '';
      d.message = this.clean(input, 200);
    } else if (type.startsWith('channel.hype_train.')) {
      kind = 'hype';
      const level = e.level == null ? 1 : Number(e.level) | 0;
      const end = type.endsWith('.end');
      const begin = type.endsWith('.begin');
      if (!begin && !end && level <= this.hypeLevel) return;
      this.hypeLevel = end ? 0 : level;
      const progress = Number(e.progress) | 0;
      const goal = Math.max(1, e.goal == null ? 1 : Number(e.goal) | 0);
      d.label = end ? 'Hype train done' : 'Hype train';
      d.level = level;
      d.segments = end ? 1 : Math.max(0, Math.min(1, progress / goal));
      d.title = end ? `Level ${level} reached!` : (begin ? 'All aboard!' : `Level ${level}!`);
      d.detail = end ? 'Thank you all!' : `${Math.round(100 * progress / goal)} % to level ${level + 1}`;
      const top = (e.top_contributions || []).map((c) => this.clean((c && c.user_name) || '', 25)).filter((n) => n);
      if (top.length) d.note = `Top: ${top.slice(0, 3).join(', ')}`;
    } else if (type === 'channel.poll.begin' || type === 'channel.poll.end') {
      kind = 'poll';
      const end = type.endsWith('.end');
      d.label = end ? 'Poll closed' : 'New poll';
      d.title = this.clean(e.title || '', 60);
      const choices = [];
      let winner = '';
      let best = -1;
      for (const c of e.choices || []) {
        choices.push(this.clean(c.title || '', 25));
        if ((Number(c.votes) | 0) > best) {
          best = Number(c.votes) | 0;
          winner = this.clean(c.title || '', 25);
        }
      }
      d.detail = end ? `Winner: ${winner}` : choices.join(' · ');
    } else if (type === 'channel.prediction.begin' || type === 'channel.prediction.end') {
      kind = 'prediction';
      const end = type.endsWith('.end');
      d.label = end ? 'Prediction decided' : 'New prediction';
      d.title = this.clean(e.title || '', 60);
      const outcomes = [];
      let won = '';
      for (const o of e.outcomes || []) {
        outcomes.push(this.clean(o.title || '', 25));
        if (e.winning_outcome_id && o.id === e.winning_outcome_id) won = this.clean(o.title || '', 25);
      }
      d.detail = end ? (won ? `It's “${won}”` : 'Cancelled') : outcomes.join(' or ');
    } else if (type === 'channel.goal.begin' || type === 'channel.goal.end') {
      kind = 'goal';
      const end = type.endsWith('.end');
      if (end && !e.is_achieved) return;
      const current = Number(e.current_amount) | 0;
      const target = Math.max(1, e.target_amount == null ? 1 : Number(e.target_amount) | 0);
      d.label = end ? 'Goal reached' : 'New goal';
      let what = this.clean(e.description || '', 60);
      if (!what) what = String(e.type || '').replace(/_/g, ' ');
      d.title = what;
      d.detail = `${current} of ${target}`;
      d.progress = Math.max(0, Math.min(1, current / target));
    } else if (type === 'channel.charity_campaign.donate') {
      kind = 'charity';
      const amount = e.amount || {};
      const places = amount.decimal_places == null ? 2 : Number(amount.decimal_places) | 0;
      let value = Number(amount.value) || 0;
      for (let i = 0; i < places; i++) value /= 10;
      if (value < (Number(values('alerts/charity_min')) || 0)) return;
      d.label = 'Charity donation';
      d.name = name();
      d.stat = value === Math.trunc(value) ? number(value) : fixed(value, 2);
      d.statUnit = `${this.clean(amount.currency || '', 3)} for ${this.clean(e.charity_name || '', 40)}`;
    } else if (type === 'channel.shoutout.receive') {
      kind = 'shoutout';
      d.label = 'Shoutout';
      d.name = name('from_broadcaster_user_name');
      const viewers = Number(e.viewer_count) | 0;
      d.detail = viewers > 0 ? `gave you a shoutout in front of ${viewers} viewers` : 'gave you a shoutout';
    } else if (type === 'channel.ad_break.begin') {
      kind = 'ad';
      const secs = Number(e.duration_seconds) | 0;
      d.label = 'Ad break';
      d.title = 'Back right after';
      d.detail = secs > 0 ? `${secs} s of ads – stay with us` : 'Stay with us';
    } else {
      return;
    }
    this.push(kind, d);
  }

  /** What each alert looks like, without Twitch: shown even when its kind is off, heard here. */
  test(kind) {
    const t = testEvent(kind, this.values);
    if (!t) return;
    if (kind === 'hype') this.hypeLevel = 0;
    this.testNext = true;
    this.forceOn = kind;
    try {
      this.onTwitchEvent(t[0], t[1]);
    } finally {
      this.testNext = false;
      this.forceOn = '';
    }
  }

  push(kind, d) {
    const k = FIND.get(kind);
    if (!k || (!this.values(`alerts/${kind}_on`) && this.forceOn !== kind)) return;
    d.kind = kind;
    d.labelWords = d.label;
    d.id = ++this.serial;
    if (this.testNext) d.test = true;
    this.dress(d);
    d.icon = k.icon;
    d.face = k.face;
    d.emblem = k.emblem;
    d.wide = !!d.message;
    const seconds = Number(this.values(`alerts/${kind}_seconds`));
    d.seconds = Math.max(2, Math.min(30, Number.isFinite(seconds) ? Math.trunc(seconds) : k.seconds));
    const who = d.name || '';
    d.initial = who ? who.slice(0, 1).toUpperCase() : '?';
    if (this.queue.length >= 50) this.queue.shift();
    this.queue.push({ data: d, kind, where: this.where(kind) });
    this.next();
  }

  /** The pictures a kind shows on. */
  where(kind) {
    const where = this.values(`alerts/${kind}_where`);
    if (!this.knowsUpright() || (where !== 'upright' && where !== 'both')) return WIDE;
    return where === 'upright' ? UPRIGHT : BOTH;
  }

  /** The alert on the wide picture, or null. */
  get shown() {
    return this.lanes[0].shown;
  }

  /** The one the streamer sees in the stream menu: the wide picture's, else the upright one's. */
  get anyShown() {
    return this.lanes[0].shown || this.lanes[1].shown;
  }

  /** How many are up or waiting. */
  pending() {
    const [a, b] = this.lanes.map((l) => l.shown);
    return this.queue.length + (a ? 1 : 0) + (b && b !== a ? 1 : 0);
  }

  /** While Be right back or Technical difficulties is up (if wanted), or paused: alerts wait. */
  held() {
    if (this.paused) return true;
    if (!this.values('alerts/hold_scenes')) return false;
    const scene = this.sceneShown();
    return scene === 'brb' || scene === 'difficulties';
  }

  /** Starts what may start now: the first waiting for each picture that shows none. */
  next() {
    if (this.queue.length && !this.held()) {
      const busy = (this.lanes[0].shown ? WIDE : 0) | (this.lanes[1].shown ? UPRIGHT : 0);
      const start = startNow(this.queue.map((a) => a.where), busy);
      const since = this.now();
      for (const i of start) {
        const a = this.queue[i];
        this.lanes.forEach((l, at) => {
          if (a.where & (1 << at)) Object.assign(l, { shown: a.data, since, ms: a.data.seconds * 1000 });
        });
        this.playSound(a.kind, !!this.values('alerts/on_screen') || !!a.data.test, PICTURES[a.where]);
      }
      this.queue = this.queue.filter((a, i) => !start.includes(i));
    }
    this.runTimer(!!this.anyShown || this.queue.length > 0);
    this.update();
  }

  tick() {
    const now = this.now();
    let over = false;
    for (const l of this.lanes) {
      if (!l.shown || now - l.since < l.ms) continue;
      l.shown = null;
      over = true;
    }
    if (over || (!this.anyShown && this.queue.length && !this.held())) this.next();
  }

  runTimer(on) {
    if (on && !this.timer) {
      this.timer = setInterval(() => this.tick(), 50);
      if (this.timer && this.timer.unref) this.timer.unref();
    }
    else if (!on && this.timer) {
      clearInterval(this.timer);
      this.timer = null;
    }
  }

  setPaused(on) {
    if (this.paused === !!on) return;
    this.paused = !!on;
    if (!on) this.next();
    else this.update();
  }

  /** Skip and Clear are for both pictures. */
  skip() {
    for (const l of this.lanes) l.shown = null;
    this.next();
  }

  clear() {
    this.queue = [];
    this.skip();
  }

  /** The waiting ones of a picture ("" of both). */
  waitingFor(shape = '') {
    const bit = shape === 'upright' ? UPRIGHT : shape === 'wide' ? WIDE : BOTH;
    return this.queue.filter((a) => a.where & bit);
  }

  /** The next few waiting: {initial, color, icon, face}. */
  nextList(shape = '') {
    return this.waitingFor(shape).slice(0, 3).map((a) => ({ initial: a.data.initial, color: a.data.color, icon: a.data.icon, face: a.data.face }));
  }

  /** A kind's colours into an alert, and its label in the skin's words. */
  dress(d) {
    const k = FIND.get(d.kind);
    if (!k) return;
    const title = this.lookTitles[k.id] || '';
    const words = title || (d.labelWords != null ? d.labelWords : d.label);
    d.label = words + (d.labelTail || '');
    d.setLabel = d.setLabelTail != null ? words + d.setLabelTail : d.label;
    const own = this.lookKinds[k.id];
    if (Array.isArray(own) && own.length === 3) {
      [d.color, d.color2, d.ink] = own;
      d.bar1 = own[0];
      d.bar2 = own[1];
      return;
    }
    d.color = k.color;
    d.color2 = k.color2;
    d.ink = k.ink;
    d.bar1 = k.bar1;
    d.bar2 = k.bar2;
  }

  /** What a kind sounds like ("chat": the chat sound): a source for {type:'sound'}, or '' for none. */
  soundSrc(kind) {
    let chosen = 'app';
    let appSound;
    if (kind === 'chat') {
      appSound = 'chat';
    } else {
      const k = FIND.get(kind);
      if (!k) return '';
      chosen = String(this.values(`alerts/${kind}_sound`) || 'app');
      if (chosen === 'none') return '';
      appSound = k.sound;
    }
    if (chosen.startsWith('own:')) return chosen;
    const lookSound = this.lookSounds[appSound];
    if (lookSound && this.look && this.look.id) return `look:${this.look.id}/${lookSound}`;
    return `builtin:${appSound}`;
  }

  level(kind) {
    return soundLevel(this.values, kind);
  }

  /** here: also on this device; on: the pictures whose places hear it ("wide", "upright", "both"), "" for none. */
  playSound(kind, here, on) {
    const volume = this.level(kind);
    if (volume <= 0) return;
    const src = this.soundSrc(kind);
    if (!src) return;
    this.onSound({ src, volume, here: !!here, stream: !!on, on: on || '' });
  }

  /** A message of somebody else in the room's chat or Twitch's: the chat sound, at most one every 1.5 s. */
  onChatMessage() {
    if (!this.values('alerts/chat_sound')) return;
    const now = this.now();
    if (now - this.chatSoundMs < 1500) return;
    this.chatSoundMs = now;
    const stream = !!this.values('alerts/chat_stream');
    this.playSound('chat', true, stream ? 'both' : '');
    if (stream) {
      this.chatCount++;
      this.update();
    }
  }

  /** The data of the OBS page (/alerts/data) for one of the stream's pictures. */
  page(shape = 'wide') {
    const { shown, since } = this.lanes[shape === 'upright' ? 1 : 0];
    const kind = shown ? shown.kind : '';
    const style = JSON.parse(JSON.stringify(this.style));
    const base = this.look && this.look.id ? `/look/${this.look.id}/` : '';
    if (style.skin && style.skin.on) {
      style.skin.base = base;
      if (style.skin.files && style.skin.files.font && this.look.font) {
        style.skin.fontFamily = 'PSRPT Skin';
        style.skin.fontUrl = `${base}${this.look.font}?v=${encodeURIComponent(style.skin.v || '')}`;
      } else {
        style.skin.fontFamily = '';
      }
    }
    return {
      current: shown || {},
      shownMs: shown ? this.now() - since : 0,
      waiting: this.waitingFor(shape).length,
      next: this.nextList(shape),
      volume: kind ? this.level(kind) : 0,
      chatSounds: this.chatCount,
      chatVolume: this.level('chat'),
      style,
    };
  }

  update() {
    this.onPage();
    this.onChange();
  }
}
