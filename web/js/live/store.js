// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The settings of going live, as the app keeps them for both live pages ({key: value} with the
// desktop's keys) and the desktop's defaults for everything the app has not been told yet.

import { post } from './bridge.js';
import { alertDefaults } from './alerts.js';
import { DEFAULTS as CHAT } from './chat.js';
import { elementDefaults } from './elements.js';
import { sceneDefaults } from './scenes.js';

export function liveDefaults() {
  return Object.assign({
    // Live streaming (LiveController)
    'live/service': 'twitch', 'live/server': '', 'live/quality': '720p30', 'live/video_kbps': 0, 'live/overlays': true,
    'live/voices': true, 'live/own_mic': true, 'live/game_level': 100, 'live/voices_level': 100, 'live/mic_level': 100,
    'live/leave_me_out': false,
    // The places of the stream ("" until the app has made it from live/service) and the upright picture
    'live/places': '', 'live/upright_quality': '1080p30', 'live/upright_kbps': 0, 'live/upright_layout': 'friends',
    'live/upright_webcams': true, 'live/upright_controllers': true, 'live/upright_queue': true,
    'live/upright_chat': true, 'live/upright_clear': true, 'live/upright_x': 50, 'live/upright_y': 50, 'live/upright_zoom': 100,
    // Browser sources (js/live/sources.js), one JSON text as the desktop keeps it
    'sources/list': '',
    // The viewers' chat of every platform (js/live/chat.js, DEFAULTS); its blocked words are the alerts'
    'chat/signs': CHAT.signs, 'chat/events': CHAT.events, 'chat/links': CHAT.links, 'chat/join': CHAT.join, 'chat/size': '0',
    'chat/voice': CHAT.voice, 'chat/voice_stream': CHAT.voice_stream, 'chat/voice_events': CHAT.voice_events, 'chat/voice_volume': CHAT.voice_volume,
    // Twitch (TwitchClient)
    'twitch/login': '', 'twitch/user_id': '', 'twitch/show_in_rooms': false,
    // Viewer actions (ViewerActions)
    'twitch_actions/enabled': false, 'twitch_actions/per_minute': 6, 'twitch_actions/list': [],
  }, sceneDefaults(), alertDefaults(), elementDefaults());
}

export class LiveSettings {
  /** @param {function(object): void} [send] how a change goes to the app (post by default) */
  constructor(send = post) {
    this.send = send;
    this.defaults = liveDefaults();
    this.stored = {};
    this.listeners = new Set();
    this.get = this.get.bind(this);
    this.set = this.set.bind(this);
  }

  get(key) {
    return Object.prototype.hasOwnProperty.call(this.stored, key) ? this.stored[key] : this.defaults[key];
  }

  /** Keeps a setting: here at once, with the app for every live page. */
  set(key, value) {
    if (JSON.stringify(this.get(key)) === JSON.stringify(value) && Object.prototype.hasOwnProperty.call(this.stored, key)) return;
    this.stored[key] = value;
    this.send({ type: 'set', key, value });
    for (const fn of this.listeners) fn([key]);
  }

  /** Everything the app keeps (ctLive.settings): what changed is told to the listeners. */
  load(all) {
    const next = all && typeof all === 'object' ? all : {};
    const changed = [];
    for (const key of new Set([...Object.keys(this.stored), ...Object.keys(next)])) {
      if (JSON.stringify(this.stored[key]) !== JSON.stringify(next[key])) changed.push(key);
    }
    this.stored = Object.assign({}, next);
    if (changed.length) for (const fn of this.listeners) fn(changed);
  }

  onChange(fn) {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }
}
