// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The project's looks in the phone, tablet and TV apps, as the desktop's LiveScenes has them
// (gui/src/livescenes.cpp: refreshStore, InstallStore, setLook, removeLook, installLookFile, the
// look of the week's RefreshDue, CheckDay, AfterStore, InstallNextByItself, weeklyNoticeShown):
// the list from the looks server, Install and Update, a supporter's new looks by themselves, and
// this week's look's notice. What needs keys, tokens and files the app does ({type:'look-call'},
// js/live/bridge.js); what is shown and decided is here and in js/live/lookpacks.js. Two pages use
// it: Settings › Stream scenes › Look (livesettings.html) and the app's own background page for
// the notice (looknotice.html), which alone installs by itself and asks for the notice.

import { on, pick, post } from './bridge.js';
import {
  KOFI_SHOP, REDEEMED_KEY, autoInstall, chosenLook, installedList, membership, nextLook, noticeFor, parseList, region, remember,
  storeLooks, toInstall, todayUtc, usable, usesScenes,
} from './lookpacks.js';


let seq = 0;
const waiting = new Map();
on('lookDone', (id, result) => {
  const done = waiting.get(Number(id));
  if (!done) return;
  waiting.delete(Number(id));
  let r = result;
  if (typeof r === 'string') {
    try {
      r = JSON.parse(r || 'null');
    } catch (e) {
      r = null;
    }
  }
  done(r);
});

/** One of the app's look calls (bridge.js "look-call"): resolves its answer, or null. */
export function lookCall(name, args = {}, timeoutMs = 150000) {
  return new Promise((resolve) => {
    const id = ++seq;
    waiting.set(id, resolve);
    post({ type: 'look-call', id, name, args });
    if (timeoutMs) {
      setTimeout(() => {
        if (waiting.delete(id)) resolve(null);
      }, timeoutMs);
    }
  });
}

/** The looks redeemed with a code on this device's Controller skins page. */
export function localRedeemed() {
  try {
    const v = JSON.parse((typeof localStorage !== 'undefined' && localStorage.getItem(REDEEMED_KEY)) || '[]');
    return Array.isArray(v) ? v.filter((x) => typeof x === 'string') : [];
  } catch (e) {
    return [];
  }
}

/** The server's error, or what went wrong on the way, in words (StoreError). */
function storeError(r) {
  if (!r) return 'The looks server could not be reached.';
  try {
    const said = JSON.parse(r.text || '').error;
    if (typeof said === 'string' && said) return said;
  } catch (e) {
    // not JSON
  }
  if (r.status) return `The looks answered with ${r.status}.`;
  return r.error || 'The looks server could not be reached.';
}

export class LookStore {
  /**
   * @param {{values: function(string): *, set: function(string, *): void, onChange?: function(): void,
   *   brain?: boolean, onNotice?: function(object|null): void}} o
   *   brain: this page installs by itself and asks for the notice (looknotice.html)
   */
  constructor(o) {
    this.values = o.values;
    this.set = o.set;
    this.onChange = o.onChange || (() => {});
    this.brain = !!o.brain;
    this.onNotice = o.onNotice || (() => {});
    this.list = null; // the released looks, newest first; null before the first answer
    this.nextRaw = null;
    this.skins = [];
    this.problem = '';
    this.busy = new Set();
    this.inSession = false;
    this.queue = [];
    this.notice = null;
    this.storeDue = false;
    // A list that failed is asked again after 1, 2, 4 ... minutes, an hour at most (looksfetch::ListRetry):
    // the first one failing left "New this week" away for six hours
    this.failures = 0;
    this.retryTimer = null;
    this.later = o.setTimeout || ((fn, ms) => setTimeout(fn, ms));
    this.cancel = o.clearTimeout || ((t) => clearTimeout(t));
    this.weeklyDue = false;
    this.dayUtc = todayUtc();
    this.dayLocal = new Date().toDateString();
    this.previews = new Map(); // id -> version asked for
  }

