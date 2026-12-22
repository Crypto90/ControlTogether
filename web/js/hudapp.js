// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The display on the game picture in the phone, tablet and TV apps (hud.html, mobile/): the page's
// (hud.js) and its Display options (options.js), fed by the app with what the session says. The
// same players, controllers, skins, webcams, notes and arrange mode as on the page and in the
// desktop app. What the app and the display say to each other:
//
//   display -> app  {type: 'ready'}
//                   {type: 'want', inputs}      whether everybody's inputs are needed (ct_session_want_inputs)
//                   {type: 'touch', on}         the display takes touches now (arranging, its options, the lobby)
//                   {type: 'menu'}              a tap on the lobby's empty room: the app's menu, please
//   app -> display  ctHud.state(json)           the session's state (mobile/core ct_callbacks.state)
//                   ctHud.inputs(json)          everybody's inputs (ct_callbacks.inputs)
//                   ctHud.blob(hash, base64, checked)  a player's picture, or a skin's file the app has
//                                               checked (ct_skin_check): checked true
//                   ctHud.talking([slots]), ctHud.cam(slot, jpegBase64 | ''), ctHud.chat({slot, name, text})
//                   ctHud.chatOpen(bool), ctHud.away(bool)  the app's chat or menu is in front
//                   ctHud.live(bool)            this player is live: NOT IN STREAM on who asked to be left out
//                   ctHud.options(), ctHud.arrange(), ctHud.clear()
//                   ctHud.insets(l, t, r, b)    the app's controller on the screen: keep inside the middle
//                   ctHud.lobby(on, note)       "Just talk" (nobody shares a game): the lobby, as the app's and
//                                               the page's (lobby.js), while the state says talkOnly; off: the
//                                               plain view. `note` says how the menu opens (for a moment)
//                   ctHud.tv(on)                a TV's remote is all there is: no arranging (it drags)
//                   ctHud.back() -> bool        the remote's Back while the display takes touches: what it has
//                                               open closes (a question of the options, the options, arranging,
//                                               a big tile in the lobby); false when nothing was. In
//                                               Settings › Overlays only naming a preset or "Sure?"
//                   ctHud.focus()               the remote comes into the display: where it starts in it
//                   ctHud.emote(json)           somebody's emote, ours too: {slot, id, pack, index} (ct_callbacks.emote),
//                                               played with its sound unless ctHud.emoteSounds(false)
//                   ctHud.emoteWheel(json)      the controller's wheel while Create is held ({wheel: {...}}, ct_emote_pad)
//                   ctHud.react(json)           the app's menu asks to send one: the picker over the picture,
//                                               {owned, packId, soundsOn, holdName, controller}; closes by itself
//                   ctHud.companion({do: 'watch', on, pictures, owned})  a companion is connected (docs/companion.md):
//                                               what it shows of this display is told, the emotes of the packs `owned`
//                                               with it, their pictures while somebody looks at them
//                   ctHud.companion({do: 'press', press, what, with})  a press of it: "display", "overlay" with "hud:…"
//                   ctHud.pressSounds(on, volume)  the others' controller presses heard (presssounds.js), as the
//                                               app's Settings › Sound & Wi-Fi say: on, and how loud (0..100)
//                   ctHud.emotePack(base64)     a premium emote pack's file the app has fetched and checked
//                                               (ct_emote_pack_check), after an emotePackWanted or before
//                   ctHud.plates(text)          the looks server's list (every nameplate), after a plates
//                   ctHud.plateArt(base64)      a nameplate's pictures file the app has fetched and checked
//                                               (ct_plate_art_check), after a plateArtWanted
//                   ctHud.entrance(base64)      a premium entrance's file the app has fetched and checked
//                                               (ct_entrance_check), after an entranceWanted
//   display -> app  {type: 'companion', overlays, display, emotes}  after a watch, and when it changed
//                   {type: 'companion-picture', name, data}  an emote's picture, a data URL
//                   {type: 'companion-done', press, error}
//                   {type: 'emote', pack, index}   one chosen in the picker (ct_session_emote, ct_host_emote)
//                   {type: 'emotePack', pack}   the picker's or the wheel's pack chosen (kept by the app)
//                   {type: 'emoteSounds', on}   the picker's sound switch
//                   {type: 'pressPcm', rate, pcm}  while live: the others' presses as heard here, for the stream's mix
//                                               (CT_LIVE_PRESSES): interleaved stereo 16-bit little endian, base64
//                   {type: 'emoteGet', pack}    "Get it" on a pack not owned
//                   {type: 'emotePackWanted', pack}  a premium pack's pictures and sounds are needed: the app
//                                               fetches its file from the looks server (or has it) and
//                                               hands it over with ctHud.emotePack; nothing if it cannot
//                   {type: 'plates'}            a player's nameplate the display does not know: the app
//                                               fetches the looks server's list, ctHud.plates(text)
//                   {type: 'plateArtWanted', id, part}  what decorates a nameplate's ring (platesart.js): the
//                                               app fetches its file ("base" or "large"), checks it
//                                               (ct_plate_art_check) and hands it over with
//                                               ctHud.plateArt(base64); nothing if it cannot
//                   {type: 'entranceWanted', entrance}  a premium entrance's drawings and sound are needed:
//                                               the app hands it over with ctHud.entrance; nothing if it cannot

