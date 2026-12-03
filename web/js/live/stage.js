// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The live stream's picture over the game in the phone, tablet and TV apps (live.html): what the
// desktop's StreamView draws into its own stream (its liveCanvas): the display as broadcast (the
// page's own, js/hud.js, arranged as on the game picture), the Twitch elements, the scene up and the
// alerts, and what makes them: the scenes, the alerts, the Twitch elements, the Twitch login's
// events and the viewer actions. The app lays this page over the game picture and encodes both
// into the stream; the sounds go there through the app. What the app and this page say to each
// other: js/live/bridge.js.

import { http, on, post, qr } from './bridge.js';
import { LiveSettings } from './store.js';
import { LiveScenes } from './scenes.js';
import { LiveAlerts } from './alerts.js';
import { TwitchElements } from './elements.js';
import { TwitchClient } from './twitch.js';
import { ViewerActions } from './actions.js';
import { roomLogin } from './text.js';
import { chosenLook } from './lookpacks.js';
import { localRedeemed, lookCall } from './lookstore.js';
import { Hud } from '../hud.js';
import { HUD_KEYS, HUD_PRESETS, PresetSettings } from '../presets.js';
import { readSkinBody } from '../skinrender.js';
import { turnTags } from '../turns.js';
import * as P from '../proto.js';

const $ = (id) => document.getElementById(id);
const root = $('live');
const canvas = $('hud-canvas');
const frames = { scene: $('scene'), alerts: $('alerts'), twitch: $('twitch') };

const settings = new LiveSettings();
const values = settings.get;

function bytes(base64) {
  const text = atob(base64 || '');
  const out = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
  return out;
}

// ------------------------------------------------------------------ the stage

/** The on-screen size of the display (ctLive.view): the stream lays it out as tall, as wide as 16:9 makes it. */
let viewHeight = 720;

function fit() {
  root.style.transform = `scale(${window.innerWidth / 1920})`;
  const h = Math.max(360, viewHeight);
  const w = Math.round(h * 16 / 9);
  canvas.style.width = `${w}px`;
  canvas.style.height = `${h}px`;
  canvas.style.transform = `scale(${1080 / h})`;
}
window.addEventListener('resize', fit);
fit();

// ------------------------------------------------------------------ the session

let state = null;
let session = null;
let status = { state: 'off' };
const blobUrls = new Map(); // hash -> object URL of a player's picture
const camUrls = new Map(); // slot -> object URL of the newest webcam picture
const skins = new Map(); // hash -> the skin, read
let talking = new Set();
let gamePicture = '';

/**
 * The look in use (Settings › Stream scenes › Look, js/live/lookpacks.js): the chosen pack while it
 * is installed and may be used; the app's own while a membership's look waits for a valid key.
 */
let lookKey = null;
let lookNow = null;
function look() {
  const id = String(values('scenes/look') || '');
  const all = values('scenes/installed_looks');
  const redeemed = localRedeemed();
  const key = id ? JSON.stringify([id, all && all[id], values('live/supporter'), values('looks/proven'), values('looks/proofs_needed'),
    values('looks/redeemed'), redeemed]) : '';
  if (key !== lookKey) {
    lookKey = key;
    lookNow = id ? chosenLook(values, redeemed).look : null;
  }
  return lookNow;
}

const CAM_PLACEHOLDER = 'data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7';

const scenes = new LiveScenes({
  values, set: settings.set, qr, look,
  onChange: () => sceneChanged(),
});
scenes.avatarUrl = (hash) => blobUrls.get(hash) || '';
// The lobby's webcams: a fixed address per player (the page draws a tile once), their pictures put in as they come
scenes.camUrl = (slot) => `${CAM_PLACEHOLDER}#cam${slot}`;

const alerts = new LiveAlerts({
  values,
  sceneShown: () => scenes.shown(),
  onPage: (json) => hub.emit('alerts', 'alert', json),
  onSound: (s) => post({ type: 'sound', src: s.src, volume: s.volume, here: s.here, stream: s.stream }),
  onChange: () => alertsChanged(),
});

