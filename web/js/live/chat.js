// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// One chat out of several (docs/live-streaming.md, "One chat for every platform"): what viewers write on Twitch,
// YouTube and TikTok, in the order it came, each message with the sign of where it is from. The chat's window, the
// chat on the wide and the upright picture, !join of the viewer queue and the voice that reads aloud take it from here.
//
// The very same file in all four apps: the phones' pages import it, the app for computers runs it in Qt's JavaScript
// engine (gui/src/streamchat.cpp). It uses nothing of a browser and no newer JavaScript than Qt knows
// (test/web/streamchat.test.mjs looks). Everything in a message comes from strangers: plain text, cut short.
//
// A message: {key, from, id, uid, login, name, color, text, badges, kind, what, at}
//   key    from + ':' + id, its only one
//   from   'twitch' | 'youtube' | 'tiktok'
//   uid    the viewer's account there; login its name as typed after an @, where there is one
//   badges of 'broadcaster', 'mod', 'vip', 'sub', 'bits', at most three
//   kind   'say', or what happened: 'follow', 'sub', 'gift', 'paid', 'raid'
//   what   for those: 'sent a Rose x5'; text is what the viewer wrote with it, often nothing
//   at     ms since 1970, by this device's clock
//
// What a platform's reader hands over is a change: {add: message}, {gone: {from, id}} (one message), {gone: {from, uid}}
// (everything of a viewer who was banned) or {gone: {from}} (the chat was cleared).

export const CHATS = ['twitch', 'youtube', 'tiktok'];
export const CHAT_NAMES = { twitch: 'Twitch', youtube: 'YouTube', tiktok: 'TikTok' };

/** So many messages are kept: enough to scroll back a while, little enough for a phone. */
export const KEEP = 300;
const NAME_MAX = 25;
const TEXT_MAX = 300;

// As Twitch colours names without a colour of their own, lightened where they could not be read on a dark picture
const PALETTE = ['#FF7F50', '#9ACD32', '#FF69B4', '#5FBFFF', '#DAA520', '#00E08A', '#C79BFF', '#FF8A8A', '#5FD3D3', '#FFB347'];

/** One line without control characters or marks that turn the writing round, at most `max` characters. */
export function plain(text, max) {
  let out = String(text === undefined || text === null ? '' : text)
    .replace(/[\u0000-\u001f\u007f-\u009f\u00ad\u061c\u180e\u200b\u200e\u200f\u2028-\u202e\u2060-\u2069\ufeff]/g, ' ')
    .replace(/\s+/g, ' ').trim();
  if (out.length > max) {
    out = out.slice(0, max - 1);
    // Not half of a character made of two
    if (/[\ud800-\udbff]$/.test(out)) out = out.slice(0, -1);
    out = out.trim() + '…';
  }
  return out;
}

function colourOf(uid) {
  let h = 0;
  const s = String(uid);
  for (let i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) % 1000003;
  return PALETTE[h % PALETTE.length];
}

