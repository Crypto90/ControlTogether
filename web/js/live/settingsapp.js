// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The settings of going live in the phone, tablet and TV apps (livesettings.html): the desktop app's
// six pages, Live streaming, Twitch, Stream scenes, Alerts, Twitch elements and Viewer actions
// (gui/src/qml/settings/StreamingPage.qml, TwitchPage.qml, ScenesPage.qml, AlertsPage.qml,
// TwitchElementsPage.qml, ViewerActionsPage.qml), with their titles, explaining lines and options,
// in the app's own pieces (js/setparts.js). The app keeps the settings and the secrets; the Twitch
// login is made here. A Test shows the alert in a preview, drawn by the desktop's own OBS page, and
// is heard here; the Twitch elements are arranged by dragging them on a 16:9 picture. What the app
// and this page say to each other: js/live/bridge.js. #<page> in the address opens that page.

import { http, on, pick, post } from './bridge.js';
import { LiveSettings } from './store.js';
import { KIND_NAMES, LiveAlerts } from './alerts.js';
import { readPlaces } from './places.js';
import { ELEMENTS, TwitchElements } from './elements.js';
import { EVENT_NAMES, TwitchClient } from './twitch.js';
import { INPUTS, TRIGGERS, ViewerActions } from './actions.js';
import { chosenLook } from './lookpacks.js';
import { LookStore, localRedeemed } from './lookstore.js';
import { lookGroup as makeLookGroup } from './lookcards.js';
import { SetStage } from './setstage.js';
import { el, button } from '../dom.js';
import { group, pill, row, segmented, slider, toggle } from '../setparts.js';
import { moveIn } from '../padnav.js';
import '../insettings.js';

const settings = new LiveSettings();
const values = settings.get;
const set = settings.set;
let status = { state: 'off' };
let ready = false;

const QUALITIES = [['720p30', '720p, 30 frames a second', 3000], ['720p60', '720p, 60 frames a second', 4500],
  ['1080p30', '1080p, 30 frames a second', 4500], ['1080p60', '1080p, 60 frames a second', 6000]];
const defaultKbps = () => (QUALITIES.find((q) => q[0] === values('live/quality')) || QUALITIES[0])[2];
const custom = () => values('live/service') === 'custom';
const isLive = () => ['connecting', 'live', 'reconnecting'].includes(status.state);

/** What changes on the page: each part says how it shows the settings now. */
let refreshers = [];
const bind = (fn) => {
  refreshers.push(fn);
  fn();
};
function refresh() {
  for (const fn of refreshers) {
    try { fn(); } catch (e) { console.error('live settings:', e && e.message); }
  }
}

function textField(name, value, placeholder, onDone, type = 'text') {
  const input = el('input', 'live-field');
  input.type = type;
  input.value = value || '';
  input.placeholder = placeholder || '';
  input.setAttribute('aria-label', name);
  input.autocomplete = 'off';
  input.spellcheck = false;
  input.addEventListener('change', () => onDone(input.value));
  input.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') input.blur();
  });
  return input;
}

function numberField(name, value, onDone) {
  const input = textField(name, String(value), '', (v) => {
    const n = parseInt(v, 10);
    if (Number.isFinite(n) && n >= 1) onDone(n);
  }, 'number');
  input.min = '1';
  input.inputMode = 'numeric';
  input.classList.add('number');
  return input;
}

function choice(name, options, chosen, onChoose) {
  const s = el('select', 'live-select');
  s.setAttribute('aria-label', name);
  for (const [value, label] of options) {
    const o = el('option', '', label);
    o.value = value;
    s.append(o);
  }
  s.value = chosen;
  s.addEventListener('change', () => onChoose(s.value));
  return s;
}

function badge(text, tone) {
  return el('span', `badge${tone ? ` dot ${tone}` : ''}`, text);
}

/** A switch bound to a setting. */
function switchOf(key, name, after) {
  const t = toggle(name, !!values(key), (on) => {
    set(key, on);
    if (after) after(on);
  });
  bind(() => { t.checked = !!values(key); });
  return t;
}

/** A slider bound to a setting, with the number beside it. */
function sliderOf(key, name, o, after) {
  const s = slider(name, Object.assign({ value: Number(values(key)) || 0 }, o), (v) => set(key, v));
  bind(() => {
    const input = s.querySelector('input');
    if (document.activeElement !== input) s.set(Number(values(key)) || 0);
  });
  if (after) s.querySelector('input').addEventListener('change', after);
  return s;
}

const percent = (v) => `${Math.round(v)} %`;

// ------------------------------------------------------------------ Twitch, for the pages that need it

const tokenWaiters = [];
on('twitchToken', (t) => {
  for (const resolve of tokenWaiters.splice(0)) resolve(t || null);
});
const twitch = new TwitchClient({
  http, values, set, events: true,
  loadTokens: () => new Promise((resolve) => {
    tokenWaiters.push(resolve);
    post({ type: 'secret-get', name: 'twitch' });
  }),
  saveTokens: (t) => post({ type: 'secret', name: 'twitch', value: t ? JSON.stringify(t) : '' }),
  onChange: () => refresh(),
});
const loggedIn = () => twitch.state === 'logged_in';

const actions = new ViewerActions({
  values, set,
  helix: (method, path, body) => twitch.helix(method, path, body),
  userId: () => twitch.userId,
  loggedIn,
  hasGame: () => !!status.inSession,
  press: (pad, ms) => post(Object.assign({ type: 'viewer', ms }, pad)),
  onChange: () => refresh(),
});

// ------------------------------------------------------------------ previews: the alerts and the Twitch elements

