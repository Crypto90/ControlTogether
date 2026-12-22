// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What a companion shows of a session joined in a browser, in the parts of docs/companion.md: the page's part of the
// desktop's AppCompanion (gui/src/appcompanion.cpp). From one plain view of what the page knows (app.js,
// companionView()), so that nothing here touches the page. A guest here has no live stream, no viewer queue, no alerts
// and no looks of their own: those are the apps'.

import * as P from '../proto.js';
import { turnLeft } from '../turns.js';
import { displayOverlays, displayPart, emotesPart } from './display.js';

const MODES = ['together', 'one-at-a-time', 'only-me', 'each-their-own'];
const POLICIES = ['pick-up', 'host-decides', 'turns'];
const CHAT_MOST = 60;
const TRACKS_MOST = 300;

const slotOf = (n) => (n === undefined || n === P.NO_SLOT || n < 0 ? null : n);

function session(v) {
  const s = { role: 'guest', title: v.title || (v.hostName ? `${v.hostName}’s session` : 'A friend’s session'), game: v.game || '',
    source: ((v.state.stream || {}).source || P.SOURCE_CONSOLE) === P.SOURCE_CONSOLE ? 'console' : 'computer' };
  if (v.canVoice) s.mic = { on: v.micOn };
  if (v.canCamera) s.camera = { on: v.cameraOn };
  return s;
}

function room(v) {
  const c = Object.assign({ policy: 0, turnMs: 0, paused: false }, v.state.control);
  return {
    mode: MODES[v.state.mixMode] || MODES[0],
    me: v.state.yourSlot,
    control: {
      policy: POLICIES[c.policy] || POLICIES[0],
      holder: slotOf(c.holder),
      next: slotOf(c.next),
      turnSeconds: Math.round(c.turnMs / 1000),
      leftSeconds: c.turnMs > 0 ? Math.ceil(turnLeft({ ...c, receivedMs: v.state.receivedMs }, v.now) / 1000) : null,
      paused: !!c.paused,
    },
    players: v.players.map((p) => ({ slot: p.slot, name: p.name || (p.you ? 'You' : `Player ${p.slot + 1}`), host: !!p.host, canPlay: !!p.canControl,
      inControl: !!p.inControl, web: !!p.web, voice: !!p.voice && !p.muted, silenced: !!p.silenced, camBlocked: false, mutedHere: !!p.mutedHere })),
    waiting: [],
  };
}

function roomchat(v) {
  return v.chat.filter((m) => !m.failed).slice(-CHAT_MOST).map((m) => {
    const o = { key: m.key, name: m.name, text: m.text };
    if (m.mine) o.mine = true;
    if (m.seq && v.deleted.has(m.seq)) {
      o.gone = true;
      o.text = '';
    }
    return o;
  });
}