/** The parts of a colour readable on the dark: Twitch lets viewers have a black name. */
function readable(color, uid) {
  if (!/^#[0-9a-fA-F]{6}$/.test(color || '')) return colourOf(uid);
  const part = (i) => parseInt(color.slice(i, i + 2), 16);
  const rgb = [part(1), part(3), part(5)];
  let light = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
  if (light >= 110) return color.toUpperCase();
  // Towards white until it can be read
  const by = (110 - light) / (255 - light);
  const hex = (v) => ('0' + Math.round(v + (255 - v) * by).toString(16)).slice(-2);
  return ('#' + hex(rgb[0]) + hex(rgb[1]) + hex(rgb[2])).toUpperCase();
}

/** A whole message out of what a reader knows; null when there is nothing to show. */
export function message(m) {
  if (!m || CHATS.indexOf(m.from) < 0 || !m.id) return null;
  const kind = ['say', 'follow', 'sub', 'gift', 'paid', 'raid'].indexOf(m.kind) >= 0 ? m.kind : 'say';
  const text = plain(m.text, TEXT_MAX);
  const what = kind === 'say' ? '' : plain(m.what, 80);
  if (kind === 'say' ? !text : !what) return null;
  const uid = String(m.uid || '').slice(0, 64);
  const login = plain(m.login, 40).replace(/^@/, '');
  const badges = [];
  const known = ['broadcaster', 'mod', 'vip', 'sub', 'bits'];
  for (let i = 0; i < known.length && badges.length < 3; i++) {
    if ((m.badges || []).indexOf(known[i]) >= 0) badges.push(known[i]);
  }
  return {
    key: m.from + ':' + m.id, from: m.from, id: String(m.id), uid, login,
    name: plain(m.name || login, NAME_MAX) || 'Somebody',
    color: readable(m.color, uid || m.name), text, badges, kind, what, at: Number(m.at) || 0,
  };
}

// ---------------------------------------------------------------- Twitch (EventSub)

const TWITCH_BADGES = { broadcaster: 'broadcaster', moderator: 'mod', vip: 'vip', subscriber: 'sub', founder: 'sub', bits: 'bits' };
const TIERS = { 1000: '', 2000: ' at tier 2', 3000: ' at tier 3' };

function twitchViewer(e, kind, what, extra) {
  return message(Object.assign({
    from: 'twitch', kind, what, uid: e.user_id || '', login: e.user_login || '', name: e.user_name || '',
  }, extra));
}

/** An event of Twitch's EventSub as a change; null for one that is not the chat's. `n`: a number no other event has. */
export function readTwitch(type, e, at, n) {
  const event = e || {};
  const id = 'e' + n;
  const add = (m) => (m ? { add: m } : null);
  if (type === 'channel.chat.message') {
    const badges = (Array.isArray(event.badges) ? event.badges : []).map((b) => TWITCH_BADGES[(b || {}).set_id]).filter((b) => b);
    return add(message({ from: 'twitch', id: event.message_id, uid: event.chatter_user_id, login: event.chatter_user_login,
      name: event.chatter_user_name, color: event.color, text: (event.message || {}).text, badges, kind: 'say', at }));
  }
  if (type === 'channel.chat.message_delete') return event.message_id ? { gone: { from: 'twitch', id: String(event.message_id) } } : null;
  if (type === 'channel.chat.clear_user_messages') return event.target_user_id ? { gone: { from: 'twitch', uid: String(event.target_user_id) } } : null;
  if (type === 'channel.chat.clear') return { gone: { from: 'twitch' } };
  if (type === 'channel.follow') return add(twitchViewer(event, 'follow', 'follows you', { id, at }));
  // A gifted one is told with its giver
  if (type === 'channel.subscribe') return event.is_gift ? null : add(twitchViewer(event, 'sub', 'subscribed' + (TIERS[event.tier] || ''), { id, at }));
  if (type === 'channel.subscription.message') {
    const months = Math.floor(Number(event.cumulative_months) || 0);
    return add(twitchViewer(event, 'sub', 'subscribed' + (months > 1 ? ', ' + months + ' months' : ''), { id, at, text: (event.message || {}).text }));
  }
  if (type === 'channel.subscription.gift') {
    const total = Math.max(1, Math.floor(Number(event.total) || 1));
    const who = event.is_anonymous ? { user_name: 'Somebody' } : event;
    return add(twitchViewer(who, 'gift', total === 1 ? 'gifted a sub' : 'gifted ' + total + ' subs', { id, at }));
  }
  if (type === 'channel.cheer') {
    const who = event.is_anonymous ? { user_name: 'Somebody' } : event;
    return add(twitchViewer(who, 'paid', 'cheered ' + Math.floor(Number(event.bits) || 0) + ' bits', { id, at, text: event.message }));
  }
  if (type === 'channel.raid') {
    return add(message({ from: 'twitch', id, at, kind: 'raid', uid: event.from_broadcaster_user_id, login: event.from_broadcaster_user_login,
      name: event.from_broadcaster_user_name, what: 'raids with ' + Math.floor(Number(event.viewers) || 0) + ' viewers' }));
  }
  return null;
}

// ---------------------------------------------------------------- YouTube (a liveChatMessage of its Data API)

export function readYouTube(item, at) {
  const s = (item || {}).snippet || {};
  const a = (item || {}).authorDetails || {};
  const badges = [];
  if (a.isChatOwner) badges.push('broadcaster');
  if (a.isChatModerator) badges.push('mod');
  if (a.isChatSponsor) badges.push('sub');
  const make = (kind, what, text) => {
    const m = message({ from: 'youtube', id: item.id, uid: a.channelId || s.authorChannelId, name: a.displayName, login: a.displayName, badges, kind, what, text, at });
    return m ? { add: m } : null;
  };
  if (s.type === 'textMessageEvent') return make('say', '', (s.textMessageDetails || {}).messageText || s.displayMessage);
  if (s.type === 'superChatEvent') {
    const d = s.superChatDetails || {};
    return make('paid', 'sent a Super Chat of ' + (d.amountDisplayString || ''), d.userComment);
  }
  if (s.type === 'superStickerEvent') return make('paid', 'sent a Super Sticker of ' + ((s.superStickerDetails || {}).amountDisplayString || ''), '');
  if (s.type === 'newSponsorEvent') return make('sub', 'became a member', '');
  if (s.type === 'memberMilestoneChatEvent') {
    const d = s.memberMilestoneChatDetails || {};
    return make('sub', 'is a member for ' + Math.floor(Number(d.memberMonth) || 0) + ' months', d.userComment);
  }
  if (s.type === 'membershipGiftingEvent') {
    const total = Math.max(1, Math.floor(Number((s.membershipGiftingDetails || {}).giftMembershipsCount) || 1));
    return make('gift', total === 1 ? 'gifted a membership' : 'gifted ' + total + ' memberships', '');
  }
  if (s.type === 'messageDeletedEvent') {
    const id = (s.messageDeletedDetails || {}).deletedMessageId;
    return id ? { gone: { from: 'youtube', id: String(id) } } : null;
  }
  if (s.type === 'tombstone') return item.id ? { gone: { from: 'youtube', id: String(item.id) } } : null;
  if (s.type === 'userBannedEvent') {
    const uid = (((s.userBannedDetails || {}).bannedUserDetails) || {}).channelId;
    return uid ? { gone: { from: 'youtube', uid: String(uid) } } : null;
  }
  return null;
}

// ---------------------------------------------------------------- TikTok (TikNova's event feed, and the app's own reader, which speaks as it does)

export function readTikTok(o, at, n) {
  const d = (o || {}).data || {};
  if (d.simulated && !(o || {}).test) return null;
  const roles = d.roles || {};
  const badges = [];
  if (roles.broadcaster) badges.push('broadcaster');
  if (roles.moderator) badges.push('mod');
  if (roles.subscriber) badges.push('sub');
  const make = (kind, what, text) => {
    const m = message({ from: 'tiktok', id: d.id || 'e' + n, uid: d.uid || d.username, login: d.username, name: d.nickname, badges, kind, what, text, at });
    return m ? { add: m } : null;
  };
  switch ((o || {}).event) {
    case 'chat': return make('say', '', d.message);
    case 'gift': {
      const count = Math.max(1, Math.floor(Number(d.count) || 1));
      const gift = plain(d.gift, 40) || 'gift';
      return make('gift', 'sent ' + (/^[aeiou]/i.test(gift) ? 'an ' : 'a ') + gift + (count > 1 ? ' x' + count : ''), '');
    }
    case 'follow': return make('follow', 'follows you', '');
    case 'subscribe': return make('sub', 'subscribed', '');
    default: return null;
  }
}

// ---------------------------------------------------------------- !join (as coplay::JoinCommandCode)

/** The code of "!join K7P2", in capitals; '' for anything else. */
export function joinCode(text) {
  const m = /^\s*!join\s+([a-z0-9]{4,8})(?:\s|$)/i.exec(String(text || ''));
  return m ? m[1].toUpperCase() : '';
}

/**
 * A viewer's account as the queue keeps it: Twitch's as ever, the others told apart from it and from each other
 * (YouTube's channels begin with UC, 24 characters; TikTok's are numbers as Twitch's, so a t goes before). At most 25.
 */
export function accountOf(m) {
  if (!m.uid) return '';
  if (m.from === 'tiktok') return ('t' + m.uid).slice(0, 25);
  return m.uid.slice(0, 25);
}

/** Which platform such an account is of. */
export function platformOf(account) {
  const a = String(account || '');
  if (!a) return '';
  if (/^t/.test(a)) return 'tiktok';
  return /^UC/.test(a) ? 'youtube' : 'twitch';
}

// ---------------------------------------------------------------- what the stream shows

// A name with a dot and a known ending, or an address with its beginning: what a viewer could be sent away with
const LINK = /(?:https?:\/\/|www\.)\S+|\b[a-z0-9-]+(?:\.[a-z0-9-]+)*\.(?:com|net|org|io|gg|tv|me|co|app|dev|xyz|info|shop|store|link|live|ly|to|be|de|uk|us|eu|fr|ru|cn|site|online|club|top|vip|win|biz|cc)\b(?:\/\S*)?/gi;

export function withoutLinks(text) {
  return text.replace(LINK, '…').replace(/\s+/g, ' ').trim();
}

export function blockedWords(text) {
  return String(text || '').split(',').map((w) => w.trim()).filter((w) => w.length > 0);
}

function starred(text, words) {
  let out = text;
  for (let i = 0; i < words.length; i++) {
    out = out.replace(new RegExp(words[i].replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'gi'), (w) => '*'.repeat(w.length));
  }
  return out;
}

/**
 * The settings of the chat ("chat/<name>"), with what they are when nobody chose. Whether it shows at all is each
 * picture's own: twitch_elements/chat_show on the wide one, live/upright_chat on the upright one.
 */
export const DEFAULTS = {
  signs: true,          // the platform's sign before every name
  events: true,         // follows, gifts and subs in it
  links: false,         // links on the stream
  join: true,           // !join of the viewer queue from every chat; off: from Twitch's alone
  blocked: '',          // the alerts' blocked words
  voice: false,         // a voice reads them out (ReadAloud)
  voice_stream: true,   // the viewers hear it too
  voice_events: false,  // only follows, gifts and subs
  voice_volume: 80,
};

/** A message as the stream may show it; null when it may not. */
export function onStream(m, settings) {
  const s = Object.assign({}, DEFAULTS, settings);
  if (m.hidden || (m.kind !== 'say' && !s.events)) return null;
  // "!join K7P2" is said to the app, not to the viewers
  if (m.kind === 'say' && /^!\w/.test(m.text)) return null;
  const words = blockedWords(s.blocked);
  const text = starred(s.links ? m.text : withoutLinks(m.text), words);
  if (m.kind === 'say' && (!text || text === '…')) return null;
  return Object.assign({}, m, { name: starred(m.name, words), text });
}

/** What a voice says of a message: never an address, a command (a voice has its own, in brackets) or a row of the same signs. */
export function spoken(m, settings) {
  const seen = onStream(m, Object.assign({}, settings, { links: false, events: true }));
  if (!seen) return '';
  const said = (t) => t.replace(/[*[\]{}<>|\\`~^…]+/g, ' ').replace(/([^0-9])\1{3,}/g, '$1$1$1').replace(/\s+/g, ' ').trim();
  const text = said(seen.text);
  const name = said(seen.name.replace(/_/g, ' '));
  if (m.kind === 'say') return text ? name + ': ' + text : '';
  return name + ' ' + m.what + (text ? ': ' + text : '');
}

// ---------------------------------------------------------------- the chat itself

/**
 * Keeps the messages of all platforms. o.changed() after each change; o.join({from, code, account, login, name, badges})
 * when a viewer typed !join with a code; o.came(message) for each new one (the chat's sound, the voice).
 */
export class StreamChat {
  constructor(o) {
    this.o = o || {};
    this.all = [];
    this.big = null;
    this.serial = 0;
    // Who was sent away: their messages under way come after the ban
    this.banned = {};
  }

  /** A number no other event of this chat has. */
  number() {
    this.serial += 1;
    return this.serial;
  }

  /** What a reader handed over; true when something changed. */
  take(change) {
    if (!change) return false;
    if (change.gone) return this.remove(change.gone);
    const m = change.add;
    if (!m) return false;
    if (m.uid && this.banned[m.from + ':' + m.uid] > m.at - 5000) return false;
    // The platforms send some twice, after a lost connection above all
    for (let i = this.all.length - 1; i >= 0 && i >= this.all.length - 100; i--) {
      if (this.all[i].key === m.key) return false;
    }
    this.all.push(m);
    if (this.all.length > KEEP) this.all.splice(0, this.all.length - KEEP);
    const code = m.kind === 'say' ? joinCode(m.text) : '';
    if (code && m.uid && this.o.join) this.o.join({ from: m.from, code, account: accountOf(m), login: m.login.slice(0, 25), name: m.name, badges: m.badges });
    if (this.o.came) this.o.came(m);
    this.changed();
    return true;
  }

  remove(gone) {
    const before = this.all.length;
    const goes = (m) => m.from === gone.from && (gone.id ? m.id === gone.id : gone.uid ? m.uid === gone.uid : true);
    if (gone.uid) this.banned[gone.from + ':' + gone.uid] = gone.at || (this.all.length ? this.all[this.all.length - 1].at : 0);
    this.all = this.all.filter((m) => !goes(m));
    if (this.big && goes(this.big)) this.big = null;
    if (this.all.length === before) return false;
    this.changed();
    return true;
  }

  changed() {
    if (this.o.changed) this.o.changed();
  }

  find(key) {
    return this.all.filter((m) => m.key === key)[0] || null;
  }

  /** For the streamer's own eyes: of all platforms, or of one; the hidden ones stay, marked. */
  list(from, max) {
    const of = from && from !== 'all' ? this.all.filter((m) => m.from === from) : this.all;
    return of.slice(-(max || KEEP));
  }

  /** The last ones the stream shows. */
  picture(settings, max) {
    const out = [];
    for (let i = this.all.length - 1; i >= 0 && out.length < max; i--) {
      const m = onStream(this.all[i], settings);
      if (m) out.unshift(m);
    }
    return out;
  }

  /** Hides a message from the stream, or shows it again. */
  hide(key, on) {
    const m = this.find(key);
    if (!m || !!m.hidden === !!on) return false;
    m.hidden = !!on;
    if (on && this.big && this.big.key === key) this.big = null;
    this.changed();
    return true;
  }

  /** Shows one big on the stream; '' takes it away. */
  showBig(key) {
    const m = key ? this.find(key) : null;
    if (m === this.big) return false;
    this.big = m;
    if (m) m.hidden = false;
    this.changed();
    return true;
  }

  /** How many are here of each platform. */
  counts() {
    const n = { all: this.all.length };
    CHATS.forEach((c) => { n[c] = this.all.filter((m) => m.from === c).length; });
    return n;
  }

  clear(from) {
    return this.remove({ from });
  }
}

/** The voice is never further behind than this: a busy chat is not read to its end. */
const ALOUD_MAX = 4;
const ALOUD_OLD_MS = 30000;

/** Which of a chat's messages a voice reads, one after the other: the app says them and asks for the next. */
export class ReadAloud {
  constructor(chat) {
    this.chat = chat;
    this.waiting = [];
    this.now = '';
  }

  /** A new message; true when it is to be read. Never the streamer's own. */
  came(m, settings) {
    const s = Object.assign({}, DEFAULTS, settings);
    if (!s.voice || (s.voice_events && m.kind === 'say') || m.badges.indexOf('broadcaster') >= 0 || !spoken(m, s)) return false;
    this.waiting.push({ key: m.key, kind: m.kind, at: m.at });
    // Too many: the oldest plain message goes first, a gift is read if it can be
    while (this.waiting.length > ALOUD_MAX) {
      const first = this.waiting.map((w) => w.kind).indexOf('say');
      this.waiting.splice(first < 0 ? 0 : first, 1);
    }
    return true;
  }

  /** What to say now, '' for nothing: not what was hidden or taken away meanwhile, nor what is long past. */
  next(settings, now) {
    const s = Object.assign({}, DEFAULTS, settings);
    if (!s.voice) this.waiting = [];
    this.now = '';
    while (this.waiting.length) {
      const w = this.waiting.shift();
      const m = this.chat.find(w.key);
      const text = m && now - w.at < ALOUD_OLD_MS ? spoken(m, s) : '';
      if (text) {
        this.now = w.key;
        return text;
      }
    }
    return '';
  }

  /** Whether the one it reads now may still be heard: hidden or deleted, the voice stops in the middle of it. */
  still(settings) {
    const m = this.now ? this.chat.find(this.now) : null;
    return !!m && !!spoken(m, settings);
  }
}

/** Made-up messages to try it with, one after the other; `from`: only of the chats this app reads. */
export function samples(at, from) {
  return [
    { from: 'twitch', id: 's1', uid: '1', name: 'Luna', badges: ['sub'], text: 'hello from Lisbon' },
    { from: 'tiktok', id: 's2', uid: '2', name: 'kiki.plays', text: 'that jump was close' },
    { from: 'youtube', id: 's3', uid: 'UC3', name: 'Theo Brandt', badges: ['mod'], text: 'who is player two?' },
    { from: 'tiktok', id: 's4', uid: '4', name: 'sam_on_tour', kind: 'gift', what: 'sent a Rose x5' },
    { from: 'twitch', id: 's5', uid: '5', name: 'Ben', text: 'left, there is a chest behind the tower' },
    { from: 'youtube', id: 's6', uid: 'UC6', name: 'Mina', text: 'greetings from the train, one more round please' },
    { from: 'twitch', id: 's7', uid: '7', name: 'pixelwolf', kind: 'sub', what: 'subscribed for 6 months' },
    { from: 'twitch', id: 's8', uid: '8', name: 'Theo', badges: ['mod'], text: 'who is player two?' },
  ].filter((m) => !from || from.indexOf(m.from) >= 0).map((m, i) => message(Object.assign({ at: at + i * 900 }, m)));
}