const previews = { alerts: null, twitch: null };
const hubListeners = { alerts: new Set() };
const alerts = new LiveAlerts({
  values,
  onPage: () => { for (const fn of hubListeners.alerts) fn('alert', JSON.stringify(alerts.page())); },
  onSound: (s) => post({ type: 'sound', src: s.src, volume: s.volume, here: true, stream: false }),
});
const elements = new TwitchElements({ values, set, look: () => hudStyle() });

// ------------------------------------------------------------------ the looks (js/live/lookstore.js)

const looks = new LookStore({ values, set, onChange: () => { if (ready) refresh(); } });

/** The look in use for the alerts' previews: its style, sounds and font; the app's own while it is locked. */
function lookForAlerts() {
  const l = chosenLook(values, localRedeemed()).look;
  return l ? { id: l.id, name: l.name, style: l.alertStyle, sounds: l.alertSounds || {}, font: l.font || '' } : null;
}
let alertsLookKey = '';
function alertsLook() {
  const l = lookForAlerts();
  const key = l ? `${l.id}:${l.version}:${JSON.stringify((values('scenes/installed_looks') || {})[l.id] || {}).length}` : '';
  if (key === alertsLookKey) return;
  alertsLookKey = key;
  alerts.setLook(l);
}

function hudStyle() {
  try {
    const v = JSON.parse(localStorage.getItem('psrpt.hud.values') || '{}');
    return v.style || 'transparent';
  } catch (e) {
    return 'transparent';
  }
}

window.ctLiveObs = {
  data(kind) {
    if (kind === 'alerts') return JSON.stringify(alerts.page());
    if (kind === 'twitch') return JSON.stringify(elements.page());
    return null;
  },
  subscribe(kind, fn) { if (hubListeners[kind]) hubListeners[kind].add(fn); },
  unsubscribe(kind, fn) { if (hubListeners[kind]) hubListeners[kind].delete(fn); },
  layout(query) {
    for (const part of query.split('&')) {
      const [k, v] = part.split('=');
      const m = /^tw_([a-z_]+_[xy])$/.exec(decodeURIComponent(k || ''));
      if (m) elements.setPlace(m[1], Number(v));
    }
  },
  frameReady() {},
};

function pushTwitchPreview() {
  const f = previews.twitch;
  const w = f && f.contentWindow;
  if (w && typeof w.psrptTwitch === 'function') w.psrptTwitch(elements.page());
}

function testAlert(kind) {
  alerts.test(kind);
  post({ type: 'alert-test', kind });
}

// ------------------------------------------------------------------ Live streaming

