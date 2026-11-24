// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Who plays, one at a time, as the browser page has it: the session state's part about it and
// the requests to hand control on, byte for byte as coplay writes them (control-vectors.json,
// made by control-vectors.cpp with coplay's own code), and a guest's session sending them.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const web = path.join(here, '..', '..', 'web', 'js');
const P = await import(path.join(web, 'proto.js'));
const { Session } = await import(path.join(web, 'session.js'));
const V = JSON.parse(fs.readFileSync(path.join(here, 'control-vectors.json'), 'utf8'));

const hex = (b) => Buffer.from(b).toString('hex');
const unhex = (h) => new Uint8Array(Buffer.from(h, 'hex'));

test('the constants are the app\'s', () => {
  assert.equal(P.PT.ControlUp, 0x1d);
  assert.equal(P.NO_SLOT, 0xff);
  assert.deepEqual([P.TURN_PICK_UP, P.TURN_HOST_PICKS, P.TURN_TURNS], [0, 1, 2]);
  assert.deepEqual([P.CONTROL_MAY_PASS, P.CONTROL_PAUSED, P.CONTROL_NO_SYSTEM_BUTTONS, P.CONTROL_SKIP_ABSENT], [1, 2, 4, 8]);
  assert.equal(P.TURN_PICK_UP_MS, 60000);
  assert.equal(P.TURN_NOTICE_MS, 30000);
});

test('who plays is read as the app writes it', () => {
  assert.ok(V.states.length >= 5);
  for (const v of V.states) {
    const s = P.readState(unhex(v.hex));
    assert.ok(s, v.hex);
    assert.equal(s.participants.length, 3);
    assert.equal(s.participants[2].name, 'Ben');
    const c = s.control;
    assert.equal(c.has, v.has);
    assert.equal(c.policy, v.policy);
    assert.equal(c.flags, v.flags);
    assert.equal(c.holder, v.holder);
    assert.equal(c.next, v.next);
    assert.equal(c.turnMs, v.turn_ms);
    assert.equal(c.leftMs, v.left_ms);
    assert.deepEqual(c.order, v.order);
    assert.equal(c.mayPass, (v.flags & 1) !== 0);
    assert.equal(c.paused, (v.flags & 2) !== 0);
    assert.equal(c.noSystemButtons, (v.flags & 4) !== 0);
    assert.equal(c.skipAbsent, (v.flags & 8) !== 0);
  }
});

test('a state cut inside who plays is broken; a later way of choosing reads as whoever picks up', () => {
  const plain = unhex(V.states[0].hex);
  const full = unhex(V.states[3].hex);
  assert.ok(full.length > plain.length);
  for (let cut = plain.length + 1; cut < full.length; cut++) assert.equal(P.readState(full.subarray(0, cut)), null, String(cut));
  const later = Uint8Array.from(full);
  later[plain.length] = 9;
  const s = P.readState(later);
  assert.equal(s.control.has, true);
  assert.equal(s.control.policy, P.TURN_PICK_UP);
  assert.equal(s.control.holder, P.NO_SLOT);
  assert.equal(s.control.next, P.NO_SLOT);
  // What a later version adds behind it is skipped
  const more = new Uint8Array([...full, 1, 2, 3]);
  assert.deepEqual(P.readState(more).control.order, V.states[3].order);
});

test('requests to hand control on are written as the app writes them', () => {
  for (const v of V.requests) {
    const frame = P.controlUpFrame(v.seq, v.action, v.slot);
    assert.equal(frame[0], P.PT.ControlUp);
    assert.equal(hex(frame.subarray(1)), v.hex);
  }
});

function guest(slot = 2) {
  const sent = [];
  const s = new Session({ secret: new Uint8Array(16), meetUrl: '', name: 'Web', playerId: new Uint8Array(8) }, {});
  s.connected = true;
  s.welcome = { slot };
  s.dc = { readyState: 'open', send: (b) => sent.push(Uint8Array.from(b)) };
  return { s, sent };
}