  // ------------------------------------------------------------ what is known

  get redeemed() {
    return membership(this.values, localRedeemed()).redeemed;
  }

  get supporter() {
    return !!this.values('live/supporter');
  }

  /** The installed looks, by name, with locked as Settings › Stream scenes › Look shows them. */
  installed() {
    const m = membership(this.values, localRedeemed());
    return installedList(this.values('scenes/installed_looks'))
      .map((l) => Object.assign(l, { locked: !usable(l, m.redeemed, m.supporter, m.proven, m.proofsNeeded) }));
  }

  metaOf(id) {
    const all = this.values('scenes/installed_looks');
    return all && typeof all === 'object' ? all[id] : null;
  }

  /** The look in use: the chosen one while it may be used, else "" (the app's own; LiveScenes::look). */
  lookInUse() {
    const l = chosenLook(this.values, localRedeemed()).look;
    return l ? l.id : '';
  }

  /** The chosen look while it may not be used: {id, name}, else null (LiveScenes::lockedLook). */
  lockedLook() {
    return chosenLook(this.values, localRedeemed()).locked;
  }

  /** The project's looks with what this installation has of them (LiveScenes::storeLooks). */
  store() {
    const m = membership(this.values, localRedeemed());
    return storeLooks(this.list || [], {
      installed: installedList(this.values('scenes/installed_looks')),
      redeemed: m.redeemed, supporter: m.supporter, proven: m.proven, proofsNeeded: m.proofsNeeded,
      tried: this.values('looks/tried'), noticed: this.values('looks/noticed'), byThemselves: this.values('looks/by_themselves'), busy: this.busy,
      today: todayUtc(), region: region(),
    });
  }

  next() {
    return nextLook(this.nextRaw, new Date(), region());
  }

  /** A supporter's looks come by themselves: next week's too. */
  comesByItself() {
    return this.supporter && autoInstall(this.values);
  }

  // ------------------------------------------------------------ the app

  /** The app lists the installed looks and the proofs anew (the settings follow) and says whether a session runs. */
  async refresh() {
    const r = await lookCall('refresh', { redeemed: this.redeemed }, 30000);
    if (r) this.inSession = !!r.inSession;
    // A code redeemed on the Controller skins page: the app and the other pages know it too
    const local = localRedeemed();
    const kept = Array.isArray(this.values('looks/redeemed')) ? this.values('looks/redeemed') : [];
    if (local.some((id) => !kept.includes(id))) this.set('looks/redeemed', [...new Set([...kept, ...local])]);
    return r;
  }

  /** The server's picture of a look, kept by the app for /look/-preview/<id>. */
  async preview(look) {
    if (!look.preview || this.previews.get(look.id) === look.version) return;
    this.previews.set(look.id, look.version);
    const r = await lookCall('preview', { id: look.id, version: look.version }, 60000);
    if (r && r.ok) this.onChange();
    else this.previews.delete(look.id);
  }

  // ------------------------------------------------------------ the list

  /** The list asked for again soon after a failure (looksfetch::ListRetry): 1, 2, 4 ... minutes, an hour at most. */
  retryList() {
    const minutes = Math.min(2 ** Math.min(this.failures, 6), 60);
    this.failures++;
    if (this.retryTimer) this.cancel(this.retryTimer);
    this.retryTimer = this.later(() => {
      this.retryTimer = null;
      this.refreshDue();
    }, minutes * 60 * 1000);
    console.warn(`The looks' list could not be fetched (${this.failures} times now): asked again in ${minutes} min`);
  }

