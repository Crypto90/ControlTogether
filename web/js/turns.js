// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Who plays when one plays at a time, as a guest's page shows it: whose turn it is and how
// long it has left, who comes next, handing control on, and the notes "your turn" and "your
// turn in half a minute". The same as the app's gui/src/qml/WhoPlays.qml (a guest's part),
// the clock on the players in StreamHud.qml and StreamSession::CoPlayArmTurnNotice(). Nothing
// here touches the page: app.js draws it (menu.js, hud.js).

import * as P from './proto.js';

/** What is left of the current turn at `now` (ms); 0 without a clock. */
export function turnLeft(control, now) {
  if (!control || !control.has || control.policy !== P.TURN_TURNS || !(control.turnMs > 0)) return 0;
  if (control.paused) return control.leftMs;
  return Math.max(0, control.leftMs - (now - (control.receivedMs || now)));
}

/** "7:05", "0:24", "1:02:03". */
export function clockText(ms) {
  const total = Math.ceil(Math.max(0, ms) / 1000);
  const h = Math.floor(total / 3600);
  const m = Math.floor((total % 3600) / 60);
  const ss = String(total % 60).padStart(2, '0');
  return h > 0 ? `${h}:${String(m).padStart(2, '0')}:${ss}` : `${m}:${ss}`;
}

function nameOf(players, slot, you) {
  if (slot === you) return 'You';
  const p = players.find((q) => q.slot === slot);
  return p && p.name ? p.name : `Player ${slot + 1}`;
}

function possessive(players, slot, you) {
  return slot === you ? 'Your turn' : `${nameOf(players, slot, you)}'s turn`;
}

/**
 * What the panel says about who plays, or null when there is nothing to say (everybody
 * plays, or whoever picks up).
 * @param {object} state the session state (proto.js readState, with receivedMs)
 * @param {object[]} players each {slot, name, host, canControl}
 */
export function whoPlays(state, players, now) {
  if (!state || !state.control) return null;
  const c = state.control;
  const you = state.yourSlot;
  const noSystem = !!c.noSystemButtons;
  const one = state.mixMode === P.MIX_LAST_ACTIVE && c.has && c.policy !== P.TURN_PICK_UP && c.holder !== P.NO_SLOT;
  if (!one) return noSystem ? { one: false, noSystem } : null;
  const turns = c.policy === P.TURN_TURNS;
  const youHold = c.holder === you;
  const left = turnLeft({ ...c, receivedMs: state.receivedMs }, now);
  const clock = turns && c.turnMs > 0;
  let hint = '';
  if (turns) {
    if (c.paused) hint = 'Paused: the clock stands still.';
    else if (c.next === you) hint = clock && left <= P.TURN_NOTICE_MS ? 'You are next: get ready!' : 'You are next.';
    else if (c.next !== P.NO_SLOT) hint = `Next: ${nameOf(players, c.next, you)}`;
  } else {
    hint = youHold && c.mayPass ? 'Hand the controller to:' : 'The host decides who plays.';
  }
  return {
    one: true,
    noSystem,
    youHold,
    title: turns ? possessive(players, c.holder, you) : youHold ? 'You play' : `${nameOf(players, c.holder, you)} plays`,
    clock: clock ? clockText(left) : '',
    // Red in the last half minute, amber while it stands still
    tone: !clock ? '' : c.paused ? 'paused' : left <= P.TURN_NOTICE_MS ? 'ending' : '',
    hint,
    endTurn: turns && youHold && c.next !== P.NO_SLOT,
    passTo: !turns && youHold && c.mayPass ? players.filter((p) => p.slot !== you && (p.host || p.canControl)) : [],
    running: clock && !c.paused,
  };
}

/** For the players on the picture: whose turn, its clock, and who is next. */
export function turnTags(state, now) {
  const c = state && state.control;
  if (!c || state.mixMode !== P.MIX_LAST_ACTIVE || !c.has || c.policy !== P.TURN_TURNS || c.holder === P.NO_SLOT) return null;
  const clock = c.turnMs > 0;
  const left = turnLeft({ ...c, receivedMs: state.receivedMs }, now);
  return {
    holder: c.holder,
    next: c.next !== c.holder ? c.next : P.NO_SLOT,
    text: !clock ? 'TURN' : c.paused ? `PAUSED ${clockText(left)}` : clockText(left),
    tone: !clock ? '' : c.paused ? 'paused' : left <= P.TURN_NOTICE_MS ? 'ending' : '',
    soon: clock && left <= P.TURN_NOTICE_MS,
  };
}

/**
 * The notes a player gets about their turn: "your turn" when it comes, and half a minute
 * before it does, once for each turn of somebody else.
 */
export class TurnNotes {
  constructor() {
    this.heldBefore = null;
    this.warnedAfter = -2;
  }

  /**
   * @returns {{say: string[], warnInMs: number}} what to say now, and when to look again for the
   * half-minute note (-1: not needed)
   */
  update(state, now) {
    const say = [];
    const c = state && state.control;
    if (!c || !c.has) {
      this.heldBefore = null;
      return { say, warnInMs: -1 };
    }
    const you = state.yourSlot;
    const one = state.mixMode === P.MIX_LAST_ACTIVE && c.policy !== P.TURN_PICK_UP;
    const holds = one && c.holder === you;
    // Not for the first state: whoever had control when we came was told nothing either
    if (holds && this.heldBefore === false) say.push(c.policy === P.TURN_TURNS ? 'Your turn: the controller is yours now.' : 'You have the controller now.');
    this.heldBefore = holds;
    let warnInMs = -1;
    if (one && c.policy === P.TURN_TURNS && c.next === you && !holds && c.turnMs > 0 && !c.paused && this.warnedAfter !== c.holder) {
      const left = turnLeft({ ...c, receivedMs: state.receivedMs }, now);
      if (left > 0 && left <= P.TURN_NOTICE_MS) {
        this.warnedAfter = c.holder;
        say.push('Your turn in half a minute: get ready.');
      } else if (left > 0) warnInMs = left - P.TURN_NOTICE_MS;
    }
    return { say, warnInMs };
  }
}
