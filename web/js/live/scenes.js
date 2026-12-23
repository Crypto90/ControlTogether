// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Stream scenes, as the desktop app's LiveScenes (gui/src/livescenes.cpp): full pictures for a live
// stream that are not the game. "Starting soon" with a countdown, a lobby of webcams, "Be right
// back", "Play with us" with a QR code to the room, "Technical difficulties" and "Thanks for
// watching", drawn by the desktop's own OBS page (gui/res/overlay/scene.js) from page(). Filled from
// the session: the players with their pictures and who talks, the room and the game, the clocks and
// the connection. Whoever asked to be left out of streams appears as "Player N", without picture or
// webcam. Scenes never show addresses or invites. No DOM.

import { DEFAULT_COLORS } from './looks.js';

/** The page for joining in a web browser (PSRPT_PAGE_URL in CMakeLists.txt). */
export const PAGE_URL = 'https://play.controltogether.com/';
/** Where a viewer gets the app, and what the scene shows of it. */
export const APP_PAGE = 'https://controltogether.com/#download';
export const APP_PAGE_SHOWN = 'controltogether.com';

export const SCENES = [
  ['game', 'The game'], ['starting', 'Starting soon'], ['lobby', 'Lobby'], ['brb', 'Be right back'], ['play', 'Play with us'],
  ['difficulties', 'Technical difficulties'], ['ending', 'Thanks for watching'],
].map(([id, name]) => ({ id, name }));

export const MUSIC_SCENES = ['starting', 'brb', 'ending'];

/** The settings of the scenes with their defaults (the desktop's "scenes/<key>"). */
export function sceneDefaults() {
  const d = {
    'scenes/channel': '', 'scenes/next_stream': '', 'scenes/countdown_minutes': 5, 'scenes/break_minutes': 5,
    'scenes/auto_difficulties': true,
    'scenes/starting_title': 'Starting soon', 'scenes/starting_line': 'Tonight: {game}',
    'scenes/lobby_title': 'Just chatting', 'scenes/lobby_line': 'Hosted by {host}',
    'scenes/brb_title': 'Be right back', 'scenes/brb_line': '{me} is away for a moment. The others are still in the room.',
    'scenes/play_title': 'Want to play with us?',
    'scenes/play_line': 'No download, no PlayStation, no account. Your own controller plays along.',
    'scenes/difficulties_title': 'Hang tight',
    'scenes/difficulties_line': 'We lost the picture for a moment. The app is reconnecting by itself.',
    'scenes/difficulties_footer': 'Chat is still open – say hi while we wait.',
    'scenes/ending_title': 'Thanks for watching!',
    'scenes/look': '', 'scenes/show_brand': true, 'scenes/lobby_layout': 'grid',
  };
  for (const s of MUSIC_SCENES) {
    d[`scenes/music_${s}_on`] = true;
    d[`scenes/music_${s}_volume`] = 70;
    d[`scenes/music_${s}_source`] = 'builtin';
    d[`scenes/music_${s}_files`] = [];
    d[`scenes/music_${s}_shuffle`] = false;
  }
  return d;
}

const TEXT_KEYS = ['starting_title', 'starting_line', 'lobby_title', 'lobby_line', 'brb_title', 'brb_line', 'play_title', 'play_line',
  'difficulties_title', 'difficulties_line', 'difficulties_footer', 'ending_title'];