import { clipWords } from './clip/core.js';
import { Hud } from './hud.js';
import { DEFAULT_VOLUME as PRESS_VOLUME, PressSounds } from './presssounds.js';
import { EmotePicker, EmoteSounds } from './emotes.js';
import { addEmotePack, onEmotePacks, readEmotePackBody, setEmotePackSource } from './emotepacks.js';
import { addEntrance, readEntranceBody, setEntranceSource } from './entrancefiles.js';
import { inSettings } from './insettings.js';
import { Lobby } from './lobby.js';
import { OverlayOptions } from './options.js';
import { moveIn } from './padnav.js';
import { HUD_KEYS, HUD_PRESETS, PresetSettings } from './presets.js';
import { readSkinBody } from './skinrender.js';
import { turnTags } from './turns.js';
import * as P from './proto.js';
import { addPlates, nameplateOf } from './nameplates.js';
import { addCheckedPlateArt, setPlateArtSource } from './platesart.js';
import { EmotePictures, displayOverlays, displayPart, emotesPart, pressDisplay } from './companion/display.js';

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (window.CtNative) {
    window.CtNative.post(JSON.stringify(message));
  }
}

// The app fetches and checks the premium emote packs (the web view cannot check their signature)
setEmotePackSource((pack) => post({ type: 'emotePackWanted', pack }));
// ... and the nameplates' pictures (their signature too); the frames draw themselves again once they are here
setPlateArtSource((id, part) => post({ type: 'plateArtWanted', id, part }));
setEntranceSource((entrance) => post({ type: 'entranceWanted', entrance }));

/** 16-bit samples as base64, for the app (pressPcm). */
function base64Of(pcm) {
  const b = new Uint8Array(pcm.buffer, pcm.byteOffset, pcm.byteLength);
  let text = '';
  for (let i = 0; i < b.length; i += 0x8000) text += String.fromCharCode.apply(null, b.subarray(i, i + 0x8000));
  return btoa(text);
}

function bytes(base64) {
  const text = atob(base64 || '');
  const out = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
  return out;
}

const $ = (id) => document.getElementById(id);
const settings = new PresetSettings('hud', HUD_KEYS, HUD_PRESETS);
const hud = new Hud($('hud'), settings);
// Only the webcam of who is talking: on by itself on a small screen (a phone, the AYN Thor), once; what is set
// later stays (Settings › Overlays, the display's options)
try {
  if (!inSettings() && !localStorage.getItem('psrpt.hud.speakerFirst') && Math.min(window.innerWidth, window.innerHeight) < 500) {
    settings.set('cams_speaker', true);
  }
  if (!inSettings()) localStorage.setItem('psrpt.hud.speakerFirst', '1');
} catch (e) {
  // no storage: as it comes
}
const blobUrls = new Map(); // hash -> object URL of a player's picture
const skins = new Map(); // hash -> the skin, read (null while it is read)
const camUrls = new Map(); // slot -> object URL of the newest webcam picture
let last = null; // the newest state
let lastKey = '';
let touching = false;
/** Just talk: the lobby fills the screen and takes touches (a tile big, the layout, the menu). */
const lobby = new Lobby(document.getElementById('lobby'));
let lobbyOn = true;
let lobbyNote = 'No game is shared · tap the room for the menu';