function clips(v) {
  const today = new Date(v.date).toDateString();
  return { wanted: v.clips.wanted, seconds: v.clips.seconds, lengths: v.clips.lengths, saving: v.clips.saving, here: !!v.state,
    kept: v.clips.kept.map((k) => {
      const made = new Date(Number(k.id));
      return { id: k.id, game: k.game || '', seconds: k.seconds, people: '',
        when: made.toDateString() === today ? made.toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' }) : made.toLocaleDateString() };
    }) };
}

function sound(v) {
  if (!v.volumes) return null;
  const out = [{ id: 'game', name: 'Game', value: v.volumes.game }];
  if (v.state) {
    // Friends' voices go up to 200 %
    out.push({ id: 'voices', name: 'Friends’ voices', value: Math.round(v.volumes.voices / 2) }, { id: 'music', name: 'Music in the room', value: v.volumes.music });
  }
  return out;
}

/** Whether this player may press the room's music: their own, or the host lets everybody. */
const mayPlay = (m) => !!m.own || (!!m.now && !!m.now.guestsControl && !m.now.dj);

function music(v) {
  const { now, list, own } = v.music;
  if (own) {
    return { title: own.now.title || '', by: '', playing: !!own.now.playing, mayPlay: true, current: own.now.index ? own.now.index - 1 : -1,
      tracks: own.files.slice(0, TRACKS_MOST).map((title, index) => ({ index, title, by: '' })) };
  }
  if (!now || !now.kind) return null;
  const dj = now.dj ? v.players.find((p) => p.slot === now.dj) : null;
  return { title: now.title || '', by: now.artist || (dj ? dj.name : ''), playing: !!now.playing, mayPlay: mayPlay(v.music), current: list ? now.index - 1 : -1,
    tracks: list ? list.slice(0, TRACKS_MOST).map((t, index) => ({ index, title: t.title, by: t.artist || '' })) : [] };
}

function device(v) {
  const d = { name: v.hostName || 'Your friend’s console', asleep: v.asleep, numbers: [] };
  if (v.picture) {
    d.picture = v.picture.mode;
    d.stats = v.picture.stats;
  }
  if (v.numbers) {
    d.numbers.push({ id: 'rate', name: 'Bit rate', value: `${v.numbers.mbps} Mbit/s` },
      { id: 'loss', name: 'Lost on the way', value: `${v.numbers.loss.toFixed(1)} %` },
      { id: 'dropped', name: 'Pictures left out', value: String(v.numbers.dropped) });
  }
  return d;
}

/** What a device with all rights may press right now. */
export function guestCan(v) {
  const can = ['clips-on', 'clips-length', 'clip-remove'];
  if (v.volumes) can.push('volume');
  if (!v.state) return can;
  can.push('clip', 'end', 'hear', 'emote');
  if (v.mayRest) can.push('end-sleep');
  if (v.picture) can.push('picture', 'stats', 'overlay', 'display');
  if (v.asleep && v.mayWake) can.push('wake');
  if (!(v.rights & P.RIGHT_NO_CHAT)) can.push('say');
  if (v.canVoice) can.push('mic');
  if (v.canCamera && !(v.rights & P.RIGHT_NO_CAMERA)) can.push('camera');
  if (mayPlay(v.music)) can.push('music');
  // Whoever has the controller may hand it on, where the host lets them; their own turn they may always end
  const c = v.state.control || {};
  if (v.state.mixMode === P.MIX_LAST_ACTIVE && c.has && c.holder === v.state.yourSlot) {
    if (c.policy === P.TURN_HOST_PICKS && c.mayPass) can.push('give');
    if (c.policy === P.TURN_TURNS && slotOf(c.next) !== null) can.push('next-turn');
  }
  return can;
}

/**
 * Everything at once, for CompanionHost.look().
 * @param {object} v name, version, device: this page; state: the session's (session.js), null without one; players:
 *   app.js playersNow(); hostName, title, game; now: performance.now(), date: Date.now(); canVoice, micOn, canCamera,
 *   cameraOn, rights; picture: {mode, stats} or null; numbers: {mbps, loss, dropped} or null; asleep, mayWake, mayRest;
 *   display: presets.js; packs: the emote packs one may send; chat: app.js roomMessages, deleted: a Set of their
 *   numbers; volumes: {game, voices, music} or null; music: {now, list, own: {now, files} or null}; clips: {wanted,
 *   seconds, lengths, saving, kept}
 */
export function guestLook(v) {
  const here = !!v.state;
  return {
    app: { name: v.name, version: v.version, device: v.device, page: true },
    can: guestCan(v),
    parts: {
      session: here ? session(v) : null,
      live: null,
      room: here ? room(v) : null,
      roomchat: here ? roomchat(v) : null,
      queue: null,
      alerts: null,
      overlays: here && v.picture ? displayOverlays(v.display) : null,
      display: here && v.picture ? displayPart(v.display) : null,
      looks: null,
      clips: clips(v),
      sound: sound(v),
      music: here ? music(v) : null,
      device: here ? device(v) : null,
      emotes: here ? emotesPart(v.packs) : null,
      chat: null,
    },
  };
}