  /** The project's list (LiveScenes::refreshStore). */
  async refreshStore() {
    const r = await lookCall('list', {}, 30000);
    let a = null;
    try {
      a = r && r.status === 200 ? JSON.parse(r.text || '') : null;
    } catch (e) {
      a = null;
    }
    if (!a || !a.ok) {
      this.problem = `The project's looks could not be listed: ${storeError(r)}`;
      this.retryList();
      this.onChange();
      return;
    }
    this.failures = 0;
    if (this.retryTimer) this.cancel(this.retryTimer);
    this.retryTimer = null;
    const answer = parseList(a, todayUtc());
    this.list = answer.looks;
    this.nextRaw = answer.next;
    this.skins = answer.skins;
    this.problem = '';
    // For the live stream's page, which does not ask for the list itself: how the looks stand upright
    const upright = {};
    for (const l of answer.looks) if (l.upright) upright[l.id] = l.upright;
    this.set('looks/upright', upright);
    this.onChange();
    if (this.brain) this.afterStore();
  }

  // ------------------------------------------------------------ choosing, installing, removing

  /** Uses a look ("" the app's own); one that may not be used stays listed but cannot be chosen (LiveScenes::setLook). */
  setLook(id) {
    const meta = id ? this.metaOf(id) : null;
    const chosen = meta ? id : '';
    if (chosen === String(this.values('scenes/look') || '')) return;
    if (meta && this.installed().some((l) => l.id === id && l.locked)) return;
    this.set('scenes/look', chosen);
    // Chosen once: no longer "New this week" among the installed ones, and no notice for it
    if (chosen && !(this.values('looks/tried') || []).includes(chosen)) this.set('looks/tried', remember(this.values('looks/tried'), chosen));
  }

  /** The chosen one, also while it is locked: the app's own from here on (LiveScenes::removeLook). */
  async removeLook(id) {
    if (id && id === String(this.values('scenes/look') || '')) this.set('scenes/look', '');
    await lookCall('remove', { id }, 30000);
    this.onChange();
  }

  /** Install a look…: a .psrptpack from the device. "" when it went in, else why not (LiveScenes::installLook). */
  async installFile() {
    const f = await pick('look');
    if (!f || !f.ref) return '';
    const r = await lookCall('installFile', { ref: f.ref }, 150000);
    if (!r) return 'The file could not be opened.';
    if (!r.ok) return r.error || 'The file could not be opened.';
    this.set('looks/arrived', remember(this.values('looks/arrived'), r.id));
    this.onChange();
    return '';
  }

  installStoreLook(id) {
    return this.install(id, true, false);
  }

  addStoreLook(id) {
    return this.install(id, false, false);
  }

  /**
   * One of the project's looks (LiveScenes::InstallStore): bought on Ko-fi it comes as this
   * installation (its owner token), any other with the supporter key. The app fetches and checks it.
   */
  async install(id, use, byItself) {
    const owned = this.redeemed.includes(id);
    if (this.busy.has(id)) return;
    // An earned look (Kindred) comes only with its code, never with the supporter key
    const listed = (this.list || []).find((l) => l.id === id);
    if (!owned && listed && listed.earned) {
      if (!byItself) {
        this.problem = 'This look is earned with friends: Friends, Bring your friends.';
        this.onChange();
      }
      return;
    }
    if (!owned && !this.supporter) {
      if (byItself) return;
      // Said, never a click that does nothing: the key may have run out while the page was open
      this.problem = "This look needs a valid supporter key (Settings › Supporter), or its code from Ko-fi.";
      await this.refresh();
      this.onChange();
      return;
    }
    this.busy.add(id);
    this.onChange();
    const r = await lookCall('install', { id, owned }, 150000);
    this.busy.delete(id);
    if (!r || !r.ok) {
      const error = r ? (r.needsKey ? 'This look needs a valid supporter key (Settings › Supporter), or its code from Ko-fi.' : storeError(r)) : 'The looks server could not be reached.';
      // One by itself is tried again with the next list, without a word on the page
      if (!byItself) this.problem = r && r.needsKey ? error : `The look could not be installed: ${error}`;
      this.onChange();
      if (byItself) this.installNextByItself();
      return;
    }
    if (!byItself) this.problem = '';
    // Installed here once: one removed later is not installed by itself again
    this.set('looks/arrived', remember(this.values('looks/arrived'), id));
    if (byItself) this.set('looks/by_themselves', remember(this.values('looks/by_themselves'), id));
    await this.refresh();
    if (use) this.setLook(id);
    this.onChange();
    if (byItself) this.installNextByItself();
  }