const twitch = new TwitchClient({
  http, values, set: settings.set,
  loadTokens: () => new Promise((resolve) => {
    tokenWaiters.push(resolve);
    post({ type: 'secret-get', name: 'twitch' });
  }),
  saveTokens: (t) => post({ type: 'secret', name: 'twitch', value: t ? JSON.stringify(t) : '' }),
  onChange: () => twitchChanged(),
  onEvent: (type, e) => {
    alerts.onTwitchEvent(type, e);
    elements.onTwitchEvent(type, e);
    actions.onTwitchEvent(type, e);
  },
});
const tokenWaiters = [];
on('twitchToken', (t) => {
  const list = tokenWaiters.splice(0);
  for (const resolve of list) resolve(t || null);
});

const hudSettings = new PresetSettings('hud', HUD_KEYS, HUD_PRESETS);
const elements = new TwitchElements({
  values, set: settings.set,
  helix: (method, path, body) => twitch.helix(method, path, body),
  look: () => hudSettings.values.style || 'transparent',
  onChange: () => pushTwitch(),
});

const actions = new ViewerActions({
  values, set: settings.set,
  helix: (method, path, body) => twitch.helix(method, path, body),
  userId: () => twitch.userId,
  loggedIn: () => twitch.state === 'logged_in',
  hasGame: () => !!session && !session.justTalk,
  press: (pad, ms) => post(Object.assign({ type: 'viewer', ms }, pad)),
  onChange: () => alertsChanged(),
});

// ------------------------------------------------------------------ the frames

/** What the frames of the desktop's OBS pages ask for (js/live/obsshim.js). */
const hub = {
  listeners: { scene: new Set(), alerts: new Set(), twitch: new Set() },
  data(kind) {
    if (kind === 'scene') return scenes.page();
    if (kind === 'alerts') return JSON.stringify(alerts.page());
    if (kind === 'twitch') return JSON.stringify(elements.page());
    return null;
  },
  subscribe(kind, fn) {
    if (this.listeners[kind]) this.listeners[kind].add(fn);
  },
  unsubscribe(kind, fn) {
    if (this.listeners[kind]) this.listeners[kind].delete(fn);
  },
  emit(kind, type, data) {
    for (const fn of this.listeners[kind] || []) fn(type, data);
  },
  layout() {},
  frameReady() {},
};
window.ctLiveObs = hub;
// The frames come once there is something to feed them
frames.twitch.src = 'livetwitch.html';
frames.scene.src = 'livescene.html';
frames.alerts.src = 'livealerts.html';

function pushTwitch() {
  const w = frames.twitch.contentWindow;
  if (w && typeof w.psrptTwitch === 'function') w.psrptTwitch(elements.page());
}

/** The webcams of the lobby: the newest picture into each tile. */
function sceneCams() {
  const doc = frames.scene.contentDocument;
  if (!doc) return;
  for (const img of doc.querySelectorAll('img.cam')) {
    const m = /#cam(\d+)$/.exec(img.getAttribute('src') || '') || /#cam(\d+)$/.exec(img.dataset.cam || '');
    if (!m) continue;
    img.dataset.cam = `#cam${m[1]}`;
    const url = camUrls.get(Number(m[1]));
    if (url && img.src !== url) img.src = url;
  }
}

// ------------------------------------------------------------------ the scene up

let sceneSent = '';
let musicSent = '';

