// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion (docs/companion.md) in the phones' live stream: what the leading page (lead.js) knows of it, the
// scenes, the alerts, the overlays, the looks and the viewers' chat, said as the desktop app says it
// (gui/src/appcompanion.cpp), and the presses that belong to it. Once for both phone apps: they pass on what stands
// here and add what is theirs.
//
//   app -> live.html   companion({do: 'watch', on})             a device is connected, or none any more
//                      companion({do: 'press', press, what, with})  one of PRESSES, allowed to who pressed it
//   live.html -> app   {type: 'companion', parts: {name: value}, can: [...], messages: [...]}  what changed since the
//                      last time: "scenes" goes into the app's own part "live" ({scene, scenes, viewers}), the others
//                      are parts as they are; can and messages (the viewers' chat, all of it) only when they changed
//                      {type: 'companion-done', press, error}
//
// No DOM but for the looks' small pictures.

import { KINDS } from './alerts.js';
import { ELEMENTS } from './elements.js';
import { chosenLook, installedList, membership, usable } from './lookpacks.js';
import { readPlaces } from './places.js';
import { SCENES } from './scenes.js';
import { readSources, sourceName, writeSources } from './sources.js';

/** The presses done here; everything else is the app's. */
export const PRESSES = ['scene', 'countdown', 'alert-skip', 'alert-pause', 'alert-clear', 'alert-test', 'overlay', 'look',
  'chat-big', 'chat-hide', 'chat-test', 'chat-send'];

const LOOK_WIDTH = 240;
/** At most so often: a busy chat changes with every message. */
const EVERY_MS = 150;

/** A look's picture, small, as a data URL; '' where it cannot be had. */
async function smallPicture(url) {
  const picture = new Image();
  picture.src = url;
  await picture.decode();
  const canvas = document.createElement('canvas');
  canvas.width = Math.min(LOOK_WIDTH, picture.naturalWidth);
  canvas.height = Math.max(1, Math.round((picture.naturalHeight * canvas.width) / picture.naturalWidth));
  canvas.getContext('2d').drawImage(picture, 0, 0, canvas.width, canvas.height);
  return canvas.toDataURL('image/jpeg', 0.72);
}

export class LiveCompanion {
  /**
   * @param {{values: function(string): any, set: function(string, any): void, scenes: object, alerts: object, elements: object,
   *   chat: object, platforms: function(): object[], queueLink: function(): string, send: function(string): Promise<string>, testChat: function(): void, redeemed: function(): string[],
   *   post: function(object): void, picture?: function(string): Promise<string>, setTimeout?: function}} o
   *   platforms, queueLink: as the chat beside the game has them; send: writes in the chat, resolves what went wrong
   */
  constructor(o) {
    this.o = o;
    this.later = o.setTimeout || ((fn, ms) => setTimeout(fn, ms));
    this.picture = o.picture || smallPicture;
    this.on = false;
    this.waits = false;
    this.sent = new Map();
    this.pictures = new Map(); // a look's picture's address -> its data, '' while it is made
  }

  watch(on) {
    this.on = on;
    // Whoever comes gets everything
    this.sent.clear();
    if (on) this.say();
  }

  /** Something may be another than before. */
  changed() {
    if (!this.on || this.waits) return;
    this.waits = true;
    this.later(() => {
      this.waits = false;
      this.say();
    }, EVERY_MS);
  }

  say() {
    if (!this.on) return;
    const message = { type: 'companion', parts: {} };
    const add = (name, value, into = message.parts) => {
      const text = JSON.stringify(value);
      if (this.sent.get(name) === text) return;
      this.sent.set(name, text);
      into[name] = value;
    };
    for (const [name, value] of Object.entries(this.parts())) add(name, value);
    add('can', this.can(), message);
    add('messages', this.o.chat.list('all', 200), message);
    if (Object.keys(message.parts).length || message.can || message.messages) this.o.post(message);
  }

  can() {
    return PRESSES.filter((what) => what !== 'chat-send' || this.o.platforms().some((p) => p.writes));
  }

  parts() {
    return { scenes: this.scenes(), alerts: this.alerts(), overlays: this.overlays(), looks: this.looks(), chat: this.chat() };
  }

  scenes() {
    const { viewers } = this.o.elements.current;
    const out = { scene: this.o.scenes.shown(), scenes: SCENES.map(({ id, name }) => ({ id, name })) };
    if (Number.isFinite(viewers) && viewers >= 0) out.viewers = viewers;
    return out;
  }

  alerts() {
    const { alerts } = this.o;
    const a = alerts.anyShown;
    const what = a ? a.title || a.label || '' : '';
    return { now: a ? [a.name, what].filter(Boolean).join(' · ') : '', waiting: Math.max(0, alerts.pending() - (a ? 1 : 0)), paused: !!alerts.paused,
      kinds: KINDS.map(({ id, name }) => ({ id, name })) };
  }

