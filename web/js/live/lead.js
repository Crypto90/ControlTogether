// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What makes things happen in a live stream's picture on the phones (stage.js draws it): the scenes, the alerts,
// the Twitch elements, the Twitch login's events, the viewer actions and the music. It exists once a stream. With
// two pictures, wide and upright, the page of the second one follows (follow.js): this one mirrors to it, through
// the app, what its frames show, so that both change at the same moment.

import { http, on, post, qr } from './bridge.js';
import { LiveScenes } from './scenes.js';
import { LiveAlerts } from './alerts.js';
import { TwitchElements } from './elements.js';
import { TwitchClient } from './twitch.js';
import { ViewerActions } from './actions.js';
import { DEFAULTS as CHAT, ReadAloud, StreamChat, onStream, readTwitch, samples } from './chat.js';
import { roomLogin } from './text.js';
import { readPlaces } from './places.js';
import { chosenLook } from './lookpacks.js';
import { localRedeemed, lookCall } from './lookstore.js';
import { LiveCompanion } from './companion.js';

/**
 * @param {{shape: string, settings: import('./store.js').LiveSettings, hudStyle: function(): string, emit: function(string, string, string): void,
 *   pushTwitch: function(): void, onScene: function(): void, avatarUrl: function(string): string, camUrl: function(number): string}} o
 *   shape: "wide" or "upright", this page's own picture; emit: something new for a frame (kind, event, data); pushTwitch: the Twitch elements changed; onScene: the scene's
 *   data changed
 */