function sceneChanged() {
  hub.emit('scene', 'scene', scenes.page());
  setTimeout(sceneCams, 0);
  const shown = scenes.shown();
  const up = shown !== 'game';
  layers();
  const wants = up && ['play', 'brb', 'lobby'].includes(shown);
  const key = `${shown}/${scenes.scene}/${wants}`;
  if (key !== sceneSent) {
    sceneSent = key;
    post({ type: 'scene', id: shown, chosen: scenes.scene, covers: up, wantsGamePicture: wants });
  }
  const music = scenes.music();
  const musicKey = JSON.stringify(music);
  if (musicKey !== musicSent) {
    musicSent = musicKey;
    post(music ? { type: 'music', src: music.src, fallback: music.fallback, shuffle: music.shuffle, volume: music.volume }
      : { type: 'music', src: [] });
  }
}

/** The display and the Twitch elements while the game shows (and the display is wanted); the scene in its place. */
function layers() {
  const sceneUp = scenes.shown() !== 'game';
  const show = (e, on) => { e.style.visibility = on ? 'visible' : 'hidden'; };
  show(canvas, !sceneUp && !!values('live/overlays'));
  show(frames.twitch, !sceneUp && !!values('live/overlays'));
  show(frames.scene, sceneUp);
}
layers();

// ------------------------------------------------------------------ the display, as broadcast

const hud = new Hud($('hud'), hudSettings);
hud.skinOf = (player) => (player && player.skinKey ? skins.get(player.skinKey) || null : null);
hud.onWantChange = () => post({ type: 'want', inputs: !!hud.wantPads });
hudSettings.onChange = () => {
  hud.settingsChanged();
  pushTwitch();
};
hudSettings.onPresetsChange = () => hud.settingsChanged();
// Another page of the app (the display on the game picture) arranged it: the stream follows
window.addEventListener('storage', (e) => {
  if (e.key !== 'psrpt.hud.values') return;
  const stored = hudSettings.load('values') || {};
  for (const k of hudSettings.keys) hudSettings.values[k.name] = hudSettings.coerce(k, k.name in stored ? stored[k.name] : k.value);
  hud.settingsChanged();
  pushTwitch();
});

const MODES = { together: P.MIX_TOGETHER, turns: P.MIX_LAST_ACTIVE, host: P.MIX_HOST_ONLY, each: P.MIX_EACH_OWN };
const POLICIES = { pickup: P.TURN_PICK_UP, host: P.TURN_HOST_PICKS, turns: P.TURN_TURNS };

/** A player as the stream shows them: whoever asked to be left out of streams as "Player N", without picture or webcam. */
function playerOf(p, s) {
  const mode = MODES[s.mode] ?? P.MIX_TOGETHER;
  const you = p.slot === s.you;
  const leftOut = (p.media & P.MEDIA_NO_STREAMS) !== 0 && !you;
  const look = p.look || { kind: 0 };
  let lookPart = { look: '', lookColour: '', lookColourDs4: '', lookColourXb: '', skinKey: '' };
  if (look.kind === P.LOOK_COLOUR || look.kind === P.LOOK_COLOURS) {
    lookPart = { look: 'colour', lookColour: look.colour || '', lookColourDs4: look.colourDs4 || '', lookColourXb: look.colourXb || '', skinKey: '' };
  } else if (look.kind === P.LOOK_SKIN && look.skin && skins.get(look.skin)) {
    lookPart = { look: 'skin', lookColour: '', lookColourDs4: '', lookColourXb: '', skinKey: look.skin };
  }
  return {
    slot: p.slot,
    name: leftOut ? `Player ${p.slot + 1}` : p.name,
    you,
    web: !!p.web,
    host: !!p.host,
    canControl: !!p.canControl && (p.host || mode !== P.MIX_HOST_ONLY) && (p.host || mode !== P.MIX_EACH_OWN || p.player > 0),
    player: p.player || 0,
    watching: !p.host && (!p.canControl || mode === P.MIX_HOST_ONLY),
    supporter: !!p.supporter,
    inControl: !!p.inControl,
    voice: (p.media & P.MEDIA_VOICE) !== 0,
    muted: (p.media & P.MEDIA_MUTED) !== 0,
    silenced: (p.media & P.MEDIA_SILENCED) !== 0,
    camera: !leftOut && (p.media & P.MEDIA_CAMERA) !== 0,
    live: (p.media & P.MEDIA_LIVE) !== 0,
    battery: p.battery,
    controller: p.controller,
    avatarUrl: !leftOut && p.avatar ? blobUrls.get(p.avatar) || '' : '',
    ...lookPart,
  };
}

