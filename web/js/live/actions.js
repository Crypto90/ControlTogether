// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Viewer actions, as the desktop app's ViewerActions (gui/src/vieweractions.cpp): viewers press a
// button in the game with channel points, bits, a sub, a follow or a raid, on the streamer's own
// controller, for a moment, one after the other. A channel point action is a custom reward the app
// makes on the channel and keeps up to date (Helix), switched off while viewer actions are off; a
// redemption is marked FULFILLED once pressed, or CANCELED (points back) when it cannot run. The
// press goes to the app ({type:'viewer', ...}), which lays it over the player's own controller.
// Off until switched on. No DOM.

/** The buttons in ct_pad's bits (mobile/core/include/ctmobile.h, the desktop's coplay::PadButton). */
export const BUTTONS = {
  cross: 1 << 0, circle: 1 << 1, square: 1 << 2, triangle: 1 << 3, left: 1 << 4, right: 1 << 5, up: 1 << 6, down: 1 << 7,
  l1: 1 << 8, r1: 1 << 9, l3: 1 << 10, r3: 1 << 11, options: 1 << 12,
};
export const TRIGGERS = ['points', 'bits', 'sub', 'follow', 'raid'];
export const INPUTS = ['cross', 'circle', 'square', 'triangle', 'l1', 'r1', 'l2', 'r2', 'l3', 'r3', 'options', 'up', 'down', 'left',
  'right', 'ls_up', 'ls_down', 'ls_left', 'ls_right', 'rs_up', 'rs_down', 'rs_left', 'rs_right'];
const LABELS = { cross: '✕', circle: '○', square: '□', triangle: '△', l1: 'L1', r1: 'R1', l2: 'L2', r2: 'R2', l3: 'L3', r3: 'R3',
  options: 'Options', up: '↑', down: '↓', left: '←', right: '→' };

export function inputLabel(input) {
  return LABELS[input] || input;
}

/** What one action does to the controller while it is held: {buttons, l2, r2, lx, ly, rx, ry}. */
export function padOf(input) {
  const p = { buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0 };
  const full = 0x7fff;
  if (BUTTONS[input]) p.buttons = BUTTONS[input];
  else if (input === 'l2') p.l2 = 255;
  else if (input === 'r2') p.r2 = 255;
  else if (input === 'ls_up') p.ly = -full;
  else if (input === 'ls_down') p.ly = full;
  else if (input === 'ls_left') p.lx = -full;
  else if (input === 'ls_right') p.lx = full;
  else if (input === 'rs_up') p.ry = -full;
  else if (input === 'rs_down') p.ry = full;
  else if (input === 'rs_left') p.rx = -full;
  else if (input === 'rs_right') p.rx = full;
  return p;
}

const bound = (v, lo, hi, def) => {
  const n = Number(v);
  return Number.isFinite(n) ? Math.max(lo, Math.min(hi, Math.trunc(n))) : def;
};

function newId() {
  if (typeof crypto !== 'undefined' && crypto.randomUUID) return crypto.randomUUID();
  return `a${Date.now().toString(36)}${Math.random().toString(36).slice(2, 10)}`;
}

/** One action cleaned: known input and trigger, numbers held in their ranges, a title. */
export function cleanAction(a) {
  const input = INPUTS.includes(a.input) ? a.input : 'cross';
  const title = String(a.title || '').replace(/\s+/g, ' ').trim().slice(0, 45);
  return {
    id: a.id || newId(),
    input,
    inputLabel: inputLabel(input),
    title: title || `Press ${inputLabel(input)}`,
    trigger: TRIGGERS.includes(a.trigger) ? a.trigger : 'points',
    cost: bound(a.cost == null ? 500 : a.cost, 1, 1000000, 500),
    min: bound(a.min == null ? 100 : a.min, 1, 1000000, 100),
    cooldown: bound(a.cooldown == null ? 30 : a.cooldown, 0, 3600, 30),
    hold: bound(a.hold == null ? 200 : a.hold, 50, 5000, 200),
    on: a.on == null ? true : !!a.on,
    reward: a.reward || '',
  };
}

export class ViewerActions {
  /**
   * @param {{values: function(string): any, set: function(string, any): void, helix: function, userId: function(): string,
   *   loggedIn: function(): boolean, hasGame: function(): boolean, press: function(object, number): void,
   *   onChange?: function(): void, now?: function(): number}} o
   */
  constructor(o) {
    this.o = o;
    this.now = o.now || (() => Date.now());
    this.onChange = o.onChange || (() => {});
    this.queue = [];
    this.accepted = [];
    this.lastRun = new Map();
    this.pressing = false;
    this.lastText = '';
    this.status = '';
    this.syncTimer = null;
  }