/** "https://example.org/page/" -> "example.org/page", for showing. */
export function shownUrl(url) {
  return String(url || '').replace(/^https?:\/\//, '').replace(/\/+$/, '');
}

function initial(name) {
  const t = String(name || '').trim();
  return t ? t.slice(0, 1).toUpperCase() : '?';
}

const pad2 = (n) => (n < 10 ? '0' : '') + n;

/**
 * Who the lobby shows big with "talker": who talks; on to another one only after a moment, and kept
 * while nobody talks (LiveScenes::Speaker).
 */
export class Speaker {
  constructor() {
    this.slot = -1;
    this.since = 0;
  }

  update(talking, present, now) {
    if (this.slot >= 0 && !present.includes(this.slot)) this.slot = -1;
    if (!talking.length || talking.includes(this.slot)) return;
    if (this.slot < 0 || now - this.since >= 1500) {
      this.slot = talking[0];
      this.since = now;
    }
  }
}

/** Mix modes and join policies in the session's state, in the desktop's words. */
export function mixText(mode) {
  if (mode === 'host' || mode === 2) return 'Only the host plays';
  if (mode === 'turns' || mode === 1) return 'One at a time';
  return 'Everybody plays together';
}
export function policyText(policy) {
  if (policy === 2 || policy === 'play') return 'Join and play';
  if (policy === 1 || policy === 'viewers') return 'Join as viewers';
  return 'Ask to join';
}

/**
 * Everybody who was in the session, for Thanks for watching: one entry a person, under the name a stream may
 * show now. The desktop's streampeople::Seen (gui/src/streampeople.cpp) has the same rules.
 */
class Seen {
  constructor() {
    /** {place: a slot, 'self' or null once they left, name: their own (never shown from here), shown} */
    this.people = [];
  }

  /** Who is here now ({slot, you, name, shown, leftOut}), and the names of those the host removed so far. */
  update(players, removed) {
    const here = players.map((p) => ({ place: p.you ? 'self' : p.slot, name: p.name, shown: p.shown }));
    const known = new Set();
    // Those who stayed, under their name of now; the others have left
    for (const person of this.people) {
      const now = person.place === null ? null : here.find((h) => h.place === person.place && !known.has(h));
      if (!now) {
        person.place = null;
        continue;
      }
      Object.assign(person, now);
      known.add(now);
    }
    for (const h of here) {
      if (known.has(h)) continue;
      // Came back: the same person
      const back = this.people.find((p) => p.place === null && p.name === h.name);
      if (back) Object.assign(back, h);
      else this.people.push(h);
    }
    // Not whom the host removed, and not the name from before of somebody who is here and wants none shown
    const gone = new Set([...removed, ...players.filter((p) => p.leftOut).map((p) => p.name)]);
    this.people = this.people.filter((p) => p.place !== null || !gone.has(p.name));
  }

  /** Each name once, in the order they came. */
  names() {
    return [...new Set(this.people.map((p) => p.shown))];
  }
}

export class LiveScenes {
  /**
   * @param {{values: function(string): any, set: function(string, any): void, now?: function(): number,
   *   qr?: function(string): Promise<string>, onChange?: function(): void, look?: function(): object|null,
   *   supporter?: function(): boolean}} o
   *   look: the look in use, {id, colors, background (file name or ""), typeface, font (file name or "")}
   */
  constructor(o) {
    this.values = o.values;
    this.set = o.set;
    this.now = o.now || (() => Date.now());
    this.qr = o.qr || (async () => '');
    this.onChange = o.onChange || (() => {});
    this.look = o.look || (() => null);
    this.supporter = o.supporter || (() => false);
    this.scene = 'game';
    this.session = null;
    /** One of the stream's chats is read here: viewers can type "!join CODE" there (lead.js). */
    this.readsChat = false;
    this.state = null;
    this.talking = new Set();
    this.avatarUrl = () => '';
    this.camUrl = () => '';
    this.gamePicture = '';
    this.countdownEnd = 0;
    this.breakEnd = 0;
    this.lobbyFocus = -1;
    this.speakerAll = new Speaker();
    this.speakerOthers = new Speaker();
    this.seen = new Seen();
    this.talkLobbyDone = false;
    this.qrUrl = '';
    this.qrSvg = '';
    this.data = {};
    this.json = '';
  }

  /** What the stream shows right now: the scene chosen, or Technical difficulties by itself while the connection is lost. */
  shown() {
    if (this.session && this.session.reconnecting && this.values('scenes/auto_difficulties') && this.scene === 'game') return 'difficulties';
    return this.scene;
  }

  show(id) {
    if (!SCENES.some((s) => s.id === id) || id === this.scene) return false;
    const now = this.now();
    if (id === 'starting' && this.countdownEnd <= now) this.restartCountdown(false);
    if (id === 'brb') this.breakEnd = now + Math.max(1, Number(this.values('scenes/break_minutes')) | 0) * 60000;
    this.scene = id;
    this.refresh();
    return true;
  }

  restartCountdown(refresh = true) {
    this.countdownEnd = this.now() + Math.max(1, Number(this.values('scenes/countdown_minutes')) | 0) * 60000;
    if (refresh) this.refresh();
  }

  lobbyLayout() {
    if (this.lobbyFocus >= 0) return 'one';
    return this.values('scenes/lobby_layout') === 'talker' ? 'talker' : 'grid';
  }

  /** "grid" or "talker", kept; or "one" for `slot` (-1: who talks now, else the host, else the first). */
  setLobbyLayout(layout, slot = -1) {
    if (layout === 'one') {
      let pick = slot;
      if (pick < 0) {
        const players = this.data.players || [];
        const host = players.find((p) => p.host);
        const other = players.find((p) => !p.you);
        pick = this.speakerOthers.slot >= 0 ? this.speakerOthers.slot : this.speakerAll.slot;
        if (pick < 0) pick = host ? host.slot : (other ? other.slot : (players[0] ? players[0].slot : -1));
      }
      this.lobbyFocus = pick;
      this.refresh();
      return;
    }
    if (layout !== 'grid' && layout !== 'talker') return;
    this.lobbyFocus = -1;
    if (this.values('scenes/lobby_layout') !== layout) this.set('scenes/lobby_layout', layout);
    this.refresh();
  }

  /** Texts with {game}, {host}, {me}, {players}, {channel}; empty when a placeholder has no value. */
  fill(text, players) {
    let me = '';
    let host = '';
    for (const p of players) {
      if (p.you) me = p.name;
      if (p.host) host = p.name;
    }
    if (!me && this.session) me = this.session.ownName || '';
    const s = this.session || {};
    const values = {
      '{game}': s.game || '',
      '{host}': host,
      '{me}': me,
      '{players}': players.length > 0 ? String(players.length) : '',
      '{channel}': String(this.values('scenes/channel') || '').trim(),
    };
    let out = String(text || '');
    for (const [key, value] of Object.entries(values)) {
      if (!out.includes(key)) continue;
      // A line whose placeholder has nothing to say is left out altogether
      if (!String(value).trim()) return '';
      out = out.split(key).join(value);
    }
    return out.trim();
  }

  /** The players as the scenes may show them, from the session's state. */
  players() {
    const s = this.state;
    if (!s || !Array.isArray(s.players)) return [];
    const you = s.you;
    return s.players.map((p) => {
      const media = p.media | 0;
      const own = p.slot === you;
      const leftOut = (media & 32) !== 0 && !own;
      let name = leftOut ? `Player ${p.slot + 1}` : String(p.name || '');
      if (!name.trim()) name = `Player ${p.slot + 1}`;
      const camera = !leftOut && (media & 4) !== 0;
      return {
        slot: p.slot, name, initial: initial(name), host: !!p.host, you: own, live: (media & 16) !== 0,
        leftOut, voice: (media & 1) !== 0, muted: (media & 2) !== 0 || (media & 8) !== 0,
        talking: !leftOut && this.talking.has(p.slot), camera,
        avatarUrl: leftOut || !p.avatar ? '' : this.avatarUrl(p.avatar),
        camUrl: camera ? this.camUrl(p.slot) : '',
      };
    });
  }

  refresh() {
    const now = this.now();
    const session = this.session;
    // Just talk: the lobby comes up by itself, once a session
    if (session && !this.talkLobbyDone && session.justTalk) {
      this.talkLobbyDone = true;
      if (this.scene === 'game') this.scene = 'lobby';
    }
    const d = { scene: this.shown(), chosen: this.scene, live: !!session };
    const players = session ? this.players() : [];
    const presentAll = [];
    const presentOthers = [];
    const talkingAll = [];
    const talkingOthers = [];
    let hostSlot = -1;
    let hostName = '';
    let ownName = '';
    let inVoice = 0;
    for (const p of players) {
      if (p.voice) inVoice++;
      if (p.host) {
        hostName = p.name;
        hostSlot = p.slot;
      }
      if (p.you) ownName = p.name;
      presentAll.push(p.slot);
      if (!p.you) presentOthers.push(p.slot);
      if (p.talking) {
        talkingAll.push(p.slot);
        if (!p.you) talkingOthers.push(p.slot);
      }
    }
    // Who asked to be left out has no name for viewers anywhere, not in the queue's card either: slot -> "Player N"
    const leftOut = new Map(players.filter((p) => p.leftOut && p.slot > 0).map((p) => [p.slot, p.name]));
    if (session && this.state) {
      const own = new Map((this.state.players || []).map((p) => [p.slot, String(p.name || '')]));
      this.seen.update(players.map((p) => ({ slot: p.slot, you: p.you, name: own.get(p.slot) || '', shown: p.name, leftOut: p.leftOut })),
        Array.isArray(this.state.removed) ? this.state.removed : []);
    }
    d.players = players;
    d.playerCount = players.length;
    this.speakerAll.update(talkingAll, presentAll, now);
    this.speakerOthers.update(talkingOthers, presentOthers, now);
    if (this.lobbyFocus >= 0 && !presentAll.includes(this.lobbyFocus)) this.lobbyFocus = -1;
    const speaker = (sp, present) => {
      if (sp.slot >= 0) return sp.slot;
      if (hostSlot >= 0 && present.includes(hostSlot)) return hostSlot;
      if (present.length) return present[0];
      return presentAll.length ? presentAll[0] : -1;
    };
    d.lobbyLayout = this.lobbyLayout();
    d.lobbyFocus = d.lobbyLayout === 'one' ? this.lobbyFocus : -1;
    d.speaker = speaker(this.speakerAll, presentAll);
    d.speakerOthers = speaker(this.speakerOthers, presentOthers);
    d.inVoice = inVoice;
    d.hostName = hostName;
    d.ownName = ownName;
    // ---- the room and how to get in
    const room = (session && session.room) || {};
    const hosting = !!session && session.kind === 'host';
    const isPublic = !!room.public;
    const maxPlayers = hosting ? Number(room.maxPlayers) | 0 : 0;
    d.maxPlayers = maxPlayers;
    d.freePlaces = maxPlayers > 0 ? Math.max(0, maxPlayers - players.length) : -1;
    d.game = (session && session.game) || '';
    d.roomTitle = room.title || '';
    d.public = isPublic;
    const mode = this.state ? this.state.mode : undefined;
    d.mixText = room.mixText || mixText(mode);
    const policy = room.policy;
    d.policyText = room.policyText || policyText(policy);
    const web = hosting && !!room.browsers;
    d.browsers = web;
    let joinUrl = '';
    let steps;
    const roomTitle = d.roomTitle;
    const hostForSteps = hostName || 'the host';
    const lastStep = policy === 2 || policy === 'play' ? 'Connect a controller and join – you play right away.'
      : policy === 1 || policy === 'viewers' ? `Connect a controller and join – ${hostForSteps} lets you play.`
        : `Connect a controller and knock – ${hostForSteps} lets you in.`;
    const roomLink = hosting ? room.link || '' : '';
    d.joinLink = !!roomLink;
    // The viewer queue (docs/viewer-queue.md, the host state's "queue" as room.queue): its link, how to get in line,
    // who plays and who is next; "!join CODE" only where a chat of the stream is read. Also on the stream of a guest the
    // host lets run its queue (the guest state's "queue", "remote"): "Play with" that guest, whose viewers they are,
    // on the host's own stream too ("managerName")
    const queue = (hosting || (room.queue && room.queue.remote)) && room.queue && room.queue.on && room.queue.link ? room.queue : null;
    d.queue = {};
    if (queue) {
      const line = Array.isArray(queue.line) ? queue.line : [];
      const next = line.slice(0, 3).map((e) => String(e.name || ''));
      const waiting = Math.max(line.length, Number(queue.lineCount) | 0);
      const manager = leftOut.get(Number(queue.managerSlot) | 0) || queue.managerName;
      const runner = queue.remote ? ownName : manager;
      d.queue = {
        title: `Play with ${runner || hostForSteps}`,
        seats: Number(queue.seats) | 0,
        playing: (Array.isArray(queue.playing) ? queue.playing : []).map((e) => leftOut.get(Number(e.slot) | 0) || String(e.name || '')),
        next,
        more: Math.max(0, waiting - next.length),
      };
      // On the host's own stream while a guest runs it: that guest's chat, as the page says ("chatOf": a host before 1.4.5)
      const reads = !queue.remote && queue.managerName ? ('chatRead' in queue ? !!queue.chatRead : !!queue.chatOf) : this.readsChat;
      d.queue.then = reads && !queue.remote && queue.managerName ? `Then type !join and the code from the page in ${manager}'s chat`
        : reads ? 'Then type !join and the code from the page in chat'
          : 'Keep the page open: it joins by itself when it is your turn';
      d.queue.chat = reads;
    }
    if (queue) {
      joinUrl = queue.link;
      steps = ['Open the link below on a computer, or scan the code with a phone.',
        d.queue.chat ? 'Type !join and the code from the page in chat.' : 'Get in line with your name.',
        'Wait for your turn: you hear a sound when it comes.'];
      d.joinMode = 'queue';
    } else if (roomLink) {
      joinUrl = roomLink;
      if (web) {
        steps = ['Open the link below in Chrome, Edge, Firefox or Safari.', 'It leads straight to this session, no download.', lastStep];
        d.joinMode = 'web';
      } else {
        steps = ['Get ControlTogether, free for Windows, macOS and Linux.', 'Join → paste the link below.', lastStep];
        d.joinMode = 'app';
      }
    } else if (isPublic && web) {
      joinUrl = room.webPage || PAGE_URL;
      steps = ['Open the link below in Chrome, Edge, Firefox or Safari.', `Pick “${roomTitle}” under Public rooms.`, lastStep];
      d.joinMode = 'web';
    } else if (isPublic) {
      joinUrl = APP_PAGE;
      steps = ['Get ControlTogether from the link below.', `Join → Public rooms → “${roomTitle}”.`, lastStep];
      d.joinMode = 'app';
    } else {
      steps = ['Ask in the chat for an invite.', `${hostForSteps} sends it to you.`, 'Open it with ControlTogether or in your browser.'];
      d.joinMode = 'invite';
    }
    d.steps = steps;
    d.joinUrl = joinUrl;
    d.showBrand = !!this.values('scenes/show_brand') || !this.supporter();
    d.joinShown = joinUrl === APP_PAGE ? APP_PAGE_SHOWN : shownUrl(joinUrl);
    this.buildQr(joinUrl);
    // ---- the clocks
    const countdownMinutes = Math.max(1, Number(this.values('scenes/countdown_minutes')) | 0);
    const countdownLeft = this.countdownEnd > now ? this.countdownEnd - now : 0;
    const countdownSecs = Math.floor((countdownLeft + 999) / 1000);
    d.countdown = this.countdownEnd > 0 ? `${pad2(Math.floor(countdownSecs / 60))}:${pad2(countdownSecs % 60)}` : `${pad2(countdownMinutes)}:00`;
    d.countdownDone = this.countdownEnd > 0 && countdownLeft === 0;
    d.progress = this.countdownEnd > 0 ? Math.max(0, Math.min(1, 1 - countdownLeft / (countdownMinutes * 60000))) : 0;
    const breakLeft = this.breakEnd > now ? this.breakEnd - now : 0;
    d.breakMinutes = Math.max(1, Math.floor((breakLeft + 59999) / 60000));
    const start = session ? Number(session.startedAt) || 0 : 0;
    const together = start > 0 ? now - start : 0;
    const min = Math.floor(together / 60000);
    d.togetherText = min >= 60 ? `${Math.floor(min / 60)} h ${min % 60} min` : `${Math.max(1, min)} min`;
    d.seenNames = this.seen.names();
    d.seenCount = d.seenNames.length;
    // ---- the connection, for Technical difficulties
    const rows = [];
    const reconnecting = !!(session && session.reconnecting);
    if (session && session.kind === 'guest') {
      rows.push({ what: 'Host', state: reconnecting ? 'Reconnecting…' : 'Connected', tone: reconnecting ? 'wait' : 'good' });
    } else {
      rows.push({ what: 'Console', state: reconnecting ? 'Reconnecting…' : (session ? 'Connected' : 'Not connected'),
        tone: reconnecting ? 'wait' : (session ? 'good' : 'bad') });
    }
    const own = players.find((p) => p.you);
    const voiceOn = !!(own && own.voice);
    rows.push({ what: 'Voice chat', state: voiceOn ? 'Connected' : 'Off', tone: voiceOn ? 'good' : 'neutral' });
    rows.push({ what: 'Players', state: `${players.length} in the room`, tone: 'good' });
    d.connection = rows;
    // ---- what the player filled in
    const channel = String(this.values('scenes/channel') || '').trim();
    d.channelLine = channel ? `twitch.tv/${channel}` : '';
    const next = String(this.values('scenes/next_stream') || '').trim();
    d.nextLine = next ? `Next stream: ${next}` : '';
    const texts = {};
    for (const key of TEXT_KEYS) texts[key] = this.fill(this.values(`scenes/${key}`), players);
    d.texts = texts;
    d.hasGamePicture = !!this.gamePicture;
    d.gamePicture = this.gamePicture;
    d.qr = this.qrSvg && this.qrUrl === joinUrl ? `data:image/svg+xml;charset=utf-8,${encodeURIComponent(this.qrSvg)}` : '';
    // The music, for the page (the page itself plays none here: the app does, into the stream)
    const music = {};
    for (const s of MUSIC_SCENES) {
      const files = this.values(`scenes/music_${s}_files`);
      const list = Array.isArray(files) ? files : [];
      const own = this.values(`scenes/music_${s}_source`) === 'own' && list.length > 0;
      music[s] = { on: !!this.values(`scenes/music_${s}_on`), volume: Number(this.values(`scenes/music_${s}_volume`)) | 0,
        own: own ? list.length : 0, shuffle: !!this.values(`scenes/music_${s}_shuffle`) };
    }
    d.music = music;
    const look = this.look();
    const theme = { colors: Object.assign({}, DEFAULT_COLORS, (look && look.colors) || {}), id: look ? look.id : '' };
    theme.background = look && look.background ? `/scene/look/background/${look.id}/${look.background}` : '';
    const face = Object.assign({}, (look && look.typeface) || {});
    face.on = !!(look && look.font && face.scenes);
    face.url = face.on ? `/look/${look.id}/${look.font}` : '';
    theme.typeface = face;
    // Which part of its picture stands in the upright one: the pack's own word, or, for one from before packs said it,
    // the project's list (kept by js/live/lookstore.js)
    const spots = this.values('looks/upright');
    theme.upright = (look && (look.upright || (spots && spots[look.id]))) || {};
    d.theme = theme;
    this.data = d;
    const json = JSON.stringify(d);
    if (json !== this.json) {
      this.json = json;
      this.onChange();
    }
  }

  async buildQr(url) {
    if (url === this.qrUrl) return;
    this.qrUrl = url;
    this.qrSvg = '';
    if (!url) return;
    const svg = await this.qr(url);
    if (this.qrUrl !== url) return;
    this.qrSvg = svg || '';
    this.refresh();
  }

  /** The music of the scene up: what the app plays into the stream ({type:'music'}), or null for none. */
  music() {
    const s = this.shown();
    if (!MUSIC_SCENES.includes(s) || !this.values(`scenes/music_${s}_on`)) return null;
    const files = this.values(`scenes/music_${s}_files`);
    const list = Array.isArray(files) ? files.filter((f) => typeof f === 'string' && f.startsWith('own:')) : [];
    const own = this.values(`scenes/music_${s}_source`) === 'own' && list.length > 0;
    const look = this.look();
    const builtin = look && look.music && look.music[s] ? `look:${look.id}/${look.music[s]}` : `builtin:music-${s}`;
    return { scene: s, src: own ? list : [builtin], fallback: builtin, shuffle: !!this.values(`scenes/music_${s}_shuffle`),
      volume: Number(this.values(`scenes/music_${s}_volume`)) | 0 };
  }

  /** The data of the OBS page (/scene/data). */
  page() {
    return this.json || '{}';
  }
}