export function leading(o) {
  const values = o.settings.get;
  const set = o.settings.set;

  // ---- the look in use (Settings › Stream scenes › Look, lookpacks.js): the chosen pack while it is installed and
  // may be used; the app's own while a membership's look waits for a valid key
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
  /** The look in use for the alerts: its resolved style, sounds and font. */
  function lookForAlerts() {
    const l = look();
    return l ? { id: l.id, name: l.name, style: l.alertStyle, sounds: l.alertSounds || {}, font: l.font || '' } : null;
  }

  // ---- the page that follows, with the stream's other picture
  const otherShape = o.shape === 'upright' ? 'wide' : 'upright';
  let mirrors = false;
  const mirrored = new Map();
  function mirror(kind) {
    if (!mirrors) return;
    const data = page(kind, otherShape);
    if (mirrored.get(kind) === data) return;
    mirrored.set(kind, data);
    post({ type: 'mirror', kind, data });
  }
  on('mirrorWanted', (wanted) => {
    mirrors = !!wanted;
    mirrored.clear();
    for (const kind of ['scene', 'alerts', 'twitch']) mirror(kind);
  });

  // ---- the companion: a phone or a tablet beside this one (made below, once everything it shows is there)
  let companion = null;
  const companionChanged = () => { if (companion) companion.changed(); };

  // ---- the parts
  const scenes = new LiveScenes({ values, set, qr, look, onChange: () => sceneChanged() });
  scenes.avatarUrl = o.avatarUrl;
  scenes.camUrl = o.camUrl;

  const alerts = new LiveAlerts({
    values,
    sceneShown: () => scenes.shown(),
    knowsUpright: () => readPlaces(values).some((p) => p.shape === 'upright'),
    onPage: () => {
      o.emit('alerts', 'alert', page('alerts'));
      mirror('alerts');
    },
    onSound: (s) => post({ type: 'sound', src: s.src, volume: s.volume, here: s.here, stream: s.stream, on: s.on }),
    onChange: () => alertsChanged(),
  });

  const tokenWaiters = [];
  on('twitchToken', (t) => {
    for (const resolve of tokenWaiters.splice(0)) resolve(t || null);
  });
  const twitch = new TwitchClient({
    http, values, set,
    loadTokens: () => new Promise((resolve) => {
      tokenWaiters.push(resolve);
      post({ type: 'secret-get', name: 'twitch' });
    }),
    saveTokens: (t) => post({ type: 'secret', name: 'twitch', value: t ? JSON.stringify(t) : '' }),
    onChange: () => twitchChanged(),
    onEvent: (type, e) => {
      alerts.onTwitchEvent(type, e);
      elements.onTwitchEvent(type, e);
      chat.take(readTwitch(type, e, Date.now(), chat.number()));
      actions.onTwitchEvent(type, e);
    },
  });

  const elements = new TwitchElements({
    values, set,
    helix: (method, path, body) => twitch.helix(method, path, body),
    look: o.hudStyle,
    onChange: () => {
      o.pushTwitch();
      mirror('twitch');
      companionChanged();
    },
  });

  // ---- the viewers' chat of every platform (chat.js, the same file as in the app for computers)
  const chatSettings = () => {
    const s = { blocked: values('alerts/blocked') };
    for (const key of Object.keys(CHAT)) if (key !== 'blocked') s[key] = values(`chat/${key}`);
    return s;
  };
  // YouTube's or TikTok's viewers wrote in the last ten minutes: there is a stream, wherever it is made
  let elsewhereTill = 0;
  let chatTimer = 0;
  // The app has the chat open beside the game (livechat.html): it gets every message then
  let watched = false;
  /** How each platform's chat is, for who shows it. */
  const platforms = () => {
    const on = twitch.state === 'logged_in';
    return [{ id: 'twitch', name: 'Twitch', state: !on ? 'off' : twitch.events === 'on' ? 'on' : 'connecting', line: on ? twitch.login : '', writes: on && !!twitch.canWrite }];
  };
  /** The way into the viewer queue, to send a viewer. */
  const queueLink = () => {
    const queue = ((session && session.room) || {}).queue || {};
    return queue.on && queue.link ? queue.link : '';
  };
  function chatShown() {
    clearTimeout(chatTimer);
    chatTimer = 0;
    const s = chatSettings();
    elements.setChat(chat.picture(s, 6), s.signs !== false, chat.big ? onStream(chat.big, s) : null, Date.now() < elsewhereTill);
    companionChanged();
    if (!watched) return;
    post({ type: 'chat', voice: values('chat/voice') ? voiceProblem : '', messages: chat.list('all', 200), counts: chat.counts(), big: chat.big ? chat.big.key : '',
      link: queueLink(), platforms: platforms() });
  }
  /** A busy chat is drawn ten times a second at most. */
  const chatChanged = () => {
    chatTimer = chatTimer || setTimeout(chatShown, 100);
    // Hidden, deleted by a moderator or switched off while it is being read
    if (reading && !(values('chat/voice') && aloud.still(chatSettings()))) {
      post({ type: 'voice', text: '' });
      voiceOver();
    }
  };
  const chat = new StreamChat({
    changed: chatChanged,
    came: (m) => {
      if (m.from !== 'twitch') elsewhereTill = Date.now() + 600000;
      if (m.kind === 'say' && !m.badges.includes('broadcaster')) alerts.onChatMessage();
      if (aloud.came(m, chatSettings())) readNext();
    },
    join: (j) => {
      if (j.from === 'twitch' || values('chat/join') !== false) post(Object.assign({ type: 'queue-join' }, j));
    },
  });
  // The voice: one text at a time, the app says it and tells when it was heard
  const aloud = new ReadAloud(chat);
  let reading = 0;
  let voiceProblem = '';
  let pauseTimer = 0;
  function readNext() {
    if (reading || pauseTimer) return;
    const s = chatSettings();
    const text = aloud.next(s, Date.now());
    if (!text) return;
    post({ type: 'voice', text, volume: Number(s.voice_volume) || 0, stream: s.voice_stream !== false });
    // Whatever becomes of it, the next one gets its turn
    reading = setTimeout(voiceOver, 90000);
  }
  function voiceOver() {
    clearTimeout(reading);
    reading = 0;
    clearTimeout(pauseTimer);
    pauseTimer = setTimeout(() => { pauseTimer = 0; readNext(); }, 350);
  }
  on('voiceDone', (problem) => {
    if (reading) voiceOver();
    if (String(problem || '') === voiceProblem) return;
    voiceProblem = String(problem || '');
    chatChanged();
  });
  /** The chat beside the game: {do: 'watch', on}, {do: 'hide', key, on}, {do: 'big', key}, {do: 'clear'}, {do: 'test'}, {do: 'send', text}. */
  on('chatDo', (what) => {
    const w = typeof what === 'string' ? JSON.parse(what) : what || {};
    if (w.do === 'watch') {
      watched = !!w.on;
      if (watched) chatShown();
    } else if (w.do === 'hide') chat.hide(String(w.key), !!w.on);
    else if (w.do === 'big') chat.showBig(String(w.key || ''));
    else if (w.do === 'clear') ['twitch', 'youtube', 'tiktok'].forEach((from) => chat.clear(from));
    else if (w.do === 'send') twitch.sendChat(String(w.text || '')).then((problem) => post({ type: 'chat-sent', problem }));
    else if (w.do === 'test') testChat();
  });
  function testChat() {
    samples(Date.now(), ['twitch']).forEach((m, i) => setTimeout(() => {
      const id = `s${chat.number()}`;
      chat.take({ add: Object.assign({}, m, { id, key: `${m.from}:${id}` }) });
      // Not left among the real ones
      setTimeout(() => {
        chat.take({ gone: { from: m.from, id } });
        if (!chat.all.length) elsewhereTill = 0;
      }, 25000);
    }, i * 900));
  }

  let session = null;
  const actions = new ViewerActions({
    values, set,
    helix: (method, path, body) => twitch.helix(method, path, body),
    userId: () => twitch.userId,
    loggedIn: () => twitch.state === 'logged_in',
    hasGame: () => !!session && !session.justTalk,
    press: (pad, ms) => post(Object.assign({ type: 'viewer', ms }, pad)),
    onChange: () => alertsChanged(),
  });

  companion = new LiveCompanion({
    values, set, scenes, alerts, elements, chat, platforms, queueLink, testChat, post,
    send: (text) => twitch.sendChat(text),
    redeemed: localRedeemed,
  });
  on('companion', (what) => {
    const w = typeof what === 'string' ? JSON.parse(what) : what || {};
    if (w.do === 'watch') companion.watch(!!w.on);
    else if (w.do === 'press') {
      companion.press(String(w.what || ''), w.with).catch((e) => (e && e.message) || 'That did not work.')
        .then((error) => {
          post({ type: 'companion-done', press: w.press, error });
          companion.say();
        });
    }
  });

  /** What a frame asks for (obsshim.js), as text. The alerts are each picture's own. */
  function page(kind, shape = o.shape) {
    if (kind === 'scene') return scenes.page();
    if (kind === 'alerts') return JSON.stringify(alerts.page(shape));
    if (kind === 'twitch') return JSON.stringify(elements.page());
    return null;
  }

  // ---- the scene up
  let sceneSent = '';
  let musicSent = '';
  function sceneChanged() {
    o.onScene();
    mirror('scene');
    companionChanged();
    const shown = scenes.shown();
    const up = shown !== 'game';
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

  // ---- what the app is told
  let alertsSent = '';
  function alertsChanged() {
    companionChanged();
    const a = alerts.anyShown;
    const report = {
      type: 'alerts',
      current: a ? { kind: a.kind, label: a.label, name: a.name || a.title || '' } : null,
      waiting: alerts.pending() - (a ? 1 : 0),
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
  let queueChatSent = '';
  let loggedIn = false;
  function twitchChanged() {
    const now = twitch.state === 'logged_in';
    if (now !== loggedIn) {
      loggedIn = now;
      elements.setLoggedIn(now, twitch.userId);
      if (now) actions.syncSoon();
      else chat.clear('twitch');
    } else if (now) {
      elements.userId = twitch.userId;
    }
    // The viewer queue's pages say in whose chat "!join CODE" is typed. Twitch counts while it is logged in: its
    // connection comes back by itself, and the pages' code should not come and go with it
    const queueChat = JSON.stringify([now, now ? twitch.login : '']);
    if (queueChat !== queueChatSent) {
      queueChatSent = queueChat;
      post({ type: 'queue-chat', reads: now, twitch: now ? twitch.login : '' });
      scenes.readsChat = now;
      scenes.refresh();
    }
    chatChanged();
    // Live on Twitch and wanted in the public room list: the login, else ""
    const login = roomLogin(twitch.roomStream() || (elements.twitchLive && values('twitch/show_in_rooms') ? twitch.login : ''));
    if (login !== roomSent) {
      roomSent = login;
      post({ type: 'twitch-live', login });
    }
  }

  // ---- from the app, for this page alone
  on('chat', (m) => {
    const message = typeof m === 'string' ? JSON.parse(m) : m;
    if (message && !message.own) alerts.onChatMessage();
  });
  on('scene', (id) => scenes.show(String(id || 'game')));
  on('restartCountdown', () => scenes.restartCountdown());
  on('lobby', (layout, slot) => scenes.setLobbyLayout(String(layout || 'grid'), slot == null ? -1 : Number(slot)));
  /** The stream menu's Alerts: what is up and waiting, a pause; and Stop all of the viewer actions. */
  on('alerts', (command) => {
    if (command === 'pause') alerts.setPaused(true);
    else if (command === 'resume') alerts.setPaused(false);
    else if (command === 'skip') alerts.skip();
    else if (command === 'clear') alerts.clear();
    else if (command === 'stopActions') actions.stopAll();
  });
  on('alertTest', (kind) => alerts.test(String(kind || '')));

  // The clocks of the scenes
  setInterval(() => scenes.refresh(), 250);

  return {
    page: (kind) => page(kind),
    shown: () => scenes.shown(),
    data: () => scenes.data,
    refresh: () => scenes.refresh(),
    /** The settings are here for the first time: the login the app keeps, then Twitch's events. */
    start() {
      // The looks installed here and this installation's proofs, as they are now (the app keeps them in the settings)
      lookCall('refresh', {}, 30000);
      twitch.login = String(values('twitch/login') || '');
      twitch.userId = String(values('twitch/user_id') || '');
      twitch.start();
      scenes.refresh();
    },
    settingsChanged(keys) {
      for (const key of keys) {
        if (key.startsWith('twitch_elements/')) elements.settingChanged(key);
        if (key.startsWith('chat/') || key === 'alerts/blocked') chatChanged();
        if (['scenes/look', 'scenes/installed_looks', 'live/supporter', 'looks/proven', 'looks/proofs_needed', 'looks/redeemed'].includes(key)) {
          alerts.setLook(lookForAlerts());
        }
      }
      scenes.refresh();
      alerts.update();
      companionChanged();
      if (keys.includes('twitch/show_in_rooms')) twitchChanged();
    },
    hudChanged: () => mirror('twitch'),
    setStatus: (s) => elements.setAppLive(s.state === 'live'),
    setSession(s) {
      session = s;
      scenes.session = s;
      scenes.refresh();
      if (watched) chatChanged();
    },
    setState(s) {
      scenes.state = s;
      scenes.refresh();
    },
    setTalking(t) {
      scenes.talking = t;
    },
    setGamePicture(url) {
      scenes.gamePicture = url;
      scenes.refresh();
    },
  };
}