// Emotes: their sounds here (the app's setting says whether), and the picker the app's menu opens
const emoteSounds = new EmoteSounds();
// The others' controller presses (presssounds.js) in a sound of the display's own; the app says on and how loud
const presses = new PressSounds();
let pressOn = true;
let pressVolume = PRESS_VOLUME;
// kept on this device (psrpt.emoteSounds): the picker's switch and Settings › Your style's are one
let emoteSoundsOn = emoteSounds.on;
hud.setEntranceSounds(emoteSoundsOn);
let reactState = { owned: ['free'], packId: 'free', soundsOn: emoteSoundsOn, holdName: 'Create', controller: false };
const reactSheet = document.createElement('div');
reactSheet.className = 'gpanel emote-sheet';
reactSheet.hidden = true;
const picker = new EmotePicker({
  // the app's own shop (docs/shop.md): More opens it on the emote packs
  onShop: (pack) => {
    post({ type: 'emoteShop', pack: pack || '' });
    closeReact();
  },
  onSend: (pack, index) => {
    post({ type: 'emote', pack, index });
    closeReact();
  },
  onPack: (pack) => {
    reactState.packId = pack;
    picker.update(reactState);
    post({ type: 'emotePack', pack });
  },
  onSounds: () => {
    reactState.soundsOn = !reactState.soundsOn;
    emoteSoundsOn = reactState.soundsOn;
    emoteSounds.on = emoteSoundsOn;
    hud.setEntranceSounds(emoteSoundsOn);
    picker.update(reactState);
    post({ type: 'emoteSounds', on: reactState.soundsOn });
  },
  onGet: (pack) => post({ type: 'emoteGet', pack }),
});
reactSheet.append(picker.el);
// A tap beside the picker closes it
const reactVeil = document.createElement('div');
reactVeil.className = 'emote-sheet-veil';
reactVeil.hidden = true;
reactVeil.addEventListener('pointerdown', () => closeReact());
document.querySelector('.stage').append(reactVeil, reactSheet);
function closeReact() {
  reactSheet.hidden = true;
  reactVeil.hidden = true;
  syncTouch();
}

function syncTouch() {
  const on = hud.editing || options.isOpen || lobby.shown || !reactSheet.hidden;
  if (on === touching) return;
  touching = on;
  post({ type: 'touch', on });
}

const options = new OverlayOptions($('options'), settings, {
  onArrange: () => {
    options.close();
    hud.setEditing(true);
  },
  onClose: () => syncTouch(),
});
// Settings › Overlays in the app (hud.html?in=settings): the options alone, as a page of Settings; the
// session's display reads what is set here from the same storage (PresetSettings, storage events)
if (inSettings()) {
  options.close = () => options.setMode('');
  options.show();
}
hud.skinOf = (player) => (player && player.skinKey ? skins.get(player.skinKey) || null : null);
hud.onWantChange = () => post({ type: 'want', inputs: !!hud.wantPads });
hud.onEditingChange = () => syncTouch();

// The companion: a phone or a tablet beside this one shows and switches what is on the picture here
const beside = { on: false, owned: ['free'], sent: '' };
const emotePictures = new EmotePictures((name, data) => post({ type: 'companion-picture', name, data }));
function tellCompanion() {
  if (!beside.on) return;
  const now = { type: 'companion', overlays: displayOverlays(settings), display: displayPart(settings), emotes: emotesPart(beside.owned) };
  const text = JSON.stringify(now);
  if (text === beside.sent) return;
  beside.sent = text;
  post(now);
}
settings.onChange = () => {
  hud.settingsChanged();
  tellCompanion();
};
settings.onPresetsChange = settings.onChange;
// A pack that came names its emotes
onEmotePacks(() => tellCompanion());

