// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The live stream's picture over the game in the phone, tablet and TV apps (live.html): what the
// desktop's StreamView draws into its own stream (its liveCanvas, UprightStage.qml). The app lays this page over
// the game picture and encodes both into the stream; the sounds go there through the app. What the app and this
// page say to each other: js/live/bridge.js.
//
//   live.html                 the wide picture, 1920 x 1080: the display as broadcast (the page's own, js/hud.js,
//                             arranged as on the game picture), the Twitch elements, the scene up and the alerts
//   live.html?shape=upright   the upright one, 1080 x 1920, for phones (TikTok, YouTube): the people, the queue's
//                             card, emotes and entrances (uprighthud.js), the scenes standing upright, the alerts
//   ...&follow=1              the second picture of a stream: draws what the first one's page says (follow.js);
//                             the first one makes things happen (lead.js)

import { on, post } from './bridge.js';
import { LiveSettings } from './store.js';
import { leading } from './lead.js';
import { following } from './follow.js';
import { wantPlates } from './setfiles.js';
import { UprightHud, uprightChoices } from './uprighthud.js';
import { alertAt, placeAlertCard } from './alertplace.js';
import { UPRIGHT_H, UPRIGHT_W } from './uprightlayout.js';
import { Hud } from '../hud.js';
import { nameplateOf } from '../nameplates.js';
import { HUD_KEYS, HUD_PRESETS, PresetSettings } from '../presets.js';
import { readSkinBody } from '../skinrender.js';
import { turnTags } from '../turns.js';
import * as P from '../proto.js';

const query = new URLSearchParams(location.search);
const upright = query.get('shape') === 'upright';
const follows = query.get('follow') === '1';

const $ = (id) => document.getElementById(id);
const root = $('live');
const canvas = $('hud-canvas');
const alertsPlace = $('alerts-place');
const frames = { scene: $('scene'), alerts: $('alerts'), twitch: $('twitch') };
root.classList.toggle('upright', upright);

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
  // Not window.innerWidth: Android's web view counts the stage itself there, so on a picture of 1280 x 720 it said 1920
  const { clientWidth, clientHeight } = document.documentElement;
  if (upright) {
    root.style.transform = `scale(${Math.min(clientWidth / UPRIGHT_W, clientHeight / UPRIGHT_H)})`;
    return;
  }
  root.style.transform = `scale(${clientWidth / 1920})`;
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
const blobUrls = new Map(); // hash -> object URL of a player's picture
const camUrls = new Map(); // slot -> object URL of the newest webcam picture
const skins = new Map(); // hash -> the skin, read
let gamePicture = '';

const CAM_PLACEHOLDER = 'data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7';
const hudSettings = new PresetSettings('hud', HUD_KEYS, HUD_PRESETS);

// ------------------------------------------------------------------ the frames

/** What the frames of the desktop's OBS pages ask for (js/live/obsshim.js). */
const hub = {
  listeners: { scene: new Set(), alerts: new Set(), twitch: new Set() },
  data: (kind) => source.page(kind),
  subscribe(kind, fn) {
    if (this.listeners[kind]) this.listeners[kind].add(fn);
  },
  unsubscribe(kind, fn) {
    if (this.listeners[kind]) this.listeners[kind].delete(fn);
  },
  emit(kind, type, data) {
    for (const fn of this.listeners[kind] || []) fn(type, data);
    if (kind === 'alerts') {
      if (upright) placeAlertSoon();
      alertsLayer();
    }
  },
  layout() {},
  frameReady() {},
};
window.ctLiveObs = hub;

function pushTwitch() {
  const w = frames.twitch.contentWindow;
  const page = JSON.parse(source.page('twitch') || '{}');
  if (w && typeof w.psrptTwitch === 'function') w.psrptTwitch(page);
  // The upright picture draws the chat itself
  if (uhud) uhud.setChat(page.data, !!page.active);
}

/** Where what the frames show comes from: made here, or as the first picture's page says. */
const source = (follows ? following : leading)({
  shape: upright ? 'upright' : 'wide',
  settings,
  hudStyle: () => hudSettings.values.style || 'transparent',
  emit: (kind, type, data) => hub.emit(kind, type, data),
  pushTwitch: () => pushTwitch(),
  onScene: () => sceneChanged(),
  avatarUrl: (hash) => blobUrls.get(hash) || '',
  // The lobby's webcams: a fixed address per player (the page draws a tile once), their pictures put in as they come
  camUrl: (slot) => `${CAM_PLACEHOLDER}#cam${slot}`,
});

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