function turnsOf(s) {
  const c = s.control;
  if (!c) return null;
  return turnTags({
    mixMode: MODES[s.mode] ?? P.MIX_TOGETHER,
    receivedMs: s.receivedMs,
    control: { has: true, policy: POLICIES[c.policy] ?? P.TURN_PICK_UP, holder: c.holder < 0 ? P.NO_SLOT : c.holder,
      next: c.next < 0 ? P.NO_SLOT : c.next, turnMs: c.turnMs, leftMs: c.leftMs, paused: !!c.paused },
  }, performance.now());
}

let hudKey = '';
function showHud() {
  if (!state) return;
  const s = state;
  const players = (s.players || []).map((p) => playerOf(p, s));
  const mode = MODES[s.mode] ?? P.MIX_TOGETHER;
  const exclusive = mode === P.MIX_LAST_ACTIVE || mode === P.MIX_HOST_ONLY;
  const consoleShape = s.source === P.SOURCE_CONSOLE ? (s.ps5 ? 'ds' : 'ds4') : '';
  const key = JSON.stringify([players, exclusive, consoleShape]);
  if (key !== hudKey) {
    hudKey = key;
    hud.setPlayers(players, exclusive, consoleShape);
  }
  hud.setTurns(turnsOf(s));
}
setInterval(() => {
  if (state && state.control) hud.setTurns(turnsOf(state));
}, 250);

// ------------------------------------------------------------------ from the app

let started = false;
on('settings', (all) => {
  settings.load(all);
  if (started) return;
  // The login the app keeps, then Twitch's events
  started = true;
  // The looks installed here and this installation's proofs, as they are now (the app keeps them in the settings)
  lookCall('refresh', {}, 30000);
  twitch.login = String(values('twitch/login') || '');
  twitch.userId = String(values('twitch/user_id') || '');
  twitch.start();
  scenes.refresh();
});
settings.onChange((keys) => {
  for (const key of keys) {
    if (key.startsWith('twitch_elements/')) elements.settingChanged(key);
    if (['scenes/look', 'scenes/installed_looks', 'live/supporter', 'looks/proven', 'looks/proofs_needed', 'looks/redeemed'].includes(key)) {
      alerts.setLook(lookForAlerts());
    }
  }
  layers();
  scenes.refresh();
  alerts.update();
  if (keys.includes('twitch/show_in_rooms')) twitchChanged();
});

/** The look in use for the alerts: its resolved style, sounds and font (Settings › Stream scenes › Look). */
function lookForAlerts() {
  const l = look();
  return l ? { id: l.id, name: l.name, style: l.alertStyle, sounds: l.alertSounds || {}, font: l.font || '' } : null;
}

on('status', (s) => {
  status = s || { state: 'off' };
  elements.setAppLive(status.state === 'live');
});

on('session', (s) => {
  session = s || null;
  scenes.session = session;
  scenes.refresh();
});

on('state', (json) => {
  try {
    state = typeof json === 'string' ? JSON.parse(json) : json;
  } catch (e) {
    return;
  }
  state.receivedMs = performance.now();
  scenes.state = state;
  showHud();
  scenes.refresh();
});

on('inputs', (json) => {
  let inputs;
  try {
    inputs = typeof json === 'string' ? JSON.parse(json) : json;
  } catch (e) {
    return;
  }
  const states = { combined: inputs.combined };
  for (const p of inputs.players || []) states[String(p.slot)] = p;
  hud.setPadStates(states);
});