const MODES = { together: P.MIX_TOGETHER, turns: P.MIX_LAST_ACTIVE, host: P.MIX_HOST_ONLY, each: P.MIX_EACH_OWN };
const POLICIES = { pickup: P.TURN_PICK_UP, host: P.TURN_HOST_PICKS, turns: P.TURN_TURNS };

/** A player of the app's state as the display has them (as the page's playersNow() makes them). */
function playerOf(p, s) {
  const mode = MODES[s.mode] ?? P.MIX_TOGETHER;
  const look = p.look || { kind: 0 };
  let lookPart = { look: '', lookColour: '', lookColourDs4: '', lookColourXb: '', skinKey: '' };
  if (look.kind === P.LOOK_COLOUR || look.kind === P.LOOK_COLOURS) {
    lookPart = { look: 'colour', lookColour: look.colour || '', lookColourDs4: look.colourDs4 || '', lookColourXb: look.colourXb || '', skinKey: '' };
  } else if (look.kind === P.LOOK_SKIN && look.skin && skins.get(look.skin)) {
    lookPart = { look: 'skin', lookColour: '', lookColourDs4: '', lookColourXb: '', skinKey: look.skin };
  }
  return {
    slot: p.slot,
    name: p.name,
    you: p.slot === s.you,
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
    camera: (p.media & P.MEDIA_CAMERA) !== 0,
    // Streams the session live (the red LIVE); asks to be left out of everybody else's streams
    live: (p.media & P.MEDIA_LIVE) !== 0,
    noStreams: (p.media & P.MEDIA_NO_STREAMS) !== 0,
    battery: p.battery,
    controller: p.controller,
    live: (p.media & P.MEDIA_LIVE) !== 0,
    avatarUrl: p.avatar ? blobUrls.get(p.avatar) || '' : '',
    // Their nameplate round the picture and in the name, as the host checked it
    plate: typeof p.plate === 'string' ? p.plate : '',
    // The entrance they arrive in, as the host checked it ('' for Pop in)
    entrance: typeof p.entrance === 'string' ? p.entrance : '',
    ...lookPart,
  };
}

/** Taking turns' tags, from the app's state as the page's turns.js reads its own. */
function turnsOf(s) {
  const c = s.control;
  if (!c) return null;
  const state = {
    mixMode: MODES[s.mode] ?? P.MIX_TOGETHER,
    receivedMs: s.receivedMs,
    control: {
      has: true,
      policy: POLICIES[c.policy] ?? P.TURN_PICK_UP,
      holder: c.holder < 0 ? P.NO_SLOT : c.holder,
      next: c.next < 0 ? P.NO_SLOT : c.next,
      turnMs: c.turnMs,
      leftMs: c.leftMs,
      paused: !!c.paused,
    },
  };
  return turnTags(state, performance.now());
}

/** Asked once: a look's own nameplate in the session the page does not know yet (the app fetches the list). */
let platesAsked = false;

function show() {
  if (!last) return;
  const s = last;
  if (!platesAsked && (s.players || []).some((p) => typeof p.plate === 'string' && p.plate && !nameplateOf(p.plate))) {
    platesAsked = true;
    post({ type: 'plates' });
  }
  const players = (s.players || []).map((p) => playerOf(p, s));
  const mode = MODES[s.mode] ?? P.MIX_TOGETHER;
  const exclusive = mode === P.MIX_LAST_ACTIVE || mode === P.MIX_HOST_ONLY;
  const consoleShape = s.source === P.SOURCE_CONSOLE ? (s.ps5 ? 'ds' : 'ds4') : '';
  const key = JSON.stringify([players, exclusive, consoleShape]);
  if (key !== lastKey) {
    lastKey = key;
    hud.setPlayers(players, exclusive, consoleShape);
    const host = players.find((p) => p.host);
    lobby.setHost(host ? host.name : '');
    lobby.setPlayers(players, s.you);
  }
  hud.setTurns(turnsOf(s));
  showLobby();
}