function sceneChanged() {
  hub.emit('scene', 'scene', source.page('scene'));
  setTimeout(sceneCams, 0);
  layers();
  if (uhud) uhud.setQueue(queueCard());
}

/** The viewer queue's card in the upright picture: how to play along. */
function queueCard() {
  const d = source.data();
  return d.queue && d.queue.title ? { title: d.queue.title, shown: d.joinShown || '', qr: d.qr || '' } : null;
}

/** The display and the Twitch elements while the game shows (and the display is wanted); the scene in its place. */
function layers() {
  const sceneUp = source.shown() !== 'game';
  const show = (e, on) => { e.style.visibility = on ? 'visible' : 'hidden'; };
  show(canvas, !upright && !sceneUp && !!values('live/overlays'));
  show(frames.twitch, !upright && !sceneUp && !!values('live/overlays'));
  show(frames.scene, sceneUp);
  if (!upright) return;
  if (uhud) uhud.setPlaying(!sceneUp);
  placeAlert();
}

/** The upright picture's alert, at the top of the game (alertplace.js). */
function placeAlert() {
  if (!upright || !uhud) return;
  placeAlertCard(alertsPlace, frames.alerts, alertAt(uhud.lay, source.shown() !== 'game'));
  const now = JSON.parse(source.page('alerts') || '{}');
  uhud.setAlertUp(!!(now.current && now.current.kind));
  alertsLayer();
}
/** The card is there a moment after its data; its font may change its height once more. */
function placeAlertSoon() {
  for (const ms of [0, 60, 400]) setTimeout(placeAlert, ms);
}

/** With browser sources on this picture the alerts are a layer of their own above them (alertslayer.js): the app's. */
let apart = false;
let layerSent = '';
function alertsLayer() {
  if (!apart) return;
  const data = source.page('alerts') || '{}';
  const at = upright && uhud ? alertAt(uhud.lay, source.shown() !== 'game') : null;
  const now = JSON.parse(data);
  // For how long it is up already is another number each time it is asked
  const key = JSON.stringify([{ ...now, shownMs: 0 }, at]);
  if (key === layerSent) return;
  layerSent = key;
  post({ type: 'alerts-layer', up: !!(now.current && now.current.kind), data, at });
}
on('alertsApart', (is) => {
  apart = !!is;
  layerSent = '';
  alertsPlace.style.visibility = apart ? 'hidden' : 'visible';
  alertsLayer();
});

// ------------------------------------------------------------------ the display, as broadcast

const wantPads = () => post({ type: 'want', inputs: !!(uhud || hud).wantPads });
const skinOf = (player) => (player && player.skinKey ? skins.get(player.skinKey) || null : null);

const hud = upright ? null : new Hud($('hud'), hudSettings);
if (hud) {
  hud.skinOf = skinOf;
  hud.onWantChange = wantPads;
  // The display on this device's screen plays the entrances' sounds
  hud.setEntranceSounds(false);
}
const uhud = !upright ? null : new UprightHud($('uhud'), {
  values,
  one: () => {
    const skin = hudSettings.values.skin;
    return skin && skin !== 'auto' && skin !== 'own' && String(skin).startsWith('PS5') ? skin : '';
  },
  entrances: () => hudSettings.values.entrances !== false,
  skinOf,
  onGame: (g) => post(Object.assign({ type: 'upright-game' }, g)),
  onLay: () => {},
});

let wanted = null;
/** Settings, players or skins changed what is drawn. */
function redraw() {
  if (hud) {
    hud.settingsChanged();
    return;
  }
  uhud.update();
  placeAlert();
  if (wanted !== uhud.wantPads) {
    wanted = uhud.wantPads;
    wantPads();
  }
}
hudSettings.onChange = () => {
  redraw();
  pushTwitch();
  source.hudChanged();
};
hudSettings.onPresetsChange = () => redraw();
// Another page of the app (the display on the game picture) arranged it: the stream follows
window.addEventListener('storage', (e) => {
  if (e.key !== 'psrpt.hud.values') return;
  const stored = hudSettings.load('values') || {};
  for (const k of hudSettings.keys) hudSettings.values[k.name] = hudSettings.coerce(k, k.name in stored ? stored[k.name] : k.value);
  redraw();
  pushTwitch();
  source.hudChanged();
});

// The frames come once there is something to feed them
if (!upright) frames.twitch.src = 'livetwitch.html';
frames.scene.src = upright ? 'livescene.html?upright=1' : 'livescene.html';
frames.alerts.src = 'livealerts.html';
frames.alerts.addEventListener('load', () => placeAlertSoon());
layers();