  overlays() {
    const { values } = this.o;
    const group = 'For your viewers';
    const out = [{ id: 'live:overlays', name: 'Names and webcams', sub: 'The display of your own game picture, on the stream too', on: !!values('live/overlays'), group }];
    for (const e of ELEMENTS) out.push({ id: `element:${e.id}`, name: e.name, sub: e.what, on: !!values(`twitch_elements/${e.id}_show`), group });
    if (readPlaces(values).some((p) => p.on && p.shape === 'upright')) {
      out.push({ id: 'live:upright_chat', name: 'Chat on the upright stream', sub: 'Clear of TikTok’s own buttons and its own chat', on: values('live/upright_chat') !== false, group });
    }
    for (const s of readSources(values('sources/list'))) {
      if (!s.overlay) out.push({ id: `source:${s.id}`, name: sourceName(s) || 'Browser source', on: s.on, group: 'Your browser sources' });
    }
    return out;
  }

  looks() {
    const { values } = this.o;
    const m = membership(values, this.o.redeemed());
    const now = chosenLook(values, this.o.redeemed()).look;
    const list = [{ id: '', name: 'The app’s own', from: '#8c52ff', to: '#f0469b' }];
    for (const l of installedList(values('scenes/installed_looks'))) {
      if (!usable(l, m.redeemed, m.supporter, m.proven, m.proofsNeeded)) continue;
      const colors = l.colors || {};
      const pic = l.previewUrl ? this.lookPicture(l.previewUrl) : '';
      list.push(Object.assign({ id: l.id, name: l.name, from: colors.accent || '', to: colors.accent2 || '' }, pic ? { pic } : {}));
    }
    return { now: now ? now.id : '', list };
  }

  /** Small enough to go over the air; made once, '' until it is there. */
  lookPicture(url) {
    if (!this.pictures.has(url)) {
      this.pictures.set(url, '');
      Promise.resolve(this.picture(url)).then((data) => {
        this.pictures.set(url, data || '');
        this.changed();
      }).catch(() => {});
    }
    return this.pictures.get(url);
  }

  chat() {
    const { chat } = this.o;
    const platforms = this.o.platforms();
    const counts = chat.counts();
    // Nobody reads a chat and nobody wrote: no page for it
    if (!platforms.some((p) => p.state !== 'off') && !counts.all) return null;
    return { counts, big: chat.big ? chat.big.key : '', problem: '', link: this.o.queueLink(),
      platforms: platforms.map(({ id, name, state, writes }) => ({ id, name, state, writes: !!writes })) };
  }

  /** Resolves what went wrong, '' for nothing. */
  async press(what, given) {
    const { scenes, alerts, chat } = this.o;
    const w = given && typeof given === 'object' ? given : {};
    const id = String(w.id || '');
    const on = !!w.on;
    switch (what) {
      case 'scene':
        if (!SCENES.some((s) => s.id === id)) return 'There is no such scene.';
        scenes.show(id);
        return '';
      case 'countdown': scenes.restartCountdown(); return '';
      case 'alert-skip': alerts.skip(); return '';
      case 'alert-pause': alerts.setPaused(on); return '';
      case 'alert-clear': alerts.clear(); return '';
      case 'alert-test': alerts.test(String(w.kind || '')); return '';
      case 'overlay': return this.setOverlay(id, on);
      case 'look': return this.setLook(id);
      case 'chat-big': chat.showBig(String(w.key || '')); return '';
      case 'chat-hide': chat.hide(String(w.key || ''), on); return '';
      case 'chat-test': this.o.testChat(); return '';
      case 'chat-send': {
        const text = String(w.text || '').trim().slice(0, 500);
        return text ? (await this.o.send(text)) || '' : '';
      }
      default: return 'This app does not know that.';
    }
  }

  setOverlay(id, on) {
    const { values, set } = this.o;
    if (id === 'live:overlays' || id === 'live:upright_chat') set(`live/${id.slice(5)}`, on);
    else if (id.startsWith('element:') && ELEMENTS.some((e) => e.id === id.slice(8))) set(`twitch_elements/${id.slice(8)}_show`, on);
    else if (id.startsWith('source:')) set('sources/list', writeSources(readSources(values('sources/list')).map((s) => (s.id === id.slice(7) ? Object.assign({}, s, { on }) : s))));
    else return 'There is no such overlay.';
    return '';
  }

  /** As LookStore.setLook(): one that may not be used is not chosen. */
  setLook(id) {
    if (!this.looks().list.some((l) => l.id === id)) return 'This look is not here any more.';
    this.o.set('scenes/look', id);
    return '';
  }
}