/** The lobby while nobody shares a game, and the display's players and webcams under it (they are in the lobby). */
function showLobby() {
  const on = !!(last && last.talkOnly) && lobbyOn;
  lobby.show(on, lobbyNote);
  hud.root.classList.toggle('under-lobby', on);
  syncTouch();
}

// A tap on the room itself, not on somebody or the layout's switch: the app's menu
document.getElementById('lobby').addEventListener('click', (e) => {
  if (e.target.closest('.plobby-tile, .plobby-switch, button')) return;
  post({ type: 'menu' });
});

/** A TV's remote: arranging is not offered (it drags with a finger). */
let tv = false;

/** What takes the remote's arrows now: the options, the arrange bar, the lobby; null: nothing of the display's. */
function remoteScope() {
  if (!reactSheet.hidden) return reactSheet;
  if (options.isOpen) return $('options');
  if (hud.editing) return hud.root;
  if (lobby.shown) return $('lobby');
  return null;
}

// A TV's remote, while the display takes touches (the app gives it the keys then): the arrows from one control
// to the nearest, as the app's own pages; OK presses (the web view's own), Back is ctHud.back(). Not inside a
// text field (its cursor) or on a slider (its value).
window.addEventListener('keydown', (e) => {
  const dirs = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' };
  const dir = dirs[e.key];
  if (!dir || e.defaultPrevented) return;
  const a = document.activeElement;
  const sideways = dir === 'left' || dir === 'right';
  if (a && a.tagName === 'INPUT' && (a.type === 'text' || a.type === 'range') && sideways) return;
  if (a && a.tagName === 'SELECT' && !sideways) return;
  const scope = remoteScope();
  // The lobby moves through its tiles itself (lobby.js)
  if (!scope || scope === $('lobby')) return;
  if (moveIn(scope, dir)) e.preventDefault();
});

// The turn's clock runs between states
setInterval(() => {
  if (last && last.control) hud.setTurns(turnsOf(last));
}, 250);

// As large as the screen lets it be: full size from 550 px on its shorter side (a TV, a tablet), 75 % on a phone
// held sideways, 70 % on the AYN Thor's top screen, never smaller; the sizes set while arranging multiply this
function fitToScreen() {
  hud.fit = Math.max(0.7, Math.min(1, Math.min(window.innerWidth, window.innerHeight) / 550));
  // The chat's notes and the joins and leaves at the top, in the same size as the rest
  hud.notes.style.zoom = String(hud.fit);
  hud.toasts.style.zoom = String(hud.fit);
  hud.layout();
}
fitToScreen();
window.addEventListener('resize', fitToScreen);