  get enabled() {
    return !!this.o.values('twitch_actions/enabled');
  }

  get perMinute() {
    return bound(this.o.values('twitch_actions/per_minute'), 1, 60, 6);
  }

  get list() {
    const l = this.o.values('twitch_actions/list');
    return (Array.isArray(l) ? l : []).map(cleanAction);
  }

  save(list) {
    this.o.set('twitch_actions/list', list.map((a) => {
      const m = Object.assign({}, a);
      delete m.inputLabel;
      return m;
    }));
  }

  setStatus(text) {
    this.status = text;
    this.onChange();
  }

  syncSoon() {
    clearTimeout(this.syncTimer);
    this.syncTimer = setTimeout(() => this.syncRewards(), 1500);
  }

  setEnabled(on) {
    if (on === this.enabled) return;
    this.o.set('twitch_actions/enabled', on);
    if (!on) {
      for (const j of this.queue) this.finish(j, false);
      this.queue = [];
      this.release();
    }
    this.onChange();
    this.syncSoon();
  }

  setPerMinute(n) {
    this.o.set('twitch_actions/per_minute', bound(n, 1, 60, 6));
    this.onChange();
  }

  addAction() {
    const list = this.list;
    if (list.length >= 20) return;
    list.push(cleanAction({ input: 'cross', trigger: 'points' }));
    this.save(list);
    this.onChange();
    this.syncSoon();
  }

  setAction(index, values) {
    const list = this.list;
    if (index < 0 || index >= list.length) return;
    const before = list[index];
    const a = Object.assign({}, before);
    for (const [k, v] of Object.entries(values)) if (k !== 'id' && k !== 'reward') a[k] = v;
    // A title that was made from the old button follows the new one
    if ('input' in values && !('title' in values) && a.title === `Press ${before.inputLabel}`) a.title = '';
    list[index] = cleanAction(a);
    this.save(list);
    this.onChange();
    this.syncSoon();
  }

  removeAction(index) {
    const list = this.list;
    if (index < 0 || index >= list.length) return;
    const reward = list[index].reward;
    list.splice(index, 1);
    this.save(list);
    this.onChange();
    const user = this.o.userId();
    if (reward && user) {
      this.o.helix('DELETE', `/channel_points/custom_rewards?broadcaster_id=${encodeURIComponent(user)}&id=${encodeURIComponent(reward)}`);
    }
  }

  setReward(id, reward) {
    const list = this.list;
    const i = list.findIndex((a) => a.id === id);
    if (i < 0) return;
    list[i].reward = reward;
    this.save(list);
  }

  /** The rewards on Twitch follow the list. */
  async syncRewards() {
    const list = this.list;
    if (!this.o.loggedIn() || !this.o.userId()) {
      if (list.some((a) => a.trigger === 'points')) this.setStatus('Log in with Twitch to make the channel point rewards.');
      return;
    }
    const user = encodeURIComponent(this.o.userId());
    const jobs = [];
    let problem = '';
    this.setStatus('Updating the rewards on Twitch…');
    for (const a of list) {
      if (a.trigger !== 'points') {
        // Not a channel point action any more: its reward goes
        if (a.reward) {
          jobs.push(this.o.helix('DELETE', `/channel_points/custom_rewards?broadcaster_id=${user}&id=${encodeURIComponent(a.reward)}`)
            .then(() => this.setReward(a.id, '')));
        }
        continue;
      }
      const body = { title: a.title, cost: a.cost, prompt: `Presses ${a.inputLabel} in the game, on the streamer's controller.`,
        is_enabled: this.enabled && a.on, is_global_cooldown_enabled: a.cooldown > 0 };
      if (a.cooldown > 0) body.global_cooldown_seconds = a.cooldown;
      const create = async () => {
        const r = await this.o.helix('POST', `/channel_points/custom_rewards?broadcaster_id=${user}`, body);
        const reward = r.data && r.data.data && r.data.data[0] && r.data.data[0].id;
        if (Math.floor(r.status / 100) === 2 && reward) this.setReward(a.id, reward);
        else if (Math.floor(r.status / 100) !== 2) {
          problem = r.status === 403 ? 'Twitch says no: channel point rewards need an Affiliate or Partner channel.'
            : `Twitch did not take a reward: ${(r.data && r.data.message) || r.status}`;
        }
      };
      if (!a.reward) {
        jobs.push(create());
        continue;
      }
      jobs.push(this.o.helix('PATCH', `/channel_points/custom_rewards?broadcaster_id=${user}&id=${encodeURIComponent(a.reward)}`, body)
        .then(async (r) => {
          if (r.status === 404) {
            // Deleted on Twitch: made again
            this.setReward(a.id, '');
            await create();
            return;
          }
          if (Math.floor(r.status / 100) !== 2) problem = `Twitch did not take a reward: ${(r.data && r.data.message) || r.status}`;
        }));
    }
    if (!jobs.length) {
      this.setStatus('');
      return;
    }
    await Promise.all(jobs);
    this.setStatus(problem || 'Rewards on Twitch are up to date.');
  }