test('a guest hands control on a few times, and stops once the host has done it', () => {
  const { s, sent } = guest(2);
  s.passControl(1);
  assert.deepEqual([...sent[0]], [0x1d, 0, 1, P.CONTROL_PASS_TO, 1]);
  const t0 = s.controlOut.lastMs;
  s.resendMarks(t0 + 100);
  assert.equal(sent.length, 1);
  s.resendMarks(t0 + 121);
  assert.equal(sent.length, 2);
  assert.deepEqual([...sent[1]], [...sent[0]]);
  s.resendMarks(t0 + 250);
  s.resendMarks(t0 + 400);
  s.resendMarks(t0 + 600);
  assert.equal(sent.length, 4, 'three times more at most');
  // The next request has the next number
  s.endTurn();
  assert.deepEqual([...sent[4]], [0x1d, 0, 2, P.CONTROL_END_TURN, 0]);
  // The state shows somebody else in control: nothing more to ask
  const state = unhex(V.states[2].hex); // Ben, slot 2... is in control: still asked
  s.onMessage(new Uint8Array([P.PT.State, ...state]));
  assert.ok(s.controlOut);
  const turns = unhex(V.states[3].hex); // the host's turn
  s.onMessage(new Uint8Array([P.PT.State, ...turns]));
  assert.equal(s.controlOut, null);
  assert.ok(s.state.receivedMs > 0);
  const n = sent.length;
  s.resendMarks(t0 + 5000);
  assert.equal(sent.length, n);
  // Not connected: nothing
  s.connected = false;
  s.passControl(0);
  assert.equal(sent.length, n);
});

// ------------------------------------------------------------------ what a guest's page shows (turns.js)

const T = await import(path.join(web, 'turns.js'));

function state(control, extra = {}) {
  return { mixMode: P.MIX_LAST_ACTIVE, yourSlot: 1, receivedMs: 1000, ...extra,
    control: { has: true, policy: P.TURN_TURNS, flags: 0, holder: 2, next: 1, turnMs: 600000, leftMs: 60000, order: [0, 2, 1],
      mayPass: false, paused: false, noSystemButtons: false, skipAbsent: true, ...control } };
}
const people = [{ slot: 0, name: 'Nico', host: true, canControl: true }, { slot: 1, name: 'Ann', canControl: true },
  { slot: 2, name: 'Ben', canControl: true }, { slot: 3, name: 'Cleo', canControl: false }];

test('the clock counts down from when the state came, and stands while paused', () => {
  assert.equal(T.clockText(0), '0:00');
  assert.equal(T.clockText(24001), '0:25');
  assert.equal(T.clockText(461000), '7:41');
  assert.equal(T.clockText(3723000), '1:02:03');
  const s = state();
  assert.equal(T.turnLeft({ ...s.control, receivedMs: 1000 }, 21000), 40000);
  assert.equal(T.turnLeft({ ...s.control, receivedMs: 1000 }, 90000), 0);
  assert.equal(T.turnLeft({ ...s.control, paused: true, receivedMs: 1000 }, 90000), 60000);
  assert.equal(T.turnLeft({ ...s.control, turnMs: 0, receivedMs: 1000 }, 2000), 0);
});

test('a guest sees whose turn it is, its clock, and that theirs is next', () => {
  let w = T.whoPlays(state(), people, 1000);
  assert.equal(w.title, 'Ben\'s turn');
  assert.equal(w.clock, '1:00');
  assert.equal(w.hint, 'You are next.');
  assert.equal(w.tone, '');
  assert.ok(w.running && !w.endTurn && w.passTo.length === 0);
  // The last half minute: red, and get ready
  w = T.whoPlays(state(), people, 31000);
  assert.equal(w.clock, '0:30');
  assert.equal(w.tone, 'ending');
  assert.equal(w.hint, 'You are next: get ready!');
  // Somebody else next
  w = T.whoPlays(state({ next: 0 }), people, 1000);
  assert.equal(w.hint, 'Next: Nico');
  // Paused
  w = T.whoPlays(state({ paused: true }), people, 50000);
  assert.equal(w.clock, '1:00');
  assert.equal(w.tone, 'paused');
  assert.ok(!w.running);
  // Our turn: we may end it, unless nobody else could play
  w = T.whoPlays(state({ holder: 1, next: 0 }), people, 1000);
  assert.equal(w.title, 'Your turn');
  assert.ok(w.youHold && w.endTurn);
  assert.ok(!T.whoPlays(state({ holder: 1, next: P.NO_SLOT }), people, 1000).endTurn);
  // No clock
  w = T.whoPlays(state({ turnMs: 0, leftMs: 0 }), people, 1000);
  assert.equal(w.clock, '');
  assert.ok(!w.running);
});

