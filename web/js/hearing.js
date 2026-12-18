// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Sound in the previews of premium pieces, only when asked (the shop's Hear it, New this week's speaker, a pack or an
// entrance chosen under Your style, an emote tapped): one sound at a time on the page, never by itself or on hover,
// at the levels a session plays them (EmoteSounds, EntranceLayer), and only while the emote sounds are on (Your
// style's switch, psrpt.emoteSounds). The sounds are the packs' and entrances' own. The desktop app's are
// LiveAlerts' hearEmote() and hearEntrance().

import { EmoteSounds } from './emotes.js';
import { emoteSound, wantEmotePack } from './emotepacks.js';
import { entranceSound, wantEntrance } from './entrancefiles.js';

/** How loud an emote and an entrance are, as in a session (emotes.js EmoteSounds, entrances.js EntranceLayer). */
export const EMOTE_LEVEL = 0.55;
export const ENTRANCE_LEVEL = 0.8;

export class Hearing {
  /**
   * @param {EmoteSounds} sounds whose switch it follows
   * @param {(url: string) => HTMLAudioElement} make a sound to play (tests give their own)
   */
  constructor(sounds = new EmoteSounds(), make = (url) => new Audio(url)) {
    this.sounds = sounds;
    this.make = make;
    this.current = null;
    this.ends = null;
    this.listeners = new Set();
  }

  /** Whether sounds may play (Your style's Emote sounds). */
  get on() {
    return this.sounds.on;
  }

  /** Whether one plays now. */
  get playing() {
    return !!this.current;
  }

  /** Told whenever a sound starts or stops (its buttons follow): returns a function that stops telling. */
  onChange(fn) {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  tell() {
    for (const fn of [...this.listeners]) fn(this.playing);
  }

  /**
   * Plays `url` at `level`, stopping the one before; a polite one only when none plays (an emote over an entrance
   * waits its turn). Resolves true once it has played to its end, false when it was not played or was stopped.
   */
  play(url, level, polite = false) {
    if (!url || !this.on) return Promise.resolve(false);
    if (polite && this.current) return Promise.resolve(false);
    this.stop();
    let a;
    try {
      a = this.make(url);
    } catch (e) {
      return Promise.resolve(false);
    }
    a.volume = level;
    this.current = a;
    const done = new Promise((resolve) => {
      const end = (played) => {
        if (this.current !== a) return;
        this.current = null;
        this.ends = null;
        resolve(played);
        this.tell();
      };
      this.ends = end;
      a.addEventListener('ended', () => end(true), { once: true });
      a.addEventListener('error', () => end(false), { once: true });
      const p = a.play();
      if (p && typeof p.catch === 'function') p.catch(() => end(false));
    });
    this.tell();
    return done;
  }

  /** An emote's own sound (its pack asked for when it is not here yet: nothing this time). */
  emote(pack, id, polite = false) {
    const url = emoteSound(pack, id);
    if (!url) {
      wantEmotePack(pack);
      return Promise.resolve(false);
    }
    return this.play(url, EMOTE_LEVEL, polite);
  }

  /** An entrance's own sound. */
  entrance(id, polite = false) {
    const url = entranceSound(id);
    if (!url) {
      wantEntrance(id);
      return Promise.resolve(false);
    }
    return this.play(url, ENTRANCE_LEVEL, polite);
  }

  /** Stops what plays (its window or page closed, another asked for). */
  stop() {
    const a = this.current;
    const end = this.ends;
    if (!a) return;
    try {
      a.pause();
    } catch (e) {
      // gone already
    }
    if (end) end(false);
    this.current = null;
    this.ends = null;
  }
}

/** The page's one: one sound at a time, wherever it was asked. */
export const hearing = new Hearing();

// The page (or the phone app's view of it) out of sight: what was asked for stops with it
if (typeof document === 'object' && document && typeof document.addEventListener === 'function') {
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) hearing.stop();
  });
  globalThis.addEventListener?.('pagehide', () => hearing.stop());
}