  /** Lets every button go, drops what is waiting and switches viewer actions off. */
  stopAll() {
    for (const j of this.queue) this.finish(j, false);
    this.queue = [];
    this.release();
    this.lastText = 'Stopped';
    this.setEnabled(false);
    this.onChange();
  }

  tryAction(index) {
    const a = this.list[index];
    if (a) this.enqueue(a, 'You', '', '', true);
  }

  /** An EventSub notification. */
  onTwitchEvent(type, e) {
    e = e || {};
    const who = String(e.user_name || e.from_broadcaster_user_name || '').slice(0, 25);
    const list = this.list;
    if (type === 'channel.channel_points_custom_reward_redemption.add') {
      const reward = (e.reward && e.reward.id) || '';
      const a = list.find((x) => reward && x.reward === reward);
      if (a) this.enqueue(a, who, reward, e.id || '', false);
      return;
    }
    let trigger = '';
    let bits = 0;
    if (type === 'channel.cheer') {
      trigger = 'bits';
      bits = Number(e.bits) | 0;
    } else if (type === 'channel.subscribe' || type === 'channel.subscription.message' || type === 'channel.subscription.gift') trigger = 'sub';
    else if (type === 'channel.follow') trigger = 'follow';
    else if (type === 'channel.raid') trigger = 'raid';
    else return;
    let best = null;
    for (const a of list) {
      if (a.trigger !== trigger || !a.on) continue;
      if (trigger === 'bits' && a.min > bits) continue;
      if (!best || (trigger === 'bits' && a.min > best.min)) best = a;
    }
    if (!best) return;
    const cooldown = best.cooldown * 1000;
    if (cooldown > 0 && this.now() - (this.lastRun.get(best.id) || 0) < cooldown) return;
    this.enqueue(best, who, '', '', false);
  }

  enqueue(action, who, rewardId, redemptionId, test) {
    const job = { action, who, rewardId, redemptionId };
    if (!test) {
      const now = this.now();
      while (this.accepted.length && now - this.accepted[0] > 60000) this.accepted.shift();
      let no = '';
      if (!this.enabled) no = 'Viewer actions are off';
      else if (!action.on) no = 'This action is off';
      else if (!this.o.hasGame()) no = 'No game running';
      else if (this.accepted.length >= this.perMinute || this.queue.length >= 20) no = 'Too many at once';
      if (no) {
        this.lastText = `${who}: ${action.title} (not run: ${no})`;
        this.finish(job, false);
        this.onChange();
        return;
      }
      this.accepted.push(now);
      this.lastRun.set(action.id, now);
    } else if (!this.o.hasGame()) {
      this.lastText = 'Start a game first to try it';
      this.onChange();
      return;
    }
    this.queue.push(job);
    this.onChange();
    this.next();
  }

  next() {
    if (this.pressing || !this.queue.length) return;
    const job = this.queue.shift();
    if (!this.o.hasGame()) {
      this.finish(job, false);
      this.next();
      return;
    }
    this.o.press(padOf(job.action.input), job.action.hold);
    this.pressing = true;
    this.lastText = `${job.who}: ${job.action.title}`;
    this.onChange();
    setTimeout(() => {
      this.finish(job, true);
      // A short gap, so two presses of the same button stay two
      setTimeout(() => {
        this.pressing = false;
        this.onChange();
        this.next();
      }, 120);
    }, job.action.hold);
  }

  release() {
    this.o.press(padOf(''), 0);
  }

  finish(job, ran) {
    const user = this.o.userId();
    if (!job.redemptionId || !job.rewardId || !user) return;
    // Done, or the points go back to the viewer
    this.o.helix('PATCH', `/channel_points/custom_rewards/redemptions?broadcaster_id=${encodeURIComponent(user)}`
      + `&reward_id=${encodeURIComponent(job.rewardId)}&id=${encodeURIComponent(job.redemptionId)}`,
    { status: ran ? 'FULFILLED' : 'CANCELED' });
  }
}