function streamingPage() {
  const where = [];
  const service = segmented('Service', ['Twitch', 'Other service'], custom() ? 1 : 0, (i) => set('live/service', i === 1 ? 'custom' : 'twitch'));
  const serviceRow = row({ title: 'Service', controls: [service] });
  bind(() => {
    service.set(custom() ? 1 : 0);
    serviceRow.setSubtitle(custom() ? 'Any service that takes RTMP or RTMPS: YouTube, Kick, your own server.'
      : 'Twitch picks its nearest server, and the stream goes there encrypted (RTMPS).');
  });
  where.push(serviceRow);
  const server = textField('Server address', values('live/server'), 'rtmps://…', (v) => set('live/server', v.trim()));
  const serverRow = row({ title: 'Server address', subtitle: 'As your service shows it, starting with rtmp:// or rtmps://.', controls: [server] });
  bind(() => {
    serverRow.hidden = !custom();
    if (document.activeElement !== server) server.value = values('live/server') || '';
  });
  where.push(serverRow);
  const keyName = () => (custom() ? 'stream-key-custom' : 'stream-key-twitch');
  const saved = () => !!values(`live/${keyName()}_saved`);
  const keyBadge = badge('', '');
  const remove = pill('ghost', 'Remove', '', () => post({ type: 'secret', name: keyName(), value: '' }));
  const openTwitch = pill('ghost', 'Open Twitch', '', () => post({ type: 'open', url: 'https://dashboard.twitch.tv/settings/stream' }));
  const key = textField('Stream key', '', '', () => {}, 'password');
  const save = pill('primary', 'Save', '', () => {
    const k = key.value.trim();
    if (!k) return;
    post({ type: 'secret', name: keyName(), value: k });
    key.value = '';
  });
  const keyRow = row({ title: 'Stream key', controls: [keyBadge, remove, openTwitch, key, save] });
  bind(() => {
    const where2 = status.keyStore ? `Kept in ${status.keyStore}, never in the settings file.`
      : 'This device has no password store the app can use: the key is kept until the app quits.';
    keyRow.setSubtitle(custom() ? `If your service gives you one; else leave it empty. ${where2}`
      : `On Twitch: Creator Dashboard → Settings → Stream. ${where2}`);
    keyBadge.textContent = saved() ? 'Saved' : 'Not saved yet';
    keyBadge.className = `badge dot ${saved() ? 'good' : 'wait'}`;
    remove.hidden = !saved();
    openTwitch.hidden = custom();
    key.placeholder = saved() ? 'Paste a new key to replace it' : 'Paste your stream key';
  });
  where.push(keyRow);

  const quality = choice('Picture', QUALITIES.map((q) => [q[0], q[1]]), values('live/quality'), (v) => set('live/quality', v));
  bind(() => { quality.value = values('live/quality'); });
  const kbps = slider('Bitrate', { min: 1000, max: 9000, step: 250, width: 190, valueWidth: 86, value: defaultKbps(),
    format: (v) => `${Math.round(v)} kbit/s` }, (v) => set('live/video_kbps', Math.round(v)));
  const byDefault = button('live-link', 'Default', () => set('live/video_kbps', 0));
  const kbpsRow = row({ title: 'Bitrate', controls: [kbps, byDefault] });
  bind(() => {
    const own = (Number(values('live/video_kbps')) || 0) > 0;
    if (document.activeElement !== kbps.querySelector('input')) kbps.set(own ? Number(values('live/video_kbps')) : defaultKbps());
    byDefault.hidden = !own;
    kbpsRow.setSubtitle(own ? `Your own choice. What Twitch recommends for this picture: ${defaultKbps()} kbit/s.`
      : 'What Twitch recommends for this picture. Keep it well below your upload speed.');
  });
  const qualityGroup = group('Quality', [
    row({ title: 'Picture', subtitle: '720p at 30 frames a second suits most uploads; 1080p and 60 frames need more.', controls: [quality] }),
    kbpsRow,
  ]);
  qualityGroup.append(el('p', 'set-note live-note', 'Changes here apply the next time you go live.'));

  const voicesVolume = row({ title: 'Their volume in the stream', sub: true,
    controls: [sliderOf('live/voices_level', 'Their volume in the stream', { min: 0, max: 200, step: 5, format: percent })] });
  const micVolume = row({ title: 'My volume in the stream', sub: true,
    controls: [sliderOf('live/mic_level', 'My volume in the stream', { min: 0, max: 200, step: 5, format: percent })] });
  bind(() => {
    voicesVolume.setEnabled(!!values('live/voices'));
    micVolume.setEnabled(!!values('live/own_mic'));
  });
  const inStream = group('In the stream', [
    row({ title: 'The display on the game picture', subtitle: 'Players, webcams and controllers, as arranged under Overlays.',
      switch: switchOf('live/overlays', 'The display on the game picture') }),
    row({ title: 'Game sound', subtitle: 'Whatever the volume on this device.',
      controls: [sliderOf('live/game_level', 'Game sound', { min: 0, max: 200, step: 5, format: percent })] }),
    row({ title: "The others' voices", subtitle: 'As you hear them in the voice chat.', switch: switchOf('live/voices', "The others' voices") }),
    voicesVolume,
    row({ title: 'My microphone', subtitle: 'What the others hear of you. Muted is muted in the stream too.',
      switch: switchOf('live/own_mic', 'My microphone') }),
    micVolume,
  ]);
  inStream.append(el('p', 'set-note live-note', 'The stream never shows the stream menu, the chat or invites. Players who asked to be left out of streams are not heard, and appear without name, picture or webcam.'));

  const stop = pill('danger', 'Stop live', '', () => post({ type: 'stoplive' }));
  const go = pill('primary', 'Go live', '', () => post({ type: 'golive' }));
  const nowRow = row({ title: '', controls: [go, stop] });
  const nowGroup = group('Right now', [nowRow]);
  bind(() => {
    const s = status;
    nowGroup.hidden = !(isLive() || s.state === 'failed' || s.inSession);
    const shownServer = custom() ? String(s.server || values('live/server') || '').replace(/^rtmps?:\/\//, '').split('/')[0] : 'Twitch';
    nowRow.title_.textContent = s.state === 'live' ? `Live on ${shownServer}` : s.state === 'failed' ? 'Not live'
      : isLive() ? 'Going live…' : 'Not live';
    if (s.state === 'failed') nowRow.setSubtitle(s.error || '');
    else if (isLive()) {
      const parts = [];
      if (s.encoder) parts.push(`Encoder: ${s.encoder}`);
      parts.push(`${s.kbps || 0} kbit/s out`);
      parts.push(`${s.dropped || 0} pictures left out`);
      if (s.reconnects > 0) parts.push(s.reconnects === 1 ? 'connected again once' : `connected again ${s.reconnects} times`);
      nowRow.setSubtitle(parts.join(' · '));
    } else nowRow.setSubtitle('');
    stop.hidden = !isLive();
    go.hidden = isLive() || !s.inSession;
  });

  return {
    title: 'Live streaming',
    text: 'Stream what you see and hear to Twitch, straight from this device, without OBS. Host and guests each go live on their own; everybody in the session sees who is live.',
    parts: [group('Where to', where), qualityGroup, inStream, nowGroup],
  };
}

// ------------------------------------------------------------------ Twitch

function twitchPage() {
  const logIn = pill('primary', 'Log in with Twitch', '', () => twitch.logIn());
  const outRow = row({ title: 'Not logged in', controls: [logIn] });
  const code = el('div', 'live-code', '');
  const codeRow = row({ title: 'Confirm this code on Twitch',
    subtitle: 'Open twitch.tv/activate, check that it shows this code, and allow the app. This page goes on by itself.',
    controls: [code,
      pill('primary', 'Open Twitch', '', () => post({ type: 'open', url: twitch.verifyUrl || 'https://www.twitch.tv/activate' })),
      pill('ghost', 'Copy code', '', () => { if (navigator.clipboard) navigator.clipboard.writeText(twitch.userCode).catch(() => {}); }),
      pill('ghost', 'Cancel', '', () => twitch.cancelLogIn())] });
  const inRow = row({ title: '', subtitle: 'The app may read what happens on your channel and its chat, and make and complete its own channel point rewards. It never writes in the chat.',
    controls: [pill('ghost', 'Log out', '', () => twitch.logOut())] });
  bind(() => {
    const s = twitch.state;
    outRow.hidden = s !== 'logged_out';
    codeRow.hidden = s !== 'code';
    inRow.hidden = s !== 'logged_in';
    outRow.setSubtitle(twitch.error || `You confirm a code on twitch.tv: the app never sees your password. The login is kept in ${status.keyStore || "this device's memory until the app quits"}.`);
    code.textContent = twitch.userCode;
    inRow.title_.textContent = `Logged in as ${twitch.login}`;
  });
  const eventsBadge = badge('', '');
  const eventsRow = row({ title: '', controls: [eventsBadge] });
  const subsBox = el('div', 'live-subs');
  bind(() => {
    const e = twitch.events;
    eventsRow.title_.textContent = e === 'on' ? 'Receiving events' : e === 'connecting' ? 'Connecting to Twitch…'
      : e === 'error' ? 'Connection lost, trying again' : 'Not connected';
    eventsRow.setSubtitle(twitch.channelLive ? 'Your channel is live on Twitch right now.' : '');
    eventsBadge.textContent = e === 'on' ? 'Connected' : 'Waiting';
    eventsBadge.className = `badge dot ${e === 'on' ? 'good' : 'wait'}`;
    subsBox.replaceChildren(...twitch.subs.map((s) => row({ sub: true, title: EVENT_NAMES[s.type] || s.type, subtitle: s.ok ? '' : s.problem,
      controls: [badge(s.ok ? 'On' : 'Not available', s.ok ? 'good' : '')] })));
  });
  const events = group('Events from your channel', [eventsRow,
    row({ title: 'Show my stream in the room list', subtitle: 'While you are live, your public room says so, and people browsing the rooms can watch you on Twitch.',
      switch: switchOf('twitch/show_in_rooms', 'Show my stream in the room list') }), subsBox]);
  events.append(el('p', 'set-note live-note', 'Some events need an Affiliate or Partner channel (channel points, bits, subs, hype trains, polls, predictions, goals).'));
  return {
    title: 'Twitch',
    text: 'Log in with your Twitch channel to show alerts for follows, subs, bits, raids, channel points and more, in your stream. The app talks to Twitch directly.',
    parts: [group('Your account', [outRow, codeRow, inRow]), events],
  };
}

/** "Twitch is not connected", with a way to the Twitch page. */
function notConnected(text) {
  const r = row({ title: 'Twitch is not connected', subtitle: text, controls: [pill('ghost', 'Twitch', '', () => openPage('twitch'))] });
  bind(() => { r.hidden = loggedIn(); });
  return r;
}

// ------------------------------------------------------------------ Stream scenes

const MUSIC_NAMES = { starting: 'Starting soon', brb: 'Be right back', ending: 'Thanks for watching' };

function scenesPage() {
  const once = group('Filled in once', [
    row({ title: 'Your channel', subtitle: 'Shown as twitch.tv/… on Starting soon and Thanks for watching. Leave it empty to show none.',
      controls: [textField('Your channel', values('scenes/channel'), '', (v) => set('scenes/channel', v.trim()))] }),
    row({ title: 'Next stream', subtitle: 'On Thanks for watching, for example “Friday, 8 pm”. Leave it empty to show none.',
      controls: [textField('Next stream', values('scenes/next_stream'), 'Friday, 8 pm', (v) => set('scenes/next_stream', v.trim()))] }),
    row({ title: 'Countdown', subtitle: 'Starting soon counts down from here when you pick it.',
      controls: [sliderOf('scenes/countdown_minutes', 'Countdown', { min: 1, max: 30, step: 1, format: (v) => `${v} min` })] }),
    row({ title: 'Break', subtitle: 'Be right back says “back in about … min” from here.',
      controls: [sliderOf('scenes/break_minutes', 'Break', { min: 1, max: 30, step: 1, format: (v) => `${v} min` })] }),
  ]);

  // The look: the app's own, the installed packs, the project's looks and the look of the week
  const lookGroup = makeLookGroup({
    values, set, store: looks, bind,
    open: (url) => post({ type: 'open', url }),
    openSkins: () => post({ type: 'look-open-skins' }),
    // The shop for oneself, on the Controller skins page of the app (looksapp.js ctLooks.shop)
    openShop: (only, what) => post({ type: 'look-open-shop', only: only || '', what: what || '' }),
  });
  looks.refresh().then(() => looks.refreshStore());

  // The look in use on a stage, its whole set (the desktop's LookSetStage.qml)
  const stage = new SetStage({ look: () => chosenLook(values, localRedeemed()).look, skins: () => looks.skins,
    listed: (id) => looks.store().find((l) => l.id === id) || null });
  bind(() => stage.update());

  const brand = toggle('The app\'s name in the scenes', !!values('scenes/show_brand'), (on) => set('scenes/show_brand', on));
  const brandRow = row({ title: 'The app\'s name in the scenes', switch: brand });
  bind(() => {
    const supporter = !!values('live/supporter');
    brand.checked = !!values('scenes/show_brand') || !supporter;
    brand.disabled = !supporter;
    brandRow.setSubtitle(supporter ? 'ControlTogether and its icon in the corner of each scene. Thank you for your support: you may hide them.'
      : 'ControlTogether and its icon in the corner of each scene. With a supporter key you may hide them (Settings › Supporter).');
  });

  const whileStreaming = group('While you stream', [row({ title: 'Technical difficulties by itself',
    subtitle: 'While the app gets the console back after a lost connection, the stream shows Technical difficulties instead of a frozen picture.',
    switch: switchOf('scenes/auto_difficulties', 'Technical difficulties by itself') })]);

  const musicRows = [];
  for (const s of ['starting', 'brb', 'ending']) {
    const name = MUSIC_NAMES[s];
    musicRows.push(row({ title: name, switch: switchOf(`scenes/music_${s}_on`, `Music on ${name}`) }));
    const vol = row({ sub: true, title: 'Volume', controls: [sliderOf(`scenes/music_${s}_volume`, `Volume of the music of ${name}`,
      { min: 0, max: 100, step: 5, format: percent })] });
    const source = segmented(`Music on ${name}`, ['Built-in track', 'Your own music'], 0,
      (i) => set(`scenes/music_${s}_source`, i === 1 ? 'own' : 'builtin'));
    const sourceRow = row({ sub: true, title: 'Music', controls: [source] });
    const files = el('div', 'live-files');
    const shuffle = row({ sub: true, title: 'Shuffle', switch: switchOf(`scenes/music_${s}_shuffle`, `Shuffle the music of ${name}`) });
    const choose = pill('ghost', 'Choose files…', '', async () => {
      const f = await pick('music');
      if (!f || !f.ref) return;
      const list = (values(`scenes/music_${s}_files`) || []).slice();
      if (!list.includes(f.ref)) list.push(f.ref);
      set(`scenes/music_${s}_files`, list);
      set(`scenes/music_${s}_source`, 'own');
    });
    const chooseRow = row({ sub: true, title: '', subtitle: 'Only use music you are allowed to stream – Twitch may mute or flag copyrighted songs.', controls: [choose] });
    bind(() => {
      const on = !!values(`scenes/music_${s}_on`);
      const own = values(`scenes/music_${s}_source`) === 'own';
      source.set(own ? 1 : 0);
      sourceRow.setSubtitle(own ? 'Pick one or more files; they play in order and start over.' : 'Our own music, safe to stream.');
      for (const r of [vol, sourceRow, shuffle, chooseRow]) r.setEnabled(on);
      shuffle.hidden = !own;
      chooseRow.hidden = !own;
      const list = values(`scenes/music_${s}_files`) || [];
      files.hidden = !own || !list.length;
      files.replaceChildren(...list.map((ref, i) => row({ sub: true, title: String(ref).replace(/^own:/, ''),
        controls: [pill('ghost', 'Remove', '', () => {
          const next = list.slice();
          next.splice(i, 1);
          set(`scenes/music_${s}_files`, next);
        })] })));
    });
    musicRows.push(vol, sourceRow, files, shuffle, chooseRow);
  }
  const music = group('Music', [row({ title: 'Music', subtitle: 'Plays in your stream while the scene is on, fading in and out.' }), ...musicRows]);

  const TEXTS = [['starting_title', 'Starting soon'], ['starting_line', 'Starting soon, below', true], ['lobby_title', 'Lobby'],
    ['lobby_line', 'Lobby, below', true], ['brb_title', 'Be right back'], ['brb_line', 'Be right back, below', true],
    ['play_title', 'Play with us'], ['play_line', 'Play with us, below', true], ['difficulties_title', 'Technical difficulties'],
    ['difficulties_line', 'Technical difficulties, below', true], ['difficulties_footer', 'Technical difficulties, at the bottom', true],
    ['ending_title', 'Thanks for watching']];
  const texts = group('Texts', TEXTS.map(([key, title, sub]) => {
    const f = textField(title, values(`scenes/${key}`), '', (v) => set(`scenes/${key}`, v));
    f.classList.add('wide');
    bind(() => { if (document.activeElement !== f) f.value = values(`scenes/${key}`) || ''; });
    return row({ title, sub: !!sub, controls: [f] });
  }));
  texts.append(el('p', 'set-note live-note', '{game}, {host}, {me}, {players} and {channel} fill themselves in. A line whose name is not known is left out.'));
  return {
    title: 'Stream scenes',
    text: 'Pictures for your stream that are not the game: starting soon, a lobby with everybody\'s webcams, be right back, play with us, technical difficulties and thanks for watching. Pick one in the session\'s menu under Scenes; the app fills in the players, the game and the room.',
    parts: [once, stage.el, lookGroup, group('', [brandRow]), whileStreaming, music, texts],
  };
}

// ------------------------------------------------------------------ Alerts

function alertsPage() {
  const preview = el('div', 'live-preview');
  const frame = el('iframe', 'live-preview-frame');
  frame.title = 'Alerts';
  frame.tabIndex = -1;
  frame.src = 'livealerts.html';
  preview.append(frame);
  previews.alerts = frame;
  const blocked = textField('Hidden words', values('alerts/blocked'), 'word, another word', (v) => set('alerts/blocked', v));
  const dressed = row({ title: '' });
  bind(() => {
    const st = alerts.style || {};
    dressed.hidden = !st.look;
    dressed.title_.textContent = `Dressed by “${st.lookName || ''}”`;
    dressed.setSubtitle(st.skin && st.skin.on ? 'The look of your stream scenes gives the alerts its card, type, icons and how they come and go, here and in OBS.'
      : 'The look of your stream scenes gives the alerts its colours, here and in OBS.');
  });
  // Which picture of the stream an alert shows on: asked once a place takes the upright one (AlertsPage.qml)
  const PICTURES = [['wide', 'Wide'], ['upright', 'Upright'], ['both', 'Both']];
  const pictureNames = PICTURES.map((p) => p[1]);
  const twoPictures = () => readPlaces(values).some((p) => p.shape === 'upright');
  const pictureOf = (id) => Math.max(0, PICTURES.findIndex((p) => p[0] === values(`alerts/${id}_where`)));
  const allPictures = segmented('Which picture alerts show on', pictureNames, 0, (i) => {
    for (const k of KIND_NAMES) set(`alerts/${k.id}_where`, PICTURES[i][0]);
  });
  const allPicturesRow = row({ title: 'Which picture', controls: [allPictures] });
  bind(() => {
    const first = pictureOf(KIND_NAMES[0].id);
    const shared = KIND_NAMES.every((k) => pictureOf(k.id) === first);
    allPicturesRow.hidden = !twoPictures();
    allPictures.set(shared ? first : -1);
    allPicturesRow.setSubtitle(shared
      ? 'Wide goes to Twitch and YouTube, upright to phones, as on TikTok. An alert is seen and heard only there. Each kind can have its own choice below.'
      : 'Each kind has its own choice below. One here sets them all.');
  });
  const showing = group('Showing them', [
    notConnected('Alerts come from your channel once you log in. Test works without it.'),
    dressed,
    allPicturesRow,
    row({ title: 'On my screen too', subtitle: 'Besides your stream, the alerts show over the game here, with their sound.',
      switch: switchOf('alerts/on_screen', 'On my screen too') }),
    row({ title: 'Wait during Be right back', subtitle: 'While Be right back or Technical difficulties is on your stream, alerts wait and come after.',
      switch: switchOf('alerts/hold_scenes', 'Wait during Be right back') }),
    row({ title: 'Hidden words', subtitle: 'Hidden in viewers\' names and messages, separated by commas.', controls: [blocked] }),
  ]);
  const chatRow = row({ title: 'Chat sound', controls: [
    sliderOf('alerts/chat_volume', 'Volume of the chat sound', { min: 0, max: 100, step: 5, format: percent }, () => alerts.playSound('chat', true, '')),
    switchOf('alerts/chat_sound', 'Chat sound')] });
  bind(() => {
    const look = (alerts.style && alerts.style.lookSounds) || [];
    chatRow.setSubtitle(look.includes('chat')
      ? `A soft sound when somebody writes, in Twitch's chat or the room's – never for your own messages, at most one every 1.5 seconds. The look “${alerts.style.lookName}” brings its own.`
      : 'A soft sound when somebody writes, in Twitch\'s chat or the room\'s – never for your own messages, at most one every 1.5 seconds.');
  });
  const sounds = group('Sounds', [
    row({ title: 'Alert sounds', subtitle: 'One level for all of them, on top of each kind\'s own. Off: alerts come without a sound.',
      controls: [sliderOf('alerts/sound_volume', 'Volume of all alert sounds', { min: 0, max: 100, step: 5, format: percent }),
        switchOf('alerts/sound_on', 'Alert sounds')] }),
    chatRow,
    row({ title: 'Also on stream', sub: true, subtitle: 'Your viewers hear it too. Off: only you hear it.',
      switch: switchOf('alerts/chat_stream', 'Chat sound also on stream') }),
  ]);
  const kinds = [];
  for (const k of KIND_NAMES) {
    const on = switchOf(`alerts/${k.id}_on`, k.name);
    kinds.push(row({ title: k.name, subtitle: k.what, controls: [pill('ghost', 'Test', '', () => testAlert(k.id)), on] }));
    const picture = segmented(`Which picture ${k.name} shows on`, pictureNames, pictureOf(k.id), (i) => set(`alerts/${k.id}_where`, PICTURES[i][0]));
    const pictureRow = row({ sub: true, title: 'Shows on', controls: [picture] });
    bind(() => {
      pictureRow.hidden = !twoPictures();
      picture.set(pictureOf(k.id));
    });
    const lookSound = () => ((alerts.style && alerts.style.lookSounds) || []).includes(k.id);
    const soundValue = () => {
      const v = String(values(`alerts/${k.id}_sound`) || 'app');
      return v === 'app' || v === 'none' ? v : 'own';
    };
    const sound = choice('Sound', [['app', "The app's"], ['none', 'None'], ['own', 'Own…']], soundValue(), async (v) => {
      if (v === 'own') {
        const f = await pick('sound');
        if (f && f.ref) set(`alerts/${k.id}_sound`, f.ref);
        refresh();
      } else {
        set(`alerts/${k.id}_sound`, v);
      }
      alerts.playSound(k.id, true, '');
    });
    const volume = sliderOf(`alerts/${k.id}_volume`, `Volume of ${k.name}`, { min: 0, max: 100, step: 5, format: percent },
      () => alerts.playSound(k.id, true, ''));
    const soundRow = row({ sub: true, title: 'Sound', controls: [sound, volume] });
    const secondsRow = row({ sub: true, title: 'On screen for', controls: [sliderOf(`alerts/${k.id}_seconds`, `Time on screen of ${k.name}`,
      { min: 2, max: 20, step: 1, format: (v) => `${v} s` })] });
    const parts = [pictureRow, soundRow, secondsRow];
    let minRow = null;
    if (k.hasMin) {
      const f = numberField(k.minName, values(`alerts/${k.minKey}`), (n) => set(`alerts/${k.minKey}`, n));
      minRow = row({ sub: true, title: k.minName, controls: [f] });
      bind(() => { if (document.activeElement !== f) f.value = String(values(`alerts/${k.minKey}`)); });
      parts.push(minRow);
    }
    bind(() => {
      const enabled = !!values(`alerts/${k.id}_on`);
      for (const r of parts) r.setEnabled(enabled);
      sound.options[0].textContent = lookSound() ? "The look's" : "The app's";
      sound.value = soundValue();
      const v = String(values(`alerts/${k.id}_sound`) || 'app');
      soundRow.setSubtitle(v === 'none' ? '' : v.startsWith('own:') ? v.slice(4)
        : lookSound() ? `The look “${alerts.style.lookName}” brings its own for it.` : 'The app\'s own; a look that brings its own plays that instead.');
      volume.setEnabled(v !== 'none');
    });
    kinds.push(...parts);
  }
  return {
    title: 'Alerts',
    text: 'A card over your stream for every follow, sub, cheer, raid, channel point reward and more, one after the other, with a sound. Log in under Twitch; Test shows each one without it, and you hear it here.',
    parts: [preview, showing, sounds, group('Each kind', kinds)],
  };
}

// ------------------------------------------------------------------ Twitch elements

function elementsPage() {
  const arrange = el('div', 'live-preview live-arrange');
  arrange.hidden = true;
  const arrangeButton = pill('primary', 'Arrange', '', () => {
    arrange.hidden = !arrange.hidden;
    if (!arrange.hidden && !previews.twitch) {
      const frame = el('iframe', 'live-preview-frame');
      frame.title = 'Twitch elements';
      frame.src = 'livetwitch.html?edit=1';
      frame.addEventListener('load', () => setTimeout(pushTwitchPreview, 50));
      previews.twitch = frame;
      arrange.append(frame);
    }
    arrangeButton.set('primary', arrange.hidden ? 'Arrange' : 'Done', '');
  });
  const style = hudStyle();
  const styleName = style === 'glass' ? 'glass boxes' : style === 'solid' ? 'dark boxes' : 'no boxes';
  const showing = group('Showing them', [
    notConnected('The elements fill with your channel once you log in. You can switch them on and arrange them already.'),
    row({ title: 'Look', subtitle: `The same as the other elements, set under Overlays: ${styleName} on the game picture and in your own stream.` }),
    row({ title: 'Arrange on the game picture', subtitle: 'Drag each element where you want it; Size below each one makes it larger or smaller. Your stream follows at once.',
      controls: [arrangeButton, pill('ghost', 'Reset', '', () => elements.resetPlaces())] }),
    arrange,
  ]);
  const groups = [['latest', 'Latest'], ['counters', 'Counters'], ['live', 'Live events'], ['all', 'All at once']].map(([id, title]) => {
    const rows = [];
    for (const e of ELEMENTS.filter((x) => x.group === id)) {
      rows.push(row({ title: e.name, subtitle: e.what, switch: switchOf(`twitch_elements/${e.id}_show`, e.name) }));
      const size = row({ sub: true, title: 'Size', controls: [sliderOf(`twitch_elements/${e.id}_scale`, `Size of ${e.name}`,
        { min: 40, max: 250, step: 10, format: percent })] });
      bind(() => size.setEnabled(!!values(`twitch_elements/${e.id}_show`)));
      rows.push(size);
      if (e.id === 'topcheer') {
        const span = segmented('Top cheerer of', ['This stream', 'All time'], values('twitch_elements/topcheer_span') === 'all' ? 1 : 0,
          (i) => set('twitch_elements/topcheer_span', i === 1 ? 'all' : 'stream'));
        bind(() => span.set(values('twitch_elements/topcheer_span') === 'all' ? 1 : 0));
        rows.push(row({ sub: true, title: 'Top cheerer of', controls: [span] }));
      }
      if (e.id === 'uptime') {
        rows.push(row({ sub: true, title: 'In one pill with the viewers', switch: switchOf('twitch_elements/uptime_joined', 'Uptime in one pill with the viewers') }));
      }
    }
    const g = group(title, rows);
    if (id === 'live') g.append(el('p', 'set-note live-note', 'Only while something runs – gone when it is over.'));
    return g;
  });
  return {
    title: 'Twitch elements',
    text: 'What shows on the game picture while you stream. Each one is placed on its own, in your stream.',
    parts: [showing, ...groups],
  };
}

// ------------------------------------------------------------------ Viewer actions

const TRIGGER_NAMES = ['Channel points', 'Bits', 'A sub', 'A follow', 'A raid'];
const INPUT_NAMES = ['✕', '○', '□', '△', 'L1', 'R1', 'L2', 'R2', 'L3', 'R3', 'Options', 'D-pad up', 'D-pad down', 'D-pad left', 'D-pad right',
  'Left stick up', 'Left stick down', 'Left stick left', 'Left stick right', 'Right stick up', 'Right stick down', 'Right stick left', 'Right stick right'];
const HOLDS = [[100, 'A tap'], [200, 'A short press'], [500, 'Half a second'], [1000, 'One second'], [2000, 'Two seconds']];

function actionsPage() {
  const last = row({ title: 'Stop all', controls: [pill('ghost', 'Stop all', '', () => actions.stopAll())] });
  bind(() => last.setSubtitle(actions.lastText ? `Last: ${actions.lastText}` : 'Lets every button go, drops what is waiting and switches viewer actions off.'));
  const enabled = toggle('Let viewers press buttons', actions.enabled, (on) => actions.setEnabled(on));
  bind(() => { enabled.checked = actions.enabled; });
  const perMinute = slider('At most per minute', { min: 1, max: 60, step: 1, value: actions.perMinute, format: (v) => String(v) },
    (v) => actions.setPerMinute(v));
  const along = group('Letting viewers play along', [
    notConnected('Channel points, bits, subs, follows and raids come from your channel once you log in.'),
    row({ title: 'Let viewers press buttons', subtitle: 'While this is off, the rewards cannot be redeemed and nothing is pressed.', switch: enabled }),
    row({ title: 'At most per minute', subtitle: 'More than that in one minute are not run; channel points go back to the viewer.', controls: [perMinute] }),
    last,
  ]);
  const list = el('div', 'live-actions');
  let listKey = '';
  const statusLine = el('p', 'set-note live-note', '');
  bind(() => {
    statusLine.textContent = actions.status;
    statusLine.hidden = !actions.status;
    const all = actions.list;
    const key = JSON.stringify(all);
    if (key === listKey) return;
    listKey = key;
    list.replaceChildren(...all.map((a, i) => {
      const head = a.trigger === 'points' ? `${a.cost} channel points · ${a.reward ? 'on Twitch' : 'not on Twitch yet'}`
        : a.trigger === 'bits' ? `From ${a.min} bits` : TRIGGER_NAMES[TRIGGERS.indexOf(a.trigger)];
      const rows = [
        row({ title: a.title, subtitle: head, controls: [pill('ghost', 'Try', '', () => actions.tryAction(i)),
          toggle('Action on', a.on, (on) => actions.setAction(i, { on })), pill('ghost', 'Remove', '', () => actions.removeAction(i))] }),
        row({ sub: true, title: 'Name of the action', controls: [textField('Name of the action', a.title, '', (v) => actions.setAction(i, { title: v }))] }),
        row({ sub: true, title: 'What triggers it', controls: [choice('What triggers it', TRIGGERS.map((t, j) => [t, TRIGGER_NAMES[j]]), a.trigger,
          (v) => actions.setAction(i, { trigger: v }))] }),
      ];
      if (a.trigger === 'points') {
        rows.push(row({ sub: true, title: 'Channel points it costs', controls: [numberField('Channel points it costs', a.cost, (n) => actions.setAction(i, { cost: n }))] }));
      } else if (a.trigger === 'bits') {
        rows.push(row({ sub: true, title: 'Fewest bits', controls: [numberField('Fewest bits', a.min, (n) => actions.setAction(i, { min: n }))] }));
      }
      rows.push(row({ sub: true, title: 'Button', controls: [choice('Button', INPUTS.map((x, j) => [x, INPUT_NAMES[j]]), a.input,
        (v) => actions.setAction(i, { input: v }))] }));
      rows.push(row({ sub: true, title: 'How long', controls: [choice('How long', HOLDS.map(([ms, n]) => [String(ms), n]),
        String(HOLDS.reduce((b, h) => (Math.abs(h[0] - a.hold) < Math.abs(b[0] - a.hold) ? h : b))[0]), (v) => actions.setAction(i, { hold: Number(v) }))] }));
      return group('', rows);
    }));
  });
  const add = row({ title: '', controls: [pill('primary', 'Add', '', () => actions.addAction())] });
  bind(() => {
    const none = actions.list.length === 0;
    add.title_.textContent = none ? 'Your first action' : 'Another action';
    add.setSubtitle(none ? 'For example ✕ for 500 channel points, or a jump for every raid.' : '');
    add.hidden = actions.list.length >= 20;
  });
  const actionsGroup = group('Actions', [list, add]);
  actionsGroup.append(el('p', 'set-note live-note', 'A channel point action becomes a reward on your channel, made and kept up to date by the app. Channel points need an Affiliate or Partner channel.'), statusLine);
  return {
    title: 'Viewer actions',
    text: 'Your viewers press a button in the game: with channel points, bits, a sub, a follow or a raid. It is on your own controller, for a moment, one after the other. Off until you switch it on; Stop all is also in the session\'s menu, under Alerts.',
    parts: [along, actionsGroup],
  };
}

// ------------------------------------------------------------------ the pages

const PAGES = [['streaming', 'Live streaming', streamingPage], ['twitch', 'Twitch', twitchPage], ['scenes', 'Stream scenes', scenesPage],
  ['alerts', 'Alerts', alertsPage], ['elements', 'Twitch elements', elementsPage], ['actions', 'Viewer actions', actionsPage]];
const tabs = document.getElementById('tabs');
const body = document.getElementById('body');
const title = document.getElementById('title');
const intro = document.getElementById('intro');
let current = '';

function openPage(id) {
  // #looks: Stream scenes at its Look (this week's look's notice, See it)
  const toLooks = id === 'looks';
  const page = PAGES.find((p) => p[0] === (toLooks ? 'scenes' : id)) || PAGES[0];
  current = page[0];
  refreshers = [];
  previews.alerts = null;
  previews.twitch = null;
  const made = page[2]();
  title.textContent = made.title;
  intro.textContent = made.text;
  body.replaceChildren(...made.parts);
  for (const b of tabs.children) {
    const on = b.dataset.page === current;
    b.classList.toggle('chosen', on);
    b.setAttribute('aria-selected', on ? 'true' : 'false');
  }
  body.scrollTop = 0;
  window.scrollTo(0, 0);
  if (location.hash !== `#${current}`) history.replaceState(null, '', `#${current}`);
  if (toLooks) {
    const g = document.getElementById('live-look-group');
    if (g) requestAnimationFrame(() => g.scrollIntoView({ block: 'start' }));
  }
}

for (const [id, name] of PAGES) {
  const b = button('live-tab', name, () => openPage(id));
  b.dataset.page = id;
  b.setAttribute('role', 'tab');
  tabs.append(b);
}

document.getElementById('done').addEventListener('click', () => post({ type: 'close' }));

// A TV's remote and a controller's d-pad: from one control to the nearest
window.addEventListener('keydown', (e) => {
  const dirs = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' };
  const dir = dirs[e.key];
  if (!dir) return;
  const a = document.activeElement;
  if (a && a.tagName === 'INPUT' && (a.type === 'text' || a.type === 'password' || a.type === 'number') && (dir === 'left' || dir === 'right')) return;
  if (a && a.tagName === 'SELECT' && (dir === 'up' || dir === 'down')) return;
  if (moveIn(document.querySelector('main'), dir)) e.preventDefault();
});

// ------------------------------------------------------------------ from the app

on('settings', (all) => {
  settings.load(all);
  alertsLook();
  if (!ready) {
    ready = true;
    twitch.login = String(values('twitch/login') || '');
    twitch.userId = String(values('twitch/user_id') || '');
    openPage(location.hash.slice(1));
    twitch.start();
    return;
  }
  refresh();
});
settings.onChange((keys) => {
  if (keys.some((k) => k.startsWith('twitch_elements/'))) pushTwitchPreview();
  if (keys.some((k) => k.startsWith('alerts/'))) alerts.update();
  if (ready) refresh();
});
on('status', (s) => {
  status = s || { state: 'off' };
  if (ready) refresh();
});
window.addEventListener('hashchange', () => {
  // Before the settings came the page is not made yet: it opens at the hash then
  if (!ready) return;
  const id = location.hash.slice(1);
  if (id && (id !== current || id === 'looks')) openPage(id);
});
// The supporter key may run out while the page is open: the looks are checked again every hour
setInterval(() => { looks.refresh(); }, 60 * 60 * 1000);

post({ type: 'ready', page: 'settings' });