window.ctHud = {
  companion(json) {
    const w = typeof json === 'string' ? JSON.parse(json) : json;
    if (w.do === 'press') {
      const error = pressDisplay(settings, w.what, w.with);
      tellCompanion();
      post({ type: 'companion-done', press: w.press, error });
      return;
    }
    beside.on = !!w.on;
    beside.owned = Array.isArray(w.owned) && w.owned.length ? w.owned : ['free'];
    beside.sent = '';
    emotePictures.look(beside.on && !!w.pictures, beside.owned);
    tellCompanion();
  },
  /** What Settings › Overlays set meanwhile (the storage event is the page's own way; this, the app's) */
  reload: () => settings.reload(),
  /** The looks server's list (its text), fetched by the app ({type: 'plates'}): the looks' own nameplates. */
  plates(text) {
    try {
      const a = JSON.parse(text);
      if (addPlates(a && a.plates)) hud.rebuild();
    } catch (e) {
      // none, then
    }
  },
  state(json) {
    try {
      last = typeof json === 'string' ? JSON.parse(json) : json;
    } catch (e) {
      return;
    }
    last.receivedMs = performance.now();
    show();
  },
  inputs(json) {
    let inputs;
    try {
      inputs = typeof json === 'string' ? JSON.parse(json) : json;
    } catch (e) {
      return;
    }
    const states = { combined: inputs.combined };
    for (const p of inputs.players || []) states[String(p.slot)] = p;
    hud.setPadStates(states);
    // The others' presses heard with the picture of them, from where each controller is drawn; ours stay silent
    presses.configure({ on: pressOn && hud.wantPads, volume: pressVolume });
    presses.look(states, hud.players, last ? last.you : -1, (slot) => hud.padPlace(slot));
  },
  pressSounds(on, volume) {
    pressOn = !!on;
    const v = Number(volume);
    pressVolume = Number.isFinite(v) ? Math.max(0, Math.min(100, Math.round(v))) : PRESS_VOLUME;
    presses.configure({ on: pressOn && hud.wantPads, volume: pressVolume });
  },
  blob(hash, base64, checked) {
    if (!hash || !base64) return;
    const data = bytes(base64);
    if (checked) {
      // A skin's file, checked by the app (signature and form): drawn once it is read
      if (skins.has(hash)) return;
      skins.set(hash, null);
      readSkinBody(data).then((read) => {
        if (!read.skin) {
          skins.delete(hash);
          return;
        }
        skins.set(hash, read.skin);
        lastKey = '';
        show();
      });
      return;
    }
    if (!blobUrls.has(hash)) blobUrls.set(hash, URL.createObjectURL(new Blob([data])));
    lastKey = '';
    show();
  },
  talking(slots) {
    hud.setTalking(new Set(slots || []));
    lobby.setTalking(new Set(slots || []));
  },
  cam(slot, base64) {
    const old = camUrls.get(slot);
    if (!base64) {
      camUrls.delete(slot);
      hud.setCamFrame(slot, '');
      lobby.setCamFrame(slot, '');
    } else {
      const url = URL.createObjectURL(new Blob([bytes(base64)], { type: 'image/jpeg' }));
      camUrls.set(slot, url);
      hud.setCamFrame(slot, url);
      lobby.setCamFrame(slot, url);
    }
    // The picture before is shown no more once the new one is drawn
    if (old) setTimeout(() => URL.revokeObjectURL(old), 1000);
  },
  chat(message) {
    const m = typeof message === 'string' ? JSON.parse(message) : message;
    hud.chatMessage({ slot: m.slot, name: m.name || '', text: m.text || '', embed: m.embed || null });
  },
  chatOpen(open) {
    hud.chatOpen = !!open;
  },
  /**
   * The app's controller on the screen is shown: the display keeps its corners, beside the controller's
   * shoulder buttons (CSS pixels from each edge: the players right of L1 and L2, the webcams left of R1
   * and R2); all 0: the whole picture again. The display lays itself out anew when its area changes (Hud's
   * ResizeObserver).
   */
  insets(left, top, right, bottom, padRight = 0, padTop = 0) {
    const root = $('hud');
    const s = root.style;
    s.left = `${Math.max(0, left | 0)}px`;
    s.top = `${Math.max(0, top | 0)}px`;
    s.right = `${Math.max(0, right | 0)}px`;
    s.bottom = `${Math.max(0, bottom | 0)}px`;
    const on = left > 0 || top > 0 || right > 0 || bottom > 0;
    // The notes go between the sticks (bottom centre), the controllers step aside (Hud.layout)
    root.classList.toggle('touch-inset', on);
    hud.touchMode = on;
    // The D-pad, in the display's own place: what is at the left and reaches down to it goes beside it
    hud.dpad = on && padRight > 0 ? { right: padRight - left, top: padTop - top } : null;
    hud.layout();
  },
  away(on) {
    hud.root.classList.toggle('away', !!on);
  },
  /** This player is live now: who asked to be left out of streams says NOT IN STREAM. */
  live(on) {
    // Live: the stream hears the others' presses as they are heard here (the app's CT_LIVE_PRESSES)
    presses.setTap(on ? (pcm, rate) => post({ type: 'pressPcm', rate, pcm: base64Of(pcm) }) : null);
    if (hud.meLive === !!on) return;
    hud.meLive = !!on;
    hud.settingsChanged();
  },
  options() {
    if (hud.editing) hud.setEditing(false);
    options.show();
    syncTouch();
  },
  arrange() {
    if (tv) return;
    options.close();
    hud.setEditing(true);
  },
  tv(on) {
    tv = !!on;
    options.setArrangeAllowed(!tv);
    if (tv && hud.editing) hud.setEditing(false);
  },
  back() {
    let done = false;
    // Settings › Overlays: the options are the page itself and stay; only what is open in them closes (naming a
    // preset, the Defaults button's "Sure?"), else false and Settings' own Back goes on
    if (inSettings()) {
      if (options.mode) {
        options.setMode('');
        options.presets.focus({ preventScroll: true });
        done = true;
      } else if (options.sureTimer) {
        options.unsure();
        done = true;
      }
      return done;
    }
    if (!reactSheet.hidden) {
      closeReact();
      done = true;
    } else if (options.isOpen) {
      if (options.mode) options.setMode('');
      else options.close();
      done = true;
    } else if (hud.editing) {
      hud.setEditing(false);
      done = true;
    } else if (lobby.shown) {
      done = lobby.back();
    }
    syncTouch();
    return done;
  },
  focus() {
    const scope = remoteScope();
    if (!scope) return;
    if (scope.contains(document.activeElement) && document.activeElement !== scope) return;
    if (scope === $('lobby')) {
      const start = lobby.startFocus();
      if (start) start.focus({ preventScroll: true });
      return;
    }
    // The options' close button first (as they open), else the first control in it
    const first = scope.querySelector('.gpanel-close, button, input, select, [tabindex]');
    if (first) first.focus({ preventScroll: true });
  },
  emote(json) {
    const e = typeof json === 'string' ? JSON.parse(json) : json;
    // Somebody else saved a clip (ct_callbacks.emote too): everybody knows
    if (e.clip) {
      const who = hud.players.find((p) => p.slot === e.clip.slot);
      hud.toast(`${who && who.name ? who.name : 'Somebody'} saved a clip of the last ${clipWords(e.clip.seconds)}`, true);
      return;
    }
    const known = hud.emote(e);
    if (known && emoteSoundsOn) emoteSounds.play(e.pack, known.emote.id);
  },
  emoteWheel(json) {
    const w = typeof json === 'string' ? JSON.parse(json) : json;
    const wheel = w.wheel || w;
    hud.setEmoteWheel({ ...wheel, litAt: performance.now() - (wheel.litAgo || 0), holdName: reactState.holdName,
      padKind: reactState.holdName === 'View' ? 'xbox' : 'ps' });
  },
  emoteSounds(on) {
    emoteSoundsOn = !!on;
    hud.setEntranceSounds(emoteSoundsOn);
    reactState.soundsOn = emoteSoundsOn;
  },
  emotePack(base64) {
    if (!base64) return;
    readEmotePackBody(bytes(base64)).then((read) => {
      if (read.pack) addEmotePack(read.pack);
    });
  },
  /** A nameplate's pictures file the app has fetched and checked (ct_plate_art_check), after a plateArtWanted. */
  plateArt(base64) {
    if (base64) addCheckedPlateArt(base64).catch(() => {});
  },
  entrance(base64) {
    if (!base64) return;
    readEntranceBody(bytes(base64)).then((read) => {
      if (read.entrance) addEntrance(read.entrance);
    });
  },
  react(json) {
    const s = typeof json === 'string' ? JSON.parse(json) : json;
    reactState = { ...reactState, ...s };
    emoteSoundsOn = reactState.soundsOn !== false;
    hud.setEntranceSounds(emoteSoundsOn);
    picker.update(reactState);
    reactSheet.hidden = false;
    reactVeil.hidden = false;
    syncTouch();
  },
  lobby(on, note) {
    lobbyOn = !!on;
    if (note) lobbyNote = note;
    showLobby();
  },
  clear() {
    last = null;
    showLobby();
    lastKey = '';
    for (const url of blobUrls.values()) URL.revokeObjectURL(url);
    for (const url of camUrls.values()) URL.revokeObjectURL(url);
    blobUrls.clear();
    camUrls.clear();
    skins.clear();
    options.close();
    closeReact();
    hud.clear();
    presses.forget();
  },
};

post({ type: 'ready' });
post({ type: 'want', inputs: !!hud.wantPads });