  // ------------------------------------------------------------ the look of the week (looknotice.html)

  /** The list without the page: never during a session, and only when somebody wants it (LiveScenes::RefreshDue). */
  async refreshDue() {
    await this.refresh();
    if (this.inSession) {
      this.storeDue = true;
      return;
    }
    this.storeDue = false;
    // Everybody: the start screen's "New this week" shows this week's look (looknotice.js weekLook).
    // The notice goes to those who use scenes or asked for it, the installs by themselves to supporters
    await this.refreshStore();
  }

  /** Every hour: a new day changes what is new and the days left; the next look out: the list has it (LiveScenes::CheckDay). */
  checkDay() {
    const utc = todayUtc();
    const local = new Date().toDateString();
    if (utc === this.dayUtc && local === this.dayLocal) return;
    this.dayUtc = utc;
    this.dayLocal = local;
    this.onChange();
    if (this.nextRaw && this.nextRaw.from <= utc) this.refreshDue();
  }

  /** Tell me on <weekday> or Install new looks by themselves changed (LiveScenes::WeeklySettingsChanged). */
  weeklySettingsChanged() {
    this.onChange();
    if (!this.list) this.refreshDue();
    else this.afterStore();
  }

  /** After the list: a supporter's new looks by themselves, then this week's notice (LiveScenes::AfterStore). */
  afterStore() {
    // Never during a session: an install could make the stream stutter, a notice would cover the game
    if (this.inSession) {
      this.weeklyDue = true;
      return;
    }
    this.weeklyDue = false;
    const today = todayUtc();
    if (this.supporter && autoInstall(this.values)) {
      this.queue = toInstall(this.store(), today, this.values('looks/arrived'));
      this.installNextByItself();
    }
    if (!this.notice && (usesScenes(this.values) || !!this.values('looks/tell_me'))) {
      const id = noticeFor(this.list || [], today, this.values('looks/noticed'), this.values('looks/tried'));
      const look = id ? this.store().find((l) => l.id === id) : null;
      if (look) {
        const next = this.next() || {};
        this.notice = { id, name: look.name, previewUrl: look.previewUrl, preview: look.preview, version: look.version,
          accent: look.accent, hint: next.hint || '', weekday: next.weekday || '' };
        this.onNotice(this.notice);
      }
    }
  }

  installNextByItself() {
    if (this.inSession) {
      // The rest when the session is over
      if (this.queue.length) this.weeklyDue = true;
      return;
    }
    if (!this.supporter || !autoInstall(this.values)) {
      this.queue = [];
      return;
    }
    // One at a time; one being fetched already (a click) is left to that
    while (this.queue.length) {
      const id = this.queue.shift();
      if (this.busy.has(id)) continue;
      this.install(id, false, true);
      return;
    }
  }

  /** The notice was shown: never again for that look (LiveScenes::weeklyNoticeShown). */
  noticeShown(id) {
    if (!id) return;
    this.set('looks/noticed', remember(this.values('looks/noticed'), id));
    if (this.notice && this.notice.id === id) {
      this.notice = null;
      this.onNotice(null);
    }
  }

  /** What still waits once a session is over (the desktop does it when the session ends). */
  async sessionCheck() {
    const r = await lookCall('state', {}, 15000);
    if (!r) return;
    const was = this.inSession;
    this.inSession = !!r.inSession;
    if (was && !this.inSession) {
      if (this.storeDue) await this.refreshDue();
      if (this.weeklyDue) this.afterStore();
    }
  }
}

export { KOFI_SHOP, REDEEMED_KEY };