const MODES = { together: P.MIX_TOGETHER, turns: P.MIX_LAST_ACTIVE, host: P.MIX_HOST_ONLY, each: P.MIX_EACH_OWN };
const POLICIES = { pickup: P.TURN_PICK_UP, host: P.TURN_HOST_PICKS, turns: P.TURN_TURNS };

/**
 * A player as the stream shows them: whoever asked to be left out of streams as "Player N", without picture, webcam and
 * what they wear (the desktop's streampeople::Shown).
 */
function playerOf(p, s) {
  const mode = MODES[s.mode] ?? P.MIX_TOGETHER;
  const you = p.slot === s.you;
  const leftOut = (p.media & P.MEDIA_NO_STREAMS) !== 0 && !you;
  const look = (!leftOut && p.look) || { kind: 0 };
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
    // Their nameplate and the entrance they arrive in, as the host checked them ('' for none, for Pop in)
    plate: !leftOut && typeof p.plate === 'string' ? p.plate : '',
    entrance: !leftOut && typeof p.entrance === 'string' ? p.entrance : '',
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
  // A look's own nameplate the page does not know yet
  if ((s.players || []).some((p) => typeof p.plate === 'string' && p.plate && !nameplateOf(p.plate))) {
    wantPlates(() => { if (hud) hud.rebuild(); });
  }
  const players = (s.players || []).map((p) => playerOf(p, s));
  const mode = MODES[s.mode] ?? P.MIX_TOGETHER;
  const exclusive = mode === P.MIX_LAST_ACTIVE || mode === P.MIX_HOST_ONLY;
  const consoleShape = s.source === P.SOURCE_CONSOLE ? (s.ps5 ? 'ds' : 'ds4') : '';
  const key = JSON.stringify([players, exclusive, consoleShape]);
  if (key !== hudKey) {
    hudKey = key;
    if (hud) hud.setPlayers(players, exclusive, consoleShape);
    else {
      uhud.setPlayers(players, players.length > 1 || !!s.talkOnly || !!s.shared);
      redraw();
    }
  }
  if (hud) hud.setTurns(turnsOf(s));
}
if (hud) {
  setInterval(() => {
    if (state && state.control) hud.setTurns(turnsOf(state));
  }, 250);
}

// ------------------------------------------------------------------ from the app

let started = false;
on('settings', (all) => {
  settings.load(all);
  if (started) return;
  started = true;
  source.start();
});
settings.onChange((keys) => {
  source.settingsChanged(keys);
  layers();
  if (upright && keys.some((k) => k.startsWith('live/upright_'))) redraw();
});

on('status', (s) => source.setStatus(s || { state: 'off' }));
on('session', (s) => source.setSession(s || null));

on('state', (json) => {
  try {
    state = typeof json === 'string' ? JSON.parse(json) : json;
  } catch (e) {
    return;
  }
  state.receivedMs = performance.now();
  showHud();
  source.setState(state);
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
  (uhud || hud).setPadStates(states);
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
  source.refresh();
});

on('talking', (slots) => {
  const talking = new Set(slots || []);
  (uhud || hud).setTalking(talking);
  source.setTalking(talking);
});

on('cam', (slot, base64) => {
  const old = camUrls.get(slot);
  if (!base64) {
    camUrls.delete(slot);
    (uhud || hud).setCamFrame(slot, '');
  } else {
    const url = URL.createObjectURL(new Blob([bytes(base64)], { type: 'image/jpeg' }));
    camUrls.set(slot, url);
    (uhud || hud).setCamFrame(slot, url);
  }
  sceneCams();
  if (old) setTimeout(() => URL.revokeObjectURL(old), 1000);
});

/** Somebody's emote ({slot, id, pack, index}): it flies in the stream too; its sound is the display's on the screen. */
on('emote', (json) => {
  const e = typeof json === 'string' ? JSON.parse(json) : json;
  if (e && !e.clip) (uhud || hud).emote(e);
});

on('gamePicture', (base64) => {
  if (!base64) return;
  const old = gamePicture;
  gamePicture = URL.createObjectURL(new Blob([bytes(base64)], { type: 'image/jpeg' }));
  source.setGamePicture(gamePicture);
  if (old) setTimeout(() => URL.revokeObjectURL(old), 2000);
});

on('view', (v) => {
  const h = Number(v && v.height);
  if (h > 0) {
    viewHeight = h;
    fit();
  }
});

post({ type: 'ready', page: 'stage' });
wantPads();
if (uhud) wanted = uhud.wantPads;