test('the host decides: who plays, and handing on where the host lets us', () => {
  let w = T.whoPlays(state({ policy: P.TURN_HOST_PICKS, holder: 2, next: P.NO_SLOT, turnMs: 0, leftMs: 0 }), people, 1000);
  assert.equal(w.title, 'Ben plays');
  assert.equal(w.hint, 'The host decides who plays.');
  assert.equal(w.clock, '');
  w = T.whoPlays(state({ policy: P.TURN_HOST_PICKS, holder: 1, mayPass: false }), people, 1000);
  assert.equal(w.title, 'You play');
  assert.deepEqual(w.passTo, []);
  w = T.whoPlays(state({ policy: P.TURN_HOST_PICKS, holder: 1, mayPass: true }), people, 1000);
  assert.equal(w.hint, 'Hand the controller to:');
  // The host and who may play; not ourselves, not who only watches
  assert.deepEqual(w.passTo.map((p) => p.slot), [0, 2]);
});

test('nothing to say while everybody plays or whoever picks up; the PS and Share note always', () => {
  assert.equal(T.whoPlays(state({ policy: P.TURN_PICK_UP }), people, 1000), null);
  assert.equal(T.whoPlays(state({}, { mixMode: P.MIX_TOGETHER }), people, 1000), null);
  assert.equal(T.whoPlays({ ...state(), control: { has: false, policy: 0, holder: P.NO_SLOT } }, people, 1000), null);
  const w = T.whoPlays(state({ noSystemButtons: true }, { mixMode: P.MIX_TOGETHER }), people, 1000);
  assert.deepEqual(w, { one: false, noSystem: true });
  assert.equal(T.whoPlays(state({ noSystemButtons: true }), people, 1000).noSystem, true);
});

test('the players on the picture: the clock on whose turn, NEXT on who follows', () => {
  let t = T.turnTags(state(), 1000);
  assert.deepEqual(t, { holder: 2, next: 1, text: '1:00', tone: '', soon: false });
  t = T.turnTags(state(), 40000);
  assert.equal(t.text, '0:21');
  assert.ok(t.soon && t.tone === 'ending');
  assert.equal(T.turnTags(state({ paused: true }), 1000).text, 'PAUSED 1:00');
  assert.equal(T.turnTags(state({ turnMs: 0 }), 1000).text, 'TURN');
  assert.equal(T.turnTags(state({ policy: P.TURN_HOST_PICKS }), 1000), null);
  // Alone: nobody next
  assert.equal(T.turnTags(state({ holder: 1, next: 1 }), 1000).next, P.NO_SLOT);
});

test('"your turn" when it comes, and half a minute before, once per turn', () => {
  const notes = new T.TurnNotes();
  // The first state: nothing, also not for a turn we already had
  let r = notes.update(state({ holder: 2, next: 1 }), 1000);
  assert.deepEqual(r.say, []);
  assert.equal(r.warnInMs, 30000);
  // Asked again before then: still waiting
  r = notes.update(state({ holder: 2, next: 1 }), 20000);
  assert.deepEqual(r.say, []);
  assert.equal(r.warnInMs, 30000 - 19000);
  // Half a minute left
  r = notes.update(state({ holder: 2, next: 1 }), 31000);
  assert.deepEqual(r.say, ['Your turn in half a minute: get ready.']);
  // Not twice for the same turn
  r = notes.update(state({ holder: 2, next: 1 }), 40000);
  assert.deepEqual(r.say, []);
  assert.equal(r.warnInMs, -1);
  // Our turn comes
  r = notes.update(state({ holder: 1, next: 0 }), 61000);
  assert.deepEqual(r.say, ['Your turn: the controller is yours now.']);
  // ... and stays: nothing more
  assert.deepEqual(notes.update(state({ holder: 1, next: 0 }), 62000).say, []);
  // Paused, or no clock: no half-minute note
  assert.equal(notes.update(state({ holder: 0, next: 1, paused: true }), 63000).warnInMs, -1);
  assert.equal(notes.update(state({ holder: 0, next: 1, turnMs: 0 }), 63000).warnInMs, -1);
  // The host decides: "you have the controller"
  notes.update(state({ policy: P.TURN_HOST_PICKS, holder: 0 }), 64000);
  assert.deepEqual(notes.update(state({ policy: P.TURN_HOST_PICKS, holder: 1 }), 65000).say, ['You have the controller now.']);
});