on('blob', (hash, base64, checked) => {
  if (!hash || !base64) return;
  const data = bytes(base64);
  if (checked) {
    if (skins.has(hash)) return;
    skins.set(hash, null);
    readSkinBody(data).then((read) => {
      if (!read.skin) {
        skins.delete(hash);
        return;
      }
      skins.set(hash, read.skin);
      hudKey = '';
      showHud();
    });
    return;
  }
  if (!blobUrls.has(hash)) blobUrls.set(hash, URL.createObjectURL(new Blob([data])));
  hudKey = '';
  showHud();
  scenes.refresh();
});

on('talking', (slots) => {
  talking = new Set(slots || []);
  hud.setTalking(talking);
  scenes.talking = talking;
});

on('cam', (slot, base64) => {
  const old = camUrls.get(slot);
  if (!base64) {
    camUrls.delete(slot);
    hud.setCamFrame(slot, '');
  } else {
    const url = URL.createObjectURL(new Blob([bytes(base64)], { type: 'image/jpeg' }));
    camUrls.set(slot, url);
    hud.setCamFrame(slot, url);
  }
  sceneCams();
  if (old) setTimeout(() => URL.revokeObjectURL(old), 1000);
});

on('chat', (m) => {
  const message = typeof m === 'string' ? JSON.parse(m) : m;
  if (message && !message.own) alerts.onChatMessage();
});

on('scene', (id) => scenes.show(String(id || 'game')));
on('restartCountdown', () => scenes.restartCountdown());
on('lobby', (layout, slot) => scenes.setLobbyLayout(String(layout || 'grid'), slot == null ? -1 : Number(slot)));

on('gamePicture', (base64) => {
  if (!base64) return;
  const old = gamePicture;
  gamePicture = URL.createObjectURL(new Blob([bytes(base64)], { type: 'image/jpeg' }));
  scenes.gamePicture = gamePicture;
  scenes.refresh();
  if (old) setTimeout(() => URL.revokeObjectURL(old), 2000);
});

on('view', (v) => {
  const h = Number(v && v.height);
  if (h > 0) {
    viewHeight = h;
    fit();
  }
});

/** The stream menu's Alerts: what is up and waiting, a pause; and Stop all of the viewer actions. */
on('alerts', (command) => {
  if (command === 'pause') alerts.setPaused(true);
  else if (command === 'resume') alerts.setPaused(false);
  else if (command === 'skip') alerts.skip();
  else if (command === 'clear') alerts.clear();
  else if (command === 'stopActions') actions.stopAll();
});
on('alertTest', (kind) => alerts.test(String(kind || '')));

// ------------------------------------------------------------------ what the app is told

let alertsSent = '';
function alertsChanged() {
  const a = alerts.shown;
  const report = {
    type: 'alerts',
    current: a ? { kind: a.kind, label: a.label, name: a.name || a.title || '' } : null,
    waiting: alerts.queue.length,
    paused: alerts.paused,
    next: alerts.nextList(),
    actions: { enabled: actions.enabled, last: actions.lastText, status: actions.status },
  };
  const key = JSON.stringify(report);
  if (key === alertsSent) return;
  alertsSent = key;
  post(report);
}

let roomSent = null;
let loggedIn = false;
function twitchChanged() {
  const now = twitch.state === 'logged_in';
  if (now !== loggedIn) {
    loggedIn = now;
    elements.setLoggedIn(now, twitch.userId);
    if (now) actions.syncSoon();
  } else if (now) {
    elements.userId = twitch.userId;
  }
  // Live on Twitch and wanted in the public room list: the login, else ""
  const login = roomLogin(twitch.roomStream() || (elements.twitchLive && values('twitch/show_in_rooms') ? twitch.login : ''));
  if (login !== roomSent) {
    roomSent = login;
    post({ type: 'twitch-live', login });
  }
}

// The clocks of the scenes, and the pictures of the lobby
setInterval(() => scenes.refresh(), 250);

post({ type: 'ready', page: 'stage' });
post({ type: 'want', inputs: !!hud.wantPads });
